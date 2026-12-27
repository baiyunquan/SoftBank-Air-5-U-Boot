#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0
set -euo pipefail
for ((i = 0, n = $#; i < n; i++)); do
    path=$(realpath "$1")
    shift
    set -- "$@" "$path"
done
cd "$(dirname "$0")/.."
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
(cd bin && sha256sum -c SHA256SUMS)
cc -std=c11 -Wall -Werror tests/layout.c -o "$tmp/layout"
"$tmp/layout" bin/air5-uboot.bin "$@"
node --check u-boot-2016/failsafe/fsdata/main.js
python3 - <<'PY'
import gzip
import hashlib
from pathlib import Path
import re
import subprocess

raw = Path('bin/air5-uboot.mbn').read_bytes()
p = Path('bin/air5-uboot.bin').read_bytes()
assert len(p) == 655360 and p.startswith(raw)
assert p[-32:] == hashlib.sha256(p[:-32]).digest()
assert p[-32:] != hashlib.sha256(p[1:-32]).digest()
assert b'bootipq_usb\0' in raw
for route in ('ram', 'external', 'internal', 'check', 'backup', 'scan', 'ipq.itb', 'boot.bin', 'data.img',
              'restore', 'stock', 'appsbl.bin', 'update'):
    assert b'/air5/' + route.encode() + b'\0' in raw, route
assert b'/syslog/poll\0' in raw
for old in (b'/upload', b'/result', b'/webterm.html', b'/env.html', b'/art.html'):
    assert old + b'\0' not in raw, old
src = Path('u-boot-2016/failsafe/httpd-fsdata.c').read_text()
assets = re.findall(r'char data_(\w+)\[\] = \{(.*?)\};', src, re.S)
assert len(assets) == 4
for name, data in assets:
    body = re.sub(r'/\*.*?\*/', '', data)
    zipped = bytes(int(x.strip(), 0) for x in body.split(',')[:-1])
    assert zipped in raw
    plain = gzip.decompress(zipped)
    if name == 'main_js':
        subprocess.run(['node', '--check'], input=plain, check=True)
    if name == 'index_html':
        assert b'SoftBank Air 5' in plain and b'data-tab' in plain
    print(name, len(plain))
dt = Path('u-boot-2016/dtb_combined.bin.gz').read_bytes()
assert dt in raw and b'ipq807x-oppo_ckb01\0' in gzip.decompress(dt)
print('Embedded CKB01 DT, recovery routes, compressed assets and SHA-256 verified')
PY
