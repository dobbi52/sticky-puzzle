#!/bin/sh
# 펌웨어를 빌드해서 웹 설치 페이지(install/firmware)에 넣습니다.
# 새 버전을 올릴 때: config.h의 FIRMWARE_VERSION_WEB과 install/manifest.json의 version을 같이 올리세요.
# 필요: arduino-cli, esp32 코어 3.x, Seeed_GFX2 라이브러리
set -e
ROOT=$(cd "$(dirname "$0")/.." && pwd)
OUT=${BUILD_DIR:-/tmp/sticky-build}
arduino-cli compile -b esp32:esp32:XIAO_ESP32S3 "$ROOT/firmware/StickyPuzzle" --build-path "$OUT"
cp "$OUT/StickyPuzzle.ino.bootloader.bin" "$ROOT/install/firmware/bootloader.bin"
cp "$OUT/StickyPuzzle.ino.partitions.bin" "$ROOT/install/firmware/partitions.bin"
cp "$OUT/boot_app0.bin"                   "$ROOT/install/firmware/boot_app0.bin"
cp "$OUT/StickyPuzzle.ino.bin"            "$ROOT/install/firmware/sticky-puzzle.bin"
echo "install/firmware 갱신 완료"
