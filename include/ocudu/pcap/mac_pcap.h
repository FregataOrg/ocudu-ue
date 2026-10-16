// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#pragma once

#include "pdu_producer.h"
#include "ocudu/adt/byte_buffer.h"
#include "ocudu/adt/span.h"
#include <cstdint>
#include <memory>
#include <optional>

namespace ocudu {

class task_executor;

// Radio Type
constexpr uint8_t PCAP_FDD_RADIO = 1;
constexpr uint8_t PCAP_TDD_RADIO = 2;

// Direction
constexpr uint8_t PCAP_DIRECTION_UPLINK   = 0;
constexpr uint8_t PCAP_DIRECTION_DOWNLINK = 1;

// RNTI types
constexpr uint8_t PCAP_NO_RNTI     = 0; // Used for BCH-BCH
constexpr uint8_t PCAP_P_RNTI      = 1;
constexpr uint8_t PCAP_RA_RNTI     = 2;
constexpr uint8_t PCAP_C_RNTI      = 3;
constexpr uint8_t PCAP_SI_RNTI     = 4;
constexpr uint8_t PCAP_SPS_RNTI    = 5;
constexpr uint8_t PCAP_M_RNTI      = 6;
constexpr uint8_t PCAP_SL_BCH_RNTI = 7;
constexpr uint8_t PCAP_SL_RNTI     = 8;
constexpr uint8_t PCAP_SC_RNTI     = 9;
constexpr uint8_t PCAP_G_RNTI      = 10;

// Context information for every MAC NR PDU that will be logged
struct mac_nr_context_info {
  uint8_t  radioType;
  uint8_t  direction;
  uint8_t  rntiType;
  uint16_t rnti;
  uint16_t ueid;
  uint8_t  harqid;

  uint8_t phr_type2_othercell;

  uint16_t system_frame_number;
  uint8_t  sub_frame_number;
  uint16_t length;
};

enum class mac_pcap_type { udp, dlt };

/// \brief Non-owning callback that writes a batch of PDUs (via mac_pcap::push_pdu()) on demand.
///
/// Allocation-free view of a null-argument callable (see \ref pdu_producer_view). The wrapped callable is not
/// owned and must remain alive for the duration of the call; \c mac_pcap::push_pdus() always invokes it
/// synchronously, which makes the non-owning view safe.
using pdu_batch_writer = pdu_producer_view<void>;

/// \brief Interface class for writing a MAC PCAP to a file.
class mac_pcap
{
public:
  virtual ~mac_pcap() = default;

  /// Type of a callable that produces a PDU on demand. \c std::nullopt (or an empty PDU) means "skip the write".
  using pdu_producer = pdu_producer_view<std::optional<byte_buffer>>;

  virtual void flush()                                                               = 0;
  virtual void close()                                                               = 0;
  virtual void push_pdu(const mac_nr_context_info& context, const_span<uint8_t> pdu) = 0;
  virtual void push_pdu(const mac_nr_context_info& context, byte_buffer pdu)         = 0;

  /// \brief Push a lazily-produced PDU to be written to the PCAP file.
  ///
  /// \param make_pdu Producer of the PDU; invoked only when this sink actually writes PDUs (see dlt_pcap).
  virtual void push_pdu(const mac_nr_context_info& context, const pdu_producer& make_pdu) = 0;

  /// \brief Push a batch of PDUs, written by \p write_fn on demand.
  ///
  /// \param write_fn Callable that writes a whole pass of PDUs (e.g. all PDUs of a slot) via push_pdu(). It is
  /// invoked only when this sink actually writes PDUs, so the cost of iterating the scheduled PDUs and building
  /// their PCAP contexts is not paid when the PCAP is disabled. Use this overload to defer a whole write pass
  /// (i.e. an early exit without querying the sink's enabled state and without any heap allocation, see
  /// \ref pdu_batch_writer).
  ///
  /// \remark \p write_fn is always invoked synchronously (inline in this call), so it may capture local state by
  /// reference and may recursively call push_pdu() on this sink.
  virtual void push_pdus(const pdu_batch_writer& write_fn) = 0;
};

/// Creates a MAC pcap writer to a file.
std::unique_ptr<mac_pcap>
create_mac_pcap(const std::string& filename, mac_pcap_type pcap_type, task_executor& backend_exec);
std::unique_ptr<mac_pcap> create_null_mac_pcap();

/// Null sink for MAC pcap messages. This is useful in unit tests and when the application disables pcaps.
class null_mac_pcap : public mac_pcap
{
public:
  void flush() override {}
  void close() override {}
  void push_pdu(const mac_nr_context_info& context, const_span<uint8_t> pdu) override {}
  void push_pdu(const mac_nr_context_info& context, byte_buffer pdu) override {}
  /// Disabled sink: the producer is deliberately not invoked.
  void push_pdu(const mac_nr_context_info& context, const pdu_producer& make_pdu) override {}
  /// Disabled sink: the batch writer is deliberately not invoked.
  void push_pdus(const pdu_batch_writer& write_fn) override {}
};

} // namespace ocudu
