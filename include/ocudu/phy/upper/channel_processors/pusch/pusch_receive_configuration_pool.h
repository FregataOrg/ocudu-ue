// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#pragma once

#include "ocudu/phy/upper/channel_processors/pusch/pusch_receive_configuration.h"
#include "ocudu/support/memory_pool/bounded_object_pool.h"

namespace ocudu {

/// Pool of PUSCH receive configurations.
using pusch_receive_configuration_pool = bounded_rc_object_pool<pusch_receive_configuration>;

/// Reference-counted PUSCH receive configuration taken from a \ref pusch_receive_configuration_pool.
using pusch_receive_configuration_ptr = pusch_receive_configuration_pool::ptr;

} // namespace ocudu
