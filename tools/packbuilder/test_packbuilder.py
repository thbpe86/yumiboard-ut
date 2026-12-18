"""Tests for the FlorisBoard converter and pack builder helpers (stdlib only)."""

import json
import sys
import tempfile
import unittest
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))

import floris  # noqa: E402
import packbuilder  # noqa: E402

FIX = HERE / "fixtures"


class FlorisConversion(unittest.TestCase):
    def test_german_layout_with_popups(self):
        chars = floris.load_json(FIX / "german.json")
        popups = floris.load_json(FIX / "popup_de.json")
        out = floris.convert_layout(chars, "german", "German", popup_mapping=popups)
        self.assertEqual(out["id"], "german")
        self.assertEqual(out["direction"], "ltr")
        self.assertEqual(len(out["rows"]), 3)
        self.assertEqual(out["rows"][0][-1], "ü")
        self.assertEqual(out["rows"][2][-1], "ß")
        # case_selector upper case is kept explicitly
        self.assertEqual(out["upper"]["ß"], "ẞ")
        # popup mapping: main first, then relevant
        self.assertEqual(out["popups"]["a"][:3], ["ä", "æ", "à"])
        self.assertEqual(out["popups"]["s"][0], "ß")
        # special "~right" entries are not taken over
        self.assertNotIn("~right", out["popups"])

    def test_selectors_and_inline_popups(self):
        rows = floris.load_json(FIX / "azerty_row.json")
        out = floris.convert_layout(rows, "x", "X")
        row = out["rows"][0]
        self.assertEqual(row[0], "ღ")                     # text_key
        self.assertEqual(row[1], "\u09cd\u09b0")          # multi_text_key code points
        self.assertEqual(row[2], "ぬ")                     # kana_selector -> hira
        self.assertEqual(row[3], "1")                      # shift_state_selector -> default
        self.assertEqual(row[4], "'")
        self.assertEqual(out["popups"]["'"], ["‚", "‘"])   # inline popup
        self.assertEqual(len(row), 5)                      # function key (-11) dropped

    def test_rtl_direction_selector(self):
        key = {"$": "layout_direction_selector", "ltr": {"code": 40, "label": "("}, "rtl": {"code": 41, "label": ")"}}
        self.assertEqual(floris.convert_key(key).text, "(")
        self.assertEqual(floris.convert_key(key, rtl=True).text, ")")

    def test_empty_layout_rejected(self):
        with self.assertRaises(ValueError):
            floris.convert_layout([], "x", "X")
        with self.assertRaises(ValueError):
            floris.convert_layout([[{"code": -7, "label": "delete"}]], "x", "X")


class Helpers(unittest.TestCase):
    def test_qcompress_roundtrip(self):
        data = b"hello world" * 1000
        blob = packbuilder.qcompress(data)
        self.assertEqual(blob[:4], len(data).to_bytes(4, "big"))
        self.assertEqual(packbuilder.quncompress(blob), data)

    def test_license_parsing(self):
        src = ("source: created using [`wordlist.py`](scripts/wordlist.py)\n"
               "license: source lists under [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/)\n")
        self.assertEqual(packbuilder.parse_source_license(src),
                         "source lists under CC BY 4.0 (https://creativecommons.org/licenses/by/4.0/)")
        self.assertEqual(packbuilder.parse_source_license("source: https://example.org/x.gz\n"), "")

    def test_component(self):
        self.assertEqual(packbuilder.component("org.florisboard.layouts:qwertz", "qwerty"), "qwertz")
        self.assertEqual(packbuilder.component(None, "qwerty"), "qwerty")


class BuildWithFakeSources(unittest.TestCase):
    """Runs build_pack end-to-end with a pre-filled offline cache and a fake dictc."""

    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.root = Path(self.tmp.name)
        self.cache = self.root / "cache"
        self.fetch = packbuilder.Fetcher(self.cache, offline=True)
        self.cfg = {
            "florisboard": {"base": "https://f.invalid/kb", "ref": "v0.5.2", "license": "Apache-2.0"},
            "wordlists": {"base": "https://w.invalid/wl"},
            "defaults": {"maxWords": 10},
        }
        self.put("https://f.invalid/kb/org.florisboard.layouts/extension.json",
                 {"layouts": {"characters": [{"id": "german", "label": "German", "direction": "ltr"}]}})
        self.put("https://f.invalid/kb/org.florisboard.localization/extension.json",
                 {"subtypePresets": [{"languageTag": "de-DE", "popupMapping": "org.florisboard.localization:de",
                                      "preferred": {"characters": "org.florisboard.layouts:german"}}]})
        self.put("https://f.invalid/kb/org.florisboard.layouts/layouts/characters/german.json",
                 floris.load_json(FIX / "german.json"))
        self.put("https://f.invalid/kb/org.florisboard.localization/popupMappings/de.json",
                 floris.load_json(FIX / "popup_de.json"))
        self.put("https://w.invalid/wl/main_de.combined", b"dictionary=main:de,locale=de\n word=der,f=254\n")
        # fake dictc: copies its input to the output path
        self.dictc = self.root / "dictc"
        self.dictc.write_text("#!/bin/sh\nfor a; do :; done\neval in=\\${$(($#-1))}\ncp \"$in\" \"$a\"\necho wrote\n")
        self.dictc.chmod(0o755)

    def tearDown(self):
        self.tmp.cleanup()

    def put(self, url, value):
        data = value if isinstance(value, bytes) else json.dumps(value).encode()
        name = packbuilder.hashlib.sha1(url.encode()).hexdigest() + "-" + url.rsplit("/", 1)[-1][:60]
        self.cache.mkdir(parents=True, exist_ok=True)
        (self.cache / name).write_bytes(data)

    def build(self, allow=False):
        spec = {"id": "de", "name": "German", "nativeName": "Deutsch", "floris": "de-DE", "wordlist": "main_de"}
        fdata = packbuilder.FlorisData(self.fetch, self.cfg["florisboard"])
        return packbuilder.build_pack(spec, self.cfg, fdata, self.fetch, str(self.dictc), self.root / "out",
                                      allow, log=lambda *_: None)

    def test_refuses_unlicensed_word_list(self):
        with self.assertRaises(packbuilder.PackError):
            self.build()

    def test_builds_pack_and_index_entry(self):
        self.put("https://w.invalid/wl/main_de.source",
                 b"license: source lists under [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/)\n")
        entry = self.build()
        pack = self.root / "out" / "de"
        manifest = json.loads((pack / "manifest.json").read_text(encoding="utf-8"))
        self.assertEqual(manifest["defaultLayout"], "german")
        self.assertIn("CC BY 4.0", manifest["license"])
        self.assertTrue((pack / "layouts" / "german.json").exists())
        files = {f["path"]: f for f in entry["files"]}
        self.assertTrue(files["words.tkd"]["compressed"])
        words = packbuilder.quncompress((pack / "words.tkd.qz").read_bytes())
        self.assertEqual(files["words.tkd"]["sha256"], packbuilder.sha256(words))
        dest = self.root / "installed"
        packbuilder.install_pack(pack, dest)
        self.assertEqual((dest / "de" / "words.tkd").read_bytes(), words)


    def test_flat_release_folder(self):
        self.put("https://w.invalid/wl/main_de.source",
                 b"license: source lists under [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/)\n")
        entry = self.build()
        out = self.root / "out"
        (out / "index.json").write_text(json.dumps({"version": 1, "packs": [entry]}), encoding="utf-8")
        flat = packbuilder.flatten_release(out, self.root / "release")
        index = json.loads((flat / "index.json").read_text(encoding="utf-8"))
        for f in index["packs"][0]["files"]:
            self.assertNotIn("/", f["url"])
            self.assertTrue((flat / f["url"]).is_file())
        self.assertIn("de--layouts--german.json", {f["url"] for f in index["packs"][0]["files"]})
        self.assertEqual(sorted(p.name for p in flat.iterdir() if "/" in p.name), [])

if __name__ == "__main__":
    unittest.main()
