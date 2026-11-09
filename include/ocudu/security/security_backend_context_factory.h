// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#pragma once

#include "ocudu/security/security_backend_context.h"
#include <memory>

/// This factory header file depends on the security engine interfaces (see above include list). It is kept separate as
/// clients of the Security engine interfaces dont need to call factory methods.
namespace ocudu {

// Valid types for the backend security context.
// Only DPDK requires context, so there is only null and DPDK types.
enum class security_backend_context_type { null, dpdk };

struct security_backend_context_creation_message {
  security_backend_context_type type = security_backend_context_type::null;
};

/// Creates an instance of a TX security engine.
std::unique_ptr<security::security_backend_context>
create_security_backend_context(const security_backend_context_creation_message& msg);

} // namespace ocudu
