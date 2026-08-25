// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#include "../../../../lib/ofh/receiver/ofh_sequence_id_checker_impl.h"
#include <gtest/gtest.h>

using namespace ocudu;
using namespace ofh;

using message_status = sequence_id_checker::message_status;

TEST(ofh_sequence_id_checker_impl, first_message_is_always_ok)
{
  sequence_id_checker_impl checker;
  unsigned                 eaxc   = 0;
  unsigned                 seq_id = 1;

  auto result = checker.update_and_compare_seq_id(eaxc, seq_id);
  ASSERT_EQ(message_status::advances_window, result.status);
  ASSERT_EQ(0, result.nof_missing_seq_id);
}

TEST(ofh_sequence_id_checker_impl, consecutive_messages_is_ok)
{
  sequence_id_checker_impl checker;
  unsigned                 eaxc   = 0;
  unsigned                 seq_id = 1;

  for (unsigned i = 0; i != 10; ++i) {
    auto result = checker.update_and_compare_seq_id(eaxc, seq_id++);
    ASSERT_EQ(message_status::advances_window, result.status);
    ASSERT_EQ(0, result.nof_missing_seq_id);
  }
}

TEST(ofh_sequence_id_checker_impl, message_in_the_reordering_window_is_accepted)
{
  sequence_id_checker_impl checker;
  unsigned                 eaxc = 0;

  ASSERT_EQ(message_status::advances_window, checker.update_and_compare_seq_id(eaxc, 10).status);
  ASSERT_EQ(message_status::advances_window, checker.update_and_compare_seq_id(eaxc, 11).status);

  // The message with sequence identifier 12 is delivered after the one with sequence identifier 13.
  auto result = checker.update_and_compare_seq_id(eaxc, 13);
  ASSERT_EQ(message_status::advances_window, result.status);
  ASSERT_EQ(0, result.nof_missing_seq_id);

  result = checker.update_and_compare_seq_id(eaxc, 12);
  ASSERT_EQ(message_status::reordered, result.status);
  ASSERT_EQ(0, result.nof_missing_seq_id);

  // The stream resumes without reporting any missing sequence identifier.
  result = checker.update_and_compare_seq_id(eaxc, 14);
  ASSERT_EQ(message_status::advances_window, result.status);
  ASSERT_EQ(0, result.nof_missing_seq_id);
}

TEST(ofh_sequence_id_checker_impl, message_in_the_edge_of_the_reordering_window_is_accepted)
{
  sequence_id_checker_impl checker;
  unsigned                 eaxc = 0;

  ASSERT_EQ(message_status::advances_window, checker.update_and_compare_seq_id(eaxc, 20).status);

  // Advance the window leaving the sequence identifier 21 pending.
  auto result = checker.update_and_compare_seq_id(eaxc, 36);
  ASSERT_EQ(message_status::advances_window, result.status);
  ASSERT_EQ(0, result.nof_missing_seq_id);

  // The sequence identifier 21 sits in the last position of the window.
  result = checker.update_and_compare_seq_id(eaxc, 21);
  ASSERT_EQ(message_status::reordered, result.status);
}

TEST(ofh_sequence_id_checker_impl, message_just_outside_the_reordering_window_is_too_old)
{
  sequence_id_checker_impl checker;
  unsigned                 eaxc = 0;

  ASSERT_EQ(message_status::advances_window, checker.update_and_compare_seq_id(eaxc, 20).status);
  ASSERT_EQ(message_status::advances_window, checker.update_and_compare_seq_id(eaxc, 36).status);

  // The sequence identifier 21 is at the last valid position, while 20 is immediately outside the window.
  ASSERT_EQ(message_status::reordered, checker.update_and_compare_seq_id(eaxc, 21).status);
  ASSERT_EQ(message_status::too_old, checker.update_and_compare_seq_id(eaxc, 20).status);
}

TEST(ofh_sequence_id_checker_impl, repeated_message_is_detected_as_duplicate)
{
  sequence_id_checker_impl checker;
  unsigned                 eaxc = 0;

  ASSERT_EQ(message_status::advances_window, checker.update_and_compare_seq_id(eaxc, 10).status);
  ASSERT_EQ(message_status::advances_window, checker.update_and_compare_seq_id(eaxc, 11).status);

  ASSERT_EQ(message_status::duplicate, checker.update_and_compare_seq_id(eaxc, 11).status);
  ASSERT_EQ(message_status::duplicate, checker.update_and_compare_seq_id(eaxc, 10).status);
}

TEST(ofh_sequence_id_checker_impl, repeated_reordered_message_is_detected_as_duplicate)
{
  sequence_id_checker_impl checker;
  unsigned                 eaxc = 0;

  ASSERT_EQ(message_status::advances_window, checker.update_and_compare_seq_id(eaxc, 10).status);
  ASSERT_EQ(message_status::advances_window, checker.update_and_compare_seq_id(eaxc, 12).status);

  ASSERT_EQ(message_status::reordered, checker.update_and_compare_seq_id(eaxc, 11).status);
  ASSERT_EQ(message_status::duplicate, checker.update_and_compare_seq_id(eaxc, 11).status);
}

TEST(ofh_sequence_id_checker_impl, message_older_than_the_reordering_window_is_detected)
{
  sequence_id_checker_impl checker;
  unsigned                 eaxc = 0;

  ASSERT_EQ(message_status::advances_window, checker.update_and_compare_seq_id(eaxc, 20).status);
  ASSERT_EQ(message_status::advances_window, checker.update_and_compare_seq_id(eaxc, 40).status);

  // The sequence identifier 20 already left the reordering window.
  ASSERT_EQ(message_status::too_old, checker.update_and_compare_seq_id(eaxc, 20).status);
}

TEST(ofh_sequence_id_checker_impl, missing_message_is_only_reported_when_it_leaves_the_window)
{
  sequence_id_checker_impl checker;
  unsigned                 eaxc = 0;

  ASSERT_EQ(message_status::advances_window, checker.update_and_compare_seq_id(eaxc, 10).status);

  // The message with sequence identifier 11 is never received.
  unsigned seq_id = 12;
  for (unsigned i = 0; i != 15; ++i) {
    auto result = checker.update_and_compare_seq_id(eaxc, seq_id++);
    ASSERT_EQ(message_status::advances_window, result.status);
    ASSERT_EQ(0, result.nof_missing_seq_id) << "Missing sequence identifier reported before leaving the window";
  }

  // Sequence identifier 11 leaves the reordering window when 27 is received.
  auto result = checker.update_and_compare_seq_id(eaxc, seq_id);
  ASSERT_EQ(message_status::advances_window, result.status);
  ASSERT_EQ(1, result.nof_missing_seq_id);
}

TEST(ofh_sequence_id_checker_impl, missing_messages_beyond_the_window_are_reported_immediately)
{
  sequence_id_checker_impl checker;
  unsigned                 eaxc = 0;

  ASSERT_EQ(message_status::advances_window, checker.update_and_compare_seq_id(eaxc, 10).status);

  // Sequence identifiers 11 to 59 are missing. The 15 newest ones remain in the reordering window, so 34 of them are
  // immediately confirmed as missing.
  auto result = checker.update_and_compare_seq_id(eaxc, 60);
  ASSERT_EQ(message_status::advances_window, result.status);
  ASSERT_EQ(34, result.nof_missing_seq_id);
}

TEST(ofh_sequence_id_checker_impl, only_unreceived_identifiers_are_reported_when_a_partially_filled_window_advances)
{
  sequence_id_checker_impl checker;
  unsigned                 eaxc = 0;

  ASSERT_EQ(message_status::advances_window, checker.update_and_compare_seq_id(eaxc, 0).status);

  // Leave sequence identifiers 1 and 2 pending, then deliver only identifier 1.
  ASSERT_EQ(message_status::advances_window, checker.update_and_compare_seq_id(eaxc, 3).status);
  ASSERT_EQ(message_status::reordered, checker.update_and_compare_seq_id(eaxc, 1).status);

  // Advancing to 18 pushes both pending identifiers out. Identifier 1 was received, so only identifier 2 is missing.
  auto result = checker.update_and_compare_seq_id(eaxc, 18);
  ASSERT_EQ(message_status::advances_window, result.status);
  ASSERT_EQ(1, result.nof_missing_seq_id);
}

TEST(ofh_sequence_id_checker_impl, message_in_the_reordering_window_is_accepted_in_the_wraparound)
{
  sequence_id_checker_impl checker;
  unsigned                 eaxc = 0;

  ASSERT_EQ(message_status::advances_window, checker.update_and_compare_seq_id(eaxc, 254).status);
  ASSERT_EQ(message_status::advances_window, checker.update_and_compare_seq_id(eaxc, 255).status);

  // The message with sequence identifier 0 is delivered after the one with sequence identifier 1.
  auto result = checker.update_and_compare_seq_id(eaxc, 1);
  ASSERT_EQ(message_status::advances_window, result.status);
  ASSERT_EQ(0, result.nof_missing_seq_id);

  result = checker.update_and_compare_seq_id(eaxc, 0);
  ASSERT_EQ(message_status::reordered, result.status);
  ASSERT_EQ(0, result.nof_missing_seq_id);
}

TEST(ofh_sequence_id_checker_impl, missing_message_is_reported_in_the_wraparound)
{
  sequence_id_checker_impl checker;
  unsigned                 eaxc = 0;

  ASSERT_EQ(message_status::advances_window, checker.update_and_compare_seq_id(eaxc, 250).status);

  // The message with sequence identifier 251 is never received.
  uint8_t seq_id = 252;
  for (unsigned i = 0; i != 15; ++i) {
    auto result = checker.update_and_compare_seq_id(eaxc, seq_id++);
    ASSERT_EQ(message_status::advances_window, result.status);
    ASSERT_EQ(0, result.nof_missing_seq_id);
  }

  auto result = checker.update_and_compare_seq_id(eaxc, seq_id);
  ASSERT_EQ(message_status::advances_window, result.status);
  ASSERT_EQ(1, result.nof_missing_seq_id);
}

TEST(ofh_sequence_id_checker_impl, large_forward_jump_across_wraparound_reports_only_identifiers_outside_the_window)
{
  sequence_id_checker_impl checker;
  unsigned                 eaxc = 0;

  ASSERT_EQ(message_status::advances_window, checker.update_and_compare_seq_id(eaxc, 250).status);

  // Advancing by 50 identifiers wraps around to 44. The newest 15 missing identifiers remain inside the window.
  auto result = checker.update_and_compare_seq_id(eaxc, 44);
  ASSERT_EQ(message_status::advances_window, result.status);
  ASSERT_EQ(34, result.nof_missing_seq_id);
}

TEST(ofh_sequence_id_checker_impl, duplicate_and_too_old_messages_are_detected_across_wraparound)
{
  sequence_id_checker_impl checker;
  unsigned                 eaxc = 0;

  for (unsigned seq_id = 250; seq_id != 267; ++seq_id) {
    ASSERT_EQ(message_status::advances_window,
              checker.update_and_compare_seq_id(eaxc, static_cast<uint8_t>(seq_id)).status);
  }

  ASSERT_EQ(message_status::duplicate, checker.update_and_compare_seq_id(eaxc, 0).status);
  ASSERT_EQ(message_status::too_old, checker.update_and_compare_seq_id(eaxc, 250).status);
}

TEST(ofh_sequence_id_checker_impl, two_eaxc_with_different_seq_id_is_ok)
{
  sequence_id_checker_impl checker;
  unsigned                 eaxc_1   = 0;
  unsigned                 seq_id_1 = 1;
  unsigned                 eaxc_2   = 2;
  unsigned                 seq_id_2 = 200;

  ASSERT_EQ(message_status::advances_window, checker.update_and_compare_seq_id(eaxc_1, seq_id_1).status);
  ASSERT_EQ(message_status::advances_window, checker.update_and_compare_seq_id(eaxc_2, seq_id_2).status);

  for (unsigned i = 0; i != 10; ++i) {
    ++seq_id_1;
    ++seq_id_2;

    ASSERT_EQ(message_status::advances_window, checker.update_and_compare_seq_id(eaxc_1, seq_id_1).status);
    ASSERT_EQ(message_status::advances_window, checker.update_and_compare_seq_id(eaxc_2, seq_id_2).status);
  }
}

TEST(ofh_sequence_id_checker_impl, reordering_window_of_an_eaxc_does_not_affect_the_others)
{
  sequence_id_checker_impl checker;
  unsigned                 eaxc_1 = 0;
  unsigned                 eaxc_2 = 2;

  ASSERT_EQ(message_status::advances_window, checker.update_and_compare_seq_id(eaxc_1, 10).status);
  ASSERT_EQ(message_status::advances_window, checker.update_and_compare_seq_id(eaxc_2, 200).status);

  // Reorder the messages of the first eAxC.
  ASSERT_EQ(message_status::advances_window, checker.update_and_compare_seq_id(eaxc_1, 12).status);
  ASSERT_EQ(message_status::reordered, checker.update_and_compare_seq_id(eaxc_1, 11).status);

  // The second eAxC keeps its own expected sequence identifier.
  auto result = checker.update_and_compare_seq_id(eaxc_2, 201);
  ASSERT_EQ(message_status::advances_window, result.status);
  ASSERT_EQ(0, result.nof_missing_seq_id);
}

TEST(ofh_sequence_id_checker_impl, sequence_identifiers_preceding_the_first_message_are_not_reported_as_missing)
{
  sequence_id_checker_impl checker;
  unsigned                 eaxc = 0;

  ASSERT_EQ(message_status::advances_window, checker.update_and_compare_seq_id(eaxc, 100).status);

  // Fill the reordering window with sequence identifiers newer than the first received one.
  uint8_t seq_id = 101;
  for (unsigned i = 0; i != 20; ++i) {
    auto result = checker.update_and_compare_seq_id(eaxc, seq_id++);
    ASSERT_EQ(message_status::advances_window, result.status);
    ASSERT_EQ(0, result.nof_missing_seq_id);
  }
}

TEST(ofh_sequence_id_checker_impl, message_preceding_the_first_one_is_accepted)
{
  sequence_id_checker_impl checker;
  unsigned                 eaxc = 0;

  // The first message of the eAxC to be delivered is the one with sequence identifier 11.
  ASSERT_EQ(message_status::advances_window, checker.update_and_compare_seq_id(eaxc, 11).status);

  // The message with sequence identifier 10 was sent first, but the transport network delivered it second. It was
  // never received, and therefore it must not be detected as a duplicate.
  auto result = checker.update_and_compare_seq_id(eaxc, 10);
  ASSERT_EQ(message_status::reordered, result.status);
  ASSERT_EQ(0, result.nof_missing_seq_id);

  // Once accepted, it is detected as a duplicate.
  ASSERT_EQ(message_status::duplicate, checker.update_and_compare_seq_id(eaxc, 10).status);

  // The stream resumes without reporting any missing sequence identifier.
  result = checker.update_and_compare_seq_id(eaxc, 12);
  ASSERT_EQ(message_status::advances_window, result.status);
  ASSERT_EQ(0, result.nof_missing_seq_id);
}

TEST(ofh_sequence_id_checker_impl, sequence_identifiers_preceding_the_first_message_leave_the_window_unreported)
{
  sequence_id_checker_impl checker;
  unsigned                 eaxc = 0;

  ASSERT_EQ(message_status::advances_window, checker.update_and_compare_seq_id(eaxc, 100).status);

  // The sequence identifier 99 precedes the first observed one and is still within the reordering window.
  ASSERT_EQ(message_status::reordered, checker.update_and_compare_seq_id(eaxc, 99).status);

  // Advancing the window past all the sequence identifiers that precede the first observed one reports no loss.
  auto result = checker.update_and_compare_seq_id(eaxc, 116);
  ASSERT_EQ(message_status::advances_window, result.status);
  ASSERT_EQ(0, result.nof_missing_seq_id);
}

TEST(ofh_sequence_id_checker_impl, message_preceding_the_first_one_is_accepted_in_the_wraparound)
{
  sequence_id_checker_impl checker;
  unsigned                 eaxc = 0;

  // The first message of the eAxC to be delivered is the one with sequence identifier 0.
  ASSERT_EQ(message_status::advances_window, checker.update_and_compare_seq_id(eaxc, 0).status);

  auto result = checker.update_and_compare_seq_id(eaxc, 255);
  ASSERT_EQ(message_status::reordered, result.status);
  ASSERT_EQ(0, result.nof_missing_seq_id);
}
