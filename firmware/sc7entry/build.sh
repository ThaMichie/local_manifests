#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-only
# Builds the Tegra210 SC7 entry code for the BPMP, tegra_sc7_entry.fw (see README.md).
#
# Usage: build.sh [OUTPUT]     (default: tegra_sc7_entry.fw.new next to this script)
# Needs: gcc-arm-none-eabi.
set -euo pipefail
HERE=$(cd "$(dirname "$0")" && pwd)
OUT=${1:-$HERE/tegra_sc7_entry.fw.new}
TMP=$(mktemp -d)
trap 'rm -rf "$TMP"' EXIT

# ARM7TDMI, ARM state only; variables must live in .data (the kernel only copies
# the image), and nothing may come from libgcc or libc.
arm-none-eabi-gcc -marm -march=armv4t -mno-unaligned-access -Os -Wall -Wextra -Werror \
  -ffreestanding -nostdlib -static -fno-zero-initialized-in-bss -fno-builtin \
  -Wl,--build-id=none -T "$HERE/sc7entry.ld" \
  -o "$TMP/sc7entry.elf" "$HERE/start.S" "$HERE/sc7entry.c"
arm-none-eabi-objcopy -O binary "$TMP/sc7entry.elf" "$TMP/sc7entry.bin"

# the header the kernel checks: two branches, then the magic
[ "$(dd if="$TMP/sc7entry.bin" bs=1 skip=8 count=4 2>/dev/null)" = ESC7 ] || {
  echo "!! bad image header" >&2; exit 1; }
if arm-none-eabi-nm -u "$TMP/sc7entry.elf" | grep -q .; then
  echo "!! undefined symbols:" >&2; arm-none-eabi-nm -u "$TMP/sc7entry.elf" >&2; exit 1
fi

mkdir -p "$(dirname "$OUT")"
cp "$TMP/sc7entry.bin" "$OUT"
echo "$OUT: $(stat -c %s "$OUT") bytes, sha256 $(sha256sum "$OUT" | cut -d' ' -f1)"
