# SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
# SPDX-License-Identifier: BSD-3-Clause-Open-MPI

ue_add_gtest(ue_l1_l2_interface_test
             SOURCES ue_l1_l2_interface_test.cpp
             LIBS ocudu_ue_l1_l2
             LABELS ue_vl1)
