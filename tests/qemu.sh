#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0
# Run after build.sh, with an optional original FAT disk and external USB IMG.
set -euo pipefail
root=$(cd "$(dirname "$0")/.." && pwd)
export STAGING_DIR="$root/staging_dir"
export PATH="$STAGING_DIR/toolchain-arm_cortex-a7_gcc-5.2.0_musl-1.1.16_eabi/bin:$PATH"
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
stock=""
external=""
if [ "$#" = 2 ]; then
    stock=$(realpath "$1")
    external=$(realpath "$2")
elif [ "$#" != 0 ]; then
    exit 2
fi
cd "$root/u-boot-2016"
# Use the same includes/ABI as the target objects. Drop dependency and Kbuild arguments.
read -ra flags <<< "$(head -1 fs/fat/.fat.o.cmd | sed -E 's/^.*:= //;s/ -Wp,[^ ]+//;s/ -D.KBUILD.*//;s/ -c -o .*//')"
"${flags[@]}" -I. -c -o "$tmp/http.o" ../tests/http.c
arm-openwrt-linux-gcc -static -Wl,--gc-sections,--section-start=.body=0x4c000000 \
    -o "$tmp/http" "$tmp/http.o" lib/{ctype,strto}.o
qemu-arm-static "$tmp/http"
"${flags[@]}" -c -o "$tmp/backup.o" ../tests/backup.c
arm-openwrt-linux-gcc -static -Wl,--gc-sections,--section-start=.stage=0x44000000 \
    -o "$tmp/backup" "$tmp/backup.o" failsafe/modules/air5_backup.o lib/{sha256,ctype,strto}.o
if [ -n "${AIR5_LUN1:-}" ]; then
    qemu-arm-static "$tmp/backup" "$AIR5_LUN1" 3>"$tmp/backup.img" | tee "$tmp/result"
    cmp "$AIR5_LUN1" "$tmp/backup.img"
    expected=$(sha256sum "$tmp/backup.img" | cut -d' ' -f1)
else
    qemu-arm-static "$tmp/backup" | tee "$tmp/result"
    expected=$(python3 -c 'import hashlib; h=hashlib.sha256()
for i in range(70): h.update(bytes([i]) * 2097152)
print(h.hexdigest())')
fi
grep -Fx "backup_sha=$expected" "$tmp/result"
[ -n "$stock" ] || exit 0
"${flags[@]}" -c -o "$tmp/probe.o" ../tests/probe.c
arm-openwrt-linux-gcc -static -Wl,--gc-sections,--section-start=.stage=0x44000000 \
    -o "$tmp/probe" "$tmp/probe.o" disk/part{,_dos,_efi}.o fs/fat/fat.o \
    lib/{ctype,strto,uuid,crc32,sha1,sha256,md5}.o failsafe/modules/air5_usb.o \
    common/{image-fit,image}.o lib/libfdt/built-in.o
qemu-arm-static "$tmp/probe" "$stock" 0:0 uImage-initramfs.itb 3>"$tmp/stock.itb"
qemu-arm-static "$tmp/probe" "$external" 0:1 uImage-initramfs.itb 3>"$tmp/ext.itb"
sha256sum "$tmp/"*.itb
../tests/stock.sh "$stock" "$tmp/ext.itb"
