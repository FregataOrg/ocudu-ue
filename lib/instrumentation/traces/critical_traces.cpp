// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#include "ocudu/instrumentation/traces/critical_traces.h"

ocudu::file_event_tracer<true> ocudu::general_critical_tracer;

void ocudu::trigger_critical_trace_on_warning()
{
  general_critical_tracer << instant_trace_event{
      "warning", instant_trace_event::cpu_scope::global, instant_trace_event::event_criticality::severe};
}
