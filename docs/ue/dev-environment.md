# UE development environment

Use Ubuntu 22.04 LTS or 24.04 LTS on an x86-64 machine that supports `x86-64-v3`, the instruction set selected by the UE
presets. The [UE development image](../../docker/ue/README.md) provides an Ubuntu 24.04 toolchain on either host. Run
the commands below from the repository root unless indicated otherwise.

## Install native build dependencies

```sh
sudo bash docker/scripts/install_dependencies.sh build
sudo apt-get update
sudo apt-get install -y ninja-build ccache libzmq3-dev
cmake --version
```

The [dependency script](../../docker/scripts/install_dependencies.sh) installs the C/C++ toolchain and the OCUDU build
libraries, including Mbed TLS, SCTP, FFTW, yaml-cpp and GoogleTest. `libzmq3-dev` enables the ZeroMQ radio.

The UE presets require CMake 3.25 or newer. Ubuntu 24.04 ships CMake 3.28. On Ubuntu 22.04, install a newer CMake in a
virtual environment and activate it in each shell used for builds.

```sh
sudo apt-get install -y python3-venv
python3 -m venv "$HOME/.venvs/ocudu-cmake"
. "$HOME/.venvs/ocudu-cmake/bin/activate"
python -m pip install 'cmake==3.28.4'
```

## Build the UE and gNB

```sh
cmake --preset ue-asan
cmake --build --preset ue-asan
ctest --preset ue-asan
```

Use `ue-tsan`, `ue-gcov` or `ue-release` in the same three commands to switch to ThreadSanitizer, GCC coverage or
Release. Each preset builds `ue_all` and runs tests labelled `ue` from its own `build-<preset>` directory. See
[CMakePresets.json](../../CMakePresets.json) and [testing.md](testing.md) for compiler requirements and other presets.

Build the gNB separately with ZeroMQ enabled and hardware radio backends disabled.

```sh
cmake -S . -B build-ue-gnb -G Ninja -DCMAKE_BUILD_TYPE=Release \
  -DENABLE_UE=OFF -DBUILD_TESTING=OFF -DENABLE_ZEROMQ=ON \
  -DENABLE_UHD=OFF -DENABLE_SIDEKIQ=OFF -DENABLE_DIFI=OFF \
  -DENABLE_MKL=OFF -DENABLE_ARMPL=OFF -DENABLE_FFTZ=OFF
cmake --build build-ue-gnb --target gnb
```

Check that CMake finds ZeroMQ. The resulting executable is `build-ue-gnb/apps/gnb/gnb`.

## Start Open5GS and provision the subscriber

Run Open5GS with Docker Engine on Linux. The host kernel needs SCTP for NGAP and TUN for the UPF. If supplied as
modules, load them with `sudo modprobe sctp` and `sudo modprobe tun`. Check that `/dev/net/tun` is available.

The [Compose file](../../docker/docker-compose.yml) defines the `5gc` service. The commands below run the same
[Open5GS build target](../../docker/open5gs/Dockerfile), [environment file](../../docker/open5gs/open5gs.env) and
`5gc -c open5gs-5gc.yml` command on a dedicated bridge so a locally built gNB can reach the core from the Docker host.
The Open5GS container needs `--privileged` for its entrypoint to configure network interfaces, TUN and routing.

```sh
docker build --target open5gs --build-arg OPEN5GS_VERSION=v2.7.6 -t ocudu-open5gs:local docker/open5gs
docker network create --subnet 10.53.1.0/24 --gateway 10.53.1.1 ocudu-ue-lab
docker run -d --name ocudu-ue-open5gs --network ocudu-ue-lab --ip 10.53.1.2 \
  --env-file docker/open5gs/open5gs.env --env UE_IP_BASE=10.45.1 \
  --privileged ocudu-open5gs:local 5gc -c open5gs-5gc.yml
docker logs -f ocudu-ue-open5gs
```

The entrypoint provisions the [canonical test subscriber](test-subscriber.md) from `SUBSCRIBER_DB` before starting the
core. The `UE_IP_BASE` override puts the subscriber's fixed address in the UPF and SMF session subnet `10.45.1.0/24`
defined by the [Open5GS configuration template](../../docker/open5gs/open5gs-5gc.yml).

Wait for the AMF to listen on `10.53.1.2:38412` and for the UDR readiness check from Compose to exit successfully.

```sh
docker exec ocudu-ue-open5gs nc -z 127.0.0.20 7777
```

To restore the test profile, rerun the subscriber import with the container's environment.

```sh
docker exec ocudu-ue-open5gs sh -c \
  'python3 add_users.py --mongodb "$MONGODB_IP" --subscriber_data "$SUBSCRIBER_DB"'
```

## Run the gNB over ZeroMQ

Live gNB–Open5GS NG Setup has not yet been verified on an SCTP-capable Linux host. [Issue #19] stays open and
continues to gate [#89] until the live AMF `gNB-N2 accepted` and gNB `"NG Setup Procedure" finished successfully` log
lines are posted on #19.

Record the Open5GS tag used alongside the smoke logs for [issue #19]. `v2.7.6` is the Docker build default.
The [third-party license inventory](third-party.md) also covers `v2.8.0`.

[Issue #19]: https://github.com/FregataOrg/ocudu-ue/issues/19
[#89]: https://github.com/FregataOrg/ocudu-ue/issues/89

Start with the repository's [band 3 FDD cell configuration](../../configs/gnb_rf_b210_fdd_srsUE.yml). Its PLMN `00101`,
TAC `7` and slice SST `1` match the core. Apply a second file to select ZeroMQ and bind the gNB's N2 and N3 sockets to
the Docker bridge gateway at `10.53.1.1`. Use the inherited 23.04 MHz sample rate and keep both radio endpoints on the
local host.

```sh
gnb_config_dir=$(mktemp -d)
cat > "$gnb_config_dir/gnb-zmq.yml" <<'YAML'
cu_cp:
  amf:
    addrs: 10.53.1.2
    bind_addrs: 10.53.1.1
cu_up:
  ngu:
    socket:
      - bind_addr: 10.53.1.1
ru_sdr:
  device_driver: zmq
  device_args: tx_port=tcp://127.0.0.1:2000,rx_port=tcp://127.0.0.1:2001
  clock: default
  tx_gain: 0
  rx_gain: 0
log:
  filename: stdout
YAML
sudo ./build-ue-gnb/apps/gnb/gnb -c configs/gnb_rf_b210_fdd_srsUE.yml -c "$gnb_config_dir/gnb-zmq.yml"
```

Look for `gNB-N2 accepted` in `docker logs ocudu-ue-open5gs` to confirm that the AMF accepted the SCTP association. Then
confirm that the gNB logs `"NG Setup Procedure" finished successfully`, which indicates that it received a successful NG
Setup Response. The NG Setup check can run without a UE connected to the ZeroMQ radio.
[Open5GS connection guide](https://open5gs.org/open5gs/docs/guide/01-quickstart/#5-turn-on-your-enbgnb-and-ue)

For an optional behavioural comparison, run an external, separately built srsUE binary with its 5G SA configuration. Use
band 3, the cell's 23.04 MHz sample rate, the [test subscriber](test-subscriber.md) and the reverse ZeroMQ endpoints
(`tx_port=tcp://127.0.0.1:2001`, `rx_port=tcp://127.0.0.1:2000`). srsUE is AGPL-3.0 and remains external to this
repository.

Stop the gNB with `Ctrl+C`. Remove the test core and its network when the session is complete.

```sh
docker rm -f ocudu-ue-open5gs
docker network rm ocudu-ue-lab
```
