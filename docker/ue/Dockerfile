# SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
# SPDX-License-Identifier: BSD-3-Clause-Open-MPI

FROM ubuntu:24.04

ARG DEBIAN_FRONTEND=noninteractive

COPY docker/scripts/common.sh docker/scripts/install_dependencies.sh /tmp/ocudu-deps/
RUN bash /tmp/ocudu-deps/install_dependencies.sh build \
    && rm -rf /tmp/ocudu-deps \
    && apt-get update \
    && apt-get install -y --no-install-recommends \
        ca-certificates ccache clang file gcovr git libclang-rt-18-dev libzmq3-dev ninja-build python3-venv \
    && rm -rf /var/lib/apt/lists/*

RUN python3 -m venv /opt/ocudu-tools \
    && /opt/ocudu-tools/bin/pip install --no-cache-dir 'clang-format==21.1.8' 'reuse[charset-normalizer]==6.3.0'

ENV PATH="/opt/ocudu-tools/bin:${PATH}" \
    CMAKE_C_COMPILER_LAUNCHER=ccache \
    CMAKE_CXX_COMPILER_LAUNCHER=ccache
ENV CCACHE_DIR=/work/build-ue-ccache

WORKDIR /work
CMD ["bash"]
