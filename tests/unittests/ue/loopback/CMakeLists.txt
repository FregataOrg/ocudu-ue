# SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU UE contributors
# SPDX-License-Identifier: BSD-3-Clause-Open-MPI

ue_add_gtest(ue_gnb_loopback_wiring_test
             SOURCES ue_gnb_loopback_wiring_test.cpp
             LIBS ocudu_ue_pdcp ocudu_ue_rlc security_test_doubles
             LABELS ue_loopback)
