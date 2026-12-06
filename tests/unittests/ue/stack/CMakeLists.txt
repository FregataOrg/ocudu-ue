# SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
# SPDX-License-Identifier: BSD-3-Clause-Open-MPI

ue_add_gtest(ue_l2_base_link_test
             SOURCES ue_l2_base_link_test.cpp
             LIBS ocudu_ue_l2_base
             LABELS ue_app)
