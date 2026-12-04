# SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
# SPDX-License-Identifier: BSD-3-Clause-Open-MPI

ue_add_gtest(ue_version_test
             SOURCES ue_version_test.cpp
             LIBS ocudu_ue_support ocudu_versioning
             LABELS ue_support)
