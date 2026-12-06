# PHY test assets for the UE

[PREP-12](https://github.com/FregataOrg/ocudu-ue/issues/12) audits fork commit
`223a91d19a73230eb229f8a6e6594b8a77dad836`, upstream OCUDU `dev` at
`07e5b7a83defcd87c59c8cfbe4dff524bfb1fc9d`, and the OCUDU MATLAB companion at
`459e29b4a5beb2886b80dae5ecce26d8773c8eb3`.

The three in-tree PHY test roots have **188 tracked files in 55 directories** and **73 declared CMake targets**.
Their inputs and references come from source fixtures, generated data, and software chains. Upstream distributes an
optional vector-test plugin in OCUDU MATLAB. The documented workflow generates the binary archives locally with
MATLAB and 5G Toolbox. Phase 2a can run with deterministic in-tree gNB peers and an independent NumPy generator.

## In-tree inventory

Each row gives the number of tracked files directly in the directory, the number including its descendants, and the
number of targets declared by its own CMake file. Counts came from a script over `git ls-files` and CMake declarations.
Files include headers and build files. Targets include conditional declarations and one static helper library.
Multiple CTest invocations of one executable count once. Files compiled by a parent directory's target are identified
in their source rows.

| Root | Directories | Files | Executables | Libraries |
| --- | ---: | ---: | ---: | ---: |
| `tests/unittests/phy` | 38 | 147 | 54 | 0 |
| `tests/integrationtests/phy` | 3 | 11 | 2 | 1 |
| `tests/benchmarks/phy` | 14 | 30 | 16 | 0 |
| **Total** | **55** | **188** | **72** | **1** |

Every row below has zero checked-in file-backed vectors. The three CMake assignments to `TEST_DATA_DIR` are marked in
their rows. The other directories have no assignment or use of that variable, including descendants that could
inherit it.

### Unit tests

| Directory | Files | With descendants | Targets | Test style and data |
| --- | ---: | ---: | ---: | --- |
| `tests/unittests/phy` | 2 | 147 | 0 | CMake and shared spy factory macro. |
| `tests/unittests/phy/generic_functions` | 4 | 6 | 2 | DFT units. Seeded samples, analytic DFT and backend parity. |
| `tests/unittests/phy/generic_functions/precoding` | 2 | 2 | 1 | Precoder unit. Random symbols and weights, CPU sum. |
| `tests/unittests/phy/lower` | 3 | 31 | 1 | Lower PHY unit. Factory and baseband doubles, scripted events. |
| `tests/unittests/phy/lower/modulation` | 7 | 7 | 3 | OFDM units. DFT/grid spies, seeded IQ and pool fixtures. |
| `tests/unittests/phy/lower/processors` | 2 | 21 | 1 | Request-pool unit. Constructed requests and slots. |
| `tests/unittests/phy/lower/processors/downlink` | 4 | 8 | 1 | Unit. Processor doubles and scripted slots. |
| `tests/unittests/phy/lower/processors/downlink/pdxch` | 4 | 4 | 1 | Unit. OFDM/notification spies, local grids. |
| `tests/unittests/phy/lower/processors/uplink` | 3 | 11 | 1 | Unit. Processor doubles and scripted samples. |
| `tests/unittests/phy/lower/processors/uplink/prach` | 4 | 4 | 1 | Unit. Demodulator spy and sample windows. |
| `tests/unittests/phy/lower/processors/uplink/puxch` | 4 | 4 | 1 | Unit. Demodulator/grid spies and local samples. |
| `tests/unittests/phy/support` | 11 | 11 | 8 | Units. Local grid, buffer, interpolation and precoding fixtures. |
| `tests/unittests/phy/upper` | 20 | 97 | 10 | Units. Spies, local values/grids, `TEST_DATA_DIR` assignment. |
| `tests/unittests/phy/upper/channel_coding` | 2 | 10 | 1 | CRC unit. Random inputs and reference division. |
| `tests/unittests/phy/upper/channel_coding/ldpc` | 3 | 3 | 2 | LDPC chain and unit. Seeded TBs/LLRs, local oracle. |
| `tests/unittests/phy/upper/channel_coding/polar` | 3 | 3 | 2 | Polar chain and unit. Seeded bits, embedded maps. |
| `tests/unittests/phy/upper/channel_coding/short` | 2 | 2 | 1 | Short-block chain. Exhaustive bits, synthetic LLRs. |
| `tests/unittests/phy/upper/channel_modulation` | 2 | 2 | 1 | EVM unit. Seeded bits and generated AWGN. |
| `tests/unittests/phy/upper/channel_processors` | 3 | 43 | 0 | CMake and PRACH detector/generator doubles. |
| `tests/unittests/phy/upper/channel_processors/pdcch` | 5 | 5 | 1 | Unit. Seeded PDUs, TX spies. |
| `tests/unittests/phy/upper/channel_processors/pdsch` | 6 | 6 | 2 | Units. Spies, local payloads and PDU cases. |
| `tests/unittests/phy/upper/channel_processors/prach` | 2 | 2 | 1 | CPU/CUDA parity. Generated sequence, zeros, AWGN. |
| `tests/unittests/phy/upper/channel_processors/pucch` | 10 | 10 | 2 | Units. Format 1 spies, format 0–4 PDUs. |
| `tests/unittests/phy/upper/channel_processors/pusch` | 11 | 11 | 2 | Units. RX-chain doubles and compiled PDU cases. |
| `tests/unittests/phy/upper/channel_processors/ssb` | 5 | 5 | 1 | Unit. Seeded PDUs, encoder/signal spies. |
| `tests/unittests/phy/upper/channel_processors/uci` | 1 | 1 | 0 | Decoder double only. |
| `tests/unittests/phy/upper/equalization` | 2 | 2 | 1 | Unit. Enumerated ZF/MMSE port and layer counts. |
| `tests/unittests/phy/upper/sequence_generators` | 2 | 2 | 1 | Unit. Seeded inputs and scalar Gold sequence. |
| `tests/unittests/phy/upper/signal_processors` | 1 | 18 | 5 | CMake declares PRS, SRS, DOA, PSS and SSS targets. |
| `tests/unittests/phy/upper/signal_processors/nzp_csi_rs` | 1 | 1 | 0 | Generator double only. |
| `tests/unittests/phy/upper/signal_processors/pdcch` | 1 | 1 | 0 | DM-RS processor double only. |
| `tests/unittests/phy/upper/signal_processors/pdsch` | 1 | 1 | 0 | DM-RS processor double only. |
| `tests/unittests/phy/upper/signal_processors/prs` | 2 | 2 | 0 | Validator unit. Embedded cases. Parent target. |
| `tests/unittests/phy/upper/signal_processors/ptrs` | 1 | 1 | 0 | PDSCH PT-RS generator double only. |
| `tests/unittests/phy/upper/signal_processors/pucch` | 1 | 1 | 0 | DM-RS estimator double only. |
| `tests/unittests/phy/upper/signal_processors/pusch` | 1 | 1 | 0 | DM-RS estimator double only. |
| `tests/unittests/phy/upper/signal_processors/srs` | 4 | 4 | 0 | Units. Synthetic SRS/DOA. Parent targets. |
| `tests/unittests/phy/upper/signal_processors/ssb` | 5 | 5 | 0 | Units. PSS/SSS formulas and spies. Parent targets. |

Six of the 54 executable declarations are conditional. The Highway DFT test requires `ENABLE_HWY` and `HWY_FOUND`.
The two CUDA-visible support tests and PRACH detector parity test require `ENABLE_CUDA`. The two SRS-directory
executables, DOA and SRS, require the CMake target `ocudu_doa_estimator`.

### Integration tests

| Directory | Files | With descendants | Targets | Test style and data |
| --- | ---: | ---: | ---: | --- |
| `tests/integrationtests/phy` | 1 | 11 | 0 | CMake dispatch. |
| `tests/integrationtests/phy/upper` | 1 | 10 | 0 | CMake dispatch. |
| `tests/integrationtests/phy/upper/channel_processors` | 9 | 9 | 3 | BLER, coding chain and static helpers. |

- [`pxsch_bler_test`](../../../tests/integrationtests/phy/upper/channel_processors/pxsch_bler_test.cpp) generates
  seeded transport blocks and uses a controlled PDSCH TX to PUSCH RX mapping on resource grids. Its emulator applies
  AWGN, frequency-selective delay profiles, and configurable fading, Doppler and MIMO correlation. It exercises HARQ
  redundancy-version sequences and counts CRC and payload errors. CMake registers five invocations and builds
  `ocudu_pxsch_bler_test_helpers` for the emulator, software/hardware factory wiring, and CLI parsing.
- [`pxsch_chain_test`](../../../tests/integrationtests/phy/upper/channel_processors/pxsch_chain_test.cpp) is a
  GoogleTest coding/modulation chain. It generates transport blocks from fixed seed ranges, encodes with the PDSCH
  encoder, modulates, applies seeded AWGN and DC erasures, demaps to LLRs, and decodes with the PUSCH decoder. It
  asserts CRC and payload equality. The chain works on bits and modulation symbols without a resource-grid stage.

### Benchmarks

| Directory | Files | With descendants | Targets | Test style and data |
| --- | ---: | ---: | ---: | --- |
| `tests/benchmarks/phy` | 1 | 30 | 0 | CMake dispatch. |
| `tests/benchmarks/phy/generic_functions` | 2 | 2 | 1 | DFT benchmark. Seeded complex inputs. |
| `tests/benchmarks/phy/lower` | 2 | 2 | 1 | PDXCH benchmark. Synthetic grids and beam weights. |
| `tests/benchmarks/phy/upper` | 1 | 25 | 0 | CMake dispatch. |
| `tests/benchmarks/phy/upper/channel_coding` | 1 | 4 | 0 | CMake dispatch. |
| `tests/benchmarks/phy/upper/channel_coding/ldpc` | 3 | 3 | 2 | Encoder and decoder benchmarks. Seeded bits/LLRs. |
| `tests/benchmarks/phy/upper/channel_modulation` | 2 | 2 | 1 | Chain benchmark. Seeded bits and fixed variance. |
| `tests/benchmarks/phy/upper/channel_processors` | 4 | 9 | 3 | PDSCH/PRACH benchmarks. See inputs below. |
| `tests/benchmarks/phy/upper/channel_processors/pucch` | 2 | 2 | 1 | PUCCH benchmark. Seeded complex grid. |
| `tests/benchmarks/phy/upper/channel_processors/pusch` | 3 | 3 | 2 | PUSCH benchmarks. See inputs below. |
| `tests/benchmarks/phy/upper/equalization` | 2 | 2 | 1 | Equalizer benchmark. Seeded symbols and estimates. |
| `tests/benchmarks/phy/upper/precoding` | 2 | 2 | 1 | Precoder benchmark. Seeded symbols and weights. |
| `tests/benchmarks/phy/upper/sequence_generators` | 2 | 2 | 1 | PRG benchmark. Fixed byte pattern and PRG state. |
| `tests/benchmarks/phy/upper/signal_processors` | 3 | 3 | 2 | DM-RS/SRS benchmarks. Seeded weights and grid REs. |

- The PDSCH/PRACH directory assigns `TEST_DATA_DIR`. PDSCH uses seeded transport blocks and configured profiles.
  PRACH detection uses generated Gaussian buffer samples and seeded preamble configurations. The optional
  `pdsch_encoder_hwacc_benchmark` uses seeded transport blocks and can emit *pdsch_encoder_vectortest.log*.
- The PUSCH directory assigns `TEST_DATA_DIR`. The processor uses seeded random grid REs. The optional
  `pusch_decoder_hwacc_benchmark` uses seeded synthetic LLRs. The standalone hardware encoder and decoder benchmarks
  are guarded by `ENABLE_PDSCH_HWACC` and `ENABLE_PUSCH_HWACC`, respectively.

### Issue #12 context check

- Across the three PHY roots, tracked names match none of the requested patterns for test-data headers
  (`*_test_data.h`), archives (`*.tar.gz`), vector test sources (`*_vectortest.cpp`), or `.dat`, `.bin` and `.csv`
  fixtures. There is no tracked PHY `test_data` directory. Embedded reference data does exist, for example the
  permutations in `tests/unittests/phy/upper/channel_coding/polar/polar_interleaver_test.cpp` and the PSS/SSS
  sequences calculated in the signal-processor tests.
- The only build and test code occurrences of `TEST_DATA_DIR` are assignments in
  `tests/unittests/phy/upper/CMakeLists.txt`,
  `tests/benchmarks/phy/upper/channel_processors/CMakeLists.txt`, and
  `tests/benchmarks/phy/upper/channel_processors/pusch/CMakeLists.txt`. On a clean configure each creates an empty
  build-tree `test_data` directory and assigns its path. The tree has no reads of the variable, extraction
  rules for those directories, or external-vector readers in the three PHY test roots.
- Both `pxsch_bler_test` and `pxsch_chain_test` are present under
  `tests/integrationtests/phy/upper/channel_processors`. The unit roots also contain numeric oracles, validators,
  coding chains and conditional hardware parity tests alongside tests that use doubles.

## Vector distribution and provenance

### Fork and upstream OCUDU main repository

The fork routes `BUILD_TESTING` from `CMakeLists.txt` directly to
`tests/unittests/CMakeLists.txt`, `tests/integrationtests/CMakeLists.txt`, and `tests/benchmarks/CMakeLists.txt`.
There is no intermediate tests-level CMake file. The CMake modules, scripts and CI entries contain no PHY vector
download or extraction rule. Dependency URLs and CI tarballs serve other purposes, such as VkFFT, dependency
packages, coverage history and Doxygen. The separate `ENABLE_PLUGINS` block in `CMakeLists.txt` discovers local
plugin directories with CMake files.

The pre-fetched upstream `dev` tree and content scans found no tracked PHY vector headers, archives or vector
test sources. The three assignments above also occur at the upstream pin. Direct inspection of its root CMake
confirmed local plugin discovery. The pre-fetched CI matches concern coverage/Doxygen tarballs and FFT source paths.
The main source tree and its normal build therefore supply no prebuilt PHY vector package or automatic vector fetch.
The upstream installation guide places the vector tests in the external companion plugin.
[OCUDU installation guide](https://docs.ocudu.org/user_manual/installation/#vector-tests).

Section 2.5 of `docs/ue/planning/data/test_audit_raw_report.json` counted GDB tests for printing slotted and static
vectors as loaders and listed CMake find/GoogleTest modules as vector infrastructure. Those entries cover container
display, dependency lookup and test metadata. The section also sampled real PHY unit tests, which did not establish
how binary vectors are provided. Two MATLAB-generated PRACH fixture headers and a vector-test source actually occur
under RAN and scheduler tests in this fork. The PRACH configuration and scheduling fixtures are
`tests/unittests/ran/prach/prach_configuration_test_data.h`,
`tests/unittests/scheduler/common_scheduling/prach_scheduler_test_data.h` and
`tests/unittests/scheduler/common_scheduling/prach_scheduler_vectortest.cpp`. These fixtures contain compiled
tables rather than PHY samples. The planning strategy in
`docs/ue/planning/test_strategy_and_harness_design.md` describes the two useful UE generation paths. The
[code re-audit](code-reaudit.md) gives the corrected location of the BLER harness.

### OCUDU MATLAB vector-test plugin

The companion's Git repository supplies the generators, C++ `*_vectortest.cpp` sources and some generated
headers. For example, its PBCH encoder test includes a checked-in descriptor header and reads expected byte
sequences through `file_vector<uint8_t>` from relative `test_data` paths. Companion Git ignore rules exclude
the generated plugin tarballs. The upstream tutorial gives these steps.

1. Clone OCUDU MATLAB at a revision compatible with the OCUDU checkout. The companion's compatibility table
   does not list the audited pair.
2. Use licensed MATLAB and 5G Toolbox to run `runOCUDUunittest('all', 'testvector')`, or substitute one component
   for `all`. The default is reproducible. Outputs in `testvectorOutputs` include descriptor headers and usually
   a tarball with typed binary vectors. Run
   `ocuduTest.copyOCUDUtestvectors('testvectorOutputs', 'ocuduVectorTests')` to copy them into plugin source
   subdirectories.
3. Link the populated plugin under the OCUDU checkout's plugin directory, configure with
   `-DBUILD_TESTING=ON -DENABLE_PLUGINS=ON`, build `all_vector_tests`, and run CTest with `-L vectortest`.
   The plugin's `ADD_TEST_VECTOR` macro requires any named archive to exist in the plugin source directory and
   extracts it into the corresponding binary directory's `test_data` after building the executable. Tests with
   inline-only data may opt out of extraction. The SSB plugin CMake also assigns `TEST_DATA_DIR` locally. The
   macro and PBCH fixture use relative data directories and require no download.

[OCUDU MATLAB integration tutorial](https://docs.ocudu.org/tutorials/matlab/).

This is a separate source plugin and a local generation workflow. The examined build files and documentation
identify no separately downloadable prebuilt vector dataset. The public GitLab registry and release pages did
not expose readable package listings during the audit. The companion source, checked-in descriptor header and
plugin files examined carry BSD-3-Clause-Open-MPI. MATLAB and 5G Toolbox have their own commercial licenses.
A generated binary bundle's provenance and redistribution terms would need confirmation before importing or
redistributing it. The audit did not run MATLAB or build the plugin.

## Phase 2a gNB peers

Use the public factories to construct the actual software peers. The implementation paths below locate their
definitions. Keep gNB processor orchestration in test support and share the direction-neutral primitives through their
public interfaces. [UE development guide](../../agents/ue_development.md).

### UE PBCH/SSB receiver

- **Peer and boundary.** `ssb_processor` consumes the SSB PDU, including the MIB payload and slot context, and
  maps PSS, SSS, PBCH DM-RS and PBCH to a `resource_grid_writer`.
- **Public API.** `include/ocudu/phy/upper/channel_processors/ssb/ssb_processor.h` and
  `include/ocudu/phy/upper/channel_processors/ssb/factories.h`. Use `create_ssb_processor_factory_sw` with
  `create_pbch_encoder_factory_sw` and `create_pbch_modulator_factory_sw`.
- **Implementation.** `lib/phy/upper/channel_processors/ssb/factories.cpp`,
  `lib/phy/upper/channel_processors/ssb/ssb_processor_impl.cpp`,
  `lib/phy/upper/channel_processors/ssb/pbch_encoder_impl.cpp`, and
  `lib/phy/upper/channel_processors/ssb/pbch_modulator_impl.cpp`. Target `ocudu_ssb_tx_processor`.
- **Reference signals.** `create_pss_processor_factory_sw`, `create_sss_processor_factory_sw` and
  `create_dmrs_pbch_processor_factory_sw` in `include/ocudu/phy/upper/signal_processors/ssb/factories.h`
  are implemented by `lib/phy/upper/signal_processors/ssb/factories.cpp` in `ocudu_ssb_generators`.
  These are grid writers and can provide known reference REs. The UE receiver can directly use the shared
  polar decoder, CRC and pseudo-random sequence primitives with its own PBCH reception logic.
- **Test examples.** `tests/unittests/phy/upper/channel_processors/ssb/ssb_processor_unittest.cpp` checks
  dispatch to spies. `tests/unittests/phy/upper/signal_processors/ssb/pss_processor_test.cpp` and
  `tests/unittests/phy/upper/signal_processors/ssb/sss_processor_test.cpp` contain local reference formulas.

### UE PDCCH receiver

- **Peer and boundary.** `pdcch_processor` consumes the DCI payload bits and PDU configuration and writes the
  modulated control channel and its DM-RS into the grid.
- **Public API.** `include/ocudu/phy/upper/channel_processors/pdcch/pdcch_processor.h` and
  `include/ocudu/phy/upper/channel_processors/pdcch/factories.h`. Use `create_pdcch_processor_factory_sw`,
  `create_pdcch_encoder_factory_sw` and `create_pdcch_modulator_factory_sw`.
- **Implementation.** `lib/phy/upper/channel_processors/pdcch/factories.cpp`,
  `lib/phy/upper/channel_processors/pdcch/pdcch_processor_impl.cpp`,
  `lib/phy/upper/channel_processors/pdcch/pdcch_encoder_impl.cpp`, and
  `lib/phy/upper/channel_processors/pdcch/pdcch_modulator_impl.cpp`. Target `ocudu_pdcch_processor`.
- **Reference signals and reuse.** `create_dmrs_pdcch_processor_factory_sw` is declared by
  `include/ocudu/phy/upper/signal_processors/pdcch/factories.h` and implemented in
  `lib/phy/upper/signal_processors/pdcch/factories.cpp` and
  `lib/phy/upper/signal_processors/pdcch/dmrs_pdcch_processor_impl.cpp` under `ocudu_dmrs_pdcch`. It writes
  the reference grid. Use shared polar/CRC and QPSK soft demapping for UE reception.
  `tests/unittests/phy/upper/channel_processors/pdcch/pdcch_processor_unittest.cpp` checks TX plumbing with spies.

### UE PDSCH receiver

- **Peer and boundary.** `pdsch_processor` accepts transport blocks and a PDU, writes the PDSCH and its reference
  signals into the grid, and signals completion through `pdsch_processor_notifier`. Await completion before reading
  the grid or releasing transport-block storage.
- **Public API.** `include/ocudu/phy/upper/channel_processors/pdsch/pdsch_processor.h` and
  `include/ocudu/phy/upper/channel_processors/pdsch/factories.h`. Use `create_pdsch_processor_factory_sw`,
  `create_pdsch_encoder_factory_sw` and `create_pdsch_modulator_factory_sw` for the generic TX path.
  `create_pdsch_flexible_processor_factory_sw` is the alternative software processor factory.
- **Implementation.** `lib/phy/upper/channel_processors/pdsch/factories.cpp`,
  `lib/phy/upper/channel_processors/pdsch/pdsch_processor_impl.cpp`,
  `lib/phy/upper/channel_processors/pdsch/pdsch_processor_flexible_impl.cpp`,
  `lib/phy/upper/channel_processors/pdsch/pdsch_encoder_impl.cpp`, and
  `lib/phy/upper/channel_processors/pdsch/pdsch_modulator_impl.cpp`. Target `ocudu_pdsch_processor`.
- **Reference signals and reuse.** `create_dmrs_pdsch_processor_factory_sw` in
  `include/ocudu/phy/upper/signal_processors/pdsch/factories.h` is defined by
  `lib/phy/upper/signal_processors/pdsch/factories.cpp`. The mapper implementation is
  `lib/phy/upper/signal_processors/pdsch/dmrs_pdsch_processor_impl.cpp` in `ocudu_dmrs_pdsch`.
  The generic processor also takes `create_ptrs_pdsch_generator_generic_factory` from
  `include/ocudu/phy/upper/signal_processors/ptrs/ptrs_pdsch_generator_factory.h`, defined in
  `lib/phy/upper/signal_processors/ptrs/ptrs_pdsch_generator_factory.cpp` in `ocudu_ptrs_generator`.
  These supply reference REs. Use shared channel estimation where the pilot layout fits, equalization, soft
  demapping and LDPC RX primitives for UE reception. The UE owns PDSCH allocation, DM-RS extraction and DL-SCH
  processing. See `tests/unittests/phy/upper/channel_processors/pdsch/pdsch_processor_unittest.cpp` for spy
  wiring and `tests/integrationtests/phy/upper/channel_processors/pxsch_bler_test_factories.cpp` for software wiring.

### UE PUSCH transmitter

- **Peer and boundary.** `pusch_processor` takes a `resource_grid_reader`, PUSCH PDU and HARQ soft buffer. It
  writes decoded transport-block bytes into caller storage and notifies the CRC and UCI results. Keep the grid,
  result storage and notifier available until completion.
- **Public API.** `include/ocudu/phy/upper/channel_processors/pusch/pusch_processor.h` and
  `include/ocudu/phy/upper/channel_processors/pusch/factories.h`. Use `create_pusch_processor_factory_sw`,
  `create_pusch_decoder_factory_sw`, `create_pusch_demodulator_factory_sw` and
  `create_ulsch_demultiplex_factory_sw`. Configure the channel estimator with
  `create_dmrs_pusch_estimator_factory_sw` in `include/ocudu/phy/upper/signal_processors/pusch/factories.h`.
- **Implementation.** `lib/phy/upper/channel_processors/pusch/processor_factories.cpp`,
  `lib/phy/upper/channel_processors/pusch/pusch_processor_impl.cpp`,
  `lib/phy/upper/channel_processors/pusch/pusch_decoder_impl.cpp`, and
  `lib/phy/upper/channel_processors/pusch/ulsch_demultiplex_impl.cpp` build in `ocudu_pusch_processor`.
  `lib/phy/upper/channel_processors/pusch/demodulator_factories.cpp` and
  `lib/phy/upper/channel_processors/pusch/pusch_demodulator_impl.cpp` build in `ocudu_pusch_demodulator`.
  The estimator is wired by `lib/phy/upper/signal_processors/pusch/factories.cpp` and implemented in
  `lib/phy/upper/signal_processors/pusch/dmrs_pusch_estimator_impl.cpp` in `ocudu_dmrs_pusch`.
- **Reuse.** The gNB receiver is a test peer. The UE TX chain can directly use CRC, LDPC TX segmentation, encoding,
  rate matching, scrambling, modulation and grid mapping. For transform-precoded TX, reuse the
  DFT primitive for the forward transform. The public
  `include/ocudu/phy/generic_functions/transform_precoding/transform_precoder.h` interface exposes the RX inverse
  operation. Its `create_dft_transform_precoder_factory` is declared in
  `include/ocudu/phy/generic_functions/transform_precoding/transform_precoding_factories.h` and defined by
  `lib/phy/generic_functions/transform_precoding/transform_precoding_factories.cpp` in
  `ocudu_transform_precoding`. The UE needs its own UL-SCH/UCI multiplexing and PUSCH DM-RS mapping.
  `tests/integrationtests/phy/upper/channel_processors/pxsch_bler_test_factories.h` and
  `tests/integrationtests/phy/upper/channel_processors/pxsch_bler_test_factories.cpp` show the receiver setup.

### UE PUCCH transmitter

- **Peer and boundary.** `pucch_processor` consumes an uplink grid and a format-specific configuration and
  returns UCI results. Format 1 accepts a configuration set and returns a map of results.
- **Public API.** `include/ocudu/phy/upper/channel_processors/pucch/pucch_processor.h` and
  `include/ocudu/phy/upper/channel_processors/pucch/factories.h`. Use `create_pucch_processor_factory_sw`
  with `create_pucch_detector_factory_sw` for formats 0/1 and `create_pucch_demodulator_factory_sw` for
  formats 2–4. The other receive factories are `create_dmrs_pucch_estimator_factory_sw` and
  `create_uci_decoder_factory_generic`, declared by
  `include/ocudu/phy/upper/signal_processors/pucch/factories.h` and
  `include/ocudu/phy/upper/channel_processors/uci/factories.h`, respectively.
- **Implementation.** `lib/phy/upper/channel_processors/pucch/factories.cpp` wires the peer,
  detector and demodulator. `lib/phy/upper/channel_processors/pucch/pucch_processor_impl.cpp` implements
  the peer in `ocudu_pucch_processor`. `lib/phy/upper/channel_processors/pucch/pucch_detector_format0.cpp`
  and `lib/phy/upper/channel_processors/pucch/pucch_detector_format1.cpp` build in `ocudu_pucch_detector`.
  The format-specific sources `lib/phy/upper/channel_processors/pucch/pucch_demodulator_format2.cpp`,
  `lib/phy/upper/channel_processors/pucch/pucch_demodulator_format3.cpp` and
  `lib/phy/upper/channel_processors/pucch/pucch_demodulator_format4.cpp` build in `ocudu_pucch_demodulator`.
  Estimator factory code is in `lib/phy/upper/signal_processors/pucch/factories.cpp` in `ocudu_dmrs_pucch`.
  Decoder factory and implementation are `lib/phy/upper/channel_processors/uci/factories.cpp` and
  `lib/phy/upper/channel_processors/uci/uci_decoder_impl.cpp` in `ocudu_uci_decoder`.
- **Reuse.** Use low-PAPR sequence generation, short-block encoding, polar/CRC and modulation primitives where
  the format calls for them. The UE owns the UCI TX and format-specific mapping. The receive processor checks UCI
  validity and values. `tests/benchmarks/phy/upper/channel_processors/pucch/pucch_processor_benchmark.cpp`
  shows real receiver construction.

### UE PRACH transmitter

- **Peer and boundary.** `prach_detector` consumes a `prach_buffer` of demodulated preamble REs and a PRACH
  configuration. It returns detected preamble indices, timing estimates and measurements.
- **Public API.** `include/ocudu/phy/upper/channel_processors/prach/prach_detector.h`,
  `include/ocudu/phy/upper/channel_processors/prach/prach_generator.h`, and
  `include/ocudu/phy/upper/channel_processors/prach/factories.h`. Use `create_prach_detector_factory_sw` with
  DFT and generator factories and `create_prach_generator_factory_sw` for the preamble sequence.
- **Implementation.** Both factories are in `lib/phy/upper/channel_processors/prach/factories.cpp`. The CPU
  detector is `lib/phy/upper/channel_processors/prach/prach_detector_generic_impl.cpp` and the generator is
  `lib/phy/upper/channel_processors/prach/prach_generator_impl.cpp`. Both are in `ocudu_prach_detector`.
- **Reuse and loopback.** The generator directly supplies frequency-domain preamble samples for UE TX and is
  also used inside the detector. For a Phase 2a smoke test, use `create_prach_buffer_long` or
  `create_prach_buffer_short` and place the generator output in the configured port, occasion and PRACH symbol
  slots. Convert `cf_t` samples to the buffer's `cbf16_t` format. Match the root, format, spacing, zero-correlation
  zone and preamble range, then assert the expected index. The buffer interface is
  `include/ocudu/phy/support/prach_buffer.h`, with factories in `include/ocudu/phy/support/support_factories.h`
  and `lib/phy/support/support_factories.cpp` in `ocudu_phy_support`.
  `tests/unittests/phy/upper/channel_processors/prach/prach_detector_cuda_test.cpp` shows a generated preamble
  placed into this buffer. The Phase 2a test can use the software detector on CPU. Shared generation establishes
  interoperability and needs independent vectors for independent sequence validation.

### Shared primitives and builders

- **Resource grid and precoding.** Use `create_resource_grid_factory` and
  `create_resource_grid_mapper_factory` from `include/ocudu/phy/support/support_factories.h` with
  `lib/phy/support/support_factories.cpp`, `lib/phy/support/resource_grid_impl.cpp` and
  `lib/phy/support/resource_grid_mapper_impl.cpp` in `ocudu_phy_support`. The public views are
  `include/ocudu/phy/support/resource_grid_reader.h` and `include/ocudu/phy/support/resource_grid_writer.h`.
  The views convert the underlying `cbf16_t` buffer through `cf_t` reads and writes.
- **Channel estimation and equalization.** `create_port_channel_estimator_factory_sw` is declared in
  `include/ocudu/phy/upper/signal_processors/channel_estimator/factories.h` and defined in
  `lib/phy/upper/signal_processors/channel_estimator/factories.cpp`. The algorithm is in
  `lib/phy/upper/signal_processors/channel_estimator/port_channel_estimator_average_impl.cpp`, in
  `ocudu_channel_estimator`. The public
  `include/ocudu/phy/upper/signal_processors/channel_estimator/port_channel_estimator.h` takes pilots and a
  per-layer RB/RE/symbol pattern. Its buffers have uplink-derived limits. Check that the DL pilot pattern and
  layer count fit. The gNB PUSCH/PUCCH wrappers handle UL-specific DM-RS.
  `create_channel_equalizer_generic_factory` supplies ZF or MMSE through
  `include/ocudu/phy/upper/equalization/equalization_factories.h`. Its implementation is
  `lib/phy/upper/equalization/equalization_factories.cpp` and
  `lib/phy/upper/equalization/channel_equalizer_generic_impl.cpp` in `ocudu_channel_equalizer`.
- **Channel coding.** `include/ocudu/phy/upper/channel_coding/channel_coding_factories.h` and
  `lib/phy/upper/channel_coding/channel_coding_factories.cpp` provide the factories in
  `ocudu_channel_coding`. `create_polar_factory_sw` exposes encoder, decoder, interleaver and both
  rate-matching directions. The codec includes `lib/phy/upper/channel_coding/polar/polar_encoder_impl.cpp` and
  `lib/phy/upper/channel_coding/polar/polar_decoder_impl.cpp` in `ocudu_polar`. LDPC exposes
  `create_ldpc_encoder_factory_sw`, `create_ldpc_decoder_factory_sw`, `create_ldpc_rate_matcher_factory_sw`,
  `create_ldpc_rate_dematcher_factory_sw`, `create_ldpc_segmenter_tx_factory_sw` and
  `create_ldpc_segmenter_rx_factory_sw`. The generic encoder and decoder are
  `lib/phy/upper/channel_coding/ldpc/ldpc_encoder_generic.cpp` and
  `lib/phy/upper/channel_coding/ldpc/ldpc_decoder_generic.cpp` in `ocudu_ldpc`.
  `create_crc_calculator_factory_sw` uses `ocudu_crc_calculator`.
  `create_short_block_encoder` is declared in `include/ocudu/phy/upper/channel_coding/short/short_block_encoder.h`
  and defined in `lib/phy/upper/channel_coding/short/short_block_encoder_impl.cpp` in `ocudu_short_block`.
- **Modulation and sequences.** `create_modulation_mapper_factory` and `create_demodulation_mapper_factory`
  live in `include/ocudu/phy/upper/channel_modulation/channel_modulation_factories.h` and
  `lib/phy/upper/channel_modulation/channel_modulation_factories.cpp` in `ocudu_channel_modulation`.
  `create_pseudo_random_generator_sw_factory`, `create_low_papr_sequence_generator_sw_factory` and
  `create_low_papr_sequence_collection_sw_factory` live in
  `include/ocudu/phy/upper/sequence_generators/sequence_generator_factories.h` and
  `lib/phy/upper/sequence_generators/sequence_generator_factories.cpp` in `ocudu_sequence_generators`.
- **OFDM and DFT.** `include/ocudu/phy/lower/modulation/modulation_factories.h` and
  `lib/phy/lower/modulation/modulation_factories.cpp` expose `create_ofdm_modulator_factory_generic`,
  `create_ofdm_demodulator_factory_generic` and `create_ofdm_prach_demodulator_factory_sw`.
  The interfaces are `include/ocudu/phy/lower/modulation/ofdm_modulator.h`,
  `include/ocudu/phy/lower/modulation/ofdm_demodulator.h` and
  `include/ocudu/phy/lower/modulation/ofdm_prach_demodulator.h`. Implementations are
  `lib/phy/lower/modulation/ofdm_modulator_impl.cpp`, `lib/phy/lower/modulation/ofdm_demodulator_impl.cpp`
  and `lib/phy/lower/modulation/ofdm_prach_demodulator_impl.cpp` in `ocudu_lower_phy_modulation`.
  `create_dft_processor_factory` is declared in `include/ocudu/phy/generic_functions/generic_functions_factories.h`
  and defined in `lib/phy/generic_functions/generic_functions_factories.cpp` in `ocudu_dft`. Regular OFDM is
  reusable at the waveform boundary in Phase 2b. The PRACH OFDM demodulator is a gNB receive peer at that boundary.
  Phase 2a exchanges grids and PRACH preamble buffers.
- **gNB builders.** `create_upper_phy_factory` and `create_downlink_processor_factory_sw` are declared in
  `include/ocudu/phy/upper/upper_phy_factories.h` and defined in `lib/phy/upper/upper_phy_factories.cpp` under
  `ocudu_upper_phy`. That file shows gNB TX and RX wiring and aggregates channel targets through
  `ocudu_channel_processors`. At the lower boundary, `create_lower_phy_factory_sw` lives in
  `include/ocudu/phy/lower/lower_phy_factory.h` and `lib/phy/lower/lower_phy_factory.cpp` in `ocudu_lower_phy`.
  It takes the gNB lower DL/UL processor factories. Their public headers are
  `include/ocudu/phy/lower/processors/downlink/downlink_processor_factories.h` and
  `include/ocudu/phy/lower/processors/uplink/uplink_processor_factories.h`. Their implementations are
  `lib/phy/lower/processors/downlink/downlink_processor_factories.cpp` and
  `lib/phy/lower/processors/uplink/uplink_processor_factories.cpp`, in `ocudu_lower_phy_downlink_processor`
  and `ocudu_lower_phy_uplink_processor`, respectively. These builders show orchestration. Phase 2a peer helpers can
  link the individual channel factories without constructing a full upper or lower PHY.
  The lower DL factory takes `create_pdxch_processor_factory_sw` from
  `include/ocudu/phy/lower/processors/downlink/pdxch/pdxch_processor_factories.h`, defined in
  `lib/phy/lower/processors/downlink/pdxch/pdxch_processor_factories.cpp` in
  `ocudu_lower_phy_pdxch_processor`. The lower UL counterpart takes `create_puxch_processor_factory_sw` and
  `create_prach_processor_factory_sw` from
  `include/ocudu/phy/lower/processors/uplink/puxch/puxch_processor_factories.h` and
  `include/ocudu/phy/lower/processors/uplink/prach/prach_processor_factories.h`. Those definitions are
  `lib/phy/lower/processors/uplink/puxch/puxch_processor_factories.cpp` and
  `lib/phy/lower/processors/uplink/prach/prach_processor_factories.cpp`, in
  `ocudu_lower_phy_puxch_processor` and `ocudu_lower_phy_prach_processor`.

## Phase 2a issue dispositions

- **[#105](https://github.com/FregataOrg/ocudu-ue/issues/105) — Confirm in-tree generation and choose runtime
  storage.** Generate deterministic DL SSB/PBCH, PDCCH and PDSCH grids at build/test time via the software factories.
  Write the grid, original MIB/DCI/TB and metadata to the build/test output area. Use the peer receivers for UL
  expectations. Wait for PDSCH completion before serializing its output. `include/ocudu/support/file_vector.h`
  serializes raw objects with no metadata. Export through the grid reader's `cf_t` API, and agree with #106 on
  dimensions, port/symbol/subcarrier order, binary scalar format and byte order in a shared sidecar. The native
  `cbf16_t` grid bytes are a different representation. Keep the requested parameter matrix and SSB RE check.
- **[#106](https://github.com/FregataOrg/ocudu-ue/issues/106) — Confirm independent NumPy vectors.** Keep
  spec-derived SSB/PBCH, optional PDCCH and the existing fixed PDSCH vector or documented coverage limit.
  Generate at test time using #105's grid format and sidecar. Shared C++ primitives are available for peer tests.
  Reference arrays in the Python generator come from its independent implementation. MATLAB and the upstream
  plugin are optional external cross-checks.
- **[#107](https://github.com/FregataOrg/ocudu-ue/issues/107) — Amend the archive and demonstration premises.**
  Make the software peer helper the Phase 2a implementation, with no dependency on generated plugin archives.
  Use SSB/PDCCH/PDSCH transmitters and PUSCH/PUCCH/PRACH receivers. Keep the PRACH demonstration on CPU by
  feeding a generated frequency-domain preamble into a matching PRACH buffer and checking its detected index.
  The BLER harness already adapts PDSCH TX to PUSCH RX on grids. The coding-chain test also pairs their encoder
  and decoder with synthetic LLRs. These are controlled diagnostic chains, while the helper pairs each UE channel
  with its corresponding gNB peer.

## Spec interpretation notes

None. This audit implements no specification clauses.

## References consulted

- [OCUDU installation guide](https://docs.ocudu.org/user_manual/installation/#vector-tests) and
  [MATLAB integration tutorial](https://docs.ocudu.org/tutorials/matlab/).
- OCUDU dev pre-fetched evidence at the pinned revision. It covers root and docs README files, root CMake and CI
  matches, the PHY unit root CMake file, tracked-path and keyword scans, and organization repository listings.
  Pinned files read directly include the root CMakeLists.txt, tests/unittests/phy/upper/CMakeLists.txt,
  tests/benchmarks/phy/upper/channel_processors/CMakeLists.txt, and
  tests/benchmarks/phy/upper/channel_processors/pusch/CMakeLists.txt. [OCUDU dev snapshot].
- OCUDU MATLAB pre-fetched evidence at the pinned revision. It covers README.md, LICENSE, the root and plugin tree
  listings, and ocuduVectorTests/README.md. Pinned files read directly include .gitignore, CompatibilityTable.md,
  +ocuduTest/copyOCUDUtestvectors.m, ocuduVectorTests/CMakeLists.txt,
  ocuduVectorTests/phy/upper/channel_processors/CMakeLists.txt, and the following files under
  ocuduVectorTests/phy/upper/channel_processors/ssb. Those files are CMakeLists.txt, pbch_encoder_vectortest.cpp,
  and pbch_encoder_test_data.h. A lookup for the companion PBCH archive at that pin returned HTTP 404.
  [OCUDU MATLAB snapshot].
- Public GitLab pages checked for separately distributed data.
  [OCUDU package registry], [OCUDU MATLAB releases], and [OCUDU MATLAB package registry].

[OCUDU dev snapshot]: https://github.com/ocudu/ocudu/tree/07e5b7a83defcd87c59c8cfbe4dff524bfb1fc9d
[OCUDU MATLAB snapshot]: https://github.com/ocudu/ocudu-matlab/tree/459e29b4a5beb2886b80dae5ecce26d8773c8eb3
[OCUDU package registry]: https://gitlab.com/ocudu/ocudu/-/packages
[OCUDU MATLAB releases]: https://gitlab.com/ocudu/ocudu_elements/ocudu-matlab/-/releases
[OCUDU MATLAB package registry]: https://gitlab.com/ocudu/ocudu_elements/ocudu-matlab/-/packages
