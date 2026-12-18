#!/bin/sh
# Try YumiBoard on a Linux desktop (X11 or XWayland) using the
# yumiboard-dev container and the binaries in ./build.
#
#   tools/desktop/run.sh preview    keyboard + test text field (mouse = finger)
#   tools/desktop/run.sh settings   the settings app
#   tools/desktop/run.sh both       preview and settings app side by side
#   tools/desktop/run.sh maliit     real maliit-server; the settings app is the
#                                   client, so its text fields use the keyboard
#
# Settings, themes and downloaded packs persist in build/desktop/ and are
# shared by all modes, so changes in the settings app apply live.
# From inside a flatpak sandbox, prefix with: flatpak-spawn --host
set -eu
MODE=${1:-both}
ROOT=$(cd "$(dirname "$0")/../.." && pwd)
mkdir -p "$ROOT/build/desktop/config" "$ROOT/build/desktop/data/packs"

: "${DISPLAY:?no X display (DISPLAY is empty)}"
XAUTH=${XAUTHORITY:-$HOME/.Xauthority}

ENVS="-e DISPLAY=$DISPLAY -e XAUTHORITY=/tmp/xauth -e QT_QPA_PLATFORM=xcb
      -e YUMIBOARD_SHARE_DIR=/src/share/yumiboard
      -e YUMIBOARD_CONFIG_DIR=/src/build/desktop/config
      -e YUMIBOARD_DATA_DIR=/src/build/desktop/data"
DEV=""
[ -e /dev/dri ] && DEV="--device /dev/dri"

case "$MODE" in
    preview)  CMD='/src/build/tools/preview/yumiboard-preview' ;;
    settings) CMD='/src/build/app/yumiboard-settings' ;;
    both)     CMD='/src/build/tools/preview/yumiboard-preview & P=$!; /src/build/app/yumiboard-settings; kill $P 2>/dev/null; wait' ;;
    maliit)   CMD='set -e
        D=/usr/lib/$(dpkg-architecture -qDEB_HOST_MULTIARCH)/maliit/plugins; mkdir -p $D ~/.config/maliit.org
        ln -sf /src/build/src/plugin/libyumiboard-plugin.so $D/
        printf "[maliit]\nonscreen\\\\enabled=libyumiboard-plugin.so:en_US\nonscreen\\\\active=libyumiboard-plugin.so:en_US\n" > ~/.config/maliit.org/server.conf
        dbus-launch --exit-with-session sh -c "maliit-server & P=\$!; sleep 1; QT_IM_MODULE=Maliit /src/build/app/yumiboard-settings; kill \$P"' ;;
    *) echo "usage: $0 preview|settings|both|maliit" >&2; exit 2 ;;
esac

# label=disable: let the container use the host X socket under SELinux.
exec podman run --rm --init --security-opt label=disable $DEV \
    -v "$ROOT:/src" -v /tmp/.X11-unix:/tmp/.X11-unix -v "$XAUTH:/tmp/xauth:ro" \
    $ENVS yumiboard-dev sh -c "$CMD"
