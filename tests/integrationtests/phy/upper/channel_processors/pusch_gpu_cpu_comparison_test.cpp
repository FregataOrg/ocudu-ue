// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

/// \file
/// \brief GPU vs CPU PUSCH Metrics Comparison Test
///
/// This test performs realistic end-to-end PUSCH processing through both CPU and GPU paths
/// and compares the reported metrics (SINR, BLER, EVM, decoder iterations).
///
/// Signal flow:
/// [Random TB Data] -> [PDSCH Encoder] -> [TX Grid with DMRS]
///                                              |
///                                    [Channel Emulator (AWGN)]
///                                              |
///                                       [RX Grid (noisy)]
///                                        |             |
///                                 [CPU PUSCH]   [GPU PUSCH]
///                                        |             |
///                                [CPU Metrics] [GPU Metrics]
///                                        |             |
///                                      [COMPARE & REPORT]

#include "pusch_decoder_buffer_test_doubles.h"
#include "pxsch_bler_test_channel_emulator.h"
#include "short_block_encoder_impl.h"
#include "pxsch_bler_test_factories.h"
#include "ocudu/ocuduvec/bit.h"
#include "ocudu/phy/support/resource_grid.h"
#include "ocudu/phy/upper/channel_coding/channel_coding_factories.h"
#include "ocudu/phy/upper/channel_modulation/channel_modulation_factories.h"
#include "ocudu/phy/upper/channel_processors/pdsch/factories.h"
#include "ocudu/phy/upper/channel_processors/pusch/factories.h"
#include "ocudu/phy/upper/channel_processors/pusch/pusch_codeword_buffer.h"
#include "ocudu/phy/upper/channel_processors/pusch/ulsch_demultiplex.h"
#include "ocudu/phy/upper/sequence_generators/sequence_generator_factories.h"
#include "ocudu/ran/pusch/ulsch_info.h"
#include "ocudu/phy/support/support_factories.h"
#include "ocudu/phy/upper/channel_processors/pusch/pusch_decoder_result.h"
#include "ocudu/phy/upper/channel_processors/pusch/pusch_processor_result_notifier.h"
#include "ocudu/phy/upper/rx_buffer_pool.h"
#include "ocudu/phy/upper/unique_rx_buffer.h"
#include "ocudu/ran/precoding/precoding_codebooks.h"
#include "ocudu/ran/pusch/pusch_mcs.h"
#include "ocudu/ran/resource_allocation/rb_interval.h"
#include "ocudu/ran/sch/sch_dmrs_power.h"
#include "ocudu/ran/sch/sch_mcs.h"
#include "ocudu/ran/sch/sch_segmentation.h"
#include "ocudu/ran/sch/tbs_calculator.h"
#include "ocudu/support/executors/task_worker_pool.h"
#include "ocudu/support/math/stats.h"
#include <condition_variable>
#include <getopt.h>
#include <mutex>
#include <random>
#include <thread>

using namespace ocudu;

// Default test parameters
static subcarrier_spacing scs                         = subcarrier_spacing::kHz30;
static constexpr uint16_t           rnti                        = 0x1234;
static constexpr unsigned           bwp_start_rb                = 0;
static constexpr unsigned           nof_ofdm_symbols            = 14;
static const symbol_slot_mask       dmrs_symbols_mask           = {0, 0, 1, 0, 0, 0, 0, 0, 0, 0, 0, 1, 0, 0};
static constexpr unsigned           nof_ldpc_iterations         = 10;
static constexpr dmrs_config_type   dmrs                        = dmrs_config_type::type1;
static unsigned                     nof_cdm_groups_without_data = 2;
static constexpr cyclic_prefix      cy_prefix                   = cyclic_prefix::NORMAL;
static constexpr unsigned           rv                          = 0;
static unsigned           n_id                        = 0;
static unsigned           scrambling_id               = 0;
static constexpr bool               n_scid                      = false;
static constexpr bool               use_early_stop              = true;

// Configurable test parameters
static unsigned              max_nof_threads = std::min(8U, std::thread::hardware_concurrency());
static unsigned              nof_repetitions = 100;
static bool live_cfo_regression = false;
static bool sync_sinr_regression = false;
static bool                  channel_estimator_sinr = false;
static std::string           delay_profile          = "single-tap";
static bool                  empty_grid             = false;
static port_channel_estimator_fd_smoothing_strategy fd_smoothing_strategy =
    port_channel_estimator_fd_smoothing_strategy::filter;
// Process exit code that CTest reports as a skipped test (SKIP_RETURN_CODE).
static constexpr int skip_return_code = 77;
// Maximum difference between the mean GPU and CPU channel-estimator SINR, in dB.
static constexpr float       max_estimator_sinr_delta_dB = 0.5F;
static std::vector<unsigned> prb_allocations = {3, 4, 5, 6};
static std::vector<float>    sinr_values_dB  = {5.0F, 10.0F, 15.0F, 20.0F, 25.0F, 30.0F};
static std::vector<unsigned> rx_port_counts  = {1, 2};
static unsigned              nof_layers      = 1;
static pusch_mcs_table       mcs_table       = pusch_mcs_table::qam64;
static sch_mcs_index         mcs_index       = 0; // QPSK for reliable decoding
// UCI multiplexed on the PUSCH: number of HARQ-ACK and CSI Part 1 bits, each 0 or 3 to 11 (short block code).
static unsigned nof_harq_ack_bits  = 0;
static unsigned nof_csi_part1_bits = 0;
// UCI on PUSCH parameters, TS38.213 Tables 9.3-1 and 9.3-2 and TS38.331 UCI-OnPUSCH.
static constexpr float uci_alpha_scaling         = 1.0F;
static constexpr float uci_beta_offset_harq_ack  = 8.0F;
static constexpr float uci_beta_offset_csi_part1 = 6.25F;

static bool uci_on_pusch() { return (nof_harq_ack_bits != 0) || (nof_csi_part1_bits != 0); }

namespace {

/// Structure to hold comparison results for a single configuration.
struct comparison_results {
  unsigned nof_prb;
  float    target_sinr_dB;
  unsigned nof_rx_ports;

  sample_statistics<float> cpu_sinr_stats;
  sample_statistics<float> gpu_sinr_stats;
  sample_statistics<float> cpu_evm_stats;
  sample_statistics<float> gpu_evm_stats;
  sample_statistics<float> cpu_ta_stats_us;
  sample_statistics<float> gpu_ta_stats_us;

  unsigned cpu_crc_errors      = 0;
  unsigned gpu_crc_errors      = 0;
  unsigned cpu_data_errors     = 0;
  unsigned gpu_data_errors     = 0;
  unsigned total_transmissions = 0;

  sample_statistics<float> cpu_iterations_stats;
  sample_statistics<float> gpu_iterations_stats;

  sample_statistics<float> cpu_epre_stats;
  sample_statistics<float> gpu_epre_stats;

  // Track decode agreement
  unsigned decode_agreement = 0; // Both paths agree on CRC result

  // UCI fields that were not valid or whose payload differs from the transmitted one.
  unsigned cpu_harq_ack_errors  = 0;
  unsigned gpu_harq_ack_errors  = 0;
  unsigned cpu_csi_part1_errors = 0;
  unsigned gpu_csi_part1_errors = 0;
};

/// \brief Transmitter of UCI multiplexed on the PUSCH.
///
/// The PDSCH processor of the test writes the DM-RS and the data REs, which carry the UL-SCH alone. This transmitter
/// rewrites the data REs with a codeword that also carries HARQ-ACK and CSI Part 1. It takes the position of every
/// codeword bit from the host UL-SCH demultiplexer, so the GPU path is compared with the reference multiplexing of
/// TS38.212 Section 6.2.7 rather than with another implementation of it.
class pusch_uci_transmitter
{
public:
  pusch_uci_transmitter(const ulsch_demultiplex::configuration& demux_config_,
                        const ulsch_information&                info,
                        unsigned                                nof_codeword_bits) :
    demux_config(demux_config_),
    nof_ul_sch_bits(info.nof_ul_sch_bits.value()),
    codeword(nof_codeword_bits),
    packed_codeword(nof_codeword_bits),
    symbols(nof_codeword_bits / get_bits_per_symbol(demux_config.modulation))
  {
    report_error_if_not(info.nof_harq_ack_rvd.value() == 0, "Reserved HARQ-ACK bits are not supported");
    sch_positions.resize(nof_ul_sch_bits);
    harq_ack_positions.resize(info.nof_harq_ack_bits.value());
    csi_part1_positions.resize(info.nof_csi_part1_bits.value());
    report_error_if_not(sch_positions.size() + harq_ack_positions.size() + csi_part1_positions.size() ==
                            nof_codeword_bits,
                        "UL-SCH {} + HARQ-ACK {} + CSI Part 1 {} bits do not fill the {}-bit codeword",
                        sch_positions.size(),
                        harq_ack_positions.size(),
                        csi_part1_positions.size(),
                        nof_codeword_bits);
    learn_positions();

    std::shared_ptr<crc_calculator_factory> crc_factory = create_crc_calculator_factory_sw("auto");
    pdsch_encoder_factory_sw_configuration  encoder_config;
    encoder_config.encoder_factory      = create_ldpc_encoder_factory_sw("auto");
    encoder_config.rate_matcher_factory = create_ldpc_rate_matcher_factory_sw();
    encoder_config.segmenter_factory    = create_ldpc_segmenter_tx_factory_sw(crc_factory);
    sch_encoder                         = create_pdsch_encoder_factory_sw(encoder_config)->create();
    scrambler                           = create_pseudo_random_generator_sw_factory()->create();
    modulator                           = create_modulation_mapper_factory()->create();
    report_fatal_error_if_not(sch_encoder && scrambler && modulator, "Failed to create the UCI transmitter.");
  }

  /// Writes the data REs of \c grid with the transport block and the UCI payloads multiplexed on the PUSCH.
  void transmit(resource_grid_writer&         grid,
                span<const uint8_t>           transport_block,
                span<const uint8_t>           harq_ack,
                span<const uint8_t>           csi_part1,
                const pusch_processor::pdu_t& pdu,
                unsigned                      start_rb,
                ldpc_base_graph_type          base_graph,
                unsigned                      Nref)
  {
    unsigned bits_per_symbol = get_bits_per_symbol(demux_config.modulation);

    std::vector<uint8_t> sch_bits(nof_ul_sch_bits);
    sch_encoder->encode(sch_bits,
                        transport_block,
                        {.base_graph     = base_graph,
                         .rv             = rv,
                         .mod            = demux_config.modulation,
                         .Nref           = Nref,
                         .nof_layers     = demux_config.nof_layers,
                         .nof_ch_symbols = nof_ul_sch_bits / bits_per_symbol});
    place(sch_bits, sch_positions);

    if (!harq_ack.empty()) {
      std::vector<uint8_t> harq_ack_bits(harq_ack_positions.size());
      short_block_encoder.encode(harq_ack_bits, harq_ack, demux_config.modulation);
      place(harq_ack_bits, harq_ack_positions);
    }
    if (!csi_part1.empty()) {
      std::vector<uint8_t> csi_part1_bits(csi_part1_positions.size());
      short_block_encoder.encode(csi_part1_bits, csi_part1, demux_config.modulation);
      place(csi_part1_bits, csi_part1_positions);
    }

    // Scrambling, TS38.211 Section 6.3.1.1. No placeholder bits: every UCI field has at least 3 bits.
    scrambler->init((static_cast<unsigned>(pdu.rnti) << 15U) + pdu.n_id);
    scrambler->apply_xor(codeword, codeword);
    ocuduvec::bit_pack(packed_codeword, codeword);
    modulator->modulate(symbols, packed_codeword, demux_config.modulation);

    // Layer mapping and frequency-first mapping onto the data REs, TS38.211 Sections 6.3.1.3 and 6.3.1.6.
    unsigned          nof_layers = demux_config.nof_layers;
    unsigned          nof_subc   = demux_config.nof_prb * NOF_SUBCARRIERS_PER_RB;
    std::vector<cf_t> layer_symbols(nof_subc);
    unsigned          re_offset = 0;
    for (unsigned l = pdu.start_symbol_index, l_end = l + pdu.nof_symbols; l != l_end; ++l) {
      if (pdu.dmrs_symbol_mask.test(l)) {
        continue;
      }
      for (unsigned layer = 0; layer != nof_layers; ++layer) {
        for (unsigned k = 0; k != nof_subc; ++k) {
          layer_symbols[k] = symbols[(re_offset + k) * nof_layers + layer];
        }
        grid.put(layer, l, start_rb * NOF_SUBCARRIERS_PER_RB, layer_symbols);
      }
      re_offset += nof_subc;
    }
    report_error_if_not(re_offset * nof_layers == symbols.size(), "Mapped {} of {} symbols", re_offset, symbols.size());
  }

private:
  /// \brief Learns where the host demultiplexer takes each UL-SCH, HARQ-ACK and CSI Part 1 bit from.
  ///
  /// Every pass feeds the codeword position of each soft bit as one base-100 digit, as an LLR from 1 to 100, and reads
  /// the digit back from the field the demultiplexer routed it to.
  void learn_positions()
  {
    std::unique_ptr<ulsch_demultiplex> demux = create_ulsch_demultiplex_factory_sw()->create();
    report_fatal_error_if_not(demux, "Failed to create the UL-SCH demultiplexer.");

    std::vector<log_likelihood_ratio> llrs(codeword.size());
    dynamic_bit_buffer                scrambling_seq(codeword.size());
    scrambling_seq.zero();

    std::fill(sch_positions.begin(), sch_positions.end(), 0);
    std::fill(harq_ack_positions.begin(), harq_ack_positions.end(), 0);
    std::fill(csi_part1_positions.begin(), csi_part1_positions.end(), 0);

    static constexpr unsigned base = 100;
    for (unsigned weight = 1; weight < codeword.size(); weight *= base) {
      for (unsigned i = 0, i_end = llrs.size(); i != i_end; ++i) {
        llrs[i] = log_likelihood_ratio(static_cast<int>((i / weight) % base) + 1);
      }

      pusch_decoder_buffer_spy sch;
      pusch_decoder_buffer_spy harq_ack;
      pusch_decoder_buffer_spy csi_part1;
      pusch_codeword_buffer&   input = demux->demultiplex(sch, harq_ack, csi_part1, demux_config);
      input.on_new_block(llrs, scrambling_seq);
      input.on_end_codeword();

      accumulate(sch_positions, sch.get_data(), weight, "UL-SCH");
      accumulate(harq_ack_positions, harq_ack.get_data(), weight, "HARQ-ACK");
      accumulate(csi_part1_positions, csi_part1.get_data(), weight, "CSI Part 1");
    }

    // Every codeword bit must belong to exactly one field.
    std::vector<uint8_t> used(codeword.size(), 0);
    for (const auto* positions : {&sch_positions, &harq_ack_positions, &csi_part1_positions}) {
      for (unsigned position : *positions) {
        report_error_if_not(position < used.size() && used[position] == 0, "Codeword bit {} mapped twice", position);
        used[position] = 1;
      }
    }
  }

  static void accumulate(std::vector<unsigned>&           positions,
                         span<const log_likelihood_ratio> digits,
                         unsigned                         weight,
                         std::string_view                 field)
  {
    report_error_if_not(digits.size() == positions.size(),
                        "The demultiplexer routed {} {} bits, expected {}",
                        digits.size(),
                        field,
                        positions.size());
    for (unsigned i = 0, i_end = positions.size(); i != i_end; ++i) {
      positions[i] += static_cast<unsigned>(digits[i].to_value_type() - 1) * weight;
    }
  }

  void place(span<const uint8_t> bits, span<const unsigned> positions)
  {
    for (unsigned i = 0, i_end = bits.size(); i != i_end; ++i) {
      codeword[positions[i]] = bits[i];
    }
  }

  ulsch_demultiplex::configuration         demux_config;
  unsigned                                 nof_ul_sch_bits;
  std::vector<unsigned>                    sch_positions;
  std::vector<unsigned>                    harq_ack_positions;
  std::vector<unsigned>                    csi_part1_positions;
  std::vector<uint8_t>                     codeword;
  dynamic_bit_buffer                       packed_codeword;
  std::vector<cf_t>                        symbols;
  std::unique_ptr<pdsch_encoder>           sch_encoder;
  short_block_encoder_impl                 short_block_encoder;
  std::unique_ptr<pseudo_random_generator> scrambler;
  std::unique_ptr<modulation_mapper>       modulator;
};

/// Counts a UCI field that is not valid or whose payload differs from the transmitted bits.
static bool uci_field_error(const pusch_uci_field& field, span<const uint8_t> transmitted)
{
  if (transmitted.empty()) {
    return false;
  }
  if ((field.status != uci_status::valid) || (field.payload.size() != transmitted.size())) {
    return true;
  }
  for (unsigned i = 0, i_end = transmitted.size(); i != i_end; ++i) {
    if (field.payload.test(i) != (transmitted[i] != 0)) {
      return true;
    }
  }
  return false;
}

class pusch_gpu_cpu_comparison_test
{
public:
  pusch_gpu_cpu_comparison_test() { ocudulog::init(); }

  void run()
  {
    report_error_if_not(!sync_sinr_regression || live_cfo_regression, "-H requires -L");
    print_header();

    // Run tests for each configuration
    for (unsigned nof_rx_ports : rx_port_counts) {
      for (unsigned nof_prb : prb_allocations) {
        fmt::print("\n--- PRB={}, Rx Ports={} ---\n", nof_prb, nof_rx_ports);

        for (float sinr_dB : sinr_values_dB) {
          comparison_results results = run_comparison(nof_prb, sinr_dB, nof_rx_ports);
          all_results.push_back(results);
          print_results(results);
        }
      }
    }

    print_summary();
    if (live_cfo_regression) {
      report_error_if_not(!all_results.empty(), "CFO regression has no results");
      for (const auto& r : all_results) {
        report_error_if_not(r.total_transmissions == nof_repetitions && r.cpu_crc_errors == 0 &&
                            r.gpu_crc_errors == 0 && r.cpu_data_errors == 0 && r.gpu_data_errors == 0,
                            "CFO regression CRC or payload mismatch");
      }
      if (sync_sinr_regression) {
        for (const auto& r : all_results) {
          report_error_if_not(r.cpu_sinr_stats.get_nof_observations() == nof_repetitions &&
                              r.gpu_sinr_stats.get_nof_observations() == nof_repetitions &&
                              std::abs(r.gpu_sinr_stats.get_mean() - r.cpu_sinr_stats.get_mean()) <= 0.5F,
                              "Synchronous GPU post-equalization SINR disagrees with CPU");
        }
        fmt::print("Synchronous SINR regression: PASS (GPU demodulation, host-visible decode)\n");
      }
      fmt::print("CFO interpolation regression: PASS (CPU/GPU CRC and payload parity)\n");
    }
    if (empty_grid) {
      if (gpu_unavailable) {
        fmt::print("Empty-grid regression: SKIP (GPU PUSCH processor not available)\n");
        std::exit(skip_return_code);
      }
      report_error_if_not(!all_results.empty(), "Empty-grid regression has no results");
      for (const auto& r : all_results) {
        report_error_if_not(r.gpu_sinr_stats.get_nof_observations() == 0,
                            "GPU reported a SINR of {:.1f} dB for a slot in which nothing was received",
                            r.gpu_sinr_stats.get_mean());
        report_error_if_not(r.gpu_crc_errors == r.total_transmissions,
                            "GPU reported {} of {} transport blocks as decoded although nothing was received",
                            r.total_transmissions - r.gpu_crc_errors,
                            r.total_transmissions);
      }
      fmt::print("Empty-grid regression: PASS (GPU reports no SINR and no decoded transport block)\n");
    }
    if (channel_estimator_sinr) {
      if (gpu_unavailable) {
        fmt::print("Channel-estimator SINR regression: SKIP (GPU PUSCH processor not available)\n");
        std::exit(skip_return_code);
      }
      report_error_if_not(!all_results.empty(), "Channel-estimator SINR regression has no results");
      for (const auto& r : all_results) {
        report_error_if_not(r.cpu_sinr_stats.get_nof_observations() == nof_repetitions &&
                                r.gpu_sinr_stats.get_nof_observations() == nof_repetitions,
                            "Channel-estimator SINR missing at {} dB: CPU {} and GPU {} of {} observations",
                            r.target_sinr_dB,
                            r.cpu_sinr_stats.get_nof_observations(),
                            r.gpu_sinr_stats.get_nof_observations(),
                            nof_repetitions);
        float delta_dB = r.gpu_sinr_stats.get_mean() - r.cpu_sinr_stats.get_mean();
        report_error_if_not(std::abs(delta_dB) <= max_estimator_sinr_delta_dB,
                            "GPU channel-estimator SINR differs from CPU by {:+.2f} dB at {} dB",
                            delta_dB,
                            r.target_sinr_dB);
      }
      fmt::print("Channel-estimator SINR regression: PASS (GPU within {} dB of CPU)\n", max_estimator_sinr_delta_dB);
    }
    if (uci_on_pusch()) {
      if (gpu_unavailable) {
        fmt::print("UCI on PUSCH regression: SKIP (GPU PUSCH processor not available)\n");
        std::exit(skip_return_code);
      }
      report_error_if_not(!all_results.empty(), "UCI on PUSCH regression has no results");
      for (const auto& r : all_results) {
        // The CPU path must decode, or the transmitter is wrong.
        report_error_if_not(r.cpu_crc_errors < r.total_transmissions && r.cpu_harq_ack_errors < r.total_transmissions &&
                                r.cpu_csi_part1_errors < r.total_transmissions,
                            "The CPU path decoded no transmission at {} dB: check the UCI transmitter",
                            r.target_sinr_dB);
        unsigned allowance = std::max(1U, r.total_transmissions / 20);
        report_error_if_not(r.gpu_crc_errors <= r.cpu_crc_errors + allowance,
                            "GPU UL-SCH with UCI failed {} of {} transport blocks, CPU {}, at {} PRB, {} Rx ports, {} dB",
                            r.gpu_crc_errors,
                            r.total_transmissions,
                            r.cpu_crc_errors,
                            r.nof_prb,
                            r.nof_rx_ports,
                            r.target_sinr_dB);
        report_error_if_not(r.gpu_harq_ack_errors <= r.cpu_harq_ack_errors + allowance,
                            "GPU HARQ-ACK on PUSCH wrong in {} of {}, CPU {}, at {} PRB, {} Rx ports, {} dB",
                            r.gpu_harq_ack_errors,
                            r.total_transmissions,
                            r.cpu_harq_ack_errors,
                            r.nof_prb,
                            r.nof_rx_ports,
                            r.target_sinr_dB);
        report_error_if_not(r.gpu_csi_part1_errors <= r.cpu_csi_part1_errors + allowance,
                            "GPU CSI Part 1 on PUSCH wrong in {} of {}, CPU {}, at {} PRB, {} Rx ports, {} dB",
                            r.gpu_csi_part1_errors,
                            r.total_transmissions,
                            r.cpu_csi_part1_errors,
                            r.nof_prb,
                            r.nof_rx_ports,
                            r.target_sinr_dB);
      }
      fmt::print("UCI on PUSCH regression: PASS ({} HARQ-ACK and {} CSI Part 1 bits)\n",
                 nof_harq_ack_bits,
                 nof_csi_part1_bits);
    }
  }

private:
  std::shared_ptr<resource_grid_factory> create_grid_factory()
  {
    std::shared_ptr<channel_precoder_factory> precod_factory = create_channel_precoder_factory("auto");
    report_fatal_error_if_not(precod_factory, "Failed to create channel precoding factory.");
    return create_resource_grid_factory();
  }

  /// Implements a PDSCH processor notifier adaptor for synchronization.
  class pdsch_processor_notifier_adaptor : public pdsch_processor_notifier
  {
  public:
    void on_finish_processing() override { completed = true; }

    void wait_for_completion()
    {
      while (!completed.load()) {
        std::this_thread::sleep_for(std::chrono::microseconds(10));
      }
    }

  private:
    std::atomic<bool> completed = {false};
  };

  /// Implements a PUSCH processor notifier adaptor for synchronizing decoder results.
  class pusch_processor_notifier_adaptor : public pusch_processor_result_notifier
  {
  public:
    void on_uci(const pusch_processor_result_control& uci_) override
    {
      std::unique_lock<std::mutex> lock(mutex);
      uci = uci_;
    }

    void on_sch(const pusch_processor_result_data& sch_) override
    {
      std::unique_lock<std::mutex> lock(mutex);
      completed = true;
      sch       = sch_;
      cvar.notify_all();
    }

    const pusch_processor_result_data& wait_for_completion()
    {
      std::unique_lock<std::mutex> lock(mutex);
      while (!completed) {
        cvar.wait(lock);
      }
      return sch;
    }

    void reset()
    {
      std::unique_lock<std::mutex> lock(mutex);
      completed = false;
    }

    bool                           completed = false;
    pusch_processor_result_control uci;
    pusch_processor_result_data    sch;
    std::mutex                     mutex;
    std::condition_variable        cvar;
  };

  static channel_state_information::sinr_type get_sinr_calc_method()
  {
    return channel_estimator_sinr ? channel_state_information::sinr_type::channel_estimator
                                  : channel_state_information::sinr_type::post_equalization;
  }

  comparison_results run_comparison(unsigned nof_prb, float sinr_dB, unsigned nof_rx_ports)
  {
    comparison_results results;
    results.nof_prb        = nof_prb;
    results.target_sinr_dB = sinr_dB;
    results.nof_rx_ports   = nof_rx_ports;

    // Prepare executors
    auto worker_pool =
        std::make_unique<task_worker_pool<concurrent_queue_policy::locking_mpmc>>("thread", max_nof_threads, 1024);
    auto executor = std::make_unique<task_worker_pool_executor<concurrent_queue_policy::locking_mpmc>>(*worker_pool);

    // Prepare logging
    ocudulog::fetch_basic_logger("ALL").set_level(ocudulog::basic_levels::warning);

    // Compute modulation and code scheme (QPSK for reliable decoding)
    sch_mcs_description mcs_descr = pusch_mcs_get_config(mcs_table, mcs_index, false, false);

    // Frequency allocation
    unsigned start_rb = live_cfo_regression ? 8 : bwp_start_rb;
    prb_interval freq_allocation = {start_rb, start_rb + nof_prb};

    // Calculate transport block size
    tbs_calculator_configuration tbs_config = {};
    tbs_config.mcs_descr                    = mcs_descr;
    tbs_config.n_prb                        = freq_allocation.length();
    tbs_config.nof_layers                   = nof_layers;
    tbs_config.nof_symb_sh                  = nof_ofdm_symbols;
    tbs_config.nof_dmrs_prb = get_nof_re_per_prb(dmrs) * dmrs_symbols_mask.count() * nof_cdm_groups_without_data;
    unsigned tbs            = tbs_calculator_calculate(tbs_config).to_bits().value();

    // Select LDPC base graph
    ldpc_base_graph_type ldpc_base_graph =
        get_ldpc_base_graph(mcs_descr.get_normalised_target_code_rate(), units::bits(tbs));

    // Generate frequency allocation
    rb_allocation freq_alloc =
        rb_allocation::make_type1(freq_allocation.start(), freq_allocation.length(), std::nullopt);

    // Create PDSCH processor factory (for TX)
    std::shared_ptr<pdsch_processor_factory> pdsch_proc_factory =
        create_sw_pdsch_processor_factory(*executor, max_nof_threads + 1, "", "auto");
    report_fatal_error_if_not(pdsch_proc_factory, "Failed to create PDSCH processor factory.");

    // Create CPU PUSCH processor factory
    std::shared_ptr<pusch_processor_factory> cpu_pusch_proc_factory = create_sw_pusch_processor_factory(
        *executor,
        max_nof_threads + 1,
        nof_ldpc_iterations,
        use_early_stop,
        "auto",
        live_cfo_regression ? port_channel_estimator_td_interpolation_strategy::interpolate
                            : port_channel_estimator_td_interpolation_strategy::average,
        live_cfo_regression ? channel_equalizer_algorithm_type::mmse : channel_equalizer_algorithm_type::zf,
        get_sinr_calc_method(),
        fd_smoothing_strategy);
    report_fatal_error_if_not(cpu_pusch_proc_factory, "Failed to create CPU PUSCH processor factory.");

    // Create GPU PUSCH processor factory
    std::shared_ptr<pusch_processor_factory> gpu_pusch_proc_factory = create_sw_pusch_processor_factory(
        *executor,
        max_nof_threads + 1,
        nof_ldpc_iterations,
        use_early_stop,
        sync_sinr_regression ? "gpu-demod" : "gpu",
        live_cfo_regression ? port_channel_estimator_td_interpolation_strategy::interpolate
                            : port_channel_estimator_td_interpolation_strategy::average,
        live_cfo_regression ? channel_equalizer_algorithm_type::mmse : channel_equalizer_algorithm_type::zf,
        get_sinr_calc_method(),
        fd_smoothing_strategy);
    if (!gpu_pusch_proc_factory) {
      fmt::print("  [SKIP] GPU PUSCH processor not available\n");
      gpu_unavailable = true;
      worker_pool->stop();
      return results;
    }

    // Create resource grid factory
    std::shared_ptr<resource_grid_factory> grid_factory = create_grid_factory();
    report_fatal_error_if_not(grid_factory, "Failed to create resource grid factory.");

    // Create processors
    std::unique_ptr<pdsch_processor> transmitter = pdsch_proc_factory->create();
    report_fatal_error_if_not(transmitter, "Failed to create PDSCH processor.");

    std::unique_ptr<pusch_processor> cpu_receiver = cpu_pusch_proc_factory->create();
    report_fatal_error_if_not(cpu_receiver, "Failed to create CPU PUSCH processor.");

    std::unique_ptr<pusch_processor> gpu_receiver = gpu_pusch_proc_factory->create();
    report_fatal_error_if_not(gpu_receiver, "Failed to create GPU PUSCH processor.");

    // Create resource grids
    std::unique_ptr<resource_grid> tx_grid = grid_factory->create(nof_layers, MAX_NSYMB_PER_SLOT, MAX_NOF_SUBCARRIERS);
    std::unique_ptr<resource_grid> rx_grid =
        grid_factory->create(nof_rx_ports, MAX_NSYMB_PER_SLOT, MAX_NOF_SUBCARRIERS);

    // Calculate number of codeblocks
    unsigned nof_codeblocks = compute_nof_codeblocks(units::bits(tbs), ldpc_base_graph);

    // Prepare receive soft buffer pools (separate for CPU and GPU)
    rx_buffer_pool_config buffer_pool_config;
    buffer_pool_config.max_codeblock_size   = ldpc::MAX_CODEBLOCK_SIZE;
    buffer_pool_config.nof_buffers          = 2;
    buffer_pool_config.nof_codeblocks       = nof_codeblocks;
    buffer_pool_config.expire_timeout_slots = 10;
    buffer_pool_config.external_soft_bits   = false;

    std::unique_ptr<rx_buffer_pool_controller> cpu_buffer_pool = create_rx_buffer_pool(buffer_pool_config);
    report_error_if_not(cpu_buffer_pool, "Failed to create CPU buffer pool.");

    std::unique_ptr<rx_buffer_pool_controller> gpu_buffer_pool = create_rx_buffer_pool(buffer_pool_config);
    report_error_if_not(gpu_buffer_pool, "Failed to create GPU buffer pool.");

    // Prepare PDSCH processor configuration
    pdsch_processor::pdu_t pdsch_config;
    pdsch_config.context                     = std::nullopt;
    pdsch_config.slot                        = slot_point(to_numerology_value(scs), 0);
    pdsch_config.rnti                        = to_rnti(rnti);
    pdsch_config.bwp_size_rb                 = live_cfo_regression ? 106 : nof_prb;
    pdsch_config.bwp_start_rb                = bwp_start_rb;
    pdsch_config.cp                          = cy_prefix;
    pdsch_config.n_id                        = n_id;
    pdsch_config.ref_point                   = pdsch_processor::pdu_t::PRB0;
    pdsch_config.dmrs_symbol_mask            = dmrs_symbols_mask;
    pdsch_config.dmrs                        = dmrs;
    pdsch_config.scrambling_id               = scrambling_id;
    pdsch_config.n_scid                      = n_scid;
    pdsch_config.nof_cdm_groups_without_data = nof_cdm_groups_without_data;
    pdsch_config.freq_alloc                  = freq_alloc;
    pdsch_config.start_symbol_index          = 0;
    pdsch_config.nof_symbols                 = nof_ofdm_symbols;
    pdsch_config.tbs_lbrm                    = tbs_lbrm_default;
    pdsch_config.reserved                    = {};
    pdsch_config.ratio_pdsch_data_to_sss_dB  = 0.0F;
    pdsch_config.ratio_pdsch_dmrs_to_sss_dB  = get_sch_to_dmrs_ratio_dB(nof_cdm_groups_without_data);
    pdsch_config.precoding                   = precoding_configuration::make_wideband(make_identity(nof_layers));
    pdsch_config.codewords.emplace_back(
        pdsch_processor::codeword_description{mcs_descr.modulation, rv, ldpc_base_graph});

    static_vector<uint8_t, MAX_PORTS> rx_ports(nof_rx_ports);
    std::iota(rx_ports.begin(), rx_ports.end(), 0U);

    // Prepare PUSCH processor configuration
    pusch_processor::pdu_t pusch_config;
    pusch_config.slot               = slot_point(to_numerology_value(scs), 0);
    pusch_config.rnti               = to_rnti(rnti);
    pusch_config.bwp_size_rb        = live_cfo_regression ? 106 : nof_prb;
    pusch_config.bwp_start_rb       = bwp_start_rb;
    pusch_config.cp                 = cy_prefix;
    pusch_config.mcs_descr          = mcs_descr;
    pusch_config.codeword           = {rv, ldpc_base_graph, true};
    pusch_config.uci                = {};
    pusch_config.n_id               = n_id;
    pusch_config.nof_tx_layers      = nof_layers;
    pusch_config.rx_ports           = rx_ports;
    pusch_config.dmrs_symbol_mask   = dmrs_symbols_mask;
    pusch_config.dmrs               = pusch_processor::dmrs_configuration{.dmrs                        = dmrs,
                                                                          .scrambling_id               = scrambling_id,
                                                                          .n_scid                      = n_scid,
                                                                          .nof_cdm_groups_without_data = nof_cdm_groups_without_data};
    pusch_config.freq_alloc         = freq_alloc;
    pusch_config.start_symbol_index = 0;
    pusch_config.nof_symbols        = nof_ofdm_symbols;
    pusch_config.tbs_lbrm           = tbs_lbrm_default;
    pusch_config.dc_position        = {};

    // UCI multiplexed on the PUSCH: both receivers demultiplex it, and the transmitter rewrites the data REs.
    std::unique_ptr<pusch_uci_transmitter> uci_transmitter;
    std::vector<uint8_t>                   tx_harq_ack(nof_harq_ack_bits);
    std::vector<uint8_t>                   tx_csi_part1(nof_csi_part1_bits);
    if (uci_on_pusch()) {
      pusch_config.uci.nof_harq_ack          = nof_harq_ack_bits;
      pusch_config.uci.nof_csi_part1         = nof_csi_part1_bits;
      pusch_config.uci.alpha_scaling         = uci_alpha_scaling;
      pusch_config.uci.beta_offset_harq_ack  = uci_beta_offset_harq_ack;
      pusch_config.uci.beta_offset_csi_part1 = uci_beta_offset_csi_part1;
      pusch_config.uci.beta_offset_csi_part2 = uci_beta_offset_csi_part1;

      ulsch_configuration ulsch_config         = {};
      ulsch_config.tbs                         = units::bits(tbs);
      ulsch_config.mcs_descr                   = mcs_descr;
      ulsch_config.nof_harq_ack_bits           = units::bits(nof_harq_ack_bits);
      ulsch_config.nof_csi_part1_bits          = units::bits(nof_csi_part1_bits);
      ulsch_config.nof_csi_part2_bits          = units::bits(0);
      ulsch_config.alpha_scaling               = uci_alpha_scaling;
      ulsch_config.beta_offset_harq_ack        = uci_beta_offset_harq_ack;
      ulsch_config.beta_offset_csi_part1       = uci_beta_offset_csi_part1;
      ulsch_config.beta_offset_csi_part2       = uci_beta_offset_csi_part1;
      ulsch_config.nof_rb                      = freq_allocation.length();
      ulsch_config.start_symbol_index          = 0;
      ulsch_config.nof_symbols                 = nof_ofdm_symbols;
      ulsch_config.dmrs_type                   = dmrs;
      ulsch_config.dmrs_symbol_mask            = dmrs_symbols_mask;
      ulsch_config.nof_cdm_groups_without_data = nof_cdm_groups_without_data;
      ulsch_config.nof_layers                  = nof_layers;
      ulsch_config.contains_dc                 = false;
      ulsch_information info                   = get_ulsch_information(ulsch_config);

      ulsch_demultiplex::configuration demux_config;
      demux_config.modulation                  = mcs_descr.modulation;
      demux_config.nof_layers                  = nof_layers;
      demux_config.nof_prb                     = freq_allocation.length();
      demux_config.start_symbol_index          = 0;
      demux_config.nof_symbols                 = nof_ofdm_symbols;
      demux_config.nof_harq_ack_rvd            = info.nof_harq_ack_rvd.value();
      demux_config.dmrs                        = dmrs;
      demux_config.dmrs_symbol_mask            = dmrs_symbols_mask;
      demux_config.nof_cdm_groups_without_data = nof_cdm_groups_without_data;
      demux_config.nof_harq_ack_bits           = nof_harq_ack_bits;
      demux_config.nof_enc_harq_ack_bits       = info.nof_harq_ack_bits.value();
      demux_config.nof_csi_part1_bits          = nof_csi_part1_bits;
      demux_config.nof_enc_csi_part1_bits      = info.nof_csi_part1_bits.value();

      unsigned nof_data_re = freq_allocation.length() * NOF_SUBCARRIERS_PER_RB *
                             (nof_ofdm_symbols - static_cast<unsigned>(dmrs_symbols_mask.count()));
      uci_transmitter = std::make_unique<pusch_uci_transmitter>(
          demux_config, info, nof_data_re * nof_layers * get_bits_per_symbol(mcs_descr.modulation));
    }

    // Resize data buffers
    std::vector<uint8_t> tx_data(tbs / 8);
    std::vector<uint8_t> cpu_rx_data(tbs / 8);
    std::vector<uint8_t> gpu_rx_data(tbs / 8);

    // Create channel emulator
    auto emulator = std::make_unique<channel_emulator>(delay_profile,
                                                       (delay_profile == "single-tap") ? "uniform-phase" : "rayleigh",
                                                       sinr_dB,
                                                       live_cfo_regression ? 400.0F : 0.0F, // CFO
                                                       0,                                   // corrupted RE
                                                       nof_layers,
                                                       nof_rx_ports,
                                                       MAX_NOF_SUBCARRIERS,
                                                       nof_ofdm_symbols,
                                                       max_nof_threads,
                                                       scs,
                                                       *executor);

    // Random generator
    std::mt19937 rgen(0);

    // Run test iterations
    for (unsigned n = 0; n != nof_repetitions; ++n) {
      if (live_cfo_regression) {
        pdsch_config.slot = slot_point(to_numerology_value(scs), n);
        pusch_config.slot = pdsch_config.slot;
      }
      // Generate random data
      std::generate(tx_data.begin(), tx_data.end(), [&rgen]() { return static_cast<uint8_t>(rgen() & 0xff); });

      // Process PDSCH (transmit)
      pdsch_processor_notifier_adaptor tx_notifier;
      transmitter->process(tx_grid->get_writer(), tx_notifier, {shared_transport_block(tx_data)}, pdsch_config);
      tx_notifier.wait_for_completion();

      if (uci_transmitter) {
        std::generate(tx_harq_ack.begin(), tx_harq_ack.end(), [&rgen]() { return static_cast<uint8_t>(rgen() & 1); });
        std::generate(tx_csi_part1.begin(), tx_csi_part1.end(), [&rgen]() { return static_cast<uint8_t>(rgen() & 1); });
        uci_transmitter->transmit(tx_grid->get_writer(),
                                  tx_data,
                                  tx_harq_ack,
                                  tx_csi_part1,
                                  pusch_config,
                                  start_rb,
                                  ldpc_base_graph,
                                  ldpc::compute_N_ref(pusch_config.tbs_lbrm, nof_codeblocks).value());
      }

      // Apply channel, or receive nothing at all as when the UE does not transmit.
      if (empty_grid) {
        rx_grid->set_all_zero();
      } else {
        emulator->run(rx_grid->get_writer(), tx_grid->get_reader());
      }

      // Get CPU receive buffer
      unique_rx_buffer cpu_buffer = cpu_buffer_pool->get_pool().reserve(
          pusch_config.slot, trx_buffer_identifier(to_rnti(rnti), 0), nof_codeblocks, true);
      report_error_if_not(cpu_buffer, "Invalid CPU buffer.");

      // Get GPU receive buffer
      unique_rx_buffer gpu_buffer = gpu_buffer_pool->get_pool().reserve(
          pusch_config.slot, trx_buffer_identifier(to_rnti(rnti), 1), nof_codeblocks, true);
      report_error_if_not(gpu_buffer, "Invalid GPU buffer.");

      // Process CPU PUSCH
      pusch_processor_notifier_adaptor cpu_notifier;
      cpu_receiver->process(cpu_rx_data, std::move(cpu_buffer), cpu_notifier, rx_grid->get_reader(), pusch_config);
      const pusch_processor_result_data& cpu_result = cpu_notifier.wait_for_completion();

      // Process GPU PUSCH (using same rx_grid)
      pusch_processor_notifier_adaptor gpu_notifier;
      gpu_receiver->process(gpu_rx_data, std::move(gpu_buffer), gpu_notifier, rx_grid->get_reader(), pusch_config);
      const pusch_processor_result_data& gpu_result = gpu_notifier.wait_for_completion();

      // Collect CPU metrics
      if (cpu_result.csi.get_sinr_dB().has_value()) {
        results.cpu_sinr_stats.update(*cpu_result.csi.get_sinr_dB());
      }
      if (cpu_result.csi.get_total_evm().has_value()) {
        results.cpu_evm_stats.update(*cpu_result.csi.get_total_evm() * 100.0F); // Convert to percentage
      }
      if (cpu_result.csi.get_time_alignment().has_value()) {
        results.cpu_ta_stats_us.update(cpu_result.csi.get_time_alignment()->to_seconds() * 1e6F);
      }
      if (cpu_result.csi.get_epre_dB().has_value()) {
        results.cpu_epre_stats.update(*cpu_result.csi.get_epre_dB());
      }
      results.cpu_iterations_stats.update(cpu_result.data.ldpc_decoder_stats.get_mean());
      if (!cpu_result.data.tb_crc_ok) {
        ++results.cpu_crc_errors;
      }
      if (tx_data != cpu_rx_data) {
        ++results.cpu_data_errors;
      }

      // Collect GPU metrics
      if (gpu_result.csi.get_sinr_dB().has_value()) {
        results.gpu_sinr_stats.update(*gpu_result.csi.get_sinr_dB());
      }
      if (gpu_result.csi.get_total_evm().has_value()) {
        results.gpu_evm_stats.update(*gpu_result.csi.get_total_evm() * 100.0F); // Convert to percentage
      }
      if (gpu_result.csi.get_time_alignment().has_value()) {
        results.gpu_ta_stats_us.update(gpu_result.csi.get_time_alignment()->to_seconds() * 1e6F);
      }
      if (gpu_result.csi.get_epre_dB().has_value()) {
        results.gpu_epre_stats.update(*gpu_result.csi.get_epre_dB());
      }
      results.gpu_iterations_stats.update(gpu_result.data.ldpc_decoder_stats.get_mean());
      if (!gpu_result.data.tb_crc_ok) {
        ++results.gpu_crc_errors;
      }
      if (tx_data != gpu_rx_data) {
        ++results.gpu_data_errors;
      }

      // Check decode agreement
      if (cpu_result.data.tb_crc_ok == gpu_result.data.tb_crc_ok) {
        ++results.decode_agreement;
      }

      // Check the UCI fields against the transmitted payloads.
      results.cpu_harq_ack_errors += uci_field_error(cpu_notifier.uci.harq_ack, tx_harq_ack);
      results.gpu_harq_ack_errors += uci_field_error(gpu_notifier.uci.harq_ack, tx_harq_ack);
      results.cpu_csi_part1_errors += uci_field_error(cpu_notifier.uci.csi_part1, tx_csi_part1);
      results.gpu_csi_part1_errors += uci_field_error(gpu_notifier.uci.csi_part1, tx_csi_part1);

      ++results.total_transmissions;

      // Increment slots
      ++pdsch_config.slot;
      ++pusch_config.slot;
    }

    worker_pool->stop();
    return results;
  }

  void print_header()
  {
    fmt::print("============================================================\n");
    fmt::print("PUSCH GPU vs CPU Metrics Comparison Test\n");
    fmt::print("============================================================\n");
    fmt::print("Configuration: {} layer(s), QPSK, {} repetitions per config\n", nof_layers, nof_repetitions);
    fmt::print("PRB allocations: ");
    for (unsigned prb : prb_allocations) {
      fmt::print("{} ", prb);
    }
    fmt::print("\nSINR range: ");
    for (float sinr : sinr_values_dB) {
      fmt::print("{:.0f} ", sinr);
    }
    fmt::print("dB\n");
    fmt::print("Rx ports: ");
    for (unsigned ports : rx_port_counts) {
      fmt::print("{} ", ports);
    }
    fmt::print("\n");
  }

  void print_results(const comparison_results& r)
  {
    if (r.total_transmissions == 0) {
      return;
    }

    float cpu_bler = 100.0F * static_cast<float>(r.cpu_crc_errors) / static_cast<float>(r.total_transmissions);
    float gpu_bler = 100.0F * static_cast<float>(r.gpu_crc_errors) / static_cast<float>(r.total_transmissions);

    float sinr_delta = r.gpu_sinr_stats.get_mean() - r.cpu_sinr_stats.get_mean();
    float bler_delta = gpu_bler - cpu_bler;
    float evm_delta  = r.gpu_evm_stats.get_mean() - r.cpu_evm_stats.get_mean();

    // Determine if within tolerance
    bool sinr_ok = std::abs(sinr_delta) < 1.0F;
    bool bler_ok = std::abs(bler_delta) < 5.0F; // Allow 5% BLER difference

    std::string status = (sinr_ok && bler_ok) ? "[OK]" : "[WARN]";

    fmt::print("  SINR={:>2.0f} dB:\n", r.target_sinr_dB);
    fmt::print("    CPU: SINR={:>5.1f}+/-{:.1f} dB, BLER={:>5.1f}%, EVM={:>5.1f}%, EPRE={:>5.1f} dB, Iter={:.1f}\n",
               r.cpu_sinr_stats.get_mean(),
               r.cpu_sinr_stats.get_std(),
               cpu_bler,
               r.cpu_evm_stats.get_mean(),
               r.cpu_epre_stats.get_nof_observations() > 0 ? r.cpu_epre_stats.get_mean() : -99.0F,
               r.cpu_iterations_stats.get_mean());
    fmt::print("    GPU: SINR={:>5.1f}+/-{:.1f} dB, BLER={:>5.1f}%, EVM={:>5.1f}%, EPRE={:>5.1f} dB, Iter={:.1f}\n",
               r.gpu_sinr_stats.get_mean(),
               r.gpu_sinr_stats.get_std(),
               gpu_bler,
               r.gpu_evm_stats.get_mean(),
               r.gpu_epre_stats.get_nof_observations() > 0 ? r.gpu_epre_stats.get_mean() : -99.0F,
               r.gpu_iterations_stats.get_mean());
    float epre_delta = (r.gpu_epre_stats.get_nof_observations() > 0 && r.cpu_epre_stats.get_nof_observations() > 0)
                           ? r.gpu_epre_stats.get_mean() - r.cpu_epre_stats.get_mean()
                           : 0.0F;
    fmt::print("    Delta: SINR={:+.1f} dB, BLER={:+.1f}%, EVM={:+.1f}%, EPRE={:+.1f} dB {}\n",
               sinr_delta,
               bler_delta,
               evm_delta,
               epre_delta,
               status);
    if (uci_on_pusch()) {
      fmt::print("    UCI errors: HARQ-ACK CPU={} GPU={}, CSI Part 1 CPU={} GPU={}\n",
                 r.cpu_harq_ack_errors,
                 r.gpu_harq_ack_errors,
                 r.cpu_csi_part1_errors,
                 r.gpu_csi_part1_errors);
    }
  }

  void print_summary()
  {
    fmt::print("\n============================================================\n");
    fmt::print("Summary\n");
    fmt::print("============================================================\n");

    if (all_results.empty()) {
      fmt::print("No results collected.\n");
      return;
    }

    float    max_sinr_delta         = 0.0F;
    float    sum_sinr_delta         = 0.0F;
    float    max_bler_delta         = 0.0F;
    unsigned total_decode_agreement = 0;
    unsigned total_transmissions    = 0;

    for (const auto& r : all_results) {
      if (r.total_transmissions == 0) {
        continue;
      }

      float sinr_delta = std::abs(r.gpu_sinr_stats.get_mean() - r.cpu_sinr_stats.get_mean());
      max_sinr_delta   = std::max(max_sinr_delta, sinr_delta);
      sum_sinr_delta += sinr_delta;

      float cpu_bler = 100.0F * static_cast<float>(r.cpu_crc_errors) / static_cast<float>(r.total_transmissions);
      float gpu_bler = 100.0F * static_cast<float>(r.gpu_crc_errors) / static_cast<float>(r.total_transmissions);
      max_bler_delta = std::max(max_bler_delta, std::abs(gpu_bler - cpu_bler));

      total_decode_agreement += r.decode_agreement;
      total_transmissions += r.total_transmissions;
    }

    float mean_sinr_delta = sum_sinr_delta / static_cast<float>(all_results.size());
    float decode_agreement_pct =
        100.0F * static_cast<float>(total_decode_agreement) / static_cast<float>(total_transmissions);

    fmt::print("  Max SINR delta: {:.1f} dB\n", max_sinr_delta);
    fmt::print("  Mean SINR delta: {:.1f} dB\n", mean_sinr_delta);
    fmt::print("  Max BLER delta: {:.1f}%\n", max_bler_delta);
    fmt::print("  Decode agreement: {:.1f}% (both paths agree on decode success/fail)\n", decode_agreement_pct);

    bool all_ok = (max_sinr_delta < 1.0F) && (max_bler_delta < 5.0F);
    fmt::print("  All metrics within tolerance: {}\n", all_ok ? "YES" : "NO");
  }

  std::vector<comparison_results> all_results;

  bool gpu_unavailable = false;
};

} // namespace

static void usage(std::string_view prog)
{
  fmt::print("Usage: {} [-R X] [-P X,X,...] [-S X,X,...] [-N X,X,...] [-h]\n", prog);
  fmt::print("\t-R       Number of repetitions per configuration. [Default {}]\n", nof_repetitions);
  fmt::print("\t-P       Comma-separated list of PRB allocations. [Default 3,4,5,6]\n");
  fmt::print("\t-S       Comma-separated list of SINR values in dB. [Default 5,10,15,20,25,30]\n");
  fmt::print("\t-N       Comma-separated list of Rx port counts. [Default 1,2]\n");
  fmt::print("\t-H       Exercise synchronous GPU SINR reporting with host-visible decoding (requires -L).\n");
  fmt::print("\t-L       Live-style CFO decoding regression (15 kHz, offset PRB, interpolation, MMSE).\n");
  fmt::print("\t-C       Compare the DM-RS channel-estimator SINR instead of the post-equalization SINR.\n");
  fmt::print("\t-Z       Receive an empty grid, as when nothing arrives; the GPU must report no SINR and no data.\n");
  fmt::print("\t-D       Number of DM-RS CDM groups without data: 1 or 2. [Default {}]\n", nof_cdm_groups_without_data);
  fmt::print("\t-F       Delay profile: single-tap, TDLA, TDLB, or TDLC (Rayleigh fading). [Default single-tap]\n");
  fmt::print("\t-X       Channel estimator frequency-domain smoothing of both paths: filter or none. [Default filter]\n");
  fmt::print("\t-M       MCS index of the 64QAM MCS table. [Default {}]\n", mcs_index.value());
  fmt::print("\t-U A,C   Multiplex A HARQ-ACK and C CSI Part 1 bits on the PUSCH, each 0 or 3 to 11. [Default 0,0]\n");
  fmt::print("\t-A       With -U, demultiplex the UCI on the GPU (OCUDU_PUSCH_ENABLE_ACCELERATED_UCI).\n");
  fmt::print("\t-h       Print this message.\n");
}

static std::vector<unsigned> parse_unsigned_list(const char* str)
{
  std::vector<unsigned> result;
  std::string           input(str);
  std::stringstream     ss(input);
  std::string           item;
  while (std::getline(ss, item, ',')) {
    result.push_back(std::stoul(item));
  }
  return result;
}

static std::vector<float> parse_float_list(const char* str)
{
  std::vector<float> result;
  std::string        input(str);
  std::stringstream  ss(input);
  std::string        item;
  while (std::getline(ss, item, ',')) {
    result.push_back(std::stof(item));
  }
  return result;
}

static void parse_args(int argc, char** argv)
{
  int opt = 0;
  while ((opt = getopt(argc, argv, "R:P:S:N:F:D:X:M:U:ACZLHh")) != -1) {
    switch (opt) {
      case 'M':
        mcs_index = std::strtoul(optarg, nullptr, 10);
        break;
      case 'U': {
        std::vector<unsigned> sizes = parse_unsigned_list(optarg);
        if (sizes.size() != 2) {
          usage(argv[0]);
          std::exit(-1);
        }
        nof_harq_ack_bits  = sizes[0];
        nof_csi_part1_bits = sizes[1];
        break;
      }
      case 'A':
        ::setenv("OCUDU_PUSCH_ENABLE_ACCELERATED_UCI", "1", 1);
        break;
      case 'H':
        sync_sinr_regression = true;
        break;
      case 'C':
        channel_estimator_sinr = true;
        break;
      case 'Z':
        empty_grid = true;
        break;
      case 'F':
        delay_profile = optarg;
        break;
      case 'X':
        if (std::string_view(optarg) == "none") {
          fd_smoothing_strategy = port_channel_estimator_fd_smoothing_strategy::none;
        } else if (std::string_view(optarg) == "filter") {
          fd_smoothing_strategy = port_channel_estimator_fd_smoothing_strategy::filter;
        } else {
          usage(argv[0]);
          std::exit(-1);
        }
        break;
      case 'D':
        nof_cdm_groups_without_data = std::strtoul(optarg, nullptr, 10);
        break;
      case 'L':
        live_cfo_regression = true;
        scs = subcarrier_spacing::kHz15;
        n_id = scrambling_id = 1;
        mcs_index = 10;
        break;
      case 'R':
        nof_repetitions = std::strtol(optarg, nullptr, 10);
        break;
      case 'P':
        prb_allocations = parse_unsigned_list(optarg);
        break;
      case 'S':
        sinr_values_dB = parse_float_list(optarg);
        break;
      case 'N':
        rx_port_counts = parse_unsigned_list(optarg);
        break;
      case 'h':
      default:
        usage(argv[0]);
        std::exit(-1);
    }
  }
}

int main(int argc, char** argv)
{
  parse_args(argc, argv);
  for (unsigned nof_bits : {nof_harq_ack_bits, nof_csi_part1_bits}) {
    report_error_if_not(nof_bits == 0 || (nof_bits >= 3 && nof_bits <= 11),
                        "-U takes 0 or 3 to 11 bits per UCI field, the short block code without placeholders");
  }
  report_error_if_not(!uci_on_pusch() || (nof_cdm_groups_without_data == 2 && !live_cfo_regression && !empty_grid),
                      "-U needs DM-RS symbols without data (-D 2) and excludes -L and -Z");

  pusch_gpu_cpu_comparison_test test;
  test.run();

  return 0;
}
