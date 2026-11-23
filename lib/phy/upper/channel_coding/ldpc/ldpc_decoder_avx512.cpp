// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

/// \file
/// \brief LDPC decoder - definition of the AVX512-optimized implementation.

#include "ldpc_decoder_avx512.h"
#include "avx512_support.h"
#include "ldpc_decoder_driver.h"

using namespace ocudu;

namespace {

/// LDPC decoder kernel based on AVX512 intrinsics. See \ref ldpc_decoder_driver for the documentation.
struct ldpc_decoder_kernel_avx512 {
  using vector_type              = __m512i;
  static constexpr unsigned size = AVX512_SIZE_BYTE;

  static __always_inline __m512i load(const int8_t* ptr) { return _mm512_loadu_si512(ptr); }

  static __always_inline void store(int8_t* ptr, __m512i value) { _mm512_storeu_si512(ptr, value); }

  static __always_inline __m512i broadcast(int8_t value) { return _mm512_set1_epi8(value); }

  static __always_inline __m512i var_to_check(__m512i soft_epi8, __m512i c2v_epi8)
  {
    const __m512i llr_max_epi8     = _mm512_set1_epi8(LLR_MAX.to_value_type());
    const __m512i llr_min_epi8     = _mm512_set1_epi8(LLR_MIN.to_value_type());
    const __m512i llr_inf_epi8     = _mm512_set1_epi8(LLR_INFINITY.to_value_type());
    const __m512i llr_neg_inf_epi8 = _mm512_set1_epi8(-LLR_INFINITY.to_value_type());

    // By definition, the difference between two LLRs saturates at +/- LLR_MAX. Moreover, if either term is infinite,
    // so is the result, with proper sign.
    // v2c = (soft - c2v > LLR_MAX) ? LLR_MAX : (soft - c2v)
    __m512i v2c_epi8 = _mm512_min_epi8(_mm512_subs_epi8(soft_epi8, c2v_epi8), llr_max_epi8);

    // v2c = (v2c < MIN_LLR) ? MIN_LLR : v2c
    v2c_epi8 = _mm512_max_epi8(v2c_epi8, llr_min_epi8);

    // Ensure that soft = +/- infinity implies v2c = +/- infinity.
    // v2c = (soft < infinity) ? v2c : infinity
    __mmask64 mask = _mm512_cmpgt_epi8_mask(llr_inf_epi8, soft_epi8);
    v2c_epi8       = _mm512_mask_blend_epi8(mask, llr_inf_epi8, v2c_epi8);

    // v2c = (soft > - infinity) ? v2c : - infinity
    mask = _mm512_cmpgt_epi8_mask(soft_epi8, llr_neg_inf_epi8);
    return _mm512_mask_blend_epi8(mask, llr_neg_inf_epi8, v2c_epi8);
  }

  static __always_inline void analyze(__m512i& min_epi8,
                                      __m512i& second_min_epi8,
                                      __m512i& min_index_epi8,
                                      __m512i& sign_prod_epi8,
                                      __m512i  v2c_epi8,
                                      __m512i  var_index_epi8)
  {
    // Store the sign of the cumulative product of all variable nodes.
    sign_prod_epi8 = _mm512_xor_si512(sign_prod_epi8, v2c_epi8);

    // Find the minimum variable-to-check message (in absolute value).
    __m512i   abs_v2c_epi8 = _mm512_abs_epi8(v2c_epi8);
    __mmask64 mask_min     = _mm512_cmpgt_epi8_mask(min_epi8, abs_v2c_epi8);
    // The following quantity is needed to find the second-smallest message.
    __m512i help_min_epi8 = _mm512_mask_blend_epi8(mask_min, abs_v2c_epi8, min_epi8);
    min_epi8              = _mm512_mask_blend_epi8(mask_min, min_epi8, abs_v2c_epi8);

    // Store the index corresponding to the minimum.
    min_index_epi8 = _mm512_mask_blend_epi8(mask_min, min_index_epi8, var_index_epi8);

    // Find the second-minimum value.
    mask_min        = _mm512_cmpgt_epi8_mask(second_min_epi8, abs_v2c_epi8);
    second_min_epi8 = _mm512_mask_blend_epi8(mask_min, second_min_epi8, help_min_epi8);
  }

  static __always_inline __m512i scale(__m512i in_epi8, float scaling_factor)
  {
    return mm512::scale_epi8(in_epi8, scaling_factor, LLR_MAX.to_value_type());
  }

  static __always_inline __m512i check_to_var(__m512i v2c_epi8,
                                              __m512i min_epi8,
                                              __m512i second_min_epi8,
                                              __m512i min_index_epi8,
                                              __m512i sign_prod_epi8,
                                              __m512i var_index_epi8)
  {
    // The check-to-variable message is the minimum of all variable-to-check messages but the current one: that is, if
    // the current one is the minimum, take the second-minimum.
    __mmask64 mask_is_min = _mm512_cmpeq_epi8_mask(var_index_epi8, min_index_epi8);
    __m512i   c2v_epi8    = _mm512_mask_blend_epi8(mask_is_min, min_epi8, second_min_epi8);

    // Sign of the cumulative product of all variable-to-check messages but the current one (same as multiplying the
    // sign of all messages by the sign of the current one).
    __m512i final_sign_epi8 = _mm512_xor_si512(v2c_epi8, sign_prod_epi8);

    // Assign the sign to the message:
    //   - first compute the negative message by taking the two's complement (invert all bits and add one);
    __m512i negative_c2v_epi8 = _mm512_xor_si512(c2v_epi8, _mm512_set1_epi8(-1));
    negative_c2v_epi8         = _mm512_add_epi8(negative_c2v_epi8, _mm512_set1_epi8(1));
    //   - then look at "final_sign_epi8" to decide which messages are positive and which not;
    __mmask64 mask_pos = _mm512_cmpge_epi8_mask(final_sign_epi8, _mm512_setzero_si512());
    //   - finally, take either the positive or the negative message according to the computed mask.
    return _mm512_mask_blend_epi8(mask_pos, negative_c2v_epi8, c2v_epi8);
  }

  static __always_inline __m512i soft_bits(__m512i v2c_epi8, __m512i c2v_epi8)
  {
    const __m512i llr_max_epi8     = _mm512_set1_epi8(LLR_MAX.to_value_type());
    const __m512i llr_min_epi8     = _mm512_set1_epi8(LLR_MIN.to_value_type());
    const __m512i llr_inf_epi8     = _mm512_set1_epi8(LLR_INFINITY.to_value_type());
    const __m512i llr_neg_inf_epi8 = _mm512_set1_epi8(-LLR_INFINITY.to_value_type());

    // Get a mask of the infinite check-to-var messages.
    __mmask64 is_check_plus_infty  = _mm512_cmpgt_epi8_mask(c2v_epi8, llr_max_epi8);
    __mmask64 is_check_minus_infty = _mm512_cmpgt_epi8_mask(llr_min_epi8, c2v_epi8);
    // Get a mask of the infinite var-to_check messages.
    __mmask64 is_var_plus_infty  = _mm512_cmpgt_epi8_mask(v2c_epi8, llr_max_epi8);
    __mmask64 is_var_minus_infty = _mm512_cmpgt_epi8_mask(llr_min_epi8, v2c_epi8);

    // Add check-to-variable and variable-to-check messages.
    __m512i soft_epi8 = _mm512_adds_epi8(c2v_epi8, v2c_epi8);

    // Soft bits are +INFINITY if they are larger than LLR_MAX or if at least one of the addends is (but not if the two
    // addends are both infinity but with opposite signs).
    __mmask64 mask        = _mm512_cmpgt_epi8_mask(soft_epi8, llr_max_epi8);
    __mmask64 mask_inputs = _kandn_mask64(is_var_minus_infty, is_check_plus_infty);
    __mmask64 mask_tmp    = _kandn_mask64(is_check_minus_infty, is_var_plus_infty);
    mask_inputs           = _kor_mask64(mask_inputs, mask_tmp);
    mask                  = _kor_mask64(mask, mask_inputs);
    soft_epi8             = _mm512_mask_blend_epi8(mask, soft_epi8, llr_inf_epi8);

    // Soft bits are -INFINITY if they are smaller than LLR_MIN or if at least one of the addends is (but not if the two
    // addends are both infinity but with opposite signs).
    mask        = _mm512_cmpgt_epi8_mask(llr_min_epi8, soft_epi8);
    mask_inputs = _kandn_mask64(is_var_plus_infty, is_check_minus_infty);
    mask_tmp    = _kandn_mask64(is_check_plus_infty, is_var_minus_infty);
    mask_inputs = _kor_mask64(mask_inputs, mask_tmp);
    mask        = _kor_mask64(mask, mask_inputs);
    return _mm512_mask_blend_epi8(mask, soft_epi8, llr_neg_inf_epi8);
  }
};

} // namespace

std::unique_ptr<ldpc_decoder> ocudu::create_ldpc_decoder_avx512(bool force_decoding, bool early_stop_syndrome)
{
  return std::make_unique<ldpc_decoder_driver<ldpc_decoder_kernel_avx512>>(force_decoding, early_stop_syndrome);
}
