// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#include "scheduler_schema.h"
#include "ocudu/scheduler/scheduler_metrics.h"
#include <cmath>

using namespace ocudu;
using namespace app_helpers;
using namespace metrics_schema;

namespace {

/// Returns the mean of \c stats, or no value when nothing was observed.
template <typename T>
std::optional<double> mean_of(const sample_statistics<T>& stats)
{
  if (stats.get_nof_observations() == 0) {
    return std::nullopt;
  }
  return static_cast<double>(stats.get_mean());
}

std::optional<int64_t> ue_cqi(const scheduler_ue_metrics& ue)
{
  if (auto mean = mean_of(ue.cqi_stats)) {
    return static_cast<int64_t>(std::round(*mean));
  }
  return std::nullopt;
}

std::optional<double> ue_dl_ri(const scheduler_ue_metrics& ue)
{
  return mean_of(ue.dl_ri_stats);
}

std::optional<double> ue_ul_ri(const scheduler_ue_metrics& ue)
{
  return mean_of(ue.ul_ri_stats);
}

uint64_t ue_dl_mcs(const scheduler_ue_metrics& ue)
{
  return ue.dl_mcs.value();
}

uint64_t ue_ul_mcs(const scheduler_ue_metrics& ue)
{
  return ue.ul_mcs.value();
}

double ue_dl_brate(const scheduler_ue_metrics& ue)
{
  return ue.dl_brate_kbps * 1e3;
}

double ue_ul_brate(const scheduler_ue_metrics& ue)
{
  return ue.ul_brate_kbps * 1e3;
}

/// Returns the share of transmissions that were not acknowledged.
double error_rate(unsigned nof_nok, unsigned nof_ok)
{
  const unsigned total = nof_ok + nof_nok;
  if (total == 0) {
    return 0.0;
  }
  return 100.0 * static_cast<double>(nof_nok) / static_cast<double>(total);
}

double ue_dl_error_rate(const scheduler_ue_metrics& ue)
{
  return error_rate(ue.dl_nof_nok, ue.dl_nof_ok);
}

double ue_ul_error_rate(const scheduler_ue_metrics& ue)
{
  return error_rate(ue.ul_nof_nok, ue.ul_nof_ok);
}

/// \brief Returns \c value unless it is not a number or exactly zero.
///
/// A radio measurement of exactly zero means the quantity was never measured.
std::optional<double> measured_or_none(float value, float lowest, float highest)
{
  if (std::isnan(value) || value == 0.0F) {
    return std::nullopt;
  }
  return std::clamp(static_cast<double>(value), static_cast<double>(lowest), static_cast<double>(highest));
}

std::optional<double> ue_pusch_snr_db(const scheduler_ue_metrics& ue)
{
  return measured_or_none(ue.pusch_snr_db, -99.9F, 99.9F);
}

std::optional<double> ue_pucch_snr_db(const scheduler_ue_metrics& ue)
{
  return measured_or_none(ue.pucch_snr_db, -99.9F, 99.9F);
}

std::optional<double> ue_pusch_rsrp_db(const scheduler_ue_metrics& ue)
{
  return measured_or_none(ue.pusch_rsrp_db, -99.9F, 0.0F);
}

/// Returns the mean time advance in nanoseconds, or no value when nothing was observed.
std::optional<double> mean_ta_ns(const sample_statistics<float>& stats)
{
  if (auto mean = mean_of(stats)) {
    return *mean * 1e9;
  }
  return std::nullopt;
}

std::optional<double> ue_ta_ns(const scheduler_ue_metrics& ue)
{
  return mean_ta_ns(ue.ta_stats);
}

std::optional<double> ue_pusch_ta_ns(const scheduler_ue_metrics& ue)
{
  return mean_ta_ns(ue.pusch_ta_stats);
}

std::optional<double> ue_pucch_ta_ns(const scheduler_ue_metrics& ue)
{
  return mean_ta_ns(ue.pucch_ta_stats);
}

std::optional<double> ue_srs_ta_ns(const scheduler_ue_metrics& ue)
{
  return mean_ta_ns(ue.srs_ta_stats);
}

constexpr auto ue_fields = to_array<field_descriptor>(
    {metric<&scheduler_ue_metrics::ue_index>("ue", "UE index in the DU.").with_source("ue_index").as_key(),
     metric<&scheduler_ue_metrics::pci>("pci", "PCI of the primary cell of the UE.").as_key(),
     metric<&scheduler_ue_metrics::rnti>("rnti", "C-RNTI of the UE.").with_display(display_format::hex).as_key(),
     derived_metric<&ue_cqi>("cqi", "Mean CQI reported over the report period.")
         .when_absent(absent_policy::sentinel, -1),
     derived_metric<&ue_dl_ri>("dl_ri", "Mean downlink rank indicator.")
         .with_display(display_format::fixed, 1)
         .when_absent(absent_policy::sentinel, 1),
     derived_metric<&ue_ul_ri>("ul_ri", "Mean uplink rank indicator.")
         .with_display(display_format::fixed, 1)
         .when_absent(absent_policy::sentinel, 1),
     derived_metric<&ue_dl_mcs>("dl_mcs", "Mean MCS index of downlink grants."),
     derived_metric<&ue_dl_brate>("dl_brate", "Acknowledged MAC downlink bit rate.", metric_unit::bps)
         .with_display(display_format::eng_si),
     metric<&scheduler_ue_metrics::dl_nof_ok>("dl_nof_ok", "Number of HARQ-ACKs received."),
     metric<&scheduler_ue_metrics::dl_nof_nok>("dl_nof_nok", "Number of HARQ NACKs or HARQ-ACK misdetections."),
     derived_metric<&ue_dl_error_rate>("dl_error_rate",
                                       "Share of downlink transmissions not acknowledged.",
                                       metric_unit::percent)
         .with_display(display_format::integer),
     metric<&scheduler_ue_metrics::dl_bs>("dl_bs",
                                          "Sum of the last downlink buffer occupancy reports.",
                                          metric_unit::bytes),
     metric<&scheduler_ue_metrics::tot_pdsch_prbs_used>("dl_nof_prbs",
                                                        "Number of PRBs used for PDSCH.",
                                                        metric_unit::prbs)
         .with_source("tot_pdsch_prbs_used"),
     metric<&scheduler_ue_metrics::last_dl_olla>("dl_olla", "Last downlink outer loop link adaptation offset.")
         .with_source("last_dl_olla")
         .with_display(display_format::fixed, 3)
         .when_absent(absent_policy::omit),
     derived_metric<&ue_pusch_snr_db>("pusch_snr_db", "SNR estimated for the PUSCH.", metric_unit::db)
         .with_display(display_format::fixed, 1)
         .when_absent(absent_policy::omit),
     derived_metric<&ue_pusch_rsrp_db>("pusch_rsrp_db", "RSRP estimated for the PUSCH.", metric_unit::db)
         .with_display(display_format::fixed, 1)
         .when_absent(absent_policy::omit),
     derived_metric<&ue_pucch_snr_db>("pucch_snr_db", "SNR estimated for the PUCCH.", metric_unit::db)
         .with_display(display_format::fixed, 1)
         .when_absent(absent_policy::omit),
     derived_metric<&ue_ul_mcs>("ul_mcs", "Mean MCS index of uplink grants."),
     derived_metric<&ue_ul_brate>("ul_brate", "Decoded MAC uplink bit rate.", metric_unit::bps)
         .with_display(display_format::eng_si),
     metric<&scheduler_ue_metrics::ul_nof_ok>("ul_nof_ok", "Number of positive CRC indications."),
     metric<&scheduler_ue_metrics::ul_nof_nok>("ul_nof_nok", "Number of negative CRC indications."),
     derived_metric<&ue_ul_error_rate>("ul_error_rate",
                                       "Share of uplink transmissions that failed CRC.",
                                       metric_unit::percent)
         .with_display(display_format::integer),
     metric<&scheduler_ue_metrics::tot_pusch_prbs_used>("ul_nof_prbs",
                                                        "Number of PRBs used for PUSCH.",
                                                        metric_unit::prbs)
         .with_source("tot_pusch_prbs_used"),
     metric<&scheduler_ue_metrics::bsr>("bsr", "Sum of the last buffer status reports.", metric_unit::bytes),
     metric<&scheduler_ue_metrics::sr_count>("sr_count", "Number of scheduling requests detected."),
     metric<&scheduler_ue_metrics::last_ul_olla>("ul_olla", "Last uplink outer loop link adaptation offset.")
         .with_source("last_ul_olla")
         .with_display(display_format::fixed, 3)
         .when_absent(absent_policy::omit),
     metric<&scheduler_ue_metrics::nof_pucch_f0f1_invalid_harqs>(
         "nof_pucch_f0f1_invalid_harqs",
         "Number of invalid HARQ-ACKs received on PUCCH format 0 or 1."),
     metric<&scheduler_ue_metrics::nof_pucch_f2f3f4_invalid_harqs>(
         "nof_pucch_f2f3f4_invalid_harqs",
         "Number of invalid HARQ-ACKs received on PUCCH format 2, 3 or 4."),
     metric<&scheduler_ue_metrics::nof_pucch_f2f3f4_invalid_csis>(
         "nof_pucch_f2f3f4_invalid_csis",
         "Number of invalid CSI reports received on PUCCH format 2, 3 or 4."),
     metric<&scheduler_ue_metrics::nof_pusch_invalid_harqs>("nof_pusch_invalid_harqs",
                                                            "Number of invalid HARQ-ACKs received on PUSCH."),
     metric<&scheduler_ue_metrics::nof_pusch_invalid_csis>("nof_pusch_invalid_csis",
                                                           "Number of invalid CSI reports received on PUSCH."),
     derived_metric<&ue_ta_ns>("ta_ns", "Mean time advance.", metric_unit::nsec)
         .with_display(display_format::fixed, 1)
         .when_absent(absent_policy::zero),
     derived_metric<&ue_pusch_ta_ns>("pusch_ta_ns", "Mean time advance measured on PUSCH.", metric_unit::nsec)
         .with_display(display_format::fixed, 1)
         .when_absent(absent_policy::zero),
     derived_metric<&ue_pucch_ta_ns>("pucch_ta_ns", "Mean time advance measured on PUCCH.", metric_unit::nsec)
         .with_display(display_format::fixed, 1)
         .when_absent(absent_policy::zero),
     derived_metric<&ue_srs_ta_ns>("srs_ta_ns", "Mean time advance measured on SRS.", metric_unit::nsec)
         .with_display(display_format::fixed, 1)
         .when_absent(absent_policy::zero),
     metric<&scheduler_ue_metrics::last_phr>("last_phr", "Last power headroom report.", metric_unit::db)
         .when_absent(absent_policy::zero),
     metric<&scheduler_ue_metrics::max_pdsch_distance_ms>("max_pdsch_distance",
                                                          "Longest distance to a PDSCH.",
                                                          metric_unit::msec)
         .with_source("max_pdsch_distance_ms")
         .when_absent(absent_policy::zero),
     metric<&scheduler_ue_metrics::max_pusch_distance_ms>("max_pusch_distance",
                                                          "Longest distance to a PUSCH.",
                                                          metric_unit::msec)
         .with_source("max_pusch_distance_ms")
         .when_absent(absent_policy::zero),
     metric<&scheduler_ue_metrics::avg_ce_delay_ms>("avg_ce_delay", "Mean delay of a MAC CE.", metric_unit::msec)
         .with_source("avg_ce_delay_ms")
         .with_display(display_format::fixed, 3)
         .when_absent(absent_policy::zero),
     metric<&scheduler_ue_metrics::max_ce_delay_ms>("max_ce_delay", "Longest delay of a MAC CE.", metric_unit::msec)
         .with_source("max_ce_delay_ms")
         .with_display(display_format::fixed, 3)
         .when_absent(absent_policy::zero),
     metric<&scheduler_ue_metrics::avg_crc_delay_ms>("avg_crc_delay",
                                                     "Mean delay of a CRC indication.",
                                                     metric_unit::msec)
         .with_source("avg_crc_delay_ms")
         .with_display(display_format::fixed, 3)
         .when_absent(absent_policy::zero),
     metric<&scheduler_ue_metrics::max_crc_delay_ms>("max_crc_delay",
                                                     "Longest delay of a CRC indication.",
                                                     metric_unit::msec)
         .with_source("max_crc_delay_ms")
         .with_display(display_format::fixed, 3)
         .when_absent(absent_policy::zero),
     metric<&scheduler_ue_metrics::avg_pusch_harq_delay_ms>("avg_pusch_harq_delay",
                                                            "Mean delay of a HARQ-ACK on PUSCH.",
                                                            metric_unit::msec)
         .with_source("avg_pusch_harq_delay_ms")
         .with_display(display_format::fixed, 3)
         .when_absent(absent_policy::zero),
     metric<&scheduler_ue_metrics::max_pusch_harq_delay_ms>("max_pusch_harq_delay",
                                                            "Longest delay of a HARQ-ACK on PUSCH.",
                                                            metric_unit::msec)
         .with_source("max_pusch_harq_delay_ms")
         .with_display(display_format::fixed, 3)
         .when_absent(absent_policy::zero),
     metric<&scheduler_ue_metrics::avg_pucch_harq_delay_ms>("avg_pucch_harq_delay",
                                                            "Mean delay of a HARQ-ACK on PUCCH.",
                                                            metric_unit::msec)
         .with_source("avg_pucch_harq_delay_ms")
         .with_display(display_format::fixed, 3)
         .when_absent(absent_policy::zero),
     metric<&scheduler_ue_metrics::max_pucch_harq_delay_ms>("max_pucch_harq_delay",
                                                            "Longest delay of a HARQ-ACK on PUCCH.",
                                                            metric_unit::msec)
         .with_source("max_pucch_harq_delay_ms")
         .with_display(display_format::fixed, 3)
         .when_absent(absent_policy::zero),
     metric<&scheduler_ue_metrics::avg_sr_to_pusch_delay_ms>("avg_sr_to_pusch_delay",
                                                             "Mean delay between a scheduling request and its PUSCH.",
                                                             metric_unit::msec)
         .with_source("avg_sr_to_pusch_delay_ms")
         .with_display(display_format::fixed, 3)
         .when_absent(absent_policy::zero),
     metric<&scheduler_ue_metrics::max_sr_to_pusch_delay_ms>(
         "max_sr_to_pusch_delay",
         "Longest delay between a scheduling request and its PUSCH.",
         metric_unit::msec)
         .with_source("max_sr_to_pusch_delay_ms")
         .with_display(display_format::fixed, 3)
         .when_absent(absent_policy::zero),
     metric<&scheduler_ue_metrics::max_dl_lcid0_flush_delay_ms>("max_dl_lcid0_flush_delay",
                                                                "Longest delay flushing the SRB0 buffer.",
                                                                metric_unit::msec)
         .with_source("max_dl_lcid0_flush_delay_ms")
         .with_display(display_format::fixed, 3)
         .when_absent(absent_policy::zero),
     metric<&scheduler_ue_metrics::max_dl_lcid1_flush_delay_ms>("max_dl_lcid1_flush_delay",
                                                                "Longest delay flushing the SRB1 buffer.",
                                                                metric_unit::msec)
         .with_source("max_dl_lcid1_flush_delay_ms")
         .with_display(display_format::fixed, 3)
         .when_absent(absent_policy::zero)});

constexpr auto ue_node = make_node("ocudu::scheduler_ue_metrics").logged_as_line("Scheduler UE").with_fields(ue_fields);

/// Sums \c getter over the UEs of a cell.
template <typename Getter>
uint64_t sum_over_ues(const scheduler_cell_metrics& cell, Getter getter)
{
  uint64_t total = 0;
  for (const auto& ue : cell.ue_metrics) {
    total += getter(ue);
  }
  return total;
}

/// Returns the largest value \c getter reports over the UEs of a cell, or no value if none report one.
template <typename Getter>
std::optional<double> max_over_ues(const scheduler_cell_metrics& cell, Getter getter)
{
  std::optional<double> highest;
  for (const auto& ue : cell.ue_metrics) {
    if (auto value = getter(ue)) {
      highest = highest.has_value() ? std::max(*highest, static_cast<double>(*value)) : static_cast<double>(*value);
    }
  }
  return highest;
}

double cell_total_dl_brate(const scheduler_cell_metrics& cell)
{
  return static_cast<double>(sum_over_ues(cell, [](const auto& ue) { return ue.dl_brate_kbps; })) * 1e3;
}

double cell_total_ul_brate(const scheduler_cell_metrics& cell)
{
  return static_cast<double>(sum_over_ues(cell, [](const auto& ue) { return ue.ul_brate_kbps; })) * 1e3;
}

uint64_t cell_nof_ues(const scheduler_cell_metrics& cell)
{
  return cell.ue_metrics.size();
}

/// Returns \c total spread over \c nof_slots, or zero when the report has no such slot.
double per_slot(uint64_t total, unsigned nof_slots)
{
  if (nof_slots == 0) {
    return 0.0;
  }
  return static_cast<double>(total) / static_cast<double>(nof_slots);
}

double cell_pdsch_prbs_per_slot(const scheduler_cell_metrics& cell)
{
  return per_slot(sum_over_ues(cell, [](const auto& ue) { return ue.tot_pdsch_prbs_used; }), cell.nof_dl_slots);
}

double cell_pusch_prbs_per_slot(const scheduler_cell_metrics& cell)
{
  return per_slot(sum_over_ues(cell, [](const auto& ue) { return ue.tot_pusch_prbs_used; }), cell.nof_ul_slots);
}

double cell_pdschs_per_slot(const scheduler_cell_metrics& cell)
{
  return per_slot(cell.dl_grants_count, cell.nof_dl_slots);
}

double cell_puschs_per_slot(const scheduler_cell_metrics& cell)
{
  return per_slot(cell.ul_grants_count, cell.nof_ul_slots);
}

int64_t cell_average_latency_us(const scheduler_cell_metrics& cell)
{
  return cell.average_decision_latency.count();
}

int64_t cell_max_latency_us(const scheduler_cell_metrics& cell)
{
  return cell.max_decision_latency.count();
}

std::optional<double> cell_max_ce_delay(const scheduler_cell_metrics& cell)
{
  return max_over_ues(cell, [](const auto& ue) { return ue.max_ce_delay_ms; });
}

std::optional<double> cell_max_crc_delay(const scheduler_cell_metrics& cell)
{
  return max_over_ues(cell, [](const auto& ue) { return ue.max_crc_delay_ms; });
}

std::optional<double> cell_max_pusch_harq_delay(const scheduler_cell_metrics& cell)
{
  return max_over_ues(cell, [](const auto& ue) { return ue.max_pusch_harq_delay_ms; });
}

std::optional<double> cell_max_pucch_harq_delay(const scheduler_cell_metrics& cell)
{
  return max_over_ues(cell, [](const auto& ue) { return ue.max_pucch_harq_delay_ms; });
}

std::optional<double> cell_max_sr_to_pusch_delay(const scheduler_cell_metrics& cell)
{
  return max_over_ues(cell, [](const auto& ue) { return ue.max_sr_to_pusch_delay_ms; });
}

constexpr auto cell_fields = to_array<field_descriptor>(
    {metric<&scheduler_cell_metrics::pci>("pci", "PCI of the cell the metrics belong to.").as_key(),
     metric<&scheduler_cell_metrics::slot>("start_slot", "Slot the report started being tracked at.")
         .with_source("slot"),
     metric<&scheduler_cell_metrics::nof_slots>("nof_slots", "Number of slots in the report period."),
     metric<&scheduler_cell_metrics::nof_prbs>("nof_prbs", "Number of PRBs of the cell.", metric_unit::prbs),
     metric<&scheduler_cell_metrics::nof_dl_slots>("nof_dl_slots", "Number of downlink slots."),
     metric<&scheduler_cell_metrics::nof_ul_slots>("nof_ul_slots", "Number of full uplink slots."),
     derived_metric<&cell_nof_ues>("nof_ues", "Number of UEs reported for this cell."),
     derived_metric<&cell_total_dl_brate>("total_dl_brate",
                                          "Downlink bit rate summed over the UEs of the cell.",
                                          metric_unit::bps)
         .with_display(display_format::eng_si),
     derived_metric<&cell_total_ul_brate>("total_ul_brate",
                                          "Uplink bit rate summed over the UEs of the cell.",
                                          metric_unit::bps)
         .with_display(display_format::eng_si),
     metric<&scheduler_cell_metrics::dl_grants_count>("dl_grants_count", "Number of UE PDSCH grants."),
     metric<&scheduler_cell_metrics::ul_grants_count>("ul_grants_count", "Number of UE PUSCH grants."),
     derived_metric<&cell_pdschs_per_slot>("pdschs_per_slot", "PDSCH grants per downlink slot.")
         .with_display(display_format::fixed, 3),
     derived_metric<&cell_puschs_per_slot>("puschs_per_slot", "PUSCH grants per uplink slot.")
         .with_display(display_format::fixed, 3),
     derived_metric<&cell_pdsch_prbs_per_slot>("pdsch_prbs_per_slot",
                                               "PRBs used for PDSCH per downlink slot.",
                                               metric_unit::prbs)
         .with_display(display_format::integer),
     derived_metric<&cell_pusch_prbs_per_slot>("pusch_prbs_per_slot",
                                               "PRBs used for PUSCH per uplink slot.",
                                               metric_unit::prbs)
         .with_display(display_format::integer),
     metric<&scheduler_cell_metrics::pucch_tot_rb_usage_avg>("pucch_tot_rb_usage_avg",
                                                             "Mean PRBs used for PUCCH per uplink slot.",
                                                             metric_unit::prbs)
         .with_display(display_format::fixed, 3),
     metric<&scheduler_cell_metrics::total_prach_preambles>("total_prach_preambles",
                                                            "Number of PRACH preambles detected."),
     metric<&scheduler_cell_metrics::two_step_prachs_detected>(
         "two_step_prachs_detected",
         "Number of PRACH preambles detected for 2-step RACH. Subset of total_prach_preambles."),
     metric<&scheduler_cell_metrics::avg_prach_delay_slots>("avg_prach_delay", "Mean PRACH delay.", metric_unit::slots)
         .with_source("avg_prach_delay_slots")
         .with_display(display_format::fixed, 3)
         .when_absent(absent_policy::zero),
     metric<&scheduler_cell_metrics::nof_msg3_ok>("msg3_nof_ok", "Number of Msg3 receptions that succeeded.")
         .with_source("nof_msg3_ok"),
     metric<&scheduler_cell_metrics::nof_msg3_nok>("msg3_nof_nok", "Number of Msg3 receptions that failed.")
         .with_source("nof_msg3_nok"),
     metric<&scheduler_cell_metrics::nof_conres_timer_expired>(
         "nof_conres_timer_expired",
         "Number of contention resolution timer expiries before the ConRes CE could be scheduled."),
     metric<&scheduler_cell_metrics::nof_conres_ce_never_acked>(
         "nof_conres_ce_never_acked",
         "Number of contention resolution timer expiries where the ConRes CE was never acknowledged."),
     metric<&scheduler_cell_metrics::failed_dl_pdcch>("failed_dl_pdcch",
                                                      "Number of failed downlink PDCCH allocations."),
     metric<&scheduler_cell_metrics::failed_ul_pdcch>("failed_ul_pdcch", "Number of failed uplink PDCCH allocations."),
     metric<&scheduler_cell_metrics::failed_common_dl_pdcch>(
         "failed_common_dl_pdcch",
         "Number of failed downlink PDCCH allocations in common search spaces. Subset of failed_dl_pdcch."),
     metric<&scheduler_cell_metrics::failed_common_ul_pdcch>(
         "failed_common_ul_pdcch",
         "Number of failed uplink PDCCH allocations in common search spaces. Subset of failed_ul_pdcch."),
     metric<&scheduler_cell_metrics::nof_failed_uci_allocs>("nof_failed_uci_allocs",
                                                            "Number of failed UCI allocations."),
     metric<&scheduler_cell_metrics::failed_fallback_uci_allocs>(
         "failed_fallback_uci_allocs",
         "Number of fallback downlink grants dropped because every HARQ-ACK PUCCH candidate collided."),
     metric<&scheduler_cell_metrics::nof_failed_pdsch_allocs_late_harqs>(
         "late_dl_harqs",
         "Number of failed PDSCH allocations caused by late HARQs.")
         .with_source("nof_failed_pdsch_allocs_late_harqs"),
     metric<&scheduler_cell_metrics::nof_failed_pusch_allocs_late_harqs>(
         "late_ul_harqs",
         "Number of failed PUSCH allocations caused by late HARQs.")
         .with_source("nof_failed_pusch_allocs_late_harqs"),
     metric<&scheduler_cell_metrics::nof_error_indications>("error_indication_count",
                                                            "Number of error indications received.")
         .with_source("nof_error_indications"),
     derived_metric<&cell_average_latency_us>("average_latency_us",
                                              "Mean scheduler decision latency.",
                                              metric_unit::usec),
     derived_metric<&cell_max_latency_us>("max_latency_us", "Longest scheduler decision latency.", metric_unit::usec),
     metric<&scheduler_cell_metrics::max_decision_latency_slot>("max_latency_slot",
                                                                "Slot the longest decision latency was seen at.")
         .with_source("max_decision_latency_slot"),
     array_metric<&scheduler_cell_metrics::latency_histogram>("latency_histogram",
                                                              "Decision latency histogram, 50 us per bin."),
     array_metric<&scheduler_cell_metrics::pdsch_prbs_used_per_tdd_slot_idx>(
         "pdsch_prbs_used_per_tdd_slot_idx",
         "Mean PRBs used for PDSCH per slot index of the TDD pattern.",
         metric_unit::prbs)
         .when_absent(absent_policy::omit),
     array_metric<&scheduler_cell_metrics::pusch_prbs_used_per_tdd_slot_idx>(
         "pusch_prbs_used_per_tdd_slot_idx",
         "Mean PRBs used for PUSCH per slot index of the TDD pattern.",
         metric_unit::prbs)
         .when_absent(absent_policy::omit),
     derived_metric<&cell_max_ce_delay>("max_ce_delay",
                                        "Longest MAC CE delay over the UEs of the cell.",
                                        metric_unit::msec)
         .with_display(display_format::fixed, 3)
         .when_absent(absent_policy::omit),
     derived_metric<&cell_max_crc_delay>("max_crc_delay",
                                         "Longest CRC delay over the UEs of the cell.",
                                         metric_unit::msec)
         .with_display(display_format::fixed, 3)
         .when_absent(absent_policy::omit),
     derived_metric<&cell_max_pusch_harq_delay>("max_pusch_harq_delay",
                                                "Longest PUSCH HARQ-ACK delay over the UEs of the cell.",
                                                metric_unit::msec)
         .with_display(display_format::fixed, 3)
         .when_absent(absent_policy::omit),
     derived_metric<&cell_max_pucch_harq_delay>("max_pucch_harq_delay",
                                                "Longest PUCCH HARQ-ACK delay over the UEs of the cell.",
                                                metric_unit::msec)
         .with_display(display_format::fixed, 3)
         .when_absent(absent_policy::omit),
     derived_metric<&cell_max_sr_to_pusch_delay>(
         "max_sr_to_pusch_delay",
         "Longest delay between a scheduling request and its PUSCH over the UEs of the cell.",
         metric_unit::msec)
         .with_display(display_format::fixed, 3)
         .when_absent(absent_policy::omit),
     metric<&scheduler_cell_metrics::nof_filtered_events>(
         "nof_filtered_events",
         "Number of events dropped because the report was already full.")});

/// Reports the cell wide metrics; nested in JSON, written straight into the cell log line.
constexpr auto cell_metrics_node =
    make_node("ocudu::scheduler_cell_metrics").logged_flattened().with_fields(cell_fields);

/// Returns the reported name of an event kind.
std::string_view event_type_name(const scheduler_cell_event& event)
{
  switch (event.type) {
    case scheduler_cell_event::event_type::ue_add:
      return "ue_create";
    case scheduler_cell_event::event_type::ue_reconf:
      return "ue_reconf";
    case scheduler_cell_event::event_type::ue_rem:
      return "ue_rem";
    default:
      break;
  }
  return "invalid";
}

constexpr auto event_fields = to_array<field_descriptor>(
    {metric<&scheduler_cell_event::rnti>("rnti", "C-RNTI the event belongs to.").with_display(display_format::hex),
     metric<&scheduler_cell_event::slot>("slot", "Slot the event occurred at."),
     derived_metric<&event_type_name>("event_type", "Kind of event.")});

constexpr auto event_node = make_node("ocudu::scheduler_cell_event").logged_inline().with_fields(event_fields);

/// Returns whether the report asks for the per UE metrics of a cell to be reported.
bool cell_reports_ues(const scheduler_cell_metrics& cell)
{
  return cell.report_ue_metrics;
}

constexpr auto cell_children =
    to_array<schema_child>({self_child("cell_metrics", cell_metrics_node),
                            array_child<&scheduler_cell_metrics::ue_metrics>("ue_list", ue_node)
                                .gated_by_runtime()
                                .present_when<&cell_reports_ues>(),
                            array_child<&scheduler_cell_metrics::events>("event_list", event_node).gated_by_runtime()});

constexpr auto cell_node =
    make_node("ocudu::scheduler_cell_metrics").logged_as_line("Scheduler cell").with_children(cell_children);

constexpr auto report_children =
    to_array<schema_child>({array_child<&scheduler_metrics_report::cells>("cells", cell_node)});

constexpr auto report_node = make_node("ocudu::scheduler_metrics_report").not_logged().with_children(report_children);

} // namespace

const schema_node& metrics_schema::scheduler_schema()
{
  return report_node;
}
