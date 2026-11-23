// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#include "srs_resource_manager_aperiodic.h"
#include "srs_resource_generator.h"
#include "srs_resource_manager_helpers.h"
#include "ocudu/adt/format.h"
#include "ocudu/ran/srs/srs_configuration.h"
#include "ocudu/ran/srs/srs_constants.h"
#include "ocudu/scheduler/config/pusch_td_resource_indices.h"
#include "ocudu/scheduler/config/serving_cell_config_factory.h"

using namespace ocudu;

std::vector<du_srs_resource>::const_iterator
srs_resource_manager_aperiodic::cell_context::get_du_srs_res_cfg(unsigned cell_res_id)
{
  if (cell_res_id >= cell_srs_res_list.size() or cell_srs_res_list[cell_res_id].cell_res_id != cell_res_id) {
    ocudu_assertion_failure("Cell resource ID out of range or invalid");
    return cell_srs_res_list.end();
  }
  return cell_srs_res_list.cbegin() + cell_res_id;
}

srs_resource_manager_aperiodic::cell_context::cell_context(const ran_cell_config& cfg) :
  cell_cfg(cfg),
  tdd_ul_dl_cfg_common(cfg.tdd_cfg),
  default_srs_cfg(
      config_helpers::make_default_ue_cell_config(cell_cfg).serv_cell_cfg.ul_config.value().init_ul_bwp.srs_cfg.value())
{
  ocudu_assert(not cfg.init_bwp.srs_cfg.has_value() or cfg.init_bwp.srs_cfg->srs_type_enabled != srs_type::periodic,
               "Invalid SRS type");
}

void srs_resource_manager_aperiodic::add_cell(du_cell_index_t cell_idx, const ran_cell_config& cell_cfg)
{
  ocudu_assert(not cells.contains(cell_idx), "Cell index={} already configured", cell_idx);

  cell_context cell_ctx(cell_cfg);

  ocudu_assert(not cell_ctx.cell_cfg.init_bwp.srs_cfg.has_value() or
                   cell_ctx.cell_cfg.init_bwp.srs_cfg->srs_type_enabled != srs_type::periodic,
               "Request to build aperiodic SRS configuration, but periodic parameters have been provided");

  if (not cell_ctx.cell_cfg.init_bwp.srs_cfg.has_value()) {
    cells.emplace(cell_idx, std::move(cell_ctx));
    return;
  }

  const srs_builder_params& srs_cfg = *cell_ctx.cell_cfg.init_bwp.srs_cfg;

  const srs_res_mng_details::srs_freq_params freq_params =
      srs_res_mng_details::compute_srs_freq_params(cell_ctx.cell_cfg);
  cell_ctx.srs_common_params.c_srs      = freq_params.c_srs;
  cell_ctx.srs_common_params.freq_shift = freq_params.freq_shift;

  cell_ctx.srs_common_params.p0 = srs_cfg.p0;

  // NOTE: If there is pattern2, then we expect pattern 2 to have the same number of symbols in the special slot as
  // pattern1.
  const bool use_special_slot_only =
      cell_ctx.cell_cfg.tdd_cfg.has_value() and (cell_ctx.cell_cfg.tdd_cfg.value().pattern1.nof_ul_symbols != 0);
  cell_ctx.cell_srs_res_list = generate_cell_srs_list(cell_ctx.cell_cfg, use_special_slot_only);

  // Reserve the size of the vector and set the SRS counter of each resource to 0.
  cell_ctx.srs_res_usage.reserve(cell_ctx.cell_srs_res_list.size());
  cell_ctx.srs_res_usage.assign(cell_ctx.cell_srs_res_list.size(), 0U);

  ocudu_assert(cell_ctx.cell_cfg.ul_cfg_common.init_ul_bwp.pusch_cfg_common.has_value(),
               "The SRS aperiodic configuration generation requires PUSCH Config Common and PUCCH parameters");

  cell_ctx.slot_offset = srs_res_mng_details::compute_aperiodic_slot_offset(cell_ctx.cell_cfg);

  cells.emplace(cell_idx, std::move(cell_ctx));
}

bool srs_resource_manager_aperiodic::alloc_resources(ue_cell_config& ue_cell_cfg)
{
  auto& cell_cfg_ded = ue_cell_cfg.serv_cell_cfg;
  auto& ue_du_cell   = cells[cell_cfg_ded.cell_index];

  // The UE SRS configuration is taken from a base configuration, saved in the GNB. The UE specific parameters will be
  // added later on in this function.
  cell_cfg_ded.ul_config->init_ul_bwp.srs_cfg.emplace(ue_du_cell.default_srs_cfg);

  srs_config& ue_srs_cfg = cell_cfg_ded.ul_config->init_ul_bwp.srs_cfg.value();

  // Find the best resource ID this UE, according to the class policy.
  const auto opt_srs_res_it = std::min_element(ue_du_cell.srs_res_usage.begin(),
                                               ue_du_cell.srs_res_usage.end(),
                                               [](const unsigned lhs, const unsigned rhs) { return lhs < rhs; });
  ocudu_assert(opt_srs_res_it != ue_du_cell.srs_res_usage.end(), "No SRS resource returned from a non-emtpy set");

  auto opt_res_idx = std::distance(ue_du_cell.srs_res_usage.begin(), opt_srs_res_it);

  const auto& du_res_it = ue_du_cell.get_du_srs_res_cfg(static_cast<unsigned>(opt_res_idx));
  ocudu_assert(du_res_it != ue_du_cell.cell_srs_res_list.end(), "The provided cell-ID is invalid");
  const auto& du_res = *du_res_it;

  // Update the SRS configuration with the parameters that are specific to this resource and for this UE.
  auto& only_ue_srs_res = ue_srs_cfg.srs_res_list.front();
  ue_du_cell.fill_srs_res_parameters(only_ue_srs_res, du_res);
  ue_du_cell.fill_srs_res_set(ue_srs_cfg.srs_res_set_list, only_ue_srs_res.id.ue_res_id);

  // Update the counter of UEs using this resource.
  ++ue_du_cell.srs_res_usage[opt_res_idx];

  return true;
}

void srs_resource_manager_aperiodic::cell_context::fill_srs_res_parameters(srs_config::srs_resource& res_out,
                                                                           const du_srs_resource&    res_in) const
{
  // NOTE: given that there is only 1 SRS resource per UE, we can assume that the SRS resource ID is 0.
  res_out.id.cell_res_id = res_in.cell_res_id;
  res_out.id.ue_res_id   = static_cast<srs_config::srs_res_id>(0U);
  ocudu_assert(cell_cfg.ul_carrier.nof_ant == 1 or cell_cfg.ul_carrier.nof_ant == 2 or
                   cell_cfg.ul_carrier.nof_ant == 4 or cell_cfg.ul_carrier.nof_ant == 8,
               "The number of UL antenna ports is not valid");
  res_out.nof_ports                    = srs_config::srs_resource::nof_srs_ports::port1;
  res_out.tx_comb.size                 = cell_cfg.init_bwp.srs_cfg->tx_comb;
  res_out.tx_comb.tx_comb_offset       = res_in.tx_comb_offset.value();
  res_out.tx_comb.tx_comb_cyclic_shift = res_in.cs;
  res_out.freq_domain_pos              = res_in.freq_dom_position;
  res_out.res_mapping.start_pos        = NOF_OFDM_SYM_PER_SLOT_NORMAL_CP - res_in.symbols.start() - 1;
  res_out.res_mapping.nof_symb         = static_cast<srs_nof_symbols>(res_in.symbols.length());
  res_out.sequence_id                  = res_in.sequence_id;

  // Update the SRS configuration with the parameters that are common to the cell.
  res_out.freq_hop.c_srs = srs_common_params.c_srs;
  // We assume that the frequency hopping is disabled. Refer to Section 6.4.1.4.3, TS 38.211.
  res_out.freq_hop.b_srs    = 0U;
  res_out.freq_hop.b_hop    = 0U;
  res_out.freq_domain_shift = srs_common_params.freq_shift;
}

void srs_resource_manager_aperiodic::cell_context::fill_srs_res_set(srs_set_t&             srs_res_set_list,
                                                                    srs_config::srs_res_id res_id) const
{
  // Update the parameters.
  auto& srs_res_set = srs_res_set_list.front();
  srs_res_set.p0    = srs_common_params.p0;

  srs_res_set.id = static_cast<srs_config::srs_res_set_id>(0);
  // [Implementation-defined] Only 1 SRS resource per set.
  srs_res_set.srs_res_id_list.front() = res_id;
  auto& aperiodic_set_type = std::get<srs_config::srs_resource_set::aperiodic_resource_type>(srs_res_set.res_type);
  aperiodic_set_type.slot_offset.emplace(slot_offset);
  // We use the following map to activate the SRS sets (ref to Table 7.3.1.1.2-24, TS 38.212).
  // SRS resource set 0 -> aperiodic_srs_res_trigger 1.
  aperiodic_set_type.aperiodic_srs_res_trigger = static_cast<uint8_t>(srs_res_set.id) + 1U;
}

void srs_resource_manager_aperiodic::dealloc_resources(const ue_cell_config& ue_cell_cfg)
{
  const auto& cell_cfg_ded = ue_cell_cfg.serv_cell_cfg;
  // This is the cell index inside the DU.
  auto& ue_du_cell = cells[cell_cfg_ded.cell_index];

  const auto& ue_srs_cfg = cell_cfg_ded.ul_config->init_ul_bwp.srs_cfg.value();

  for (const auto& srs_res : ue_srs_cfg.srs_res_list) {
    const unsigned res_id_to_deallocate = srs_res.id.cell_res_id;

    ocudu_assert(res_id_to_deallocate < ue_du_cell.srs_res_usage.size(),
                 "The slot resource counter is expected to be non-zero");
    // Update the used_not_full slot vector.
    ocudu_assert(ue_du_cell.srs_res_usage[res_id_to_deallocate] != 0,
                 "The slot resource counter is expected to be non-zero");
    --ue_du_cell.srs_res_usage[res_id_to_deallocate];
  }
}
