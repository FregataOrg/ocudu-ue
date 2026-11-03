// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

/// \file
/// \brief Sample conversion between baseband gateway buffers and the bladeRF synchronous interface.
///
/// Baseband gateway buffers hold one buffer of full-scale 16-bit complex samples per channel. The libbladeRF
/// synchronous interface exchanges a single buffer of SC16 Q11 samples, interleaved across channels. The functions
/// rescale the samples by \ref bladerf_q11_shift bits and interleave or deinterleave the channels.

#pragma once

#include "ocudu/adt/span.h"
#include <cstdint>

namespace ocudu {

class baseband_gateway_buffer_reader;
class baseband_gateway_buffer_writer;

/// \brief Number of bits between full-scale 16-bit samples and bladeRF Q11 samples.
///
/// bladeRF SC16 Q11 samples carry 12 significant bits in the range [-2048, 2047].
static constexpr unsigned bladerf_q11_shift = 4;

/// \brief Converts baseband samples into bladeRF interleaved SC16 Q11 samples.
///
/// The destination holds, for each sample instant, the I and Q components of each channel in ascending channel order.
/// Negative values round towards minus infinity.
///
/// \param[out] dst         Destination interleaved buffer of at least <tt>2 * nof_samples * nof_channels</tt> values.
/// \param[in]  src         Source baseband buffer.
/// \param[in]  offset      Index of the first source sample to convert.
/// \param[in]  nof_samples Number of samples per channel to convert.
void convert_ci16_to_bladerf_q11(span<int16_t>                         dst,
                                 const baseband_gateway_buffer_reader& src,
                                 unsigned                              offset,
                                 unsigned                              nof_samples);

/// \brief Converts bladeRF interleaved SC16 Q11 samples into baseband samples.
///
/// \param[out] dst         Destination baseband buffer.
/// \param[in]  offset      Index of the first destination sample to write.
/// \param[in]  src         Source interleaved buffer. See \ref convert_ci16_to_bladerf_q11 for the layout.
/// \param[in]  nof_samples Number of samples per channel to convert.
void convert_bladerf_q11_to_ci16(baseband_gateway_buffer_writer& dst,
                                 unsigned                        offset,
                                 span<const int16_t>             src,
                                 unsigned                        nof_samples);

} // namespace ocudu
