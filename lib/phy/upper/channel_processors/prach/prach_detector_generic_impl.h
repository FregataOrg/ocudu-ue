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
  /// [Implementation-defined] Window boundary tolerance in correlation samples, for estimation errors and UEs slightly
  /// ahead in time.
  static constexpr double window_tolerance = 0.5;
  /// [Implementation-defined] Largest order of the carrier frequency offset aliases checked for each peak.
  static constexpr unsigned max_alias_order = 32;
  /// [Implementation-defined] Largest carrier frequency offset, as a fraction of the subcarrier spacing, for which the
  /// aliases of a peak are discarded.
  static constexpr float max_cfo_fraction = 0.4F;
  /// [Implementation-defined] Margin over the alias power bound below which a peak is an alias of a stronger one.
  static constexpr float alias_margin = 1.4F;
  /// [Implementation-defined] Margin over the first-order alias power bound. It is smaller than for higher orders,
  /// since preambles without delay in other windows often sit close to the first-order alias positions.
  static constexpr float first_alias_margin = 1.1F;
  /// [Implementation-defined] Largest difference, in correlation samples, between the interpolated position of a
  /// first-order alias and the position predicted from the peak it comes from.
  static constexpr double alias_position_tolerance = 0.75;
  /// [Implementation-defined] Largest position difference for higher-order aliases, which are weaker and often overlap
  /// other aliases.
  static constexpr double high_order_alias_position_tolerance = 1.5;
  /// [Implementation-defined] Largest power ratio between a first-order alias and the alias of the opposite order, for
  /// the largest supported carrier frequency offset and with a margin.
  static constexpr float max_first_alias_asymmetry = 11.0F;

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
