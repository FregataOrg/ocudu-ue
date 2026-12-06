# SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
# SPDX-License-Identifier: BSD-3-Clause-Open-MPI
# Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

ue_add_gtest(ue_pdcp_config_test
             SOURCES ue_pdcp_config_test.cpp
             LIBS ocudu_ue_pdcp
             LABELS ue_pdcp)
