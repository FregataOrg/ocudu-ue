#!/bin/bash

# SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
# SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
# SPDX-License-Identifier: BSD-3-Clause-Open-MPI

# Builds a static OpenSSL with SCTP enabled into /opt/openssl. Distribution packages
# (Debian, Ubuntu) are configured without SCTP, which compiles DTLS over SCTP out of
# OCUDU (see cmake/modules/FindOpenSSLWithDTLS.cmake). Static, so the runtime images
# need no extra library and never mix it up with the system libssl.

set -e # stop executing after error

main() {
    # Check number of args
    if [ $# -lt 1 ] || [ $# -gt 2 ]; then
        echo >&2 "Illegal number of parameters"
        echo >&2 "Run like this: \"./build_openssl.sh <openssl_version> [<ncores>]\" where ncores could be any number or empty for all"
        exit 1
    fi

    local openssl_version=$1
    local ncores="${2:-$(nproc)}"
    local openssl_sha256

    # Pinned per version: a checksum fetched next to the tarball would only catch corruption.
    case "${openssl_version}" in
        3.5.9)
            openssl_sha256="603f5602e2eef00d77fbd429d34dcd5822bb301757a1bc9cdb24c670f1eb859a"
            ;;
        *)
            echo >&2 "No SHA-256 pinned for OpenSSL ${openssl_version}, add it to $0"
            exit 1
            ;;
    esac

    local openssl_src="/tmp/openssl-${openssl_version}"
    local openssl_archive="/tmp/openssl-${openssl_version}.tar.gz"
    rm -Rf "${openssl_src}" "${openssl_archive}"
    mkdir -p "${openssl_src}"

    curl -fL --connect-timeout 30 --max-time 300 --retry 2 \
        "https://github.com/openssl/openssl/releases/download/openssl-${openssl_version}/openssl-${openssl_version}.tar.gz" \
        -o "${openssl_archive}"
    echo "${openssl_sha256}  ${openssl_archive}" | sha256sum -c -
    tar -xf "${openssl_archive}" -C "${openssl_src}" --strip-components=1
    rm -f "${openssl_archive}"

    pushd "${openssl_src}"
    ./Configure enable-sctp no-shared no-tests --prefix=/opt/openssl --libdir=lib
    make -j"${ncores}"
    make install_sw
    popd

    rm -Rf "${openssl_src}"
}

main "$@"
