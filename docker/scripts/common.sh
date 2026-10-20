# SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
# SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
# SPDX-License-Identifier: BSD-3-Clause-Open-MPI

# Shared helpers for docker/scripts/install_*dependencies.sh.

# Return "name=version" if PKG_VERSIONS contains an entry for the given package name,
# otherwise return the bare name. PKG_VERSIONS is a space-separated list of "name=version" pairs.
_pkg_ver() {
    local name="$1"
    local pair
    for pair in $PKG_VERSIONS; do
        case "$pair" in
            "${name}="*) echo "${pair}"; return ;;
        esac
    done
    echo "$name"
}

# Return "name==version" if PKG_VERSIONS contains an entry for the given pip package name,
# otherwise return the bare name. Uses pip's == version pin syntax.
_pip_ver() {
    local name="$1"
    local pair
    for pair in $PKG_VERSIONS; do
        case "$pair" in
            "${name}="*) echo "${name}==${pair#*=}"; return ;;
        esac
    done
    echo "$name"
}

install_ubuntu_pkgs() {
    if ((${#@} == 0)); then
        return 0
    fi

    local -a versioned_pkgs=()
    local pkg
    for pkg in "$@"; do
        versioned_pkgs+=("$(_pkg_ver "$pkg")")
    done

    apt-get update
    apt-get install -y --no-install-recommends "${versioned_pkgs[@]}"
    apt-get autoremove -y && apt-get clean && rm -rf /var/lib/apt/lists/*
}

install_arch_pkgs() {
    if ((${#@} == 0)); then
        return 0
    fi

    local -a versioned_pkgs=()
    local pkg
    for pkg in "$@"; do
        versioned_pkgs+=("$(_pkg_ver "$pkg")")
    done

    pacman -Syu --noconfirm "${versioned_pkgs[@]}"
    pacman -Scc --noconfirm
}

# Optional --enablerepo for microdnf installs (RHEL host CRB on subscribed builds).
# UBI repos are already enabled by default on ubi-minimal; see RHEL docs
# "Adding software in a minimal UBI container".
UBI10_MICRODNF_REPO_ARGS=()

# Prefer dnf when present; otherwise microdnf with RH weak-deps disable (+ optional CRB).
_set_dnf() {
    DNF=$([[ -x /usr/bin/dnf ]] && echo dnf || echo "microdnf --setopt install_weak_deps=0 ${UBI10_MICRODNF_REPO_ARGS[*]}")
}
_set_dnf

_enable_centos_repos() {
    if ! rpm -q epel-release >/dev/null 2>&1; then
        # shellcheck disable=SC2086
        ${DNF} install -y dnf-plugins-core epel-release
        # shellcheck disable=SC2086
        ${DNF} config-manager --set-enabled crb >/dev/null 2>&1 || crb enable >/dev/null 2>&1 || true
    fi
}

# True on RHEL/UBI 10 base images (registry.redhat.io/ubi10, ubi10-minimal, etc.).
is_ubi10() {
    [[ "${PLATFORM_ID:-}" == "platform:el10" ]] \
        || { [[ "${ID:-}" == "rhel" ]] && [[ "${VERSION_ID%%.*}" == "10" ]]; } # UBI 10 / RHEL 10 (ID=rhel)
}

# Print all configured dnf/microdnf repository ids (one per line), including disabled.
_ubi10_repo_ids() {
    # shellcheck disable=SC2086
    ${DNF} repolist --all 2>/dev/null | awk 'NR > 1 { print $1 }'
}

# RHEL CodeReady Builder id when the host subscription exposes it (ubi-minimal
# pattern: microdnf install --enablerepo=codeready-builder-for-rhel-*-rpms ...).
_ubi10_rhel_crb_repo() {
    local arch
    arch=$(uname -m)
    local id="codeready-builder-for-rhel-10-${arch}-rpms"
    if _ubi10_repo_ids | grep -qx "$id"; then
        printf '%s\n' "$id"
        return 0
    fi
    return 1
}

# Prefer entitled RHEL CRB; else a UBI CRB id (full ubi10 / dnf config-manager).
_ubi10_pick_crb_repo() {
    local arch
    arch=$(uname -m)
    local -a candidates=(
        "codeready-builder-for-rhel-10-${arch}-rpms"
        "codeready-builder-for-ubi-10-${arch}-rpms"
        "ubi-10-codeready-builder-rpms"
    )
    local repos id
    repos=$(_ubi10_repo_ids)
    for id in "${candidates[@]}"; do
        if printf '%s\n' "$repos" | grep -qx "$id"; then
            printf '%s\n' "$id"
            return 0
        fi
    done
    return 1
}

# Install RPMs on UBI 10 / RHEL 10 container images (ID=rhel, PLATFORM_ID=platform:el10).
install_redhat_pkgs() {
    if ! is_ubi10; then
        echo >&2 "RHEL/UBI images are supported on UBI 10 / RHEL 10 only"
        exit 1
    fi
    install_rpm_pkgs "$@"
}

# Copy catatonit to /usr/bin/catatonit (symlinks are rejected as "not found" by some runtimes).
# Honours OCUDU_INSTALLROOT when populating a runtime rootfs via dnf --installroot.
_install_catatonit_entrypoint() {
    local root="${OCUDU_INSTALLROOT:-}"
    local src="${root}/usr/libexec/catatonit/catatonit"
    local dst="${root}/usr/bin/catatonit"
    if [[ -x "$src" ]]; then
        install -m 0755 "$src" "$dst"
    fi
}

# Enable CRB (and install EPEL when missing) for UBI10/RHEL 10 package installs.
# On microdnf, folds RHEL CRB into DNF via --enablerepo; on dnf, uses config-manager.
_enable_ubi10_repos() {
    local crb=""

    if [[ "${DNF%% *}" == microdnf ]]; then
        # UBI BaseOS/AppStream/CRB are enabled by default on ubi-minimal. Only
        # pass --enablerepo for a different host repo (RHEL CRB) when present.
        UBI10_MICRODNF_REPO_ARGS=()
        if crb=$(_ubi10_rhel_crb_repo); then
            UBI10_MICRODNF_REPO_ARGS=(--enablerepo="${crb}")
        fi
        _set_dnf
        # microdnf cannot install from an HTTPS URL; use rpm for the EPEL release RPM.
        if ! rpm -q epel-release >/dev/null 2>&1; then
            rpm -ivh "https://dl.fedoraproject.org/pub/epel/epel-release-latest-10.noarch.rpm" \
                2>/dev/null || true
        fi
    else
        # shellcheck disable=SC2086
        ${DNF} -y install dnf-plugins-core

        # libfdt-devel and other -devel packages live in CRB. Subscribed builds
        # expose RHEL 10 CRB; plain UBI images use a UBI CRB repo instead.
        if crb=$(_ubi10_pick_crb_repo); then
            # shellcheck disable=SC2086
            ${DNF} config-manager --enable "${crb}" 2>/dev/null || true
        fi

        if ! rpm -q epel-release >/dev/null 2>&1; then
            # shellcheck disable=SC2086
            ${DNF} -y install "https://dl.fedoraproject.org/pub/epel/epel-release-latest-10.noarch.rpm" 2>/dev/null || true
        fi
    fi
}

# Update installed RPMs. On Hummingbird, use --no-best when repos advertise incomplete
# upgrade sets (e.g. nettle 4 while gnutls still requires nettle 3).
update_rpm_pkgs() {
    local -a ir=()
    if [[ -n "${OCUDU_INSTALLROOT:-}" ]]; then
        # Resolve repos from the builder host; install into the runtime rootfs.
        ir=(--installroot="${OCUDU_INSTALLROOT}" --use-host-config)
    fi
    if [[ "${ID:-}" == "hummingbird" ]]; then
        # shellcheck disable=SC2086
        ${DNF} -y "${ir[@]}" update --no-best
    else
        # shellcheck disable=SC2086
        ${DNF} -y "${ir[@]}" update
    fi
}

# Install packages via dnf on Fedora, CentOS Stream, and Hummingbird.
# Optional leading --no-repos skips CentOS repo enablement (base repos only).
# Call hummingbird_prepare_dnf first on Hummingbird so Fedora-fallback glibc
# excludes are in ${DNF}.
# When OCUDU_INSTALLROOT is set, installs into that rootfs with dnf --installroot
# so dependencies, scriptlets, and the RPM database stay consistent for scanners.
install_rpm_pkgs() {
    local enable_repos=1
    if [[ "${1:-}" == "--no-repos" ]]; then
        enable_repos=0
        shift
    fi

    if ((${#@} == 0)); then
        return 0
    fi

    local -a versioned_pkgs=()
    local pkg
    for pkg in "$@"; do
        versioned_pkgs+=("$(_pkg_ver "$pkg")")
    done

    if ((enable_repos)); then
        case "$ID" in
            centos)
                _enable_centos_repos
                ;;
            # ID=rhel: UBI 10 / RHEL 10 container images (not Fedora or CentOS Stream).
            rhel)
                if ! is_ubi10; then
                    echo >&2 "RHEL/UBI images are supported on UBI 10 / RHEL 10 only"
                    exit 1
                fi
                _enable_ubi10_repos
                ;;
            fedora|hummingbird)
                ;;
            *)
                echo >&2 "OS $ID not supported by install_rpm_pkgs"
                exit 1
                ;;
        esac
    else
        # Avoid carrying CRB enablerepo into --no-repos installs on ubi-minimal.
        UBI10_MICRODNF_REPO_ARGS=()
        _set_dnf
    fi

    local -a ir=()
    if [[ -n "${OCUDU_INSTALLROOT:-}" ]]; then
        # Resolve repos from the builder host; install into the runtime rootfs.
        ir=(--installroot="${OCUDU_INSTALLROOT}" --use-host-config)
    fi

    # shellcheck disable=SC2086
    ${DNF} -y "${ir[@]}" install "${versioned_pkgs[@]}"
    # shellcheck disable=SC2086
    ${DNF} "${ir[@]}" clean all
}

# Install pip packages. Optional leading "--flag" arguments are passed to pip3.
# Without extra flags, falls back to --break-system-packages on failure (Debian/Ubuntu).
# When OCUDU_INSTALLROOT is set, installs under that rootfs (--root). The host needs
# pip3; python3-pip in the installroot alone is not enough.
install_pip_pkgs() {
    local -a pip_extra_args=()
    local -a pkgs=()

    for arg in "$@"; do
        case "$arg" in
            --*) pip_extra_args+=("$arg") ;;
            *) pkgs+=("$arg") ;;
        esac
    done

    if ((${#pkgs[@]} == 0)); then
        return 0
    fi

    local -a versioned_pip_pkgs=()
    local pkg
    for pkg in "${pkgs[@]}"; do
        versioned_pip_pkgs+=("$(_pip_ver "$pkg")")
    done

    if [[ -n "${OCUDU_INSTALLROOT:-}" ]]; then
        pip_extra_args+=(--root="${OCUDU_INSTALLROOT}" --prefix=/usr)
        # Host pip drives --root installs; installroot pip is not on PATH here.
        if ! command -v pip3 >/dev/null 2>&1; then
            # shellcheck disable=SC2086
            ${DNF} -y install python3-pip
        fi
    fi

    if ((${#pip_extra_args[@]})); then
        pip3 install "${pip_extra_args[@]}" "${versioned_pip_pkgs[@]}"
    else
        pip3 install "${versioned_pip_pkgs[@]}" || pip3 install --break-system-packages "${versioned_pip_pkgs[@]}"
    fi
}

#
# Hummingbird OS helpers
#
# Hummingbird's own RPM repository does not yet ship every package OCUDU needs
# (e.g. fftw-devel, yaml-cpp-devel, mbedtls-devel, jsoncpp, rhash). Enable a
# low-priority Fedora fallback repository so dnf can satisfy those gaps while
# still preferring Hummingbird packages for the system toolchain.
#
# Fedora packages must not replace Hummingbird glibc: keep the Hummingbird
# toolchain even when satisfying gaps from the Fedora fallback repository.
#
# Override the fallback release/arch when needed:
#   HUMMINGBIRD_FEDORA_FALLBACK_VERSION (default: 44)
#   HUMMINGBIRD_FEDORA_FALLBACK_ARCH     (default: uname -m)
#

hummingbird_enable_fedora_repos() {
    # Configure the builder host. dnf --installroot --use-host-config resolves from here.
    local repo_file="/etc/yum.repos.d/hummingbird-fedora-fallback.repo"
    local fedora_version="${HUMMINGBIRD_FEDORA_FALLBACK_VERSION:-44}"
    local arch="${HUMMINGBIRD_FEDORA_FALLBACK_ARCH:-$(uname -m)}"

    mkdir -p /etc/yum.repos.d /etc/dnf/repos.override.d /etc/pki/rpm-gpg

    # releases/ is frozen at GA; updates/ carries post-release fixes. Same priority;
    # pin with PKG_VERSIONS when a specific NEVRA is required.
    if [[ ! -f "${repo_file}" ]] || ! grep -q '^\[hummingbird-fedora-fallback-updates\]' "${repo_file}"; then
        local gpg_key="/etc/pki/rpm-gpg/RPM-GPG-KEY-fedora-${fedora_version}-primary"
        if [[ ! -f "${gpg_key}" ]]; then
            curl -fsSL \
                "https://src.fedoraproject.org/rpms/fedora-repos/raw/f${fedora_version}/f/RPM-GPG-KEY-fedora-${fedora_version}-primary" \
                -o "${gpg_key}"
            rpm --import "${gpg_key}"
        fi

        cat > "${repo_file}" <<EOF
[hummingbird-fedora-fallback]
name=Fedora ${fedora_version} - ${arch} (Hummingbird fallback)
baseurl=https://dl.fedoraproject.org/pub/fedora/linux/releases/${fedora_version}/Everything/${arch}/os/
enabled=1
gpgcheck=1
gpgkey=file://${gpg_key}
priority=20

[hummingbird-fedora-fallback-updates]
name=Fedora ${fedora_version} - ${arch} - Updates (Hummingbird fallback)
baseurl=https://dl.fedoraproject.org/pub/fedora/linux/updates/${fedora_version}/Everything/${arch}/
enabled=1
gpgcheck=1
gpgkey=file://${gpg_key}
priority=20
EOF

        # shellcheck disable=SC2086
        ${DNF} makecache -y
    fi

    # Hummingbird cmake 4.3.0-5.x.hum1 fails at runtime against its jsoncpp
    # (undefined Json::Value::removeMember(string_view)). Prefer the Fedora
    # fallback cmake/jsoncpp set via a per-repo exclude on Hummingbird RPMs.
    cat > "/etc/dnf/repos.override.d/50-hummingbird-cmake-fedora.repo" <<EOF
[public-hummingbird-${arch}-rpms]
excludepkgs=cmake,cmake-data,cmake-filesystem,jsoncpp
EOF
}

hummingbird_prepare_dnf() {
    # Exclude Fedora glibc RPMs only; do not use glibc* — that blocks Hummingbird glibc-devel.
    # install_rpm_pkgs / ${DNF} -y install pick these up via word-splitting of ${DNF}.
    DNF='dnf --exclude=glibc --exclude=glibc-common --exclude=glibc-minimal-langpack'
}

# Download all default UHD FPGA/firmware images (same set as bare uhd_images_downloader).
# On bulk failure, retries each default target so transient network errors can succeed.
# A missing CDN object fails that target's retry and aborts the download.
download_uhd_images() {
    if ! command -v uhd_images_downloader >/dev/null 2>&1; then
        echo >&2 "uhd_images_downloader not found on PATH"
        return 1
    fi

    if uhd_images_downloader -y "$@"; then
        return 0
    fi

    echo >&2 "uhd_images_downloader: bulk download failed; downloading each default target"
    local target
    local count=0
    while IFS= read -r target; do
        [[ -z "$target" ]] && continue
        count=$((count + 1))
        if ! uhd_images_downloader -y -t "^${target}\$" "$@"; then
            echo >&2 "uhd_images_downloader: failed to download target ${target}"
            return 1
        fi
    done < <(
        uhd_images_downloader --list-targets 2>/dev/null \
            | awk '/(fpga|fw|windrv)_default/ { print $1 }'
    )

    if ((count == 0)); then
        echo >&2 "uhd_images_downloader: no default targets listed after bulk failure"
        return 1
    fi
}

# Merge a dnf --installroot tree onto the current root (RPM DB included).
# Used when RUNTIME_INSTALL_MODE=copy populates a package-less runtime base.
merge_installroot_overlay() {
    local src="${1:?}"

    if [[ ! -d "${src}" ]]; then
        echo >&2 "Missing installroot: ${src}"
        exit 1
    fi
    cp -a "${src}/." /
}
