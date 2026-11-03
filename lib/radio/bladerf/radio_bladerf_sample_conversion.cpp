// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#include "radio_bladerf_sample_conversion.h"
#include "ocudu/gateways/baseband/buffer/baseband_gateway_buffer_reader.h"
#include "ocudu/gateways/baseband/buffer/baseband_gateway_buffer_writer.h"
#include "ocudu/support/ocudu_assert.h"

#if defined(__AVX2__)
#include <immintrin.h>
#endif // defined(__AVX2__)

#if defined(__ARM_NEON)
#include <arm_neon.h>
#endif // defined(__ARM_NEON)

using namespace ocudu;

/// Scaling factor equivalent to a shift left by \ref bladerf_q11_shift bits.
static constexpr int bladerf_q11_scaling = 1 << bladerf_q11_shift;

/// Returns the I and Q components of a complex 16-bit buffer as consecutive 16-bit integers.
static const int16_t* to_components(const ci16_t* samples)
{
  return reinterpret_cast<const int16_t*>(samples);
}

/// Returns the I and Q components of a complex 16-bit buffer as consecutive 16-bit integers.
static int16_t* to_components(ci16_t* samples)
{
  return reinterpret_cast<int16_t*>(samples);
}

/// Returns a component scaled down to Q11, rounding towards minus infinity.
static int16_t to_q11(int16_t value)
{
  // Signed right shifts are arithmetic on the supported compilers.
  return static_cast<int16_t>(value >> bladerf_q11_shift);
}

/// Returns a Q11 component scaled up to full scale.
static int16_t from_q11(int16_t value)
{
  return static_cast<int16_t>(value * bladerf_q11_scaling);
}

/// Converts \c nof_samples samples of a single channel. The interleaved layout equals the complex layout.
static void convert_tx_1ch(int16_t* out, const ci16_t* in, unsigned nof_samples)
{
  const int16_t* x   = to_components(in);
  unsigned       len = 2 * nof_samples;
  unsigned       i   = 0;

#if defined(__AVX2__)
  // Process 16 components, 8 samples, per iteration.
  for (unsigned i_end = (len / 16) * 16; i != i_end; i += 16) {
    __m256i v = _mm256_loadu_si256(reinterpret_cast<const __m256i*>(x + i));
    _mm256_storeu_si256(reinterpret_cast<__m256i*>(out + i), _mm256_srai_epi16(v, bladerf_q11_shift));
  }
#endif // defined(__AVX2__)

#if defined(__ARM_NEON)
  // Process 8 components, 4 samples, per iteration.
  for (unsigned i_end = (len / 8) * 8; i != i_end; i += 8) {
    vst1q_s16(out + i, vshrq_n_s16(vld1q_s16(x + i), bladerf_q11_shift));
  }
#endif // defined(__ARM_NEON)

  for (; i != len; ++i) {
    out[i] = to_q11(x[i]);
  }
}

/// Converts and interleaves \c nof_samples samples of two channels.
static void convert_tx_2ch(int16_t* out, const ci16_t* in0, const ci16_t* in1, unsigned nof_samples)
{
  const int16_t* x0 = to_components(in0);
  const int16_t* x1 = to_components(in1);
  unsigned       i  = 0;

#if defined(__AVX2__)
  // Process 8 samples per channel per iteration. A 32-bit element holds one complex sample.
  for (unsigned i_end = (nof_samples / 8) * 8; i != i_end; i += 8) {
    __m256i a = _mm256_srai_epi16(_mm256_loadu_si256(reinterpret_cast<const __m256i*>(x0 + 2 * i)), bladerf_q11_shift);
    __m256i b = _mm256_srai_epi16(_mm256_loadu_si256(reinterpret_cast<const __m256i*>(x1 + 2 * i)), bladerf_q11_shift);

    // The unpacks interleave within each 128-bit lane: lo = a0 b0 a1 b1 | a4 b4 a5 b5, hi = a2 b2 a3 b3 | a6 b6 a7 b7.
    __m256i lo = _mm256_unpacklo_epi32(a, b);
    __m256i hi = _mm256_unpackhi_epi32(a, b);

    // The lane permutes restore the sample order.
    _mm256_storeu_si256(reinterpret_cast<__m256i*>(out + 4 * i), _mm256_permute2x128_si256(lo, hi, 0x20));
    _mm256_storeu_si256(reinterpret_cast<__m256i*>(out + 4 * i + 16), _mm256_permute2x128_si256(lo, hi, 0x31));
  }
#endif // defined(__AVX2__)

#if defined(__ARM_NEON)
  // Process 4 samples per channel per iteration. The two-element store interleaves the 32-bit samples.
  for (unsigned i_end = (nof_samples / 4) * 4; i != i_end; i += 4) {
    int32x4x2_t v;
    v.val[0] = vreinterpretq_s32_s16(vshrq_n_s16(vld1q_s16(x0 + 2 * i), bladerf_q11_shift));
    v.val[1] = vreinterpretq_s32_s16(vshrq_n_s16(vld1q_s16(x1 + 2 * i), bladerf_q11_shift));
    vst2q_s32(reinterpret_cast<int32_t*>(out + 4 * i), v);
  }
#endif // defined(__ARM_NEON)

  for (; i != nof_samples; ++i) {
    out[4 * i]     = to_q11(x0[2 * i]);
    out[4 * i + 1] = to_q11(x0[2 * i + 1]);
    out[4 * i + 2] = to_q11(x1[2 * i]);
    out[4 * i + 3] = to_q11(x1[2 * i + 1]);
  }
}

/// Converts \c nof_samples samples of a single channel. The interleaved layout equals the complex layout.
static void convert_rx_1ch(ci16_t* out, const int16_t* in, unsigned nof_samples)
{
  int16_t* z   = to_components(out);
  unsigned len = 2 * nof_samples;
  unsigned i   = 0;

#if defined(__AVX2__)
  // Process 16 components, 8 samples, per iteration.
  for (unsigned i_end = (len / 16) * 16; i != i_end; i += 16) {
    __m256i v = _mm256_loadu_si256(reinterpret_cast<const __m256i*>(in + i));
    _mm256_storeu_si256(reinterpret_cast<__m256i*>(z + i), _mm256_slli_epi16(v, bladerf_q11_shift));
  }
#endif // defined(__AVX2__)

#if defined(__ARM_NEON)
  // Process 8 components, 4 samples, per iteration.
  for (unsigned i_end = (len / 8) * 8; i != i_end; i += 8) {
    vst1q_s16(z + i, vshlq_n_s16(vld1q_s16(in + i), bladerf_q11_shift));
  }
#endif // defined(__ARM_NEON)

  for (; i != len; ++i) {
    z[i] = from_q11(in[i]);
  }
}

/// Deinterleaves and converts \c nof_samples samples of two channels.
static void convert_rx_2ch(ci16_t* out0, ci16_t* out1, const int16_t* in, unsigned nof_samples)
{
  int16_t* z0 = to_components(out0);
  int16_t* z1 = to_components(out1);
  unsigned i  = 0;

#if defined(__AVX2__)
  // Gathers the even 32-bit elements in the lower lane and the odd ones in the upper lane.
  const __m256i deinterleave = _mm256_setr_epi32(0, 2, 4, 6, 1, 3, 5, 7);

  // Process 8 samples per channel per iteration. A 32-bit element holds one complex sample.
  for (unsigned i_end = (nof_samples / 8) * 8; i != i_end; i += 8) {
    __m256i v0 = _mm256_slli_epi16(_mm256_loadu_si256(reinterpret_cast<const __m256i*>(in + 4 * i)), bladerf_q11_shift);
    __m256i v1 =
        _mm256_slli_epi16(_mm256_loadu_si256(reinterpret_cast<const __m256i*>(in + 4 * i + 16)), bladerf_q11_shift);

    // After the permutes: v0 = a0 a1 a2 a3 | b0 b1 b2 b3, v1 = a4 a5 a6 a7 | b4 b5 b6 b7.
    v0 = _mm256_permutevar8x32_epi32(v0, deinterleave);
    v1 = _mm256_permutevar8x32_epi32(v1, deinterleave);

    _mm256_storeu_si256(reinterpret_cast<__m256i*>(z0 + 2 * i), _mm256_permute2x128_si256(v0, v1, 0x20));
    _mm256_storeu_si256(reinterpret_cast<__m256i*>(z1 + 2 * i), _mm256_permute2x128_si256(v0, v1, 0x31));
  }
#endif // defined(__AVX2__)

#if defined(__ARM_NEON)
  // Process 4 samples per channel per iteration. The two-element load deinterleaves the 32-bit samples.
  for (unsigned i_end = (nof_samples / 4) * 4; i != i_end; i += 4) {
    int32x4x2_t v = vld2q_s32(reinterpret_cast<const int32_t*>(in + 4 * i));
    vst1q_s16(z0 + 2 * i, vshlq_n_s16(vreinterpretq_s16_s32(v.val[0]), bladerf_q11_shift));
    vst1q_s16(z1 + 2 * i, vshlq_n_s16(vreinterpretq_s16_s32(v.val[1]), bladerf_q11_shift));
  }
#endif // defined(__ARM_NEON)

  for (; i != nof_samples; ++i) {
    z0[2 * i]     = from_q11(in[4 * i]);
    z0[2 * i + 1] = from_q11(in[4 * i + 1]);
    z1[2 * i]     = from_q11(in[4 * i + 2]);
    z1[2 * i + 1] = from_q11(in[4 * i + 3]);
  }
}

void ocudu::convert_ci16_to_bladerf_q11(span<int16_t>                         dst,
                                        const baseband_gateway_buffer_reader& src,
                                        unsigned                              offset,
                                        unsigned                              nof_samples)
{
  unsigned nof_channels = src.get_nof_channels();
  ocudu_assert(dst.size() >= 2 * nof_samples * nof_channels,
               "Destination size (i.e., {}) is not sufficient for {} samples and {} channels.",
               dst.size(),
               nof_samples,
               nof_channels);

  if (nof_channels == 1) {
    convert_tx_1ch(dst.data(), src[0].subspan(offset, nof_samples).data(), nof_samples);
    return;
  }

  if (nof_channels == 2) {
    convert_tx_2ch(dst.data(),
                   src[0].subspan(offset, nof_samples).data(),
                   src[1].subspan(offset, nof_samples).data(),
                   nof_samples);
    return;
  }

  for (unsigned i_channel = 0; i_channel != nof_channels; ++i_channel) {
    span<const ci16_t> channel = src[i_channel].subspan(offset, nof_samples);
    int16_t*           out     = dst.data() + 2 * i_channel;
    for (unsigned i_sample = 0; i_sample != nof_samples; ++i_sample) {
      out[0] = to_q11(channel[i_sample].real());
      out[1] = to_q11(channel[i_sample].imag());
      out += 2 * nof_channels;
    }
  }
}

void ocudu::convert_bladerf_q11_to_ci16(baseband_gateway_buffer_writer& dst,
                                        unsigned                        offset,
                                        span<const int16_t>             src,
                                        unsigned                        nof_samples)
{
  unsigned nof_channels = dst.get_nof_channels();
  ocudu_assert(src.size() >= 2 * nof_samples * nof_channels,
               "Source size (i.e., {}) is not sufficient for {} samples and {} channels.",
               src.size(),
               nof_samples,
               nof_channels);

  if (nof_channels == 1) {
    convert_rx_1ch(dst[0].subspan(offset, nof_samples).data(), src.data(), nof_samples);
    return;
  }

  if (nof_channels == 2) {
    convert_rx_2ch(dst[0].subspan(offset, nof_samples).data(),
                   dst[1].subspan(offset, nof_samples).data(),
                   src.data(),
                   nof_samples);
    return;
  }

  for (unsigned i_channel = 0; i_channel != nof_channels; ++i_channel) {
    span<ci16_t>   channel = dst[i_channel].subspan(offset, nof_samples);
    const int16_t* in      = src.data() + 2 * i_channel;
    for (unsigned i_sample = 0; i_sample != nof_samples; ++i_sample) {
      channel[i_sample] = {from_q11(in[0]), from_q11(in[1])};
      in += 2 * nof_channels;
    }
  }
}
