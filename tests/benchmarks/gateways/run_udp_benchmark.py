#!/usr/bin/env python3

# SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
# SPDX-License-Identifier: BSD-3-Clause-Open-MPI

"""Runs the UDP sender, forwarding gateway and receiver on distinct CPUs."""

import argparse
import hashlib
import json
import math
import os
import platform
import selectors
import statistics
import subprocess
import sys
import time
from datetime import datetime, timezone
from pathlib import Path


def positive_int(value):
    number = int(value)
    if number <= 0:
        raise argparse.ArgumentTypeError("must be positive")
    return number


def nonnegative_int(value):
    number = int(value)
    if number < 0:
        raise argparse.ArgumentTypeError("must be nonnegative")
    return number


def positive_seconds(value):
    number = float(value)
    if not math.isfinite(number) or number <= 0:
        raise argparse.ArgumentTypeError("must be finite and positive")
    return number


def port_number(value):
    number = positive_int(value)
    if number > 65535:
        raise argparse.ArgumentTypeError("must be at most 65535")
    return number


def cpu_ids(value):
    try:
        cpus = tuple(int(cpu) for cpu in value.split(","))
    except ValueError as error:
        raise argparse.ArgumentTypeError("expected three comma-separated CPU IDs") from error
    if len(cpus) != 3 or len(set(cpus)) != 3 or min(cpus) < 0:
        raise argparse.ArgumentTypeError("expected three distinct nonnegative CPU IDs")
    return cpus


def build_parser():
    """Returns the repeated-run command-line parser."""
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--build-dir", type=Path, default=Path("build"))
    parser.add_argument("--cpus", type=cpu_ids, help="sender,gateway,receiver CPU IDs on distinct physical cores")
    parser.add_argument("--count", type=positive_int, default=10000)
    parser.add_argument("--length", type=positive_int, default=1400)
    parser.add_argument("--rate", type=nonnegative_int, default=10000, help="packets per second; zero disables pacing")
    parser.add_argument("--burst", type=positive_int, default=1)
    parser.add_argument("--quiet-ms", type=positive_int, default=100)
    parser.add_argument("--startup-ms", type=positive_int, default=5000)
    parser.add_argument("--gateway-port", type=port_number, default=56702)
    parser.add_argument("--receiver-port", type=port_number, default=56701)
    parser.add_argument("--timeout", type=positive_seconds, default=30, help="maximum total run lifetime in seconds")
    parser.add_argument("--runs", type=positive_int, default=1)
    parser.add_argument("--output", type=Path, help="also save the complete JSON report to this file")
    return parser


def reconcile_loss(results):
    """Keeps direct drop observations separate from end-to-end missing identities."""
    known = 0
    kernel_complete = True
    for role in ("sender", "gateway", "receiver"):
        loss = results[role]["loss"]
        known += sum(loss[key] for key in ("send_queue_dropped", "tx_socket_dropped",
                                           "tx_application_dropped", "application_dropped"))
        if loss["kernel_socket_dropped"] is None:
            kernel_complete = False
        else:
            known += loss["kernel_socket_dropped"]
    receiver = results["receiver"]
    intact = not any(receiver[key] for key in ("duplicates", "truncated", "corrupted"))
    balance = receiver["missing"] - known if kernel_complete else None
    return {"end_to_end_missing": receiver["missing"], "observed_drop_events": known,
            "kernel_counters_complete": kernel_complete, "loss_balance": balance,
            "unattributed_missing": balance if intact and balance is not None and balance >= 0 else None}


def read_setting(path):
    """Returns a machine setting or null when it cannot be observed."""
    try:
        return Path(path).read_text().strip()
    except OSError:
        return None


def core_identity(cpu):
    base = Path(f"/sys/devices/system/cpu/cpu{cpu}/topology")
    package = read_setting(base / "physical_package_id")
    core = read_setting(base / "core_id")
    if package is None or core is None:
        raise ValueError(f"cannot establish physical core identity for CPU {cpu}")
    return int(package), int(core)


def select_cpus(requested):
    allowed = os.sched_getaffinity(0)
    if requested is None:
        cores = set()
        selected = []
        for cpu in sorted(allowed):
            core = core_identity(cpu)
            if core not in cores:
                selected.append(cpu)
                cores.add(core)
            if len(selected) == 3:
                break
    else:
        selected = list(requested)
    if len(selected) != 3 or not set(selected).issubset(allowed):
        raise ValueError("three allowed CPUs on distinct physical cores are required")
    if len({core_identity(cpu) for cpu in selected}) != 3:
        raise ValueError("sender, gateway and receiver must use distinct physical cores, not SMT siblings")
    return tuple(selected)


def machine_settings(args):
    """Records source, executable identities, workload and observable machine settings."""
    root = Path(__file__).resolve().parents[3]
    revision = subprocess.run(["git", "-C", str(root), "rev-parse", "HEAD"],
                              capture_output=True, text=True, check=True).stdout.strip()
    dirty = bool(subprocess.run(["git", "-C", str(root), "status", "--porcelain"],
                               capture_output=True, text=True, check=True).stdout)
    binaries = {}
    for role, suffix in (("sender", "tx"), ("gateway", "relay"), ("receiver", "rx")):
        path = args.build_dir / "tests/benchmarks/gateways" / f"udp_network_gateway_{suffix}_benchmark"
        digest = hashlib.sha256()
        with path.open("rb") as binary:
            for block in iter(lambda: binary.read(1024 * 1024), b""):
                digest.update(block)
        binaries[role] = {"path": str(path.resolve()), "sha256": digest.hexdigest()}
    cpu_settings = {}
    for cpu in args.cpus:
        base = Path(f"/sys/devices/system/cpu/cpu{cpu}")
        cpu_settings[str(cpu)] = {
            "package_core": core_identity(cpu),
            "thread_siblings": read_setting(base / "topology/thread_siblings_list"),
            "numa_nodes": sorted(node.name for node in base.glob("node[0-9]*")),
            "frequency": {name: read_setting(base / "cpufreq" / name) for name in
                          ("scaling_driver", "scaling_governor", "scaling_min_freq", "scaling_max_freq")},
        }
    model = None
    for line in (read_setting("/proc/cpuinfo") or "").splitlines():
        if line.startswith("model name"):
            model = line.partition(":")[2].strip()
            break
    sysctls = ("net/core/rmem_default", "net/core/rmem_max", "net/core/wmem_default", "net/core/wmem_max",
               "net/ipv4/udp_rmem_min", "net/ipv4/udp_wmem_min", "net/ipv4/udp_mem")
    return {
        "recorded_at": datetime.now(timezone.utc).isoformat(),
        "source_revision": revision, "source_dirty": dirty, "binaries": binaries,
        "kernel": platform.uname()._asdict(), "cpu_model": model, "logical_cpus": os.cpu_count(),
        "allowed_cpus": sorted(os.sched_getaffinity(0)), "selected_cpus": cpu_settings,
        "isolated_cpus": read_setting("/sys/devices/system/cpu/isolated"),
        "nohz_full": read_setting("/sys/devices/system/cpu/nohz_full"),
        "cpufreq_boost": read_setting("/sys/devices/system/cpu/cpufreq/boost"),
        "intel_no_turbo": read_setting("/sys/devices/system/cpu/intel_pstate/no_turbo"),
        "kernel_command_line": read_setting("/proc/cmdline"), "load_average": os.getloadavg(),
        "network_namespace": os.readlink("/proc/self/ns/net"), "transport": "IPv4 loopback",
        "loopback_mtu": read_setting("/sys/class/net/lo/mtu"),
        "sysctls": {key.replace("/", "."): read_setting(Path("/proc/sys") / key) for key in sysctls},
        "workload": {key: getattr(args, key) for key in
                     ("count", "length", "rate", "burst", "quiet_ms", "startup_ms",
                      "gateway_port", "receiver_port", "timeout")},
        "requested_runs": args.runs,
    }


def run_metrics(result, args):
    sender = result["sender"]
    receiver = result["receiver"]
    span = receiver["rx_seconds"]
    valid = args.count - receiver["missing"]
    metrics = {
        "tx_submission_pps": sender["submitted"] / sender["tx_seconds"] if sender["tx_seconds"] > 0 else None,
        "rx_observed_pps": receiver["received"] / span if span is not None and span > 0 else None,
        "rx_valid_pps": valid / span if span is not None and span > 0 else None,
        "rx_valid_mbit_s": valid * args.length * 8 / span / 1e6 if span is not None and span > 0 else None,
        "delivery_ratio": valid / args.count,
    }
    for key in ("missing", "duplicates", "out_of_order", "truncated", "corrupted"):
        metrics[key] = receiver[key]
    for role in ("sender", "gateway", "receiver"):
        for key, value in result[role]["loss"].items():
            if key not in ("rcvbuf_bytes", "sndbuf_bytes"):
                metrics[f"{role}.{key}"] = value
    metrics["unattributed_missing"] = result["loss_accounting"]["unattributed_missing"]
    return metrics


def describe_samples(values):
    samples = [value for value in values if value is not None]
    if any(not math.isfinite(value) for value in samples):
        raise ValueError("non-finite benchmark metric")
    return {"samples": len(samples), "unavailable": len(values) - len(samples),
            "median": statistics.median(samples) if samples else None,
            "min": min(samples) if samples else None, "max": max(samples) if samples else None}


def summarize_runs(records):
    completed = [record for record in records if record["status"] == "completed"]
    names = sorted({name for record in completed for name in record["metrics"]})
    return {"attempted": len(records), "completed": len(completed),
            "failed": sum(record["status"] == "failed" for record in records),
            "interrupted": sum(record["status"] == "interrupted" for record in records),
            "statistics": {name: describe_samples([record["metrics"][name] for record in completed])
                           for name in names}}


class BenchmarkRunError(RuntimeError):
    def __init__(self, message, roles):
        super().__init__(message)
        self.roles = roles


def run_once(args):
    """Runs one workload using the CPUs already selected by run_repeated."""
    if args.gateway_port == args.receiver_port:
        raise ValueError("gateway and receiver ports must differ")

    placement = dict(zip(("sender", "gateway", "receiver"), args.cpus))
    binary_dir = Path(args.build_dir) / "tests/benchmarks/gateways"
    pacing = ["-r", str(args.rate), "-B", str(args.burst)]
    quiet = ["-q", str(args.quiet_ms), "-w", str(args.startup_ms)]
    commands = {
        "receiver": [str(binary_dir / "udp_network_gateway_rx_benchmark"),
                     "-n", str(args.count), "-l", str(args.length), "-p", str(args.receiver_port), *quiet, *pacing],
        "gateway": [str(binary_dir / "udp_network_gateway_relay_benchmark"),
                    "-p", str(args.gateway_port), "-P", str(args.receiver_port), *quiet, *pacing],
        "sender": [str(binary_dir / "udp_network_gateway_tx_benchmark"),
                   "-n", str(args.count), "-l", str(args.length), *pacing,
                   "-a", "127.0.0.1", "-p", str(args.gateway_port), "-s", "0"],
    }
    children = {}
    selector = selectors.DefaultSelector()
    deadline = time.monotonic() + args.timeout
    succeeded = False
    failure = None

    def launch(role):
        command = ["taskset", "-c", str(placement[role]), *commands[role]]
        # Pin before exec so worker threads inherit the same CPU.
        process = subprocess.Popen(command, stdout=subprocess.PIPE, stderr=subprocess.PIPE)
        child = {"process": process, "command": command, "stdout": bytearray(), "stderr": bytearray(),
                 "pending": bytearray(), "ready": False}
        children[role] = child
        for stream in ("stdout", "stderr"):
            pipe = getattr(process, stream)
            os.set_blocking(pipe.fileno(), False)
            selector.register(pipe, selectors.EVENT_READ, (role, stream))

    def pump():
        remaining = deadline - time.monotonic()
        if remaining <= 0:
            raise TimeoutError(f"benchmark exceeded {args.timeout:g} seconds")
        for key, _ in selector.select(min(remaining, 0.1)):
            role, stream = key.data
            child = children[role]
            data = os.read(key.fd, 65536)
            if not data:
                selector.unregister(key.fileobj)
                key.fileobj.close()
                continue
            child[stream].extend(data)
            if stream == "stdout":
                child["pending"].extend(data)
                while b"\n" in child["pending"]:
                    line, _, rest = child["pending"].partition(b"\n")
                    child["pending"] = bytearray(rest)
                    if line.rstrip(b"\r") == b"READY":
                        child["ready"] = True
        for role, child in children.items():
            returncode = child["process"].poll()
            if returncode is not None and returncode != 0:
                raise RuntimeError(f"{role} exited with status {returncode}")

    def await_ready(role):
        while not children[role]["ready"]:
            pump()
            child = children[role]
            if child["process"].poll() is not None and not child["ready"]:
                # Drain bytes that became readable together with process exit.
                if any(key.data[0] == role for key in selector.get_map().values()):
                    continue
                raise RuntimeError(f"{role} exited before READY")
        if children[role]["process"].poll() is not None:
            raise RuntimeError(f"{role} exited before the sender started")

    try:
        launch("receiver")
        await_ready("receiver")
        launch("gateway")
        await_ready("gateway")
        if children["receiver"]["process"].poll() is not None:
            raise RuntimeError("receiver exited before the sender started")
        launch("sender")
        while selector.get_map() or any(child["process"].poll() is None for child in children.values()):
            pump()

        results = {}
        for role in ("sender", "gateway", "receiver"):
            child = children[role]
            returncode = child["process"].wait()
            if returncode != 0:
                raise RuntimeError(f"{role} exited with status {returncode}")
            lines = child["stdout"].decode("utf-8", errors="replace").splitlines()
            records = [line[len("RESULT "):] for line in lines if line.startswith("RESULT ")]
            if len(records) != 1:
                raise RuntimeError(f"{role} emitted {len(records)} RESULT records; expected exactly one")
            result = json.loads(records[0])
            if not isinstance(result, dict):
                raise ValueError(f"{role} RESULT must be a JSON object")
            result["process"] = {"pid": child["process"].pid, "command": child["command"]}
            results[role] = result
        results["cpus"] = placement
        results["loss_accounting"] = reconcile_loss(results)
        succeeded = True
        return results
    except (OSError, RuntimeError, ValueError, KeyError, TypeError) as error:
        failure = error
    finally:
        # Stop every child before waiting, so cleanup does not serialize grace periods.
        for child in children.values():
            if child["process"].poll() is None:
                child["process"].terminate()
        cleanup_deadline = time.monotonic() + 1
        for child in children.values():
            process = child["process"]
            try:
                process.wait(timeout=max(0, cleanup_deadline - time.monotonic()))
            except subprocess.TimeoutExpired:
                process.kill()
        for child in children.values():
            child["process"].wait()
        # All writers have exited, so draining the remaining output cannot deadlock.
        for key in list(selector.get_map().values()):
            role, stream = key.data
            pipe = key.fileobj
            os.set_blocking(pipe.fileno(), True)
            children[role][stream].extend(pipe.read())
            selector.unregister(pipe)
            pipe.close()
        selector.close()
        if not succeeded:
            for role, child in children.items():
                print(f"--- {role} (pid {child['process'].pid}, exit {child['process'].returncode}) ---", file=sys.stderr)
                print("command: " + " ".join(child["command"]), file=sys.stderr)
                for stream in ("stdout", "stderr"):
                    print(f"--- {role} {stream} ---", file=sys.stderr)
                    text = child[stream].decode("utf-8", errors="replace")
                    print(text, end="" if text.endswith("\n") else "\n", file=sys.stderr)
    roles = {role: {"pid": child["process"].pid, "command": child["command"],
                    "returncode": child["process"].returncode,
                    "stdout": child["stdout"].decode("utf-8", errors="replace"),
                    "stderr": child["stderr"].decode("utf-8", errors="replace")}
             for role, child in children.items()}
    raise BenchmarkRunError(str(failure), roles) from failure


def run_repeated(args):
    args.cpus = select_cpus(args.cpus)
    report = {"schema_version": 1, "machine": machine_settings(args), "runs": []}
    interrupted = False
    for index in range(1, args.runs + 1):
        try:
            result = run_once(args)
            report["runs"].append({"index": index, "status": "completed", "result": result,
                                   "metrics": run_metrics(result, args)})
        except KeyboardInterrupt:
            report["runs"].append({"index": index, "status": "interrupted"})
            interrupted = True
            break
        except (OSError, RuntimeError, ValueError, KeyError, TypeError) as error:
            report["runs"].append({"index": index, "status": "failed", "error": str(error),
                                   "roles": getattr(error, "roles", {})})
    report["summary"] = summarize_runs(report["runs"])
    return report, 130 if interrupted else int(report["summary"]["failed"] != 0)


def main():
    parser = build_parser()
    args = parser.parse_args()
    try:
        result, status = run_repeated(args)
    except KeyboardInterrupt:
        print("UDP benchmark interrupted", file=sys.stderr)
        return 130
    except (OSError, RuntimeError, ValueError, subprocess.CalledProcessError) as error:
        print(f"UDP benchmark failed: {error}", file=sys.stderr)
        return 1
    encoded = json.dumps(result, allow_nan=False)
    print(encoded)
    if args.output is not None:
        try:
            args.output.write_text(encoded + "\n")
        except OSError as error:
            print(f"Could not save report: {error}", file=sys.stderr)
            return 1
    return status


if __name__ == "__main__":
    sys.exit(main())
