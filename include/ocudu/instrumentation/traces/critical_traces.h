// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#pragma once

#include "ocudu/ran/du_types.h"
#include "ocudu/support/tracing/rusage_trace_recorder.h"

namespace ocudu {

/// General event tracing for critical events such as real-time errors.
extern file_event_tracer<true> general_critical_tracer;

/// \brief Pushes a severe instant trace event to \c general_critical_tracer.
///
/// Suitable for use as a \c ocudulog::set_warning_trace_hook callback, to trigger the flush of the pending trace
/// events whenever a warning is logged.
void trigger_critical_trace_on_warning();

} // namespace ocudu
