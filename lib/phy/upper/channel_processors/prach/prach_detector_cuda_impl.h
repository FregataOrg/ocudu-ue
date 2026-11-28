// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#pragma once

#include "ocudu/cuda/adt/cuda_stream.h"
#include "ocudu/cuda/prach/prach_detector_backend.h"
#include "ocudu/ocudulog/ocudulog.h"
#include "ocudu/phy/upper/channel_processors/prach/factories.h"
#include "ocudu/phy/upper/channel_processors/prach/prach_detector.h"
#include "ocudu/phy/upper/channel_processors/prach/prach_generator.h"
#include "ocudu/ran/prach/prach_preamble_information.h"
#include "ocudu/support/executors/task_executor.h"
#include <atomic>
#include <cstdint>
#include <memory>
#include <mutex>
#include <vector>

namespace ocudu {

/// \brief PRACH detector that searches the preambles on an NVIDIA GPU.
///
/// The detector uses the fallback in three cases: the occasion is too small to offload, the device
/// is not prepared for the shape of the occasion, or the device failed the detection. It always
/// produces a result.
///
/// \section warmup Preparing the device
///
/// The backend builds the inverse DFT plan of a shape the first time it meets that shape, and
/// building it compiles a kernel. The PRACH executor shares its workers with the slot chain, so
/// paying tens of milliseconds inside \ref detect() holds back every request queued behind it.
///
/// The first occasion of a shape the backend is not prepared for therefore goes to the fallback,
/// and the plan is built on the executor the detector was given. The fallback is the detector the
/// non-accelerated build uses for every occasion, so it cannot miss a deadline, and the occasions
/// of that shape that follow run on the device.
///
/// The shape is read off the occasion in front of the detector, not being configured ahead of the
/// cell, because the number of batches the plan is built around follows the preamble format, the RA
/// subcarrier spacing, the zero correlation zone, the number of receive ports and the requested
/// preamble range. A shape guessed before the cell runs is a plan thrown away and built again.
///
/// A shape is prepared once. The backend holds one plan, so a cell alternating between two shapes
/// would otherwise have a build enqueued for each of them in turn; the shape that takes the plan
/// runs on the device and the other one stays on the fallback, which is where it would end up in
/// any case.
///
/// \remark An instance holds the state of one detection and is not safe to use from several threads
/// at once, as is the case for the generic detector. Use \ref create_prach_detector_pool_factory to
/// obtain one instance per thread.
class prach_detector_cuda_impl : public prach_detector
{
public:
  /// \brief Creates a CUDA-accelerated detector.
  ///
  /// \param[in] generator_ Generator of the root sequences the received samples are correlated with.
  /// \param[in] fallback_  Detector used when the detection is not offloaded or the device fails.
  /// \param[in] backend_   Device backend performing the detection.
  /// \param[in] stream_    CUDA stream carrying the enqueued detections.
  /// \param[in] config_    Offload limits.
  prach_detector_cuda_impl(std::unique_ptr<prach_generator>         generator_,
                           std::unique_ptr<prach_detector>          fallback_,
                           cuda::prach_detector_backend             backend_,
                           cuda::cuda_stream                        stream_,
                           const prach_detector_cuda_configuration& config_);

  ~prach_detector_cuda_impl() override;

  // See interface for documentation.
  prach_detection_result detect(const prach_buffer& input, const configuration& config) override;

  /// \brief Returns true when the backend holds the plan a detection of \c config needs.
  ///
  /// The backend holds one plan, so this answers for one shape at a time. See \ref warmup.
  bool is_warm_for(const configuration& config) const;

private:
  /// \brief Geometry of one detection.
  ///
  /// It holds the geometry handed to the device together with the quantities the result is converted
  /// with, both of which are derived from the same PRACH configuration.
  struct detection_geometry {
    cuda::prach_detector_geometry device;
    prach_preamble_information    preamble_info;
    double                        sampling_rate_hz;
  };

  /// Derives the geometry of a detection from its PRACH configuration.
  static detection_geometry make_geometry(const configuration& config);

  /// Returns true when the occasion is large enough to be worth offloading.
  bool is_worth_offloading(const configuration& config, const detection_geometry& geometry) const;

  /// Generates the root sequences the occasion is searched against, reusing the previous ones when
  /// the configuration has not changed.
  void prepare_roots(const configuration& config, const detection_geometry& geometry);

  /// Packs the received samples of an occasion into the layout expected by the CUDA device.
  void pack_input(const prach_buffer& input, const configuration& config, const detection_geometry& geometry);

  /// Identifies the root sequences currently held in \ref roots.
  static uint64_t make_roots_key(const configuration& config, const detection_geometry& geometry);

  /// \brief Identifies the inverse DFT plan a geometry needs.
  ///
  /// The backend builds the plan again whenever the inverse DFT size or the number of batches
  /// changes, so the two of them are its whole identity. Never zero, which stands for no plan.
  static uint64_t make_plan_key(const detection_geometry& geometry);

  /// \brief Enqueues the preparation of the backend for a geometry on \ref warmup_executor.
  ///
  /// \return True when the request is taken, false when a plan is already being built, the shape
  /// has been requested before, or the executor refused the task.
  bool request_warmup(const detection_geometry& geometry, uint64_t plan_key);

  std::unique_ptr<prach_generator>  generator;
  std::unique_ptr<prach_detector>   fallback;
  cuda::prach_detector_backend      backend;
  cuda::cuda_stream                 stream;
  prach_detector_cuda_configuration offload_limits;

  /// Received samples of the occasion being detected. (Packing layout: port-major, then symbol-major).
  std::vector<uint32_t> packed_input;
  /// Root sequences of the current PRACH configuration, one after another.
  std::vector<cf_t> roots;
  /// Identifies the configuration \ref roots was generated for. Zero when none has been generated.
  uint64_t roots_key = 0;

  /// Plan the backend holds, or zero when it holds none.
  std::atomic<uint64_t> warm_plan_key = {0};
  /// \brief Set while a build holds the backend.
  ///
  /// Read before every offloaded detection. It is only ever set by the thread the occasions arrive
  /// on, which is therefore the only thread that can find it clear and then offload, and it is
  /// cleared by the build that set it.
  std::atomic<bool> warmup_in_flight = {false};

  /// Builds the plans, or nullptr to build them on the thread the occasion arrives on.
  task_executor* warmup_executor = nullptr;
  /// \brief Plan a build failed for, or zero when no build has failed.
  ///
  /// Written by the build, read by the thread the occasions arrive on, which retires the key.
  std::atomic<uint64_t> failed_plan_key = {0};

  /// \brief Plans that have been requested, whether or not they were built.
  ///
  /// Reached from the thread the occasions arrive on alone, so it needs no protection.
  std::vector<uint64_t> requested_plan_keys;
  /// \brief Keeps a build that outlives the detector away from it.
  ///
  /// A build takes the mutex and leaves when \c cancelled is set. The destructor sets that flag
  /// under the same mutex, so it waits for a build that is running and returns at once for a build
  /// that is still queued. The build holds the gate through a pointer of its own, so the gate
  /// outlives the detector whenever a build does.
  struct warmup_gate {
    std::mutex mutex;
    bool       cancelled = false;
  };

  /// Logger a plan build that failed is reported on.
  ocudulog::basic_logger& logger = ocudulog::fetch_basic_logger("PHY");

  /// Gate the enqueued builds share with the detector.
  std::shared_ptr<warmup_gate> gate = std::make_shared<warmup_gate>();
};

} // namespace ocudu
