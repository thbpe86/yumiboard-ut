#!/bin/sh
# Ubuntu Touch 24.04 in a QEMU/KVM virtual machine, using the UBports PDK
# images (https://github.com/ubports/ubports-pdk), for testing the keyboard
# on real Lomiri without a phone.
#
#   tools/emulator/ut-vm.sh pull     download + unpack the newest 24.04 image (~3.7 GB download)
#   tools/emulator/ut-vm.sh run      boot it (QEMU window; virgl graphics)
#   tools/emulator/ut-vm.sh ssh      shell in the running VM (forwarded to localhost:2222)
#
# Requires (Fedora):
#   sudo dnf install qemu-kvm qemu-ui-gtk qemu-ui-opengl \
#       qemu-device-display-virtio-gpu-gl qemu-device-display-virtio-gpu-pci-gl
#
# Environment: UT_RELEASE (default 24.04-2.x), UT_VM_DIR (default build/vm),
# UT_VM_MEM in GB (default 6), UT_VM_CPUS (default 4).
# The image keeps its changes until the next "pull".
set -eu
ROOT=$(cd "$(dirname "$0")/../.." && pwd)
RELEASE=${UT_RELEASE:-24.04-2.x}
DIR=${UT_VM_DIR:-$ROOT/build/vm}
IMG=$DIR/hdd.raw
URL="https://ci.ubports.com/job/ubuntu-touch-rootfs/job/ubports%252F$RELEASE/lastSuccessfulBuild/artifact/ubuntu-touch-pdk-img-amd64.raw.xz"

case "${1:-}" in
    pull)
        mkdir -p "$DIR"
        wget --continue -O "$DIR/image.raw.xz" "$URL"
        echo "Unpacking (this takes a few minutes)…"
        rm -f "$IMG"
        unxz --keep --stdout "$DIR/image.raw.xz" > "$IMG.part"
        mv "$IMG.part" "$IMG"
        echo "Ready: $IMG"
        ;;
    run)
        [ -f "$IMG" ] || { echo "No image yet: run '$0 pull' first" >&2; exit 1; }
        command -v qemu-system-x86_64 >/dev/null || { echo "qemu-system-x86_64 not installed (see the top of this script)" >&2; exit 1; }
        # Same devices as the PDK. The tablet gives absolute pointer
        # coordinates, so the mouse lands where you click in the window.
        exec qemu-system-x86_64 \
            -enable-kvm -cpu host -smp "${UT_VM_CPUS:-4}" -m "${UT_VM_MEM:-6}G" \
            -device virtio-gpu-gl-pci -vga none -display gtk,gl=on \
            -device virtio-keyboard-pci -device virtio-tablet-pci \
            -netdev user,id=net0,hostfwd=tcp:127.0.0.1:2222-:22 \
            -device virtio-net-pci,netdev=net0 \
            -drive "if=virtio,format=raw,file=$IMG,discard=on" \
            -monitor unix:"$DIR/monitor.sock",server,nowait
        ;;
    ssh)
        shift
        exec ssh -p 2222 -o StrictHostKeyChecking=no -o UserKnownHostsFile=/dev/null phablet@127.0.0.1 "$@"
        ;;
    *)
        sed -n '2,19p' "$0" | sed 's/^# \{0,1\}//'
        exit 2
        ;;
esac
