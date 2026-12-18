#!/bin/sh
# YumiBoard: start here.
#
#   ./start.sh            menu
#   ./start.sh desktop    keyboard preview + settings app on this PC
#   ./start.sh preview    only the keyboard preview (mouse = finger)
#   ./start.sh settings   only the settings app
#   ./start.sh maliit     real maliit-server on this PC; the settings app's text fields use the keyboard
#   ./start.sh vm         Ubuntu Touch 24.04 virtual machine (downloads the image the first time)
#   ./start.sh phone      build the phone version (build/phone/*.click, arm64, Ubuntu Touch 24.04)
#   ./start.sh install    build it and install it on the phone connected by USB (adb)
#   ./start.sh test       build and run all tests (incl. the maliit end-to-end test)
#   ./start.sh build      build only
#
# Everything is built and run inside the "yumiboard-dev" Ubuntu 24.04
# container (podman), so nothing but podman (and QEMU for the VM) is needed
# on the host. Desktop settings persist in build/desktop/.
set -eu
cd "$(dirname "$0")"
ROOT=$(pwd)

# From a flatpak sandbox (e.g. VS Code's terminal), run on the host instead.
if [ -f /.flatpak-info ] && command -v flatpak-spawn >/dev/null 2>&1; then
    exec flatpak-spawn --host "$ROOT/start.sh" "$@"
fi

IMAGE=yumiboard-dev

say() { printf '\033[1m==> %s\033[0m\n' "$*"; }
die() { printf '\033[31merror:\033[0m %s\n' "$*" >&2; exit 1; }

ensure_image() {
    command -v podman >/dev/null 2>&1 || die "podman is required (sudo dnf install podman)"
    if ! podman image exists "$IMAGE"; then
        say "Building the development container (first time only, a few minutes)"
        podman build -t "$IMAGE" tools/devcontainer
    fi
}

build() {
    ensure_image
    say "Building"
    podman run --rm -v "$ROOT:/src:z" "$IMAGE" sh -c '
        mkdir -p /src/build && cd /src/build &&
        { [ -f build.ninja ] || cmake -G Ninja -DYUMIBOARD_BUILD_APP=ON .. >/dev/null; } &&
        { ninja > /tmp/ninja.log 2>&1 || { cat /tmp/ninja.log; exit 1; }; }' || die "build failed"
}

run_tests() {
    build
    say "Unit tests"
    podman run --rm -v "$ROOT:/src:z" "$IMAGE" sh -c 'cd /src/build && ctest --output-on-failure'
    say "End-to-end test through maliit-server"
    podman run --rm --init -v "$ROOT:/src:z" "$IMAGE" \
        xvfb-run -a -s "-screen 0 1280x1024x24" dbus-launch --exit-with-session sh /src/tools/maliit-e2e/run.sh
}

phone_build() {
    command -v podman >/dev/null 2>&1 || die "podman is required (sudo dnf install podman)"
    if ! podman image exists yumiboard-phone; then
        say "Building the phone cross-compiler container (first time only, downloads ~2 GB)"
        podman build -t yumiboard-phone tools/phone
    fi
    say "Building the phone version (arm64)"
    podman run --rm -v "$ROOT:/src:z" yumiboard-phone sh /src/tools/phone/build-click.sh || die "phone build failed"
}

phone_install() {
    phone_build
    CLICK=$(ls build/phone/*.click)
    command -v adb >/dev/null 2>&1 || die "adb is required (sudo dnf install android-tools)"
    [ "$(adb get-state 2>/dev/null)" = device ] || die "no phone found. On the phone: System Settings > About > Developer mode on, connect USB, accept the prompt. Check with: adb devices"
    NAME=$(basename "$CLICK")
    say "Installing $NAME on the phone"
    adb push "$CLICK" /home/phablet/Downloads/ >/dev/null
    # Ubuntu Touch 24.04 installs through the click D-Bus service (what OpenStore
    # uses); older releases have pkcon.
    adb shell "gdbus call --system --dest com.lomiri.click --object-path /com/lomiri/click \
                 --method com.lomiri.click.Install /home/phablet/Downloads/$NAME >/dev/null 2>&1 \
               || pkcon install-local --allow-untrusted /home/phablet/Downloads/$NAME"
    sleep 2
    adb shell "rm -f /home/phablet/Downloads/$NAME"
    VERSION=$(echo "$NAME" | cut -d_ -f2)
    adb shell "click list" | grep -q "^yumiboard[.].*[[:space:]]$VERSION" \
        || die "the phone did not install $NAME (check: adb shell click list)"
    say "Done. On the phone open YumiBoard > Setup: Install, then Activate."
}

desktop() {
    [ -n "${DISPLAY:-}" ] || die "no graphical session (DISPLAY is not set)"
    build
    say "Starting ($1). Close the window(s) to stop."
    sh tools/desktop/run.sh "$1"
}

vm() {
    if [ ! -f build/vm/hdd.raw ]; then
        if pgrep -f "ubuntu-touch-pdk-img" >/dev/null 2>&1; then
            die "the Ubuntu Touch image is still downloading; try again when it has finished"
        fi
        say "Downloading Ubuntu Touch 24.04 (about 3.7 GB, resumes if interrupted)"
        sh tools/emulator/ut-vm.sh pull
    fi
    command -v qemu-system-x86_64 >/dev/null 2>&1 || die "QEMU is not installed:
  sudo dnf install qemu-kvm qemu-ui-gtk qemu-ui-opengl qemu-device-display-virtio-gpu-gl qemu-device-display-virtio-gpu-pci-gl"
    say "Booting Ubuntu Touch. Close the QEMU window to shut it down."
    sh tools/emulator/ut-vm.sh run
}

menu() {
    cat <<'EOF'

  YumiBoard

  1) Keyboard preview + settings app (this PC)
  2) Keyboard preview only
  3) Settings app only
  4) Real maliit-server on this PC (type in the settings app)
  5) Ubuntu Touch virtual machine
  6) Build the phone version
  7) Build and install on the phone (USB/adb)
  8) Run all tests
  9) Build only
  q) Quit

EOF
    printf 'Choose: '
    read -r choice
    case "$choice" in
        1) set -- desktop ;; 2) set -- preview ;; 3) set -- settings ;; 4) set -- maliit ;;
        5) set -- vm ;; 6) set -- phone ;; 7) set -- install ;; 8) set -- test ;; 9) set -- build ;;
        *) exit 0 ;;
    esac
    main "$@"
}

main() {
    case "${1:-}" in
        desktop|both) desktop both ;;
        preview|settings|maliit) desktop "$1" ;;
        vm) vm ;;
        phone) phone_build ;;
        install) phone_install ;;
        test) run_tests ;;
        build) build ;;
        "") menu ;;
        -h|--help|help) sed -n '2,17p' "$0" | sed 's/^# \{0,1\}//' ;;
        *) die "unknown command '$1' (try ./start.sh help)" ;;
    esac
}

main "$@"
