#!/bin/bash
# SPDX-License-Identifier: GPL-3.0-only. Copyright (C) 2026 Arcane Lantern <https://github.com/ArcaneLantern>
# Build the ZV-E10 kit-1 helper libraries (zvog.c, one per level) and print their SHA-256.
#   bash build_zvog.sh            -> libJit_zvog_{dump,test1,test2,test3,test4,putback}.so
# Based on Arcane Lantern's build_m3og.sh (A7 III kit); ZV-E10: other file names and levels, the same flags.
# Target: 32-bit ARM (ARMv7-A, Cortex-A5 class, ARM state, soft-float calls, no unaligned access), as a shared object with
# no imports and no libc. Needs zig (python -m ziglang, pinned 0.13.0).
# NO FP OR SIMD INSTRUCTIONS: the camera's own code (CXD90045, the A7 III's chip) is built without NEON; plain
# -mcpu=cortex_a5 lets clang turn the copy loops into NEON. "-neon-vfp2-vfp3-vfp4" removes every FP/SIMD instruction
# (emu_zvog.py checks the built files for any).
# -Os for the read-only dump library, -O1 -fno-inline-functions for the libraries that write (as on the A7 III).
# Each library must fit one upload packet of 65,520 bytes.
set -e
H="$(cd "$(dirname "$0")" && pwd)"
if [ -n "${ZIG_PYTHON:-}" ]; then PY="$ZIG_PYTHON"
elif [ -x "$H/../../../../../../a7iv_map/work/venv_zig/Scripts/python.exe" ]; then PY="$H/../../../../../../a7iv_map/work/venv_zig/Scripts/python.exe"
else PY="python3"; fi
cd "$H"
LIBS=""
for pair in 1:dump 11:test1 12:test2 13:test3 14:test4 31:putback; do
  L="${pair%%:*}"; N="${pair##*:}"
  if [ "$L" = 1 ]; then OPT=-Os; else OPT="-O1 -fno-inline-functions"; fi
  "$PY" -m ziglang cc -target arm-linux-gnueabi -mcpu=cortex_a5-neon-vfp2-vfp3-vfp4 -marm -mno-unaligned-access \
    -std=gnu11 $OPT -Wall -Wextra -Werror -fPIC -shared -nostdlib -ffreestanding -fno-builtin -fno-stack-protector \
    -fno-asynchronous-unwind-tables -fno-unwind-tables -fvisibility=hidden -fomit-frame-pointer -fno-ident \
    -Wl,-soname,libJit.so -Wl,--no-undefined -Wl,-z,now -Wl,--build-id=none -Wl,-z,max-page-size=4096 -g0 -s \
    -DLEVEL=$L zvog.c -o "libJit_zvog_$N.so"
  LIBS="$LIBS libJit_zvog_$N.so"
done
for f in $LIBS; do
  if command -v sha256sum >/dev/null 2>&1; then s=$(sha256sum "$f" | cut -d' ' -f1); else s=$(shasum -a 256 "$f" | cut -d' ' -f1); fi
  echo "$s $(wc -c < "$f" | tr -d ' ') $f"
done
