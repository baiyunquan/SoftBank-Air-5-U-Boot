#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0
# Offline only. Never write either input.
set -euo pipefail
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
cc -std=c11 -Wall -Werror "$(dirname "$0")/stock.c" -o "$tmp/stock"
"$tmp/stock" "$1" "$2" "$tmp/updated.img"
fsck.fat -n "$tmp/updated.img"
mcopy -i "$tmp/updated.img" ::/uImage-initramfs.itb "$tmp/extracted.itb"
cmp "$2" "$tmp/extracted.itb"
