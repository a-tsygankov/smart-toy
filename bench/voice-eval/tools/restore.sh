#!/usr/bin/env bash
# Restore the full 16 MB flash image taken before this evaluation (secure boot and flash encryption are off).
#   tools/restore.sh <port> [image]
set -euo pipefail
PORT=$1
IMG=${2:-$HOME/esp-backups/waveshare-amoled175-a4cb8fd64b00/full_flash_16MB.bin}
echo "8f0249a2d7d093c6d977a740d35680b764ad0e2833c1b341ea68eb3af5e7b698  $IMG" | shasum -a 256 -c -
. "${IDF_PATH:-$HOME/esp/esp-idf-v5.5.6}/export.sh" > /dev/null
esptool.py --chip esp32s3 -p "$PORT" -b "${BAUD:-460800}" write_flash 0x0 "$IMG"
