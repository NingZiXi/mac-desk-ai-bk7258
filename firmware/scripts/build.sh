#!/usr/bin/env bash
# Build firmware/app (our port of Beken's xiaozhi project) in WSL and copy the images to firmware/out/.
# Usage (from Windows):  wsl -d Ubuntu -- bash /mnt/f/workspace/mac-desk-ai-bk7258/firmware/scripts/build.sh [clean]
#
# The sources live in this repo (firmware/app). They are mirrored into the xiaozhi solution tree in WSL
# (~/armino/smp_ai_xiaozhi/projects/mac) because building on the Linux file system is much faster
# than on /mnt/f, and the project expects the solution layout around it.
set -e

ARMINO=${ARMINO:-$HOME/armino}
FW=$(realpath "$(dirname "$0")/..")
SRC=$FW/app
PROJECT=$ARMINO/smp_ai_xiaozhi/projects/mac
OUT=$FW/out

. "$ARMINO/venv/bin/activate"
export SDK_DIR=$ARMINO/bk_avdk_smp
export PATH=/opt/gcc-arm-none-eabi-10.3-2021.10/bin:$PATH

mkdir -p "$PROJECT"
# --checksum: /mnt/f timestamps are not reliable enough to skip changed files
rsync -a --checksum --delete --exclude build/ "$SRC/" "$PROJECT/"

cd "$PROJECT"
[ "$1" = "clean" ] && make clean
if ! make bk7258 -j"$(nproc)" > "$ARMINO/build.log" 2>&1; then
    grep -E "error:|Error [0-9]|warning: .*(undefined|implicit)" "$ARMINO/build.log" | head -30
    echo "Build failed, full log: $ARMINO/build.log"
    exit 1
fi
grep -E "firmware:|ota binary:" "$ARMINO/build.log"

PKG=build/bk7258/$(basename "$PROJECT")/package
mkdir -p "$OUT"
cp "$PKG/all-app.bin" "$PKG/app_pack.rbl" "$OUT/"
cp ap/main/fs/bk_0x6f9000.bin "$OUT/"
ls -la "$OUT"
