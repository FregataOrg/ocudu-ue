from .common import I

P2A_CTX = """Phase 2a replaces the virtual L1 by a real UE Upper PHY connected to the gNB Upper PHY in the frequency domain
(resource grids per slot), so demodulation and decoding are verified without time/frequency synchronisation effects.
MAC and above are unchanged: the UE PHY implements the same `ue_l1_gateway` / `ue_l1_notifier`."""

PHY_REF = ["srsRAN 4G `lib/src/phy/phch/` (`pbch_nr.c`, `pdcch_nr.c`, `dci_nr.c`, `pdsch_nr.c`, `pusch_nr.c`, `pucch_nr.c`, `uci_nr.c`, `ra_nr.c`, `sch_nr.c`), `lib/src/phy/ch_estimation/` (`dmrs_pdcch.c`, `dmrs_sch.c`, `dmrs_pucch.c`), `lib/src/phy/ue/` (`ue_dl_nr.c`, `ue_ul_nr.c`) and `srsue/src/phy/nr/` (`cc_worker.cc`, `sf_worker.cc`) - AGPL"]

I("P2A-01", "Design: Split 7.2x UE boundary and gNB-side hook (virtual RU)", "docs phy l1-l2-if new M", "P1B-24", design=True,
  s="""Finalize `ue_split72_gateway` / `ue_split72_notifier` and decide how the UE attaches to the gNB at the frequency-domain boundary.""",
  ctx=P2A_CTX + """
On the gNB the matching boundary is the radio unit interface (`include/ocudu/ru/`): the upper PHY hands DL grids to
`ru_downlink_plane_handler::handle_dl_data(resource_grid_context, shared_resource_grid)`, requests UL grids with
`ru_uplink_plane_handler::handle_new_uplink_slot` and PRACH buffers with `handle_prach_occasion`, and receives symbols
through `ru_uplink_plane_rx_symbol_notifier`; timing comes from `ru_timing_notifier`. `lib/ru/dummy/` is a minimal RU.""",
  plan=[
      "Write `docs/ue/design/split72-interface.md` and the header `include/ocudu/ue/phy/ue_split72_interface.h` based on the draft (§5 of the L1/L2 interface draft).",
      "gNB-side hook: a 'virtual RU' implementing the RU interfaces (modelled on `lib/ru/dummy/`) that forwards DL grids to the UE and fills requested UL grids and PRACH buffers from UE transmissions. Decide where it lives (`lib/ue/virtual_ru/`).",
      "PRACH at this boundary: the gNB expects a `prach_buffer` with the frequency-domain PRACH sequence for the occasion; define the UE-side request carrying the generated sequence (replace the draft's `is_prach_occasion` flag).",
      "Timing: who owns the slot clock (the virtual RU, with manual and real-time modes as in @P1A-04); DL grid of slot n is delivered to the UE at air time n; UL grid for slot n must be provided before the gNB reads it; symbol-wise vs slot-wise delivery (the gNB notifier is per symbol).",
      "Grid ownership and lifetime (`shared_resource_grid` reference counting), number of ports (1x1 now, do not preclude more).",
      "`grid_memory_domain`: keep only `host_cpu` in v1; GPU/FPGA domains are deferred until the maintainer opens the offload discussion.",
      "Noise variance / channel side information passed from the channel model to tests only; the UE estimates noise itself.",
  ],
  reuse=["`include/ocudu/ru/*.h`, `lib/ru/dummy/*`", "`include/ocudu/phy/support/resource_grid*.h`, `shared_resource_grid.h`, `prach_buffer.h`", "`tests/unittests/phy/lower/processors/downlink/downlink_processor_test_doubles.h` (grid capture spy pattern)"],
  spec=["O-RAN WG4 CUS specification (lower-layer split 7-2x, reference for the boundary definition)", "TS 38.211 §5.3 (OFDM baseband signal generation, to define what is on each side)"],
  acc=["Design note and header merged after maintainer review."])

I("P2A-02", "Design: gNB/UE split symmetry for Split 6, 7.2x and 8", "docs phy l1-l2-if S scf-fapi", "P1B-24", design=True,
  s="""Document, in one place, how each UE boundary mirrors the gNB boundary so that the same UE can be attached at any split.""",
  ctx="""Decision from planning: making the gNB and UE boundaries symmetric is part of Phase 2. Split 6 symmetry exists since
Phase 1 (virtual L1 at FAPI). This document is the reference that @P2B-14 verifies.""",
  plan=[
      "Write `docs/ue/design/split-symmetry.md` with one table per split: gNB interface (file, class, direction), UE interface, the bridge component between them (virtual L1, virtual RU + frequency-domain channel, ZMQ/UHD radio), the data unit exchanged, the clock owner, and which UE components are active.",
      "Define the build/runtime selection: CMake option `UE_PHY_BACKEND` values (`VIRTUAL_L1`, `SPLIT72_CPU`, `SPLIT8_ZMQ`, `SPLIT8_UHD`) and the factory that returns the `ue_l1_gateway` implementation.",
      "State the invariant: MAC and above are byte-for-byte the same code in all backends; list the tests that must pass unchanged on each backend (the E2E ping scenario).",
      "List what is explicitly not covered now: OFH/eCPRI transport interop with third-party RAN, GPU/FPGA fused backends.",
  ],
  acc=["Document merged; `UE_PHY_BACKEND` values agreed."])

I("P2A-03", "Frequency-domain virtual channel (AWGN, TDL) and virtual RU", "feature test phy new M 38.101-4", "P2A-01",
  s="""Implement the bridge between gNB and UE resource grids with a seeded channel model.""",
  ctx=P2A_CTX,
  plan=[
      "`virtual_ru` (per @P2A-01): implements the gNB RU interfaces; slot clock with manual / real-time modes; forwards DL grids to the UE-side `ue_split72_notifier`; assembles UL grids and PRACH buffers from `ue_split72_gateway` requests (zeros when the UE sends nothing).",
      "`fd_channel`: per-RE processing applied in both directions: ideal; AWGN at a configured SNR (seeded complex normal generator); frequency-selective fading from a tapped delay line profile (TDL-A/B/C with configurable delay spread) converted to per-subcarrier coefficients, block-fading per slot with optional Doppler; fixed phase/timing offset as a linear phase ramp.",
      "Reuse or adapt the model in `tests/integrationtests/phy/upper/channel_processors/pxsch_bler_test_channel_emulator.*` (same license) rather than writing a second one; move shared parts to a test-support library.",
      "Unit tests: ideal channel is the identity; measured SNR within 0.2 dB of the configured value over many REs; same seed gives the same output; TDL frequency response has the expected coherence bandwidth order of magnitude.",
  ],
  reuse=["`tests/integrationtests/phy/upper/channel_processors/pxsch_bler_test_channel_emulator.*`", "`lib/ru/dummy/*`", "`tests/unittests/support/complex_normal_random_test.cpp` (in-tree generator)"],
  spec=["TS 38.101-4 Annex B (propagation conditions)", "TS 38.901 §7.7.2 (TDL models)"],
  acc=["`ctest -L ue_phy_split72` passes under `ue-asan`."])

I("P2A-04", "Test vector tool: dump gNB PHY resource grids and payloads", "test phy new M", "P2A-01 PREP-12",
  s="""Generate UE receiver test vectors from the in-tree gNB transmitter, and gNB-receiver expectations for UE transmitter tests.""",
  ctx=P2A_CTX + """
`file_vector<T>` (`include/ocudu/support/file_vector.h`) reads/writes flat typed binary files (`cf_t`, LLRs, bytes).""",
  plan=[
      "Tool `ue_phy_vector_gen` (`tests/utils/ue/` or as decided in @PREP-12): runs the gNB channel processors (`ssb_processor`, `pdcch_processor`, `pdsch_processor`) on a resource grid for a list of configurations and writes: the grid (`file_vector<cf_t>`), the transmitted payload/DCI bits, and a JSON/YAML sidecar with every parameter needed to decode (PCI, SSB index, CORESET/search space, RNTI, MCS, allocation, DMRS config, rv, TBS).",
      "Configuration sets: SSB for several PCIs and SSB indices; PDCCH for aggregation levels 1 to 16 with DCI 1_0/0_0 sizes; PDSCH for QPSK to 256QAM, several allocations and base graphs, all RVs.",
      "Storage decision from @PREP-12: small vectors generated at test time (preferred, no binary files in git); only if generation is too slow, store compressed vectors under the agreed mechanism.",
      "Provide a loader for tests (`ue_phy_vector_reader`).",
      "Test of the tool: a vector decoded by a trivial reference path (for SSB: read back PSS/SSS RE positions) matches the sidecar.",
  ],
  reuse=["`include/ocudu/phy/upper/channel_processors/ssb/`, `pdcch/`, `pdsch/` factories", "`include/ocudu/support/file_vector.h`", "`tests/unittests/phy/upper/channel_processors/*/…_unittest.cpp` (how processors are instantiated)"],
  acc=["Vectors for all configuration sets are produced during the build or test run; `ctest -L ue_phy_split72` passes."])

I("P2A-05", "Independent vector generator in Python/NumPy (no MATLAB)", "test phy new M 38.211 38.212", "PREP-12",
  s="""Provide a second, independent source of reference signals so that UE receivers are not validated only against the gNB code they share primitives with.""",
  plan=[
      "`tests/utils/ue/pyvec/` with pinned dependencies (`requirements.txt`: NumPy; Sionna only if its license and CI footprint are acceptable - decide in the PR and record in `docs/ue/third-party.md`).",
      "Implement from the specification, independently of the C++ code: PSS/SSS sequences, PBCH DMRS, PBCH payload generation/scrambling/polar encoding/rate matching/mapping for an SSB grid; optionally PDCCH (polar) for one CORESET. Write grids with `ndarray.astype(np.complex64).tofile()` plus the same sidecar format as @P2A-04.",
      "PDSCH: either generate at least one fixed PDSCH slot independently (one layer, QPSK, LDPC base graph 2 with a small TBS: TB CRC and code block segmentation per TS 38.212 §7.2, LDPC encoding and rate matching per §5.3.2 and §5.4.2, scrambling, modulation and DMRS per TS 38.211 §7.3.1 and §7.4.1.1), or state in `docs/ue/testing.md` that independent verification covers SSB/PBCH (and PDCCH if done) only and that PDSCH is verified only against the gNB processors it shares code with. Decide in the PR; prefer the vector.",
      "AWGN and simple TDL application in Python for cross-checking the C++ channel.",
      "CI: generated at test time in a cached virtualenv, or generated once and committed if small; no GPU requirement.",
      "Tests: Python unit tests against 3GPP-defined properties (sequence lengths, PSS correlation peaks, CRC values); a C++ test that decodes a Python-generated SSB once @P2A-07 exists.",
  ],
  spec=["TS 38.211 §7.4.2 (synchronisation signals), §7.4.1.4 (PBCH DMRS), §7.3.3 (PBCH), §7.4.3 (SS/PBCH block)", "TS 38.212 §7.1 (BCH), §5.3.1 (polar coding)"],
  out="A configurable PDSCH/LDPC reference chain beyond the single fixed vector (optional follow-up).",
  acc=["Python tests pass in CI; at least SSB grids for 3 PCIs are produced with sidecars.",
       "Either one independently generated PDSCH vector exists with its sidecar, or `docs/ue/testing.md` states the limited scope of independent verification."])

I("P2A-06", "Cross-use of gNB processors as UE test peers (TX->UE RX, UE TX->gNB RX)", "test phy adapt S", "PREP-12",
  s="""Create the shared test helpers that pair every UE PHY component with its in-tree gNB counterpart.""",
  ctx=P2A_CTX + """
The first audit assumed OCUDU ships MATLAB-generated vector archives that could be reused with inputs and outputs
swapped. @PREP-12 establishes what actually exists in this tree; this issue implements the outcome.""",
  plan=[
      "If archives exist (or can be fetched): write the adapter that feeds gNB-TX vectors to UE-RX tests and UE-TX outputs to gNB-RX expectations, and document licence/provenance.",
      "Otherwise (expected): build `tests/test_doubles/ue/phy/gnb_phy_peer.h`, a helper that instantiates the gNB `ssb_processor`, `pdcch_processor`, `pdsch_processor` (transmit side) and `pusch_processor`, `pucch_processor`, `prach_detector` (receive side) with their software factories for a given cell configuration, with a simple call per channel (`tx_pdsch(config, payload) -> grid`, `rx_pusch(grid, config) -> payload/crc`).",
      "Use the helper in one demonstration test: gNB PDSCH -> gNB PUSCH-style self-check is not possible, so demonstrate with PRACH: `prach_generator` output detected by `prach_detector`.",
  ],
  reuse=["`include/ocudu/phy/upper/channel_processors/**/factories.h`", "`tests/integrationtests/phy/upper/channel_processors/pxsch_bler_test_factories.*` (factory setup)"],
  acc=["`ctest -L ue_phy_split72` passes; the helper is used by later Phase 2a tests."])

I("P2A-07", "UE PHY: PBCH reception and MIB decoding", "feature phy new M 38.211 38.212 38.213", "P2A-04",
  s="""Decode the PBCH from an SS/PBCH block in a resource grid and deliver the MIB with timing information.""",
  ctx=P2A_CTX,
  plan=[
      "Library `ocudu_ue_phy_upper` (`lib/ue/phy/upper/`). Class `ue_pbch_receiver`: inputs resource grid reader, SSB position (first subcarrier/symbol), PCI (known at 7.2x from configuration or from @P2B-02 later), L_max.",
      "Steps: PBCH DMRS generation for each candidate SSB index (reuse `dmrs_pbch_processor` sequence definition) and blind detection of the 3 LSBs of the SSB index (and half-frame bit for L_max = 4) by correlation; channel estimation on DMRS and interpolation over the PBCH REs; equalisation; QPSK soft demodulation; descrambling (second scrambling, v from SSB index); polar rate dematching and decoding with the in-tree polar decoder; CRC24C check; first descrambling (SFN-dependent) and payload de-interleaving.",
      "Output: 24-bit MIB, SFN (10 bits from MIB + PBCH payload), half-frame bit, SSB index, k_SSB MSB, measured RSRP of PBCH DMRS (also SSS RSRP when present), as required by `ue_mib_indication` (@P1A-01).",
      "Tests: vectors from @P2A-04 for several PCIs/SSB indices decode to the transmitted payload; with AWGN the block error rate at -6 dB SNR is below a threshold recorded in the test (document the measured curve in the PR); a grid without SSB yields no detection (CRC protects against false alarms).",
  ],
  reuse=["`include/ocudu/phy/upper/channel_coding/polar/*` (decoder, rate dematcher, deallocator)", "`include/ocudu/phy/upper/signal_processors/ssb/dmrs_pbch_processor.h`", "`lib/phy/upper/channel_processors/ssb/pbch_encoder_impl.cpp`, `pbch_modulator_impl.cpp` (transmit mirror, same license)", "`include/ocudu/ran/ssb/pbch_mib_pack.h`, `ssb_mapping.h`", "`include/ocudu/phy/upper/channel_modulation/demodulation_mapper.h`"],
  spec=["TS 38.212 §7.1 (BCH: payload generation, scrambling, CRC, polar coding, rate matching)", "TS 38.211 §7.3.3 (PBCH), §7.4.1.4 (DMRS for PBCH), §7.4.3.1 (SS/PBCH block mapping)", "TS 38.213 §4.1"],
  ref=PHY_REF,
  acc=["`ctest -L ue_phy_split72` passes under `ue-asan`."])

I("P2A-08", "UE PHY: PDCCH candidate enumeration", "feature phy new M 38.213 38.211", "P2A-04",
  s="""Compute, for each slot, which PDCCH candidates the UE must monitor and the resource elements of each.""",
  ctx=P2A_CTX,
  plan=[
      "`ue_pdcch_monitoring`: from CORESET and search space configuration (reuse `include/ocudu/ran/pdcch/coreset.h`, `search_space.h`) determine monitoring occasions per slot (periodicity, offset, duration, symbols within slot), including Type0-PDCCH CSS from MIB (`pdcch_type0_css_coreset_config.h`, `pdcch_type0_css_occasions.h`).",
      "Candidates per aggregation level with the hash function (Y_p,n for USS, 0 for CSS) using `include/ocudu/ran/pdcch/pdcch_candidates.h`; CCE-to-REG mapping, interleaved and non-interleaved (`cce_to_prb_mapping.h`).",
      "Output per slot: list of {CORESET, search space, aggregation level, first CCE, RE/PRB set, candidate DCI sizes and RNTIs to try}; enforce the blind-decode and CCE limits of TS 38.213 Table 10.1-2/-3 by dropping candidates in the specified order.",
      "Tests: for the same configuration the candidate set contains the CCE the gNB scheduler/`pdcch_processor` used (take configurations from scheduler unit tests); Type0 CSS occasions match the in-tree helper outputs.",
  ],
  reuse=["`include/ocudu/ran/pdcch/*.h`", "`lib/scheduler/support/pdcch/` (network-side use of the same helpers)"],
  spec=["TS 38.213 §10.1 (UE procedure for determining PDCCH assignment), §13", "TS 38.211 §7.3.2.2 (CCE-to-REG mapping)"],
  ref=PHY_REF,
  acc=["`ctest -L ue_phy_split72` passes under `ue-asan`."])

I("P2A-09", "UE PHY: PDCCH blind decoding and DCI parsing", "feature phy new L 38.212 38.211 38.213", "P2A-08",
  s="""Decode PDCCH candidates and unpack DCI formats 0_0, 1_0, 0_1 and 1_1.""",
  ctx=P2A_CTX,
  plan=[
      "`ue_pdcch_receiver`: for each candidate: PDCCH DMRS generation and channel estimation (wideband or per REG bundle according to precoder granularity), equalisation, QPSK soft demodulation, descrambling, polar rate dematching/decoding for each candidate payload size, CRC24C with RNTI de-masking for each monitored RNTI.",
      "Early termination: skip candidates whose DMRS correlation is below a threshold (make the threshold configurable and tested for false-alarm / missed-detection rates).",
      "DCI unpacking library `ocudu_ue_dci` (`lib/ue/phy/dci/`): `dci_unpack` functions that are the exact inverse of the pack functions in `include/ocudu/ran/pdcch/dci_packing.h` for 0_0 and 1_0 with C-RNTI, TC-RNTI, RA-RNTI, SI-RNTI, P-RNTI and for 0_1 / 1_1, driven by the same `dci_size_config` / `get_dci_sizes`; DCI size alignment rules included; format 0_0/1_0 discrimination by the identifier bit.",
      "Convert unpacked DCIs into `ue_ul_grant_info` and DL assignment information with absolute slots (k0/k2 from the time-domain allocation tables, k1 from PDSCH-to-HARQ feedback timing), TBS via `include/ocudu/ran/sch/tbs_calculator.h`.",
      "Tests: property test `unpack(pack(x)) == x` over randomised configurations for every format; decode of @P2A-04 PDCCH vectors at all aggregation levels; false-alarm rate on noise-only grids below a recorded bound; AWGN detection performance curve recorded.",
  ],
  reuse=["`include/ocudu/ran/pdcch/dci_packing.h` (pack side to invert, same license)", "`lib/phy/upper/channel_processors/pdcch/*` (transmit mirror)", "`include/ocudu/phy/upper/signal_processors/pdcch/dmrs_pdcch_processor.h`", "`lib/scheduler/support/dci_builder.*` (how fields are set on the network side)", "polar decoder as in @P2A-07"],
  spec=["TS 38.212 §7.3.1 (DCI formats), §7.3.2 to §7.3.4 (CRC attachment, channel coding, rate matching)", "TS 38.211 §7.3.2 (PDCCH), §7.4.1.3 (DMRS for PDCCH)", "TS 38.213 §10.1", "TS 38.214 §5.1.2, §6.1.2 (resource allocation interpretation)"],
  ref=PHY_REF,
  acc=["`ctest -L ue_phy_split72` passes under `ue-asan`."])

I("P2A-10", "UE PHY: PDSCH channel estimation and equalisation", "feature phy adapt M 38.211 38.214", "P2A-04",
  s="""Estimate the downlink channel from PDSCH DMRS and equalise the data resource elements.""",
  ctx=P2A_CTX,
  plan=[
      "`ue_pdsch_channel_estimator`: generate PDSCH DMRS (type 1, single port for the MVP; mapping type A, additional positions 0 to 3) using the in-tree sequence definitions (`dmrs_pdsch_processor`), extract pilots, least-squares estimate, frequency interpolation and time interpolation/averaging across DMRS symbols, noise variance and RSRP/SINR estimation.",
      "Evaluate reusing the in-tree `port_channel_estimator` (`include/ocudu/phy/upper/signal_processors/channel_estimator/`), which is written for PUSCH DMRS on the gNB; if its interface fits PDSCH DMRS patterns, wrap it, otherwise implement the PDSCH pattern handling locally and reuse its building blocks (interpolator, time alignment estimator). Record the decision in the PR.",
      "Equalisation with the in-tree `channel_equalizer` (ZF/MMSE, 1x1); output equalised symbols and post-equalisation noise variances for the soft demapper.",
      "Tests: ideal channel -> EVM near zero; AWGN -> estimated SNR within 1 dB; TDL channel (@P2A-03) -> EVM below a recorded bound at 20 dB SNR.",
  ],
  reuse=["`include/ocudu/phy/upper/signal_processors/pdsch/dmrs_pdsch_processor.h`", "`include/ocudu/phy/upper/signal_processors/channel_estimator/port_channel_estimator.h`", "`include/ocudu/phy/upper/equalization/channel_equalizer.h`", "`include/ocudu/ran/pdsch/pdsch_dmrs_symbol_mask.h`", "`include/ocudu/phy/support/interpolator.h`"],
  spec=["TS 38.211 §7.4.1.1 (DMRS for PDSCH)", "TS 38.214 §5.1.6.2 (DMRS reception procedure)"],
  ref=PHY_REF,
  acc=["`ctest -L ue_phy_split72` passes under `ue-asan`."])

I("P2A-11", "UE PHY: PDSCH demodulation, LDPC decoding and HARQ soft combining", "feature phy adapt L 38.211 38.212 38.214", "P2A-10",
  s="""Complete the PDSCH receiver from equalised symbols to a CRC-checked transport block.""",
  ctx=P2A_CTX,
  plan=[
      "`ue_pdsch_receiver`: RE extraction (excluding DMRS, reserved REs: SSB, CORESET rate matching as configured), soft demodulation QPSK/16QAM/64QAM/256QAM (`demodulation_mapper`), descrambling (`pseudo_random_generator`), layer demapping (1 layer), LDPC rate dematching with soft combining across RVs, LDPC decoding, code block CRC, desegmentation, TB CRC.",
      "Reuse the gNB PUSCH receive-chain primitives for DL-SCH decoding: `ldpc_rate_dematcher`, `ldpc_decoder`, `ldpc_segmenter_rx`, the RX soft-buffer pool (`rx_buffer_pool`, keyed by HARQ process) and, if its interface is direction-agnostic, the `pusch_decoder` implementation itself (check LBRM handling: PDSCH uses TBS_LBRM from configuration).",
      "MCS tables and TBS: `include/ocudu/ran/pdsch/pdsch_mcs.h`, `sch/tbs_calculator.h`, `sch/sch_segmentation.h`.",
      "Report CRC result and decoded TB to the L1/L2 adaptor (@P2A-16) with decode iteration statistics.",
      "Tests: @P2A-04 vectors for all modulation orders, both base graphs and RV sequences decode error-free on an ideal channel; with AWGN a NACKed first transmission succeeds after combining RV2/RV3; throughput sanity for a 20 MHz allocation recorded (not a gate).",
  ],
  reuse=["`include/ocudu/phy/upper/channel_coding/ldpc/*`", "`include/ocudu/phy/upper/rx_buffer_pool.h`, `unique_rx_buffer.h`", "`include/ocudu/phy/upper/channel_processors/pusch/pusch_decoder.h` (candidate for reuse)", "`lib/phy/upper/channel_processors/pdsch/*` (transmit mirror)", "`include/ocudu/phy/upper/sequence_generators/pseudo_random_generator.h`"],
  spec=["TS 38.212 §7.2 (DL-SCH: CRC, segmentation, LDPC, rate matching)", "TS 38.211 §7.3.1 (PDSCH scrambling, modulation, mapping)", "TS 38.214 §5.1.3 (MCS and TBS determination)"],
  ref=PHY_REF,
  acc=["`ctest -L ue_phy_split72` passes under `ue-asan`."])

I("P2A-12", "UE PHY: PUSCH transmitter", "feature phy adapt L 38.211 38.212 38.214", "P2A-01",
  s="""Generate the PUSCH (data and DMRS) on a resource grid from a transport block and grant parameters.""",
  ctx=P2A_CTX,
  plan=[
      "`ue_pusch_transmitter`: TB CRC, segmentation, LDPC encoding, rate matching for the given RV (reuse the gNB PDSCH transmit-chain primitives: `ldpc_segmenter_tx`, `ldpc_encoder`, `ldpc_rate_matcher`), scrambling with the PUSCH initialisation (n_ID, RNTI), modulation up to 256QAM, optional transform precoding (DFT-s-OFDM, reuse `lib/phy/generic_functions/transform_precoding`) when configured or for Msg3 with `msg3-transformPrecoder`, mapping to the grid.",
      "PUSCH DMRS generation (type 1, single port; low-PAPR sequences when transform precoding is enabled) with the in-tree sequence generators; mapping type A and B.",
      "Frequency hopping: not supported in v1; reject grants that require it with an explicit error counter.",
      "Preallocated buffers; callable from the RT path.",
      "Tests: the gNB `pusch_processor` (via the helper from @P2A-06) decodes the generated grid for all modulation orders, both waveforms, several allocations and all RVs; EVM of generated symbols measured by the in-tree `evm_calculator` is near zero.",
  ],
  reuse=["`include/ocudu/phy/upper/channel_coding/ldpc/*` (encoder side)", "`lib/phy/upper/channel_processors/pdsch/pdsch_encoder_impl.*`, `pdsch_modulator_impl.*` (structurally identical chain, same license)", "`include/ocudu/phy/upper/signal_processors/pusch/dmrs_pusch_estimator.h` (receiver mirror defining the expected DMRS)", "`include/ocudu/ran/pusch/*.h`, `include/ocudu/ran/transform_precoding/`"],
  spec=["TS 38.212 §6.2 (UL-SCH)", "TS 38.211 §6.3.1 (PUSCH), §6.4.1.1 (DMRS for PUSCH)", "TS 38.214 §6.1.4 (modulation order, TBS)"],
  ref=PHY_REF,
  acc=["`ctest -L ue_phy_split72` passes under `ue-asan`."])

I("P2A-13", "UE PHY: PUCCH formats 0 and 1 transmitter and small UCI encoding", "feature phy new M 38.211 38.213", "P2A-01",
  s="""Generate PUCCH format 0 and format 1 carrying HARQ-ACK (1 or 2 bits) and SR.""",
  ctx=P2A_CTX,
  plan=[
      "`ue_pucch_transmitter`: format 0 (sequence selection with cyclic shift m_cs from HARQ-ACK/SR bits, group and sequence hopping per configuration) and format 1 (BPSK/QPSK symbol spread by the low-PAPR sequence and time-domain orthogonal cover code, DMRS on alternating symbols), intra-slot frequency hopping when configured.",
      "Resource determination helper: PUCCH resource from the dedicated configuration and the PUCCH resource indicator, and the common resource set before dedicated configuration (TS 38.213 §9.2.1 Table 9.2.1-1) for Msg4 HARQ-ACK. Reuse `include/ocudu/ran/pucch/*` helpers.",
      "Use the in-tree low-PAPR sequence collection (`low_papr_sequence_collection.h`) and `pucch_orthogonal_sequence.h`.",
      "Tests: the gNB `pucch_processor` / `pucch_detector` (via @P2A-06 helper) detects the transmitted ACK/NACK/SR combinations for both formats, with and without hopping, on ideal and AWGN channels; common-resource case for Msg4 ACK.",
  ],
  reuse=["`lib/phy/upper/channel_processors/pucch/pucch_detector_format0.*`, `pucch_detector_format1.*` (receiver mirror defining the signal)", "`include/ocudu/phy/upper/sequence_generators/low_papr_sequence_collection.h`", "`include/ocudu/phy/upper/pucch_orthogonal_sequence.h`, `pucch_helper.h`", "`include/ocudu/ran/pucch/pucch_mapping.h`, `pucch_configuration.h`"],
  spec=["TS 38.211 §6.3.2.1 to §6.3.2.4 (PUCCH formats 0, 1), §6.4.1.3.1 (DMRS for PUCCH format 1; format 0 has no DMRS)", "TS 38.213 §9.2.1 to §9.2.4"],
  ref=PHY_REF,
  out="PUCCH formats 2, 3, 4 and CSI reporting.",
  acc=["`ctest -L ue_phy_split72` passes under `ue-asan`."])

I("P2A-14", "UE PHY: HARQ-ACK multiplexing on PUSCH", "feature phy new M 38.212 38.213", "P2A-12 P2A-13",
  s="""Transmit HARQ-ACK on PUSCH when PUCCH and PUSCH overlap in a slot.""",
  ctx=P2A_CTX,
  plan=[
      "Overlap rule: when a PUCCH with HARQ-ACK overlaps a PUSCH in the same slot, multiplex the HARQ-ACK on the PUSCH and drop the PUCCH (single-cell rules of TS 38.213 §9.3); positive SR is not sent on PUSCH.",
      "UCI encoding for 1 to 2 bits (repetition/simplex) and 3 to 11 bits (Reed-Muller, in-tree `short_block_encoder`); number of coded modulation symbols from beta offsets and the alpha scaling (`include/ocudu/ran/pusch/pusch_uci_beta_offset.h`, `ulsch_info.h`).",
      "Multiplexing: rate matching of UL-SCH around HARQ-ACK for more than 2 bits and puncturing for up to 2 bits, with the RE placement order of TS 38.212 §6.2.7.",
      "Extend the L1/L2 request fields as decided in @P1A-01 (UCI on PUSCH).",
      "Tests: gNB `pusch_processor` with UCI enabled (it uses `ulsch_demultiplex` and `uci_decoder`) recovers both the transport block and the HARQ-ACK bits for 1, 2 and 4 ACK bits.",
  ],
  reuse=["`lib/phy/upper/channel_processors/pusch/ulsch_demultiplex_impl.*` (receiver mirror defining RE placement)", "`include/ocudu/phy/upper/channel_coding/short/short_block_encoder.h`", "`include/ocudu/ran/pusch/ulsch_info.h`"],
  spec=["TS 38.212 §6.3.2 (UCI on PUSCH: encoding, rate matching), §6.2.7 (data and control multiplexing)", "TS 38.213 §9.3"],
  ref=PHY_REF,
  out="CSI part 1/2 on PUSCH.",
  acc=["`ctest -L ue_phy_split72` passes under `ue-asan`."])

I("P2A-15", "UE PHY: PRACH sequence generation at the frequency-domain boundary", "feature phy adapt S 38.211", "P2A-01",
  s="""Produce the PRACH preamble for a selected occasion in the form the Split 7.2x boundary requires.""",
  ctx=P2A_CTX + """
The tree already contains `prach_generator` (`include/ocudu/phy/upper/channel_processors/prach/prach_generator.h`),
which produces the frequency-domain preamble sequence used by the gNB detector tests.""",
  plan=[
      "`ue_prach_transmitter`: map MAC's request (preamble index, occasion) to `prach_generator` configuration (format, root sequence index, zero-correlation zone, restricted set) from RACH configuration, and deliver the sequence through the Split 7.2x request defined in @P2A-01 so the virtual RU can place it into the gNB `prach_buffer` for that occasion (time-domain repetitions per format handled as the buffer layout requires).",
      "Short formats (A1 to C2, B4) for 15/30 kHz and long formats 0 to 3; validate unsupported combinations explicitly.",
      "Tests: gNB `prach_detector` (via @P2A-06 helper) detects the transmitted preamble index with zero timing offset for each supported format; with AWGN at the detector's nominal SNR the detection probability exceeds a recorded bound; no false detection of other indices.",
  ],
  reuse=["`include/ocudu/phy/upper/channel_processors/prach/prach_generator.h`, `prach_detector.h`", "`include/ocudu/ran/prach/prach_preamble_information.h`, `prach_cyclic_shifts.h`, `prach_frequency_mapping.h`", "`include/ocudu/phy/support/prach_buffer.h`"],
  spec=["TS 38.211 §6.3.3 (PRACH sequence generation and mapping)"],
  ref=["srsRAN 4G `srsue/src/phy/prach.cc`, `lib/src/phy/phch/prach.c` - AGPL"],
  acc=["`ctest -L ue_phy_split72` passes under `ue-asan`."])

I("P2A-16", "UE Upper PHY controller: implement `ue_l1_gateway` on top of the channel processors", "feature phy l1-l2-if new L 38.213 38.214", "P2A-07 P2A-09 P2A-11 P2A-12 P2A-13 P2A-14 P2A-15",
  s="""Assemble the UE Upper PHY that replaces the virtual L1 underneath an unchanged MAC.""",
  ctx=P2A_CTX,
  plan=[
      "`ue_upper_phy` (`lib/ue/phy/upper/ue_upper_phy.*`) implements `ue_l1_gateway` and `ue_split72_notifier`; uses `ue_split72_gateway` for UL.",
      "Per DL slot: (if searching) PBCH reception and `on_mib_indication`; PDCCH monitoring for the configured RNTIs; for each DL assignment schedule PDSCH reception at slot + k0 and deliver `on_dl_pdsch` with HARQ information; for each UL grant deliver `on_ul_grant`.",
      "Per UL slot: collect `send_pusch_tx` / `send_pucch_tx` / `send_prach_tx` requests for that slot, apply the overlap rules (@P2A-14), generate the grid and send it.",
      "Slot bookkeeping for grants/assignments spanning slots, TDD pattern awareness, half-frame/SFN tracking from MIB, timing advance stored (applied in the time domain later, @P2B-08).",
      "Processing model per the threading ADR (@P1A-02): DL decode on worker executors with results posted to the RT executor; deadlines measured and logged.",
      "RRM: SS-RSRP per SSB from PBCH DMRS/SSS reported through `on_rrm_measurement`; sync status from PDCCH/SSB quality as a first approximation of RLM.",
      "Factory selected by `UE_PHY_BACKEND=SPLIT72_CPU` (@P2A-02).",
      "Tests: component test with scripted grids (SSB + SIB1 PDCCH/PDSCH -> MIB and SIB1 bytes delivered; UL grant -> PUSCH grid in the right slot).",
  ],
  spec=["TS 38.213 §4.1, §9, §10.1, §11.1 (slot configuration)", "TS 38.214 §5.1, §6.1"],
  ref=PHY_REF,
  acc=["`ctest -L ue_phy_split72` passes under `ue-asan` and `ue-tsan`."])

I("P2A-17", "UE PDSCH BLER harness and reference-SNR check", "test phy adapt M 38.521-4 38.101-4", "P2A-11 P2A-03",
  s="""Measure PDSCH demodulation performance of the UE receiver and gate on it.""",
  ctx=P2A_CTX,
  plan=[
      "Executable `ue_pdsch_bler_test` modelled on `tests/integrationtests/phy/upper/channel_processors/pxsch_bler_test.cpp`: gNB `pdsch_processor` -> frequency-domain channel (@P2A-03) -> UE PDSCH receiver, with HARQ retransmissions, sweeping SNR; outputs BLER and throughput per SNR as CSV.",
      "Reference points: select fixed reference channels and propagation conditions from TS 38.101-4 / TS 38.521-4 that are applicable to one receive antenna or scale the requirement with a documented margin; if the specification only defines 2RX/4RX requirements for the band class, record that and define project-internal reference points (AWGN: SNR for 10% BLER per MCS within X dB of the capacity-based expectation) - decide and document in `docs/ue/design/phy-performance-targets.md`.",
      "Note: the conformance requirements in TS 38.101-4 §5.2 / TS 38.521-4 are expressed mainly as throughput relative to the maximum for a fixed reference channel (statistical testing in TS 38.521-4 Annex G), not as a BLER threshold; express project gates in the same terms (throughput at the reference SNR) and report BLER as a diagnostic.",
      "Short deterministic gate for PR CI (few SNR points, fixed seed, runtime below 15 s) with label `ue_phy_split72`; full curves in nightly with artifacts.",
  ],
  reuse=["`tests/integrationtests/phy/upper/channel_processors/pxsch_bler_test*.{h,cpp}`"],
  spec=["TS 38.101-4 §5.2 (PDSCH demodulation requirements), Annex A.3.2 (reference measurement channels for PDSCH), Annex B (propagation conditions)", "TS 38.521-4 §5.2 (PDSCH demodulation), Annex B (propagation conditions), Annex G (statistical testing: G.1 throughput, G.4 BLER limit)"],
  acc=["PR gate passes; nightly publishes BLER curves; targets document merged."])

I("P2A-18", "Cross-check suite: UE transmitters against gNB receivers under impairments", "test phy S 38.211", "P2A-12 P2A-13 P2A-14 P2A-15",
  s="""Consolidate UE TX validation into one parametrised suite including channel impairments.""",
  ctx=P2A_CTX,
  plan=[
      "Parametrised tests: PUSCH (MCS x allocation x waveform x RV), PUSCH with HARQ-ACK, PUCCH F0/F1 (payload combinations), PRACH (formats x preamble index) through the frequency-domain channel at high SNR and at the gNB receiver's nominal operating SNR.",
      "Assert decode success rates above recorded bounds and that gNB-side measurements (SINR, EVM, timing estimate) are consistent with the configured channel.",
      "Include a timing-offset case (linear phase ramp) to verify the gNB's time alignment estimate sees the configured offset, which later validates TA handling.",
  ],
  acc=["`ctest -L ue_phy_split72` passes under `ue-asan`; bounds and seeds are recorded in the test source."])

I("P2A-19", "E2E: ping and iperf3 over the Split 7.2x direct connection", "test phy mac nas L", "P2A-16",
  s="""Run the MVP scenario with real Upper PHYs on both sides.""",
  ctx=P2A_CTX,
  plan=[
      "Fixture `ue_e2e_split72_fixture`: like @P1B-19 but the gNB runs DU-high + real Upper PHY (DU-low) and the UE runs `ue_upper_phy`, connected by the virtual RU and frequency-domain channel in manual clock mode; fake AMF and fake UPF as before.",
      "Test 1 (deterministic, PR if runtime allows, else nightly): registration + PDU session + 100 pings, ideal channel, 0% loss.",
      "Test 2: AWGN at an SNR giving roughly 10% first-transmission BLER; connectivity maintained.",
      "Test 3 (nightly, combined real-time process against Open5GS as in @P1B-23 with `UE_PHY_BACKEND=SPLIT72_CPU`): `ping -I ue0` and `iperf3` UDP/TCP for 30 s in both directions; record throughput.",
      "The MAC/RRC/NAS sources must be unchanged relative to the virtual L1 backend; any required change is reported as an interface defect.",
  ],
  acc=["Tests 1 and 2 pass under `ue-asan`; nightly test 3 passes and publishes throughput numbers."])

I("P2A-20", "CI: Split 7.2x PHY jobs", "infra ci phy S", "P2A-17",
  s="""Wire Phase 2a tests into the workflows with sensible time budgets.""",
  plan=[
      "PR workflow: `ctest -L ue_phy_split72` in a Release-with-assertions build (PHY tests are slow under ASan) plus an ASan run of the fast subset; time budget 60 s for vector tests.",
      "Nightly: full BLER curves (@P2A-17), E2E real-time job (@P2A-19 test 3), sanitizer run of the complete PHY label; artifacts (CSV curves, logs).",
      "Cache generated vectors between jobs keyed by the generator sources.",
  ],
  acc=["Both workflows run the new jobs; timings recorded in the PR."])

I("P2A-21", "Phase 2a exit review", "docs test S", "P2A-17 P2A-18 P2A-19 P2A-20",
  s="""Confirm Phase 2a exit criteria.""",
  plan=[
      "Criteria: E2E ping/iperf3 over Split 7.2x direct connection; PDSCH BLER meets the targets in `docs/ue/design/phy-performance-targets.md`; UE TX suite passes against gNB receivers; no change was needed in MAC and above.",
      "Write `docs/ue/reports/phase2a.md` with performance curves, processing time per slot of each receiver stage (input for the real-time work in Phase 2b), and interface changes made.",
  ],
  acc=["Report merged; maintainer closes the milestone."])
