// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

/// \file
/// \brief LDPC decoder driver - layered min-sum iterations parametrized by a SIMD kernel.
///
/// Include this file only from the translation unit that defines the kernel, compiled with the instruction set
/// extensions the kernel requires. Define the kernel in an anonymous namespace: the driver instance then has internal
/// linkage and none of its code is shared with translation units compiled for other instruction sets.

#pragma once

#include "ldpc_decoder_impl.h"
#include "ocudu/adt/span.h"
#include <algorithm>

namespace ocudu {

/// \brief LDPC decoder driver.
///
/// Implements the message-passing part of the layered min-sum algorithm. All the loops live in the driver and the
/// arithmetic in the kernel, so that the compiler inlines the whole iteration.
///
/// The kernel processes one SIMD register of LLRs at a time and provides:
///   - \c vector_type: the SIMD register type;
///   - \c span_type and \c const_span_type: views of a buffer as a sequence of SIMD registers, constructible from a
///     byte span and a number of registers, that load and store a register with \c get_at and \c set_at;
///   - \c size: the number of LLRs in a register;
///   - <tt>vector_type zero()</tt>: a register with all elements set to zero;
///   - <tt>vector_type fill(int8_t)</tt>: a register with all elements set to the same value;
///   - <tt>vector_type var_to_check(vector_type soft, vector_type c2v)</tt>: variable-to-check messages;
///   - <tt>void analyze(vector_type& min, vector_type& second_min, vector_type& min_index, vector_type& sign_prod,
///     vector_type v2c, vector_type var_index)</tt>: updates the two minimum absolute values, the index of the minimum
///     and the sign product of the variable-to-check messages reaching a check node;
///   - <tt>vector_type scale(vector_type in, float scaling_factor)</tt>: scales the finite messages;
///   - <tt>vector_type check_to_var(vector_type v2c, vector_type min, vector_type second_min, vector_type min_index,
///     vector_type sign_prod, vector_type var_index)</tt>: check-to-variable messages;
///   - <tt>vector_type soft_bits(vector_type v2c, vector_type c2v)</tt>: soft bits.
///
/// \tparam Kernel SIMD kernel.
template <typename Kernel>
class ldpc_decoder_driver final : public ldpc_decoder_impl
{
  /// SIMD register type.
  using vector_type = typename Kernel::vector_type;

  /// View of a buffer as a sequence of SIMD registers.
  using span_type = typename Kernel::span_type;

  /// Read-only view of a buffer as a sequence of SIMD registers.
  using const_span_type = typename Kernel::const_span_type;

  /// Number of LLRs in a SIMD register.
  static constexpr unsigned simd_size = Kernel::size;

  static_assert(MAX_NODE_SIZE_BYTE % simd_size == 0, "The maximum node size must be a multiple of the SIMD size.");

public:
  /// Constructor: configures the \c force_decoding and \c early_stop_syndrome flags.
  ldpc_decoder_driver(bool cfg_force_decoding, bool cfg_early_stop_syndrome) :
    ldpc_decoder_impl(cfg_force_decoding, cfg_early_stop_syndrome, simd_size)
  {
  }

private:
  // See ldpc_decoder_impl for the documentation.
  void run_iteration(unsigned nof_layers) override
  {
    for (unsigned i_layer = 0; i_layer != nof_layers; ++i_layer) {
      update_variable_to_check_messages(i_layer);
      update_check_to_variable_messages(i_layer);
      update_soft_bits(i_layer);
    }
  }

  /// Returns the number of SIMD registers of a lifted node.
  unsigned get_nof_blocks() const { return node_size_byte / simd_size; }

  /// Returns a byte view of the soft bits of base graph variable node \c i_node.
  span<int8_t> get_soft_bits(unsigned i_node)
  {
    return {reinterpret_cast<int8_t*>(soft_bits.data()) + i_node * node_size_byte, node_size_byte};
  }

  /// Returns a byte view of the check-to-variable messages from layer \c i_layer to message node \c i_node.
  span<int8_t> get_check_to_var(unsigned i_layer, unsigned i_node)
  {
    return {reinterpret_cast<int8_t*>(check_to_var[i_layer].data()) + i_node * node_size_byte, node_size_byte};
  }

  /// \brief Returns a byte view of the variable-to-check messages from message node \c i_node to the current layer.
  ///
  /// Each node stores two consecutive copies of its \c lifting_size messages, so the view spans two nodes. Reading
  /// \c node_size_byte bytes from an index equal to the lifted-edge shift gives the cyclically-shifted messages.
  span<int8_t> get_var_to_check(unsigned i_node)
  {
    return {reinterpret_cast<int8_t*>(var_to_check.data()) + 2 * i_node * node_size_byte, 2 * node_size_byte};
  }

  /// Returns a view of \c node_size_byte bytes of \c buffer starting at byte \c offset.
  const_span_type get_shifted(span<const int8_t> buffer, unsigned offset) const
  {
    return const_span_type(buffer.subspan(offset, node_size_byte), get_nof_blocks());
  }

  /// \brief Writes the second copy of the first \c lifting_size bytes of \c buffer right after them.
  ///
  /// The stores past \c lifting_size overwrite the padding of the first copy, which only affects padding elements.
  void duplicate_node(span<int8_t> buffer)
  {
    unsigned        nof_blocks = get_nof_blocks();
    const_span_type source(buffer.first(node_size_byte), nof_blocks);
    span_type       destination(buffer.subspan(lifting_size, node_size_byte), nof_blocks);

    // The destination registers overlap the source ones when lifting_size is not a multiple of the register size, so
    // ocuduvec::copy does not apply. The stores only reach elements from lifting_size onward, so they never overwrite a
    // valid source element.
    for (unsigned i_block = 0; i_block != nof_blocks; ++i_block) {
      vector_type value = source.get_at(i_block);
      destination.set_at(i_block, value);
    }
  }

  /// Updates the messages going from the variable nodes to the check node \c i_layer.
  void update_variable_to_check_messages(unsigned i_layer)
  {
    const ldpc::BG_adjacency_row_t& var_indices = current_graph->get_adjacency_row(i_layer);
    unsigned                        nof_blocks  = get_nof_blocks();
    bool                            is_c2v_init = is_check_to_var_initialized[i_layer];

    for (ldpc::BG_adjacency_row_t::const_iterator var_index = var_indices.cbegin(); *var_index != ldpc::NO_EDGE;
         ++var_index) {
      // Messages are stored for the high-rate region nodes and for one extension region node, in position
      // bg_N_high_rate.
      unsigned        msg_node = std::min(*var_index, bg_N_high_rate);
      const_span_type soft(get_soft_bits(*var_index), nof_blocks);
      const_span_type c2v(get_check_to_var(i_layer, msg_node), nof_blocks);
      span<int8_t>    v2c_node = get_var_to_check(msg_node);
      span_type       v2c(v2c_node.first(node_size_byte), nof_blocks);

      if (is_c2v_init) {
        for (unsigned i_block = 0; i_block != nof_blocks; ++i_block) {
          vector_type soft_bit = soft.get_at(i_block);
          vector_type c2v_msg  = c2v.get_at(i_block);
          vector_type v2c_msg  = Kernel::var_to_check(soft_bit, c2v_msg);
          v2c.set_at(i_block, v2c_msg);
        }
      } else {
        // A register copy stays inline, while ocuduvec::copy calls memmove and is shared with translation units
        // compiled for other instruction sets.
        for (unsigned i_block = 0; i_block != nof_blocks; ++i_block) {
          vector_type soft_bit = soft.get_at(i_block);
          v2c.set_at(i_block, soft_bit);
        }
      }

      duplicate_node(v2c_node);
    }
  }

  /// Updates the messages going from the check node \c i_layer to the variable nodes.
  void update_check_to_variable_messages(unsigned i_layer)
  {
    const ldpc::BG_adjacency_row_t& var_indices = current_graph->get_adjacency_row(i_layer);
    unsigned                        nof_blocks  = get_nof_blocks();

    // Minimum absolute value of the variable-to-check messages.
    std::array<int8_t, MAX_NODE_SIZE_BYTE> min_var_to_check;

    // Second minimum absolute value of the variable-to-check messages.
    std::array<int8_t, MAX_NODE_SIZE_BYTE> second_min_var_to_check;

    // Edge index of the minimum absolute value.
    std::array<int8_t, MAX_NODE_SIZE_BYTE> min_var_to_check_index;

    // Sign product of the variable-to-check messages, carried by the most significant bit.
    std::array<int8_t, MAX_NODE_SIZE_BYTE> sign_prod_var_to_check;

    // Two consecutive copies of the shifted check-to-variable messages of a node.
    std::array<int8_t, 2 * MAX_NODE_SIZE_BYTE> help_check_to_var;

    // Views of the used part of the buffers.
    span_type    min_v2c(min_var_to_check, nof_blocks);
    span_type    second_min_v2c(second_min_var_to_check, nof_blocks);
    span_type    min_v2c_index(min_var_to_check_index, nof_blocks);
    span_type    sign_prod_v2c(sign_prod_var_to_check, nof_blocks);
    span<int8_t> help_c2v_node = span<int8_t>(help_check_to_var).first(2 * node_size_byte);
    span_type    help_c2v(help_c2v_node.first(node_size_byte), nof_blocks);

    vector_type llr_max = Kernel::fill(LLR_MAX.to_value_type());
    vector_type zero    = Kernel::zero();
    for (unsigned i_block = 0; i_block != nof_blocks; ++i_block) {
      min_v2c.set_at(i_block, llr_max);
      second_min_v2c.set_at(i_block, llr_max);
      min_v2c_index.set_at(i_block, zero);
      sign_prod_v2c.set_at(i_block, zero);
    }

    unsigned i_edge = 0;
    for (ldpc::BG_adjacency_row_t::const_iterator var_index = var_indices.cbegin(); *var_index != ldpc::NO_EDGE;
         ++var_index, ++i_edge) {
      // Messages are stored for the high-rate region nodes and for one extension region node, in position
      // bg_N_high_rate.
      unsigned        msg_node    = std::min(*var_index, bg_N_high_rate);
      unsigned        shift       = current_graph->get_lifted_node(i_layer, *var_index);
      const_span_type v2c_shifted = get_shifted(get_var_to_check(msg_node), shift);
      vector_type     edge_index  = Kernel::fill(static_cast<int8_t>(i_edge));

      for (unsigned i_block = 0; i_block != nof_blocks; ++i_block) {
        vector_type min        = min_v2c.get_at(i_block);
        vector_type second_min = second_min_v2c.get_at(i_block);
        vector_type min_index  = min_v2c_index.get_at(i_block);
        vector_type sign_prod  = sign_prod_v2c.get_at(i_block);
        vector_type v2c_msg    = v2c_shifted.get_at(i_block);
        Kernel::analyze(min, second_min, min_index, sign_prod, v2c_msg, edge_index);
        min_v2c.set_at(i_block, min);
        second_min_v2c.set_at(i_block, second_min);
        min_v2c_index.set_at(i_block, min_index);
        sign_prod_v2c.set_at(i_block, sign_prod);
      }
    }

    // Scale the messages to compensate for the min-sum approximation.
    for (unsigned i_block = 0; i_block != nof_blocks; ++i_block) {
      vector_type min        = min_v2c.get_at(i_block);
      vector_type second_min = second_min_v2c.get_at(i_block);
      min                    = Kernel::scale(min, scaling_factor);
      second_min             = Kernel::scale(second_min, scaling_factor);
      min_v2c.set_at(i_block, min);
      second_min_v2c.set_at(i_block, second_min);
    }

    i_edge = 0;
    for (ldpc::BG_adjacency_row_t::const_iterator var_index = var_indices.cbegin(); *var_index != ldpc::NO_EDGE;
         ++var_index, ++i_edge) {
      // Messages are stored for the high-rate region nodes and for one extension region node, in position
      // bg_N_high_rate.
      unsigned        msg_node    = std::min(*var_index, bg_N_high_rate);
      unsigned        shift       = current_graph->get_lifted_node(i_layer, *var_index);
      const_span_type v2c_shifted = get_shifted(get_var_to_check(msg_node), shift);
      span_type       c2v(get_check_to_var(i_layer, msg_node), nof_blocks);
      vector_type     edge_index = Kernel::fill(static_cast<int8_t>(i_edge));

      // The messages are computed in the shifted domain. Two consecutive copies of them allow reading the messages
      // shifted back as a contiguous block.
      for (unsigned i_block = 0; i_block != nof_blocks; ++i_block) {
        vector_type v2c_msg    = v2c_shifted.get_at(i_block);
        vector_type min        = min_v2c.get_at(i_block);
        vector_type second_min = second_min_v2c.get_at(i_block);
        vector_type min_index  = min_v2c_index.get_at(i_block);
        vector_type sign_prod  = sign_prod_v2c.get_at(i_block);
        vector_type c2v_msg    = Kernel::check_to_var(v2c_msg, min, second_min, min_index, sign_prod, edge_index);
        help_c2v.set_at(i_block, c2v_msg);
      }
      duplicate_node(help_c2v_node);

      const_span_type c2v_shifted_back = get_shifted(help_c2v_node, lifting_size - shift);
      for (unsigned i_block = 0; i_block != nof_blocks; ++i_block) {
        vector_type c2v_msg = c2v_shifted_back.get_at(i_block);
        c2v.set_at(i_block, c2v_msg);
      }
    }

    is_check_to_var_initialized[i_layer] = true;
  }

  /// Updates the soft bits of the variable nodes connected to the check node \c i_layer.
  void update_soft_bits(unsigned i_layer)
  {
    const ldpc::BG_adjacency_row_t& var_indices = current_graph->get_adjacency_row(i_layer);
    unsigned                        nof_blocks  = get_nof_blocks();

    for (ldpc::BG_adjacency_row_t::const_iterator var_index = var_indices.cbegin(); *var_index != ldpc::NO_EDGE;
         ++var_index) {
      // Messages are stored for the high-rate region nodes and for one extension region node, in position
      // bg_N_high_rate.
      unsigned        msg_node = std::min(*var_index, bg_N_high_rate);
      span_type       soft(get_soft_bits(*var_index), nof_blocks);
      const_span_type c2v(get_check_to_var(i_layer, msg_node), nof_blocks);
      const_span_type v2c(get_var_to_check(msg_node).first(node_size_byte), nof_blocks);

      for (unsigned i_block = 0; i_block != nof_blocks; ++i_block) {
        vector_type v2c_msg  = v2c.get_at(i_block);
        vector_type c2v_msg  = c2v.get_at(i_block);
        vector_type soft_bit = Kernel::soft_bits(v2c_msg, c2v_msg);
        soft.set_at(i_block, soft_bit);
      }
    }
  }
};

} // namespace ocudu
