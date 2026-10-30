// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#pragma once

#include "ocudu/adt/expected.h"
#include "ocudu/phy/generic_functions/dft_processor.h"
#include "ocudu/phy/upper/channel_processors/prach/prach_detector.h"
#include "ocudu/phy/upper/channel_processors/prach/prach_generator.h"

namespace ocudu {

/// Implements a parameter validator for the PRACH detector.
class prach_detector_validator_impl : public prach_detector_validator
{
public:
  // See interface for documentation.
  error_type<std::string> is_valid(const prach_detector::configuration& config) const override;
};

/// \brief Implements a simple PRACH detector.
///
/// Detects PRACH sequences from the frequency-domain channel samples. The detector is inspired by the generalized
/// log-likelihood ratio detection test.
class prach_detector_generic_impl : public prach_detector
{
public:
  /// \brief Constructor - Acquires ownership of the internal components.
  /// \param[in] idft_long_       Inverse DFT processor for long preambles.
  /// \param[in] idft_short_      Inverse DFT processor for short preambles.
  /// \param[in] generator_       PRACH frequency-domain sequence generator.
  /// \param[in] th_scaling       PRACH threshold scaling factor.
  /// \remark Assertions are triggered if the IDFT sizes are not \ref IDFT_LONG_SIZE and \ref IDFT_SHORT_SIZE, or if the
  /// threshold scaling factor is not positive.
  prach_detector_generic_impl(std::unique_ptr<dft_processor>   idft_long_,
                              std::unique_ptr<dft_processor>   idft_short_,
                              std::unique_ptr<prach_generator> generator_,
                              float                            th_scaling);

  // See interface for documentation.
  prach_detection_result detect(const prach_buffer& input, const configuration& config) override;

private:
  /// IDFT size for long preambles, for which the detection thresholds are calibrated.
  static constexpr unsigned IDFT_LONG_SIZE = 1024;
  /// IDFT size for short preambles, for which the detection thresholds are calibrated.
  static constexpr unsigned IDFT_SHORT_SIZE = 256;

  /// \brief Detection threshold correction factor.
  ///
  /// The actual detection threshold is given by the default value multiplied by this scaling factor.
  float threshold_scaling = 1.0F;

  /// Temporary storage for the modulus square of the correlation, accumulated across ports and symbols.
  std::array<float, IDFT_LONG_SIZE> mod_square_global_storage;
  /// Temporary storage for the preamble symbols, combined if required.
  std::array<cf_t, prach_constants::LONG_SEQUENCE_LENGTH> combined_symbols_storage;

  /// Inverse DFT processor for long preambles.
  std::unique_ptr<dft_processor> idft_long;
  /// Inverse DFT processor for short preambles.
  std::unique_ptr<dft_processor> idft_short;
  /// PRACH frequency-domain sequence generator.
  std::unique_ptr<prach_generator> generator;
};

} // namespace ocudu
