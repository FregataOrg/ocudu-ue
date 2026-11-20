# UDP gateway benchmarks

Requires Linux, Python 3 and `taskset`.

```sh
cmake --build build --target udp_network_gateway_benchmark udp_network_gateway_tx_benchmark \
  udp_network_gateway_rx_benchmark udp_network_gateway_relay_benchmark udp_network_gateway_benchmark_test
python3 tests/benchmarks/gateways/run_udp_benchmark.py \
  --runs 3 --count 10000 --length 1400 --rate 10000 --burst 10
```

The runner starts sender → gateway → receiver as separate processes on three physical cores. It chooses allowed cores
automatically; `--cpus sender,gateway,receiver` overrides them. When a spare physical core is allowed, the runner pins
itself there and records it as `machine.coordinator_cpu`; otherwise it remains unpinned. Pinning does not reserve cores
or prevent other host activity.

Each run uses fresh processes and sockets. JSON contains individual results, median/min/max and machine settings. Failed
runs, including gateway or receiver startup timeouts, are retained but excluded from statistics. Do not rebuild the
benchmarks while the runner is active: it rejects the report if the executable identities differ at the end.

## Payload and completion

Packets carry IDs and checksums. Lengths of 20–9100 bytes include the 20-byte header. Use the benchmark sender, not
iperf; manual sender/receiver runs need matching `-n` and `-l`. Receivers report missing, duplicate, reordered,
truncated and corrupt packets. Payload verification supports up to 100 million packet IDs.

Reception ends after `-q` milliseconds of quiet (default 100), not at the expected packet count. `-w` sets the
no-traffic startup timeout (default 5000 ms). For manual runs, give receivers the sender's `-r` rate and `-B` burst size
so paced gaps do not end reception early.

## Loss counters

- `send_queue_dropped`: submissions that never reached the TX consumer.
- `tx_socket_dropped` / `kernel_socket_dropped`: TX syscall rejections / per-socket Linux RX drops.
- `tx_application_dropped` / `application_dropped`: application rejection before TX / after RX.

Kernel drops are a wrapping 32-bit count, not NIC/network-loss measurements. Rates use the receive observation span, not
latency.

## Tests

```sh
build/tests/unittests/gateways/udp_network_gateway_benchmark_test
python3 tests/unittests/gateways/udp_benchmark_runner_test.py
```
