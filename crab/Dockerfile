# The toolchain that builds the crab. Used by crab/build.py; about 5 GB.
FROM ubuntu:24.04
SHELL ["/bin/bash","-euo","pipefail","-c"]
RUN apt-get update && DEBIAN_FRONTEND=noninteractive apt-get install -y --no-install-recommends \
  git cmake ninja-build gperf device-tree-compiler wget ca-certificates xz-utils file make \
  gcc g++ libc6-dev python3 python3-dev python3-venv libmagic1 openssl patch
RUN cd /opt && B=https://github.com/zephyrproject-rtos/sdk-ng/releases/download/v0.17.4 \
 && F=zephyr-sdk-0.17.4_linux-x86_64_minimal.tar.xz \
 && wget -q $B/$F $B/sha256.sum && grep " $F\$" sha256.sum | sha256sum -c - \
 && tar xf $F && rm $F && cd zephyr-sdk-0.17.4 && ./setup.sh -t xtensa-espressif_esp32_zephyr-elf -c
ENV WS=/root/zephyrproject
RUN python3 -m venv $WS/.venv && . $WS/.venv/bin/activate && pip install -q west \
 && west init -m https://github.com/zephyrproject-rtos/zephyr --mr v4.3.1 --clone-opt=--depth=1 $WS \
 && cd $WS && west update --narrow -o=--depth=1 hal_espressif lvgl mbedtls mcuboot zcbor cmsis cmsis_6 \
 && west zephyr-export
RUN git clone https://github.com/KfirLevy258/Blink /root/blink && cd /root/blink \
 && git checkout -q 50d6e41651097b555226e94a1e15790817054c2c
RUN . $WS/.venv/bin/activate && cd $WS && pip install -q -r zephyr/scripts/requirements-base.txt \
 && pip install -q -r bootloader/mcuboot/scripts/requirements.txt \
 && pip install -q -c /root/blink/pc/requirements.txt esptool bitstring pyserial numpy pillow \
 && west blobs fetch hal_espressif --auto-accept
RUN cd $WS/bootloader/mcuboot && git apply -v /root/blink/tools/patches/mcuboot-copy-buffer-and-fill-flush.patch \
 && cd $WS/zephyr && git apply -v /root/blink/tools/patches/zephyr-esp32-mcuboot-encrypted-erase-refill.patch
