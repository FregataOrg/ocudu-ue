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

# Downloads $1 into the file $2.
#
# Unlike docker/scripts/build_*.sh, which run while the builder image is being built and
# can rely on the build dependencies being present, this script runs inside a CI job. The
# builder images ship wget and python3, but not curl, so pick whatever is available.
download() {
    local url="$1"
    local output="$2"

    if command -v curl >/dev/null; then
        curl -fsSL "${url}" -o "${output}"
    elif command -v wget >/dev/null; then
        wget -q -O "${output}" "${url}"
    elif command -v python3 >/dev/null; then
        python3 -c "import sys, urllib.request; urllib.request.urlretrieve(sys.argv[1], sys.argv[2])" "${url}" "${output}"
    else
        echo >&2 "No usable download tool found (tried curl, wget, python3)"
        exit 1
    fi
}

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
    download "https://github.com/openssl/openssl/releases/download/openssl-${openssl_version}/${openssl_archive}" "${openssl_archive}"
    tar -xf "${openssl_archive}"

    pushd "${openssl_name}-${openssl_version}"
    # no-docs keeps the build under control; install_sw skips the man pages.
    ./Configure enable-sctp shared no-docs --prefix="${prefix}" --openssldir="${prefix}/ssl"
    make -j"${ncores}"
    # install_ssldirs adds openssl.cnf under the prefix. Not needed to build against this
    # OpenSSL, but it leaves the installation self-consistent for anything that loads it.
    make install_sw install_ssldirs
    popd

    touch "${stamp}"

    rm -Rf /tmp/openssl-"${openssl_version}"*
}

main "$@"
