// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#pragma once

#include "apps/services/worker_manager/pcap_executor_mapper.h"
#include "o_du_high_unit_config.h"
#include "ocudu/pcap/dlt_pcap.h"
#include "ocudu/pcap/mac_pcap.h"
#include "ocudu/pcap/rlc_pcap.h"
#include "ocudu/support/signal_observer.h"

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

struct flexible_o_du_pcaps {
  /// DLT PCAPs.
  flushable_pcap<dlt_pcap> f1ap;
  flushable_pcap<dlt_pcap> f1u;
  flushable_pcap<dlt_pcap> e2ap;
  /// MAC and RLC PCAPs.
  flushable_pcap<mac_pcap> mac;
  flushable_pcap<rlc_pcap> rlc;

  /// \brief Destroy (close and flush) the PCAPs.
  void reset()
  {
    f1ap.reset();
    f1u.reset();
    e2ap.reset();
    mac.reset();
    rlc.reset();
  }
};

/// Creates the PCAPs of the O-RAN DU.
inline flexible_o_du_pcaps create_o_du_pcaps(const o_du_high_unit_config& config,
                                             du_pcap_executor_mapper&     du_execs,
                                             signal_dispatcher&           signal_source)
{
  const auto& pcaps_cfg = config.du_high_cfg.config.pcaps;
  const auto& mac_cfg   = pcaps_cfg.mac;
  const auto& rlc_cfg   = pcaps_cfg.rlc;

  if (mac_cfg.type != "dlt" && mac_cfg.type != "udp") {
    report_error("Invalid type for MAC PCAP. type={}\n", mac_cfg.type);
  }

  if (rlc_cfg.rb_type != "all" && rlc_cfg.rb_type != "srb" && rlc_cfg.rb_type != "drb") {
    report_error("Invalid rb_type for RLC PCAP. rb_type={}\n", rlc_cfg.rb_type);
  }

  const auto& f1ap_cfg = pcaps_cfg.f1ap;
  const auto& f1u_cfg  = pcaps_cfg.f1u;
  const auto& e2_cfg   = config.e2_cfg.pcaps;

  return flexible_o_du_pcaps{
      .f1ap = make_flushable_pcap(signal_source,
                                  f1ap_cfg.enabled ? create_f1ap_pcap(f1ap_cfg.filename, du_execs.get_f1ap_executor())
                                                   : create_null_dlt_pcap()),
      .f1u  = make_flushable_pcap(signal_source,
                                 f1u_cfg.enabled ? create_gtpu_pcap(f1u_cfg.filename, du_execs.get_f1u_executor())
                                                  : create_null_dlt_pcap()),
      .e2ap = make_flushable_pcap(signal_source,
                                  e2_cfg.enabled ? create_e2ap_pcap(e2_cfg.filename, du_execs.get_e2ap_executor())
                                                 : create_null_dlt_pcap()),
      .mac  = make_flushable_pcap(signal_source,
                                 mac_cfg.enabled
                                      ? create_mac_pcap(mac_cfg.filename,
                                                       mac_cfg.type == "dlt" ? mac_pcap_type::dlt : mac_pcap_type::udp,
                                                       du_execs.get_mac_executor())
                                      : create_null_mac_pcap()),
      .rlc  = make_flushable_pcap(signal_source,
                                 rlc_cfg.enabled ? create_rlc_pcap(rlc_cfg.filename,
                                                                   du_execs.get_rlc_executor(),
                                                                   rlc_cfg.rb_type != "drb",
                                                                   rlc_cfg.rb_type != "srb")
                                                  : create_null_rlc_pcap())};
}

} // namespace ocudu
