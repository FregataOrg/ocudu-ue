#!/bin/bash

# SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
# SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
# SPDX-License-Identifier: BSD-3-Clause-Open-MPI

# Merge RPM-installed paths from a builder rootfs into the current root.
# Used when the runtime base image has no package manager (ubi-micro, Hummingbird).

set -euo pipefail

if [[ $# != 1 ]]; then
    echo >&2 "Usage: $0 <source_root>"
    exit 1
fi

# shellcheck source=/dev/null
. "$(dirname "$0")/common.sh"
copy_rpm_rootfs_overlay "$1"
