#!/usr/bin/env bash

# SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
# SPDX-License-Identifier: BSD-3-Clause-Open-MPI

# Interactive binary search over a list of MR commits.
# Usage: bisect_mr_commits.sh [<commit-list-file>]
#        find_mr_commits.sh <ref1> [<ref2>] | bisect_mr_commits.sh
#
# Input: one entry per line: <hash> <ref>
# Commits must be ordered oldest-first (as produced by find_mr_commits.sh).
# Any commits between listed entries are automatically skipped.
#
# At the end, prints the first bad and last good commit.

set -euo pipefail

# Read lines once from file argument or stdin, then split into parallel arrays.
commits=()
refs=()
while IFS=' ' read -r hash ref; do
    [[ -z "$hash" ]] && continue
    commits+=("$hash")
    refs+=("$ref")
done < "${1:-/dev/stdin}"

n="${#commits[@]}"
if [[ $n -lt 2 ]]; then
    echo "Need at least 2 commits to bisect." >&2
    exit 1
fi

echo "Loaded $n commits."
printf "  Oldest: %s  (%s)\n" "${refs[0]}"      "${commits[0]}"
printf "  Newest: %s  (%s)\n" "${refs[$((n-1))]}" "${commits[$((n-1))]}"
echo
echo "Assumption: oldest commit is GOOD, newest is BAD."
echo "Commands during bisect: good (g) | bad (b) | skip (s) | quit (q)"
echo

lo=0            # inclusive good boundary
hi=$((n - 1))   # inclusive bad boundary

checkout() {
    local idx=$1
    echo "--- $(( hi - lo )) commits remaining ---"
    printf "Checking out [%d/%d]: %s  (%s)\n" "$((idx+1))" "$n" "${refs[$idx]}" "${commits[$idx]}"
    git checkout "${commits[$idx]}" --quiet 2>&1 | grep -v "^HEAD is now at" || true
    printf "HEAD: %s\n\n" "$(git log -1 --oneline)"
}

ask() {
    local idx=$1
    while true; do
        read -rp "Result [good/bad/skip/quit]: " answer </dev/tty
        case "${answer,,}" in
            good|g) return 0 ;;
            bad|b)  return 1 ;;
            skip|s) return 2 ;;
            quit|q) echo "Aborted."; git checkout - --quiet; exit 0 ;;
            *)      echo "  Please enter: good, bad, skip, or quit" ;;
        esac
    done
}

while (( hi - lo > 1 )); do
    mid=$(( (lo + hi) / 2 ))

    checkout "$mid"
    ask "$mid" && result=0 || result=$?

    case $result in
        0) lo=$mid ;;   # good → move lower boundary up
        1) hi=$mid ;;   # bad  → move upper boundary down
        2)              # skip → try the next candidate toward hi
            for (( try = mid + 1; try < hi; try++ )); do
                checkout "$try"
                ask "$try" && result=0 || result=$?
                if (( result == 0 )); then lo=$try; break 2
                elif (( result == 1 )); then hi=$try; break 2
                fi
            done
            echo "All candidates between lo and hi were skipped — cannot narrow further." >&2
            break
            ;;
    esac
done

echo
echo "=== Bisect complete ==="
printf "  Last good: %s  (%s)\n" "${refs[$lo]}" "${commits[$lo]}"
printf "  First bad: %s  (%s)\n" "${refs[$hi]}" "${commits[$hi]}"

git checkout - --quiet
