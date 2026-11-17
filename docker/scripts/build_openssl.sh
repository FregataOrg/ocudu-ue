#!/bin/bash

# SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
# SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
# SPDX-License-Identifier: BSD-3-Clause-Open-MPI

# Builds a static OpenSSL with SCTP enabled into /opt/openssl. Distribution packages
# (Debian, Ubuntu, Arch) are configured without SCTP, which compiles DTLS over SCTP out of
# OCUDU (see cmake/modules/FindOpenSSLWithDTLS.cmake). Static, so the runtime images
# need no extra library and never mix it up with the system libssl.
# Does nothing when the version is empty or the system OpenSSL already supports SCTP.

set -e # stop executing after error

main() {
    # Check number of args
    if [ $# -lt 2 ] || [ $# -gt 3 ]; then
        echo >&2 "Illegal number of parameters"
        echo >&2 "Run like this: \"./build_openssl.sh <openssl_version> <sha256> [<ncores>]\" where ncores could be any number or empty for all"
        exit 1
    fi

    local openssl_version=$1
    local openssl_sha256=$2
    local ncores="${3:-$(nproc)}"

    if [ -z "${openssl_version}" ]; then
        echo "No OpenSSL version given, skipping the OpenSSL build"
        exit 0
    fi

    # Same check as FindOpenSSLWithDTLS.cmake.
    if printf '#include <openssl/ssl.h>\n#ifdef OPENSSL_NO_SCTP\n#error\n#endif\n' | gcc -E -x c - -o /dev/null 2>/dev/null; then
        echo "System OpenSSL already supports SCTP, skipping the OpenSSL build"
        exit 0
    fi

    local openssl_src="/tmp/openssl-${openssl_version}"
    local openssl_archive="/tmp/openssl-${openssl_version}.tar.gz"
    rm -Rf "${openssl_src}" "${openssl_archive}"
    mkdir -p "${openssl_src}"

    # Abort only stalled downloads (under 1 KB/s for 60 s), not slow ones.
    curl -fL --connect-timeout 30 --speed-limit 1024 --speed-time 60 --retry 2 \
        "https://github.com/openssl/openssl/releases/download/openssl-${openssl_version}/openssl-${openssl_version}.tar.gz" \
        -o "${openssl_archive}"
    echo "${openssl_sha256}  ${openssl_archive}" | sha256sum -c -
    tar -xf "${openssl_archive}" -C "${openssl_src}" --strip-components=1
    rm -f "${openssl_archive}"

    pushd "${openssl_src}"
    ./Configure enable-sctp no-shared no-tests --prefix=/opt/openssl --openssldir=/etc/ssl --libdir=lib
    make -j"${ncores}"
    make install_sw
    popd

    rm -Rf "${openssl_src}"
}

main "$@"
