# OCUDU code re-audit for the UE

<!-- markdownlint-configure-file { "MD033": { "allowed_elements": ["br", "code"] } } -->

[PREP-14](https://github.com/FregataOrg/ocudu-ue/issues/14) audits fork commit
`511be3ed626711d0c7f8f660a1558d53828e4486`. The upstream baseline is
`690d1c25fc32053fec330b2c382571a95b66524f`. The planning snapshot, `ea1f0febff328fde4ddf3b288328ce7f8409ec04`,
descends from that baseline and is available in local Git history. All eight inventory roots are identical between the
baseline and the audited fork commit. The path map also checks the planning snapshot, which contains newer upstream
changes. [ADR 0001](../adr/0001-ocudu-baseline.md).

This is a source and test-asset audit. It records existing interfaces and their direction without changing a UE or gNB
implementation. The classifications apply to individual files. A shared helper can live in the same target as a
direction-specific function. [UE L2 link closure](l2-base-link-closure.md).

## Eight-area inventory

- **Reusable as-is** means the UE can use the type, calculation, or component with the existing API. Private and
  direction-specific portions of mixed files are called out where relevant.
- **Mirror or network peer** means the file describes the opposite radio direction or is useful on the infrastructure
  side of a test. This includes network helpers the UE does not link.
- **gNB-only or other support** includes gNB orchestration, build metadata for gNB components, and documentation or
  assets. File counts include all tracked files, including headers, CMake files, and license sidecars.

The UE consumes reusable `lib/ran` and `lib/rohc` code through the public `include/ocudu/ran` and `include/ocudu/rohc`
headers, respectively.

| Area | Reusable as-is | Mirror or network peer | gNB-only or other support | Total |
| --- | ---: | ---: | ---: | ---: |
| `lib/mac` | 0 | 27 | 59 | 86 |
| `lib/scheduler/support` | 0 | 37 | 10 | 47 |
| `lib/rrc/ue` | 0 | 26 | 4 | 30 |
| `lib/ngap` | 0 | 34 | 17 | 51 |
| `lib/gtpu` | 0 | 24 | 11 | 35 |
| `lib/rohc` | 12 | 0 | 0 | 12 |
| `lib/ran` | 63 | 6 | 3 | 72 |
| `include/ocudu/ran` | 221 | 17 | 45 | 283 |
| **Total** | **296** | **171** | **149** | **616** |

### MAC

The gNB DL-SCH assembler emits MAC SDUs, control elements and padding, and the RAR assembler produces
the response seen by the UE. Use these as wire-format references for UE DL demultiplexing and random access.
The UL-SCH reader and LCID definitions describe the subheaders and control elements that UE UL multiplexing emits.
The BSR files translate the reported buffer-size indices and decode short and long reports. The gNB consumes
those reports, while the UE decides when to produce them. The UCI decoder and RACH handler show how the gNB
consumes feedback and PRACH indications. BCCH, SSB, paging and SIB assemblers provide network-side test stimuli.
The scheduler dependency of the MAC target keeps the runtime on the gNB side.

#### Mirror or network peer (27)

`lib/mac/mac_dl`

- `lib/mac/mac_dl/bcch_dl_sch_encoder.cpp`
- `lib/mac/mac_dl/bcch_dl_sch_encoder.h`
- `lib/mac/mac_dl/dl_sch_pdu_assembler.cpp`
- `lib/mac/mac_dl/dl_sch_pdu_assembler.h`
- `lib/mac/mac_dl/paging_pdu_assembler.cpp`
- `lib/mac/mac_dl/paging_pdu_assembler.h`
- `lib/mac/mac_dl/rar_pdu_assembler.cpp`
- `lib/mac/mac_dl/rar_pdu_assembler.h`
- `lib/mac/mac_dl/segmented_sib_list.h`
- `lib/mac/mac_dl/si_message_extension_handler_impl.cpp`
- `lib/mac/mac_dl/sib_pdu_assembler.cpp`
- `lib/mac/mac_dl/sib_pdu_assembler.h`
- `lib/mac/mac_dl/ssb_assembler.cpp`
- `lib/mac/mac_dl/ssb_assembler.h`

`lib/mac/mac_sched`

- `lib/mac/mac_sched/mac_rach_handler.cpp`
- `lib/mac/mac_sched/mac_rach_handler.h`
- `lib/mac/mac_sched/uci_cell_decoder.cpp`
- `lib/mac/mac_sched/uci_cell_decoder.h`

`lib/mac/mac_ul`

- `lib/mac/mac_ul/lcid_ul_sch.h`
- `lib/mac/mac_ul/mac_ul_sch_pdu.cpp`
- `lib/mac/mac_ul/mac_ul_sch_pdu.h`
- `lib/mac/mac_ul/pdu_rx_handler.cpp`
- `lib/mac/mac_ul/pdu_rx_handler.h`
- `lib/mac/mac_ul/ul_bsr.cpp`
- `lib/mac/mac_ul/ul_bsr.h`
- `lib/mac/mac_ul/ul_phr.h`
- `lib/mac/mac_ul/ul_ta_report.h`

#### gNB-only or other support (59)

`lib/mac`

- `lib/mac/CMakeLists.txt`
- `lib/mac/README.md`

`lib/mac/config`

- `lib/mac/config/mac_cell_group_config_factory.cpp`
- `lib/mac/config/mac_config_helpers.cpp`

`lib/mac`

- `lib/mac/mac.png`
- `lib/mac/mac.png.license`
- `lib/mac/mac_config_interfaces.h`

`lib/mac/mac_ctrl`

- `lib/mac/mac_ctrl/mac_cell_controller_impl.cpp`
- `lib/mac/mac_ctrl/mac_cell_controller_impl.h`
- `lib/mac/mac_ctrl/mac_config.h`
- `lib/mac/mac_ctrl/mac_controller.cpp`
- `lib/mac/mac_ctrl/mac_controller.h`
- `lib/mac/mac_ctrl/mac_metrics_aggregator.cpp`
- `lib/mac/mac_ctrl/mac_metrics_aggregator.h`
- `lib/mac/mac_ctrl/mac_scheduler_configurator.h`
- `lib/mac/mac_ctrl/mac_ue_removal_procedure.cpp`
- `lib/mac/mac_ctrl/mac_ue_removal_procedure.h`
- `lib/mac/mac_ctrl/proc_logger.h`
- `lib/mac/mac_ctrl/si_message_controller.cpp`
- `lib/mac/mac_ctrl/si_message_controller.h`
- `lib/mac/mac_ctrl/spsc_metric_report_channel.h`
- `lib/mac/mac_ctrl/ue_creation_procedure.cpp`
- `lib/mac/mac_ctrl/ue_creation_procedure.h`
- `lib/mac/mac_ctrl/ue_reconfiguration_procedure.cpp`
- `lib/mac/mac_ctrl/ue_reconfiguration_procedure.h`

`lib/mac/mac_dl`

- `lib/mac/mac_dl/cell_dl_harq_buffer_pool.cpp`
- `lib/mac/mac_dl/cell_dl_harq_buffer_pool.h`
- `lib/mac/mac_dl/mac_cell_pcap_writer.cpp`
- `lib/mac/mac_dl/mac_cell_pcap_writer.h`
- `lib/mac/mac_dl/mac_cell_processor.cpp`
- `lib/mac/mac_dl/mac_cell_processor.h`
- `lib/mac/mac_dl/mac_dl_configurator.h`
- `lib/mac/mac_dl/mac_dl_metric_handler.cpp`
- `lib/mac/mac_dl/mac_dl_metric_handler.h`
- `lib/mac/mac_dl/mac_dl_processor.cpp`
- `lib/mac/mac_dl/mac_dl_processor.h`
- `lib/mac/mac_dl/mac_dl_ue_repository.cpp`
- `lib/mac/mac_dl/mac_dl_ue_repository.h`
- `lib/mac/mac_dl/mac_scheduler_cell_configurator.h`
- `lib/mac/mac_dl/mac_scheduler_cell_info_handler.h`
- `lib/mac/mac_dl/mac_subframe_time_mapper_impl.cpp`
- `lib/mac/mac_dl/mac_subframe_time_mapper_impl.h`

`lib/mac`

- `lib/mac/mac_factory.cpp`
- `lib/mac/mac_impl.cpp`
- `lib/mac/mac_impl.h`

`lib/mac/mac_sched`

- `lib/mac/mac_sched/mac_scheduler_adapter.h`
- `lib/mac/mac_sched/ocudu_scheduler_adapter.cpp`
- `lib/mac/mac_sched/ocudu_scheduler_adapter.h`
- `lib/mac/mac_sched/positioning_handler.cpp`
- `lib/mac/mac_sched/positioning_handler.h`
- `lib/mac/mac_sched/rlf_detector.h`

`lib/mac/mac_ul`

- `lib/mac/mac_ul/mac_scheduler_ce_info_handler.h`
- `lib/mac/mac_ul/mac_ul_processor.cpp`
- `lib/mac/mac_ul/mac_ul_processor.h`
- `lib/mac/mac_ul/mac_ul_ue_manager.cpp`
- `lib/mac/mac_ul/mac_ul_ue_manager.h`

`lib/mac`

- `lib/mac/procedures.md`
- `lib/mac/rnti_manager.h`
- `lib/mac/rnti_value_table.h`


### Scheduler support

`prbs_calculator` uses RAN MCS and TBS types to compute required PRBs. Its header is private to
`sched_support`. The UE has a public TBS calculation in shared RAN and normally consumes an existing allocation.
The DCI and SCH builders use scheduler-specific state and produce network-side grants. Default PDSCH and PUSCH
time-domain allocation code provides useful table-selection references, with scheduler configuration attached to
the enclosing files. The SR occasion helper takes scheduler BWP state. Power controllers are gNB feedback and
command logic. The UE still owns SR triggering, logical-channel prioritization and its timing and power state.

#### Mirror or network peer (37)

`lib/scheduler/support`

- `lib/scheduler/support/bwp_helpers.h`
- `lib/scheduler/support/csi_report_helpers.cpp`
- `lib/scheduler/support/csi_report_helpers.h`
- `lib/scheduler/support/csi_rs_helper.cpp`
- `lib/scheduler/support/csi_rs_helpers.h`
- `lib/scheduler/support/dci_builder.cpp`
- `lib/scheduler/support/dci_builder.h`
- `lib/scheduler/support/dmrs_helpers.h`
- `lib/scheduler/support/mcs_tbs_calculator.cpp`
- `lib/scheduler/support/mcs_tbs_calculator.h`
- `lib/scheduler/support/paging_helpers.cpp`
- `lib/scheduler/support/paging_helpers.h`
- `lib/scheduler/support/prbs_calculator.cpp`
- `lib/scheduler/support/prbs_calculator.h`

`lib/scheduler/support/pdcch`

- `lib/scheduler/support/pdcch/pdcch_mapping.h`
- `lib/scheduler/support/pdcch/pdcch_pdu_parameters.h`
- `lib/scheduler/support/pdcch/pdcch_type0_helpers.cpp`
- `lib/scheduler/support/pdcch/pdcch_type0_helpers.h`
- `lib/scheduler/support/pdcch/search_space_helper.h`

`lib/scheduler/support/pdsch`

- `lib/scheduler/support/pdsch/pdsch_config_params.cpp`
- `lib/scheduler/support/pdsch/pdsch_config_params.h`
- `lib/scheduler/support/pdsch/pdsch_default_time_allocation.cpp`
- `lib/scheduler/support/pdsch/pdsch_default_time_allocation.h`
- `lib/scheduler/support/pdsch/pdsch_resource_allocation.h`

`lib/scheduler/support`

- `lib/scheduler/support/pucch_power_controller.cpp`
- `lib/scheduler/support/pucch_power_controller.h`

`lib/scheduler/support/pusch`

- `lib/scheduler/support/pusch/pusch_default_time_allocation.cpp`
- `lib/scheduler/support/pusch/pusch_default_time_allocation.h`
- `lib/scheduler/support/pusch/pusch_resource_allocation.h`

`lib/scheduler/support`

- `lib/scheduler/support/pusch_power_controller.cpp`
- `lib/scheduler/support/pusch_power_controller.h`
- `lib/scheduler/support/repetition_helpers.h`
- `lib/scheduler/support/sch_pdu_builder.cpp`
- `lib/scheduler/support/sch_pdu_builder.h`
- `lib/scheduler/support/sr_helper.cpp`
- `lib/scheduler/support/sr_helper.h`
- `lib/scheduler/support/vrb_alloc.cpp`

#### gNB-only or other support (10)

`lib/scheduler/support`

- `lib/scheduler/support/CMakeLists.txt`
- `lib/scheduler/support/config_helpers.h`
- `lib/scheduler/support/mcs_calculator.cpp`
- `lib/scheduler/support/mcs_calculator.h`
- `lib/scheduler/support/outer_loop_link_adaptation.h`
- `lib/scheduler/support/pdcch_aggregation_level_calculator.cpp`
- `lib/scheduler/support/pdcch_aggregation_level_calculator.h`

`lib/scheduler/support/pucch`

- `lib/scheduler/support/pucch/pucch_collision.cpp`
- `lib/scheduler/support/pucch/pucch_collision.h`

`lib/scheduler/support`

- `lib/scheduler/support/sched_result_helpers.h`


### RRC per-UE context in the CU-CP

The setup, reconfiguration, resume, re-establishment, UE capability and UE information procedures are
network-side peers. The message handlers and senders show the RRC-to-NGAP NAS handoff, and the security helper
shows the network side of SecurityModeCommand. The converters and handlers reference CU-CP context and
configuration. Reuse the separately built `rrc_nr_asn1` codec for UE message types and UPER. The UE owns its own
state machine, timers and radio configuration lifecycle.

#### Mirror or network peer (26)

`lib/rrc/ue/procedures`

- `lib/rrc/ue/procedures/rrc_reconfiguration_procedure.cpp`
- `lib/rrc/ue/procedures/rrc_reconfiguration_procedure.h`
- `lib/rrc/ue/procedures/rrc_reestablishment_procedure.cpp`
- `lib/rrc/ue/procedures/rrc_reestablishment_procedure.h`
- `lib/rrc/ue/procedures/rrc_resume_procedure.cpp`
- `lib/rrc/ue/procedures/rrc_resume_procedure.h`
- `lib/rrc/ue/procedures/rrc_setup_procedure.cpp`
- `lib/rrc/ue/procedures/rrc_setup_procedure.h`
- `lib/rrc/ue/procedures/rrc_ue_capability_transfer_procedure.cpp`
- `lib/rrc/ue/procedures/rrc_ue_capability_transfer_procedure.h`
- `lib/rrc/ue/procedures/rrc_ue_information_procedure.cpp`
- `lib/rrc/ue/procedures/rrc_ue_information_procedure.h`

`lib/rrc/ue`

- `lib/rrc/ue/rrc_asn1_converters.cpp`
- `lib/rrc/ue/rrc_asn1_converters.h`
- `lib/rrc/ue/rrc_asn1_helpers.cpp`
- `lib/rrc/ue/rrc_asn1_helpers.h`
- `lib/rrc/ue/rrc_measurement_types_asn1_converters.cpp`
- `lib/rrc/ue/rrc_measurement_types_asn1_converters.h`
- `lib/rrc/ue/rrc_ue_helpers.cpp`
- `lib/rrc/ue/rrc_ue_helpers.h`
- `lib/rrc/ue/rrc_ue_impl.cpp`
- `lib/rrc/ue/rrc_ue_impl.h`
- `lib/rrc/ue/rrc_ue_message_handlers.cpp`
- `lib/rrc/ue/rrc_ue_message_senders.cpp`
- `lib/rrc/ue/rrc_ue_security_helpers.cpp`
- `lib/rrc/ue/rrc_ue_security_helpers.h`

#### gNB-only or other support (4)

`lib/rrc/ue/procedures`

- `lib/rrc/ue/procedures/rrc_ue_event_manager.h`

`lib/rrc/ue`

- `lib/rrc/ue/rrc_ue_context.cpp`
- `lib/rrc/ue/rrc_ue_context.h`
- `lib/rrc/ue/rrc_ue_logger.h`


### NGAP

NGAP terminates at the gNB and AMF. Initial UE Message and Uplink NAS Transport are constructed
in the NGAP implementation, while the DL NAS transfer procedure forwards the NAS bytes toward RRC.
The ASN.1 helpers and session/context procedures are useful for scripted AMF messages and for tracing NAS
and bearer handling across the gNB. Handover preparation, allocation, RAN status transfer and path switch
are network-side references for Phase 1c. The UE's NAS transport remains on Uu through RRC.

#### Mirror or network peer (34)

`lib/ngap`

- `lib/ngap/ngap_asn1_converters.h`
- `lib/ngap/ngap_asn1_helpers.h`
- `lib/ngap/ngap_asn1_packer.cpp`
- `lib/ngap/ngap_asn1_packer.h`
- `lib/ngap/ngap_asn1_utils.cpp`
- `lib/ngap/ngap_asn1_utils.h`
- `lib/ngap/ngap_impl.cpp`
- `lib/ngap/ngap_impl.h`

`lib/ngap/procedures`

- `lib/ngap/procedures/ng_reset_procedure.cpp`
- `lib/ngap/procedures/ng_reset_procedure.h`
- `lib/ngap/procedures/ng_setup_procedure.cpp`
- `lib/ngap/procedures/ng_setup_procedure.h`
- `lib/ngap/procedures/ngap_dl_nas_message_transfer_procedure.cpp`
- `lib/ngap/procedures/ngap_dl_nas_message_transfer_procedure.h`
- `lib/ngap/procedures/ngap_dl_ran_status_transfer_procedure.cpp`
- `lib/ngap/procedures/ngap_dl_ran_status_transfer_procedure.h`
- `lib/ngap/procedures/ngap_handover_preparation_procedure.cpp`
- `lib/ngap/procedures/ngap_handover_preparation_procedure.h`
- `lib/ngap/procedures/ngap_handover_resource_allocation_procedure.cpp`
- `lib/ngap/procedures/ngap_handover_resource_allocation_procedure.h`
- `lib/ngap/procedures/ngap_initial_context_setup_procedure.cpp`
- `lib/ngap/procedures/ngap_initial_context_setup_procedure.h`
- `lib/ngap/procedures/ngap_path_switch_procedure.cpp`
- `lib/ngap/procedures/ngap_path_switch_procedure.h`
- `lib/ngap/procedures/ngap_pdu_session_resource_modify_procedure.cpp`
- `lib/ngap/procedures/ngap_pdu_session_resource_modify_procedure.h`
- `lib/ngap/procedures/ngap_pdu_session_resource_release_procedure.cpp`
- `lib/ngap/procedures/ngap_pdu_session_resource_release_procedure.h`
- `lib/ngap/procedures/ngap_pdu_session_resource_setup_procedure.cpp`
- `lib/ngap/procedures/ngap_pdu_session_resource_setup_procedure.h`
- `lib/ngap/procedures/ngap_ue_context_modification_procedure.cpp`
- `lib/ngap/procedures/ngap_ue_context_modification_procedure.h`
- `lib/ngap/procedures/ngap_ue_context_release_procedure.cpp`
- `lib/ngap/procedures/ngap_ue_context_release_procedure.h`

#### gNB-only or other support (17)

`lib/ngap`

- `lib/ngap/CMakeLists.txt`

`lib/ngap/gateways`

- `lib/ngap/gateways/n2_connection_client_factory.cpp`

`lib/ngap`

- `lib/ngap/log_helpers.cpp`
- `lib/ngap/log_helpers.h`

`lib/ngap/metrics`

- `lib/ngap/metrics/ngap_metrics_aggregator.cpp`
- `lib/ngap/metrics/ngap_metrics_aggregator.h`

`lib/ngap`

- `lib/ngap/ngap_asn1_validators.h`
- `lib/ngap/ngap_connection_handler.cpp`
- `lib/ngap/ngap_connection_handler.h`
- `lib/ngap/ngap_error_indication_helper.h`
- `lib/ngap/ngap_factory.cpp`

`lib/ngap/ngap_validators`

- `lib/ngap/ngap_validators/ngap_validators.cpp`
- `lib/ngap/ngap_validators/ngap_validators.h`

`lib/ngap/procedures`

- `lib/ngap/procedures/ngap_transaction_manager.h`

`lib/ngap/ue_context`

- `lib/ngap/ue_context/ngap_ue_context.h`
- `lib/ngap/ue_context/ngap_ue_logger.h`
- `lib/ngap/ue_context/ngap_ue_transaction_manager.h`


### GTP-U

GTP-U is the transport on the network side of these tests. The general header encoder/decoder,
demultiplexer, echo endpoint, TEID pool and gateway can serve network peers. The PDU session container (PSUP)
code shows the CU-UP's direction and QFI handling. For a fake UPF, mirror packet direction and use the generic
GTP-U helpers. GTP-U Echo is a tunnel protocol operation, while the Phase 1b ping peer answers ICMP carried
in a G-PDU. NR-U and PDCP tunnel variants are infrastructure-specific. The UE data path carries IP over SDAP,
PDCP and the radio bearer.

#### Mirror or network peer (24)

`lib/gtpu/extension_header`

- `lib/gtpu/extension_header/CMakeLists.txt`
- `lib/gtpu/extension_header/long_pdcp_pdu_number_packing.cpp`
- `lib/gtpu/extension_header/long_pdcp_pdu_number_packing.h`
- `lib/gtpu/extension_header/pdcp_pdu_number_packing.cpp`
- `lib/gtpu/extension_header/pdcp_pdu_number_packing.h`

`lib/gtpu`

- `lib/gtpu/gtpu_demux_factory.cpp`
- `lib/gtpu/gtpu_demux_impl.cpp`
- `lib/gtpu/gtpu_demux_impl.h`
- `lib/gtpu/gtpu_echo_factory.cpp`
- `lib/gtpu/gtpu_echo_impl.h`
- `lib/gtpu/gtpu_echo_rx_impl.h`
- `lib/gtpu/gtpu_echo_tx_impl.h`
- `lib/gtpu/gtpu_gateway.cpp`
- `lib/gtpu/gtpu_pdu.cpp`
- `lib/gtpu/gtpu_pdu.h`
- `lib/gtpu/gtpu_teid_pool_factory.cpp`
- `lib/gtpu/gtpu_teid_pool_impl.h`
- `lib/gtpu/gtpu_tunnel_base_rx.h`
- `lib/gtpu/gtpu_tunnel_base_tx.h`
- `lib/gtpu/gtpu_tunnel_logger.h`
- `lib/gtpu/gtpu_tunnel_psup_factory.cpp`
- `lib/gtpu/gtpu_tunnel_psup_impl.h`
- `lib/gtpu/gtpu_tunnel_psup_rx_impl.h`
- `lib/gtpu/gtpu_tunnel_psup_tx_impl.h`

#### gNB-only or other support (11)

- `lib/gtpu/CMakeLists.txt`
- `lib/gtpu/gtpu_tunnel_impl_nru.h`
- `lib/gtpu/gtpu_tunnel_nru_factory.cpp`
- `lib/gtpu/gtpu_tunnel_nru_rx_impl.h`
- `lib/gtpu/gtpu_tunnel_nru_tx_impl.h`
- `lib/gtpu/gtpu_tunnel_pdcp_factory.cpp`
- `lib/gtpu/gtpu_tunnel_pdcp_impl.h`
- `lib/gtpu/gtpu_tunnel_pdcp_rx_impl.cpp`
- `lib/gtpu/gtpu_tunnel_pdcp_rx_impl.h`
- `lib/gtpu/gtpu_tunnel_pdcp_tx_impl.cpp`
- `lib/gtpu/gtpu_tunnel_pdcp_tx_impl.h`


### ROHC

The factory and compressor/decompressor wrappers are shared with PDCP. Backend availability is build
dependent. Without the system ROHC library the fallback reports no support and its factory returns null
compressor/decompressor objects. The implementation can be used as-is when the corresponding backend
and peer configuration are in place.

#### Reusable as-is (12)

`lib/rohc`

- `lib/rohc/CMakeLists.txt`
- `lib/rohc/rohc_factory.cpp`

`lib/rohc/rohc_lib`

- `lib/rohc/rohc_lib/CMakeLists.txt`
- `lib/rohc/rohc_lib/rohc_lib_common.h`
- `lib/rohc/rohc_lib/rohc_lib_compressor.cpp`
- `lib/rohc/rohc_lib/rohc_lib_compressor.h`
- `lib/rohc/rohc_lib/rohc_lib_decompressor.cpp`
- `lib/rohc/rohc_lib/rohc_lib_decompressor.h`
- `lib/rohc/rohc_lib/rohc_lib_engine.cpp`
- `lib/rohc/rohc_lib/rohc_lib_factory.cpp`
- `lib/rohc/rohc_lib/rohc_lib_factory.h`

`lib/rohc`

- `lib/rohc/rohc_support.cpp`


### Shared RAN implementations

Band and time calculations, PDCCH candidates and CCE mapping, SCH TBS and segmentation, PRACH
occasion/SSB mapping, and channel coding parameters are shared. A file can contain both shared code and a
reference direction. In particular, DCI sizing is shared and the DCI packing routines provide reference encoders
for UE unpacking. CSI size calculations are reusable and the unpack functions describe the gNB receive direction.
PRACH mapping and validation helpers take explicit radio configuration, including band, SCS and TDD pattern.
The PBCH MIB packer and gNB SSB frequency placement generator are network transmit references.

#### Reusable as-is (63)

`lib/ran`

- `lib/ran/CMakeLists.txt`
- `lib/ran/band_helper.cpp`

`lib/ran/csi_report`

- `lib/ran/csi_report/csi_report_config_helpers.cpp`
- `lib/ran/csi_report/csi_report_on_pucch_helpers.cpp`
- `lib/ran/csi_report/csi_report_on_pusch_helpers.cpp`
- `lib/ran/csi_report/csi_report_on_puxch_helpers.cpp`
- `lib/ran/csi_report/csi_report_on_puxch_helpers.h`

`lib/ran/csi_rs`

- `lib/ran/csi_rs/csi_rs_config_helpers.cpp`
- `lib/ran/csi_rs/csi_rs_pattern.cpp`
- `lib/ran/csi_rs/frequency_allocation_type.cpp`

`lib/ran`

- `lib/ran/drx_config.cpp`
- `lib/ran/ntn_location_mapping.cpp`

`lib/ran/pdcch`

- `lib/ran/pdcch/cce_to_prb_mapping.cpp`
- `lib/ran/pdcch/coreset.cpp`
- `lib/ran/pdcch/dci_packing.cpp`
- `lib/ran/pdcch/pdcch_candidates.cpp`
- `lib/ran/pdcch/pdcch_type0_css_coreset_config.cpp`
- `lib/ran/pdcch/pdcch_type0_css_occasions.cpp`
- `lib/ran/pdcch/search_space.cpp`

`lib/ran/pdsch`

- `lib/ran/pdsch/dlsch_info.cpp`
- `lib/ran/pdsch/pdsch_antenna_port_mapping.cpp`
- `lib/ran/pdsch/pdsch_dmrs_symbol_mask.cpp`
- `lib/ran/pdsch/pdsch_mcs.cpp`

`lib/ran/prach`

- `lib/ran/prach/prach_configuration.cpp`
- `lib/ran/prach/prach_cyclic_shifts.cpp`
- `lib/ran/prach/prach_frequency_mapping.cpp`
- `lib/ran/prach/prach_helper.cpp`
- `lib/ran/prach/prach_occasion_mapping.cpp`
- `lib/ran/prach/prach_preamble_information.cpp`
- `lib/ran/prach/prach_time_mapping.cpp`
- `lib/ran/prach/ssb_to_ro_mapping.cpp`

`lib/ran/precoding`

- `lib/ran/precoding/precoding_codebook_configuration.cpp`
- `lib/ran/precoding/precoding_codebooks.cpp`

`lib/ran/precoding/two_port`

- `lib/ran/precoding/two_port/precoding_codebooks.cpp`
- `lib/ran/precoding/two_port/precoding_codebooks.h`

`lib/ran/precoding/type1_sp`

- `lib/ran/precoding/type1_sp/precoding_codebook_helpers.cpp`
- `lib/ran/precoding/type1_sp/precoding_codebooks.cpp`
- `lib/ran/precoding/type1_sp/precoding_codebooks.h`

`lib/ran/precoding/type2`

- `lib/ran/precoding/type2/precoding_codebook_helpers.cpp`
- `lib/ran/precoding/type2/precoding_codebooks.cpp`
- `lib/ran/precoding/type2/precoding_codebooks.h`

`lib/ran/prs`

- `lib/ran/prs/prs.cpp`

`lib/ran/ptrs`

- `lib/ran/ptrs/ptrs_pattern.cpp`

`lib/ran/pucch`

- `lib/ran/pucch/pucch_info.cpp`

`lib/ran/pusch`

- `lib/ran/pusch/pusch_antenna_port_mapping.cpp`
- `lib/ran/pusch/pusch_dmrs_symbol_mask.cpp`
- `lib/ran/pusch/pusch_mcs.cpp`
- `lib/ran/pusch/pusch_tpmi_select.cpp`
- `lib/ran/pusch/pusch_uci_beta_offset.cpp`
- `lib/ran/pusch/ulsch_info.cpp`

`lib/ran/qos`

- `lib/ran/qos/five_qi_qos_mapping.cpp`

`lib/ran/resource_allocation`

- `lib/ran/resource_allocation/resource_allocation_frequency.cpp`
- `lib/ran/resource_allocation/vrb_to_prb.cpp`

`lib/ran/sch`

- `lib/ran/sch/sch_segmentation.cpp`
- `lib/ran/sch/tbs_calculator.cpp`

`lib/ran/srs`

- `lib/ran/srs/srs_bandwidth_configuration.cpp`
- `lib/ran/srs/srs_configuration_helpers.cpp`
- `lib/ran/srs/srs_information.cpp`

`lib/ran/ssb`

- `lib/ran/ssb/ssb_gscn.cpp`
- `lib/ran/ssb/ssb_helper.cpp`
- `lib/ran/ssb/ssb_mapping.cpp`

`lib/ran`

- `lib/ran/tdd_ul_dl_config.cpp`

`lib/ran/uci`

- `lib/ran/uci/uci_part2_size_calculator.cpp`

#### Mirror or network peer (6)

`lib/ran/beamforming`

- `lib/ran/beamforming/beam_identifier_helpers.cpp`
- `lib/ran/beamforming/beam_weights_codebook_generator.cpp`

`lib/ran/sib`

- `lib/ran/sib/sib_helper.cpp`

`lib/ran/ssb`

- `lib/ran/ssb/pbch_mib_pack.cpp`
- `lib/ran/ssb/ssb_freq_position_generator.cpp`
- `lib/ran/ssb/ssb_freq_position_generator.h`

#### gNB-only or other support (3)

`lib/ran/cause`

- `lib/ran/cause/e1ap_cause_converters.cpp`
- `lib/ran/cause/f1ap_cause_converters.cpp`
- `lib/ran/cause/ngap_cause_converters.cpp`


### Public RAN headers

The shared headers expose numerology, slot and RNTI types, logical-channel IDs and report formats,
transport block sizing, PRACH and PDCCH primitives, and channel configurations. Use the common and UE-specific
candidate APIs for CCE enumeration and the Type 0 helpers for CORESET and monitoring occasions.
The DCI API exposes size calculations and gNB packers. The search-space header also includes scheduler BWP
configuration. Reuse the lower-level candidate APIs when a UE target needs to stay independent of scheduler
configuration. The shared logical-channel directory supplies DL-SCH LCID definitions, while the UL-SCH LCID
table lives in private MAC. CU/DU IDs can still appear in reused RLC/PDCP wrappers as integration identifiers.
Interface-specific transport types and network context headers stay on the network side.

#### Reusable as-is (221)

`include/ocudu/ran`

- `include/ocudu/ran/aggregate_maximum_bit_rate.h`
- `include/ocudu/ran/alpha.h`
- `include/ocudu/ran/antenna_topology.h`
- `include/ocudu/ran/arfcn.h`
- `include/ocudu/ran/band_helper.h`
- `include/ocudu/ran/band_helper_constants.h`
- `include/ocudu/ran/bcd_helper.h`
- `include/ocudu/ran/bs_channel_bandwidth.h`

`include/ocudu/ran/bwp`

- `include/ocudu/ran/bwp/bwp_configuration.h`
- `include/ocudu/ran/bwp/bwp_id.h`

`include/ocudu/ran`

- `include/ocudu/ran/carrier_configuration.h`

`include/ocudu/ran/channel_matrix`

- `include/ocudu/ran/channel_matrix/channel_matrix.h`

`include/ocudu/ran/configured_grant`

- `include/ocudu/ran/configured_grant/cg_configuration.h`

`include/ocudu/ran/csi_report`

- `include/ocudu/ran/csi_report/csi_report_config_helpers.h`
- `include/ocudu/ran/csi_report/csi_report_configuration.h`
- `include/ocudu/ran/csi_report/csi_report_data.h`
- `include/ocudu/ran/csi_report/csi_report_formatters.h`
- `include/ocudu/ran/csi_report/csi_report_on_pucch_helpers.h`
- `include/ocudu/ran/csi_report/csi_report_on_pusch_helpers.h`
- `include/ocudu/ran/csi_report/csi_report_packed.h`
- `include/ocudu/ran/csi_report/csi_report_size.h`

`include/ocudu/ran/csi_rs`

- `include/ocudu/ran/csi_rs/codebook_config.h`
- `include/ocudu/ran/csi_rs/csi_meas_config.h`
- `include/ocudu/ran/csi_rs/csi_report_config.h`
- `include/ocudu/ran/csi_rs/csi_resource_config.h`
- `include/ocudu/ran/csi_rs/csi_rs_config_helpers.h`
- `include/ocudu/ran/csi_rs/csi_rs_constants.h`
- `include/ocudu/ran/csi_rs/csi_rs_id.h`
- `include/ocudu/ran/csi_rs/csi_rs_pattern.h`
- `include/ocudu/ran/csi_rs/csi_rs_types.h`
- `include/ocudu/ran/csi_rs/frequency_allocation_type.h`

`include/ocudu/ran`

- `include/ocudu/ran/cyclic_prefix.h`
- `include/ocudu/ran/direct_current_offset.h`

`include/ocudu/ran/dmrs`

- `include/ocudu/ran/dmrs/dmrs.h`
- `include/ocudu/ran/dmrs/dmrs_downlink_config.h`
- `include/ocudu/ran/dmrs/dmrs_uplink_config.h`

`include/ocudu/ran`

- `include/ocudu/ran/drx_config.h`
- `include/ocudu/ran/duplex_mode.h`
- `include/ocudu/ran/five_g_s_tmsi.h`
- `include/ocudu/ran/frame_types.h`
- `include/ocudu/ran/frequency_range.h`
- `include/ocudu/ran/guami.h`
- `include/ocudu/ran/harq_id.h`
- `include/ocudu/ran/i_rnti.h`

`include/ocudu/ran/logical_channel`

- `include/ocudu/ran/logical_channel/bsr_format.h`
- `include/ocudu/ran/logical_channel/lcid.h`
- `include/ocudu/ran/logical_channel/lcid_dl_sch.h`
- `include/ocudu/ran/logical_channel/phr_report.h`

`include/ocudu/ran`

- `include/ocudu/ran/meas_gap_config.h`
- `include/ocudu/ran/meas_types.h`
- `include/ocudu/ran/meas_units.h`
- `include/ocudu/ran/n_ta_offset.h`
- `include/ocudu/ran/nr_band.h`
- `include/ocudu/ran/nr_cell_identity.h`
- `include/ocudu/ran/nr_cgi.h`
- `include/ocudu/ran/ntn.h`
- `include/ocudu/ran/ntn_location_mapping.h`
- `include/ocudu/ran/paging_information.h`

`include/ocudu/ran/pcch`

- `include/ocudu/ran/pcch/paging_helper.h`
- `include/ocudu/ran/pcch/pcch_configuration.h`

`include/ocudu/ran`

- `include/ocudu/ran/pci.h`

`include/ocudu/ran/pdcch`

- `include/ocudu/ran/pdcch/aggregation_level.h`
- `include/ocudu/ran/pdcch/cce_to_prb_mapping.h`
- `include/ocudu/ran/pdcch/coreset.h`
- `include/ocudu/ran/pdcch/dci_format.h`
- `include/ocudu/ran/pdcch/dci_packing.h`
- `include/ocudu/ran/pdcch/dci_packing_formatters.h`
- `include/ocudu/ran/pdcch/downlink_preemption.h`
- `include/ocudu/ran/pdcch/pdcch_candidates.h`
- `include/ocudu/ran/pdcch/pdcch_constants.h`
- `include/ocudu/ran/pdcch/pdcch_type0_css_coreset_config.h`
- `include/ocudu/ran/pdcch/pdcch_type0_css_occasions.h`

`include/ocudu/ran/pdcp`

- `include/ocudu/ran/pdcp/pdcp_count_info.h`
- `include/ocudu/ran/pdcp/pdcp_discard_timer.h`
- `include/ocudu/ran/pdcp/pdcp_pdu_size.h`
- `include/ocudu/ran/pdcp/pdcp_rlc_mode.h`
- `include/ocudu/ran/pdcp/pdcp_sn_size.h`
- `include/ocudu/ran/pdcp/pdcp_sn_util.h`
- `include/ocudu/ran/pdcp/pdcp_t_reordering.h`

`include/ocudu/ran/pdsch`

- `include/ocudu/ran/pdsch/dlsch_info.h`
- `include/ocudu/ran/pdsch/pdsch_antenna_ports_mapping.h`
- `include/ocudu/ran/pdsch/pdsch_constants.h`
- `include/ocudu/ran/pdsch/pdsch_context.h`
- `include/ocudu/ran/pdsch/pdsch_context_formatter.h`
- `include/ocudu/ran/pdsch/pdsch_dmrs_symbol_mask.h`
- `include/ocudu/ran/pdsch/pdsch_mcs.h`
- `include/ocudu/ran/pdsch/pdsch_prb_bundling.h`
- `include/ocudu/ran/pdsch/pdsch_rate_match_pattern.h`
- `include/ocudu/ran/pdsch/pdsch_time_domain_resource.h`

`include/ocudu/ran`

- `include/ocudu/ran/phy_time_unit.h`
- `include/ocudu/ran/physical_cell_group.h`
- `include/ocudu/ran/plmn_identity.h`

`include/ocudu/ran/power_control`

- `include/ocudu/ran/power_control/tpc_mapping.h`

`include/ocudu/ran/prach`

- `include/ocudu/ran/prach/prach_configuration.h`
- `include/ocudu/ran/prach/prach_constants.h`
- `include/ocudu/ran/prach/prach_cyclic_shifts.h`
- `include/ocudu/ran/prach/prach_format_type.h`
- `include/ocudu/ran/prach/prach_frequency_mapping.h`
- `include/ocudu/ran/prach/prach_helper.h`
- `include/ocudu/ran/prach/prach_occasion_mapping.h`
- `include/ocudu/ran/prach/prach_preamble_information.h`
- `include/ocudu/ran/prach/prach_subcarrier_spacing.h`
- `include/ocudu/ran/prach/prach_time_mapping.h`
- `include/ocudu/ran/prach/ra_helper.h`
- `include/ocudu/ran/prach/rach_config_common.h`
- `include/ocudu/ran/prach/restricted_set_config.h`
- `include/ocudu/ran/prach/ssb_per_rach_occasions.h`
- `include/ocudu/ran/prach/ssb_to_ro_mapping.h`

`include/ocudu/ran/precoding`

- `include/ocudu/ran/precoding/precoding_and_beamforming_info.h`
- `include/ocudu/ran/precoding/precoding_codebook_configuration.h`
- `include/ocudu/ran/precoding/precoding_codebook_properties.h`
- `include/ocudu/ran/precoding/precoding_codebook_type1_helpers.h`
- `include/ocudu/ran/precoding/precoding_codebook_type2_helpers.h`
- `include/ocudu/ran/precoding/precoding_codebooks.h`
- `include/ocudu/ran/precoding/precoding_constants.h`
- `include/ocudu/ran/precoding/precoding_matrix_indicator.h`
- `include/ocudu/ran/precoding/precoding_weight_matrix.h`
- `include/ocudu/ran/precoding/precoding_weight_matrix_formatters.h`

`include/ocudu/ran/prs`

- `include/ocudu/ran/prs/prs.h`
- `include/ocudu/ran/prs/prs_constants.h`

`include/ocudu/ran`

- `include/ocudu/ran/ptrs.h`

`include/ocudu/ran/ptrs`

- `include/ocudu/ran/ptrs/ptrs.h`
- `include/ocudu/ran/ptrs/ptrs_constants.h`
- `include/ocudu/ran/ptrs/ptrs_pattern.h`

`include/ocudu/ran/pucch`

- `include/ocudu/ran/pucch/pucch_configuration.h`
- `include/ocudu/ran/pucch/pucch_constants.h`
- `include/ocudu/ran/pucch/pucch_info.h`
- `include/ocudu/ran/pucch/pucch_mapping.h`
- `include/ocudu/ran/pucch/pucch_td_helper.h`
- `include/ocudu/ran/pucch/pucch_tpc.h`
- `include/ocudu/ran/pucch/pucch_uci_bits.h`
- `include/ocudu/ran/pucch/srs_tpc.h`

`include/ocudu/ran/pusch`

- `include/ocudu/ran/pusch/pusch_antenna_ports_mapping.h`
- `include/ocudu/ran/pusch/pusch_configuration.h`
- `include/ocudu/ran/pusch/pusch_constants.h`
- `include/ocudu/ran/pusch/pusch_dmrs_symbol_mask.h`
- `include/ocudu/ran/pusch/pusch_mcs.h`
- `include/ocudu/ran/pusch/pusch_time_domain_resource.h`
- `include/ocudu/ran/pusch/pusch_tpc.h`
- `include/ocudu/ran/pusch/pusch_tpmi_formatter.h`
- `include/ocudu/ran/pusch/pusch_tpmi_select.h`
- `include/ocudu/ran/pusch/pusch_uci_beta_offset.h`
- `include/ocudu/ran/pusch/tx_scheme_configuration.h`
- `include/ocudu/ran/pusch/ulsch_info.h`

`include/ocudu/ran/qos`

- `include/ocudu/ran/qos/arp_prio_level.h`
- `include/ocudu/ran/qos/five_qi.h`
- `include/ocudu/ran/qos/five_qi_qos_mapping.h`
- `include/ocudu/ran/qos/packet_error_rate.h`
- `include/ocudu/ran/qos/qos_flow_id.h`
- `include/ocudu/ran/qos/qos_parameters.h`
- `include/ocudu/ran/qos/qos_prio_level.h`

`include/ocudu/ran`

- `include/ocudu/ran/radio_link_monitoring.h`
- `include/ocudu/ran/ranac.h`
- `include/ocudu/ran/rb_id.h`
- `include/ocudu/ran/reference_location.h`

`include/ocudu/ran/resource_allocation`

- `include/ocudu/ran/resource_allocation/ofdm_symbol_range.h`
- `include/ocudu/ran/resource_allocation/rb_bitmap.h`
- `include/ocudu/ran/resource_allocation/rb_interval.h`
- `include/ocudu/ran/resource_allocation/resource_allocation_frequency.h`
- `include/ocudu/ran/resource_allocation/sliv.h`
- `include/ocudu/ran/resource_allocation/vrb_to_prb.h`

`include/ocudu/ran`

- `include/ocudu/ran/resource_block.h`
- `include/ocudu/ran/rlc_mode.h`
- `include/ocudu/ran/rnti.h`

`include/ocudu/ran/rohc`

- `include/ocudu/ran/rohc/rohc_config.h`

`include/ocudu/ran`

- `include/ocudu/ran/s_nssai.h`

`include/ocudu/ran/sch`

- `include/ocudu/ran/sch/ldpc_base_graph.h`
- `include/ocudu/ran/sch/modulation_scheme.h`
- `include/ocudu/ran/sch/sch_constants.h`
- `include/ocudu/ran/sch/sch_dmrs_power.h`
- `include/ocudu/ran/sch/sch_mapping_type.h`
- `include/ocudu/ran/sch/sch_mcs.h`
- `include/ocudu/ran/sch/sch_segmentation.h`
- `include/ocudu/ran/sch/tbs_calculator.h`

`include/ocudu/ran`

- `include/ocudu/ran/scs_specific_carrier.h`

`include/ocudu/ran/sdap`

- `include/ocudu/ran/sdap/sdap_config.h`

`include/ocudu/ran`

- `include/ocudu/ran/serv_cell_index.h`

`include/ocudu/ran/sib`

- `include/ocudu/ran/sib/cell_reselection.h`
- `include/ocudu/ran/sib/sib_configuration.h`
- `include/ocudu/ran/sib/sib_constants.h`
- `include/ocudu/ran/sib/sib_type.h`
- `include/ocudu/ran/sib/system_info_config.h`

`include/ocudu/ran`

- `include/ocudu/ran/slot_point.h`
- `include/ocudu/ran/slot_point_extended.h`
- `include/ocudu/ran/sr_configuration.h`

`include/ocudu/ran/srs`

- `include/ocudu/ran/srs/srs_bandwidth_configuration.h`
- `include/ocudu/ran/srs/srs_channel_matrix.h`
- `include/ocudu/ran/srs/srs_channel_matrix_formatters.h`
- `include/ocudu/ran/srs/srs_configuration.h`
- `include/ocudu/ran/srs/srs_configuration_helpers.h`
- `include/ocudu/ran/srs/srs_constants.h`
- `include/ocudu/ran/srs/srs_information.h`
- `include/ocudu/ran/srs/srs_properties.h`
- `include/ocudu/ran/srs/srs_resource_configuration.h`
- `include/ocudu/ran/srs/srs_resource_formatter.h`

`include/ocudu/ran/ssb`

- `include/ocudu/ran/ssb/pbch_mib_message.h`
- `include/ocudu/ran/ssb/ssb_configuration.h`
- `include/ocudu/ran/ssb/ssb_gscn.h`
- `include/ocudu/ran/ssb/ssb_helper.h`
- `include/ocudu/ran/ssb/ssb_mapping.h`
- `include/ocudu/ran/ssb/ssb_properties.h`

`include/ocudu/ran`

- `include/ocudu/ran/subcarrier_spacing.h`
- `include/ocudu/ran/tac.h`
- `include/ocudu/ran/tai.h`
- `include/ocudu/ran/tar_config.h`
- `include/ocudu/ran/tci.h`

`include/ocudu/ran/tdd`

- `include/ocudu/ran/tdd/tdd_ul_dl_config.h`
- `include/ocudu/ran/tdd/tdd_ul_dl_config_formatters.h`

`include/ocudu/ran/time`

- `include/ocudu/ran/time/gps_time_constants.h`
- `include/ocudu/ran/time/radio_frame.h`
- `include/ocudu/ran/time/radio_frame_constants.h`

`include/ocudu/ran`

- `include/ocudu/ran/time_alignment_config.h`

`include/ocudu/ran/transform_precoding`

- `include/ocudu/ran/transform_precoding/transform_precoding_helpers.h`

`include/ocudu/ran/uci`

- `include/ocudu/ran/uci/uci_configuration.h`
- `include/ocudu/ran/uci/uci_constants.h`
- `include/ocudu/ran/uci/uci_formatters.h`
- `include/ocudu/ran/uci/uci_info.h`
- `include/ocudu/ran/uci/uci_mapping.h`
- `include/ocudu/ran/uci/uci_part2_size_calculator.h`
- `include/ocudu/ran/uci/uci_part2_size_description.h`
- `include/ocudu/ran/uci/uci_payload_type.h`

#### Mirror or network peer (17)

`include/ocudu/ran/beamforming`

- `include/ocudu/ran/beamforming/beam_identifier.h`
- `include/ocudu/ran/beamforming/beam_identifier_formatters.h`
- `include/ocudu/ran/beamforming/beam_identifier_helpers.h`
- `include/ocudu/ran/beamforming/beam_weights_codebook.h`
- `include/ocudu/ran/beamforming/beam_weights_codebook_generator.h`

`include/ocudu/ran/pdcch`

- `include/ocudu/ran/pdcch/pdcch_context.h`
- `include/ocudu/ran/pdcch/pdcch_context_formatter.h`
- `include/ocudu/ran/pdcch/search_space.h`

`include/ocudu/ran`

- `include/ocudu/ran/precoding_beamforming_composite.h`
- `include/ocudu/ran/precoding_beamforming_configuration.h`
- `include/ocudu/ran/precoding_beamforming_formatters.h`

`include/ocudu/ran/pucch`

- `include/ocudu/ran/pucch/pucch_context.h`
- `include/ocudu/ran/pucch/pucch_context_formatter.h`

`include/ocudu/ran/sib`

- `include/ocudu/ran/sib/sib_helper.h`

`include/ocudu/ran/srs`

- `include/ocudu/ran/srs/srs_context.h`
- `include/ocudu/ran/srs/srs_context_formatter.h`

`include/ocudu/ran/ssb`

- `include/ocudu/ran/ssb/pbch_mib_pack.h`

#### gNB-only or other support (45)

`include/ocudu/ran`

- `include/ocudu/ran/amf_selection_request.h`

`include/ocudu/ran/cause`

- `include/ocudu/ran/cause/common.h`
- `include/ocudu/ran/cause/e1ap_cause.h`
- `include/ocudu/ran/cause/e1ap_cause_converters.h`
- `include/ocudu/ran/cause/f1ap_cause.h`
- `include/ocudu/ran/cause/f1ap_cause_converters.h`
- `include/ocudu/ran/cause/ngap_cause.h`
- `include/ocudu/ran/cause/ngap_cause_converters.h`
- `include/ocudu/ran/cause/nrppa_cause.h`
- `include/ocudu/ran/cause/xnap_cause.h`

`include/ocudu/ran`

- `include/ocudu/ran/crit_diagnostics.h`
- `include/ocudu/ran/cu_cp_cell_configuration.h`
- `include/ocudu/ran/cu_cp_inactive.h`
- `include/ocudu/ran/cu_cp_location_reporting_types.h`
- `include/ocudu/ran/cu_cp_paging.h`
- `include/ocudu/ran/cu_cp_pdu_session.h`
- `include/ocudu/ran/cu_cp_types.h`
- `include/ocudu/ran/cu_cp_ue_context_release.h`
- `include/ocudu/ran/cu_types.h`
- `include/ocudu/ran/cu_up_constants.h`
- `include/ocudu/ran/cu_up_types.h`
- `include/ocudu/ran/du_cell_index.h`
- `include/ocudu/ran/du_types.h`
- `include/ocudu/ran/du_ue_list.h`
- `include/ocudu/ran/gnb_constants.h`
- `include/ocudu/ran/gnb_cu_up_id.h`
- `include/ocudu/ran/gnb_du_id.h`
- `include/ocudu/ran/gnb_id.h`

`include/ocudu/ran/gtpu`

- `include/ocudu/ran/gtpu/gtpu_logical_interface.h`
- `include/ocudu/ran/gtpu/gtpu_teid.h`

`include/ocudu/ran`

- `include/ocudu/ran/inter_cu_handover_messages.h`
- `include/ocudu/ran/nr_up_protocol.h`

`include/ocudu/ran/positioning`

- `include/ocudu/ran/positioning/common.h`
- `include/ocudu/ran/positioning/e_cid_measurement.h`
- `include/ocudu/ran/positioning/measurement_information.h`
- `include/ocudu/ran/positioning/positioning_activation.h`
- `include/ocudu/ran/positioning/positioning_ids.h`
- `include/ocudu/ran/positioning/positioning_information_exchange.h`
- `include/ocudu/ran/positioning/positioning_messages.h`
- `include/ocudu/ran/positioning/trp_information_exchange.h`
- `include/ocudu/ran/positioning/ul_aoa_mapping.h`

`include/ocudu/ran`

- `include/ocudu/ran/rrm.h`
- `include/ocudu/ran/slot_pdu_capacity_constants.h`
- `include/ocudu/ran/supported_tracking_area.h`
- `include/ocudu/ran/up_transport_layer_info.h`

## Test peers

All seven names in issue #14 have both a source and a header under the directories it names. The catalog sometimes
uses the shorter class or header name. The combined simulator's class name omits `cp`, while its configuration
and worker manager names include it.

| Peer and verified files | Interface and behavior | UE phase use |
| --- | --- | --- |
| `tests/unittests/cu_cp/test_doubles/mock_amf.h`<br>`tests/unittests/cu_cp/test_doubles/mock_amf.cpp` | `ocucp::mock_amf` implements `n2_connection_client`. Its factory returns a synchronized in-process endpoint. It captures CU-CP PDUs, injects or queues a scripted reply, automatically acknowledges NG Reset, and exposes connection-drop and reconnection controls. | Phase 1a can script NG Setup and observe the Initial UE Message. Phase 1b can build the fake AMF's NAS and session logic on this transport. Phase 1c can script N2 handover messages and use the connection controls in failure cases. The double has no NAS or mobility state machine. |
| `tests/unittests/cu_cp/test_doubles/mock_du.h`<br>`tests/unittests/cu_cp/test_doubles/mock_du.cpp` | `ocucp::mock_du` attaches to `cu_cp_f1c_handler`. It injects F1AP or wraps UL DCCH bytes in UL RRC Message Transfer, tracks F1AP UE IDs, and captures DL traffic. | Phase 1a can check the CU-CP side of RRC exchanges at F1-C. Phase 1c can script source and target DUs for control-plane checks. Radio access, scheduling, and the F1-U data path require other peers. |
| `tests/unittests/cu_cp/test_doubles/mock_cu_up.h`<br>`tests/unittests/cu_cp/test_doubles/mock_cu_up.cpp` | `ocucp::mock_cu_up` connects through `cu_cp_e1_handler`, injects and captures E1AP messages, and automatically responds to E1 Reset. | Phase 1b can use it to validate bearer-control sequencing. Phase 1c can script E1AP updates during mobility. Packet delivery requires the real CU-UP and separate F1-U and NG-U peers. |
| `tests/unittests/cu_cp/test_doubles/mock_xnc_cu_cp.h`<br>`tests/unittests/cu_cp/test_doubles/mock_xnc_cu_cp.cpp` | `ocucp::mock_xnc_cu_cp` implements `xnc_connection_gateway`. It exposes a synthetic SCTP association, incoming XnAP capture, injected PDUs, and a queued-reply hook. | Phase 1c can use it to test one CU-CP's XnAP signaling. The two-real-CU-CP scenario needs a gateway connecting both endpoints and separate user-plane forwarding. |
| `tests/integrationtests/du_high/test_utils/du_high_env_simulator.h`<br>`tests/integrationtests/du_high/test_utils/du_high_env_simulator.cpp` | `odu::du_high_env_simulator` runs a real DU-high against dummy F1-C and a MAC/PHY test boundary. It wires `cu_up_sim` as the DU's F1-U stub (line 114). It exposes slot driving, RACH/UE creation, RRC setup/reject/re-establishment, and bearer setup/modification/release helpers. It captures scheduling results and synthesizes the PHY-side indications. | Phase 1a can reuse its test scenarios and observe DU behavior. Phase 1b can use the F1-U stub as a wiring reference for the real CU-UP link. Phase 1c can reuse its cell configuration and checks in multi-cell scenarios. Phase 2 can retain DU-side observations when a real PHY produces the indications. Its slot loop polls with sleeps. |
| `tests/integrationtests/du_high/test_utils/du_high_ue_simulator.h`<br>`tests/integrationtests/du_high/test_utils/du_high_ue_simulator.cpp` | `du_high_ue_simulator` consumes scheduled DL MAC PDUs, extracts selected MAC SDUs, wraps real SRB RLC entities, and builds the next UL MAC PDU from queued SDUs and RLC output. | Phase 1a can use its narrow MAC/RLC boundary as a comparison fixture and identify a seam for replacing scripted behavior with UE MAC/RRC. The simulator answers test steps and has no full RRC, NAS, or PHY implementation. |
| `tests/integrationtests/du_high_cu/du_high_cu_test_simulator.h`<br>`tests/integrationtests/du_high_cu/du_high_cu_test_simulator.cpp` | `ocudu::du_high_cu_test_simulator` starts multiple real DU-high instances under one real CU-CP using `f1c_test_local_gateway`, `dummy_n2_gateway`, and per-DU `phy_test_dummy`. Its `du_high_cu_cp_worker_manager` owns a manual test worker plus threaded DU/CU execution. `add_ue` injects scripted access and checks Initial UL RRC Message Transfer. The DU F1-U gateway is null. | Phase 1a can use the wiring and assertions as a template for a FAPI-backed fixture. Phase 1c can use its multi-DU topology for F1 mobility scaffolding. Phase 1b user-plane E2E and Phase 2 PHY integration need their own endpoints. Its slot loop also polls with sleeps. |

Related files:

- `tests/integrationtests/du_high/test_utils/du_high_sim_dependencies.h` and
  `tests/integrationtests/du_high/test_utils/du_high_sim_dependencies.cpp` provide the
  `dummy_f1c_test_client` with F1 Setup outcomes and connection control. The neighboring
  `tests/integrationtests/du_high/test_utils/du_high_worker_manager.h` and
  `tests/integrationtests/du_high/test_utils/du_high_worker_manager.cpp` supply DU executors and queue barriers.
- `tests/test_doubles/mac/dummy_mac_result_notifier.h` defines `phy_test_dummy` and captures DU MAC scheduling
  results. `tests/test_doubles/mac/dummy_phy_cell_operation_controller.h` handles PHY cell lifecycle calls.
  `tests/test_doubles/f1ap/f1c_test_local_gateway.h` exposes the local F1-C gateway.
- `tests/unittests/ngap/ngap_test_messages.h` and `tests/unittests/ngap/ngap_test_messages.cpp` provide NGAP
  builders. `tests/unittests/ngap/test_helpers.h` provides the dummy N2 gateway used by the combined simulator.
  `tests/unittests/cu_up/cu_up_test_helpers.h` shows real CU-UP construction behind test interfaces.
- `tests/integrationtests/du_high/du_high_connectivity_test.cpp`,
  `tests/integrationtests/du_high_cu/cu_du_test.cpp`, and `tests/integrationtests/du_high_cu/cu_multi_du_test.cpp`
  show connection, RRC and multi-DU scenarios. The neighboring Type II CSI fixture inputs live in
  `tests/integrationtests/du_high/test_utils/typeii_csi_report_packer.h` and
  `tests/integrationtests/du_high/test_utils/typeii_ue_capabilities.h`.

## Library sizes

The table counts physical source lines at the audited commit with the same newline convention as `wc -l`.
Run `python3 docs/ue/audit/code_reaudit.py loc` from the checkout. It enumerates tracked blobs with
`git ls-tree -rz --name-only`, reads their contents with `git cat-file --batch`, and counts newline bytes.
Extensions are .h, .hh, .hpp, .hxx, .c, .cc, .cpp, .cxx, .inl, .ipp, .tpp, .cu, .cuh, .S, .s, and .asm.
The public-header column counts the include tree. The library column includes private headers beside implementations.
Tests, CMake files and non-source assets are outside the count.
Generated ASN.1 code is included. The totals measure directory footprint, including alternate backends and gNB peer
code in mixed libraries. The CU, DU, and associated transport rows are included for test-peer sizing. FAPI and
ADT have no corresponding source directory at this revision. Scheduler support uses
private headers and shares the scheduler's public result and configuration types, which are outside its row.

| Area | Include tree | Include LOC | Library tree | Library LOC | Combined LOC |
| --- | --- | ---: | --- | ---: | ---: |
<!-- LOC rows -->
| adt | `include/ocudu/adt` | 14,690 | — | 0 | 14,690 |
| asn1 | `include/ocudu/asn1` | 189,087 | `lib/asn1` | 490,342 | 679,429 |
| cu_cp | `include/ocudu/cu_cp` | 2,205 | `lib/cu_cp` | 31,689 | 33,894 |
| cu_up | `include/ocudu/cu_up` | 767 | `lib/cu_up` | 5,179 | 5,946 |
| cuda | `include/ocudu/cuda` | 2,052 | `lib/cuda` | 18,901 | 20,953 |
| du | `include/ocudu/du` | 2,802 | `lib/du` | 26,375 | 29,177 |
| e1ap | `include/ocudu/e1ap` | 1,395 | `lib/e1ap` | 8,527 | 9,922 |
| f1ap | `include/ocudu/f1ap` | 2,434 | `lib/f1ap` | 16,867 | 19,301 |
| f1u | `include/ocudu/f1u` | 1,422 | `lib/f1u` | 2,287 | 3,709 |
| fapi | `include/ocudu/fapi` | 5,906 | — | 0 | 5,906 |
| fapi_adaptor | `include/ocudu/fapi_adaptor` | 1,173 | `lib/fapi_adaptor` | 9,277 | 10,450 |
| gateways | `include/ocudu/gateways` | 1,228 | `lib/gateways` | 3,953 | 5,181 |
| gtpu | `include/ocudu/gtpu` | 1,241 | `lib/gtpu` | 3,611 | 4,852 |
| hal | `include/ocudu/hal` | 1,083 | `lib/hal` | 2,299 | 3,382 |
| instrumentation | `include/ocudu/instrumentation` | 197 | `lib/instrumentation` | 41 | 238 |
| mac | `include/ocudu/mac` | 2,318 | `lib/mac` | 11,450 | 13,768 |
| ngap | `include/ocudu/ngap` | 1,671 | `lib/ngap` | 10,150 | 11,821 |
| nru | `include/ocudu/nru` | 310 | `lib/nru` | 427 | 737 |
| ntn | `include/ocudu/ntn` | 637 | `lib/ntn` | 3,167 | 3,804 |
| ocudulog | `include/ocudu/ocudulog` | 2,626 | `lib/ocudulog` | 2,452 | 5,078 |
| ocuduvec | `include/ocudu/ocuduvec` | 4,623 | `lib/ocuduvec` | 2,929 | 7,552 |
| ofh | `include/ocudu/ofh` | 3,928 | `lib/ofh` | 17,028 | 20,956 |
| pcap | `include/ocudu/pcap` | 296 | `lib/pcap` | 1,173 | 1,469 |
| pdcp | `include/ocudu/pdcp` | 1,134 | `lib/pdcp` | 4,356 | 5,490 |
| phy | `include/ocudu/phy` | 19,160 | `lib/phy` | 71,070 | 90,230 |
| psup | `include/ocudu/psup` | 152 | `lib/psup` | 134 | 286 |
| radio | `include/ocudu/radio` | 730 | `lib/radio` | 11,791 | 12,521 |
| ran | `include/ocudu/ran` | 27,417 | `lib/ran` | 15,697 | 43,114 |
| rlc | `include/ocudu/rlc` | 2,008 | `lib/rlc` | 7,461 | 9,469 |
| rohc | `include/ocudu/rohc` | 88 | `lib/rohc` | 589 | 677 |
| rrc | `include/ocudu/rrc` | 1,644 | `lib/rrc` | 8,327 | 9,971 |
| ru | `include/ocudu/ru` | 1,209 | `lib/ru` | 3,726 | 4,935 |
| scheduler/support | — | 0 | `lib/scheduler/support` | 5,859 | 5,859 |
| sdap | `include/ocudu/sdap` | 170 | `lib/sdap` | 281 | 451 |
| security | `include/ocudu/security` | 1,746 | `lib/security` | 3,169 | 4,915 |
| support | `include/ocudu/support` | 16,919 | `lib/support` | 6,994 | 23,913 |
| xnap | `include/ocudu/xnap` | 681 | `lib/xnap` | 5,851 | 6,532 |
| **Total** | | **317,149** | | **813,429** | **1,130,578** |
<!-- end LOC rows -->

## Downstream issue impact

The Phase 1a virtual L1 issues can use
`include/ocudu/fapi_adaptor/phy_dummy/phy_dummy_fapi_adaptor_config.h` and
`lib/fapi_adaptor/phy_dummy/phy_dummy_fapi_adaptor_impl.cpp` for slot timing. The dummy defaults to six slots of
processing advance and four slots of UL indication delay. Its free-running loop includes a wall-clock timeout.
The UL DCI request wraps the PDCCH PDU, whose `dl_dci_pdu` carries packed DCI bits. The gNB MAC adaptor populates
`ul_pusch_data` with public `rv_index`, `harq_process_id`, `new_data` and `tb_size` fields, and `dl_pdsch_pdu`
codewords carry public RV and TBS fields. However, the vendor-specific logging contexts filled by the adaptor are mostly
private: `include/ocudu/ran/pdcch/pdcch_context.h` keeps `ss_id`, `dci_format` and `harq_feedback_timing` private
(formatter-only, no getters), and `include/ocudu/ran/pdsch/pdsch_context.h` exposes only `get_h_id()` and
`is_new_data()` publicly while keeping `k1` private (populated for logging in
`lib/fapi_adaptor/mac/p7/pdu_translators/pdsch.cpp`). See `include/ocudu/fapi/p7/messages/dl_pdcch_pdu.h`,
`include/ocudu/fapi/p7/messages/ul_pusch_pdu.h`, `include/ocudu/fapi/p7/messages/dl_pdsch_pdu.h` and
`lib/fapi_adaptor/mac/p7/pdu_translators/pdcch.cpp`, `lib/fapi_adaptor/mac/p7/pdu_translators/pusch.cpp` and
`lib/fapi_adaptor/mac/p7/pdu_translators/pdsch.cpp`.

| Issue | Finding for implementation |
| --- | --- |
| Phase 0 [#24](https://github.com/FregataOrg/ocudu-ue/issues/24) | Use the merged UE RLC wrapper and PDCP config factory. The archived skeleton uses a phase directory and leaves wiring and assertions as placeholders. [PR #183](https://github.com/FregataOrg/ocudu-ue/pull/183) uses <code>tests/unittests/ue/loopback/</code>, the pairwise L2 test directory recorded in [ADR 0002](../adr/0002-repo-layout.md#directories). |
| Phase 1a [#36](https://github.com/FregataOrg/ocudu-ue/issues/36), [#39](https://github.com/FregataOrg/ocudu-ue/issues/39), [#40](https://github.com/FregataOrg/ocudu-ue/issues/40), [#41](https://github.com/FregataOrg/ocudu-ue/issues/41), [#65](https://github.com/FregataOrg/ocudu-ue/issues/65) | Reuse FAPI boundary types and the dummy adaptor's slot bookkeeping. Public FAPI fields (`ul_pusch_data`, `dl_pdsch_pdu` codeword RV/TBS, and `pdsch_context::get_h_id()` / `is_new_data()`) cover most Phase 1a grant/HARQ data while deferring DCI unpacking to #110, but DL HARQ timing (`k1` in `pdsch_context`, `harq_feedback_timing` in `pdcch_context`) is private/formatter-only. #36 (design question 13) should choose explicitly between a `type:upstream` getter or deriving DL HARQ timing from PUCCH PDUs in `UL_TTI.request` (as #41 step 4 does). Drive #65 slot completion with the manual clock. |
| Phase 1a [#37](https://github.com/FregataOrg/ocudu-ue/issues/37), [#45](https://github.com/FregataOrg/ocudu-ue/issues/45) | Use the baseline's `manual_task_worker` and slot-driven timer ticks for deterministic tests. Both DU simulators poll for slot results with sleeps. <code>include/ocudu/support/executors/run_loop.h</code> exists only in the planning snapshot (`ea1f0feb`). |
| Phase 1a [#47](https://github.com/FregataOrg/ocudu-ue/issues/47), [#48](https://github.com/FregataOrg/ocudu-ue/issues/48), [#52](https://github.com/FregataOrg/ocudu-ue/issues/52), [#53](https://github.com/FregataOrg/ocudu-ue/issues/53) | Use the gNB DL-SCH and RAR assemblers as byte-level test peers, and the gNB UL parser and BSR decoder to check UE output. Shared RAN supplies the DL LCID definitions and BSR formats. The UL LCID table is private to gNB MAC and the SR opportunity helper accepts scheduler BWP configuration. |
| Phase 1a [#56](https://github.com/FregataOrg/ocudu-ue/issues/56) and Phase 1b [#78](https://github.com/FregataOrg/ocudu-ue/issues/78) | The network-side RRC setup procedure takes the NAS PDU from SetupComplete and constructs the Initial UE Message. Subsequent NAS transfer is visible in the RRC message handlers and NGAP implementation. Use generated RRC ASN.1 on the UE and keep NGAP in the gNB or AMF fixture. |
| Phase 1a [#62](https://github.com/FregataOrg/ocudu-ue/issues/62), [#63](https://github.com/FregataOrg/ocudu-ue/issues/63) | Follow `tests/fuzz/README.md` and `tests/fuzz/Dockerfile` for infrastructure. The planning snapshot's MAC UL fuzzer exercises gNB receive processing, and the audited RRC UE fuzzer targets the gNB's per-UE RRC endpoint. Add the handset-side targets under the UE test roots. |
| Phase 1b [#83](https://github.com/FregataOrg/ocudu-ue/issues/83), [#84](https://github.com/FregataOrg/ocudu-ue/issues/84) | Build stateful NAS on top of the scripted N2 double. For ping, use real CU-UP with a wired F1-U path and a fake UPF. GTP-U header helpers and the PDU session container implementations supply the network-side packet and QFI reference. |
| Phase 1b [#85](https://github.com/FregataOrg/ocudu-ue/issues/85) | Use the combined DU-high/CU-CP fixture as a topology reference. It has a null DU F1-U gateway at `tests/integrationtests/du_high_cu/du_high_cu_test_simulator.cpp` line 159 and a sleep-based slot loop at line 195. Follow the `cu_up_sim` F1-U stub wiring in `tests/integrationtests/du_high/test_utils/du_high_env_simulator.cpp` line 114 when connecting real CU-UP, and drive slot completion with manual workers. |
| Phase 1b [#89](https://github.com/FregataOrg/ocudu-ue/issues/89) | Reconcile the proposed <code>apps/ue_vl1/</code> directory and `oue_vl1` executable with ADR 0002's `apps/ue` directory and `oue` executable for the combined Open5GS test. |
| Phase 1c [#91](https://github.com/FregataOrg/ocudu-ue/issues/91), [#98](https://github.com/FregataOrg/ocudu-ue/issues/98), [#99](https://github.com/FregataOrg/ocudu-ue/issues/99), [#101](https://github.com/FregataOrg/ocudu-ue/issues/101) | Start from the multi-DU fixture for F1 topology, the NGAP handover procedures for N2, and the scripted Xn gateway for per-CU checks. N2 needs AMF handover state and a UPF tunnel switch. Xn E2E needs a link between two real CU-CPs and a data-forwarding path. |
| Phase 1c [#92](https://github.com/FregataOrg/ocudu-ue/issues/92) | Use the combined fixture's multiple DUs under one CU-CP as a topology reference. Expose each cell through its virtual L1 sector, then check that changing the serving cell routes PRACH to the selected sector. |
| Phase 2a [#104](https://github.com/FregataOrg/ocudu-ue/issues/104) | The archived <code>lib/ue/virtual_ru/</code> proposal falls outside the default ADR 0002 areas. Resolve the virtual RU's placement in #104. |
| Phase 2a [#107](https://github.com/FregataOrg/ocudu-ue/issues/107), [#109](https://github.com/FregataOrg/ocudu-ue/issues/109), [#110](https://github.com/FregataOrg/ocudu-ue/issues/110), [#118](https://github.com/FregataOrg/ocudu-ue/issues/118) | Reuse common/UE-specific candidate enumeration and DCI size calculations in shared RAN. Use the packers as reference encoders for UE unpacking. The in-tree BLER harness is under `tests/integrationtests/phy/upper/channel_processors`. Keep the MAC-boundary doubles for control setup and connect real PHY processors or grids for waveform checks. |
| Phase 2b [#128](https://github.com/FregataOrg/ocudu-ue/issues/128), [#129](https://github.com/FregataOrg/ocudu-ue/issues/129) | Compose shared OFDM and PRACH primitives with the UE's DL RX and UL TX timing. Existing DU fixtures supply slot/indication scenarios at the MAC boundary. Split 8 requires the time-domain stimulus and radio timing that those fixtures bypass. |
| Phase 3 [#147](https://github.com/FregataOrg/ocudu-ue/issues/147) | The proposed <code>lib/ue/at/</code> directory falls outside the default ADR 0002 areas. Reconcile naming and placement for the AT command server in #147. |

## Planning path map

Baseline gaps include the planning snapshot's MAC UL fuzzer and newer executor and PHY test helpers.

Run `python3 docs/ue/audit/code_reaudit.py paths` to re-extract from the pinned tree. Run
`python3 docs/ue/audit/code_reaudit.py verify` to regenerate and compare both tables, check the exact inventory file
set, and verify backticked filesystem paths against the audited Git tree. The report and generator were added by this
audit, so verification recognizes those two paths separately.

If the planning snapshot is absent in a single-branch or shallow clone, fetch it by full SHA from the fork.

```sh
git fetch --depth=1 origin ea1f0febff328fde4ddf3b288328ce7f8409ec04
```

The extractor visits every tracked planning file, including all six primary inputs (the plan, module audit sheets,
test strategy, catalog sheets, and both skeletons). It also reads the planning index, raw JSON audit data, spec index,
and archived issue definitions. It scans prose, tables, links, includes, snippets, CSV cells, and decoded JSON keys
and strings. It removes line-number suffixes, expands brace-listed extensions, and deduplicates repeated spellings
across sources. Source numbers identify the input files. URLs, third-party or private-repository paths, host paths and
generated build outputs are outside the repository path map. Foreign source paths were identified from the planning
references without consulting external source code.

A leading include namespace, document-relative name, or truncated basename is resolved using the source context and
tree. Shorthand with several matching candidates lists the possible destinations. Bare <code>Dockerfile</code> refers to
`tests/fuzz/Dockerfile` in the fuzzing notes. The UE development image has its own `docker/ue/Dockerfile` citation.
`README.md` covers the repository index and the planning index linked from the archived planning documents.
Globs resolve to their matches or an existing anchor for broad patterns. `exact`
means the repository-relative spelling exists after removing a trailing slash. **moved / renamed** covers Git-detected
renames and corrected historical citations. Citation corrections include the BLER harness path, issue-template
extensions and <code>lib/fapi</code>. FAPI interfaces are header-only at this revision. The preset directory was an
alternative to the root preset file. The three E2SM-CCC source citations in the planning snapshot correspond to a
single `lib/asn1/e2sm/e2sm_ccc.cpp` in the audited tree, which contains codecs for the matching E2SM-CCC types.
`missing` means the cited asset has no verified equivalent in this tree. Where the file can be located in the planning
snapshot, its historical presence is shown. The two revision columns say `yes` for the direct spelling,
`via mapping` for a resolved spelling, `match` for a matching pattern, and use a dash when unresolved in that revision.

UE entries use **already created**, **planned (ADR 0002)**, **superseded by ADR 0002**, or **outside ADR 0002**.
The ADR provides the UE source and test roots, plus the shared NAS exception. **Outside ADR 0002** points to the
issue that owns the placement decision. **Planned** records the UE development guide from #18.
Destinations shown in HTML code tags are historical-only or proposed. The report itself is marked created with this
audit.
[ADR 0002](../adr/0002-repo-layout.md).

| Path status | Spellings |
| --- | ---: |
| already created | 38 |
| exact | 924 |
| missing | 8 |
| moved / renamed | 13 |
| outside ADR 0002 | 10 |
| planned | 1 |
| planned (ADR 0002) | 79 |
| resolved pattern | 102 |
| resolved shorthand | 474 |
| superseded by ADR 0002 | 5 |
| **Total** | **1,654** |

### Planning inputs

1. `docs/ue/planning/README.md`
2. `docs/ue/planning/REUSE.toml`
3. `docs/ue/planning/data/audit_raw_report.json`
4. `docs/ue/planning/data/test_audit_raw_report.json`
5. `docs/ue/planning/implementation_plan.md`
6. `docs/ue/planning/issue_generator/README.md`
7. `docs/ue/planning/issue_generator/build.py`
8. `docs/ue/planning/issue_generator/defs/__init__.py`
9. `docs/ue/planning/issue_generator/defs/common.py`
10. `docs/ue/planning/issue_generator/defs/m_p0.py`
11. `docs/ue/planning/issue_generator/defs/m_p1a.py`
12. `docs/ue/planning/issue_generator/defs/m_p1b.py`
13. `docs/ue/planning/issue_generator/defs/m_p1c.py`
14. `docs/ue/planning/issue_generator/defs/m_p2a.py`
15. `docs/ue/planning/issue_generator/defs/m_p2b.py`
16. `docs/ue/planning/issue_generator/defs/m_p3.py`
17. `docs/ue/planning/issue_generator/defs/m_prep.py`
18. `docs/ue/planning/issue_generator/import_issues.py`
19. `docs/ue/planning/issue_generator/import_state.json`
20. `docs/ue/planning/issue_generator/update_issues.py`
21. `docs/ue/planning/module_audit/fapi_hook_mapping.csv`
22. `docs/ue/planning/module_audit/mvp_work_breakdown.csv`
23. `docs/ue/planning/module_audit/ocudu_lib_reuse.csv`
24. `docs/ue/planning/module_audit/oss_reference_map.csv`
25. `docs/ue/planning/spec_master_index/index.csv`
26. `docs/ue/planning/spec_master_index/manual_action_required.csv`
27. `docs/ue/planning/spec_master_index/version_survey.csv`
28. `docs/ue/planning/test_asset_catalog/ci_sanitizer_rt_config.csv`
29. `docs/ue/planning/test_asset_catalog/integration_test_blueprints.csv`
30. `docs/ue/planning/test_asset_catalog/phase_test_matrix.csv`
31. `docs/ue/planning/test_asset_catalog/reusable_test_doubles.csv`
32. `docs/ue/planning/test_strategy_and_harness_design.md`
33. `docs/ue/planning/ue_l1_l2_interface_draft.md`
34. `docs/ue/planning/ue_test_harness_skeleton.md`

### Path mappings

| Path in planning documents | Path in this repository | Status | Baseline | Planning snapshot | Sources |
| --- | --- | --- | --- | --- | --- |
<!-- path map rows -->
| <code>*_factories.h</code> | `apps`<br>`include`<br>`lib`<br>`tests` | resolved pattern | match | match | 17 |
| <code>*_factory.h</code> | `apps`<br>`include`<br>`lib`<br>`tests` | resolved pattern | match | match | 17 |
| <code>*_test_data.h</code> | `tests/unittests/ran/prach/prach_configuration_test_data.h`<br>`tests/unittests/scheduler/common_scheduling/prach_scheduler_test_data.h` | resolved pattern | match | match | 17 |
| <code>*_vectortest.cpp</code> | `tests/unittests/scheduler/common_scheduling/prach_scheduler_vectortest.cpp` | resolved pattern | match | match | 17 |
| <code>../../../support/resource_grid_test_doubles.h</code> | `tests/unittests/phy/support/resource_grid_test_doubles.h` | resolved shorthand | via mapping | via mapping | 4 |
| <code>../../rx_buffer_test_doubles.h</code> | `tests/unittests/phy/upper/rx_buffer_test_doubles.h` | resolved shorthand | via mapping | via mapping | 4 |
| <code>../../signal_processors/pusch/dmrs_pusch_estimator_test_doubles.h</code> | `tests/unittests/phy/upper/signal_processors/pusch/dmrs_pusch_estimator_test_doubles.h` | resolved shorthand | via mapping | via mapping | 4 |
| <code>../../signal_processors/ssb/dmrs_pbch_processor_doubles.h</code> | `tests/unittests/phy/upper/signal_processors/ssb/dmrs_pbch_processor_doubles.h` | resolved shorthand | via mapping | via mapping | 4 |
| <code>../../signal_processors/ssb/pss_processor_doubles.h</code> | `tests/unittests/phy/upper/signal_processors/ssb/pss_processor_doubles.h` | resolved shorthand | via mapping | via mapping | 4 |
| <code>../../signal_processors/ssb/sss_processor_doubles.h</code> | `tests/unittests/phy/upper/signal_processors/ssb/sss_processor_doubles.h` | resolved shorthand | via mapping | via mapping | 4 |
| <code>../adr/</code> | `docs/ue/adr` | resolved shorthand | — | — | 1 |
| <code>../adr/0001-ocudu-baseline.md</code> | `docs/ue/adr/0001-ocudu-baseline.md` | resolved shorthand | — | — | 1 |
| <code>../adr/0002-repo-layout.md</code> | `docs/ue/adr/0002-repo-layout.md` | resolved shorthand | — | — | 1 |
| <code>../specs.md</code> | `docs/ue/specs.md` | resolved shorthand | — | — | 1 |
| <code>../uci/uci_decoder_test_doubles.h</code> | `tests/unittests/phy/upper/channel_processors/uci/uci_decoder_test_doubles.h` | resolved shorthand | via mapping | via mapping | 4 |
| <code>.claude/skills/ue-issue/SKILL.md</code> | `.claude/skills/ue-issue/SKILL.md` | exact | — | — | 6 |
| <code>.coderabbit.yaml</code> | `.coderabbit.yaml` | exact | yes | yes | 17 |
| <code>.github/ISSUE_TEMPLATE/ue_design.yml</code> | `.github/ISSUE_TEMPLATE/ue_design.md` | moved / renamed | — | — | 17 |
| <code>.github/ISSUE_TEMPLATE/ue_task.yml</code> | `.github/ISSUE_TEMPLATE/ue_task.md` | moved / renamed | — | — | 17 |
| <code>.github/PULL_REQUEST_TEMPLATE.md</code> | `.github/PULL_REQUEST_TEMPLATE.md` | exact | — | — | 17 |
| <code>.github/workflows/ccpp.yml</code> | `.github/workflows/ccpp.yml` | exact | yes | yes | 4, 17 |
| <code>.github/workflows/docker.yml</code> | `.github/workflows/docker.yml` | exact | yes | yes | 17 |
| <code>.github/workflows/ue_nightly.yml</code> | `.github/workflows/ue_nightly.yml` | already created | — | — | 17 |
| <code>.github/workflows/ue_pr.yml</code> | `.github/workflows/ue_pr.yml` | already created | — | — | 17 |
| <code>.github/workflows/ue_quality.yml</code> | `.github/workflows/ue_quality.yml` | already created | — | — | 17 |
| <code>.gitlab-ci.yml</code> | `.gitlab-ci.yml` | exact | yes | yes | 4, 17 |
| <code>.gitlab/</code> | `.gitlab` | exact | yes | yes | 17 |
| <code>.gitlab/CODEOWNERS</code> | `.gitlab/CODEOWNERS` | exact | yes | yes | 4 |
| <code>.gitlab/README.md</code> | `.gitlab/README.md` | exact | yes | yes | 4 |
| <code>.gitlab/ci-shared/build.yml</code> | `.gitlab/ci-shared/build.yml` | exact | yes | yes | 4 |
| <code>.gitlab/ci/ai.yml</code> | `.gitlab/ci/ai.yml` | exact | yes | yes | 4 |
| <code>.gitlab/ci/build.yml</code> | `.gitlab/ci/build.yml` | exact | yes | yes | 4 |
| <code>.gitlab/ci/builders/.gitlab-ci.yml</code> | `.gitlab/ci/builders/.gitlab-ci.yml` | exact | yes | yes | 4 |
| <code>.gitlab/ci/builders/add_junit_properties.py</code> | `.gitlab/ci/builders/add_junit_properties.py` | exact | yes | yes | 4 |
| <code>.gitlab/ci/builders/archlinux/Dockerfile</code> | `.gitlab/ci/builders/archlinux/Dockerfile` | exact | yes | yes | 4 |
| <code>.gitlab/ci/builders/changed_tests.py</code> | `.gitlab/ci/builders/changed_tests.py` | exact | yes | yes | 4, 28, 32 |
| <code>.gitlab/ci/builders/codechecker/Dockerfile</code> | `.gitlab/ci/builders/codechecker/Dockerfile` | exact | yes | yes | 4 |
| <code>.gitlab/ci/builders/codechecker/cppcheck_suppress_unspecified.py</code> | `.gitlab/ci/builders/codechecker/cppcheck_suppress_unspecified.py` | exact | yes | yes | 4 |
| <code>.gitlab/ci/builders/codechecker/static-analyzer-test.sh</code> | `.gitlab/ci/builders/codechecker/static-analyzer-test.sh` | exact | yes | yes | 4 |
| <code>.gitlab/ci/builders/codechecker/static-analyzer.sh</code> | `.gitlab/ci/builders/codechecker/static-analyzer.sh` | exact | yes | yes | 4 |
| <code>.gitlab/ci/builders/codechecker/validate_analysis.py</code> | `.gitlab/ci/builders/codechecker/validate_analysis.py` | exact | yes | yes | 4 |
| <code>.gitlab/ci/builders/debian/Dockerfile</code> | `.gitlab/ci/builders/debian/Dockerfile` | exact | yes | yes | 4 |
| <code>.gitlab/ci/builders/fedora/Dockerfile</code> | `.gitlab/ci/builders/fedora/Dockerfile` | exact | yes | yes | 4 |
| <code>.gitlab/ci/builders/get_available_cores.sh</code> | `.gitlab/ci/builders/get_available_cores.sh` | exact | yes | yes | 4 |
| <code>.gitlab/ci/builders/print_help_recursively.py</code> | `.gitlab/ci/builders/print_help_recursively.py` | exact | yes | yes | 4 |
| <code>.gitlab/ci/builders/pyproject.toml</code> | `.gitlab/ci/builders/pyproject.toml` | exact | yes | yes | 4 |
| <code>.gitlab/ci/builders/version.yml</code> | `.gitlab/ci/builders/version.yml` | exact | yes | yes | 4 |
| <code>.gitlab/ci/buildkit-cli/.gitlab-ci.yml</code> | `.gitlab/ci/buildkit-cli/.gitlab-ci.yml` | exact | yes | yes | 4 |
| <code>.gitlab/ci/buildkit-cli/Dockerfile</code> | `.gitlab/ci/buildkit-cli/Dockerfile` | exact | yes | yes | 4 |
| <code>.gitlab/ci/buildkit-cli/buildctl-daemonless.sh</code> | `.gitlab/ci/buildkit-cli/buildctl-daemonless.sh` | exact | yes | yes | 4 |
| <code>.gitlab/ci/compose.yml</code> | `.gitlab/ci/compose.yml` | exact | yes | yes | 4 |
| <code>.gitlab/ci/deploy/.gitlab-ci.yml</code> | `.gitlab/ci/deploy/.gitlab-ci.yml` | exact | yes | yes | 4 |
| <code>.gitlab/ci/deploy/image-build-rh.yml</code> | `.gitlab/ci/deploy/image-build-rh.yml` | exact | yes | yes | 4 |
| <code>.gitlab/ci/deploy/image-build.yml</code> | `.gitlab/ci/deploy/image-build.yml` | exact | yes | yes | 4 |
| <code>.gitlab/ci/deploy/image-matrix.yml</code> | `.gitlab/ci/deploy/image-matrix.yml` | exact | yes | yes | 4 |
| <code>.gitlab/ci/deploy/promote-stable-preflight.yml</code> | `.gitlab/ci/deploy/promote-stable-preflight.yml` | exact | yes | yes | 4 |
| <code>.gitlab/ci/deploy/validate_vendor_spdx.sh</code> | `.gitlab/ci/deploy/validate_vendor_spdx.sh` | exact | yes | yes | 4 |
| <code>.gitlab/ci/scorecard.yml</code> | `.gitlab/ci/scorecard.yml` | exact | yes | yes | 4 |
| <code>.reuse/</code> | `.reuse` | exact | yes | yes | 17 |
| <code>.reuse/annotate-alt.txt</code> | `.reuse/annotate-alt.txt` | exact | yes | yes | 17 |
| <code>/cmake/scripts/gtest_xml_launcher.sh</code> | `cmake/scripts/gtest_xml_launcher.sh` | resolved shorthand | yes | yes | 4 |
| <code>/cmake/ubsan_ignorelist.txt</code> | `cmake/ubsan_ignorelist.txt` | resolved shorthand | yes | yes | 4 |
| <code>/lib/phy/generic_functions/dft_hwy</code> | `lib/phy/generic_functions/dft_hwy` | resolved shorthand | yes | yes | 4 |
| <code>/tests/test_doubles/utils</code> | `tests/test_doubles/utils` | resolved shorthand | yes | yes | 4 |
| <code>04_Codebase_Audit_and_Plan/ue_l1_l2_interface_draft.md</code> | `docs/ue/planning/ue_l1_l2_interface_draft.md` | moved / renamed | — | — | 34 |
| <code>AGENTS.md</code> | `AGENTS.md` | exact | yes | yes | 17 |
| <code>CHANGELOG</code> | `CHANGELOG` | exact | yes | yes | 17 |
| <code>CLAUDE.md</code> | `CLAUDE.md` | exact | yes | yes | 17 |
| <code>CMakeLists.txt</code> | `CMakeLists.txt` | exact | yes | yes | 4, 17, 28, 32 |
| <code>CMakePresets.json</code> | `CMakePresets.json` | exact | — | — | 17 |
| <code>CONTRIBUTING.md</code> | `CONTRIBUTING.md` | exact | yes | yes | 17 |
| <code>CONTRIBUTORS.md</code> | `CONTRIBUTORS.md` | exact | yes | yes | 17 |
| <code>Dockerfile</code> | `tests/fuzz/Dockerfile` | resolved shorthand | via mapping | via mapping | 17 |
| <code>LICENSE</code> | `LICENSE` | exact | yes | yes | 17 |
| <code>LICENSES/</code> | `LICENSES` | exact | yes | yes | 17 |
| <code>README.md</code> | `README.md`<br>`docs/ue/planning/README.md` | resolved shorthand | yes | yes | 5, 17, 32, 33, 34 |
| <code>REUSE.toml</code> | `REUSE.toml` | exact | yes | yes | 1, 2, 17 |
| <code>add_junit_properties.py</code> | `.gitlab/ci/builders/add_junit_properties.py` | resolved shorthand | via mapping | via mapping | 4 |
| <code>add_users.py</code> | `docker/open5gs/add_users.py` | resolved shorthand | via mapping | via mapping | 17 |
| <code>apps/CMakeLists.txt</code> | `apps/CMakeLists.txt` | exact | yes | yes | 17 |
| <code>apps/examples/phy/</code> | `apps/examples/phy` | exact | yes | yes | 15 |
| <code>apps/examples/phy/lower_phy_example_factory.*</code> | `apps/examples/phy/lower_phy_example_factory.cpp`<br>`apps/examples/phy/lower_phy_example_factory.h` | resolved pattern | match | match | 15 |
| <code>apps/examples/phy/upper_phy_ssb_example.*</code> | `apps/examples/phy/upper_phy_ssb_example.cpp`<br>`apps/examples/phy/upper_phy_ssb_example.h` | resolved pattern | match | match | 15 |
| <code>apps/gnb</code> | `apps/gnb` | exact | yes | yes | 12 |
| <code>apps/gnb/</code> | `apps/gnb` | exact | yes | yes | 12 |
| <code>apps/helpers</code> | `apps/helpers` | exact | yes | yes | 12 |
| <code>apps/helpers/logger</code> | `apps/helpers/logger` | exact | yes | yes | 12 |
| <code>apps/helpers/metrics</code> | `apps/helpers/metrics` | exact | yes | yes | 12 |
| <code>apps/services</code> | `apps/services` | exact | yes | yes | 12 |
| <code>apps/services/*</code> | `apps/services` | resolved pattern | match | match | 12 |
| <code>apps/services/worker_manager</code> | `apps/services/worker_manager` | exact | yes | yes | 15 |
| <code>apps/ue/</code> | `apps/ue` | already created | — | — | 12, 17 |
| <code>apps/ue/CMakeLists.txt</code> | `apps/ue/CMakeLists.txt` | already created | — | — | 17 |
| <code>apps/ue/ue.cpp</code> | `apps/ue/ue.cpp` | already created | — | — | 17 |
| <code>apps/ue_vl1/</code> | `apps/ue` | superseded by ADR 0002 | — | — | 12 |
| <code>apps/units/flexible_o_du/o_du_high/du_high/du_high_config_cli11_schema.h</code> | `apps/units/flexible_o_du/o_du_high/du_high/du_high_config_cli11_schema.h` | exact | yes | yes | 4 |
| <code>apps/units/flexible_o_du/o_du_high/du_high/du_high_config_translators.h</code> | `apps/units/flexible_o_du/o_du_high/du_high/du_high_config_translators.h` | exact | yes | yes | 4 |
| <code>apps/units/flexible_o_du/split_helpers/fapi_dummy/</code> | `apps/units/flexible_o_du/split_helpers/fapi_dummy` | exact | yes | yes | 11, 12 |
| <code>apps/units/flexible_o_du/split_helpers/fapi_dummy/*</code> | `apps/units/flexible_o_du/split_helpers/fapi_dummy/fapi_dummy_o_du_factory.cpp`<br>`apps/units/flexible_o_du/split_helpers/fapi_dummy/fapi_dummy_o_du_factory.h`<br>`apps/units/flexible_o_du/split_helpers/fapi_dummy/fapi_dummy_o_du_impl.cpp`<br>`apps/units/flexible_o_du/split_helpers/fapi_dummy/fapi_dummy_o_du_impl.h`<br>`apps/units/flexible_o_du/split_helpers/fapi_dummy/fapi_dummy_unit_config.h` | resolved pattern | match | match | 12 |
| <code>asn1_ap_utils.cpp</code> | `lib/asn1/asn1_ap_utils.cpp` | resolved shorthand | via mapping | via mapping | 3 |
| <code>asn1_bit_ref.cpp</code> | `lib/asn1/asn1_bit_ref.cpp` | resolved shorthand | via mapping | via mapping | 3 |
| <code>asn1_codec.cpp</code> | `lib/asn1/asn1_codec.cpp` | resolved shorthand | via mapping | via mapping | 3 |
| <code>asn1_containers.cpp</code> | `lib/asn1/asn1_containers.cpp` | resolved shorthand | via mapping | via mapping | 3 |
| <code>asn1_json.cpp</code> | `lib/asn1/asn1_json.cpp` | resolved shorthand | via mapping | via mapping | 3 |
| <code>asn1_openapi_codec.cpp</code> | — | missing | — | via mapping<br><code>lib/asn1/asn1_openapi_codec.cpp</code> | 3 |
| <code>asn1_per.cpp</code> | `lib/asn1/asn1_per.cpp` | resolved shorthand | via mapping | via mapping | 3 |
| <code>asn1_types.cpp</code> | `lib/asn1/asn1_types.cpp` | resolved shorthand | via mapping | via mapping | 3 |
| <code>audit_raw_report.json</code> | `docs/ue/planning/data/audit_raw_report.json` | resolved shorthand | — | — | 1, 5 |
| <code>band_helper.h</code> | `include/ocudu/ran/band_helper.h` | resolved shorthand | via mapping | via mapping | 15 |
| <code>bcch_bch_msg.cpp</code> | `lib/asn1/rrc_nr/bcch_bch_msg.cpp` | resolved shorthand | via mapping | via mapping | 3 |
| <code>bcch_dl_sch_msg.cpp</code> | `lib/asn1/rrc_nr/bcch_dl_sch_msg.cpp` | resolved shorthand | via mapping | via mapping | 3 |
| <code>bcd_helper.h</code> | `include/ocudu/ran/bcd_helper.h` | resolved shorthand | via mapping | via mapping | 12 |
| <code>build.py</code> | `docs/ue/planning/issue_generator/build.py` | resolved shorthand | — | — | 6 |
| <code>bwp_cfg.cpp</code> | `lib/asn1/rrc_nr/bwp_cfg.cpp` | resolved shorthand | via mapping | via mapping | 3 |
| <code>bwp_configuration.h</code> | `include/ocudu/ran/bwp/bwp_configuration.h` | resolved shorthand | via mapping | via mapping | 11 |
| <code>cce_to_prb_mapping.h</code> | `include/ocudu/ran/pdcch/cce_to_prb_mapping.h` | resolved shorthand | via mapping | via mapping | 14 |
| <code>ccpp.yml</code> | `.github/workflows/ccpp.yml` | resolved shorthand | via mapping | via mapping | 17 |
| <code>cell_group_config.cpp</code> | `lib/asn1/rrc_nr/cell_group_config.cpp` | resolved shorthand | via mapping | via mapping | 3 |
| <code>channel_precoder_test.cpp</code> | `tests/unittests/phy/generic_functions/precoding/channel_precoder_test.cpp` | resolved shorthand | via mapping | via mapping | 4 |
| <code>ciphering.h</code> | `include/ocudu/security/ciphering.h` | resolved shorthand | via mapping | via mapping | 12 |
| <code>cmake/modules/FindBackward.cmake</code> | `cmake/modules/FindBackward.cmake` | exact | yes | yes | 1, 4 |
| <code>cmake/modules/FindMKL.cmake</code> | `cmake/modules/FindMKL.cmake` | exact | yes | yes | 4 |
| <code>cmake/modules/FindYAMLCPP.cmake</code> | `cmake/modules/FindYAMLCPP.cmake` | exact | yes | yes | 4 |
| <code>cmake/modules/gtest_requirements.cmake</code> | `cmake/modules/gtest_requirements.cmake` | exact | yes | yes | 4, 17 |
| <code>cmake/ubsan_ignorelist.txt</code> | `cmake/ubsan_ignorelist.txt` | exact | yes | yes | 28, 32 |
| <code>cmake/ue_presets/</code> | `CMakePresets.json` | moved / renamed | — | — | 17 |
| <code>common.cpp</code> | `lib/asn1/rrc_nr/common.cpp` | resolved shorthand | via mapping | via mapping | 3 |
| <code>compare_sequences.h</code> | `tests/unittests/support/compare_sequences.h` | moved / renamed | via mapping | via mapping<br><code>tests/test_doubles/utils/compare_sequences.h</code> | 4, 31, 32 |
| <code>config/bwp_configuration.h</code> | `include/ocudu/scheduler/config/bwp_configuration.h` | resolved shorthand | via mapping | via mapping | 23 |
| <code>configs/gnb_rf_b200_tdd_n78_20mhz.yml</code> | `configs/gnb_rf_b200_tdd_n78_20mhz.yml` | exact | yes | yes | 16 |
| <code>configs/gnb_rf_b210_fdd_srsUE.yml</code> | `configs/gnb_rf_b210_fdd_srsUE.yml` | exact | yes | yes | 16 |
| <code>configs/mobility.yml</code> | `configs/mobility.yml` | exact | yes | yes | 13 |
| <code>configs/testmode.yml</code> | `configs/testmode.yml` | exact | yes | yes | 17 |
| <code>configs/ue.yml</code> | <code>configs/ue.yml</code> | planned (ADR 0002) | — | — | 12 |
| <code>configs/ue_zmq.yml</code> | <code>configs/ue_zmq.yml</code> | planned (ADR 0002) | — | — | 15 |
| <code>configs/xnap.yml</code> | `configs/xnap.yml` | exact | yes | yes | 13 |
| <code>crc_indication.h</code> | `include/ocudu/fapi/p7/messages/crc_indication.h` | resolved shorthand | via mapping | via mapping | 21 |
| <code>cu_cp/</code> | `lib/cu_cp` | resolved shorthand | via mapping | via mapping | 5 |
| <code>cu_cp_inter_cu_ng_handover_test.cpp</code> | `tests/unittests/cu_cp/cu_cp_inter_cu_ng_handover_test.cpp` | resolved shorthand | via mapping | via mapping | 13 |
| <code>cu_cp_inter_cu_xn_handover_test.cpp</code> | `tests/unittests/cu_cp/cu_cp_inter_cu_xn_handover_test.cpp` | resolved shorthand | via mapping | via mapping | 13 |
| <code>cu_cp_intra_du_handover_test.cpp</code> | `tests/unittests/cu_cp/cu_cp_intra_du_handover_test.cpp` | resolved shorthand | via mapping | via mapping | 13 |
| <code>cu_up/</code> | `lib/cu_up` | resolved shorthand | via mapping | via mapping | 5 |
| <code>data/*.json</code> | `docs/ue/planning/data/audit_raw_report.json`<br>`docs/ue/planning/data/test_audit_raw_report.json` | resolved pattern | — | — | 2 |
| <code>data/audit_raw_report.json</code> | `docs/ue/planning/data/audit_raw_report.json` | resolved shorthand | — | — | 1 |
| <code>data/test_audit_raw_report.json</code> | `docs/ue/planning/data/test_audit_raw_report.json` | resolved shorthand | — | — | 1 |
| <code>defs/common.py</code> | `docs/ue/planning/issue_generator/defs/common.py` | resolved shorthand | — | — | 6 |
| <code>defs/m_*.py</code> | `docs/ue/planning/issue_generator/defs/m_p0.py`<br>`docs/ue/planning/issue_generator/defs/m_p1a.py`<br>`docs/ue/planning/issue_generator/defs/m_p1b.py`<br>`docs/ue/planning/issue_generator/defs/m_p1c.py`<br>`docs/ue/planning/issue_generator/defs/m_p2a.py`<br>`docs/ue/planning/issue_generator/defs/m_p2b.py`<br>`docs/ue/planning/issue_generator/defs/m_p3.py`<br>`docs/ue/planning/issue_generator/defs/m_prep.py` | resolved pattern | — | — | 6 |
| <code>dft_processor_hwy_test.cpp</code> | `tests/unittests/phy/generic_functions/dft_processor_hwy_test.cpp` | resolved shorthand | via mapping | via mapping | 4 |
| <code>dft_processor_test.cpp</code> | `tests/unittests/phy/generic_functions/dft_processor_test.cpp` | resolved shorthand | via mapping | via mapping | 4 |
| <code>dl_ccch_msg.cpp</code> | `lib/asn1/rrc_nr/dl_ccch_msg.cpp` | resolved shorthand | via mapping | via mapping | 3 |
| <code>dl_ccch_msg_ies.cpp</code> | `lib/asn1/rrc_nr/dl_ccch_msg_ies.cpp` | resolved shorthand | via mapping | via mapping | 3 |
| <code>dl_dcch_msg.cpp</code> | `lib/asn1/rrc_nr/dl_dcch_msg.cpp` | resolved shorthand | via mapping | via mapping | 3 |
| <code>dl_dcch_msg_ies.cpp</code> | `lib/asn1/rrc_nr/dl_dcch_msg_ies.cpp` | resolved shorthand | via mapping | via mapping | 3 |
| <code>dl_pdsch_pdu.h</code> | `include/ocudu/fapi/p7/messages/dl_pdsch_pdu.h` | resolved shorthand | via mapping | via mapping | 11 |
| <code>dl_sch_pdu_assembler.*</code> | `lib/mac/mac_dl/dl_sch_pdu_assembler.cpp`<br>`lib/mac/mac_dl/dl_sch_pdu_assembler.h` | resolved pattern | match | match | 11 |
| <code>dmrs_pdcch_processor_test_doubles.h</code> | `tests/unittests/phy/upper/signal_processors/pdcch/dmrs_pdcch_processor_test_doubles.h` | resolved shorthand | via mapping | via mapping | 4 |
| <code>docker.yml</code> | `.github/workflows/docker.yml`<br>`.gitlab/ci-shared/docker.yml` | resolved shorthand | via mapping | via mapping | 17 |
| <code>docker/docker-compose.yml</code> | `docker/docker-compose.yml` | exact | yes | yes | 12, 15 |
| <code>docker/open5gs/</code> | `docker/open5gs` | exact | yes | yes | 12, 17 |
| <code>docker/open5gs/*</code> | `docker/open5gs` | resolved pattern | match | match | 12, 15 |
| <code>docker/scripts/install_dependencies.sh</code> | `docker/scripts/install_dependencies.sh` | exact | yes | yes | 17 |
| <code>docker/ue/</code> | `docker/ue` | already created | — | — | 12 |
| <code>docker/ue/Dockerfile</code> | `docker/ue/Dockerfile` | already created | — | — | 17 |
| <code>docker/ue/README.md</code> | `docker/ue/README.md` | already created | — | — | 17 |
| <code>docker/ue/zmq/</code> | <code>docker/ue/zmq</code> | planned (ADR 0002) | — | — | 15 |
| <code>docs/agents/code_comments.md</code> | `docs/agents/code_comments.md` | exact | yes | yes | 17 |
| <code>docs/agents/ue_development.md</code> | <code>docs/agents/ue_development.md</code><br>[#18](https://github.com/FregataOrg/ocudu-ue/issues/18) | planned | — | — | 17 |
| <code>docs/ue/</code> | `docs/ue` | already created | — | — | 17 |
| <code>docs/ue/README.md</code> | `docs/ue/README.md` | already created | — | — | 10, 17 |
| <code>docs/ue/adr/</code> | `docs/ue/adr` | already created | — | — | 5, 32, 33, 34 |
| <code>docs/ue/adr/0001-ocudu-baseline.md</code> | `docs/ue/adr/0001-ocudu-baseline.md` | already created | — | — | 17 |
| <code>docs/ue/adr/0002-repo-layout.md</code> | `docs/ue/adr/0002-repo-layout.md` | already created | — | — | 17 |
| <code>docs/ue/adr/0003-threading-model.md</code> | <code>docs/ue/adr/0003-threading-model.md</code> | planned (ADR 0002) | — | — | 11 |
| <code>docs/ue/audit/code-reaudit.md</code> | `docs/ue/audit/code-reaudit.md` | already created | — | — | 10, 17 |
| <code>docs/ue/audit/l2-base-link-closure.md</code> | `docs/ue/audit/l2-base-link-closure.md` | already created | — | — | 10 |
| <code>docs/ue/audit/phy-test-assets.md</code> | <code>docs/ue/audit/phy-test-assets.md</code> | planned (ADR 0002) | — | — | 17 |
| <code>docs/ue/audit/runtime-test-assets.md</code> | <code>docs/ue/audit/runtime-test-assets.md</code> | planned (ADR 0002) | — | — | 17 |
| <code>docs/ue/ci-runners.md</code> | <code>docs/ue/ci-runners.md</code> | planned (ADR 0002) | — | — | 15 |
| <code>docs/ue/clean-room.md</code> | `docs/ue/clean-room.md` | already created | — | — | 7, 17 |
| <code>docs/ue/conformance/matrix.md</code> | <code>docs/ue/conformance/matrix.md</code> | planned (ADR 0002) | — | — | 16 |
| <code>docs/ue/conformance/ts11-matrix.md</code> | <code>docs/ue/conformance/ts11-matrix.md</code> | planned (ADR 0002) | — | — | 16 |
| <code>docs/ue/conformance/ts34-matrix.md</code> | <code>docs/ue/conformance/ts34-matrix.md</code> | planned (ADR 0002) | — | — | 16 |
| <code>docs/ue/design/handover-test-infra.md</code> | <code>docs/ue/design/handover-test-infra.md</code> | planned (ADR 0002) | — | — | 13 |
| <code>docs/ue/design/host-interface.md</code> | <code>docs/ue/design/host-interface.md</code> | planned (ADR 0002) | — | — | 16 |
| <code>docs/ue/design/l1-l2-interface.md</code> | <code>docs/ue/design/l1-l2-interface.md</code> | planned (ADR 0002) | — | — | 11 |
| <code>docs/ue/design/phy-performance-targets.md</code> | <code>docs/ue/design/phy-performance-targets.md</code> | planned (ADR 0002) | — | — | 14 |
| <code>docs/ue/design/split-symmetry.md</code> | <code>docs/ue/design/split-symmetry.md</code> | planned (ADR 0002) | — | — | 14, 15 |
| <code>docs/ue/design/split72-interface.md</code> | <code>docs/ue/design/split72-interface.md</code> | planned (ADR 0002) | — | — | 14 |
| <code>docs/ue/dev-environment.md</code> | `docs/ue/dev-environment.md` | already created | — | — | 17 |
| <code>docs/ue/lab/usrp-cabled-setup.md</code> | <code>docs/ue/lab/usrp-cabled-setup.md</code> | planned (ADR 0002) | — | — | 16 |
| <code>docs/ue/licensing.md</code> | `docs/ue/licensing.md` | already created | — | — | 7, 17 |
| <code>docs/ue/reports/handover-phy.md</code> | <code>docs/ue/reports/handover-phy.md</code> | planned (ADR 0002) | — | — | 16 |
| <code>docs/ue/reports/phase0.md</code> | <code>docs/ue/reports/phase0.md</code> | planned (ADR 0002) | — | — | 10 |
| <code>docs/ue/reports/phase1.md</code> | <code>docs/ue/reports/phase1.md</code> | planned (ADR 0002) | — | — | 12 |
| <code>docs/ue/reports/phase1c.md</code> | <code>docs/ue/reports/phase1c.md</code> | planned (ADR 0002) | — | — | 13 |
| <code>docs/ue/reports/phase2a.md</code> | <code>docs/ue/reports/phase2a.md</code> | planned (ADR 0002) | — | — | 14 |
| <code>docs/ue/reports/phase2b.md</code> | <code>docs/ue/reports/phase2b.md</code> | planned (ADR 0002) | — | — | 15 |
| <code>docs/ue/reports/rrm-accuracy.md</code> | <code>docs/ue/reports/rrm-accuracy.md</code> | planned (ADR 0002) | — | — | 16 |
| <code>docs/ue/spec-baseline.md</code> | `docs/ue/spec-baseline.md` | already created | — | — | 7, 17 |
| <code>docs/ue/test-subscriber.md</code> | `docs/ue/test-subscriber.md` | already created | — | — | 17 |
| <code>docs/ue/testing.md</code> | `docs/ue/testing.md` | already created | — | — | 14, 17 |
| <code>docs/ue/third-party.md</code> | <code>docs/ue/third-party.md</code> | planned (ADR 0002) | — | — | 14, 17 |
| <code>du/</code> | `lib/du` | resolved shorthand | via mapping | via mapping | 5 |
| <code>du_high_sim_dependencies.h</code> | `tests/integrationtests/du_high/test_utils/du_high_sim_dependencies.h` | resolved shorthand | via mapping | via mapping | 4 |
| <code>du_high_ue_simulator.*</code> | `tests/integrationtests/du_high/test_utils/du_high_ue_simulator.cpp`<br>`tests/integrationtests/du_high/test_utils/du_high_ue_simulator.h` | resolved pattern | match | match | 17 |
| <code>du_high_ue_simulator.h</code> | `tests/integrationtests/du_high/test_utils/du_high_ue_simulator.h` | resolved shorthand | via mapping | via mapping | 4 |
| <code>du_high_worker_manager.h</code> | `tests/integrationtests/du_high/test_utils/du_high_worker_manager.h` | resolved shorthand | via mapping | via mapping | 4 |
| <code>dummy_phy_cell_operation_controller.h</code> | `tests/test_doubles/mac/dummy_phy_cell_operation_controller.h` | resolved shorthand | via mapping | via mapping | 31, 32 |
| <code>e1ap/e1ap.cpp</code> | `lib/asn1/e1ap/e1ap.cpp` | resolved shorthand | via mapping | via mapping | 3 |
| <code>e1ap/e1ap_ies.cpp</code> | `lib/asn1/e1ap/e1ap_ies.cpp` | resolved shorthand | via mapping | via mapping | 3 |
| <code>e1ap/e1ap_lists.cpp</code> | `lib/asn1/e1ap/e1ap_lists.cpp` | resolved shorthand | via mapping | via mapping | 3 |
| <code>e1ap/e1ap_pdu_contents.cpp</code> | `lib/asn1/e1ap/e1ap_pdu_contents.cpp` | resolved shorthand | via mapping | via mapping | 3 |
| <code>e2ap/common.cpp</code> | `lib/asn1/e2ap/common.cpp` | resolved shorthand | via mapping | via mapping | 3 |
| <code>e2ap/e2ap.cpp</code> | `lib/asn1/e2ap/e2ap.cpp` | resolved shorthand | via mapping | via mapping | 3 |
| <code>e2ap/e2ap_ies.cpp</code> | `lib/asn1/e2ap/e2ap_ies.cpp` | resolved shorthand | via mapping | via mapping | 3 |
| <code>e2ap/e2ap_lists.cpp</code> | `lib/asn1/e2ap/e2ap_lists.cpp` | resolved shorthand | via mapping | via mapping | 3 |
| <code>e2ap/e2ap_pdu_contents.cpp</code> | `lib/asn1/e2ap/e2ap_pdu_contents.cpp` | resolved shorthand | via mapping | via mapping | 3 |
| <code>e2sm/common.cpp</code> | `lib/asn1/e2sm/common.cpp` | resolved shorthand | via mapping | via mapping | 3 |
| <code>e2sm/e2sm.cpp</code> | `lib/asn1/e2sm/e2sm.cpp` | resolved shorthand | via mapping | via mapping | 3 |
| <code>e2sm/e2sm_common_ies.cpp</code> | `lib/asn1/e2sm/e2sm_common_ies.cpp` | resolved shorthand | via mapping | via mapping | 3 |
| <code>e2sm/e2sm_kpm_ies.cpp</code> | `lib/asn1/e2sm/e2sm_kpm_ies.cpp` | resolved shorthand | via mapping | via mapping | 3 |
| <code>e2sm/e2sm_lists.cpp</code> | `lib/asn1/e2sm/e2sm_lists.cpp` | resolved shorthand | via mapping | via mapping | 3 |
| <code>e2sm_ccc/e2sm_ccc.cpp</code> | `lib/asn1/e2sm/e2sm_ccc.cpp` | moved / renamed | via mapping | via mapping<br><code>lib/asn1/e2sm_ccc/e2sm_ccc.cpp</code> | 3 |
| <code>e2sm_ccc/e2sm_ccc_lists.cpp</code> | `lib/asn1/e2sm/e2sm_ccc.cpp` | moved / renamed | via mapping | via mapping<br><code>lib/asn1/e2sm_ccc/e2sm_ccc_lists.cpp</code> | 3 |
| <code>e2sm_ccc/e2sm_ccc_openapi.cpp</code> | `lib/asn1/e2sm/e2sm_ccc.cpp` | moved / renamed | via mapping | via mapping<br><code>lib/asn1/e2sm_ccc/e2sm_ccc_openapi.cpp</code> | 3 |
| <code>expected.h</code> | `include/ocudu/adt/expected.h` | resolved shorthand | via mapping | via mapping | 12 |
| <code>f1ap/</code> | `tests/test_doubles/f1ap` | resolved shorthand | via mapping | via mapping | 31 |
| <code>f1ap/common.cpp</code> | `lib/asn1/f1ap/common.cpp` | resolved shorthand | via mapping | via mapping | 3 |
| <code>f1ap/f1ap.cpp</code> | `lib/asn1/f1ap/f1ap.cpp` | resolved shorthand | via mapping | via mapping | 3 |
| <code>f1ap/f1ap_ies.cpp</code> | `lib/asn1/f1ap/f1ap_ies.cpp` | resolved shorthand | via mapping | via mapping | 3 |
| <code>f1ap/f1ap_lists.cpp</code> | `lib/asn1/f1ap/f1ap_lists.cpp` | resolved shorthand | via mapping | via mapping | 3 |
| <code>f1ap/f1ap_pdu_contents.cpp</code> | `lib/asn1/f1ap/f1ap_pdu_contents.cpp` | resolved shorthand | via mapping | via mapping | 3 |
| <code>f1ap/f1ap_pdu_contents_ue.cpp</code> | `lib/asn1/f1ap/f1ap_pdu_contents_ue.cpp` | resolved shorthand | via mapping | via mapping | 3 |
| <code>f1ap/f1ap_pdu_items.cpp</code> | `lib/asn1/f1ap/f1ap_pdu_items.cpp` | resolved shorthand | via mapping | via mapping | 3 |
| <code>fmt/base.h</code> | `external/fmt/include/fmt/base.h` | resolved shorthand | via mapping | via mapping | 3 |
| <code>fmt/format.h</code> | `external/fmt/include/fmt/format.h` | resolved shorthand | via mapping | via mapping | 3 |
| <code>fmt/ostream.h</code> | `external/fmt/include/fmt/ostream.h` | resolved shorthand | via mapping | via mapping | 4 |
| <code>fmt/std.h</code> | `external/fmt/include/fmt/std.h` | resolved shorthand | via mapping | via mapping | 3 |
| <code>gen_corpus.py</code> | `tests/fuzz/gen_corpus.py` | resolved shorthand | via mapping | via mapping | 17 |
| <code>implementation_plan.md</code> | `docs/ue/planning/implementation_plan.md` | resolved shorthand | — | — | 1 |
| <code>import_issues.py</code> | `docs/ue/planning/issue_generator/import_issues.py` | resolved shorthand | — | — | 6, 18 |
| <code>import_state.json</code> | `docs/ue/planning/issue_generator/import_state.json` | resolved shorthand | — | — | 6, 18 |
| <code>include/</code> | `include` | exact | yes | yes | 17 |
| <code>include/ocudu/&lt;product&gt;/</code> | `include/ocudu/cu_cp`<br>`include/ocudu/cu_up`<br>`include/ocudu/du` | resolved shorthand | via mapping | via mapping | 17 |
| <code>include/ocudu/adt/byte_buffer.h</code> | `include/ocudu/adt/byte_buffer.h` | exact | yes | yes | 3, 12, 33 |
| <code>include/ocudu/adt/span.h</code> | `include/ocudu/adt/span.h` | exact | yes | yes | 3, 33 |
| <code>include/ocudu/asn1/rrc_nr/*.h</code> | `include/ocudu/asn1/rrc_nr` | resolved pattern | match | match | 10, 11 |
| <code>include/ocudu/asn1/rrc_nr/cell_group_config.h</code> | `include/ocudu/asn1/rrc_nr/cell_group_config.h` | exact | yes | yes | 11 |
| <code>include/ocudu/asn1/rrc_nr/rrc_nr.h</code> | `include/ocudu/asn1/rrc_nr/rrc_nr.h` | exact | yes | yes | 17 |
| <code>include/ocudu/asn1/rrc_nr/ue_cap.h</code> | `include/ocudu/asn1/rrc_nr/ue_cap.h` | exact | yes | yes | 11 |
| <code>include/ocudu/cu_cp/mobility_manager_config.h</code> | `include/ocudu/cu_cp/mobility_manager_config.h` | exact | yes | yes | 13 |
| <code>include/ocudu/e1ap/</code> | `include/ocudu/e1ap` | exact | yes | yes | 12 |
| <code>include/ocudu/f1u/</code> | `include/ocudu/f1u` | exact | yes | yes | 12 |
| <code>include/ocudu/fapi</code> | `include/ocudu/fapi` | exact | yes | yes | 3, 23 |
| <code>include/ocudu/fapi/</code> | `include/ocudu/fapi` | exact | yes | yes | 5 |
| <code>include/ocudu/fapi/cell_config.h</code> | `include/ocudu/fapi/cell_config.h` | exact | yes | yes | 3 |
| <code>include/ocudu/fapi/common/error_code.h</code> | `include/ocudu/fapi/common/error_code.h` | exact | yes | yes | 3 |
| <code>include/ocudu/fapi/common/error_indication.h</code> | `include/ocudu/fapi/common/error_indication.h` | exact | yes | yes | 3 |
| <code>include/ocudu/fapi/common/error_indication_builder.h</code> | `include/ocudu/fapi/common/error_indication_builder.h` | exact | yes | yes | 3 |
| <code>include/ocudu/fapi/common/error_indication_notifier.h</code> | `include/ocudu/fapi/common/error_indication_notifier.h` | exact | yes | yes | 3 |
| <code>include/ocudu/fapi/fapi_power_unit.h</code> | `include/ocudu/fapi/fapi_power_unit.h` | exact | yes | yes | 3 |
| <code>include/ocudu/fapi/p5/*</code> | `include/ocudu/fapi/p5/p5_messages.h`<br>`include/ocudu/fapi/p5/p5_operational_change_request_notifier.h`<br>`include/ocudu/fapi/p5/p5_requests_gateway.h`<br>`include/ocudu/fapi/p5/p5_responses_notifier.h` | resolved pattern | match | match | 11 |
| <code>include/ocudu/fapi/p5/p5_messages.h</code> | `include/ocudu/fapi/p5/p5_messages.h` | exact | yes | yes | 3 |
| <code>include/ocudu/fapi/p5/p5_operational_change_request_notifier.h</code> | `include/ocudu/fapi/p5/p5_operational_change_request_notifier.h` | exact | yes | yes | 3 |
| <code>include/ocudu/fapi/p5/p5_requests_gateway.h</code> | `include/ocudu/fapi/p5/p5_requests_gateway.h` | exact | yes | yes | 3, 21 |
| <code>include/ocudu/fapi/p5/p5_responses_notifier.h</code> | `include/ocudu/fapi/p5/p5_responses_notifier.h` | exact | yes | yes | 3, 21 |
| <code>include/ocudu/fapi/p7/builders/crc_indication_builder.h</code> | `include/ocudu/fapi/p7/builders/crc_indication_builder.h` | exact | yes | yes | 3 |
| <code>include/ocudu/fapi/p7/builders/dl_csi_rs_pdu_builder.h</code> | `include/ocudu/fapi/p7/builders/dl_csi_rs_pdu_builder.h` | exact | yes | yes | 3 |
| <code>include/ocudu/fapi/p7/builders/dl_pdcch_pdu_builder.h</code> | `include/ocudu/fapi/p7/builders/dl_pdcch_pdu_builder.h` | exact | yes | yes | 3 |
| <code>include/ocudu/fapi/p7/builders/dl_pdsch_pdu_builder.h</code> | `include/ocudu/fapi/p7/builders/dl_pdsch_pdu_builder.h` | exact | yes | yes | 3 |
| <code>include/ocudu/fapi/p7/builders/dl_prs_pdu_builder.h</code> | `include/ocudu/fapi/p7/builders/dl_prs_pdu_builder.h` | exact | yes | yes | 3 |
| <code>include/ocudu/fapi/p7/builders/dl_ssb_pdu_builder.h</code> | `include/ocudu/fapi/p7/builders/dl_ssb_pdu_builder.h` | exact | yes | yes | 3 |
| <code>include/ocudu/fapi/p7/builders/dl_tti_request_builder.h</code> | `include/ocudu/fapi/p7/builders/dl_tti_request_builder.h` | exact | yes | yes | 3 |
| <code>include/ocudu/fapi/p7/builders/rach_indication_builder.h</code> | `include/ocudu/fapi/p7/builders/rach_indication_builder.h` | exact | yes | yes | 3 |
| <code>include/ocudu/fapi/p7/builders/rx_data_indication_builder.h</code> | `include/ocudu/fapi/p7/builders/rx_data_indication_builder.h` | exact | yes | yes | 3 |
| <code>include/ocudu/fapi/p7/builders/slot_indication_builder.h</code> | `include/ocudu/fapi/p7/builders/slot_indication_builder.h` | exact | yes | yes | 3 |
| <code>include/ocudu/fapi/p7/builders/srs_indication_builder.h</code> | `include/ocudu/fapi/p7/builders/srs_indication_builder.h` | exact | yes | yes | 3 |
| <code>include/ocudu/fapi/p7/builders/tx_data_request_builder.h</code> | `include/ocudu/fapi/p7/builders/tx_data_request_builder.h` | exact | yes | yes | 3 |
| <code>include/ocudu/fapi/p7/builders/tx_precoding_and_beamforming_pdu_builder.h</code> | `include/ocudu/fapi/p7/builders/tx_precoding_and_beamforming_pdu_builder.h` | exact | yes | yes | 3 |
| <code>include/ocudu/fapi/p7/builders/uci_indication_builder.h</code> | `include/ocudu/fapi/p7/builders/uci_indication_builder.h` | exact | yes | yes | 3 |
| <code>include/ocudu/fapi/p7/builders/uci_pucch_pdu_format_0_1_builder.h</code> | `include/ocudu/fapi/p7/builders/uci_pucch_pdu_format_0_1_builder.h` | exact | yes | yes | 3 |
| <code>include/ocudu/fapi/p7/builders/uci_pucch_pdu_format_2_3_4_builder.h</code> | `include/ocudu/fapi/p7/builders/uci_pucch_pdu_format_2_3_4_builder.h` | exact | yes | yes | 3 |
| <code>include/ocudu/fapi/p7/builders/uci_pusch_pdu_builder.h</code> | `include/ocudu/fapi/p7/builders/uci_pusch_pdu_builder.h` | exact | yes | yes | 3 |
| <code>include/ocudu/fapi/p7/builders/ul_dci_request_builder.h</code> | `include/ocudu/fapi/p7/builders/ul_dci_request_builder.h` | exact | yes | yes | 3 |
| <code>include/ocudu/fapi/p7/builders/ul_prach_pdu_builder.h</code> | `include/ocudu/fapi/p7/builders/ul_prach_pdu_builder.h` | exact | yes | yes | 3 |
| <code>include/ocudu/fapi/p7/builders/ul_pucch_format_0_pdu_builder.h</code> | `include/ocudu/fapi/p7/builders/ul_pucch_format_0_pdu_builder.h` | exact | yes | yes | 3 |
| <code>include/ocudu/fapi/p7/builders/ul_pucch_format_1_pdu_builder.h</code> | `include/ocudu/fapi/p7/builders/ul_pucch_format_1_pdu_builder.h` | exact | yes | yes | 3 |
| <code>include/ocudu/fapi/p7/builders/ul_pucch_format_2_pdu_builder.h</code> | `include/ocudu/fapi/p7/builders/ul_pucch_format_2_pdu_builder.h` | exact | yes | yes | 3 |
| <code>include/ocudu/fapi/p7/builders/ul_pucch_format_3_pdu_builder.h</code> | `include/ocudu/fapi/p7/builders/ul_pucch_format_3_pdu_builder.h` | exact | yes | yes | 3 |
| <code>include/ocudu/fapi/p7/builders/ul_pucch_format_4_pdu_builder.h</code> | `include/ocudu/fapi/p7/builders/ul_pucch_format_4_pdu_builder.h` | exact | yes | yes | 3 |
| <code>include/ocudu/fapi/p7/builders/ul_pucch_pdu_builder.h</code> | `include/ocudu/fapi/p7/builders/ul_pucch_pdu_builder.h` | exact | yes | yes | 3 |
| <code>include/ocudu/fapi/p7/builders/ul_pusch_pdu_builder.h</code> | `include/ocudu/fapi/p7/builders/ul_pusch_pdu_builder.h` | exact | yes | yes | 3 |
| <code>include/ocudu/fapi/p7/builders/ul_srs_pdu_builder.h</code> | `include/ocudu/fapi/p7/builders/ul_srs_pdu_builder.h` | exact | yes | yes | 3 |
| <code>include/ocudu/fapi/p7/builders/ul_tti_request_builder.h</code> | `include/ocudu/fapi/p7/builders/ul_tti_request_builder.h` | exact | yes | yes | 3 |
| <code>include/ocudu/fapi/p7/messages/*.h</code> | `include/ocudu/fapi/p7/messages` | resolved pattern | match | match | 11 |
| <code>include/ocudu/fapi/p7/messages/crc_indication.h</code> | `include/ocudu/fapi/p7/messages/crc_indication.h` | exact | yes | yes | 3 |
| <code>include/ocudu/fapi/p7/messages/dl_csi_rs_pdu.h</code> | `include/ocudu/fapi/p7/messages/dl_csi_rs_pdu.h` | exact | yes | yes | 3 |
| <code>include/ocudu/fapi/p7/messages/dl_pdcch_pdu.h</code> | `include/ocudu/fapi/p7/messages/dl_pdcch_pdu.h` | exact | yes | yes | 3 |
| <code>include/ocudu/fapi/p7/messages/dl_pdsch_pdu.h</code> | `include/ocudu/fapi/p7/messages/dl_pdsch_pdu.h` | exact | yes | yes | 3, 21 |
| <code>include/ocudu/fapi/p7/messages/dl_prs_pdu.h</code> | `include/ocudu/fapi/p7/messages/dl_prs_pdu.h` | exact | yes | yes | 3 |
| <code>include/ocudu/fapi/p7/messages/dl_ssb_pdu.h</code> | `include/ocudu/fapi/p7/messages/dl_ssb_pdu.h` | exact | yes | yes | 3, 11 |
| <code>include/ocudu/fapi/p7/messages/dl_tti_request.h</code> | `include/ocudu/fapi/p7/messages/dl_tti_request.h` | exact | yes | yes | 3, 11 |
| <code>include/ocudu/fapi/p7/messages/dmrs_definitions.h</code> | `include/ocudu/fapi/p7/messages/dmrs_definitions.h` | exact | yes | yes | 3 |
| <code>include/ocudu/fapi/p7/messages/formatter/formatter_helpers.h</code> | `include/ocudu/fapi/p7/messages/formatter/formatter_helpers.h` | exact | yes | yes | 3 |
| <code>include/ocudu/fapi/p7/messages/power_control_offset_ss.h</code> | `include/ocudu/fapi/p7/messages/power_control_offset_ss.h` | exact | yes | yes | 3 |
| <code>include/ocudu/fapi/p7/messages/rach_indication.h</code> | `include/ocudu/fapi/p7/messages/rach_indication.h` | exact | yes | yes | 3 |
| <code>include/ocudu/fapi/p7/messages/resource_allocation_types.h</code> | `include/ocudu/fapi/p7/messages/resource_allocation_types.h` | exact | yes | yes | 3 |
| <code>include/ocudu/fapi/p7/messages/rx_data_indication.h</code> | `include/ocudu/fapi/p7/messages/rx_data_indication.h` | exact | yes | yes | 3, 21 |
| <code>include/ocudu/fapi/p7/messages/slot_indication.h</code> | `include/ocudu/fapi/p7/messages/slot_indication.h` | exact | yes | yes | 3 |
| <code>include/ocudu/fapi/p7/messages/srs_indication.h</code> | `include/ocudu/fapi/p7/messages/srs_indication.h` | exact | yes | yes | 3 |
| <code>include/ocudu/fapi/p7/messages/srs_pdu_report_type.h</code> | `include/ocudu/fapi/p7/messages/srs_pdu_report_type.h` | exact | yes | yes | 3 |
| <code>include/ocudu/fapi/p7/messages/tx_data_request.h</code> | `include/ocudu/fapi/p7/messages/tx_data_request.h` | exact | yes | yes | 3 |
| <code>include/ocudu/fapi/p7/messages/tx_precoding_and_beamforming_pdu.h</code> | `include/ocudu/fapi/p7/messages/tx_precoding_and_beamforming_pdu.h` | exact | yes | yes | 3 |
| <code>include/ocudu/fapi/p7/messages/tx_precoding_and_beamforming_pdu_formatters.h</code> | `include/ocudu/fapi/p7/messages/tx_precoding_and_beamforming_pdu_formatters.h` | exact | yes | yes | 3 |
| <code>include/ocudu/fapi/p7/messages/uci_indication.h</code> | `include/ocudu/fapi/p7/messages/uci_indication.h` | exact | yes | yes | 3, 21 |
| <code>include/ocudu/fapi/p7/messages/uci_part1_to_part2_correspondence.h</code> | `include/ocudu/fapi/p7/messages/uci_part1_to_part2_correspondence.h` | exact | yes | yes | 3 |
| <code>include/ocudu/fapi/p7/messages/uci_pdu_definitions.h</code> | `include/ocudu/fapi/p7/messages/uci_pdu_definitions.h` | exact | yes | yes | 3 |
| <code>include/ocudu/fapi/p7/messages/uci_pucch_pdu_format_0_1.h</code> | `include/ocudu/fapi/p7/messages/uci_pucch_pdu_format_0_1.h` | exact | yes | yes | 3 |
| <code>include/ocudu/fapi/p7/messages/uci_pucch_pdu_format_2_3_4.h</code> | `include/ocudu/fapi/p7/messages/uci_pucch_pdu_format_2_3_4.h` | exact | yes | yes | 3 |
| <code>include/ocudu/fapi/p7/messages/uci_pusch_pdu.h</code> | `include/ocudu/fapi/p7/messages/uci_pusch_pdu.h` | exact | yes | yes | 3 |
| <code>include/ocudu/fapi/p7/messages/ul_dci_request.h</code> | `include/ocudu/fapi/p7/messages/ul_dci_request.h` | exact | yes | yes | 3, 21 |
| <code>include/ocudu/fapi/p7/messages/ul_prach_pdu.h</code> | `include/ocudu/fapi/p7/messages/ul_prach_pdu.h` | exact | yes | yes | 3 |
| <code>include/ocudu/fapi/p7/messages/ul_pucch_pdu.h</code> | `include/ocudu/fapi/p7/messages/ul_pucch_pdu.h` | exact | yes | yes | 3 |
| <code>include/ocudu/fapi/p7/messages/ul_pusch_pdu.h</code> | `include/ocudu/fapi/p7/messages/ul_pusch_pdu.h` | exact | yes | yes | 3 |
| <code>include/ocudu/fapi/p7/messages/ul_srs_pdu.h</code> | `include/ocudu/fapi/p7/messages/ul_srs_pdu.h` | exact | yes | yes | 3 |
| <code>include/ocudu/fapi/p7/messages/ul_tti_request.h</code> | `include/ocudu/fapi/p7/messages/ul_tti_request.h` | exact | yes | yes | 3, 11 |
| <code>include/ocudu/fapi/p7/p7_indications_notifier.h</code> | `include/ocudu/fapi/p7/p7_indications_notifier.h` | exact | yes | yes | 3, 11, 21 |
| <code>include/ocudu/fapi/p7/p7_last_request_notifier.h</code> | `include/ocudu/fapi/p7/p7_last_request_notifier.h` | exact | yes | yes | 3, 21 |
| <code>include/ocudu/fapi/p7/p7_requests_gateway.h</code> | `include/ocudu/fapi/p7/p7_requests_gateway.h` | exact | yes | yes | 3, 21, 33 |
| <code>include/ocudu/fapi/p7/p7_slot_indication_notifier.h</code> | `include/ocudu/fapi/p7/p7_slot_indication_notifier.h` | exact | yes | yes | 3, 21 |
| <code>include/ocudu/fapi_adaptor</code> | `include/ocudu/fapi_adaptor` | exact | yes | yes | 3 |
| <code>include/ocudu/fapi_adaptor/mac/mac_fapi_fastpath_adaptor.h</code> | `include/ocudu/fapi_adaptor/mac/mac_fapi_fastpath_adaptor.h` | exact | yes | yes | 3 |
| <code>include/ocudu/fapi_adaptor/mac/mac_fapi_fastpath_adaptor_config.h</code> | `include/ocudu/fapi_adaptor/mac/mac_fapi_fastpath_adaptor_config.h` | exact | yes | yes | 3 |
| <code>include/ocudu/fapi_adaptor/mac/mac_fapi_fastpath_adaptor_factory.h</code> | `include/ocudu/fapi_adaptor/mac/mac_fapi_fastpath_adaptor_factory.h` | exact | yes | yes | 3 |
| <code>include/ocudu/fapi_adaptor/mac/mac_fapi_sector_fastpath_adaptor.h</code> | `include/ocudu/fapi_adaptor/mac/mac_fapi_sector_fastpath_adaptor.h` | exact | yes | yes | 3 |
| <code>include/ocudu/fapi_adaptor/mac/operation_controller.h</code> | `include/ocudu/fapi_adaptor/mac/operation_controller.h` | exact | yes | yes | 3 |
| <code>include/ocudu/fapi_adaptor/mac/p5/mac_fapi_p5_sector_adaptor.h</code> | `include/ocudu/fapi_adaptor/mac/p5/mac_fapi_p5_sector_adaptor.h` | exact | yes | yes | 3 |
| <code>include/ocudu/fapi_adaptor/mac/p5/mac_fapi_p5_sector_base_adaptor.h</code> | `include/ocudu/fapi_adaptor/mac/p5/mac_fapi_p5_sector_base_adaptor.h` | exact | yes | yes | 3 |
| <code>include/ocudu/fapi_adaptor/mac/p5/mac_fapi_p5_sector_fastpath_adaptor.h</code> | `include/ocudu/fapi_adaptor/mac/p5/mac_fapi_p5_sector_fastpath_adaptor.h` | exact | yes | yes | 3 |
| <code>include/ocudu/fapi_adaptor/mac/p5/mac_fapi_p5_sector_fastpath_adaptor_config.h</code> | `include/ocudu/fapi_adaptor/mac/p5/mac_fapi_p5_sector_fastpath_adaptor_config.h` | exact | yes | yes | 3 |
| <code>include/ocudu/fapi_adaptor/mac/p7/mac_fapi_p7_sector_adaptor.h</code> | `include/ocudu/fapi_adaptor/mac/p7/mac_fapi_p7_sector_adaptor.h` | exact | yes | yes | 3 |
| <code>include/ocudu/fapi_adaptor/mac/p7/mac_fapi_p7_sector_fastpath_adaptor.h</code> | `include/ocudu/fapi_adaptor/mac/p7/mac_fapi_p7_sector_fastpath_adaptor.h` | exact | yes | yes | 3 |
| <code>include/ocudu/fapi_adaptor/mac/p7/mac_fapi_p7_sector_fastpath_adaptor_config.h</code> | `include/ocudu/fapi_adaptor/mac/p7/mac_fapi_p7_sector_fastpath_adaptor_config.h` | exact | yes | yes | 3 |
| <code>include/ocudu/fapi_adaptor/phy/p5/phy_fapi_p5_sector_adaptor.h</code> | `include/ocudu/fapi_adaptor/phy/p5/phy_fapi_p5_sector_adaptor.h` | exact | yes | yes | 3 |
| <code>include/ocudu/fapi_adaptor/phy/p5/phy_fapi_p5_sector_fastpath_adaptor_config.h</code> | `include/ocudu/fapi_adaptor/phy/p5/phy_fapi_p5_sector_fastpath_adaptor_config.h` | exact | yes | yes | 3 |
| <code>include/ocudu/fapi_adaptor/phy/p7/phy_fapi_p7_sector_adaptor.h</code> | `include/ocudu/fapi_adaptor/phy/p7/phy_fapi_p7_sector_adaptor.h` | exact | yes | yes | 3 |
| <code>include/ocudu/fapi_adaptor/phy/p7/phy_fapi_p7_sector_fastpath_adaptor.h</code> | `include/ocudu/fapi_adaptor/phy/p7/phy_fapi_p7_sector_fastpath_adaptor.h` | exact | yes | yes | 3 |
| <code>include/ocudu/fapi_adaptor/phy/p7/phy_fapi_p7_sector_fastpath_adaptor_config.h</code> | `include/ocudu/fapi_adaptor/phy/p7/phy_fapi_p7_sector_fastpath_adaptor_config.h` | exact | yes | yes | 3 |
| <code>include/ocudu/fapi_adaptor/phy/phy_fapi_adaptor.h</code> | `include/ocudu/fapi_adaptor/phy/phy_fapi_adaptor.h` | exact | yes | yes | 3, 5, 33 |
| <code>include/ocudu/fapi_adaptor/phy/phy_fapi_fastpath_adaptor.h</code> | `include/ocudu/fapi_adaptor/phy/phy_fapi_fastpath_adaptor.h` | exact | yes | yes | 3 |
| <code>include/ocudu/fapi_adaptor/phy/phy_fapi_fastpath_adaptor_config.h</code> | `include/ocudu/fapi_adaptor/phy/phy_fapi_fastpath_adaptor_config.h` | exact | yes | yes | 3 |
| <code>include/ocudu/fapi_adaptor/phy/phy_fapi_fastpath_adaptor_factory.h</code> | `include/ocudu/fapi_adaptor/phy/phy_fapi_fastpath_adaptor_factory.h` | exact | yes | yes | 3 |
| <code>include/ocudu/fapi_adaptor/phy/phy_fapi_sector_fastpath_adaptor.h</code> | `include/ocudu/fapi_adaptor/phy/phy_fapi_sector_fastpath_adaptor.h` | exact | yes | yes | 3 |
| <code>include/ocudu/fapi_adaptor/phy_dummy/phy_dummy_fapi_adaptor_config.h</code> | `include/ocudu/fapi_adaptor/phy_dummy/phy_dummy_fapi_adaptor_config.h` | exact | yes | yes | 3, 5, 11, 33 |
| <code>include/ocudu/fapi_adaptor/phy_dummy/phy_dummy_fapi_adaptor_factory.h</code> | `include/ocudu/fapi_adaptor/phy_dummy/phy_dummy_fapi_adaptor_factory.h` | exact | yes | yes | 3 |
| <code>include/ocudu/fapi_adaptor/precoding_codebook_generator.h</code> | `include/ocudu/fapi_adaptor/precoding_codebook_generator.h` | exact | yes | yes | 3 |
| <code>include/ocudu/fapi_adaptor/precoding_codebook_mapper.h</code> | `include/ocudu/fapi_adaptor/precoding_codebook_mapper.h` | exact | yes | yes | 3 |
| <code>include/ocudu/fapi_adaptor/precoding_codebook_repository.h</code> | `include/ocudu/fapi_adaptor/precoding_codebook_repository.h` | exact | yes | yes | 3 |
| <code>include/ocudu/fapi_adaptor/uci_part2_correspondence_generator.h</code> | `include/ocudu/fapi_adaptor/uci_part2_correspondence_generator.h` | exact | yes | yes | 3 |
| <code>include/ocudu/fapi_adaptor/uci_part2_correspondence_mapper.h</code> | `include/ocudu/fapi_adaptor/uci_part2_correspondence_mapper.h` | exact | yes | yes | 3 |
| <code>include/ocudu/fapi_adaptor/uci_part2_correspondence_repository.h</code> | `include/ocudu/fapi_adaptor/uci_part2_correspondence_repository.h` | exact | yes | yes | 3 |
| <code>include/ocudu/gateways/baseband/*</code> | `include/ocudu/gateways/baseband/baseband_gateway.h`<br>`include/ocudu/gateways/baseband/baseband_gateway_base.h`<br>`include/ocudu/gateways/baseband/baseband_gateway_receiver.h`<br>`include/ocudu/gateways/baseband/baseband_gateway_timestamp.h`<br>`include/ocudu/gateways/baseband/baseband_gateway_transmitter.h`<br>`include/ocudu/gateways/baseband/baseband_gateway_transmitter_metadata.h`<br>`include/ocudu/gateways/baseband/buffer` | resolved pattern | match | match | 15 |
| <code>include/ocudu/gtpu/*</code> | `include/ocudu/gtpu` | resolved pattern | match | match | 12 |
| <code>include/ocudu/mac/bsr_config.h</code> | `include/ocudu/mac/bsr_config.h` | exact | yes | yes | 11 |
| <code>include/ocudu/mac/mac_executor_mapper.h</code> | `include/ocudu/mac/mac_executor_mapper.h` | exact | yes | yes | 11 |
| <code>include/ocudu/mac/mac_pdu_format.h</code> | `include/ocudu/mac/mac_pdu_format.h` | exact | yes | yes | 11 |
| <code>include/ocudu/mac/mac_sdu_handler.h</code> | `include/ocudu/mac/mac_sdu_handler.h` | exact | yes | yes | 11 |
| <code>include/ocudu/mac/phr_config.h</code> | `include/ocudu/mac/phr_config.h` | exact | yes | yes | 16 |
| <code>include/ocudu/mac/ue_con_res_id.h</code> | `include/ocudu/mac/ue_con_res_id.h` | exact | yes | yes | 11 |
| <code>include/ocudu/nas/</code> | <code>include/ocudu/nas</code> | planned (ADR 0002) | — | — | 12, 17 |
| <code>include/ocudu/pcap/</code> | `include/ocudu/pcap` | exact | yes | yes | 11 |
| <code>include/ocudu/pcap/dlt_pcap.h</code> | `include/ocudu/pcap/dlt_pcap.h` | exact | yes | yes | 11 |
| <code>include/ocudu/pdcp/pdcp_config.h</code> | `include/ocudu/pdcp/pdcp_config.h` | exact | yes | yes | 3, 5, 10, 23, 34 |
| <code>include/ocudu/pdcp/pdcp_entity.h</code> | `include/ocudu/pdcp/pdcp_entity.h` | exact | yes | yes | 3 |
| <code>include/ocudu/pdcp/pdcp_factory.h</code> | `include/ocudu/pdcp/pdcp_factory.h` | exact | yes | yes | 3, 10 |
| <code>include/ocudu/pdcp/pdcp_metrics.h</code> | `include/ocudu/pdcp/pdcp_metrics.h` | exact | yes | yes | 3 |
| <code>include/ocudu/pdcp/pdcp_rx.h</code> | `include/ocudu/pdcp/pdcp_rx.h` | exact | yes | yes | 3 |
| <code>include/ocudu/pdcp/pdcp_rx_metrics.h</code> | `include/ocudu/pdcp/pdcp_rx_metrics.h` | exact | yes | yes | 3 |
| <code>include/ocudu/pdcp/pdcp_tx.h</code> | `include/ocudu/pdcp/pdcp_tx.h` | exact | yes | yes | 3, 13 |
| <code>include/ocudu/pdcp/pdcp_tx_metrics.h</code> | `include/ocudu/pdcp/pdcp_tx_metrics.h` | exact | yes | yes | 3 |
| <code>include/ocudu/phy/generic_functions/</code> | `include/ocudu/phy/generic_functions` | exact | yes | yes | 15 |
| <code>include/ocudu/phy/lower/modulation/*.h</code> | `include/ocudu/phy/lower/modulation/modulation_factories.h`<br>`include/ocudu/phy/lower/modulation/ofdm_demodulator.h`<br>`include/ocudu/phy/lower/modulation/ofdm_modulator.h`<br>`include/ocudu/phy/lower/modulation/ofdm_prach_demodulator.h` | resolved pattern | match | match | 15 |
| <code>include/ocudu/phy/lower/modulation/ofdm_demodulator.h</code> | `include/ocudu/phy/lower/modulation/ofdm_demodulator.h` | exact | yes | yes | 15 |
| <code>include/ocudu/phy/lower/modulation/ofdm_modulator.h</code> | `include/ocudu/phy/lower/modulation/ofdm_modulator.h` | exact | yes | yes | 15 |
| <code>include/ocudu/phy/lower/modulation/ofdm_prach_demodulator.h</code> | `include/ocudu/phy/lower/modulation/ofdm_prach_demodulator.h` | exact | yes | yes | 15 |
| <code>include/ocudu/phy/lower/processors/lower_phy_cfo_controller.h</code> | `include/ocudu/phy/lower/processors/lower_phy_cfo_controller.h` | exact | yes | yes | 15 |
| <code>include/ocudu/phy/lower/sampling_rate.h</code> | `include/ocudu/phy/lower/sampling_rate.h` | exact | yes | yes | 15 |
| <code>include/ocudu/phy/support/interpolator.h</code> | `include/ocudu/phy/support/interpolator.h` | exact | yes | yes | 14 |
| <code>include/ocudu/phy/support/prach_buffer.h</code> | `include/ocudu/phy/support/prach_buffer.h` | exact | yes | yes | 14 |
| <code>include/ocudu/phy/support/resource_grid*.h</code> | `include/ocudu/phy/support/resource_grid.h`<br>`include/ocudu/phy/support/resource_grid_base.h`<br>`include/ocudu/phy/support/resource_grid_context.h`<br>`include/ocudu/phy/support/resource_grid_dimensions.h`<br>`include/ocudu/phy/support/resource_grid_mapper.h`<br>`include/ocudu/phy/support/resource_grid_pool.h`<br>`include/ocudu/phy/support/resource_grid_reader.h`<br>`include/ocudu/phy/support/resource_grid_writer.h` | resolved pattern | match | match | 14 |
| <code>include/ocudu/phy/support/resource_grid.h</code> | `include/ocudu/phy/support/resource_grid.h` | exact | yes | yes | 5, 33 |
| <code>include/ocudu/phy/upper/channel_coding/ldpc/*</code> | `include/ocudu/phy/upper/channel_coding/ldpc` | resolved pattern | match | match | 14 |
| <code>include/ocudu/phy/upper/channel_coding/polar/*</code> | `include/ocudu/phy/upper/channel_coding/polar/polar_allocator.h`<br>`include/ocudu/phy/upper/channel_coding/polar/polar_code.h`<br>`include/ocudu/phy/upper/channel_coding/polar/polar_deallocator.h`<br>`include/ocudu/phy/upper/channel_coding/polar/polar_decoder.h`<br>`include/ocudu/phy/upper/channel_coding/polar/polar_encoder.h`<br>`include/ocudu/phy/upper/channel_coding/polar/polar_interleaver.h`<br>`include/ocudu/phy/upper/channel_coding/polar/polar_rate_dematcher.h`<br>`include/ocudu/phy/upper/channel_coding/polar/polar_rate_matcher.h` | resolved pattern | match | match | 14 |
| <code>include/ocudu/phy/upper/channel_coding/short/short_block_encoder.h</code> | `include/ocudu/phy/upper/channel_coding/short/short_block_encoder.h` | exact | yes | yes | 14 |
| <code>include/ocudu/phy/upper/channel_modulation/demodulation_mapper.h</code> | `include/ocudu/phy/upper/channel_modulation/demodulation_mapper.h` | exact | yes | yes | 14 |
| <code>include/ocudu/phy/upper/channel_processors/**/factories.h</code> | `include/ocudu/phy/upper/channel_processors/pdcch/factories.h`<br>`include/ocudu/phy/upper/channel_processors/pdsch/factories.h`<br>`include/ocudu/phy/upper/channel_processors/prach/factories.h`<br>`include/ocudu/phy/upper/channel_processors/pucch/factories.h`<br>`include/ocudu/phy/upper/channel_processors/pusch/factories.h`<br>`include/ocudu/phy/upper/channel_processors/ssb/factories.h`<br>`include/ocudu/phy/upper/channel_processors/uci/factories.h` | resolved pattern | match | match | 14 |
| <code>include/ocudu/phy/upper/channel_processors/prach/prach_generator.h</code> | `include/ocudu/phy/upper/channel_processors/prach/prach_generator.h` | exact | yes | yes | 14 |
| <code>include/ocudu/phy/upper/channel_processors/pusch/pusch_decoder.h</code> | `include/ocudu/phy/upper/channel_processors/pusch/pusch_decoder.h` | exact | yes | yes | 14 |
| <code>include/ocudu/phy/upper/channel_processors/ssb/</code> | `include/ocudu/phy/upper/channel_processors/ssb` | exact | yes | yes | 14 |
| <code>include/ocudu/phy/upper/equalization/channel_equalizer.h</code> | `include/ocudu/phy/upper/equalization/channel_equalizer.h` | exact | yes | yes | 14 |
| <code>include/ocudu/phy/upper/pucch_orthogonal_sequence.h</code> | `include/ocudu/phy/upper/pucch_orthogonal_sequence.h` | exact | yes | yes | 14 |
| <code>include/ocudu/phy/upper/rx_buffer_pool.h</code> | `include/ocudu/phy/upper/rx_buffer_pool.h` | exact | yes | yes | 14 |
| <code>include/ocudu/phy/upper/sequence_generators/low_papr_sequence_collection.h</code> | `include/ocudu/phy/upper/sequence_generators/low_papr_sequence_collection.h` | exact | yes | yes | 14 |
| <code>include/ocudu/phy/upper/sequence_generators/pseudo_random_generator.h</code> | `include/ocudu/phy/upper/sequence_generators/pseudo_random_generator.h` | exact | yes | yes | 14 |
| <code>include/ocudu/phy/upper/sequence_generators/pss_sequence_generator.h</code> | `include/ocudu/phy/upper/sequence_generators/pss_sequence_generator.h` | exact | yes | yes | 15 |
| <code>include/ocudu/phy/upper/sequence_generators/sss_sequence_generator.h</code> | `include/ocudu/phy/upper/sequence_generators/sss_sequence_generator.h` | exact | yes | yes | 15 |
| <code>include/ocudu/phy/upper/signal_processors/channel_estimator/</code> | `include/ocudu/phy/upper/signal_processors/channel_estimator` | exact | yes | yes | 14 |
| <code>include/ocudu/phy/upper/signal_processors/channel_estimator/port_channel_estimator.h</code> | `include/ocudu/phy/upper/signal_processors/channel_estimator/port_channel_estimator.h` | exact | yes | yes | 14 |
| <code>include/ocudu/phy/upper/signal_processors/pdcch/dmrs_pdcch_processor.h</code> | `include/ocudu/phy/upper/signal_processors/pdcch/dmrs_pdcch_processor.h` | exact | yes | yes | 14 |
| <code>include/ocudu/phy/upper/signal_processors/pdsch/dmrs_pdsch_processor.h</code> | `include/ocudu/phy/upper/signal_processors/pdsch/dmrs_pdsch_processor.h` | exact | yes | yes | 14 |
| <code>include/ocudu/phy/upper/signal_processors/pusch/dmrs_pusch_estimator.h</code> | `include/ocudu/phy/upper/signal_processors/pusch/dmrs_pusch_estimator.h` | exact | yes | yes | 14 |
| <code>include/ocudu/phy/upper/signal_processors/ssb/dmrs_pbch_processor.h</code> | `include/ocudu/phy/upper/signal_processors/ssb/dmrs_pbch_processor.h` | exact | yes | yes | 14 |
| <code>include/ocudu/radio/*</code> | `include/ocudu/radio` | resolved pattern | match | match | 15 |
| <code>include/ocudu/ran/**</code> | `include/ocudu/ran` | resolved pattern | match | match | 11, 17 |
| <code>include/ocudu/ran/band_helper.h</code> | `include/ocudu/ran/band_helper.h` | exact | yes | yes | 15 |
| <code>include/ocudu/ran/bcd_helper.h</code> | `include/ocudu/ran/bcd_helper.h` | exact | yes | yes | 12 |
| <code>include/ocudu/ran/logical_channel/bsr_format.h</code> | `include/ocudu/ran/logical_channel/bsr_format.h` | exact | yes | yes | 11 |
| <code>include/ocudu/ran/logical_channel/lcid.h</code> | `include/ocudu/ran/logical_channel/lcid.h` | exact | yes | yes | 3, 11, 33 |
| <code>include/ocudu/ran/logical_channel/lcid_dl_sch.h</code> | `include/ocudu/ran/logical_channel/lcid_dl_sch.h` | exact | yes | yes | 11 |
| <code>include/ocudu/ran/logical_channel/phr_report.h</code> | `include/ocudu/ran/logical_channel/phr_report.h` | exact | yes | yes | 16 |
| <code>include/ocudu/ran/meas_types.h</code> | `include/ocudu/ran/meas_types.h` | exact | yes | yes | 13 |
| <code>include/ocudu/ran/n_ta_offset.h</code> | `include/ocudu/ran/n_ta_offset.h` | exact | yes | yes | 15 |
| <code>include/ocudu/ran/pci.h</code> | `include/ocudu/ran/pci.h` | exact | yes | yes | 3, 33 |
| <code>include/ocudu/ran/pdcch/*.h</code> | `include/ocudu/ran/pdcch` | resolved pattern | match | match | 14 |
| <code>include/ocudu/ran/pdcch/coreset.h</code> | `include/ocudu/ran/pdcch/coreset.h` | exact | yes | yes | 14 |
| <code>include/ocudu/ran/pdcch/dci_packing.h</code> | `include/ocudu/ran/pdcch/dci_packing.h` | exact | yes | yes | 14, 17 |
| <code>include/ocudu/ran/pdcch/pdcch_candidates.h</code> | `include/ocudu/ran/pdcch/pdcch_candidates.h` | exact | yes | yes | 14 |
| <code>include/ocudu/ran/pdcch/pdcch_type0_css_coreset_config.h</code> | `include/ocudu/ran/pdcch/pdcch_type0_css_coreset_config.h` | exact | yes | yes | 11 |
| <code>include/ocudu/ran/pdsch/pdsch_dmrs_symbol_mask.h</code> | `include/ocudu/ran/pdsch/pdsch_dmrs_symbol_mask.h` | exact | yes | yes | 14 |
| <code>include/ocudu/ran/pdsch/pdsch_mcs.h</code> | `include/ocudu/ran/pdsch/pdsch_mcs.h` | exact | yes | yes | 14 |
| <code>include/ocudu/ran/plmn_identity.h</code> | `include/ocudu/ran/plmn_identity.h` | exact | yes | yes | 12 |
| <code>include/ocudu/ran/prach/*</code> | `include/ocudu/ran/prach` | resolved pattern | match | match | 11 |
| <code>include/ocudu/ran/prach/prach_configuration.h</code> | `include/ocudu/ran/prach/prach_configuration.h` | exact | yes | yes | 11 |
| <code>include/ocudu/ran/prach/prach_preamble_information.h</code> | `include/ocudu/ran/prach/prach_preamble_information.h` | exact | yes | yes | 14, 15 |
| <code>include/ocudu/ran/pucch/*</code> | `include/ocudu/ran/pucch` | resolved pattern | match | match | 14 |
| <code>include/ocudu/ran/pucch/pucch_mapping.h</code> | `include/ocudu/ran/pucch/pucch_mapping.h` | exact | yes | yes | 14 |
| <code>include/ocudu/ran/pucch/pucch_tpc.h</code> | `include/ocudu/ran/pucch/pucch_tpc.h` | exact | yes | yes | 16 |
| <code>include/ocudu/ran/pusch/*.h</code> | `include/ocudu/ran/pusch` | resolved pattern | match | match | 14 |
| <code>include/ocudu/ran/pusch/pusch_time_domain_resource.h</code> | `include/ocudu/ran/pusch/pusch_time_domain_resource.h` | exact | yes | yes | 11 |
| <code>include/ocudu/ran/pusch/pusch_tpc.h</code> | `include/ocudu/ran/pusch/pusch_tpc.h` | exact | yes | yes | 16 |
| <code>include/ocudu/ran/pusch/pusch_uci_beta_offset.h</code> | `include/ocudu/ran/pusch/pusch_uci_beta_offset.h` | exact | yes | yes | 14 |
| <code>include/ocudu/ran/pusch/ulsch_info.h</code> | `include/ocudu/ran/pusch/ulsch_info.h` | exact | yes | yes | 14 |
| <code>include/ocudu/ran/rnti.h</code> | `include/ocudu/ran/rnti.h` | exact | yes | yes | 3, 33 |
| <code>include/ocudu/ran/sch/tbs_calculator.h</code> | `include/ocudu/ran/sch/tbs_calculator.h` | exact | yes | yes | 14 |
| <code>include/ocudu/ran/slot_point.h</code> | `include/ocudu/ran/slot_point.h` | exact | yes | yes | 3, 33 |
| <code>include/ocudu/ran/sr_configuration.h</code> | `include/ocudu/ran/sr_configuration.h` | exact | yes | yes | 11 |
| <code>include/ocudu/ran/ssb/pbch_mib_message.h</code> | `include/ocudu/ran/ssb/pbch_mib_message.h` | exact | yes | yes | 11 |
| <code>include/ocudu/ran/ssb/pbch_mib_pack.h</code> | `include/ocudu/ran/ssb/pbch_mib_pack.h` | exact | yes | yes | 11, 14 |
| <code>include/ocudu/ran/ssb/ssb_mapping.h</code> | `include/ocudu/ran/ssb/ssb_mapping.h` | exact | yes | yes | 15 |
| <code>include/ocudu/ran/subcarrier_spacing.h</code> | `include/ocudu/ran/subcarrier_spacing.h` | exact | yes | yes | 3, 33 |
| <code>include/ocudu/ran/transform_precoding/</code> | `include/ocudu/ran/transform_precoding` | exact | yes | yes | 14 |
| <code>include/ocudu/rlc/rlc_config.h</code> | `include/ocudu/rlc/rlc_config.h` | exact | yes | yes | 3, 10 |
| <code>include/ocudu/rlc/rlc_entity.h</code> | `include/ocudu/rlc/rlc_entity.h` | exact | yes | yes | 3 |
| <code>include/ocudu/rlc/rlc_factory.h</code> | `include/ocudu/rlc/rlc_factory.h` | exact | yes | yes | 3, 5, 10, 23 |
| <code>include/ocudu/rlc/rlc_metrics.h</code> | `include/ocudu/rlc/rlc_metrics.h` | exact | yes | yes | 3 |
| <code>include/ocudu/rlc/rlc_resource_defaults.h</code> | `include/ocudu/rlc/rlc_resource_defaults.h` | exact | yes | yes | 3 |
| <code>include/ocudu/rlc/rlc_rx.h</code> | `include/ocudu/rlc/rlc_rx.h` | exact | yes | yes | 3 |
| <code>include/ocudu/rlc/rlc_rx_metrics.h</code> | `include/ocudu/rlc/rlc_rx_metrics.h` | exact | yes | yes | 3 |
| <code>include/ocudu/rlc/rlc_srb_config_factory.h</code> | `include/ocudu/rlc/rlc_srb_config_factory.h` | exact | yes | yes | 3 |
| <code>include/ocudu/rlc/rlc_tx.h</code> | `include/ocudu/rlc/rlc_tx.h` | exact | yes | yes | 3 |
| <code>include/ocudu/rlc/rlc_tx_metrics.h</code> | `include/ocudu/rlc/rlc_tx_metrics.h` | exact | yes | yes | 3 |
| <code>include/ocudu/rlc/rlc_window_seg_pool_factory.h</code> | `include/ocudu/rlc/rlc_window_seg_pool_factory.h` | exact | yes | yes | 3 |
| <code>include/ocudu/rlc/rlc_window_seg_pools.h</code> | `include/ocudu/rlc/rlc_window_seg_pools.h` | exact | yes | yes | 3 |
| <code>include/ocudu/rrc/ue_cap_utils.h</code> | `include/ocudu/rrc/ue_cap_utils.h` | exact | yes | yes | 11, 17 |
| <code>include/ocudu/ru/</code> | `include/ocudu/ru` | exact | yes | yes | 14 |
| <code>include/ocudu/ru/*.h</code> | `include/ocudu/ru` | resolved pattern | match | match | 14 |
| <code>include/ocudu/sdap/sdap.h</code> | `include/ocudu/sdap/sdap.h` | exact | yes | yes | 3, 11 |
| <code>include/ocudu/sdap/sdap_config.h</code> | `include/ocudu/sdap/sdap_config.h` | exact | yes | yes | 3 |
| <code>include/ocudu/sdap/sdap_factory.h</code> | `include/ocudu/sdap/sdap_factory.h` | exact | yes | yes | 3 |
| <code>include/ocudu/sdap/sdap_mapper.h</code> | `include/ocudu/sdap/sdap_mapper.h` | exact | yes | yes | 3 |
| <code>include/ocudu/security/ciphering.h</code> | `include/ocudu/security/ciphering.h` | exact | yes | yes | 3, 5, 23 |
| <code>include/ocudu/security/ciphering_engine.h</code> | `include/ocudu/security/ciphering_engine.h` | exact | yes | yes | 3 |
| <code>include/ocudu/security/integrity.h</code> | `include/ocudu/security/integrity.h` | exact | yes | yes | 3 |
| <code>include/ocudu/security/integrity_engine.h</code> | `include/ocudu/security/integrity_engine.h` | exact | yes | yes | 3 |
| <code>include/ocudu/security/s3g.h</code> | `include/ocudu/security/s3g.h` | exact | yes | yes | 3 |
| <code>include/ocudu/security/security.h</code> | `include/ocudu/security/security.h` | exact | yes | yes | 3, 11, 12, 13 |
| <code>include/ocudu/security/security_asn1_utils.h</code> | `include/ocudu/security/security_asn1_utils.h` | exact | yes | yes | 3 |
| <code>include/ocudu/security/security_engine.h</code> | `include/ocudu/security/security_engine.h` | exact | yes | yes | 3 |
| <code>include/ocudu/security/security_engine_factory.h</code> | `include/ocudu/security/security_engine_factory.h` | exact | yes | yes | 3, 12 |
| <code>include/ocudu/security/ssl.h</code> | `include/ocudu/security/ssl.h` | exact | yes | yes | 3, 12 |
| <code>include/ocudu/security/zuc.h</code> | `include/ocudu/security/zuc.h` | exact | yes | yes | 3 |
| <code>include/ocudu/support/async/</code> | `include/ocudu/support/async` | exact | yes | yes | 11 |
| <code>include/ocudu/support/executors/*</code> | `include/ocudu/support/executors` | resolved pattern | match | match | 11 |
| <code>include/ocudu/support/executors/blocking_task_worker.h</code> | `include/ocudu/support/executors/blocking_task_worker.h` | exact | yes | yes | 4 |
| <code>include/ocudu/support/executors/execute_until_success.h</code> | `include/ocudu/support/executors/execute_until_success.h` | exact | yes | yes | 4 |
| <code>include/ocudu/support/executors/execution_context_description.h</code> | `include/ocudu/support/executors/execution_context_description.h` | exact | yes | yes | 4 |
| <code>include/ocudu/support/executors/executor_decoration_factory.h</code> | `include/ocudu/support/executors/executor_decoration_factory.h` | exact | yes | yes | 4 |
| <code>include/ocudu/support/executors/executor_throttler.h</code> | `include/ocudu/support/executors/executor_throttler.h` | exact | yes | yes | 4 |
| <code>include/ocudu/support/executors/executor_tracer.h</code> | `include/ocudu/support/executors/executor_tracer.h` | exact | yes | yes | 4 |
| <code>include/ocudu/support/executors/inline_task_executor.h</code> | `include/ocudu/support/executors/inline_task_executor.h` | exact | yes | yes | 4 |
| <code>include/ocudu/support/executors/manual_task_worker.h</code> | `include/ocudu/support/executors/manual_task_worker.h` | exact | yes | yes | 4, 17, 31, 32 |
| <code>include/ocudu/support/executors/priority_task_worker.h</code> | `include/ocudu/support/executors/priority_task_worker.h` | exact | yes | yes | 4 |
| <code>include/ocudu/support/executors/run_loop.h</code> | — | missing | — | yes<br><code>include/ocudu/support/executors/run_loop.h</code> | 4 |
| <code>include/ocudu/support/executors/sequential_metrics_executor.h</code> | `include/ocudu/support/executors/sequential_metrics_executor.h` | exact | yes | yes | 4 |
| <code>include/ocudu/support/executors/strand_executor.h</code> | `include/ocudu/support/executors/strand_executor.h` | exact | yes | yes | 4 |
| <code>include/ocudu/support/executors/sync_task_executor.h</code> | `include/ocudu/support/executors/sync_task_executor.h` | exact | yes | yes | 4 |
| <code>include/ocudu/support/executors/task_execution_manager.h</code> | `include/ocudu/support/executors/task_execution_manager.h` | exact | yes | yes | 4 |
| <code>include/ocudu/support/executors/task_executor.h</code> | `include/ocudu/support/executors/task_executor.h` | exact | yes | yes | 4, 33 |
| <code>include/ocudu/support/executors/task_fork_limiter.h</code> | `include/ocudu/support/executors/task_fork_limiter.h` | exact | yes | yes | 4 |
| <code>include/ocudu/support/executors/task_redispatcher.h</code> | `include/ocudu/support/executors/task_redispatcher.h` | exact | yes | yes | 4 |
| <code>include/ocudu/support/executors/task_worker.h</code> | `include/ocudu/support/executors/task_worker.h` | exact | yes | yes | 4 |
| <code>include/ocudu/support/executors/task_worker_pool.h</code> | `include/ocudu/support/executors/task_worker_pool.h` | exact | yes | yes | 4 |
| <code>include/ocudu/support/executors/thread_utils.h</code> | `include/ocudu/support/executors/thread_utils.h` | exact | yes | yes | 4 |
| <code>include/ocudu/support/executors/unique_thread.h</code> | `include/ocudu/support/executors/unique_thread.h` | exact | yes | yes | 4 |
| <code>include/ocudu/support/file_vector.h</code> | `include/ocudu/support/file_vector.h` | exact | yes | yes | 14, 31, 32 |
| <code>include/ocudu/support/io/io_broker.h</code> | `include/ocudu/support/io/io_broker.h` | exact | yes | yes | 12 |
| <code>include/ocudu/support/memory_pool/heap_memory_resource.h</code> | `include/ocudu/support/memory_pool/heap_memory_resource.h` | exact | yes | yes | 4 |
| <code>include/ocudu/support/memory_pool/linear_memory_allocator.h</code> | `include/ocudu/support/memory_pool/linear_memory_allocator.h` | exact | yes | yes | 4 |
| <code>include/ocudu/support/memory_pool/ring_memory_allocator.h</code> | `include/ocudu/support/memory_pool/ring_memory_allocator.h` | exact | yes | yes | 4 |
| <code>include/ocudu/support/ocudu_assert.h</code> | `include/ocudu/support/ocudu_assert.h` | exact | yes | yes | 11 |
| <code>include/ocudu/support/timers.h</code> | `include/ocudu/support/timers.h` | exact | yes | yes | 4, 17, 31, 32 |
| <code>include/ocudu/ue/</code> | `include/ocudu/ue` | already created | — | — | 17 |
| <code>include/ocudu/ue/&lt;area&gt;/</code> | <code>include/ocudu/ue/&lt;area&gt;</code> | planned (ADR 0002) | — | — | 17 |
| <code>include/ocudu/ue/gw/ue_gw.h</code> | <code>include/ocudu/ue/gw/ue_gw.h</code> | planned (ADR 0002) | — | — | 12 |
| <code>include/ocudu/ue/l1_l2/ue_l1_l2_interface.h</code> | <code>include/ocudu/ue/l1_l2/ue_l1_l2_interface.h</code> | planned (ADR 0002) | — | — | 11 |
| <code>include/ocudu/ue/mac/</code> | <code>include/ocudu/ue/mac</code> | planned (ADR 0002) | — | — | 11 |
| <code>include/ocudu/ue/pdcp/ue_pdcp_config.h</code> | `include/ocudu/ue/pdcp/ue_pdcp_config.h` | already created | — | — | 10 |
| <code>include/ocudu/ue/phy/ue_split72_interface.h</code> | <code>include/ocudu/ue/phy/ue_split72_interface.h</code> | planned (ADR 0002) | — | — | 14 |
| <code>include/ocudu/ue/rlc/ue_rlc_factory.h</code> | `include/ocudu/ue/rlc/ue_rlc_factory.h` | already created | — | — | 10 |
| <code>include/ocudu/ue/rrc/</code> | <code>include/ocudu/ue/rrc</code> | planned (ADR 0002) | — | — | 11 |
| <code>include/ocudu/ue/security/ue_key_derivation.h</code> | <code>include/ocudu/ue/security/ue_key_derivation.h</code> | planned (ADR 0002) | — | — | 12 |
| <code>include/ocudu/ue/stack/ue_executor_mapper.h</code> | <code>include/ocudu/ue/stack/ue_executor_mapper.h</code> | planned (ADR 0002) | — | — | 11 |
| <code>include/ocudu/ue/support/ue_version.h</code> | `include/ocudu/ue/support/ue_version.h` | already created | — | — | 17 |
| <code>include/ocudu/ue/usim/</code> | <code>include/ocudu/ue/usim</code> | planned (ADR 0002) | — | — | 12 |
| <code>include/ocudu/ue/usim/ue_usim.h</code> | <code>include/ocudu/ue/usim/ue_usim.h</code> | planned (ADR 0002) | — | — | 12 |
| <code>include/ocudu/ue/virtual_l1/</code> | <code>include/ocudu/ue/virtual_l1</code> | planned (ADR 0002) | — | — | 11 |
| <code>include/ocudu/xnap/</code> | `include/ocudu/xnap` | exact | yes | yes | 13 |
| <code>include/ocudu_ue/</code> | `include/ocudu/ue` | superseded by ADR 0002 | — | — | 1 |
| <code>include/ocudu_ue/l1_l2/ue_l1_l2_interface.h</code> | <code>include/ocudu/ue/l1_l2/ue_l1_l2_interface.h</code> | superseded by ADR 0002 | — | — | 33 |
| <code>integrity.h</code> | `include/ocudu/security/integrity.h` | resolved shorthand | via mapping | via mapping | 12 |
| <code>issue_generator/**</code> | `docs/ue/planning/issue_generator` | resolved pattern | — | — | 2 |
| <code>lcid_dl_sch.h</code> | `include/ocudu/ran/logical_channel/lcid_dl_sch.h` | resolved shorthand | via mapping | via mapping | 11 |
| <code>lib/</code> | `lib` | exact | yes | yes | 17 |
| <code>lib/&lt;product&gt;/</code> | `lib/cu_cp`<br>`lib/cu_up`<br>`lib/du` | resolved shorthand | via mapping | via mapping | 17 |
| <code>lib/CMakeLists.txt</code> | `lib/CMakeLists.txt` | exact | yes | yes | 17 |
| <code>lib/asn1</code> | `lib/asn1` | exact | yes | yes | 5, 23 |
| <code>lib/asn1/</code> | `lib/asn1` | exact | yes | yes | 25 |
| <code>lib/asn1/CMakeLists.txt</code> | `lib/asn1/CMakeLists.txt` | exact | yes | yes | 3 |
| <code>lib/asn1/rrc_nr</code> | `lib/asn1/rrc_nr` | exact | yes | yes | 17 |
| <code>lib/asn1/rrc_nr/CMakeLists.txt</code> | `lib/asn1/rrc_nr/CMakeLists.txt` | exact | yes | yes | 3, 5, 10, 23 |
| <code>lib/cu_cp/cell_meas_manager/</code> | `lib/cu_cp/cell_meas_manager` | exact | yes | yes | 13 |
| <code>lib/cu_cp/routines/mobility/</code> | `lib/cu_cp/routines/mobility` | exact | yes | yes | 13 |
| <code>lib/cu_cp/routines/mobility/handover_reconfiguration_routine.*</code> | `lib/cu_cp/routines/mobility/handover_reconfiguration_routine.cpp`<br>`lib/cu_cp/routines/mobility/handover_reconfiguration_routine.h` | resolved pattern | match | match | 13 |
| <code>lib/cu_cp/routines/mobility/inter_cu_handover_*</code> | `lib/cu_cp/routines/mobility/inter_cu_handover_execution_target_routine.cpp`<br>`lib/cu_cp/routines/mobility/inter_cu_handover_execution_target_routine.h`<br>`lib/cu_cp/routines/mobility/inter_cu_handover_source_routine.cpp`<br>`lib/cu_cp/routines/mobility/inter_cu_handover_source_routine.h`<br>`lib/cu_cp/routines/mobility/inter_cu_handover_target_routine.cpp`<br>`lib/cu_cp/routines/mobility/inter_cu_handover_target_routine.h` | resolved pattern | match | match | 13 |
| <code>lib/cu_cp/up_resource_manager/up_resource_manager_helpers.cpp</code> | `lib/cu_cp/up_resource_manager/up_resource_manager_helpers.cpp` | exact | yes | yes | 11 |
| <code>lib/du/du_high/</code> | `lib/du/du_high` | exact | yes | yes | 11 |
| <code>lib/du/du_high/du_manager/converters/asn1_rrc_config_helpers.*</code> | `lib/du/du_high/du_manager/converters/asn1_rrc_config_helpers.cpp`<br>`lib/du/du_high/du_manager/converters/asn1_rrc_config_helpers.h` | resolved pattern | match | match | 11 |
| <code>lib/du/du_high/du_manager/converters/asn1_sys_info_packer.*</code> | `lib/du/du_high/du_manager/converters/asn1_sys_info_packer.cpp`<br>`lib/du/du_high/du_manager/converters/asn1_sys_info_packer.h` | resolved pattern | match | match | 11 |
| <code>lib/du/du_high/du_manager/converters/rlc_config_helpers.*</code> | `lib/du/du_high/du_manager/converters/rlc_config_helpers.cpp`<br>`lib/du/du_high/du_manager/converters/rlc_config_helpers.h` | resolved pattern | match | match | 11 |
| <code>lib/du/du_high/du_manager/ran_resource_management/du_pdsch_resource_manager.h</code> | `lib/du/du_high/du_manager/ran_resource_management/du_pdsch_resource_manager.h` | exact | yes | yes | 4 |
| <code>lib/du/du_high/o_du_high_impl.cpp</code> | `lib/du/du_high/o_du_high_impl.cpp` | exact | yes | yes | 11 |
| <code>lib/du/du_high/test_mode/</code> | `lib/du/du_high/test_mode` | exact | yes | yes | 17 |
| <code>lib/e1ap/common/e1ap_asn1_packer.h</code> | `lib/e1ap/common/e1ap_asn1_packer.h` | exact | yes | yes | 4 |
| <code>lib/f1ap/f1ap_asn1_packer.h</code> | `lib/f1ap/f1ap_asn1_packer.h` | exact | yes | yes | 4 |
| <code>lib/fapi</code> | `include/ocudu/fapi` | moved / renamed | via mapping | — | 5, 23 |
| <code>lib/fapi_adaptor</code> | `lib/fapi_adaptor` | exact | yes | yes | 3, 5, 23 |
| <code>lib/fapi_adaptor/CMakeLists.txt</code> | `lib/fapi_adaptor/CMakeLists.txt` | exact | yes | yes | 3 |
| <code>lib/fapi_adaptor/mac/CMakeLists.txt</code> | `lib/fapi_adaptor/mac/CMakeLists.txt` | exact | yes | yes | 3 |
| <code>lib/fapi_adaptor/mac/mac_fapi_fastpath_adaptor_factory_impl.cpp</code> | `lib/fapi_adaptor/mac/mac_fapi_fastpath_adaptor_factory_impl.cpp` | exact | yes | yes | 3 |
| <code>lib/fapi_adaptor/mac/mac_fapi_fastpath_adaptor_factory_impl.h</code> | `lib/fapi_adaptor/mac/mac_fapi_fastpath_adaptor_factory_impl.h` | exact | yes | yes | 3 |
| <code>lib/fapi_adaptor/mac/mac_fapi_fastpath_adaptor_impl.cpp</code> | `lib/fapi_adaptor/mac/mac_fapi_fastpath_adaptor_impl.cpp` | exact | yes | yes | 3 |
| <code>lib/fapi_adaptor/mac/mac_fapi_fastpath_adaptor_impl.h</code> | `lib/fapi_adaptor/mac/mac_fapi_fastpath_adaptor_impl.h` | exact | yes | yes | 3 |
| <code>lib/fapi_adaptor/mac/mac_fapi_sector_fastpath_adaptor_impl.cpp</code> | `lib/fapi_adaptor/mac/mac_fapi_sector_fastpath_adaptor_impl.cpp` | exact | yes | yes | 3 |
| <code>lib/fapi_adaptor/mac/mac_fapi_sector_fastpath_adaptor_impl.h</code> | `lib/fapi_adaptor/mac/mac_fapi_sector_fastpath_adaptor_impl.h` | exact | yes | yes | 3 |
| <code>lib/fapi_adaptor/mac/p5/CMakeLists.txt</code> | `lib/fapi_adaptor/mac/p5/CMakeLists.txt` | exact | yes | yes | 3 |
| <code>lib/fapi_adaptor/mac/p5/mac_fapi_p5_fastpath_cell_operation_controller_impl.cpp</code> | `lib/fapi_adaptor/mac/p5/mac_fapi_p5_fastpath_cell_operation_controller_impl.cpp` | exact | yes | yes | 3 |
| <code>lib/fapi_adaptor/mac/p5/mac_fapi_p5_fastpath_cell_operation_controller_impl.h</code> | `lib/fapi_adaptor/mac/p5/mac_fapi_p5_fastpath_cell_operation_controller_impl.h` | exact | yes | yes | 3 |
| <code>lib/fapi_adaptor/mac/p5/mac_fapi_p5_sector_fastpath_adaptor_impl.cpp</code> | `lib/fapi_adaptor/mac/p5/mac_fapi_p5_sector_fastpath_adaptor_impl.cpp` | exact | yes | yes | 3 |
| <code>lib/fapi_adaptor/mac/p5/mac_fapi_p5_sector_fastpath_adaptor_impl.h</code> | `lib/fapi_adaptor/mac/p5/mac_fapi_p5_sector_fastpath_adaptor_impl.h` | exact | yes | yes | 3 |
| <code>lib/fapi_adaptor/mac/p5/mac_fapi_p5_start_cell_procedure.cpp</code> | `lib/fapi_adaptor/mac/p5/mac_fapi_p5_start_cell_procedure.cpp` | exact | yes | yes | 3 |
| <code>lib/fapi_adaptor/mac/p5/mac_fapi_p5_start_cell_procedure.h</code> | `lib/fapi_adaptor/mac/p5/mac_fapi_p5_start_cell_procedure.h` | exact | yes | yes | 3 |
| <code>lib/fapi_adaptor/mac/p5/mac_fapi_p5_stop_cell_procedure.cpp</code> | `lib/fapi_adaptor/mac/p5/mac_fapi_p5_stop_cell_procedure.cpp` | exact | yes | yes | 3 |
| <code>lib/fapi_adaptor/mac/p5/mac_fapi_p5_stop_cell_procedure.h</code> | `lib/fapi_adaptor/mac/p5/mac_fapi_p5_stop_cell_procedure.h` | exact | yes | yes | 3 |
| <code>lib/fapi_adaptor/mac/p5/p5_responses_handler.cpp</code> | `lib/fapi_adaptor/mac/p5/p5_responses_handler.cpp` | exact | yes | yes | 3 |
| <code>lib/fapi_adaptor/mac/p5/p5_responses_handler.h</code> | `lib/fapi_adaptor/mac/p5/p5_responses_handler.h` | exact | yes | yes | 3 |
| <code>lib/fapi_adaptor/mac/p5/p5_transaction_outcome_manager.h</code> | `lib/fapi_adaptor/mac/p5/p5_transaction_outcome_manager.h` | exact | yes | yes | 3 |
| <code>lib/fapi_adaptor/mac/p7/</code> | `lib/fapi_adaptor/mac/p7` | exact | yes | yes | 5, 23 |
| <code>lib/fapi_adaptor/mac/p7/CMakeLists.txt</code> | `lib/fapi_adaptor/mac/p7/CMakeLists.txt` | exact | yes | yes | 3 |
| <code>lib/fapi_adaptor/mac/p7/fapi_to_mac_error_indication_fastpath_translator.cpp</code> | `lib/fapi_adaptor/mac/p7/fapi_to_mac_error_indication_fastpath_translator.cpp` | exact | yes | yes | 3 |
| <code>lib/fapi_adaptor/mac/p7/fapi_to_mac_error_indication_fastpath_translator.h</code> | `lib/fapi_adaptor/mac/p7/fapi_to_mac_error_indication_fastpath_translator.h` | exact | yes | yes | 3 |
| <code>lib/fapi_adaptor/mac/p7/fapi_to_mac_indications_fastpath_translator.cpp</code> | `lib/fapi_adaptor/mac/p7/fapi_to_mac_indications_fastpath_translator.cpp` | exact | yes | yes | 3 |
| <code>lib/fapi_adaptor/mac/p7/fapi_to_mac_indications_fastpath_translator.h</code> | `lib/fapi_adaptor/mac/p7/fapi_to_mac_indications_fastpath_translator.h` | exact | yes | yes | 3 |
| <code>lib/fapi_adaptor/mac/p7/fapi_to_mac_slot_indication_fastpath_translator.cpp</code> | `lib/fapi_adaptor/mac/p7/fapi_to_mac_slot_indication_fastpath_translator.cpp` | exact | yes | yes | 3 |
| <code>lib/fapi_adaptor/mac/p7/fapi_to_mac_slot_indication_fastpath_translator.h</code> | `lib/fapi_adaptor/mac/p7/fapi_to_mac_slot_indication_fastpath_translator.h` | exact | yes | yes | 3 |
| <code>lib/fapi_adaptor/mac/p7/mac_fapi_p7_sector_fastpath_adaptor_factory_impl.cpp</code> | `lib/fapi_adaptor/mac/p7/mac_fapi_p7_sector_fastpath_adaptor_factory_impl.cpp` | exact | yes | yes | 3 |
| <code>lib/fapi_adaptor/mac/p7/mac_fapi_p7_sector_fastpath_adaptor_factory_impl.h</code> | `lib/fapi_adaptor/mac/p7/mac_fapi_p7_sector_fastpath_adaptor_factory_impl.h` | exact | yes | yes | 3 |
| <code>lib/fapi_adaptor/mac/p7/mac_fapi_p7_sector_fastpath_adaptor_impl.cpp</code> | `lib/fapi_adaptor/mac/p7/mac_fapi_p7_sector_fastpath_adaptor_impl.cpp` | exact | yes | yes | 3 |
| <code>lib/fapi_adaptor/mac/p7/mac_fapi_p7_sector_fastpath_adaptor_impl.h</code> | `lib/fapi_adaptor/mac/p7/mac_fapi_p7_sector_fastpath_adaptor_impl.h` | exact | yes | yes | 3 |
| <code>lib/fapi_adaptor/mac/p7/mac_fapi_p7_sector_fastpath_adaptor_impl_config.h</code> | `lib/fapi_adaptor/mac/p7/mac_fapi_p7_sector_fastpath_adaptor_impl_config.h` | exact | yes | yes | 3 |
| <code>lib/fapi_adaptor/mac/p7/mac_to_fapi_fastpath_translator.cpp</code> | `lib/fapi_adaptor/mac/p7/mac_to_fapi_fastpath_translator.cpp` | exact | yes | yes | 3 |
| <code>lib/fapi_adaptor/mac/p7/mac_to_fapi_fastpath_translator.h</code> | `lib/fapi_adaptor/mac/p7/mac_to_fapi_fastpath_translator.h` | exact | yes | yes | 3 |
| <code>lib/fapi_adaptor/mac/p7/pdu_translators/CMakeLists.txt</code> | `lib/fapi_adaptor/mac/p7/pdu_translators/CMakeLists.txt` | exact | yes | yes | 3 |
| <code>lib/fapi_adaptor/mac/p7/pdu_translators/csi_rs.cpp</code> | `lib/fapi_adaptor/mac/p7/pdu_translators/csi_rs.cpp` | exact | yes | yes | 3 |
| <code>lib/fapi_adaptor/mac/p7/pdu_translators/csi_rs.h</code> | `lib/fapi_adaptor/mac/p7/pdu_translators/csi_rs.h` | exact | yes | yes | 3 |
| <code>lib/fapi_adaptor/mac/p7/pdu_translators/pdcch.cpp</code> | `lib/fapi_adaptor/mac/p7/pdu_translators/pdcch.cpp` | exact | yes | yes | 3 |
| <code>lib/fapi_adaptor/mac/p7/pdu_translators/pdcch.h</code> | `lib/fapi_adaptor/mac/p7/pdu_translators/pdcch.h` | exact | yes | yes | 3 |
| <code>lib/fapi_adaptor/mac/p7/pdu_translators/pdsch.cpp</code> | `lib/fapi_adaptor/mac/p7/pdu_translators/pdsch.cpp` | exact | yes | yes | 3 |
| <code>lib/fapi_adaptor/mac/p7/pdu_translators/pdsch.h</code> | `lib/fapi_adaptor/mac/p7/pdu_translators/pdsch.h` | exact | yes | yes | 3 |
| <code>lib/fapi_adaptor/mac/p7/pdu_translators/prach.cpp</code> | `lib/fapi_adaptor/mac/p7/pdu_translators/prach.cpp` | exact | yes | yes | 3 |
| <code>lib/fapi_adaptor/mac/p7/pdu_translators/prach.h</code> | `lib/fapi_adaptor/mac/p7/pdu_translators/prach.h` | exact | yes | yes | 3 |
| <code>lib/fapi_adaptor/mac/p7/pdu_translators/prs.cpp</code> | `lib/fapi_adaptor/mac/p7/pdu_translators/prs.cpp` | exact | yes | yes | 3 |
| <code>lib/fapi_adaptor/mac/p7/pdu_translators/prs.h</code> | `lib/fapi_adaptor/mac/p7/pdu_translators/prs.h` | exact | yes | yes | 3 |
| <code>lib/fapi_adaptor/mac/p7/pdu_translators/pucch.cpp</code> | `lib/fapi_adaptor/mac/p7/pdu_translators/pucch.cpp` | exact | yes | yes | 3 |
| <code>lib/fapi_adaptor/mac/p7/pdu_translators/pucch.h</code> | `lib/fapi_adaptor/mac/p7/pdu_translators/pucch.h` | exact | yes | yes | 3 |
| <code>lib/fapi_adaptor/mac/p7/pdu_translators/pusch.cpp</code> | `lib/fapi_adaptor/mac/p7/pdu_translators/pusch.cpp` | exact | yes | yes | 3 |
| <code>lib/fapi_adaptor/mac/p7/pdu_translators/pusch.h</code> | `lib/fapi_adaptor/mac/p7/pdu_translators/pusch.h` | exact | yes | yes | 3 |
| <code>lib/fapi_adaptor/mac/p7/pdu_translators/srs.cpp</code> | `lib/fapi_adaptor/mac/p7/pdu_translators/srs.cpp` | exact | yes | yes | 3 |
| <code>lib/fapi_adaptor/mac/p7/pdu_translators/srs.h</code> | `lib/fapi_adaptor/mac/p7/pdu_translators/srs.h` | exact | yes | yes | 3 |
| <code>lib/fapi_adaptor/mac/p7/pdu_translators/ssb.cpp</code> | `lib/fapi_adaptor/mac/p7/pdu_translators/ssb.cpp` | exact | yes | yes | 3 |
| <code>lib/fapi_adaptor/mac/p7/pdu_translators/ssb.h</code> | `lib/fapi_adaptor/mac/p7/pdu_translators/ssb.h` | exact | yes | yes | 3 |
| <code>lib/fapi_adaptor/phy/CMakeLists.txt</code> | `lib/fapi_adaptor/phy/CMakeLists.txt` | exact | yes | yes | 3 |
| <code>lib/fapi_adaptor/phy/p5/CMakeLists.txt</code> | `lib/fapi_adaptor/phy/p5/CMakeLists.txt` | exact | yes | yes | 3 |
| <code>lib/fapi_adaptor/phy/p5/p5_requests_handler.cpp</code> | `lib/fapi_adaptor/phy/p5/p5_requests_handler.cpp` | exact | yes | yes | 3 |
| <code>lib/fapi_adaptor/phy/p5/p5_requests_handler.h</code> | `lib/fapi_adaptor/phy/p5/p5_requests_handler.h` | exact | yes | yes | 3 |
| <code>lib/fapi_adaptor/phy/p5/phy_fapi_p5_sector_fastpath_adaptor_impl.cpp</code> | `lib/fapi_adaptor/phy/p5/phy_fapi_p5_sector_fastpath_adaptor_impl.cpp` | exact | yes | yes | 3 |
| <code>lib/fapi_adaptor/phy/p5/phy_fapi_p5_sector_fastpath_adaptor_impl.h</code> | `lib/fapi_adaptor/phy/p5/phy_fapi_p5_sector_fastpath_adaptor_impl.h` | exact | yes | yes | 3 |
| <code>lib/fapi_adaptor/phy/p7/CMakeLists.txt</code> | `lib/fapi_adaptor/phy/p7/CMakeLists.txt` | exact | yes | yes | 3 |
| <code>lib/fapi_adaptor/phy/p7/fapi_to_phy_fastpath_translator.cpp</code> | `lib/fapi_adaptor/phy/p7/fapi_to_phy_fastpath_translator.cpp` | exact | yes | yes | 3 |
| <code>lib/fapi_adaptor/phy/p7/fapi_to_phy_fastpath_translator.h</code> | `lib/fapi_adaptor/phy/p7/fapi_to_phy_fastpath_translator.h` | exact | yes | yes | 3 |
| <code>lib/fapi_adaptor/phy/p7/pdu_translators/CMakeLists.txt</code> | `lib/fapi_adaptor/phy/p7/pdu_translators/CMakeLists.txt` | exact | yes | yes | 3 |
| <code>lib/fapi_adaptor/phy/p7/pdu_translators/csi_rs.cpp</code> | `lib/fapi_adaptor/phy/p7/pdu_translators/csi_rs.cpp` | exact | yes | yes | 3 |
| <code>lib/fapi_adaptor/phy/p7/pdu_translators/csi_rs.h</code> | `lib/fapi_adaptor/phy/p7/pdu_translators/csi_rs.h` | exact | yes | yes | 3 |
| <code>lib/fapi_adaptor/phy/p7/pdu_translators/pdcch.cpp</code> | `lib/fapi_adaptor/phy/p7/pdu_translators/pdcch.cpp` | exact | yes | yes | 3 |
| <code>lib/fapi_adaptor/phy/p7/pdu_translators/pdcch.h</code> | `lib/fapi_adaptor/phy/p7/pdu_translators/pdcch.h` | exact | yes | yes | 3 |
| <code>lib/fapi_adaptor/phy/p7/pdu_translators/pdsch.cpp</code> | `lib/fapi_adaptor/phy/p7/pdu_translators/pdsch.cpp` | exact | yes | yes | 3 |
| <code>lib/fapi_adaptor/phy/p7/pdu_translators/pdsch.h</code> | `lib/fapi_adaptor/phy/p7/pdu_translators/pdsch.h` | exact | yes | yes | 3 |
| <code>lib/fapi_adaptor/phy/p7/pdu_translators/prach.cpp</code> | `lib/fapi_adaptor/phy/p7/pdu_translators/prach.cpp` | exact | yes | yes | 3 |
| <code>lib/fapi_adaptor/phy/p7/pdu_translators/prach.h</code> | `lib/fapi_adaptor/phy/p7/pdu_translators/prach.h` | exact | yes | yes | 3 |
| <code>lib/fapi_adaptor/phy/p7/pdu_translators/precoding.h</code> | `lib/fapi_adaptor/phy/p7/pdu_translators/precoding.h` | exact | yes | yes | 3 |
| <code>lib/fapi_adaptor/phy/p7/pdu_translators/prs.cpp</code> | `lib/fapi_adaptor/phy/p7/pdu_translators/prs.cpp` | exact | yes | yes | 3 |
| <code>lib/fapi_adaptor/phy/p7/pdu_translators/prs.h</code> | `lib/fapi_adaptor/phy/p7/pdu_translators/prs.h` | exact | yes | yes | 3 |
| <code>lib/fapi_adaptor/phy/p7/pdu_translators/pucch.cpp</code> | `lib/fapi_adaptor/phy/p7/pdu_translators/pucch.cpp` | exact | yes | yes | 3 |
| <code>lib/fapi_adaptor/phy/p7/pdu_translators/pucch.h</code> | `lib/fapi_adaptor/phy/p7/pdu_translators/pucch.h` | exact | yes | yes | 3 |
| <code>lib/fapi_adaptor/phy/p7/pdu_translators/pusch.cpp</code> | `lib/fapi_adaptor/phy/p7/pdu_translators/pusch.cpp` | exact | yes | yes | 3 |
| <code>lib/fapi_adaptor/phy/p7/pdu_translators/pusch.h</code> | `lib/fapi_adaptor/phy/p7/pdu_translators/pusch.h` | exact | yes | yes | 3 |
| <code>lib/fapi_adaptor/phy/p7/pdu_translators/srs.cpp</code> | `lib/fapi_adaptor/phy/p7/pdu_translators/srs.cpp` | exact | yes | yes | 3 |
| <code>lib/fapi_adaptor/phy/p7/pdu_translators/srs.h</code> | `lib/fapi_adaptor/phy/p7/pdu_translators/srs.h` | exact | yes | yes | 3 |
| <code>lib/fapi_adaptor/phy/p7/pdu_translators/ssb.cpp</code> | `lib/fapi_adaptor/phy/p7/pdu_translators/ssb.cpp` | exact | yes | yes | 3 |
| <code>lib/fapi_adaptor/phy/p7/pdu_translators/ssb.h</code> | `lib/fapi_adaptor/phy/p7/pdu_translators/ssb.h` | exact | yes | yes | 3 |
| <code>lib/fapi_adaptor/phy/p7/phy_fapi_p7_sector_fastpath_adaptor_impl.cpp</code> | `lib/fapi_adaptor/phy/p7/phy_fapi_p7_sector_fastpath_adaptor_impl.cpp` | exact | yes | yes | 3 |
| <code>lib/fapi_adaptor/phy/p7/phy_fapi_p7_sector_fastpath_adaptor_impl.h</code> | `lib/fapi_adaptor/phy/p7/phy_fapi_p7_sector_fastpath_adaptor_impl.h` | exact | yes | yes | 3 |
| <code>lib/fapi_adaptor/phy/p7/phy_to_fapi_error_event_fastpath_translator.cpp</code> | `lib/fapi_adaptor/phy/p7/phy_to_fapi_error_event_fastpath_translator.cpp` | exact | yes | yes | 3 |
| <code>lib/fapi_adaptor/phy/p7/phy_to_fapi_error_event_fastpath_translator.h</code> | `lib/fapi_adaptor/phy/p7/phy_to_fapi_error_event_fastpath_translator.h` | exact | yes | yes | 3 |
| <code>lib/fapi_adaptor/phy/p7/phy_to_fapi_results_event_fastpath_translator.cpp</code> | `lib/fapi_adaptor/phy/p7/phy_to_fapi_results_event_fastpath_translator.cpp` | exact | yes | yes | 3 |
| <code>lib/fapi_adaptor/phy/p7/phy_to_fapi_results_event_fastpath_translator.h</code> | `lib/fapi_adaptor/phy/p7/phy_to_fapi_results_event_fastpath_translator.h` | exact | yes | yes | 3 |
| <code>lib/fapi_adaptor/phy/p7/phy_to_fapi_time_event_fastpath_translator.cpp</code> | `lib/fapi_adaptor/phy/p7/phy_to_fapi_time_event_fastpath_translator.cpp` | exact | yes | yes | 3 |
| <code>lib/fapi_adaptor/phy/p7/phy_to_fapi_time_event_fastpath_translator.h</code> | `lib/fapi_adaptor/phy/p7/phy_to_fapi_time_event_fastpath_translator.h` | exact | yes | yes | 3 |
| <code>lib/fapi_adaptor/phy/phy_fapi_fastpath_adaptor_factory_impl.cpp</code> | `lib/fapi_adaptor/phy/phy_fapi_fastpath_adaptor_factory_impl.cpp` | exact | yes | yes | 3 |
| <code>lib/fapi_adaptor/phy/phy_fapi_fastpath_adaptor_factory_impl.h</code> | `lib/fapi_adaptor/phy/phy_fapi_fastpath_adaptor_factory_impl.h` | exact | yes | yes | 3 |
| <code>lib/fapi_adaptor/phy/phy_fapi_fastpath_adaptor_impl.cpp</code> | `lib/fapi_adaptor/phy/phy_fapi_fastpath_adaptor_impl.cpp` | exact | yes | yes | 3 |
| <code>lib/fapi_adaptor/phy/phy_fapi_fastpath_adaptor_impl.h</code> | `lib/fapi_adaptor/phy/phy_fapi_fastpath_adaptor_impl.h` | exact | yes | yes | 3 |
| <code>lib/fapi_adaptor/phy/phy_fapi_sector_fastpath_adaptor_impl.cpp</code> | `lib/fapi_adaptor/phy/phy_fapi_sector_fastpath_adaptor_impl.cpp` | exact | yes | yes | 3 |
| <code>lib/fapi_adaptor/phy/phy_fapi_sector_fastpath_adaptor_impl.h</code> | `lib/fapi_adaptor/phy/phy_fapi_sector_fastpath_adaptor_impl.h` | exact | yes | yes | 3 |
| <code>lib/fapi_adaptor/phy_dummy/</code> | `lib/fapi_adaptor/phy_dummy` | exact | yes | yes | 5, 11, 17, 23, 31, 32, 33 |
| <code>lib/fapi_adaptor/phy_dummy/*</code> | `lib/fapi_adaptor/phy_dummy` | resolved pattern | match | match | 11 |
| <code>lib/fapi_adaptor/phy_dummy/CMakeLists.txt</code> | `lib/fapi_adaptor/phy_dummy/CMakeLists.txt` | exact | yes | yes | 3 |
| <code>lib/fapi_adaptor/phy_dummy/phy_dummy_fapi_adaptor_factory.cpp</code> | `lib/fapi_adaptor/phy_dummy/phy_dummy_fapi_adaptor_factory.cpp` | exact | yes | yes | 3 |
| <code>lib/fapi_adaptor/phy_dummy/phy_dummy_fapi_adaptor_impl.*</code> | `lib/fapi_adaptor/phy_dummy/phy_dummy_fapi_adaptor_impl.cpp`<br>`lib/fapi_adaptor/phy_dummy/phy_dummy_fapi_adaptor_impl.h` | resolved pattern | match | match | 11 |
| <code>lib/fapi_adaptor/phy_dummy/phy_dummy_fapi_adaptor_impl.cpp</code> | `lib/fapi_adaptor/phy_dummy/phy_dummy_fapi_adaptor_impl.cpp` | exact | yes | yes | 3 |
| <code>lib/fapi_adaptor/phy_dummy/phy_dummy_fapi_adaptor_impl.h</code> | `lib/fapi_adaptor/phy_dummy/phy_dummy_fapi_adaptor_impl.h` | exact | yes | yes | 3 |
| <code>lib/fapi_adaptor/phy_dummy/phy_dummy_fapi_p5_sector_adaptor.cpp</code> | `lib/fapi_adaptor/phy_dummy/phy_dummy_fapi_p5_sector_adaptor.cpp` | exact | yes | yes | 3 |
| <code>lib/fapi_adaptor/phy_dummy/phy_dummy_fapi_p5_sector_adaptor.h</code> | `lib/fapi_adaptor/phy_dummy/phy_dummy_fapi_p5_sector_adaptor.h` | exact | yes | yes | 3 |
| <code>lib/fapi_adaptor/phy_dummy/phy_dummy_fapi_p7_sector_adaptor.*</code> | `lib/fapi_adaptor/phy_dummy/phy_dummy_fapi_p7_sector_adaptor.cpp`<br>`lib/fapi_adaptor/phy_dummy/phy_dummy_fapi_p7_sector_adaptor.h` | resolved pattern | match | match | 11 |
| <code>lib/fapi_adaptor/phy_dummy/phy_dummy_fapi_p7_sector_adaptor.cpp</code> | `lib/fapi_adaptor/phy_dummy/phy_dummy_fapi_p7_sector_adaptor.cpp` | exact | yes | yes | 3 |
| <code>lib/fapi_adaptor/phy_dummy/phy_dummy_fapi_p7_sector_adaptor.h</code> | `lib/fapi_adaptor/phy_dummy/phy_dummy_fapi_p7_sector_adaptor.h` | exact | yes | yes | 3 |
| <code>lib/fapi_adaptor/phy_dummy/phy_dummy_fapi_sector_adaptor.cpp</code> | `lib/fapi_adaptor/phy_dummy/phy_dummy_fapi_sector_adaptor.cpp` | exact | yes | yes | 3 |
| <code>lib/fapi_adaptor/phy_dummy/phy_dummy_fapi_sector_adaptor.h</code> | `lib/fapi_adaptor/phy_dummy/phy_dummy_fapi_sector_adaptor.h` | exact | yes | yes | 3 |
| <code>lib/fapi_adaptor/phy_dummy/phy_dummy_fapi_sector_executor.h</code> | `lib/fapi_adaptor/phy_dummy/phy_dummy_fapi_sector_executor.h` | exact | yes | yes | 3 |
| <code>lib/fapi_adaptor/phy_dummy/ul_slot_ind_context.h</code> | `lib/fapi_adaptor/phy_dummy/ul_slot_ind_context.h` | exact | yes | yes | 3 |
| <code>lib/fapi_adaptor/precoding_codebook_generator.cpp</code> | `lib/fapi_adaptor/precoding_codebook_generator.cpp` | exact | yes | yes | 3 |
| <code>lib/fapi_adaptor/precoding_codebook_mapper.cpp</code> | `lib/fapi_adaptor/precoding_codebook_mapper.cpp` | exact | yes | yes | 3 |
| <code>lib/fapi_adaptor/precoding_codebook_mapper_functions.h</code> | `lib/fapi_adaptor/precoding_codebook_mapper_functions.h` | exact | yes | yes | 3 |
| <code>lib/fapi_adaptor/precoding_codebook_repository.cpp</code> | `lib/fapi_adaptor/precoding_codebook_repository.cpp` | exact | yes | yes | 3 |
| <code>lib/fapi_adaptor/precoding_codebook_repository_builder.h</code> | `lib/fapi_adaptor/precoding_codebook_repository_builder.h` | exact | yes | yes | 3 |
| <code>lib/fapi_adaptor/uci_part2_correspondence_generator.cpp</code> | `lib/fapi_adaptor/uci_part2_correspondence_generator.cpp` | exact | yes | yes | 3 |
| <code>lib/fapi_adaptor/uci_part2_correspondence_mapper.cpp</code> | `lib/fapi_adaptor/uci_part2_correspondence_mapper.cpp` | exact | yes | yes | 3 |
| <code>lib/fapi_adaptor/uci_part2_correspondence_repository.cpp</code> | `lib/fapi_adaptor/uci_part2_correspondence_repository.cpp` | exact | yes | yes | 3 |
| <code>lib/fapi_adaptor/uci_part2_mapper_functions.h</code> | `lib/fapi_adaptor/uci_part2_mapper_functions.h` | exact | yes | yes | 3 |
| <code>lib/gateways/</code> | `lib/gateways` | exact | yes | yes | 12 |
| <code>lib/gtpu</code> | `lib/gtpu` | exact | yes | yes | 12, 17 |
| <code>lib/gtpu/gtpu_pdu.h</code> | `lib/gtpu/gtpu_pdu.h` | exact | yes | yes | 4 |
| <code>lib/gtpu/gtpu_teid_pool_impl.h</code> | `lib/gtpu/gtpu_teid_pool_impl.h` | exact | yes | yes | 4 |
| <code>lib/mac</code> | `lib/mac` | exact | yes | yes | 17 |
| <code>lib/mac/mac_config_interfaces.h</code> | `lib/mac/mac_config_interfaces.h` | exact | yes | yes | 4 |
| <code>lib/mac/mac_ctrl/mac_scheduler_configurator.h</code> | `lib/mac/mac_ctrl/mac_scheduler_configurator.h` | exact | yes | yes | 4 |
| <code>lib/mac/mac_dl/dl_sch_pdu_assembler.*</code> | `lib/mac/mac_dl/dl_sch_pdu_assembler.cpp`<br>`lib/mac/mac_dl/dl_sch_pdu_assembler.h` | resolved pattern | match | match | 11 |
| <code>lib/mac/mac_dl/dl_sch_pdu_assembler.cpp</code> | `lib/mac/mac_dl/dl_sch_pdu_assembler.cpp` | exact | yes | yes | 11, 17 |
| <code>lib/mac/mac_dl/mac_cell_pcap_writer.*</code> | `lib/mac/mac_dl/mac_cell_pcap_writer.cpp`<br>`lib/mac/mac_dl/mac_cell_pcap_writer.h` | resolved pattern | match | match | 11 |
| <code>lib/mac/mac_dl/mac_scheduler_cell_info_handler.h</code> | `lib/mac/mac_dl/mac_scheduler_cell_info_handler.h` | exact | yes | yes | 4 |
| <code>lib/mac/mac_dl/rar_pdu_assembler.*</code> | `lib/mac/mac_dl/rar_pdu_assembler.cpp`<br>`lib/mac/mac_dl/rar_pdu_assembler.h` | resolved pattern | match | match | 11 |
| <code>lib/mac/mac_dl/rar_pdu_assembler.cpp</code> | `lib/mac/mac_dl/rar_pdu_assembler.cpp` | exact | yes | yes | 11, 17 |
| <code>lib/mac/mac_ul/lcid_ul_sch.h</code> | `lib/mac/mac_ul/lcid_ul_sch.h` | exact | yes | yes | 11 |
| <code>lib/mac/mac_ul/mac_scheduler_ce_info_handler.h</code> | `lib/mac/mac_ul/mac_scheduler_ce_info_handler.h` | exact | yes | yes | 4 |
| <code>lib/mac/mac_ul/mac_ul_processor.h</code> | `lib/mac/mac_ul/mac_ul_processor.h` | exact | yes | yes | 4 |
| <code>lib/mac/mac_ul/mac_ul_sch_pdu.*</code> | `lib/mac/mac_ul/mac_ul_sch_pdu.cpp`<br>`lib/mac/mac_ul/mac_ul_sch_pdu.h` | resolved pattern | match | match | 11 |
| <code>lib/mac/mac_ul/mac_ul_sch_pdu.cpp</code> | `lib/mac/mac_ul/mac_ul_sch_pdu.cpp` | exact | yes | yes | 11, 17 |
| <code>lib/mac/mac_ul/ul_bsr.*</code> | `lib/mac/mac_ul/ul_bsr.cpp`<br>`lib/mac/mac_ul/ul_bsr.h` | resolved pattern | match | match | 11 |
| <code>lib/mac/mac_ul/ul_bsr.cpp</code> | `lib/mac/mac_ul/ul_bsr.cpp` | exact | yes | yes | 11 |
| <code>lib/mac/mac_ul/ul_phr.h</code> | `lib/mac/mac_ul/ul_phr.h` | exact | yes | yes | 16 |
| <code>lib/mac/rnti_manager.h</code> | `lib/mac/rnti_manager.h` | exact | yes | yes | 4 |
| <code>lib/nas/</code> | <code>lib/nas</code> | planned (ADR 0002) | — | — | 12, 17 |
| <code>lib/ngap</code> | `lib/ngap` | exact | yes | yes | 17 |
| <code>lib/ofh/receiver/ofh_receiver_factories.h</code> | `lib/ofh/receiver/ofh_receiver_factories.h` | exact | yes | yes | 4 |
| <code>lib/ofh/support/context_repository_helpers.h</code> | `lib/ofh/support/context_repository_helpers.h` | exact | yes | yes | 4 |
| <code>lib/ofh/transmitter/ofh_data_flow_cplane_scheduling_commands_impl.h</code> | `lib/ofh/transmitter/ofh_data_flow_cplane_scheduling_commands_impl.h` | exact | yes | yes | 4 |
| <code>lib/ofh/transmitter/ofh_data_flow_cplane_scheduling_commands_metrics_decorator.h</code> | `lib/ofh/transmitter/ofh_data_flow_cplane_scheduling_commands_metrics_decorator.h` | exact | yes | yes | 4 |
| <code>lib/ofh/transmitter/ofh_uplink_request_handler_impl.h</code> | `lib/ofh/transmitter/ofh_uplink_request_handler_impl.h` | exact | yes | yes | 4 |
| <code>lib/pcap</code> | `lib/pcap` | exact | yes | yes | 5, 23 |
| <code>lib/pcap/CMakeLists.txt</code> | `lib/pcap/CMakeLists.txt` | exact | yes | yes | 3, 10 |
| <code>lib/pdcp</code> | `lib/pdcp` | exact | yes | yes | 5, 23 |
| <code>lib/pdcp/</code> | `lib/pdcp` | exact | yes | yes | 24, 25 |
| <code>lib/pdcp/CMakeLists.txt</code> | `lib/pdcp/CMakeLists.txt` | exact | yes | yes | 3, 10 |
| <code>lib/pdcp/pdcp_bearer_logger.h</code> | `lib/pdcp/pdcp_bearer_logger.h` | exact | yes | yes | 3 |
| <code>lib/pdcp/pdcp_crypto_token.h</code> | `lib/pdcp/pdcp_crypto_token.h` | exact | yes | yes | 3 |
| <code>lib/pdcp/pdcp_entity_impl.h</code> | `lib/pdcp/pdcp_entity_impl.h` | exact | yes | yes | 3 |
| <code>lib/pdcp/pdcp_entity_rx.cpp</code> | `lib/pdcp/pdcp_entity_rx.cpp` | exact | yes | yes | 3 |
| <code>lib/pdcp/pdcp_entity_rx.h</code> | `lib/pdcp/pdcp_entity_rx.h` | exact | yes | yes | 3 |
| <code>lib/pdcp/pdcp_entity_tx.cpp</code> | `lib/pdcp/pdcp_entity_tx.cpp` | exact | yes | yes | 3, 5 |
| <code>lib/pdcp/pdcp_entity_tx.h</code> | `lib/pdcp/pdcp_entity_tx.h` | exact | yes | yes | 3 |
| <code>lib/pdcp/pdcp_entity_tx_rx_base.h</code> | `lib/pdcp/pdcp_entity_tx_rx_base.h` | exact | yes | yes | 3 |
| <code>lib/pdcp/pdcp_interconnect.h</code> | `lib/pdcp/pdcp_interconnect.h` | exact | yes | yes | 3 |
| <code>lib/pdcp/pdcp_metrics_aggregator.h</code> | `lib/pdcp/pdcp_metrics_aggregator.h` | exact | yes | yes | 3 |
| <code>lib/pdcp/pdcp_pdu.h</code> | `lib/pdcp/pdcp_pdu.h` | exact | yes | yes | 3 |
| <code>lib/pdcp/pdcp_rx_metrics_impl.h</code> | `lib/pdcp/pdcp_rx_metrics_impl.h` | exact | yes | yes | 3 |
| <code>lib/pdcp/pdcp_sn.h</code> | `lib/pdcp/pdcp_sn.h` | exact | yes | yes | 3 |
| <code>lib/pdcp/pdcp_tx_metrics_impl.h</code> | `lib/pdcp/pdcp_tx_metrics_impl.h` | exact | yes | yes | 3 |
| <code>lib/pdcp/pdcp_tx_window.h</code> | `lib/pdcp/pdcp_tx_window.h` | exact | yes | yes | 3 |
| <code>lib/phy</code> | `lib/phy` | exact | yes | yes | 5, 23 |
| <code>lib/phy/</code> | `lib/phy` | exact | yes | yes | 24, 25 |
| <code>lib/phy/CMakeLists.txt</code> | `lib/phy/CMakeLists.txt` | exact | yes | yes | 3 |
| <code>lib/phy/generic_functions</code> | `lib/phy/generic_functions` | exact | yes | yes | 3 |
| <code>lib/phy/generic_functions/</code> | `lib/phy/generic_functions` | exact | yes | yes | 15 |
| <code>lib/phy/generic_functions/CMakeLists.txt</code> | `lib/phy/generic_functions/CMakeLists.txt` | exact | yes | yes | 3 |
| <code>lib/phy/generic_functions/precoding/CMakeLists.txt</code> | `lib/phy/generic_functions/precoding/CMakeLists.txt` | exact | yes | yes | 3 |
| <code>lib/phy/generic_functions/transform_precoding</code> | `lib/phy/generic_functions/transform_precoding` | exact | yes | yes | 14 |
| <code>lib/phy/generic_functions/transform_precoding/CMakeLists.txt</code> | `lib/phy/generic_functions/transform_precoding/CMakeLists.txt` | exact | yes | yes | 3 |
| <code>lib/phy/lower</code> | `lib/phy/lower` | exact | yes | yes | 3 |
| <code>lib/phy/lower/</code> | `lib/phy/lower` | exact | yes | yes | 15 |
| <code>lib/phy/lower/CMakeLists.txt</code> | `lib/phy/lower/CMakeLists.txt` | exact | yes | yes | 3 |
| <code>lib/phy/lower/lower_phy_baseband_processor.*</code> | `lib/phy/lower/lower_phy_baseband_processor.cpp`<br>`lib/phy/lower/lower_phy_baseband_processor.h` | resolved pattern | match | match | 15 |
| <code>lib/phy/lower/modulation/CMakeLists.txt</code> | `lib/phy/lower/modulation/CMakeLists.txt` | exact | yes | yes | 3 |
| <code>lib/phy/lower/processors/*</code> | `lib/phy/lower/processors/CMakeLists.txt`<br>`lib/phy/lower/processors/adaptors`<br>`lib/phy/lower/processors/baseband_cfo_processor.h`<br>`lib/phy/lower/processors/downlink`<br>`lib/phy/lower/processors/resource_request_pool.h`<br>`lib/phy/lower/processors/uplink` | resolved pattern | match | match | 15 |
| <code>lib/phy/lower/processors/CMakeLists.txt</code> | `lib/phy/lower/processors/CMakeLists.txt` | exact | yes | yes | 3 |
| <code>lib/phy/lower/processors/adaptors/CMakeLists.txt</code> | `lib/phy/lower/processors/adaptors/CMakeLists.txt` | exact | yes | yes | 3 |
| <code>lib/phy/lower/processors/baseband_cfo_processor.h</code> | `lib/phy/lower/processors/baseband_cfo_processor.h` | exact | yes | yes | 15 |
| <code>lib/phy/lower/processors/downlink/CMakeLists.txt</code> | `lib/phy/lower/processors/downlink/CMakeLists.txt` | exact | yes | yes | 3 |
| <code>lib/phy/lower/processors/downlink/pdxch/CMakeLists.txt</code> | `lib/phy/lower/processors/downlink/pdxch/CMakeLists.txt` | exact | yes | yes | 3 |
| <code>lib/phy/lower/processors/uplink/CMakeLists.txt</code> | `lib/phy/lower/processors/uplink/CMakeLists.txt` | exact | yes | yes | 3 |
| <code>lib/phy/lower/processors/uplink/prach/CMakeLists.txt</code> | `lib/phy/lower/processors/uplink/prach/CMakeLists.txt` | exact | yes | yes | 3 |
| <code>lib/phy/lower/processors/uplink/puxch/CMakeLists.txt</code> | `lib/phy/lower/processors/uplink/puxch/CMakeLists.txt` | exact | yes | yes | 3 |
| <code>lib/phy/metrics</code> | `lib/phy/metrics` | exact | yes | yes | 3 |
| <code>lib/phy/metrics/CMakeLists.txt</code> | `lib/phy/metrics/CMakeLists.txt` | exact | yes | yes | 3 |
| <code>lib/phy/support</code> | `lib/phy/support` | exact | yes | yes | 3, 5 |
| <code>lib/phy/support/CMakeLists.txt</code> | `lib/phy/support/CMakeLists.txt` | exact | yes | yes | 3 |
| <code>lib/phy/upper</code> | `lib/phy/upper` | exact | yes | yes | 3 |
| <code>lib/phy/upper/CMakeLists.txt</code> | `lib/phy/upper/CMakeLists.txt` | exact | yes | yes | 3 |
| <code>lib/phy/upper/channel_coding/CMakeLists.txt</code> | `lib/phy/upper/channel_coding/CMakeLists.txt` | exact | yes | yes | 3 |
| <code>lib/phy/upper/channel_coding/ldpc/CMakeLists.txt</code> | `lib/phy/upper/channel_coding/ldpc/CMakeLists.txt` | exact | yes | yes | 3 |
| <code>lib/phy/upper/channel_coding/polar/CMakeLists.txt</code> | `lib/phy/upper/channel_coding/polar/CMakeLists.txt` | exact | yes | yes | 3 |
| <code>lib/phy/upper/channel_coding/short/CMakeLists.txt</code> | `lib/phy/upper/channel_coding/short/CMakeLists.txt` | exact | yes | yes | 3 |
| <code>lib/phy/upper/channel_modulation/CMakeLists.txt</code> | `lib/phy/upper/channel_modulation/CMakeLists.txt` | exact | yes | yes | 3 |
| <code>lib/phy/upper/channel_processors/CMakeLists.txt</code> | `lib/phy/upper/channel_processors/CMakeLists.txt` | exact | yes | yes | 3 |
| <code>lib/phy/upper/channel_processors/pdcch/*</code> | `lib/phy/upper/channel_processors/pdcch` | resolved pattern | match | match | 14 |
| <code>lib/phy/upper/channel_processors/pdcch/CMakeLists.txt</code> | `lib/phy/upper/channel_processors/pdcch/CMakeLists.txt` | exact | yes | yes | 3 |
| <code>lib/phy/upper/channel_processors/pdsch/*</code> | `lib/phy/upper/channel_processors/pdsch` | resolved pattern | match | match | 14 |
| <code>lib/phy/upper/channel_processors/pdsch/CMakeLists.txt</code> | `lib/phy/upper/channel_processors/pdsch/CMakeLists.txt` | exact | yes | yes | 3 |
| <code>lib/phy/upper/channel_processors/pdsch/pdsch_encoder_impl.*</code> | `lib/phy/upper/channel_processors/pdsch/pdsch_encoder_impl.cpp`<br>`lib/phy/upper/channel_processors/pdsch/pdsch_encoder_impl.h` | resolved pattern | match | match | 14 |
| <code>lib/phy/upper/channel_processors/prach/CMakeLists.txt</code> | `lib/phy/upper/channel_processors/prach/CMakeLists.txt` | exact | yes | yes | 3 |
| <code>lib/phy/upper/channel_processors/pucch/CMakeLists.txt</code> | `lib/phy/upper/channel_processors/pucch/CMakeLists.txt` | exact | yes | yes | 3 |
| <code>lib/phy/upper/channel_processors/pucch/pucch_detector_format0.*</code> | `lib/phy/upper/channel_processors/pucch/pucch_detector_format0.cpp`<br>`lib/phy/upper/channel_processors/pucch/pucch_detector_format0.h` | resolved pattern | match | match | 14 |
| <code>lib/phy/upper/channel_processors/pusch/CMakeLists.txt</code> | `lib/phy/upper/channel_processors/pusch/CMakeLists.txt` | exact | yes | yes | 3 |
| <code>lib/phy/upper/channel_processors/pusch/ulsch_demultiplex_impl.*</code> | `lib/phy/upper/channel_processors/pusch/ulsch_demultiplex_impl.cpp`<br>`lib/phy/upper/channel_processors/pusch/ulsch_demultiplex_impl.h` | resolved pattern | match | match | 14 |
| <code>lib/phy/upper/channel_processors/ssb/CMakeLists.txt</code> | `lib/phy/upper/channel_processors/ssb/CMakeLists.txt` | exact | yes | yes | 3 |
| <code>lib/phy/upper/channel_processors/ssb/pbch_encoder_impl.cpp</code> | `lib/phy/upper/channel_processors/ssb/pbch_encoder_impl.cpp` | exact | yes | yes | 14 |
| <code>lib/phy/upper/channel_processors/uci/CMakeLists.txt</code> | `lib/phy/upper/channel_processors/uci/CMakeLists.txt` | exact | yes | yes | 3 |
| <code>lib/phy/upper/equalization/CMakeLists.txt</code> | `lib/phy/upper/equalization/CMakeLists.txt` | exact | yes | yes | 3 |
| <code>lib/phy/upper/metrics/CMakeLists.txt</code> | `lib/phy/upper/metrics/CMakeLists.txt` | exact | yes | yes | 3 |
| <code>lib/phy/upper/sequence_generators/CMakeLists.txt</code> | `lib/phy/upper/sequence_generators/CMakeLists.txt` | exact | yes | yes | 3 |
| <code>lib/phy/upper/signal_processors/CMakeLists.txt</code> | `lib/phy/upper/signal_processors/CMakeLists.txt` | exact | yes | yes | 3 |
| <code>lib/radio</code> | `lib/radio` | exact | yes | yes | 5, 23 |
| <code>lib/radio/</code> | `lib/radio` | exact | yes | yes | 15, 25 |
| <code>lib/radio/CMakeLists.txt</code> | `lib/radio/CMakeLists.txt` | exact | yes | yes | 3 |
| <code>lib/radio/difi/CMakeLists.txt</code> | `lib/radio/difi/CMakeLists.txt` | exact | yes | yes | 3 |
| <code>lib/radio/realtime_loopback/CMakeLists.txt</code> | `lib/radio/realtime_loopback/CMakeLists.txt` | exact | yes | yes | 3 |
| <code>lib/radio/sidekiq/CMakeLists.txt</code> | `lib/radio/sidekiq/CMakeLists.txt` | exact | yes | yes | 3 |
| <code>lib/radio/uhd/*</code> | `lib/radio/uhd` | resolved pattern | match | match | 16 |
| <code>lib/radio/uhd/CMakeLists.txt</code> | `lib/radio/uhd/CMakeLists.txt` | exact | yes | yes | 3 |
| <code>lib/radio/zmq</code> | `lib/radio/zmq` | exact | yes | yes | 17 |
| <code>lib/radio/zmq/*</code> | `lib/radio/zmq` | resolved pattern | match | match | 15 |
| <code>lib/radio/zmq/CMakeLists.txt</code> | `lib/radio/zmq/CMakeLists.txt` | exact | yes | yes | 3 |
| <code>lib/ran</code> | `lib/ran` | exact | yes | yes | 17 |
| <code>lib/rlc</code> | `lib/rlc` | exact | yes | yes | 5, 10, 23 |
| <code>lib/rlc/</code> | `lib/rlc` | exact | yes | yes | 24, 25 |
| <code>lib/rlc/CMakeLists.txt</code> | `lib/rlc/CMakeLists.txt` | exact | yes | yes | 3, 10 |
| <code>lib/rlc/rlc_am_entity.h</code> | `lib/rlc/rlc_am_entity.h` | exact | yes | yes | 3 |
| <code>lib/rlc/rlc_am_interconnect.h</code> | `lib/rlc/rlc_am_interconnect.h` | exact | yes | yes | 3 |
| <code>lib/rlc/rlc_am_pdu.h</code> | `lib/rlc/rlc_am_pdu.h` | exact | yes | yes | 3, 4 |
| <code>lib/rlc/rlc_base_entity.h</code> | `lib/rlc/rlc_base_entity.h` | exact | yes | yes | 3 |
| <code>lib/rlc/rlc_bearer_logger.h</code> | `lib/rlc/rlc_bearer_logger.h` | exact | yes | yes | 3 |
| <code>lib/rlc/rlc_bearer_metrics_collector.h</code> | `lib/rlc/rlc_bearer_metrics_collector.h` | exact | yes | yes | 3 |
| <code>lib/rlc/rlc_retx_queue.h</code> | `lib/rlc/rlc_retx_queue.h` | exact | yes | yes | 3 |
| <code>lib/rlc/rlc_rx_am_entity.cpp</code> | `lib/rlc/rlc_rx_am_entity.cpp` | exact | yes | yes | 3 |
| <code>lib/rlc/rlc_rx_am_entity.h</code> | `lib/rlc/rlc_rx_am_entity.h` | exact | yes | yes | 3 |
| <code>lib/rlc/rlc_rx_entity.h</code> | `lib/rlc/rlc_rx_entity.h` | exact | yes | yes | 3 |
| <code>lib/rlc/rlc_rx_metrics_container.h</code> | `lib/rlc/rlc_rx_metrics_container.h` | exact | yes | yes | 3 |
| <code>lib/rlc/rlc_rx_tm_entity.h</code> | `lib/rlc/rlc_rx_tm_entity.h` | exact | yes | yes | 3 |
| <code>lib/rlc/rlc_rx_um_entity.h</code> | `lib/rlc/rlc_rx_um_entity.h` | exact | yes | yes | 3 |
| <code>lib/rlc/rlc_sdu_queue_lockfree.h</code> | `lib/rlc/rlc_sdu_queue_lockfree.h` | exact | yes | yes | 3 |
| <code>lib/rlc/rlc_tm_entity.h</code> | `lib/rlc/rlc_tm_entity.h` | exact | yes | yes | 3 |
| <code>lib/rlc/rlc_tx_am_entity.cpp</code> | `lib/rlc/rlc_tx_am_entity.cpp` | exact | yes | yes | 3 |
| <code>lib/rlc/rlc_tx_am_entity.h</code> | `lib/rlc/rlc_tx_am_entity.h` | exact | yes | yes | 3 |
| <code>lib/rlc/rlc_tx_entity.h</code> | `lib/rlc/rlc_tx_entity.h` | exact | yes | yes | 3 |
| <code>lib/rlc/rlc_tx_metrics_container.h</code> | `lib/rlc/rlc_tx_metrics_container.h` | exact | yes | yes | 3 |
| <code>lib/rlc/rlc_tx_tm_entity.h</code> | `lib/rlc/rlc_tx_tm_entity.h` | exact | yes | yes | 3 |
| <code>lib/rlc/rlc_tx_um_entity.cpp</code> | `lib/rlc/rlc_tx_um_entity.cpp` | exact | yes | yes | 3 |
| <code>lib/rlc/rlc_tx_um_entity.h</code> | `lib/rlc/rlc_tx_um_entity.h` | exact | yes | yes | 3 |
| <code>lib/rlc/rlc_um_entity.h</code> | `lib/rlc/rlc_um_entity.h` | exact | yes | yes | 3 |
| <code>lib/rlc/rlc_um_pdu.h</code> | `lib/rlc/rlc_um_pdu.h` | exact | yes | yes | 3 |
| <code>lib/rohc</code> | `lib/rohc` | exact | yes | yes | 17 |
| <code>lib/rrc/ue</code> | `lib/rrc/ue` | exact | yes | yes | 17 |
| <code>lib/rrc/ue/</code> | `lib/rrc/ue` | exact | yes | yes | 11, 17 |
| <code>lib/rrc/ue/procedures/rrc_reconfiguration_procedure.*</code> | `lib/rrc/ue/procedures/rrc_reconfiguration_procedure.cpp`<br>`lib/rrc/ue/procedures/rrc_reconfiguration_procedure.h` | resolved pattern | match | match | 11, 13 |
| <code>lib/rrc/ue/procedures/rrc_reestablishment_procedure.*</code> | `lib/rrc/ue/procedures/rrc_reestablishment_procedure.cpp`<br>`lib/rrc/ue/procedures/rrc_reestablishment_procedure.h` | resolved pattern | match | match | 11 |
| <code>lib/rrc/ue/procedures/rrc_setup_procedure.*</code> | `lib/rrc/ue/procedures/rrc_setup_procedure.cpp`<br>`lib/rrc/ue/procedures/rrc_setup_procedure.h` | resolved pattern | match | match | 11 |
| <code>lib/rrc/ue/procedures/rrc_ue_capability_transfer_procedure.*</code> | `lib/rrc/ue/procedures/rrc_ue_capability_transfer_procedure.cpp`<br>`lib/rrc/ue/procedures/rrc_ue_capability_transfer_procedure.h` | resolved pattern | match | match | 11 |
| <code>lib/rrc/ue/procedures/rrc_ue_information_procedure.*</code> | `lib/rrc/ue/procedures/rrc_ue_information_procedure.cpp`<br>`lib/rrc/ue/procedures/rrc_ue_information_procedure.h` | resolved pattern | match | match | 12 |
| <code>lib/rrc/ue/rrc_measurement_types_asn1_converters.*</code> | `lib/rrc/ue/rrc_measurement_types_asn1_converters.cpp`<br>`lib/rrc/ue/rrc_measurement_types_asn1_converters.h` | resolved pattern | match | match | 13 |
| <code>lib/rrc/ue/rrc_ue_security_helpers.*</code> | `lib/rrc/ue/rrc_ue_security_helpers.cpp`<br>`lib/rrc/ue/rrc_ue_security_helpers.h` | resolved pattern | match | match | 11 |
| <code>lib/ru/dummy/</code> | `lib/ru/dummy` | exact | yes | yes | 14 |
| <code>lib/ru/dummy/*</code> | `lib/ru/dummy/CMakeLists.txt`<br>`lib/ru/dummy/ru_dummy_executor_mapper.cpp`<br>`lib/ru/dummy/ru_dummy_factory.cpp`<br>`lib/ru/dummy/ru_dummy_impl.cpp`<br>`lib/ru/dummy/ru_dummy_impl.h`<br>`lib/ru/dummy/ru_dummy_metrics_collector.cpp`<br>`lib/ru/dummy/ru_dummy_metrics_collector.h`<br>`lib/ru/dummy/ru_dummy_sector.h` | resolved pattern | match | match | 14 |
| <code>lib/scheduler</code> | `lib/scheduler` | exact | yes | yes | 11 |
| <code>lib/scheduler/support</code> | `lib/scheduler/support` | exact | yes | yes | 17 |
| <code>lib/scheduler/support/dci_builder.*</code> | `lib/scheduler/support/dci_builder.cpp`<br>`lib/scheduler/support/dci_builder.h` | resolved pattern | match | match | 14 |
| <code>lib/scheduler/support/pdcch/</code> | `lib/scheduler/support/pdcch` | exact | yes | yes | 14 |
| <code>lib/scheduler/support/pusch_power_controller.*</code> | `lib/scheduler/support/pusch_power_controller.cpp`<br>`lib/scheduler/support/pusch_power_controller.h` | resolved pattern | match | match | 16 |
| <code>lib/scheduler/ue_context/ue.h</code> | `lib/scheduler/ue_context/ue.h` | exact | yes | yes | 17 |
| <code>lib/sdap</code> | `lib/sdap` | exact | yes | yes | 5, 11, 23 |
| <code>lib/sdap/</code> | `lib/sdap` | exact | yes | yes | 25 |
| <code>lib/sdap/CMakeLists.txt</code> | `lib/sdap/CMakeLists.txt` | exact | yes | yes | 3 |
| <code>lib/sdap/sdap_entity_impl.h</code> | `lib/sdap/sdap_entity_impl.h` | exact | yes | yes | 3 |
| <code>lib/sdap/sdap_entity_rx_impl.h</code> | `lib/sdap/sdap_entity_rx_impl.h` | exact | yes | yes | 3 |
| <code>lib/sdap/sdap_entity_tx_impl.h</code> | `lib/sdap/sdap_entity_tx_impl.h` | exact | yes | yes | 3, 5, 23 |
| <code>lib/sdap/sdap_factory.cpp</code> | `lib/sdap/sdap_factory.cpp` | exact | yes | yes | 3 |
| <code>lib/sdap/sdap_session_logger.h</code> | `lib/sdap/sdap_session_logger.h` | exact | yes | yes | 3 |
| <code>lib/security</code> | `lib/security` | exact | yes | yes | 5, 10, 12, 16, 23 |
| <code>lib/security/</code> | `lib/security` | exact | yes | yes | 24, 25 |
| <code>lib/security/CMakeLists.txt</code> | `lib/security/CMakeLists.txt` | exact | yes | yes | 3, 10 |
| <code>lib/security/ciphering_engine_nea1.h</code> | `lib/security/ciphering_engine_nea1.h` | exact | yes | yes | 3 |
| <code>lib/security/ciphering_engine_nea2.h</code> | `lib/security/ciphering_engine_nea2.h` | exact | yes | yes | 3 |
| <code>lib/security/ciphering_engine_nea2_ipsec_mb.h</code> | `lib/security/ciphering_engine_nea2_ipsec_mb.h` | exact | yes | yes | 3 |
| <code>lib/security/ciphering_engine_nea2_psa.h</code> | `lib/security/ciphering_engine_nea2_psa.h` | exact | yes | yes | 3 |
| <code>lib/security/ciphering_engine_nea3.h</code> | `lib/security/ciphering_engine_nea3.h` | exact | yes | yes | 3 |
| <code>lib/security/integrity_engine_generic.h</code> | `lib/security/integrity_engine_generic.h` | exact | yes | yes | 3 |
| <code>lib/security/integrity_engine_nia2_cmac.h</code> | `lib/security/integrity_engine_nia2_cmac.h` | exact | yes | yes | 3 |
| <code>lib/security/integrity_engine_nia2_ipsec_mb.h</code> | `lib/security/integrity_engine_nia2_ipsec_mb.h` | exact | yes | yes | 3 |
| <code>lib/security/integrity_engine_nia2_non_cmac.h</code> | `lib/security/integrity_engine_nia2_non_cmac.h` | exact | yes | yes | 3 |
| <code>lib/security/integrity_engine_nia2_psa.h</code> | `lib/security/integrity_engine_nia2_psa.h` | exact | yes | yes | 3 |
| <code>lib/security/s3g.h</code> | `lib/security/s3g.h` | exact | yes | yes | 3 |
| <code>lib/security/security_engine_impl.h</code> | `lib/security/security_engine_impl.h` | exact | yes | yes | 3 |
| <code>lib/support</code> | `lib/support` | exact | yes | yes | 5, 23 |
| <code>lib/support/</code> | `lib/support` | exact | yes | yes | 25 |
| <code>lib/support/CMakeLists.txt</code> | `lib/support/CMakeLists.txt` | exact | yes | yes | 3 |
| <code>lib/support/math/CMakeLists.txt</code> | `lib/support/math/CMakeLists.txt` | exact | yes | yes | 3 |
| <code>lib/support/versioning/CMakeLists.txt</code> | `lib/support/versioning/CMakeLists.txt` | exact | yes | yes | 3 |
| <code>lib/ue/</code> | `lib/ue` | already created | — | — | 17 |
| <code>lib/ue/&lt;area&gt;/</code> | <code>lib/ue/&lt;area&gt;</code> | planned (ADR 0002) | — | — | 17 |
| <code>lib/ue/CMakeLists.txt</code> | `lib/ue/CMakeLists.txt` | already created | — | — | 10, 17 |
| <code>lib/ue/at/</code> | Placement to be decided in [#147](https://github.com/FregataOrg/ocudu-ue/issues/147) | outside ADR 0002 | — | — | 16 |
| <code>lib/ue/gw/</code> | <code>lib/ue/gw</code> | planned (ADR 0002) | — | — | 12 |
| <code>lib/ue/mac/</code> | <code>lib/ue/mac</code> | planned (ADR 0002) | — | — | 11 |
| <code>lib/ue/nas/</code> | <code>lib/ue/nas</code> | planned (ADR 0002) | — | — | 12 |
| <code>lib/ue/pdcp/ue_pdcp_config.cpp</code> | `lib/ue/pdcp/ue_pdcp_config.cpp` | already created | — | — | 10 |
| <code>lib/ue/phy/dci/</code> | <code>lib/ue/phy/dci</code> | planned (ADR 0002) | — | — | 14 |
| <code>lib/ue/phy/lower/</code> | <code>lib/ue/phy/lower</code> | planned (ADR 0002) | — | — | 15 |
| <code>lib/ue/phy/upper/</code> | <code>lib/ue/phy/upper</code> | planned (ADR 0002) | — | — | 14 |
| <code>lib/ue/phy/upper/ue_upper_phy.*</code> | <code>lib/ue/phy/upper/ue_upper_phy.*</code> | planned (ADR 0002) | — | — | 14 |
| <code>lib/ue/rlc/ue_rlc_factory.cpp</code> | `lib/ue/rlc/ue_rlc_factory.cpp` | already created | — | — | 10 |
| <code>lib/ue/rrc/</code> | <code>lib/ue/rrc</code> | planned (ADR 0002) | — | — | 11 |
| <code>lib/ue/rrc/converters/</code> | <code>lib/ue/rrc/converters</code> | planned (ADR 0002) | — | — | 11 |
| <code>lib/ue/sdap/</code> | <code>lib/ue/sdap</code> | planned (ADR 0002) | — | — | 11 |
| <code>lib/ue/security/</code> | <code>lib/ue/security</code> | planned (ADR 0002) | — | — | 12 |
| <code>lib/ue/stack/</code> | <code>lib/ue/stack</code> | planned (ADR 0002) | — | — | 11, 12 |
| <code>lib/ue/support/ue_version.cpp</code> | `lib/ue/support/ue_version.cpp` | already created | — | — | 17 |
| <code>lib/ue/usim/</code> | <code>lib/ue/usim</code> | planned (ADR 0002) | — | — | 12 |
| <code>lib/ue/virtual_l1/</code> | <code>lib/ue/virtual_l1</code> | planned (ADR 0002) | — | — | 11 |
| <code>lib/ue/virtual_ru/</code> | Placement to be decided in [#104](https://github.com/FregataOrg/ocudu-ue/issues/104) | outside ADR 0002 | — | — | 14 |
| <code>logical_channel/*</code> | `include/ocudu/ran/logical_channel/bsr_format.h`<br>`include/ocudu/ran/logical_channel/lcid.h`<br>`include/ocudu/ran/logical_channel/lcid_dl_sch.h`<br>`include/ocudu/ran/logical_channel/phr_report.h` | resolved pattern | via mapping | via mapping | 17 |
| <code>low_papr_sequence_collection.h</code> | `include/ocudu/phy/upper/sequence_generators/low_papr_sequence_collection.h` | resolved shorthand | via mapping | via mapping | 14 |
| <code>lower_phy_test.cpp</code> | `tests/unittests/phy/lower/lower_phy_test.cpp` | resolved shorthand | via mapping | via mapping | 4 |
| <code>lpp/lpp.cpp</code> | `lib/asn1/lpp/lpp.cpp` | resolved shorthand | via mapping | via mapping | 3 |
| <code>m_p0.py</code> | `docs/ue/planning/issue_generator/defs/m_p0.py` | resolved shorthand | — | — | 6 |
| <code>m_p3.py</code> | `docs/ue/planning/issue_generator/defs/m_p3.py` | resolved shorthand | — | — | 6 |
| <code>m_prep.py</code> | `docs/ue/planning/issue_generator/defs/m_prep.py` | resolved shorthand | — | — | 6 |
| <code>mac_fapi_p7_sector_fastpath_adaptor_factory_impl.h</code> | `lib/fapi_adaptor/mac/p7/mac_fapi_p7_sector_fastpath_adaptor_factory_impl.h` | resolved shorthand | via mapping | via mapping | 3 |
| <code>mac_fapi_p7_sector_fastpath_adaptor_impl.h</code> | `lib/fapi_adaptor/mac/p7/mac_fapi_p7_sector_fastpath_adaptor_impl.h` | resolved shorthand | via mapping | via mapping | 3 |
| <code>mac_fapi_p7_sector_fastpath_adaptor_impl_config.h</code> | `lib/fapi_adaptor/mac/p7/mac_fapi_p7_sector_fastpath_adaptor_impl_config.h` | resolved shorthand | via mapping | via mapping | 3 |
| <code>mac_pcap.h</code> | `include/ocudu/pcap/mac_pcap.h` | resolved shorthand | via mapping | via mapping | 11 |
| <code>mac_rar_pdu_assembler_test.cpp</code> | `tests/unittests/mac/mac_rar_pdu_assembler_test.cpp` | resolved shorthand | via mapping | via mapping | 11 |
| <code>mac_test_helpers.h</code> | `tests/unittests/mac/mac_test_helpers.h` | resolved shorthand | via mapping | via mapping | 4 |
| <code>mac_ul_processor_fuzzer.cpp</code> | — | missing | — | via mapping<br><code>tests/fuzz/mac/mac_ul_processor_fuzzer.cpp</code> | 28 |
| <code>manual_action_required.csv</code> | `docs/ue/planning/spec_master_index/manual_action_required.csv` | resolved shorthand | — | — | 1 |
| <code>messages/dl_ssb_pdu.h</code> | `include/ocudu/fapi/p7/messages/dl_ssb_pdu.h` | resolved shorthand | via mapping | via mapping | 21 |
| <code>messages/rach_indication.h</code> | `include/ocudu/fapi/p7/messages/rach_indication.h` | resolved shorthand | via mapping | via mapping | 21 |
| <code>milenage.h</code> | <code>include/ocudu/ue/security/milenage.h</code> | planned (ADR 0002) | — | — | 12 |
| <code>milenage_test_sets.h</code> | <code>tests/unittests/ue/security/milenage_test_sets.h</code> | planned (ADR 0002) | — | — | 12 |
| <code>mock_cu_up.*</code> | `tests/unittests/cu_cp/test_doubles/mock_cu_up.cpp`<br>`tests/unittests/cu_cp/test_doubles/mock_cu_up.h` | resolved pattern | match | match | 17 |
| <code>mock_du.*</code> | `tests/unittests/cu_cp/test_doubles/mock_du.cpp`<br>`tests/unittests/cu_cp/test_doubles/mock_du.h` | resolved pattern | match | match | 17 |
| <code>mock_xnc_cu_cp.*</code> | `tests/unittests/cu_cp/test_doubles/mock_xnc_cu_cp.cpp`<br>`tests/unittests/cu_cp/test_doubles/mock_xnc_cu_cp.h` | resolved pattern | match | match | 13, 17 |
| <code>module_audit/*.csv</code> | `docs/ue/planning/module_audit/fapi_hook_mapping.csv`<br>`docs/ue/planning/module_audit/mvp_work_breakdown.csv`<br>`docs/ue/planning/module_audit/ocudu_lib_reuse.csv`<br>`docs/ue/planning/module_audit/oss_reference_map.csv` | resolved pattern | — | — | 1, 2 |
| <code>mvp_work_breakdown.csv</code> | `docs/ue/planning/module_audit/mvp_work_breakdown.csv` | resolved shorthand | — | — | 1 |
| <code>ngap/</code> | `tests/test_doubles/ngap` | resolved shorthand | via mapping | via mapping | 31 |
| <code>ngap/common.cpp</code> | `lib/asn1/ngap/common.cpp` | resolved shorthand | via mapping | via mapping | 3 |
| <code>ngap/ngap.cpp</code> | `lib/asn1/ngap/ngap.cpp` | resolved shorthand | via mapping | via mapping | 3 |
| <code>ngap/ngap_ies.cpp</code> | `lib/asn1/ngap/ngap_ies.cpp` | resolved shorthand | via mapping | via mapping | 3 |
| <code>ngap/ngap_lists.cpp</code> | `lib/asn1/ngap/ngap_lists.cpp` | resolved shorthand | via mapping | via mapping | 3 |
| <code>ngap/ngap_pdu_contents.cpp</code> | `lib/asn1/ngap/ngap_pdu_contents.cpp` | resolved shorthand | via mapping | via mapping | 3 |
| <code>ngap_handover_preparation_procedure_test.cpp</code> | `tests/unittests/ngap/ngap_handover_preparation_procedure_test.cpp` | resolved shorthand | via mapping | via mapping | 13 |
| <code>nia*_test_set.h</code> | `tests/unittests/security/nia1_test_set.h`<br>`tests/unittests/security/nia2_test_set.h`<br>`tests/unittests/security/nia3_test_set.h`<br>`tests/unittests/security/nia_test_set.h` | resolved pattern | match | match | 10 |
| <code>nr_sidelink_preconf.cpp</code> | `lib/asn1/rrc_nr/nr_sidelink_preconf.cpp` | resolved shorthand | via mapping | via mapping | 3 |
| <code>nr_ue_variables.cpp</code> | `lib/asn1/rrc_nr/nr_ue_variables.cpp` | resolved shorthand | via mapping | via mapping | 3 |
| <code>nrppa/</code> | `tests/test_doubles/nrppa` | resolved shorthand | via mapping | via mapping | 31 |
| <code>nrppa/common.cpp</code> | `lib/asn1/nrppa/common.cpp` | resolved shorthand | via mapping | via mapping | 3 |
| <code>nrppa/nrppa.cpp</code> | `lib/asn1/nrppa/nrppa.cpp` | resolved shorthand | via mapping | via mapping | 3 |
| <code>nrppa/nrppa_ies.cpp</code> | `lib/asn1/nrppa/nrppa_ies.cpp` | resolved shorthand | via mapping | via mapping | 3 |
| <code>nrppa/nrppa_lists.cpp</code> | `lib/asn1/nrppa/nrppa_lists.cpp` | resolved shorthand | via mapping | via mapping | 3 |
| <code>nrppa/nrppa_pdu_contents.cpp</code> | `lib/asn1/nrppa/nrppa_pdu_contents.cpp` | resolved shorthand | via mapping | via mapping | 3 |
| <code>ocudu/adt</code> | `include/ocudu/adt` | resolved shorthand | via mapping | via mapping | 3 |
| <code>ocudu/adt/blocking_queue.h</code> | `include/ocudu/adt/blocking_queue.h` | resolved shorthand | via mapping | via mapping | 4 |
| <code>ocudu/adt/byte_buffer.h</code> | `include/ocudu/adt/byte_buffer.h` | resolved shorthand | via mapping | via mapping | 3, 4, 33, 34 |
| <code>ocudu/adt/byte_buffer_chain.h</code> | `include/ocudu/adt/byte_buffer_chain.h` | resolved shorthand | via mapping | via mapping | 3 |
| <code>ocudu/adt/byte_buffer_recycler.h</code> | `include/ocudu/adt/byte_buffer_recycler.h` | resolved shorthand | via mapping | via mapping | 3 |
| <code>ocudu/adt/byte_buffer_view.h</code> | `include/ocudu/adt/byte_buffer_view.h` | resolved shorthand | via mapping | via mapping | 3 |
| <code>ocudu/adt/detail/byte_buffer_memory_resource.h</code> | `include/ocudu/adt/detail/byte_buffer_memory_resource.h` | resolved shorthand | via mapping | via mapping | 3 |
| <code>ocudu/adt/detail/concurrent_queue_params.h</code> | `include/ocudu/adt/detail/concurrent_queue_params.h` | resolved shorthand | via mapping | via mapping | 4 |
| <code>ocudu/adt/detail/intrusive_ptr.h</code> | `include/ocudu/adt/detail/intrusive_ptr.h` | resolved shorthand | via mapping | via mapping | 3, 4 |
| <code>ocudu/adt/detail/type_traits.h</code> | `include/ocudu/adt/detail/type_traits.h` | resolved shorthand | via mapping | via mapping | 3 |
| <code>ocudu/adt/expected.h</code> | `include/ocudu/adt/expected.h` | resolved shorthand | via mapping | via mapping | 3 |
| <code>ocudu/adt/format.h</code> | `include/ocudu/adt/format.h` | resolved shorthand | via mapping | via mapping | 4 |
| <code>ocudu/adt/interval.h</code> | `include/ocudu/adt/interval.h` | resolved shorthand | via mapping | via mapping | 3 |
| <code>ocudu/adt/lockfree_triple_buffer.h</code> | `include/ocudu/adt/lockfree_triple_buffer.h` | resolved shorthand | via mapping | via mapping | 3 |
| <code>ocudu/adt/mutexed_mpmc_queue.h</code> | `include/ocudu/adt/mutexed_mpmc_queue.h` | resolved shorthand | via mapping | via mapping | 4 |
| <code>ocudu/adt/ring_buffer.h</code> | `include/ocudu/adt/ring_buffer.h` | resolved shorthand | via mapping | via mapping | 3 |
| <code>ocudu/adt/slotted_array.h</code> | `include/ocudu/adt/slotted_array.h` | resolved shorthand | via mapping | via mapping | 4 |
| <code>ocudu/adt/span.h</code> | `include/ocudu/adt/span.h` | resolved shorthand | via mapping | via mapping | 3, 33 |
| <code>ocudu/adt/to_array.h</code> | `include/ocudu/adt/to_array.h` | resolved shorthand | via mapping | via mapping | 4 |
| <code>ocudu/adt/unique_function.h</code> | `include/ocudu/adt/unique_function.h` | resolved shorthand | via mapping | via mapping | 4 |
| <code>ocudu/asn1</code> | `include/ocudu/asn1` | resolved shorthand | via mapping | via mapping | 3 |
| <code>ocudu/asn1/asn1_dispatch.h</code> | `include/ocudu/asn1/asn1_dispatch.h` | resolved shorthand | via mapping | via mapping | 4 |
| <code>ocudu/asn1/f1ap/common.h</code> | `include/ocudu/asn1/f1ap/common.h` | resolved shorthand | via mapping | via mapping | 4 |
| <code>ocudu/asn1/f1ap/f1ap_pdu_contents.h</code> | `include/ocudu/asn1/f1ap/f1ap_pdu_contents.h` | resolved shorthand | via mapping | via mapping | 4 |
| <code>ocudu/asn1/f1ap/f1ap_pdu_contents_ue.h</code> | `include/ocudu/asn1/f1ap/f1ap_pdu_contents_ue.h` | resolved shorthand | via mapping | via mapping | 4 |
| <code>ocudu/asn1/ngap/common.h</code> | `include/ocudu/asn1/ngap/common.h` | resolved shorthand | via mapping | via mapping | 4 |
| <code>ocudu/asn1/ngap/ngap.h</code> | `include/ocudu/asn1/ngap/ngap.h` | resolved shorthand | via mapping | via mapping | 4 |
| <code>ocudu/asn1/ngap/ngap_ies.h</code> | `include/ocudu/asn1/ngap/ngap_ies.h` | resolved shorthand | via mapping | via mapping | 4 |
| <code>ocudu/asn1/ngap/ngap_pdu_contents.h</code> | `include/ocudu/asn1/ngap/ngap_pdu_contents.h` | resolved shorthand | via mapping | via mapping | 4 |
| <code>ocudu/asn1/rrc_nr/dl_dcch_msg.h</code> | `include/ocudu/asn1/rrc_nr/dl_dcch_msg.h` | resolved shorthand | via mapping | via mapping | 4 |
| <code>ocudu/cu_cp/cu_cp.h</code> | `include/ocudu/cu_cp/cu_cp.h` | resolved shorthand | via mapping | via mapping | 4 |
| <code>ocudu/cu_cp/cu_cp_configuration_helpers.h</code> | `include/ocudu/cu_cp/cu_cp_configuration_helpers.h` | resolved shorthand | via mapping | via mapping | 4 |
| <code>ocudu/cu_cp/cu_cp_factory.h</code> | `include/ocudu/cu_cp/cu_cp_factory.h` | resolved shorthand | via mapping | via mapping | 4 |
| <code>ocudu/cuda</code> | `include/ocudu/cuda` | resolved shorthand | via mapping | via mapping | 3 |
| <code>ocudu/du/du_cell_config_helpers.h</code> | `include/ocudu/du/du_cell_config_helpers.h` | resolved shorthand | via mapping | via mapping | 4 |
| <code>ocudu/du/du_high/du_high.h</code> | `include/ocudu/du/du_high/du_high.h` | resolved shorthand | via mapping | via mapping | 4 |
| <code>ocudu/du/du_high/du_high_configuration.h</code> | `include/ocudu/du/du_high/du_high_configuration.h` | resolved shorthand | via mapping | via mapping | 4 |
| <code>ocudu/du/du_high/du_metrics_notifier.h</code> | `include/ocudu/du/du_high/du_metrics_notifier.h` | resolved shorthand | via mapping | via mapping | 4 |
| <code>ocudu/e1ap/common/e1ap_message.h</code> | `include/ocudu/e1ap/common/e1ap_message.h` | resolved shorthand | via mapping | via mapping | 4 |
| <code>ocudu/e1ap/cu_cp/cu_cp_e1_handler.h</code> | `include/ocudu/e1ap/cu_cp/cu_cp_e1_handler.h` | resolved shorthand | via mapping | via mapping | 4 |
| <code>ocudu/f1ap/cu_cp/cu_cp_f1c_handler.h</code> | `include/ocudu/f1ap/cu_cp/cu_cp_f1c_handler.h` | resolved shorthand | via mapping | via mapping | 4 |
| <code>ocudu/f1ap/f1ap_message.h</code> | `include/ocudu/f1ap/f1ap_message.h` | resolved shorthand | via mapping | via mapping | 4 |
| <code>ocudu/f1ap/f1ap_ue_id_types.h</code> | `include/ocudu/f1ap/f1ap_ue_id_types.h` | resolved shorthand | via mapping | via mapping | 4 |
| <code>ocudu/f1ap/gateways/f1c_connection_client.h</code> | `include/ocudu/f1ap/gateways/f1c_connection_client.h` | resolved shorthand | via mapping | via mapping | 4 |
| <code>ocudu/fapi</code> | `include/ocudu/fapi` | resolved shorthand | via mapping | via mapping | 3 |
| <code>ocudu/fapi_adaptor</code> | `include/ocudu/fapi_adaptor` | resolved shorthand | via mapping | via mapping | 3 |
| <code>ocudu/fapi_adaptor/mac/p7/mac_fapi_p7_sector_adaptor.h</code> | `include/ocudu/fapi_adaptor/mac/p7/mac_fapi_p7_sector_adaptor.h` | resolved shorthand | via mapping | via mapping | 3 |
| <code>ocudu/fapi_adaptor/mac/p7/mac_fapi_p7_sector_fastpath_adaptor.h</code> | `include/ocudu/fapi_adaptor/mac/p7/mac_fapi_p7_sector_fastpath_adaptor.h` | resolved shorthand | via mapping | via mapping | 3 |
| <code>ocudu/fapi_adaptor/mac/p7/mac_fapi_p7_sector_fastpath_adaptor_config.h</code> | `include/ocudu/fapi_adaptor/mac/p7/mac_fapi_p7_sector_fastpath_adaptor_config.h` | resolved shorthand | via mapping | via mapping | 3 |
| <code>ocudu/fapi_adaptor/phy/p7/phy_fapi_p7_sector_adaptor.h</code> | `include/ocudu/fapi_adaptor/phy/p7/phy_fapi_p7_sector_adaptor.h` | resolved shorthand | via mapping | via mapping | 3 |
| <code>ocudu/fapi_adaptor/phy/p7/phy_fapi_p7_sector_fastpath_adaptor_config.h</code> | `include/ocudu/fapi_adaptor/phy/p7/phy_fapi_p7_sector_fastpath_adaptor_config.h` | resolved shorthand | via mapping | via mapping | 3 |
| <code>ocudu/gateways</code> | `include/ocudu/gateways` | resolved shorthand | via mapping | via mapping | 3 |
| <code>ocudu/gateways/baseband/baseband_gateway_receiver.h</code> | `include/ocudu/gateways/baseband/baseband_gateway_receiver.h` | resolved shorthand | via mapping | via mapping | 4 |
| <code>ocudu/gateways/baseband/baseband_gateway_transmitter.h</code> | `include/ocudu/gateways/baseband/baseband_gateway_transmitter.h` | resolved shorthand | via mapping | via mapping | 4 |
| <code>ocudu/gateways/baseband/buffer/baseband_gateway_buffer_dynamic.h</code> | `include/ocudu/gateways/baseband/buffer/baseband_gateway_buffer_dynamic.h` | resolved shorthand | via mapping | via mapping | 4 |
| <code>ocudu/hal</code> | `include/ocudu/hal` | resolved shorthand | via mapping | via mapping | 3 |
| <code>ocudu/instrumentation</code> | `include/ocudu/instrumentation` | resolved shorthand | via mapping | via mapping | 3 |
| <code>ocudu/mac</code> | `include/ocudu/mac` | resolved shorthand | via mapping | via mapping | 3 |
| <code>ocudu/mac/cell_configuration.h</code> | `include/ocudu/mac/cell_configuration.h` | resolved shorthand | via mapping | via mapping | 4 |
| <code>ocudu/mac/config/mac_cell_group_config_factory.h</code> | `include/ocudu/mac/config/mac_cell_group_config_factory.h` | resolved shorthand | via mapping | via mapping | 4 |
| <code>ocudu/mac/mac_cell_control_information_handler.h</code> | `include/ocudu/mac/mac_cell_control_information_handler.h` | resolved shorthand | via mapping | via mapping | 4 |
| <code>ocudu/mac/mac_cell_result.h</code> | `include/ocudu/mac/mac_cell_result.h` | resolved shorthand | via mapping | via mapping | 4 |
| <code>ocudu/mac/mac_clock_controller.h</code> | `include/ocudu/mac/mac_clock_controller.h` | resolved shorthand | via mapping | via mapping | 4 |
| <code>ocudu/mac/mac_executor_mapper.h</code> | `include/ocudu/mac/mac_executor_mapper.h` | resolved shorthand | via mapping | via mapping | 4 |
| <code>ocudu/mac/mac_pdu_handler.h</code> | `include/ocudu/mac/mac_pdu_handler.h` | resolved shorthand | via mapping | via mapping | 4 |
| <code>ocudu/mac/mac_sdu_handler.h</code> | `include/ocudu/mac/mac_sdu_handler.h` | resolved shorthand | via mapping | via mapping | 4 |
| <code>ocudu/mac/mac_subframe_time_mapper.h</code> | `include/ocudu/mac/mac_subframe_time_mapper.h` | resolved shorthand | via mapping | via mapping | 4 |
| <code>ocudu/mac/mac_ue_configurator.h</code> | `include/ocudu/mac/mac_ue_configurator.h` | resolved shorthand | via mapping | via mapping | 4 |
| <code>ocudu/ngap/gateways/n2_connection_client.h</code> | `include/ocudu/ngap/gateways/n2_connection_client.h` | resolved shorthand | via mapping | via mapping | 4 |
| <code>ocudu/ngap/ngap_message.h</code> | `include/ocudu/ngap/ngap_message.h` | resolved shorthand | via mapping | via mapping | 4 |
| <code>ocudu/ocudulog</code> | `include/ocudu/ocudulog` | resolved shorthand | via mapping | via mapping | 3 |
| <code>ocudu/ocudulog/logger.h</code> | `include/ocudu/ocudulog/logger.h` | resolved shorthand | via mapping | via mapping | 4 |
| <code>ocudu/ocudulog/ocudulog.h</code> | `include/ocudu/ocudulog/ocudulog.h` | resolved shorthand | via mapping | via mapping | 3, 4 |
| <code>ocudu/ocuduvec</code> | `include/ocudu/ocuduvec` | resolved shorthand | via mapping | via mapping | 3 |
| <code>ocudu/ocuduvec/compare.h</code> | `include/ocudu/ocuduvec/compare.h` | resolved shorthand | via mapping | via mapping | 4 |
| <code>ocudu/ocuduvec/zero.h</code> | `include/ocudu/ocuduvec/zero.h` | resolved shorthand | via mapping | via mapping | 4 |
| <code>ocudu/ofh/ecpri/ecpri_factories.h</code> | `include/ocudu/ofh/ecpri/ecpri_factories.h` | resolved shorthand | via mapping | via mapping | 4 |
| <code>ocudu/ofh/ethernet/ethernet_controller.h</code> | `include/ocudu/ofh/ethernet/ethernet_controller.h` | resolved shorthand | via mapping | via mapping | 4 |
| <code>ocudu/ofh/ethernet/ethernet_factories.h</code> | `include/ocudu/ofh/ethernet/ethernet_factories.h` | resolved shorthand | via mapping | via mapping | 4 |
| <code>ocudu/ofh/ethernet/ethernet_frame_notifier.h</code> | `include/ocudu/ofh/ethernet/ethernet_frame_notifier.h` | resolved shorthand | via mapping | via mapping | 4 |
| <code>ocudu/ofh/ethernet/ethernet_frame_pool.h</code> | `include/ocudu/ofh/ethernet/ethernet_frame_pool.h` | resolved shorthand | via mapping | via mapping | 4 |
| <code>ocudu/ofh/ethernet/ethernet_properties.h</code> | `include/ocudu/ofh/ethernet/ethernet_properties.h` | resolved shorthand | via mapping | via mapping | 4 |
| <code>ocudu/ofh/ethernet/ethernet_receiver.h</code> | `include/ocudu/ofh/ethernet/ethernet_receiver.h` | resolved shorthand | via mapping | via mapping | 4 |
| <code>ocudu/ofh/ethernet/ethernet_receiver_metrics_collector.h</code> | `include/ocudu/ofh/ethernet/ethernet_receiver_metrics_collector.h` | resolved shorthand | via mapping | via mapping | 4 |
| <code>ocudu/ofh/ethernet/ethernet_unique_buffer.h</code> | `include/ocudu/ofh/ethernet/ethernet_unique_buffer.h` | resolved shorthand | via mapping | via mapping | 4 |
| <code>ocudu/ofh/ofh_controller.h</code> | `include/ocudu/ofh/ofh_controller.h` | resolved shorthand | via mapping | via mapping | 4 |
| <code>ocudu/ofh/ofh_error_notifier.h</code> | `include/ocudu/ofh/ofh_error_notifier.h` | resolved shorthand | via mapping | via mapping | 4 |
| <code>ocudu/ofh/ofh_sector_config.h</code> | `include/ocudu/ofh/ofh_sector_config.h` | resolved shorthand | via mapping | via mapping | 4 |
| <code>ocudu/ofh/ofh_uplane_rx_symbol_notifier.h</code> | `include/ocudu/ofh/ofh_uplane_rx_symbol_notifier.h` | resolved shorthand | via mapping | via mapping | 4 |
| <code>ocudu/ofh/receiver/ofh_receiver.h</code> | `include/ocudu/ofh/receiver/ofh_receiver.h` | resolved shorthand | via mapping | via mapping | 4 |
| <code>ocudu/ofh/serdes/ofh_serdes_factories.h</code> | `include/ocudu/ofh/serdes/ofh_serdes_factories.h` | resolved shorthand | via mapping | via mapping | 4 |
| <code>ocudu/ofh/timing/ofh_ota_symbol_boundary_notifier.h</code> | `include/ocudu/ofh/timing/ofh_ota_symbol_boundary_notifier.h` | resolved shorthand | via mapping | via mapping | 4 |
| <code>ocudu/pcap</code> | `include/ocudu/pcap` | resolved shorthand | via mapping | via mapping | 3 |
| <code>ocudu/pcap/dlt_pcap.h</code> | `include/ocudu/pcap/dlt_pcap.h` | resolved shorthand | via mapping | via mapping | 4 |
| <code>ocudu/pcap/mac_pcap.h</code> | `include/ocudu/pcap/mac_pcap.h` | resolved shorthand | via mapping | via mapping | 4 |
| <code>ocudu/pdcp</code> | `include/ocudu/pdcp` | resolved shorthand | via mapping | via mapping | 3 |
| <code>ocudu/pdcp/pdcp_config.h</code> | `include/ocudu/pdcp/pdcp_config.h` | resolved shorthand | via mapping | via mapping | 3, 4, 34 |
| <code>ocudu/pdcp/pdcp_entity.h</code> | `include/ocudu/pdcp/pdcp_entity.h` | resolved shorthand | via mapping | via mapping | 34 |
| <code>ocudu/pdcp/pdcp_factory.h</code> | `include/ocudu/pdcp/pdcp_factory.h` | resolved shorthand | via mapping | via mapping | 4, 34 |
| <code>ocudu/pdcp/pdcp_rx.h</code> | `include/ocudu/pdcp/pdcp_rx.h` | resolved shorthand | via mapping | via mapping | 3, 4 |
| <code>ocudu/pdcp/pdcp_rx_metrics.h</code> | `include/ocudu/pdcp/pdcp_rx_metrics.h` | resolved shorthand | via mapping | via mapping | 3 |
| <code>ocudu/pdcp/pdcp_tx.h</code> | `include/ocudu/pdcp/pdcp_tx.h` | resolved shorthand | via mapping | via mapping | 3, 4 |
| <code>ocudu/pdcp/pdcp_tx_metrics.h</code> | `include/ocudu/pdcp/pdcp_tx_metrics.h` | resolved shorthand | via mapping | via mapping | 3 |
| <code>ocudu/phy</code> | `include/ocudu/phy` | resolved shorthand | via mapping | via mapping | 3 |
| <code>ocudu/phy/antenna_ports.h</code> | `include/ocudu/phy/antenna_ports.h` | resolved shorthand | via mapping | via mapping | 4 |
| <code>ocudu/phy/phys_cell_id.h</code> | `include/ocudu/phy/phys_cell_id.h` | resolved shorthand | via mapping | via mapping | 4 |
| <code>ocudu/phy/support/prach_buffer.h</code> | `include/ocudu/phy/support/prach_buffer.h` | resolved shorthand | via mapping | via mapping | 4 |
| <code>ocudu/phy/support/prach_buffer_context.h</code> | `include/ocudu/phy/support/prach_buffer_context.h` | resolved shorthand | via mapping | via mapping | 4 |
| <code>ocudu/phy/support/precoding_formatters.h</code> | `include/ocudu/phy/support/precoding_formatters.h` | resolved shorthand | via mapping | via mapping | 4 |
| <code>ocudu/phy/support/resource_grid.h</code> | `include/ocudu/phy/support/resource_grid.h` | resolved shorthand | via mapping | via mapping | 4 |
| <code>ocudu/phy/support/resource_grid_context.h</code> | `include/ocudu/phy/support/resource_grid_context.h` | resolved shorthand | via mapping | via mapping | 4, 33 |
| <code>ocudu/phy/support/resource_grid_mapper.h</code> | `include/ocudu/phy/support/resource_grid_mapper.h` | resolved shorthand | via mapping | via mapping | 4 |
| <code>ocudu/phy/support/resource_grid_pool.h</code> | `include/ocudu/phy/support/resource_grid_pool.h` | resolved shorthand | via mapping | via mapping | 4 |
| <code>ocudu/phy/support/shared_prach_buffer.h</code> | `include/ocudu/phy/support/shared_prach_buffer.h` | resolved shorthand | via mapping | via mapping | 4 |
| <code>ocudu/phy/support/shared_resource_grid.h</code> | `include/ocudu/phy/support/shared_resource_grid.h` | resolved shorthand | via mapping | via mapping | 4, 33 |
| <code>ocudu/phy/support/support_factories.h</code> | `include/ocudu/phy/support/support_factories.h` | resolved shorthand | via mapping | via mapping | 4 |
| <code>ocudu/phy/upper/channel_processors/pdcch/pdcch_processor.h</code> | `include/ocudu/phy/upper/channel_processors/pdcch/pdcch_processor.h` | resolved shorthand | via mapping | via mapping | 4 |
| <code>ocudu/phy/upper/channel_processors/pusch/factories.h</code> | `include/ocudu/phy/upper/channel_processors/pusch/factories.h` | resolved shorthand | via mapping | via mapping | 4 |
| <code>ocudu/phy/upper/channel_processors/ssb/ssb_processor.h</code> | `include/ocudu/phy/upper/channel_processors/ssb/ssb_processor.h` | resolved shorthand | via mapping | via mapping | 4 |
| <code>ocudu/radio</code> | `include/ocudu/radio` | resolved shorthand | via mapping | via mapping | 3 |
| <code>ocudu/radio/capabilities/radio_rx_frequency_control.h</code> | `include/ocudu/radio/capabilities/radio_rx_frequency_control.h` | resolved shorthand | via mapping | via mapping | 4 |
| <code>ocudu/radio/capabilities/radio_rx_gain_control.h</code> | `include/ocudu/radio/capabilities/radio_rx_gain_control.h` | resolved shorthand | via mapping | via mapping | 4 |
| <code>ocudu/radio/capabilities/radio_tx_frequency_control.h</code> | `include/ocudu/radio/capabilities/radio_tx_frequency_control.h` | resolved shorthand | via mapping | via mapping | 4 |
| <code>ocudu/radio/capabilities/radio_tx_gain_control.h</code> | `include/ocudu/radio/capabilities/radio_tx_gain_control.h` | resolved shorthand | via mapping | via mapping | 4 |
| <code>ocudu/radio/radio_factory.h</code> | `include/ocudu/radio/radio_factory.h` | resolved shorthand | via mapping | via mapping | 4 |
| <code>ocudu/ran</code> | `include/ocudu/ran` | resolved shorthand | via mapping | via mapping | 3 |
| <code>ocudu/ran/cu_types.h</code> | `include/ocudu/ran/cu_types.h` | resolved shorthand | via mapping | via mapping | 3 |
| <code>ocudu/ran/cyclic_prefix.h</code> | `include/ocudu/ran/cyclic_prefix.h` | resolved shorthand | via mapping | via mapping | 4 |
| <code>ocudu/ran/frequency_range.h</code> | `include/ocudu/ran/frequency_range.h` | resolved shorthand | via mapping | via mapping | 3 |
| <code>ocudu/ran/gnb_du_id.h</code> | `include/ocudu/ran/gnb_du_id.h` | resolved shorthand | via mapping | via mapping | 34 |
| <code>ocudu/ran/pci.h</code> | `include/ocudu/ran/pci.h` | resolved shorthand | via mapping | via mapping | 3, 33, 34 |
| <code>ocudu/ran/pdcp/pdcp_count_info.h</code> | `include/ocudu/ran/pdcp/pdcp_count_info.h` | resolved shorthand | via mapping | via mapping | 3 |
| <code>ocudu/ran/pdcp/pdcp_discard_timer.h</code> | `include/ocudu/ran/pdcp/pdcp_discard_timer.h` | resolved shorthand | via mapping | via mapping | 3 |
| <code>ocudu/ran/pdcp/pdcp_rlc_mode.h</code> | `include/ocudu/ran/pdcp/pdcp_rlc_mode.h` | resolved shorthand | via mapping | via mapping | 3 |
| <code>ocudu/ran/pdcp/pdcp_sn_size.h</code> | `include/ocudu/ran/pdcp/pdcp_sn_size.h` | resolved shorthand | via mapping | via mapping | 3 |
| <code>ocudu/ran/pdcp/pdcp_t_reordering.h</code> | `include/ocudu/ran/pdcp/pdcp_t_reordering.h` | resolved shorthand | via mapping | via mapping | 3 |
| <code>ocudu/ran/plmn_identity.h</code> | `include/ocudu/ran/plmn_identity.h` | resolved shorthand | via mapping | via mapping | 4 |
| <code>ocudu/ran/prach/prach_frequency_mapping.h</code> | `include/ocudu/ran/prach/prach_frequency_mapping.h` | resolved shorthand | via mapping | via mapping | 4 |
| <code>ocudu/ran/prach/prach_preamble_information.h</code> | `include/ocudu/ran/prach/prach_preamble_information.h` | resolved shorthand | via mapping | via mapping | 4 |
| <code>ocudu/ran/precoding/precoding_codebooks.h</code> | `include/ocudu/ran/precoding/precoding_codebooks.h` | resolved shorthand | via mapping | via mapping | 4 |
| <code>ocudu/ran/pusch/ulsch_info.h</code> | `include/ocudu/ran/pusch/ulsch_info.h` | resolved shorthand | via mapping | via mapping | 4 |
| <code>ocudu/ran/rb_id.h</code> | `include/ocudu/ran/rb_id.h` | resolved shorthand | via mapping | via mapping | 3, 34 |
| <code>ocudu/ran/resource_allocation/resource_allocation_frequency.h</code> | `include/ocudu/ran/resource_allocation/resource_allocation_frequency.h` | resolved shorthand | via mapping | via mapping | 4 |
| <code>ocudu/ran/resource_block.h</code> | `include/ocudu/ran/resource_block.h` | resolved shorthand | via mapping | via mapping | 4 |
| <code>ocudu/ran/rlc_mode.h</code> | `include/ocudu/ran/rlc_mode.h` | resolved shorthand | via mapping | via mapping | 3 |
| <code>ocudu/ran/rnti.h</code> | `include/ocudu/ran/rnti.h` | resolved shorthand | via mapping | via mapping | 33, 34 |
| <code>ocudu/ran/rohc/rohc_config.h</code> | `include/ocudu/ran/rohc/rohc_config.h` | resolved shorthand | via mapping | via mapping | 3, 4 |
| <code>ocudu/ran/rrm.h</code> | `include/ocudu/ran/rrm.h` | resolved shorthand | via mapping | via mapping | 4 |
| <code>ocudu/ran/sch/sch_dmrs_power.h</code> | `include/ocudu/ran/sch/sch_dmrs_power.h` | resolved shorthand | via mapping | via mapping | 4 |
| <code>ocudu/ran/sdap/sdap_config.h</code> | `include/ocudu/ran/sdap/sdap_config.h` | resolved shorthand | via mapping | via mapping | 3 |
| <code>ocudu/ran/slot_point.h</code> | `include/ocudu/ran/slot_point.h` | resolved shorthand | via mapping | via mapping | 33, 34 |
| <code>ocudu/ran/slot_point_extended.h</code> | `include/ocudu/ran/slot_point_extended.h` | resolved shorthand | via mapping | via mapping | 4 |
| <code>ocudu/ran/srs/srs_properties.h</code> | `include/ocudu/ran/srs/srs_properties.h` | resolved shorthand | via mapping | via mapping | 4 |
| <code>ocudu/ran/ssb/ssb_mapping.h</code> | `include/ocudu/ran/ssb/ssb_mapping.h` | resolved shorthand | via mapping | via mapping | 4 |
| <code>ocudu/ran/subcarrier_spacing.h</code> | `include/ocudu/ran/subcarrier_spacing.h` | resolved shorthand | via mapping | via mapping | 3, 33, 34 |
| <code>ocudu/ran/time/radio_frame_constants.h</code> | `include/ocudu/ran/time/radio_frame_constants.h` | resolved shorthand | via mapping | via mapping | 3 |
| <code>ocudu/rlc</code> | `include/ocudu/rlc` | resolved shorthand | via mapping | via mapping | 3 |
| <code>ocudu/rlc/rlc_config.h</code> | `include/ocudu/rlc/rlc_config.h` | resolved shorthand | via mapping | via mapping | 34 |
| <code>ocudu/rlc/rlc_entity.h</code> | `include/ocudu/rlc/rlc_entity.h` | resolved shorthand | via mapping | via mapping | 34 |
| <code>ocudu/rlc/rlc_factory.h</code> | `include/ocudu/rlc/rlc_factory.h` | resolved shorthand | via mapping | via mapping | 34 |
| <code>ocudu/rlc/rlc_metrics.h</code> | `include/ocudu/rlc/rlc_metrics.h` | resolved shorthand | via mapping | via mapping | 3 |
| <code>ocudu/rlc/rlc_rx.h</code> | `include/ocudu/rlc/rlc_rx.h` | resolved shorthand | via mapping | via mapping | 3 |
| <code>ocudu/rlc/rlc_tx.h</code> | `include/ocudu/rlc/rlc_tx.h` | resolved shorthand | via mapping | via mapping | 3 |
| <code>ocudu/rlc/rlc_window_seg_pools.h</code> | `include/ocudu/rlc/rlc_window_seg_pools.h` | resolved shorthand | via mapping | via mapping | 3 |
| <code>ocudu/rohc</code> | `include/ocudu/rohc` | resolved shorthand | via mapping | via mapping | 3 |
| <code>ocudu/rohc/rohc_compressor.h</code> | `include/ocudu/rohc/rohc_compressor.h` | resolved shorthand | via mapping | via mapping | 4 |
| <code>ocudu/rohc/rohc_decompressor.h</code> | `include/ocudu/rohc/rohc_decompressor.h` | resolved shorthand | via mapping | via mapping | 4 |
| <code>ocudu/rohc/rohc_factory.h</code> | `include/ocudu/rohc/rohc_factory.h` | resolved shorthand | via mapping | via mapping | 3, 4 |
| <code>ocudu/scheduler</code> | `include/ocudu/scheduler` | resolved shorthand | via mapping | via mapping | 3 |
| <code>ocudu/scheduler/config/</code> | `include/ocudu/scheduler/config` | resolved shorthand | via mapping | via mapping | 5 |
| <code>ocudu/scheduler/config/bwp_configuration.h</code> | `include/ocudu/scheduler/config/bwp_configuration.h` | resolved shorthand | via mapping | via mapping | 3 |
| <code>ocudu/scheduler/config/cell_config_builder_params.h</code> | `include/ocudu/scheduler/config/cell_config_builder_params.h` | resolved shorthand | via mapping | via mapping | 4 |
| <code>ocudu/scheduler/config/ran_cell_config_helper.h</code> | `include/ocudu/scheduler/config/ran_cell_config_helper.h` | resolved shorthand | via mapping | via mapping | 4 |
| <code>ocudu/scheduler/config/serving_cell_config_factory.h</code> | `include/ocudu/scheduler/config/serving_cell_config_factory.h` | resolved shorthand | via mapping | via mapping | 4 |
| <code>ocudu/scheduler/mac_scheduler.h</code> | `include/ocudu/scheduler/mac_scheduler.h` | resolved shorthand | via mapping | via mapping | 4 |
| <code>ocudu/scheduler/result/</code> | `include/ocudu/scheduler/result` | resolved shorthand | via mapping | via mapping | 5 |
| <code>ocudu/scheduler/result/*</code> | `include/ocudu/scheduler/result` | resolved pattern | via mapping | via mapping | 23 |
| <code>ocudu/scheduler/result/csi_rs_info.h</code> | `include/ocudu/scheduler/result/csi_rs_info.h` | resolved shorthand | via mapping | via mapping | 3 |
| <code>ocudu/scheduler/result/pdcch_info.h</code> | `include/ocudu/scheduler/result/pdcch_info.h` | resolved shorthand | via mapping | via mapping | 3 |
| <code>ocudu/scheduler/result/pdsch_info.h</code> | `include/ocudu/scheduler/result/pdsch_info.h` | resolved shorthand | via mapping | via mapping | 3 |
| <code>ocudu/scheduler/result/prach_info.h</code> | `include/ocudu/scheduler/result/prach_info.h` | resolved shorthand | via mapping | via mapping | 3 |
| <code>ocudu/scheduler/result/prs_info.h</code> | `include/ocudu/scheduler/result/prs_info.h` | resolved shorthand | via mapping | via mapping | 3 |
| <code>ocudu/scheduler/result/pucch_info.h</code> | `include/ocudu/scheduler/result/pucch_info.h` | resolved shorthand | via mapping | via mapping | 3 |
| <code>ocudu/scheduler/result/pusch_info.h</code> | `include/ocudu/scheduler/result/pusch_info.h` | resolved shorthand | via mapping | via mapping | 3 |
| <code>ocudu/scheduler/result/sched_result_grid.h</code> | `include/ocudu/scheduler/result/sched_result_grid.h` | resolved shorthand | via mapping | via mapping | 3, 4 |
| <code>ocudu/scheduler/result/srs_info.h</code> | `include/ocudu/scheduler/result/srs_info.h` | resolved shorthand | via mapping | via mapping | 3 |
| <code>ocudu/scheduler/rrm/cell_rrm_config.h</code> | `include/ocudu/scheduler/rrm/cell_rrm_config.h` | resolved shorthand | via mapping | via mapping | 4 |
| <code>ocudu/scheduler/scheduler_metrics.h</code> | `include/ocudu/scheduler/scheduler_metrics.h` | resolved shorthand | via mapping | via mapping | 4 |
| <code>ocudu/sdap</code> | `include/ocudu/sdap` | resolved shorthand | via mapping | via mapping | 3 |
| <code>ocudu/sdap/sdap.h</code> | `include/ocudu/sdap/sdap.h` | resolved shorthand | via mapping | via mapping | 3 |
| <code>ocudu/sdap/sdap_config.h</code> | `include/ocudu/sdap/sdap_config.h` | resolved shorthand | via mapping | via mapping | 3 |
| <code>ocudu/security</code> | `include/ocudu/security` | resolved shorthand | via mapping | via mapping | 3 |
| <code>ocudu/security/security.h</code> | `include/ocudu/security/security.h` | resolved shorthand | via mapping | via mapping | 3, 4, 34 |
| <code>ocudu/security/security_engine.h</code> | `include/ocudu/security/security_engine.h` | resolved shorthand | via mapping | via mapping | 3 |
| <code>ocudu/support</code> | `include/ocudu/support` | resolved shorthand | via mapping | via mapping | 3 |
| <code>ocudu/support/async/async_no_op_task.h</code> | `include/ocudu/support/async/async_no_op_task.h` | resolved shorthand | via mapping | via mapping | 4 |
| <code>ocudu/support/async/async_test_utils.h</code> | `include/ocudu/support/async/async_test_utils.h` | resolved shorthand | via mapping | via mapping | 4 |
| <code>ocudu/support/async/eager_async_task.h</code> | `include/ocudu/support/async/eager_async_task.h` | resolved shorthand | via mapping | via mapping | 4 |
| <code>ocudu/support/async/event_signal.h</code> | `include/ocudu/support/async/event_signal.h` | resolved shorthand | via mapping | via mapping | 4 |
| <code>ocudu/support/async/manual_event.h</code> | `include/ocudu/support/async/manual_event.h` | resolved shorthand | via mapping | via mapping | 3, 4 |
| <code>ocudu/support/config_parsers.h</code> | `include/ocudu/support/config_parsers.h` | resolved shorthand | via mapping | via mapping | 4 |
| <code>ocudu/support/executors/detail/priority_task_queue.h</code> | `include/ocudu/support/executors/detail/priority_task_queue.h` | resolved shorthand | via mapping | via mapping | 4 |
| <code>ocudu/support/executors/detail/task_executor_utils.h</code> | `include/ocudu/support/executors/detail/task_executor_utils.h` | resolved shorthand | via mapping | via mapping | 4 |
| <code>ocudu/support/executors/inline_task_executor.h</code> | `include/ocudu/support/executors/inline_task_executor.h` | resolved shorthand | via mapping | via mapping | 4, 34 |
| <code>ocudu/support/executors/manual_task_worker.h</code> | `include/ocudu/support/executors/manual_task_worker.h` | resolved shorthand | via mapping | via mapping | 4, 34 |
| <code>ocudu/support/executors/task_executor.h</code> | `include/ocudu/support/executors/task_executor.h` | resolved shorthand | via mapping | via mapping | 3, 4 |
| <code>ocudu/support/executors/task_worker.h</code> | `include/ocudu/support/executors/task_worker.h` | resolved shorthand | via mapping | via mapping | 4 |
| <code>ocudu/support/executors/thread_utils.h</code> | `include/ocudu/support/executors/thread_utils.h` | resolved shorthand | via mapping | via mapping | 4 |
| <code>ocudu/support/math/complex_normal_random.h</code> | `include/ocudu/support/math/complex_normal_random.h` | resolved shorthand | via mapping | via mapping | 4 |
| <code>ocudu/support/ocudu_assert.h</code> | `include/ocudu/support/ocudu_assert.h` | resolved shorthand | via mapping | via mapping | 3 |
| <code>ocudu/support/sdu_window.h</code> | `include/ocudu/support/sdu_window.h` | resolved shorthand | via mapping | via mapping | 3 |
| <code>ocudu/support/segmented_sdu_window.h</code> | `include/ocudu/support/segmented_sdu_window.h` | resolved shorthand | via mapping | via mapping | 3 |
| <code>ocudu/support/timers.h</code> | `include/ocudu/support/timers.h` | resolved shorthand | via mapping | via mapping | 3, 4, 34 |
| <code>ocudu/xnap/gateways/xnc_connection_gateway.h</code> | `include/ocudu/xnap/gateways/xnc_connection_gateway.h` | resolved shorthand | via mapping | via mapping | 4 |
| <code>ocudu_ue/l1_l2/ue_l1_l2_interface.h</code> | <code>include/ocudu/ue/l1_l2/ue_l1_l2_interface.h</code> | superseded by ADR 0002 | — | — | 34 |
| <code>p7/mac_fapi_p7_sector_fastpath_adaptor_factory_impl.h</code> | `lib/fapi_adaptor/mac/p7/mac_fapi_p7_sector_fastpath_adaptor_factory_impl.h` | resolved shorthand | via mapping | via mapping | 3 |
| <code>pbch_encoder_doubles.h</code> | `tests/unittests/phy/upper/channel_processors/ssb/pbch_encoder_doubles.h` | resolved shorthand | via mapping | via mapping | 4 |
| <code>pbch_modulator_doubles.h</code> | `tests/unittests/phy/upper/channel_processors/ssb/pbch_modulator_doubles.h` | resolved shorthand | via mapping | via mapping | 4 |
| <code>pbch_modulator_impl.cpp</code> | `lib/phy/upper/channel_processors/ssb/pbch_modulator_impl.cpp` | resolved shorthand | via mapping | via mapping | 14 |
| <code>pc5_rrc_definitions.cpp</code> | `lib/asn1/rrc_nr/pc5_rrc_definitions.cpp` | resolved shorthand | via mapping | via mapping | 3 |
| <code>pcch_msg.cpp</code> | `lib/asn1/rrc_nr/pcch_msg.cpp` | resolved shorthand | via mapping | via mapping | 3 |
| <code>pcch_msg_ies.cpp</code> | `lib/asn1/rrc_nr/pcch_msg_ies.cpp` | resolved shorthand | via mapping | via mapping | 3 |
| <code>pdcch/coreset.h</code> | `include/ocudu/ran/pdcch/coreset.h` | resolved shorthand | via mapping | via mapping | 11 |
| <code>pdcch/search_space.h</code> | `include/ocudu/ran/pdcch/search_space.h` | resolved shorthand | via mapping | via mapping | 11 |
| <code>pdcch_candidates.h</code> | `include/ocudu/ran/pdcch/pdcch_candidates.h` | resolved shorthand | via mapping | via mapping | 17 |
| <code>pdcch_encoder_test_doubles.h</code> | `tests/unittests/phy/upper/channel_processors/pdcch/pdcch_encoder_test_doubles.h` | resolved shorthand | via mapping | via mapping | 4 |
| <code>pdcch_modulator_test_doubles.h</code> | `tests/unittests/phy/upper/channel_processors/pdcch/pdcch_modulator_test_doubles.h` | resolved shorthand | via mapping | via mapping | 4 |
| <code>pdcch_type0_css_coreset_config.h</code> | `include/ocudu/ran/pdcch/pdcch_type0_css_coreset_config.h` | resolved shorthand | via mapping | via mapping | 14 |
| <code>pdcch_type0_css_occasions.h</code> | `include/ocudu/ran/pdcch/pdcch_type0_css_occasions.h` | resolved shorthand | via mapping | via mapping | 11, 14 |
| <code>pdcp_bearer_logger.h</code> | `lib/pdcp/pdcp_bearer_logger.h` | resolved shorthand | via mapping | via mapping | 3 |
| <code>pdcp_crypto_token.h</code> | `lib/pdcp/pdcp_crypto_token.h` | resolved shorthand | via mapping | via mapping | 3 |
| <code>pdcp_entity_rx.cpp</code> | `lib/pdcp/pdcp_entity_rx.cpp` | resolved shorthand | via mapping | via mapping | 5 |
| <code>pdcp_entity_tx_rx_base.h</code> | `lib/pdcp/pdcp_entity_tx_rx_base.h` | resolved shorthand | via mapping | via mapping | 3 |
| <code>pdcp_interconnect.h</code> | `lib/pdcp/pdcp_interconnect.h` | resolved shorthand | via mapping | via mapping | 3 |
| <code>pdcp_metrics_aggregator.h</code> | `lib/pdcp/pdcp_metrics_aggregator.h` | resolved shorthand | via mapping | via mapping | 3 |
| <code>pdcp_pdu.h</code> | `lib/pdcp/pdcp_pdu.h` | resolved shorthand | via mapping | via mapping | 3 |
| <code>pdcp_rx.h</code> | `include/ocudu/pdcp/pdcp_rx.h` | resolved shorthand | via mapping | via mapping | 13 |
| <code>pdcp_rx_metrics_impl.h</code> | `lib/pdcp/pdcp_rx_metrics_impl.h` | resolved shorthand | via mapping | via mapping | 3 |
| <code>pdcp_rx_test_helpers.h</code> | `tests/unittests/pdcp/pdcp_rx_test_helpers.h` | resolved shorthand | via mapping | via mapping | 4 |
| <code>pdcp_tx_metrics_impl.h</code> | `lib/pdcp/pdcp_tx_metrics_impl.h` | resolved shorthand | via mapping | via mapping | 3 |
| <code>pdcp_tx_test_helpers.h</code> | `tests/unittests/pdcp/pdcp_tx_test_helpers.h` | resolved shorthand | via mapping | via mapping | 10 |
| <code>pdcp_tx_window.h</code> | `lib/pdcp/pdcp_tx_window.h` | resolved shorthand | via mapping | via mapping | 3 |
| <code>pdsch_codeword_interleaver.h</code> | — | missing | — | via mapping<br><code>lib/phy/upper/channel_processors/pdsch/pdsch_codeword_interleaver.h</code> | 4 |
| <code>pdsch_modulator_impl.*</code> | `lib/phy/upper/channel_processors/pdsch/pdsch_modulator_impl.cpp`<br>`lib/phy/upper/channel_processors/pdsch/pdsch_modulator_impl.h` | resolved pattern | match | match | 14 |
| <code>phy_time_unit.h</code> | `include/ocudu/ran/phy_time_unit.h` | resolved shorthand | via mapping | via mapping | 15 |
| <code>plmn_identity.h</code> | `include/ocudu/ran/plmn_identity.h` | resolved shorthand | via mapping | via mapping | 12 |
| <code>prach</code> | `include/ocudu/cuda/prach`<br>`lib/cuda/prach` | resolved shorthand | via mapping | via mapping | 5 |
| <code>prach/*</code> | `include/ocudu/ran/prach` | resolved pattern | via mapping | via mapping | 17 |
| <code>prach/rach_config_common.h</code> | `include/ocudu/ran/prach/rach_config_common.h` | resolved shorthand | via mapping | via mapping | 11 |
| <code>prach_buffer.h</code> | `include/ocudu/phy/support/prach_buffer.h` | resolved shorthand | via mapping | via mapping | 14 |
| <code>prach_configuration.h</code> | `include/ocudu/ran/prach/prach_configuration.h` | resolved shorthand | via mapping | via mapping | 11, 15 |
| <code>prach_cyclic_shifts.h</code> | `include/ocudu/ran/prach/prach_cyclic_shifts.h` | resolved shorthand | via mapping | via mapping | 14 |
| <code>prach_detector.h</code> | `include/ocudu/phy/upper/channel_processors/prach/prach_detector.h` | resolved shorthand | via mapping | via mapping | 14 |
| <code>prach_frequency_mapping.h</code> | `include/ocudu/ran/prach/prach_frequency_mapping.h` | resolved shorthand | via mapping | via mapping | 14, 15 |
| <code>prach_occasion_mapping.h</code> | `include/ocudu/ran/prach/prach_occasion_mapping.h` | resolved shorthand | via mapping | via mapping | 11 |
| <code>prach_time_mapping.h</code> | `include/ocudu/ran/prach/prach_time_mapping.h` | resolved shorthand | via mapping | via mapping | 15 |
| <code>pucch/pucch_configuration.h</code> | `include/ocudu/ran/pucch/pucch_configuration.h` | resolved shorthand | via mapping | via mapping | 11 |
| <code>pucch/pucch_tpc.h</code> | `include/ocudu/ran/pucch/pucch_tpc.h` | resolved shorthand | via mapping | via mapping | 16 |
| <code>pucch_configuration.h</code> | `include/ocudu/ran/pucch/pucch_configuration.h` | resolved shorthand | via mapping | via mapping | 14 |
| <code>pucch_detector_format1.*</code> | `lib/phy/upper/channel_processors/pucch/pucch_detector_format1.cpp`<br>`lib/phy/upper/channel_processors/pucch/pucch_detector_format1.h` | resolved pattern | match | match | 14 |
| <code>pucch_helper.h</code> | `include/ocudu/phy/upper/pucch_helper.h` | resolved shorthand | via mapping | via mapping | 14 |
| <code>pucch_orthogonal_sequence.h</code> | `include/ocudu/phy/upper/pucch_orthogonal_sequence.h` | resolved shorthand | via mapping | via mapping | 14 |
| <code>pusch_decoder_test_doubles.h</code> | `tests/unittests/phy/upper/channel_processors/pusch/pusch_decoder_test_doubles.h` | resolved shorthand | via mapping | via mapping | 4 |
| <code>pusch_demodulator_test_doubles.h</code> | `tests/unittests/phy/upper/channel_processors/pusch/pusch_demodulator_test_doubles.h` | resolved shorthand | via mapping | via mapping | 4 |
| <code>pusch_processor_result_test_doubles.h</code> | `tests/unittests/phy/upper/channel_processors/pusch/pusch_processor_result_test_doubles.h` | resolved shorthand | via mapping | via mapping | 4 |
| <code>pxsch_bler_test_channel_emulator.h</code> | `tests/integrationtests/phy/upper/channel_processors/pxsch_bler_test_channel_emulator.h` | resolved shorthand | via mapping | via mapping | 29, 32 |
| <code>ra_helper.h</code> | `include/ocudu/ran/prach/ra_helper.h` | resolved shorthand | via mapping | via mapping | 11 |
| <code>rach_indication.h</code> | `include/ocudu/fapi/p7/messages/rach_indication.h`<br>`tests/unittests/scheduler/trace/roundtrip/rach_indication.h` | resolved shorthand | via mapping | via mapping | 11 |
| <code>radio_bearer_cfg.cpp</code> | `lib/asn1/rrc_nr/radio_bearer_cfg.cpp` | resolved shorthand | via mapping | via mapping | 3 |
| <code>radio_bearer_cfg.h</code> | `include/ocudu/asn1/rrc_nr/radio_bearer_cfg.h` | resolved shorthand | via mapping | via mapping | 11 |
| <code>radio_factory_realtime_loopback_impl.h</code> | `lib/radio/realtime_loopback/radio_factory_realtime_loopback_impl.h` | resolved shorthand | via mapping | via mapping | 4 |
| <code>radio_ssb.cpp</code> | `apps/examples/phy/radio_ssb.cpp` | resolved shorthand | via mapping | via mapping | 15 |
| <code>rar_pdu_assembler.*</code> | `lib/mac/mac_dl/rar_pdu_assembler.cpp`<br>`lib/mac/mac_dl/rar_pdu_assembler.h` | resolved pattern | match | match | 11 |
| <code>rar_pdu_assembler.cpp</code> | `lib/mac/mac_dl/rar_pdu_assembler.cpp` | resolved shorthand | via mapping | via mapping | 11 |
| <code>requirements.txt</code> | <code>tests/utils/ue/pyvec/requirements.txt</code> | planned (ADR 0002) | — | — | 14 |
| <code>resource_grid_context.h</code> | `include/ocudu/phy/support/resource_grid_context.h` | resolved shorthand | via mapping | via mapping | 33 |
| <code>resource_grid_pool.h</code> | `include/ocudu/phy/support/resource_grid_pool.h` | resolved shorthand | via mapping | via mapping | 5, 33 |
| <code>resource_grid_test_doubles.h</code> | `tests/unittests/phy/support/resource_grid_test_doubles.h` | resolved shorthand | via mapping | via mapping | 4 |
| <code>rlc_am_interconnect.h</code> | `lib/rlc/rlc_am_interconnect.h` | resolved shorthand | via mapping | via mapping | 3 |
| <code>rlc_am_pdu.h</code> | `lib/rlc/rlc_am_pdu.h` | resolved shorthand | via mapping | via mapping | 3 |
| <code>rlc_base_entity.h</code> | `lib/rlc/rlc_base_entity.h` | resolved shorthand | via mapping | via mapping | 3 |
| <code>rlc_config_helpers.*</code> | `lib/du/du_high/du_manager/converters/rlc_config_helpers.cpp`<br>`lib/du/du_high/du_manager/converters/rlc_config_helpers.h` | resolved pattern | match | match | 11 |
| <code>rlc_pcap.h</code> | `include/ocudu/pcap/rlc_pcap.h` | resolved shorthand | via mapping | via mapping | 11 |
| <code>rlc_retx_queue.h</code> | `lib/rlc/rlc_retx_queue.h` | resolved shorthand | via mapping | via mapping | 3 |
| <code>rlc_rx_am_entity.h</code> | `lib/rlc/rlc_rx_am_entity.h` | resolved shorthand | via mapping | via mapping | 3 |
| <code>rlc_rx_entity.h</code> | `lib/rlc/rlc_rx_entity.h` | resolved shorthand | via mapping | via mapping | 3 |
| <code>rlc_rx_um_entity.h</code> | `lib/rlc/rlc_rx_um_entity.h` | resolved shorthand | via mapping | via mapping | 3 |
| <code>rlc_sdu_queue_lockfree.h</code> | `lib/rlc/rlc_sdu_queue_lockfree.h` | resolved shorthand | via mapping | via mapping | 3 |
| <code>rlc_stress_test_mac.cpp</code> | `tests/integrationtests/rlc/rlc_stress_test_mac.cpp` | resolved shorthand | via mapping | via mapping | 29 |
| <code>rlc_tx_am_entity.h</code> | `lib/rlc/rlc_tx_am_entity.h` | resolved shorthand | via mapping | via mapping | 3 |
| <code>rlc_tx_entity.h</code> | `lib/rlc/rlc_tx_entity.h` | resolved shorthand | via mapping | via mapping | 3 |
| <code>rlc_tx_um_entity.h</code> | `lib/rlc/rlc_tx_um_entity.h` | resolved shorthand | via mapping | via mapping | 3 |
| <code>rrc_nr.cpp</code> | `lib/asn1/rrc_nr/rrc_nr.cpp` | resolved shorthand | via mapping | via mapping | 3 |
| <code>rrc_nr_lists.cpp</code> | `lib/asn1/rrc_nr/rrc_nr_lists.cpp` | resolved shorthand | via mapping | via mapping | 3 |
| <code>rrc_packed_test_messages.h</code> | `tests/test_doubles/rrc/rrc_packed_test_messages.h` | resolved shorthand | via mapping | via mapping | 10, 31, 32 |
| <code>rrc_test_message_validators.h</code> | `tests/test_doubles/rrc/rrc_test_message_validators.h` | resolved shorthand | via mapping | via mapping | 32 |
| <code>rrc_ue_capabilities.h</code> | `include/ocudu/rrc/rrc_ue_capabilities.h` | resolved shorthand | via mapping | via mapping | 11 |
| <code>rrc_ue_fuzzer.cpp</code> | `tests/fuzz/rrc/rrc_ue_fuzzer.cpp` | resolved shorthand | via mapping | via mapping | 28 |
| <code>rrc_ue_message_handlers.cpp</code> | `lib/rrc/ue/rrc_ue_message_handlers.cpp` | resolved shorthand | via mapping | via mapping | 12 |
| <code>run_fuzzers.sh</code> | `tests/fuzz/run_fuzzers.sh` | resolved shorthand | via mapping | via mapping | 17, 28 |
| <code>rx_impl.h</code> | `lib/sdap/sdap_entity_rx_impl.h` | resolved shorthand | via mapping | via mapping | 23 |
| <code>s_nssai.h</code> | `include/ocudu/ran/s_nssai.h` | resolved shorthand | via mapping | via mapping | 12 |
| <code>sch/sch_segmentation.h</code> | `include/ocudu/ran/sch/sch_segmentation.h` | resolved shorthand | via mapping | via mapping | 14 |
| <code>sch/tbs_calculator.h</code> | `include/ocudu/ran/sch/tbs_calculator.h` | resolved shorthand | via mapping | via mapping | 14, 17 |
| <code>scheduler/</code> | `lib/scheduler` | resolved shorthand | via mapping | via mapping | 5, 14 |
| <code>scripts/ue/check_pcap.sh</code> | <code>scripts/ue/check_pcap.sh</code> | planned (ADR 0002) | — | — | 12 |
| <code>scripts/ue/check_tests.py</code> | `scripts/ue/check_tests.py` | already created | — | — | 17 |
| <code>scripts/ue/tests/</code> | `scripts/ue/tests` | already created | — | — | 17 |
| <code>sdap_config.h</code> | `include/ocudu/sdap/sdap_config.h` | resolved shorthand | via mapping | via mapping | 11 |
| <code>sdap_entity_rx_impl.h</code> | `lib/sdap/sdap_entity_rx_impl.h` | resolved shorthand | via mapping | via mapping | 3, 5 |
| <code>sdap_entity_tx_impl.h</code> | `lib/sdap/sdap_entity_tx_impl.h` | resolved shorthand | via mapping | via mapping | 3, 5 |
| <code>sdap_session_logger.h</code> | `lib/sdap/sdap_session_logger.h` | resolved shorthand | via mapping | via mapping | 3 |
| <code>search_space.h</code> | `include/ocudu/ran/pdcch/search_space.h` | resolved shorthand | via mapping | via mapping | 14 |
| <code>seeds.py</code> | `tests/fuzz/e1ap/seeds.py`<br>`tests/fuzz/f1ap/seeds.py`<br>`tests/fuzz/gtpu/seeds.py`<br><code>tests/fuzz/mac/seeds.py</code><br>`tests/fuzz/ngap/seeds.py`<br>`tests/fuzz/ofh/seeds.py`<br>`tests/fuzz/rrc/seeds.py` | resolved shorthand | via mapping | via mapping | 11, 12, 17 |
| <code>serving_cell.cpp</code> | `lib/asn1/rrc_nr/serving_cell.cpp` | resolved shorthand | via mapping | via mapping | 3 |
| <code>setup_tun.py</code> | `docker/open5gs/setup_tun.py` | resolved shorthand | via mapping | via mapping | 17 |
| <code>shared_resource_grid.h</code> | `include/ocudu/phy/support/shared_resource_grid.h` | resolved shorthand | via mapping | via mapping | 5, 14, 33 |
| <code>spec_master_index/*.csv</code> | `docs/ue/planning/spec_master_index/index.csv`<br>`docs/ue/planning/spec_master_index/manual_action_required.csv`<br>`docs/ue/planning/spec_master_index/version_survey.csv` | resolved pattern | — | — | 1, 2 |
| <code>specs.md</code> | `docs/ue/specs.md` | resolved shorthand | — | — | 1 |
| <code>ssb_gscn.h</code> | `include/ocudu/ran/ssb/ssb_gscn.h` | resolved shorthand | via mapping | via mapping | 15 |
| <code>ssb_mapping.h</code> | `include/ocudu/ran/ssb/ssb_mapping.h` | resolved shorthand | via mapping | via mapping | 14 |
| <code>ssb_properties.h</code> | `include/ocudu/ran/ssb/ssb_properties.h` | resolved shorthand | via mapping | via mapping | 15 |
| <code>ssb_to_ro_mapping.h</code> | `include/ocudu/ran/prach/ssb_to_ro_mapping.h` | resolved shorthand | via mapping | via mapping | 11 |
| <code>subscriber_db.csv.example</code> | `docker/open5gs/subscriber_db.csv.example` | resolved shorthand | via mapping | via mapping | 17 |
| <code>sys_info.cpp</code> | `lib/asn1/rrc_nr/sys_info.cpp` | resolved shorthand | via mapping | via mapping | 3 |
| <code>task_executor_test_doubles.h</code> | `tests/unittests/support/task_executor_test_doubles.h` | moved / renamed | via mapping | via mapping<br><code>tests/test_doubles/utils/task_executor_test_doubles.h</code> | 31, 32 |
| <code>test_asset_catalog/*.csv</code> | `docs/ue/planning/test_asset_catalog/ci_sanitizer_rt_config.csv`<br>`docs/ue/planning/test_asset_catalog/integration_test_blueprints.csv`<br>`docs/ue/planning/test_asset_catalog/phase_test_matrix.csv`<br>`docs/ue/planning/test_asset_catalog/reusable_test_doubles.csv` | resolved pattern | — | — | 1, 2 |
| <code>test_audit_raw_report.json</code> | `docs/ue/planning/data/test_audit_raw_report.json` | resolved shorthand | — | — | 1, 32 |
| <code>test_strategy_and_harness_design.md</code> | `docs/ue/planning/test_strategy_and_harness_design.md` | resolved shorthand | — | — | 1 |
| <code>test_utils/du_high_env_simulator.h</code> | `tests/integrationtests/du_high/test_utils/du_high_env_simulator.h` | resolved shorthand | via mapping | via mapping | 4 |
| <code>tests/**/ue/**</code> | `tests` | resolved pattern | via mapping | via mapping | 17 |
| <code>tests/benchmarks/**</code> | `tests/benchmarks` | resolved pattern | match | match | 17 |
| <code>tests/benchmarks/phy/**</code> | `tests/benchmarks/phy` | resolved pattern | match | match | 17 |
| <code>tests/fuzz</code> | `tests/fuzz` | exact | yes | yes | 4 |
| <code>tests/fuzz/</code> | `tests/fuzz` | exact | yes | yes | 28 |
| <code>tests/fuzz/Dockerfile</code> | `tests/fuzz/Dockerfile` | exact | yes | yes | 4 |
| <code>tests/fuzz/README.md</code> | `tests/fuzz/README.md` | exact | yes | yes | 4, 11, 12, 17 |
| <code>tests/fuzz/cu_cp/cu_cp_fuzz_env.h</code> | `tests/fuzz/cu_cp/cu_cp_fuzz_env.h` | exact | yes | yes | 4 |
| <code>tests/fuzz/e1ap/e1ap_pdu_decoder_fuzzer.cpp</code> | `tests/fuzz/e1ap/e1ap_pdu_decoder_fuzzer.cpp` | exact | yes | yes | 4 |
| <code>tests/fuzz/f1ap/f1ap_pdu_decoder_fuzzer.cpp</code> | `tests/fuzz/f1ap/f1ap_pdu_decoder_fuzzer.cpp` | exact | yes | yes | 4 |
| <code>tests/fuzz/gen_corpus.py</code> | `tests/fuzz/gen_corpus.py` | exact | yes | yes | 11, 12 |
| <code>tests/fuzz/gtpu/gtpu_pdu_fuzzer.cpp</code> | `tests/fuzz/gtpu/gtpu_pdu_fuzzer.cpp` | exact | yes | yes | 4 |
| <code>tests/fuzz/mac/mac_ul_processor_fuzzer.cpp</code> | — | missing | — | yes<br><code>tests/fuzz/mac/mac_ul_processor_fuzzer.cpp</code> | 4, 32 |
| <code>tests/fuzz/ngap/ngap_cu_cp_fuzzer.cpp</code> | `tests/fuzz/ngap/ngap_cu_cp_fuzzer.cpp` | exact | yes | yes | 4 |
| <code>tests/fuzz/ngap/ngap_pdu_decoder_fuzzer.cpp</code> | `tests/fuzz/ngap/ngap_pdu_decoder_fuzzer.cpp` | exact | yes | yes | 4 |
| <code>tests/fuzz/ofh/ofh_receiver_fuzzer.cpp</code> | `tests/fuzz/ofh/ofh_receiver_fuzzer.cpp` | exact | yes | yes | 4 |
| <code>tests/fuzz/rrc/*</code> | `tests/fuzz/rrc/CMakeLists.txt`<br>`tests/fuzz/rrc/rrc_cu_cp_fuzzer.cpp`<br>`tests/fuzz/rrc/rrc_ue_fuzzer.cpp`<br>`tests/fuzz/rrc/seeds.py` | resolved pattern | match | match | 11 |
| <code>tests/fuzz/rrc/rrc_cu_cp_fuzzer.cpp</code> | `tests/fuzz/rrc/rrc_cu_cp_fuzzer.cpp` | exact | yes | yes | 4 |
| <code>tests/fuzz/rrc/rrc_ue_fuzzer.cpp</code> | `tests/fuzz/rrc/rrc_ue_fuzzer.cpp` | exact | yes | yes | 4, 11, 32 |
| <code>tests/fuzz/run_fuzzers.sh</code> | `tests/fuzz/run_fuzzers.sh` | exact | yes | yes | 4, 11, 32 |
| <code>tests/fuzz/ue/&lt;area&gt;/</code> | <code>tests/fuzz/ue/&lt;area&gt;</code> | planned (ADR 0002) | — | — | 17 |
| <code>tests/fuzz/ue/mac/ue_mac_dl_demux_fuzzer.cpp</code> | <code>tests/fuzz/ue/mac/ue_mac_dl_demux_fuzzer.cpp</code> | planned (ADR 0002) | — | — | 11 |
| <code>tests/fuzz/ue/nas/ue_nas_5g_decoder_fuzzer.cpp</code> | <code>tests/fuzz/ue/nas/ue_nas_5g_decoder_fuzzer.cpp</code> | planned (ADR 0002) | — | — | 12 |
| <code>tests/fuzz/ue/rrc/ue_rrc_dl_decoder_fuzzer.cpp</code> | <code>tests/fuzz/ue/rrc/ue_rrc_dl_decoder_fuzzer.cpp</code> | planned (ADR 0002) | — | — | 11 |
| <code>tests/integrationtests/du_high</code> | `tests/integrationtests/du_high` | exact | yes | yes | 4 |
| <code>tests/integrationtests/du_high/CMakeLists.txt</code> | `tests/integrationtests/du_high/CMakeLists.txt` | exact | yes | yes | 4 |
| <code>tests/integrationtests/du_high/du_high_connectivity_test.cpp</code> | `tests/integrationtests/du_high/du_high_connectivity_test.cpp` | exact | yes | yes | 4, 29, 32 |
| <code>tests/integrationtests/du_high/du_high_many_cells_test.cpp</code> | `tests/integrationtests/du_high/du_high_many_cells_test.cpp` | exact | yes | yes | 4 |
| <code>tests/integrationtests/du_high/du_high_many_ues_test.cpp</code> | `tests/integrationtests/du_high/du_high_many_ues_test.cpp` | exact | yes | yes | 4 |
| <code>tests/integrationtests/du_high/du_high_positioning_test.cpp</code> | `tests/integrationtests/du_high/du_high_positioning_test.cpp` | exact | yes | yes | 4 |
| <code>tests/integrationtests/du_high/du_high_test.cpp</code> | `tests/integrationtests/du_high/du_high_test.cpp` | exact | yes | yes | 4 |
| <code>tests/integrationtests/du_high/mac_test_mode_adapter_test.cpp</code> | `tests/integrationtests/du_high/mac_test_mode_adapter_test.cpp` | exact | yes | yes | 4 |
| <code>tests/integrationtests/du_high/paging_test.cpp</code> | `tests/integrationtests/du_high/paging_test.cpp` | exact | yes | yes | 4 |
| <code>tests/integrationtests/du_high/pdsch_mimo_layers_test.cpp</code> | — | missing | — | yes<br><code>tests/integrationtests/du_high/pdsch_mimo_layers_test.cpp</code> | 4 |
| <code>tests/integrationtests/du_high/test_utils/du_high_env_simulator.*</code> | `tests/integrationtests/du_high/test_utils/du_high_env_simulator.cpp`<br>`tests/integrationtests/du_high/test_utils/du_high_env_simulator.h` | resolved pattern | match | match | 17 |
| <code>tests/integrationtests/du_high/test_utils/du_high_env_simulator.cpp</code> | `tests/integrationtests/du_high/test_utils/du_high_env_simulator.cpp` | exact | yes | yes | 4 |
| <code>tests/integrationtests/du_high/test_utils/du_high_env_simulator.h</code> | `tests/integrationtests/du_high/test_utils/du_high_env_simulator.h` | exact | yes | yes | 4 |
| <code>tests/integrationtests/du_high/test_utils/du_high_sim_dependencies.cpp</code> | `tests/integrationtests/du_high/test_utils/du_high_sim_dependencies.cpp` | exact | yes | yes | 4 |
| <code>tests/integrationtests/du_high/test_utils/du_high_sim_dependencies.h</code> | `tests/integrationtests/du_high/test_utils/du_high_sim_dependencies.h` | exact | yes | yes | 4 |
| <code>tests/integrationtests/du_high/test_utils/du_high_ue_simulator.*</code> | `tests/integrationtests/du_high/test_utils/du_high_ue_simulator.cpp`<br>`tests/integrationtests/du_high/test_utils/du_high_ue_simulator.h` | resolved pattern | match | match | 11 |
| <code>tests/integrationtests/du_high/test_utils/du_high_ue_simulator.cpp</code> | `tests/integrationtests/du_high/test_utils/du_high_ue_simulator.cpp` | exact | yes | yes | 4 |
| <code>tests/integrationtests/du_high/test_utils/du_high_ue_simulator.h</code> | `tests/integrationtests/du_high/test_utils/du_high_ue_simulator.h` | exact | yes | yes | 4 |
| <code>tests/integrationtests/du_high/test_utils/du_high_worker_manager.*</code> | `tests/integrationtests/du_high/test_utils/du_high_worker_manager.cpp`<br>`tests/integrationtests/du_high/test_utils/du_high_worker_manager.h` | resolved pattern | match | match | 11 |
| <code>tests/integrationtests/du_high/test_utils/du_high_worker_manager.cpp</code> | `tests/integrationtests/du_high/test_utils/du_high_worker_manager.cpp` | exact | yes | yes | 4 |
| <code>tests/integrationtests/du_high/test_utils/du_high_worker_manager.h</code> | `tests/integrationtests/du_high/test_utils/du_high_worker_manager.h` | exact | yes | yes | 4 |
| <code>tests/integrationtests/du_high/test_utils/typeii_csi_report_packer.cpp</code> | `tests/integrationtests/du_high/test_utils/typeii_csi_report_packer.cpp` | exact | yes | yes | 4 |
| <code>tests/integrationtests/du_high/test_utils/typeii_csi_report_packer.h</code> | `tests/integrationtests/du_high/test_utils/typeii_csi_report_packer.h` | exact | yes | yes | 4 |
| <code>tests/integrationtests/du_high/test_utils/typeii_ue_capabilities.cpp</code> | `tests/integrationtests/du_high/test_utils/typeii_ue_capabilities.cpp` | exact | yes | yes | 4 |
| <code>tests/integrationtests/du_high/test_utils/typeii_ue_capabilities.h</code> | `tests/integrationtests/du_high/test_utils/typeii_ue_capabilities.h` | exact | yes | yes | 4 |
| <code>tests/integrationtests/du_high/typeii_csi_test.cpp</code> | `tests/integrationtests/du_high/typeii_csi_test.cpp` | exact | yes | yes | 4 |
| <code>tests/integrationtests/du_high_cu</code> | `tests/integrationtests/du_high_cu` | exact | yes | yes | 4 |
| <code>tests/integrationtests/du_high_cu/</code> | `tests/integrationtests/du_high_cu` | exact | yes | yes | 12 |
| <code>tests/integrationtests/du_high_cu/*</code> | `tests/integrationtests/du_high_cu/CMakeLists.txt`<br>`tests/integrationtests/du_high_cu/cu_du_test.cpp`<br>`tests/integrationtests/du_high_cu/cu_multi_du_test.cpp`<br>`tests/integrationtests/du_high_cu/du_high_cu_test_simulator.cpp`<br>`tests/integrationtests/du_high_cu/du_high_cu_test_simulator.h` | resolved pattern | match | match | 12 |
| <code>tests/integrationtests/du_high_cu/CMakeLists.txt</code> | `tests/integrationtests/du_high_cu/CMakeLists.txt` | exact | yes | yes | 4 |
| <code>tests/integrationtests/du_high_cu/cu_du_test.cpp</code> | `tests/integrationtests/du_high_cu/cu_du_test.cpp` | exact | yes | yes | 4 |
| <code>tests/integrationtests/du_high_cu/cu_multi_du_test.cpp</code> | `tests/integrationtests/du_high_cu/cu_multi_du_test.cpp` | exact | yes | yes | 4, 13 |
| <code>tests/integrationtests/du_high_cu/du_high_cu_test_simulator.*</code> | `tests/integrationtests/du_high_cu/du_high_cu_test_simulator.cpp`<br>`tests/integrationtests/du_high_cu/du_high_cu_test_simulator.h` | resolved pattern | match | match | 11, 17 |
| <code>tests/integrationtests/du_high_cu/du_high_cu_test_simulator.cpp</code> | `tests/integrationtests/du_high_cu/du_high_cu_test_simulator.cpp` | exact | yes | yes | 4 |
| <code>tests/integrationtests/du_high_cu/du_high_cu_test_simulator.h</code> | `tests/integrationtests/du_high_cu/du_high_cu_test_simulator.h` | exact | yes | yes | 4, 29, 32 |
| <code>tests/integrationtests/e2ap</code> | `tests/integrationtests/e2ap` | exact | yes | yes | 4 |
| <code>tests/integrationtests/e2ap/CMakeLists.txt</code> | `tests/integrationtests/e2ap/CMakeLists.txt` | exact | yes | yes | 4 |
| <code>tests/integrationtests/e2ap/e2ap_integration_test.cpp</code> | `tests/integrationtests/e2ap/e2ap_integration_test.cpp` | exact | yes | yes | 4 |
| <code>tests/integrationtests/ofh</code> | `tests/integrationtests/ofh` | exact | yes | yes | 4 |
| <code>tests/integrationtests/ofh/CMakeLists.txt</code> | `tests/integrationtests/ofh/CMakeLists.txt` | exact | yes | yes | 4 |
| <code>tests/integrationtests/ofh/ofh_integration_test.cpp</code> | `tests/integrationtests/ofh/ofh_integration_test.cpp` | exact | yes | yes | 4, 29 |
| <code>tests/integrationtests/ofh/ofh_integration_test_config.cpp</code> | `tests/integrationtests/ofh/ofh_integration_test_config.cpp` | exact | yes | yes | 4 |
| <code>tests/integrationtests/ofh/ofh_integration_test_config.h</code> | `tests/integrationtests/ofh/ofh_integration_test_config.h` | exact | yes | yes | 4 |
| <code>tests/integrationtests/ofh/ofh_integration_test_helpers.h</code> | `tests/integrationtests/ofh/ofh_integration_test_helpers.h` | exact | yes | yes | 4 |
| <code>tests/integrationtests/ofh/ofh_integration_test_helpers_cat_b.cpp</code> | `tests/integrationtests/ofh/ofh_integration_test_helpers_cat_b.cpp` | exact | yes | yes | 4 |
| <code>tests/integrationtests/ofh/ofh_integration_test_helpers_cat_b.h</code> | `tests/integrationtests/ofh/ofh_integration_test_helpers_cat_b.h` | exact | yes | yes | 4 |
| <code>tests/integrationtests/ofh/ofh_integration_test_non_rt_ru_factory.cpp</code> | `tests/integrationtests/ofh/ofh_integration_test_non_rt_ru_factory.cpp` | exact | yes | yes | 4 |
| <code>tests/integrationtests/ofh/ofh_integration_test_non_rt_ru_factory.h</code> | `tests/integrationtests/ofh/ofh_integration_test_non_rt_ru_factory.h` | exact | yes | yes | 4 |
| <code>tests/integrationtests/phy</code> | `tests/integrationtests/phy` | exact | yes | yes | 4 |
| <code>tests/integrationtests/phy/**</code> | `tests/integrationtests/phy` | resolved pattern | match | match | 17 |
| <code>tests/integrationtests/phy/CMakeLists.txt</code> | `tests/integrationtests/phy/CMakeLists.txt` | exact | yes | yes | 4 |
| <code>tests/integrationtests/phy/pxsch_bler_test.cpp</code> | `tests/integrationtests/phy/upper/channel_processors/pxsch_bler_test.cpp` | moved / renamed | via mapping | — | 29, 32 |
| <code>tests/integrationtests/phy/upper/CMakeLists.txt</code> | `tests/integrationtests/phy/upper/CMakeLists.txt` | exact | yes | yes | 4 |
| <code>tests/integrationtests/phy/upper/channel_processors/CMakeLists.txt</code> | `tests/integrationtests/phy/upper/channel_processors/CMakeLists.txt` | exact | yes | yes | 4 |
| <code>tests/integrationtests/phy/upper/channel_processors/pxsch_bler_test*.cpp</code> | `tests/integrationtests/phy/upper/channel_processors/pxsch_bler_test.cpp`<br>`tests/integrationtests/phy/upper/channel_processors/pxsch_bler_test_channel_emulator.cpp`<br>`tests/integrationtests/phy/upper/channel_processors/pxsch_bler_test_factories.cpp`<br>`tests/integrationtests/phy/upper/channel_processors/pxsch_bler_test_parse.cpp` | resolved pattern | match | match | 14 |
| <code>tests/integrationtests/phy/upper/channel_processors/pxsch_bler_test*.h</code> | `tests/integrationtests/phy/upper/channel_processors/pxsch_bler_test_channel_emulator.h`<br>`tests/integrationtests/phy/upper/channel_processors/pxsch_bler_test_factories.h`<br>`tests/integrationtests/phy/upper/channel_processors/pxsch_bler_test_parse.h` | resolved pattern | match | match | 14 |
| <code>tests/integrationtests/phy/upper/channel_processors/pxsch_bler_test.cpp</code> | `tests/integrationtests/phy/upper/channel_processors/pxsch_bler_test.cpp` | exact | yes | yes | 4, 14 |
| <code>tests/integrationtests/phy/upper/channel_processors/pxsch_bler_test_channel_emulator.*</code> | `tests/integrationtests/phy/upper/channel_processors/pxsch_bler_test_channel_emulator.cpp`<br>`tests/integrationtests/phy/upper/channel_processors/pxsch_bler_test_channel_emulator.h` | resolved pattern | match | match | 14 |
| <code>tests/integrationtests/phy/upper/channel_processors/pxsch_bler_test_channel_emulator.cpp</code> | `tests/integrationtests/phy/upper/channel_processors/pxsch_bler_test_channel_emulator.cpp` | exact | yes | yes | 4 |
| <code>tests/integrationtests/phy/upper/channel_processors/pxsch_bler_test_channel_emulator.h</code> | `tests/integrationtests/phy/upper/channel_processors/pxsch_bler_test_channel_emulator.h` | exact | yes | yes | 4 |
| <code>tests/integrationtests/phy/upper/channel_processors/pxsch_bler_test_factories.*</code> | `tests/integrationtests/phy/upper/channel_processors/pxsch_bler_test_factories.cpp`<br>`tests/integrationtests/phy/upper/channel_processors/pxsch_bler_test_factories.h` | resolved pattern | match | match | 14 |
| <code>tests/integrationtests/phy/upper/channel_processors/pxsch_bler_test_factories.cpp</code> | `tests/integrationtests/phy/upper/channel_processors/pxsch_bler_test_factories.cpp` | exact | yes | yes | 4 |
| <code>tests/integrationtests/phy/upper/channel_processors/pxsch_bler_test_factories.h</code> | `tests/integrationtests/phy/upper/channel_processors/pxsch_bler_test_factories.h` | exact | yes | yes | 4 |
| <code>tests/integrationtests/phy/upper/channel_processors/pxsch_bler_test_parse.cpp</code> | `tests/integrationtests/phy/upper/channel_processors/pxsch_bler_test_parse.cpp` | exact | yes | yes | 4 |
| <code>tests/integrationtests/phy/upper/channel_processors/pxsch_bler_test_parse.h</code> | `tests/integrationtests/phy/upper/channel_processors/pxsch_bler_test_parse.h` | exact | yes | yes | 4 |
| <code>tests/integrationtests/phy/upper/channel_processors/pxsch_chain_test.cpp</code> | `tests/integrationtests/phy/upper/channel_processors/pxsch_chain_test.cpp` | exact | yes | yes | 4 |
| <code>tests/integrationtests/rlc</code> | `tests/integrationtests/rlc` | exact | yes | yes | 4 |
| <code>tests/integrationtests/rlc/CMakeLists.txt</code> | `tests/integrationtests/rlc/CMakeLists.txt` | exact | yes | yes | 4 |
| <code>tests/integrationtests/rlc/rlc_stress_test.cpp</code> | `tests/integrationtests/rlc/rlc_stress_test.cpp` | exact | yes | yes | 4, 10, 29 |
| <code>tests/integrationtests/rlc/rlc_stress_test.h</code> | `tests/integrationtests/rlc/rlc_stress_test.h` | exact | yes | yes | 4 |
| <code>tests/integrationtests/rlc/rlc_stress_test_args.h</code> | `tests/integrationtests/rlc/rlc_stress_test_args.h` | exact | yes | yes | 4 |
| <code>tests/integrationtests/rlc/rlc_stress_test_f1.h</code> | `tests/integrationtests/rlc/rlc_stress_test_f1.h` | exact | yes | yes | 4 |
| <code>tests/integrationtests/rlc/rlc_stress_test_mac.cpp</code> | `tests/integrationtests/rlc/rlc_stress_test_mac.cpp` | exact | yes | yes | 4, 10 |
| <code>tests/integrationtests/rlc/rlc_stress_test_mac.h</code> | `tests/integrationtests/rlc/rlc_stress_test_mac.h` | exact | yes | yes | 4 |
| <code>tests/integrationtests/rlc/rlc_stress_test_rrc.h</code> | `tests/integrationtests/rlc/rlc_stress_test_rrc.h` | exact | yes | yes | 4 |
| <code>tests/integrationtests/rlc/rlc_stress_test_traffic.cpp</code> | `tests/integrationtests/rlc/rlc_stress_test_traffic.cpp` | exact | yes | yes | 4 |
| <code>tests/integrationtests/rlc/rlc_stress_test_traffic.h</code> | `tests/integrationtests/rlc/rlc_stress_test_traffic.h` | exact | yes | yes | 4 |
| <code>tests/integrationtests/ue/</code> | <code>tests/integrationtests/ue</code> | planned (ADR 0002) | — | — | 10, 17 |
| <code>tests/integrationtests/ue/ue_e2e_vl1_fixture.cpp</code> | <code>tests/integrationtests/ue/ue_e2e_vl1_fixture.cpp</code> | planned (ADR 0002) | — | — | 12 |
| <code>tests/integrationtests/ue/ue_e2e_vl1_fixture.h</code> | <code>tests/integrationtests/ue/ue_e2e_vl1_fixture.h</code> | planned (ADR 0002) | — | — | 12 |
| <code>tests/integrationtests/ue/ue_gnb_vl1_fixture.cpp</code> | <code>tests/integrationtests/ue/ue_gnb_vl1_fixture.cpp</code> | planned (ADR 0002) | — | — | 11 |
| <code>tests/integrationtests/ue/ue_gnb_vl1_fixture.h</code> | <code>tests/integrationtests/ue/ue_gnb_vl1_fixture.h</code> | planned (ADR 0002) | — | — | 11 |
| <code>tests/ocudu_test_requirements.h</code> | `tests/ocudu_test_requirements.h` | exact | yes | yes | 4, 17 |
| <code>tests/test_doubles/</code> | `tests/test_doubles` | exact | yes | yes | 32 |
| <code>tests/test_doubles/du</code> | `tests/test_doubles/du` | exact | yes | yes | 4 |
| <code>tests/test_doubles/du/test_du_high_worker_manager.h</code> | `tests/test_doubles/du/test_du_high_worker_manager.h` | exact | yes | yes | 4 |
| <code>tests/test_doubles/du_high</code> | `tests/test_doubles/du_high` | exact | yes | yes | 4 |
| <code>tests/test_doubles/du_high/rrm_policy_remote_command_helpers.h</code> | `tests/test_doubles/du_high/rrm_policy_remote_command_helpers.h` | exact | yes | yes | 4 |
| <code>tests/test_doubles/e1ap</code> | `tests/test_doubles/e1ap` | exact | yes | yes | 4 |
| <code>tests/test_doubles/e1ap/</code> | `tests/test_doubles/e1ap` | exact | yes | yes | 31 |
| <code>tests/test_doubles/e1ap/e1ap_cu_cp_test_messages.h</code> | `tests/test_doubles/e1ap/e1ap_cu_cp_test_messages.h` | exact | yes | yes | 4 |
| <code>tests/test_doubles/e1ap/e1ap_cu_up_test_messages.h</code> | `tests/test_doubles/e1ap/e1ap_cu_up_test_messages.h` | exact | yes | yes | 4 |
| <code>tests/test_doubles/e1ap/e1ap_test_message_validators.h</code> | `tests/test_doubles/e1ap/e1ap_test_message_validators.h` | exact | yes | yes | 4 |
| <code>tests/test_doubles/f1ap</code> | `tests/test_doubles/f1ap` | exact | yes | yes | 4 |
| <code>tests/test_doubles/f1ap/f1ap_test_message_validators.h</code> | `tests/test_doubles/f1ap/f1ap_test_message_validators.h` | exact | yes | yes | 4 |
| <code>tests/test_doubles/f1ap/f1ap_test_messages.h</code> | `tests/test_doubles/f1ap/f1ap_test_messages.h` | exact | yes | yes | 4 |
| <code>tests/test_doubles/f1ap/f1c_test_local_gateway.h</code> | `tests/test_doubles/f1ap/f1c_test_local_gateway.h` | exact | yes | yes | 4 |
| <code>tests/test_doubles/f1u</code> | `tests/test_doubles/f1u` | exact | yes | yes | 4 |
| <code>tests/test_doubles/f1u/dummy_f1u_du_gateway.h</code> | `tests/test_doubles/f1u/dummy_f1u_du_gateway.h` | exact | yes | yes | 4 |
| <code>tests/test_doubles/mac</code> | `tests/test_doubles/mac` | exact | yes | yes | 4 |
| <code>tests/test_doubles/mac/dummy_mac_metrics_notifier.h</code> | `tests/test_doubles/mac/dummy_mac_metrics_notifier.h` | exact | yes | yes | 4 |
| <code>tests/test_doubles/mac/dummy_mac_result_notifier.h</code> | `tests/test_doubles/mac/dummy_mac_result_notifier.h` | exact | yes | yes | 4, 31, 32 |
| <code>tests/test_doubles/mac/dummy_phy_cell_operation_controller.h</code> | `tests/test_doubles/mac/dummy_phy_cell_operation_controller.h` | exact | yes | yes | 4 |
| <code>tests/test_doubles/mac/mac_test_messages.*</code> | `tests/test_doubles/mac/mac_test_messages.cpp`<br>`tests/test_doubles/mac/mac_test_messages.h` | resolved pattern | match | match | 11 |
| <code>tests/test_doubles/mac/mac_test_messages.h</code> | `tests/test_doubles/mac/mac_test_messages.h` | exact | yes | yes | 4 |
| <code>tests/test_doubles/ngap</code> | `tests/test_doubles/ngap` | exact | yes | yes | 4 |
| <code>tests/test_doubles/ngap/ngap_test_message_validators.h</code> | `tests/test_doubles/ngap/ngap_test_message_validators.h` | exact | yes | yes | 4 |
| <code>tests/test_doubles/nrppa</code> | `tests/test_doubles/nrppa` | exact | yes | yes | 4 |
| <code>tests/test_doubles/nrppa/nrppa_test_message_validators.h</code> | `tests/test_doubles/nrppa/nrppa_test_message_validators.h` | exact | yes | yes | 4 |
| <code>tests/test_doubles/nrppa/nrppa_test_messages.h</code> | `tests/test_doubles/nrppa/nrppa_test_messages.h` | exact | yes | yes | 4 |
| <code>tests/test_doubles/pdcp</code> | `tests/test_doubles/pdcp` | exact | yes | yes | 4 |
| <code>tests/test_doubles/pdcp/pdcp_pdu_generator.h</code> | `tests/test_doubles/pdcp/pdcp_pdu_generator.h` | exact | yes | yes | 4, 10, 31, 32 |
| <code>tests/test_doubles/rrc</code> | `tests/test_doubles/rrc` | exact | yes | yes | 4 |
| <code>tests/test_doubles/rrc/</code> | `tests/test_doubles/rrc` | exact | yes | yes | 10 |
| <code>tests/test_doubles/rrc/redcap_ue_capability_fixture.h</code> | `tests/test_doubles/rrc/redcap_ue_capability_fixture.h` | exact | yes | yes | 4 |
| <code>tests/test_doubles/rrc/rrc_packed_test_messages.h</code> | `tests/test_doubles/rrc/rrc_packed_test_messages.h` | exact | yes | yes | 4, 11 |
| <code>tests/test_doubles/rrc/rrc_test_message_validators.h</code> | `tests/test_doubles/rrc/rrc_test_message_validators.h` | exact | yes | yes | 4 |
| <code>tests/test_doubles/rrc/rrc_test_messages.h</code> | `tests/test_doubles/rrc/rrc_test_messages.h` | exact | yes | yes | 4, 10, 31, 32 |
| <code>tests/test_doubles/scheduler</code> | `tests/test_doubles/scheduler` | exact | yes | yes | 4 |
| <code>tests/test_doubles/scheduler/cell_config_builder_profiles.h</code> | `tests/test_doubles/scheduler/cell_config_builder_profiles.h` | exact | yes | yes | 4 |
| <code>tests/test_doubles/scheduler/dummy_scheduler_ue_metric_notifier.h</code> | `tests/test_doubles/scheduler/dummy_scheduler_ue_metric_notifier.h` | exact | yes | yes | 4 |
| <code>tests/test_doubles/scheduler/sched_result_copy.h</code> | `tests/test_doubles/scheduler/sched_result_copy.h` | exact | yes | yes | 4 |
| <code>tests/test_doubles/scheduler/scheduler_config_helper.h</code> | `tests/test_doubles/scheduler/scheduler_config_helper.h` | exact | yes | yes | 4 |
| <code>tests/test_doubles/scheduler/scheduler_result_finder.h</code> | `tests/test_doubles/scheduler/scheduler_result_finder.h` | exact | yes | yes | 4 |
| <code>tests/test_doubles/scheduler/scheduler_test_message_validators.h</code> | `tests/test_doubles/scheduler/scheduler_test_message_validators.h` | exact | yes | yes | 4 |
| <code>tests/test_doubles/scheduler/trace/test_messages.h</code> | `tests/test_doubles/scheduler/trace/test_messages.h` | exact | yes | yes | 4 |
| <code>tests/test_doubles/security</code> | `tests/test_doubles/security` | exact | yes | yes | 4 |
| <code>tests/test_doubles/security/security_test_keys.h</code> | `tests/test_doubles/security/security_test_keys.h` | exact | yes | yes | 4, 10, 31, 32, 34 |
| <code>tests/test_doubles/ue/</code> | `tests/test_doubles/ue` | already created | — | — | 17 |
| <code>tests/test_doubles/ue/fake_amf.cpp</code> | <code>tests/test_doubles/ue/fake_amf.cpp</code> | planned (ADR 0002) | — | — | 12 |
| <code>tests/test_doubles/ue/fake_amf.h</code> | <code>tests/test_doubles/ue/fake_amf.h</code> | planned (ADR 0002) | — | — | 12 |
| <code>tests/test_doubles/ue/fake_ue_l1.h</code> | <code>tests/test_doubles/ue/fake_ue_l1.h</code> | planned (ADR 0002) | — | — | 11 |
| <code>tests/test_doubles/ue/phy/gnb_phy_peer.h</code> | <code>tests/test_doubles/ue/phy/gnb_phy_peer.h</code> | planned (ADR 0002) | — | — | 14 |
| <code>tests/test_doubles/ue/ue_nas_test_harness.h</code> | <code>tests/test_doubles/ue/ue_nas_test_harness.h</code> | planned (ADR 0002) | — | — | 12 |
| <code>tests/test_doubles/ue/ue_test_fixture.h</code> | `tests/test_doubles/ue/ue_test_fixture.h` | already created | — | — | 17 |
| <code>tests/test_doubles/ue/ue_virtual_slot_fixture.h</code> | <code>tests/test_doubles/ue/ue_virtual_slot_fixture.h</code> | planned (ADR 0002) | — | — | 11 |
| <code>tests/test_doubles/utils</code> | `tests/test_doubles/utils` | exact | yes | yes | 4, 17 |
| <code>tests/test_doubles/utils/compare_sequences.h</code> | `tests/unittests/support/compare_sequences.h` | moved / renamed | via mapping | yes | 4 |
| <code>tests/test_doubles/utils/task_executor_test_doubles.h</code> | `tests/unittests/support/task_executor_test_doubles.h` | moved / renamed | via mapping | yes | 4 |
| <code>tests/test_doubles/utils/test_rng.h</code> | `tests/test_doubles/utils/test_rng.h` | exact | yes | yes | 4, 17, 31, 32 |
| <code>tests/test_doubles/utils/test_rng_seed.h</code> | `tests/test_doubles/utils/test_rng_seed.h` | exact | yes | yes | 4 |
| <code>tests/test_doubles/xnap</code> | `tests/test_doubles/xnap` | exact | yes | yes | 4 |
| <code>tests/test_doubles/xnap/xnap_test_message_validators.h</code> | `tests/test_doubles/xnap/xnap_test_message_validators.h` | exact | yes | yes | 4 |
| <code>tests/unittests/CMakeLists.txt</code> | `tests/unittests/CMakeLists.txt` | exact | yes | yes | 17 |
| <code>tests/unittests/adt</code> | `tests/unittests/adt` | exact | yes | yes | 4 |
| <code>tests/unittests/apps</code> | `tests/unittests/apps` | exact | yes | yes | 4 |
| <code>tests/unittests/apps/units/flexible_du/du_high/du_high_pdsch_res_alloc_config_test.cpp</code> | `tests/unittests/apps/units/flexible_du/du_high/du_high_pdsch_res_alloc_config_test.cpp` | exact | yes | yes | 4 |
| <code>tests/unittests/asn1</code> | `tests/unittests/asn1` | exact | yes | yes | 4 |
| <code>tests/unittests/asn1/asn1_cause_conversion_test.cpp</code> | `tests/unittests/asn1/asn1_cause_conversion_test.cpp` | exact | yes | yes | 4 |
| <code>tests/unittests/asn1/asn1_e1ap_test.cpp</code> | `tests/unittests/asn1/asn1_e1ap_test.cpp` | exact | yes | yes | 4 |
| <code>tests/unittests/asn1/asn1_e2ap_test.cpp</code> | `tests/unittests/asn1/asn1_e2ap_test.cpp` | exact | yes | yes | 4 |
| <code>tests/unittests/asn1/asn1_e2sm_test.cpp</code> | `tests/unittests/asn1/asn1_e2sm_test.cpp` | exact | yes | yes | 4 |
| <code>tests/unittests/asn1/asn1_f1ap_test.cpp</code> | `tests/unittests/asn1/asn1_f1ap_test.cpp` | exact | yes | yes | 4 |
| <code>tests/unittests/asn1/asn1_ngap_test.cpp</code> | `tests/unittests/asn1/asn1_ngap_test.cpp` | exact | yes | yes | 4 |
| <code>tests/unittests/asn1/asn1_test_utils.h</code> | `tests/unittests/asn1/asn1_test_utils.h` | exact | yes | yes | 4 |
| <code>tests/unittests/cu_cp</code> | `tests/unittests/cu_cp` | exact | yes | yes | 4 |
| <code>tests/unittests/cu_cp/amf_selector_test.cpp</code> | `tests/unittests/cu_cp/amf_selector_test.cpp` | exact | yes | yes | 4 |
| <code>tests/unittests/cu_cp/cell_meas_manager/cell_meas_manager_test.cpp</code> | `tests/unittests/cu_cp/cell_meas_manager/cell_meas_manager_test.cpp` | exact | yes | yes | 4 |
| <code>tests/unittests/cu_cp/cell_meas_manager/cell_meas_manager_test_helpers.cpp</code> | `tests/unittests/cu_cp/cell_meas_manager/cell_meas_manager_test_helpers.cpp` | exact | yes | yes | 4 |
| <code>tests/unittests/cu_cp/cell_meas_manager/cell_meas_manager_test_helpers.h</code> | `tests/unittests/cu_cp/cell_meas_manager/cell_meas_manager_test_helpers.h` | exact | yes | yes | 4 |
| <code>tests/unittests/cu_cp/cu_cp_amf_pooling_test.cpp</code> | `tests/unittests/cu_cp/cu_cp_amf_pooling_test.cpp` | exact | yes | yes | 4 |
| <code>tests/unittests/cu_cp/cu_cp_cell_command_handler_test.cpp</code> | `tests/unittests/cu_cp/cu_cp_cell_command_handler_test.cpp` | exact | yes | yes | 4 |
| <code>tests/unittests/cu_cp/cu_cp_config_test.cpp</code> | `tests/unittests/cu_cp/cu_cp_config_test.cpp` | exact | yes | yes | 4 |
| <code>tests/unittests/cu_cp/cu_cp_inter_cu_ng_handover_test.cpp</code> | `tests/unittests/cu_cp/cu_cp_inter_cu_ng_handover_test.cpp` | exact | yes | yes | 13 |
| <code>tests/unittests/cu_cp/cu_cp_inter_cu_xn_handover_test.cpp</code> | `tests/unittests/cu_cp/cu_cp_inter_cu_xn_handover_test.cpp` | exact | yes | yes | 13 |
| <code>tests/unittests/cu_cp/cu_cp_inter_du_handover_test.cpp</code> | `tests/unittests/cu_cp/cu_cp_inter_du_handover_test.cpp` | exact | yes | yes | 13 |
| <code>tests/unittests/cu_cp/cu_cp_test_environment.*</code> | `tests/unittests/cu_cp/cu_cp_test_environment.cpp`<br>`tests/unittests/cu_cp/cu_cp_test_environment.h` | resolved pattern | match | match | 12 |
| <code>tests/unittests/cu_cp/cu_cp_test_environment.h</code> | `tests/unittests/cu_cp/cu_cp_test_environment.h` | exact | yes | yes | 4 |
| <code>tests/unittests/cu_cp/cu_cp_test_messages.*</code> | `tests/unittests/cu_cp/cu_cp_test_messages.cpp`<br>`tests/unittests/cu_cp/cu_cp_test_messages.h` | resolved pattern | match | match | 12 |
| <code>tests/unittests/cu_cp/cu_cp_test_messages.h</code> | `tests/unittests/cu_cp/cu_cp_test_messages.h` | exact | yes | yes | 4 |
| <code>tests/unittests/cu_cp/cu_up_processor/cu_up_processor_test_helpers.h</code> | `tests/unittests/cu_cp/cu_up_processor/cu_up_processor_test_helpers.h` | exact | yes | yes | 4 |
| <code>tests/unittests/cu_cp/test_doubles/mock_amf.*</code> | `tests/unittests/cu_cp/test_doubles/mock_amf.cpp`<br>`tests/unittests/cu_cp/test_doubles/mock_amf.h` | resolved pattern | match | match | 11, 12, 17 |
| <code>tests/unittests/cu_cp/test_doubles/mock_cu_up.*</code> | `tests/unittests/cu_cp/test_doubles/mock_cu_up.cpp`<br>`tests/unittests/cu_cp/test_doubles/mock_cu_up.h` | resolved pattern | match | match | 12 |
| <code>tests/unittests/cu_up</code> | `tests/unittests/cu_up` | exact | yes | yes | 4 |
| <code>tests/unittests/cu_up/*</code> | `tests/unittests/cu_up` | resolved pattern | match | match | 12 |
| <code>tests/unittests/cu_up/cu_up_test.cpp</code> | `tests/unittests/cu_up/cu_up_test.cpp` | exact | yes | yes | 4 |
| <code>tests/unittests/cu_up/cu_up_test_helpers.h</code> | `tests/unittests/cu_up/cu_up_test_helpers.h` | exact | yes | yes | 4, 12 |
| <code>tests/unittests/cu_up/ngu_session_manager_test.cpp</code> | `tests/unittests/cu_up/ngu_session_manager_test.cpp` | exact | yes | yes | 4 |
| <code>tests/unittests/cu_up/ngu_session_manager_test.h</code> | `tests/unittests/cu_up/ngu_session_manager_test.h` | exact | yes | yes | 4 |
| <code>tests/unittests/cu_up/pdu_session_manager_test.cpp</code> | `tests/unittests/cu_up/pdu_session_manager_test.cpp` | exact | yes | yes | 4 |
| <code>tests/unittests/cu_up/pdu_session_manager_test.h</code> | `tests/unittests/cu_up/pdu_session_manager_test.h` | exact | yes | yes | 4 |
| <code>tests/unittests/cu_up/procedures/cu_up_bearer_context_modification_routine_test.cpp</code> | `tests/unittests/cu_up/procedures/cu_up_bearer_context_modification_routine_test.cpp` | exact | yes | yes | 4 |
| <code>tests/unittests/cu_up/ue_manager_test.cpp</code> | `tests/unittests/cu_up/ue_manager_test.cpp` | exact | yes | yes | 4 |
| <code>tests/unittests/du_high</code> | `tests/unittests/du_high` | exact | yes | yes | 4 |
| <code>tests/unittests/du_high/du_high_clock_controller_test.cpp</code> | `tests/unittests/du_high/du_high_clock_controller_test.cpp` | exact | yes | yes | 4 |
| <code>tests/unittests/du_high/f1ap_ref_time_provider_adapter_test.cpp</code> | `tests/unittests/du_high/f1ap_ref_time_provider_adapter_test.cpp` | exact | yes | yes | 4 |
| <code>tests/unittests/du_manager/du_pdsch_res_alloc_resource_manager_test.cpp</code> | `tests/unittests/du_manager/du_pdsch_res_alloc_resource_manager_test.cpp` | exact | yes | yes | 4 |
| <code>tests/unittests/e1ap</code> | `tests/unittests/e1ap` | exact | yes | yes | 4 |
| <code>tests/unittests/f1ap</code> | `tests/unittests/f1ap` | exact | yes | yes | 4 |
| <code>tests/unittests/f1u</code> | `tests/unittests/f1u` | exact | yes | yes | 4 |
| <code>tests/unittests/fapi</code> | `tests/unittests/fapi` | exact | yes | yes | 4 |
| <code>tests/unittests/fapi/</code> | `tests/unittests/fapi` | exact | yes | yes | 11 |
| <code>tests/unittests/fapi/common/builders/error_indication_test.cpp</code> | `tests/unittests/fapi/common/builders/error_indication_test.cpp` | exact | yes | yes | 4 |
| <code>tests/unittests/fapi/fapi_power_unit_test.cpp</code> | `tests/unittests/fapi/fapi_power_unit_test.cpp` | exact | yes | yes | 4 |
| <code>tests/unittests/fapi/p7/builders/crc_indication_test.cpp</code> | `tests/unittests/fapi/p7/builders/crc_indication_test.cpp` | exact | yes | yes | 4 |
| <code>tests/unittests/fapi/p7/builders/dl_csi_pdu_test.cpp</code> | `tests/unittests/fapi/p7/builders/dl_csi_pdu_test.cpp` | exact | yes | yes | 4 |
| <code>tests/unittests/fapi/p7/builders/dl_pdcch_pdu_test.cpp</code> | `tests/unittests/fapi/p7/builders/dl_pdcch_pdu_test.cpp` | exact | yes | yes | 4 |
| <code>tests/unittests/fapi/p7/builders/dl_pdsch_pdu_test.cpp</code> | `tests/unittests/fapi/p7/builders/dl_pdsch_pdu_test.cpp` | exact | yes | yes | 4 |
| <code>tests/unittests/fapi_adaptor</code> | `tests/unittests/fapi_adaptor` | exact | yes | yes | 4 |
| <code>tests/unittests/gateways</code> | `tests/unittests/gateways` | exact | yes | yes | 4 |
| <code>tests/unittests/gtpu</code> | `tests/unittests/gtpu` | exact | yes | yes | 4 |
| <code>tests/unittests/gtpu/gtpu_test_allocator.cpp</code> | `tests/unittests/gtpu/gtpu_test_allocator.cpp` | exact | yes | yes | 4 |
| <code>tests/unittests/mac</code> | `tests/unittests/mac` | exact | yes | yes | 4 |
| <code>tests/unittests/mac/cell_dl_harq_buffer_pool_test.cpp</code> | `tests/unittests/mac/cell_dl_harq_buffer_pool_test.cpp` | exact | yes | yes | 4 |
| <code>tests/unittests/mac/cg_dtx_detector_test.cpp</code> | — | missing | — | yes<br><code>tests/unittests/mac/cg_dtx_detector_test.cpp</code> | 4 |
| <code>tests/unittests/mac/dl_sch_pdu_assembler_test.cpp</code> | `tests/unittests/mac/dl_sch_pdu_assembler_test.cpp` | exact | yes | yes | 4, 11 |
| <code>tests/unittests/mac/mac_cell_pcap_writer_test.cpp</code> | `tests/unittests/mac/mac_cell_pcap_writer_test.cpp` | exact | yes | yes | 4 |
| <code>tests/unittests/mac/mac_cell_processor_test.cpp</code> | `tests/unittests/mac/mac_cell_processor_test.cpp` | exact | yes | yes | 4 |
| <code>tests/unittests/mac/mac_config_helpers_test.cpp</code> | `tests/unittests/mac/mac_config_helpers_test.cpp` | exact | yes | yes | 4 |
| <code>tests/unittests/mac/mac_ctrl_test_dummies.h</code> | `tests/unittests/mac/mac_ctrl_test_dummies.h` | exact | yes | yes | 4 |
| <code>tests/unittests/mac/mac_metrics_test.cpp</code> | `tests/unittests/mac/mac_metrics_test.cpp` | exact | yes | yes | 4 |
| <code>tests/unittests/mac/mac_positioning_handler_test.cpp</code> | `tests/unittests/mac/mac_positioning_handler_test.cpp` | exact | yes | yes | 4 |
| <code>tests/unittests/mac/mac_rlf_detector_test.cpp</code> | `tests/unittests/mac/mac_rlf_detector_test.cpp` | exact | yes | yes | 4 |
| <code>tests/unittests/mac/mac_test_helpers.h</code> | `tests/unittests/mac/mac_test_helpers.h` | exact | yes | yes | 4 |
| <code>tests/unittests/mac/mac_ul_pdu_test.cpp</code> | `tests/unittests/mac/mac_ul_pdu_test.cpp` | exact | yes | yes | 11 |
| <code>tests/unittests/mac/si_test_helpers.h</code> | `tests/unittests/mac/si_test_helpers.h` | exact | yes | yes | 4 |
| <code>tests/unittests/ngap</code> | `tests/unittests/ngap` | exact | yes | yes | 4 |
| <code>tests/unittests/ngap/ngap_handover_test.cpp</code> | `tests/unittests/ngap/ngap_handover_test.cpp` | exact | yes | yes | 13 |
| <code>tests/unittests/ngap/ngap_path_switch_procedure_test.cpp</code> | `tests/unittests/ngap/ngap_path_switch_procedure_test.cpp` | exact | yes | yes | 13 |
| <code>tests/unittests/ngap/ngap_test_messages.*</code> | `tests/unittests/ngap/ngap_test_messages.cpp`<br>`tests/unittests/ngap/ngap_test_messages.h` | resolved pattern | match | match | 12 |
| <code>tests/unittests/ngap/ngap_test_messages.h</code> | `tests/unittests/ngap/ngap_test_messages.h` | exact | yes | yes | 4 |
| <code>tests/unittests/nrppa</code> | `tests/unittests/nrppa` | exact | yes | yes | 4 |
| <code>tests/unittests/nru</code> | `tests/unittests/nru` | exact | yes | yes | 4 |
| <code>tests/unittests/ntn</code> | `tests/unittests/ntn` | exact | yes | yes | 4 |
| <code>tests/unittests/ofh</code> | `tests/unittests/ofh` | exact | yes | yes | 4 |
| <code>tests/unittests/pcap</code> | `tests/unittests/pcap` | exact | yes | yes | 4 |
| <code>tests/unittests/pdcp</code> | `tests/unittests/pdcp` | exact | yes | yes | 4, 10 |
| <code>tests/unittests/pdcp/</code> | `tests/unittests/pdcp` | exact | yes | yes | 32 |
| <code>tests/unittests/pdcp/CMakeLists.txt</code> | `tests/unittests/pdcp/CMakeLists.txt` | exact | yes | yes | 17 |
| <code>tests/unittests/pdcp/pdcp_gen_helper.cpp</code> | `tests/unittests/pdcp/pdcp_gen_helper.cpp` | exact | yes | yes | 4 |
| <code>tests/unittests/pdcp/pdcp_rohc_test_helpers.h</code> | `tests/unittests/pdcp/pdcp_rohc_test_helpers.h` | exact | yes | yes | 4 |
| <code>tests/unittests/pdcp/pdcp_rx_metrics_test.cpp</code> | `tests/unittests/pdcp/pdcp_rx_metrics_test.cpp` | exact | yes | yes | 4 |
| <code>tests/unittests/pdcp/pdcp_rx_metrics_test.h</code> | `tests/unittests/pdcp/pdcp_rx_metrics_test.h` | exact | yes | yes | 4 |
| <code>tests/unittests/pdcp/pdcp_rx_reestablish_test.cpp</code> | `tests/unittests/pdcp/pdcp_rx_reestablish_test.cpp` | exact | yes | yes | 4 |
| <code>tests/unittests/pdcp/pdcp_rx_reestablish_test.h</code> | `tests/unittests/pdcp/pdcp_rx_reestablish_test.h` | exact | yes | yes | 4 |
| <code>tests/unittests/pdcp/pdcp_rx_status_report_test.cpp</code> | `tests/unittests/pdcp/pdcp_rx_status_report_test.cpp` | exact | yes | yes | 4 |
| <code>tests/unittests/pdcp/pdcp_rx_status_report_test.h</code> | `tests/unittests/pdcp/pdcp_rx_status_report_test.h` | exact | yes | yes | 4 |
| <code>tests/unittests/pdcp/pdcp_rx_stop_test.cpp</code> | `tests/unittests/pdcp/pdcp_rx_stop_test.cpp` | exact | yes | yes | 4 |
| <code>tests/unittests/pdcp/pdcp_rx_suspend_test.cpp</code> | `tests/unittests/pdcp/pdcp_rx_suspend_test.cpp` | exact | yes | yes | 4 |
| <code>tests/unittests/pdcp/pdcp_rx_test_helpers.h</code> | `tests/unittests/pdcp/pdcp_rx_test_helpers.h` | exact | yes | yes | 4, 10, 32 |
| <code>tests/unittests/phase0/ue_gnb_pdcp_rlc_loopback_test.cpp</code> | Placement to be decided in [#24](https://github.com/FregataOrg/ocudu-ue/issues/24) | outside ADR 0002 | — | — | 34 |
| <code>tests/unittests/phase1/ue_mac_rrc_virtual_slot_test.cpp</code> | <code>tests/unittests/ue/mac</code> | superseded by ADR 0002 | — | — | 34 |
| <code>tests/unittests/phy</code> | `tests/unittests/phy` | exact | yes | yes | 4, 17 |
| <code>tests/unittests/phy/**</code> | `tests/unittests/phy` | resolved pattern | match | match | 17 |
| <code>tests/unittests/phy/generic_functions/CMakeLists.txt</code> | `tests/unittests/phy/generic_functions/CMakeLists.txt` | exact | yes | yes | 4 |
| <code>tests/unittests/phy/generic_functions/dft_processor_hwy_test.cpp</code> | `tests/unittests/phy/generic_functions/dft_processor_hwy_test.cpp` | exact | yes | yes | 4 |
| <code>tests/unittests/phy/generic_functions/dft_processor_test.cpp</code> | `tests/unittests/phy/generic_functions/dft_processor_test.cpp` | exact | yes | yes | 4 |
| <code>tests/unittests/phy/generic_functions/dft_processor_test_doubles.h</code> | `tests/unittests/phy/generic_functions/dft_processor_test_doubles.h` | exact | yes | yes | 4 |
| <code>tests/unittests/phy/generic_functions/precoding/CMakeLists.txt</code> | `tests/unittests/phy/generic_functions/precoding/CMakeLists.txt` | exact | yes | yes | 4 |
| <code>tests/unittests/phy/generic_functions/precoding/channel_precoder_test.cpp</code> | `tests/unittests/phy/generic_functions/precoding/channel_precoder_test.cpp` | exact | yes | yes | 4 |
| <code>tests/unittests/phy/lower/CMakeLists.txt</code> | `tests/unittests/phy/lower/CMakeLists.txt` | exact | yes | yes | 4 |
| <code>tests/unittests/phy/lower/lower_phy_test.cpp</code> | `tests/unittests/phy/lower/lower_phy_test.cpp` | exact | yes | yes | 4 |
| <code>tests/unittests/phy/lower/lower_phy_test_doubles.h</code> | `tests/unittests/phy/lower/lower_phy_test_doubles.h` | exact | yes | yes | 4 |
| <code>tests/unittests/phy/lower/modulation/ofdm_demodulator_pool_unittest.cpp</code> | `tests/unittests/phy/lower/modulation/ofdm_demodulator_pool_unittest.cpp` | exact | yes | yes | 4 |
| <code>tests/unittests/phy/lower/modulation/ofdm_demodulator_test_doubles.h</code> | `tests/unittests/phy/lower/modulation/ofdm_demodulator_test_doubles.h` | exact | yes | yes | 4 |
| <code>tests/unittests/phy/lower/modulation/ofdm_demodulator_unittest.cpp</code> | `tests/unittests/phy/lower/modulation/ofdm_demodulator_unittest.cpp` | exact | yes | yes | 4 |
| <code>tests/unittests/phy/lower/modulation/ofdm_modulator_test_doubles.h</code> | `tests/unittests/phy/lower/modulation/ofdm_modulator_test_doubles.h` | exact | yes | yes | 4 |
| <code>tests/unittests/phy/lower/processors/downlink/downlink_processor_test_doubles.h</code> | `tests/unittests/phy/lower/processors/downlink/downlink_processor_test_doubles.h` | exact | yes | yes | 14, 31 |
| <code>tests/unittests/phy/upper/channel_processors/*/</code> | `tests/unittests/phy/upper/channel_processors` | resolved pattern | match | match | 14 |
| <code>tests/unittests/phy/upper/channel_processors/pdcch/pdcch_processor_unittest.cpp</code> | `tests/unittests/phy/upper/channel_processors/pdcch/pdcch_processor_unittest.cpp` | exact | yes | yes | 4 |
| <code>tests/unittests/phy/upper/channel_processors/pdsch/pdsch_codeword_interleaver_test.cpp</code> | — | missing | — | yes<br><code>tests/unittests/phy/upper/channel_processors/pdsch/pdsch_codeword_interleaver_test.cpp</code> | 4 |
| <code>tests/unittests/phy/upper/channel_processors/prach/</code> | `tests/unittests/phy/upper/channel_processors/prach` | exact | yes | yes | 15 |
| <code>tests/unittests/phy/upper/channel_processors/pusch/pusch_processor_unittest.cpp</code> | `tests/unittests/phy/upper/channel_processors/pusch/pusch_processor_unittest.cpp` | exact | yes | yes | 4 |
| <code>tests/unittests/phy/upper/channel_processors/ssb/ssb_processor_unittest.cpp</code> | `tests/unittests/phy/upper/channel_processors/ssb/ssb_processor_unittest.cpp` | exact | yes | yes | 4 |
| <code>tests/unittests/psup</code> | `tests/unittests/psup` | exact | yes | yes | 4 |
| <code>tests/unittests/radio/realtime_loopback/radio_realtime_loopback_test.cpp</code> | `tests/unittests/radio/realtime_loopback/radio_realtime_loopback_test.cpp` | exact | yes | yes | 4 |
| <code>tests/unittests/radio/realtime_loopback/radio_realtime_loopback_validator_test.cpp</code> | `tests/unittests/radio/realtime_loopback/radio_realtime_loopback_validator_test.cpp` | exact | yes | yes | 4 |
| <code>tests/unittests/ran</code> | `tests/unittests/ran` | exact | yes | yes | 4 |
| <code>tests/unittests/ran/resource_allocation/resource_allocation_frequency_test.cpp</code> | `tests/unittests/ran/resource_allocation/resource_allocation_frequency_test.cpp` | exact | yes | yes | 4 |
| <code>tests/unittests/rlc</code> | `tests/unittests/rlc` | exact | yes | yes | 4 |
| <code>tests/unittests/rlc/</code> | `tests/unittests/rlc` | exact | yes | yes | 32 |
| <code>tests/unittests/rlc/rlc_am_pdu_test.cpp</code> | `tests/unittests/rlc/rlc_am_pdu_test.cpp` | exact | yes | yes | 4 |
| <code>tests/unittests/rlc/rlc_bearer_metrics_collector_test.cpp</code> | `tests/unittests/rlc/rlc_bearer_metrics_collector_test.cpp` | exact | yes | yes | 4 |
| <code>tests/unittests/rlc/rlc_retx_queue_test.cpp</code> | `tests/unittests/rlc/rlc_retx_queue_test.cpp` | exact | yes | yes | 4 |
| <code>tests/unittests/rlc/rlc_rx_am_test.cpp</code> | `tests/unittests/rlc/rlc_rx_am_test.cpp` | exact | yes | yes | 4, 10, 32 |
| <code>tests/unittests/rlc/rlc_rx_tm_test.cpp</code> | `tests/unittests/rlc/rlc_rx_tm_test.cpp` | exact | yes | yes | 4 |
| <code>tests/unittests/rlc/rlc_sdu_queue_lockfree_test.cpp</code> | `tests/unittests/rlc/rlc_sdu_queue_lockfree_test.cpp` | exact | yes | yes | 4 |
| <code>tests/unittests/rlc/rlc_tx_am_test.cpp</code> | `tests/unittests/rlc/rlc_tx_am_test.cpp` | exact | yes | yes | 4 |
| <code>tests/unittests/rlc/rlc_tx_metrics_test.h</code> | `tests/unittests/rlc/rlc_tx_metrics_test.h` | exact | yes | yes | 4 |
| <code>tests/unittests/rlc/rlc_tx_tm_test.cpp</code> | `tests/unittests/rlc/rlc_tx_tm_test.cpp` | exact | yes | yes | 4 |
| <code>tests/unittests/rlc/rlc_um_test.cpp</code> | `tests/unittests/rlc/rlc_um_test.cpp` | exact | yes | yes | 4 |
| <code>tests/unittests/rrc</code> | `tests/unittests/rrc` | exact | yes | yes | 4 |
| <code>tests/unittests/rrc/rrc_asn1_helpers_test.cpp</code> | `tests/unittests/rrc/rrc_asn1_helpers_test.cpp` | exact | yes | yes | 4 |
| <code>tests/unittests/rrc/rrc_cond_trigger_asn1_test.cpp</code> | `tests/unittests/rrc/rrc_cond_trigger_asn1_test.cpp` | exact | yes | yes | 4 |
| <code>tests/unittests/rrc/rrc_du_metrics_aggregator_test.cpp</code> | `tests/unittests/rrc/rrc_du_metrics_aggregator_test.cpp` | exact | yes | yes | 4 |
| <code>tests/unittests/rrc/rrc_du_ref_time_r16_test.cpp</code> | `tests/unittests/rrc/rrc_du_ref_time_r16_test.cpp` | exact | yes | yes | 4 |
| <code>tests/unittests/rrc/rrc_du_ssb_arfcn_test.cpp</code> | `tests/unittests/rrc/rrc_du_ssb_arfcn_test.cpp` | exact | yes | yes | 4 |
| <code>tests/unittests/rrc/rrc_ntn_meas_asn1_test.cpp</code> | `tests/unittests/rrc/rrc_ntn_meas_asn1_test.cpp` | exact | yes | yes | 4 |
| <code>tests/unittests/rrc/rrc_ue_meas_report_test.cpp</code> | `tests/unittests/rrc/rrc_ue_meas_report_test.cpp` | exact | yes | yes | 13 |
| <code>tests/unittests/rrc/rrc_ue_test_helpers.h</code> | `tests/unittests/rrc/rrc_ue_test_helpers.h` | exact | yes | yes | 4 |
| <code>tests/unittests/rrc/rrc_ue_test_messages.h</code> | `tests/unittests/rrc/rrc_ue_test_messages.h` | exact | yes | yes | 4 |
| <code>tests/unittests/rrc/test_helpers.h</code> | `tests/unittests/rrc/test_helpers.h` | exact | yes | yes | 4 |
| <code>tests/unittests/scheduler</code> | `tests/unittests/scheduler` | exact | yes | yes | 4 |
| <code>tests/unittests/scheduler/pdcch/pdcch_resource_allocator_test.cpp</code> | `tests/unittests/scheduler/pdcch/pdcch_resource_allocator_test.cpp` | exact | yes | yes | 4 |
| <code>tests/unittests/scheduler/srs_scheduling/srs_allocator_test.cpp</code> | `tests/unittests/scheduler/srs_scheduling/srs_allocator_test.cpp` | exact | yes | yes | 4 |
| <code>tests/unittests/scheduler/support/pdsch/pdsch_default_time_allocation_test.cpp</code> | `tests/unittests/scheduler/support/pdsch/pdsch_default_time_allocation_test.cpp` | exact | yes | yes | 4 |
| <code>tests/unittests/scheduler/support/pusch/pusch_default_time_allocation_test.cpp</code> | `tests/unittests/scheduler/support/pusch/pusch_default_time_allocation_test.cpp` | exact | yes | yes | 4 |
| <code>tests/unittests/scheduler/trace/roundtrip/dl_paging_allocation.h</code> | `tests/unittests/scheduler/trace/roundtrip/dl_paging_allocation.h` | exact | yes | yes | 4 |
| <code>tests/unittests/scheduler/uci_and_pucch/pucch_alloc_base_tester.h</code> | `tests/unittests/scheduler/uci_and_pucch/pucch_alloc_base_tester.h` | exact | yes | yes | 4 |
| <code>tests/unittests/scheduler/uci_and_pucch/pucch_alloc_common_harq_test.cpp</code> | `tests/unittests/scheduler/uci_and_pucch/pucch_alloc_common_harq_test.cpp` | exact | yes | yes | 4 |
| <code>tests/unittests/scheduler/uci_and_pucch/pucch_alloc_ded_resources_test.cpp</code> | `tests/unittests/scheduler/uci_and_pucch/pucch_alloc_ded_resources_test.cpp` | exact | yes | yes | 4 |
| <code>tests/unittests/scheduler/uci_and_pucch/pucch_alloc_format_0_test.cpp</code> | `tests/unittests/scheduler/uci_and_pucch/pucch_alloc_format_0_test.cpp` | exact | yes | yes | 4 |
| <code>tests/unittests/scheduler/uci_and_pucch/pucch_alloc_harq_sr_csi_test.cpp</code> | `tests/unittests/scheduler/uci_and_pucch/pucch_alloc_harq_sr_csi_test.cpp` | exact | yes | yes | 4 |
| <code>tests/unittests/scheduler/uci_and_pucch/pucch_alloc_repetition_test.cpp</code> | `tests/unittests/scheduler/uci_and_pucch/pucch_alloc_repetition_test.cpp` | exact | yes | yes | 4 |
| <code>tests/unittests/scheduler/uci_and_pucch/uci_allocator_test.cpp</code> | `tests/unittests/scheduler/uci_and_pucch/uci_allocator_test.cpp` | exact | yes | yes | 4 |
| <code>tests/unittests/scheduler/ue_scheduling/ue_grid_allocator_test.cpp</code> | `tests/unittests/scheduler/ue_scheduling/ue_grid_allocator_test.cpp` | exact | yes | yes | 4 |
| <code>tests/unittests/sdap</code> | `tests/unittests/sdap` | exact | yes | yes | 4 |
| <code>tests/unittests/sdap/sdap_rx_test.cpp</code> | `tests/unittests/sdap/sdap_rx_test.cpp` | exact | yes | yes | 4 |
| <code>tests/unittests/sdap/sdap_test.cpp</code> | `tests/unittests/sdap/sdap_test.cpp` | exact | yes | yes | 4 |
| <code>tests/unittests/sdap/sdap_test.h</code> | `tests/unittests/sdap/sdap_test.h` | exact | yes | yes | 4 |
| <code>tests/unittests/sdap/sdap_tx_test.cpp</code> | `tests/unittests/sdap/sdap_tx_test.cpp` | exact | yes | yes | 4 |
| <code>tests/unittests/security</code> | `tests/unittests/security` | exact | yes | yes | 4 |
| <code>tests/unittests/security/ciphering_engine_test.cpp</code> | `tests/unittests/security/ciphering_engine_test.cpp` | exact | yes | yes | 4 |
| <code>tests/unittests/security/integrity_engine_test.cpp</code> | `tests/unittests/security/integrity_engine_test.cpp` | exact | yes | yes | 4 |
| <code>tests/unittests/security/k_gnb_star_gen_helper.cpp</code> | `tests/unittests/security/k_gnb_star_gen_helper.cpp` | exact | yes | yes | 4, 11, 13 |
| <code>tests/unittests/security/nea*_test_set.h</code> | `tests/unittests/security/nea1_test_set.h`<br>`tests/unittests/security/nea2_test_set.h`<br>`tests/unittests/security/nea3_test_set.h`<br>`tests/unittests/security/nea_test_set.h` | resolved pattern | match | match | 10 |
| <code>tests/unittests/security/nea1_test_set.h</code> | `tests/unittests/security/nea1_test_set.h` | exact | yes | yes | 4 |
| <code>tests/unittests/security/nea2_test_set.h</code> | `tests/unittests/security/nea2_test_set.h` | exact | yes | yes | 4 |
| <code>tests/unittests/security/nea3_test_set.h</code> | `tests/unittests/security/nea3_test_set.h` | exact | yes | yes | 4 |
| <code>tests/unittests/security/nea_test_set.h</code> | `tests/unittests/security/nea_test_set.h` | exact | yes | yes | 4 |
| <code>tests/unittests/security/security_test.cpp</code> | `tests/unittests/security/security_test.cpp` | exact | yes | yes | 4 |
| <code>tests/unittests/support</code> | `tests/unittests/support` | exact | yes | yes | 4 |
| <code>tests/unittests/support/complex_normal_random_test.cpp</code> | `tests/unittests/support/complex_normal_random_test.cpp` | exact | yes | yes | 14 |
| <code>tests/unittests/support/task_executor_test_doubles.h</code> | `tests/unittests/support/task_executor_test_doubles.h` | exact | yes | — | 17 |
| <code>tests/unittests/ue/</code> | `tests/unittests/ue` | already created | — | — | 17 |
| <code>tests/unittests/ue/&lt;area&gt;/</code> | <code>tests/unittests/ue/&lt;area&gt;</code> | planned (ADR 0002) | — | — | 17 |
| <code>tests/unittests/ue/CMakeLists.txt</code> | `tests/unittests/ue/CMakeLists.txt` | already created | — | — | 17 |
| <code>tests/unittests/ue/loopback/ue_gnb_loopback_fixture.h</code> | Placement to be decided in [#24](https://github.com/FregataOrg/ocudu-ue/issues/24) | outside ADR 0002 | — | — | 10 |
| <code>tests/unittests/ue/loopback/ue_gnb_loopback_security_test.cpp</code> | Placement to be decided in [#24](https://github.com/FregataOrg/ocudu-ue/issues/24) | outside ADR 0002 | — | — | 10 |
| <code>tests/unittests/ue/security/tools/</code> | <code>tests/unittests/ue/security/tools</code> | planned (ADR 0002) | — | — | 12 |
| <code>tests/unittests/ue/stack/</code> | `tests/unittests/ue/stack` | already created | — | — | 10 |
| <code>tests/unittests/xnap</code> | `tests/unittests/xnap` | exact | yes | yes | 4 |
| <code>tests/unittests/xnap/xnap_handover_preparation_procedure_test.cpp</code> | `tests/unittests/xnap/xnap_handover_preparation_procedure_test.cpp` | exact | yes | yes | 13 |
| <code>tests/utils/gdb/pretty_printers/pretty_printer_slotted_vector_test.cpp</code> | `tests/utils/gdb/pretty_printers/pretty_printer_slotted_vector_test.cpp` | exact | yes | yes | 4 |
| <code>tests/utils/gdb/pretty_printers/pretty_printer_static_vector_test.cpp</code> | `tests/utils/gdb/pretty_printers/pretty_printer_static_vector_test.cpp` | exact | yes | yes | 4 |
| <code>tests/utils/ue/</code> | <code>tests/utils/ue</code> | planned (ADR 0002) | — | — | 14 |
| <code>tests/utils/ue/pyvec/</code> | <code>tests/utils/ue/pyvec</code> | planned (ADR 0002) | — | — | 14 |
| <code>tx/rx.cpp</code> | `lib/pdcp/pdcp_entity_rx.cpp`<br>`lib/pdcp/pdcp_entity_tx.cpp` | resolved shorthand | via mapping | via mapping | 23 |
| <code>tx_data_request.h</code> | `include/ocudu/fapi/p7/messages/tx_data_request.h` | resolved shorthand | via mapping | via mapping | 11, 21 |
| <code>uci_pucch_pdu_format_0_1.h</code> | `include/ocudu/fapi/p7/messages/uci_pucch_pdu_format_0_1.h` | resolved shorthand | via mapping | via mapping | 11 |
| <code>ue_cap.cpp</code> | `lib/asn1/rrc_nr/ue_cap.cpp` | resolved shorthand | via mapping | via mapping | 3 |
| <code>ue_gnb_loopback_matrix_test.cpp</code> | Placement to be decided in [#24](https://github.com/FregataOrg/ocudu-ue/issues/24) | outside ADR 0002 | — | — | 10 |
| <code>ue_gnb_loopback_pdcp_timers_test.cpp</code> | Placement to be decided in [#24](https://github.com/FregataOrg/ocudu-ue/issues/24) | outside ADR 0002 | — | — | 10 |
| <code>ue_gnb_loopback_rlc_am_test.cpp</code> | Placement to be decided in [#24](https://github.com/FregataOrg/ocudu-ue/issues/24) | outside ADR 0002 | — | — | 10 |
| <code>ue_gnb_loopback_rlc_segmentation_test.cpp</code> | Placement to be decided in [#24](https://github.com/FregataOrg/ocudu-ue/issues/24) | outside ADR 0002 | — | — | 10 |
| <code>ue_gnb_loopback_rrc_test.cpp</code> | Placement to be decided in [#24](https://github.com/FregataOrg/ocudu-ue/issues/24) | outside ADR 0002 | — | — | 10 |
| <code>ue_l1_l2_interface.h</code> | <code>include/ocudu/ue/l1_l2/ue_l1_l2_interface.h</code> | planned (ADR 0002) | — | — | 5, 11 |
| <code>ue_l1_l2_interface_draft.md</code> | `docs/ue/planning/ue_l1_l2_interface_draft.md` | resolved shorthand | — | — | 1, 5, 11 |
| <code>ue_lab.yml</code> | <code>.github/workflows/ue_lab.yml</code> | planned (ADR 0002) | — | — | 16 |
| <code>ue_nightly.yml</code> | `.github/workflows/ue_nightly.yml` | resolved shorthand | — | — | 10, 12 |
| <code>ue_pr.yml</code> | `.github/workflows/ue_pr.yml` | resolved shorthand | — | — | 11, 12, 17 |
| <code>ue_rt.yml</code> | <code>.github/workflows/ue_rt.yml</code> | planned (ADR 0002) | — | — | 15 |
| <code>ue_test_fixture_test.cpp</code> | `tests/unittests/ue/support/ue_test_fixture_test.cpp` | resolved shorthand | — | — | 17 |
| <code>ue_test_harness_skeleton.md</code> | `docs/ue/planning/ue_test_harness_skeleton.md` | resolved shorthand | — | — | 1 |
| <code>ul_ccch1_msg.cpp</code> | `lib/asn1/rrc_nr/ul_ccch1_msg.cpp` | resolved shorthand | via mapping | via mapping | 3 |
| <code>ul_ccch_msg.cpp</code> | `lib/asn1/rrc_nr/ul_ccch_msg.cpp` | resolved shorthand | via mapping | via mapping | 3 |
| <code>ul_ccch_msg_ies.cpp</code> | `lib/asn1/rrc_nr/ul_ccch_msg_ies.cpp` | resolved shorthand | via mapping | via mapping | 3 |
| <code>ul_dcch_msg.cpp</code> | `lib/asn1/rrc_nr/ul_dcch_msg.cpp` | resolved shorthand | via mapping | via mapping | 3 |
| <code>ul_dcch_msg_ies.cpp</code> | `lib/asn1/rrc_nr/ul_dcch_msg_ies.cpp` | resolved shorthand | via mapping | via mapping | 3 |
| <code>ul_dci_request.h</code> | `include/ocudu/fapi/p7/messages/ul_dci_request.h` | resolved shorthand | via mapping | via mapping | 11 |
| <code>ul_pucch_pdu.h</code> | `include/ocudu/fapi/p7/messages/ul_pucch_pdu.h` | resolved shorthand | via mapping | via mapping | 11 |
| <code>ul_pusch_pdu.h</code> | `include/ocudu/fapi/p7/messages/ul_pusch_pdu.h` | resolved shorthand | via mapping | via mapping | 11 |
| <code>ul_slot_ind_context.h</code> | `lib/fapi_adaptor/phy_dummy/ul_slot_ind_context.h` | resolved shorthand | via mapping | via mapping | 11 |
| <code>ulsch_demultiplex_test_doubles.h</code> | `tests/unittests/phy/upper/channel_processors/pusch/ulsch_demultiplex_test_doubles.h` | resolved shorthand | via mapping | via mapping | 4 |
| <code>ulsch_info.h</code> | `include/ocudu/ran/pusch/ulsch_info.h` | resolved shorthand | via mapping | via mapping | 14 |
| <code>unique_rx_buffer.h</code> | `include/ocudu/phy/upper/unique_rx_buffer.h` | resolved shorthand | via mapping | via mapping | 14 |
| <code>update_issues.py</code> | `docs/ue/planning/issue_generator/update_issues.py` | resolved shorthand | — | — | 6 |
| <code>version.cmake</code> | `cmake/modules/version.cmake` | resolved shorthand | via mapping | via mapping | 17 |
| <code>xnap/</code> | `tests/test_doubles/xnap` | resolved shorthand | via mapping | via mapping | 31 |
| <code>xnap/common.cpp</code> | `lib/asn1/xnap/common.cpp` | resolved shorthand | via mapping | via mapping | 3 |
| <code>xnap/xnap.cpp</code> | `lib/asn1/xnap/xnap.cpp` | resolved shorthand | via mapping | via mapping | 3 |
| <code>xnap/xnap_ies.cpp</code> | `lib/asn1/xnap/xnap_ies.cpp` | resolved shorthand | via mapping | via mapping | 3 |
| <code>xnap/xnap_lists.cpp</code> | `lib/asn1/xnap/xnap_lists.cpp` | resolved shorthand | via mapping | via mapping | 3 |
| <code>xnap/xnap_pdu_contents.cpp</code> | `lib/asn1/xnap/xnap_pdu_contents.cpp` | resolved shorthand | via mapping | via mapping | 3 |
<!-- end path map rows -->
