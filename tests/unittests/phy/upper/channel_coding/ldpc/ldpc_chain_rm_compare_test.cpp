// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

/// \brief Compare generic vs packed encode+rate-match on segmenter-built codeblocks (chain-test style).

#include "ocudu/phy/upper/channel_coding/ldpc/ldpc.h"
#include "ocudu/ocuduvec/bit.h"
#include "ocudu/phy/upper/channel_coding/channel_coding_factories.h"
#include "ocudu/phy/upper/channel_coding/ldpc/ldpc_encoder.h"
#include "ocudu/phy/upper/channel_coding/ldpc/ldpc_encoder_buffer.h"
#include "ocudu/phy/upper/channel_coding/ldpc/ldpc_rate_matcher.h"
#include "ocudu/phy/upper/channel_coding/ldpc/ldpc_segmenter_buffer.h"
#include "ocudu/phy/upper/channel_coding/ldpc/ldpc_segmenter_tx.h"
#include "ocudu/ran/sch/modulation_scheme.h"
#include <array>
#include <cmath>
#include <gtest/gtest.h>
#include <iostream>
#include <random>
#include <sstream>
#include <vector>

using namespace ocudu;
using namespace ocudu::ldpc;

namespace {

std::mt19937                           rgen(0);
std::uniform_int_distribution<uint8_t> byte_gen(0, 255);

struct RmMismatchReport {
  unsigned              nof_bits         = 0;
  unsigned              mismatches       = 0;
  std::vector<unsigned> first_positions;
  unsigned              tail_pad_mismatches = 0; ///< Mismatches only in unused bits of the last byte.
};

static RmMismatchReport analyze_rm_output(const dynamic_bit_buffer& ref, const dynamic_bit_buffer& dut)
{
  RmMismatchReport report;
  report.nof_bits = static_cast<unsigned>(std::min(ref.size(), dut.size()));
  report.first_positions.reserve(32);

  const unsigned remainder = report.nof_bits % 8;
  const unsigned last_byte_first_bit =
      (remainder == 0) ? report.nof_bits : (report.nof_bits / 8) * 8;

  for (unsigned i = 0; i != report.nof_bits; ++i) {
    const uint8_t rb = ref.extract<uint8_t>(i, 1);
    const uint8_t db = dut.extract<uint8_t>(i, 1);
    if (rb == db) {
      continue;
    }
    ++report.mismatches;
    if (i >= last_byte_first_bit && remainder != 0) {
      ++report.tail_pad_mismatches;
    }
    if (report.first_positions.size() < 32) {
      report.first_positions.push_back(i);
    }
  }
  return report;
}

static std::string format_rm_report(unsigned i_cb, const RmMismatchReport& r)
{
  std::ostringstream oss;
  oss << "CB" << i_cb << " rm_len=" << r.nof_bits << " mismatches=" << r.mismatches
      << " tail_padding_only=" << r.tail_pad_mismatches;
  if (!r.first_positions.empty()) {
    oss << " first=[";
    for (unsigned i = 0; i != r.first_positions.size(); ++i) {
      if (i != 0) {
        oss << ",";
      }
      oss << r.first_positions[i];
    }
    oss << "]";
  }
  return oss.str();
}

struct ChainRmContext {
  unsigned          nof_rb      = 20;
  unsigned          nof_layers  = 1;
  float             code_rate   = 0.6F;
  modulation_scheme mod         = modulation_scheme::QAM64;

  std::shared_ptr<ldpc_segmenter_tx> segmenter;
  const ldpc_segmenter_buffer*       segment_buffer = nullptr;
  std::vector<uint8_t>               transport_block;
};

static ChainRmContext make_chain_context()
{
  ChainRmContext ctx;
  constexpr unsigned nof_scs_per_rb = 12;
  constexpr unsigned nof_ofdm_syms  = 12;
  const unsigned     nof_res        = ctx.nof_rb * nof_scs_per_rb * nof_ofdm_syms * ctx.nof_layers;

  auto     tbs_bits  = static_cast<unsigned>(nof_res * get_bits_per_symbol(ctx.mod) * ctx.code_rate);
  unsigned tbs_bytes = tbs_bits / 8;

  ldpc_base_graph_type bg = ldpc_base_graph_type::BG1;
  if ((tbs_bytes <= 36) || ((tbs_bytes <= 478) && (ctx.code_rate <= 0.67F)) || (ctx.code_rate <= 0.25F)) {
    bg = ldpc_base_graph_type::BG2;
  }

  segmenter_config cfg_seg = {.base_graph = bg,
                                .rv         = 0,
                                .mod        = ctx.mod,
                                .nof_layers = ctx.nof_layers,
                                .nof_ch_symbols = nof_res};

  ctx.transport_block.resize(tbs_bytes);
  rgen.seed(0);
  std::generate(ctx.transport_block.begin(), ctx.transport_block.end(), []() { return byte_gen(rgen); });

  auto crc_factory = create_crc_calculator_factory_sw("auto");
  ctx.segmenter      = create_ldpc_segmenter_tx_factory_sw(crc_factory)->create();
  ctx.segment_buffer = &ctx.segmenter->new_transmission(ctx.transport_block, cfg_seg);
  return ctx;
}

struct RmConfigPrint {
  unsigned E{};
  unsigned q_m{};
  unsigned k0{};
  unsigned Ncb{};
  unsigned first_filler_idx{};
  unsigned num_filler{};
};

static RmConfigPrint compute_rm_config(const codeblock_metadata& metadata, unsigned rm_length)
{
  static constexpr unsigned base_info_cols[2]  = {22, 10};
  static constexpr unsigned base_total_cols[2] = {66, 50};
  static constexpr unsigned num_table[2][4]    = {{0, 17, 33, 56}, {0, 13, 25, 43}};

  const unsigned bg = (metadata.tb_common.base_graph == ldpc_base_graph_type::BG1) ? 1 : 2;
  const unsigned Zc = static_cast<unsigned>(metadata.tb_common.lifting_size);
  const unsigned K  = base_info_cols[bg - 1] * Zc;
  const unsigned N  = base_total_cols[bg - 1] * Zc;

  unsigned Ncb = N;
  if (metadata.tb_common.Nref > 0) {
    Ncb = std::min(metadata.tb_common.Nref, N);
  }

  const unsigned rv  = metadata.tb_common.rv;
  const unsigned num = num_table[bg - 1][rv];
  const unsigned denom = base_total_cols[bg - 1];
  const unsigned k0    = Zc * static_cast<unsigned>(std::floor(static_cast<double>(num * Ncb) / static_cast<double>(denom * Zc)));

  return {rm_length,
          get_bits_per_symbol(metadata.tb_common.mod),
          k0,
          Ncb,
          (K - metadata.cb_specific.nof_filler_bits) - 2u * Zc,
          metadata.cb_specific.nof_filler_bits};
}

static std::string format_rm_config(const char* label,
                                    const RmConfigPrint&      c,
                                    unsigned                  block_length,
                                    unsigned                  Zc,
                                    ldpc_base_graph_type      bg)
{
  static constexpr unsigned base_info_cols[2] = {22, 10};
  const unsigned            bg_idx            = (bg == ldpc_base_graph_type::BG1) ? 0 : 1;
  const unsigned            nof_sys_bits      = (base_info_cols[bg_idx] - 2) * Zc;
  const unsigned            filler_start      = nof_sys_bits - c.num_filler;
  std::ostringstream           oss;
  oss << label << ":\n"
      << "  E (rm_length)=" << c.E << " q_m=" << c.q_m << " k0=" << c.k0 << " Ncb=" << c.Ncb << "\n"
      << "  first_filler_idx=" << c.first_filler_idx << " num_filler=" << c.num_filler
      << " filler_range=[" << filler_start << "," << nof_sys_bits << ")\n"
      << "  block_length=" << block_length << " Zc=" << Zc;
  return oss.str();
}

} // namespace

TEST(LDPCChainRmCompare, PrintRateMatcherConfig_CB1)
{
  const ChainRmContext     ctx      = make_chain_context();
  constexpr unsigned       i_cb     = 1;
  const codeblock_metadata metadata = ctx.segment_buffer->get_cb_metadata(i_cb);
  const unsigned           rm_length = ctx.segment_buffer->get_rm_length(i_cb);
  const unsigned           block_length = metadata.cb_specific.full_length;

  std::cout << "=== Rate matcher configuration (RB20 CR0.6 64QAM, CB " << i_cb << ") ===\n"
            << "codeblock_metadata:\n"
            << "  base_graph=" << (metadata.tb_common.base_graph == ldpc_base_graph_type::BG1 ? "BG1" : "BG2")
            << " lifting_size(Zc)=" << static_cast<unsigned>(metadata.tb_common.lifting_size) << " rv="
            << metadata.tb_common.rv << " mod=" << to_string(metadata.tb_common.mod) << "\n"
            << "  Nref=" << metadata.tb_common.Nref << " cw_length=" << metadata.tb_common.cw_length << "\n"
            << "  full_length=" << metadata.cb_specific.full_length
            << " rm_length=" << metadata.cb_specific.rm_length
            << " nof_filler_bits=" << metadata.cb_specific.nof_filler_bits
            << " cw_offset=" << metadata.cb_specific.cw_offset << "\n"
            << format_rm_config("generic_rm_impl / packed_rm (same params)",
                               compute_rm_config(metadata, rm_length),
                               block_length,
                               static_cast<unsigned>(metadata.tb_common.lifting_size),
                               metadata.tb_common.base_graph)
            << "\n";

  SUCCEED();
}

/// Full mismatch report: bit_buffer equality (respects logical size / last-byte remainder, not padding beyond E).
TEST(LDPCChainRmCompare, Diagnostic_Rb20Cr06Qam64)
{
  const ChainRmContext ctx = make_chain_context();

  auto enc_gen_factory  = create_ldpc_encoder_factory_sw("generic");
  auto enc_pack_factory = create_ldpc_encoder_factory_sw("packed_generic");
  auto rm_gen_factory   = create_ldpc_rate_matcher_factory_sw("generic");
  auto rm_pack_factory  = create_ldpc_rate_matcher_factory_sw("packed_generic");

  auto enc_gen  = enc_gen_factory->create();
  auto enc_pack = enc_pack_factory->create();
  auto rm_gen   = rm_gen_factory->create();
  auto rm_pack  = rm_pack_factory->create();

  unsigned     total_pack_mismatches = 0;
  unsigned     total_tail_pad_only   = 0;
  unsigned     global_offset         = 0;
  std::string  summary;

  summary += "nof_cb=" + std::to_string(ctx.segment_buffer->get_nof_codeblocks()) + "\n";

  for (unsigned i_cb = 0, nof_cb = ctx.segment_buffer->get_nof_codeblocks(); i_cb != nof_cb; ++i_cb) {
    const codeblock_metadata metadata = ctx.segment_buffer->get_cb_metadata(i_cb);

    SCOPED_TRACE("CB " + std::to_string(i_cb) + " Zc=" + std::to_string(metadata.tb_common.lifting_size) +
                 " filler=" + std::to_string(metadata.cb_specific.nof_filler_bits) +
                 " Nref=" + std::to_string(metadata.tb_common.Nref) +
                 " full_len=" + std::to_string(metadata.cb_specific.full_length) +
                 " rm_len=" + std::to_string(ctx.segment_buffer->get_rm_length(i_cb)) +
                 " rm_len%8=" + std::to_string(ctx.segment_buffer->get_rm_length(i_cb) % 8));

    dynamic_bit_buffer message_packed(ctx.segment_buffer->get_segment_length().value());
    ctx.segment_buffer->read_codeblock(message_packed, ctx.transport_block, i_cb);

    const ldpc_encoder::configuration cfg_enc = {.base_graph   = metadata.tb_common.base_graph,
                                                   .lifting_size = metadata.tb_common.lifting_size};

    const ldpc_encoder_buffer& buf_gen  = enc_gen->encode(message_packed, cfg_enc);
    const ldpc_encoder_buffer& buf_pack = enc_pack->encode(message_packed, cfg_enc);

    const unsigned cb_len = metadata.cb_specific.full_length;
    std::vector<uint8_t> enc_gen_bits(cb_len);
    std::vector<uint8_t> enc_pack_bits(cb_len);
    buf_gen.write_codeblock(enc_gen_bits, 0);
    buf_pack.write_codeblock(enc_pack_bits, 0);
    for (unsigned i = 0; i != cb_len; ++i) {
      ASSERT_EQ(enc_gen_bits[i], enc_pack_bits[i]) << "encoded bit " << i;
    }

    const unsigned     rm_length = ctx.segment_buffer->get_rm_length(i_cb);
    dynamic_bit_buffer out_gen(rm_length);
    dynamic_bit_buffer out_pack(rm_length);
    dynamic_bit_buffer out_gen_on_pack_enc(rm_length);

    rm_gen->rate_match(out_gen, buf_gen, metadata);
    rm_pack->rate_match(out_pack, buf_pack, metadata);
    rm_gen->rate_match(out_gen_on_pack_enc, buf_pack, metadata);

    const RmMismatchReport rep_gen_on_pack = analyze_rm_output(out_gen, out_gen_on_pack_enc);
    const RmMismatchReport rep_pack        = analyze_rm_output(out_gen, out_pack);

    summary += format_rm_report(i_cb, rep_gen_on_pack) + " [gen_RM gen vs gen_RM pack_enc]\n";
    summary += format_rm_report(i_cb, rep_pack) + " [gen_RM gen vs pack_RM pack_enc]\n";
    const RmMismatchReport rep_unpack = [&]() {
      std::vector<uint8_t> bits_gen(rm_length);
      std::vector<uint8_t> bits_pack(rm_length);
      ocuduvec::bit_unpack(bits_gen, out_gen);
      ocuduvec::bit_unpack(bits_pack, out_pack);
      RmMismatchReport r;
      r.nof_bits = rm_length;
      for (unsigned i = 0; i != rm_length; ++i) {
        if (bits_gen[i] == bits_pack[i]) {
          continue;
        }
        ++r.mismatches;
        const unsigned remainder = rm_length % 8;
        const unsigned last_byte_first_bit = (remainder == 0) ? rm_length : (rm_length / 8) * 8;
        if (i >= last_byte_first_bit && remainder != 0) {
          ++r.tail_pad_mismatches;
        }
        if (r.first_positions.size() < 32) {
          r.first_positions.push_back(i);
        }
      }
      return r;
    }();

    if (rep_pack.mismatches != rep_unpack.mismatches) {
      ADD_FAILURE() << "bit_unpack vs bit_buffer extract disagree on mismatch count: "
                    << format_rm_report(i_cb, rep_pack) << " vs " << format_rm_report(i_cb, rep_unpack);
    }

    total_pack_mismatches += rep_pack.mismatches;
    total_tail_pad_only += rep_pack.tail_pad_mismatches;

    global_offset += rm_length;
  }

  EXPECT_EQ(total_pack_mismatches, 0U) << summary;
  if (total_pack_mismatches != 0) {
    EXPECT_EQ(total_tail_pad_only, total_pack_mismatches)
        << "mismatches are not confined to unused last-byte padding bits\n"
        << summary;
  }
}

TEST(LDPCChainRmCompare, GenericVsPackedGeneric_Rb20Cr06Qam64)
{
  const ChainRmContext ctx = make_chain_context();

  auto enc_gen_factory  = create_ldpc_encoder_factory_sw("generic");
  auto enc_pack_factory = create_ldpc_encoder_factory_sw("packed_generic");
  auto rm_gen_factory   = create_ldpc_rate_matcher_factory_sw("generic");
  auto rm_pack_factory  = create_ldpc_rate_matcher_factory_sw("packed_generic");

  auto enc_gen  = enc_gen_factory->create();
  auto enc_pack = enc_pack_factory->create();
  auto rm_gen   = rm_gen_factory->create();
  auto rm_pack  = rm_pack_factory->create();

  for (unsigned i_cb = 0, nof_cb = ctx.segment_buffer->get_nof_codeblocks(); i_cb != nof_cb; ++i_cb) {
    const codeblock_metadata metadata = ctx.segment_buffer->get_cb_metadata(i_cb);

    dynamic_bit_buffer message_packed(ctx.segment_buffer->get_segment_length().value());
    ctx.segment_buffer->read_codeblock(message_packed, ctx.transport_block, i_cb);

    const ldpc_encoder::configuration cfg_enc = {.base_graph   = metadata.tb_common.base_graph,
                                                   .lifting_size = metadata.tb_common.lifting_size};

    const ldpc_encoder_buffer& buf_gen  = enc_gen->encode(message_packed, cfg_enc);
    const ldpc_encoder_buffer& buf_pack = enc_pack->encode(message_packed, cfg_enc);

    const unsigned cb_len = metadata.cb_specific.full_length;
    std::vector<uint8_t> enc_gen_bits(cb_len);
    std::vector<uint8_t> enc_pack_bits(cb_len);
    buf_gen.write_codeblock(enc_gen_bits, 0);
    buf_pack.write_codeblock(enc_pack_bits, 0);
    for (unsigned i = 0; i != cb_len; ++i) {
      ASSERT_EQ(enc_gen_bits[i], enc_pack_bits[i]) << "CB " << i_cb << " encoded bit " << i;
    }

    const unsigned     rm_length = ctx.segment_buffer->get_rm_length(i_cb);
    dynamic_bit_buffer out_gen(rm_length);
    dynamic_bit_buffer out_pack(rm_length);
    rm_gen->rate_match(out_gen, buf_gen, metadata);
    rm_pack->rate_match(out_pack, buf_pack, metadata);

    ASSERT_EQ(out_gen, out_pack) << "CB " << i_cb << " filler=" << metadata.cb_specific.nof_filler_bits
                                  << " rm_len=" << rm_length << " rm_len%8=" << (rm_length % 8)
                                  << " " << format_rm_report(i_cb, analyze_rm_output(out_gen, out_pack));
  }
}

TEST(LDPCChainRmCompare, GenericVsPackedAvx2_Rb20Cr06Qam64)
{
#ifndef __AVX2__
  GTEST_SKIP() << "AVX2 not available";
#endif
  constexpr unsigned nof_rb = 20, nof_layers = 1;
  constexpr float             code_rate = 0.6F;
  constexpr modulation_scheme mod       = modulation_scheme::QAM64;

  constexpr unsigned nof_res = nof_rb * 12 * 12 * nof_layers;
  auto               tbs_bits  = static_cast<unsigned>(nof_res * get_bits_per_symbol(mod) * code_rate);
  unsigned           tbs_bytes = tbs_bits / 8;

  ldpc_base_graph_type bg = ldpc_base_graph_type::BG1;
  if ((tbs_bytes <= 36) || ((tbs_bytes <= 478) && (code_rate <= 0.67F)) || (code_rate <= 0.25F)) {
    bg = ldpc_base_graph_type::BG2;
  }

  segmenter_config cfg_seg = {.base_graph = bg, .rv = 0, .mod = mod, .nof_layers = nof_layers, .nof_ch_symbols = nof_res};

  std::vector<uint8_t> transport_block(tbs_bytes);
  rgen.seed(0);
  std::generate(transport_block.begin(), transport_block.end(), []() { return byte_gen(rgen); });

  auto crc_factory = create_crc_calculator_factory_sw("auto");
  auto seg_tx      = create_ldpc_segmenter_tx_factory_sw(crc_factory)->create();
  auto enc_gen_factory = create_ldpc_encoder_factory_sw("generic");
  auto enc_pack_factory = create_ldpc_encoder_factory_sw("packed_avx2");
  auto rm_gen_factory = create_ldpc_rate_matcher_factory_sw("generic");
  auto rm_pack_factory = create_ldpc_rate_matcher_factory_sw("packed_avx2");

  auto enc_gen = enc_gen_factory->create();
  auto enc_pack = enc_pack_factory->create();
  auto rm_gen = rm_gen_factory->create();
  auto rm_pack = rm_pack_factory->create();

  const ldpc_segmenter_buffer& segment_buffer = seg_tx->new_transmission(transport_block, cfg_seg);

  unsigned total_mismatches = 0;
  for (unsigned i_cb = 0, nof_cb = segment_buffer.get_nof_codeblocks(); i_cb != nof_cb; ++i_cb) {
    codeblock_metadata metadata = segment_buffer.get_cb_metadata(i_cb);

    dynamic_bit_buffer message_packed(segment_buffer.get_segment_length().value());
    segment_buffer.read_codeblock(message_packed, transport_block, i_cb);

    ldpc_encoder::configuration cfg_enc = {.base_graph   = metadata.tb_common.base_graph,
                                             .lifting_size = metadata.tb_common.lifting_size};

    const ldpc_encoder_buffer& buf_gen  = enc_gen->encode(message_packed, cfg_enc);
    const ldpc_encoder_buffer& buf_pack = enc_pack->encode(message_packed, cfg_enc);

    const unsigned rm_length = segment_buffer.get_rm_length(i_cb);
    dynamic_bit_buffer out_gen(rm_length);
    dynamic_bit_buffer out_pack(rm_length);
    rm_gen->rate_match(out_gen, buf_gen, metadata);
    rm_pack->rate_match(out_pack, buf_pack, metadata);

    const RmMismatchReport rep = analyze_rm_output(out_gen, out_pack);
    total_mismatches += rep.mismatches;
    ASSERT_EQ(out_gen, out_pack) << format_rm_report(i_cb, rep);
  }
  EXPECT_EQ(total_mismatches, 0U);
}

