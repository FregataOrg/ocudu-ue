# SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
# SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
# SPDX-License-Identifier: BSD-3-Clause-Open-MPI


# Build args
################
# OS                    Builder base image name, e.g. ubuntu, fedora, or
#                       registry.access.redhat.com/hi/core-runtime:latest-builder
# OS_VERSION            Builder image tag (must match OS)
# RUNTIME_OS            Runtime base image name (defaults to OS when unset at build time)
# RUNTIME_OS_VERSION    Runtime image tag (defaults to OS_VERSION when unset at build time)
# RUNTIME_INSTALL_MODE  install: run package scripts on the runtime base (default);
#                       copy: dnf --installroot into a seed of the runtime base (no
#                       package manager on the runtime image, e.g. Hummingbird)
# RUNTIME_USER          Non-root uid for final runtime targets (default 1001; Hummingbird 65532)
# UHD_VERSION           UHD version number
# DPDK_VERSION          DPDK version number
# ROHC_VERSION          ROHC version number
# MARCH                 gcc/clang compatible arch
# NUM_JOBS              Number or empty for all
# EXTRA_CMAKE_ARGS      Extra flags for OCUDU
# COMPONENT             Which component to build: gnb | du | cu | cu-cp | cu-up | ru-emulator
#                       Controls which single binary is compiled and installed.
# STRIP_BIN             1 to strip OCUDU (and UHD, when present) executables in
#                       builder / builder-lean / builder-component-uhd (default 0)

ARG OS=ubuntu
ARG OS_VERSION=26.04
ARG UHD_VERSION=4.9.0.1
ARG DPDK_VERSION=25.11.2
ARG ROHC_VERSION=2.3.1
ARG MARCH=native
ARG NUM_JOBS=""
ARG TARGETARCH
ARG STRIP_BIN=0
# Default runtime base to the builder base when the caller omits these args.
ARG RUNTIME_OS=${OS}
ARG RUNTIME_OS_VERSION=${OS_VERSION}
ARG RUNTIME_INSTALL_MODE=install
ARG RUNTIME_USER=1001

################################
# Stage 0: Common build base   #
################################
# All OCUDU build bases share the common project and Docker build dependencies.
# builder-rohc is kept separate: its deps are known to conflict with the DPDK build.
FROM ${OS}:${OS_VERSION} AS builder-base-common
USER root

COPY docker/scripts/ /src/docker/scripts/

RUN --mount=type=secret,id=rh_entitlement_cert,target=/etc/pki/entitlement/entitlement.pem \
    --mount=type=secret,id=rh_entitlement_key,target=/etc/pki/entitlement/entitlement-key.pem \
    --mount=type=secret,id=rh_rhsm_conf,target=/etc/rhsm/rhsm.conf \
    --mount=type=secret,id=rh_rhsm_ca,target=/etc/rhsm/ca/redhat-uep.pem \
    /src/docker/scripts/install_dependencies.sh build && \
    /src/docker/scripts/install_docker_dependencies.sh build

#################################
# Stage 0b: Shared lean base     #
#################################
# CU, CU-CP and CU-UP images do not need UHD or DPDK. Keep a separate base for
# these targets so they do not install or build driver dependencies.
FROM builder-base-common AS builder-base-lean

################################
# Stage 0c: Shared UHD base    #
################################
FROM builder-base-common AS builder-base-uhd

RUN --mount=type=secret,id=rh_entitlement_cert,target=/etc/pki/entitlement/entitlement.pem \
    --mount=type=secret,id=rh_entitlement_key,target=/etc/pki/entitlement/entitlement-key.pem \
    --mount=type=secret,id=rh_rhsm_conf,target=/etc/rhsm/rhsm.conf \
    --mount=type=secret,id=rh_rhsm_ca,target=/etc/rhsm/ca/redhat-uep.pem \
    /src/docker/scripts/install_uhd_dependencies.sh build

#################################
# Stage 0d: Shared DPDK base    #
#################################
FROM builder-base-common AS builder-base-dpdk

RUN --mount=type=secret,id=rh_entitlement_cert,target=/etc/pki/entitlement/entitlement.pem \
    --mount=type=secret,id=rh_entitlement_key,target=/etc/pki/entitlement/entitlement-key.pem \
    --mount=type=secret,id=rh_rhsm_conf,target=/etc/rhsm/rhsm.conf \
    --mount=type=secret,id=rh_rhsm_ca,target=/etc/rhsm/ca/redhat-uep.pem \
    /src/docker/scripts/install_dpdk_dependencies.sh build

########################
# Stage 0e: Full base  #
########################
FROM builder-base-common AS builder-base

RUN --mount=type=secret,id=rh_entitlement_cert,target=/etc/pki/entitlement/entitlement.pem \
    --mount=type=secret,id=rh_entitlement_key,target=/etc/pki/entitlement/entitlement-key.pem \
    --mount=type=secret,id=rh_rhsm_conf,target=/etc/rhsm/rhsm.conf \
    --mount=type=secret,id=rh_rhsm_ca,target=/etc/rhsm/ca/redhat-uep.pem \
    /src/docker/scripts/install_uhd_dependencies.sh build && \
    /src/docker/scripts/install_dpdk_dependencies.sh build

#########################
# Stage 1.1: Build ROHC #
#########################
FROM ${OS}:${OS_VERSION} AS builder-rohc
USER root

COPY docker/scripts/ /src/docker/scripts/

RUN --mount=type=secret,id=rh_entitlement_cert,target=/etc/pki/entitlement/entitlement.pem \
    --mount=type=secret,id=rh_entitlement_key,target=/etc/pki/entitlement/entitlement-key.pem \
    --mount=type=secret,id=rh_rhsm_conf,target=/etc/rhsm/rhsm.conf \
    --mount=type=secret,id=rh_rhsm_ca,target=/etc/rhsm/ca/redhat-uep.pem \
    /src/docker/scripts/install_rohc_dependencies.sh build

ARG ROHC_VERSION
ARG MARCH
ARG NUM_JOBS

RUN /src/docker/scripts/build_rohc.sh "${ROHC_VERSION}" ${MARCH} ${NUM_JOBS}


########################
# Stage 1.2: Build UHD #
########################
FROM builder-base-uhd AS builder-uhd

ARG UHD_VERSION
ARG MARCH
ARG NUM_JOBS
ARG TARGETARCH

RUN UHD_ARCH=$([ "${TARGETARCH}" = "arm64" ] && echo "-mcpu=${MARCH}" || echo "-march=${MARCH}") && \
    /src/docker/scripts/build_uhd.sh "${UHD_VERSION}" ${UHD_ARCH} ${NUM_JOBS}


#########################
# Stage 1.3: Build DPDK #
#########################
FROM builder-base-dpdk AS builder-dpdk

ARG DPDK_VERSION
ARG MARCH
ARG NUM_JOBS
ARG TARGETARCH

RUN DPDK_PLATFORM=$(case "${MARCH}" in *neoverse-n1*) echo n1sdp ;; *) echo "${MARCH}" ;; esac) && \
    DPDK_ARCH=$([ "${TARGETARCH}" = "arm64" ] && echo "-Dplatform=${DPDK_PLATFORM} -Dmax_numa_nodes=1" || echo "-Dcpu_instruction_set=${MARCH}") && \
    /src/docker/scripts/build_dpdk.sh "${DPDK_VERSION}" "${DPDK_ARCH}" ${NUM_JOBS}


########################
# Stage 2: Build OCUDU #
########################
FROM builder-base AS builder

ARG UHD_VERSION
ARG DPDK_VERSION

# Copy compiled artifacts from the parallel build stages
COPY --from=builder-rohc /opt/rohc /opt/rohc
COPY --from=builder-uhd /opt/uhd/${UHD_VERSION} /opt/uhd/${UHD_VERSION}
COPY --from=builder-dpdk /opt/dpdk/${DPDK_VERSION} /opt/dpdk/${DPDK_VERSION}

ARG MARCH
ARG NUM_JOBS
ARG TARGETARCH
ARG COMPILER=gcc
ARG EXTRA_CMAKE_ARGS=""
ARG COMPONENT="ocu ocucp ocuup odu odu_low odu_split_8 odu_split_7_2 gnb gnb_split_8 gnb_split_7_2 ru_emulator"
ARG ENABLE_UHD=On
ARG ENABLE_DPDK=On
ARG STRIP_BIN=0

ENV ROHC_DIR=/opt/rohc
ENV UHD_DIR=/opt/uhd/${UHD_VERSION}
ENV DPDK_DIR=/opt/dpdk/${DPDK_VERSION}

# Full source added last: source changes only invalidate the compile step below
ADD . /src

RUN if [ -z "$NUM_JOBS" ]; then NUM_JOBS=$(nproc); fi \
    && ARCH_FLAG=$([ "${TARGETARCH}" = "arm64" ] && echo "-DMCPU=${MARCH}" || echo "-DMARCH=${MARCH}") \
    && mkdir -p /opt/ocudu/bin \
    && case "${COMPONENT}" in \
         gnb)           TARGETS="gnb";           SRC="apps/gnb/gnb";                  BIN="gnb" ;; \
         du)            TARGETS="odu";           SRC="apps/du/odu";                   BIN="odu" ;; \
         cu)            TARGETS="ocu";           SRC="apps/cu/ocu";                   BIN="ocu" ;; \
         cu-cp)         TARGETS="ocucp";         SRC="apps/cu_cp/ocucp";              BIN="ocucp" ;; \
         cu-up)         TARGETS="ocuup";         SRC="apps/cu_up/ocuup";              BIN="ocuup" ;; \
         ru-emulator)   TARGETS="ru_emulator";   SRC="apps/examples/ofh/ru_emulator"; BIN="ru_emulator" ;; \
         gnb_split_8)   TARGETS="gnb_split_8";   SRC="apps/gnb_split_8/gnb";          BIN="gnb_split_8" ;; \
         gnb_split_7_2) TARGETS="gnb_split_7_2"; SRC="apps/gnb_split_7_2/gnb";        BIN="gnb_split_7_2" ;; \
         odu_split_8)   TARGETS="odu_split_8";   SRC="apps/du_split_8/odu";            BIN="odu_split_8" ;; \
         odu_split_7_2) TARGETS="odu_split_7_2"; SRC="apps/du_split_7_2/odu";          BIN="odu_split_7_2" ;; \
         *)             TARGETS="${COMPONENT}" ;; \
       esac \
    && /src/docker/scripts/builder.sh -c ${COMPILER} -m "-j${NUM_JOBS} ${TARGETS}" \
       -DBUILD_TESTING=False -DENABLE_UHD=${ENABLE_UHD} -DENABLE_DPDK=${ENABLE_DPDK} \
       ${ARCH_FLAG} -DCMAKE_INSTALL_PREFIX=/opt/ocudu ${EXTRA_CMAKE_ARGS} /src \
    && if [ -n "${BIN}" ]; then \
         cp /src/build/${SRC} /opt/ocudu/bin/${BIN}; \
       else \
         cmake --install /src/build --component Unspecified; \
         # Split targets are EXCLUDE_FROM_ALL in CMake so cmake --install skips them; copy manually. \
         cp /src/build/apps/gnb_split_8/gnb   /opt/ocudu/bin/gnb_split_8; \
         cp /src/build/apps/gnb_split_7_2/gnb /opt/ocudu/bin/gnb_split_7_2; \
         cp /src/build/apps/du_split_8/odu    /opt/ocudu/bin/odu_split_8; \
         cp /src/build/apps/du_split_7_2/odu  /opt/ocudu/bin/odu_split_7_2; \
       fi
RUN if [ "${STRIP_BIN}" = "1" ]; then \
        command -v readelf >/dev/null 2>&1 || { echo "STRIP_BIN=1 requires readelf" >&2; exit 1; }; \
        command -v strip >/dev/null 2>&1 || { echo "STRIP_BIN=1 requires strip" >&2; exit 1; }; \
        for dir in /opt/ocudu/bin "/opt/uhd/${UHD_VERSION}/bin"; do \
            [ -d "$dir" ] || continue; \
            for f in "$dir"/*; do \
                if [ -f "$f" ] && readelf -h "$f" >/dev/null 2>&1; then strip "$f"; fi; \
            done; \
        done; \
    fi \
    && cmake --install /src/build --component SBOM \
    && rm -rf /src

################################
# Stage 2b: Build OCUDU lean   #
################################
FROM builder-base-lean AS builder-lean

COPY --from=builder-rohc /opt/rohc /opt/rohc

ARG MARCH
ARG NUM_JOBS
ARG TARGETARCH
ARG COMPILER=gcc
ARG EXTRA_CMAKE_ARGS=""
ARG COMPONENT
ARG STRIP_BIN=0

ENV ROHC_DIR=/opt/rohc

ADD . /src

RUN if [ -z "$NUM_JOBS" ]; then NUM_JOBS=$(nproc); fi \
    && ARCH_FLAG=$([ "${TARGETARCH}" = "arm64" ] && echo "-DMCPU=${MARCH}" || echo "-DMARCH=${MARCH}") \
    && mkdir -p /opt/ocudu/bin \
    && case "${COMPONENT}" in \
         cu)    TARGETS="ocu";   SRC="apps/cu/ocu";       BIN="ocu" ;; \
         cu-cp) TARGETS="ocucp"; SRC="apps/cu_cp/ocucp";  BIN="ocucp" ;; \
         cu-up) TARGETS="ocuup"; SRC="apps/cu_up/ocuup";  BIN="ocuup" ;; \
         *)     echo "Unsupported lean component: ${COMPONENT}" >&2; exit 1 ;; \
       esac \
    && /src/docker/scripts/builder.sh -c ${COMPILER} -m "-j${NUM_JOBS} ${TARGETS}" \
       -DBUILD_TESTING=False -DENABLE_UHD=Off -DENABLE_DPDK=Off \
       ${ARCH_FLAG} -DCMAKE_INSTALL_PREFIX=/opt/ocudu ${EXTRA_CMAKE_ARGS} /src \
    && cp /src/build/${SRC} /opt/ocudu/bin/${BIN}
# Strip OCUDU binaries so runtime-lean receives stripped executables when STRIP_BIN=1.
RUN if [ "${STRIP_BIN}" = "1" ]; then \
        command -v readelf >/dev/null 2>&1 || { echo "STRIP_BIN=1 requires readelf" >&2; exit 1; }; \
        command -v strip >/dev/null 2>&1 || { echo "STRIP_BIN=1 requires strip" >&2; exit 1; }; \
        for f in /opt/ocudu/bin/*; do \
            if [ -f "$f" ] && readelf -h "$f" >/dev/null 2>&1; then strip "$f"; fi; \
        done; \
    fi \
    && cmake --install /src/build --component SBOM \
    && rm -rf /src

######################################
# Stage 2c: Build OCUDU with UHD     #
######################################
FROM builder-base-uhd AS builder-component-uhd

ARG UHD_VERSION

COPY --from=builder-rohc /opt/rohc /opt/rohc
COPY --from=builder-uhd /opt/uhd/${UHD_VERSION} /opt/uhd/${UHD_VERSION}

ARG MARCH
ARG NUM_JOBS
ARG TARGETARCH
ARG COMPILER=gcc
ARG EXTRA_CMAKE_ARGS=""
ARG COMPONENT
ARG STRIP_BIN=0

ENV ROHC_DIR=/opt/rohc
ENV UHD_DIR=/opt/uhd/${UHD_VERSION}

ADD . /src

RUN if [ -z "$NUM_JOBS" ]; then NUM_JOBS=$(nproc); fi \
    && ARCH_FLAG=$([ "${TARGETARCH}" = "arm64" ] && echo "-DMCPU=${MARCH}" || echo "-DMARCH=${MARCH}") \
    && mkdir -p /opt/ocudu/bin \
    && case "${COMPONENT}" in \
         gnb) TARGETS="gnb"; SRC="apps/gnb/gnb"; BIN="gnb" ;; \
         du)  TARGETS="odu"; SRC="apps/du/odu";  BIN="odu" ;; \
         *)   echo "Unsupported UHD component: ${COMPONENT}" >&2; exit 1 ;; \
       esac \
    && /src/docker/scripts/builder.sh -c ${COMPILER} -m "-j${NUM_JOBS} ${TARGETS}" \
       -DBUILD_TESTING=False -DENABLE_UHD=On -DENABLE_DPDK=Off \
       ${ARCH_FLAG} -DCMAKE_INSTALL_PREFIX=/opt/ocudu ${EXTRA_CMAKE_ARGS} /src \
    && cp /src/build/${SRC} /opt/ocudu/bin/${BIN}
# Strip OCUDU and UHD binaries so runtime-uhd receives stripped executables when STRIP_BIN=1.
RUN if [ "${STRIP_BIN}" = "1" ]; then \
        command -v readelf >/dev/null 2>&1 || { echo "STRIP_BIN=1 requires readelf" >&2; exit 1; }; \
        command -v strip >/dev/null 2>&1 || { echo "STRIP_BIN=1 requires strip" >&2; exit 1; }; \
        for dir in /opt/ocudu/bin "/opt/uhd/${UHD_VERSION}/bin"; do \
            [ -d "$dir" ] || continue; \
            for f in "$dir"/*; do \
                if [ -f "$f" ] && readelf -h "$f" >/dev/null 2>&1; then strip "$f"; fi; \
            done; \
        done; \
    fi \
    && cmake --install /src/build --component SBOM \
    && rm -rf /src

#######################################
# Stage 2d: Build OCUDU with DPDK     #
#######################################
FROM builder-base-dpdk AS builder-component-dpdk

ARG DPDK_VERSION

COPY --from=builder-rohc /opt/rohc /opt/rohc
COPY --from=builder-dpdk /opt/dpdk/${DPDK_VERSION} /opt/dpdk/${DPDK_VERSION}

ARG MARCH
ARG NUM_JOBS
ARG TARGETARCH
ARG COMPILER=gcc
ARG EXTRA_CMAKE_ARGS=""
ARG COMPONENT
ARG STRIP_BIN=0

ENV ROHC_DIR=/opt/rohc
ENV DPDK_DIR=/opt/dpdk/${DPDK_VERSION}

ADD . /src

RUN if [ -z "$NUM_JOBS" ]; then NUM_JOBS=$(nproc); fi \
    && ARCH_FLAG=$([ "${TARGETARCH}" = "arm64" ] && echo "-DMCPU=${MARCH}" || echo "-DMARCH=${MARCH}") \
    && mkdir -p /opt/ocudu/bin \
    && case "${COMPONENT}" in \
         gnb)         TARGETS="gnb";         SRC="apps/gnb/gnb";                  BIN="gnb" ;; \
         du)          TARGETS="odu";         SRC="apps/du/odu";                   BIN="odu" ;; \
         ru-emulator) TARGETS="ru_emulator"; SRC="apps/examples/ofh/ru_emulator"; BIN="ru_emulator" ;; \
         *)           echo "Unsupported DPDK component: ${COMPONENT}" >&2; exit 1 ;; \
       esac \
    && /src/docker/scripts/builder.sh -c ${COMPILER} -m "-j${NUM_JOBS} ${TARGETS}" \
       -DBUILD_TESTING=False -DENABLE_UHD=Off -DENABLE_DPDK=On \
       ${ARCH_FLAG} -DCMAKE_INSTALL_PREFIX=/opt/ocudu ${EXTRA_CMAKE_ARGS} /src \
    && cp /src/build/${SRC} /opt/ocudu/bin/${BIN}
RUN if [ "${STRIP_BIN}" = "1" ]; then \
        command -v readelf >/dev/null 2>&1 || { echo "STRIP_BIN=1 requires readelf" >&2; exit 1; }; \
        command -v strip >/dev/null 2>&1 || { echo "STRIP_BIN=1 requires strip" >&2; exit 1; }; \
        for f in /opt/ocudu/bin/*; do \
            if [ -f "$f" ] && readelf -h "$f" >/dev/null 2>&1; then strip "$f"; fi; \
        done; \
    fi \
    && cmake --install /src/build --component SBOM \
    && rm -rf /src

###################
# Stage 3: Run    #
###################

# Seed the runtime base, then install RPMs into it with dnf --installroot when the
# runtime image has no package manager (RUNTIME_INSTALL_MODE=copy).
ARG RUNTIME_OS=${OS}
ARG RUNTIME_OS_VERSION=${OS_VERSION}
FROM ${RUNTIME_OS}:${RUNTIME_OS_VERSION} AS runtime-seed

FROM ${OS}:${OS_VERSION} AS runtime-packages-base
USER root

ADD docker/scripts/install_*.sh docker/scripts/common.sh docker/scripts/copy_runtime_rootfs.sh /usr/local/etc/
RUN chmod +x /usr/local/etc/install_*.sh /usr/local/etc/copy_runtime_rootfs.sh && \
    ln -sf /usr/local/etc/install_dependencies.sh /usr/local/etc/install_ocudu_dependencies.sh

ARG RUNTIME_INSTALL_MODE=install
# Placeholder so install-mode builds can still bind-mount this path.
RUN mkdir -p /runtime-root
ENV OCUDU_INSTALLROOT=/runtime-root
RUN --mount=type=bind,from=runtime-seed,source=/,target=/runtime-seed,readonly \
    --mount=type=secret,id=rh_entitlement_cert,target=/etc/pki/entitlement/entitlement.pem \
    --mount=type=secret,id=rh_entitlement_key,target=/etc/pki/entitlement/entitlement-key.pem \
    --mount=type=secret,id=rh_rhsm_conf,target=/etc/rhsm/rhsm.conf \
    --mount=type=secret,id=rh_rhsm_ca,target=/etc/rhsm/ca/redhat-uep.pem \
    if [ "${RUNTIME_INSTALL_MODE}" = "copy" ]; then \
        cp -a /runtime-seed/. /runtime-root && \
        /usr/local/etc/install_ocudu_dependencies.sh run && \
        /usr/local/etc/install_rohc_dependencies.sh run && \
        /usr/local/etc/install_docker_dependencies.sh run; \
    fi

FROM runtime-packages-base AS runtime-packages-full

ARG UHD_VERSION
ARG DPDK_VERSION
ARG ENABLE_UHD=On
ARG ENABLE_DPDK=On
ARG RUNTIME_INSTALL_MODE=install

ENV OCUDU_INSTALLROOT=/runtime-root

RUN --mount=type=secret,id=rh_entitlement_cert,target=/etc/pki/entitlement/entitlement.pem \
    --mount=type=secret,id=rh_entitlement_key,target=/etc/pki/entitlement/entitlement-key.pem \
    --mount=type=secret,id=rh_rhsm_conf,target=/etc/rhsm/rhsm.conf \
    --mount=type=secret,id=rh_rhsm_ca,target=/etc/rhsm/ca/redhat-uep.pem \
    if [ "${RUNTIME_INSTALL_MODE}" = "copy" ]; then \
        if [ "${ENABLE_UHD}" = "On" ]; then /usr/local/etc/install_uhd_dependencies.sh run; fi && \
        if [ "${ENABLE_DPDK}" = "On" ]; then /usr/local/etc/install_dpdk_dependencies.sh run; fi; \
    fi

FROM runtime-packages-base AS runtime-packages-uhd

ARG RUNTIME_INSTALL_MODE=install

ENV OCUDU_INSTALLROOT=/runtime-root

RUN --mount=type=secret,id=rh_entitlement_cert,target=/etc/pki/entitlement/entitlement.pem \
    --mount=type=secret,id=rh_entitlement_key,target=/etc/pki/entitlement/entitlement-key.pem \
    --mount=type=secret,id=rh_rhsm_conf,target=/etc/rhsm/rhsm.conf \
    --mount=type=secret,id=rh_rhsm_ca,target=/etc/rhsm/ca/redhat-uep.pem \
    if [ "${RUNTIME_INSTALL_MODE}" = "copy" ]; then \
        /usr/local/etc/install_uhd_dependencies.sh run; \
    fi

FROM runtime-packages-base AS runtime-packages-dpdk

ARG RUNTIME_INSTALL_MODE=install

ENV OCUDU_INSTALLROOT=/runtime-root

RUN --mount=type=secret,id=rh_entitlement_cert,target=/etc/pki/entitlement/entitlement.pem \
    --mount=type=secret,id=rh_entitlement_key,target=/etc/pki/entitlement/entitlement-key.pem \
    --mount=type=secret,id=rh_rhsm_conf,target=/etc/rhsm/rhsm.conf \
    --mount=type=secret,id=rh_rhsm_ca,target=/etc/rhsm/ca/redhat-uep.pem \
    if [ "${RUNTIME_INSTALL_MODE}" = "copy" ]; then \
        /usr/local/etc/install_dpdk_dependencies.sh run; \
    fi

ARG OS
ARG OS_VERSION
ARG RUNTIME_OS=${OS}
ARG RUNTIME_OS_VERSION=${OS_VERSION}

# Shared metadata applied on top of either install-mode or copy-mode roots.
FROM ${RUNTIME_OS}:${RUNTIME_OS_VERSION} AS runtime-meta
USER root
ARG UHD_VERSION
ARG DPDK_VERSION
ARG OCUDU_IMAGE_VERSION=dev
ARG OCUDU_IMAGE_RELEASE=1
LABEL name="OCUDU" \
      vendor="Software Radio Systems Limited" \
      version="${OCUDU_IMAGE_VERSION}" \
      release="${OCUDU_IMAGE_RELEASE}" \
      summary="OCUDU component runtime image" \
      description="Runtime image for OCUDU radio access network components" \
      maintainer="Software Radio Systems Limited"
ADD docker/scripts/install_*.sh docker/scripts/common.sh docker/scripts/copy_runtime_rootfs.sh /usr/local/etc/
ADD LICENSE /licenses/LICENSE
RUN chmod +x /usr/local/etc/install_*.sh /usr/local/etc/copy_runtime_rootfs.sh && \
    ln -sf /usr/local/etc/install_dependencies.sh /usr/local/etc/install_ocudu_dependencies.sh && \
    mkdir -p /etc/ld.so.conf.d && \
    printf '%s\n' \
    "/opt/rohc/lib" \
    "/opt/uhd/${UHD_VERSION}/lib" \
    "/opt/uhd/${UHD_VERSION}/lib64" \
    "/opt/uhd/${UHD_VERSION}/lib/x86_64-linux-gnu" \
    "/opt/uhd/${UHD_VERSION}/lib/aarch64-linux-gnu" \
    "/opt/dpdk/${DPDK_VERSION}/lib" \
    "/opt/dpdk/${DPDK_VERSION}/lib64" \
    "/opt/dpdk/${DPDK_VERSION}/lib/x86_64-linux-gnu" \
    "/opt/dpdk/${DPDK_VERSION}/lib/aarch64-linux-gnu" \
    > /etc/ld.so.conf.d/ocudu.conf

# install: package manager on the runtime base. copy: installroot becomes the image
# (COPY --from, not cp onto a live root — busy binaries like bash cannot be overwritten in RUN).
FROM runtime-meta AS runtime-base-install
ARG UHD_VERSION
ARG DPDK_VERSION
ARG STRIP_BIN=0
ARG RUNTIME_INSTALL_MODE=install
ENV LD_LIBRARY_PATH=$LD_LIBRARY_PATH:/opt/rohc/lib/:/opt/rohc/lib64/
ENV LD_LIBRARY_PATH=$LD_LIBRARY_PATH:/opt/uhd/${UHD_VERSION}/lib/:/opt/uhd/${UHD_VERSION}/lib64/:/opt/uhd/${UHD_VERSION}/lib/x86_64-linux-gnu/:/opt/uhd/${UHD_VERSION}/lib/aarch64-linux-gnu/
ENV LD_LIBRARY_PATH=$LD_LIBRARY_PATH:/opt/dpdk/${DPDK_VERSION}/lib/:/opt/dpdk/${DPDK_VERSION}/lib64/:/opt/dpdk/${DPDK_VERSION}/lib/x86_64-linux-gnu/:/opt/dpdk/${DPDK_VERSION}/lib/aarch64-linux-gnu/
ENV PATH=$PATH:/opt/uhd/${UHD_VERSION}/bin/
RUN --mount=type=secret,id=rh_entitlement_cert,target=/etc/pki/entitlement/entitlement.pem \
    --mount=type=secret,id=rh_entitlement_key,target=/etc/pki/entitlement/entitlement-key.pem \
    --mount=type=secret,id=rh_rhsm_conf,target=/etc/rhsm/rhsm.conf \
    --mount=type=secret,id=rh_rhsm_ca,target=/etc/rhsm/ca/redhat-uep.pem \
    /usr/local/etc/install_ocudu_dependencies.sh run && \
    /usr/local/etc/install_rohc_dependencies.sh run && \
    /usr/local/etc/install_docker_dependencies.sh run

FROM scratch AS runtime-base-copy
COPY --from=runtime-packages-base /runtime-root/ /
COPY --from=runtime-meta /usr/local/etc /usr/local/etc
COPY --from=runtime-meta /licenses /licenses
COPY --from=runtime-meta /etc/ld.so.conf.d/ocudu.conf /etc/ld.so.conf.d/ocudu.conf
ARG UHD_VERSION
ARG DPDK_VERSION
ENV LD_LIBRARY_PATH=$LD_LIBRARY_PATH:/opt/rohc/lib/:/opt/rohc/lib64/
ENV LD_LIBRARY_PATH=$LD_LIBRARY_PATH:/opt/uhd/${UHD_VERSION}/lib/:/opt/uhd/${UHD_VERSION}/lib64/:/opt/uhd/${UHD_VERSION}/lib/x86_64-linux-gnu/:/opt/uhd/${UHD_VERSION}/lib/aarch64-linux-gnu/
ENV LD_LIBRARY_PATH=$LD_LIBRARY_PATH:/opt/dpdk/${DPDK_VERSION}/lib/:/opt/dpdk/${DPDK_VERSION}/lib64/:/opt/dpdk/${DPDK_VERSION}/lib/x86_64-linux-gnu/:/opt/dpdk/${DPDK_VERSION}/lib/aarch64-linux-gnu/
ENV PATH=$PATH:/opt/uhd/${UHD_VERSION}/bin/

ARG RUNTIME_INSTALL_MODE=install
FROM runtime-base-${RUNTIME_INSTALL_MODE} AS runtime-base

# Stage 3b: runtime — all components. Last stage so docker-compose lands here.
FROM runtime-base-install AS runtime-install
ARG UHD_VERSION
ARG DPDK_VERSION
ARG COMPONENT=""
ARG ENABLE_UHD=On
ARG ENABLE_DPDK=On
COPY --from=builder /opt/rohc                 /opt/rohc
COPY --from=builder /opt/uhd/${UHD_VERSION}   /opt/uhd/${UHD_VERSION}
COPY --from=builder /opt/dpdk/${DPDK_VERSION} /opt/dpdk/${DPDK_VERSION}
COPY --from=builder /opt/ocudu                /usr/local
RUN --mount=type=secret,id=rh_entitlement_cert,target=/etc/pki/entitlement/entitlement.pem \
    --mount=type=secret,id=rh_entitlement_key,target=/etc/pki/entitlement/entitlement-key.pem \
    --mount=type=secret,id=rh_rhsm_conf,target=/etc/rhsm/rhsm.conf \
    --mount=type=secret,id=rh_rhsm_ca,target=/etc/rhsm/ca/redhat-uep.pem \
    if [ "${ENABLE_UHD}" = "On" ]; then /usr/local/etc/install_uhd_dependencies.sh run; fi && \
    if [ "${ENABLE_DPDK}" = "On" ]; then /usr/local/etc/install_dpdk_dependencies.sh run; fi && \
    ldconfig
# Bake Linux capabilities into the binaries that run as a non-root uid in
# Kubernetes. Kubernetes' capabilities.add only populates the bounding set for
# non-root processes, so the binaries carry the capabilities as file
# capabilities. They are permitted only (+p, no effective bit): execve()
# succeeds whatever subset the container grants, and each application raises
# the capabilities it received into its effective set at startup. The file
# capabilities are the maximum; the container's capabilities.add selects the
# subset.
#
#   cap_sys_nice  - SCHED_FIFO real-time thread priorities
#   cap_ipc_lock  - DMA memory that DPDK pins through VFIO, which counts against RLIMIT_MEMLOCK
#   cap_perfmon   - perf_event_open() RAPL energy reader (kernel >= 5.8)
#
# gnb/odu: all three. ru_emulator: DPDK, no RAPL reader. ocu/ocucp/ocuup: no DPDK.
# When COMPONENT is empty (legacy all-binary build), set caps on all binaries that exist.
RUN case "${COMPONENT}" in \
      gnb|du) \
        BIN=$([ "${COMPONENT}" = "gnb" ] && echo "gnb" || echo "odu") && \
        setcap cap_sys_nice,cap_ipc_lock,cap_perfmon+p /usr/local/bin/${BIN} && \
        getcap /usr/local/bin/${BIN} ;; \
      ru-emulator) setcap cap_sys_nice,cap_ipc_lock+p /usr/local/bin/ru_emulator && getcap /usr/local/bin/ru_emulator ;; \
      cu)    setcap cap_sys_nice,cap_perfmon+p /usr/local/bin/ocu   && getcap /usr/local/bin/ocu ;; \
      cu-cp) setcap cap_sys_nice,cap_perfmon+p /usr/local/bin/ocucp && getcap /usr/local/bin/ocucp ;; \
      cu-up) setcap cap_sys_nice,cap_perfmon+p /usr/local/bin/ocuup && getcap /usr/local/bin/ocuup ;; \
      *) \
        for bin in gnb odu; do \
            test -f /usr/local/bin/${bin} && setcap cap_sys_nice,cap_ipc_lock,cap_perfmon+p /usr/local/bin/${bin} || true; \
        done && \
        for bin in ocu ocucp ocuup; do \
            test -f /usr/local/bin/${bin} && setcap cap_sys_nice,cap_perfmon+p /usr/local/bin/${bin} || true; \
        done && \
        for bin in ru_emulator; do \
            test -f /usr/local/bin/${bin} && setcap cap_sys_nice,cap_ipc_lock+p /usr/local/bin/${bin} || true; \
        done && \
        for bin in gnb odu ocu ocucp ocuup ru_emulator; do \
            test -f /usr/local/bin/${bin} && getcap /usr/local/bin/${bin} || true; \
        done ;; \
    esac
ARG RUNTIME_USER=1001
USER ${RUNTIME_USER}

FROM scratch AS runtime-copy
COPY --from=runtime-packages-full /runtime-root/ /
COPY --from=runtime-meta /usr/local/etc /usr/local/etc
COPY --from=runtime-meta /licenses /licenses
COPY --from=runtime-meta /etc/ld.so.conf.d/ocudu.conf /etc/ld.so.conf.d/ocudu.conf
ARG UHD_VERSION
ARG DPDK_VERSION
ARG COMPONENT=""
ENV LD_LIBRARY_PATH=$LD_LIBRARY_PATH:/opt/rohc/lib/:/opt/rohc/lib64/
ENV LD_LIBRARY_PATH=$LD_LIBRARY_PATH:/opt/uhd/${UHD_VERSION}/lib/:/opt/uhd/${UHD_VERSION}/lib64/:/opt/uhd/${UHD_VERSION}/lib/x86_64-linux-gnu/:/opt/uhd/${UHD_VERSION}/lib/aarch64-linux-gnu/
ENV LD_LIBRARY_PATH=$LD_LIBRARY_PATH:/opt/dpdk/${DPDK_VERSION}/lib/:/opt/dpdk/${DPDK_VERSION}/lib64/:/opt/dpdk/${DPDK_VERSION}/lib/x86_64-linux-gnu/:/opt/dpdk/${DPDK_VERSION}/lib/aarch64-linux-gnu/
ENV PATH=$PATH:/opt/uhd/${UHD_VERSION}/bin/
COPY --from=builder /opt/rohc                 /opt/rohc
COPY --from=builder /opt/uhd/${UHD_VERSION}   /opt/uhd/${UHD_VERSION}
COPY --from=builder /opt/dpdk/${DPDK_VERSION} /opt/dpdk/${DPDK_VERSION}
COPY --from=builder /opt/ocudu                /usr/local
RUN ldconfig && \
    case "${COMPONENT}" in \
      gnb|du) \
        BIN=$([ "${COMPONENT}" = "gnb" ] && echo "gnb" || echo "odu") && \
        setcap cap_sys_nice,cap_ipc_lock,cap_perfmon+p /usr/local/bin/${BIN} && \
        getcap /usr/local/bin/${BIN} ;; \
      ru-emulator) setcap cap_sys_nice,cap_ipc_lock+p /usr/local/bin/ru_emulator && getcap /usr/local/bin/ru_emulator ;; \
      cu)    setcap cap_sys_nice,cap_perfmon+p /usr/local/bin/ocu   && getcap /usr/local/bin/ocu ;; \
      cu-cp) setcap cap_sys_nice,cap_perfmon+p /usr/local/bin/ocucp && getcap /usr/local/bin/ocucp ;; \
      cu-up) setcap cap_sys_nice,cap_perfmon+p /usr/local/bin/ocuup && getcap /usr/local/bin/ocuup ;; \
      *) \
        for bin in gnb odu; do \
            test -f /usr/local/bin/${bin} && setcap cap_sys_nice,cap_ipc_lock,cap_perfmon+p /usr/local/bin/${bin} || true; \
        done && \
        for bin in ocu ocucp ocuup; do \
            test -f /usr/local/bin/${bin} && setcap cap_sys_nice,cap_perfmon+p /usr/local/bin/${bin} || true; \
        done && \
        for bin in ru_emulator; do \
            test -f /usr/local/bin/${bin} && setcap cap_sys_nice,cap_ipc_lock+p /usr/local/bin/${bin} || true; \
        done && \
        for bin in gnb odu ocu ocucp ocuup ru_emulator; do \
            test -f /usr/local/bin/${bin} && getcap /usr/local/bin/${bin} || true; \
        done ;; \
    esac
ARG RUNTIME_USER=1001
USER ${RUNTIME_USER}

ARG RUNTIME_INSTALL_MODE=install
FROM runtime-${RUNTIME_INSTALL_MODE} AS runtime

# Stage 3c: runtime — CU-only images without UHD/DPDK.
FROM runtime-base AS runtime-lean

ARG COMPONENT

COPY --from=builder-lean /opt/rohc  /opt/rohc
COPY --from=builder-lean /opt/ocudu /usr/local

RUN ldconfig && \
    case "${COMPONENT}" in \
      cu)    setcap cap_sys_nice,cap_perfmon+p /usr/local/bin/ocu   && getcap /usr/local/bin/ocu ;; \
      cu-cp) setcap cap_sys_nice,cap_perfmon+p /usr/local/bin/ocucp && getcap /usr/local/bin/ocucp ;; \
      cu-up) setcap cap_sys_nice,cap_perfmon+p /usr/local/bin/ocuup && getcap /usr/local/bin/ocuup ;; \
      *)     echo "Unsupported lean component: ${COMPONENT}" >&2; exit 1 ;; \
    esac

ARG RUNTIME_USER=1001
USER ${RUNTIME_USER}

# Stage 3d: runtime — UHD components without DPDK.
FROM runtime-base-install AS runtime-uhd-install
ARG UHD_VERSION
ARG COMPONENT
COPY --from=builder-component-uhd /opt/rohc               /opt/rohc
COPY --from=builder-component-uhd /opt/uhd/${UHD_VERSION} /opt/uhd/${UHD_VERSION}
COPY --from=builder-component-uhd /opt/ocudu              /usr/local
RUN --mount=type=secret,id=rh_entitlement_cert,target=/etc/pki/entitlement/entitlement.pem \
    --mount=type=secret,id=rh_entitlement_key,target=/etc/pki/entitlement/entitlement-key.pem \
    --mount=type=secret,id=rh_rhsm_conf,target=/etc/rhsm/rhsm.conf \
    --mount=type=secret,id=rh_rhsm_ca,target=/etc/rhsm/ca/redhat-uep.pem \
    /usr/local/etc/install_uhd_dependencies.sh run && ldconfig
RUN case "${COMPONENT}" in \
      gnb) setcap cap_sys_nice,cap_ipc_lock,cap_perfmon+p /usr/local/bin/gnb && getcap /usr/local/bin/gnb ;; \
      du)  setcap cap_sys_nice,cap_ipc_lock,cap_perfmon+p /usr/local/bin/odu && getcap /usr/local/bin/odu ;; \
      *)   echo "Unsupported UHD component: ${COMPONENT}" >&2; exit 1 ;; \
    esac
ARG RUNTIME_USER=1001
USER ${RUNTIME_USER}

FROM scratch AS runtime-uhd-copy
COPY --from=runtime-packages-uhd /runtime-root/ /
COPY --from=runtime-meta /usr/local/etc /usr/local/etc
COPY --from=runtime-meta /licenses /licenses
COPY --from=runtime-meta /etc/ld.so.conf.d/ocudu.conf /etc/ld.so.conf.d/ocudu.conf
ARG UHD_VERSION
ARG COMPONENT
ENV LD_LIBRARY_PATH=$LD_LIBRARY_PATH:/opt/rohc/lib/:/opt/rohc/lib64/
ENV LD_LIBRARY_PATH=$LD_LIBRARY_PATH:/opt/uhd/${UHD_VERSION}/lib/:/opt/uhd/${UHD_VERSION}/lib64/:/opt/uhd/${UHD_VERSION}/lib/x86_64-linux-gnu/:/opt/uhd/${UHD_VERSION}/lib/aarch64-linux-gnu/
ENV PATH=$PATH:/opt/uhd/${UHD_VERSION}/bin/
COPY --from=builder-component-uhd /opt/rohc               /opt/rohc
COPY --from=builder-component-uhd /opt/uhd/${UHD_VERSION} /opt/uhd/${UHD_VERSION}
COPY --from=builder-component-uhd /opt/ocudu              /usr/local
RUN ldconfig && \
    case "${COMPONENT}" in \
      gnb) setcap cap_sys_nice,cap_ipc_lock,cap_perfmon+p /usr/local/bin/gnb && getcap /usr/local/bin/gnb ;; \
      du)  setcap cap_sys_nice,cap_ipc_lock,cap_perfmon+p /usr/local/bin/odu && getcap /usr/local/bin/odu ;; \
      *)   echo "Unsupported UHD component: ${COMPONENT}" >&2; exit 1 ;; \
    esac
ARG RUNTIME_USER=1001
USER ${RUNTIME_USER}

ARG RUNTIME_INSTALL_MODE=install
FROM runtime-uhd-${RUNTIME_INSTALL_MODE} AS runtime-uhd

# Stage 3e: runtime — DPDK components without UHD.
FROM runtime-base-install AS runtime-dpdk-install
ARG DPDK_VERSION
ARG COMPONENT
COPY --from=builder-component-dpdk /opt/rohc                 /opt/rohc
COPY --from=builder-component-dpdk /opt/dpdk/${DPDK_VERSION} /opt/dpdk/${DPDK_VERSION}
COPY --from=builder-component-dpdk /opt/ocudu                /usr/local
RUN --mount=type=secret,id=rh_entitlement_cert,target=/etc/pki/entitlement/entitlement.pem \
    --mount=type=secret,id=rh_entitlement_key,target=/etc/pki/entitlement/entitlement-key.pem \
    --mount=type=secret,id=rh_rhsm_conf,target=/etc/rhsm/rhsm.conf \
    --mount=type=secret,id=rh_rhsm_ca,target=/etc/rhsm/ca/redhat-uep.pem \
    /usr/local/etc/install_dpdk_dependencies.sh run && ldconfig
RUN case "${COMPONENT}" in \
      gnb)         setcap cap_sys_nice,cap_ipc_lock,cap_perfmon+p /usr/local/bin/gnb && getcap /usr/local/bin/gnb ;; \
      du)          setcap cap_sys_nice,cap_ipc_lock,cap_perfmon+p /usr/local/bin/odu && getcap /usr/local/bin/odu ;; \
      ru-emulator) setcap cap_sys_nice,cap_ipc_lock+p /usr/local/bin/ru_emulator && getcap /usr/local/bin/ru_emulator ;; \
      *)           echo "Unsupported DPDK component: ${COMPONENT}" >&2; exit 1 ;; \
    esac
ARG RUNTIME_USER=1001
USER ${RUNTIME_USER}

FROM scratch AS runtime-dpdk-copy
COPY --from=runtime-packages-dpdk /runtime-root/ /
COPY --from=runtime-meta /usr/local/etc /usr/local/etc
COPY --from=runtime-meta /licenses /licenses
COPY --from=runtime-meta /etc/ld.so.conf.d/ocudu.conf /etc/ld.so.conf.d/ocudu.conf
ARG DPDK_VERSION
ARG COMPONENT
ENV LD_LIBRARY_PATH=$LD_LIBRARY_PATH:/opt/rohc/lib/:/opt/rohc/lib64/
ENV LD_LIBRARY_PATH=$LD_LIBRARY_PATH:/opt/dpdk/${DPDK_VERSION}/lib/:/opt/dpdk/${DPDK_VERSION}/lib64/:/opt/dpdk/${DPDK_VERSION}/lib/x86_64-linux-gnu/:/opt/dpdk/${DPDK_VERSION}/lib/aarch64-linux-gnu/
COPY --from=builder-component-dpdk /opt/rohc                 /opt/rohc
COPY --from=builder-component-dpdk /opt/dpdk/${DPDK_VERSION} /opt/dpdk/${DPDK_VERSION}
COPY --from=builder-component-dpdk /opt/ocudu                /usr/local
RUN ldconfig && \
    case "${COMPONENT}" in \
      gnb)         setcap cap_sys_nice,cap_ipc_lock,cap_perfmon+p /usr/local/bin/gnb && getcap /usr/local/bin/gnb ;; \
      du)          setcap cap_sys_nice,cap_ipc_lock,cap_perfmon+p /usr/local/bin/odu && getcap /usr/local/bin/odu ;; \
      ru-emulator) setcap cap_sys_nice,cap_ipc_lock+p /usr/local/bin/ru_emulator && getcap /usr/local/bin/ru_emulator ;; \
      *)           echo "Unsupported DPDK component: ${COMPONENT}" >&2; exit 1 ;; \
    esac
ARG RUNTIME_USER=1001
USER ${RUNTIME_USER}

ARG RUNTIME_INSTALL_MODE=install
FROM runtime-dpdk-${RUNTIME_INSTALL_MODE} AS runtime-dpdk

# Keep no-target builds, including docker-compose, on the full runtime image.
FROM runtime AS default
