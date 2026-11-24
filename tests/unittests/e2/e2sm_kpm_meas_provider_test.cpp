// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#include "common/e2ap_asn1_packer.h"
#include "lib/e2/e2sm/e2sm_kpm/e2sm_kpm_cu_meas_provider_impl.h"
#include "lib/e2/e2sm/e2sm_kpm/e2sm_kpm_du_meas_provider_impl.h"
#include "tests/unittests/e2/common/e2_test_helpers.h"
#include "ocudu/adt/format.h"
#include "ocudu/ran/du_types.h"
#include "ocudu/support/executors/task_worker.h"
#include <gtest/gtest.h>

using namespace ocudu;

// Helper global variables to pass pcap_writer to all tests.
static bool      g_enable_pcap = false;
static dlt_pcap* g_pcap        = nullptr;

class e2_rlc_metrics_notifier : public e2_du_metrics_notifier, public e2_du_metrics_interface
{
public:
  void report_metrics(const scheduler_cell_metrics& metrics) override
  {
    if (e2_meas_provider) {
      e2_meas_provider->report_metrics(metrics);
    }
  }

  void report_metrics(const rlc_metrics& metrics) override
  {
    if (e2_meas_provider) {
      e2_meas_provider->report_metrics(metrics);
    }
  }

  void connect_e2_du_meas_provider(std::unique_ptr<e2_du_metrics_notifier> meas_provider) override {}

  void connect_e2_du_meas_provider(e2_du_metrics_notifier* meas_provider) { e2_meas_provider = meas_provider; }

private:
  e2_du_metrics_notifier* e2_meas_provider;
};

class e2_pdcp_metrics_notifier : public e2_cu_metrics_notifier, public e2_cu_metrics_interface
{
public:
  void report_metrics(const pdcp_metrics_container& metrics) override
  {
    if (e2_meas_provider) {
      e2_meas_provider->report_metrics(metrics);
    }
  }

  void report_metrics(const ocuup::f1u_metrics_container& metrics) override
  {
    if (e2_meas_provider) {
      e2_meas_provider->report_metrics(metrics);
    }
  }

  void report_metrics(const cu_cp_metrics_report& metrics) override
  {
    if (e2_meas_provider) {
      e2_meas_provider->report_metrics(metrics);
    }
  }

  void connect_e2_cu_meas_provider(std::unique_ptr<e2_cu_metrics_notifier> meas_provider) override {}

  void connect_e2_cu_meas_provider(e2_cu_metrics_notifier* meas_provider) { e2_meas_provider = meas_provider; }

private:
  e2_cu_metrics_notifier* e2_meas_provider;
};

class e2_entity_test_with_pcap : public e2_test_base_with_pcap
{
protected:
  dlt_pcap*                                           external_pcap_writer;
  std::unique_ptr<e2_node_component_config_collector> node_component_config_collector;

  void SetUp() override
  {
    external_pcap_writer = GetParam();

    ocudulog::fetch_basic_logger("TEST").set_level(ocudulog::basic_levels::debug);
    ocudulog::init();

    cfg                  = config_helpers::make_default_e2ap_config();
    cfg.e2sm_kpm_enabled = true;

    gw                              = std::make_unique<dummy_sctp_association_sdu_notifier>();
    pcap                            = std::make_unique<dummy_e2ap_pcap>();
    e2_client                       = std::make_unique<dummy_e2_connection_client>();
    du_metrics                      = std::make_unique<dummy_e2_du_metrics>();
    f1ap_ue_id_mapper               = std::make_unique<dummy_f1ap_ue_id_translator>();
    factory                         = timer_factory{timers, task_worker};
    du_rc_param_configurator        = std::make_unique<dummy_du_configurator>();
    node_component_config_collector = std::make_unique<e2_node_component_config_collector>(task_worker, 1);
    // Pre-deliver a dummy F1 config so the setup coroutine is not blocked awaiting it.
    node_component_config_collector->deliver(e2_node_component_interface_type::f1, {}, {});
    e2agent = create_e2_du_agent(
        cfg,
        e2ap_dependencies{.e2_client                      = *e2_client,
                          .e2_metrics_var                 = du_metrics.get(),
                          .f1ap_ue_id_translator          = f1ap_ue_id_mapper.get(),
                          .du_configurator                = du_rc_param_configurator.get(),
                          .timers                         = factory,
                          .e2_exec                        = task_worker,
                          .node_component_config_provider = std::move(node_component_config_collector),
                          .logger                         = ocudulog::fetch_basic_logger("TEST")});
    task_worker.run_pending_tasks();
    if (external_pcap_writer) {
      packer = std::make_unique<e2ap_asn1_packer>(*gw, e2agent->get_e2_interface(), *external_pcap_writer);
    } else {
      packer = std::make_unique<e2ap_asn1_packer>(*gw, e2agent->get_e2_interface(), *pcap);
    }
  }

  void TearDown() override
  {
    // flush logger after each test
    ocudulog::flush();
    pcap->close();
  }
};

class e2sm_kpm_meas_provider_test : public testing::TestWithParam<dlt_pcap*>
{
protected:
  dlt_pcap* external_pcap_writer;

  void SetUp() override
  {
    external_pcap_writer = GetParam();

    ocudulog::fetch_basic_logger("TEST").set_level(ocudulog::basic_levels::debug);
    ocudulog::init();

    cfg                  = config_helpers::make_default_e2ap_config();
    cfg.e2sm_kpm_enabled = true;
    gw                   = std::make_unique<dummy_sctp_association_sdu_notifier>();
    pcap                 = std::make_unique<dummy_e2ap_pcap>();
    e2                   = std::make_unique<dummy_e2_interface>();
    if (external_pcap_writer) {
      packer = std::make_unique<e2ap_asn1_packer>(*gw, *e2, *external_pcap_writer);
    } else {
      packer = std::make_unique<e2ap_asn1_packer>(*gw, *e2, *pcap);
    }
  }

  void TearDown() override
  {
    // Flush logger after each test.
    ocudulog::flush();
    pcap->close();
  }

  void tick()
  {
    timers.tick();
    task_worker.run_pending_tasks();
  }
  e2ap_config                                          cfg = {};
  timer_factory                                        factory;
  timer_manager                                        timers;
  std::unique_ptr<dummy_sctp_association_sdu_notifier> gw;
  std::unique_ptr<e2_interface>                        e2;
  std::unique_ptr<dummy_e2ap_pcap>                     pcap;
  std::unique_ptr<e2ap_asn1_packer>                    packer;
  std::unique_ptr<e2sm_interface>                      e2sm_iface;
  std::unique_ptr<e2sm_handler>                        e2sm_packer;
  std::unique_ptr<e2_subscription_manager>             e2_subscription_mngr;
  manual_task_worker                                   task_worker{64};
  std::unique_ptr<dummy_e2_pdu_notifier>               msg_notifier;
  std::unique_ptr<dummy_e2_connection_client>          e2_client;
  ocudulog::basic_logger&                              test_logger = ocudulog::fetch_basic_logger("TEST");
};

/// PCI of each cell that the DU measurement provider tests report for.
static constexpr pci_t cell1_pci = 1;
static constexpr pci_t cell2_pci = 2;

static nr_cell_global_id_t make_cgi(uint64_t nci)
{
  return nr_cell_global_id_t{plmn_identity::parse("00101").value(), nr_cell_identity::create(nci).value()};
}

/// NR-CGI of every cell the E2 node of these tests serves, indexed by PCI.
static std::map<pci_t, nr_cell_global_id_t> generate_served_cells()
{
  return {{cell1_pci, make_cgi(0x19b0)}, {cell2_pci, make_cgi(0x19b1)}};
}

/// Points the action at the given cell.
static void scope_action_to_cell(asn1::e2sm::e2sm_kpm_action_definition_format1_s& action_def_f1,
                                 const nr_cell_global_id_t&                        cgi)
{
  action_def_f1.cell_global_id_present = true;
  asn1::e2sm::nr_cgi_s& nr_cgi         = action_def_f1.cell_global_id.set_nr_cgi();
  nr_cgi.plmn_id                       = cgi.plmn_id.to_bytes();
  nr_cgi.nr_cell_id.from_number(cgi.nci.value());
}

class e2sm_kpm_du_meas_provider_test : public e2sm_kpm_meas_provider_test
{
  void SetUp() override
  {
    e2sm_kpm_meas_provider_test::SetUp();
    f1ap_ue_id_mapper = std::make_unique<dummy_f1ap_ue_id_translator>();
    du_meas_provider =
        std::make_unique<e2sm_kpm_du_meas_provider_impl>(*f1ap_ue_id_mapper, 30, generate_served_cells());
    e2sm_packer = std::make_unique<e2sm_kpm_asn1_packer>(*du_meas_provider);
    e2sm_iface  = std::make_unique<e2sm_kpm_impl>(test_logger, *e2sm_packer, *du_meas_provider);
    metrics     = std::make_unique<e2_rlc_metrics_notifier>();
    metrics->connect_e2_du_meas_provider(du_meas_provider.get());
  }

  void TearDown() override { e2sm_kpm_meas_provider_test::TearDown(); }

protected:
  std::unique_ptr<e2_rlc_metrics_notifier>        metrics;
  std::unique_ptr<dummy_f1ap_ue_id_translator>    f1ap_ue_id_mapper;
  std::unique_ptr<e2sm_kpm_du_meas_provider_impl> du_meas_provider;
};

class e2sm_kpm_cu_meas_provider_test : public e2sm_kpm_meas_provider_test
{
  void SetUp() override
  {
    e2sm_kpm_meas_provider_test::SetUp();
    cu_meas_provider = std::make_unique<e2sm_kpm_cu_up_meas_provider_impl>();
    e2sm_packer      = std::make_unique<e2sm_kpm_asn1_packer>(*cu_meas_provider);
    e2sm_iface       = std::make_unique<e2sm_kpm_impl>(test_logger, *e2sm_packer, *cu_meas_provider);
    metrics          = std::make_unique<e2_pdcp_metrics_notifier>();
    metrics->connect_e2_cu_meas_provider(cu_meas_provider.get());
  }

  void TearDown() override { e2sm_kpm_meas_provider_test::TearDown(); }

protected:
  std::unique_ptr<e2_pdcp_metrics_notifier>          metrics;
  std::unique_ptr<e2sm_kpm_cu_up_meas_provider_impl> cu_meas_provider;
};

static rlc_metrics generate_rlc_metrics(uint32_t ue_idx, uint32_t bearer_id)
{
  rlc_metrics rlc_metric;
  rlc_metric.metrics_period        = std::chrono::milliseconds(1000);
  rlc_metric.ue_index              = static_cast<du_ue_index_t>(ue_idx);
  rlc_metric.rb_id                 = rb_id_t(drb_id_t(bearer_id));
  rlc_metric.rx.mode_specific      = rlc_am_rx_metrics{};
  rlc_metric.rx.num_pdus           = 5;
  rlc_metric.rx.num_pdu_bytes      = rlc_metric.rx.num_pdus * 1000;
  rlc_metric.rx.num_sdus           = 5;
  rlc_metric.rx.num_sdu_bytes      = rlc_metric.rx.num_sdus * 1000;
  rlc_metric.rx.num_lost_pdus      = 1;
  rlc_metric.rx.num_malformed_pdus = 0;

  rlc_metric.tx.tx_high.num_sdus                     = 10;
  rlc_metric.tx.tx_high.num_sdu_bytes                = rlc_metric.tx.tx_high.num_sdus * 1000;
  rlc_metric.tx.tx_high.num_dropped_sdus             = 1;
  rlc_metric.tx.tx_high.num_discarded_sdus           = 0;
  rlc_metric.tx.tx_high.num_discard_failures         = 0;
  rlc_metric.tx.tx_low.num_pdus_no_segmentation      = 8;
  rlc_metric.tx.tx_low.num_pdu_bytes_no_segmentation = rlc_metric.tx.tx_low.num_pdus_no_segmentation * 1000;

  rlc_metric.tx.tx_low.mode_specific = rlc_am_tx_metrics_lower{};
  auto& am                           = std::get<rlc_am_tx_metrics_lower>(rlc_metric.tx.tx_low.mode_specific);
  am.num_pdus_with_segmentation      = 2;
  am.num_pdu_bytes_with_segmentation = am.num_pdus_with_segmentation * 1000;

  return rlc_metric;
}

static scheduler_cell_metrics generate_sched_metrics(pci_t                              pci,
                                                     uint32_t                           nof_prbs,
                                                     uint32_t                           nof_slots,
                                                     std::vector<std::vector<uint32_t>> dl_grants,
                                                     std::vector<std::vector<uint32_t>> ul_grants)
{
  scheduler_cell_metrics sched_metric;
  sched_metric.pci          = pci;
  sched_metric.nof_prbs     = nof_prbs;
  sched_metric.nof_dl_slots = nof_slots;
  sched_metric.nof_ul_slots = nof_slots;

  assert(dl_grants[0].size() == nof_slots);
  assert(ul_grants[0].size() == nof_slots);

  for (uint32_t ue_idx = 0; ue_idx < nof_slots; ++ue_idx) {
    scheduler_ue_metrics ue_metrics;
    ue_metrics.ue_index = to_du_ue_index(0);
    ue_metrics.pci      = pci;
    ue_metrics.rnti     = static_cast<rnti_t>(0x1000 + ue_idx);
    ue_metrics.tot_pdsch_prbs_used =
        (ue_idx < dl_grants.size()) ? std::accumulate(dl_grants[ue_idx].begin(), dl_grants[ue_idx].end(), 0) : 0;
    ue_metrics.tot_pusch_prbs_used =
        (ue_idx < ul_grants.size()) ? std::accumulate(ul_grants[ue_idx].begin(), ul_grants[ue_idx].end(), 0) : 0;
    sched_metric.ue_metrics.push_back(ue_metrics);
  }

  return sched_metric;
}

/// Builds the scheduler metrics of a cell that serves the given UEs.
static scheduler_cell_metrics generate_cell_metrics_with_ues(pci_t pci, const std::vector<uint32_t>& ue_indexes)
{
  scheduler_cell_metrics sched_metric;
  sched_metric.pci          = pci;
  sched_metric.nof_prbs     = 25;
  sched_metric.nof_dl_slots = 10;
  sched_metric.nof_ul_slots = 10;

  for (uint32_t ue_index : ue_indexes) {
    scheduler_ue_metrics ue_metrics{};
    ue_metrics.ue_index = to_du_ue_index(ue_index);
    ue_metrics.pci      = pci;
    ue_metrics.rnti     = static_cast<rnti_t>(0x4601 + ue_index);
    sched_metric.ue_metrics.push_back(ue_metrics);
  }

  return sched_metric;
}

static scheduler_cell_metrics generate_cell_metrics_with_ue(pci_t pci, du_ue_index_t ue_index, rnti_t rnti)
{
  scheduler_cell_metrics sched_metric;
  sched_metric.pci          = pci;
  sched_metric.nof_prbs     = 25;
  sched_metric.nof_dl_slots = 10;
  sched_metric.nof_ul_slots = 10;

  scheduler_ue_metrics ue_metrics{};
  ue_metrics.ue_index = ue_index;
  ue_metrics.pci      = pci;
  ue_metrics.rnti     = rnti;
  sched_metric.ue_metrics.push_back(ue_metrics);

  return sched_metric;
}

// E2 Setup Request is needed for Wireshark to correctly decode the subsequent Subscription Requests
TEST_P(e2_entity_test_with_pcap, e2sm_kpm_generates_ran_func_desc)
{
  // We need this test to generate E2 Setup Request, so Wireshark can decode the following RIC indication messages.
  test_logger.info("Launch e2 setup request procedure with task worker...");
  e2agent->start();

  // Save E2 Setup Request
  packer->handle_message(e2_client->last_tx_e2_pdu);

  // Need to send setup response, so the transaction can be completed.
  unsigned   transaction_id    = get_transaction_id(e2_client->last_tx_e2_pdu.pdu).value();
  e2_message e2_setup_response = generate_e2_setup_response(transaction_id);
  e2_setup_response.pdu.successful_outcome()
      .value.e2setup_resp()
      ->ran_functions_accepted[0]
      ->ran_function_id_item()
      .ran_function_id = e2sm_kpm_asn1_packer::ran_func_id;
  test_logger.info("Injecting E2SetupResponse");
  e2agent->get_e2_interface().handle_message(e2_setup_response);
}

TEST_P(e2sm_kpm_du_meas_provider_test, e2sm_kpm_ind_three_drb_rlc_metrics)
{
  std::vector<uint32_t> ue_ids        = {31, 23, 152};
  std::vector<uint32_t> nof_drbs      = {3, 1, 2};
  uint32_t              nof_ues       = ue_ids.size();
  uint32_t              nof_meas_data = 5;
  uint32_t              nof_records   = 1;

  uint32_t              expected_drop_rate     = 10;
  float                 expected_dl_throughput = 10000 / 1e3 * 8;
  float                 expected_ul_throughput = 5000 / 1e3 * 8;
  std::vector<uint32_t> expected_dl_vol;
  std::vector<uint32_t> expected_ul_vol;

  for (auto& d : nof_drbs) {
    // Unit is kbit.
    expected_dl_vol.push_back(10 * 1000 * d * 8 / 1000);
    expected_ul_vol.push_back(5 * 1000 * d * 8 / 1000);
  }

  // Define E2SM_KPM action format 5.
  asn1::e2sm::e2sm_kpm_action_definition_s action_def;
  action_def.ric_style_type = 5;
  asn1::e2sm::e2sm_kpm_action_definition_format5_s& action_def_f5 =
      action_def.action_definition_formats.set_action_definition_format5();

  action_def_f5.matching_ue_id_list.resize(nof_ues);
  for (unsigned i = 0; i < nof_ues; i++) {
    action_def_f5.matching_ue_id_list[i].ue_id.set_gnb_du_ue_id() = generate_ueid_gnb_du(ue_ids[i]);
  }

  asn1::e2sm::e2sm_kpm_action_definition_format1_s& subscript_info = action_def_f5.sub_info;
  scope_action_to_cell(subscript_info, generate_served_cells().at(cell1_pci));
  subscript_info.granul_period = 100;

  asn1::e2sm::meas_info_item_s meas_info_item;
  meas_info_item.meas_type.set_meas_name().from_string("DRB.RlcPacketDropRateDl");
  asn1::e2sm::label_info_item_s label_info_item{};
  label_info_item.meas_label.no_label_present = true;
  label_info_item.meas_label.no_label         = asn1::e2sm::meas_label_s::no_label_opts::true_value;
  meas_info_item.label_info_list.push_back(label_info_item);
  subscript_info.meas_info_list.push_back(meas_info_item);
  meas_info_item.meas_type.set_meas_name().from_string("DRB.RlcSduTransmittedVolumeDL");
  subscript_info.meas_info_list.push_back(meas_info_item);
  meas_info_item.meas_type.set_meas_name().from_string("DRB.RlcSduTransmittedVolumeUL");
  subscript_info.meas_info_list.push_back(meas_info_item);
  meas_info_item.meas_type.set_meas_name().from_string("DRB.UEThpDl");
  subscript_info.meas_info_list.push_back(meas_info_item);
  meas_info_item.meas_type.set_meas_name().from_string("DRB.UEThpUl");
  subscript_info.meas_info_list.push_back(meas_info_item);

  nof_records = subscript_info.meas_info_list.size();

  asn1::e2ap::ric_action_to_be_setup_item_s ric_action = generate_e2sm_kpm_ric_action(action_def);

  if (g_enable_pcap) {
    // Save E2 Subscription Request.
    e2_message e2_subscript_req = generate_e2sm_kpm_subscription_request(ric_action);
    packer->handle_message(e2_subscript_req);
  }

  ASSERT_TRUE(e2sm_iface->action_supported(ric_action));
  auto report_service = e2sm_iface->get_e2sm_report_service(ric_action.ric_action_definition);

  for (unsigned i = 0; i < nof_meas_data; ++i) {
    // Push dummy metric measurements.
    rlc_metrics rlc_metrics;
    metrics->report_metrics(generate_cell_metrics_with_ues(cell1_pci, ue_ids));
    for (unsigned u = 0; u < ue_ids.size(); ++u) {
      for (unsigned b = 1; b < (nof_drbs[u] + 1); ++b) {
        rlc_metrics = generate_rlc_metrics(ue_ids[u], b);
        metrics->report_metrics(rlc_metrics);
      }
    }

    // Trigger measurement collection.
    report_service->collect_measurements();
  }

  ASSERT_EQ(true, report_service->is_ind_msg_ready());
  // Get RIC indication msg content.
  byte_buffer ind_hdr_bytes = report_service->get_indication_header();
  byte_buffer ind_msg_bytes = report_service->get_indication_message();

  // Decode RIC Indication and check the content.
  asn1::e2sm::e2sm_kpm_ind_msg_s ric_ind_msg;
  asn1::cbit_ref                 ric_ind_bref(ind_msg_bytes);
  if (asn1::unpack(ric_ind_msg, ric_ind_bref) != asn1::OCUDUASN_SUCCESS) {
    test_logger.debug("e2sm_kpm: RIC indication msg could not be unpacked");
    return;
  }

  ASSERT_EQ(nof_ues, ric_ind_msg.ind_msg_formats.ind_msg_format3().ue_meas_report_list.size());
  for (unsigned ue_idx = 0; ue_idx < nof_ues; ++ue_idx) {
    ASSERT_EQ(nof_meas_data,
              ric_ind_msg.ind_msg_formats.ind_msg_format3().ue_meas_report_list[ue_idx].meas_report.meas_data.size());
    for (unsigned i = 0; i < nof_meas_data; ++i) {
      auto& meas_record = ric_ind_msg.ind_msg_formats.ind_msg_format3()
                              .ue_meas_report_list[ue_idx]
                              .meas_report.meas_data[i]
                              .meas_record;
      ASSERT_EQ(nof_records, meas_record.size());
      ASSERT_EQ(expected_drop_rate, meas_record[0].integer());
      if (nof_records >= 2) {
        ASSERT_EQ((i + 1) * expected_dl_vol[ue_idx], meas_record[1].integer());
      }
      if (nof_records >= 3) {
        ASSERT_EQ((i + 1) * expected_ul_vol[ue_idx], meas_record[2].integer());
      }
      if (nof_records >= 4) {
        ASSERT_EQ(expected_dl_throughput, meas_record[3].real().value);
      }
      if (nof_records >= 5) {
        ASSERT_EQ(expected_ul_throughput, meas_record[4].real().value);
      }
    }
  }

  if (g_enable_pcap) {
    e2_message e2_msg = generate_e2_ind_msg(ind_hdr_bytes, ind_msg_bytes);
    packer->handle_message(e2_msg);
  }
}

TEST_P(e2sm_kpm_du_meas_provider_test, e2sm_kpm_ind_e2_level_rlc_metrics)
{
  std::vector<uint32_t> ue_ids        = {31, 23, 152};
  std::vector<uint32_t> nof_drbs      = {3, 1, 2};
  uint32_t              nof_meas_data = 5;
  uint32_t              nof_records   = 3;

  uint32_t expected_drop_rate = 10;
  uint32_t expected_dl_vol    = 0;
  uint32_t expected_ul_vol    = 0;

  for (auto& d : nof_drbs) {
    // Unit is kbit.
    expected_dl_vol += (10 * 1000 * d * 8 / 1000);
    expected_ul_vol += (5 * 1000 * d * 8 / 1000);
  }

  // Define E2SM_KPM action format 1.
  asn1::e2sm::e2sm_kpm_action_definition_s action_def;
  action_def.ric_style_type = 1;
  asn1::e2sm::e2sm_kpm_action_definition_format1_s& action_def_f1 =
      action_def.action_definition_formats.set_action_definition_format1();
  scope_action_to_cell(action_def_f1, generate_served_cells().at(cell1_pci));
  action_def_f1.granul_period = 100;

  asn1::e2sm::meas_info_item_s meas_info_item{};
  meas_info_item.meas_type.set_meas_name().from_string("DRB.RlcPacketDropRateDl"); // Dummy metric not supported.
  asn1::e2sm::label_info_item_s label_info_item{};
  label_info_item.meas_label.no_label_present = true;
  label_info_item.meas_label.no_label         = asn1::e2sm::meas_label_s::no_label_opts::true_value;
  meas_info_item.label_info_list.push_back(label_info_item);
  action_def_f1.meas_info_list.push_back(meas_info_item);
  meas_info_item.meas_type.set_meas_name().from_string("DRB.RlcSduTransmittedVolumeDL");
  action_def_f1.meas_info_list.push_back(meas_info_item);
  meas_info_item.meas_type.set_meas_name().from_string("DRB.RlcSduTransmittedVolumeUL");
  action_def_f1.meas_info_list.push_back(meas_info_item);

  asn1::e2ap::ric_action_to_be_setup_item_s ric_action = generate_e2sm_kpm_ric_action(action_def);

  if (g_enable_pcap) {
    // Save E2 Subscription Request.
    e2_message e2_subscript_req = generate_e2sm_kpm_subscription_request(ric_action);
    packer->handle_message(e2_subscript_req);
  }

  ASSERT_TRUE(e2sm_iface->action_supported(ric_action));
  auto report_service = e2sm_iface->get_e2sm_report_service(ric_action.ric_action_definition);

  for (unsigned i = 0; i < nof_meas_data; ++i) {
    // Push dummy metric measurements.
    rlc_metrics rlc_metrics;
    metrics->report_metrics(generate_cell_metrics_with_ues(cell1_pci, ue_ids));
    for (unsigned u = 0; u < ue_ids.size(); ++u) {
      for (unsigned b = 1; b < (nof_drbs[u] + 1); ++b) {
        rlc_metrics = generate_rlc_metrics(ue_ids[u], b);
        metrics->report_metrics(rlc_metrics);
      }
    }

    // Trigger measurement collection.
    report_service->collect_measurements();
  }

  ASSERT_EQ(true, report_service->is_ind_msg_ready());
  // Get RIC indication msg content.
  byte_buffer ind_hdr_bytes = report_service->get_indication_header();
  byte_buffer ind_msg_bytes = report_service->get_indication_message();

  // Decode RIC Indication and check the content.
  asn1::e2sm::e2sm_kpm_ind_msg_s ric_ind_msg;
  asn1::cbit_ref                 ric_ind_bref(ind_msg_bytes);
  if (asn1::unpack(ric_ind_msg, ric_ind_bref) != asn1::OCUDUASN_SUCCESS) {
    test_logger.debug("e2sm_kpm: RIC indication msg could not be unpacked");
    return;
  }

  ASSERT_EQ(nof_meas_data, ric_ind_msg.ind_msg_formats.ind_msg_format1().meas_data.size());
  for (unsigned i = 0; i < nof_meas_data; ++i) {
    auto& meas_record = ric_ind_msg.ind_msg_formats.ind_msg_format1().meas_data[i].meas_record;
    ASSERT_EQ(nof_records, meas_record.size());
    ASSERT_EQ(expected_drop_rate, meas_record[0].integer());
    ASSERT_EQ((i + 1) * expected_dl_vol, meas_record[1].integer());
    ASSERT_EQ((i + 1) * expected_ul_vol, meas_record[2].integer());
  }

  if (g_enable_pcap) {
    e2_message e2_msg = generate_e2_ind_msg(ind_hdr_bytes, ind_msg_bytes);
    packer->handle_message(e2_msg);
  }
}

TEST_P(e2sm_kpm_du_meas_provider_test, e2sm_kpm_ind_e2_level_prb_metrics)
{
  std::vector<uint32_t>              grants_ue0 = {1, 0, 3, 4, 5, 6, 7, 8, 9, 0};
  std::vector<uint32_t>              grants_ue1 = {0, 0, 8, 7, 6, 5, 4, 3, 2, 1};
  std::vector<uint32_t>              grants_ue2 = {5, 0, 5, 0, 5, 0, 5, 0, 5, 0};
  std::vector<uint32_t>              grants_ue3 = {0, 0, 0, 0, 0, 5, 5, 5, 5, 5};
  std::vector<std::vector<uint32_t>> dl_grants  = {grants_ue0, grants_ue1, grants_ue2, grants_ue3};
  std::vector<std::vector<uint32_t>> ul_grants  = {grants_ue0, grants_ue1};

  uint32_t nof_prbs      = 25;
  uint32_t nof_slots     = grants_ue0.size();
  uint32_t nof_meas_data = 1;
  uint32_t nof_records   = 6;

  uint32_t tot_dl_prbs = 0;
  uint32_t tot_ul_prbs = 0;
  for (const auto& grants : dl_grants) {
    tot_dl_prbs += std::accumulate(grants.begin(), grants.end(), 0);
  }
  for (const auto& grants : ul_grants) {
    tot_ul_prbs += std::accumulate(grants.begin(), grants.end(), 0);
  }

  uint32_t expected_dl_used_prbs  = tot_dl_prbs / nof_slots;
  uint32_t expected_ul_used_prbs  = tot_ul_prbs / nof_slots;
  uint32_t expected_dl_avail_prbs = nof_prbs - expected_dl_used_prbs;
  uint32_t expected_ul_avail_prbs = nof_prbs - expected_ul_used_prbs;
  uint32_t expected_dl_tot_prbs   = 100.0 * expected_dl_used_prbs / nof_prbs;
  uint32_t expected_ul_tot_prbs   = 100.0 * expected_ul_used_prbs / nof_prbs;

  // Define E2SM_KPM action format 1.
  asn1::e2sm::e2sm_kpm_action_definition_s action_def;
  action_def.ric_style_type = 1;
  asn1::e2sm::e2sm_kpm_action_definition_format1_s& action_def_f1 =
      action_def.action_definition_formats.set_action_definition_format1();
  scope_action_to_cell(action_def_f1, generate_served_cells().at(cell1_pci));
  action_def_f1.granul_period = 100;

  asn1::e2sm::meas_info_item_s  meas_info_item{};
  asn1::e2sm::label_info_item_s label_info_item{};
  label_info_item.meas_label.no_label_present = true;
  label_info_item.meas_label.no_label         = asn1::e2sm::meas_label_s::no_label_opts::true_value;
  meas_info_item.label_info_list.push_back(label_info_item);

  meas_info_item.meas_type.set_meas_name().from_string("RRU.PrbUsedDl");
  action_def_f1.meas_info_list.push_back(meas_info_item);
  meas_info_item.meas_type.set_meas_name().from_string("RRU.PrbUsedUl");
  action_def_f1.meas_info_list.push_back(meas_info_item);
  meas_info_item.meas_type.set_meas_name().from_string("RRU.PrbAvailDl");
  action_def_f1.meas_info_list.push_back(meas_info_item);
  meas_info_item.meas_type.set_meas_name().from_string("RRU.PrbAvailUl");
  action_def_f1.meas_info_list.push_back(meas_info_item);
  meas_info_item.meas_type.set_meas_name().from_string("RRU.PrbTotDl");
  action_def_f1.meas_info_list.push_back(meas_info_item);
  meas_info_item.meas_type.set_meas_name().from_string("RRU.PrbTotUl");
  action_def_f1.meas_info_list.push_back(meas_info_item);

  asn1::e2ap::ric_action_to_be_setup_item_s ric_action = generate_e2sm_kpm_ric_action(action_def);

  if (g_enable_pcap) {
    // Save E2 Subscription Request.
    e2_message e2_subscript_req = generate_e2sm_kpm_subscription_request(ric_action);
    packer->handle_message(e2_subscript_req);
  }

  ASSERT_TRUE(e2sm_iface->action_supported(ric_action));
  auto report_service = e2sm_iface->get_e2sm_report_service(ric_action.ric_action_definition);

  // Push dummy metric measurements.
  scheduler_cell_metrics sched_metrics;
  sched_metrics = generate_sched_metrics(pci_t(1), nof_prbs, nof_slots, dl_grants, ul_grants);
  metrics->report_metrics(sched_metrics);

  // Trigger measurement collection.
  report_service->collect_measurements();

  ASSERT_EQ(true, report_service->is_ind_msg_ready());
  // Get RIC indication msg content.
  byte_buffer ind_hdr_bytes = report_service->get_indication_header();
  byte_buffer ind_msg_bytes = report_service->get_indication_message();

  // Decode RIC Indication and check the content.
  asn1::e2sm::e2sm_kpm_ind_msg_s ric_ind_msg;
  asn1::cbit_ref                 ric_ind_bref(ind_msg_bytes);
  if (asn1::unpack(ric_ind_msg, ric_ind_bref) != asn1::OCUDUASN_SUCCESS) {
    test_logger.debug("e2sm_kpm: RIC indication msg could not be unpacked");
    return;
  }

  ASSERT_EQ(nof_meas_data, ric_ind_msg.ind_msg_formats.ind_msg_format1().meas_data.size());
  auto& meas_record = ric_ind_msg.ind_msg_formats.ind_msg_format1().meas_data[0].meas_record;
  ASSERT_EQ(nof_records, meas_record.size());
  ASSERT_EQ(expected_dl_used_prbs, meas_record[0].integer());
  ASSERT_EQ(expected_ul_used_prbs, meas_record[1].integer());
  ASSERT_EQ(expected_dl_avail_prbs, meas_record[2].integer());
  ASSERT_EQ(expected_ul_avail_prbs, meas_record[3].integer());
  ASSERT_EQ(expected_dl_tot_prbs, meas_record[4].integer());
  ASSERT_EQ(expected_ul_tot_prbs, meas_record[5].integer());

  if (g_enable_pcap) {
    e2_message e2_msg = generate_e2_ind_msg(ind_hdr_bytes, ind_msg_bytes);
    packer->handle_message(e2_msg);
  }
}

TEST_P(e2sm_kpm_du_meas_provider_test, e2sm_kpm_ind_e2_level_prb_metrics_account_for_every_cell)
{
  // Both cells report within the same granularity period, so the E2 node level metrics have to cover the two of them
  // and not only the cell that reported last.
  std::vector<uint32_t> grants_cell1 = {1, 0, 3, 4, 5, 6, 7, 8, 9, 0};
  std::vector<uint32_t> grants_cell2 = {5, 0, 5, 0, 5, 0, 5, 0, 5, 0};

  uint32_t nof_slots      = grants_cell1.size();
  uint32_t nof_prbs_cell1 = 25;
  uint32_t nof_prbs_cell2 = 50;
  uint32_t nof_meas_data  = 1;
  uint32_t nof_records    = 6;

  uint32_t used_prbs_cell1 = std::accumulate(grants_cell1.begin(), grants_cell1.end(), 0u) / nof_slots;
  uint32_t used_prbs_cell2 = std::accumulate(grants_cell2.begin(), grants_cell2.end(), 0u) / nof_slots;

  uint32_t expected_used_prbs  = used_prbs_cell1 + used_prbs_cell2;
  uint32_t expected_avail_prbs = (nof_prbs_cell1 - used_prbs_cell1) + (nof_prbs_cell2 - used_prbs_cell2);
  uint32_t expected_tot_prbs   = 100 * expected_used_prbs / (nof_prbs_cell1 + nof_prbs_cell2);

  // Define E2SM_KPM action format 1.
  asn1::e2sm::e2sm_kpm_action_definition_s action_def;
  action_def.ric_style_type = 1;
  asn1::e2sm::e2sm_kpm_action_definition_format1_s& action_def_f1 =
      action_def.action_definition_formats.set_action_definition_format1();
  action_def_f1.cell_global_id_present = false;
  action_def_f1.granul_period          = 100;

  asn1::e2sm::meas_info_item_s  meas_info_item{};
  asn1::e2sm::label_info_item_s label_info_item{};
  label_info_item.meas_label.no_label_present = true;
  label_info_item.meas_label.no_label         = asn1::e2sm::meas_label_s::no_label_opts::true_value;
  meas_info_item.label_info_list.push_back(label_info_item);

  meas_info_item.meas_type.set_meas_name().from_string("RRU.PrbUsedDl");
  action_def_f1.meas_info_list.push_back(meas_info_item);
  meas_info_item.meas_type.set_meas_name().from_string("RRU.PrbUsedUl");
  action_def_f1.meas_info_list.push_back(meas_info_item);
  meas_info_item.meas_type.set_meas_name().from_string("RRU.PrbAvailDl");
  action_def_f1.meas_info_list.push_back(meas_info_item);
  meas_info_item.meas_type.set_meas_name().from_string("RRU.PrbAvailUl");
  action_def_f1.meas_info_list.push_back(meas_info_item);
  meas_info_item.meas_type.set_meas_name().from_string("RRU.PrbTotDl");
  action_def_f1.meas_info_list.push_back(meas_info_item);
  meas_info_item.meas_type.set_meas_name().from_string("RRU.PrbTotUl");
  action_def_f1.meas_info_list.push_back(meas_info_item);

  asn1::e2ap::ric_action_to_be_setup_item_s ric_action = generate_e2sm_kpm_ric_action(action_def);

  ASSERT_TRUE(e2sm_iface->action_supported(ric_action));
  auto report_service = e2sm_iface->get_e2sm_report_service(ric_action.ric_action_definition);

  // Push the measurements of the two cells.
  metrics->report_metrics(generate_sched_metrics(pci_t(1), nof_prbs_cell1, nof_slots, {grants_cell1}, {grants_cell1}));
  metrics->report_metrics(generate_sched_metrics(pci_t(2), nof_prbs_cell2, nof_slots, {grants_cell2}, {grants_cell2}));

  // Trigger measurement collection.
  report_service->collect_measurements();

  ASSERT_EQ(true, report_service->is_ind_msg_ready());
  byte_buffer ind_msg_bytes = report_service->get_indication_message();

  asn1::e2sm::e2sm_kpm_ind_msg_s ric_ind_msg;
  asn1::cbit_ref                 ric_ind_bref(ind_msg_bytes);
  ASSERT_EQ(asn1::OCUDUASN_SUCCESS, ric_ind_msg.unpack(ric_ind_bref));

  ASSERT_EQ(nof_meas_data, ric_ind_msg.ind_msg_formats.ind_msg_format1().meas_data.size());
  auto& meas_record = ric_ind_msg.ind_msg_formats.ind_msg_format1().meas_data[0].meas_record;
  ASSERT_EQ(nof_records, meas_record.size());
  ASSERT_EQ(expected_used_prbs, meas_record[0].integer());
  ASSERT_EQ(expected_used_prbs, meas_record[1].integer());
  ASSERT_EQ(expected_avail_prbs, meas_record[2].integer());
  ASSERT_EQ(expected_avail_prbs, meas_record[3].integer());
  ASSERT_EQ(expected_tot_prbs, meas_record[4].integer());
  ASSERT_EQ(expected_tot_prbs, meas_record[5].integer());
}

TEST_P(e2sm_kpm_du_meas_provider_test, e2sm_kpm_ind_prb_metrics_scoped_to_the_cell_of_the_action)
{
  std::vector<uint32_t> grants_cell1 = {1, 0, 3, 4, 5, 6, 7, 8, 9, 0};
  std::vector<uint32_t> grants_cell2 = {5, 0, 5, 0, 5, 0, 5, 0, 5, 0};

  uint32_t nof_slots      = grants_cell1.size();
  uint32_t nof_prbs_cell1 = 25;
  uint32_t nof_prbs_cell2 = 50;
  uint32_t nof_meas_data  = 1;
  uint32_t nof_records    = 3;

  // The action names the second cell, so the measurements of the first one are left out.
  uint32_t expected_used_prbs  = std::accumulate(grants_cell2.begin(), grants_cell2.end(), 0u) / nof_slots;
  uint32_t expected_avail_prbs = nof_prbs_cell2 - expected_used_prbs;
  uint32_t expected_tot_prbs   = 100 * expected_used_prbs / nof_prbs_cell2;

  // Define E2SM_KPM action format 1.
  asn1::e2sm::e2sm_kpm_action_definition_s action_def;
  action_def.ric_style_type = 1;
  asn1::e2sm::e2sm_kpm_action_definition_format1_s& action_def_f1 =
      action_def.action_definition_formats.set_action_definition_format1();
  action_def_f1.granul_period = 100;
  scope_action_to_cell(action_def_f1, generate_served_cells().at(cell2_pci));

  asn1::e2sm::meas_info_item_s  meas_info_item{};
  asn1::e2sm::label_info_item_s label_info_item{};
  label_info_item.meas_label.no_label_present = true;
  label_info_item.meas_label.no_label         = asn1::e2sm::meas_label_s::no_label_opts::true_value;
  meas_info_item.label_info_list.push_back(label_info_item);

  meas_info_item.meas_type.set_meas_name().from_string("RRU.PrbUsedDl");
  action_def_f1.meas_info_list.push_back(meas_info_item);
  meas_info_item.meas_type.set_meas_name().from_string("RRU.PrbAvailDl");
  action_def_f1.meas_info_list.push_back(meas_info_item);
  meas_info_item.meas_type.set_meas_name().from_string("RRU.PrbTotDl");
  action_def_f1.meas_info_list.push_back(meas_info_item);

  asn1::e2ap::ric_action_to_be_setup_item_s ric_action = generate_e2sm_kpm_ric_action(action_def);

  ASSERT_TRUE(e2sm_iface->action_supported(ric_action));
  auto report_service = e2sm_iface->get_e2sm_report_service(ric_action.ric_action_definition);

  metrics->report_metrics(generate_sched_metrics(cell1_pci, nof_prbs_cell1, nof_slots, {grants_cell1}, {grants_cell1}));
  metrics->report_metrics(generate_sched_metrics(cell2_pci, nof_prbs_cell2, nof_slots, {grants_cell2}, {grants_cell2}));

  report_service->collect_measurements();

  ASSERT_EQ(true, report_service->is_ind_msg_ready());
  byte_buffer ind_msg_bytes = report_service->get_indication_message();

  asn1::e2sm::e2sm_kpm_ind_msg_s ric_ind_msg;
  asn1::cbit_ref                 ric_ind_bref(ind_msg_bytes);
  ASSERT_EQ(asn1::OCUDUASN_SUCCESS, ric_ind_msg.unpack(ric_ind_bref));

  ASSERT_EQ(nof_meas_data, ric_ind_msg.ind_msg_formats.ind_msg_format1().meas_data.size());
  auto& meas_record = ric_ind_msg.ind_msg_formats.ind_msg_format1().meas_data[0].meas_record;
  ASSERT_EQ(nof_records, meas_record.size());
  ASSERT_EQ(expected_used_prbs, meas_record[0].integer());
  ASSERT_EQ(expected_avail_prbs, meas_record[1].integer());
  ASSERT_EQ(expected_tot_prbs, meas_record[2].integer());
}

TEST_P(e2sm_kpm_du_meas_provider_test, e2sm_kpm_action_naming_an_unserved_cell_is_not_admitted)
{
  asn1::e2sm::e2sm_kpm_action_definition_s action_def;
  action_def.ric_style_type = 1;
  asn1::e2sm::e2sm_kpm_action_definition_format1_s& action_def_f1 =
      action_def.action_definition_formats.set_action_definition_format1();
  action_def_f1.granul_period = 100;
  // No cell of the E2 node carries this NR-CGI.
  scope_action_to_cell(action_def_f1, make_cgi(0x19bf));

  asn1::e2sm::meas_info_item_s  meas_info_item{};
  asn1::e2sm::label_info_item_s label_info_item{};
  label_info_item.meas_label.no_label_present = true;
  label_info_item.meas_label.no_label         = asn1::e2sm::meas_label_s::no_label_opts::true_value;
  meas_info_item.label_info_list.push_back(label_info_item);
  meas_info_item.meas_type.set_meas_name().from_string("RRU.PrbUsedDl");
  action_def_f1.meas_info_list.push_back(meas_info_item);

  asn1::e2ap::ric_action_to_be_setup_item_s ric_action = generate_e2sm_kpm_ric_action(action_def);

  ASSERT_FALSE(e2sm_iface->action_supported(ric_action));
}

TEST_P(e2sm_kpm_du_meas_provider_test, e2sm_kpm_ind_ue_id_carries_the_serving_cell_of_the_ue)
{
  du_ue_index_t ue1_index = to_du_ue_index(0);
  du_ue_index_t ue2_index = to_du_ue_index(1);
  rnti_t        ue1_rnti  = to_rnti(0x4601);
  rnti_t        ue2_rnti  = to_rnti(0x4602);

  std::map<pci_t, nr_cell_global_id_t> served_cells = generate_served_cells();

  // One UE on each cell, and one action per cell, which reports only the UE of the cell it names.
  for (auto [cell_pci, ue] :
       {std::pair{cell1_pci, std::pair{ue1_index, ue1_rnti}}, std::pair{cell2_pci, std::pair{ue2_index, ue2_rnti}}}) {
    // Define E2SM_KPM action format 4, reporting every UE of the cell.
    asn1::e2sm::e2sm_kpm_action_definition_s action_def;
    action_def.ric_style_type = 4;
    asn1::e2sm::e2sm_kpm_action_definition_format4_s& action_def_f4 =
        action_def.action_definition_formats.set_action_definition_format4();

    asn1::e2sm::matching_ue_cond_per_sub_item_s matching_ue_cond_item;
    matching_ue_cond_item.test_cond_info.test_type.set_ul_r_srp().value =
        asn1::e2sm::test_cond_type_c::ul_r_srp_opts::true_value;
    matching_ue_cond_item.test_cond_info.test_expr_present  = true;
    matching_ue_cond_item.test_cond_info.test_value_present = true;
    matching_ue_cond_item.test_cond_info.test_expr          = asn1::e2sm::test_cond_expression_opts::greaterthan;
    matching_ue_cond_item.test_cond_info.test_value.set_value_int() = -110;
    action_def_f4.matching_ue_cond_list.push_back(matching_ue_cond_item);

    asn1::e2sm::e2sm_kpm_action_definition_format1_s& subscription_info = action_def_f4.sub_info;
    scope_action_to_cell(subscription_info, served_cells.at(cell_pci));
    subscription_info.granul_period = 100;

    asn1::e2sm::meas_info_item_s  meas_info_item{};
    asn1::e2sm::label_info_item_s label_info_item{};
    label_info_item.meas_label.no_label_present = true;
    label_info_item.meas_label.no_label         = asn1::e2sm::meas_label_s::no_label_opts::true_value;
    meas_info_item.label_info_list.push_back(label_info_item);
    meas_info_item.meas_type.set_meas_name().from_string("RRU.PrbUsedDl");
    subscription_info.meas_info_list.push_back(meas_info_item);

    asn1::e2ap::ric_action_to_be_setup_item_s ric_action = generate_e2sm_kpm_ric_action(action_def);

    ASSERT_TRUE(e2sm_iface->action_supported(ric_action));
    auto report_service = e2sm_iface->get_e2sm_report_service(ric_action.ric_action_definition);

    metrics->report_metrics(generate_cell_metrics_with_ue(cell1_pci, ue1_index, ue1_rnti));
    metrics->report_metrics(generate_cell_metrics_with_ue(cell2_pci, ue2_index, ue2_rnti));

    report_service->collect_measurements();

    ASSERT_EQ(true, report_service->is_ind_msg_ready());
    byte_buffer ind_msg_bytes = report_service->get_indication_message();

    asn1::e2sm::e2sm_kpm_ind_msg_s ric_ind_msg;
    asn1::cbit_ref                 ric_ind_bref(ind_msg_bytes);
    ASSERT_EQ(asn1::OCUDUASN_SUCCESS, ric_ind_msg.unpack(ric_ind_bref));

    auto& ue_meas_report_list = ric_ind_msg.ind_msg_formats.ind_msg_format3().ue_meas_report_list;
    ASSERT_EQ(1, ue_meas_report_list.size());

    const asn1::e2sm::ue_id_gnb_du_s& ueid = ue_meas_report_list[0].ue_id.gnb_du_ue_id();
    ASSERT_TRUE(ueid.cell_rnti.is_present());
    ASSERT_EQ(to_underlying(ue.second), ueid.cell_rnti->c_rnti);

    const nr_cell_global_id_t& expected_cgi = served_cells.at(cell_pci);
    ASSERT_EQ(asn1::e2sm::cgi_c::types_opts::nr_cgi, ueid.cell_rnti->cell_global_id.type().value);
    const asn1::e2sm::nr_cgi_s& nr_cgi = ueid.cell_rnti->cell_global_id.nr_cgi();
    ASSERT_EQ(expected_cgi.nci.value(), nr_cgi.nr_cell_id.to_number());
    ASSERT_EQ(expected_cgi.plmn_id.to_bytes(), nr_cgi.plmn_id.to_bytes());
  }
}

INSTANTIATE_TEST_SUITE_P(e2sm_kpm_du_meas_provider_test, e2_entity_test_with_pcap, testing::Values(g_pcap));
INSTANTIATE_TEST_SUITE_P(e2sm_kpm_du_meas_provider_test, e2sm_kpm_du_meas_provider_test, testing::Values(g_pcap));

int main(int argc, char** argv)
{
  // Check for '--enable_pcap' cmd line argument, do not use getopt as it interferes with gtest.
  for (int i = 1; i < argc; ++i) {
    std::string arg = argv[i];
    if (arg == "--enable_pcap") {
      g_enable_pcap = true;
    }
  }

  ocudulog::init();

  std::unique_ptr<task_worker_executor> pcap_exec;
  std::unique_ptr<task_worker>          pcap_worker;
  std::unique_ptr<dlt_pcap>             common_pcap_writer;

  if (g_enable_pcap) {
    pcap_worker        = std::make_unique<task_worker>("pcap_worker", 128);
    pcap_exec          = std::make_unique<task_worker_executor>(*pcap_worker);
    common_pcap_writer = create_e2ap_pcap("/tmp/e2sm_kpm_meas_provider_test.pcap", *pcap_exec);
    g_pcap             = common_pcap_writer.get();
  }

  ::testing::InitGoogleTest(&argc, argv);
  int ret = RUN_ALL_TESTS();
  return ret;
}
