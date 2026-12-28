#!/bin/sh
# Plays every format, skips, drops streams and opens each app on an emulated
# ESP32-S3, printing free memory as it goes.
# Needs Espressif's QEMU: https://github.com/espressif/qemu/releases (set QEMU=path/to/qemu-system-xtensa)
set -e
cd "$(dirname "$0")"
pio run
cp .pio/build/qemu/firmware.factory.bin /tmp/m5puter-flash.bin
truncate -s 8M /tmp/m5puter-flash.bin
timeout "${1:-110}" "${QEMU:-qemu-system-xtensa}" -nographic -machine esp32s3 -drive file=/tmp/m5puter-flash.bin,if=mtd,format=raw || true
