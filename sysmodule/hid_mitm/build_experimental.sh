#!/usr/bin/env bash
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
OUT="$ROOT/sysmodule/hid_mitm/out"
UPSTREAM="$OUT/upstream"
PIN="4ebc2d8338565ef8a72de9c606e9ac280ba2ace4"
mkdir -p "$OUT"
if [[ ! -d "$UPSTREAM/.git" ]]; then
  git clone https://github.com/Pianist13r/console-gyro-bridge.git "$UPSTREAM"
fi
git -C "$UPSTREAM" fetch --depth=1 origin "$PIN"
git -C "$UPSTREAM" checkout --force --detach "$PIN"
test "$(git -C "$UPSTREAM" rev-parse HEAD)" = "$PIN"
python3 "$ROOT/sysmodule/hid_mitm/patch_upstream.py" "$UPSTREAM"
bash "$UPSTREAM/build.sh"
test -s "$UPSTREAM/build/exefs.nsp"
mkdir -p "$OUT/package/atmosphere/contents/4200000047595354"
cp "$UPSTREAM/build/exefs.nsp" "$OUT/package/atmosphere/contents/4200000047595354/exefs.nsp"
# One-folder installation: boot2.flag is packaged with the module.
mkdir -p "$OUT/package/atmosphere/contents/4200000047595354/flags"
: > "$OUT/package/atmosphere/contents/4200000047595354/flags/boot2.flag"
mkdir -p "$OUT/package/source"
cp -a "$UPSTREAM/source" "$UPSTREAM/bridge.json" "$UPSTREAM/build.sh" \
  "$UPSTREAM/LICENSE" "$UPSTREAM/UPSTREAM.md" "$OUT/package/source/"
cp "$ROOT/sysmodule/hid_mitm/LICENSE" "$OUT/package/LICENSE"
cp "$ROOT/sysmodule/hid_mitm/README.md" "$OUT/package/README-EXPERIMENTAL.md"
printf "Program ID: 4200000047595354\nPin: %s\nboot2.flag included; v0.15 precision trace, linear soft noise gate, slow reversal, report capture and HID publication logging\n" "$PIN" \
  > "$OUT/package/BUILD-INFO.txt"
sha256sum "$OUT/package/atmosphere/contents/4200000047595354/exefs.nsp"
