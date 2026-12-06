# Runtime and test assets re-audit

PREP-13 inventories the in-tree gNB test assets and their reuse points for the UE. The findings come from source
inspection. See the [code re-audit](code-reaudit.md#downstream-issue-impact) for related FAPI types and test peers.

## 1. ZeroMQ radio

The default `gnb` in `apps/gnb/gnb.cpp` uses the dynamic O-DU. A `ru_sdr` section selects Split 8, with
`device_driver: zmq` selecting the software radio. Use the [development environment overlay][gnb-zmq] with
`configs/gnb_rf_b210_fdd_srsUE.yml` for the single-cell FDD example. The `configs` directory has no standalone
ZeroMQ profile. The schema and translation are in `apps/units/flexible_o_du/split_8/helpers`.

| Setting | Current behavior |
| --- | --- |
| `ru_sdr.device_args` | Comma-separated TCP endpoints. `tx_port` binds and `rx_port` connects. Default is empty. |
| `tx_portN` and `rx_portN` | The translator accepts numbered forms such as `tx_port0`. List order controls mapping. |
| `ru_sdr.srate` | Sample rate in MHz. The SDR default is 61.44 MHz and the FDD example sets 23.04 MHz. |
| `sampling_rate_Hz` | Common radio API rate in Hz. There is no separate ZeroMQ `base_srate` option or resampler. |
| `ru_sdr.tx_gain` and `ru_sdr.rx_gain` | Default 0 dB for ZeroMQ. Accepts finite gains at or below 0 dB. |
| `trx_timeout_ms` and `linger_timeout_ms` | Internal defaults of 10 ms for send/receive and 0 ms for linger. |
| `buffer_size` | Defaults to 614,400 complex samples for conversion and each channel's circular buffer. |

The socket settings and buffer capacity come from `lib/radio/zmq/radio_session_zmq_impl.cpp` and have no YAML override.
The validator in `lib/radio/zmq/radio_config_zmq_validator.cpp` requires a positive normal sample rate, matching nonzero
TX and RX stream counts, at least one channel per stream, TCP channel endpoints and empty stream arguments. It also
requires default clock, sync and wire-format selections, continuous TX, zero power ramping, and normal, nonzero
center frequencies with a zero custom LO. The session enables debug logging only if `args` contains `verbose`.

The SDR configuration imposes additional PHY constraints. The rate must be a multiple of 1.92 MHz and yield an integer
sample count for the PRACH cyclic prefix. The validator also checks that the rate covers the first cell's bandwidth.
The shared rate-derivation helper checks that the DFT size is integral and exceeds the occupied subcarriers. Split 6
uses that helper. Split 8 takes the configured `srate`. See
`apps/units/flexible_o_du/split_8/helpers/ru_sdr_config_helpers.h` and
`apps/units/flexible_o_du/split_8/helpers/ru_sdr_config_validator.cpp`.

### Sample exchange and timing

- Each RX channel connects a `ZMQ_REQ` socket and sends one dummy byte. Each TX channel binds a `ZMQ_REP` socket and
  waits for a request and queued samples before replying. One request is outstanding per RX channel. Replies contain
  raw `cf_t` complex float IQ with no timestamp header, sample count negotiation or fixed message block size. The
  streams convert between `ci16_t` at the baseband gateway and `cf_t` on the wire. The gNB uses a blocking lower-PHY
  profile and slot-sized RX blocks. The request/reply sizes follow the available TX samples and the local RX ring
  assembles caller-sized blocks. See `lib/radio/zmq/radio_zmq_tx_channel.cpp`,
  `lib/radio/zmq/radio_zmq_rx_channel.cpp` and `lib/phy/lower/lower_phy_factory.cpp`.
- `start()` seeds the local sample counters, and `read_current_time()` returns zero. RX returns the timestamp of its
  first sample and advances by the block size. Before reading, RX aligns local TX to the end of that block. It can
  wait up to 100 ms for a channel that has transmitted before, then enqueue zeros to close the gap. TX aligns to
  `md.ts` without that wait, advances its counter by the samples actually queued, and drops a late TX block with a
  `LATE` event. Start-of-burst and end-of-burst metadata have no on-wire signaling. The TX stream consumes only
  `md.ts` and maintains a continuous sample timeline. See `lib/radio/zmq/radio_zmq_rx_stream.cpp` and
  `lib/radio/zmq/radio_zmq_tx_stream.cpp`.
- A missing or slow peer can stall sample progression. The socket receive calls poll with `ZMQ_DONTWAIT`. RX keeps
  polling for a pending reply and waits for samples while the channel runs. Full rings emit overflow events and retry.
  The 10 ms socket timeout does not bound a baseband call, and the 100 ms alignment wait does not bound zero enqueue
  when the TX ring is full. A TX reply send error stops that channel. RX returns zeros when its channel stops. The
  points that wait for samples or a request can log once per second. A disconnected peer can leave an in-flight
  request waiting indefinitely, with no driver-level session reset or timestamp renegotiation.

### UE-side session

Use `include/ocudu/radio/radio_configuration.h`, `include/ocudu/radio/radio_factory.h` and
`include/ocudu/radio/radio_session.h` to describe channels, create a `zmq` session and start it with a consistent sample
origin. Fill each channel's `args` with the endpoint directly. For the FDD example, UE TX binds port 2001 for gNB RX,
and UE RX connects to gNB TX on port 2000. Use the same sample rate and match the gNB downlink and uplink numerology
and channel order. For a 1×1 cell, use one endpoint per direction. Each gNB cell maps to one stream in each direction,
with one socket per antenna channel. UE RX channels correspond to gNB TX channels and UE TX channels to gNB RX
channels. For multiple cells, the gNB translator indexes each direction as `sector_id * cell_antenna_count + port_id`.
That is cell-major when cells use equal antenna counts in that direction. Verify the mapping before using mixed
antenna counts, which can make that formula skip or reuse endpoints.

Build both peers with `ENABLE_ZEROMQ=ON` and a discoverable system `libzmq`. The CMake option defaults to `ON` and the
backend is included only when ZeroMQ is found. The system library is unpinned. [ZeroMQ MPL-2.0 licensing][third-party]

`tests/unittests/radio/zmq/radio_zmq_loopback_test.cpp` and
`tests/unittests/radio/zmq/radio_zmq_validator_test.cpp` cover the radio transport and configuration.

## 2. gNB test mode and dummy PHY

### DU-high test mode

`configs/testmode.yml` is an overlay. It sets `test_mode.test_ue` with `rnti: 0x44`, `nof_ues: 1`, `ri: 1`, `cqi: 15`
and both `pusch_active` and `pdsch_active` enabled. A valid `rnti` enables the mode. The schema also exposes `pmi`,
`i_1_1`, `i_1_3`, `i_2`, `ue_creation_stagger_slots`, `auto_ack_indication_delay` in slots, and the optional
`attach_detach_duration_ms` and `attach_detach_guard_duration_ms` timer settings. The overlay leaves auto-ACK and
attach/detach cycling unset. See `apps/units/flexible_o_du/o_du_high/du_high/du_high_config_cli11_schema.cpp`.

The controller in `lib/du/du_high/test_mode` assigns contiguous C-RNTIs per cell, starting at
`rnti + cell_index * nof_ues`, and injects UL-CCCH at the MAC control interface. The F1-C adapter supplies synthetic CU
responses including RRC Setup, and the MAC adapter injects SetupComplete after contention resolution. PDSCH load
comes from synthetic downlink bearer buffer state and padded MAC PDUs. PUSCH load starts and continues through
injected positive buffer status reports (BSRs).
This path bypasses PRACH and supplies synthetic control and traffic for DU/MAC and scheduler self-testing. Real UE
interop needs the live access, HARQ feedback and control-plane exchanges.

The MAC adapter records scheduled PUCCH and PUSCH grants by slot. It rewrites matching test-UE CRC and UCI from the
PHY or, with `auto_ack_indication_delay` set, generates the indications from grant history and filters incoming test-UE
CRC/UCI. PUSCH CRC is forced to pass. PUCCH formats 0–4 and PUSCH UCI synthesize HARQ feedback and CSI Part 1 as
applicable. PUCCH scheduling requests report undetected, and format 1 with SR and HARQ reports DTX. CSI uses the
scheduled report shape and codebook constraints, with configured CQI, RI and precoder indices. BWP and PUCCH resources
come from the DU's normal cell and UE scheduler configuration and its scheduled grants. The overlay exposes no BWP
selector, and the emulation does not exercise UE BWP selection or switching. See
`lib/du/du_high/test_mode/mac_test_mode_adapter.cpp` and `lib/du/du_high/test_mode/mac_test_mode_helpers.cpp`.

### FAPI dummy PHY

The dynamic gNB's `fapi_dummy` configuration replaces DU-low PHY and RU at the FAPI boundary. It is independent of
DU-high test mode. The schema exposes `clock`, `max_processing_delay_slots`, `ul_indication_delay_slots`,
`clock_cpus` and `clock_pinning`. See
`apps/units/flexible_o_du/split_dynamic/dynamic_o_du_unit_cli11_schema.cpp`.

`include/ocudu/fapi_adaptor/phy_dummy/phy_dummy_fapi_adaptor_config.h` defaults to 30 kHz SCS, one sector,
`realtime`, six slots of `max_processing_delay_slots` and four slots of `ul_indication_delay_slots` (minimum one).
The gNB takes SCS from the first cell and uses one sector per cell. The clock issues `SLOT.indication` for the future
transmission slot. The P7 adaptor emits synthetic PUSCH CRC and padding RX data, PUCCH/PUSCH UCI and SRS indications for
previously scheduled UL slots after the configured delay. The dummy does not detect PRACH or process a waveform.
See `lib/fapi_adaptor/phy_dummy/phy_dummy_fapi_p7_sector_adaptor.cpp`.

- `realtime` seeds the slot from system time once and then follows `steady_clock` with nominal slot duration
  `1000 / 2^mu` microseconds. It catches up on missed ticks and enables late-request detection.
- `free_running` advances as soon as the sectors finish the previous boundary, which requires the last FAPI message
  for each running sector. With no running sectors, boundaries continue at the nominal rate to service start and stop.
  A stalled sector triggers a warning and forced advance after 100 ms. Both modes run on an internal clock executor.
  There is no public clock mode for manual/external stepping. See
  `lib/fapi_adaptor/phy_dummy/phy_dummy_fapi_adaptor_impl.cpp`.

For Phase 1a #41, mirror the slot bookkeeping and delay model with the UE fixture's explicit slot steps and manual
executors. At `UL_TTI.request`, deliver PUSCH grants before air time and track the scheduled PUSCH and PUCCH resources
by absolute slot. Use the scheduled PUCCH resource to cross-check DL HARQ feedback timing. The virtual link carries
UE-generated PRACH, UCI and UL data and turns them into gNB-facing indications. Use the dummy's fabricated results
as a reference for indication shape and timing. [Phase 1a FAPI boundary notes][code-audit]

## 3. Fuzz harness

`tests/fuzz/README.md` covers building, corpus generation, local runs, container use and triage. The harness entry
point is `LLVMFuzzerTestOneInput(const uint8_t*, size_t)`. AFL++ with `afl-clang-fast` and `afl-clang-fast++` is the
primary workflow. Plain `clang` and `clang++` support the same entry point with libFuzzer. Configure a Debug build with
`ENABLE_FUZZTESTS=ON` (default off) and `ENABLE_ASAN=ON`. The harness can build with `BUILD_TESTING=OFF`.
`CMakePresets.json` configures `ue-fuzz` with Clang, ASan and UBSan. Its build preset selects `ue_all`, so a UE
fuzzer also needs a dependency from `ue_all` or an explicit fuzz build target in the job that runs it.

`tests/fuzz/CMakeLists.txt` sets `FUZZ_SANITIZER_FLAGS_COMPILE` and `FUZZ_SANITIZER_FLAGS_LINK` to
`-fsanitize=fuzzer` locally. `ENABLE_ASAN` and `ENABLE_UBSAN` append `,address` and `,undefined`, respectively.
Top-level CMake also applies the requested sanitizers to the project. Under OSS-Fuzz, `LIB_FUZZING_ENGINE` supplies
link flags and external `CXXFLAGS` supply instrumentation. The OSS-Fuzz build leaves the local sanitizer toggles
unset so the comma suffixes are not appended to the external engine flags.

To register #62 (UE RRC downlink), #63 (UE MAC DL-SCH/RAR) or #80 (NAS decoder) under the planned UE fuzz subtree of
`tests/fuzz`, follow the existing per-layer pattern:

1. Wire the subtree into the fuzz CMake hierarchy with `add_subdirectory`. In the layer, use `add_executable`, apply
   `FUZZ_SANITIZER_FLAGS_COMPILE` via `target_compile_options`, and link the libraries under test plus
   `FUZZ_SANITIZER_FLAGS_LINK` via `target_link_libraries`. Add each executable to `add_dependencies(fuzz_targets ...)`.
2. Put `seeds.py` alongside the harnesses. For example, `tests/fuzz/rrc/seeds.py` defines `CORPORA` as a mapping from
   executable name to `(corpus_subdir, {filename: bytes})`. Register it once with `add_fuzz_corpus(<name> seeds.py)`.
   `tests/fuzz/gen_corpus.py` imports each seed module and supports `--out-dir` and `--zip-dir` independently or
   together. `fuzz_targets` depends on `fuzz_corpus`, which writes each registered corpus into the build tree under
   the fuzz binary directory's `corpus` subdirectory when Python is available. `--zip-dir` emits
   `<target>_seed_corpus.zip` for OSS-Fuzz.
3. Add the binary-to-corpus mapping to `tests/fuzz/run_fuzzers.sh` and put the layer's build output directory on
   `PATH` for the container runner. Pick a unique corpus subdirectory and keep the mapping consistent with `CORPORA`.
   Check export tooling that still assumes seed modules sit one directory below the fuzz root when adding nested UE
   layers. Reset state between inputs in stateful harnesses and reuse in-tree message builders for valid scaffolding.

AFL++ takes `-i <corpus> -o <findings> -- <binary> @@`. The README uses `AFL_FAST_CAL=1` to shorten calibration for
the stateful examples. The libFuzzer binary takes the corpus directory as a positional argument. The runner selects
a space-separated `FUZZ_TARGETS` list (all registered targets by default), runs each target
sequentially for `FUZZ_TIMEOUT_EACH` seconds (default 7200), and uses `FUZZ_CORPUS_DIR` and `FUZZ_OUTPUT_DIR`
(defaults `/corpus` and `/findings`). It resumes with `-i -` when a prior `default/queue` or `default/_resume` has
entries. It sets `AFL_NO_UI=1`, `AFL_SKIP_CPUFREQ=1`, `AFL_FORKSRV_INIT_TMOUT=30000` and
`AFL_CRASHING_SEEDS_AS_NEW_CRASH=1`. It writes per-target logs and checks the AFL++ instance's crashes, hangs and stats.
For valid target selections, exit status 0 means no crashes with normal timeout completion, 1 means crashes, and 2
means AFL++ stopped early without recorded crashes. Hangs are logged separately.

`tests/fuzz/Dockerfile` builds an Ubuntu 26.04 dependency image with AFL++, Clang, LLVM and symbolizer, Python, CMake,
Ninja, and Mbed TLS/SCTP/yaml-cpp development libraries. Jobs build the fuzz binaries from the checkout. The runner
tries to set `core_pattern` to `core` and sets `AFL_I_DONT_CARE_ABOUT_MISSING_CRASHES=1` when permission is missing.
The README also documents corpus minimization and crash triage. `tests/fuzz/crash_to_hex.py` converts an artifact into
hex data for a regression test.

The current layers are `tests/fuzz/ofh` (U-plane, eCPRI and VLAN decoders plus a receiver harness), `tests/fuzz/ngap`
(ASN.1 and CU-CP), `tests/fuzz/rrc` (RRC per-UE context and CU-CP), `tests/fuzz/gtpu`, `tests/fuzz/e1ap` and
`tests/fuzz/f1ap` (PDU decoders). `tests/fuzz/rrc/rrc_ue_fuzzer.cpp` exercises the gNB-side RRC context with uplink
messages. It provides scaffolding examples for #62, whose input direction is downlink. There are no UE-side RRC, MAC
or NAS targets registered yet.

## 4. Open5GS container

Use the [development environment](../dev-environment.md#start-open5gs-and-provision-the-subscriber) for core bring-up
and the [test subscriber profile](../test-subscriber.md) for the canonical UE and Open5GS subscriber settings.

| File | Role |
| --- | --- |
| `docker/open5gs/Dockerfile` | Builds Open5GS v2.7.6 by default, with MongoDB, WebUI and container tools. |
| `docker/open5gs/README.md` | Usage and CSV format notes. Its stated default tag predates the Dockerfile. |
| `docker/open5gs/open5gs-5gc.yml` | Config template for MongoDB, core functions, N2/N3 binds and session networks. |
| `docker/open5gs/open5gs.env` | Variables for MongoDB, core and UPF addresses, UE subnet and subscriber input. |
| `docker/open5gs/open5gs_entrypoint.sh` | Renders config, adds interfaces and starts WebUI, MongoDB and 5GC. |
| `docker/open5gs/setup_tun.py` | Creates and addresses `ogstun` and installs nftables masquerade and input rules. |
| `docker/open5gs/add_users.py` | Imports a single inline record or a CSV into MongoDB, updating an existing IMSI. |
| `docker/open5gs/subscriber_db.csv.example` | Legacy sample rows and CSV column descriptions. |
| `docker/open5gs/subscriber_db.csv.example.license` | SPDX sidecar for the example CSV. |
| `docker/docker-compose.yml` | Defines the privileged `5gc` service, bridge, CSV mount and UDR health check. |

The entrypoint waits for MongoDB and runs TUN setup and subscriber import before launching `5gc -c open5gs-5gc.yml`.
The Dockerfile stages the checked-in core configuration as the `.in` template for `envsubst`. `SUBSCRIBER_DB` selects
inline input or a `.csv` path, so the Compose CSV mount is needed for CSV provisioning when the file is not already in
the image. The CSV schema covers name, subscriber identity, key, OP/OPc type and value, AMF, QCI and IP allocation.
The importer supplies the DNN and slice defaults in code. It does not take those fields from the CSV. The container
README and sample rows document mechanics. The UE development and subscriber documents govern the test setup.

Use a Linux host with SCTP and TUN support, privileged container networking, a reachable AMF N2 endpoint and a
reachable UPF N3 endpoint. Verify UDR readiness and the gNB's NG Setup before testing UE registration, a PDU session
and user-plane ping. For #89, use the UE development guide's `UE_IP_BASE` override and readiness checks. The live
SCTP NG Setup evidence tracked in #19 is still a prerequisite according to that guide. UDR readiness checks an
internal listener. The nightly ping needs a separate data-network peer behind the UPF's N6 interface, with return
routing to the UE. [Bring-up and smoke test][gnb-zmq]

## 5. Performance benchmarks

The inventories below give exact source paths. For every entry the CMake executable target is the source's basename
without `.cpp`. Build the desired target with `BUILD_TESTING=ON` and SCTP and Mbed TLS enabled. The benchmark subtree
removes `ASSERTS_ENABLED` and `PARANOID_ASSERTS_ENABLED`. Most targets have short CTest invocations and many use
`include/ocudu/support/benchmark_utils.h` for timing and throughput percentiles. These are performance baselines.
UE correctness and deterministic slot tests need their own assertions and manual timing.

### Phase 0 and Phase 1a

- `tests/benchmarks/pdcp/pdcp_tx_benchmark.cpp`
  Measures TX SDU batches through PDCP, optionally reporting latency in addition to bit rate.
- `tests/benchmarks/pdcp/pdcp_rx_benchmark.cpp`
  Measures RX PDU batches through PDCP, with configurable delivery and crypto workload and the same output metrics.
- `tests/benchmarks/rlc/rlc_am_rx_benchmark.cpp`
  Measures AM PDU receive and SDU reassembly/delivery latency and bit rate.
- `tests/benchmarks/rlc/rlc_am_tx_benchmark.cpp`
  Measures AM PDU generation latency and bit rate after preloading SDUs.
- `tests/benchmarks/rlc/rlc_handle_status_report.cpp`
  Times AM STATUS PDU handling with prepared TX state.
- `tests/benchmarks/rlc/rlc_memory_measurement.cpp`
  Reports process VM and resident memory for batches of RLC instances across modes and directions.
- `tests/benchmarks/du_high/du_high_benchmark.cpp`
  Times complete DU-high slots with simulated UE and PHY peers, selectable UL/DL traffic and RLC UM.
- `tests/benchmarks/scheduler/scheduler_no_ues_benchmark.cpp`
  Times gNB scheduler slots for common signalling with and without a random access stimulus.
- `tests/benchmarks/scheduler/scheduler_multi_ue_benchmark.cpp`
  Times gNB scheduling with multiple UEs and prepared DL buffer/UL BSR load.
- `tests/benchmarks/adt/bounded_bitset_count_benchmark.cpp`
  Compares bit counting across `bounded_bitset` and other representations.
- `tests/benchmarks/adt/bounded_bitset_range_benchmark.cpp`
  Times range queries and operations on `bounded_bitset`, including `any`, `fill` and `slice`.
- `tests/benchmarks/support/worker_pool_benchmark.cpp`
  Measures completed tasks per second across queue policies, worker counts and task durations.

Phase 0 can measure the shared PDCP and RLC entities with the same workloads in UE direction. There is no standalone
security target under the benchmark tree. The PDCP executables vary `-a` across NEA/NIA algorithm numbers, including
an unprotected baseline and integrity-only, ciphering-only and combined protected cases for nonzero algorithms. Use
these to measure PDCP's crypto cost alongside the correctness vectors in `tests/unittests/security`. Phase 1a can
mirror DU-high preparation and per-slot timing or use the scheduler benches for peer capacity. The bitset and worker
tests give component baselines for UE slot-path data and executor choices. The worker test uses wall-clock intervals.

### Phase 2a

- `tests/benchmarks/phy/upper/channel_coding/ldpc/ldpc_encoder_benchmark.cpp`
  Measures LDPC encoding bit throughput across implementation and code configurations.
- `tests/benchmarks/phy/upper/channel_coding/ldpc/ldpc_decoder_benchmark.cpp`
  Measures LDPC decode bit throughput across implementations, code configurations and decoder iteration settings.
- `tests/benchmarks/phy/upper/channel_modulation/modulation_chain_benchmark.cpp`
  Measures mapper, soft demapper and EVM calculator throughput across modulation schemes and lengths.
- `tests/benchmarks/phy/upper/channel_processors/pdsch_processor_benchmark.cpp`
  Measures gNB PDSCH processing time and total/per-thread bit throughput for configurable cell and allocation profiles.
- `tests/benchmarks/phy/upper/channel_processors/pdsch_encoder_hwacc_benchmark.cpp`
  Compares generic and hardware-accelerated PDSCH encoder latency. Target requires `ENABLE_PDSCH_HWACC`.
- `tests/benchmarks/phy/upper/channel_processors/pucch/pucch_processor_benchmark.cpp`
  Measures gNB PUCCH processing time and total/per-thread transmission throughput across profiles.
- `tests/benchmarks/phy/upper/channel_processors/pusch/pusch_processor_benchmark.cpp`
  Measures gNB PUSCH processing time and total/per-thread bit throughput across allocation profiles.
- `tests/benchmarks/phy/upper/channel_processors/pusch/pusch_decoder_hwacc_benchmark.cpp`
  Compares generic and hardware-accelerated PUSCH decoder latency. Target requires `ENABLE_PUSCH_HWACC`.
- `tests/benchmarks/phy/upper/equalization/channel_equalizer_benchmark.cpp`
  Measures ZF and MMSE equalization resource-element throughput across port/layer dimensions.
- `tests/benchmarks/phy/upper/precoding/channel_precoder_benchmark.cpp`
  Measures layer mapping and precoding resource-element throughput with float and 8-bit complex inputs.
- `tests/benchmarks/phy/upper/sequence_generators/pseudo_random_generator_benchmark.cpp`
  Measures sequence generation and XOR application in bits per second.
- `tests/benchmarks/phy/upper/signal_processors/dmrs_pdsch_processor_benchmark.cpp`
  Measures PDSCH DM-RS generation and grid mapping in symbols per second.
- `tests/benchmarks/phy/upper/signal_processors/srs_estimator_benchmark.cpp`
  Measures gNB SRS channel-estimation latency for a synthetic resource grid.
- `tests/benchmarks/ofh/ofh_compression_benchmark.cpp`
  Measures IQ compression and decompression latency and samples per second. Relevant if profiling compressed IQ at
  the split boundary. The UE roadmap defers OFH/eCPRI interoperability.

Use the coding, modulation, grid and signal-processing figures for shared primitives. Mirror the full-channel
workloads for UE DL receive and UL transmit, keeping gNB PDSCH generation and gNB PUSCH/PUCCH reception as test peers.
The hardware accelerator targets are optional comparisons outside the baseline UE phases.

### Phase 2b and transport

- `tests/benchmarks/phy/generic_functions/dft_processor_benchmark.cpp`
  Measures forward and inverse DFT samples per second by size and implementation. Available backends depend on the
  build, with optional FFTW, FFTZ and Highway tests gated in CMake.
- `tests/benchmarks/phy/lower/pdxch_modulator_benchmark.cpp`
  Measures slot grid-to-baseband OFDM latency and sample throughput across sampling rates and antenna topologies.
- `tests/benchmarks/phy/upper/channel_processors/prach_detector_benchmark.cpp`
  Times gNB PRACH detection for preamble configurations. Its input is the PRACH buffer after demodulation.
- `tests/benchmarks/gateways/udp_network_gateway_benchmark.cpp`
  Measures paired UDP gateway submission and reception rates, inter-arrival times and unobserved PDUs.
- `tests/benchmarks/gateways/udp_network_gateway_tx_benchmark.cpp`
  Measures UDP transmit bit and PDU rates against a separate endpoint.
- `tests/benchmarks/gateways/udp_network_gateway_rx_benchmark.cpp`
  Measures UDP receive bit and PDU rates and inter-arrival times from a separate traffic source.

For #128, reuse the DFT baseline and mirror the slot modulator measurement for UE UL grid-to-samples and DL
samples-to-grid. For #129, feed the UE's time-domain PRACH through the gNB demodulator before using the detector as a
peer. Measure waveform generation and slot placement separately from detector latency. For the ZeroMQ radio
integration, use the IQ loopback and report sample progress and missed deadlines across both directions. The UDP
benchmarks are references for N3/user-plane measurements and transport reporting. The tree has no dedicated ZeroMQ
benchmark.

[code-audit]: code-reaudit.md#downstream-issue-impact
[gnb-zmq]: ../dev-environment.md#run-the-gnb-over-zeromq
[third-party]: ../third-party.md
