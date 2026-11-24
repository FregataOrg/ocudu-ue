// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#pragma once

#include "e2sm_kpm_metric_defs.h"
#include "e2sm_kpm_utils.h"
#include "ocudu/asn1/asn1_dispatch.h"
#include "ocudu/asn1/e2sm/e2sm_kpm_ies.h"
#include "ocudu/e2/e2_du.h"
#include "ocudu/e2/e2sm/e2sm.h"
#include "ocudu/e2/e2sm/e2sm_kpm.h"
#include "ocudu/f1ap/du/f1ap_du.h"
#include "ocudu/ran/nr_cgi.h"
#include <deque>
#include <map>
#include <numeric>

namespace ocudu {

class e2sm_kpm_du_meas_provider_impl : public e2sm_kpm_meas_provider, public e2_du_metrics_notifier
{
public:
  // constructor takes logger as argument
  e2sm_kpm_du_meas_provider_impl(odu::f1ap_ue_id_translator&          f1ap_ue_id_translator,
                                 std::map<pci_t, nr_cell_global_id_t> served_cells_ = {});

  e2sm_kpm_du_meas_provider_impl(odu::f1ap_ue_id_translator&          f1ap_ue_id_translator,
                                 int                                  max_rlc_metrics_,
                                 std::map<pci_t, nr_cell_global_id_t> served_cells_ = {});

  ~e2sm_kpm_du_meas_provider_impl() = default;

  /// scheduler_ue_metrics_notifier functions.
  void report_metrics(const scheduler_cell_metrics& ue_metrics) override;
  void report_metrics(const rlc_metrics& metrics) override;

  /// Clear entries of the UEs that disconnected.
  void clear_rlc_metrics();

  /// e2sm_kpm_meas_provider functions.
  std::vector<std::string> get_supported_metric_names(e2sm_kpm_metric_level_enum level) override;

  bool is_cell_supported(const asn1::e2sm::cgi_c& cell_global_id) override;

  bool is_ue_supported(const asn1::e2sm::ue_id_c& ueid) override;

  bool is_test_cond_supported(const asn1::e2sm::test_cond_type_c& test_cond_type) override;

  bool is_metric_supported(const asn1::e2sm::meas_type_c&   meas_type,
                           const asn1::e2sm::meas_label_s&  label,
                           const e2sm_kpm_metric_level_enum level,
                           const bool&                      cell_scope) override;

  bool get_ues_matching_test_conditions(const asn1::e2sm::matching_cond_list_l& matching_cond_list,
                                        const std::optional<asn1::e2sm::cgi_c>  cell_global_id,
                                        std::vector<asn1::e2sm::ue_id_c>&       ues) override;

  bool get_ues_matching_test_conditions(const asn1::e2sm::matching_ue_cond_per_sub_list_l& matching_ue_cond_list,
                                        const std::optional<asn1::e2sm::cgi_c>             cell_global_id,
                                        std::vector<asn1::e2sm::ue_id_c>&                  ues) override;

  bool get_meas_data(const asn1::e2sm::meas_type_c&               meas_type,
                     const asn1::e2sm::label_info_list_l          label_info_list,
                     const std::vector<asn1::e2sm::ue_id_c>&      ues,
                     const std::optional<asn1::e2sm::cgi_c>       cell_global_id,
                     std::vector<asn1::e2sm::meas_record_item_c>& items) override;

private:
  typedef bool(metric_meas_getter_func_t)(const asn1::e2sm::label_info_list_l          label_info_list,
                                          const std::vector<asn1::e2sm::ue_id_c>&      ues,
                                          const std::optional<pci_t>                   cell_pci,
                                          std::vector<asn1::e2sm::meas_record_item_c>& items);

  typedef metric_meas_getter_func_t(e2sm_kpm_du_meas_provider_impl::* metric_meas_getter_func_ptr);

  struct e2sm_kpm_supported_metric_t {
    uint32_t                    supported_labels;
    uint32_t                    supported_levels;
    bool                        cell_scope_supported;
    metric_meas_getter_func_ptr func;
  };

  /// Measurements of one cell in the last granularity period.
  struct cell_meas_context {
    unsigned                          nof_prbs          = 0;
    unsigned                          nof_dl_slots      = 0;
    unsigned                          nof_ul_slots      = 0;
    unsigned                          nof_ded_preambles = 0;
    std::vector<scheduler_ue_metrics> ue_metrics;
  };

  /// Measurements of one UE and of the cell that serves it.
  struct ue_meas_context {
    const cell_meas_context*    cell    = nullptr;
    const scheduler_ue_metrics* ue_meas = nullptr;
  };

  bool check_e2sm_kpm_metrics_definitions(span<const e2sm_kpm_metric_t> metrics_defs);

  // Helper functions.
  /// Returns the PCI of the cell with the given NR-CGI, or nullopt if the E2 node does not serve it.
  std::optional<pci_t> resolve_cell(const asn1::e2sm::cgi_c& cell_global_id) const;
  /// Returns true if no cell in scope holds UE measurements.
  bool no_ue_meas_available(std::optional<pci_t> cell_pci) const;
  /// Returns the measurements of the given UE and of its cell, both nullptr if the UE is not served by a cell in scope.
  ue_meas_context find_ue_meas(uint32_t ue_index, std::optional<pci_t> cell_pci) const;
  /// Returns true if the last scheduler report that carried the given UE came from a cell in scope.
  bool ue_in_cell(uint32_t ue_index, std::optional<pci_t> cell_pci) const;
  /// Sets the C-RNTI and the NR-CGI of the serving cell in the given UE ID.
  void fill_serving_cell(asn1::e2sm::ue_id_gnb_du_s& ueid, pci_t pci, rnti_t rnti) const;
  /// Collects the ID of every UE that reported in the last granularity period, of the given cell if there is one.
  void collect_reporting_ues(std::optional<pci_t> cell_pci, std::vector<asn1::e2sm::ue_id_c>& ues) const;

  double bytes_to_kbits(double value);
  bool   handle_no_meas_data_available(const std::vector<asn1::e2sm::ue_id_c>&        ues,
                                       std::vector<asn1::e2sm::meas_record_item_c>&   items,
                                       asn1::e2sm::meas_record_item_c::types::options value_type);

  // Measurement getter functions.
  metric_meas_getter_func_t get_prb_avail_dl;
  metric_meas_getter_func_t get_prb_avail_ul;
  metric_meas_getter_func_t get_prb_used_dl;
  metric_meas_getter_func_t get_prb_used_ul;
  metric_meas_getter_func_t get_prb_use_perc_dl;
  metric_meas_getter_func_t get_prb_use_perc_ul;
  metric_meas_getter_func_t get_delay_ul;
  metric_meas_getter_func_t get_drb_rlc_packet_drop_rate_dl;
  metric_meas_getter_func_t get_drb_rlc_sdu_transmitted_volume_dl;
  metric_meas_getter_func_t get_drb_rlc_sdu_transmitted_volume_ul;
  metric_meas_getter_func_t get_drb_dl_mean_throughput;
  metric_meas_getter_func_t get_drb_ul_mean_throughput;
  metric_meas_getter_func_t get_drb_dl_rlc_sdu_latency;
  metric_meas_getter_func_t get_drb_ul_rlc_sdu_latency;
  metric_meas_getter_func_t get_prach_cell_count;

  ocudulog::basic_logger&                            logger;
  odu::f1ap_ue_id_translator&                        f1ap_ue_id_provider;
  std::map<pci_t, nr_cell_global_id_t>               served_cells;
  std::map<pci_t, cell_meas_context>                 cell_meas;
  std::map<uint32_t, pci_t>                          ue_serving_cell;
  std::map<uint16_t, std::deque<rlc_metrics>>        ue_aggr_rlc_metrics;
  std::chrono::system_clock::time_point              last_rlc_metrics_clear_time = std::chrono::system_clock::now();
  size_t                                             max_rlc_metrics             = 1;
  std::map<std::string, e2sm_kpm_supported_metric_t> supported_metrics;
};

} // namespace ocudu
