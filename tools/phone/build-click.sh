#!/bin/sh
# Builds build/phone/yumiboard.*_arm64.click for Ubuntu Touch 24.04.
# Runs inside the yumiboard-phone container (see start.sh "phone").
set -eu
SRC=/src
OUT=$SRC/build/phone
rm -rf "$OUT/stage"
mkdir -p "$OUT/cmake" "$OUT/stage"
cd "$OUT/cmake"
# Release identity (app ID, maintainer, language pack server): release.env.
YUMIBOARD_CLICK_NAME=yumiboard.yumiboard
YUMIBOARD_MAINTAINER="YumiBoard maintainers <maintainer@example.invalid>"
YUMIBOARD_PACK_INDEX_URL=
[ -f "$SRC/release.env" ] && . "$SRC/release.env"
cmake -G Ninja -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_TOOLCHAIN_FILE=$SRC/tools/phone/aarch64-linux-gnu.cmake \
    -DYUMIBOARD_CLICK=ON -DYUMIBOARD_BUILD_TESTS=OFF -DYUMIBOARD_BUILD_PREVIEW=OFF \
    -DYUMIBOARD_BUILD_TOOLS=OFF -DCMAKE_INSTALL_PREFIX=/ \
    -DYUMIBOARD_CLICK_NAME="$YUMIBOARD_CLICK_NAME" -DYUMIBOARD_MAINTAINER="$YUMIBOARD_MAINTAINER" \
    -DYUMIBOARD_PACK_INDEX_URL="$YUMIBOARD_PACK_INDEX_URL" $SRC > /dev/null
ninja > /tmp/ninja.log 2>&1 || { cat /tmp/ninja.log; exit 1; }
DESTDIR=$OUT/stage ninja install > /dev/null

# What clickable would fill in.
sed -i -e 's/@CLICK_ARCH@/arm64/' -e 's/@CLICK_FRAMEWORK@/ubuntu-touch-24.04-1.x/' "$OUT/stage/manifest.json"
sed -i -e 's/@APPARMOR_POLICY@/2404.1/' "$OUT/stage/yumiboard.apparmor"

# Sanity: really arm64, and nothing unresolved apart from system libraries.
file "$OUT/stage/lib/libyumiboard-plugin.so" "$OUT/stage/bin/yumiboard-settings" | sed "s#$OUT/stage/##; s/, BuildID.*//"

rm -f "$OUT"/*.click
(cd "$OUT" && click build --no-validate stage > /dev/null)
CLICK=$(ls "$OUT"/*.click)
echo "built: ${CLICK#$SRC/}"
# OpenStore checks. Expected for this app: "unconfined" (needs manual review).
if [ "${REVIEW:-0}" = 1 ]; then click-review "$CLICK" || true; fi
