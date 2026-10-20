#!/bin/bash

# SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
# SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
# SPDX-License-Identifier: BSD-3-Clause-Open-MPI

# Overlay a dnf --installroot tree onto the current root (RPM database included).
# Used when the runtime base image has no package manager (Hummingbird core-runtime).

set -euo pipefail

if [[ $# != 1 ]]; then
    echo >&2 "Usage: $0 <installroot>"
    exit 1
fi

# shellcheck source=/dev/null
. "$(dirname "$0")/common.sh"
merge_installroot_overlay "$1"
