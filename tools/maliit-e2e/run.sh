#!/bin/sh
# End-to-end test through a real maliit-server (Ubuntu 24.04, X11/Xvfb):
# the plugin is loaded from maliit's plugin directory, a Qt client using the
# Maliit input context gets focus, the keyboard is shown, then keys are tapped
# and a word is swiped. Passes when the client receives "Hello world".
#
# Run inside the dev container (as root, it writes to /usr/lib):
#   (--init: xvfb-run must not be PID 1)
#   flatpak-spawn --host podman run --rm --init -v $PWD:/src:z yumiboard-dev \
#       xvfb-run -a -s "-screen 0 1280x1024x24" dbus-launch --exit-with-session sh /src/tools/maliit-e2e/run.sh
#
# Key coordinates assume the default en_US layout, landscape 1280x1024 (no
# number row in landscape) and default settings (20 dp bottom padding). Screenshots go to build/shots/maliit_*.png.
set -u
SRC=${SRC:-/src}
PLUGIN=$SRC/build/src/plugin/libyumiboard-plugin.so
D=/usr/lib/$(dpkg-architecture -qDEB_HOST_MULTIARCH 2>/dev/null || echo x86_64-linux-gnu)/maliit/plugins
mkdir -p "$D" "$SRC/build/shots" ~/.config/maliit.org
ln -sf "$PLUGIN" "$D/libyumiboard-plugin.so"
printf '[maliit]\nonscreen\\enabled=libyumiboard-plugin.so:en_US\nonscreen\\active=libyumiboard-plugin.so:en_US\n' > ~/.config/maliit.org/server.conf

export YUMIBOARD_SHARE_DIR=$SRC/share/yumiboard
export YUMIBOARD_CONFIG_DIR=$(mktemp -d) YUMIBOARD_DATA_DIR=$(mktemp -d)
QT_LOGGING_RULES="yumiboard.*.debug=true" maliit-server > /tmp/maliit.log 2>&1 &
SERVER=$!
sleep 2
QT_IM_MODULE=Maliit qmlscene "$SRC/tools/maliit-e2e/client.qml" > /tmp/client.log 2>&1 &
CLIENT=$!
sleep 2
xdotool mousemove 400 60 click 1   # focus the text field
sleep 2

W=$(xwininfo -root -children | awk '/"YumiBoard"/{print $1}')
if [ -z "$W" ] || ! xwininfo -id "$W" | grep -q IsViewable; then
    echo "FAIL: keyboard window not shown"; cat /tmp/maliit.log; kill $CLIENT $SERVER; exit 1
fi
# No window manager here: do what a WM does for _NET_WM_STATE_ABOVE.
xdotool windowraise "$W"; sleep 0.3

tap() { xdotool mousemove "$1" "$2" mousedown 1; sleep 0.05; xdotool mouseup 1; sleep 0.25; }
swipe() {
    px=$1; py=$2; shift 2
    xdotool mousemove "$px" "$py" mousedown 1; sleep 0.03
    while [ $# -ge 2 ]; do
        nx=$1; ny=$2; shift 2
        i=1
        while [ $i -le 10 ]; do
            xdotool mousemove $((px + (nx - px) * i / 10)) $((py + (ny - py) * i / 10)); sleep 0.012
            i=$((i + 1))
        done
        px=$nx; py=$ny
    done
    xdotool mouseup 1; sleep 1
}
# h e l l o <space>, then swipe w-o-r-l-d
tap 767 674; tap 321 544; tap 1149 674; tap 1149 674; tap 1085 544; tap 700 935
swipe 194 544 1085 544 449 544 1149 674 385 674
import -window root "$SRC/build/shots/maliit_typed.png"
kill $CLIENT $SERVER 2>/dev/null

TEXT=$(grep "TEXT:" /tmp/client.log | tail -1 | sed 's/.*TEXT: //')
if [ "$TEXT" = "Hello world" ]; then
    echo "PASS: client received \"$TEXT\""
else
    echo "FAIL: client received \"$TEXT\""; cat /tmp/maliit.log; exit 1
fi
