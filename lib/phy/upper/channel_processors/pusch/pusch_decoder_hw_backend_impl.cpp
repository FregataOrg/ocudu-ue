// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#include "pusch_decoder_hw_backend_impl.h"
#include "ocudu/ocuduvec/bit.h"
#include "ocudu/ocuduvec/copy.h"
#include "ocudu/ocuduvec/zero.h"
#include "ocudu/phy/upper/channel_processors/pusch/pusch_decoder_notifier.h"
#include "ocudu/phy/upper/channel_processors/pusch/pusch_decoder_result.h"
#include "ocudu/phy/upper/rx_buffer.h"
#include "ocudu/support/executors/task_executor.h"

using namespace ocudu;

// Maximum TBS that implies a 16-bit CRC.
static constexpr unsigned MAX_BITS_CRC16 = 3824;

// Inverse of the base graph 1 and base graph 2 rates.
static constexpr unsigned INVERSE_BG1_RATE = 3;
static constexpr unsigned INVERSE_BG2_RATE = 5;

pusch_decoder_hw_backend_impl::pusch_decoder_hw_backend_impl(
    std::unique_ptr<ldpc_segmenter_rx>                     seg,
    pusch_decoder_hw_impl::sch_crc&                        crcs,
    std::shared_ptr<hal::hw_accelerator_pusch_dec_backend> backend_,
    task_executor*                                         executor_) :
  logger(ocudulog::fetch_basic_logger("PHY")),
  segmenter(std::move(seg)),
  crc_set({std::move(crcs.crc16), std::move(crcs.crc24A), std::move(crcs.crc24B)}),
  backend(std::move(backend_)),
  executor(executor_)
{
  ocudu_assert(segmenter, "Invalid LDPC segmenter.");
  ocudu_assert(crc_set.crc16 && crc_set.crc24A && crc_set.crc24B, "Invalid CRC calculators.");
  ocudu_assert(backend, "Invalid hardware-accelerated PUSCH decoder backend.");

  // A log-likelihood ratio takes one byte, as the accelerator expects.
  static_assert(sizeof(log_likelihood_ratio) == sizeof(int8_t), "Unexpected log-likelihood ratio size.");
  softbits_storage = backend->create_softbits_buffer(pdsch_constants::CODEWORD_MAX_SIZE.value());
  report_fatal_error_if_not(softbits_storage, "Failed to create the PUSCH decoder soft bit buffer.");
  span<int8_t> storage = softbits_storage->get();
  softbits_buffer = span<log_likelihood_ratio>(reinterpret_cast<log_likelihood_ratio*>(storage.data()), storage.size());
}

pusch_decoder_buffer& pusch_decoder_hw_backend_impl::new_data(span<uint8_t>                       transport_block_,
                                                              unique_rx_buffer                    softbuffer_,
                                                              pusch_decoder_notifier&             notifier,
                                                              const pusch_decoder::configuration& cfg)
{
  transport_block = transport_block_;
  softbuffer      = std::move(softbuffer_);
  result_notifier = &notifier;
  current_config  = cfg;
  softbits_count  = 0;
  return *this;
}

span<log_likelihood_ratio> pusch_decoder_hw_backend_impl::get_next_block_view(unsigned block_size)
{
  ocudu_assert(softbits_count + block_size <= softbits_buffer.size(),
               "The sum of current buffer number of elements (i.e., {}) and the block size (i.e., {}), exceeds the "
               "total number of elements of the buffer (i.e., {}).",
               softbits_count,
               block_size,
               softbits_buffer.size());

  return span<log_likelihood_ratio>(softbits_buffer).subspan(softbits_count, block_size);
}

void pusch_decoder_hw_backend_impl::on_new_softbits(span<const log_likelihood_ratio> softbits)
{
  span<log_likelihood_ratio> block = get_next_block_view(softbits.size());

  // Copy only if the soft bits do not match.
  if (block.data() != softbits.data()) {
    ocuduvec::copy(block, softbits);
  }

  softbits_count += softbits.size();
}

void pusch_decoder_hw_backend_impl::on_end_softbits()
{
  softbuffer.decode_cb_in_sequence(0, *this);
}

void pusch_decoder_hw_backend_impl::codeblock_decode(unsigned)
{
  unsigned modulation_order = get_bits_per_symbol(current_config.mod);
  ocudu_assert(softbits_count % modulation_order == 0,
               "The number of soft bits (i.e., {}) must be multiple of the modulation order (i.e., {}).",
               softbits_count,
               modulation_order);

  units::bytes     tb_size(transport_block.size());
  segmenter_config segmentation_config = {.transport_block_size = tb_size,
                                          .base_graph           = current_config.base_graph,
                                          .rv                   = current_config.rv,
                                          .mod                  = current_config.mod,
                                          .Nref                 = current_config.Nref,
                                          .nof_layers           = current_config.nof_layers,
                                          .nof_ch_symbols       = softbits_count / modulation_order};

  codeblock_llrs.clear();
  segmenter->segment(
      codeblock_llrs, span<const log_likelihood_ratio>(softbits_buffer).first(softbits_count), segmentation_config);

  unsigned nof_cbs = codeblock_llrs.size();
  ocudu_assert(nof_cbs == softbuffer->get_nof_codeblocks(),
               "Wrong number of codeblocks {} (expected {}).",
               nof_cbs,
               softbuffer->get_nof_codeblocks());

  // A transport block with several code blocks carries a transport block CRC24A.
  unsigned tbs    = tb_size.to_bits().value();
  tb_and_crc_size = (nof_cbs > 1) ? tbs + LONG_CRC_LENGTH : tbs;

  // Code block CRC type, as per TS38.212 Sections 5.1 and 7.2.1.
  if (nof_cbs > 1) {
    cb_crc_len  = 24;
    cb_crc_type = hal::hw_dec_cb_crc_type::CRC24B;
  } else if (tbs > MAX_BITS_CRC16) {
    cb_crc_len  = 24;
    cb_crc_type = hal::hw_dec_cb_crc_type::CRC24A;
  } else {
    cb_crc_len  = 16;
    cb_crc_type = hal::hw_dec_cb_crc_type::CRC16;
  }

  cb_crcs = softbuffer->get_codeblocks_crc();
  if (current_config.new_data) {
    ocuduvec::zero(cb_crcs);
  }

  // Lay out the code blocks within the transport block. The last code block may carry zero padding.
  cb_layouts.resize(nof_cbs);
  absolute_cb_ids.resize(nof_cbs);
  for (unsigned cb_id = 0, tb_offset = 0; cb_id != nof_cbs; ++cb_id) {
    const codeblock_metadata& cb_meta = codeblock_llrs[cb_id].second;
    unsigned                  inverse_rate =
        (cb_meta.tb_common.base_graph == ldpc_base_graph_type::BG1) ? INVERSE_BG1_RATE : INVERSE_BG2_RATE;
    unsigned msg_length    = cb_meta.cb_specific.full_length / inverse_rate;
    unsigned nof_data_bits = msg_length - cb_meta.cb_specific.nof_crc_bits - cb_meta.cb_specific.nof_filler_bits;
    unsigned nof_tb_bits   = std::min(tb_and_crc_size - tb_offset, nof_data_bits);

    cb_layouts[cb_id]      = {.msg_length = msg_length, .nof_tb_bits = nof_tb_bits, .tb_offset = tb_offset};
    absolute_cb_ids[cb_id] = softbuffer->get_absolute_codeblock_id(cb_id);
    cb_decoded[cb_id]      = false;
    tb_offset += nof_tb_bits;
  }

  // The extra pending code block keeps the completion from running before all the code blocks are submitted.
  nof_pending_cbs.store(nof_cbs + 1, std::memory_order_relaxed);

  for (unsigned cb_id = 0; cb_id != nof_cbs; ++cb_id) {
    // Code blocks decoded correctly in a previous transmission keep their message.
    if (cb_crcs[cb_id]) {
      nof_pending_cbs.fetch_sub(1, std::memory_order_acq_rel);
      continue;
    }

    if (!backend->submit(build_request(cb_id))) {
      on_codeblock_done(cb_id, false, current_config.nof_ldpc_iterations);
    }
  }

  if (nof_pending_cbs.fetch_sub(1, std::memory_order_acq_rel) == 1) {
    complete_transport_block();
  }
}

hal::hw_pusch_decoder_cb_request pusch_decoder_hw_backend_impl::build_request(unsigned cb_id)
{
  const auto& cb_llrs = codeblock_llrs[cb_id].first;
  const auto& cb_meta = codeblock_llrs[cb_id].second;
  ocudu_assert(cb_llrs.size() == cb_meta.cb_specific.rm_length, "Wrong rate-matched codeblock length.");

  unsigned lifting_size = static_cast<unsigned>(cb_meta.tb_common.lifting_size);

  hal::hw_pusch_decoder_cb_request     request;
  hal::hw_pusch_decoder_configuration& cfg = request.config;
  cfg.base_graph_index                     = current_config.base_graph;
  cfg.modulation                           = current_config.mod;
  cfg.nof_segments                         = codeblock_llrs.size();
  cfg.rv                                   = current_config.rv;
  cfg.cw_length                            = cb_meta.cb_specific.rm_length;
  cfg.lifting_size                         = lifting_size;
  // Length of the circular buffer in bits, as per TS38.212 Section 5.4.2.1.
  cfg.Ncb                     = lifting_size * ((current_config.base_graph == ldpc_base_graph_type::BG1) ? 66 : 50);
  cfg.Nref                    = current_config.Nref;
  cfg.nof_segment_bits        = cb_layouts[cb_id].nof_tb_bits;
  cfg.nof_filler_bits         = cb_meta.cb_specific.nof_filler_bits;
  cfg.max_nof_ldpc_iterations = current_config.nof_ldpc_iterations;
  cfg.use_early_stop          = current_config.use_early_stop;
  cfg.new_data                = current_config.new_data;
  cfg.cb_crc_len              = cb_crc_len;
  cfg.cb_crc_type             = cb_crc_type;
  cfg.absolute_cb_id          = absolute_cb_ids[cb_id];

  request.llrs = span<const int8_t>(reinterpret_cast<const int8_t*>(cb_llrs.data()), cb_llrs.size());

  // The host keeps the soft bits for HARQ combining when the accelerator does not.
  if (!backend->is_harq_external()) {
    span<log_likelihood_ratio> soft_bits = softbuffer->get_codeblock_soft_bits(cb_id, cb_meta.cb_specific.full_length);
    request.soft_bits                    = span<int8_t>(reinterpret_cast<int8_t*>(soft_bits.data()), soft_bits.size());
  }

  request.message     = softbuffer->get_codeblock_data_bits(cb_id, cb_layouts[cb_id].msg_length).get_buffer();
  request.on_complete = [this, cb_id](const hal::hw_pusch_decoder_outputs& outputs) {
    on_codeblock_decoded(cb_id, outputs);
  };
  return request;
}

void pusch_decoder_hw_backend_impl::on_codeblock_decoded(unsigned cb_id, const hal::hw_pusch_decoder_outputs& outputs)
{
  // The accelerator only checks CRC24B. CRC24A and CRC16 are checked on the decoded message.
  bool crc_ok = outputs.CRC_pass;
  if (cb_crc_type != hal::hw_dec_cb_crc_type::CRC24B) {
    bit_buffer message = softbuffer->get_codeblock_data_bits(cb_id, cb_layouts[cb_id].msg_length)
                             .first(cb_layouts[cb_id].nof_tb_bits + cb_crc_len);
    const crc_calculator& crc = (cb_crc_type == hal::hw_dec_cb_crc_type::CRC24A) ? *crc_set.crc24A : *crc_set.crc16;
    crc_ok                    = (crc.calculate(message) == 0);
  }

  on_codeblock_done(cb_id, crc_ok, outputs.nof_ldpc_iterations);
}

void pusch_decoder_hw_backend_impl::on_codeblock_done(unsigned cb_id, bool crc_ok, unsigned nof_iterations)
{
  cb_crcs[cb_id]           = crc_ok;
  cb_nof_iterations[cb_id] = nof_iterations;
  cb_decoded[cb_id]        = true;

  if (nof_pending_cbs.fetch_sub(1, std::memory_order_acq_rel) != 1) {
    return;
  }

  // The transport block completion runs on the decoder executor, which keeps the backend polling free for other code
  // blocks.
  if ((executor != nullptr) && executor->defer([this]() { complete_transport_block(); })) {
    return;
  }
  complete_transport_block();
}

void pusch_decoder_hw_backend_impl::complete_transport_block()
{
  unsigned nof_cbs = codeblock_llrs.size();

  pusch_decoder_result stats;
  stats.tb_crc_ok            = false;
  stats.nof_codeblocks_total = nof_cbs;
  stats.ldpc_decoder_stats.reset();
  for (unsigned cb_id = 0; cb_id != nof_cbs; ++cb_id) {
    if (cb_decoded[cb_id]) {
      stats.ldpc_decoder_stats.update(cb_nof_iterations[cb_id]);
    }
  }

  span<const bool> crcs   = cb_crcs.first(nof_cbs);
  bool             all_ok = std::all_of(crcs.begin(), crcs.end(), [](bool crc) { return crc; });
  if (all_ok) {
    // Concatenate the code block messages into the transport block.
    tmp_tb_bits.resize(tb_and_crc_size);
    for (unsigned cb_id = 0; cb_id != nof_cbs; ++cb_id) {
      const codeblock_layout& layout  = cb_layouts[cb_id];
      bit_buffer              message = softbuffer->get_codeblock_data_bits(cb_id, layout.msg_length);
      ocuduvec::copy_offset(tmp_tb_bits, layout.tb_offset, message, 0, layout.nof_tb_bits);
    }

    // With a single code block, the code block CRC is the transport block CRC.
    stats.tb_crc_ok = (nof_cbs == 1) || (crc_set.crc24A->calculate(tmp_tb_bits) == 0);
    if (stats.tb_crc_ok) {
      ocuduvec::copy(transport_block, tmp_tb_bits.get_buffer().first(transport_block.size()));
      for (unsigned cb_id = 0; cb_id != nof_cbs; ++cb_id) {
        backend->free_harq_context_entry(absolute_cb_ids[cb_id]);
      }
    } else {
      // A wrong transport block checksum means at least one code block CRC is a false positive.
      softbuffer->reset_codeblocks_crc();
    }
  }

  // Transfer the receive buffer ownership and the notifier to the stack.
  bool                    last_repetition    = current_config.last_repetition;
  unique_rx_buffer        current_softbuffer = std::move(softbuffer);
  pusch_decoder_notifier* notifier           = std::exchange(result_notifier, nullptr);

  notifier->on_sch_data(stats);

  // Release the buffer if the CRC is OK and it is the last repetition, otherwise unlock it.
  if (stats.tb_crc_ok && last_repetition) {
    current_softbuffer.release();
  } else {
    current_softbuffer.unlock();
  }
}
