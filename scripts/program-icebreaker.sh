#!/bin/sh
# SPDX-License-Identifier: GPL-2.0-only
# Explicit opt-in only. Never invoked by make, tests, or dashboard startup.
set -eu
if { [ "$#" -ne 2 ] && [ "$#" -ne 3 ]; } || [ "$1" != '--confirm-replace' ]; then
 echo 'Usage: scripts/program-icebreaker.sh --confirm-replace BOARD_SERIAL [--dvi]' >&2
 echo 'This backs up the first 128 KiB and replaces the FPGA application in flash.' >&2
 exit 2
fi
case "$2" in ''|*[!a-zA-Z0-9_-]*) echo 'Invalid board serial' >&2; exit 2;; esac
cd "$(dirname "$0")/.."
IMAGE=build/fpga/gpupm.bin
if [ "$#" -eq 3 ]; then
 [ "$3" = '--dvi' ] || { echo 'Unknown image option' >&2; exit 2; }
 IMAGE=build/fpga/gpupm-dvi.bin
fi
test -f "$IMAGE" || { echo 'Run make fpga first' >&2; exit 1; }
SIZE=$(wc -c < "$IMAGE")
[ "$SIZE" -gt 0 ] && [ "$SIZE" -le 131072 ] || { echo 'Image exceeds backed-up flash range' >&2; exit 1; }
DEVICE="s:0x0403:0x6010:$2"
mkdir -p build/fpga/backups
BACKUP="build/fpga/backups/$2-$(date +%Y%m%d-%H%M%S)-$$.bin"
iceprog -d "$DEVICE" -R 128k "$BACKUP"
[ "$(wc -c < "$BACKUP")" -eq 131072 ] || { echo 'Incomplete backup; refusing to program' >&2; exit 1; }
echo "Backup: $BACKUP"
printf 'Restore command: iceprog -d %s %s\n' "$DEVICE" "$BACKUP"
iceprog -d "$DEVICE" "$IMAGE"
