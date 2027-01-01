#!/bin/bash
# Build from source and put the results in firmware/. Run setup.sh once first.  Usage: build.sh [menu] [meshcore] [meshtastic]
set -euo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"; export MESH_WORK="${MESH_WORK:-$HOME/esp32-mesh-build}"
export PLATFORMIO_CORE_DIR="${PLATFORMIO_CORE_DIR:-$MESH_WORK/pio}"; PIO="$MESH_WORK/venv/bin/pio"; OUT="${OUT:-$HERE/firmware}"; mkdir -p "$OUT"
[ $# -gt 0 ] || set -- menu meshcore meshtastic
for part in "$@"; do case $part in
menu)
  AC="${ARDUINO_CLI:-$(command -v arduino-cli || echo "/Applications/Arduino IDE.app/Contents/Resources/app/lib/backend/resources/arduino-cli")}"; B="$MESH_WORK/menu-build"
  "$AC" compile --fqbn "esp32:esp32:esp32s3:PSRAM=disabled,FlashSize=16M,CDCOnBoot=default,PartitionScheme=app3M_fat9M_16MB" --library "$MESH_WORK/LovyanGFX" --build-path "$B" "$HERE/launcher"
  [ "$(wc -c < "$B/launcher.ino.bin")" -lt 1048576 ] || { echo "The menu is too large for its slot"; exit 1; }
  cp "$B/launcher.ino.bin" "$OUT/menu.bin"; cp "$B/launcher.ino.bootloader.bin" "$OUT/bootloader.bin"; cp "$B/launcher.ino.partitions.bin" "$OUT/partitions.bin";;
meshcore)
  cd "$MESH_WORK/meshcore"; V=variants/touch_dua; mkdir -p $V
  cp "$HERE"/meshcore-board/{partitions.csv,platformio.ini,lv_conf.h,*.h,*.cpp} $V/; cp "$HERE/meshcore-board/touch-dua.json" boards/
  cp "$HERE"/launcher/{FindScreen,Joystick,Arial10}.h $V/; python3 "$HERE/meshcore-board/patch.py"
  "$PIO" run -e touch_dua_companion_ble; cp .pio/build/touch_dua_companion_ble/firmware.bin "$OUT/meshcore.bin";;
meshtastic)
  cd "$MESH_WORK/meshtastic"; V=variants/esp32s3/diy/touch_dua; mkdir -p $V
  cp "$HERE"/meshtastic-board/{partitions.csv,platformio.ini,variant.h,variant.cpp} $V/; cp "$HERE/meshtastic-board/touch-dua.json" boards/
  cp "$HERE"/launcher/{FindScreen,Joystick}.h $V/
  "$PIO" pkg install -e touch-dua; python3 "$HERE/meshtastic-board/patch.py"
  "$PIO" run -e touch-dua -t buildprog
  cp "$(ls .pio/build/touch-dua/firmware-touch-dua-*.bin | grep -v factory | head -1)" "$OUT/meshtastic.bin";;
*) echo "Unknown part: $part"; exit 1;;
esac; done
python3 "$HERE/tools/merge.py" "$OUT"
(cd "$OUT" && { shasum -a 256 *.bin 2>/dev/null || sha256sum *.bin; } > SHA256SUMS); ls -l "$OUT"
