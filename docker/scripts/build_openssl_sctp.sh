#!/bin/bash

# SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
# SPDX-License-Identifier: BSD-3-Clause-Open-MPI

# Builds OpenSSL with SCTP support enabled.
#
# Distribution OpenSSL packages are built with OPENSSL_NO_SCTP, which compiles out the
# DTLS-over-SCTP BIO (BIO_new_dgram_sctp and friends) that ocudu_gateway needs for
# dtls_cfg. Without it, FindOpenSSLWithDTLS leaves OPENSSL_HAS_DTLS_SCTP unset and the
# DTLS code paths are not built at all.

set -e # stop executing after error

main() {
    # Check number of args
    if [ $# -lt 1 ] || [ $# -gt 3 ]; then
        echo >&2 "Illegal number of parameters"
        echo >&2 "Run like this: \"./build_openssl_sctp.sh <openssl_version> [<prefix> [<ncores>]]\" where prefix is the installation directory and ncores could be any number or empty for all"
        exit 1
    fi

    local openssl_version=$1
    local prefix="${2:-/opt/openssl-sctp}"
    local ncores="${3:-$(nproc)}"
    local openssl_name="openssl"
    local openssl_archive="${openssl_name}-${openssl_version}.tar.gz"
    # Stamp file so a cached/pre-existing installation is not rebuilt.
    local stamp="${prefix}/.ocudu-openssl-sctp-${openssl_version}"

    if [ -f "${stamp}" ]; then
        echo "OpenSSL ${openssl_version} with SCTP support already installed in ${prefix}"
        return 0
    fi

    cd /tmp
    curl -fsSL "https://github.com/openssl/openssl/releases/download/openssl-${openssl_version}/${openssl_archive}" -o "${openssl_archive}"
    tar -xf "${openssl_archive}"

    pushd "${openssl_name}-${openssl_version}"
    # no-docs keeps the build under control; install_sw skips the man pages.
    ./Configure enable-sctp shared no-docs --prefix="${prefix}" --openssldir="${prefix}/ssl"
    make -j"${ncores}"
    make install_sw
    popd

    touch "${stamp}"

    rm -Rf /tmp/openssl-"${openssl_version}"*
}

main "$@"
