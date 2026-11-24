// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#include "udp_network_gateway_benchmark_helpers.h"
#include "ocudu/gateways/udp_network_gateway_factory.h"
#include "ocudu/ocudulog/ocudulog.h"
#include "ocudu/support/executors/inline_task_executor.h"
#include "ocudu/support/string_parsing_utils.h"
#include <arpa/inet.h>
#include <cstdio>
#include <getopt.h>
#include <limits>

using namespace ocudu;

struct bench_params {
  unsigned    pdu_len       = 1400;
  uint64_t    nof_pdus      = 100000;
  unsigned    rate          = 0;
  unsigned    burst_size    = 1;
  std::string dest_addr     = "127.0.0.1";
  std::string bind_addr     = "127.0.0.1";
  uint16_t    dest_port     = 56701;
  uint16_t    bind_port     = 0;
  bool        bind_addr_set = false;
};

static void usage(const char* prog, const bench_params& params)
{
  fmt::print("Usage: {} [-n <nof PDUs>] [-l <PDU len>] [-r <PDU/s>] [-B <burst size>]\n"
             "          [-a <dest IP>] [-b <bind IP>] [-p <dest port>] [-s <bind port>]\n",
             prog);
  fmt::print("\t-l PDU len [Default {}]\n", params.pdu_len);
  fmt::print("\t-n Number of PDUs [Default {}]\n", params.nof_pdus);
  fmt::print("\t-a Destination IPv4 or IPv6 address [Default {}]\n", params.dest_addr);
  fmt::print("\t-b Local bind address, matching the destination family [Default {}, or ::1 for IPv6]\n",
             params.bind_addr);
  fmt::print("\t-p Destination port [Default {}]\n", params.dest_port);
  fmt::print("\t-s Local bind port, 0 for automatic [Default {}]\n", params.bind_port);
  fmt::print("\t-r Target submission rate in PDU/s, integer in [0, {}] [Default 0, unpaced]\n",
             std::numeric_limits<unsigned>::max());
  fmt::print("\t-B PDUs per burst with -r, integer in [1, {}] [Default {}]\n",
             std::numeric_limits<unsigned>::max(),
             params.burst_size);
  fmt::print("\t-h Show this message\n");
  fmt::print("Tx rates measure submissions, not socket sends; paced Tx time includes the final burst interval.\n");
}

static void parse_args(int argc, char** argv, bench_params& params)
{
  int opt = 0;
  while ((opt = getopt(argc, argv, "l:n:r:B:a:b:p:s:h")) != -1) {
    switch (opt) {
      case 'l':
        params.pdu_len = std::strtol(optarg, nullptr, 10);
        break;
      case 'n': {
        auto value = parse_int<uint64_t>(optarg);
        if (not value.has_value()) {
          report_error("Invalid number of PDUs");
        }
        params.nof_pdus = value.value();
        break;
      }
      case 'r': {
        auto rate = parse_int<unsigned>(optarg);
        if (!rate.has_value()) {
          report_error("Invalid -r value '{}': expected an unsigned integer", optarg);
        }
        params.rate = rate.value();
        break;
      }
      case 'B': {
        auto burst_size = parse_int<unsigned>(optarg);
        if (!burst_size.has_value() || burst_size.value() == 0) {
          report_error("Invalid -B value '{}': expected a positive unsigned integer", optarg);
        }
        params.burst_size = burst_size.value();
        break;
      }
      case 'a':
        params.dest_addr = optarg;
        break;
      case 'b':
        params.bind_addr     = optarg;
        params.bind_addr_set = true;
        break;
      case 'p':
      case 's': {
        auto port = parse_int<uint16_t>(optarg);
        if (not port.has_value() || (opt == 'p' && port.value() == 0)) {
          report_error("Invalid port");
        }
        (opt == 'p' ? params.dest_port : params.bind_port) = port.value();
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
  if (params.pdu_len < udp_benchmark_header_size || params.pdu_len > 9100) {
    report_error("PDU length must be in the range [{}, 9100]", udp_benchmark_header_size);
  }
  if (params.nof_pdus > std::numeric_limits<uint64_t>::max() / (params.pdu_len * 8ULL)) {
    report_error("Benchmark workload overflows the bit counter");
  }

  sockaddr_storage gw2_addr = to_sockaddr_storage(params.dest_addr, params.dest_port);
  if (gw2_addr.ss_family != AF_INET && gw2_addr.ss_family != AF_INET6) {
    report_error("Invalid destination IP address '{}'", params.dest_addr);
  }
  if (not params.bind_addr_set) {
    params.bind_addr = gw2_addr.ss_family == AF_INET6 ? "::1" : "127.0.0.1";
  }
  sockaddr_storage local_addr = to_sockaddr_storage(params.bind_addr, 0);
  if (local_addr.ss_family != AF_INET && local_addr.ss_family != AF_INET6) {
    report_error("Invalid bind address '{}'", params.bind_addr);
  }
  if (local_addr.ss_family != gw2_addr.ss_family) {
    report_error("Bind address '{}' does not match the destination address family", params.bind_addr);
  }

  udp_network_gateway_config gw1_cfg;
  gw1_cfg.bind_address      = params.bind_addr;
  gw1_cfg.bind_port         = params.bind_port;
  gw1_cfg.non_blocking_mode = false;
  gw1_cfg.rx_max_mmsg       = 256;

  dummy_network_gateway_data_notifier_with_src_addr gw1_dn{0, 0, params.pdu_len};
  std::unique_ptr<udp_network_gateway>              gw1;

  inline_task_executor io_rx_executor;
  inline_task_executor io_tx_executor;

  udp_network_gateway_metrics          metrics;
  udp_network_gateway_creation_message creation{gw1_cfg, gw1_dn, io_tx_executor, io_rx_executor};
  creation.metrics = &metrics;
  gw1              = create_udp_network_gateway(creation);

  if (!gw1->create_and_bind()) {
    report_error("Failed to bind UDP network gateway. bind_port={}", gw1_cfg.bind_port);
  }
  unique_fd socket_owner{::dup(gw1->get_socket_fd())};
  if (not socket_owner.is_open()) {
    report_error("Failed to duplicate transmit socket for final counters");
  }

  fmt::print("Offered load: {} PDU/s (0 = unpaced), {} PDUs/burst\n", params.rate, params.burst_size);

  auto t_start = std::chrono::steady_clock::now();

  send_udp_benchmark_pdus(*gw1, params.pdu_len, gw2_addr, params.nof_pdus, params.rate, params.burst_size);
  auto t_end    = std::chrono::steady_clock::now();
  auto duration = std::chrono::duration<double, std::micro>(t_end - t_start);
  fmt::print("Tx done\n\n");

  gw1.reset();

  double   tx_duration_us = duration.count();
  uint64_t tx_bytes       = params.pdu_len * params.nof_pdus;
  uint64_t tx_bits        = tx_bytes * 8;

  fmt::print("Tx time: {} us\n", tx_duration_us);
  fmt::print("Tx PDUs total: {:>7}\n", params.nof_pdus);
  fmt::print("Tx Bytes: {:.3f} GB\n\n", tx_bytes * 1e-9);

  fmt::print(tx_duration_us > 0 ? "Tx data rate: {:.2f} Mbit/s\n" : "Tx data rate: N/A\n",
             tx_duration_us > 0 ? (long double)tx_bits / tx_duration_us : 0);
  fmt::print(tx_duration_us > 0 ? "Tx PDU rate: {:.2f} PDU/s\n" : "Tx PDU rate: N/A\n",
             tx_duration_us > 0 ? params.nof_pdus / (tx_duration_us * 1e-6) : 0);
  fmt::print("RESULT {{\"submitted\":{},\"tx_seconds\":{},\"loss\":{}}}\n",
             params.nof_pdus,
             tx_duration_us / 1e6,
             udp_benchmark_metrics_json(metrics, socket_owner.value()));
  std::fflush(stdout);
}
