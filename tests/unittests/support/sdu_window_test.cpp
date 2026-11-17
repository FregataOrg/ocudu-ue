// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#include "ocudu/support/sdu_window.h"
#include <gtest/gtest.h>

using namespace ocudu;

namespace {

struct test_logger {
  template <typename... Args>
  void log_debug(Args&&... /*args*/)
  {
  }
  template <typename... Args>
  void log_error(Args&&... /*args*/)
  {
  }
};

constexpr size_t window_size      = 64;
constexpr size_t initial_capacity = 4;

class sdu_window_test : public ::testing::Test
{
protected:
  test_logger                       logger;
  sdu_window<uint32_t, test_logger> window{logger, window_size, initial_capacity};
};

} // namespace

TEST(sdu_window_default_test, when_no_initial_capacity_given_then_capacity_is_window_size)
{
  test_logger                       logger;
  sdu_window<uint32_t, test_logger> window{logger, window_size};
  ASSERT_EQ(window.capacity(), window_size);
}

TEST_F(sdu_window_test, when_sns_map_to_free_slots_then_capacity_stays)
{
  for (uint32_t sn = 0; sn != initial_capacity; ++sn) {
    window.add_sn(sn) = sn;
  }
  ASSERT_EQ(window.capacity(), initial_capacity);
  ASSERT_EQ(window.size(), initial_capacity);

  // Free slots are reused by later SNs.
  window.remove_sn(0);
  window.add_sn(initial_capacity) = initial_capacity;
  ASSERT_EQ(window.capacity(), initial_capacity);
}

TEST_F(sdu_window_test, when_sn_maps_to_used_slot_then_capacity_grows_and_objects_are_kept)
{
  const uint32_t first_sn  = 3;
  const uint32_t second_sn = first_sn + initial_capacity;
  window.add_sn(first_sn)  = first_sn;
  window.add_sn(second_sn) = second_sn;

  ASSERT_EQ(window.capacity(), 2 * initial_capacity);
  ASSERT_EQ(window.size(), 2);
  ASSERT_TRUE(window.has_sn(first_sn));
  ASSERT_TRUE(window.has_sn(second_sn));
  ASSERT_EQ(window[first_sn], first_sn);
  ASSERT_EQ(window[second_sn], second_sn);
}

TEST_F(sdu_window_test, when_sns_span_the_window_then_capacity_grows_to_window_size)
{
  for (uint32_t sn = 0; sn != window_size; ++sn) {
    window.add_sn(sn) = sn;
  }
  ASSERT_EQ(window.capacity(), window_size);
  ASSERT_TRUE(window.full());
  for (uint32_t sn = 0; sn != window_size; ++sn) {
    ASSERT_EQ(window[sn], sn);
  }

  // The storage does not grow beyond the window size.
  window.remove_sn(0);
  ASSERT_FALSE(window.full());
  window.add_sn(window_size) = window_size;
  ASSERT_EQ(window.capacity(), window_size);
}
