// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

/// \file
/// \brief LDPC decoder declaration - common part of the algorithm.

#pragma once

#include "ldpc_graph_impl.h"
#include "ocudu/phy/upper/channel_coding/ldpc/ldpc_decoder.h"

namespace ocudu {
namespace ldpc {
/// Maximum number of information bits in a codeblock (before shortening).
constexpr unsigned MAX_BG_K = 22;
} // namespace ldpc

/// \brief LDPC decoder - common part of the layered min-sum algorithm.
///
/// Holds the decoder state and implements everything but the message-passing iterations: configuration, loading of the
/// input LLRs, early stopping and hard decisions. A derived class implements \ref run_iteration. This part is compiled
/// without any instruction set extension.
class ldpc_decoder_impl : public ldpc_decoder
{
public:
  /// \brief Maximum degree of a check node.
  ///
  /// In the base graph, each check node is connected, at most, to all variable nodes in the high-rate region
  /// (of maximum length max_BG_K + 4) and an extra variable node in the extension region.
  static constexpr unsigned MAX_CHECK_NODE_DEGREE = ldpc::MAX_BG_K + 5;

  /// Maximum number of bytes of a lifted node, including the padding up to a multiple of the SIMD register size.
  static constexpr unsigned MAX_NODE_SIZE_BYTE = ldpc::MAX_LIFTING_SIZE;

  /// \brief Constructor: configures the decoder flags and the SIMD register size.
  /// \param[in] cfg_force_decoding      Forces the decoder to decode even if there are not enough soft bits at the
  /// input. \param[in] cfg_early_stop_syndrome Uses the LDPC syndrome as an early stop mechanism. \param[in]
  /// simd_size_byte_         Number of LLRs processed together by the decoder kernel.
  ldpc_decoder_impl(bool cfg_force_decoding, bool cfg_early_stop_syndrome, unsigned simd_size_byte_);

  // See interface for the documentation.
  std::optional<unsigned> decode(bit_buffer&                      output,
                                 span<const log_likelihood_ratio> input,
                                 crc_calculator*                  crc,
                                 const configuration&             cfg) override;

protected:
  /// Base graph edge between a check node and a variable node.
  struct graph_edge {
    /// Index of the variable node in the base graph.
    uint16_t var_node;
    /// \brief Index of the message node.
    ///
    /// Messages are stored only for the high-rate region (indices 0 to bg_N_high_rate - 1) and, if applicable, for one
    /// single node of the extension region, stored in position bg_N_high_rate. Recall that, from layer 4 onward, each
    /// layer is connected to only one node in the extension region.
    uint16_t msg_node;
    /// Cyclic shift of the lifted edge.
    uint16_t shift;
  };

  /// Base graph edges of a check node, that is, of a decoder layer.
  struct graph_layer {
    /// Edges of the check node.
    std::array<graph_edge, ldpc::MAX_BG_CHECK_EDGES> edges;
    /// Number of valid edges.
    unsigned degree;
  };

  /// \brief Runs one decoding iteration over the first \c nof_layers layers.
  ///
  /// For each layer, the implementation updates the variable-to-check messages, the check-to-variable messages and the
  /// soft bits, in this order.
  virtual void run_iteration(unsigned nof_layers) = 0;

  /// Lifting size as a natural number (as opposed to an element from ocudu::ldpc::lifting_size_t).
  uint16_t lifting_size = 2;
  /// Number of bytes used to store a lifted node.
  unsigned node_size_byte = 2;
  /// Scaling factor of the normalized min-sum algorithm.
  float scaling_factor = 0.8;

  /// Edges of all layers of the current graph.
  std::array<graph_layer, ldpc::MAX_BG_M> layers;

  /// Buffer to store the current value of the soft bits.
  std::array<log_likelihood_ratio, static_cast<size_t>(ldpc::MAX_BG_N_FULL* MAX_NODE_SIZE_BYTE)> soft_bits;

  /// \brief Buffer to store the current value of the variable-to-check messages.
  ///
  /// Implementing a layered-based algorithm, we only need to store the variable-to-check messages corresponding
  /// to the current (base graph) check node.
  /// \remark The factor 2 stems from the fact that we store two copies of all messages to facilitate their circular
  ///         shift.
  std::array<log_likelihood_ratio, static_cast<size_t>(2 * MAX_CHECK_NODE_DEGREE * MAX_NODE_SIZE_BYTE)> var_to_check =
      {};

  /// Buffer to store the current value of the check-to-variable messages.
  std::array<std::array<log_likelihood_ratio, static_cast<size_t>(MAX_CHECK_NODE_DEGREE* MAX_NODE_SIZE_BYTE)>,
             ldpc::MAX_BG_M>
      check_to_var;

  /// Initialization flags of check-to-variable messages: true if initialized.
  std::array<bool, ldpc::MAX_BG_M> is_check_to_var_initialized;

private:
  /// Initializes the decoder inner variables.
  void init(const configuration& cfg);

  /// Fills \ref layers with the edges of the current graph.
  void load_graph_layers();

  /// \brief Loads the input log-likelihood ratios into the soft-bit buffers.
  ///
  /// \param[in] llrs     Full LLR input buffer.
  /// \param[in] nof_llrs Number of significant LLRs.
  void load_soft_bits(span<const log_likelihood_ratio> llrs, unsigned nof_llrs);

  /// \brief Converts soft bits into hard bits and returns the decoded message.
  ///
  /// \param[out] out Destination bit buffer.
  /// \return True if none of the soft bits is zero. Otherwise, false.
  bool get_hard_bits(bit_buffer& out) const;

  /// \brief Checks the syndrome of the LDPC code.
  /// \return True if the syndrome check is positive: the codeblock satisfies all parity checks and the syndrome is
  /// zero. False, otherwise.
  bool check_syndrome() const;

  /// Soft bits clamp lower bound.
  static constexpr log_likelihood_ratio soft_bits_clamp_low = -64;
  /// Soft bits clamp higher bound.
  static constexpr log_likelihood_ratio soft_bits_clamp_high = 64;
  /// Number of LLRs processed together by the decoder kernel.
  unsigned simd_size_byte;
  /// Pointer to the Tanner graph (~ parity check matrix) used by the encoding algorithm.
  const ldpc_graph_impl* current_graph = nullptr;
  /// Number of base graph variable nodes corresponding to information bits.
  uint16_t bg_K = 22;
  /// Number of base graph variable nodes after shortening.
  uint16_t bg_N_short = 66;
  /// Number of base graph variable nodes in the high-rate region.
  uint16_t bg_N_high_rate = 26;
  /// Number of base graph check nodes.
  uint16_t bg_M = 46;
  /// \brief Number of used variable nodes.
  ///
  /// Instead of using all the variable nodes and setting to zero all the punctured LLRs, the decoder will work only
  /// with the enough variable nodes to accommodate all LLRs provided by the input vector. It is a multiple of the
  /// lifting size.
  uint16_t codeblock_length = 52;
  /// Number of significant (not filler) bits.
  uint16_t nof_significant_bits = 44;

  /// Maximum number of iterations
  unsigned max_iterations = 6;
  /// Forces the decoder to decode even if there are not enough soft bits at the input.
  bool force_decoding;
  /// Use the LDPC syndrome as an early stop mechanism. Note the syndrome is ignored if the CRC calculator is provided.
  bool early_stop_syndrome;
};

} // namespace ocudu
