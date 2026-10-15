// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#include "ocudu/phy/upper/equalization/equalization_factories.h"
#include "channel_equalizer_generic_impl.h"
#ifdef OCUDU_HAS_HWY_EQUALIZER
#include "channel_equalizer_hwy_impl.h"
#endif // OCUDU_HAS_HWY_EQUALIZER
#include <memory>

using namespace ocudu;

namespace {

class channel_equalizer_generic_factory : public channel_equalizer_factory
{
public:
  channel_equalizer_generic_factory(channel_equalizer_algorithm_type type_) : type(type_) {}

  std::unique_ptr<channel_equalizer> create() override
  {
    return std::make_unique<channel_equalizer_generic_impl>(type);
  }

private:
  channel_equalizer_algorithm_type type;
};

#ifdef OCUDU_HAS_HWY_EQUALIZER

class channel_equalizer_hwy_factory : public channel_equalizer_factory
{
public:
  channel_equalizer_hwy_factory(channel_equalizer_algorithm_type type_, const equalizer_hwy::target_kernels& kernels_) :
    type(type_), kernels(kernels_)
  {
  }

  std::unique_ptr<channel_equalizer> create() override
  {
    return std::make_unique<channel_equalizer_hwy_impl>(type, kernels);
  }

private:
  channel_equalizer_algorithm_type type;
  equalizer_hwy::target_kernels    kernels;
};

#endif // OCUDU_HAS_HWY_EQUALIZER

} // namespace

std::shared_ptr<channel_equalizer_factory>
ocudu::create_channel_equalizer_generic_factory(channel_equalizer_algorithm_type type)
{
  return std::make_shared<channel_equalizer_generic_factory>(type);
}

std::shared_ptr<channel_equalizer_factory>
ocudu::create_channel_equalizer_hwy_factory([[maybe_unused]] channel_equalizer_algorithm_type type,
                                            [[maybe_unused]] const std::string&               arch)
{
#ifdef OCUDU_HAS_HWY_EQUALIZER
  equalizer_hwy::target_kernels kernels = select_channel_equalizer_hwy_target(arch);
  if (kernels.target == 0) {
    return nullptr;
  }
  return std::make_shared<channel_equalizer_hwy_factory>(type, kernels);
#else  // OCUDU_HAS_HWY_EQUALIZER
  return nullptr;
#endif // OCUDU_HAS_HWY_EQUALIZER
}
