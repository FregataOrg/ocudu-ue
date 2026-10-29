// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#pragma once

#include <cstdint>

namespace ocudu {
namespace fapi {

/// \file
/// \brief PHY capabilities reported in the PARAM.response message.
///
/// The structures below mirror a subset of the PARAM TLVs of SCF-222 Section 3.3.1.4. Each field cites the TLV tag it
/// corresponds to. The subset covers the capabilities that the layer 2 needs to size its precoding tables and to
/// bound its spatial scheduling decisions. It is not the complete TLV set, and the encoding is the native one rather
/// than the tag-length-value encoding of the specification.

/// DL spatial multiplexing options, as per TLV 0x016e, field spatial-DL-MUX-Option-v8.
enum class dl_spatial_mux_option : uint8_t {
  /// Semi-static precoding applied in the L1 PHY. Bit [0].
  semi_static_precoding_in_l1 = 0x01,
  /// Beamforming applied in the L1 PHY. Bit [1].
  beamforming_in_l1 = 0x02,
  /// Beamforming applied in the O-RU. Bit [2].
  beamforming_in_oru = 0x04,
  /// Dynamic precoding. Bit [3].
  dynamic_precoding = 0x08
};

/// Bitmap of DL spatial multiplexing options.
class dl_spatial_mux_options
{
public:
  dl_spatial_mux_options() = default;
  explicit dl_spatial_mux_options(uint8_t bitmap_) : bitmap(bitmap_) {}

  /// Returns true if the given option is supported.
  bool supports(dl_spatial_mux_option option) const { return (bitmap & static_cast<uint8_t>(option)) != 0; }

  /// Adds the given option to the bitmap.
  void set(dl_spatial_mux_option option) { bitmap |= static_cast<uint8_t>(option); }

  /// Returns the raw bitmap.
  uint8_t value() const { return bitmap; }

private:
  uint8_t bitmap = 0;
};

/// Scope of the semi-static beam identifier signalling, as per TLV 0x0173.
enum class beam_id_scope : uint16_t {
  /// Beam identifiers in P7 may be looked up in the local digital beam matrix. Bit [0].
  local_lookup = 0x01,
  /// Beam identifiers in P7 may be signalled transparently to the lower PHY. Bit [1].
  transparent_to_low_phy = 0x02
};

/// PDSCH capabilities, as per SCF-222 Table 3.3.1.4-10.
struct pdsch_capabilities {
  /// Maximum number of MIMO layers for PDSCH. TLV 0x001b.
  uint8_t max_number_mimo_layers = 1;
  /// Maximum number of MU-MIMO users per slot. TLV 0x001d.
  uint8_t max_mu_mimo_users = 1;
};

/// Spatial multiplexing and MIMO capabilities, as per SCF-222 Table 3.3.1.4-26.
struct spatial_multiplexing_capabilities {
  /// Maximum number of DL spatial streams per slot. TLV 0x0151.
  uint16_t max_num_dl_spatial_streams = 1;
  /// Maximum number of UL spatial streams per slot. TLV 0x0153.
  uint16_t max_num_ul_spatial_streams = 1;
  /// Maximum number of MU-MIMO layers for PDSCH. TLV 0x0094, array entry [0].
  uint8_t max_num_mu_mimo_layers_pdsch = 1;
  /// Supported DL spatial multiplexing options. TLV 0x016e.
  dl_spatial_mux_options dl_mux_options;
};

/// Semi-static precoding and beamforming capabilities, as per SCF-222 Table 3.3.1.4-27.
struct precoding_and_beamforming_capabilities {
  /// Total number of beam weights that may be stored across all configured beam weight vectors. TLV 0x0171.
  uint32_t num_beam_weights = 0;
  /// Total number of precoding weights that may be stored across all configured precoding matrices. TLV 0x0172.
  uint32_t num_precoding_weights = 0;
  /// Bitmap of the supported beam identifier scopes, built from \ref beam_id_scope. TLV 0x0173.
  uint16_t scope_of_beam_ids = 0;
  /// \brief Number of precoding matrices the physical layer stores for a cell.
  ///
  /// Bounds the index space of the precoding table, static and dynamic entries together.
  uint32_t num_precoding_matrices = 0;
};

/// Carrier capabilities, as per SCF-222 Table 3.3.1.4-7.
struct carrier_capabilities {
  /// Maximum number of transmit antenna ports the PHY accepts in the carrier configuration.
  uint16_t max_num_tx_ant = 1;
  /// Maximum number of receive antenna ports the PHY accepts in the carrier configuration.
  uint16_t max_num_rx_ant = 1;
};

/// PHY capabilities reported in the PARAM.response message, as per SCF-222 Section 3.3.1.4.
struct phy_capabilities {
  carrier_capabilities                   carrier;
  pdsch_capabilities                     pdsch;
  spatial_multiplexing_capabilities      spatial_multiplexing;
  precoding_and_beamforming_capabilities precoding_and_beamforming;
};

} // namespace fapi
} // namespace ocudu
