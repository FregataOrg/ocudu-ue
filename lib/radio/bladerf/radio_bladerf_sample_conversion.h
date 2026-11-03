// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#pragma once

#include "ocudu/adt/span.h"
#include "ocudu/gateways/baseband/buffer/baseband_gateway_buffer_reader.h"
#include "ocudu/gateways/baseband/buffer/baseband_gateway_buffer_writer.h"
#include "ocudu/support/ocudu_assert.h"
#include <cstdint>

namespace ocudu {

/// \brief Scaling between full-scale 16-bit samples and bladeRF Q11 samples.
///
/// bladeRF SC16 Q11 samples carry 12 significant bits in the range [-2048, 2047].
static constexpr int16_t bladerf_q11_scaling = 16;

/// \brief Converts baseband samples into bladeRF interleaved SC16 Q11 samples.
///
/// The destination holds, for each sample instant, the I and Q components of each channel in ascending channel order.
///
/// \param[out] dst         Destination interleaved buffer of at least <tt>2 * nof_samples * nof_channels</tt> values.
/// \param[in]  src         Source baseband buffer.
/// \param[in]  offset      Index of the first source sample to convert.
/// \param[in]  nof_samples Number of samples per channel to convert.
inline void convert_ci16_to_bladerf_q11(span<int16_t>                         dst,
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

  for (unsigned i_channel = 0; i_channel != nof_channels; ++i_channel) {
    span<const ci16_t> channel = src[i_channel].subspan(offset, nof_samples);
    int16_t*           out     = dst.data() + 2 * i_channel;
    for (unsigned i_sample = 0; i_sample != nof_samples; ++i_sample) {
      out[0] = static_cast<int16_t>(channel[i_sample].real() / bladerf_q11_scaling);
      out[1] = static_cast<int16_t>(channel[i_sample].imag() / bladerf_q11_scaling);
      out += 2 * nof_channels;
    }
  }
}

/// \brief Converts bladeRF interleaved SC16 Q11 samples into baseband samples.
///
/// \param[out] dst         Destination baseband buffer.
/// \param[in]  offset      Index of the first destination sample to write.
/// \param[in]  src         Source interleaved buffer. See \ref convert_ci16_to_bladerf_q11 for the layout.
/// \param[in]  nof_samples Number of samples per channel to convert.
inline void convert_bladerf_q11_to_ci16(baseband_gateway_buffer_writer& dst,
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

  for (unsigned i_channel = 0; i_channel != nof_channels; ++i_channel) {
    span<ci16_t>   channel = dst[i_channel].subspan(offset, nof_samples);
    const int16_t* in      = src.data() + 2 * i_channel;
    for (unsigned i_sample = 0; i_sample != nof_samples; ++i_sample) {
      channel[i_sample] = {static_cast<int16_t>(in[0] * bladerf_q11_scaling),
                           static_cast<int16_t>(in[1] * bladerf_q11_scaling)};
      in += 2 * nof_channels;
    }
  }
}

} // namespace ocudu
