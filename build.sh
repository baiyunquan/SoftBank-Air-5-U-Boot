#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0
set -euo pipefail
cd "$(dirname "$0")"
root=$PWD
export STAGING_DIR="$root/staging_dir" ARCH=arm CROSS_COMPILE=arm-openwrt-linux-
export PATH="$STAGING_DIR/toolchain-arm_cortex-a7_gcc-5.2.0_musl-1.1.16_eabi/bin:$PATH"
export HOSTLDFLAGS="-L$STAGING_DIR/usr/lib -znow -zrelro -pie"
mkdir -p bin/headers
cp u-boot-2016/include/{libfdt.h,libfdt_env.h,fdt.h} bin/headers/
export CPATH="$root/bin/headers"
cd u-boot-2016
arm-openwrt-linux-gcc --version
make ipq807x_oppo_ckb01_defconfig
make -j1
arm-openwrt-linux-strip u-boot -o u-boot.strip
python3 -B tools/elftombn.py -f ./u-boot.strip -o ./u-boot.mbn -v 3 -p ipq807x
cp u-boot.mbn ../bin/air5-uboot.mbn
cp u-boot.map ../bin/
cd ..
python3 tools/air5-package.py bin/air5-uboot.mbn bin/air5-uboot.bin
(cd bin && sha256sum air5-uboot.{mbn,bin} > SHA256SUMS && cat SHA256SUMS)
