# Third-party notices

YumiBoard's own code is under the MIT license (see `LICENSE`). It ships and
downloads data from the following projects, under their own licenses.

## Keyboard layouts: FlorisBoard

The letter layouts and long-press (popup) mappings in every language pack, and
the bundled English and Danish packs, are converted from FlorisBoard
(https://github.com/florisboard/florisboard, tag v0.5.2).

- Copyright © The FlorisBoard Contributors
- License: Apache License 2.0. The full text is in `licenses/Apache-2.0.txt`
  (in the app: `share/yumiboard/licenses/Apache-2.0.txt`).
- Changes: the JSON files are converted to YumiBoard's layout format by
  `tools/packbuilder`.

## Word lists: aosp-dictionaries

The word lists (`words.tkd`) in every language pack are compiled from the
word lists in https://codeberg.org/Helium314/aosp-dictionaries, which
HeliBoard uses.

- Each language pack's `manifest.json` names its source list and that list's
  license, and the app shows it on the Languages page.
- Most lists are derived from the Leipzig Corpora Collection
  (https://wortschatz.uni-leipzig.de) and licensed under Creative Commons
  Attribution 4.0 International (CC BY 4.0,
  https://creativecommons.org/licenses/by/4.0/).
- Changes: lists are reduced to the most frequent words and compiled to
  YumiBoard's binary dictionary format by `tools/dictc`.
- `tools/packbuilder` refuses to build a pack whose list has no license.
