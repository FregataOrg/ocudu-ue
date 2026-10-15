// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

/// \file
/// \brief Channel equalization factories.

#pragma once

#include "ocudu/phy/upper/equalization/channel_equalizer.h"
#include "ocudu/phy/upper/equalization/channel_equalizer_algorithm_type.h"
#include <memory>
#include <string>

namespace ocudu {

/// Describes a channel equalizer factory.
class channel_equalizer_factory
{
public:
  /// Default destructor.
  virtual ~channel_equalizer_factory() = default;

  /// \brief Creates a channel equalizer.
  /// \return A unique pointer to a channel equalizer instance.
  virtual std::unique_ptr<channel_equalizer> create() = 0;
};

/// \brief Creates a generic channel equalizer factory.
/// \param[in] type Selects the channel equalizer algorithm type.
/// \return A generic channel equalizer factory.
std::shared_ptr<channel_equalizer_factory>
create_channel_equalizer_generic_factory(channel_equalizer_algorithm_type type = channel_equalizer_algorithm_type::zf);

/// \brief Creates a channel equalizer factory based on Google Highway.
/// \param[in] type Selects the channel equalizer algorithm type.
/// \param[in] arch Selects the Highway target: \c auto for the best target that the CPU supports, or one of \c avx2,
///                 \c avx512, \c znver4, \c sapphirerapids, \c neon and \c native.
/// \return A channel equalizer factory, or \c nullptr if the library is built without Highway, or if the CPU does not
///         support the selected target.
std::shared_ptr<channel_equalizer_factory>
create_channel_equalizer_hwy_factory(channel_equalizer_algorithm_type type = channel_equalizer_algorithm_type::zf,
                                     const std::string&               arch = "auto");

} // namespace ocudu
