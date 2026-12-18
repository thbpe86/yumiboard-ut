# Publishing YumiBoard on OpenStore

## Listing text

**Name:** YumiBoard (beta)

**Tagline:** Fast on-screen keyboard with swipe typing

**Description:**

YumiBoard is an on-screen keyboard for Ubuntu Touch, built for speed.

- Swipe typing: slide across the letters of a word instead of tapping them.
- Word suggestions and autocorrect that learn the words you use (stored only on your phone).
- English and Danish included; 15 more languages (German, French, Spanish, Russian, …) can be downloaded in the app.
- Themes: six built in, follow the system's light or dark mode, or design your own with live preview.
- Adjustable height and width, with left or right alignment for one-handed typing.
- The number row, Tab, Enter and symbols keys can each be turned off.
- Number pads for number and phone fields; swipe down on the keyboard to hide it.

This is a beta. After installing, open YumiBoard and follow the Setup page. Setup needs your device password and developer mode, because Ubuntu Touch only loads keyboards from the system partition. Setup creates one link there; nothing else on the system is changed. You can switch back to the default keyboard from the same page at any time. After a system update, run Install again.

Privacy: everything you type stays on your phone. The keyboard never connects to the network; only the settings app does, and only when you download a language.

**License:** MIT. Layouts from FlorisBoard (Apache-2.0); word lists from aosp-dictionaries (mostly CC BY 4.0). See THIRD_PARTY_NOTICES.md.

## Why the app is unconfined (for the OpenStore review)

YumiBoard is a Maliit input-method plugin, the same kind of component as the stock lomiri-keyboard. AppArmor confinement cannot work for it:

1. **maliit-server loads the plugin.** maliit-server only loads plugins from `/usr/lib/<triplet>/maliit/plugins` on the read-only root file system. The settings app's Setup page runs `bin/yumiboard-activate.sh` through `sudo`, after the user enters their password. The script remounts `/` read-write, creates one symbolic link to the plugin inside the click, and remounts `/` read-only. It takes no path from the caller: it only links the plugin shipped next to it. `uninstall` removes that symbolic link and nothing else.
2. **The settings app selects the keyboard.** It writes the user's `~/.config/maliit.org/server.conf`, which tells maliit which keyboard is active, and restarts the `maliit-server` user service. A confined app can do neither.
3. **The plugin runs inside maliit-server** with maliit-server's permissions, not the click's AppArmor profile.

Network use: only the settings app connects, over HTTPS, to download language packs from the project's GitHub release. Each file is checked against the size and SHA-256 listed in the pack index before it is installed, and pack contents are validated (safe file names only; no code is downloaded). The keyboard plugin makes no network connections.

## Release checklist

1. Fill in `release.env`: app ID, maintainer and language pack index URL (https://github.com/thbpe86/yumiboard-ut/releases/download/packs/index.json).
2. Build the packs and the flat release folder:
   `python3 tools/packbuilder/packbuilder.py --dictc build/tools/dictc/dictc --out build/packs --flat build/packs-release`
3. Upload everything in `build/packs-release/` to the GitHub release tagged `packs`.
4. Raise `project(... VERSION ...)` in `CMakeLists.txt`, then `./start.sh phone`; `REVIEW=1` also runs click-review (expected: only "unconfined" needs manual review).
5. Upload `build/phone/<app id>_<version>_arm64.click` at https://open-store.io/manage, paste the listing text above, and add the review explanation in the notes for reviewers.
