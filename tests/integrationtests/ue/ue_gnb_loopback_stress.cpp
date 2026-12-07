// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#include "tests/test_doubles/ue/ue_gnb_loopback.h"
#include "ocudu/support/enum_utils.h"
#include "CLI/CLI11.hpp"
#include <algorithm>
#include <array>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <limits>
#include <random>
#include <string>
#include <string_view>

using namespace ocudu;
using namespace ocudu::oue;
using namespace std::chrono_literals;

// Keep the allocator quarantine bounded so RSS reflects long-run growth of live allocations.
#if defined(__has_feature)
#if __has_feature(address_sanitizer)
#define OCUDU_LOOPBACK_ASAN
#endif
#endif
#if defined(__SANITIZE_ADDRESS__) || defined(OCUDU_LOOPBACK_ASAN)
extern "C" const char* __asan_default_options()
{
  return "quarantine_size_mb=8:thread_local_quarantine_size_kb=256";
}
#endif

namespace {

// TS 38.323, Section 4.3.1.
constexpr unsigned max_sdu_size = 9000;

constexpr unsigned     min_grant_size     = 50;
constexpr unsigned     max_grant_size     = 9500;
constexpr unsigned     tick_budget        = 19'000;
constexpr unsigned     max_in_flight      = 6;
constexpr pdcp_sn_size sn_size            = pdcp_sn_size::size12bits;
constexpr unsigned     sn_modulus         = 1U << pdcp_sn_size_to_uint(sn_size);
constexpr unsigned     max_supported_loss = 20;
constexpr auto         stall_timeout      = 1500ms;

#ifdef ENABLE_TSAN
// TSan also faults in shadow and trace pages as the allocator reuses memory.
constexpr unsigned rss_tolerance_kib = 32 * 1024;
#else
constexpr unsigned rss_tolerance_kib = 16 * 1024;
#endif

struct stress_config {
  uint32_t num_sdus = 100'000;
  uint32_t seed     = 33;
  unsigned max_loss = max_supported_loss;
};

/// Reconstructs each expected SDU with a second generator at the receiver.
class traffic_generator
{
public:
  explicit traffic_generator(uint32_t seed) : rng(seed) {}

  span<const uint8_t> next(uint32_t index)
  {
    const size_t size = std::uniform_int_distribution<unsigned>(1, max_sdu_size)(rng);
    // Prefix with the SDU index, truncated for small SDUs.
    const size_t prefix_size = std::min(size, sizeof(index));
    std::memcpy(payload.data(), &index, prefix_size);
    for (size_t offset = prefix_size; offset < size; offset += sizeof(uint64_t)) {
      const uint64_t word = rng();
      std::memcpy(payload.data() + offset, &word, std::min(size - offset, sizeof(word)));
    }
    return span<const uint8_t>(payload.data(), size);
  }

private:
  std::mt19937_64                   rng;
  std::array<uint8_t, max_sdu_size> payload;
};

struct direction_state {
  direction_state(link_direction dir_, uint32_t seed, loopback_bearer& tx_, loopback_bearer& rx_) :
    dir(dir_), tx(tx_), rx(rx_), source(seed), expected(seed)
  {
  }

  const char* name() const { return dir == link_direction::ul ? "UL" : "DL"; }

  link_direction    dir;
  loopback_bearer&  tx;
  loopback_bearer&  rx;
  traffic_generator source;
  traffic_generator expected;
  uint32_t          sent          = 0;
  uint32_t          received      = 0;
  uint32_t          acknowledged  = 0;
  tick_point_t      last_ack_tick = 0;
};

std::string_view control_event_name(loopback_bearer_capture::control_event event)
{
  using event_type = loopback_bearer_capture::control_event;
  switch (event) {
    case event_type::pdcp_protocol_failure:
      return "PDCP protocol failure";
    case event_type::pdcp_integrity_failure:
      return "PDCP integrity failure";
    case event_type::pdcp_max_count_reached:
      return "PDCP maximum COUNT reached";
    case event_type::pdcp_resume_required:
      return "PDCP resume required";
    case event_type::rlc_protocol_failure:
      return "RLC protocol failure";
    case event_type::rlc_max_retx:
      return "RLC maximum retransmissions reached";
  }
  return "Unknown control event";
}

class loopback_stress
{
public:
  explicit loopback_stress(const stress_config& config_) :
    config(config_),
    channel_rng(config.seed),
    traffic{direction_state(link_direction::ul, channel_rng(), loopback.ue, loopback.gnb),
            direction_state(link_direction::dl, channel_rng(), loopback.gnb, loopback.ue)}
  {
  }

  void run()
  {
    // TS 38.322, Sections 5.2.3, 5.3 and 7.2, and TS 38.323, Sections 5.2.1, 5.2.2 and 7.2.
    // A 12-bit SN exercises wraparound in a default run. Pacing keeps both AM and PDCP windows below capacity.
    const loopback_bearer_config bearer{.rb_id         = drb_id_t::drb1,
                                        .mode          = pdcp_rlc_mode::am,
                                        .drb_sn_size   = sn_size,
                                        .drb_integrity = true,
                                        .ciphering     = true,
                                        .int_algo      = security::integrity_algorithm::nia2,
                                        .ciph_algo     = security::ciphering_algorithm::nea2,
                                        .discard_timer = pdcp_discard_timer::ms1500,
                                        .t_reordering  = pdcp_t_reordering::ms3000,
                                        .am_sn_size    = rlc_am_sn_size::size12bits};
    auto                         rlc_cfg = loopback.make_rlc_config(bearer);
    rlc_cfg.am.tx.max_retx_thresh        = static_cast<unsigned>(rlc_max_retx_threshold::t32);

    require(loopback.create_and_connect_bearers(
                bearer, loopback.make_ue_pdcp_config(bearer), loopback.make_gnb_pdcp_config(bearer), rlc_cfg),
            "Failed to create loopback bearers");
    // TS 38.323, Sections 5.8 and 5.9. Protect DRB traffic with NEA2 and NIA2 in both directions.
    require(loopback.configure_security_both_sides(loopback.make_default_security_config(bearer), bearer),
            "Failed to configure security");
    loopback.link.emplace(*loopback.ue.rlc,
                          *loopback.gnb.rlc,
                          loopback_link_config{.grant_size_bytes      = max_grant_size,
                                               .per_tick_budget_bytes = tick_budget,
                                               .loss_seed             = static_cast<uint32_t>(channel_rng())});
    for (auto& flow : traffic) {
      flow.rx.capture.set_rx_handler([this, &flow](const byte_buffer& sdu, bool integrity_verified) {
        verify_sdu(flow, sdu, integrity_verified);
      });
    }

    const double max_loss = config.max_loss / 100.0;
    uint64_t     baseline = 0;
    for (unsigned quarter = 1; quarter <= 4; ++quarter) {
      const auto target = static_cast<uint32_t>((uint64_t{config.num_sdus} * quarter + 3) / 4);
      // Match the loss profile at both RSS samples and include a loss-free phase.
      run_phase(target, quarter == 2 ? 0.0 : max_loss, quarter == 3);
      fmt::print("{}% checkpoint: UL={}/{} DL={}/{} acknowledged, virtual time={} ms\n",
                 quarter * 25,
                 traffic[0].acknowledged,
                 config.num_sdus,
                 traffic[1].acknowledged,
                 config.num_sdus,
                 timers.now());
      if (quarter == 1 || quarter == 4) {
        const uint64_t rss = read_rss_kib();
        fmt::print("{}% RSS: {} KiB (growth limit {} KiB)\n", quarter * 25, rss, rss_tolerance_kib);
        if (quarter == 1) {
          baseline = rss;
        } else {
          require(rss <= baseline + rss_tolerance_kib,
                  "RSS grew from {} to {} KiB (limit {} KiB)",
                  baseline,
                  rss,
                  rss_tolerance_kib);
        }
      }
      std::fflush(stdout);
    }

    const auto quiescence = std::max({timer_duration{rlc_cfg.am.tx.t_poll_retx},
                                      timer_duration{rlc_cfg.am.rx.t_status_prohibit},
                                      timer_duration{rlc_cfg.am.rx.t_reassembly},
                                      timer_duration{to_underlying(bearer.discard_timer)},
                                      timer_duration{to_underlying(bearer.t_reordering)}});
    // Metrics timers are disabled for these bearers. Let protocol timers settle before stopping the entities.
    for (auto elapsed = 0ms; elapsed <= quiescence; ++elapsed) {
      tick(0.0, false);
    }
    require(!has_pending_pdus(), "Pending RLC PDUs after quiescence");
    require(timers.nof_running_timers() == 0, "{} timers still running before shutdown", timers.nof_running_timers());

    for (const auto& flow : traffic) {
      const auto dropped = loopback.link->dropped_pdus(flow.dir);
      if (max_loss > 0.0 && config.num_sdus >= 1000) {
        require(dropped > 0, "{} observed no RLC PDU drops with loss enabled", flow.name());
      }
      fmt::print("{}: {} SDUs verified, {} RLC PDUs passed, {} dropped\n",
                 flow.name(),
                 flow.received,
                 loopback.link->delivered_pdus(flow.dir),
                 dropped);
    }
    loopback.link.reset();
    require(loopback.stop_bearers(), "Failed to schedule bearer shutdown");
    drain_workers();
    // Apply timer stop requests while the bearers are still alive.
    timers.tick();
    drain_workers();
    require(timers.nof_running_timers() == 0, "{} timers still running", timers.nof_running_timers());
    require(loopback.workers_idle(), "Manual workers still have pending tasks");
    check_control_events();
    fmt::print("PASS seed={}: all UL and DL SDUs acknowledged and verified, zero running timers or pending tasks\n",
               config.seed);
  }

private:
  template <typename... Args>
  void require(bool condition, const char* message, const Args&... args) const
  {
    if (!condition) {
      std::fflush(stdout);
      fmt::print(stderr,
                 "FAIL seed={} at virtual time {} ms: {}\n",
                 config.seed,
                 timers.now(),
                 fmt::vformat(message, fmt::make_format_args(args...)));
      ocudulog::flush();
      std::exit(EXIT_FAILURE);
    }
  }

  void verify_sdu(direction_state& flow, const byte_buffer& sdu, bool integrity_verified) const
  {
    require(flow.received < flow.sent, "{} unexpected SDU at index {}", flow.name(), flow.received);
    require(integrity_verified, "{} missing integrity verification at SDU {}", flow.name(), flow.received);
    const auto expected = flow.expected.next(flow.received);
    require(sdu == expected,
            "{} payload mismatch at SDU {} (expected {} bytes, received {})",
            flow.name(),
            flow.received,
            expected.size(),
            sdu.length());
    ++flow.received;
  }

  void update_acknowledgements(direction_state& flow)
  {
    if (const auto sn = flow.tx.interconnect.last_delivered_pdcp_sn()) {
      const uint32_t delta = (*sn + 1 + sn_modulus - (flow.acknowledged % sn_modulus)) % sn_modulus;
      require(delta <= flow.sent - flow.acknowledged, "{} unexpected cumulative ACK for SN {}", flow.name(), *sn);
      if (delta != 0) {
        flow.acknowledged += delta;
        flow.last_ack_tick = timers.now();
      }
    }
  }

  void check_control_events() const
  {
    for (const auto& flow : traffic) {
      const auto& events = flow.tx.capture.control_events;
      require(events.empty(),
              "{}: {}",
              flow.dir == link_direction::ul ? "UE" : "gNB",
              events.empty() ? "" : control_event_name(events.front()));
      require(flow.tx.interconnect.discarded_pdcp_sns().empty(), "{} PDCP discard request", flow.name());
    }
  }

  void run_phase(uint32_t target, double loss_rate, bool randomize_loss)
  {
    for (auto& flow : traffic) {
      flow.last_ack_tick = timers.now();
    }
    while (traffic[0].acknowledged < target || traffic[1].acknowledged < target) {
      for (auto& flow : traffic) {
        // TS 38.322, Section 5.3.2. Pace against STATUS ACKs so outstanding retransmissions consume credit.
        while (flow.sent < target && flow.sent - flow.acknowledged < max_in_flight) {
          auto sdu = byte_buffer::create(flow.source.next(flow.sent++));
          require(sdu.has_value(), "{} SDU allocation failed at index {}", flow.name(), flow.sent - 1);
          flow.tx.pdcp->get_tx_upper_data_interface().handle_sdu(std::move(sdu.value()));
        }
      }
      tick(loss_rate, randomize_loss);
      for (auto& flow : traffic) {
        update_acknowledgements(flow);
        require(flow.acknowledged == target || timer_duration{timers.now() - flow.last_ack_tick} < stall_timeout,
                "{} stalled with {} sent, {} received, {} acknowledged, target {}",
                flow.name(),
                flow.sent,
                flow.received,
                flow.acknowledged,
                target);
      }
    }

    // Finish any STATUS or retransmission work and release recycled RLC buffers before sampling RSS.
    for (auto elapsed = 0ms; has_pending_pdus() && elapsed < stall_timeout; ++elapsed) {
      tick(loss_rate, randomize_loss);
    }
    require(!has_pending_pdus(), "Pending RLC PDUs after draining through SDU {}", target);
    for (const auto& flow : traffic) {
      require(flow.received == target, "{} received {} SDUs, expected {}", flow.name(), flow.received, target);
    }
    loopback.flush_recyclers();
    drain_workers();
    ocudulog::flush();
  }

  bool has_pending_pdus() const
  {
    return std::any_of(traffic.begin(), traffic.end(), [](const auto& flow) {
      return flow.tx.rlc->get_tx_lower_layer_interface()->get_buffer_state().pending_bytes > 0;
    });
  }

  void tick(double loss_rate, bool randomize_loss)
  {
    timers.tick();
    drain_workers();
    for (const auto& flow : traffic) {
      const double loss =
          randomize_loss ? std::uniform_real_distribution<double>(0.0, loss_rate)(channel_rng) : loss_rate;
      loopback.link->set_loss_rate(flow.dir, loss);
      loopback.link->pump_with_grant(
          flow.dir, std::uniform_int_distribution<unsigned>(min_grant_size, max_grant_size)(channel_rng));
      drain_workers();
    }
    check_control_events();
  }

  void drain_workers()
  {
    for (unsigned round = 0; round < 100'000; ++round) {
      bool ran_task = false;
      for (auto* worker : {&rt_worker, &ctrl_worker, &loopback.crypto_worker, &loopback.low_prio_worker}) {
        ran_task |= worker->try_run_next();
      }
      if (!ran_task) {
        return;
      }
    }
    require(loopback.workers_idle(), "Manual worker queues did not drain");
  }

  uint64_t read_rss_kib() const
  {
    // smaps_rollup sums resident pages across mappings at the checkpoint.
    std::ifstream smaps("/proc/self/smaps_rollup");
    for (std::string field; std::getline(smaps, field, ' ');) {
      if (field == "Rss:") {
        uint64_t kib = 0;
        require(static_cast<bool>(smaps >> kib) && kib > 0, "Invalid RSS in /proc/self/smaps_rollup");
        return kib;
      }
      smaps.ignore(std::numeric_limits<std::streamsize>::max(), '\n');
    }
    require(false, "Could not read RSS from /proc/self/smaps_rollup");
    return 0;
  }

  const stress_config&           config;
  std::mt19937                   channel_rng;
  manual_task_worker             rt_worker{1024, false, true};
  manual_task_worker             ctrl_worker{1024, false, true};
  timer_manager                  timers;
  ue_gnb_loopback                loopback{timers, rt_worker, ctrl_worker};
  std::array<direction_state, 2> traffic;
};

} // namespace

int main(int argc, char** argv)
{
  stress_config config;
  CLI::App      app{"Bidirectional UE/gNB loopback stress (UE-P0-13)"};
  app.add_option("--num-sdus", config.num_sdus, "SDUs per direction")
      ->check(CLI::Range(1U, pdcp_tx_default_max_count_notify))
      ->capture_default_str();
  app.add_option("--seed", config.seed, "Random seed")->capture_default_str();
  app.add_option("--max-loss", config.max_loss, "Maximum RLC PDU loss, in percent")
      ->check(CLI::Range(0U, max_supported_loss))
      ->capture_default_str();
  CLI11_PARSE(app, argc, argv);

  fmt::print("UE-P0-13 seed={} SDUs/direction={} PDU loss=0..{}% grants={}..{} B DRB1 AM/PDCP SN=12 NEA2/NIA2\n",
             config.seed,
             config.num_sdus,
             config.max_loss,
             min_grant_size,
             max_grant_size);
  std::fflush(stdout);
  ocudulog::init();
  for (const char* name : {"PDCP", "RLC", "SEC", "ALL"}) {
    ocudulog::fetch_basic_logger(name).set_level(ocudulog::basic_levels::warning);
  }

  loopback_stress(config).run();
  ocudulog::flush();
  return EXIT_SUCCESS;
}
