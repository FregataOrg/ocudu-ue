// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#include "dft_processor_generic_impl.h"
#include "dft_last_stage.h"
#include "ocudu/ocuduvec/simd.h"
#include "ocudu/support/math/math_utils.h"
#include <cmath>

using namespace ocudu;

namespace {

// Implements the 16-bit integer output of a DFT of size N by converting the full single-precision DFT output.
template <unsigned N>
class generic_dft_leaf : public generic_dft_N
{
public:
  void run_ci16(ci16_t* out, const cf_t* in, cf_t* scratch) const override
  {
    run(scratch, in);
    dft_last_stage::convert(span<ci16_t>(out, N), span<const cf_t>(scratch, N));
  }
};

// Implements a DFT of any arbitrary size.
template <unsigned N, typename Enable = void>
class generic_dft_dit : public generic_dft_leaf<N>
{
private:
  unsigned                stride;
  std::array<cf_t, N * N> tables;

public:
  generic_dft_dit(float sign, unsigned stride_) : stride(stride_)
  {
    std::array<cf_t, N> cexp;
    for (unsigned k = 0; k != N; ++k) {
      cexp[k] = std::polar(1.0F, sign * TWOPI * static_cast<float>(k) / static_cast<float>(N));
    }

    for (unsigned k = 0; k != N; ++k) {
      for (unsigned n = 0; n != N; ++n) {
        tables[N * k + n] = cexp[(k * n) % N];
      }
    }
  }

  void run(cf_t* out, const cf_t* in) const override
  {
    std::array<cf_t, N> in_block;
    cf_t                sum = 0;
    for (unsigned n = 0; n != N; ++n) {
      in_block[n] = in[stride * n];
      sum += in_block[n];
    }
    out[0] = sum;

    for (unsigned k = 1; k != N; ++k) {
      const cf_t* table = &tables[N * k];

      sum = in_block[0];

      for (unsigned n = 1; n != N; ++n) {
        cf_t in_sample = in_block[n];
        cf_t coeff     = table[n];
        sum += in_sample * coeff;
      }

      out[k] = sum;
    }
  }
};

// Implements a DFT of size N multiple of R following a decimation-in-time algorithm.
//
// The DFT equation is rearranged into R sub-DFTs of size N / R over the discrete-time indices n = {r, r + R, r + 2R,
// ...}, with r = {0, 1, ..., R - 1}. The last stage weights the sub-DFTs with twiddle factors and combines them with an
// R-point butterfly.
//
// It relies on templates for optimization purposes.
template <unsigned N, unsigned R>
class generic_dft_radix : public generic_dft_N
{
private:
  static constexpr unsigned M = N / R;
  unsigned                  stride;
  generic_dft_dit<M>        sub_dft;
  dft_last_stage            last_stage;

  // Computes the sub-DFTs and stores them consecutively in out.
  void run_sub_dfts(cf_t* out, const cf_t* in) const
  {
    for (unsigned r = 0; r != R; ++r) {
      sub_dft.run(&out[r * M], &in[r * stride]);
    }
  }

public:
  generic_dft_radix(float sign, unsigned stride_) : stride(stride_), sub_dft(sign, R * stride), last_stage(N, R, sign)
  {
  }

  void run(cf_t* out, const cf_t* in) const override
  {
    run_sub_dfts(out, in);
    last_stage.run(span<cf_t>(out, N), span<const cf_t>(out, N));
  }

  void run_ci16(ci16_t* out, const cf_t* in, cf_t* scratch) const override
  {
    run_sub_dfts(scratch, in);
    last_stage.run(span<ci16_t>(out, N), span<const cf_t>(scratch, N));
  }
};

// Implements a DFT of size N multiple of 2, but not of 3 or 5.
template <unsigned N>
class generic_dft_dit<N, std::enable_if_t<((N % 2 == 0) && (N % 3 != 0) && (N % 5 != 0))>>
  : public generic_dft_radix<N, 2>
{
public:
  using generic_dft_radix<N, 2>::generic_dft_radix;
};

// Implements a DFT of size N multiple of 3, but not of 5.
template <unsigned N>
class generic_dft_dit<N, std::enable_if_t<((N % 3 == 0) && (N % 5 != 0))>> : public generic_dft_radix<N, 3>
{
public:
  using generic_dft_radix<N, 3>::generic_dft_radix;
};

// Implements a DFT of size N multiple of 5.
template <unsigned N>
class generic_dft_dit<N, std::enable_if_t<(N % 5 == 0)>> : public generic_dft_radix<N, 5>
{
public:
  using generic_dft_radix<N, 5>::generic_dft_radix;
};

// Implements a DFT of size 3.
template <>
class generic_dft_dit<3> : public generic_dft_leaf<3>
{
private:
  unsigned stride;
  cf_t     cexp_pi_3;

public:
  generic_dft_dit(float sign, unsigned stride_) : stride(stride_) { cexp_pi_3 = std::polar(1.0F, sign * TWOPI / 3.0F); }

  void run(cf_t* out, const cf_t* in) const override
  {
    cf_t a0 = in[0];
    cf_t a1 = in[stride];
    cf_t a2 = in[2 * stride];

    float a1_rere = a1.real() * cexp_pi_3.real();
    float a1_reim = a1.real() * cexp_pi_3.imag();
    float a1_imre = a1.imag() * cexp_pi_3.real();
    float a1_imim = a1.imag() * cexp_pi_3.imag();

    float a2_rere = a2.real() * cexp_pi_3.real();
    float a2_reim = a2.real() * cexp_pi_3.imag();
    float a2_imre = a2.imag() * cexp_pi_3.real();
    float a2_imim = a2.imag() * cexp_pi_3.imag();

    out[0] = a0 + a1 + a2;
    out[1] = a0 + cf_t(a1_rere - a1_imim, a1_imre + a1_reim) + cf_t(a2_rere + a2_imim, a2_imre - a2_reim);
    out[2] = a0 + cf_t(a1_rere + a1_imim, a1_imre - a1_reim) + cf_t(a2_rere - a2_imim, a2_imre + a2_reim);
  }
};

// Implements a DFT of size 4.
template <>
class generic_dft_dit<4, void> : public generic_dft_leaf<4>
{
private:
  float    sign;
  unsigned stride;

public:
  generic_dft_dit(float sign_, unsigned stride_) : sign(sign_), stride(stride_) {}

  void run(cf_t* out, const cf_t* in) const override
  {
    using namespace std::complex_literals;

    cf_t a0 = in[0];
    cf_t a1 = in[stride];
    cf_t a2 = in[2 * stride];
    cf_t a3 = in[3 * stride];

    cf_t p0 = a0 + a2;
    cf_t q0 = a0 - a2;

    cf_t p1 = a1 + a3;
    cf_t q1 = (1.0if * sign) * (a1 - a3);

    out[0] = p0 + p1;
    out[1] = q0 + q1;
    out[2] = p0 - p1;
    out[3] = q0 - q1;
  }
};

#if OCUDU_SIMD_CF_SIZE > 4

// Implements a DFT of size OCUDU_SIMD_CF_SIZE.
template <>
class generic_dft_dit<OCUDU_SIMD_CF_SIZE> : public generic_dft_leaf<OCUDU_SIMD_CF_SIZE>
{
private:
  static constexpr unsigned N = OCUDU_SIMD_CF_SIZE;
  unsigned                  stride;
  std::array<float, N * N>  tables_re;
  std::array<float, N * N>  tables_im;

public:
  generic_dft_dit(float sign, unsigned stride_) : stride(stride_)
  {
    std::array<cf_t, N> cexp;
    for (unsigned k = 0; k != N; ++k) {
      cexp[k] = std::polar(1.0F, sign * TWOPI * static_cast<float>(k) / static_cast<float>(N));
    }

    for (unsigned k = 0; k != N; ++k) {
      for (unsigned n = 0; n != N; ++n) {
        cf_t w               = cexp[(k * n) % N];
        tables_re[N * k + n] = w.real();
        tables_im[N * k + n] = w.imag();
      }
    }
  }

  void run(cf_t* out, const cf_t* in) const override
  {
    simd_cf_t p_simd = ocudu_simd_cf_set1(in[0]);
    for (unsigned n = 1; n != N; ++n) {
      simd_cf_t p_in_simd = ocudu_simd_cf_set1(in[stride * n]);
      simd_cf_t w_simd    = ocudu_simd_loadu(&tables_re[n * N], &tables_im[n * N]);

      p_simd = ocudu_simd_cf_add(p_simd, ocudu_simd_cf_prod(p_in_simd, w_simd));
    }

    ocudu_simd_storeu(out, p_simd);
  }
};

#endif // OCUDU_SIMD_CF_SIZE > 4

#if (2 * OCUDU_SIMD_CF_SIZE) > 4

// Implements a DFT of size 2 * OCUDU_SIMD_CF_SIZE.
template <>
class generic_dft_dit<2 * OCUDU_SIMD_CF_SIZE> : public generic_dft_leaf<2 * OCUDU_SIMD_CF_SIZE>
{
private:
  static constexpr unsigned N = OCUDU_SIMD_CF_SIZE;
  unsigned                  stride;
  alignas(SIMD_BYTE_ALIGN) std::array<float, N * N> tables_re;
  alignas(SIMD_BYTE_ALIGN) std::array<float, N * N> tables_im;

public:
  generic_dft_dit(float sign, unsigned stride_) : stride(stride_)
  {
    std::array<cf_t, N> cexp;
    for (unsigned k = 0; k != N; ++k) {
      cexp[k] = std::polar(1.0F, sign * TWOPI * static_cast<float>(k) / static_cast<float>(N));
    }

    for (unsigned k = 0; k != N; ++k) {
      for (unsigned n = 0; n != N; ++n) {
        cf_t w               = cexp[(k * n) % N];
        tables_re[N * k + n] = w.real();
        tables_im[N * k + n] = w.imag();
      }
    }

    for (unsigned k = 0; k != N; ++k) {
      cf_t w       = std::polar(1.0F, sign * TWOPI * static_cast<float>(k) / static_cast<float>(2 * N));
      tables_re[k] = w.real();
      tables_im[k] = w.imag();
    }
  }

  void run(cf_t* out, const cf_t* in) const override
  {
    simd_cf_t p_simd = ocudu_simd_cf_set1(*in);
    in += stride;
    simd_cf_t q_simd = ocudu_simd_cf_set1(*in);
    in += stride;
    for (unsigned n = 1; n != N; ++n) {
      simd_cf_t p_in_simd = ocudu_simd_cf_set1(*in);
      in += stride;
      simd_cf_t q_in_simd = ocudu_simd_cf_set1(*in);
      in += stride;
      simd_cf_t w_simd = ocudu_simd_load(&tables_re[N * n], &tables_im[N * n]);

      p_simd += p_in_simd * w_simd;
      q_simd += q_in_simd * w_simd;
    }

    q_simd = q_simd * ocudu_simd_load(tables_re.data(), tables_im.data());

    ocudu_simd_storeu(out, p_simd + q_simd);
    ocudu_simd_storeu(out + N, p_simd - q_simd);
  }
};

#endif // (2 * OCUDU_SIMD_CF_SIZE) > 4

// Implements a DFT of size 9.
template <>
class generic_dft_dit<9, void> : public generic_dft_leaf<9>
{
private:
  unsigned             stride;
  std::array<cf_t, 81> tables;

public:
  generic_dft_dit(float sign, unsigned stride_) : stride(stride_)
  {
    std::array<cf_t, 9> cexp;
    for (unsigned k = 0; k != 9; ++k) {
      cexp[k] = std::polar(1.0F, sign * TWOPI * static_cast<float>(k) / 9.0F);
    }

    for (unsigned k = 0; k != 9; ++k) {
      for (unsigned n = 0; n != 9; ++n) {
        tables[9 * k + n] = cexp[(k * n) % 9];
      }
    }
  }

  void run(cf_t* out, const cf_t* in) const override
  {
    cf_t sum = 0;
    for (unsigned n = 0; n != 9; ++n) {
      sum += in[stride * n];
    }
    out[0] = sum;

    for (unsigned k = 1; k != 5; ++k) {
      const cf_t* table = &tables[9 * k];

      cf_t sum0 = in[0];
      cf_t sum1 = in[0];

      for (unsigned n = 1; n != 9; ++n) {
        float prod_rere = in[stride * n].real() * table[n].real();
        float prod_imim = in[stride * n].imag() * table[n].imag();
        float prod_reim = in[stride * n].real() * table[n].imag();
        float prod_imre = in[stride * n].imag() * table[n].real();
        sum0 += cf_t(prod_rere - prod_imim, prod_imre + prod_reim);
        sum1 += cf_t(prod_rere + prod_imim, prod_imre - prod_reim);
      }

      out[k]     = sum0;
      out[9 - k] = sum1;
    }
  }
};

} // namespace

#define CREATE_GENERIC_DFT_DIT(SIZE)                                                                                   \
  do {                                                                                                                 \
    if (input.size() == (SIZE)) {                                                                                      \
      generic_dft = std::make_unique<generic_dft_dit<SIZE>>(sign, 1);                                                  \
      return;                                                                                                          \
    }                                                                                                                  \
  } while (false)

dft_processor_generic_impl::dft_processor_generic_impl(const configuration& dft_config) :
  dir(dft_config.dir), input(dft_config.size), output(dft_config.size)
{
  float sign = (dir == dft_processor::direction::DIRECT) ? -1 : +1;

  CREATE_GENERIC_DFT_DIT(12);
  CREATE_GENERIC_DFT_DIT(24);
  CREATE_GENERIC_DFT_DIT(36);
  CREATE_GENERIC_DFT_DIT(48);
  CREATE_GENERIC_DFT_DIT(60);
  CREATE_GENERIC_DFT_DIT(72);
  CREATE_GENERIC_DFT_DIT(96);
  CREATE_GENERIC_DFT_DIT(108);
  CREATE_GENERIC_DFT_DIT(120);
  CREATE_GENERIC_DFT_DIT(128);
  CREATE_GENERIC_DFT_DIT(144);
  CREATE_GENERIC_DFT_DIT(180);
  CREATE_GENERIC_DFT_DIT(192);
  CREATE_GENERIC_DFT_DIT(216);
  CREATE_GENERIC_DFT_DIT(240);
  CREATE_GENERIC_DFT_DIT(256);
  CREATE_GENERIC_DFT_DIT(288);
  CREATE_GENERIC_DFT_DIT(300);
  CREATE_GENERIC_DFT_DIT(324);
  CREATE_GENERIC_DFT_DIT(360);
  CREATE_GENERIC_DFT_DIT(384);
  CREATE_GENERIC_DFT_DIT(432);
  CREATE_GENERIC_DFT_DIT(480);
  CREATE_GENERIC_DFT_DIT(512);
  CREATE_GENERIC_DFT_DIT(540);
  CREATE_GENERIC_DFT_DIT(576);
  CREATE_GENERIC_DFT_DIT(600);
  CREATE_GENERIC_DFT_DIT(648);
  CREATE_GENERIC_DFT_DIT(720);
  CREATE_GENERIC_DFT_DIT(768);
  CREATE_GENERIC_DFT_DIT(864);
  CREATE_GENERIC_DFT_DIT(900);
  CREATE_GENERIC_DFT_DIT(960);
  CREATE_GENERIC_DFT_DIT(972);
  CREATE_GENERIC_DFT_DIT(1024);
  CREATE_GENERIC_DFT_DIT(1080);
  CREATE_GENERIC_DFT_DIT(1152);
  CREATE_GENERIC_DFT_DIT(1200);
  CREATE_GENERIC_DFT_DIT(1296);
  CREATE_GENERIC_DFT_DIT(1440);
  CREATE_GENERIC_DFT_DIT(1500);
  CREATE_GENERIC_DFT_DIT(1536);
  CREATE_GENERIC_DFT_DIT(1620);
  CREATE_GENERIC_DFT_DIT(1728);
  CREATE_GENERIC_DFT_DIT(1800);
  CREATE_GENERIC_DFT_DIT(1920);
  CREATE_GENERIC_DFT_DIT(1944);
  CREATE_GENERIC_DFT_DIT(2048);
  CREATE_GENERIC_DFT_DIT(2160);
  CREATE_GENERIC_DFT_DIT(2304);
  CREATE_GENERIC_DFT_DIT(2400);
  CREATE_GENERIC_DFT_DIT(2592);
  CREATE_GENERIC_DFT_DIT(2700);
  CREATE_GENERIC_DFT_DIT(2880);
  CREATE_GENERIC_DFT_DIT(2916);
  CREATE_GENERIC_DFT_DIT(3000);
  CREATE_GENERIC_DFT_DIT(3072);
  CREATE_GENERIC_DFT_DIT(3240);
  CREATE_GENERIC_DFT_DIT(4096);
  CREATE_GENERIC_DFT_DIT(4608);
  CREATE_GENERIC_DFT_DIT(5760);
  CREATE_GENERIC_DFT_DIT(6144);
  CREATE_GENERIC_DFT_DIT(7200);
  CREATE_GENERIC_DFT_DIT(8192);
  CREATE_GENERIC_DFT_DIT(9216);
  CREATE_GENERIC_DFT_DIT(12288);
  CREATE_GENERIC_DFT_DIT(18432);
  CREATE_GENERIC_DFT_DIT(24576);
  CREATE_GENERIC_DFT_DIT(36864);
  CREATE_GENERIC_DFT_DIT(49152);
  CREATE_GENERIC_DFT_DIT(98304);
}

span<const cf_t> dft_processor_generic_impl::run()
{
  ocudu_assert(generic_dft, "DFT was not created.");

  generic_dft->run(output.data(), input.data());

  // Return the view of the output data.
  return output;
}

void dft_processor_generic_impl::run(span<ci16_t> out)
{
  ocudu_assert(generic_dft, "DFT was not created.");
  ocudu_assert(out.size() == output.size(), "Output size {} does not match DFT size {}.", out.size(), output.size());

  generic_dft->run_ci16(out.data(), input.data(), output.data());
}
