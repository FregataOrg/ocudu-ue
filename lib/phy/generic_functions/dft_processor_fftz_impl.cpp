// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#include "dft_processor_fftz_impl.h"
#include "ocudu/support/ocudu_assert.h"

using namespace ocudu;

namespace {

/// FFTZ batched one-dimensional DFT layout.
struct fftz_layout {
  /// DFT size.
  int32_t size;
  /// Distance between consecutive input samples of the same DFT.
  int32_t in_stride;
  /// Distance between consecutive output samples of the same DFT.
  int32_t out_stride;
  /// Number of DFTs.
  int32_t nof_batches;
  /// Distance between the first input samples of consecutive DFTs.
  int32_t batch_in_stride;
  /// Distance between the first output samples of consecutive DFTs.
  int32_t batch_out_stride;
};

} // namespace

/// Creates an FFTZ handle for a batch of one-dimensional complex DFTs.
static void* create_fftz_handle(cf_t*                                   input,
                                cf_t*                                   output,
                                const fftz_layout&                      layout,
                                dft_processor::direction                dir,
                                const dft_processor_fftz_configuration& fftz_config)
{
  // FFTZ problem descriptor.
  aoclfftz_prob_desc_f fft_problem = {};
  // FFT dimensions. Since it is a one-dimensional transform, one dimension is enough to describe the FFT.
  aoclfftz_dim_t signal_dimemsions;
  // FFT batch dimensions.
  aoclfftz_dim_t batch_dimensions;

  // Set the FFT input and output.
  fft_problem.in  = reinterpret_cast<float*>(input);
  fft_problem.out = reinterpret_cast<float*>(output);

  // Set the dimensions and signal stride for a one-dimensional transform.
  signal_dimemsions.n          = layout.size;
  signal_dimemsions.in_stride  = layout.in_stride;
  signal_dimemsions.out_stride = layout.out_stride;
  fft_problem.dim_rank         = 1;
  fft_problem.dims             = &signal_dimemsions;

  // Set the batch dimensions and stride.
  batch_dimensions.n          = layout.nof_batches;
  batch_dimensions.in_stride  = layout.batch_in_stride;
  batch_dimensions.out_stride = layout.batch_out_stride;
  fft_problem.vec_rank        = 1;
  fft_problem.vecs            = &batch_dimensions;

  // Set the FFT type as complex.
  fft_problem.flags.fft_type = 0;
  // Set the FFT direction.
  fft_problem.flags.fft_direction = (dir == dft_processor::direction::DIRECT) ? 0 : 1;
  // Set in order storage.
  fft_problem.flags.storage_order = 0;
  // Set out of place FFT, since input and output vectors are different.
  fft_problem.flags.fft_placement = 1; // out-of-place (input/output are different vectors)
  // Set the transpose mode.
  fft_problem.flags.transpose_mode = 0;

  fft_problem.flags.bit_reproducibility = fftz_config.bit_reproducibility ? 1 : 0;

  // Disable multithreading options.
  fft_problem.pthr_fft.num_threads        = 1;
  fft_problem.pthr_fft.dynamic_load_model = 0;

  // Set the optimization level.
  fft_problem.cntrl_params.opt_level = fftz_config.opt_level;
  fft_problem.cntrl_params.opt_off   = 0;

  // Disable logging and stats reporting.
  fft_problem.cntrl_params.logger_mode   = AOCLFFTZ_LOG_NONE;
  fft_problem.cntrl_params.measure_stats = 0;

  // Configure the FFT problem.
  return aoclfftz_setup_f(&fft_problem);
}

dft_processor_fftz_impl::dft_processor_fftz_impl(const dft_processor_fftz_configuration& fftz_config,
                                                 const configuration&                    dft_config) :
  dir(dft_config.dir), input(dft_config.size), output(dft_config.size)
{
  int32_t size = static_cast<int32_t>(dft_config.size);

  // Create the full DFT with a single batch.
  handle = create_fftz_handle(input.data(), output.data(), {size, 1, 1, 1, size, size}, dir, fftz_config);

  report_error_if_not(handle != nullptr,
                      "FFTZ setup failed for size={} and direction={}.",
                      dft_config.size,
                      dft_processor::direction_to_string(dir));

  // Create the sub-DFTs of the last stage. The input of sub-DFT r is the decimated sequence starting at r with stride
  // R, and the sub-DFTs are stored consecutively in the output buffer.
  unsigned radix = dft_last_stage::select_radix(dft_config.size);
  last_stage     = dft_last_stage(dft_config.size, radix, (dir == direction::DIRECT) ? -1.0F : +1.0F);
  if (radix > 1) {
    int32_t radix_i32 = static_cast<int32_t>(radix);
    int32_t sub_size  = size / radix_i32;
    handle_split      = create_fftz_handle(
        input.data(), output.data(), {sub_size, radix_i32, 1, radix_i32, 1, sub_size}, dir, fftz_config);

    report_error_if_not(handle_split != nullptr,
                        "FFTZ split setup failed for size={}, radix={} and direction={}.",
                        dft_config.size,
                        radix,
                        dft_processor::direction_to_string(dir));
  }
}

dft_processor_fftz_impl::~dft_processor_fftz_impl()
{
  if (handle != nullptr) {
    aoclfftz_destroy(handle);
    handle = nullptr;
  }
  if (handle_split != nullptr) {
    aoclfftz_destroy(handle_split);
    handle_split = nullptr;
  }
}

span<const cf_t> dft_processor_fftz_impl::run()
{
  // Execute the FFT and place the result in the output buffer defined during setup.
  [[maybe_unused]] aoclfftz_error_type st = aoclfftz_execute(handle);

  ocudu_assert(st == AOCLFFTZ_SUCCESS,
               "FFTZ execution failed with status={}.",
               static_cast<std::underlying_type_t<aoclfftz_error_type>>(st));

  return output;
}

void dft_processor_fftz_impl::run(span<ci16_t> out)
{
  ocudu_assert(out.size() == output.size(), "Output size {} does not match DFT size {}.", out.size(), output.size());

  // Execute the sub-DFTs, or the full DFT if the last stage radix is one.
  [[maybe_unused]] aoclfftz_error_type st = aoclfftz_execute((handle_split != nullptr) ? handle_split : handle);

  ocudu_assert(st == AOCLFFTZ_SUCCESS,
               "FFTZ execution failed with status={}.",
               static_cast<std::underlying_type_t<aoclfftz_error_type>>(st));

  // Combine the sub-DFTs and convert to 16-bit integer.
  last_stage.run(out, output);
}
