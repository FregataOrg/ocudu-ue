// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

/// \file
/// \brief PUSCH decoder that submits code blocks to a shared hardware-accelerated decoder backend.

#pragma once

#include "pusch_decoder_hw_impl.h"
#include "ocudu/hal/phy/upper/channel_processors/pusch/hw_accelerator_pusch_dec_backend.h"
#include <atomic>

namespace ocudu {

/// PUSCH decoder that submits each code block to a shared hardware-accelerated decoder backend.
class pusch_decoder_hw_backend_impl : public pusch_decoder,
                                      private pusch_decoder_buffer,
                                      private rx_buffer_decoder_callback
{
public:
  /// \brief Creates the decoder.
  /// \param[in] seg       LDPC segmenter.
  /// \param[in] crcs      CRC calculators of type \c CRC16, \c CRC24A and \c CRC24B.
  /// \param[in] backend_  Shared hardware-accelerated decoder backend.
  /// \param[in] executor_ Optional executor of the transport block completion. Set to \c nullptr to complete it in the
  ///                      thread of the last decoded code block.
  pusch_decoder_hw_backend_impl(std::unique_ptr<ldpc_segmenter_rx>                     seg,
                                pusch_decoder_hw_impl::sch_crc&                        crcs,
                                std::shared_ptr<hal::hw_accelerator_pusch_dec_backend> backend_,
                                task_executor*                                         executor_);

  // See interface for the documentation.
  pusch_decoder_buffer& new_data(span<uint8_t>           transport_block,
                                 unique_rx_buffer        softbuffer,
                                 pusch_decoder_notifier& notifier,
                                 const configuration&    cfg) override;

  // See interface for the documentation.
  void set_nof_softbits(units::bits /**/) override {}

private:
  /// Code block layout within the transport block.
  struct codeblock_layout {
    /// Number of systematic bits, including CRC, zero padding and filler bits.
    unsigned msg_length;
    /// Number of transport block bits carried by the code block.
    unsigned nof_tb_bits;
    /// Offset of the code block bits within the transport block.
    unsigned tb_offset;
  };

  // See interface for the documentation.
  span<log_likelihood_ratio> get_next_block_view(unsigned block_size) override;

  // See interface for the documentation.
  void on_new_softbits(span<const log_likelihood_ratio> softbits) override;

  // See interface for the documentation.
  void on_end_softbits() override;

  // See the rx_buffer_decoder_callback interface for the documentation.
  void codeblock_decode(unsigned codeblock_id) override;

  /// Builds the decoding request of a code block.
  hal::hw_pusch_decoder_cb_request build_request(unsigned cb_id);

  /// Checks the CRC of a decoded code block and records its result.
  void on_codeblock_decoded(unsigned cb_id, const hal::hw_pusch_decoder_outputs& outputs);

  /// Records the result of a code block and completes the transport block after the last one.
  void on_codeblock_done(unsigned cb_id, bool crc_ok, unsigned nof_iterations);

  /// Concatenates the code blocks, checks the transport block CRC and notifies the result.
  void complete_transport_block();

  /// Logger.
  ocudulog::basic_logger& logger;
  /// LDPC segmenter.
  std::unique_ptr<ldpc_segmenter_rx> segmenter;
  /// CRC calculators.
  pusch_decoder_hw_impl::sch_crc crc_set;
  /// Shared hardware-accelerated decoder backend.
  std::shared_ptr<hal::hw_accelerator_pusch_dec_backend> backend;
  /// Optional executor of the transport block completion.
  task_executor* executor;
  /// Storage of the soft bits, allocated by the backend so that it reads them without copying.
  std::unique_ptr<hal::hw_pusch_decoder_softbits_buffer> softbits_storage;
  /// Soft bits of the current transport block.
  span<log_likelihood_ratio> softbits_buffer;
  /// Number of soft bits in the buffer.
  unsigned softbits_count = 0;
  /// Destination of the decoded transport block.
  span<uint8_t> transport_block;
  /// Receive buffer of the current transport block.
  unique_rx_buffer softbuffer;
  /// Notifier of the current transport block.
  pusch_decoder_notifier* result_notifier = nullptr;
  /// Configuration of the current transport block.
  pusch_decoder::configuration current_config;
  /// Rate-matched code blocks and their metadata.
  static_vector<described_rx_codeblock, MAX_NOF_SEGMENTS> codeblock_llrs;
  /// Code block layouts.
  static_vector<codeblock_layout, MAX_NOF_SEGMENTS> cb_layouts;
  /// Absolute code block identifiers within the receive buffer pool.
  static_vector<unsigned, MAX_NOF_SEGMENTS> absolute_cb_ids;
  /// Number of LDPC iterations of each code block.
  std::array<unsigned, MAX_NOF_SEGMENTS> cb_nof_iterations;
  /// Indicates which code blocks the hardware decoded in this transmission.
  std::array<bool, MAX_NOF_SEGMENTS> cb_decoded;
  /// Code block CRC flags of the current transport block.
  span<bool> cb_crcs;
  /// Transport block size in bits, including the transport block CRC if there are multiple code blocks.
  unsigned tb_and_crc_size = 0;
  /// Code block CRC length in bits.
  unsigned cb_crc_len = 0;
  /// Code block CRC type.
  hal::hw_dec_cb_crc_type cb_crc_type = hal::hw_dec_cb_crc_type::CRC16;
  /// Number of code blocks that are not complete yet, plus one while the code blocks are being submitted.
  std::atomic<unsigned> nof_pending_cbs = {0};
  /// Unpacked transport block and, if applicable, its CRC.
  static_bit_buffer<MAX_TBS + LONG_CRC_LENGTH> tmp_tb_bits;
};

} // namespace ocudu
