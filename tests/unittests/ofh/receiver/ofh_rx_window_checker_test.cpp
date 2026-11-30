// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#include "../../../../lib/ofh/receiver/ofh_rx_window_checker.h"
#include "ocudu/ocudulog/ocudulog.h"
#include <gtest/gtest.h>

using namespace ocudu;
using namespace ofh;
using namespace std::chrono_literals;

TEST(ofh_rx_window_checker, on_time_packet_counts_one_packet)
{
  // Create window checker with timing parameters corresponding to Ta4_min=50us, Ta4_max=300us.
  rx_window_checker rx_window(true, {2, 9}, false);

  // Create the OTA notification.
  slot_symbol_point ota_slot({1, 1, 1, 1}, 7, 14);
  rx_window.on_new_symbol({ota_slot, {}});

  slot_symbol_point message_slot = ota_slot - 4;
  rx_window.update_rx_window_statistics(message_slot, filter_index_type::standard_channel_filter);
  ASSERT_EQ(1, rx_window.nof_on_time_messages());
  ASSERT_EQ(0, rx_window.nof_early_messages());
  ASSERT_EQ(0, rx_window.nof_late_messages());
}

TEST(ofh_rx_window_checker, packet_on_the_window_start_count_as_valid)
{
  // Create window checker with timing parameters corresponding to Ta4_min=50us, Ta4_max=300us.
  rx_window_checker rx_window(true, {2, 9}, false);

  // Create the OTA notification.
  slot_symbol_point ota_slot({1, 1, 1, 1}, 7, 14);
  rx_window.on_new_symbol({ota_slot, {}});

  slot_symbol_point message_slot = ota_slot - 2;
  rx_window.update_rx_window_statistics(message_slot, filter_index_type::standard_channel_filter);
  ASSERT_EQ(1, rx_window.nof_on_time_messages());
  ASSERT_EQ(0, rx_window.nof_early_messages());
  ASSERT_EQ(0, rx_window.nof_late_messages());
}

TEST(ofh_rx_window_checker, packet_on_the_window_end_count_as_valid)
{
  // Create window checker with timing parameters corresponding to Ta4_min=50us, Ta4_max=510us.
  rx_window_checker rx_window(true, {2, 15}, false);

  // Create the OTA notification.
  slot_symbol_point ota_slot({1, 1, 1, 1}, 7, 14);
  rx_window.on_new_symbol({ota_slot, {}});

  slot_symbol_point message_slot = ota_slot - 14;
  rx_window.update_rx_window_statistics(message_slot, filter_index_type::standard_channel_filter);
  ASSERT_EQ(1, rx_window.nof_on_time_messages());
  ASSERT_EQ(0, rx_window.nof_early_messages());
  ASSERT_EQ(0, rx_window.nof_late_messages());
}

TEST(ofh_rx_window_checker, early_packet_counts_one_packet)
{
  // Create window checker with timing parameters corresponding to Ta4_min=80us, Ta4_max=300us.
  rx_window_checker rx_window(true, {3, 9}, false);

  // Create the OTA notification.
  slot_symbol_point ota_slot({1, 1, 1, 1}, 7, 14);
  rx_window.on_new_symbol({ota_slot, {}});

  slot_symbol_point message_slot = ota_slot - 1;
  rx_window.update_rx_window_statistics(message_slot, filter_index_type::standard_channel_filter);
  ASSERT_EQ(0, rx_window.nof_on_time_messages());
  ASSERT_EQ(1, rx_window.nof_early_messages());
  ASSERT_EQ(0, rx_window.nof_late_messages());
}

TEST(ofh_rx_window_checker, late_packet_counts_one_packet)
{
  // Create window checker with timing parameters corresponding to Ta4_min=50us, Ta4_max=300us.
  rx_window_checker rx_window(true, {2, 9}, false);

  // Create the OTA notification.
  slot_symbol_point ota_slot({1, 1, 1, 1}, 7, 14);
  rx_window.on_new_symbol({ota_slot, {}});

  slot_symbol_point message_slot = ota_slot - 28;
  rx_window.update_rx_window_statistics(message_slot, filter_index_type::standard_channel_filter);
  ASSERT_EQ(0, rx_window.nof_on_time_messages());
  ASSERT_EQ(0, rx_window.nof_early_messages());
  ASSERT_EQ(1, rx_window.nof_late_messages());
}

TEST(ofh_rx_window_checker, window_change_slot_works)
{
  // Create window checker with timing parameters corresponding to Ta4_min=50us, Ta4_max=300us.
  rx_window_checker rx_window(true, {2, 9}, false);

  // Create the OTA notification.
  slot_symbol_point ota_slot({1, 1, 1, 0}, 1, 14);
  rx_window.on_new_symbol({ota_slot, {}});

  slot_symbol_point message_slot({1, 1, 0, 1}, 11, 14);
  rx_window.update_rx_window_statistics(message_slot, filter_index_type::standard_channel_filter);
  ASSERT_EQ(1, rx_window.nof_on_time_messages());
  ASSERT_EQ(0, rx_window.nof_early_messages());
  ASSERT_EQ(0, rx_window.nof_late_messages());
}

TEST(ofh_rx_window_checker, window_change_sfn_works)
{
  // Create window checker with timing parameters corresponding to Ta4_min=50us, Ta4_max=300us.
  rx_window_checker rx_window(true, {2, 9}, false);

  // Create the OTA notification.
  slot_symbol_point ota_slot({1, 1, 0, 0}, 1, 14);
  rx_window.on_new_symbol({ota_slot, {}});

  slot_symbol_point message_slot({1, 0, 9, 1}, 11, 14);
  rx_window.update_rx_window_statistics(message_slot, filter_index_type::standard_channel_filter);
  ASSERT_EQ(1, rx_window.nof_on_time_messages());
  ASSERT_EQ(0, rx_window.nof_early_messages());
  ASSERT_EQ(0, rx_window.nof_late_messages());
}

TEST(ofh_rx_window_checker, window_change_sfn_byte_works)
{
  // Create window checker with timing parameters corresponding to Ta4_min=50us, Ta4_max=300us.
  rx_window_checker rx_window(true, {2, 9}, false);

  // Create the OTA notification.
  slot_symbol_point ota_slot({1, 0, 0, 0}, 1, 14);
  rx_window.on_new_symbol({ota_slot, {}});

  slot_symbol_point message_slot({1, 255, 9, 1}, 11, 14);
  rx_window.update_rx_window_statistics(message_slot, filter_index_type::standard_channel_filter);
  ASSERT_EQ(1, rx_window.nof_on_time_messages());
  ASSERT_EQ(0, rx_window.nof_early_messages());
  ASSERT_EQ(0, rx_window.nof_late_messages());
}

TEST(ofh_rx_window_checker, window_change_sfn_byte_and_message_is_in_sfn_0)
{
  // Create window checker with timing parameters corresponding to Ta4_min=50us, Ta4_max=300us.
  rx_window_checker rx_window(true, {2, 9}, false);

  // Create the OTA notification.
  slot_symbol_point ota_slot({1, 0, 0, 0}, 3, 14);
  rx_window.on_new_symbol({ota_slot, {}});

  slot_symbol_point message_slot({1, 0, 0, 0}, 0, 14);
  rx_window.update_rx_window_statistics(message_slot, filter_index_type::standard_channel_filter);
  ASSERT_EQ(1, rx_window.nof_on_time_messages());
  ASSERT_EQ(0, rx_window.nof_early_messages());
  ASSERT_EQ(0, rx_window.nof_late_messages());
}

TEST(ofh_rx_window_checker, long_prach_packet_in_prach_window_counts_as_on_time)
{
  // Create window checker with timing parameters corresponding to Ta4_min=143us, Ta4_max=643us, PRACH Ta4_min=827us
  // and PRACH Ta4_max=1810us.
  rx_window_checker rx_window(true, {2, 9, 11, 26}, false);

  // Create the OTA notification.
  slot_symbol_point ota_slot({0, 1, 1, 0}, 7, 14);
  rx_window.on_new_symbol({ota_slot, {}});

  slot_symbol_point message_slot = ota_slot - 13;
  rx_window.update_rx_window_statistics(message_slot, filter_index_type::ul_prach_preamble_1p25khz);
  ASSERT_EQ(1, rx_window.nof_on_time_messages());
  ASSERT_EQ(0, rx_window.nof_early_messages());
  ASSERT_EQ(0, rx_window.nof_late_messages());
}

TEST(ofh_rx_window_checker, long_prach_packet_after_prach_window_counts_as_late)
{
  // Create window checker with timing parameters corresponding to Ta4_min=143us, Ta4_max=643us, PRACH Ta4_min=827us
  // and PRACH Ta4_max=1810us.
  rx_window_checker rx_window(true, {2, 9, 11, 26}, false);

  // Create the OTA notification.
  slot_symbol_point ota_slot({0, 1, 1, 0}, 7, 14);
  rx_window.on_new_symbol({ota_slot, {}});

  slot_symbol_point message_slot = ota_slot - 27;
  rx_window.update_rx_window_statistics(message_slot, filter_index_type::ul_prach_preamble_1p25khz);
  ASSERT_EQ(0, rx_window.nof_on_time_messages());
  ASSERT_EQ(0, rx_window.nof_early_messages());
  ASSERT_EQ(1, rx_window.nof_late_messages());
}

TEST(ofh_rx_window_checker, long_prach_5khz_packet_uses_prach_window)
{
  // Create window checker with timing parameters corresponding to Ta4_min=143us, Ta4_max=643us, PRACH Ta4_min=827us
  // and PRACH Ta4_max=1810us.
  rx_window_checker rx_window(true, {2, 9, 11, 26}, false);

  // Create the OTA notification.
  slot_symbol_point ota_slot({0, 1, 1, 0}, 7, 14);
  rx_window.on_new_symbol({ota_slot, {}});

  slot_symbol_point message_slot = ota_slot - 13;
  rx_window.update_rx_window_statistics(message_slot, filter_index_type::ul_prach_preamble_5kHz);
  ASSERT_EQ(1, rx_window.nof_on_time_messages());
  ASSERT_EQ(0, rx_window.nof_early_messages());
  ASSERT_EQ(0, rx_window.nof_late_messages());
}

TEST(ofh_rx_window_checker, data_packet_does_not_use_prach_window)
{
  // Create window checker with timing parameters corresponding to Ta4_min=143us, Ta4_max=643us, PRACH Ta4_min=827us
  // and PRACH Ta4_max=1810us.
  rx_window_checker rx_window(true, {2, 9, 11, 26}, false);

  // Create the OTA notification.
  slot_symbol_point ota_slot({0, 1, 1, 0}, 7, 14);
  rx_window.on_new_symbol({ota_slot, {}});

  slot_symbol_point message_slot = ota_slot - 13;
  rx_window.update_rx_window_statistics(message_slot, filter_index_type::standard_channel_filter);
  ASSERT_EQ(0, rx_window.nof_on_time_messages());
  ASSERT_EQ(0, rx_window.nof_early_messages());
  ASSERT_EQ(1, rx_window.nof_late_messages());
}

TEST(ofh_rx_window_checker, short_prach_packet_uses_data_window)
{
  // Create window checker with timing parameters corresponding to Ta4_min=143us, Ta4_max=643us, PRACH Ta4_min=827us
  // and PRACH Ta4_max=1810us.
  rx_window_checker rx_window(true, {2, 9, 11, 26}, false);

  // Create the OTA notification.
  slot_symbol_point ota_slot({0, 1, 1, 0}, 7, 14);
  rx_window.on_new_symbol({ota_slot, {}});

  slot_symbol_point message_slot = ota_slot - 4;
  rx_window.update_rx_window_statistics(message_slot, filter_index_type::ul_prach_preamble_short_15kHz);
  ASSERT_EQ(1, rx_window.nof_on_time_messages());
  ASSERT_EQ(0, rx_window.nof_early_messages());
  ASSERT_EQ(0, rx_window.nof_late_messages());
}

TEST(ofh_rx_window_checker, short_prach_packet_after_data_window_counts_as_late)
{
  // Create window checker with timing parameters corresponding to Ta4_min=143us, Ta4_max=643us, PRACH Ta4_min=827us
  // and PRACH Ta4_max=1810us.
  rx_window_checker rx_window(true, {2, 9, 11, 26}, false);

  // Create the OTA notification.
  slot_symbol_point ota_slot({0, 1, 1, 0}, 7, 14);
  rx_window.on_new_symbol({ota_slot, {}});

  slot_symbol_point message_slot = ota_slot - 13;
  rx_window.update_rx_window_statistics(message_slot, filter_index_type::ul_prach_preamble_short_15kHz);
  ASSERT_EQ(0, rx_window.nof_on_time_messages());
  ASSERT_EQ(0, rx_window.nof_early_messages());
  ASSERT_EQ(1, rx_window.nof_late_messages());
}

TEST(ofh_rx_window_checker, ignored_prach_start_symbol_packet_is_not_counted)
{
  // Create window checker with timing parameters corresponding to Ta4_min=143us, Ta4_max=643us, PRACH Ta4_min=827us
  // and PRACH Ta4_max=1810us.
  rx_window_checker rx_window(true, {2, 9, 11, 26}, true);

  // Create the OTA notification.
  slot_symbol_point ota_slot({0, 1, 1, 0}, 7, 14);
  rx_window.on_new_symbol({ota_slot, {}});

  slot_symbol_point message_slot = ota_slot - 13;
  rx_window.update_rx_window_statistics(message_slot, filter_index_type::ul_prach_preamble_1p25khz);
  ASSERT_EQ(0, rx_window.nof_on_time_messages());
  ASSERT_EQ(0, rx_window.nof_early_messages());
  ASSERT_EQ(0, rx_window.nof_late_messages());
}

TEST(ofh_rx_window_checker, ignored_prach_start_symbol_does_not_apply_to_5khz)
{
  // Create window checker with timing parameters corresponding to Ta4_min=143us, Ta4_max=643us, PRACH Ta4_min=827us
  // and PRACH Ta4_max=1810us.
  rx_window_checker rx_window(true, {2, 9, 11, 26}, true);

  // Create the OTA notification.
  slot_symbol_point ota_slot({0, 1, 1, 0}, 7, 14);
  rx_window.on_new_symbol({ota_slot, {}});

  slot_symbol_point message_slot = ota_slot - 13;
  rx_window.update_rx_window_statistics(message_slot, filter_index_type::ul_prach_preamble_5kHz);
  ASSERT_EQ(1, rx_window.nof_on_time_messages());
  ASSERT_EQ(0, rx_window.nof_early_messages());
  ASSERT_EQ(0, rx_window.nof_late_messages());
}
