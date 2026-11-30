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

# True on RHEL/UBI 10 base images (registry.redhat.io/ubi10, ubi10-minimal, ubi10-micro, etc.).
is_ubi10() {
    [[ "${PLATFORM_ID:-}" == "platform:el10" ]] \
        || { [[ "${ID:-}" == "rhel" ]] && [[ "${VERSION_ID%%.*}" == "10" ]]; } # UBI 10 / RHEL 10 (ID=rhel)
}

# True on UBI micro (no package manager). Install RPMs on ubi-minimal/full and copy with
# RUNTIME_INSTALL_MODE=copy; do not run install_* scripts on the micro root.
is_ubi_micro() {
    is_ubi10 || return 1
    [[ ! -x /usr/bin/dnf && ! -x /usr/bin/microdnf && ! -x /usr/bin/rpm ]]
}

# Abort with guidance when an install script is invoked on ubi-micro.
require_ubi_pkg_manager() {
    if is_ubi_micro; then
        echo >&2 "UBI micro has no package manager; build with OS=ubi10-minimal," \
            "RUNTIME_OS=ubi10-micro, and RUNTIME_INSTALL_MODE=copy"
        exit 1
    fi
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

# Prefer entitled RHEL CRB; else a UBI CRB id when present in the repo list.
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
_install_catatonit_entrypoint() {
    local src=/usr/libexec/catatonit/catatonit
    if [[ -x "$src" ]]; then
        install -m 0755 "$src" /usr/bin/catatonit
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

# Refresh installed RPMs so base-image CVEs are picked up when newer packages
# are available in enabled repos. Callers must source /etc/os-release so ${ID}
# is set.
update_rpm_pkgs() {
    # shellcheck disable=SC2086
    ${DNF} -y update
}

# Download UHD FPGA/firmware images via uhd_images_downloader -y and optional -t args.
# On bulk failure, retries each matching default target so transient network errors can
# succeed. A missing CDN object fails that target's retry and aborts the download.
# uhd_images_downloader ANDs multiple -t flags, so callers pass one regex (use
# alternation for several families). The last -t value also filters the fallback list.
download_uhd_images() {
    if ! command -v uhd_images_downloader >/dev/null 2>&1; then
        echo >&2 "uhd_images_downloader not found on PATH"
        return 1
    fi

    local type_pat=""
    local -a args=("$@")
    local i
    for ((i = 0; i < ${#args[@]}; i++)); do
        if [[ "${args[i]}" == "-t" && -n "${args[i + 1]:-}" ]]; then
            type_pat="${args[i + 1]}"
        fi
    done

    if uhd_images_downloader -y "$@"; then
        return 0
    fi

    echo >&2 "uhd_images_downloader: bulk download failed; downloading each matching default target"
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
        uhd_images_downloader --list-targets 2>/dev/null | awk -v pat="${type_pat}" '
            $1 ~ /(fpga|fw|windrv)_default/ && (pat == "" || $1 ~ pat) { print $1 }
        '
    )

    if ((count == 0)); then
        echo >&2 "uhd_images_downloader: no matching default targets listed after bulk failure"
        return 1
    fi
}

# Install packages via dnf (or microdnf on UBI minimal) on Fedora, CentOS Stream, and UBI10.
# Optional leading --no-repos skips CentOS/UBI10 repo enablement (base repos only).
install_rpm_pkgs() {
    require_ubi_pkg_manager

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
            fedora)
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

    # shellcheck disable=SC2086
    ${DNF} -y install "${versioned_pkgs[@]}"
    # shellcheck disable=SC2086
    ${DNF} clean all

    # When assembling a package-manager-less runtime (ubi-micro / Hummingbird copy mode),
    # record file paths for packages that were already present on the builder base too.
    if [[ -f /var/lib/ocudu-runtime-files.txt ]]; then
        append_rpm_packages_to_manifest /var/lib/ocudu-runtime-files.txt "$@"
    fi
}

# Append file paths from RPMs that were not present in ${before_list} to ${manifest}.
install_rpm_rootfs_manifest() {
    local manifest="${1:?}"
    local before_list="${2:?}"
    local after_list
    after_list="$(mktemp)"
    trap 'rm -f "${after_list}"' RETURN

    rpm -qa --qf '%{NAME}\n' | sort > "${after_list}"
    while IFS= read -r pkg; do
        [[ -n "${pkg}" ]] || continue
        while IFS= read -r file; do
            [[ -n "${file}" ]] || continue
            printf '%s\n' "${file}" >> "${manifest}"
        done < <(rpm -ql "${pkg}")
    done < <(comm -13 "${before_list}" "${after_list}")
}

# Append file paths owned by named RPMs to ${manifest}.
# Used when packages are already on the builder base and therefore absent from
# install_rpm_rootfs_manifest()'s new-package diff (ubi-micro / Hummingbird copy).
append_rpm_packages_to_manifest() {
    local manifest="${1:?}"
    shift
    local pkg file

    for pkg in "$@"; do
        # Strip version pins from _pkg_ver output (name=version).
        pkg="${pkg%%=*}"
        if ! rpm -q "${pkg}" &>/dev/null; then
            continue
        fi
        while IFS= read -r file; do
            [[ -n "${file}" ]] || continue
            printf '%s\n' "${file}" >> "${manifest}"
        done < <(rpm -ql "${pkg}")
    done
}

# Merge paths listed in ${src}/var/lib/ocudu-runtime-files.txt into the current root.
# Used when the runtime base image has no package manager (ubi-micro, Hummingbird core-runtime).
copy_rpm_rootfs_overlay() {
    local src="${1:?}"
    local manifest="${src}/var/lib/ocudu-runtime-files.txt"
    local file

    if [[ ! -f "${manifest}" ]]; then
        echo >&2 "Missing runtime file manifest: ${manifest}"
        exit 1
    fi

    while IFS= read -r file; do
        [[ -n "${file}" ]] || continue
        if [[ -d "${src}${file}" ]]; then
            continue
        fi
        if [[ -e "${src}${file}" ]]; then
            mkdir -p "$(dirname "${file}")"
            cp -an "${src}${file}" "${file}"
        fi
    done < "${manifest}"

    for file in /usr/bin/catatonit; do
        if [[ -e "${src}${file}" ]]; then
            mkdir -p "$(dirname "${file}")"
            cp -an "${src}${file}" "${file}"
        fi
    done
}

# Download all default UHD FPGA/firmware images (same set as bare uhd_images_downloader).
# Retries per target when the bulk pass aborts on a missing CDN object (e.g. some x4xx zips).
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

# Install pip packages. Optional leading "--flag" arguments are passed to pip3.
# Without extra flags, falls back to --break-system-packages on failure (Debian/Ubuntu).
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

    if ((${#pip_extra_args[@]})); then
        pip3 install "${pip_extra_args[@]}" "${versioned_pip_pkgs[@]}"
    else
        pip3 install "${versioned_pip_pkgs[@]}" || pip3 install --break-system-packages "${versioned_pip_pkgs[@]}"
    fi
}
