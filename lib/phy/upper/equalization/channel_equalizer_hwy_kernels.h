// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

/// \file
/// \brief Kernels of the Highway channel equalizer, for the Highway target that the including source file selects.
///
/// Each source file channel_equalizer_hwy_<target>.cpp defines HWY_TARGET, includes this header, and returns the entry
/// points of get_target_kernels() from its own function.
///
/// The kernels process one Highway vector of resource elements at a time, with the real and imaginary parts of each
/// complex value in separate vectors.
///
/// The multiple-layer kernels never form the inverse of the Gram matrix \f$G\f$. They accumulate its lower triangle and
/// the matched filter output \f$z = H^H y\f$ port by port, factorize \f$G = L D L^H\f$, with \f$L\f$ unit lower
/// triangular and \f$D\f$ real diagonal, and solve \f$G x = z\f$ by substitution. The diagonal of \f$G^{-1}\f$, needed
/// for the noise variances, is \f$\sum_{k \geq l} |(L^{-1})_{k,l}|^2 / d_k\f$. The Gram matrix is Hermitian positive
/// definite whenever it is invertible, so the factorization needs no pivoting.
///
/// \note Disclaimer: this file was vibe-coded with Claude Code, the agentic coding tool from Anthropic, using the
/// Claude Opus 5.5 model (claude-opus-5-5).

#pragma once

#include "channel_equalizer_hwy_params.h"
#include "hwy/highway.h"
#include <array>
#include <cstring>
#include <limits>
#include <type_traits>

/// Unrolls the next loop completely, so that the arrays of vectors that it indexes stay in registers.
#define OCUDU_HWY_UNROLL _Pragma("GCC unroll 64")

HWY_BEFORE_NAMESPACE();
namespace ocudu {
namespace equalizer_hwy {
namespace HWY_NAMESPACE {

namespace hn = hwy::HWY_NAMESPACE;

// The equalizer needs AVX2 or better on x86, where smaller target values are better targets, or NEON on Arm.
#if HWY_ARCH_X86
#if HWY_TARGET > HWY_AVX2
#error "The Highway channel equalizer needs AVX2 or better."
#endif
#elif HWY_ARCH_ARM_A64
#if (HWY_TARGET != HWY_NEON) && (HWY_TARGET != HWY_NEON_WITHOUT_AES)
#error "The Highway channel equalizer needs NEON."
#endif
#else
#error "The Highway channel equalizer needs x86 or Arm."
#endif

/// Single precision vector descriptor.
using df_t = hn::ScalableTag<float>;
/// Single precision vector.
using vf_t = hn::Vec<df_t>;
/// Single precision vector mask.
using mf_t = hn::Mask<df_t>;
/// 32-bit unsigned vector descriptor.
using du_t = hn::RebindToUnsigned<df_t>;

/// Number of resource elements per vector.
constexpr unsigned nof_lanes = hn::MaxLanes(df_t());

/// Complex vector, with the real and the imaginary parts in separate vectors.
struct cvec {
  /// Real part.
  vf_t re;
  /// Imaginary part.
  vf_t im;
};

/// Returns the squared modulus.
HWY_INLINE vf_t norm_sq(cvec a)
{
  return hn::MulAdd(a.re, a.re, hn::Mul(a.im, a.im));
}

/// Returns \f$acc + |a|^2\f$.
HWY_INLINE vf_t norm_sq_add(cvec a, vf_t acc)
{
  return hn::MulAdd(a.re, a.re, hn::MulAdd(a.im, a.im, acc));
}

/// Returns \f$a b^*\f$.
HWY_INLINE cvec mul_conj(cvec a, cvec b)
{
  return {hn::MulAdd(a.re, b.re, hn::Mul(a.im, b.im)), hn::MulSub(a.im, b.re, hn::Mul(a.re, b.im))};
}

/// Returns \f$acc + a b^*\f$.
HWY_INLINE cvec mul_conj_add(cvec a, cvec b, cvec acc)
{
  return {hn::MulAdd(a.re, b.re, hn::MulAdd(a.im, b.im, acc.re)),
          hn::MulAdd(a.im, b.re, hn::NegMulAdd(a.re, b.im, acc.im))};
}

/// Returns \f$acc - a b\f$.
HWY_INLINE cvec mul_sub(cvec a, cvec b, cvec acc)
{
  return {hn::NegMulAdd(a.re, b.re, hn::MulAdd(a.im, b.im, acc.re)),
          hn::NegMulAdd(a.re, b.im, hn::NegMulAdd(a.im, b.re, acc.im))};
}

/// Returns \f$acc - a b^*\f$.
HWY_INLINE cvec mul_conj_sub(cvec a, cvec b, cvec acc)
{
  return {hn::NegMulAdd(a.re, b.re, hn::NegMulAdd(a.im, b.im, acc.re)),
          hn::NegMulAdd(a.im, b.re, hn::MulAdd(a.re, b.im, acc.im))};
}

/// Multiplies a complex vector by a real vector.
HWY_INLINE cvec scale(cvec a, vf_t s)
{
  return {hn::Mul(a.re, s), hn::Mul(a.im, s)};
}

/// Returns the lanes of \c a where the mask is true, otherwise the lanes of \c b.
HWY_INLINE cvec select(mf_t mask, cvec a, cvec b)
{
  return {hn::IfThenElse(mask, a.re, b.re), hn::IfThenElse(mask, a.im, b.im)};
}

/// Returns a mask of the lanes that are positive and finite.
HWY_INLINE mf_t is_positive_finite(vf_t value)
{
  const df_t df;
  return hn::And(hn::Gt(value, hn::Zero(df)), hn::Lt(value, hn::Set(df, std::numeric_limits<float>::infinity())));
}

/// \brief Returns the reciprocal of each lane, to almost single precision.
///
/// One Newton-Raphson iteration refines the approximate reciprocal at a fraction of the cost of a division. Zero gives
/// NaN instead of infinity.
HWY_INLINE vf_t reciprocal(vf_t value)
{
  vf_t approx = hn::ApproximateReciprocal(value);
  return hn::Mul(approx, hn::NegMulAdd(value, approx, hn::Set(df_t(), 2.0F)));
}

/// \brief Returns the reciprocal of each lane, with a relative error below \f$2^{-14}\f$.
///
/// The AVX-512 approximate reciprocal already has 14 bits, as the reciprocal of the generic equalizer, so it skips the
/// refinement.
HWY_INLINE vf_t reciprocal_fast(vf_t value)
{
#if HWY_ARCH_X86 && (HWY_TARGET <= HWY_AVX3)
  return hn::ApproximateReciprocal(value);
#else
  return reciprocal(value);
#endif
}

/// \brief Loads one vector of complex BF16 numbers.
///
/// With \c Full, it loads a whole vector. Otherwise, it loads \c count numbers and sets the remaining lanes to zero.
template <bool Full>
HWY_INLINE cvec load_cbf16(const cbf16_t* ptr, unsigned count, hn::Vec<du_t> imag_mask)
{
  static_assert(sizeof(cbf16_t) == sizeof(uint32_t), "Complex BF16 numbers must fit in 32-bit words.");
  const df_t    df;
  const du_t    du;
  hn::Vec<du_t> words;
  if constexpr (Full) {
    words = hn::LoadU(du, reinterpret_cast<const uint32_t*>(ptr));
  } else {
    uint32_t buffer[nof_lanes] = {};
    std::memcpy(buffer, ptr, sizeof(cbf16_t) * count);
    words = hn::LoadU(du, buffer);
  }
  // BF16 is the upper half of single precision, and the real part is in the lower half of each word.
  return {hn::BitCast(df, hn::ShiftLeft<16>(words)), hn::BitCast(df, hn::And(words, imag_mask))};
}

#if HWY_ARCH_X86 && (HWY_TARGET <= HWY_AVX3)

/// Gets the indices of a two-table permute that interleaves the lanes of two vectors, from the lane \c first.
template <typename T, size_t N>
constexpr std::array<T, N> get_interleave_indices(size_t first)
{
  std::array<T, N> indices = {};
  for (size_t i = 0; i != N; ++i) {
    indices[i] = static_cast<T>((i % 2) * N + first + i / 2);
  }
  return indices;
}

/// \brief Interleaves the lanes of two vectors of 32-bit or 64-bit lanes.
///
/// The outputs are the first and the second halves of the interleaved sequence. Each output takes one two-table
/// permute, while the per-block unpacks of StoreInterleaved2 need three shuffles per output vector on AVX-512.
template <class D>
HWY_INLINE void interleave_lanes(D d, hn::Vec<D> a, hn::Vec<D> b, hn::Vec<D>& first, hn::Vec<D>& second)
{
  using index_type                                          = hwy::MakeSigned<hn::TFromD<D>>;
  static constexpr size_t                                N  = hn::MaxLanes(D());
  alignas(64) static constexpr std::array<index_type, N> lo = get_interleave_indices<index_type, N>(0);
  alignas(64) static constexpr std::array<index_type, N> hi = get_interleave_indices<index_type, N>(N / 2);
  first  = hn::TwoTablesLookupLanes(a, b, hn::SetTableIndices(d, lo.data()));
  second = hn::TwoTablesLookupLanes(a, b, hn::SetTableIndices(d, hi.data()));
}

#endif // HWY_ARCH_X86 && (HWY_TARGET <= HWY_AVX3)

/// Stores the resource elements of each layer, interleaved by layer: a whole vector with \c Full, otherwise \c count.
template <unsigned NofLayers, bool Full>
HWY_INLINE void store_symbols(cf_t* out, const cvec (&symbols)[NofLayers], unsigned count)
{
  const df_t df;
  float*     out_float = reinterpret_cast<float*>(out);

  if constexpr (Full && (NofLayers == 1)) {
#if HWY_ARCH_X86 && (HWY_TARGET <= HWY_AVX3)
    vf_t first, second;
    interleave_lanes(df, symbols[0].re, symbols[0].im, first, second);
    hn::StoreU(first, df, out_float);
    hn::StoreU(second, df, out_float + nof_lanes);
#else
    hn::StoreInterleaved2(symbols[0].re, symbols[0].im, df, out_float);
#endif
    return;
  }

  if constexpr (Full && (NofLayers == 2)) {
#if HWY_ARCH_X86 && (HWY_TARGET <= HWY_AVX3)
    // Interleave the real and imaginary parts of each layer, then the complex numbers of the two layers as 64-bit
    // lanes.
    const hn::Repartition<uint64_t, df_t> d64;
    vf_t                                  first_0, second_0, first_1, second_1;
    interleave_lanes(df, symbols[0].re, symbols[0].im, first_0, second_0);
    interleave_lanes(df, symbols[1].re, symbols[1].im, first_1, second_1);
    hn::Vec<decltype(d64)> out_0, out_1, out_2, out_3;
    interleave_lanes(d64, hn::BitCast(d64, first_0), hn::BitCast(d64, first_1), out_0, out_1);
    interleave_lanes(d64, hn::BitCast(d64, second_0), hn::BitCast(d64, second_1), out_2, out_3);
    hn::StoreU(hn::BitCast(df, out_0), df, out_float);
    hn::StoreU(hn::BitCast(df, out_1), df, out_float + nof_lanes);
    hn::StoreU(hn::BitCast(df, out_2), df, out_float + 2 * nof_lanes);
    hn::StoreU(hn::BitCast(df, out_3), df, out_float + 3 * nof_lanes);
#else
    hn::StoreInterleaved4(symbols[0].re, symbols[0].im, symbols[1].re, symbols[1].im, df, out_float);
#endif
    return;
  }

  float re[NofLayers][nof_lanes];
  float im[NofLayers][nof_lanes];
  OCUDU_HWY_UNROLL
  for (unsigned i_layer = 0; i_layer != NofLayers; ++i_layer) {
    hn::StoreU(symbols[i_layer].re, df, re[i_layer]);
    hn::StoreU(symbols[i_layer].im, df, im[i_layer]);
  }
  unsigned nof_re = Full ? nof_lanes : count;
  for (unsigned i_re = 0; i_re != nof_re; ++i_re) {
    OCUDU_HWY_UNROLL
    for (unsigned i_layer = 0; i_layer != NofLayers; ++i_layer) {
      out[i_re * NofLayers + i_layer] = cf_t(re[i_layer][i_re], im[i_layer][i_re]);
    }
  }
}

/// Stores the noise variances of each layer, interleaved by layer: a whole vector with \c Full, otherwise \c count.
template <unsigned NofLayers, bool Full>
HWY_INLINE void store_noise_vars(float* out, const vf_t (&noise_vars)[NofLayers], unsigned count)
{
  const df_t df;

  if constexpr (Full && (NofLayers == 1)) {
    hn::StoreU(noise_vars[0], df, out);
    return;
  }
  if constexpr (Full && (NofLayers == 2)) {
#if HWY_ARCH_X86 && (HWY_TARGET <= HWY_AVX3)
    vf_t first, second;
    interleave_lanes(df, noise_vars[0], noise_vars[1], first, second);
    hn::StoreU(first, df, out);
    hn::StoreU(second, df, out + nof_lanes);
#else
    hn::StoreInterleaved2(noise_vars[0], noise_vars[1], df, out);
#endif
    return;
  }
  if constexpr (Full && (NofLayers == 3)) {
    hn::StoreInterleaved3(noise_vars[0], noise_vars[1], noise_vars[2], df, out);
    return;
  }
  if constexpr (Full && (NofLayers == 4)) {
    hn::StoreInterleaved4(noise_vars[0], noise_vars[1], noise_vars[2], noise_vars[3], df, out);
    return;
  }

  float values[NofLayers][nof_lanes];
  OCUDU_HWY_UNROLL
  for (unsigned i_layer = 0; i_layer != NofLayers; ++i_layer) {
    hn::StoreU(noise_vars[i_layer], df, values[i_layer]);
  }
  unsigned nof_re = Full ? nof_lanes : count;
  for (unsigned i_re = 0; i_re != nof_re; ++i_re) {
    OCUDU_HWY_UNROLL
    for (unsigned i_layer = 0; i_layer != NofLayers; ++i_layer) {
      out[i_re * NofLayers + i_layer] = values[i_layer][i_re];
    }
  }
}

/// Stores the results of one vector of resource elements, or zero symbols and infinite noise variances where the mask
/// is false.
template <unsigned NofLayers, bool Full>
HWY_INLINE void store_results(const equalize_args& args,
                              unsigned             i_re,
                              unsigned             count,
                              cvec (&symbols)[NofLayers],
                              vf_t (&noise_vars)[NofLayers],
                              mf_t valid)
{
  const df_t df;
  const vf_t infinity = hn::Set(df, std::numeric_limits<float>::infinity());
  OCUDU_HWY_UNROLL
  for (unsigned i_layer = 0; i_layer != NofLayers; ++i_layer) {
    symbols[i_layer].re = hn::IfThenElseZero(valid, symbols[i_layer].re);
    symbols[i_layer].im = hn::IfThenElseZero(valid, symbols[i_layer].im);
    noise_vars[i_layer] = hn::IfThenElse(valid, noise_vars[i_layer], infinity);
  }
  store_symbols<NofLayers, Full>(args.eq_symbols + i_re * NofLayers, symbols, count);
  store_noise_vars<NofLayers, Full>(args.eq_noise_vars + i_re * NofLayers, noise_vars, count);
}

/// \brief Runs a batch function on every vector of resource elements.
///
/// The whole vectors and the remainder are separate calls, so that the loads and stores of the whole vectors do not
/// check the number of resource elements.
template <typename Batch>
HWY_INLINE void for_each_batch(unsigned nof_re, Batch&& batch)
{
  unsigned i_re = 0;
  for (unsigned i_re_end = (nof_re / nof_lanes) * nof_lanes; i_re != i_re_end; i_re += nof_lanes) {
    batch(i_re, nof_lanes, std::true_type());
  }
  if (i_re != nof_re) {
    batch(i_re, nof_re - i_re, std::false_type());
  }
}

/// \brief Equalizes a single-layer channel with maximum ratio combining.
///
/// The ports with a non-finite channel estimate do not contribute. The noise variance of each port weights its
/// contribution to the post-equalization noise variance.
template <unsigned NofPorts>
HWY_NOINLINE void equalize_mrc(const equalize_args& args)
{
  const df_t          df;
  const vf_t          infinity   = hn::Set(df, std::numeric_limits<float>::infinity());
  const vf_t          tx_scaling = hn::Set(df, args.tx_scaling);
  const hn::Vec<du_t> imag_mask  = hn::Set(du_t(), 0xffff0000U);

  vf_t port_noise_vars[NofPorts];
  OCUDU_HWY_UNROLL
  for (unsigned i_port = 0; i_port != NofPorts; ++i_port) {
    port_noise_vars[i_port] = hn::Set(df, args.port_noise_vars[i_port]);
  }

  for_each_batch(args.nof_re, [&](unsigned i_re, unsigned count, auto full) {
    static constexpr bool Full = decltype(full)::value;

    vf_t ch_mod_sq = hn::Zero(df);
    vf_t nvar_acc  = hn::Zero(df);
    cvec re_out    = {hn::Zero(df), hn::Zero(df)};
    OCUDU_HWY_UNROLL
    for (unsigned i_port = 0; i_port != NofPorts; ++i_port) {
      cvec y = load_cbf16<Full>(args.ch_symbols[i_port] + i_re, count, imag_mask);
      cvec h = load_cbf16<Full>(args.ch_estimates[i_port][0] + i_re, count, imag_mask);

      vf_t ch_norm = norm_sq(h);
      mf_t finite  = hn::Lt(ch_norm, infinity);

      // The first port initializes the accumulators, and the others add to them only where the channel is finite.
      if (i_port == 0) {
        ch_mod_sq = hn::IfThenElseZero(finite, ch_norm);
        nvar_acc  = hn::IfThenElseZero(finite, hn::Mul(ch_norm, port_noise_vars[i_port]));
        cvec prod = mul_conj(y, h);
        re_out    = {hn::IfThenElseZero(finite, prod.re), hn::IfThenElseZero(finite, prod.im)};
      } else {
        ch_mod_sq = hn::IfThenElse(finite, hn::Add(ch_mod_sq, ch_norm), ch_mod_sq);
        nvar_acc  = hn::IfThenElse(finite, hn::MulAdd(ch_norm, port_noise_vars[i_port], nvar_acc), nvar_acc);
        re_out    = select(finite, mul_conj_add(y, h, re_out), re_out);
      }
    }

    vf_t d_pinv     = hn::Mul(tx_scaling, ch_mod_sq);
    vf_t d_pinv_rcp = reciprocal_fast(d_pinv);

    cvec symbols[1]    = {scale(re_out, d_pinv_rcp)};
    vf_t noise_vars[1] = {hn::Mul(nvar_acc, hn::Mul(d_pinv_rcp, d_pinv_rcp))};
    store_results<1, Full>(args, i_re, count, symbols, noise_vars, is_positive_finite(d_pinv));
  });
}

/// \brief Equalizes a two-layer channel with the closed-form ZF inverse.
///
/// With \f$G = H^H H = \begin{bmatrix} n_0 & \xi^* \\ \xi & n_1 \end{bmatrix}\f$, the inverse is the adjugate over the
/// real determinant \f$n_0 n_1 - |\xi|^2\f$.
template <unsigned NofPorts>
HWY_NOINLINE void equalize_zf_2xn(const equalize_args& args)
{
  const df_t          df;
  const vf_t          tx_scaling = hn::Set(df, args.tx_scaling);
  const vf_t          noise_var  = hn::Set(df, args.noise_var / args.tx_scaling);
  const hn::Vec<du_t> imag_mask  = hn::Set(du_t(), 0xffff0000U);

  for_each_batch(args.nof_re, [&](unsigned i_re, unsigned count, auto full) {
    static constexpr bool Full = decltype(full)::value;

    vf_t norm_0 = hn::Zero(df);
    vf_t norm_1 = hn::Zero(df);
    cvec xi     = {hn::Zero(df), hn::Zero(df)};
    cvec m_0    = xi;
    cvec m_1    = xi;
    OCUDU_HWY_UNROLL
    for (unsigned i_port = 0; i_port != NofPorts; ++i_port) {
      cvec y   = load_cbf16<Full>(args.ch_symbols[i_port] + i_re, count, imag_mask);
      cvec h_0 = load_cbf16<Full>(args.ch_estimates[i_port][0] + i_re, count, imag_mask);
      cvec h_1 = load_cbf16<Full>(args.ch_estimates[i_port][1] + i_re, count, imag_mask);

      // The first port initializes the accumulators.
      if (i_port == 0) {
        norm_0 = norm_sq(h_0);
        norm_1 = norm_sq(h_1);
        xi     = mul_conj(h_1, h_0);
        m_0    = mul_conj(y, h_0);
        m_1    = mul_conj(y, h_1);
      } else {
        norm_0 = norm_sq_add(h_0, norm_0);
        norm_1 = norm_sq_add(h_1, norm_1);
        xi     = mul_conj_add(h_1, h_0, xi);
        m_0    = mul_conj_add(y, h_0, m_0);
        m_1    = mul_conj_add(y, h_1, m_1);
      }
    }

    vf_t d_pinv     = hn::Mul(tx_scaling, hn::Sub(hn::Mul(norm_0, norm_1), norm_sq(xi)));
    vf_t d_pinv_rcp = reciprocal_fast(d_pinv);

    // x_0 = (n_1 m_0 - xi m_1) / det and x_1 = (n_0 m_1 - xi^* m_0) / det.
    cvec symbols[2]    = {scale(mul_sub(xi, m_1, scale(m_0, norm_1)), d_pinv_rcp),
                          scale(mul_conj_sub(m_0, xi, scale(m_1, norm_0)), d_pinv_rcp)};
    vf_t noise_vars[2] = {hn::Mul(hn::Mul(norm_1, noise_var), d_pinv_rcp),
                          hn::Mul(hn::Mul(norm_0, noise_var), d_pinv_rcp)};
    store_results<2, Full>(args, i_re, count, symbols, noise_vars, is_positive_finite(d_pinv));
  });
}

/// \brief Equalizes a multiple-layer channel with ZF or MMSE.
///
/// The ZF estimate is \f$\hat{x} = G^{-1} H^H y\f$ with \f$G = H^H H\f$, and the MMSE estimate uses
/// \f$G = H^H H + \sigma^2 I\f$. The MMSE estimate is scaled by \f$1 / (1 - \sigma^2 G^{-1}_{l,l})\f$, the inverse of
/// the diagonal of \f$G^{-1} H^H H\f$, so that each layer has unit gain.
///
/// The transmission scaling \f$s\f$ multiplies the channel. The kernel uses the unscaled channel with the noise
/// variance \f$\sigma^2 / s^2\f$, and divides the estimates by \f$s\f$.
///
/// Resource elements whose Gram matrix is not positive definite, or whose channel has a zero column, produce a zero
/// symbol and an infinite noise variance on every layer.
template <unsigned NofLayers, unsigned NofPorts, bool Mmse>
HWY_NOINLINE void equalize_mxn(const equalize_args& args)
{
  static constexpr unsigned L = NofLayers;

  const df_t          df;
  const vf_t          one       = hn::Set(df, 1.0F);
  const vf_t          noise_var = hn::Set(df, args.noise_var / (args.tx_scaling * args.tx_scaling));
  const vf_t          inv_scale = hn::Set(df, 1.0F / args.tx_scaling);
  const hn::Vec<du_t> imag_mask = hn::Set(du_t(), 0xffff0000U);

  for_each_batch(args.nof_re, [&](unsigned i_re, unsigned count, auto full) {
    static constexpr bool Full = decltype(full)::value;

    // Real diagonal and strictly lower triangle of the Gram matrix G = H^H H, where G(i, j) = sum_p conj(h_pi) h_pj,
    // and the matched filter output z = H^H y, accumulated port by port.
    vf_t g_diag[L];
    cvec g[L][L];
    cvec z[L];
    OCUDU_HWY_UNROLL
    for (unsigned i_port = 0; i_port != NofPorts; ++i_port) {
      cvec y = load_cbf16<Full>(args.ch_symbols[i_port] + i_re, count, imag_mask);
      cvec h[L];
      OCUDU_HWY_UNROLL
      for (unsigned i_layer = 0; i_layer != L; ++i_layer) {
        h[i_layer] = load_cbf16<Full>(args.ch_estimates[i_port][i_layer] + i_re, count, imag_mask);
      }

      OCUDU_HWY_UNROLL
      for (unsigned i = 0; i != L; ++i) {
        // The first port initializes the accumulators.
        if (i_port == 0) {
          g_diag[i] = norm_sq(h[i]);
          z[i]      = mul_conj(y, h[i]);
        } else {
          g_diag[i] = norm_sq_add(h[i], g_diag[i]);
          z[i]      = mul_conj_add(y, h[i], z[i]);
        }
        OCUDU_HWY_UNROLL
        for (unsigned j = 0; j != i; ++j) {
          g[i][j] = (i_port == 0) ? mul_conj(h[j], h[i]) : mul_conj_add(h[j], h[i], g[i][j]);
        }
      }
    }

    mf_t valid = hn::FirstN(df, nof_lanes);
    if constexpr (Mmse) {
      // The noise term makes G invertible, so a zero channel column has to be detected before adding it.
      OCUDU_HWY_UNROLL
      for (unsigned i = 0; i != L; ++i) {
        valid     = hn::And(valid, hn::Gt(g_diag[i], hn::Zero(df)));
        g_diag[i] = hn::Add(g_diag[i], noise_var);
      }
    }

    // G = L D L^H, with L unit lower triangular and D real diagonal. e(i, j) = L(i, j) d(j) is the value before the
    // division by the pivot, reused by the following columns.
    vf_t d[L];
    vf_t d_inv[L];
    cvec lo[L][L];
    cvec e[L][L];
    OCUDU_HWY_UNROLL
    for (unsigned j = 0; j != L; ++j) {
      // d(j) = G(j, j) - sum_k |L(j, k)|^2 d(k).
      vf_t d_j = g_diag[j];
      OCUDU_HWY_UNROLL
      for (unsigned k = 0; k != j; ++k) {
        d_j = hn::NegMulAdd(lo[j][k].re, e[j][k].re, hn::NegMulAdd(lo[j][k].im, e[j][k].im, d_j));
      }
      d[j]     = d_j;
      d_inv[j] = reciprocal(d_j);
      valid    = hn::And(valid, is_positive_finite(d_j));

      // L(i, j) = (G(i, j) - sum_k L(i, k) conj(L(j, k)) d(k)) / d(j).
      OCUDU_HWY_UNROLL
      for (unsigned i = j + 1; i != L; ++i) {
        cvec t = g[i][j];
        OCUDU_HWY_UNROLL
        for (unsigned k = 0; k != j; ++k) {
          t = mul_conj_sub(lo[i][k], e[j][k], t);
        }
        e[i][j]  = t;
        lo[i][j] = scale(t, d_inv[j]);
      }
    }

    // Forward substitution L u = z, then back substitution L^H x = D^-1 u.
    cvec x[L];
    OCUDU_HWY_UNROLL
    for (unsigned i = 0; i != L; ++i) {
      cvec u = z[i];
      OCUDU_HWY_UNROLL
      for (unsigned k = 0; k != i; ++k) {
        u = mul_sub(lo[i][k], x[k], u);
      }
      x[i] = u;
    }
    OCUDU_HWY_UNROLL
    for (unsigned n = 0; n != L; ++n) {
      unsigned i = L - 1 - n;
      cvec     v = scale(x[i], d_inv[i]);
      OCUDU_HWY_UNROLL
      for (unsigned k = i + 1; k != L; ++k) {
        v = mul_conj_sub(x[k], lo[k][i], v);
      }
      x[i] = v;
    }

    // diag(G^-1)(l) = sum_{k >= l} |W(k, l)|^2 / d(k), with W = L^-1: W(l, l) = 1 and
    // W(i, l) = -sum_{k = l}^{i - 1} L(i, k) W(k, l).
    vf_t g_inv_diag[L];
    OCUDU_HWY_UNROLL
    for (unsigned l = 0; l != L; ++l) {
      vf_t acc = d_inv[l];
      cvec w[L];
      OCUDU_HWY_UNROLL
      for (unsigned i = l + 1; i != L; ++i) {
        cvec w_i = {hn::Neg(lo[i][l].re), hn::Neg(lo[i][l].im)};
        OCUDU_HWY_UNROLL
        for (unsigned k = l + 1; k != i; ++k) {
          w_i = mul_sub(lo[i][k], w[k], w_i);
        }
        w[i] = w_i;
        acc  = hn::MulAdd(norm_sq(w_i), d_inv[i], acc);
      }
      g_inv_diag[l] = acc;
    }

    cvec symbols[L];
    vf_t noise_vars[L];
    OCUDU_HWY_UNROLL
    for (unsigned l = 0; l != L; ++l) {
      if constexpr (Mmse) {
        // diag(G^-1 H^H H) = diag(G^-1 (G - noise_var I)) = 1 - noise_var diag(G^-1).
        vf_t gain_rcp = reciprocal(hn::NegMulAdd(noise_var, g_inv_diag[l], one));
        symbols[l]    = scale(x[l], hn::Mul(gain_rcp, inv_scale));
        noise_vars[l] = hn::Sub(gain_rcp, one);
      } else {
        symbols[l]    = scale(x[l], inv_scale);
        noise_vars[l] = hn::Mul(g_inv_diag[l], noise_var);
      }
    }
    store_results<L, Full>(args, i_re, count, symbols, noise_vars, valid);
  });
}

/// Selects the multiple-layer kernel for a number of receive ports.
template <unsigned NofPorts>
HWY_INLINE void equalize_layers(const equalize_args& args)
{
  // The closed-form two-layer ZF needs no factorization.
  if ((args.nof_layers == 2) && !args.mmse) {
    equalize_zf_2xn<NofPorts>(args);
    return;
  }

  auto select_kernel = [&args](auto nof_layers) {
    static constexpr unsigned L = decltype(nof_layers)::value;
    if constexpr (L <= NofPorts) {
      if (args.mmse) {
        equalize_mxn<L, NofPorts, true>(args);
      } else {
        equalize_mxn<L, NofPorts, false>(args);
      }
    }
  };

  switch (args.nof_layers) {
    case 2:
      select_kernel(std::integral_constant<unsigned, 2>());
      return;
    case 3:
      select_kernel(std::integral_constant<unsigned, 3>());
      return;
    case 4:
      select_kernel(std::integral_constant<unsigned, 4>());
      return;
    case 5:
      select_kernel(std::integral_constant<unsigned, 5>());
      return;
    case 6:
      select_kernel(std::integral_constant<unsigned, 6>());
      return;
    case 7:
      select_kernel(std::integral_constant<unsigned, 7>());
      return;
    case 8:
      select_kernel(std::integral_constant<unsigned, 8>());
      return;
    default:
      return;
  }
}

/// Equalizes a channel of any supported topology.
inline void equalize(const equalize_args& args)
{
  if (args.nof_layers == 1) {
    switch (args.nof_ports) {
      case 1:
        equalize_mrc<1>(args);
        return;
      case 2:
        equalize_mrc<2>(args);
        return;
      case 3:
        equalize_mrc<3>(args);
        return;
      case 4:
        equalize_mrc<4>(args);
        return;
      case 5:
        equalize_mrc<5>(args);
        return;
      case 6:
        equalize_mrc<6>(args);
        return;
      case 7:
        equalize_mrc<7>(args);
        return;
      case 8:
        equalize_mrc<8>(args);
        return;
      default:
        return;
    }
  }

  switch (args.nof_ports) {
    case 2:
      equalize_layers<2>(args);
      return;
    case 4:
      equalize_layers<4>(args);
      return;
    case 8:
      equalize_layers<8>(args);
      return;
    default:
      return;
  }
}

/// Gets the entry points of the kernels of the target.
inline target_kernels get_target_kernels()
{
  return {HWY_TARGET, &equalize};
}

} // namespace HWY_NAMESPACE
} // namespace equalizer_hwy
} // namespace ocudu
HWY_AFTER_NAMESPACE();
