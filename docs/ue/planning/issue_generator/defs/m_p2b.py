from .common import I

P2B_CTX = """Phase 2b adds the UE Lower PHY under the Upper PHY from Phase 2a and connects to the OCUDU gNB with time-domain
IQ samples over the ZeroMQ radio (Split 8). New here: initial synchronisation, frequency/timing tracking, OFDM
(de)modulation in UE direction, PRACH waveform, uplink timing."""

SYNC_REF = ["srsRAN 4G `lib/src/phy/sync/ssb.c`, `lib/src/phy/sync/pss_nr.c`, `sss_nr.c`, `lib/src/phy/ue/ue_sync_nr.c`, `srsue/src/phy/nr/` (`cell_search.cc`, `slot_sync.cc`, `sync_sa.cc`, `sfn_sync.cc`) - AGPL"]

I("P2B-01", "UE Lower PHY: PSS detection and symbol timing", "feature phy new M 38.211 38.213", "P2A-01",
  s="""Find SS/PBCH blocks in a stream of baseband samples: N_ID(2), coarse timing and coarse frequency offset.""",
  ctx=P2B_CTX,
  plan=[
      "Library `ocudu_ue_phy_lower` (`lib/ue/phy/lower/`). `ue_pss_detector`: time-domain correlation of the received signal against the three PSS sequences (generate with the in-tree `pss_sequence_generator`, OFDM-modulate once to obtain time-domain replicas at the SSB numerology), implemented with FFT-based correlation over blocks (reuse `dft_processor`).",
      "Coarse CFO robustness: correlate with a small set of frequency hypotheses or use segmented (partial) correlation; report peak position (sample index), N_ID(2), peak-to-average metric and coarse CFO.",
      "Search over one SSB period (default 20 ms for initial search); sampling rate decimated to the SSB bandwidth when the carrier is wider (document the filter).",
      "Detection threshold as a tested parameter: false-alarm rate on noise-only input and detection probability versus SNR recorded.",
      "Tests: synthetic signal from the in-tree gNB chain (SSB grid from @P2A-04 -> `ofdm_modulator`) with a random timing offset is found within +/- 1 sample for all three N_ID(2); with CFO up to +/- 10 ppm at 3.5 GHz; at -6 dB SNR detection probability above the recorded bound.",
  ],
  reuse=["`include/ocudu/phy/upper/sequence_generators/pss_sequence_generator.h`", "`include/ocudu/phy/generic_functions/` DFT factories (`lib/phy/generic_functions/`)", "`include/ocudu/phy/lower/modulation/ofdm_modulator.h` (to build replicas and test signals)", "`apps/examples/phy/upper_phy_ssb_example.*`, `radio_ssb.cpp` (in-tree SSB transmit example)"],
  spec=["TS 38.211 §7.4.2.2 (PSS), §7.4.3.1 (time-frequency structure of an SS/PBCH block)", "TS 38.213 §4.1 (cell search, SSB patterns)", "TS 38.101-1 §5.4.3 (synchronization raster: §5.4.3.1 GSCN numbering, §5.4.3.3 entries per band)"],
  ref=SYNC_REF,
  acc=["`ctest -L ue_phy_split8` passes under `ue-asan`."])

I("P2B-02", "UE Lower PHY: SSS detection and physical cell identity", "feature phy new S 38.211", "P2B-01",
  s="""Determine N_ID(1) from the SSS and the PCI, and verify the detection.""",
  ctx=P2B_CTX,
  plan=[
      "After PSS timing and coarse CFO correction: demodulate the SSB symbols (4 OFDM symbols, 240 subcarriers), use the PSS as channel reference for coherent SSS detection, correlate against the 336 SSS sequences for the detected N_ID(2) (in-tree `sss_sequence_generator`), PCI = 3 * N_ID(1) + N_ID(2).",
      "Report correlation metric and SSS-based SS-RSRP; reject weak detections by threshold.",
      "Hand the SSB grid portion to the PBCH receiver (@P2A-07) for confirmation by CRC.",
      "Tests: all 1008 PCIs detected on a clean signal (parametrised subset in PR, full set nightly); correct PCI at -6 dB SNR above the recorded probability; no detection on noise.",
  ],
  reuse=["`include/ocudu/phy/upper/sequence_generators/sss_sequence_generator.h`", "`include/ocudu/phy/lower/modulation/ofdm_demodulator.h`"],
  spec=["TS 38.211 §7.4.2.3 (SSS), §7.4.2.1 (physical-layer cell identities)"],
  ref=SYNC_REF,
  acc=["`ctest -L ue_phy_split8` passes under `ue-asan`."])

I("P2B-03", "UE Lower PHY: carrier frequency offset estimation and correction", "feature phy new M 38.211", "P2B-01",
  s="""Estimate and correct CFO during acquisition and track it afterwards.""",
  ctx=P2B_CTX,
  plan=[
      "Acquisition: fractional CFO from the cyclic prefix correlation and/or the phase difference between PSS and SSS / PBCH DMRS symbols; integer subcarrier offset hypothesis test when the oscillator error can exceed half a subcarrier spacing.",
      "Tracking: per-SSB (and later per-DMRS) residual CFO estimate, filtered by a first-order loop; expose the estimate (`cfo_hz` in `ue_mib_indication`).",
      "Correction: numerically controlled oscillator applied to RX samples before demodulation and, with opposite sign scaled to the UL carrier frequency, to TX samples. Check whether the in-tree `baseband_cfo_processor` (`lib/phy/lower/processors/baseband_cfo_processor.h`) can be reused for the NCO.",
      "Tests: estimation error below 1% of the subcarrier spacing at 10 dB SNR for offsets within +/- 0.5 SCS; tracking of a 0.1 ppm/s drift; UL correction verified by the gNB's CFO-related measurement or by demodulating the UE signal with a reference receiver.",
  ],
  reuse=["`lib/phy/lower/processors/baseband_cfo_processor.h`", "`include/ocudu/phy/lower/processors/lower_phy_cfo_controller.h` (gNB-side controller, for the NCO pattern)"],
  spec=["TS 38.101-1 §6.4.1 (UE frequency error requirement: within +/- 0.1 ppm of the received carrier)"],
  ref=SYNC_REF,
  acc=["`ctest -L ue_phy_split8` passes under `ue-asan`."])

I("P2B-04", "UE Lower PHY: sampling clock offset estimation and timing tracking", "feature phy new M", "P2B-03",
  s="""Keep symbol timing aligned over time in the presence of sampling frequency offset between gNB and UE.""",
  ctx=P2B_CTX,
  plan=[
      "Timing error detector from successive SSB peak positions (and optionally the slope of the phase across subcarriers of DMRS); loop filter producing an integer sample advance/retard command and a fractional estimate.",
      "Correction by dropping/repeating one sample at symbol boundaries (inside the cyclic prefix) or by adjusting the RX window start; with a common reference oscillator assumption, SFO is derived from CFO (same ppm) as a prior.",
      "RX timing changes must be mirrored in the UL transmit timing reference (TS 38.133 §7.1.2.1 limits on adjustment rate are recorded and respected as a configuration).",
      "ZMQ has no clock offset, so tests inject SFO by resampling a recorded signal (polyphase resampler in the test utilities).",
      "Tests: with +/- 5 ppm SFO the timing error stays within a fraction of the CP for 10 s of signal and PBCH/PDSCH decoding continues; with 0 ppm the loop does not jitter.",
  ],
  spec=["TS 38.133 §7.1 (UE transmit timing), §7.1.2.1 (gradual timing adjustment)", "TS 38.211 §5.3.1 (CP lengths)"],
  ref=SYNC_REF,
  acc=["`ctest -L ue_phy_split8` passes under `ue-asan`."])

I("P2B-05", "UE Lower PHY: frame synchronisation (SFN, half-frame, SSB index) and cell search procedure", "feature phy new M 38.213", "P2B-02 P2A-07",
  s="""Combine detection steps into the cell search procedure and establish slot/frame timing.""",
  ctx=P2B_CTX,
  plan=[
      "`ue_cell_searcher`: PSS (@P2B-01) -> SSS (@P2B-02) -> CFO (@P2B-03) -> PBCH decode (@P2A-07). From SSB index, half-frame bit, SFN and the SSB pattern (case A/B/C by band and SCS, `include/ocudu/ran/ssb/ssb_mapping.h`, `band_helper.h`) compute the sample position of the frame boundary and start the slot clock (`on_slot_indication`).",
      "k_SSB and offsetToPointA handling to locate the carrier grid relative to the SSB; GSCN/ARFCN scan list from configuration (single frequency for the MVP).",
      "Implements `start_cell_search` semantics from @P1A-01: results or failure after a timeout; multiple detected cells sorted by RSRP.",
      "State machine: SEARCHING -> SYNCED (tracking loops active, slot indications running) -> LOST (no SSB for N periods; report out-of-sync, restart search on request).",
      "Tests: from a random start in a recorded/synthesised gNB signal the frame boundary is found within the CP tolerance and the first slot indication carries the right SFN/slot; loss and re-acquisition.",
  ],
  reuse=["`include/ocudu/ran/ssb/ssb_mapping.h`, `ssb_properties.h`, `ssb_gscn.h`", "`include/ocudu/ran/band_helper.h`"],
  spec=["TS 38.213 §4.1 (SS/PBCH block candidates, half-frame timing)", "TS 38.211 §7.4.3.1 (k_SSB)", "TS 38.331 §6.2.2 (MIB fields used)"],
  ref=SYNC_REF,
  acc=["`ctest -L ue_phy_split8` passes under `ue-asan`."])

I("P2B-06", "UE Lower PHY: OFDM demodulation (DL) and modulation (UL)", "feature phy adapt M 38.211", "P2A-01",
  s="""Convert between baseband samples and resource grids in UE direction, connecting to the Split 7.2x interface of the Upper PHY.""",
  ctx=P2B_CTX + """
The gNB lower PHY (`lib/phy/lower/`) modulates downlink and demodulates uplink. The underlying `ofdm_modulator` and
`ofdm_demodulator` are direction-agnostic; the processors around them are not.""",
  plan=[
      "`ue_lower_phy` implements `ue_split72_gateway` (UL grids in) and drives `ue_split72_notifier` (DL grids out). RX path: sample stream aligned by the synchroniser -> CP removal + FFT per symbol with the in-tree `ofdm_demodulator` (including the phase compensation term for the DL carrier frequency) -> resource grid per slot. TX path: UL grid -> `ofdm_modulator` (UL carrier frequency phase compensation) -> samples scheduled at the UL slot timing.",
      "Evaluate reusing the gNB `lower_phy` factory with DL/UL roles swapped versus composing modulators directly; record the decision. Carrier configuration (bandwidth, SCS, CP, DFT size, sampling rate) from `ue_cell_common_config`.",
      "Buffering between the radio thread and slot processing as in the gNB baseband processor (`lib/phy/lower/lower_phy_baseband_processor.*`).",
      "TDD: only demodulate DL/flexible symbols, only transmit in UL symbols; zero samples otherwise.",
      "Tests: loopback `ofdm_modulator` (gNB DL config) -> UE RX gives the original grid (EVM near zero); UE TX -> gNB `ofdm_demodulator` gives the UL grid; 15 and 30 kHz, 10 and 20 MHz.",
  ],
  reuse=["`include/ocudu/phy/lower/modulation/*.h`", "`lib/phy/lower/lower_phy_baseband_processor.*`, `lib/phy/lower/processors/*`", "`include/ocudu/phy/lower/sampling_rate.h`"],
  spec=["TS 38.211 §5.3.1 (OFDM baseband signal generation), §5.4 (modulation and upconversion, phase term)"],
  ref=SYNC_REF,
  acc=["`ctest -L ue_phy_split8` passes under `ue-asan`."])

I("P2B-07", "UE Lower PHY: PRACH time-domain waveform", "feature phy new M 38.211", "P2B-06",
  s="""Generate the PRACH time-domain signal and place it in the uplink stream.""",
  ctx=P2B_CTX + """
The tree has `ofdm_prach_demodulator` (gNB receive side) and `prach_generator` (frequency-domain sequence), but no PRACH
OFDM modulator.""",
  plan=[
      "`ue_prach_modulator`: from the frequency-domain sequence (@P2A-15) produce the time-domain preamble for each format: PRACH subcarrier spacing (1.25, 5, 15, 30 kHz), sequence repetitions, CP length N_CP^RA, guard, frequency position (msg1-FrequencyStart, k-bar offsets) relative to the UL carrier, per TS 38.211 §5.3.2.",
      "Scheduling: start sample of the occasion from `prach_time_mapping.h` / `prach_configuration.h`; the preamble is transmitted with N_TA = 0 plus N_TA,offset.",
      "Power scaling hook (target power from MAC; real power control in @P3-04).",
      "Tests: gNB `ofdm_prach_demodulator` + `prach_detector` detect the preamble index with a timing estimate near zero for formats 0 and B4/A1 at 15/30 kHz; with an artificial delay the detector's timing advance estimate matches the delay.",
  ],
  reuse=["`include/ocudu/phy/lower/modulation/ofdm_prach_demodulator.h` (receiver mirror defining the time-frequency structure)", "`include/ocudu/ran/prach/prach_preamble_information.h`, `prach_time_mapping.h`, `prach_frequency_mapping.h`", "`tests/unittests/phy/upper/channel_processors/prach/` (detector test setups)"],
  spec=["TS 38.211 §5.3.2 (OFDM baseband signal generation for PRACH), §6.3.3"],
  ref=["srsRAN 4G `lib/src/phy/phch/prach.c`, `srsue/src/phy/prach.cc` - AGPL"],
  acc=["`ctest -L ue_phy_split8` passes under `ue-asan`."])

I("P2B-08", "Radio integration: ZeroMQ session, uplink timing and timing advance", "feature phy rf adapt L 38.211 38.213", "P2B-06",
  s="""Connect the UE Lower PHY to the in-tree radio abstraction and transmit uplink with correct timing.""",
  ctx=P2B_CTX,
  plan=[
      "Open a radio session through the in-tree radio factory (`lib/radio/`, ZMQ driver) from UE configuration (device args, TX/RX ports, sample rate, frequencies); RX streaming thread feeds the synchroniser; TX thread sends samples with timestamps.",
      "UL timing: transmit UL frame i at (N_TA + N_TA,offset) * T_c before the corresponding DL frame as received (`include/ocudu/ran/n_ta_offset.h`); apply `set_timing_advance` commands per TS 38.213 §4.2, which has two cases: (a) the 12-bit absolute TA in the RAR (TS 38.321 §6.2.3) sets N_TA for the Msg3 PUSCH scheduled by the RAR UL grant, whose timing follows TS 38.213 §8.3 - the n + k + 1 rule does not apply to it; (b) a 6-bit relative TA MAC CE (TS 38.321 §6.1.3.4) applies from the beginning of uplink slot n + k + 1, with slot n and k as defined in §4.2 (k from N_T,1, N_T,2 and N_TA,max of UE processing capability 1; the K_offset term is 0 for terrestrial cells). The formula for k is an equation that does not survive the text extraction; read it in the PDF.",
      "TX/RX sample-time alignment using radio timestamps; handle the ZMQ request/reply flow control so neither side stalls; late/underflow events counted and logged.",
      "Extend the UE application (@P1B-16): `UE_PHY_BACKEND=SPLIT8_ZMQ` builds `oue` with the real PHY; YAML section `rf` (device_driver, device_args, srate, tx/rx gain, dl_arfcn, band).",
      "Example configs: `configs/ue_zmq.yml` and the matching gNB ZMQ config.",
      "Tests: loopback test with two radio sessions over ZMQ in one process (gNB lower PHY example from `apps/examples/phy/` <-> UE lower PHY): SSB found, UL symbol received at the expected timing within the CP after applying a TA of N steps. Unit tests with a manual slot clock: (a) the RAR TA is in effect for the Msg3 transmission and not before; (b) a TA MAC CE changes the UL timing exactly from slot n + k + 1 (not one slot earlier or later), for each numerology the UE supports.",
  ],
  reuse=["`include/ocudu/radio/*`, `lib/radio/zmq/*`", "`include/ocudu/gateways/baseband/*`", "`apps/examples/phy/lower_phy_example_factory.*`, `radio_ssb.cpp`", "`include/ocudu/ran/n_ta_offset.h`, `phy_time_unit.h`"],
  spec=["TS 38.211 §4.3.1 (frame structure, uplink-downlink timing)", "TS 38.213 §4.2 (transmission timing adjustments), §8.3 (PUSCH scheduled by RAR UL grant)", "TS 38.321 §6.1.3.4 (Timing Advance Command MAC CE), §6.2.3 (MAC RAR)", "TS 38.133 §7.1, §7.3"],
  ref=SYNC_REF,
  acc=["`ctest -L ue_phy_split8` passes; `oue --check-config configs/ue_zmq.yml` exits 0."])

I("P2B-09", "Build: single-backend selection, `final` classes and ThinLTO release configuration", "infra build phy M", "PREP-05",
  s="""Provide the release build that removes the cost of the abstract split interfaces.""",
  plan=[
      "CMake cache variable `UE_PHY_BACKEND` (values from @P2A-02) selecting exactly one L1 implementation to link into `oue`; development builds may link all.",
      "Preset `ue-release-lto`: clang, `-flto=thin`, `-fuse-ld=lld` (the tree has a `LINKER` cache variable), `-fvisibility=hidden`, `-fwhole-program-vtables` (requires LTO and hidden visibility; verify it is compatible with the way OCUDU libraries are linked and with `ENABLE_EXPORT=OFF`).",
      "Mark concrete backend classes `final` (virtual L1 UE endpoint, upper PHY, lower PHY, channel bridges) and add a CI lint (script) that fails if a class implementing `ue_l1_gateway`, `ue_split72_gateway` or the notifiers is not `final`.",
      "Evidence of devirtualisation: micro-benchmark calling `on_slot_indication` through the interface, compared between `ue-release` and `ue-release-lto`; attach numbers and, for one call site, the disassembly showing the direct call.",
      "Do not change default flags of non-UE targets.",
  ],
  acc=["`ue-release-lto` builds `oue` and passes `ctest -L ue`; benchmark numbers recorded in the PR."])

I("P2B-10", "Synchronisation robustness tests (low SNR, large CFO, SFO, multipath)", "test phy S 38.133", "P2B-05",
  s="""Characterise and gate the acquisition performance.""",
  ctx=P2B_CTX,
  plan=[
      "Test signal generator: gNB SSB/PBCH + SIB1 waveform through a time-domain channel with configurable SNR, CFO, SFO (resampling), delay profile and random start offset (seeded).",
      "Metrics over N trials per point: detection probability, false PCI rate, time to MIB, residual CFO/timing error.",
      "PR gate (label `ue_phy_split8`, under 15 s): fixed seeds; at SNR 0 dB, CFO +/- 5 ppm at 3.5 GHz, MIB decoded in 100% of 20 trials after CFO/SFO correction; at -6 dB above the recorded bound.",
      "Nightly: full grids with CSV artifacts; compare against the cell identification conditions of TS 38.133 as a reference (SSB Es/Iot >= -6 dB).",
  ],
  spec=["TS 38.133 §9.2.5.1 (intra-frequency cell identification), Annex B (side conditions)", "TS 38.101-1 §6.4.1"],
  acc=["PR gate passes under `ue-asan`; nightly publishes the curves."])

I("P2B-11", "Self-hosted runner for real-time and ZMQ jobs", "infra ci S", "PREP-09",
  s="""Provide a CI machine with stable timing for real-time E2E runs and deadline measurements.""",
  plan=[
      "Document the requirements in `docs/ue/ci-runners.md`: dedicated x86-64 host, at least 8 cores, isolated cores for RT threads, performance governor, Docker with `NET_ADMIN`, labels `self-hosted, ue-rt`.",
      "Runner registration steps for the maintainer (tokens are never committed); security note: self-hosted runners must not run workflows from forks (restrict to `schedule`, `workflow_dispatch` and pushes to `main`).",
      "Workflow `ue_rt.yml` skeleton using `runs-on: [self-hosted, ue-rt]` with a trivial job that reports CPU model, kernel and a cyclictest-like latency sample.",
      "Fallback: if no runner is registered, the jobs are skipped with a visible notice rather than failing.",
  ],
  acc=["Document merged; after the maintainer registers a runner, manual dispatch of `ue_rt.yml` succeeds on it."])

I("P2B-12", "E2E over ZeroMQ: initial sync to ping and iperf3 against OCUDU gNB and Open5GS", "test phy rf mac nas L open5gs", "P2B-08 P2A-21 P2B-11 P2B-05 P2B-07",
  s="""The Phase 2b goal: two separate processes, UE and gNB, connected by IQ samples.""",
  ctx=P2B_CTX,
  plan=[
      "Compose setup `docker/ue/zmq/`: Open5GS (as in @P1B-23), `gnb` with ZMQ radio and the matching cell config, `oue` with `configs/ue_zmq.yml` in its own network namespace with `NET_ADMIN`.",
      "Optional channel process between the two ZMQ links adding AWGN (reuse the time-domain channel from @P2B-10 as a small broker executable) - required for the AWGN criterion.",
      "Script: start core, gNB, UE; wait for registration and `ue0`; `ping -I ue0 -c 100` (0% loss, ideal link); `iperf3` UDP 10 Mbit/s and TCP in both directions for 60 s; repeat ping with AWGN at an SNR giving a few percent BLER (loss 0% thanks to HARQ/RLC).",
      "Collect logs, PCAP, metrics; run nightly on the self-hosted runner (`ue_rt.yml`).",
      "Stability criterion: 10 consecutive nightly-style runs pass (run the job with a repeat count once before closing).",
  ],
  reuse=["`docker/open5gs/*`, `docker/docker-compose.yml`", "gNB ZMQ configuration documented in @PREP-13"],
  acc=["Nightly job passes; artifacts show 0% ping loss and iperf3 results."])

I("P2B-13", "Slot deadline instrumentation and real-time verification", "test phy mac ci M", "P2B-12 P2B-09",
  s="""Measure UE slot processing time and prove the 0.5 ms slot budget is met in the ThinLTO build.""",
  plan=[
      "Instrumentation (compile-time optional): per-slot timestamps for RX sample arrival, DL grid ready, PDCCH decode done, PDSCH decode done, UL grid ready, TX samples handed to the radio; histogram and maximum reported in metrics; a 'late' counter when UL samples miss their transmit time or HARQ-ACK is not ready by its slot.",
      "Thread configuration for RT: priorities and CPU affinities from configuration (reuse `apps/services/worker_manager` mechanisms).",
      "Test on the self-hosted runner with `ue-release-lto`: the @P2B-12 scenario with 30 kHz SCS and sustained DL+UL traffic for 5 minutes; criteria: zero late slots, zero radio underflows/late packets; publish the histogram.",
      "RTSan build of the PHY slot path: `ctest -L ue_rtsan` extended with PHY slot tests; zero violations.",
  ],
  acc=["Nightly RT job passes with zero deadline misses; RTSan PR gate passes including PHY tests."])

I("P2B-14", "Split 8 symmetry verification", "test docs phy S", "P2B-12",
  s="""Check the implementation against the split symmetry document and close the gaps.""",
  ctx="""Reference: `docs/ue/design/split-symmetry.md` (@P2A-02).""",
  plan=[
      "For each split (6, 7.2x, 8) run the same E2E ping scenario with the corresponding `UE_PHY_BACKEND` and confirm that only the backend factory differs (diff of linked UE object files above L1 is empty; record the method).",
      "Verify that the UE Lower PHY <-> Upper PHY boundary is exactly `ue_split72_gateway`/`notifier` (no side channels): build the Lower PHY against a stub Upper PHY and the Upper PHY against the virtual RU without source changes.",
      "Update the document with the as-built class names and any deviations; file issues for deviations that should be fixed.",
  ],
  acc=["Updated document merged; three backends pass the same E2E scenario in nightly CI."])

I("P2B-15", "Phase 2b exit review", "docs test S", "P2B-10 P2B-12 P2B-13 P2B-14",
  s="""Confirm Phase 2b exit criteria.""",
  plan=[
      "Criteria: stable initial sync -> RACH -> PDU session -> ping/iperf3 over ZMQ including AWGN; MIB decoding 100% after CFO/SFO correction at the gate conditions; ThinLTO build meets the 0.5 ms slot deadline with zero misses; RTSan clean.",
      "Write `docs/ue/reports/phase2b.md` with sync performance curves, per-stage timing histograms, throughput, known limitations before real RF (AGC, gain settings, oscillator accuracy, TDD switching time).",
  ],
  acc=["Report merged; maintainer closes the milestone."])
