// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#pragma once

#include "context_repository_helpers.h"
#include "ocudu/adt/bounded_bitset.h"
#include "ocudu/adt/expected.h"
#include "ocudu/adt/mpmc_queue.h"
#include "ocudu/adt/unique_function.h"
#include "ocudu/ocudulog/logger.h"
#include "ocudu/ocuduvec/copy.h"
#include "ocudu/ocuduvec/zero.h"
#include "ocudu/ofh/ofh_constants.h"
#include "ocudu/phy/support/prach_buffer.h"
#include "ocudu/phy/support/prach_buffer_context.h"
#include "ocudu/phy/support/shared_prach_buffer.h"
#include "ocudu/ran/cyclic_prefix.h"
#include "ocudu/ran/prach/prach_constants.h"
#include "ocudu/ran/prach/prach_format_type.h"
#include "ocudu/ran/prach/prach_frequency_mapping.h"
#include "ocudu/ran/prach/prach_preamble_information.h"
#include <mutex>
#include <numeric>
#include <optional>

namespace ocudu {
namespace ofh {

///  PRACH context.
class prach_context
{
  /// PRACH buffer writer statistics.
  struct prach_buffer_writer_stats {
    prach_buffer_writer_stats(unsigned nof_ports, size_t nof_res) :
      re_written(nof_ports, bounded_bitset<prach_constants::LONG_SEQUENCE_LENGTH>(nof_res))
    {
    }

    /// Number of REs written indexed by port.
    static_vector<bounded_bitset<prach_constants::LONG_SEQUENCE_LENGTH>, MAX_NOF_SUPPORTED_EAXC> re_written;

    /// Returns true when all the REs for the current symbol have been written.
    bool have_all_res_been_written() const
    {
      return std::all_of(re_written.begin(), re_written.end(), [&](const auto& port) { return port.all(); });
    }
  };

public:
  struct prach_context_information {
    /// PRACH buffer context.
    prach_buffer_context context;
    /// PRACH buffer.
    shared_prach_buffer buffer;
  };

  /// Default constructor.
  prach_context() = default;

  /// Constructs an uplink PRACH context with the given PRACH buffer and PRACH buffer context.
  prach_context(const prach_buffer_context& context,
                shared_prach_buffer         buffer,
                std::optional<unsigned>     start_symbol_,
                unsigned                    nof_td_occasions_) :
    context_info({.context = context, .buffer = std::move(buffer)})
  {
    ocudu_assert(nof_td_occasions_ >= 1, "At least one time domain occasion must be filled");
    ocudu_assert(context.nof_fd_occasions == 1, "Only supporting one frequency domain occasion");
    ocudu_assert(is_short_preamble(context.format) ||
                     (is_long_preamble(context.format) && context.nof_td_occasions == 1),
                 "Only supporting one time domain occasion for long preamble format");

    // Get preamble information.
    preamble_info =
        is_long_preamble(context.format)
            ? get_prach_preamble_long_info(context.format)
            : get_prach_preamble_short_info(context.format, to_ra_subcarrier_spacing(context.pusch_scs), true);

    freq_mapping_info = prach_frequency_mapping_get(preamble_info.scs, context.pusch_scs);

    nof_symbols  = preamble_info.nof_symbols;
    start_symbol = start_symbol_.value_or(context_info.context.start_symbol);

    if (is_long_preamble(context.format)) {
      nof_td_occasions     = 1;
      td_occasion_duration = nof_symbols;
    } else {
      nof_td_occasions     = nof_td_occasions_;
      td_occasion_duration = get_preamble_duration(context.format);
    }

    // The stored context announces the occasions that are filled.
    context_info.context.nof_td_occasions = nof_td_occasions;

    ocudu_assert(nof_td_occasions <= context_info.buffer->get_max_nof_td_occasions(),
                 "The number of time domain occasions (i.e., {}) exceeds the PRACH buffer capacity (i.e., {})",
                 nof_td_occasions,
                 context_info.buffer->get_max_nof_td_occasions());
    ocudu_assert(nof_td_occasions * nof_symbols <= buffer_stats.capacity(),
                 "The number of PRACH symbols (i.e., {}) exceeds the statistics capacity (i.e., {})",
                 nof_td_occasions * nof_symbols,
                 buffer_stats.capacity());

    // Unwritten occasions are read by the detector, so every occasion starts zeroed.
    const unsigned nof_ports = context_info.buffer->get_max_nof_ports();
    for (unsigned i_port = 0; i_port != nof_ports; ++i_port) {
      for (unsigned i_td_occasion = 0; i_td_occasion != nof_td_occasions; ++i_td_occasion) {
        for (unsigned i_symbol = 0; i_symbol != nof_symbols; ++i_symbol) {
          ocuduvec::zero(context_info.buffer->get_symbol(i_port, i_td_occasion, 0, i_symbol));
        }
      }
    }

    // Initialize statistics, one entry per symbol of each time domain occasion.
    for (unsigned i = 0, e = nof_td_occasions * nof_symbols; i != e; ++i) {
      buffer_stats.emplace_back(nof_ports, preamble_info.sequence_length);
    }
  }

  prach_context(const prach_context& other)
  {
    context_info.context = other.context_info.context;
    context_info.buffer  = other.context_info.buffer.clone();
    buffer_stats         = other.buffer_stats;
    preamble_info        = other.preamble_info;
    freq_mapping_info    = other.freq_mapping_info;
    nof_symbols          = other.nof_symbols;
    nof_td_occasions     = other.nof_td_occasions;
    td_occasion_duration = other.td_occasion_duration;
    start_symbol         = other.start_symbol;
  }

  prach_context& operator=(const prach_context& other)
  {
    context_info.context = other.context_info.context;
    context_info.buffer  = other.context_info.buffer.clone();
    buffer_stats         = other.buffer_stats;
    preamble_info        = other.preamble_info;
    freq_mapping_info    = other.freq_mapping_info;
    nof_symbols          = other.nof_symbols;
    nof_td_occasions     = other.nof_td_occasions;
    td_occasion_duration = other.td_occasion_duration;
    start_symbol         = other.start_symbol;

    return *this;
  }

  /// Returns true if this context is empty, otherwise false.
  bool empty() const { return context_info.buffer == nullptr; }

  /// Returns the PRACH buffer context.
  const prach_buffer_context& get_context() const { return context_info.context; }

  /// Returns the number of REs of one PRACH repetition or zero if no PRACH buffer is associated with this context.
  unsigned get_prach_nof_re() const { return empty() ? 0U : preamble_info.sequence_length; }

  /// Returns the offset to the first resource element.
  unsigned get_prach_offset_to_first_re() const { return freq_mapping_info.k_bar; }

  /// Gets the maximum number of ports supported in PRACH buffer.
  unsigned get_max_nof_ports() const { return empty() ? 0U : context_info.buffer->get_max_nof_ports(); }

  /// Returns a span of bitmaps that indicate the REs that have been written for the given symbol of the given time
  /// domain occasion. Each element of the span corresponds to a port.
  span<const bounded_bitset<prach_constants::LONG_SEQUENCE_LENGTH>> get_symbol_re_written(unsigned td_occasion,
                                                                                          unsigned symbol) const
  {
    ocudu_assert(td_occasion < nof_td_occasions, "Invalid time domain occasion index");
    ocudu_assert(symbol < nof_symbols, "Invalid symbol index");
    return buffer_stats[td_occasion * nof_symbols + symbol].re_written;
  }

  /// \brief Writes the given IQ buffer corresponding to the given symbol and port.
  ///
  /// The symbol is the OFDM symbol index within the slot, as received in the User-Plane message. It selects the time
  /// domain occasion, as per O-RAN.WG4.CUS Section 8.3.3.7.
  /// \return \c false if nothing was written, because the context holds no PRACH buffer, the symbol lies outside of the
  /// PRACH occasions, the port does not fit in the PRACH buffer or the IQ data does not fit in the PRACH symbol.
  /// Otherwise \c true.
  [[nodiscard]] bool write_iq(unsigned port, unsigned symbol, unsigned re_start, span<const cbf16_t> iq_buffer)
  {
    // The closed reception window handler pops PRACH buffers concurrently, so the context may have been cleared since
    // the caller looked it up.
    if (!context_info.buffer) {
      return false;
    }

    // The symbol comes from the received User-Plane message, which is not checked against the PRACH occasion when the
    // PRACH Control-Plane is disabled.
    unsigned i_td_occasion = 0;
    if (is_long_preamble(context_info.context.format)) {
      // Some RUs always set PRACH symbolId to 0 when long format is used ignoring the value indicated in C-Plane.
      if (symbol >= start_symbol) {
        symbol -= start_symbol;
      }
    } else {
      if (symbol < start_symbol) {
        return false;
      }
      // Occasion n starts at the start symbol plus n times the occasion duration, as per TS 38.211 Section 5.3.2.
      i_td_occasion = (symbol - start_symbol) / td_occasion_duration;
      symbol        = (symbol - start_symbol) % td_occasion_duration;
    }

    // Formats C0 and C2 have fewer PRACH symbols than the occasion duration.
    if (i_td_occasion >= nof_td_occasions || symbol >= nof_symbols) {
      return false;
    }

    if (port >= context_info.buffer->get_max_nof_ports()) {
      return false;
    }

    // Updates the buffer. A single frequency domain occasion is always considered.
    const unsigned i_fd_occasion    = 0;
    span<cbf16_t>  prach_out_buffer = context_info.buffer->get_symbol(port, i_td_occasion, i_fd_occasion, symbol);

    // The caller sizes the IQ data from the context it looked up, which may have been replaced since.
    if (re_start > prach_out_buffer.size() || iq_buffer.size() > prach_out_buffer.size() - re_start) {
      return false;
    }

    ocuduvec::copy(prach_out_buffer.subspan(re_start, iq_buffer.size()), iq_buffer);

    // Update statistics.
    buffer_stats[i_td_occasion * nof_symbols + symbol].re_written[port].fill(re_start, re_start + iq_buffer.size());

    return true;
  }

  /// Tries to get a complete PRACH buffer. A PRACH buffer is considered completed when all the PRBs for all the ports
  /// of every time domain occasion have been written.
  expected<prach_context_information> try_getting_complete_prach_buffer()
  {
    if (!context_info.buffer) {
      return make_unexpected(default_error_t{});
    }

    if (!std::all_of(buffer_stats.begin(), buffer_stats.end(), [&](const auto& symbol) {
          return symbol.have_all_res_been_written();
        })) {
      return make_unexpected(default_error_t{});
    }

    return {{context_info.context, std::move(context_info.buffer)}};
  }

  /// Returns the information of this PRACH context.
  prach_context_information pop_context_information() { return {context_info.context, std::move(context_info.buffer)}; }

private:
  /// PRACH context information
  prach_context_information context_info;
  /// Statistic of written data.
  static_vector<prach_buffer_writer_stats, MAX_NSYMB_PER_SLOT> buffer_stats;
  /// Preamble info of the PRACH associated with the stored context.
  prach_preamble_information preamble_info;
  /// Stored PRACH frequency mapping.
  prach_frequency_mapping_information freq_mapping_info;
  /// Number of OFDM symbols of one time domain occasion of the stored PRACH.
  unsigned nof_symbols = 0;
  /// Number of time domain occasions of the stored PRACH.
  unsigned nof_td_occasions = 0;
  /// Distance, in OFDM symbols, between the starts of two consecutive time domain occasions.
  unsigned td_occasion_duration = 0;
  /// OFDM symbol index within the slot marking the start of PRACH preamble after the cyclic prefix.
  unsigned start_symbol = 0;
};

/// PRACH context repository.
class prach_context_repository
{
  using queue_type =
      concurrent_queue<unique_task, concurrent_queue_policy::lockfree_mpmc, concurrent_queue_wait_policy::non_blocking>;

  queue_type                 pending_context_to_add;
  std::vector<prach_context> buffer;
  //: TODO: make this lock free
  mutable std::mutex mutex;

  /// Returns the entry of the repository for the given slot.
  prach_context& entry(slot_point slot)
  {
    unsigned index = calculate_repository_index(slot, buffer.size());
    return buffer[index];
  }

  /// Returns the entry of the repository for the given slot.
  const prach_context& entry(slot_point slot) const
  {
    unsigned index = calculate_repository_index(slot, buffer.size());
    return buffer[index];
  }

public:
  explicit prach_context_repository(unsigned size_) : pending_context_to_add(size_), buffer(size_) {}

  /// Adds the given entry to the repository at slot. \c nof_td_occasions is the number of occasions that are filled.
  void add(const prach_buffer_context& context,
           shared_prach_buffer         buffer_,
           ocudulog::basic_logger&     logger,
           std::optional<unsigned>     start_symbol,
           unsigned                    nof_td_occasions = 1)
  {
    // The number of occasions travels in the context: one more capture would not fit the task's inline storage.
    prach_buffer_context stored_context = context;
    stored_context.nof_td_occasions     = nof_td_occasions;

    if (!pending_context_to_add.try_push(
            [context = stored_context, prach_buff = std::move(buffer_), start_symbol, this]() mutable {
              // The context zeroes the PRACH buffer, which is not yet visible to the writers, outside of the lock.
              prach_context new_context(context, std::move(prach_buff), start_symbol, context.nof_td_occasions);
              std::lock_guard<std::mutex> lock(mutex);
              entry(context.slot) = new_context;
            })) {
      logger.warning("Failed to enqueue task to add the uplink context to the repository");
    }
  }

  /// Process the enqueued contexts to the repository.
  void process_pending_contexts()
  {
    unique_task task;
    while (pending_context_to_add.try_pop(task)) {
      task();
    }
  }

  /// \brief Writes the uplink PRACH buffer of the given slot.
  /// \return \c false if nothing was written, as described in \ref prach_context::write_iq, otherwise \c true.
  [[nodiscard]] bool
  write_iq(slot_point slot, unsigned port, unsigned symbol, unsigned re_start, span<const cbf16_t> iq_buffer)
  {
    std::lock_guard<std::mutex> lock(mutex);
    return entry(slot).write_iq(port, symbol, re_start, iq_buffer);
  }

  /// Returns the entry of the repository for the given slot.
  prach_context get(slot_point slot) const
  {
    std::lock_guard<std::mutex> lock(mutex);
    return entry(slot);
  }

  /// \brief Tries to pop a complete PRACH buffer from the repository.
  ///
  /// A PRACH buffer is considered completed when all the PRBs for all the ports have been written. If the pop is
  /// successful it clears the entry of the repository for that slot.
  expected<prach_context::prach_context_information> try_popping_complete_prach_buffer(slot_point slot)
  {
    std::lock_guard<std::mutex> lock(mutex);
    auto                        result = entry(slot).try_getting_complete_prach_buffer();

    // Clear the entry if the pop was a success.
    if (result) {
      entry(slot) = {};
    }

    return result;
  }

  /// Pops a PRACH buffer from the repository.
  expected<prach_context::prach_context_information> pop_prach_buffer(slot_point slot)
  {
    std::lock_guard<std::mutex> lock(mutex);
    auto&                       context = entry(slot);

    if (context.empty()) {
      return make_unexpected(default_error_t());
    }

    auto result = context.pop_context_information();
    context     = {};

    return result;
  }

  /// Clears the given slot entry.
  void clear(slot_point slot)
  {
    std::lock_guard<std::mutex> lock(mutex);
    entry(slot) = {};
  }

  /// Clears the whole repository.
  void clear()
  {
    for (auto& entry : buffer) {
      entry = {};
    }
  }
};

} // namespace ofh
} // namespace ocudu
