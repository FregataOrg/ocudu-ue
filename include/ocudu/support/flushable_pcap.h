// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#pragma once

#include "ocudu/support/signal_observer.h"
#include <memory>

namespace ocudu {

/// \brief A PCAP bundled with the signal observer that flushes it.
///
/// Members are destroyed in inverse declaration order, so the flusher always goes before the PCAP it points to.
template <typename Pcap>
struct flushable_pcap {
  std::unique_ptr<Pcap>            pcap;
  std::unique_ptr<signal_observer> flusher;

  Pcap& operator*() const { return *pcap; }

  /// Detaches from the signal dispatcher first, then closes and flushes the PCAP.
  void reset()
  {
    flusher.reset();
    pcap.reset();
  }
};

/// Wraps a PCAP so that it gets flushed when the signal dispatcher signals.
template <typename Pcap>
flushable_pcap<Pcap> make_flushable_pcap(signal_dispatcher& signal_source, std::unique_ptr<Pcap> pcap)
{
  Pcap& pcap_ref = *pcap;
  return {.pcap    = std::move(pcap),
          .flusher = std::make_unique<signal_observer>(signal_source, [&pcap_ref]() { pcap_ref.flush(); })};
}

} // namespace ocudu
