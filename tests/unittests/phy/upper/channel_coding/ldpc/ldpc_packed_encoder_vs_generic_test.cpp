// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

/// \file
/// \brief Correctness tests for packed LDPC encoders (packed_generic, packed_avx2) against the reference
///        ldpc_encoder_generic implementation.
///
/// Two test suites:
///   1. PackedEncoderVsGeneric — exhaustive: every (BG, lifting-size) pair, raw codeblock bits must match.
///   2. PackedEncoderWithRateMatcher — ~1000 configs (BG x Zc x code-rate x modulation x rv) with rate matching in
///      the loop; rate-matched output bits must match exactly.

#include "ocudu/phy/upper/channel_coding/channel_coding_factories.h"
#include "ocudu/phy/upper/channel_coding/ldpc/ldpc.h"
#include "ocudu/phy/upper/channel_coding/ldpc/ldpc_encoder.h"
#include "ocudu/phy/upper/channel_coding/ldpc/ldpc_encoder_buffer.h"
#include "ocudu/phy/upper/channel_coding/ldpc/ldpc_rate_matcher.h"
#include "ocudu/phy/upper/codeblock_metadata.h"
#include "ocudu/ran/sch/modulation_scheme.h"
#include <algorithm>
#include <gtest/gtest.h>
#include <memory>
#include <random>
#include <sstream>
#include <vector>

using namespace ocudu;
using namespace ocudu::ldpc;

// ---------------------------------------------------------------------------
// Shared factory state — instantiated once for the whole translation unit.
// ---------------------------------------------------------------------------
static std::shared_ptr<ldpc_encoder_factory>      s_enc_factory_generic;
static std::shared_ptr<ldpc_encoder_factory>      s_enc_factory_packed_generic;
static std::shared_ptr<ldpc_encoder_factory>      s_enc_factory_packed_avx2;
static std::shared_ptr<ldpc_rate_matcher_factory> s_rm_factory_generic;
static std::shared_ptr<ldpc_rate_matcher_factory> s_rm_factory_packed_generic;
static std::shared_ptr<ldpc_rate_matcher_factory> s_rm_factory_packed_avx2;

// Reused codec instances across all parameterized test cases.
static std::unique_ptr<ldpc_encoder>      s_enc_generic;
static std::unique_ptr<ldpc_encoder>      s_enc_packed_generic;
static std::unique_ptr<ldpc_encoder>      s_enc_packed_avx2;
static std::unique_ptr<ldpc_rate_matcher> s_rm_generic;
static std::unique_ptr<ldpc_rate_matcher> s_rm_packed_generic;
static std::unique_ptr<ldpc_rate_matcher> s_rm_packed_avx2;

// ---------------------------------------------------------------------------
// Random bit generation — deterministic seed.
// ---------------------------------------------------------------------------
static std::mt19937 s_rng(42);

static std::vector<uint8_t> random_message_bytes(unsigned n_bytes)
{
  std::vector<uint8_t>                   buf(n_bytes);
  std::uniform_int_distribution<uint8_t> dist(0, 255);
  for (auto& b : buf)
    b = dist(s_rng);
  return buf;
}

// Build a dynamic_bit_buffer from raw bytes (MSB-first, standard packed representation).
static dynamic_bit_buffer make_message(unsigned n_bits)
{
  unsigned             n_bytes = (n_bits + 7) / 8;
  std::vector<uint8_t> raw     = random_message_bytes(n_bytes);
  dynamic_bit_buffer   msg(n_bits);
  // Copy byte-by-byte via bit_buffer API.
  for (unsigned i = 0; i < n_bits; ++i) {
    unsigned byte_idx = i / 8;
    unsigned bit_idx  = 7 - (i % 8); // MSB-first
    uint8_t  bit      = (raw[byte_idx] >> bit_idx) & 1U;
    msg.insert(bit, i, 1);
  }
  return msg;
}

// Extract the full codeblock as a flat byte vector (1 bit per byte, as returned by write_codeblock).
static std::vector<uint8_t> extract_codeblock(const ldpc_encoder_buffer& buf)
{
  unsigned             len = buf.get_codeblock_length();
  std::vector<uint8_t> bits(len, 0);
  buf.write_codeblock(bits, 0);
  return bits;
}

// ---------------------------------------------------------------------------
// Helper: message length in bits for a given (BG, Zc).
// BG1: K = 22 * Zc — the 2*Zc punctured bits are internal.
// BG2: K = 10 * Zc
// ---------------------------------------------------------------------------
static unsigned msg_bits(ldpc_base_graph_type bg, unsigned Zc)
{
  return (bg == ldpc_base_graph_type::BG1) ? 22U * Zc : 10U * Zc;
}

static std::string bit_mismatch_statistics(const dynamic_bit_buffer& ref,
                                           const dynamic_bit_buffer& dut,
                                           unsigned                  max_positions = 32,
                                           unsigned                  max_bytes     = 16)
{
  std::ostringstream oss;
  const unsigned     nof_bits = std::min<unsigned>(ref.size(), dut.size());

  unsigned              mismatches = 0;
  std::vector<unsigned> positions;
  positions.reserve(max_positions);
  for (unsigned i = 0; i != nof_bits; ++i) {
    const uint8_t rb = ref.extract<uint8_t>(i, 1);
    const uint8_t db = dut.extract<uint8_t>(i, 1);
    if (rb != db) {
      ++mismatches;
      if (positions.size() < max_positions) {
        positions.push_back(i);
      }
    }
  }

  oss << "mismatching_bits=" << mismatches;
  if (!positions.empty()) {
    oss << ", first_positions=[";
    for (unsigned i = 0; i != positions.size(); ++i) {
      if (i != 0) {
        oss << ",";
      }
      oss << positions[i];
    }
    oss << "]";
  }

  auto           ref_bytes = ref.get_buffer();
  auto           dut_bytes = dut.get_buffer();
  const unsigned nof_bytes =
      std::min<unsigned>({max_bytes, static_cast<unsigned>(ref_bytes.size()), static_cast<unsigned>(dut_bytes.size())});
  oss << ", first_byte_xor_nonzero=[";
  bool printed = false;
  for (unsigned i = 0; i != nof_bytes; ++i) {
    const uint8_t x = ref_bytes[i] ^ dut_bytes[i];
    if (x != 0) {
      if (printed) {
        oss << ",";
      }
      oss << i << ":0x" << std::hex << static_cast<unsigned>(x) << std::dec;
      printed = true;
    }
  }
  oss << "]";

  return oss.str();
}

// ---------------------------------------------------------------------------
// Test suite 1: exhaustive encoder-output comparison (no rate matching).
// ---------------------------------------------------------------------------

struct EncoderParam {
  std::string          dut_name; // "packed_generic" or "packed_avx2"
  ldpc_base_graph_type bg;
  lifting_size_t       ls;
};

std::ostream& operator<<(std::ostream& os, const EncoderParam& p)
{
  return os << p.dut_name << "/BG" << (p.bg == ldpc_base_graph_type::BG1 ? 1 : 2) << "/Zc"
            << static_cast<unsigned>(p.ls);
}

class PackedEncoderVsGeneric : public ::testing::TestWithParam<EncoderParam>
{
public:
  static void SetUpTestSuite()
  {
    if (!s_enc_factory_generic) {
      s_enc_factory_generic = create_ldpc_encoder_factory_sw("generic");
      ASSERT_NE(s_enc_factory_generic, nullptr);
    }
    if (!s_enc_factory_packed_generic) {
      s_enc_factory_packed_generic = create_ldpc_encoder_factory_sw("packed_generic");
      ASSERT_NE(s_enc_factory_packed_generic, nullptr);
    }
#ifdef __AVX2__
    if (!s_enc_factory_packed_avx2) {
      s_enc_factory_packed_avx2 = create_ldpc_encoder_factory_sw("packed_avx2");
      ASSERT_NE(s_enc_factory_packed_avx2, nullptr);
    }
#endif

    if (!s_enc_generic) {
      s_enc_generic = s_enc_factory_generic->create();
      ASSERT_NE(s_enc_generic, nullptr);
    }
    if (!s_enc_packed_generic) {
      s_enc_packed_generic = s_enc_factory_packed_generic->create();
      ASSERT_NE(s_enc_packed_generic, nullptr);
    }
#ifdef __AVX2__
    if (!s_enc_packed_avx2) {
      s_enc_packed_avx2 = s_enc_factory_packed_avx2->create();
      ASSERT_NE(s_enc_packed_avx2, nullptr);
    }
#endif
  }
};

TEST_P(PackedEncoderVsGeneric, ExactBitMatch)
{
  const EncoderParam& p = GetParam();

#ifndef __AVX2__
  if (p.dut_name == "packed_avx2") {
    GTEST_SKIP() << "AVX2 not available";
  }
#endif

  auto* enc_ref = s_enc_generic.get();
  auto* enc_dut = (p.dut_name == "packed_generic") ? s_enc_packed_generic.get() : s_enc_packed_avx2.get();
  ASSERT_NE(enc_ref, nullptr);
  ASSERT_NE(enc_dut, nullptr);

  unsigned Zc     = static_cast<unsigned>(p.ls);
  unsigned n_bits = msg_bits(p.bg, Zc);
  // The encoder expects a message exactly as long as BG_K * Zc bits (including filler zeros).
  dynamic_bit_buffer msg = make_message(n_bits);

  ldpc_encoder::configuration cfg;
  cfg.base_graph   = p.bg;
  cfg.lifting_size = p.ls;

  const ldpc_encoder_buffer& buf_ref = enc_ref->encode(msg, cfg);
  const ldpc_encoder_buffer& buf_dut = enc_dut->encode(msg, cfg);

  ASSERT_EQ(buf_ref.get_codeblock_length(), buf_dut.get_codeblock_length()) << "Codeblock length mismatch";

  std::vector<uint8_t> bits_ref = extract_codeblock(buf_ref);
  std::vector<uint8_t> bits_dut = extract_codeblock(buf_dut);

  ASSERT_EQ(bits_ref, bits_dut) << "Encoded codeblock mismatch";
}

// Build the exhaustive parameter list for the encoder comparison.
static std::vector<EncoderParam> build_encoder_params()
{
  std::vector<EncoderParam> out;
  for (const auto& dut : {"packed_generic", "packed_avx2"}) {
    for (auto bg : {ldpc_base_graph_type::BG1, ldpc_base_graph_type::BG2}) {
      for (lifting_size_t ls : all_lifting_sizes) {
        out.push_back({dut, bg, ls});
      }
    }
  }
  return out;
}

INSTANTIATE_TEST_SUITE_P(AllBGsAndLiftingSizes,
                         PackedEncoderVsGeneric,
                         ::testing::ValuesIn(build_encoder_params()),
                         [](const ::testing::TestParamInfo<EncoderParam>& ti) {
                           const EncoderParam& p = ti.param;
                           return p.dut_name + "_BG" + (p.bg == ldpc_base_graph_type::BG1 ? "1" : "2") + "_Zc" +
                                  std::to_string(static_cast<unsigned>(p.ls));
                         });

// ---------------------------------------------------------------------------
// Test suite 1b: Extension nodes comparison (isolate extension region).
// ---------------------------------------------------------------------------

struct ExtensionNodeParam {
  std::string          dut_name; // "packed_generic" or "packed_avx2"
  ldpc_base_graph_type bg;
  lifting_size_t       ls;
};

std::ostream& operator<<(std::ostream& os, const ExtensionNodeParam& p)
{
  return os << p.dut_name << "/BG" << (p.bg == ldpc_base_graph_type::BG1 ? 1 : 2) << "/Zc"
            << static_cast<unsigned>(p.ls);
}

class ExtensionNodesComparison : public ::testing::TestWithParam<ExtensionNodeParam>
{
public:
  static void SetUpTestSuite()
  {
    if (!s_enc_factory_generic) {
      s_enc_factory_generic = create_ldpc_encoder_factory_sw("generic");
      ASSERT_NE(s_enc_factory_generic, nullptr);
    }
    if (!s_enc_factory_packed_generic) {
      s_enc_factory_packed_generic = create_ldpc_encoder_factory_sw("packed_generic");
      ASSERT_NE(s_enc_factory_packed_generic, nullptr);
    }
#ifdef __AVX2__
    if (!s_enc_factory_packed_avx2) {
      s_enc_factory_packed_avx2 = create_ldpc_encoder_factory_sw("packed_avx2");
      ASSERT_NE(s_enc_factory_packed_avx2, nullptr);
    }
#endif

    if (!s_enc_generic) {
      s_enc_generic = s_enc_factory_generic->create();
      ASSERT_NE(s_enc_generic, nullptr);
    }
    if (!s_enc_packed_generic) {
      s_enc_packed_generic = s_enc_factory_packed_generic->create();
      ASSERT_NE(s_enc_packed_generic, nullptr);
    }
#ifdef __AVX2__
    if (!s_enc_packed_avx2) {
      s_enc_packed_avx2 = s_enc_factory_packed_avx2->create();
      ASSERT_NE(s_enc_packed_avx2, nullptr);
    }
#endif
  }
};

TEST_P(ExtensionNodesComparison, ExtensionBitsMatch)
{
  const ExtensionNodeParam& p = GetParam();

#ifndef __AVX2__
  if (p.dut_name == "packed_avx2") {
    GTEST_SKIP() << "AVX2 not available";
  }
#endif

  auto* enc_ref = s_enc_generic.get();
  auto* enc_dut = (p.dut_name == "packed_generic") ? s_enc_packed_generic.get() : s_enc_packed_avx2.get();
  ASSERT_NE(enc_ref, nullptr);
  ASSERT_NE(enc_dut, nullptr);

  unsigned           Zc     = static_cast<unsigned>(p.ls);
  unsigned           n_bits = msg_bits(p.bg, Zc);
  dynamic_bit_buffer msg    = make_message(n_bits);

  ldpc_encoder::configuration cfg;
  cfg.base_graph   = p.bg;
  cfg.lifting_size = p.ls;

  const ldpc_encoder_buffer& buf_ref = enc_ref->encode(msg, cfg);
  const ldpc_encoder_buffer& buf_dut = enc_dut->encode(msg, cfg);

  // Extract extension node region.
  // Extension region starts after: K_base*Zc (systematic) + 2*Zc (spacing) + 4*Zc (core parity).
  unsigned K_base        = (p.bg == ldpc_base_graph_type::BG1) ? 22U : 10U;
  unsigned ext_start_bit = (K_base + 2 + 4) * Zc;
  unsigned ext_num_bits  = buf_ref.get_codeblock_length() - ext_start_bit;

  std::vector<uint8_t> ext_ref(ext_num_bits);
  std::vector<uint8_t> ext_dut(ext_num_bits);

  buf_ref.write_codeblock(ext_ref, ext_start_bit);
  buf_dut.write_codeblock(ext_dut, ext_start_bit);

  ASSERT_EQ(ext_ref, ext_dut) << "Extension node bits mismatch (starting at bit " << ext_start_bit << ")";
}

static std::vector<ExtensionNodeParam> build_extension_params()
{
  std::vector<ExtensionNodeParam> out;
  for (const auto& dut : {"packed_generic", "packed_avx2"}) {
    for (auto bg : {ldpc_base_graph_type::BG1, ldpc_base_graph_type::BG2}) {
      for (lifting_size_t ls : all_lifting_sizes) {
        out.push_back({dut, bg, ls});
      }
    }
  }
  return out;
}

INSTANTIATE_TEST_SUITE_P(ExtensionNodesAllBGsAndLiftingSizes,
                         ExtensionNodesComparison,
                         ::testing::ValuesIn(build_extension_params()),
                         [](const ::testing::TestParamInfo<ExtensionNodeParam>& ti) {
                           const ExtensionNodeParam& p = ti.param;
                           return p.dut_name + "_BG" + (p.bg == ldpc_base_graph_type::BG1 ? "1" : "2") + "_Zc" +
                                  std::to_string(static_cast<unsigned>(p.ls));
                         });

// ---------------------------------------------------------------------------
// Test suite 1c: Core parity bits comparison (isolate core parity region).
// ---------------------------------------------------------------------------

struct CoreParityParam {
  std::string          dut_name; // "packed_generic" or "packed_avx2"
  ldpc_base_graph_type bg;
  lifting_size_t       ls;
};

std::ostream& operator<<(std::ostream& os, const CoreParityParam& p)
{
  return os << p.dut_name << "/BG" << (p.bg == ldpc_base_graph_type::BG1 ? 1 : 2) << "/Zc"
            << static_cast<unsigned>(p.ls);
}

class CoreParityComparison : public ::testing::TestWithParam<CoreParityParam>
{
public:
  static void SetUpTestSuite()
  {
    if (!s_enc_factory_generic) {
      s_enc_factory_generic = create_ldpc_encoder_factory_sw("generic");
      ASSERT_NE(s_enc_factory_generic, nullptr);
    }
    if (!s_enc_factory_packed_generic) {
      s_enc_factory_packed_generic = create_ldpc_encoder_factory_sw("packed_generic");
      ASSERT_NE(s_enc_factory_packed_generic, nullptr);
    }
#ifdef __AVX2__
    if (!s_enc_factory_packed_avx2) {
      s_enc_factory_packed_avx2 = create_ldpc_encoder_factory_sw("packed_avx2");
      ASSERT_NE(s_enc_factory_packed_avx2, nullptr);
    }
#endif

    if (!s_enc_generic) {
      s_enc_generic = s_enc_factory_generic->create();
      ASSERT_NE(s_enc_generic, nullptr);
    }
    if (!s_enc_packed_generic) {
      s_enc_packed_generic = s_enc_factory_packed_generic->create();
      ASSERT_NE(s_enc_packed_generic, nullptr);
    }
#ifdef __AVX2__
    if (!s_enc_packed_avx2) {
      s_enc_packed_avx2 = s_enc_factory_packed_avx2->create();
      ASSERT_NE(s_enc_packed_avx2, nullptr);
    }
#endif
  }
};

TEST_P(CoreParityComparison, CoreParityBitsMatch)
{
  const CoreParityParam& p = GetParam();

#ifndef __AVX2__
  if (p.dut_name == "packed_avx2") {
    GTEST_SKIP() << "AVX2 not available";
  }
#endif

  auto* enc_ref = s_enc_generic.get();
  auto* enc_dut = (p.dut_name == "packed_generic") ? s_enc_packed_generic.get() : s_enc_packed_avx2.get();
  ASSERT_NE(enc_ref, nullptr);
  ASSERT_NE(enc_dut, nullptr);

  unsigned           Zc     = static_cast<unsigned>(p.ls);
  unsigned           n_bits = msg_bits(p.bg, Zc);
  dynamic_bit_buffer msg    = make_message(n_bits);

  ldpc_encoder::configuration cfg;
  cfg.base_graph   = p.bg;
  cfg.lifting_size = p.ls;

  const ldpc_encoder_buffer& buf_ref = enc_ref->encode(msg, cfg);
  const ldpc_encoder_buffer& buf_dut = enc_dut->encode(msg, cfg);

  // Extract core parity region.
  // Core parity region: from (K_base+2)*Zc to (K_base+2+4)*Zc.
  unsigned K_base         = (p.bg == ldpc_base_graph_type::BG1) ? 22U : 10U;
  unsigned core_start_bit = (K_base + 2) * Zc;
  unsigned core_num_bits  = 4 * Zc;

  std::vector<uint8_t> core_ref(core_num_bits);
  std::vector<uint8_t> core_dut(core_num_bits);

  buf_ref.write_codeblock(core_ref, core_start_bit);
  buf_dut.write_codeblock(core_dut, core_start_bit);

  ASSERT_EQ(core_ref, core_dut) << "Core parity bits mismatch (starting at bit " << core_start_bit << ")";
}

static std::vector<CoreParityParam> build_core_parity_params()
{
  std::vector<CoreParityParam> out;
  for (const auto& dut : {"packed_generic", "packed_avx2"}) {
    for (auto bg : {ldpc_base_graph_type::BG1, ldpc_base_graph_type::BG2}) {
      for (lifting_size_t ls : all_lifting_sizes) {
        out.push_back({dut, bg, ls});
      }
    }
  }
  return out;
}

INSTANTIATE_TEST_SUITE_P(CoreParityAllBGsAndLiftingSizes,
                         CoreParityComparison,
                         ::testing::ValuesIn(build_core_parity_params()),
                         [](const ::testing::TestParamInfo<CoreParityParam>& ti) {
                           const CoreParityParam& p = ti.param;
                           return p.dut_name + "_BG" + (p.bg == ldpc_base_graph_type::BG1 ? "1" : "2") + "_Zc" +
                                  std::to_string(static_cast<unsigned>(p.ls));
                         });

// ---------------------------------------------------------------------------
// Test suite 2: ~1000 configurations with rate matching.
// ---------------------------------------------------------------------------

struct RmParam {
  std::string          dut_name; // "packed_generic" or "packed_avx2"
  ldpc_base_graph_type bg;
  lifting_size_t       ls;
  modulation_scheme    mod;
  unsigned             rv;
  float                code_rate; // target rate for computing rm_length
  unsigned             nof_filler_bits;
  unsigned             nref; // buffer size: 0 = unlimited, or [2*N/3, N]
};

std::ostream& operator<<(std::ostream& os, const RmParam& p)
{
  return os << p.dut_name << "/BG" << (p.bg == ldpc_base_graph_type::BG1 ? 1 : 2) << "/Zc"
            << static_cast<unsigned>(p.ls) << "/mod" << to_string(p.mod) << "/rv" << p.rv << "/cr" << p.code_rate
            << "/filler" << p.nof_filler_bits << "/nref" << p.nref;
}

class PackedEncoderWithRateMatcher : public ::testing::TestWithParam<RmParam>
{
public:
  static void SetUpTestSuite()
  {
    if (!s_enc_factory_generic) {
      s_enc_factory_generic = create_ldpc_encoder_factory_sw("generic");
      ASSERT_NE(s_enc_factory_generic, nullptr);
    }
    if (!s_enc_factory_packed_generic) {
      s_enc_factory_packed_generic = create_ldpc_encoder_factory_sw("packed_generic");
      ASSERT_NE(s_enc_factory_packed_generic, nullptr);
    }
    if (!s_rm_factory_generic) {
      s_rm_factory_generic = create_ldpc_rate_matcher_factory_sw("generic");
      ASSERT_NE(s_rm_factory_generic, nullptr);
    }
    if (!s_rm_factory_packed_generic) {
      s_rm_factory_packed_generic = create_ldpc_rate_matcher_factory_sw("packed_generic");
      ASSERT_NE(s_rm_factory_packed_generic, nullptr);
    }
#ifdef __AVX2__
    if (!s_enc_factory_packed_avx2) {
      s_enc_factory_packed_avx2 = create_ldpc_encoder_factory_sw("packed_avx2");
      ASSERT_NE(s_enc_factory_packed_avx2, nullptr);
    }
    if (!s_rm_factory_packed_avx2) {
      s_rm_factory_packed_avx2 = create_ldpc_rate_matcher_factory_sw("packed_avx2");
      ASSERT_NE(s_rm_factory_packed_avx2, nullptr);
    }
#endif

    if (!s_enc_generic) {
      s_enc_generic = s_enc_factory_generic->create();
      ASSERT_NE(s_enc_generic, nullptr);
    }
    if (!s_enc_packed_generic) {
      s_enc_packed_generic = s_enc_factory_packed_generic->create();
      ASSERT_NE(s_enc_packed_generic, nullptr);
    }
    if (!s_rm_generic) {
      s_rm_generic = s_rm_factory_generic->create();
      ASSERT_NE(s_rm_generic, nullptr);
    }
    if (!s_rm_packed_generic) {
      s_rm_packed_generic = s_rm_factory_packed_generic->create();
      ASSERT_NE(s_rm_packed_generic, nullptr);
    }
#ifdef __AVX2__
    if (!s_enc_packed_avx2) {
      s_enc_packed_avx2 = s_enc_factory_packed_avx2->create();
      ASSERT_NE(s_enc_packed_avx2, nullptr);
    }
    if (!s_rm_packed_avx2) {
      s_rm_packed_avx2 = s_rm_factory_packed_avx2->create();
      ASSERT_NE(s_rm_packed_avx2, nullptr);
    }
#endif
  }
};

TEST_P(PackedEncoderWithRateMatcher, ExactBitMatch)
{
  const RmParam& p = GetParam();

#ifndef __AVX2__
  if (p.dut_name == "packed_avx2") {
    GTEST_SKIP() << "AVX2 not available";
  }
#endif

  auto* enc_ref = s_enc_generic.get();
  auto* enc_dut = (p.dut_name == "packed_generic") ? s_enc_packed_generic.get() : s_enc_packed_avx2.get();
  auto* rm_ref  = s_rm_generic.get();
  auto* rm_dut  = (p.dut_name == "packed_generic") ? s_rm_packed_generic.get() : s_rm_packed_avx2.get();
  ASSERT_NE(enc_ref, nullptr);
  ASSERT_NE(enc_dut, nullptr);
  ASSERT_NE(rm_ref, nullptr);
  ASSERT_NE(rm_dut, nullptr);

  unsigned           Zc     = static_cast<unsigned>(p.ls);
  unsigned           n_bits = msg_bits(p.bg, Zc);
  dynamic_bit_buffer msg    = make_message(n_bits);

  // Per TS38.212, filler bits are appended at the end of the message and must be zero.
  for (unsigned i = n_bits - p.nof_filler_bits; i != n_bits; ++i) {
    msg.insert(0U, i, 1);
  }

  ldpc_encoder::configuration enc_cfg;
  enc_cfg.base_graph   = p.bg;
  enc_cfg.lifting_size = p.ls;

  // Determine full codeblock length (after encoding, before rate-matching).
  // BG1: 66 * Zc  (N_FULL = 68, minus 2 punctured = 66)
  // BG2: 50 * Zc  (N_FULL = 52, minus 2 punctured = 50)
  unsigned full_cb_bits = (p.bg == ldpc_base_graph_type::BG1) ? 66U * Zc : 50U * Zc;

  // Derive a rate-matched length from code_rate, clipped to valid range and
  // rounded down to a multiple of q_m so the bit interleaver input is always aligned.
  const unsigned q_m       = get_bits_per_symbol(p.mod);
  unsigned       rm_length = static_cast<unsigned>(p.code_rate * static_cast<float>(full_cb_bits));
  rm_length                = std::max(rm_length, q_m);
  rm_length                = std::min(rm_length, full_cb_bits);
  rm_length -= rm_length % q_m; // align down to multiple of q_m

  // Build minimal codeblock_metadata for the rate matcher.
  codeblock_metadata meta;
  meta.tb_common.base_graph        = p.bg;
  meta.tb_common.lifting_size      = p.ls;
  meta.tb_common.rv                = p.rv;
  meta.tb_common.mod               = p.mod;
  meta.tb_common.Nref              = p.nref;
  meta.tb_common.cw_length         = rm_length;
  meta.cb_specific.full_length     = full_cb_bits;
  meta.cb_specific.rm_length       = rm_length;
  meta.cb_specific.nof_filler_bits = p.nof_filler_bits;

  dynamic_bit_buffer out_ref(rm_length);
  dynamic_bit_buffer out_dut(rm_length);

  const ldpc_encoder_buffer& buf_ref = enc_ref->encode(msg, enc_cfg);
  rm_ref->rate_match(out_ref, buf_ref, meta);

  const ldpc_encoder_buffer& buf_dut = enc_dut->encode(msg, enc_cfg);
  rm_dut->rate_match(out_dut, buf_dut, meta);

  ASSERT_EQ(out_ref, out_dut) << "Rate-matched output mismatch: " << bit_mismatch_statistics(out_ref, out_dut);
}

// Generate ~1000 rate-matcher test configs.
static std::vector<RmParam> build_rm_params()
{
  std::vector<RmParam> out;

  static const lifting_size_t probe_ls[] = {LS2,   LS3,   LS4,   LS5,   LS6,   LS7,   LS8,   LS9,   LS10,  LS11,  LS12,
                                            LS13,  LS14,  LS15,  LS16,  LS18,  LS20,  LS22,  LS24,  LS26,  LS28,  LS30,
                                            LS32,  LS36,  LS40,  LS44,  LS48,  LS52,  LS56,  LS60,  LS64,  LS72,  LS80,
                                            LS88,  LS96,  LS104, LS112, LS120, LS128, LS144, LS160, LS176, LS192, LS208,
                                            LS224, LS240, LS256, LS288, LS320, LS352, LS384};

  static const modulation_scheme mods[] = {
      modulation_scheme::QPSK, modulation_scheme::QAM16, modulation_scheme::QAM64, modulation_scheme::QAM256};
  static const unsigned rvs[] = {0, 1, 2, 3};

  // All test cases use random code rates from 0.05 to 0.95 with random Nref variation.
  std::vector<RmParam>                    trimmed;
  static constexpr unsigned               RANDOM_CASES = 1000000;
  std::mt19937                            cfg_rng(0xc0ffeeu);
  std::uniform_int_distribution<unsigned> bg_dist(0, 1);
  std::uniform_int_distribution<unsigned> ls_dist(0, std::size(probe_ls) - 1);
  std::uniform_int_distribution<unsigned> mod_dist(0, std::size(mods) - 1);
  std::uniform_int_distribution<unsigned> rv_dist(0, std::size(rvs) - 1);
  std::uniform_real_distribution<float>   cr_dist(0.05F, 0.95F);

  trimmed.reserve(trimmed.size() + RANDOM_CASES);
  for (unsigned i = 0; i != RANDOM_CASES; ++i) {
    const char*          dut = ((i & 1U) == 0U) ? "packed_generic" : "packed_avx2";
    ldpc_base_graph_type bg  = (bg_dist(cfg_rng) == 0U) ? ldpc_base_graph_type::BG1 : ldpc_base_graph_type::BG2;
    lifting_size_t       ls  = probe_ls[ls_dist(cfg_rng)];
    modulation_scheme    mod = mods[mod_dist(cfg_rng)];
    unsigned             rv  = rvs[rv_dist(cfg_rng)];
    float                cr  = cr_dist(cfg_rng);

    const unsigned Zc                  = static_cast<unsigned>(ls);
    const unsigned full_cb_bits        = (bg == ldpc_base_graph_type::BG1) ? 66U * Zc : 50U * Zc;
    const unsigned nof_systematic_bits = ((bg == ldpc_base_graph_type::BG1) ? (22U - 2U) : (10U - 2U)) * Zc;
    std::uniform_int_distribution<unsigned> filler_dist(1, nof_systematic_bits - 1);
    unsigned                                filler_bits = filler_dist(cfg_rng);
    // Vary Nref: 50% unlimited (0), 50% in range [2*N/3, N]
    std::bernoulli_distribution use_limited_buf(0.5);
    unsigned                    nref_val = 0;
    if (use_limited_buf(cfg_rng)) {
      unsigned                                min_nref = (2U * full_cb_bits) / 3U;
      std::uniform_int_distribution<unsigned> nref_dist(min_nref, full_cb_bits);
      nref_val = nref_dist(cfg_rng);
    }

    trimmed.push_back({dut, bg, ls, mod, rv, cr, filler_bits, nref_val});
  }

  return trimmed;
}

INSTANTIATE_TEST_SUITE_P(RateMatcherConfigs,
                         PackedEncoderWithRateMatcher,
                         ::testing::ValuesIn(build_rm_params()),
                         [](const ::testing::TestParamInfo<RmParam>& ti) {
                           const RmParam& p = ti.param;
                           std::string    cr_tag;
                           if (p.code_rate == 0.2F) {
                             cr_tag = "20";
                           } else if (p.code_rate == 0.5F) {
                             cr_tag = "50";
                           } else if (p.code_rate == 0.75F) {
                             cr_tag = "75";
                           } else if (p.code_rate == 0.85F) {
                             cr_tag = "85";
                           } else {
                             cr_tag = "95";
                           }
                           return p.dut_name + "_BG" + (p.bg == ldpc_base_graph_type::BG1 ? "1" : "2") + "_Zc" +
                                  std::to_string(static_cast<unsigned>(p.ls)) + "_mod" + std::string(to_string(p.mod)) +
                                  "_rv" + std::to_string(p.rv) + "_cr" + cr_tag + "_f" +
                                  std::to_string(p.nof_filler_bits) + "_i" + std::to_string(ti.index);
                         });
