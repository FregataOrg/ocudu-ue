// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#include "udp_network_gateway_benchmark_helpers.h"
#include "ocudu/ocudulog/ocudulog.h"
#include "ocudu/support/executors/inline_task_executor.h"
#include "ocudu/support/executors/manual_task_worker.h"
#include "ocudu/support/io/io_broker_factory.h"
#include "ocudu/support/string_parsing_utils.h"
#include <arpa/inet.h>
#include <cstdio>
#include <getopt.h>

using namespace ocudu;

struct bench_params {
  uint64_t                  nof_pdus         = 100000;
  unsigned                  slow_inter_rx_us = 500;
  unsigned                  rx_mmsg          = 256;
  std::string               bind_addr        = "127.0.0.1";
  std::chrono::milliseconds quiet{100};
  std::chrono::milliseconds startup{5000};
  unsigned                  rate       = 0;
  unsigned                  burst_size = 1;
  unsigned                  pdu_len    = 1400;
  uint16_t                  port       = 56701;
};

static void usage(const char* prog, const bench_params& params)
{
  fmt::print("Usage: {} [-b <bind addr>] [-p <bind port>] [-n <nof PDUs>] [-l <PDU len>]\n"
             "          [-m <rx mmsg>] [-u <t us>] [-q <ms>] [-w <ms>] [-r <PDU/s>] [-B <burst>]\n",
             prog);
  fmt::print("\t-b Bind address for socket [Default {}]\n", params.bind_addr);
  fmt::print("\t-n Number of PDUs [Default {}]\n", params.nof_pdus);
  fmt::print("\t-l Expected PDU length, including benchmark header [Default {}]\n", params.pdu_len);
  fmt::print("\t-p Bind port [Default {}]\n", params.port);
  fmt::print("\t-u Count PDU interarrival intervals longer than t microseconds [Default {}]\n",
             params.slow_inter_rx_us);
  fmt::print("\t-m Number of RX PDUs in a syscall (rx_mmsg) [Default {}]\n", params.rx_mmsg);
  fmt::print("\t-q Receiver quiet window in milliseconds [Default {}]\n", params.quiet.count());
  fmt::print("\t-w No-traffic startup timeout in milliseconds [Default {}]\n", params.startup.count());
  fmt::print("\t-r Offered PDU/s, 0 for unpaced; -B PDUs per burst (keeps paced gaps open)\n");
  fmt::print("\t-h Show this message\n");
  fmt::print("\nLoopback example (run from the benchmark binary directory):\n"
             "  ./udp_network_gateway_rx_benchmark -n 300 -l 1400 -r 1000 -B 10 -w 30000\n"
             "  ./udp_network_gateway_tx_benchmark -n 300 -l 1400 -r 1000 -B 10\n"
             "Start RX first, then TX in another terminal within 30 seconds.\n");
}

static void parse_args(int argc, char** argv, bench_params& params)
{
  int opt = 0;
  while ((opt = getopt(argc, argv, "b:n:l:m:u:q:w:r:B:p:h")) != -1) {
    switch (opt) {
      case 'b':
        params.bind_addr = std::string(optarg);
        break;
      case 'n': {
        auto value = parse_int<uint64_t>(optarg);
        if (not value.has_value()) {
          report_error("Invalid number of PDUs");
        }
        params.nof_pdus = value.value();
        break;
      }
      case 'l': {
        auto value = parse_int<unsigned>(optarg);
        if (not value.has_value()) {
          report_error("Invalid PDU length");
        }
        params.pdu_len = value.value();
        break;
      }
      case 'm': {
        auto value = parse_int<unsigned>(optarg);
        if (not value.has_value()) {
          report_error("Invalid RX max mmsg");
        }
        params.rx_mmsg = value.value();
        break;
      }
      case 'p': {
        auto port = parse_int<uint16_t>(optarg);
        if (not port.has_value() || port.value() == 0) {
          report_error("Invalid bind port");
        }
        params.port = port.value();
        break;
      }
      case 'u':
        params.slow_inter_rx_us = std::strtol(optarg, nullptr, 10);
        break;
      case 'q':
      case 'w':
      case 'r':
      case 'B': {
        auto value = parse_int<unsigned>(optarg);
        if (not value.has_value() || (opt != 'r' && value.value() == 0)) {
          report_error("Invalid positive benchmark parameter");
        }
        if (opt == 'q') {
          params.quiet = std::chrono::milliseconds(value.value());
        } else if (opt == 'w') {
          params.startup = std::chrono::milliseconds(value.value());
        } else if (opt == 'r') {
          params.rate = value.value();
        } else {
          params.burst_size = value.value();
        }
        break;
      }
      case 'h':
      default:
        usage(argv[0], params);
        std::exit(0);
    }
  }
}

int main(int argc, char** argv)
{
  ocudulog::init();

  // init GW logger
  ocudulog::fetch_basic_logger("IO-EPOLL", true).set_level(ocudulog::basic_levels::warning);
  ocudulog::fetch_basic_logger("UDP-GW", true).set_level(ocudulog::basic_levels::warning);
  ocudulog::fetch_basic_logger("UDP-GW", true).set_hex_dump_max_size(100);

  bench_params params{};
  parse_args(argc, argv, params);
  if (params.nof_pdus == 0) {
    report_error("Number of PDUs must be greater than zero");
  }
  if (params.rx_mmsg == 0) {
    report_error("RX max mmsg must be greater than zero");
  }
  if (params.pdu_len < udp_benchmark_header_size || params.pdu_len > 9100) {
    report_error("PDU length must be in the range [{}, 9100]", udp_benchmark_header_size);
  }

  udp_network_gateway_config gw_cfg;
  gw_cfg.bind_address      = params.bind_addr;
  gw_cfg.bind_port         = params.port;
  gw_cfg.non_blocking_mode = true;
  gw_cfg.rx_max_mmsg       = params.rx_mmsg;

  dummy_network_gateway_data_notifier_with_src_addr gw_dn{params.slow_inter_rx_us, params.nof_pdus, params.pdu_len};
  std::unique_ptr<udp_network_gateway>              gw;

  inline_task_executor io_rx_executor;
  manual_task_worker   io_tx_executor{128};

  udp_network_gateway_metrics          metrics;
  udp_network_gateway_creation_message creation{gw_cfg, gw_dn, io_tx_executor, io_rx_executor};
  creation.metrics = &metrics;
  gw               = create_udp_network_gateway(creation);
  if (!gw->create_and_bind()) {
    report_error("Failed to bind UDP network gateway. bind_port={}", gw_cfg.bind_port);
  }
  unique_fd socket_snapshot{::dup(gw->get_socket_fd())};
  if (not socket_snapshot.is_open()) {
    report_error("Failed to duplicate receive socket for final counters");
  }

  std::unique_ptr<io_broker> epoll_broker;

  epoll_broker = create_io_broker(io_broker_type::epoll, io_broker_config{os_thread_realtime_priority::min() + 5});
  if (not gw->subscribe_to(*epoll_broker)) {
    report_fatal_error("Failed to register UDP network gateway at IO broker.");
  }
  fmt::print("READY\n");
  std::fflush(stdout);

  auto       t_start  = std::chrono::steady_clock::now();
  const bool received = gw_dn.activity.wait_for_quiet(
      effective_udp_benchmark_quiet(params.quiet, params.rate, params.burst_size), params.startup);

  auto t_end    = std::chrono::steady_clock::now();
  auto duration = std::chrono::duration_cast<std::chrono::microseconds>(t_end - t_start);
  fmt::print("Rx done\n\n");

  gw.reset();
  fmt::print("Completion: {}\n", received ? "receiver quiet" : "startup timeout (no traffic)");

  uint64_t rx_duration_us = gw_dn.get_t_rx().count();
  uint64_t rx_bytes       = gw_dn.get_rx_bytes();
  uint64_t rx_bits        = rx_bytes * 8;
  uint64_t nof_rx_pdus    = gw_dn.get_n_pdus();

  fmt::print("Test duration: {} us\n\n", duration.count());
  fmt::print("Rx time: {} us\n\n", rx_duration_us);

  fmt::print("Rx Bytes: {} GB\n", rx_bytes * 1e-9);
  fmt::print("Rx bits: {} b\n\n", rx_bits);

  fmt::print(rx_duration_us > 0 ? "Rx data rate: {:.2f} Mbit/s\n" : "Rx data rate: N/A\n",
             rx_duration_us > 0 ? (long double)rx_bits / rx_duration_us : 0);
  fmt::print(rx_duration_us > 0 ? "Rx PDU rate: {:.2f} PDU/s\n\n" : "Rx PDU rate: N/A\n\n",
             rx_duration_us > 0 ? nof_rx_pdus / (rx_duration_us * 1e-6) : 0);

  if (nof_rx_pdus > 1) {
    fmt::print("PDU inter arrival time (min/avg/max) [us]: {}/{:.2f}/{}\n",
               gw_dn.get_t_min().count(),
               (double)gw_dn.get_t_sum().count() / (nof_rx_pdus - 1),
               gw_dn.get_t_max().count());
  } else {
    fmt::print("PDU inter arrival time (min/avg/max) [us]: N/A\n");
  }
  fmt::print("PDU interarrival intervals > {} us: {}\n", params.slow_inter_rx_us, gw_dn.get_nof_slow_intervals());
  gw_dn.payload.print();
  fmt::print(
      "RESULT {{\"received\":{},\"rx_bytes\":{},\"rx_seconds\":{},\"missing\":{},"
      "\"duplicates\":{},\"out_of_order\":{},\"truncated\":{},\"corrupted\":{},\"completion\":\"{}\",\"loss\":{}}}\n",
      nof_rx_pdus,
      rx_bytes,
      rx_duration_us > 0 ? fmt::format("{}", rx_duration_us / 1e6) : "null",
      gw_dn.payload.missing(),
      gw_dn.payload.duplicates,
      gw_dn.payload.out_of_order,
      gw_dn.payload.truncated,
      gw_dn.payload.corrupted,
      received ? "quiet" : "startup_timeout",
      udp_benchmark_metrics_json(metrics, socket_snapshot.value()));
  std::fflush(stdout);
}
