# YumiBoard

A fast on-screen keyboard for Ubuntu Touch 24.04, with swipe typing, word suggestions, downloadable languages and themes you can design yourself.

## Installation

### 1. Install the app

Install **YumiBoard** from the [OpenStore](https://open-store.io/app/yumiboard.thbpe86).

To install a downloaded `.click` file instead, copy it to the phone and run this in the Terminal app:

```sh
gdbus call --system --dest com.lomiri.click --object-path /com/lomiri/click \
  --method com.lomiri.click.Install /home/phablet/Downloads/<file>.click
```

### 2. Set it up

Ubuntu Touch only loads keyboards from the system partition, so YumiBoard needs a one-time setup. Open **YumiBoard** and go to **Setup**:

1. **Install**: enter your device password (the one you unlock the phone with). This adds one link to YumiBoard's keyboard in the system folder, and changes nothing else.
2. **Activate**: makes YumiBoard the on-screen keyboard.
3. **Try it**: tap the text field on the Setup page.

If Install fails, check that developer mode is on (**System Settings → About → Developer mode**). You can also run the command shown on the Setup page in the Terminal app.

### After a system update

A system update (OTA) removes the link. Open YumiBoard, go to **Setup** and tap **Install** again.

### Switching back or uninstalling

1. In **Setup**, tap **Use the default keyboard**.
2. Tap **Remove system link**.
3. Uninstall the app.

Do these in order. If you uninstall first, the system is left pointing at a keyboard that no longer exists.

## Using the keyboard

### Typing

- **Swipe typing**: slide your finger across the letters of a word without lifting it. The best match is typed; other matches appear in the suggestion bar.
- **Suggestions**: tap a word in the suggestion bar to use it. The bold word is the autocorrect pick, which is used when you type a space.
- **Undo a correction**: tap Backspace straight after an autocorrection to get back what you typed.
- **Accents and symbols**: long-press a key to see its alternatives, then slide to the one you want.
- **Capitals**: tap Shift for one capital letter, double-tap it for caps lock.
- **Symbols and numbers**: tap **?123**.
- **Double space**: types a period and a space.

### Gestures

- **Move the cursor**: slide left or right on the space bar.
- **Delete words**: slide left from Backspace. Each step deletes one more word, and they're deleted when you let go.
- **Delete while holding**: hold Backspace to delete characters. After 0.8 seconds it deletes whole words (you can turn this off).
- **Hide the keyboard**: swipe down on the keyboard, for example from the suggestion bar or Shift. Tapping outside a text field hides it too.

### Comma key menu

Long-press the comma key for:

- **Settings**: opens the YumiBoard app.
- **Resize**: drag the handles to change the keyboard's height and width, then tap the round check-mark button when you're done.
- **Hide**: hides the keyboard.

### Languages

English and Danish are built in. To add more, open **Languages → Download more languages**.

With more than one language enabled, a globe key appears. Tap it to switch to the next language.

## Settings

All settings apply immediately, and the preview at the bottom of each page shows the result.

- **Languages**: enable languages, choose a layout for each, and download more.
- **Layout & size**:
  - turn the number row, Tab, Enter and Symbols keys on or off, and the small long-press hints in key corners;
  - set the height and width separately for portrait and landscape;
  - align a narrower keyboard to the left, centre or right for one-handed typing.
- **Typing**:
  - swipe typing and the swipe trail;
  - the suggestion bar and the number of suggestions;
  - autocorrect (off, normal or aggressive);
  - learning new words;
  - auto-capitalisation and double-space period;
  - holding Backspace to delete words;
  - the long-press delay.
- **Themes**:
  - pick a theme, or follow the system's dark mode with separate light and dark themes;
  - create your own, or customise a copy of a built-in theme;
  - export and import themes.
- **Feedback**: key sound, vibration and the key preview shown above your finger.

## Privacy

Everything you type stays on your phone. The keyboard itself never connects to the internet. Words it learns are stored only on the phone. The app connects only when you download a language.

## License

MIT. Keyboard layouts come from FlorisBoard (Apache-2.0) and word lists from aosp-dictionaries (CC BY 4.0). See [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).

Building from source: see [docs/DEVELOPMENT.md](docs/DEVELOPMENT.md).
