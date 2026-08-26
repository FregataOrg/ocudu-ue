// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#include "apps/helpers/metrics/json_generators/ru/ofh.h"
#include "ocudu/ofh/ofh_metrics.h"
#include <array>
#include <chrono>
#include <gtest/gtest.h>

using namespace ocudu;
using namespace std::chrono_literals;

TEST(ofh_metrics_json_generator, exports_detailed_ecpri_sequence_identifier_metrics)
{
  ofh::metrics        metrics = {};
  ofh::sector_metrics sector  = {};

  sector.sector_id                                                   = 0;
  sector.metrics_period_ms                                           = 1ms;
  sector.rx_metrics.rx_decoding_perf_metrics.nof_seq_id_err_messages = 11;
  sector.rx_metrics.rx_decoding_perf_metrics.nof_lost_messages       = 12;
  sector.rx_metrics.rx_decoding_perf_metrics.nof_dropped_messages    = 13;
  sector.rx_metrics.rx_decoding_perf_metrics.nof_reordered_messages  = 14;
  metrics.sectors.push_back(sector);

  const std::array<pci_t, 1> pci_sector_map = {42};
  nlohmann::json             json           = app_helpers::json_generators::generate(metrics, pci_sector_map, 1us);

  const auto& ecpri = json.at("ru").at("ofh").at("cells").at(0).at("ul").at("message_decoder").at("ecpri");
  EXPECT_EQ(11, ecpri.at("nof_seqid_err_messages"));
  EXPECT_EQ(12, ecpri.at("nof_lost_messages"));
  EXPECT_EQ(13, ecpri.at("nof_dropped_messages"));
  EXPECT_EQ(14, ecpri.at("nof_reordered_messages"));
  EXPECT_FALSE(ecpri.contains("nof_future_seqid_messages"));
  EXPECT_FALSE(ecpri.contains("nof_past_seqid_messages"));
}
