// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#pragma once

namespace ocudu::security {

// Base class for security backend global context.
//
// Some security backends, such as DPDK, require globally setup context.
// This class allows us to create the common context in an abstract manner, to later on be downcast
// to the specific backend context object.
class security_backend_context
{};

} // namespace ocudu::security
