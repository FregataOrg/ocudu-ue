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

/// \brief Interface class for writing a DLT PCAP to a file.
class dlt_pcap
{
public:
  virtual ~dlt_pcap() = default;

  /// Type of a callable that produces a PDU on demand. \c std::nullopt (or an empty PDU) means "skip the write".
  using pdu_producer = pdu_producer_view<std::optional<byte_buffer>>;

  /// Flush all the pending writes to the PCAP file.
  virtual void flush() = 0;

  /// Close the PCAP file.
  virtual void close() = 0;

  /// Push a PDU to be written to the PCAP file.
  virtual void push_pdu(const_span<uint8_t> pdu) = 0;

  /// Push a PDU to be written to the PCAP file.
  /// PCAP writer is a no-op when disabled.
  virtual void push_pdu(byte_buffer pdu) = 0;

  /// \brief Push a lazily-produced PDU to be written to the PCAP file.
  ///
  /// \param make_pdu Producer of the PDU. It is invoked only when this sink actually writes PDUs, so the cost of
  /// copying or ASN.1-encoding the PDU is not paid when the PCAP is disabled. A \c std::nullopt result (e.g. a
  /// failed pack) or an empty PDU skips the write. Use this overload whenever preparing the PDU is more
  /// expensive than the call itself.
  virtual void push_pdu(const pdu_producer& make_pdu) = 0;
};

/// \brief Creates a layer DLT PCAP sink that writes the incoming PDUs to a pcap file.
std::unique_ptr<dlt_pcap> create_null_dlt_pcap();
std::unique_ptr<dlt_pcap> create_ngap_pcap(const std::string& filename, task_executor& backend_exec);
std::unique_ptr<dlt_pcap> create_xnap_pcap(const std::string& filename, task_executor& backend_exec);
std::unique_ptr<dlt_pcap> create_f1ap_pcap(const std::string& filename, task_executor& backend_exec);
std::unique_ptr<dlt_pcap> create_e1ap_pcap(const std::string& filename, task_executor& backend_exec);
std::unique_ptr<dlt_pcap> create_gtpu_pcap(const std::string& filename, task_executor& backend_exec);
std::unique_ptr<dlt_pcap> create_e2ap_pcap(const std::string& filename, task_executor& backend_exec);

/// Null sink for DLT pcap messages. This is useful in unit tests and when the application disables pcaps.
class null_dlt_pcap : public dlt_pcap
{
public:
  void flush() override {}
  void close() override {}
  void push_pdu(const_span<uint8_t> pdu) override {}
  void push_pdu(byte_buffer pdu) override {}
  /// Disabled sink: the producer is deliberately not invoked.
  void push_pdu(const pdu_producer& make_pdu) override {}
};

} // namespace ocudu
