// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#pragma once

#include "ocudu/adt/complex.h"
#include "ocudu/adt/span.h"
#include "ocudu/ocuduvec/simd.h"
#include "ocudu/support/math/math_utils.h"
#include "ocudu/support/ocudu_assert.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <vector>

namespace ocudu {

/// \brief Last decimation-in-time stage of an \f$N\f$-point DFT with radix \f$R\f$.
///
/// The DFT of size \f$N = R M\f$ combines \f$R\f$ sub-DFTs of size \f$M\f$. Sub-DFT \f$r\f$ is weighted by the
/// twiddle factors \f$W_N^{r k}\f$ for \f$k \in \{0, \dots, M - 1\}\f$. An \f$R\f$-point DFT with coefficients
/// \f$W_R^{q}\f$ combines the weighted sub-DFTs. The roots of unity are \f$W_L = e^{s j 2 \pi / L}\f$, where \f$s\f$ is
/// the constructor \c sign.
///
/// The supported radices are 2, 3 and 5. With radix one, the input is the full DFT and the stage only converts it.
class dft_last_stage
{
public:
  /// \brief Selects the last stage radix for an \f$N\f$-point DFT.
  ///
  /// Follows the same rule as the generic DFT recursion: radix 5 first, then radix 3, then radix 2. It returns 1 if
  /// none of them divides the DFT size.
  static unsigned select_radix(unsigned size)
  {
    if (size % 5 == 0) {
      return 5;
    }
    if (size % 3 == 0) {
      return 3;
    }
    if (size % 2 == 0) {
      return 2;
    }
    return 1;
  }

  /// \brief Rounds a complex sequence to the nearest integer and saturates it to 16-bit integers.
  /// \param[out] out Output sequence.
  /// \param[in]  in  Input sequence.
  static void convert(span<ci16_t> out, span<const cf_t> in)
  {
    ocudu_assert(out.size() == in.size(), "Output size {} does not match input size {}.", out.size(), in.size());

    unsigned len = in.size();
    unsigned i   = 0;

#if OCUDU_SIMD_CF_SIZE
    for (unsigned end = (len / OCUDU_SIMD_CF_SIZE) * OCUDU_SIMD_CF_SIZE; i != end; i += OCUDU_SIMD_CF_SIZE) {
      ocudu_simd_storeu(&out[i], ocudu_simd_loadu(&in[i]));
    }
#endif // OCUDU_SIMD_CF_SIZE

    for (; i != len; ++i) {
      store(out[i], in[i]);
    }
  }

  /// Default constructor: a radix-1 stage without twiddle factors.
  dft_last_stage() = default;

  /// \brief Constructs the last stage.
  /// \param[in] size   DFT size \f$N\f$.
  /// \param[in] radix_ Last stage radix \f$R\f$. It must be 1, 2, 3 or 5, and divide \c size.
  /// \param[in] sign   Exponent sign, -1 for the direct DFT and +1 for the inverse DFT.
  dft_last_stage(unsigned size, unsigned radix_, float sign) : radix(radix_), stride(size / radix_)
  {
    ocudu_assert((radix == 1) || (radix == 2) || (radix == 3) || (radix == 5), "Invalid radix {}.", radix);
    ocudu_assert(size % radix == 0, "Radix {} does not divide the DFT size {}.", radix, size);

    table_re.resize((radix - 1) * stride);
    table_im.resize((radix - 1) * stride);
    for (unsigned r = 1; r != radix; ++r) {
      for (unsigned k = 0; k != stride; ++k) {
        cf_t w = std::polar(1.0F, sign * TWOPI * static_cast<float>((r * k) % size) / static_cast<float>(size));
        table_re[(r - 1) * stride + k] = w.real();
        table_im[(r - 1) * stride + k] = w.imag();
      }
    }

    for (unsigned q = 0; q != radix; ++q) {
      w_radix[q] = std::polar(1.0F, sign * TWOPI * static_cast<float>(q) / static_cast<float>(radix));
    }
  }

  /// Gets the last stage radix \f$R\f$.
  unsigned get_radix() const { return radix; }

  /// Gets the sub-DFT size \f$M\f$.
  unsigned get_stride() const { return stride; }

  /// \brief Computes the last stage with 16-bit integer output.
  ///
  /// The output is rounded to the nearest integer and saturated.
  ///
  /// \param[out] out Output DFT of size \f$R M\f$.
  /// \param[in]  in  \f$R\f$ consecutive sub-DFTs of size \f$M\f$. For radix one, the full DFT.
  void run(span<ci16_t> out, span<const cf_t> in) const { run_radix(out, in); }

  /// \brief Computes the last stage with single-precision output.
  /// \param[out] out Output DFT of size \f$R M\f$. It may alias \c in.
  /// \param[in]  in  \f$R\f$ consecutive sub-DFTs of size \f$M\f$. For radix one, the full DFT.
  void run(span<cf_t> out, span<const cf_t> in) const { run_radix(out, in); }

private:
  /// Stores a single-precision complex value.
  static void store(cf_t& out, cf_t value) { out = value; }

  /// Rounds a single-precision complex value to the nearest integer, saturates it and stores it as 16-bit integers.
  static void store(ci16_t& out, cf_t value)
  {
    static constexpr float min = std::numeric_limits<int16_t>::min();
    static constexpr float max = std::numeric_limits<int16_t>::max();
    out                        = {static_cast<int16_t>(std::clamp(std::rint(value.real()), min, max)),
                                  static_cast<int16_t>(std::clamp(std::rint(value.imag()), min, max))};
  }

  /// Copies a single-precision complex sequence. It does nothing if the input and the output are the same.
  static void convert(span<cf_t> out, span<const cf_t> in)
  {
    if (out.data() != in.data()) {
      std::copy(in.begin(), in.end(), out.begin());
    }
  }

  /// \brief Gets the real part of the twiddle factors \f$W_N^{r k}\f$ of sub-DFT \f$r = i + 1\f$.
  /// \param[in] i Twiddle table index, with \f$i \in \{0, \dots, R - 2\}\f$.
  span<const float> get_re(unsigned i) const { return span<const float>(table_re).subspan(i * stride, stride); }

  /// \brief Gets the imaginary part of the twiddle factors \f$W_N^{r k}\f$ of sub-DFT \f$r = i + 1\f$.
  /// \param[in] i Twiddle table index, with \f$i \in \{0, \dots, R - 2\}\f$.
  span<const float> get_im(unsigned i) const { return span<const float>(table_im).subspan(i * stride, stride); }

  /// Gets the twiddle factor \f$W_N^{r k}\f$ of sub-DFT \f$r \in \{1, \dots, R - 1\}\f$.
  cf_t get(unsigned r, unsigned k) const { return {get_re(r - 1)[k], get_im(r - 1)[k]}; }

  /// Selects the last stage implementation from the radix.
  template <typename OutType>
  void run_radix(span<OutType> out, span<const cf_t> in) const
  {
    ocudu_assert(
        out.size() == radix * stride, "Output size {} does not match DFT size {}.", out.size(), radix * stride);
    ocudu_assert(in.size() == out.size(), "Input size {} does not match output size {}.", in.size(), out.size());

    switch (radix) {
      case 2:
        run_radix2(out, in);
        break;
      case 3:
        run_radix3(out, in);
        break;
      case 5:
        run_radix5(out, in);
        break;
      default:
        convert(out, in);
        break;
    }
  }

  /// Computes the radix-2 last stage.
  template <typename OutType>
  void run_radix2(span<OutType> out, span<const cf_t> in) const
  {
    const unsigned    M  = stride;
    span<const float> re = get_re(0);
    span<const float> im = get_im(0);
    unsigned          k  = 0;

#if OCUDU_SIMD_CF_SIZE
    for (unsigned end = (M / OCUDU_SIMD_CF_SIZE) * OCUDU_SIMD_CF_SIZE; k != end; k += OCUDU_SIMD_CF_SIZE) {
      simd_cf_t p = ocudu_simd_loadu(&in[k]);
      simd_cf_t q = ocudu_simd_cf_prod(ocudu_simd_loadu(&re[k], &im[k]), ocudu_simd_loadu(&in[k + M]));
      ocudu_simd_storeu(&out[k], ocudu_simd_cf_add(p, q));
      ocudu_simd_storeu(&out[k + M], ocudu_simd_cf_sub(p, q));
    }
#endif // OCUDU_SIMD_CF_SIZE

    for (; k != M; ++k) {
      cf_t p = in[k];
      cf_t q = cf_t(re[k], im[k]) * in[k + M];
      store(out[k], p + q);
      store(out[k + M], p - q);
    }
  }

  /// Computes the radix-3 last stage.
  template <typename OutType>
  void run_radix3(span<OutType> out, span<const cf_t> in) const
  {
    const unsigned    M   = stride;
    span<const float> re1 = get_re(0);
    span<const float> im1 = get_im(0);
    span<const float> re2 = get_re(1);
    span<const float> im2 = get_im(1);
    const cf_t        w1  = w_radix[1];
    const cf_t        w2  = w_radix[2];
    unsigned          k   = 0;

#if OCUDU_SIMD_CF_SIZE
    simd_cf_t w1_simd = ocudu_simd_cf_set1(w1);
    simd_cf_t w2_simd = ocudu_simd_cf_set1(w2);
    for (unsigned end = (M / OCUDU_SIMD_CF_SIZE) * OCUDU_SIMD_CF_SIZE; k != end; k += OCUDU_SIMD_CF_SIZE) {
      simd_cf_t p = ocudu_simd_loadu(&in[k]);
      simd_cf_t q = ocudu_simd_loadu(&re1[k], &im1[k]) * ocudu_simd_loadu(&in[k + M]);
      simd_cf_t r = ocudu_simd_loadu(&re2[k], &im2[k]) * ocudu_simd_loadu(&in[k + 2 * M]);

      // Radix-3 butterfly (like a 3-point DFT).
      simd_cf_t y0 = p + q + r;
      simd_cf_t y1 = p + q * w1_simd + r * w2_simd;
      simd_cf_t y2 = p + q * w2_simd + r * w1_simd;
      ocudu_simd_storeu(&out[k], y0);
      ocudu_simd_storeu(&out[k + M], y1);
      ocudu_simd_storeu(&out[k + 2 * M], y2);
    }
#endif // OCUDU_SIMD_CF_SIZE

    for (; k != M; ++k) {
      cf_t p = in[k];
      cf_t q = cf_t(re1[k], im1[k]) * in[k + M];
      cf_t r = cf_t(re2[k], im2[k]) * in[k + 2 * M];

      // Radix-3 butterfly (like a 3-point DFT).
      cf_t y0 = p + q + r;
      cf_t y1 = p + q * w1 + r * w2;
      cf_t y2 = p + q * w2 + r * w1;
      store(out[k], y0);
      store(out[k + M], y1);
      store(out[k + 2 * M], y2);
    }
  }

  /// Computes the radix-5 last stage.
  template <typename OutType>
  void run_radix5(span<OutType> out, span<const cf_t> in) const
  {
    const unsigned M  = stride;
    const cf_t     w1 = w_radix[1];
    const cf_t     w2 = w_radix[2];
    const cf_t     w3 = w_radix[3];
    const cf_t     w4 = w_radix[4];
    unsigned       k  = 0;

#if OCUDU_SIMD_CF_SIZE
    simd_cf_t w1_simd = ocudu_simd_cf_set1(w1);
    simd_cf_t w2_simd = ocudu_simd_cf_set1(w2);
    simd_cf_t w3_simd = ocudu_simd_cf_set1(w3);
    simd_cf_t w4_simd = ocudu_simd_cf_set1(w4);
    for (unsigned end = (M / OCUDU_SIMD_CF_SIZE) * OCUDU_SIMD_CF_SIZE; k != end; k += OCUDU_SIMD_CF_SIZE) {
      simd_cf_t a0 = ocudu_simd_loadu(&in[k]);
      simd_cf_t a1 = ocudu_simd_loadu(&get_re(0)[k], &get_im(0)[k]) * ocudu_simd_loadu(&in[k + M]);
      simd_cf_t a2 = ocudu_simd_loadu(&get_re(1)[k], &get_im(1)[k]) * ocudu_simd_loadu(&in[k + 2 * M]);
      simd_cf_t a3 = ocudu_simd_loadu(&get_re(2)[k], &get_im(2)[k]) * ocudu_simd_loadu(&in[k + 3 * M]);
      simd_cf_t a4 = ocudu_simd_loadu(&get_re(3)[k], &get_im(3)[k]) * ocudu_simd_loadu(&in[k + 4 * M]);

      // Radix-5 butterfly (like a 5-point DFT).
      simd_cf_t y0 = a0 + a1 + a2 + a3 + a4;
      simd_cf_t y1 = a0 + a1 * w1_simd + a2 * w2_simd + a3 * w3_simd + a4 * w4_simd;
      simd_cf_t y2 = a0 + a1 * w2_simd + a2 * w4_simd + a3 * w1_simd + a4 * w3_simd;
      simd_cf_t y3 = a0 + a1 * w3_simd + a2 * w1_simd + a3 * w4_simd + a4 * w2_simd;
      simd_cf_t y4 = a0 + a1 * w4_simd + a2 * w3_simd + a3 * w2_simd + a4 * w1_simd;
      ocudu_simd_storeu(&out[k], y0);
      ocudu_simd_storeu(&out[k + M], y1);
      ocudu_simd_storeu(&out[k + 2 * M], y2);
      ocudu_simd_storeu(&out[k + 3 * M], y3);
      ocudu_simd_storeu(&out[k + 4 * M], y4);
    }
#endif // OCUDU_SIMD_CF_SIZE

    for (; k != M; ++k) {
      cf_t a0 = in[k];
      cf_t a1 = get(1, k) * in[k + M];
      cf_t a2 = get(2, k) * in[k + 2 * M];
      cf_t a3 = get(3, k) * in[k + 3 * M];
      cf_t a4 = get(4, k) * in[k + 4 * M];

      // Radix-5 butterfly (like a 5-point DFT).
      cf_t y0 = a0 + a1 + a2 + a3 + a4;
      cf_t y1 = a0 + a1 * w1 + a2 * w2 + a3 * w3 + a4 * w4;
      cf_t y2 = a0 + a1 * w2 + a2 * w4 + a3 * w1 + a4 * w3;
      cf_t y3 = a0 + a1 * w3 + a2 * w1 + a3 * w4 + a4 * w2;
      cf_t y4 = a0 + a1 * w4 + a2 * w3 + a3 * w2 + a4 * w1;
      store(out[k], y0);
      store(out[k + M], y1);
      store(out[k + 2 * M], y2);
      store(out[k + 3 * M], y3);
      store(out[k + 4 * M], y4);
    }
  }

  /// Last stage radix \f$R\f$.
  unsigned radix = 1;
  /// Sub-DFT size \f$M\f$.
  unsigned stride = 0;
  /// Real part of the twiddle factors, one table of \f$M\f$ values per sub-DFT \f$r \in \{1, \dots, R - 1\}\f$.
  std::vector<float> table_re;
  /// Imaginary part of the twiddle factors, one table of \f$M\f$ values per sub-DFT \f$r \in \{1, \dots, R - 1\}\f$.
  std::vector<float> table_im;
  /// \f$R\f$-point DFT coefficients \f$W_R^{q}\f$.
  std::array<cf_t, 5> w_radix = {};
};

} // namespace ocudu
