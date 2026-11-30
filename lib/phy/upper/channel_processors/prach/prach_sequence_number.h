// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#pragma once

namespace ocudu {

/// Returns the sequence number \f$u\f$ of a long PRACH preamble root, as per TS 38.211, Table 6.3.3.1-3.
unsigned prach_get_sequence_number_long(unsigned root_sequence_index);

/// Returns the sequence number \f$u\f$ of a short PRACH preamble root, as per TS 38.211, Table 6.3.3.1-4.
unsigned prach_get_sequence_number_short(unsigned root_sequence_index);

} // namespace ocudu
