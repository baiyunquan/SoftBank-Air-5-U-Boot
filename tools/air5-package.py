#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0
"""Keep the Qualcomm ELF intact and identify our APPSBL in erased padding."""
import hashlib
from pathlib import Path
import sys

SIZE = 640 * 1024
TAG = b"CKB01-APPSBL-v1\0"


def package(raw):
    if not (52 <= len(raw) <= SIZE - 48):
        raise ValueError("APPSBL size outside CKB01 partition budget")
    if (raw[:7] != b"\x7fELF\x01\x01\x01" or raw[16:20] != b"\x03\0\x28\0"
            or int.from_bytes(raw[24:28], "little") != 0x4a900000):
        raise ValueError("unexpected ARM ELF header or IPQ807x entry point")
    body = raw.ljust(SIZE - 48, b"\xff") + TAG
    return body + hashlib.sha256(body).digest()


if __name__ == "__main__":
    src, dest = map(Path, sys.argv[1:])
    image = package(src.read_bytes())
    dest.write_bytes(image)
    print(f"CKB01 APPSBL: {src.stat().st_size} bytes; packaged: {len(image)}")
