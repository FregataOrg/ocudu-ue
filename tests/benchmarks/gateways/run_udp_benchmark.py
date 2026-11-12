#!/usr/bin/env python3

# SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
# SPDX-License-Identifier: BSD-3-Clause-Open-MPI

"""Runs the UDP sender, forwarding gateway and receiver on distinct CPUs."""

import argparse
import json
import math
import os
import selectors
import subprocess
import sys
import time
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
    """Returns the single-run command-line parser."""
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


def run_once(args):
    """Runs one workload using the CPUs already selected by main."""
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


def main():
    parser = build_parser()
    args = parser.parse_args()
    try:
        args.cpus = select_cpus(args.cpus)
        result = run_once(args)
    except KeyboardInterrupt:
        print("UDP benchmark interrupted", file=sys.stderr)
        return 130
    except (OSError, RuntimeError, ValueError) as error:
        print(f"UDP benchmark failed: {error}", file=sys.stderr)
        return 1
    print(json.dumps(result))
    return 0


if __name__ == "__main__":
    sys.exit(main())
