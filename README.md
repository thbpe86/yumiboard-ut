# YumiBoard

A fast on-screen keyboard for Ubuntu Touch 24.04, with swipe typing, word suggestions, downloadable languages and themes you can design yourself.

## Installation

### 1. Install the app

YumiBoard isn't in the OpenStore yet, so install the `.click` file by hand. Download the latest `yumiboard.thbpe86_<version>_arm64.click` from the [releases page](https://github.com/thbpe86/yumiboard-ut/releases/latest), then use one of these ways.

**On the phone, with the Terminal app**

1. Open the releases page in the browser on your phone and download the `.click` file. It's saved in your **Downloads** folder.
2. Open the **Terminal** app and run:

   ```sh
   F=$(ls -t ~/Downloads/yumiboard*.click | head -1)
   gdbus call --system --dest com.lomiri.click --object-path /com/lomiri/click \
     --method com.lomiri.click.Install "$F"
   ```

   This installs the newest YumiBoard file in Downloads. The app appears in the app drawer after a few seconds.

**From a computer, over USB (adb)**

1. On the phone, turn on developer mode (**System Settings → About → Developer mode**), connect the USB cable and unlock the phone.
2. On the computer, with `adb` installed (Android platform tools), run:

   ```sh
   adb push yumiboard.thbpe86_<version>_arm64.click /home/phablet/Downloads/
   adb shell gdbus call --system --dest com.lomiri.click --object-path /com/lomiri/click \
     --method com.lomiri.click.Install /home/phablet/Downloads/yumiboard.thbpe86_<version>_arm64.click
   ```

**From a computer, over Wi-Fi (SSH)**

If you've set up SSH on the phone, copy the file with `scp` and run the same `gdbus` command as above with `ssh phablet@<phone address>`.

**Updating**

Install the newer `.click` the same way; your settings are kept. Then open the YumiBoard app once, so the keyboard reloads with the new version.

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

### Convergence and physical keyboards

- **Docked to a monitor:** the phone becomes a touchpad, and the keyboard (including the PIN keypad) appears on the phone, not on the monitor. Apps on the monitor keep their full size. If the keyboard doesn't appear on the phone, tap the keyboard button on the touchpad screen; it's red when the keyboard is switched off there.
- **With a physical keyboard:** the on-screen keyboard stays hidden while a keyboard is connected.
- **If the keyboard also shows on the monitor, stretched, or shows despite a physical keyboard:** turn off **System Settings → Language & Text → Enable on-screen keyboard**. This switch only appears while a physical keyboard is connected. Tapping the keyboard icon next to the lock screen's PIN field turns it back on.
- **On large screens and in landscape,** number and PIN fields get a compact keypad that floats in the middle instead of stretching across the screen.

## Settings

All settings apply immediately, and the preview at the bottom of each page shows the result.

- **Languages**: enable languages, choose a layout for each, and download more.
- **Layout & size**:
  - turn the number row, Tab (off by default), Enter and Symbols keys on or off, and the small long-press hints in key corners (landscape always hides the number row, leaving more height for the letters);
  - set the height and width separately for portrait and landscape;
  - set the bottom padding (20 dp by default), so the bottom row stays clear of rounded screen corners;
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
