// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#include "gnb_application.h"

using namespace ocudu;

int main(int argc, char** argv)
{
  gnb_application application;

  application.init(argc, argv);

  application.start();

  application.wait_running();

  application.stop();

  return 0;
}
