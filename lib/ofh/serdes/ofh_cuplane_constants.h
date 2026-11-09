// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#pragma once

namespace ocudu {
namespace ofh {

/// Open Fronthaul payload version as per O-RAN WG4 CUS, Section 7.5.2.2.
constexpr unsigned OFH_PAYLOAD_VERSION = 1U;

/// Maximum allowed value for the beam identifier, see O-RAN.WG4.CUS, 7.5.3.9.
constexpr unsigned MAX_BEAM_ID_VALUE = 32767;

/// Maximum allowed value for the section identifier, see O-RAN.WG4.CUS, 7.5.3.1.
constexpr unsigned MAX_SECTION_ID_VALUE = 4095;

} // namespace ofh
} // namespace ocudu
