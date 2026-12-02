#!/usr/bin/env bash
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
DIR="$ROOT/sysmodule/overlay"
SDK_LIBTESLA="f766e9b607a05e9756843cbd62b3bfb98be1646c"
mkdir -p "$DIR/vendor" "$DIR/include" "$DIR/source"
if [[ ! -d "$DIR/vendor/libtesla/.git" ]]; then
  git clone https://github.com/WerWolv/libtesla.git "$DIR/vendor/libtesla"
fi
git -C "$DIR/vendor/libtesla" fetch --depth=1 origin "$SDK_LIBTESLA"
git -C "$DIR/vendor/libtesla" checkout --force --detach "$SDK_LIBTESLA"
test "$(git -C "$DIR/vendor/libtesla" rev-parse HEAD)" = "$SDK_LIBTESLA"
cp "$ROOT/sysmodule/core/gyro_config.h" "$DIR/include/gyro_config.h"
cp "$ROOT/sysmodule/core/gyro_config.c" "$DIR/source/gyro_config.c"
make -C "$DIR" -j2
test -s "$DIR/GyroStick.ovl"
mkdir -p "$ROOT/sysmodule/hid_mitm/out/package/switch/.overlays"
cp "$DIR/GyroStick.ovl" "$ROOT/sysmodule/hid_mitm/out/package/switch/.overlays/GyroStick.ovl"
mkdir -p "$ROOT/sysmodule/hid_mitm/out/package/source/overlay"
cp -a "$DIR/source" "$DIR/include" "$DIR/Makefile"   "$ROOT/sysmodule/hid_mitm/out/package/source/overlay/"
mkdir -p "$ROOT/sysmodule/hid_mitm/out/package/source/libtesla"
cp -a "$DIR/vendor/libtesla/include" "$DIR/vendor/libtesla/LICENSE"   "$ROOT/sysmodule/hid_mitm/out/package/source/libtesla/"
echo "Built GyroStick.ovl; Tesla Menu + nx-ovlloader required on Switch."
