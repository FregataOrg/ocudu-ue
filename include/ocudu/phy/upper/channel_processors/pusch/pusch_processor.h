// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#pragma once

#include "ocudu/adt/expected.h"
#include "ocudu/adt/span.h"
#include "ocudu/phy/upper/channel_processors/pusch/pusch_receive_configuration.h"
#include "ocudu/phy/upper/unique_rx_buffer.h"
#include <string>

namespace ocudu {

class pusch_processor_result_notifier;
class resource_grid_reader;

/// \brief Describes the PUSCH processor interface.
///
/// It performs the decoding of PUSCH described in TS38.211 Section 6.3.1.
///
class pusch_processor
{
public:
  /// \brief Collects the parameters of a single UE and its buffers.
  struct ue_specific_parameters {
    /// \brief Dedicated UE parameters.
    ///
    /// It refers to a grant owned by the PUSCH receive configuration, which must outlive the processing.
    const pusch_receive_configuration::ue_grant& grant;
    /// Receive rate matching buffer.
    unique_rx_buffer rm_buffer;
    /// Received transport block data. Its size determines the transport block size.
    span<uint8_t> data;
  };

  /// \brief Channel size as seen by the PUSCH channel estimator.
  ///
  /// Coincides with the maximum PDU size.
  struct channel_size {
    /// Number of contiguous PRBs considered for channel estimation.
    unsigned nof_prb;
    /// Number of contiguous OFDM symbols considered for channel estimation.
    unsigned nof_symbols;
    /// Number of receive ports.
    unsigned nof_rx_ports;
    /// Number of transmit layers, summed over all the UEs.
    unsigned nof_tx_layers;
  };

  /// Default destructor.
  virtual ~pusch_processor() = default;

  /// \brief Processes a PUSCH transmission.
  ///
  /// The processor takes the rate matching buffer of each UE. The size of the transport block of each UE is given by
  /// the size of its data.
  ///
  /// \param[in]     notifier Result notification interface.
  /// \param[in]     grid     Source resource grid.
  /// \param[in]     common   Parameters common to all the UEs that share the transmission.
  /// \param[in,out] ues      Parameters and buffers of each UE.
  virtual void process(pusch_processor_result_notifier&                      notifier,
                       const resource_grid_reader&                           grid,
                       const pusch_receive_configuration::common_parameters& common,
                       span<ue_specific_parameters>                          ues) = 0;
};

/// \brief Describes the PUSCH processor validator interface.
class pusch_pdu_validator
{
public:
  /// Default destructor.
  virtual ~pusch_pdu_validator() = default;

  /// \brief Validates PUSCH processor configuration parameters.
  /// \param[in] common Parameters common to all the UEs that share the transmission.
  /// \param[in] ues    Grants of the UEs that share the transmission.
  /// \return A success if the parameters are supported, an error message otherwise.
  virtual error_type<std::string> is_valid(const pusch_receive_configuration::common_parameters& common,
                                           span<const pusch_processor::ue_specific_parameters>   ues) const = 0;
};

} // namespace ocudu
