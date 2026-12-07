# UE third-party licenses

## Reference projects and external test processes

The restricted-project rules in the [clean-room policy](clean-room.md) apply to the three AGPL-3.0 projects below and
to other restricted projects. Inspect them only to resolve the interpretation of a specific spec clause. Run their test
binaries as separate processes. The UE never links or vendors them, and contributors must never copy or translate their
implementation material into this tree. The `free5GC` project uses the permissive `Apache-2.0` license and falls under
[rule 7](clean-room.md#rules).

| Project | Version or commit | SPDX license | Use | Primary license source |
| --- | --- | --- | --- | --- |
| UERANSIM | `4f45e18f80b0684f7d6e29f1fea0f579e9243d68` | `AGPL-3.0-only` under the published open-source grant. A commercial license is available separately. | Read-only reference and external test process. | [LICENSE][ueransim-license], [README license grant][ueransim-readme] |
| srsRAN 4G | `cc8f48a78464c4f1ac70201073279296caa827fd` | `AGPL-3.0-or-later` | Read-only reference. Run srsUE separately for tests. | [LICENSE][srsran4g-license], [SPDX header][srsran4g-grant] |
| Open5GS | `v2.7.6` (`d9d3abdd480be96fac3bc8a997e83446648763ca`), the [Docker build default](../../docker/open5gs/Dockerfile) | `AGPL-3.0-or-later` | External 5GC test peer. Use the separate [Open5GS test setup](../../docker/open5gs/). | [LICENSE][open5gs-license], [source license grant][open5gs-grant] |
| free5GC | `v4.3.0` (`ab1280ed`) | `Apache-2.0` | Optional external 5GC test peer and reference. | [LICENSE][free5gc-license] |

The audited UERANSIM commit confirms the planning archive's AGPL-3.0 designation. The pinned README grants AGPL v3
and offers a separate commercial license. The generic AGPL text discusses later versions, and the README contains
no later-version grant. The older `v3.2.7` tag carried the GPL v3 text. [Pinned README][ueransim-readme],
[older LICENSE][ueransim-old-license].

The audit also confirmed `AGPL-3.0-or-later` for Open5GS `v2.8.0`
(`157f611a530e292e40ec50f9d23f0ef5d4fcd6a6`). See its [LICENSE][open5gs-2.8-license] and
[source license grant][open5gs-2.8-grant].

The [clean-room policy](clean-room.md) also lists srsRAN Project, OpenAirInterface (OAI), Wireshark and pycrate as
restricted references. The revisions above are the reference audit pins for issue #15. Record the exact revision
and files consulted whenever one of the other projects is used.

## Link-time and test dependencies of UE targets

Today [`oue`][app] prints the version and links `ocudu_ue_support`, which brings in shared OCUDU support, logging,
versioning and `fmt`. The [`ocudu_ue_l2_base`][l2-base] interface and UE tests already reach PDCP, RLC, RRC ASN.1 and
security. The [L2 link closure audit](audit/l2-base-link-closure.md) describes the libraries found in the UE development
image. Radio and PHY backends can enter a future `oue` link through `ocudu_radio` and `ocudu_dft`. The current stub and
L2 interface have no such edges.

Defaults below refer to the [root CMake configuration][root-cmake]. The [UE presets][presets] override some defaults.
System versions and `.so` or `.a` selection come from the build environment unless the build selects an archive
explicitly. The type of an OCUDU wrapper archive says nothing about how its system dependency is linked.
The license audit checked unpinned upstream branch links on `2026-12-06`.

| Project | Version or source | SPDX license | Linkage | Use and CMake reachability | Primary license source |
| --- | --- | --- | --- | --- | --- |
| UHD host library | System `libuhd`, unpinned | `GPL-3.0-or-later`. Ettus/NI offers separate commercial terms. | Usually shared. `UHD_LIBRARIES` is the library found by CMake. | `ENABLE_UHD` defaults `ON`. If UHD is found, `ocudu_radio` adds `ocudu_radio_uhd`, which links the library. UE presets turn it off. [FindUHD.cmake][find-uhd], [radio][radio], [UHD backend][radio-uhd]. | [Host LICENSE][uhd-license], [Ettus licensing FAQ][uhd-faq] |
| ZeroMQ (`libzmq`) | System `libzmq`, unpinned | `MPL-2.0` from `4.3.5`. Older releases carried LGPL v3 with a static-link exception. | Usually shared. The finder accepts the library on the host. | `ENABLE_ZEROMQ` defaults `ON`. If found, `ocudu_radio` adds `ocudu_radio_zmq`, which links `ZEROMQ_LIBRARIES`. The UE development image installs `libzmq3-dev`. [FindZeroMQ.cmake][find-zmq], [ZeroMQ backend][radio-zmq], [UE Dockerfile][ue-docker]. | [LICENSE][zmq-license], [4.3.5 release notes][zmq-release], [upstream licensing history][zmq-history] |
| Mbed TLS (`libmbedcrypto`) | System package, unpinned | `Apache-2.0 OR GPL-2.0-or-later` | Usually shared. `BUILD_STATIC=ON` explicitly selects `libmbedcrypto.a` in the security target. | `ocudu_security` requires Mbed TLS and links `libmbedcrypto` publicly, so it reaches UE L2. `DISABLE_MBEDTLS` defaults `OFF`. Turning it on removes the security target and skips UE tests. [FindMbedTLS.cmake][find-mbed], [security][security], [lib/CMakeLists.txt][lib-cmake]. | [LICENSE][mbed-license] |
| OpenSSL | System package, unpinned | `Apache-2.0` for 3.x. Releases through 1.1.1 use the legacy OpenSSL and SSLeay terms. | Host-provided `OpenSSL::SSL` and `OpenSSL::Crypto`, usually shared. | `FindOpenSSLWithDTLS.cmake` probes DTLS/SCTP at configure time. `ocudu_gateway` links both imported targets only when `OPENSSL_HAS_DTLS_SCTP` is true. `ocudu_security`, UE L2 and `oue` have no direct CMake edge to OpenSSL. Check any separately selected dependency's transitive links. [DTLS finder][find-openssl], [gateway][gateway], [security][security]. | [LICENSE.txt][openssl-license], [release licensing policy][openssl-policy] |
| Intel IPsec Multi-Buffer | System `libIPSec_MB`, unpinned | `BSD-3-Clause` | Usually shared. The finder accepts the library on the host. | `ocudu_security` calls `find_package(IPSecMB)` without an `ENABLE_IPSEC` option. If `IPSecMB_FOUND`, it adds the IPsec-MB engine and links `IPSEC_MB_LIBRARIES` publicly. [FindIPSecMB.cmake][find-ipsec], [security][security]. | [LICENSE][ipsec-license] |
| yaml-cpp | System CMake package, unpinned | `MIT` | Shared or static according to the imported package target. | The root requires `find_package(YAMLCPP REQUIRED)`. The finder aliases `yaml-cpp::yaml-cpp` or `yaml-cpp` as `ocudu::yaml-cpp`. `ocudu_yaml_util` links the alias. Neither current UE link graph reaches that utility. [FindYAMLCPP.cmake][find-yaml], [support][support]. | [LICENSE][yaml-license] |
| fmt | `11.1.3` from `FMT_VERSION` in [base.h][fmt-version]. `core.h` forwards to `format.h`. The SBOM version field in the vendored CMake file still says `11.1.2`. | `MIT WITH fmt-exception` | In-tree static `fmt` library. | `ocudulog` links `fmt`. The current `oue`, UE L2 and UE tests use it. [fmt CMake][fmt-cmake], [logging][logging]. | [external/fmt/include/fmt/LICENSE][fmt-license] |
| FFTW (`fftw3f`) | System single-precision FFTW 3, unpinned | `GPL-2.0-or-later`. MIT offers separate commercial terms. | Usually shared. The finder also locates `FFTW3F_STATIC_LIBRARIES`, but `ocudu_dft` uses `FFTW3F_LIBRARIES`. | `ENABLE_FFTW` defaults `ON`. If found, `ocudu_dft` selects it after MKL and ArmPL. The in-tree generic DFT always builds and provides a fallback. [FindFFTW3F.cmake][find-fftw], [DFT CMake][dft-cmake], [DFT factory][dft-factory]. | [COPYING][fftw-license], [source license grant][fftw-grant], [FFTW licensing FAQ][fftw-faq] |
| Google Highway (`libhwy`) | System package, unpinned | `Apache-2.0 OR BSD-3-Clause` | The finder accepts a shared library or an archive from the host. | `ENABLE_HWY` defaults `ON`. The root looks for Highway on `x86_64` and `aarch64`. If found, `ocudu_dft` builds the Highway DFT backend and links `HWY_LIBRARIES`. [Root CMake][root-cmake], [FindHWY.cmake][find-hwy], [DFT CMake][dft-cmake]. | [LICENSE][highway-license] |
| GoogleTest | Installed package, unpinned | `BSD-3-Clause` | Static with a package that ships archives, such as Ubuntu's `libgtest-dev`. A shared package can supply a shared target. | The root uses `find_package(GTest REQUIRED)` when `BUILD_TESTING=ON` (default). `ue_add_gtest` links `GTest::gtest` and the in-tree `ocudu_gtest_main`. Test-only. [UE tests][ue-tests], [test main][test-main]. | [LICENSE][gtest-license] |
| ROHC | System `librohc`, unpinned | `LGPL-2.1-or-later` | Usually shared. The finder accepts the library on the host. | The root always calls `find_package(ROHC)`. When found, `ocudu_pdcp` reaches `ROHC_LIBRARIES` via `ocudu_rohc` and `ocudu_rohc_lib`. There is no `ENABLE_ROHC` option. The in-tree fallback builds when the package is absent. [FindROHC.cmake][find-rohc], [PDCP][pdcp], [ROHC][rohc], [ROHC adapter][rohc-adapter]. | [COPYING][rohc-license], [project license grant][rohc-grant] |
| Backward-cpp | Vendored `external/Backward`, revision unrecorded | `MIT` | Header-only. | `ENABLE_BACKWARD` defaults `ON`. The root calls `find_package(Backward)`, and `add_backward(ocudu_support)` adds the selected backend libraries. The support implementation compiles the Backward header when the finder reports an external backend. [FindBackward.cmake][backward-finder], [support][support]. | [external/Backward/backward.hpp][backward-license], [external/Backward/REUSE.toml][backward-reuse] |
| elfutils `libdw` | System package, unpinned | `LGPL-3.0-or-later OR GPL-2.0-or-later` | Usually shared. The finder accepts an archive. | The Backward finder prefers this symbolization backend in auto-detect mode. It can reach UE builds via `ocudu_support`. [FindBackward.cmake][backward-finder], [support][support]. | [COPYING-LGPLV3][libdw-license], [libdw.h license grant][libdw-grant] |
| GNU binutils `libbfd` | System package, unpinned | `GPL-3.0-or-later` | Shared or static. The Backward finder adds `iberty` and `z` when it auto-detects a BFD archive. | Auto-detect chooses BFD when `libdw` is unavailable. `ocudu_support` links it with `dl`. [FindBackward.cmake][backward-finder], [support][support]. | [COPYING3][libbfd-license], [bfd-in.h license grant][libbfd-grant] |
| `libdwarf` and elfutils `libelf` | System packages, unpinned | `libdwarf` uses LGPL 2.1 for most library files, including `LGPL-2.1-only` in its public header. elfutils `libelf` offers `LGPL-3.0-or-later OR GPL-2.0-or-later`. | Usually shared. The finder accepts the libraries on the host. | The Backward finder selects these with `dl` when both `libdw` and `libbfd` are unavailable. Check the actual `libelf` provider. [FindBackward.cmake][backward-finder]. | [libdwarf COPYING][libdwarf-license], [libdwarf.h grant][libdwarf-grant], [libelf.h grant][libelf-grant] |
| `libnuma` | System `numactl` library, unpinned | `LGPL-2.1-only` in the upstream `libnuma.c` grant. The root SBOM says `LGPL-2.1-or-later`. Verify the installed package's grant before choosing terms. | Usually shared. The finder accepts the library on the host. | `ENABLE_LIBNUMA` defaults `OFF`. When enabled and found, the root adds `NUMA_SUPPORT` and `ocudu_support` links `NUMA_LIBRARIES`. [FindNUMA.cmake][find-numa], [support][support]. | [LICENSE.LGPL2.1][numa-license], [libnuma.c license grant][numa-grant] |
| Eigen | Optional system Eigen3 package, unpinned | Primarily `MPL-2.0`, with some files under BSD or LGPL terms. | Header-only. | `find_package(Eigen3 NO_MODULE)` can enable the direction-of-arrival estimator under `ocudu_signal_processors`. The current UE targets have no link path to it. [Signal processors][signal-processors]. | [COPYING.README at 3.4.0][eigen-grant] |

The root `CMakeLists.txt` adds `cmake/modules` to `CMAKE_MODULE_PATH`. With `ENABLE_BACKWARD=ON`, CMake loads
`cmake/modules/FindBackward.cmake`, which is byte-identical to `external/Backward/FindBackward.cmake`. The finder
auto-detects symbolization backends by default and prefers `libdw`, then `libbfd`, then `libdwarf`. Every UE preset,
including unmodified `ue-release`, inherits `ENABLE_BACKWARD=ON`. On a host with `binutils-dev` and without
`libdw-dev`, `add_backward(ocudu_support)` can link GPL-3.0-or-later `libbfd` into today's `oue` binary unless you pass
`-DENABLE_BACKWARD=OFF`. Without an external backend, `enable_backtrace()` is a no-op. [Root CMake][root-cmake],
[UE presets][presets], [FindBackward.cmake][backward-finder], [support][support], [backtrace implementation][backtrace].

The root SBOM labels ZeroMQ as LGPL, lists an LGPL alternative for FFTW and labels `libdw`, `libbfd` and `libdwarf` as
`GPL-2.0-or-later`. It also lists elfutils as the download location for `libbfd` and `libdwarf`. Use the license grant
for the exact library shipped when preparing release notices. [Root CMake][root-cmake],
[libzmq license history][zmq-history], [FFTW grant][fftw-grant], [libdw grant][libdw-grant], [BFD grant][libbfd-grant],
[libdwarf grant][libdwarf-grant].

### Other vendored components

| Project | Version or source | SPDX license | Linkage | Use and CMake reachability | Primary license source |
| --- | --- | --- | --- | --- | --- |
| CLI11 | `2.4.2`, `external/CLI` | `BSD-3-Clause` | Header-only. | Used by the shared CLI/configuration helpers and upstream applications and tests. The current UE targets do not include those helpers. | [external/CLI/CLI11.hpp](../../external/CLI/CLI11.hpp), [external/CLI/REUSE.toml](../../external/CLI/REUSE.toml) |
| TartanLlama expected | `1.1.0`, `external/TartanLlama` | `CC0-1.0` | Header-only. | Used via `ocudu/adt/expected.h`, including by shared support and RLC. | [external/TartanLlama/expected.hpp](../../external/TartanLlama/expected.hpp), [external/TartanLlama/REUSE.toml](../../external/TartanLlama/REUSE.toml) |
| Cameron Desrochers ConcurrentQueue | Vendored `external/cameron314`, revision unrecorded | `BSD-2-Clause OR BSL-1.0`. The in-tree REUSE annotation selects `BSD-2-Clause`. | Header-only. | Used by shared support timers and queue adapters. | [external/cameron314/concurrentqueue.h](../../external/cameron314/concurrentqueue.h), [external/cameron314/REUSE.toml](../../external/cameron314/REUSE.toml), [COPYRIGHTS.txt](../../COPYRIGHTS.txt) |
| nlohmann/json | `3.12.0`, `external/nlohmann` | `MIT` | Header-only. | Used by JSON helpers and upstream consumers such as E2SM. The current UE targets do not use those helpers. | [external/nlohmann/json.hpp](../../external/nlohmann/json.hpp), [upstream LICENSE.MIT][nlohmann-license] |
| rigtorp MPMCQueue and SPSCQueue | Vendored `external/rigtorp`, revisions unrecorded | `MIT` | Header-only. | MPMCQueue reaches UE builds via `ocudulog`. SPSCQueue is used by shared support and RLC. | [external/rigtorp/MPMCQueue.h](../../external/rigtorp/MPMCQueue.h), [external/rigtorp/SPSCQueue.h](../../external/rigtorp/SPSCQueue.h), [external/rigtorp/REUSE.toml](../../external/rigtorp/REUSE.toml) |
| uWebSockets and uSockets | `external/uWebSockets`, SBOM records uWebSockets `20.71.0` | `Apache-2.0` | WebSocket headers and in-tree static `uSockets` with SSL disabled. | The upstream remote-control service links `uSockets`. The current UE targets have no link path to it. [Vendored CMake][uweb-cmake], [remote control][remote-control]. | [external/uWebSockets/App.h](../../external/uWebSockets/App.h), [external/uWebSockets/uSockets/libusockets.h](../../external/uWebSockets/uSockets/libusockets.h), [external/uWebSockets/REUSE.toml](../../external/uWebSockets/REUSE.toml) |
| cmake-sbom | `external/cmake-sbom`, SBOM version setting `1.3.0` | `MIT` | CMake script, build-time only. | The root includes `sbom.cmake` for UE and gNB configuration. No code from it is linked into either binary. | [external/cmake-sbom/sbom.cmake](../../external/cmake-sbom/sbom.cmake) |

## Binary distribution and release configuration

**UHD and strong copyleft.** With `ENABLE_UHD=ON`, UHD installed and the UHD radio backend linked into `oue`,
UHD's public `GPL-3.0-or-later` grant requires distributing the entire combined binary under GPLv3 terms. Give
recipients the applicable notices and license text and make the Corresponding Source for the combined work available
under GPLv3, including the build scripts required by that license. This applies to a shared UHD link
as well as an archive. OCUDU UE source files retain their `BSD-3-Clause-Open-MPI` grants. A separate Ettus/NI commercial
license covering the distribution can change the UHD terms. `ENABLE_UHD=ON` alone leaves the current version stub's
link graph unchanged. [UHD host LICENSE][uhd-license], [Ettus licensing FAQ][uhd-faq], [GPLv3 text][gplv3-text].

- **FFTW and BFD** also impose GPL terms on a combined binary that links them under their public grants. FFTW is
  optional because the generic DFT always builds. Select the generic implementation or qualify another backend for
  the PHY performance required by the release. BFD can enter through Backward even on a build with radio disabled.
  [FFTW COPYING][fftw-license], [DFT factory][dft-factory], [BFD grant][libbfd-grant].
- **ROHC, libnuma, and the LGPL Backward backends** allow distribution of linked applications under their own terms
  if the distributor meets the applicable LGPL conditions. Preserve the library notices and license, make covered
  library source available when conveying its binaries, and allow recipients to use a modified library. Use a suitable
  replaceable shared library or provide the materials needed to relink under the chosen LGPL version. If using `libdw`
  or elfutils `libelf` under the LGPL option, record that choice. [LGPL 2.1 text][rohc-license],
  [LGPL 3 text][libdw-license].
- **ZeroMQ and Eigen** have file-level copyleft for MPL-covered files. When distributing covered executable code,
  make the corresponding MPL-covered source and modifications available and tell recipients how to obtain it. The
  rest of the application's independent source can retain its own terms. Check older libzmq releases and Eigen files
  under other terms separately. [libzmq LICENSE][zmq-license], [Mozilla MPL FAQ][mpl-faq], [Eigen terms][eigen-grant].
- **Mbed TLS** offers the Apache-2.0 option for permissive distribution. Record that choice and include the required
  notices. The GPL alternative carries its own distribution obligations. [Mbed TLS LICENSE][mbed-license].

### Permissive release build

The unmodified `ue-release` preset requires the overrides below for a permissive release. It leaves Backward, ZeroMQ,
FFTW and Highway `ON` and auto-detects ROHC and Eigen. The [documented native setup](dev-environment.md) runs
`docker/scripts/install_dependencies.sh build`, which installs `libfftw3-dev`. CMake therefore selects FFTW by default
when configuring `ocudu_dft` on that host. [UE presets][presets], [root CMake][root-cmake],
[dependency script][install-dependencies], [DFT CMake][dft-cmake].

Apply the overrides in a fresh build directory. The preset disables Sidekiq, DIFI, DPDK, CUDA, MKL, ArmPL, FFTZ, the TRX
driver and plug-ins. Highway stays enabled under its permissive `Apache-2.0 OR BSD-3-Clause` grant.
[Highway LICENSE][highway-license].

```sh
cmake --preset ue-release -B build-ue-dist \
  -DBUILD_TESTING=OFF -DENABLE_UHD=OFF -DENABLE_ZEROMQ=OFF \
  -DENABLE_FFTW=OFF -DENABLE_BACKWARD=OFF -DENABLE_LIBNUMA=OFF \
  -DCMAKE_DISABLE_FIND_PACKAGE_ROHC=ON -DCMAKE_DISABLE_FIND_PACKAGE_Eigen3=ON
cmake --build build-ue-dist --target oue
```

`CMAKE_DISABLE_FIND_PACKAGE_ROHC` is CMake's standard override for the non-required ROHC lookup. A build environment
without the ROHC development package also avoids that dependency. [CMake package-discovery override][disable-package].

Keep `DISABLE_MBEDTLS=OFF` for UE L2 and use the Apache-2.0 grant. When packaging, inspect the final link command for
static archives and `readelf -d` output for shared dependencies. Check the transitive libraries and accompanying license
notices against the exact package versions before distributing. The [UE Dockerfile][ue-docker] installs development
dependencies for CI, including optional libraries, so package presence can differ from the intended release link graph.

### Lab and RF builds

Reuse the release configuration in a separate build directory and set `ENABLE_UHD=ON` with `ENABLE_ZEROMQ=OFF` for
USRP tests, or `ENABLE_UHD=OFF` with `ENABLE_ZEROMQ=ON` for ZeroMQ tests. Install the corresponding development package
and build a radio consumer such as `radio_ssb`. The current `oue` stub has no radio link. Use `ENABLE_FFTW=ON` for
FFTW-based lab PHY builds with `fftw3f` installed and selected. Apply the terms above if distributing any of these
binaries. [Radio example targets][radio-examples].

[ueransim-license]: https://raw.githubusercontent.com/aligungr/UERANSIM/4f45e18f/LICENSE
[ueransim-readme]: https://github.com/aligungr/UERANSIM/blob/4f45e18f80b0684f7d6e29f1fea0f579e9243d68/README.md#license
[ueransim-old-license]: https://github.com/aligungr/UERANSIM/blob/v3.2.7/LICENSE
[srsran4g-license]: https://raw.githubusercontent.com/srsran/srsRAN_4G/cc8f48a7/LICENSE
[srsran4g-grant]: https://github.com/srsran/srsRAN_4G/blob/cc8f48a78464c4f1ac70201073279296caa827fd/lib/include/srsran/config.h#L2
[open5gs-license]: https://raw.githubusercontent.com/open5gs/open5gs/v2.7.6/LICENSE
[open5gs-grant]: https://github.com/open5gs/open5gs/blob/v2.7.6/lib/core/ogs-core.h#L6-L9
[open5gs-2.8-license]: https://raw.githubusercontent.com/open5gs/open5gs/v2.8.0/LICENSE
[open5gs-2.8-grant]: https://github.com/open5gs/open5gs/blob/v2.8.0/lib/core/ogs-core.h#L6-L9
[free5gc-license]: https://raw.githubusercontent.com/free5gc/free5gc/v4.3.0/LICENSE
[uhd-license]: https://raw.githubusercontent.com/EttusResearch/uhd/master/host/LICENSE
[uhd-faq]: https://kb.ettus.com/Licensing_FAQ
[gplv3-text]: https://www.gnu.org/licenses/gpl-3.0.txt
[zmq-license]: https://raw.githubusercontent.com/zeromq/libzmq/master/LICENSE
[zmq-release]: https://github.com/zeromq/libzmq/releases/tag/v4.3.5
[zmq-history]: https://zeromq.org/license/
[mbed-license]: https://raw.githubusercontent.com/Mbed-TLS/mbedtls/development/LICENSE
[openssl-license]: https://raw.githubusercontent.com/openssl/openssl/master/LICENSE.txt
[openssl-policy]: https://openssl-library.org/source/license/index.html
[ipsec-license]: https://raw.githubusercontent.com/intel/intel-ipsec-mb/main/LICENSE
[yaml-license]: https://raw.githubusercontent.com/jbeder/yaml-cpp/master/LICENSE
[fftw-license]: https://raw.githubusercontent.com/FFTW/fftw3/master/COPYING
[fftw-grant]: https://github.com/FFTW/fftw3/blob/master/kernel/alloc.c#L6-L13
[fftw-faq]: https://www.fftw.org/faq/section1.html#nonfree
[highway-license]: https://raw.githubusercontent.com/google/highway/master/LICENSE
[gtest-license]: https://raw.githubusercontent.com/google/googletest/main/LICENSE
[rohc-license]: https://raw.githubusercontent.com/didier-barvaux/rohc/master/COPYING
[rohc-grant]: https://github.com/didier-barvaux/rohc/blob/master/README.md#license
[libdw-license]: https://sourceware.org/git/?p=elfutils.git;a=blob_plain;f=COPYING-LGPLV3;hb=HEAD
[libdw-grant]: https://sourceware.org/git/?p=elfutils.git;a=blob_plain;f=libdw/libdw.h;hb=HEAD
[libbfd-license]: https://sourceware.org/git/?p=binutils-gdb.git;a=blob_plain;f=COPYING3;hb=HEAD
[libbfd-grant]: https://sourceware.org/git/?p=binutils-gdb.git;a=blob_plain;f=bfd/bfd-in.h;hb=HEAD
[libdwarf-license]: https://github.com/davea42/libdwarf-code/blob/main/src/lib/libdwarf/COPYING
[libdwarf-grant]: https://github.com/davea42/libdwarf-code/blob/main/src/lib/libdwarf/libdwarf.h#L9-L12
[libelf-grant]: https://sourceware.org/git/?p=elfutils.git;a=blob_plain;f=libelf/libelf.h;hb=HEAD
[numa-license]: https://raw.githubusercontent.com/numactl/numactl/master/LICENSE.LGPL2.1
[numa-grant]: https://github.com/numactl/numactl/blob/master/libnuma.c#L5-L8
[eigen-grant]: https://gitlab.com/libeigen/eigen/-/blob/3.4.0/COPYING.README
[nlohmann-license]: https://github.com/nlohmann/json/blob/v3.12.0/LICENSE.MIT
[mpl-faq]: https://www.mozilla.org/en-US/MPL/2.0/FAQ/
[disable-package]: https://cmake.org/cmake/help/latest/variable/CMAKE_DISABLE_FIND_PACKAGE_PackageName.html

[root-cmake]: ../../CMakeLists.txt
[lib-cmake]: ../../lib/CMakeLists.txt
[presets]: ../../CMakePresets.json
[app]: ../../apps/ue/CMakeLists.txt
[l2-base]: ../../lib/ue/CMakeLists.txt
[ue-docker]: ../../docker/ue/Dockerfile
[install-dependencies]: ../../docker/scripts/install_dependencies.sh
[find-uhd]: ../../cmake/modules/FindUHD.cmake
[find-zmq]: ../../cmake/modules/FindZeroMQ.cmake
[find-mbed]: ../../cmake/modules/FindMbedTLS.cmake
[find-openssl]: ../../cmake/modules/FindOpenSSLWithDTLS.cmake
[find-ipsec]: ../../cmake/modules/FindIPSecMB.cmake
[find-yaml]: ../../cmake/modules/FindYAMLCPP.cmake
[find-fftw]: ../../cmake/modules/FindFFTW3F.cmake
[find-hwy]: ../../cmake/modules/FindHWY.cmake
[find-rohc]: ../../cmake/modules/FindROHC.cmake
[find-numa]: ../../cmake/modules/FindNUMA.cmake
[radio]: ../../lib/radio/CMakeLists.txt
[radio-uhd]: ../../lib/radio/uhd/CMakeLists.txt
[radio-zmq]: ../../lib/radio/zmq/CMakeLists.txt
[radio-examples]: ../../apps/examples/phy/CMakeLists.txt
[security]: ../../lib/security/CMakeLists.txt
[gateway]: ../../lib/gateways/CMakeLists.txt
[support]: ../../lib/support/CMakeLists.txt
[logging]: ../../lib/ocudulog/CMakeLists.txt
[dft-cmake]: ../../lib/phy/generic_functions/CMakeLists.txt
[dft-factory]: ../../lib/phy/generic_functions/generic_functions_factories.cpp
[signal-processors]: ../../lib/phy/upper/signal_processors/CMakeLists.txt
[ue-tests]: ../../tests/unittests/ue/CMakeLists.txt
[test-main]: ../../tests/test_doubles/utils/CMakeLists.txt
[pdcp]: ../../lib/pdcp/CMakeLists.txt
[rohc]: ../../lib/rohc/CMakeLists.txt
[rohc-adapter]: ../../lib/rohc/rohc_lib/CMakeLists.txt
[fmt-version]: ../../external/fmt/include/fmt/base.h
[fmt-cmake]: ../../external/fmt/CMakeLists.txt
[fmt-license]: ../../external/fmt/include/fmt/LICENSE
[backward-finder]: ../../cmake/modules/FindBackward.cmake
[backward-license]: ../../external/Backward/backward.hpp
[backward-reuse]: ../../external/Backward/REUSE.toml
[backtrace]: ../../lib/support/backtrace.cpp
[uweb-cmake]: ../../external/uWebSockets/CMakeLists.txt
[remote-control]: ../../apps/services/remote_control/CMakeLists.txt
