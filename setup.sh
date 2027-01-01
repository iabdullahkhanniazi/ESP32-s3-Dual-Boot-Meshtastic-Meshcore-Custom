#!/bin/bash
# One-time setup for building from source (macOS or Linux). Needs git, python3 and arduino-cli.
# Downloads the exact versions this project was built with into a work folder (default: ~/esp32-mesh-build).
set -euo pipefail
export MESH_WORK="${MESH_WORK:-$HOME/esp32-mesh-build}"; mkdir -p "$MESH_WORK"; cd "$MESH_WORK"
get() { # folder url commit
  [ -d "$1/.git" ] || git init -q "$1"
  git -C "$1" fetch -q --depth 1 "$2" "$3" && git -C "$1" checkout -q FETCH_HEAD; echo "$1 ready"
}
get meshtastic https://github.com/meshtastic/firmware.git 54e0d8d0ab2ff56b3a9ce967e53f79e49af560fb
git -C meshtastic submodule update -q --init --depth 1
get meshcore https://github.com/meshcore-dev/MeshCore.git 0ec908371c9e3e6c9244edff323990cfcf794a88
get LovyanGFX https://github.com/lovyan03/LovyanGFX.git 4e689dba65135c2d91b180dc0a27a3cedebcfb5e
get lvgl https://github.com/lvgl/lvgl.git refs/tags/v9.3.0
[ -x venv/bin/pio ] || { python3 -m venv venv; venv/bin/pip install -q platformio==6.2.0 esptool; }
AC="${ARDUINO_CLI:-$(command -v arduino-cli || echo "/Applications/Arduino IDE.app/Contents/Resources/app/lib/backend/resources/arduino-cli")}"
[ -x "$AC" ] || { echo "Install arduino-cli first: https://arduino.github.io/arduino-cli"; exit 1; }
"$AC" core list | grep -q "esp32:esp32 *3.3.12" || "$AC" core install esp32:esp32@3.3.12 --additional-urls https://espressif.github.io/arduino-esp32/package_esp32_index.json
echo "Setup finished in $MESH_WORK"
