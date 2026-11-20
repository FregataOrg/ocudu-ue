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
    return parser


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


def select_cpus(requested, allowed=None, core=core_identity):
    allowed = os.sched_getaffinity(0) if allowed is None else set(allowed)
    if requested is None:
        cores = set()
        selected = []
        for cpu in sorted(allowed):
            identity = core(cpu)
            if identity not in cores:
                selected.append(cpu)
                cores.add(identity)
            if len(selected) == 3:
                break
    else:
        selected = list(requested)
    if len(selected) != 3 or not set(selected).issubset(allowed):
        raise ValueError("three allowed CPUs on distinct physical cores are required")
    if len({core(cpu) for cpu in selected}) != 3:
        raise ValueError("sender, gateway and receiver must use distinct physical cores, not SMT siblings")
    return tuple(selected)


def select_coordinator(selected, allowed=None, core=core_identity):
    """Returns a spare CPU on a physical core unused by the benchmark roles."""
    allowed = os.sched_getaffinity(0) if allowed is None else set(allowed)
    used = {core(cpu) for cpu in selected}
    for cpu in sorted(allowed - set(selected)):
        try:
            if core(cpu) not in used:
                return cpu
        except ValueError:
            continue
    return None


def pin_coordinator(selected):
    """Keeps the runner off the measured cores when a spare core is available."""
    cpu = select_coordinator(selected)
    if cpu is not None:
        os.sched_setaffinity(0, {cpu})
    return cpu


def _binary_identities(build_dir):
    binaries = {}
    for role, suffix in (("sender", "tx"), ("gateway", "relay"), ("receiver", "rx")):
        path = build_dir / "tests/benchmarks/gateways" / f"udp_network_gateway_{suffix}_benchmark"
        digest = hashlib.sha256()
        with path.open("rb") as binary:
            for block in iter(lambda: binary.read(1024 * 1024), b""):
                digest.update(block)
        binaries[role] = {"path": str(path.resolve()), "sha256": digest.hexdigest()}
    return binaries


def machine_settings(args, allowed_cpus=None):
    """Records source, executable identities, workload and observable machine settings."""
    root = Path(__file__).resolve().parents[3]
    revision = subprocess.run(["git", "-C", str(root), "rev-parse", "HEAD"],
                              capture_output=True, text=True, check=True).stdout.strip()
    dirty = bool(subprocess.run(["git", "-C", str(root), "status", "--porcelain"],
                               capture_output=True, text=True, check=True).stdout)
    cpu_settings = {}
    for cpu in args.cpus:
        base = Path(f"/sys/devices/system/cpu/cpu{cpu}")
        cpu_settings[str(cpu)] = {
            name: read_setting(base / "cpufreq" / name)
            for name in ("scaling_driver", "scaling_governor", "scaling_min_freq", "scaling_max_freq")
        }
    model = next((line.partition(":")[2].strip()
                  for line in (read_setting("/proc/cpuinfo") or "").splitlines()
                  if line.startswith("model name")), None)
    sysctls = ("net/core/rmem_default", "net/core/rmem_max", "net/core/wmem_default", "net/core/wmem_max",
               "net/ipv4/udp_rmem_min", "net/ipv4/udp_wmem_min", "net/ipv4/udp_mem")
    return {
        "recorded_at": datetime.now(timezone.utc).isoformat(),
        "source_revision": revision, "source_dirty": dirty, "binaries": _binary_identities(args.build_dir),
        "kernel": platform.uname()._asdict(), "cpu_model": model,
        "allowed_cpus": sorted(allowed_cpus if allowed_cpus is not None else os.sched_getaffinity(0)),
        "coordinator_cpu": getattr(args, "coordinator_cpu", None),
        "selected_cpus": cpu_settings,
        "isolated_cpus": read_setting("/sys/devices/system/cpu/isolated"),
        "nohz_full": read_setting("/sys/devices/system/cpu/nohz_full"),
        "cpufreq_boost": read_setting("/sys/devices/system/cpu/cpufreq/boost"),
        "intel_no_turbo": read_setting("/sys/devices/system/cpu/intel_pstate/no_turbo"),
        "kernel_command_line": read_setting("/proc/cmdline"),
        "loopback_mtu": read_setting("/sys/class/net/lo/mtu"),
        "sysctls": {key.replace("/", "."): read_setting(Path("/proc/sys") / key) for key in sysctls},
        "workload": {key: getattr(args, key) for key in
                     ("count", "length", "rate", "burst", "quiet_ms", "startup_ms",
                      "gateway_port", "receiver_port", "timeout")},
        "runs": args.runs,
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
    loss_keys = {
        "sender": ("tx_submitted", "tx_sent", "send_queue_dropped",
                   "tx_socket_dropped", "tx_application_dropped"),
        "gateway": ("tx_submitted", "tx_sent", "send_queue_dropped",
                    "tx_socket_dropped", "tx_application_dropped",
                    "rx_delivered", "application_dropped", "kernel_socket_dropped"),
        "receiver": ("rx_delivered", "application_dropped", "kernel_socket_dropped"),
    }
    for role, keys in loss_keys.items():
        for key in keys:
            metrics[f"{role}.{key}"] = result[role]["loss"][key]
    return metrics


def describe_samples(values):
    samples = [value for value in values if value is not None]
    if not samples:
        return None
    if any(not math.isfinite(value) for value in samples):
        raise ValueError("non-finite benchmark metric")
    return {"median": statistics.median(samples), "min": min(samples), "max": max(samples)}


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
            if role != "sender" and result.get("completion") != "quiet":
                completion = result.get("completion") or "missing"
                raise RuntimeError(f"{role} completion was {completion}; expected quiet")
            results[role] = result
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
    allowed_cpus = sorted(os.sched_getaffinity(0))
    args.cpus = select_cpus(args.cpus)
    args.coordinator_cpu = pin_coordinator(args.cpus)
    report = {"machine": machine_settings(args, allowed_cpus), "runs": []}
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
    if _binary_identities(args.build_dir) != report["machine"]["binaries"]:
        raise RuntimeError("benchmark binaries changed during the run")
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
    print(json.dumps(result, allow_nan=False))
    return status


if __name__ == "__main__":
    sys.exit(main())
