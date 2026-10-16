#!/usr/bin/env bash

# SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
# SPDX-License-Identifier: BSD-3-Clause-Open-MPI

# Prints commits in <ref1>..<ref2> that are tagged with a refs/remotes/mr/<number> ref.
# Usage: find_mr_commits.sh <ref1> [<ref2>]
#   ref2 defaults to HEAD when omitted.
# Output order: oldest first.

set -euo pipefail

if [[ $# -lt 1 || $# -gt 2 ]]; then
    echo "Usage: $0 <ref1> [<ref2>]" >&2
    exit 1
fi

REF1="$1"
REF2="${2:-HEAD}"

# Build a lookup map: commit hash -> mr ref name
declare -A mr_refs
while IFS= read -r line; do
    hash="${line%% *}"
    ref="${line##* }"
    mr_refs["$hash"]="$ref"
done < <(git for-each-ref --format='%(objectname) %(refname)' 'refs/remotes/mr/*')

# Walk commits in range (newest-first) and emit matches, then reverse to oldest-first
while IFS= read -r hash; do
    if [[ -v mr_refs["$hash"] ]]; then
        printf '%s %s\n' "$hash" "${mr_refs[$hash]}"
    fi
done < <(git rev-list "${REF1}..${REF2}") | tac
