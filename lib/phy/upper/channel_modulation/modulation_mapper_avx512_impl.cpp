// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#include "modulation_mapper_avx512_impl.h"
#include "ocudu/ocuduvec/bit.h"
#include <immintrin.h>

using namespace ocudu;

/// \brief Implements a generic QAM modulator using AVX512 instruction sets.
///
/// It modulates 64 symbols in every call. Modulates the bits contained in \c input. Each byte in \c input corresponds
/// to a symbol.
///
/// \tparam QM Modulation order.
/// \param[out] output Pointer to store the modulated symbols.
/// \param[in]  input  Data to modulate. Only the QM least significant bits contain information.
template <unsigned QM>
void generic_modulator(ci8_t* output, __m512i input)
{
  // Permute indices for interleaving the first 64 resultant values.
  static constexpr int8_t idx_[64] = {0,  64, 1,  65, 2,  66, 3,  67, 4,  68, 5,  69, 6,  70, 7,  71,
                                      8,  72, 9,  73, 10, 74, 11, 75, 12, 76, 13, 77, 14, 78, 15, 79,
                                      16, 80, 17, 81, 18, 82, 19, 83, 20, 84, 21, 85, 22, 86, 23, 87,
                                      24, 88, 25, 89, 26, 90, 27, 91, 28, 92, 29, 93, 30, 94, 31, 95};
  // Permute indices for interleaving the last 64 resultant values.
  static constexpr int8_t idx2_[64] = {32, 96,  33, 97,  34, 98,  35, 99,  36, 100, 37, 101, 38, 102, 39, 103,
                                       40, 104, 41, 105, 42, 106, 43, 107, 44, 108, 45, 109, 46, 110, 47, 111,
                                       48, 112, 49, 113, 50, 114, 51, 115, 52, 116, 53, 117, 54, 118, 55, 119,
                                       56, 120, 57, 121, 58, 122, 59, 123, 60, 124, 61, 125, 62, 126, 63, 127};

  // Load permute indices into AVX512 registers.
  __m512i idx  = _mm512_loadu_si512(idx_);
  __m512i idx2 = _mm512_loadu_si512(idx2_);

  __m512i offset = _mm512_set1_epi8(-1);
  __m512i real   = _mm512_setzero_si512();
  __m512i imag   = _mm512_setzero_si512();
  for (unsigned j = 0, j_end = QM / 2; j != j_end; ++j) {
    real   = _mm512_add_epi8(real, offset);
    imag   = _mm512_add_epi8(imag, offset);
    offset = _mm512_add_epi8(offset, offset);

    __mmask64 real_mask = _mm512_cmp_epi8_mask(
        _mm512_and_si512(_mm512_set1_epi8((1U << (2U * j + 1U))), input), _mm512_setzero_si512(), _MM_CMPINT_EQ);
    __mmask64 imag_mask = _mm512_cmp_epi8_mask(
        _mm512_and_si512(_mm512_set1_epi8((1U << (2U * j + 0U))), input), _mm512_setzero_si512(), _MM_CMPINT_EQ);

    __m512i real_n = _mm512_sub_epi8(_mm512_setzero_si512(), real);
    __m512i imag_n = _mm512_sub_epi8(_mm512_setzero_si512(), imag);
    real           = _mm512_mask_blend_epi8(real_mask, real, real_n);
    imag           = _mm512_mask_blend_epi8(imag_mask, imag, imag_n);
  }

  __m512i s1 = _mm512_permutex2var_epi8(real, idx, imag);
  __m512i s2 = _mm512_permutex2var_epi8(real, idx2, imag);

  _mm512_storeu_si512(output, s1);
  _mm512_storeu_si512(output + 32, s2);
}

/// \brief Implements a generic QAM modulator for 16-bit symbol indices using AVX512 instruction sets.
///
/// It modulates 32 symbols in every call. Each 16-bit lane in \c input corresponds to a symbol. The real part is
/// computed in the low byte and the imaginary part in the high byte of each lane, so the result is directly laid out
/// as 32 consecutive \c ci8_t symbols.
///
/// \tparam QM Modulation order.
/// \param[in] input Data to modulate. Only the QM least significant bits of each 16-bit lane contain information.
/// \return The 32 modulated symbols.
template <unsigned QM>
__m512i generic_modulator_epi16(__m512i input)
{
  static_assert((QM % 2 == 0) && (QM <= 14), "The amplitude must fit in a signed 8-bit integer.");

  const __m512i zero = _mm512_setzero_si512();
  __m512i       real = zero;
  // The imaginary part is accumulated pre-shifted by 8 bits, as negation commutes with the shift modulo 2^16.
  __m512i imag = zero;
  for (unsigned j = 0, j_end = QM / 2; j != j_end; ++j) {
    real = _mm512_add_epi16(real, _mm512_set1_epi16(static_cast<int16_t>(-(1 << j))));
    imag = _mm512_add_epi16(imag, _mm512_set1_epi16(static_cast<int16_t>(-(1 << (j + 8)))));

    __mmask32 real_mask = _mm512_testn_epi16_mask(input, _mm512_set1_epi16(static_cast<int16_t>(1U << (2U * j + 1U))));
    __mmask32 imag_mask = _mm512_testn_epi16_mask(input, _mm512_set1_epi16(static_cast<int16_t>(1U << (2U * j + 0U))));

    real = _mm512_mask_sub_epi16(real, real_mask, zero, real);
    imag = _mm512_mask_sub_epi16(imag, imag_mask, zero, imag);
  }

  // Take the low byte of every lane from the real part and the high byte from the imaginary part.
  return _mm512_mask_blend_epi8(0xaaaaaaaaaaaaaaaaUL, real, imag);
}

float modulation_mapper_avx512_impl::modulate_qam64(span<ci8_t> symbols, const bit_buffer& input)
{
  // Permute indices for the different permutations.
  static constexpr int8_t shuffle_idx0[64] = {
      0,  65,  66,  66, 3,  69,  70,  69,  6,  73,  74,  72,  9,  77,  78,  75,  12,  81,  82,  78,  15,  85,
      86, 81,  18,  89, 90, 84,  21,  93,  94, 87,  24,  97,  98, 90,  27,  101, 102, 93,  30,  105, 106, 96,
      33, 109, 110, 99, 36, 113, 114, 102, 39, 117, 118, 105, 42, 121, 122, 108, 45,  125, 126, 111};
  static constexpr int8_t shuffle_idx1[64] = {
      64,  0,  66,  67,  68,  2,  70,  71,  72,  4,  74,  75,  76,  6,  78,  79,  80,  8,   82,  83, 84,  10,
      86,  87, 88,  12,  90,  91, 92,  14,  94,  95, 96,  16,  98,  99, 100, 18,  102, 103, 104, 20, 106, 107,
      108, 22, 110, 111, 112, 24, 114, 115, 116, 26, 118, 119, 120, 28, 122, 123, 124, 30,  126, 127};
  static constexpr int8_t shuffle_idx2[64] = {
      64,  65,  0,  67,  68,  69,  2,  71,  72,  73,  4,  75,  76,  77,  6,   79,  80,  81,  8,   83,  84, 85,
      10,  87,  88, 89,  12,  91,  92, 93,  14,  95,  96, 97,  16,  99,  100, 101, 18,  103, 104, 105, 20, 107,
      108, 109, 22, 111, 112, 113, 24, 115, 116, 117, 26, 119, 120, 121, 28,  123, 124, 125, 30,  127};
  static constexpr int8_t vbswap_idx1[64] = {1,  0,  4,  3,  7,  6,  10, 9,  13, 12, 16, 15, 19, 18, 22, 21,
                                             25, 24, 28, 27, 31, 30, 34, 33, 37, 36, 40, 39, 43, 42, 46, 45,
                                             49, 48, 52, 51, 55, 54, 58, 57, 61, 60, 64, 63, 67, 66, 70, 69,
                                             73, 72, 76, 75, 79, 78, 82, 81, 85, 84, 88, 87, 91, 90, 94, 93};
  static constexpr int8_t vbswap_idx2[64] = {2,  1,  5,  4,  8,  7,  11, 10, 14, 13, 17, 16, 20, 19, 23, 22,
                                             26, 25, 29, 28, 32, 31, 35, 34, 38, 37, 41, 40, 44, 43, 47, 46,
                                             50, 49, 53, 52, 56, 55, 59, 58, 62, 61, 65, 64, 68, 67, 71, 70,
                                             74, 73, 77, 76, 80, 79, 83, 82, 86, 85, 89, 88, 92, 91, 95, 94};

  // Load permute indices into AVX512 registers.
  __m512i idx0       = _mm512_loadu_si512(shuffle_idx0);
  __m512i idx1       = _mm512_loadu_si512(shuffle_idx1);
  __m512i idx2       = _mm512_loadu_si512(shuffle_idx2);
  __m512i bswap_idx1 = _mm512_loadu_si512(vbswap_idx1);
  __m512i bswap_idx2 = _mm512_loadu_si512(vbswap_idx2);

  const uint8_t* input_ptr    = input.get_buffer().data();
  unsigned       i_symbol     = 0;
  unsigned       i_symbol_end = 0;
  if (symbols.size() >= 64) {
    // The input stride is 48 bytes but the register is 64 bytes. Skip the last 64 symbols to avoid reading out of the
    // input bounds.
    i_symbol_end = ((symbols.size() - 64) / 64) * 64;
  }

  for (; i_symbol != i_symbol_end; i_symbol += 64) {
    // Load all data for 64 symbols.
    __m512i avx_in = _mm512_loadu_si512(input_ptr + (i_symbol * 6) / 8);

    // Shift input two positions to the right.
    __m512i shift2 = _mm512_srli_epi64(avx_in, 2);

    // Rearrange bytes into 16-bit integers, little-endian representation. Skip one byte after every pair of
    // selected bytes:
    // | 1 | 0 | 4 | 3 | 7 | 6 | ...
    // Then, shift four positions to the right.
    __m512i shift4 = _mm512_permutexvar_epi8(bswap_idx1, avx_in);
    shift4         = _mm512_srli_epi16(shift4, 4);

    // Rearrange bytes into 16-bit integers, little-endian representation. Skip one byte before every pair of
    // selected bytes:
    // | 2 | 1 | 5 | 4 | 8 | 7 | ...
    // Then, shift six positions to the right.
    __m512i shift6 = _mm512_permutexvar_epi8(bswap_idx2, avx_in);
    shift6         = _mm512_srli_epi16(shift6, 6);

    // It combines the bytes from all shifts in groups of 4 bytes where:
    // - position 0 is selected from shift2 as the first byte of every three bytes;
    // - position 1 is selected from shift4 as the first byte of every two bytes;
    // - position 2 is selected from shift6 as the first byte of every two bytes; and
    // - position 3 is selected from avx_in the third byte of every three bytes.
    avx_in = _mm512_permutex2var_epi8(shift2, idx0, avx_in);
    avx_in = _mm512_permutex2var_epi8(shift4, idx1, avx_in);
    avx_in = _mm512_permutex2var_epi8(shift6, idx2, avx_in);

    // Select only the 6 LSB of every byte.
    avx_in = _mm512_and_si512(avx_in, _mm512_set1_epi8(0b111111));

    // Call generic QAM modulation mapper based on AVX512 instruction sets.
    generic_modulator<6>(symbols.data() + i_symbol, avx_in);
  }

  // Process the remaining symbols using the LUT implementation.
  unsigned remainder = symbols.size() - i_symbol;
  return lut_modulator.modulate(symbols.last(remainder), input.last(6 * remainder), modulation_scheme::QAM64);
}

float modulation_mapper_avx512_impl::modulate_qam256(span<ci8_t> symbols, const bit_buffer& input)
{
  for (unsigned i_symbol = 0, i_symbol_end = (symbols.size() / 64) * 64; i_symbol != i_symbol_end; i_symbol += 64) {
    // Load input.
    __m512i avx_in = _mm512_loadu_si512(input.get_buffer().data() + i_symbol);

    // Call generic QAM modulation mapper based on AVX512 instruction sets.
    generic_modulator<8>(symbols.data() + i_symbol, avx_in);
  }

  // Process the remaining symbols using the LUT implementation.
  unsigned remainder = symbols.size() % 64;
  return lut_modulator.modulate(symbols.last(remainder), input.last(8 * remainder), modulation_scheme::QAM256);
}

float modulation_mapper_avx512_impl::modulate_qam1024(span<ci8_t> symbols, const bit_buffer& input)
{
  // Number of symbols modulated per iteration.
  static constexpr unsigned block_size = 32;
  // Number of input bytes consumed per iteration.
  static constexpr unsigned block_nof_bytes = (block_size * 10) / 8;

  // Every four symbols span five bytes. Each 16-bit lane selects the two bytes containing the bits of its symbol, in
  // little-endian order:
  // | 1 | 0 | 2 | 1 | 3 | 2 | 4 | 3 | 6 | 5 | ...
  static constexpr int8_t gather_idx_[64] = {1,  0,  2,  1,  3,  2,  4,  3,  6,  5,  7,  6,  8,  7,  9,  8,
                                             11, 10, 12, 11, 13, 12, 14, 13, 16, 15, 17, 16, 18, 17, 19, 18,
                                             21, 20, 22, 21, 23, 22, 24, 23, 26, 25, 27, 26, 28, 27, 29, 28,
                                             31, 30, 32, 31, 33, 32, 34, 33, 36, 35, 37, 36, 38, 37, 39, 38};
  // Right shift of each 16-bit lane that aligns the symbol bits to the LSB.
  static constexpr int16_t shift_[32] = {6, 4, 2, 0, 6, 4, 2, 0, 6, 4, 2, 0, 6, 4, 2, 0,
                                         6, 4, 2, 0, 6, 4, 2, 0, 6, 4, 2, 0, 6, 4, 2, 0};

  __m512i                    gather_idx      = _mm512_loadu_si512(gather_idx_);
  __m512i                    shift           = _mm512_loadu_si512(shift_);
  __m512i                    bit_mask        = _mm512_set1_epi16(0x3ff);
  static constexpr __mmask64 block_load_mask = (__mmask64)((1ULL << block_nof_bytes) - 1);

  const uint8_t* input_ptr    = input.get_buffer().data();
  ci8_t*         symbols_ptr  = symbols.data();
  unsigned       i_symbol     = 0;
  unsigned       i_symbol_end = (symbols.size() / block_size) * block_size;
  for (; i_symbol != i_symbol_end; i_symbol += block_size) {
    __m512i avx_in = _mm512_maskz_loadu_epi8(block_load_mask, input_ptr + (i_symbol * 10) / 8);
    avx_in         = _mm512_permutexvar_epi8(gather_idx, avx_in);
    avx_in         = _mm512_srlv_epi16(avx_in, shift);
    avx_in         = _mm512_and_si512(avx_in, bit_mask);
    _mm512_storeu_si512(symbols_ptr + i_symbol, generic_modulator_epi16<10>(avx_in));
  }

  unsigned remainder = symbols.size() - i_symbol;
  return lut_modulator.modulate(symbols.last(remainder), input.last(10 * remainder), modulation_scheme::QAM1024);
}

void modulation_mapper_avx512_impl::modulate(span<cf_t> symbols, const bit_buffer& input, modulation_scheme scheme)
{
  return lut_modulator.modulate(symbols, input, scheme);
}

float modulation_mapper_avx512_impl::modulate(span<ci8_t> symbols, const bit_buffer& input, modulation_scheme scheme)
{
  if (scheme == modulation_scheme::QAM1024) {
    return modulate_qam1024(symbols, input);
  }

  if (scheme == modulation_scheme::QAM256) {
    return modulate_qam256(symbols, input);
  }

  if (scheme == modulation_scheme::QAM64) {
    return modulate_qam64(symbols, input);
  }

  return lut_modulator.modulate(symbols, input, scheme);
}
