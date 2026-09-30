#!/bin/bash

# SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
# SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
# SPDX-License-Identifier: BSD-3-Clause-Open-MPI

# Append RPM-owned file paths installed since ${before_list} was captured.

set -euo pipefail

if [[ $# != 2 ]]; then
    echo >&2 "Usage: $0 <manifest_path> <before_pkg_list>"
    exit 1
fi

# shellcheck source=/dev/null
. "$(dirname "$0")/common.sh"
install_rpm_rootfs_manifest "$1" "$2"
