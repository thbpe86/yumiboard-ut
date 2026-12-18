# YumiBoard

An on-screen keyboard for Ubuntu Touch 24.04 with:

- **Swipe typing**: a decoder in the style of SHARK2, running on a worker thread.
- **Predictions and autocorrect**: keyboard-aware corrections, and next-word prediction from bigrams.
- **Downloadable language packs**: built from open-source data (FlorisBoard layouts, HeliBoard/AOSP word lists).
- **Themes**: six bundled themes, plus an on-device editor with live preview, import and export.
- **Adjustable size**: height and width for portrait and landscape, and left, centre or right alignment. You can also resize directly on the keyboard: long-press the comma key, then tap the resize icon.
- **Optional keys**: the number row, Tab, Enter and the symbols key can each be turned off (all on by default).

It is a Maliit input-method plugin. A C++ core renders the whole keyboard in a single Qt Quick scene-graph subtree (one batched draw for the key backgrounds, glyph-atlas text), with no QML or JavaScript on the typing path.

## Quick start

```sh
./start.sh          # menu: desktop preview, settings app, real maliit, Ubuntu Touch VM, tests
```

It needs only podman (and QEMU for the VM); everything is built in the `yumiboard-dev` container automatically.

## Layout

| Path | What |
|---|---|
| `src/core/` | Engine (dictionary, predictor, swipe decoder), layouts, themes, settings, renderer (`KeyboardItem`) |
| `src/plugin/` | Maliit plugin (`libyumiboard-plugin.so`) |
| `app/` | Settings app: setup, languages and downloads, layout and size, typing, themes and theme editor, feedback |
| `share/yumiboard/` | Bundled themes, symbol pages, and the English (en_US) and Danish (da) packs |
| `tools/dictc/` | Word-list to `.tkd` dictionary compiler |
| `tools/packbuilder/` | Builds language packs and `index.json` from FlorisBoard and HeliBoard data |
| `tools/preview/` | Desktop harness: keyboard and fake text field, scripted typing and swiping, screenshots |
| `tools/maliit-e2e/` | End-to-end test through a real `maliit-server` |
| `click/`, `clickable.yaml` | OpenStore packaging (unconfined) |

## Building and testing on a desktop

The dev container matches Ubuntu Touch 24.04 (Qt 5.15, Maliit 2.3):

```sh
podman build -t yumiboard-dev tools/devcontainer
podman run --rm -v $PWD:/src:z yumiboard-dev sh -c \
  'mkdir -p /src/build && cd /src/build && cmake -G Ninja .. && ninja && ctest'
```

- **Preview harness:**
  ```sh
  xvfb-run -a build/tools/preview/yumiboard-preview --type "hello wrld " --swipe world --screenshot shot.png
  ```
- **Settings app** (`YUMIBOARD_START_PAGE=Themes` opens one page; `YUMIBOARD_SCREENSHOT=x.png` saves a screenshot and quits):
  ```sh
  build/app/yumiboard-settings
  ```
- **End-to-end test through maliit-server.** It taps "hello", swipes "world", and checks that the client receives "Hello world":
  ```sh
  # --init matters: xvfb-run hangs when it is the container's PID 1
  podman run --rm --init -v $PWD:/src:z yumiboard-dev \
    xvfb-run -a -s "-screen 0 1280x1024x24" dbus-launch --exit-with-session sh /src/tools/maliit-e2e/run.sh
  ```

- **Interactive, on your desktop** (X11 or XWayland). Settings persist in `build/desktop/`:
  ```sh
  tools/desktop/run.sh both      # keyboard preview + settings app; also: preview | settings | maliit
  ```
- **Ubuntu Touch 24.04 in a VM** (QEMU/KVM, UBports PDK image; the real Lomiri):
  ```sh
  tools/emulator/ut-vm.sh pull && tools/emulator/ut-vm.sh run
  ```

The `YUMIBOARD_SHARE_DIR`, `YUMIBOARD_CONFIG_DIR` and `YUMIBOARD_DATA_DIR` environment variables redirect all file locations, which keeps tests away from real user data.

## Building the click

```sh
./start.sh phone      # -> build/phone/yumiboard.yumiboard_<version>_arm64.click
./start.sh install    # build it and install it on the phone over USB (adb)
```

This cross-compiles in `tools/phone/Containerfile`, which is based on Clickable's `amd64-ut24.04-1.x-arm64` image, so neither Clickable nor Docker is needed. To run the OpenStore checks, use `REVIEW=1`. They report two expected errors: the app is unconfined, and the activation script contains the click path it is restricted to. `clickable build --arch arm64` (Clickable 8.4.0 or later) also works.

Before publishing, set your OpenStore namespace with `-DYUMIBOARD_CLICK_NAME=…` and `-DYUMIBOARD_MAINTAINER=…` (see `clickable.yaml`). Unconfined apps need a manual review on OpenStore.

## Activating on the phone

maliit-server only loads plugins from `/usr/lib/<triplet>/maliit/plugins` on the read-only root file system. The settings app's **Setup** page handles this in two steps:

1. **Install.** `yumiboard-activate.sh` runs through `sudo`, so it needs the device password and developer mode. It remounts `/` read-write, creates **one symlink** to the plugin through the click's `current` path, and remounts `/` read-only. The script only links the plugin shipped in its own package (it takes no path), and never touches any other file. A system update (OTA) removes the link; install again afterwards.
2. **Activate.** This writes `maliit/onscreen/active` and `maliit/onscreen/enabled` in `~/.config/maliit.org/server.conf`, then restarts maliit-server. Deactivating restores the previous values.

Without the app: `sudo /opt/click.ubuntu.com/<name>/current/bin/yumiboard-activate.sh install`.

### What has been verified

Confirmed by running the stock Ubuntu 24.04 maliit-server in `tools/maliit-e2e` (X11): the plugin loads from the plugin folder and is activated from `server.conf`, the keyboard appears for a focused text field, and both tapped and swiped text reach the client.

Confirmed by reading the Ubuntu Touch 24.04 system image:
- maliit-framework is Ubuntu's **2.3.0**, the same version the phone build compiles against, and Qt is 5.15.13, including Qt Multimedia.
- Plugins live in `/usr/lib/<triplet>/maliit/plugins`, next to `liblomiri-keyboard-plugin.so`.
- The default keyboard is set in `/etc/xdg/maliit.org/server.conf` (`onscreen\active=liblomiri-keyboard-plugin.so:en_us`). The per-user `~/.config/maliit.org/server.conf` overrides it, and that's the file the Setup page writes.
- `maliit-server.service` is a systemd user unit. It sets `HFD_USE_PRIVILEGED_INTERFACE=1`, and YumiBoard then vibrates through hfd's privileged object (`com.lomiri.hfd.Vibrator.vibrate(int)`), as the stock keyboard does.
- The `phablet` user is in the `sudo` group.

Still to check on a phone:
- [ ] Lomiri places the keyboard surface correctly, and the input region lets touches through above the keyboard.
- [ ] Rotation. If the keyboard appears sideways, run `systemctl --user set-environment YUMIBOARD_ROTATION=app` (or `none`), then `systemctl --user restart maliit-server`.
- [ ] Following the system dark mode (`~/.config/lomiri-ui-toolkit/theme.ini`).
- [ ] The keyboard's settings button opens the app through `lomiri-url-dispatcher`.

Debug logging: run `systemctl --user set-environment QT_LOGGING_RULES="yumiboard.*.debug=true"`, then `systemctl --user restart maliit-server`, then `journalctl --user -u maliit-server -f`.

## Language packs

```sh
build/tools/dictc/dictc --help
python3 tools/packbuilder/packbuilder.py --dictc build/tools/dictc/dictc --out build/packs [--only de,fr]
```

`packs.json` lists the languages to build. For each language, packbuilder does the following:
- resolves the layout and long-press popups from FlorisBoard's subtype presets (pinned to **v0.5.2**; FlorisBoard's `main` branch is mid-rewrite);
- reads the word list's license from its `.source` file;
- compiles the dictionary;
- writes `manifest.json`, `layouts/*.json`, `words.tkd.qz` (qCompress format) and an `index.json` holding the SHA-256 of every file.

Host the output directory on any static HTTPS server, then enter the `index.json` URL in the app (**Languages → Download more languages**), or set it at build time with `-DYUMIBOARD_PACK_INDEX_URL=…`. The app checks the size and SHA-256 of every file, and installs a pack atomically under `~/.local/share/yumiboard/packs/`.

### Licensing notes

- **Layouts:** derived from FlorisBoard, Apache-2.0, © The FlorisBoard Contributors.
- **Word lists:** from [Helium314/aosp-dictionaries](https://codeberg.org/Helium314/aosp-dictionaries). The `__experimental` lists (and `main_de`) are derived from the Leipzig Corpora Collection under **CC BY 4.0**, which requires attribution. Every pack manifest lists its sources, and the app shows them under **Languages → License** and **About**.
- **Lists with no stated license:** the legacy AOSP lists (for example `main_en_US`) state no license, so packbuilder refuses them unless you give an explicit `license` after checking, or pass `--allow-unlicensed` for private builds.
- **This project:** no license has been chosen yet. Add one before publishing.

## Privacy

The keyboard plugin never uses the network. Learned words are stored only in `~/.local/share/yumiboard/userdict/`. Only the settings app makes network requests, and only to the language index URL the user configured.
