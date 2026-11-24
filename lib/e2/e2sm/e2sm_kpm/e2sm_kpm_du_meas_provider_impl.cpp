// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#include "e2sm_kpm_du_meas_provider_impl.h"

using namespace asn1::e2ap;
using namespace asn1::e2sm;
using namespace ocudu;

e2sm_kpm_du_meas_provider_impl::e2sm_kpm_du_meas_provider_impl(odu::f1ap_ue_id_translator& f1ap_ue_id_translator_,
                                                               std::map<pci_t, nr_cell_global_id_t> served_cells_) :
  logger(ocudulog::fetch_basic_logger("E2SM-KPM")),
  f1ap_ue_id_provider(f1ap_ue_id_translator_),
  served_cells(std::move(served_cells_))
{
  // Array of supported metrics.
  supported_metrics.emplace(
      "RRU.PrbAvailDl",
      e2sm_kpm_supported_metric_t{
          NO_LABEL, E2_NODE_LEVEL | UE_LEVEL, true, &e2sm_kpm_du_meas_provider_impl::get_prb_avail_dl});

  supported_metrics.emplace(
      "RRU.PrbAvailUl",
      e2sm_kpm_supported_metric_t{
          NO_LABEL, E2_NODE_LEVEL | UE_LEVEL, true, &e2sm_kpm_du_meas_provider_impl::get_prb_avail_ul});

  supported_metrics.emplace(
      "RRU.PrbUsedDl",
      e2sm_kpm_supported_metric_t{
          NO_LABEL, E2_NODE_LEVEL | UE_LEVEL, true, &e2sm_kpm_du_meas_provider_impl::get_prb_used_dl});

  supported_metrics.emplace(
      "RRU.PrbUsedUl",
      e2sm_kpm_supported_metric_t{
          NO_LABEL, E2_NODE_LEVEL | UE_LEVEL, true, &e2sm_kpm_du_meas_provider_impl::get_prb_used_ul});

  supported_metrics.emplace(
      "RRU.PrbTotDl",
      e2sm_kpm_supported_metric_t{
          NO_LABEL, E2_NODE_LEVEL | UE_LEVEL, true, &e2sm_kpm_du_meas_provider_impl::get_prb_use_perc_dl});

  supported_metrics.emplace(
      "RRU.PrbTotUl",
      e2sm_kpm_supported_metric_t{
          NO_LABEL, E2_NODE_LEVEL | UE_LEVEL, true, &e2sm_kpm_du_meas_provider_impl::get_prb_use_perc_ul});

  supported_metrics.emplace(
      "DRB.RlcSduDelayDl",
      e2sm_kpm_supported_metric_t{
          NO_LABEL, ALL_LEVELS, true, &e2sm_kpm_du_meas_provider_impl::get_drb_dl_rlc_sdu_latency});

  supported_metrics.emplace(
      "DRB.UEThpDl",
      e2sm_kpm_supported_metric_t{
          NO_LABEL, E2_NODE_LEVEL | UE_LEVEL, true, &e2sm_kpm_du_meas_provider_impl::get_drb_dl_mean_throughput});
  supported_metrics.emplace(
      "DRB.UEThpUl",
      e2sm_kpm_supported_metric_t{
          NO_LABEL, E2_NODE_LEVEL | UE_LEVEL, true, &e2sm_kpm_du_meas_provider_impl::get_drb_ul_mean_throughput});
  supported_metrics.emplace(
      "DRB.RlcPacketDropRateDl",
      e2sm_kpm_supported_metric_t{
          NO_LABEL, ALL_LEVELS, true, &e2sm_kpm_du_meas_provider_impl::get_drb_rlc_packet_drop_rate_dl});
  supported_metrics.emplace(
      "DRB.RlcSduTransmittedVolumeDL",
      e2sm_kpm_supported_metric_t{
          NO_LABEL, ALL_LEVELS, true, &e2sm_kpm_du_meas_provider_impl::get_drb_rlc_sdu_transmitted_volume_dl});
  supported_metrics.emplace(
      "DRB.RlcSduTransmittedVolumeUL",
      e2sm_kpm_supported_metric_t{
          NO_LABEL, ALL_LEVELS, true, &e2sm_kpm_du_meas_provider_impl::get_drb_rlc_sdu_transmitted_volume_ul});

  supported_metrics.emplace(
      "DRB.AirIfDelayUl",
      e2sm_kpm_supported_metric_t{NO_LABEL, ALL_LEVELS, true, &e2sm_kpm_du_meas_provider_impl::get_delay_ul});

  supported_metrics.emplace(
      "DRB.RlcDelayUl",
      e2sm_kpm_supported_metric_t{
          NO_LABEL, ALL_LEVELS, true, &e2sm_kpm_du_meas_provider_impl::get_drb_ul_rlc_sdu_latency});

  supported_metrics.emplace("RACH.PreambleDedCell",
                            e2sm_kpm_supported_metric_t{
                                NO_LABEL, E2_NODE_LEVEL, true, &e2sm_kpm_du_meas_provider_impl::get_prach_cell_count});

  // Check if the supported metrics are matching e2sm_kpm metrics definitions.
  check_e2sm_kpm_metrics_definitions(get_e2sm_kpm_28_552_metrics());
  check_e2sm_kpm_metrics_definitions(get_e2sm_kpm_oran_metrics());
}

e2sm_kpm_du_meas_provider_impl::e2sm_kpm_du_meas_provider_impl(odu::f1ap_ue_id_translator& f1ap_ue_id_translator_,
                                                               int                         max_rlc_metrics_,
                                                               std::map<pci_t, nr_cell_global_id_t> served_cells_) :
  e2sm_kpm_du_meas_provider_impl(f1ap_ue_id_translator_, std::move(served_cells_))
{
  max_rlc_metrics = max_rlc_metrics_;
}

bool e2sm_kpm_du_meas_provider_impl::check_e2sm_kpm_metrics_definitions(span<const e2sm_kpm_metric_t> metric_defs)
{
  std::string metric_name;
  auto        name_matches = [&metric_name](const e2sm_kpm_metric_t& x) {
    return (x.name == metric_name.c_str() or x.name == metric_name);
  };

  for (auto& supported_metric : supported_metrics) {
    metric_name = supported_metric.first;
    auto it     = std::find_if(metric_defs.begin(), metric_defs.end(), name_matches);
    if (it == metric_defs.end()) {
      continue;
    }

    if (supported_metric.second.supported_labels & ~(it->optional_labels | e2sm_kpm_label_enum::NO_LABEL)) {
      logger.debug("Wrong definition of the supported metric: \"{}\", labels cannot be supported.", metric_name);
    }

    if (supported_metric.second.supported_levels & ~it->optional_levels) {
      logger.debug("Wrong definition of the supported metric: \"{}\", level cannot be supported.", metric_name);
    }

    if (is_cell_id_required(*it) and not supported_metric.second.cell_scope_supported) {
      logger.debug("Wrong definition of the supported metric: \"{}\", cell scope has to be supported.",
                   metric_name.c_str());
    }
  }
  return true;
}

void e2sm_kpm_du_meas_provider_impl::report_metrics(const scheduler_cell_metrics& cell_metrics)
{
  // Every cell reports on its own, so only the entry of the reporting cell is refreshed.
  cell_meas_context& cell = cell_meas[cell_metrics.pci];
  cell.nof_prbs           = cell_metrics.nof_prbs;
  cell.nof_dl_slots       = cell_metrics.nof_dl_slots;
  cell.nof_ul_slots       = cell_metrics.nof_ul_slots;
  cell.nof_ded_preambles  = cell_metrics.total_prach_preambles;
  cell.ue_metrics         = cell_metrics.ue_metrics;
  // RLC measurements carry no cell, so the cell a UE is last seen on is kept for as long as the UE lives.
  for (const scheduler_ue_metrics& ue_meas : cell_metrics.ue_metrics) {
    ue_serving_cell[static_cast<uint32_t>(ue_meas.ue_index)] = cell_metrics.pci;
  }
  // Scheduler metrics are always delivered, RLC only when UEs are present to clear RLC history.
  clear_rlc_metrics();
}

bool e2sm_kpm_du_meas_provider_impl::no_ue_meas_available(std::optional<pci_t> cell_pci) const
{
  for (const auto& [pci, cell] : cell_meas) {
    if (cell_pci.has_value() and pci != cell_pci.value()) {
      continue;
    }
    if (not cell.ue_metrics.empty()) {
      return false;
    }
  }
  return true;
}

e2sm_kpm_du_meas_provider_impl::ue_meas_context
e2sm_kpm_du_meas_provider_impl::find_ue_meas(uint32_t ue_index, std::optional<pci_t> cell_pci) const
{
  for (const auto& [pci, cell] : cell_meas) {
    if (cell_pci.has_value() and pci != cell_pci.value()) {
      continue;
    }
    for (const auto& ue_meas : cell.ue_metrics) {
      if (static_cast<uint32_t>(ue_meas.ue_index) == ue_index) {
        return {&cell, &ue_meas};
      }
    }
  }
  return {};
}

bool e2sm_kpm_du_meas_provider_impl::ue_in_cell(uint32_t ue_index, std::optional<pci_t> cell_pci) const
{
  if (not cell_pci.has_value()) {
    return true;
  }
  auto ue = ue_serving_cell.find(ue_index);
  return ue != ue_serving_cell.end() and ue->second == cell_pci.value();
}

void e2sm_kpm_du_meas_provider_impl::report_metrics(const rlc_metrics& metrics)
{
  logger.debug("Received RLC metrics: ue={} {}.", metrics.ue_index, metrics.rb_id.get_drb_id());
  ue_aggr_rlc_metrics[metrics.ue_index].push_back(metrics);
  if (ue_aggr_rlc_metrics[metrics.ue_index].size() > max_rlc_metrics) {
    ue_aggr_rlc_metrics[metrics.ue_index].pop_front();
  }
}

void e2sm_kpm_du_meas_provider_impl::clear_rlc_metrics()
{
  // Check if enough time has passed since last clear (at least 1 second)
  auto current_time = std::chrono::system_clock::now();
  auto time_since_last_clear =
      std::chrono::duration_cast<std::chrono::milliseconds>(current_time - last_rlc_metrics_clear_time);

  if (time_since_last_clear.count() <= 1000) {
    return;
  }

  last_rlc_metrics_clear_time = current_time;
  for (auto ue = ue_serving_cell.begin(); ue != ue_serving_cell.end();) {
    if (f1ap_ue_id_provider.get_gnb_du_ue_f1ap_id(to_du_ue_index(ue->first)) == gnb_du_ue_f1ap_id_t::invalid) {
      ue = ue_serving_cell.erase(ue);
    } else {
      ++ue;
    }
  }
  auto it = ue_aggr_rlc_metrics.begin();
  while (it != ue_aggr_rlc_metrics.end()) {
    du_ue_index_t       ue_index   = to_du_ue_index(it->first);
    gnb_du_ue_f1ap_id_t ue_f1ap_id = f1ap_ue_id_provider.get_gnb_du_ue_f1ap_id(ue_index);
    if (ue_f1ap_id == gnb_du_ue_f1ap_id_t::invalid) {
      it = ue_aggr_rlc_metrics.erase(it);
    } else {
      ++it;
    }
  }
}

std::vector<std::string> e2sm_kpm_du_meas_provider_impl::get_supported_metric_names(e2sm_kpm_metric_level_enum level)
{
  std::vector<std::string> metrics;
  for (auto& m : supported_metrics) {
    if ((level & E2_NODE_LEVEL) and (m.second.supported_levels & E2_NODE_LEVEL)) {
      metrics.push_back(m.first);
    } else if ((level & UE_LEVEL) and (m.second.supported_levels & UE_LEVEL)) {
      metrics.push_back(m.first);
    }
  }
  return metrics;
}

std::optional<pci_t> e2sm_kpm_du_meas_provider_impl::resolve_cell(const asn1::e2sm::cgi_c& cell_global_id) const
{
  if (cell_global_id.type() != asn1::e2sm::cgi_c::types_opts::nr_cgi) {
    return std::nullopt;
  }
  const asn1::e2sm::nr_cgi_s& asn1_cgi = cell_global_id.nr_cgi();

  auto plmn = plmn_identity::from_bytes(asn1_cgi.plmn_id.to_bytes());
  if (not plmn.has_value()) {
    return std::nullopt;
  }
  auto nci = nr_cell_identity::create(asn1_cgi.nr_cell_id.to_number());
  if (not nci.has_value()) {
    return std::nullopt;
  }

  nr_cell_global_id_t cgi{plmn.value(), nci.value()};
  for (const auto& [pci, served_cgi] : served_cells) {
    if (served_cgi == cgi) {
      return pci;
    }
  }
  return std::nullopt;
}

bool e2sm_kpm_du_meas_provider_impl::is_cell_supported(const asn1::e2sm::cgi_c& cell_global_id)
{
  return resolve_cell(cell_global_id).has_value();
}

bool e2sm_kpm_du_meas_provider_impl::is_ue_supported(const asn1::e2sm::ue_id_c& ueid)
{
  // TODO: check if UE is supported
  return true;
}

bool e2sm_kpm_du_meas_provider_impl::is_test_cond_supported(const asn1::e2sm::test_cond_type_c& test_cond_type)
{
  // TODO: check if test condition is supported
  return true;
}

bool e2sm_kpm_du_meas_provider_impl::is_metric_supported(const asn1::e2sm::meas_type_c&   meas_type,
                                                         const asn1::e2sm::meas_label_s&  label,
                                                         const e2sm_kpm_metric_level_enum level,
                                                         const bool&                      cell_scope)
{
  if (meas_type.type() != meas_type_c::types::meas_name) {
    logger.debug("Only measurement names are supported.");
    return false;
  }
  if (!label.no_label_present) {
    logger.debug("Currently only NO_LABEL metric supported.");
    return false;
  }

  for (auto& metric : supported_metrics) {
    if (strcmp(meas_type.meas_name().to_string().c_str(), metric.first.c_str()) == 0) {
      return true;
    }
  }

  // TODO: check if metric supported with required label, level and cell_scope
  return false;
}

void e2sm_kpm_du_meas_provider_impl::fill_serving_cell(asn1::e2sm::ue_id_gnb_du_s& ueid, pci_t pci, rnti_t rnti) const
{
  auto cell = served_cells.find(pci);
  if (cell == served_cells.end()) {
    return;
  }
  ueid.cell_rnti.set_present();
  ueid.cell_rnti->c_rnti       = to_underlying(rnti);
  asn1::e2sm::nr_cgi_s& nr_cgi = ueid.cell_rnti->cell_global_id.set_nr_cgi();
  nr_cgi.plmn_id               = cell->second.plmn_id.to_bytes();
  nr_cgi.nr_cell_id.from_number(cell->second.nci.value());
}

void e2sm_kpm_du_meas_provider_impl::collect_reporting_ues(std::optional<pci_t>              cell_pci,
                                                           std::vector<asn1::e2sm::ue_id_c>& ues) const
{
  // The scheduler measurements carry the PCI and the C-RNTI that the serving cell of a UE is reported with.
  for (const auto& [pci, cell] : cell_meas) {
    if (cell_pci.has_value() and pci != cell_pci.value()) {
      continue;
    }
    for (const scheduler_ue_metrics& ue_meas : cell.ue_metrics) {
      std::optional<gnb_cu_ue_f1ap_id_t> gnb_cu_ue_f1ap_id =
          f1ap_ue_id_provider.get_gnb_cu_ue_f1ap_id(ue_meas.ue_index);
      if (not gnb_cu_ue_f1ap_id.has_value()) {
        continue;
      }
      ue_id_c        ueid;
      ue_id_gnb_du_s ueid_gnb_du{};
      ueid_gnb_du.gnb_cu_ue_f1ap_id = to_underlying(gnb_cu_ue_f1ap_id.value());
      ueid_gnb_du.ran_ue_id_present = false;
      fill_serving_cell(ueid_gnb_du, pci, ue_meas.rnti);
      ueid.set_gnb_du_ue_id() = ueid_gnb_du;
      ues.push_back(ueid);
    }
  }
}

bool e2sm_kpm_du_meas_provider_impl::get_ues_matching_test_conditions(
    const asn1::e2sm::matching_cond_list_l& matching_cond_list,
    const std::optional<asn1::e2sm::cgi_c>  cell_global_id,
    std::vector<asn1::e2sm::ue_id_c>&       ues)
{
  // TODO: add test condition checking, now return all UEs
  collect_reporting_ues(cell_global_id.has_value() ? resolve_cell(cell_global_id.value()) : std::nullopt, ues);
  return true;
}

bool e2sm_kpm_du_meas_provider_impl::get_ues_matching_test_conditions(
    const asn1::e2sm::matching_ue_cond_per_sub_list_l& matching_ue_cond_list,
    const std::optional<asn1::e2sm::cgi_c>             cell_global_id,
    std::vector<asn1::e2sm::ue_id_c>&                  ues)
{
  // TODO: add test condition checking, now return all UEs
  collect_reporting_ues(cell_global_id.has_value() ? resolve_cell(cell_global_id.value()) : std::nullopt, ues);
  return true;
}

bool e2sm_kpm_du_meas_provider_impl::get_meas_data(const asn1::e2sm::meas_type_c&               meas_type,
                                                   const asn1::e2sm::label_info_list_l          label_info_list,
                                                   const std::vector<asn1::e2sm::ue_id_c>&      ues,
                                                   const std::optional<asn1::e2sm::cgi_c>       cell_global_id,
                                                   std::vector<asn1::e2sm::meas_record_item_c>& items)
{
  metric_meas_getter_func_ptr metric_meas_getter_func;
  auto                        it = supported_metrics.find(meas_type.meas_name().to_string().c_str());
  if (it == supported_metrics.end()) {
    logger.debug("Metric {} not supported.", meas_type.meas_name().to_string());
    return false;
  }
  metric_meas_getter_func = it->second.func;
  ocudu_assert(metric_meas_getter_func != nullptr, "Metric getter function cannot be empty.");

  // An action that names no cell covers every cell the DU serves.
  std::optional<pci_t> cell_pci;
  if (cell_global_id.has_value()) {
    cell_pci = resolve_cell(cell_global_id.value());
    if (not cell_pci.has_value()) {
      logger.debug("Metric {} requested for a cell that the E2 node does not serve.",
                   meas_type.meas_name().to_string());
      return false;
    }
  }
  return (this->*metric_meas_getter_func)(label_info_list, ues, cell_pci, items);
}

bool e2sm_kpm_du_meas_provider_impl::handle_no_meas_data_available(
    const std::vector<asn1::e2sm::ue_id_c>&        ues,
    std::vector<asn1::e2sm::meas_record_item_c>&   items,
    asn1::e2sm::meas_record_item_c::types::options value_type)
{
  if (ues.empty()) {
    // Fill with zero if E2 Node Measurement (Report Style 1)
    meas_record_item_c meas_record_item;
    if (value_type == asn1::e2sm::meas_record_item_c::types::options::integer) {
      meas_record_item.set_integer() = 0;
    } else if (value_type == asn1::e2sm::meas_record_item_c::types::options::real) {
      meas_record_item.set_real();
      meas_record_item.real().value = 0;
    } else if (value_type == asn1::e2sm::meas_record_item_c::types::options::not_satisfied) {
      meas_record_item.set_not_satisfied();
    } else {
      meas_record_item.set_no_value();
    }
    items.push_back(meas_record_item);
    return true;
  }
  return false;
}

bool e2sm_kpm_du_meas_provider_impl::get_prb_avail_dl(const asn1::e2sm::label_info_list_l          label_info_list,
                                                      const std::vector<asn1::e2sm::ue_id_c>&      ues,
                                                      const std::optional<pci_t>                   cell_pci,
                                                      std::vector<asn1::e2sm::meas_record_item_c>& items)
{
  bool meas_collected = false;
  // Cell-level metric: available without UEs.
  unsigned nof_prbs_in_scope = 0;
  for (const auto& [pci, cell] : cell_meas) {
    if (cell_pci.has_value() and pci != cell_pci.value()) {
      continue;
    }
    nof_prbs_in_scope += cell.nof_prbs;
  }
  if (nof_prbs_in_scope == 0) {
    return handle_no_meas_data_available(ues, items, asn1::e2sm::meas_record_item_c::types::options::integer);
  }
  if ((label_info_list.size() > 1 or
       (label_info_list.size() == 1 and not label_info_list[0].meas_label.no_label_present))) {
    logger.debug("Metric: RRU.PrbAvailDl supports only NO_LABEL label.");
    return meas_collected;
  }
  int avail_dl_prbs = 0;
  for (const auto& [pci, cell] : cell_meas) {
    if (cell_pci.has_value() and pci != cell_pci.value()) {
      continue;
    }
    unsigned sum_dl_prbs_used = std::accumulate(
        cell.ue_metrics.begin(), cell.ue_metrics.end(), 0u, [](unsigned sum, const scheduler_ue_metrics& metric) {
          return sum + metric.tot_pdsch_prbs_used;
        });
    int mean_dl_prbs_used = cell.nof_dl_slots > 0 ? static_cast<int>(sum_dl_prbs_used / cell.nof_dl_slots) : 0;
    avail_dl_prbs += std::max(static_cast<int>(cell.nof_prbs) - mean_dl_prbs_used, 0);
  }

  for (size_t i = 0; i < std::max(ues.size(), size_t(1)); ++i) {
    meas_record_item_c meas_record_item;
    meas_record_item.set_integer() = avail_dl_prbs;
    items.push_back(meas_record_item);
    meas_collected = true;
  }

  return meas_collected;
}

bool e2sm_kpm_du_meas_provider_impl::get_prb_avail_ul(const asn1::e2sm::label_info_list_l          label_info_list,
                                                      const std::vector<asn1::e2sm::ue_id_c>&      ues,
                                                      const std::optional<pci_t>                   cell_pci,
                                                      std::vector<asn1::e2sm::meas_record_item_c>& items)
{
  bool meas_collected = false;
  // Cell-level metric: available without UEs.
  unsigned nof_prbs_in_scope = 0;
  for (const auto& [pci, cell] : cell_meas) {
    if (cell_pci.has_value() and pci != cell_pci.value()) {
      continue;
    }
    nof_prbs_in_scope += cell.nof_prbs;
  }
  if (nof_prbs_in_scope == 0) {
    return handle_no_meas_data_available(ues, items, asn1::e2sm::meas_record_item_c::types::options::integer);
  }
  if ((label_info_list.size() > 1 or
       (label_info_list.size() == 1 and not label_info_list[0].meas_label.no_label_present))) {
    logger.debug("Metric: RRU.PrbAvailUl supports only NO_LABEL label.");
    return meas_collected;
  }
  int avail_ul_prbs = 0;
  for (const auto& [pci, cell] : cell_meas) {
    if (cell_pci.has_value() and pci != cell_pci.value()) {
      continue;
    }
    unsigned sum_ul_prbs_used = std::accumulate(
        cell.ue_metrics.begin(), cell.ue_metrics.end(), 0u, [](unsigned sum, const scheduler_ue_metrics& metric) {
          return sum + metric.tot_pusch_prbs_used;
        });
    int mean_ul_prbs_used = cell.nof_ul_slots > 0 ? static_cast<int>(sum_ul_prbs_used / cell.nof_ul_slots) : 0;
    avail_ul_prbs += std::max(static_cast<int>(cell.nof_prbs) - mean_ul_prbs_used, 0);
  }

  for (size_t i = 0; i < std::max(ues.size(), size_t(1)); ++i) {
    meas_record_item_c meas_record_item;
    meas_record_item.set_integer() = avail_ul_prbs;
    items.push_back(meas_record_item);
    meas_collected = true;
  }

  return meas_collected;
}

bool e2sm_kpm_du_meas_provider_impl::get_prb_used_dl(const asn1::e2sm::label_info_list_l          label_info_list,
                                                     const std::vector<asn1::e2sm::ue_id_c>&      ues,
                                                     const std::optional<pci_t>                   cell_pci,
                                                     std::vector<asn1::e2sm::meas_record_item_c>& items)
{
  bool meas_collected = false;
  if (no_ue_meas_available(cell_pci)) {
    return handle_no_meas_data_available(ues, items, asn1::e2sm::meas_record_item_c::types::options::integer);
  }
  if ((label_info_list.size() > 1 or
       (label_info_list.size() == 1 and not label_info_list[0].meas_label.no_label_present))) {
    logger.debug("Metric: RRU.PrbUsedDl supports only NO_LABEL label.");
    return meas_collected;
  }

  if (ues.empty()) {
    unsigned dl_prbs_used = 0;
    for (const auto& [pci, cell] : cell_meas) {
      if (cell_pci.has_value() and pci != cell_pci.value()) {
        continue;
      }
      unsigned sum_dl_prbs = std::accumulate(
          cell.ue_metrics.begin(), cell.ue_metrics.end(), 0u, [](unsigned sum, const scheduler_ue_metrics& metric) {
            return sum + metric.tot_pdsch_prbs_used;
          });
      dl_prbs_used += cell.nof_dl_slots > 0 ? sum_dl_prbs / cell.nof_dl_slots : 0;
    }
    meas_record_item_c meas_record_item;
    meas_record_item.set_integer() = dl_prbs_used;
    items.push_back(meas_record_item);
    meas_collected = true;
  }

  for (auto& ue : ues) {
    gnb_cu_ue_f1ap_id_t gnb_cu_ue_f1ap_id = int_to_gnb_cu_ue_f1ap_id(ue.gnb_du_ue_id().gnb_cu_ue_f1ap_id);
    uint32_t            ue_idx            = f1ap_ue_id_provider.get_ue_index(gnb_cu_ue_f1ap_id);
    ue_meas_context     ue_meas           = find_ue_meas(ue_idx, cell_pci);
    meas_record_item_c  meas_record_item;
    if (ue_idx != du_ue_index_t::INVALID_DU_UE_INDEX && ue_meas.ue_meas != nullptr) {
      unsigned ue_mean_dl_prbs_used =
          ue_meas.cell->nof_dl_slots > 0 ? ue_meas.ue_meas->tot_pdsch_prbs_used / ue_meas.cell->nof_dl_slots : 0;
      meas_record_item.set_integer() = ue_mean_dl_prbs_used;
    } else {
      meas_record_item.set_no_value();
    }
    items.push_back(meas_record_item);
    meas_collected = true;
  }

  return meas_collected;
}

bool e2sm_kpm_du_meas_provider_impl::get_prb_used_ul(const asn1::e2sm::label_info_list_l          label_info_list,
                                                     const std::vector<asn1::e2sm::ue_id_c>&      ues,
                                                     const std::optional<pci_t>                   cell_pci,
                                                     std::vector<asn1::e2sm::meas_record_item_c>& items)
{
  bool meas_collected = false;
  if (no_ue_meas_available(cell_pci)) {
    return handle_no_meas_data_available(ues, items, asn1::e2sm::meas_record_item_c::types::options::integer);
  }
  if ((label_info_list.size() > 1 or
       (label_info_list.size() == 1 and not label_info_list[0].meas_label.no_label_present))) {
    logger.debug("Metric: RRU.PrbUsedUl supports only NO_LABEL label.");
    return meas_collected;
  }

  if (ues.empty()) {
    unsigned ul_prbs_used = 0;
    for (const auto& [pci, cell] : cell_meas) {
      if (cell_pci.has_value() and pci != cell_pci.value()) {
        continue;
      }
      unsigned sum_ul_prbs = std::accumulate(
          cell.ue_metrics.begin(), cell.ue_metrics.end(), 0u, [](unsigned sum, const scheduler_ue_metrics& metric) {
            return sum + metric.tot_pusch_prbs_used;
          });
      ul_prbs_used += cell.nof_ul_slots > 0 ? sum_ul_prbs / cell.nof_ul_slots : 0;
    }
    meas_record_item_c meas_record_item;
    meas_record_item.set_integer() = ul_prbs_used;
    items.push_back(meas_record_item);
    meas_collected = true;
  }

  for (auto& ue : ues) {
    gnb_cu_ue_f1ap_id_t gnb_cu_ue_f1ap_id = int_to_gnb_cu_ue_f1ap_id(ue.gnb_du_ue_id().gnb_cu_ue_f1ap_id);
    uint32_t            ue_idx            = f1ap_ue_id_provider.get_ue_index(gnb_cu_ue_f1ap_id);
    ue_meas_context     ue_meas           = find_ue_meas(ue_idx, cell_pci);
    meas_record_item_c  meas_record_item;
    if (ue_idx != du_ue_index_t::INVALID_DU_UE_INDEX && ue_meas.ue_meas != nullptr) {
      unsigned ue_mean_ul_prbs_used =
          ue_meas.cell->nof_ul_slots > 0 ? ue_meas.ue_meas->tot_pusch_prbs_used / ue_meas.cell->nof_ul_slots : 0;
      meas_record_item.set_integer() = ue_mean_ul_prbs_used;
    } else {
      meas_record_item.set_no_value();
    }
    items.push_back(meas_record_item);
    meas_collected = true;
  }

  return meas_collected;
}

bool e2sm_kpm_du_meas_provider_impl::get_prb_use_perc_dl(const asn1::e2sm::label_info_list_l          label_info_list,
                                                         const std::vector<asn1::e2sm::ue_id_c>&      ues,
                                                         const std::optional<pci_t>                   cell_pci,
                                                         std::vector<asn1::e2sm::meas_record_item_c>& items)
{
  bool meas_collected = false;
  if (no_ue_meas_available(cell_pci)) {
    return handle_no_meas_data_available(ues, items, asn1::e2sm::meas_record_item_c::types::options::integer);
  }
  if ((label_info_list.size() > 1 or
       (label_info_list.size() == 1 and not label_info_list[0].meas_label.no_label_present))) {
    logger.debug("Metric: RRU.PrbTotDl supports only NO_LABEL label.");
    return meas_collected;
  }

  if (ues.empty()) {
    // Cell-level usage: the PRBs the cell uses over the PRBs it offers.
    unsigned mean_dl_prbs_used = 0;
    unsigned nof_prbs          = 0;
    for (const auto& [pci, cell] : cell_meas) {
      if (cell_pci.has_value() and pci != cell_pci.value()) {
        continue;
      }
      unsigned sum_dl_prbs_used = std::accumulate(
          cell.ue_metrics.begin(), cell.ue_metrics.end(), 0u, [](unsigned sum, const scheduler_ue_metrics& metric) {
            return sum + metric.tot_pdsch_prbs_used;
          });
      mean_dl_prbs_used += cell.nof_dl_slots > 0 ? sum_dl_prbs_used / cell.nof_dl_slots : 0;
      nof_prbs += cell.nof_prbs;
    }
    meas_record_item_c meas_record_item;
    meas_record_item.set_integer() = nof_prbs > 0 ? mean_dl_prbs_used * 100 / nof_prbs : 0;
    items.push_back(meas_record_item);
    meas_collected = true;
  }

  for (auto& ue : ues) {
    gnb_cu_ue_f1ap_id_t gnb_cu_ue_f1ap_id = int_to_gnb_cu_ue_f1ap_id(ue.gnb_du_ue_id().gnb_cu_ue_f1ap_id);
    uint32_t            ue_idx            = f1ap_ue_id_provider.get_ue_index(gnb_cu_ue_f1ap_id);
    ue_meas_context     ue_meas           = find_ue_meas(ue_idx, cell_pci);
    meas_record_item_c  meas_record_item;
    if (ue_idx != du_ue_index_t::INVALID_DU_UE_INDEX && ue_meas.ue_meas != nullptr) {
      unsigned ue_mean_dl_prbs_used =
          ue_meas.cell->nof_dl_slots > 0 ? ue_meas.ue_meas->tot_pdsch_prbs_used / ue_meas.cell->nof_dl_slots : 0;
      meas_record_item.set_integer() =
          ue_meas.cell->nof_prbs > 0 ? ue_mean_dl_prbs_used * 100 / ue_meas.cell->nof_prbs : 0;
    } else {
      meas_record_item.set_no_value();
    }
    items.push_back(meas_record_item);
    meas_collected = true;
  }

  return meas_collected;
}

bool e2sm_kpm_du_meas_provider_impl::get_prb_use_perc_ul(const asn1::e2sm::label_info_list_l          label_info_list,
                                                         const std::vector<asn1::e2sm::ue_id_c>&      ues,
                                                         const std::optional<pci_t>                   cell_pci,
                                                         std::vector<asn1::e2sm::meas_record_item_c>& items)
{
  bool meas_collected = false;
  if (no_ue_meas_available(cell_pci)) {
    return handle_no_meas_data_available(ues, items, asn1::e2sm::meas_record_item_c::types::options::integer);
  }
  if ((label_info_list.size() > 1 or
       (label_info_list.size() == 1 and not label_info_list[0].meas_label.no_label_present))) {
    logger.debug("Metric: RRU.PrbTotUl supports only NO_LABEL label.");
    return meas_collected;
  }
  if (ues.empty()) {
    // Cell-level usage: the PRBs the cell uses over the PRBs it offers.
    unsigned mean_ul_prbs_used = 0;
    unsigned nof_prbs          = 0;
    for (const auto& [pci, cell] : cell_meas) {
      if (cell_pci.has_value() and pci != cell_pci.value()) {
        continue;
      }
      unsigned sum_ul_prbs_used = std::accumulate(
          cell.ue_metrics.begin(), cell.ue_metrics.end(), 0u, [](unsigned sum, const scheduler_ue_metrics& metric) {
            return sum + metric.tot_pusch_prbs_used;
          });
      mean_ul_prbs_used += cell.nof_ul_slots > 0 ? sum_ul_prbs_used / cell.nof_ul_slots : 0;
      nof_prbs += cell.nof_prbs;
    }
    meas_record_item_c meas_record_item;
    meas_record_item.set_integer() = nof_prbs > 0 ? mean_ul_prbs_used * 100 / nof_prbs : 0;
    items.push_back(meas_record_item);
    meas_collected = true;
  }

  for (auto& ue : ues) {
    gnb_cu_ue_f1ap_id_t gnb_cu_ue_f1ap_id = int_to_gnb_cu_ue_f1ap_id(ue.gnb_du_ue_id().gnb_cu_ue_f1ap_id);
    uint32_t            ue_idx            = f1ap_ue_id_provider.get_ue_index(gnb_cu_ue_f1ap_id);
    ue_meas_context     ue_meas           = find_ue_meas(ue_idx, cell_pci);
    meas_record_item_c  meas_record_item;
    if (ue_idx != du_ue_index_t::INVALID_DU_UE_INDEX && ue_meas.ue_meas != nullptr) {
      unsigned ue_mean_ul_prbs_used =
          ue_meas.cell->nof_ul_slots > 0 ? ue_meas.ue_meas->tot_pusch_prbs_used / ue_meas.cell->nof_ul_slots : 0;
      meas_record_item.set_integer() =
          ue_meas.cell->nof_prbs > 0 ? ue_mean_ul_prbs_used * 100 / ue_meas.cell->nof_prbs : 0;
    } else {
      meas_record_item.set_no_value();
    }
    items.push_back(meas_record_item);
    meas_collected = true;
  }

  return meas_collected;
}
bool e2sm_kpm_du_meas_provider_impl::get_delay_ul(const asn1::e2sm::label_info_list_l          label_info_list,
                                                  const std::vector<asn1::e2sm::ue_id_c>&      ues,
                                                  const std::optional<pci_t>                   cell_pci,
                                                  std::vector<asn1::e2sm::meas_record_item_c>& items)
{
  bool meas_collected = false;
  if (no_ue_meas_available(cell_pci)) {
    return handle_no_meas_data_available(ues, items, asn1::e2sm::meas_record_item_c::types::options::no_value);
  }

  if ((label_info_list.size() > 1 or
       (label_info_list.size() == 1 and not label_info_list[0].meas_label.no_label_present))) {
    logger.debug("Metric: DRB.AirIfDelayUl supports only NO_LABEL label.");
    return meas_collected;
  }

  if (ues.empty()) {
    float    sum_ul_delay_ms = 0.0f;
    unsigned nof_ues         = 0;
    for (const auto& [pci, cell] : cell_meas) {
      if (cell_pci.has_value() and pci != cell_pci.value()) {
        continue;
      }
      sum_ul_delay_ms += std::accumulate(
          cell.ue_metrics.begin(), cell.ue_metrics.end(), 0.0f, [](float sum, const scheduler_ue_metrics& metric) {
            return sum + metric.avg_crc_delay_ms.value_or(0.0f);
          });
      nof_ues += cell.ue_metrics.size();
    }
    float              mean_ul_delay_ms = nof_ues > 0 ? sum_ul_delay_ms / static_cast<float>(nof_ues) : 0.0f;
    meas_record_item_c meas_record_item;
    if (mean_ul_delay_ms) {
      meas_record_item.set_real().value = mean_ul_delay_ms * 10; // unit is 0.1ms
    } else {
      meas_record_item.set_no_value();
    }
    items.push_back(meas_record_item);
    meas_collected = true;
  }

  for (auto& ue : ues) {
    gnb_cu_ue_f1ap_id_t gnb_cu_ue_f1ap_id = int_to_gnb_cu_ue_f1ap_id(ue.gnb_du_ue_id().gnb_cu_ue_f1ap_id);
    uint32_t            ue_idx            = f1ap_ue_id_provider.get_ue_index(gnb_cu_ue_f1ap_id);
    ue_meas_context     ue_meas           = find_ue_meas(ue_idx, cell_pci);
    meas_record_item_c  meas_record_item;
    if (ue_idx != du_ue_index_t::INVALID_DU_UE_INDEX && ue_meas.ue_meas != nullptr) {
      if (ue_meas.ue_meas->avg_crc_delay_ms.has_value()) {
        meas_record_item.set_real().value = (ue_meas.ue_meas->avg_crc_delay_ms.value() * 10); // unit is 0.1ms
      } else {
        meas_record_item.set_no_value();
      }
    } else {
      meas_record_item.set_no_value();
    }
    items.push_back(meas_record_item);
    meas_collected = true;
  }

  return meas_collected;
}

bool e2sm_kpm_du_meas_provider_impl::get_prach_cell_count(const asn1::e2sm::label_info_list_l          label_info_list,
                                                          const std::vector<asn1::e2sm::ue_id_c>&      ues,
                                                          const std::optional<pci_t>                   cell_pci,
                                                          std::vector<asn1::e2sm::meas_record_item_c>& items)
{
  bool meas_collected = false;
  if (no_ue_meas_available(cell_pci)) {
    return handle_no_meas_data_available(ues, items, asn1::e2sm::meas_record_item_c::types::options::integer);
  }

  if ((label_info_list.size() > 1 or
       (label_info_list.size() == 1 and not label_info_list[0].meas_label.no_label_present))) {
    logger.debug("Metric: RACH.PreambleDedCell supports only NO_LABEL label.");
    return meas_collected;
  }
  unsigned nof_ded_preambles = 0;
  for (const auto& [pci, cell] : cell_meas) {
    if (cell_pci.has_value() and pci != cell_pci.value()) {
      continue;
    }
    nof_ded_preambles += cell.nof_ded_preambles;
  }
  meas_record_item_c meas_record_item;
  meas_record_item.set_integer() = nof_ded_preambles;
  items.push_back(meas_record_item);
  meas_collected = true;

  return meas_collected;
}

double e2sm_kpm_du_meas_provider_impl::bytes_to_kbits(double value)
{
  constexpr unsigned nof_bits_per_byte = 8;
  return (nof_bits_per_byte * value / 1e3);
}

bool e2sm_kpm_du_meas_provider_impl::get_drb_dl_mean_throughput(const asn1::e2sm::label_info_list_l     label_info_list,
                                                                const std::vector<asn1::e2sm::ue_id_c>& ues,
                                                                const std::optional<pci_t>              cell_pci,
                                                                std::vector<asn1::e2sm::meas_record_item_c>& items)
{
  bool meas_collected = false;
  if (ue_aggr_rlc_metrics.empty()) {
    return handle_no_meas_data_available(ues, items, asn1::e2sm::meas_record_item_c::types::options::real);
  }
  if ((label_info_list.size() > 1 or
       (label_info_list.size() == 1 and not label_info_list[0].meas_label.no_label_present))) {
    logger.debug("Metric: DRB.UEThpDl supports only NO_LABEL label.");
    return meas_collected;
  }
  double                     seconds = 1;
  std::map<uint16_t, double> ue_throughput;
  for (auto& ue : ue_aggr_rlc_metrics) {
    if (not ue_in_cell(ue.first, cell_pci)) {
      continue;
    }
    size_t num_pdu_bytes_with_segmentation;
    if (std::holds_alternative<rlc_um_tx_metrics_lower>(ue.second.front().tx.tx_low.mode_specific)) {
      // get average from queue
      num_pdu_bytes_with_segmentation =
          std::accumulate(ue.second.begin(), ue.second.end(), size_t{0}, [](size_t sum, const rlc_metrics& metric) {
            auto& um = std::get<rlc_um_tx_metrics_lower>(metric.tx.tx_low.mode_specific);
            return sum + um.num_pdu_bytes_with_segmentation;
          });
      num_pdu_bytes_with_segmentation /= ue.second.size();
    } else if (std::holds_alternative<rlc_am_tx_metrics_lower>(ue.second.front().tx.tx_low.mode_specific)) {
      num_pdu_bytes_with_segmentation =
          std::accumulate(ue.second.begin(), ue.second.end(), size_t{0}, [](size_t sum, const rlc_metrics& metric) {
            auto& am = std::get<rlc_am_tx_metrics_lower>(metric.tx.tx_low.mode_specific);
            return sum + am.num_pdu_bytes_with_segmentation;
          });
      num_pdu_bytes_with_segmentation /= ue.second.size();
    } else {
      num_pdu_bytes_with_segmentation = 0;
    }
    auto num_pdu_bytes_no_segmentation =
        std::accumulate(ue.second.begin(), ue.second.end(), size_t{0}, [](size_t sum, const rlc_metrics& metric) {
          return sum + metric.tx.tx_low.num_pdu_bytes_no_segmentation;
        });
    num_pdu_bytes_no_segmentation /= ue.second.size();
    seconds = (float)std::chrono::duration_cast<std::chrono::milliseconds>(ue.second.back().metrics_period).count() /
              (float)1000;
    ue_throughput[ue.first] = bytes_to_kbits(num_pdu_bytes_no_segmentation + num_pdu_bytes_with_segmentation) / seconds;
  }
  if (ues.empty()) {
    meas_record_item_c meas_record_item;
    double             total_throughput = 0;
    for (auto& ue : ue_throughput) {
      total_throughput += ue.second;
    }
    meas_record_item.set_real().value = total_throughput;
    items.push_back(meas_record_item);
    meas_collected = true;
  }

  for (auto& ue : ues) {
    meas_record_item_c  meas_record_item;
    gnb_cu_ue_f1ap_id_t gnb_cu_ue_f1ap_id = int_to_gnb_cu_ue_f1ap_id(ue.gnb_du_ue_id().gnb_cu_ue_f1ap_id);
    uint32_t            ue_idx            = f1ap_ue_id_provider.get_ue_index(gnb_cu_ue_f1ap_id);
    if (ue_throughput.count(ue_idx) == 0) {
      meas_record_item.set_no_value();
      items.push_back(meas_record_item);
      meas_collected = true;
      continue;
    }
    meas_record_item.set_real().value = ue_throughput[ue_idx];
    items.push_back(meas_record_item);
    meas_collected = true;
  }
  return meas_collected;
}

bool e2sm_kpm_du_meas_provider_impl::get_drb_ul_mean_throughput(const asn1::e2sm::label_info_list_l     label_info_list,
                                                                const std::vector<asn1::e2sm::ue_id_c>& ues,
                                                                const std::optional<pci_t>              cell_pci,
                                                                std::vector<asn1::e2sm::meas_record_item_c>& items)
{
  bool meas_collected = false;
  if (ue_aggr_rlc_metrics.empty()) {
    return handle_no_meas_data_available(ues, items, asn1::e2sm::meas_record_item_c::types::options::real);
  }
  if ((label_info_list.size() > 1 or
       (label_info_list.size() == 1 and not label_info_list[0].meas_label.no_label_present))) {
    logger.debug("Metric: DRB.UEThpUl supports only NO_LABEL label.");
    return meas_collected;
  }

  double                     seconds = 1;
  std::map<uint16_t, double> ue_throughput;
  for (auto& ue : ue_aggr_rlc_metrics) {
    if (not ue_in_cell(ue.first, cell_pci)) {
      continue;
    }
    auto num_pdu_bytes =
        std::accumulate(ue.second.begin(), ue.second.end(), size_t{0}, [](size_t sum, const rlc_metrics& metric) {
          return sum + metric.rx.num_pdu_bytes;
        });
    num_pdu_bytes /= ue.second.size();
    seconds = (float)std::chrono::duration_cast<std::chrono::milliseconds>(ue.second.back().metrics_period).count() /
              (float)1000;
    ue_throughput[ue.first] = bytes_to_kbits(num_pdu_bytes) / seconds; // unit is kbps
  }
  if (ues.empty()) {
    meas_record_item_c meas_record_item;
    double             total_throughput = 0;
    for (auto& ue : ue_throughput) {
      total_throughput += ue.second;
    }
    meas_record_item.set_real().value = total_throughput;
    items.push_back(meas_record_item);
    meas_collected = true;
  }

  for (auto& ue : ues) {
    meas_record_item_c  meas_record_item;
    gnb_cu_ue_f1ap_id_t gnb_cu_ue_f1ap_id = int_to_gnb_cu_ue_f1ap_id(ue.gnb_du_ue_id().gnb_cu_ue_f1ap_id);
    uint32_t            ue_idx            = f1ap_ue_id_provider.get_ue_index(gnb_cu_ue_f1ap_id);
    if (ue_throughput.count(ue_idx) == 0) {
      meas_record_item.set_no_value();
      items.push_back(meas_record_item);
      meas_collected = true;
      continue;
    }
    meas_record_item.set_real().value = ue_throughput[ue_idx];
    items.push_back(meas_record_item);
    meas_collected = true;
  }
  return meas_collected;
}

bool e2sm_kpm_du_meas_provider_impl::get_drb_rlc_packet_drop_rate_dl(
    const asn1::e2sm::label_info_list_l          label_info_list,
    const std::vector<asn1::e2sm::ue_id_c>&      ues,
    const std::optional<pci_t>                   cell_pci,
    std::vector<asn1::e2sm::meas_record_item_c>& items)
{
  bool meas_collected = false;
  if (ue_aggr_rlc_metrics.empty()) {
    return handle_no_meas_data_available(ues, items, asn1::e2sm::meas_record_item_c::types::options::no_value);
  }

  if ((label_info_list.size() > 1 or
       (label_info_list.size() == 1 and not label_info_list[0].meas_label.no_label_present))) {
    logger.debug("Metric: DRB.RlcPacketDropRateDl supports only NO_LABEL label.");
    return meas_collected;
  }

  if (ues.empty()) {
    // E2 level measurements.
    meas_record_item_c meas_record_item;
    float              drop_rate          = 0;
    uint32_t           total_dropped_sdus = 0;
    uint32_t           total_tx_num_sdus  = 0;
    bool               ue_in_scope        = false;
    for (auto& rlc_metric : ue_aggr_rlc_metrics) {
      if (not ue_in_cell(rlc_metric.first, cell_pci)) {
        continue;
      }
      ue_in_scope = true;
      total_dropped_sdus += std::accumulate(
          rlc_metric.second.begin(), rlc_metric.second.end(), 0, [](size_t sum, const rlc_metrics& metric) {
            return sum + metric.tx.tx_high.num_dropped_sdus + metric.tx.tx_high.num_discarded_sdus;
          });
      total_tx_num_sdus += std::accumulate(
          rlc_metric.second.begin(), rlc_metric.second.end(), 0, [](size_t sum, const rlc_metrics& metric) {
            return sum + metric.tx.tx_high.num_sdus;
          });
    }
    if (not ue_in_scope) {
      return handle_no_meas_data_available(ues, items, asn1::e2sm::meas_record_item_c::types::options::no_value);
    }
    if (total_tx_num_sdus) {
      drop_rate = 1.0 * total_dropped_sdus / total_tx_num_sdus;
    }
    uint32_t drop_rate_int         = drop_rate * 100;
    meas_record_item.set_integer() = drop_rate_int;
    items.push_back(meas_record_item);
    meas_collected = true;
  } else {
    // UE level measurements.
    for (auto& ue : ues) {
      meas_record_item_c  meas_record_item;
      gnb_cu_ue_f1ap_id_t gnb_cu_ue_f1ap_id = int_to_gnb_cu_ue_f1ap_id(ue.gnb_du_ue_id().gnb_cu_ue_f1ap_id);
      uint32_t            ue_idx            = f1ap_ue_id_provider.get_ue_index(gnb_cu_ue_f1ap_id);
      if (ue_aggr_rlc_metrics.count(ue_idx) == 0 or not ue_in_cell(ue_idx, cell_pci)) {
        meas_record_item.set_no_value();
        items.push_back(meas_record_item);
        meas_collected = true;
        continue;
      }
      float    drop_rate = 0;
      uint32_t total_dropped_sdus =
          std::accumulate(ue_aggr_rlc_metrics[ue_idx].begin(),
                          ue_aggr_rlc_metrics[ue_idx].end(),
                          0,
                          [](size_t sum, const rlc_metrics& metric) {
                            return sum + metric.tx.tx_high.num_dropped_sdus + metric.tx.tx_high.num_discarded_sdus;
                          });
      uint32_t total_tx_num_sdus =
          std::accumulate(ue_aggr_rlc_metrics[ue_idx].begin(),
                          ue_aggr_rlc_metrics[ue_idx].end(),
                          0,
                          [](size_t sum, const rlc_metrics& metric) { return sum + metric.tx.tx_high.num_sdus; });
      if (total_tx_num_sdus) {
        drop_rate = 1.0 * total_dropped_sdus / total_tx_num_sdus;
      }
      uint32_t drop_rate_int         = drop_rate * 100;
      meas_record_item.set_integer() = drop_rate_int;
      items.push_back(meas_record_item);
      meas_collected = true;
    }
  }
  return meas_collected;
}

bool e2sm_kpm_du_meas_provider_impl::get_drb_rlc_sdu_transmitted_volume_dl(
    const asn1::e2sm::label_info_list_l          label_info_list,
    const std::vector<asn1::e2sm::ue_id_c>&      ues,
    const std::optional<pci_t>                   cell_pci,
    std::vector<asn1::e2sm::meas_record_item_c>& items)
{
  bool meas_collected = false;
  if (ue_aggr_rlc_metrics.empty()) {
    return handle_no_meas_data_available(ues, items, asn1::e2sm::meas_record_item_c::types::options::integer);
  }

  if ((label_info_list.size() > 1 or
       (label_info_list.size() == 1 and not label_info_list[0].meas_label.no_label_present))) {
    logger.debug("Metric: DRB.RlcSduTransmittedVolumeDL supports only NO_LABEL label.");
    return false;
  }

  if (ues.empty()) {
    // E2 level measurements.
    meas_record_item_c meas_record_item;
    size_t             total_tx_num_sdu_bytes = 0;
    for (auto& rlc_metric : ue_aggr_rlc_metrics) {
      if (not ue_in_cell(rlc_metric.first, cell_pci)) {
        continue;
      }
      total_tx_num_sdu_bytes += std::accumulate(
          rlc_metric.second.begin(), rlc_metric.second.end(), 0, [](size_t sum, const rlc_metrics& metric) {
            return sum + metric.tx.tx_high.num_sdu_bytes;
          });
    }
    meas_record_item.set_integer() = total_tx_num_sdu_bytes * 8 / 1000; // unit is kbit
    items.push_back(meas_record_item);
    meas_collected = true;
  } else {
    // UE level measurements.
    for (auto& ue : ues) {
      meas_record_item_c  meas_record_item;
      gnb_cu_ue_f1ap_id_t gnb_cu_ue_f1ap_id = int_to_gnb_cu_ue_f1ap_id(ue.gnb_du_ue_id().gnb_cu_ue_f1ap_id);
      uint32_t            ue_idx            = f1ap_ue_id_provider.get_ue_index(gnb_cu_ue_f1ap_id);
      if (ue_aggr_rlc_metrics.count(ue_idx) == 0 or not ue_in_cell(ue_idx, cell_pci)) {
        meas_record_item.set_no_value();
        items.push_back(meas_record_item);
        meas_collected = true;
        continue;
      }
      int num_sdu_bytes =
          std::accumulate(ue_aggr_rlc_metrics[ue_idx].begin(),
                          ue_aggr_rlc_metrics[ue_idx].end(),
                          0,
                          [](size_t sum, const rlc_metrics& metric) { return sum + metric.tx.tx_high.num_sdu_bytes; });
      meas_record_item.set_integer() = num_sdu_bytes * 8 / 1000; // unit is kbit
      items.push_back(meas_record_item);
      meas_collected = true;
    }
  }
  return meas_collected;
}

bool e2sm_kpm_du_meas_provider_impl::get_drb_rlc_sdu_transmitted_volume_ul(
    const asn1::e2sm::label_info_list_l          label_info_list,
    const std::vector<asn1::e2sm::ue_id_c>&      ues,
    const std::optional<pci_t>                   cell_pci,
    std::vector<asn1::e2sm::meas_record_item_c>& items)
{
  bool meas_collected = false;
  if (ue_aggr_rlc_metrics.empty()) {
    return handle_no_meas_data_available(ues, items, asn1::e2sm::meas_record_item_c::types::options::integer);
  }

  if ((label_info_list.size() > 1 or
       (label_info_list.size() == 1 and not label_info_list[0].meas_label.no_label_present))) {
    logger.debug("Metric: DRB.RlcSduTransmittedVolumeUL supports only NO_LABEL label.");
    return meas_collected;
  }

  if (ues.empty()) {
    // E2 level measurements.
    meas_record_item_c meas_record_item;
    size_t             total_rx_num_sdu_bytes = 0;
    for (auto& rlc_metric : ue_aggr_rlc_metrics) {
      if (not ue_in_cell(rlc_metric.first, cell_pci)) {
        continue;
      }
      total_rx_num_sdu_bytes += std::accumulate(
          rlc_metric.second.begin(), rlc_metric.second.end(), 0, [](size_t sum, const rlc_metrics& metric) {
            return sum + metric.rx.num_sdu_bytes;
          });
    }
    meas_record_item.set_integer() = total_rx_num_sdu_bytes * 8 / 1000; // unit is kbit
    items.push_back(meas_record_item);
    meas_collected = true;
  } else {
    // UE level measurements.
    for (auto& ue : ues) {
      meas_record_item_c  meas_record_item;
      gnb_cu_ue_f1ap_id_t gnb_cu_ue_f1ap_id = int_to_gnb_cu_ue_f1ap_id(ue.gnb_du_ue_id().gnb_cu_ue_f1ap_id);
      uint32_t            ue_idx            = f1ap_ue_id_provider.get_ue_index(gnb_cu_ue_f1ap_id);
      if (ue_aggr_rlc_metrics.count(ue_idx) == 0 or not ue_in_cell(ue_idx, cell_pci)) {
        meas_record_item.set_no_value();
        items.push_back(meas_record_item);
        meas_collected = true;
        continue;
      }
      int num_sdu_bytes =
          std::accumulate(ue_aggr_rlc_metrics[ue_idx].begin(),
                          ue_aggr_rlc_metrics[ue_idx].end(),
                          0,
                          [](size_t sum, const rlc_metrics& metric) { return sum + metric.rx.num_sdu_bytes; });
      meas_record_item.set_integer() = num_sdu_bytes * 8 / 1000; // unit is kbit
      items.push_back(meas_record_item);
      meas_collected = true;
    }
  }
  return meas_collected;
}

bool e2sm_kpm_du_meas_provider_impl::get_drb_dl_rlc_sdu_latency(const asn1::e2sm::label_info_list_l     label_info_list,
                                                                const std::vector<asn1::e2sm::ue_id_c>& ues,
                                                                const std::optional<pci_t>              cell_pci,
                                                                std::vector<asn1::e2sm::meas_record_item_c>& items)
{
  bool meas_collected = false;
  if (ue_aggr_rlc_metrics.empty()) {
    return handle_no_meas_data_available(ues, items, asn1::e2sm::meas_record_item_c::types::options::no_value);
  }

  if ((label_info_list.size() > 1 or
       (label_info_list.size() == 1 and not label_info_list[0].meas_label.no_label_present))) {
    logger.debug("Metric: DRB.RlcSduDelayDl supports only NO_LABEL label.");
    return meas_collected;
  }

  if (ues.empty()) {
    meas_record_item_c meas_record_item;
    double             av_ue_sdu_latency_us = 0;
    unsigned           nof_ues_in_scope     = 0;
    for (auto& rlc_metric : ue_aggr_rlc_metrics) {
      if (not ue_in_cell(rlc_metric.first, cell_pci)) {
        continue;
      }
      uint64_t tot_num_of_pulled_sdus = std::accumulate(
          rlc_metric.second.begin(), rlc_metric.second.end(), uint64_t{0}, [](uint64_t sum, const rlc_metrics& metric) {
            return sum + metric.tx.tx_low.num_of_pulled_sdus;
          });
      uint64_t tot_sum_sdu_latency_us = std::accumulate(
          rlc_metric.second.begin(), rlc_metric.second.end(), uint64_t{0}, [](uint64_t sum, const rlc_metrics& metric) {
            return sum + metric.tx.tx_low.sum_sdu_latency_us;
          });
      if (tot_num_of_pulled_sdus && tot_sum_sdu_latency_us) {
        av_ue_sdu_latency_us += static_cast<double>(tot_sum_sdu_latency_us) / tot_num_of_pulled_sdus;
        ++nof_ues_in_scope;
      }
    }
    if (av_ue_sdu_latency_us) {
      float av_ue_sdu_latency_ms = (av_ue_sdu_latency_us / nof_ues_in_scope) / 100; // Unit is 0.1 ms.
      av_ue_sdu_latency_ms       = std::round(av_ue_sdu_latency_ms * 10.0f) / 10.0f;
      meas_record_item.set_real();
      meas_record_item.real().value = av_ue_sdu_latency_ms;
      items.push_back(meas_record_item);
      meas_collected = true;
    } else {
      meas_record_item.set_no_value();
      items.push_back(meas_record_item);
      meas_collected = true;
      return meas_collected;
    }
  } else {
    for (auto& ue : ues) {
      meas_record_item_c  meas_record_item;
      gnb_cu_ue_f1ap_id_t gnb_cu_ue_f1ap_id = int_to_gnb_cu_ue_f1ap_id(ue.gnb_du_ue_id().gnb_cu_ue_f1ap_id);
      uint32_t            ue_idx            = f1ap_ue_id_provider.get_ue_index(gnb_cu_ue_f1ap_id);
      if (ue_aggr_rlc_metrics.count(ue_idx) == 0 or not ue_in_cell(ue_idx, cell_pci)) {
        meas_record_item.set_no_value();
        items.push_back(meas_record_item);
        meas_collected = true;
        continue;
      }
      uint64_t tot_sdu_latency_us = std::accumulate(
          ue_aggr_rlc_metrics[ue_idx].begin(),
          ue_aggr_rlc_metrics[ue_idx].end(),
          uint64_t{0},
          [](uint64_t sum, const rlc_metrics& metric) { return sum + metric.tx.tx_low.sum_sdu_latency_us; });
      uint64_t tot_num_sdus =
          std::accumulate(ue_aggr_rlc_metrics[ue_idx].begin(),
                          ue_aggr_rlc_metrics[ue_idx].end(),
                          uint64_t{0},
                          [](uint64_t sum, const rlc_metrics& metric) { return sum + metric.tx.tx_high.num_sdus; });
      if (tot_sdu_latency_us && tot_num_sdus) {
        float av_ue_sdu_latency_ms = (static_cast<double>(tot_sdu_latency_us) / tot_num_sdus) / 100; // Unit is 0.1 ms.
        av_ue_sdu_latency_ms       = std::round(av_ue_sdu_latency_ms * 10.0f) / 10.0f;
        meas_record_item.set_real();
        meas_record_item.real().value = av_ue_sdu_latency_ms;
        items.push_back(meas_record_item);
        meas_collected = true;
      } else {
        meas_record_item.set_no_value();
        items.push_back(meas_record_item);
        meas_collected = true;
      }
    }
  }
  return meas_collected;
}

bool e2sm_kpm_du_meas_provider_impl::get_drb_ul_rlc_sdu_latency(const asn1::e2sm::label_info_list_l     label_info_list,
                                                                const std::vector<asn1::e2sm::ue_id_c>& ues,
                                                                const std::optional<pci_t>              cell_pci,
                                                                std::vector<asn1::e2sm::meas_record_item_c>& items)
{
  bool meas_collected = false;
  if (ue_aggr_rlc_metrics.empty()) {
    return handle_no_meas_data_available(ues, items, asn1::e2sm::meas_record_item_c::types::options::no_value);
  }

  if ((label_info_list.size() > 1 or
       (label_info_list.size() == 1 and not label_info_list[0].meas_label.no_label_present))) {
    logger.debug("Metric: DRB.RlcDelayUl supports only NO_LABEL label.");
    return meas_collected;
  }

  if (ues.empty()) {
    meas_record_item_c meas_record_item;
    double             av_ue_sdu_latency_us = 0;
    unsigned           nof_ues_in_scope     = 0;
    for (auto& rlc_metric : ue_aggr_rlc_metrics) {
      if (not ue_in_cell(rlc_metric.first, cell_pci)) {
        continue;
      }
      uint64_t tot_num_sdus = std::accumulate(
          rlc_metric.second.begin(), rlc_metric.second.end(), uint64_t{0}, [](uint64_t sum, const rlc_metrics& metric) {
            return sum + metric.rx.num_sdus;
          });
      uint64_t tot_sdu_latency_us = std::accumulate(
          rlc_metric.second.begin(), rlc_metric.second.end(), uint64_t{0}, [](uint64_t sum, const rlc_metrics& metric) {
            return sum + metric.rx.sdu_latency_us;
          });
      if (tot_num_sdus && tot_sdu_latency_us) {
        av_ue_sdu_latency_us += static_cast<double>(tot_sdu_latency_us) / tot_num_sdus;
        ++nof_ues_in_scope;
      }
    }
    if (av_ue_sdu_latency_us) {
      meas_record_item.set_real();
      meas_record_item.real().value = (av_ue_sdu_latency_us / nof_ues_in_scope) / 100; // Unit is 0.1ms.
      items.push_back(meas_record_item);
      meas_collected = true;
    } else {
      meas_record_item.set_no_value();
      items.push_back(meas_record_item);
      meas_collected = true;
      return meas_collected;
    }
  } else {
    for (auto& ue : ues) {
      meas_record_item_c  meas_record_item;
      gnb_cu_ue_f1ap_id_t gnb_cu_ue_f1ap_id = int_to_gnb_cu_ue_f1ap_id(ue.gnb_du_ue_id().gnb_cu_ue_f1ap_id);
      uint32_t            ue_idx            = f1ap_ue_id_provider.get_ue_index(gnb_cu_ue_f1ap_id);
      if (ue_aggr_rlc_metrics.count(ue_idx) == 0 or not ue_in_cell(ue_idx, cell_pci)) {
        meas_record_item.set_no_value();
        items.push_back(meas_record_item);
        meas_collected = true;
        continue;
      }
      uint64_t tot_sdu_latency_us =
          std::accumulate(ue_aggr_rlc_metrics[ue_idx].begin(),
                          ue_aggr_rlc_metrics[ue_idx].end(),
                          uint64_t{0},
                          [](uint64_t sum, const rlc_metrics& metric) { return sum + metric.rx.sdu_latency_us; });
      uint64_t tot_num_sdus =
          std::accumulate(ue_aggr_rlc_metrics[ue_idx].begin(),
                          ue_aggr_rlc_metrics[ue_idx].end(),
                          uint64_t{0},
                          [](uint64_t sum, const rlc_metrics& metric) { return sum + metric.rx.num_sdus; });
      if (tot_sdu_latency_us && tot_num_sdus) {
        meas_record_item.set_real();
        meas_record_item.real().value =
            (static_cast<double>(tot_sdu_latency_us) / tot_num_sdus) / 100; // Unit is 0.1ms.
        items.push_back(meas_record_item);
        meas_collected = true;
      } else {
        meas_record_item.set_no_value();
        items.push_back(meas_record_item);
        meas_collected = true;
      }
    }
  }
  return meas_collected;
}
