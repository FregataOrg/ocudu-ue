// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#pragma once

#include "ocudu/adt/circular_map.h"
#include "ocudu/support/ocudu_assert.h"
#include <cstddef>
#include <cstdint>

namespace ocudu {

/// \brief This class provides a container for the Tx/Rx windows holding SDU info objects that are indexed by Sequence
/// Numbers (SN).
///
/// The storage starts with an initial capacity. It doubles its capacity, up to the window size, when a new SN maps to
/// a slot that holds another SN.
///
/// \tparam T               Storage Type.
/// \tparam PREFIXED_LOGGER An implementation of a prefixed_logger<type> for logging.
template <typename T, typename PREFIXED_LOGGER>
class sdu_window
{
public:
  /// \param size Window size, i.e. the maximum number of SNs in the window. Must be a power of 2.
  sdu_window(PREFIXED_LOGGER& logger_, size_t size) : sdu_window(logger_, size, size) {}

  /// \param size Window size, i.e. the maximum number of SNs in the window. Must be a power of 2.
  /// \param initial_capacity Number of slots of the storage at creation. Must be a power of 2 and not exceed \c size.
  sdu_window(PREFIXED_LOGGER& logger_, size_t size, size_t initial_capacity) :
    logger(logger_), window_size(size), window(initial_capacity)
  {
    ocudu_assert(
        initial_capacity <= window_size, "Initial capacity={} exceeds window size={}", initial_capacity, window_size);
  }

  /// Adds an SN to the window. A growth of the storage invalidates the references to the stored objects.
  T& add_sn(size_t sn)
  {
    if (has_sn(sn)) {
      logger.log_error("sn={} already present in window, overwriting.", sn);
      ocudu_assertion_failure("sn={} already present in window.", sn);
    } else {
      logger.log_debug("Adding sn={} to window.", sn);
    }

    while (not window.has_space(sn) and window.capacity() < window_size) {
      grow();
    }
    window.overwrite(sn, T());

    return window[sn];
  }

  void remove_sn(size_t sn)
  {
    if (not has_sn(sn)) {
      logger.log_error("Cannot remove sn={} because not contained in the window.", sn);
      ocudu_assertion_failure("Cannot remove sn={} because not contained in the window.", sn);
      return;
    }

    logger.log_debug("Removing sn={} from window", sn);
    window.erase(sn);
  }

  T&       operator[](size_t sn) { return window[sn]; }
  const T& operator[](size_t sn) const { return window[sn]; }

  size_t size() const { return window.size(); }

  bool full() const { return window.size() == window_size; }

  /// Number of slots of the storage.
  size_t capacity() const { return window.capacity(); }

  bool empty() const { return window.empty(); }

  void clear() { window.clear(); }

  bool has_sn(uint32_t sn) const { return window.contains(sn); }

private:
  void grow()
  {
    circular_map<uint32_t, T, true> new_window(window.capacity() * 2);
    for (auto& elem : window) {
      new_window.overwrite(elem.first, std::move(elem.second));
    }
    window = std::move(new_window);
    logger.log_debug("Increased window capacity to {}.", window.capacity());
  }

  PREFIXED_LOGGER&                logger;
  size_t                          window_size;
  circular_map<uint32_t, T, true> window;
};

} // namespace ocudu
