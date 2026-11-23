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

namespace ocudu {

/// \brief LDPC decoder driver.
///
/// Implements the message-passing part of the layered min-sum algorithm. All the loops live in the driver and the
/// arithmetic in the kernel, so that the compiler inlines the whole iteration.
///
/// The kernel processes one SIMD register of LLRs at a time and provides:
///   - \c vector_type: the SIMD register type;
///   - \c size: the number of LLRs in a register;
///   - <tt>vector_type load(const int8_t*)</tt> and <tt>void store(int8_t*, vector_type)</tt>: unaligned memory access;
///   - <tt>vector_type broadcast(int8_t)</tt>: a register with all elements set to the same value;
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

  /// Returns a pointer to the soft bits of base graph variable node \c i_node.
  int8_t* get_soft_bits(unsigned i_node)
  {
    return reinterpret_cast<int8_t*>(soft_bits.data()) + i_node * node_size_byte;
  }

  /// Returns a pointer to the check-to-variable messages from layer \c i_layer to message node \c i_node.
  int8_t* get_check_to_var(unsigned i_layer, unsigned i_node)
  {
    return reinterpret_cast<int8_t*>(check_to_var[i_layer].data()) + i_node * node_size_byte;
  }

  /// \brief Returns a pointer to the variable-to-check messages from message node \c i_node to the current layer.
  ///
  /// Each node stores two consecutive copies of its \c lifting_size messages. Reading \c node_size_byte bytes from an
  /// offset equal to the lifted-edge shift gives the cyclically-shifted messages.
  int8_t* get_var_to_check(unsigned i_node)
  {
    return reinterpret_cast<int8_t*>(var_to_check.data()) + 2 * i_node * node_size_byte;
  }

  /// \brief Writes the second copy of the first \c lifting_size bytes of \c buffer right after them.
  ///
  /// The stores past \c lifting_size overwrite the padding of the first copy, which only affects padding elements.
  void duplicate_node(int8_t* buffer, unsigned nof_blocks)
  {
    for (unsigned i_block = 0; i_block != nof_blocks; ++i_block) {
      Kernel::store(buffer + lifting_size + i_block * simd_size, Kernel::load(buffer + i_block * simd_size));
    }
  }

  /// Updates the messages going from the variable nodes to the check node \c i_layer.
  void update_variable_to_check_messages(unsigned i_layer)
  {
    const graph_layer& layer       = layers[i_layer];
    unsigned           nof_blocks  = node_size_byte / simd_size;
    bool               is_c2v_init = is_check_to_var_initialized[i_layer];

    for (unsigned i_edge = 0; i_edge != layer.degree; ++i_edge) {
      const graph_edge& edge = layer.edges[i_edge];
      const int8_t*     soft = get_soft_bits(edge.var_node);
      const int8_t*     c2v  = get_check_to_var(i_layer, edge.msg_node);
      int8_t*           v2c  = get_var_to_check(edge.msg_node);

      if (is_c2v_init) {
        for (unsigned i_block = 0; i_block != nof_blocks; ++i_block) {
          unsigned offset = i_block * simd_size;
          Kernel::store(v2c + offset, Kernel::var_to_check(Kernel::load(soft + offset), Kernel::load(c2v + offset)));
        }
      } else {
        for (unsigned i_block = 0; i_block != nof_blocks; ++i_block) {
          unsigned offset = i_block * simd_size;
          Kernel::store(v2c + offset, Kernel::load(soft + offset));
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

    for (unsigned i_block = 0; i_block != nof_blocks; ++i_block) {
      unsigned offset = i_block * simd_size;
      Kernel::store(min_var_to_check.data() + offset, Kernel::broadcast(LLR_MAX.to_value_type()));
      Kernel::store(second_min_var_to_check.data() + offset, Kernel::broadcast(LLR_MAX.to_value_type()));
      Kernel::store(min_var_to_check_index.data() + offset, Kernel::broadcast(0));
      Kernel::store(sign_prod_var_to_check.data() + offset, Kernel::broadcast(0));
    }

    for (unsigned i_edge = 0; i_edge != layer.degree; ++i_edge) {
      const graph_edge& edge      = layer.edges[i_edge];
      const int8_t*     rotated   = get_var_to_check(edge.msg_node) + edge.shift;
      vector_type       var_index = Kernel::broadcast(static_cast<int8_t>(i_edge));

      for (unsigned i_block = 0; i_block != nof_blocks; ++i_block) {
        unsigned    offset     = i_block * simd_size;
        vector_type min        = Kernel::load(min_var_to_check.data() + offset);
        vector_type second_min = Kernel::load(second_min_var_to_check.data() + offset);
        vector_type min_index  = Kernel::load(min_var_to_check_index.data() + offset);
        vector_type sign_prod  = Kernel::load(sign_prod_var_to_check.data() + offset);
        Kernel::analyze(min, second_min, min_index, sign_prod, Kernel::load(rotated + offset), var_index);
        Kernel::store(min_var_to_check.data() + offset, min);
        Kernel::store(second_min_var_to_check.data() + offset, second_min);
        Kernel::store(min_var_to_check_index.data() + offset, min_index);
        Kernel::store(sign_prod_var_to_check.data() + offset, sign_prod);
      }
    }

    // Scale the messages to compensate for the min-sum approximation.
    for (unsigned i_block = 0; i_block != nof_blocks; ++i_block) {
      unsigned offset = i_block * simd_size;
      Kernel::store(min_var_to_check.data() + offset,
                    Kernel::scale(Kernel::load(min_var_to_check.data() + offset), scaling_factor));
      Kernel::store(second_min_var_to_check.data() + offset,
                    Kernel::scale(Kernel::load(second_min_var_to_check.data() + offset), scaling_factor));
    }

    for (unsigned i_edge = 0; i_edge != layer.degree; ++i_edge) {
      const graph_edge& edge      = layer.edges[i_edge];
      const int8_t*     rotated   = get_var_to_check(edge.msg_node) + edge.shift;
      int8_t*           c2v       = get_check_to_var(i_layer, edge.msg_node);
      vector_type       var_index = Kernel::broadcast(static_cast<int8_t>(i_edge));

      // The messages are computed in the shifted domain. Two consecutive copies of them allow reading the messages
      // shifted back as a contiguous block.
      for (unsigned i_block = 0; i_block != nof_blocks; ++i_block) {
        unsigned offset = i_block * simd_size;
        Kernel::store(help_check_to_var.data() + offset,
                      Kernel::check_to_var(Kernel::load(rotated + offset),
                                           Kernel::load(min_var_to_check.data() + offset),
                                           Kernel::load(second_min_var_to_check.data() + offset),
                                           Kernel::load(min_var_to_check_index.data() + offset),
                                           Kernel::load(sign_prod_var_to_check.data() + offset),
                                           var_index));
      }
      duplicate_node(help_check_to_var.data(), nof_blocks);

      const int8_t* shifted_back = help_check_to_var.data() + lifting_size - edge.shift;
      for (unsigned i_block = 0; i_block != nof_blocks; ++i_block) {
        unsigned offset = i_block * simd_size;
        Kernel::store(c2v + offset, Kernel::load(shifted_back + offset));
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
      const graph_edge& edge = layer.edges[i_edge];
      int8_t*           soft = get_soft_bits(edge.var_node);
      const int8_t*     c2v  = get_check_to_var(i_layer, edge.msg_node);
      const int8_t*     v2c  = get_var_to_check(edge.msg_node);

      for (unsigned i_block = 0; i_block != nof_blocks; ++i_block) {
        unsigned offset = i_block * simd_size;
        Kernel::store(soft + offset, Kernel::soft_bits(Kernel::load(v2c + offset), Kernel::load(c2v + offset)));
      }
    }
  }

  /// Auxiliary buffer with two consecutive copies of the shifted check-to-variable messages of a node.
  std::array<int8_t, 2 * MAX_NODE_SIZE_BYTE> help_check_to_var;
};

} // namespace ocudu
