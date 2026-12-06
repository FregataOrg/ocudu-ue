# UE L2 base link closure

`ocudu_ue_l2_base` exposes the OCUDU libraries reused by the UE stack. CMake checks the direct, private, and interface
link dependencies at configure time. It rejects target names matching `^ocudu_(du|cu|sched|mac|f1ap|e1ap|ngap)(_|$)`.
The check follows single literal link items wrapped in `LINK_ONLY`, `BUILD_INTERFACE`, or `INSTALL_INTERFACE` and
rejects other link generator expressions.

On Ubuntu 24.04, install the build dependencies with `sudo docker/scripts/install_dependencies.sh build` and install
`ninja-build`, `ccache`, and `libzmq3-dev`. For the Clang build, also install `clang-18` and `libclang-rt-18-dev`. These
are the dependencies used by the [UE pull request workflow](../../../.github/workflows/ue_pr.yml) and the
[development image Dockerfile](https://github.com/FregataOrg/ocudu-ue/blob/7ab0c43c69065a7890b18bc6da99a22541f7160a/docker/ue/Dockerfile).

Run `cmake --preset ue-asan` and read `build-ue-asan/ue-l2-base-link-closure.txt`. The configuration below uses the
default preset options. The system ROHC package is absent, so `ocudu_rohc` uses its fallback. NUMA is disabled
(`ENABLE_LIBNUMA=OFF`) and the image omits `libnuma-dev`. CMake finds the bundled Backward-cpp headers without an
external symbolization library.

| Direct targets   | Transitive targets from those libraries |
| ---------------- | --------------------------------------- |
| `asn1_utils`     | `fmt`                                   |
| `ocudu_pcap`     | `ocudu_instrumentation`                 |
| `ocudu_pdcp`     | `ocudu_rohc`                            |
| `ocudu_rlc`      | `ocudu_support_math`                    |
| `ocudu_security` | `ocuduvec`                              |
| `ocudu_support`  |                                         |
| `ocudulog`       |                                         |
| `rrc_nr_asn1`    |                                         |

The only external library recorded as a non-target link entry was mbedTLS's `libmbedcrypto.so`, linked by
`ocudu_security` through `/usr/lib/x86_64-linux-gnu/libmbedcrypto.so` from `libmbedtls-dev`. CMake detected POSIX
threads in libc, so there was no separate pthread link entry. To inspect external link entries, pass
`--graphviz=build-ue-asan/ue-links.dot` when configuring and read `build-ue-asan/ue-links.dot.ocudu_ue_l2_base`. See
[issue #15](https://github.com/FregataOrg/ocudu-ue/issues/15) for dependency licensing and distribution.
