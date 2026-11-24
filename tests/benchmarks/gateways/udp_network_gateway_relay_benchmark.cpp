// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#include "udp_network_gateway_benchmark_helpers.h"
#include "ocudu/ocudulog/ocudulog.h"
#include "ocudu/support/executors/inline_task_executor.h"
#include "ocudu/support/executors/task_worker.h"
#include "ocudu/support/io/io_broker_factory.h"
#include "ocudu/support/string_parsing_utils.h"
#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <future>
#include <getopt.h>
#include <limits>
#include <unistd.h>

using namespace ocudu;

namespace {

struct bench_params {
  std::string               bind_addr     = "127.0.0.1";
  uint16_t                  bind_port     = 56702;
  std::string               dest_addr     = "127.0.0.1";
  uint16_t                  dest_port     = 56701;
  unsigned                  rx_mmsg       = 256;
  unsigned                  tx_qsize      = 4096;
  std::chrono::milliseconds quiet         = std::chrono::milliseconds{100};
  std::chrono::milliseconds startup       = std::chrono::milliseconds{5000};
  unsigned                  rate          = 0;
  unsigned                  burst_size    = 1;
  bool                      bind_addr_set = false;
};

void usage(const char* prog, const bench_params& params)
{
  fmt::print("Usage: {} [-b <bind addr>] [-p <bind port>] [-a <destination IP>] [-P <destination port>]\n"
             "          [-m <rx mmsg>] [-Q <TX queue size>] [-q <quiet ms>] [-w <startup ms>]\n"
             "          [-r <PDU/s>] [-B <burst size>]\n",
             prog);
  fmt::print("\t-b Bind address [Default {}, or ::1 for IPv6 destinations]\n", params.bind_addr);
  fmt::print("\t-p Bind port, integer in [1, 65535] [Default {}]\n", params.bind_port);
  fmt::print("\t-a Destination IPv4 or IPv6 address [Default {}]\n", params.dest_addr);
  fmt::print("\t-P Destination port, integer in [1, 65535] [Default {}]\n", params.dest_port);
  fmt::print("\t-m Maximum RX PDUs per syscall, positive unsigned integer [Default {}]\n", params.rx_mmsg);
  fmt::print("\t-Q Gateway TX queue size, positive unsigned integer [Default {}]\n", params.tx_qsize);
  fmt::print("\t-q Inactivity window after traffic starts, positive milliseconds [Default {}]\n", params.quiet.count());
  fmt::print("\t-w Timeout waiting for the first packet, positive milliseconds [Default {}]\n", params.startup.count());
  fmt::print("\t-r Offered rate in PDU/s, integer in [0, {}] [Default {}, unpaced]\n",
             std::numeric_limits<unsigned>::max(),
             params.rate);
  fmt::print("\t-B Offered PDUs per burst with -r, positive unsigned integer [Default {}]\n", params.burst_size);
  fmt::print("\t-h Show this message\n");
  fmt::print("The relay forwards payloads unchanged without pacing or validation. The -r/-B values extend the\n"
             "quiet window beyond twice the offered inter-burst interval. Forwarded counts gateway submissions,\n"
             "not socket sends. Launch under taskset to pin the process before its worker threads start.\n");
}

template <typename Integer>
Integer parse_number(const char* value, char option, Integer minimum)
{
  auto parsed = parse_int<Integer>(value);
  if (!parsed.has_value() || parsed.value() < minimum) {
    report_error("Invalid -{} value '{}': expected an integer in [{}, {}]",
                 option,
                 value,
                 minimum,
                 std::numeric_limits<Integer>::max());
  }
  return parsed.value();
}

void parse_args(int argc, char** argv, bench_params& params)
{
  int opt = 0;
  while ((opt = getopt(argc, argv, "b:p:a:P:m:Q:q:w:r:B:h")) != -1) {
    switch (opt) {
      case 'b':
        params.bind_addr     = optarg;
        params.bind_addr_set = true;
        break;
      case 'p':
        params.bind_port = parse_number<uint16_t>(optarg, opt, 1);
        break;
      case 'a':
        params.dest_addr = optarg;
        break;
      case 'P':
        params.dest_port = parse_number<uint16_t>(optarg, opt, 1);
        break;
      case 'm':
        params.rx_mmsg = parse_number<unsigned>(optarg, opt, 1);
        break;
      case 'Q':
        params.tx_qsize = parse_number<unsigned>(optarg, opt, 1);
        break;
      case 'q':
        params.quiet = std::chrono::milliseconds{parse_number<unsigned>(optarg, opt, 1)};
        break;
      case 'w':
        params.startup = std::chrono::milliseconds{parse_number<unsigned>(optarg, opt, 1)};
        break;
      case 'r':
        params.rate = parse_number<unsigned>(optarg, opt, 0);
        break;
      case 'B':
        params.burst_size = parse_number<unsigned>(optarg, opt, 1);
        break;
      case 'h':
        usage(argv[0], params);
        std::exit(0);
      default:
        usage(argv[0], params);
        report_error("Invalid command line option");
    }
  }
  if (optind != argc) {
    report_error("Unexpected positional argument '{}'", argv[optind]);
  }
}

class relay_notifier final : public network_gateway_data_notifier_with_src_addr
{
public:
  explicit relay_notifier(const sockaddr_storage& destination_) : destination(destination_) {}

  void set_gateway(udp_network_gateway& gateway_) { gateway = &gateway_; }

  void on_new_pdu(byte_buffer pdu, const sockaddr_storage&) override
  {
    activity.observe();
    ++received;
    gateway->handle_pdu(std::move(pdu), destination);
    ++forwarded;
  }

  bool wait_for_quiet(std::chrono::milliseconds quiet, std::chrono::milliseconds startup)
  {
    return activity.wait_for_quiet(quiet, startup);
  }

  uint64_t get_received() const { return received; }
  uint64_t get_forwarded() const { return forwarded; }

private:
  udp_benchmark_activity activity;
  udp_network_gateway*   gateway = nullptr;
  sockaddr_storage       destination;
  uint64_t               received  = 0;
  uint64_t               forwarded = 0;
};

} // namespace

int main(int argc, char** argv)
{
  bench_params params;
  parse_args(argc, argv, params);

  sockaddr_storage destination = to_sockaddr_storage(params.dest_addr, params.dest_port);
  if (destination.ss_family != AF_INET && destination.ss_family != AF_INET6) {
    report_error("Invalid destination IP address '{}'", params.dest_addr);
  }
  if (not params.bind_addr_set) {
    params.bind_addr = destination.ss_family == AF_INET6 ? "::1" : "127.0.0.1";
  }
  sockaddr_storage local_addr = to_sockaddr_storage(params.bind_addr, 0);
  if (local_addr.ss_family != AF_INET && local_addr.ss_family != AF_INET6) {
    report_error("Invalid bind address '{}'", params.bind_addr);
  }
  if (local_addr.ss_family != destination.ss_family) {
    report_error("Bind address '{}' does not match the destination address family", params.bind_addr);
  }

  ocudulog::init();
  ocudulog::fetch_basic_logger("IO-EPOLL", true).set_level(ocudulog::basic_levels::warning);
  ocudulog::fetch_basic_logger("UDP-GW", true).set_level(ocudulog::basic_levels::warning);

  udp_network_gateway_config gw_cfg;
  gw_cfg.bind_address      = params.bind_addr;
  gw_cfg.bind_port         = params.bind_port;
  gw_cfg.non_blocking_mode = true;
  gw_cfg.rx_max_mmsg       = params.rx_mmsg;
  gw_cfg.tx_qsize          = params.tx_qsize;

  relay_notifier                       notifier{destination};
  inline_task_executor                 rx_executor;
  task_worker                          tx_worker{"udp_relay_tx", 128};
  task_worker_executor                 tx_executor{tx_worker};
  auto                                 broker = create_io_broker(io_broker_type::epoll, io_broker_config{});
  udp_network_gateway_metrics          metrics;
  udp_network_gateway_creation_message creation{gw_cfg, notifier, tx_executor, rx_executor};
  creation.metrics = &metrics;
  auto gw          = create_udp_network_gateway(creation);
  if (!gw->create_and_bind()) {
    report_error("Failed to bind UDP relay to {}:{}", params.bind_addr, params.bind_port);
  }
  notifier.set_gateway(*gw);

  // The gateway owns its socket; snapshot a duplicate for final counters.
  unique_fd gateway_socket{::dup(gw->get_socket_fd())};
  if (not gateway_socket.is_open()) {
    report_error("Failed to duplicate UDP relay socket for final counters");
  }
  int rx_fd = ::dup(gateway_socket.value());
  if (rx_fd < 0) {
    report_error("Failed to duplicate UDP relay socket: {}", std::strerror(errno));
  }
  auto rx_subscription = broker->register_fd(
      unique_fd{rx_fd},
      rx_executor,
      [&gw]() { gw->receive(); },
      [](io_broker::error_code code) {
        report_error("UDP relay IO broker reported socket error {}", static_cast<int>(code));
      });
  if (!rx_subscription.registered()) {
    report_error("Failed to register UDP relay at IO broker");
  }

  fmt::print("READY\n");
  std::fflush(stdout);
  bool received = notifier.wait_for_quiet(effective_udp_benchmark_quiet(params.quiet, params.rate, params.burst_size),
                                          params.startup);

  if (!rx_subscription.reset()) {
    report_error("Failed to stop UDP relay RX subscription");
  }

  std::promise<void>    tx_drained;
  std::future<void>     tx_done = tx_drained.get_future();
  std::function<void()> drain_tx;
  drain_tx = [&]() {
    // A batch can enqueue its successor behind this marker; yield until no other TX task remains.
    // RX is deregistered, so the sole worker task cannot race another producer when it stops the gateway.
    if (tx_worker.nof_pending_tasks() != 0) {
      tx_worker.push_task_blocking([&drain_tx]() { drain_tx(); });
      return;
    }
    gw->stop();
    tx_drained.set_value();
  };
  tx_worker.push_task_blocking([&drain_tx]() { drain_tx(); });
  tx_done.get();
  tx_worker.stop();
  const auto loss = udp_benchmark_metrics_json(metrics, gateway_socket.value());
  gw.reset();
  broker.reset();

  fmt::print("RESULT {{\"forwarded\":{},\"received\":{},\"completion\":\"{}\",\"loss\":{}}}\n",
             notifier.get_forwarded(),
             notifier.get_received(),
             received ? "quiet" : "startup_timeout",
             loss);
  std::fflush(stdout);
}
