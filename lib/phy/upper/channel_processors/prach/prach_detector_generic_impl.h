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
  /// \param[in] short_win        Boolean flag: if true the detection uses a shorter observation window.
  /// \remark Assertions are triggered if the IDFT sizes are smaller than their sequences or greater than \ref
  /// MAX_IDFT_SIZE.
  prach_detector_generic_impl(std::unique_ptr<dft_processor>   idft_long_,
                              std::unique_ptr<dft_processor>   idft_short_,
                              std::unique_ptr<prach_generator> generator_,
                              float                            th_scaling,
                              bool                             short_win);

  // See interface for documentation.
  prach_detection_result detect(const prach_buffer& input, const configuration& config) override;

private:
  /// Maximum IDFT size allowed.
  static constexpr unsigned MAX_IDFT_SIZE = 4096;
  /// [Implementation-defined] Largest sidelobe level, relative to the main peak, that a detected peak can have.
  static constexpr float max_sidelobe_level = 0.1F;
  /// [Implementation-defined] Margin over the sinc sidelobe envelope below which a peak is a sidelobe of a stronger
  /// one.
  static constexpr float sidelobe_margin = 4.0F;
  /// [Implementation-defined] Ratio to the median above which a sample is excluded from the reference noise level.
  static constexpr float reference_outlier_factor = 10.0F;

  /// \brief Estimates and accumulates the noise estimation.
  ///
  /// For each possible timing offset in the detection window, the noise is estimated by subtracting \c input (roughly
  /// speaking, an estimation of the PRACH power) from \c reference (roughly speaking, the total measured energy).
  ///
  /// \param[in,out] accumulator Noise estimation accumulator.
  /// \param[in]     reference   Reference power measurement, including noise.
  /// \param[in]     input       Input samples.
  /// \remark The input size must be equal to the accumulator size.
  static void vector_noise_estimation(span<float> accumulator, float reference, span<const float> input)
  {
    std::transform(
        input.begin(), input.end(), accumulator.begin(), accumulator.begin(), [&reference](float value, float acc) {
          float diff = reference - value;
          if (!std::isnormal(diff)) {
            diff = 1e-9F;
          }
          return diff + acc;
        });
  }

  /// Correlation tensor dimensions.
  enum class metric_global_dims : unsigned {
    /// Sample within a window.
    sample = 0,
    /// Correlation window for a sample.
    window,
    /// Total number of dimensions.
    all,
  };

  /// \brief Detection threshold correction factor.
  ///
  /// The actual detection threshold is given by the default value multiplied by this scaling factor.
  float threshold_scaling = 1.0F;

  /// \brief Small PRACH detection window flag.
  ///
  /// Set to true to use a shorter observation window in the PRACH detector, which may help detection when a lot of UEs
  /// try to access at the same time.
  bool short_window = false;

  /// Temporal storage.
  std::array<float, MAX_IDFT_SIZE> mod_square_global_storage;
  std::array<cf_t, MAX_IDFT_SIZE>  combined_symbols_storage;
  std::array<float, MAX_IDFT_SIZE> mod_square_storage;
  /// Samples of the reference noise level window.
  std::array<float, MAX_IDFT_SIZE> reference_storage;
  /// Samples of the reference noise level window, partially sorted to find the median.
  std::array<float, MAX_IDFT_SIZE> reference_sorted_storage;

  std::unique_ptr<dft_processor>   idft_long;
  std::unique_ptr<dft_processor>   idft_short;
  std::unique_ptr<prach_generator> generator;
};

} // namespace ocudu
