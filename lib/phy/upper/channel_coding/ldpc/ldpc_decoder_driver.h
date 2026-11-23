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
#include "ocudu/support/ocudu_assert.h"

namespace ocudu {

/// \brief LDPC decoder driver.
///
/// Implements the message-passing part of the layered min-sum algorithm. All the loops live in the driver and the
/// arithmetic in the kernel, so that the compiler inlines the whole iteration.
///
/// The kernel processes one SIMD register of LLRs at a time and provides:
///   - \c vector_type: the SIMD register type;
///   - \c size: the number of LLRs in a register;
///   - <tt>vector_type load(span<const int8_t> buffer, unsigned index)</tt> and
///     <tt>void store(span<int8_t> buffer, unsigned index, vector_type value)</tt>: unaligned access to the register
///     starting at \c index, asserting that the register fits in \c buffer;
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

  /// Returns a view of the soft bits of base graph variable node \c i_node.
  span<int8_t> get_soft_bits(unsigned i_node)
  {
    return {reinterpret_cast<int8_t*>(soft_bits.data()) + i_node * node_size_byte, node_size_byte};
  }

  /// Returns a view of the check-to-variable messages from layer \c i_layer to message node \c i_node.
  span<int8_t> get_check_to_var(unsigned i_layer, unsigned i_node)
  {
    return {reinterpret_cast<int8_t*>(check_to_var[i_layer].data()) + i_node * node_size_byte, node_size_byte};
  }

  /// \brief Returns a view of the variable-to-check messages from message node \c i_node to the current layer.
  ///
  /// Each node stores two consecutive copies of its \c lifting_size messages, so the view spans two nodes. Reading
  /// \c node_size_byte bytes from an index equal to the lifted-edge shift gives the cyclically-shifted messages.
  span<int8_t> get_var_to_check(unsigned i_node)
  {
    return {reinterpret_cast<int8_t*>(var_to_check.data()) + 2 * i_node * node_size_byte, 2 * node_size_byte};
  }

  /// \brief Writes the second copy of the first \c lifting_size bytes of \c buffer right after them.
  ///
  /// The stores past \c lifting_size overwrite the padding of the first copy, which only affects padding elements.
  void duplicate_node(span<int8_t> buffer, unsigned nof_blocks)
  {
    // The destination registers overlap the source ones when lifting_size is not a multiple of the register size, so
    // ocuduvec::copy does not apply. The stores only reach elements from lifting_size onward, so they never overwrite a
    // valid source element.
    for (unsigned i_block = 0; i_block != nof_blocks; ++i_block) {
      vector_type value = Kernel::load(buffer, i_block * simd_size);
      Kernel::store(buffer, lifting_size + i_block * simd_size, value);
    }
  }

  /// Updates the messages going from the variable nodes to the check node \c i_layer.
  void update_variable_to_check_messages(unsigned i_layer)
  {
    const graph_layer& layer       = layers[i_layer];
    unsigned           nof_blocks  = node_size_byte / simd_size;
    bool               is_c2v_init = is_check_to_var_initialized[i_layer];

    for (unsigned i_edge = 0; i_edge != layer.degree; ++i_edge) {
      const graph_edge&  edge = layer.edges[i_edge];
      span<const int8_t> soft = get_soft_bits(edge.var_node);
      span<const int8_t> c2v  = get_check_to_var(i_layer, edge.msg_node);
      span<int8_t>       v2c  = get_var_to_check(edge.msg_node);

      if (is_c2v_init) {
        for (unsigned i_block = 0; i_block != nof_blocks; ++i_block) {
          unsigned    offset   = i_block * simd_size;
          vector_type soft_bit = Kernel::load(soft, offset);
          vector_type c2v_msg  = Kernel::load(c2v, offset);
          vector_type v2c_msg  = Kernel::var_to_check(soft_bit, c2v_msg);
          Kernel::store(v2c, offset, v2c_msg);
        }
      } else {
        // A register copy stays inline, while ocuduvec::copy calls memmove and is shared with translation units
        // compiled for other instruction sets.
        for (unsigned i_block = 0; i_block != nof_blocks; ++i_block) {
          unsigned    offset   = i_block * simd_size;
          vector_type soft_bit = Kernel::load(soft, offset);
          Kernel::store(v2c, offset, soft_bit);
        }
      }

      duplicate_node(v2c, nof_blocks);
    }
  }

  /// Updates the messages going from the check node \c i_layer to the variable nodes.
  void update_check_to_variable_messages(unsigned i_layer)
  {
    const graph_layer& layer      = layers[i_layer];
    unsigned           nof_blocks = node_size_byte / simd_size;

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
    span<int8_t> min_v2c        = span<int8_t>(min_var_to_check).first(node_size_byte);
    span<int8_t> second_min_v2c = span<int8_t>(second_min_var_to_check).first(node_size_byte);
    span<int8_t> min_v2c_index  = span<int8_t>(min_var_to_check_index).first(node_size_byte);
    span<int8_t> sign_prod_v2c  = span<int8_t>(sign_prod_var_to_check).first(node_size_byte);
    span<int8_t> help_c2v       = span<int8_t>(help_check_to_var).first(2 * node_size_byte);

    vector_type llr_max = Kernel::fill(LLR_MAX.to_value_type());
    vector_type zero    = Kernel::zero();
    for (unsigned i_block = 0; i_block != nof_blocks; ++i_block) {
      unsigned offset = i_block * simd_size;
      Kernel::store(min_v2c, offset, llr_max);
      Kernel::store(second_min_v2c, offset, llr_max);
      Kernel::store(min_v2c_index, offset, zero);
      Kernel::store(sign_prod_v2c, offset, zero);
    }

    for (unsigned i_edge = 0; i_edge != layer.degree; ++i_edge) {
      const graph_edge& edge = layer.edges[i_edge];

      // Taking the shifted view once per edge lets all the buffers share the block offset, which the compiler folds
      // into the addressing mode.
      span<const int8_t> v2c_shifted = get_var_to_check(edge.msg_node).subspan(edge.shift, node_size_byte);
      vector_type        var_index   = Kernel::fill(static_cast<int8_t>(i_edge));

      for (unsigned i_block = 0; i_block != nof_blocks; ++i_block) {
        unsigned    offset     = i_block * simd_size;
        vector_type min        = Kernel::load(min_v2c, offset);
        vector_type second_min = Kernel::load(second_min_v2c, offset);
        vector_type min_index  = Kernel::load(min_v2c_index, offset);
        vector_type sign_prod  = Kernel::load(sign_prod_v2c, offset);
        vector_type v2c_msg    = Kernel::load(v2c_shifted, offset);
        Kernel::analyze(min, second_min, min_index, sign_prod, v2c_msg, var_index);
        Kernel::store(min_v2c, offset, min);
        Kernel::store(second_min_v2c, offset, second_min);
        Kernel::store(min_v2c_index, offset, min_index);
        Kernel::store(sign_prod_v2c, offset, sign_prod);
      }
    }

    // Scale the messages to compensate for the min-sum approximation.
    for (unsigned i_block = 0; i_block != nof_blocks; ++i_block) {
      unsigned    offset     = i_block * simd_size;
      vector_type min        = Kernel::load(min_v2c, offset);
      vector_type second_min = Kernel::load(second_min_v2c, offset);
      min                    = Kernel::scale(min, scaling_factor);
      second_min             = Kernel::scale(second_min, scaling_factor);
      Kernel::store(min_v2c, offset, min);
      Kernel::store(second_min_v2c, offset, second_min);
    }

    for (unsigned i_edge = 0; i_edge != layer.degree; ++i_edge) {
      const graph_edge&  edge        = layer.edges[i_edge];
      span<const int8_t> v2c_shifted = get_var_to_check(edge.msg_node).subspan(edge.shift, node_size_byte);
      span<int8_t>       c2v         = get_check_to_var(i_layer, edge.msg_node);
      vector_type        var_index   = Kernel::fill(static_cast<int8_t>(i_edge));

      // The messages are computed in the shifted domain. Two consecutive copies of them allow reading the messages
      // shifted back as a contiguous block.
      for (unsigned i_block = 0; i_block != nof_blocks; ++i_block) {
        unsigned    offset     = i_block * simd_size;
        vector_type v2c_msg    = Kernel::load(v2c_shifted, offset);
        vector_type min        = Kernel::load(min_v2c, offset);
        vector_type second_min = Kernel::load(second_min_v2c, offset);
        vector_type min_index  = Kernel::load(min_v2c_index, offset);
        vector_type sign_prod  = Kernel::load(sign_prod_v2c, offset);
        vector_type c2v_msg    = Kernel::check_to_var(v2c_msg, min, second_min, min_index, sign_prod, var_index);
        Kernel::store(help_c2v, offset, c2v_msg);
      }
      duplicate_node(help_c2v, nof_blocks);

      span<const int8_t> c2v_shifted_back = help_c2v.subspan(lifting_size - edge.shift, node_size_byte);
      for (unsigned i_block = 0; i_block != nof_blocks; ++i_block) {
        unsigned    offset  = i_block * simd_size;
        vector_type c2v_msg = Kernel::load(c2v_shifted_back, offset);
        Kernel::store(c2v, offset, c2v_msg);
      }
    }

    is_check_to_var_initialized[i_layer] = true;
  }

  /// Updates the soft bits of the variable nodes connected to the check node \c i_layer.
  void update_soft_bits(unsigned i_layer)
  {
    const graph_layer& layer      = layers[i_layer];
    unsigned           nof_blocks = node_size_byte / simd_size;

    for (unsigned i_edge = 0; i_edge != layer.degree; ++i_edge) {
      const graph_edge&  edge = layer.edges[i_edge];
      span<int8_t>       soft = get_soft_bits(edge.var_node);
      span<const int8_t> c2v  = get_check_to_var(i_layer, edge.msg_node);
      span<const int8_t> v2c  = get_var_to_check(edge.msg_node);

      for (unsigned i_block = 0; i_block != nof_blocks; ++i_block) {
        unsigned    offset   = i_block * simd_size;
        vector_type v2c_msg  = Kernel::load(v2c, offset);
        vector_type c2v_msg  = Kernel::load(c2v, offset);
        vector_type soft_bit = Kernel::soft_bits(v2c_msg, c2v_msg);
        Kernel::store(soft, offset, soft_bit);
      }
    }
  }
};

} // namespace ocudu
