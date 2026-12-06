# SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
# SPDX-License-Identifier: BSD-3-Clause-Open-MPI
# Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

add_library(ocudu_ue_support STATIC ue_version.cpp)
target_link_libraries(ocudu_ue_support PUBLIC ocudu_support ocudulog PRIVATE ocudu_versioning)
add_dependencies(ue_all ocudu_ue_support)
