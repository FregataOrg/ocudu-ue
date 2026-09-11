#!/bin/bash

# SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
# SPDX-License-Identifier: BSD-3-Clause-Open-MPI

# Prepares the environment required by the DTLS-over-SCTP tests.
#
# DTLS over SCTP (RFC 6083) is built on the SCTP-AUTH extension, which the kernel only
# offers when net.sctp.auth_enable is set. Two things make that awkward in CI:
#
#   * The sctp module lives in the host kernel. A container has no /lib/modules and no
#     modprobe, so it cannot load the module itself. Opening an SCTP socket makes the
#     kernel autoload it instead, but the autoload helper needs CAP_SYS_MODULE, which
#     only a privileged container has.
#   * net.sctp.auth_enable is per network namespace, initialised from the kernel default
#     (0) rather than from the host value. Setting it on the runner host therefore does
#     not reach the job, and writing it from the job needs a writable /proc/sys, which
#     again means a privileged container - or a network namespace we create ourselves.
#
# Usage:
#   sctp_dtls_env.sh --prepare        set up the current environment, or fail with a diagnosis
#   sctp_dtls_env.sh <cmd> [args...]  same, but fall back to running <cmd> in a private
#                                     user+network namespace when /proc/sys is read-only
#                                     (works on a normal host, not inside a container)

set -uo pipefail

AUTH_SYSCTL=/proc/sys/net/sctp/auth_enable

log() { echo "[sctp-dtls-env] $*"; }

sctp_registered() { grep -qw SCTP /proc/net/protocols; }

auth_enabled() { [ "$(cat ${AUTH_SYSCTL} 2>/dev/null)" = "1" ]; }

if [ $# -lt 1 ]; then
    echo >&2 "Usage: $0 --prepare | <cmd> [args...]"
    exit 1
fi

log "kernel:  $(uname -r)"
log "CapBnd:  $(awk '/^CapBnd/ {print $2}' /proc/self/status) (docker default is a80425fb: no CAP_SYS_MODULE, no CAP_SYS_ADMIN)"

# 1. SCTP protocol support, provided by the host kernel.
if ! sctp_registered; then
    log "SCTP is not registered; asking the kernel to autoload the module"
    python3 -c 'import socket; socket.socket(socket.AF_INET, socket.SOCK_STREAM, 132).close()' >/dev/null 2>&1
fi
if ! sctp_registered; then
    log "FAILED: this runner has no SCTP support."
    log "        The sctp module is not loaded on the host and the job may not autoload it."
    log "        Use a runner whose host has the module loaded (runner tag 'sctp', or"
    log "        'modprobe sctp' / /etc/modules-load.d/sctp.conf on the host)."
    exit 1
fi
log "SCTP:    registered"

# 2. SCTP-AUTH, per network namespace.
if auth_enabled; then
    log "auth_enable: already 1"
elif echo 1 >${AUTH_SYSCTL} 2>/dev/null && auth_enabled; then
    # Written directly rather than through sysctl(8), which the builder images keep in
    # /usr/sbin and which is not part of their documented contents.
    log "auth_enable: set directly (/proc/sys is writable, i.e. privileged container)"
elif [ "$1" != "--prepare" ] && unshare -Urn --mount-proc --fork --pid true 2>/dev/null; then
    log "auth_enable: /proc/sys is read-only; re-running in a private user+network namespace"
    exec unshare -Urn --mount-proc --fork --pid bash -c '
        # A fresh network namespace starts with loopback down, and the tests bind to
        # 127.0.0.x. iproute2 is not part of the builder images, but this path only
        # applies outside a container, where it is normally available.
        if command -v ip >/dev/null; then
            ip link set lo up
        else
            echo "[sctp-dtls-env] WARNING: iproute2 is missing, loopback stays down"
        fi
        echo 1 > /proc/sys/net/sctp/auth_enable || exit 1
        echo "[sctp-dtls-env] auth_enable: set inside the private namespace"
        exec "$@"' _ "$@"
else
    log "FAILED: cannot enable SCTP-AUTH in this network namespace (/proc/sys/net is read-only)."
    if unshare -Urn --mount-proc --fork --pid true 2>/dev/null; then
        log "        A private user+network namespace is usable here, but --prepare cannot change"
        log "        the namespace of its caller. Run the test command through this script instead:"
        log "        $0 ctest -L sctp"
    else
        log "        No usable user namespace either. The job needs a privileged container, or the"
        log "        runner has to pass --sysctl net.sctp.auth_enable=1 (docker) /"
        log "        securityContext.sysctls (k8s)."
    fi
    exit 1
fi

if [ "$1" = "--prepare" ]; then
    log "environment ready"
    exit 0
fi

exec "$@"
