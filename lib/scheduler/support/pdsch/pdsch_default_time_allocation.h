// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#pragma once

#include "ocudu/adt/span.h"
#include "ocudu/adt/static_vector.h"
#include "ocudu/ran/cyclic_prefix.h"
#include "ocudu/ran/dmrs/dmrs.h"
#include "ocudu/ran/pdsch/pdsch_time_domain_resource.h"
#include "ocudu/scheduler/config/sched_bwp_config.h"
#include "ocudu/scheduler/sched_consts.h"

namespace ocudu {

struct search_space_configuration;
struct pdsch_config_common;
struct bwp_downlink_common;
struct bwp_downlink_dedicated;

/// \brief Determines the default PDSCH time-domain resource allocation A.
///
/// The time domain allocation configuration is described in TS 38.214 Table 5.1.2.1.1-2 for normal cyclic prefix and
/// TS 38.214 Table 5.1.2.1.1-3 for extended cyclic prefix.
///
/// \param[in] cp        Cyclic prefix.
/// \param[in] row_index Row index.
/// \param[in] dmrs_pos  DM-RS for mapping Type A position.
/// \return A valid PDSCH time-domain allocation configuration is the provided parameters are valid. Otherwise,
/// invalid config.
pdsch_time_domain_resource_allocation
pdsch_default_time_allocation_default_A_get(cyclic_prefix cp, unsigned row_index, dmrs_typeA_position dmrs_pos);

/// \brief Determines the table of default PDSCH time-domain resource allocation A.
///
/// \param[in] cp        Cyclic prefix.
/// \param[in] dmrs_pos  DM-RS for mapping Type A position.
/// \return A list of valid PDSCH time-domain allocation configurations to choose from.
span<const pdsch_time_domain_resource_allocation>
pdsch_default_time_allocations_default_A_table(cyclic_prefix cp, dmrs_typeA_position dmrs_pos);

/// \brief Determines the time domain resource allocation table to be used for PDSCH as per TS 38.214, clause 5.1.2.1.1.
///
/// \param[in] ss_cfg Search Space configuration.
/// \param[in] active_bwp_dl_common Active DL BWP common configuration.
/// \param[in] active_bwp_dl_ded Active DL BWP UE-dedicated configuration.
/// \param[in] dmrs_typeA_pos DM-RS for mapping Type A position.
/// \return A list of valid PDSCH time-domain allocation configurations to choose from.
span<const pdsch_time_domain_resource_allocation>
get_c_rnti_pdsch_time_domain_list(const search_space_configuration& ss_cfg,
                                  const sched_bwp_config&           active_bwp,
                                  dmrs_typeA_position               dmrs_typeA_pos);

/// \brief Determines the time domain resource allocation table to be used for PDSCH scheduled with SI-RNTI Type0 common
/// as per TS 38.214, clause 5.1.2.1.1-1.
///
/// \param[in] cp        Cyclic prefix.
/// \param[in] dmrs_pos  DM-RS for mapping Type A position.
/// \return A list of valid PDSCH time-domain allocation configurations to choose from.
span<const pdsch_time_domain_resource_allocation>
get_si_rnti_pdsch_time_domain_list(cyclic_prefix cp, dmrs_typeA_position dmrs_typeA_pos);

/// \brief Lists the PDSCH time-domain resources that can carry SIB1, in the order the SIB1 scheduler tries them.
///
/// A resource qualifies when it starts at or after \c min_start_symbol, i.e. after the Type0-PDCCH monitoring
/// occasions of the slot, and ends within the first \c nof_dl_symbols symbols of the slot. Mapping type A resources
/// come first, in table order, being the longer and therefore more robust allocations. Mapping type B resources follow,
/// longest first, since a shorter PDSCH needs more PRBs to carry the same SIB1.
///
/// \param[in] td_list          PDSCH time-domain resources for SI-RNTI, see \c get_si_rnti_pdsch_time_domain_list.
/// \param[in] min_start_symbol First symbol a SIB1 PDSCH may start on.
/// \param[in] nof_dl_symbols   Number of DL symbols of the slot.
/// \return Indices of the qualifying resources in \c td_list.
static_vector<unsigned, MAX_NOF_PDSCH_TD_RESOURCE_ALLOCATIONS>
get_sib1_pdsch_time_resource_candidates(span<const pdsch_time_domain_resource_allocation> td_list,
                                        unsigned                                          min_start_symbol,
                                        unsigned                                          nof_dl_symbols);

/// \brief Determines the time domain resource allocation table to be used for PDSCH scheduled with SI-RNTI Type0A
/// common as per TS 38.214, clause 5.1.2.1.1-1.
///
/// \param[in] cp        Cyclic prefix.
/// \param[in] dmrs_pos  DM-RS for mapping Type A position.
/// \return A list of valid PDSCH time-domain allocation configurations to choose from.
span<const pdsch_time_domain_resource_allocation>
get_si_rnti_type0A_common_pdsch_time_domain_list(const pdsch_config_common& pdsch_common,
                                                 cyclic_prefix              cp,
                                                 dmrs_typeA_position        dmrs_typeA_pos);

/// \brief Determines the time domain resource allocation table to be used for PDSCH scheduled with RA-RNTI as per
/// TS 38.214, clause 5.1.2.1.1-1.
///
/// \param[in] pdsch_common PDSCH common configuration.
/// \param[in] cp        Cyclic prefix.
/// \param[in] dmrs_pos  DM-RS for mapping Type A position.
/// \return A list of valid PDSCH time-domain allocation configurations to choose from.
span<const pdsch_time_domain_resource_allocation>
get_ra_rnti_pdsch_time_domain_list(const pdsch_config_common& pdsch_common,
                                   cyclic_prefix              cp,
                                   dmrs_typeA_position        dmrs_typeA_pos);

} // namespace ocudu
