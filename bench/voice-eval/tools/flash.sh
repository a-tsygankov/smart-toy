#!/usr/bin/env bash
# Build and flash the voice-eval firmware plus models.
#   tools/flash.sh <port>             full flash: app, ASR model + LM, TTS model + phonemizer (see firmware/partitions.csv)
#   APP_ONLY=1 tools/flash.sh <port>  app + partition table only (models already on the board)
# Restore the factory firmware afterwards with tools/restore.sh.
set -euo pipefail
here="$(cd "$(dirname "$0")/.." && pwd)"
PORT=$1
. "${IDF_PATH:-$HOME/esp/esp-idf-v5.5.6}/export.sh" > /dev/null
cd "$here/firmware"
idf.py build > /dev/null
img="$here/build_images"; mkdir -p "$img"
python3 - "$here/models/oido_v2b.tnm" "$img/model.bin" 0x5B0000 "$here/models/oido_v2.tlm" "$img/lm.bin" 0x140000 <<'PY'
import struct, sys
for src, dst, cap in ((sys.argv[1], sys.argv[2], sys.argv[3]), (sys.argv[4], sys.argv[5], sys.argv[6])):
    b = open(src, "rb").read()
    img = struct.pack("<I", len(b)) + b"\0" * 12 + b
    assert len(img) <= int(cap, 16), f"{src}: {len(img)} > {cap}"
    open(dst, "wb").write(img)
PY
python3 - "$here/models/tvoca.bin" 0x4B0000 "$here/models/phonemizer_trim.bin" 0x260000 <<'PY'
import os, sys
for f, cap in zip(sys.argv[1::2], sys.argv[2::2]):
    assert os.path.getsize(f) <= int(cap, 16), f"{f}: {os.path.getsize(f)} > {cap}"
PY
ARGS=(0x0 build/bootloader/bootloader.bin 0x8000 build/partition_table/partition-table.bin 0x10000 build/voice_eval.bin)
[ -z "${APP_ONLY:-}" ] && ARGS+=(0x200000 "$img/model.bin" 0x7B0000 "$img/lm.bin" 0x8F0000 "$here/models/tvoca.bin" 0xDA0000 "$here/models/phonemizer_trim.bin")
# native USB: an RTS reset after flashing can land in download mode, so reboot through the watchdog
esptool.py --chip esp32s3 -p "$PORT" -b "${BAUD:-460800}" --before usb_reset --after watchdog_reset write_flash --flash_mode dio --flash_size 16MB --flash_freq 80m "${ARGS[@]}"
echo "flashed"
