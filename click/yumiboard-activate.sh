#!/bin/sh
# YumiBoard: link the Maliit plugin into the system plugin directory.
#
#   sudo yumiboard-activate.sh install
#   sudo yumiboard-activate.sh uninstall
#        yumiboard-activate.sh status
#
# "install" links the plugin of the package this script belongs to
# (<package>/lib/libyumiboard-plugin.so, through the package's "current"
# link when there is one, so app updates keep working). It never takes a
# path from the caller, except for desktop development (YUMIBOARD_DEV=1).
#
# maliit-server only loads plugins from its compiled-in directory
# (/usr/lib/<triplet>/maliit/plugins) on the read-only root file system.
# This script temporarily remounts / read-write, creates (or removes) one
# symbolic link, and remounts it read-only. Nothing else is modified.
# A system update (OTA) replaces the root file system and removes the link;
# run "install" again afterwards.
#
# Selecting the keyboard (maliit "onscreen/active") is done unprivileged by
# the settings app.

set -eu

NAME=libyumiboard-plugin.so
ACTION=${1:-status}

plugin_dir() {
    for d in /usr/lib/*/maliit/plugins; do
        if [ -d "$d" ]; then
            echo "$d"
            return 0
        fi
    done
    return 1
}

die() {
    echo "error: $*" >&2
    exit 1
}

DIR=$(plugin_dir) || die "no maliit plugin directory found under /usr/lib/*/maliit/plugins"
LINK="$DIR/$NAME"

# The plugin shipped next to this script: <package>/bin/<script> ->
# <package>/lib/<plugin>. Click unpacks packages to <root>/<name>/<version>
# with <root>/<name>/current pointing at the installed version.
own_plugin() {
    pkg=$(cd "$(dirname "$0")/.." && pwd -P) || return 1
    current="$(dirname "$pkg")/current"
    if [ -L "$current" ] && [ "$(cd "$current" && pwd -P)" = "$pkg" ]; then
        echo "$current/lib/$NAME"
    else
        echo "$pkg/lib/$NAME"
    fi
}

if [ "${YUMIBOARD_DEV:-}" = 1 ] && [ -n "${2:-}" ]; then
    TARGET=$2 # desktop development only
else
    TARGET=$(own_plugin) || die "cannot find this package's directory"
fi

check_target() {
    [ -f "$TARGET" ] || die "plugin not found: $TARGET"
}

ROOT_WAS_RO=0
remount_rw() {
    if grep -qs ' / [^ ]* ro[, ]' /proc/mounts; then
        ROOT_WAS_RO=1
        mount -o remount,rw / || die "cannot remount / read-write"
    fi
}
remount_ro() {
    sync
    if [ "$ROOT_WAS_RO" = 1 ]; then
        mount -o remount,ro / || echo "warning: could not remount / read-only (a reboot will)" >&2
    fi
}

need_root() {
    [ "$(id -u)" = 0 ] || die "this action needs root (run with sudo)"
}

case "$ACTION" in
    install)
        need_root
        check_target
        remount_rw
        trap remount_ro EXIT
        ln -sfn "$TARGET" "$LINK"
        echo "linked $LINK -> $TARGET"
        ;;
    uninstall)
        need_root
        if [ -L "$LINK" ]; then
            remount_rw
            trap remount_ro EXIT
            rm -f "$LINK"
            echo "removed $LINK"
        elif [ -e "$LINK" ]; then
            die "$LINK is not a symbolic link; not touching it"
        else
            echo "nothing to remove"
        fi
        ;;
    status)
        if [ -L "$LINK" ]; then
            if [ -e "$LINK" ]; then
                echo "linked: $(readlink "$LINK")"
            else
                echo "dangling link: $(readlink "$LINK")"
            fi
        else
            echo "not linked"
        fi
        ;;
    *)
        die "usage: $0 install | uninstall | status"
        ;;
esac
