# SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
# SPDX-License-Identifier: BSD-3-Clause-Open-MPI

ue_add_gtest(ue_l2_base_link_test
             SOURCES ue_l2_base_link_test.cpp
             LIBS ocudu_ue_l2_base
             LABELS ue_app)

ue_add_gtest(ue_executor_mapper_test
             SOURCES ue_executor_mapper_test.cpp
             LIBS ocudu_support ocudulog
             LABELS ue_app ue_rtsan)

ue_add_gtest(ue_executor_threading_test
             SOURCES ue_executor_threading_test.cpp
             LIBS ocudu_ue_rlc ocudu_support ocudulog
             LABELS ue_app tsan ue_rtsan)
