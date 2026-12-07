# SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
# SPDX-License-Identifier: BSD-3-Clause-Open-MPI

ue_add_gtest(ue_gnb_loopback_wiring_test
             SOURCES ue_gnb_loopback_wiring_test.cpp
             LIBS ocudu_ue_pdcp ocudu_ue_rlc security_test_doubles
             LABELS ue_loopback)

ue_add_gtest(loopback_link_test
             SOURCES loopback_link_test.cpp
             LIBS ocudu_ue_pdcp ocudu_ue_rlc security_test_doubles
             LABELS ue_loopback)

ue_add_gtest(ue_gnb_loopback_security_test
             SOURCES ue_gnb_loopback_security_test.cpp
             LIBS ocudu_ue_pdcp ocudu_ue_rlc security_test_doubles
             LABELS ue_loopback)

ue_add_gtest(ue_gnb_loopback_tamper_test
             SOURCES ue_gnb_loopback_tamper_test.cpp
             LIBS ocudu_ue_pdcp ocudu_ue_rlc ocudu_security pdcp_test_doubles security_test_doubles
             LABELS ue_loopback)

ue_add_gtest(ue_gnb_loopback_rlc_segmentation_test
             SOURCES ue_gnb_loopback_rlc_segmentation_test.cpp
             LIBS ocudu_ue_pdcp ocudu_ue_rlc security_test_doubles
             LABELS ue_loopback)

ue_add_gtest(ue_gnb_loopback_rlc_am_test
             SOURCES ue_gnb_loopback_rlc_am_test.cpp
             LIBS ocudu_ue_pdcp ocudu_ue_rlc security_test_doubles
             LABELS ue_loopback)

ue_add_gtest(ue_gnb_loopback_pdcp_timers_test
             SOURCES ue_gnb_loopback_pdcp_timers_test.cpp
             LIBS ocudu_ue_pdcp ocudu_ue_rlc security_test_doubles
             LABELS ue_loopback)

ue_add_gtest(ue_gnb_loopback_matrix_test
             SOURCES ue_gnb_loopback_matrix_test.cpp
             LIBS ocudu_ue_pdcp ocudu_ue_rlc security_test_doubles
             LABELS ue_loopback)

ue_add_gtest(ue_gnb_loopback_rrc_test
             SOURCES ue_gnb_loopback_rrc_test.cpp
             LIBS ocudu_ue_pdcp ocudu_ue_rlc security_test_doubles rrc_nr_asn1 rrc_test_doubles
             LABELS ue_loopback)
