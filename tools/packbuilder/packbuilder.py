#!/usr/bin/env python3
"""Build YumiBoard language packs from open-source data.

Sources (configured in packs.json):
  * Layouts + long-press popups: FlorisBoard (Apache-2.0), pinned release.
  * Word frequencies: Helium314/aosp-dictionaries word lists (".combined"),
    license taken from each list's ".source" file.

A pack is refused when its word list has no stated license (override with
--allow-unlicensed only for private use).

Output (--out DIR):
  DIR/index.json                       catalogue read by the settings app
  DIR/<id>/manifest.json
  DIR/<id>/layouts/<layout>.json
  DIR/<id>/words.tkd.qz                dictionary, qCompress format

The .qz format is Qt's qCompress(): 4-byte big-endian uncompressed size
followed by a zlib stream. index.json records the SHA-256 and size of the
*uncompressed* files so the app can verify what it installs.

Usage:
  packbuilder.py --dictc build/tools/dictc/dictc --out build/packs [--only de,fr]
                 [--install-dir ~/.local/share/yumiboard/packs] [--cache build/packcache]
"""

from __future__ import annotations

import argparse
import datetime as _dt
import hashlib
import json
import os
import re
import shutil
import struct
import subprocess
import sys
import tempfile
import urllib.request
import zlib
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import floris  # noqa: E402

USER_AGENT = "yumiboard-packbuilder/1.0"


class PackError(Exception):
    pass


# ---------------------------------------------------------------------------
# helpers

def qcompress(data: bytes) -> bytes:
    return struct.pack(">I", len(data)) + zlib.compress(data, 9)


def quncompress(blob: bytes) -> bytes:
    size = struct.unpack(">I", blob[:4])[0]
    data = zlib.decompress(blob[4:])
    if len(data) != size:
        raise PackError("qz size mismatch")
    return data


def sha256(data: bytes) -> str:
    return hashlib.sha256(data).hexdigest()


def parse_source_license(text: str) -> str:
    """The 'license:' line of an aosp-dictionaries .source file, if any."""
    for line in text.splitlines():
        m = re.match(r"\s*license\s*:\s*(.+)", line, re.IGNORECASE)
        if m:
            # "source lists under [CC BY 4.0](https://...)" -> keep text and link
            return re.sub(r"\[([^\]]+)\]\(([^)]+)\)", r"\1 (\2)", m.group(1)).strip()
    return ""


class Fetcher:
    def __init__(self, cache: Path, offline: bool = False):
        self.cache = cache
        self.offline = offline
        cache.mkdir(parents=True, exist_ok=True)

    def get(self, url: str, required: bool = True) -> bytes | None:
        name = hashlib.sha1(url.encode()).hexdigest() + "-" + url.rsplit("/", 1)[-1][:60]
        path = self.cache / name
        if path.exists():
            return path.read_bytes()
        if self.offline:
            if required:
                raise PackError(f"not cached (offline): {url}")
            return None
        req = urllib.request.Request(url, headers={"User-Agent": USER_AGENT})
        try:
            with urllib.request.urlopen(req, timeout=120) as r:
                data = r.read()
        except Exception as e:  # noqa: BLE001
            if required:
                raise PackError(f"download failed: {url}: {e}") from e
            return None
        tmp = path.with_suffix(".part")
        tmp.write_bytes(data)
        tmp.replace(path)
        return data

    def json(self, url: str, required: bool = True):
        data = self.get(url, required)
        return None if data is None else json.loads(data.decode("utf-8"))


# ---------------------------------------------------------------------------
# FlorisBoard metadata

class FlorisData:
    def __init__(self, fetch: Fetcher, cfg: dict):
        self.fetch = fetch
        self.base = cfg["base"].rstrip("/")
        self.cfg = cfg
        self._layouts_ext = None
        self._loc_ext = None

    @property
    def layouts_ext(self) -> dict:
        if self._layouts_ext is None:
            self._layouts_ext = self.fetch.json(f"{self.base}/org.florisboard.layouts/extension.json")
        return self._layouts_ext

    @property
    def loc_ext(self) -> dict:
        if self._loc_ext is None:
            self._loc_ext = self.fetch.json(f"{self.base}/org.florisboard.localization/extension.json")
        return self._loc_ext

    def preset(self, tag: str) -> dict:
        for p in self.loc_ext.get("subtypePresets", []):
            if p.get("languageTag") == tag:
                return p
        raise PackError(f"FlorisBoard has no subtype preset {tag!r}")

    def layout_meta(self, layout_id: str) -> dict:
        for entry in self.layouts_ext.get("layouts", {}).get("characters", []):
            if entry.get("id") == layout_id:
                return entry
        raise PackError(f"FlorisBoard has no characters layout {layout_id!r}")

    def characters(self, layout_id: str):
        return self.fetch.json(f"{self.base}/org.florisboard.layouts/layouts/characters/{layout_id}.json")

    def popup_mapping(self, mapping_id: str) -> dict:
        return self.fetch.json(f"{self.base}/org.florisboard.localization/popupMappings/{mapping_id}.json",
                               required=False) or {}


def component(ref: str | None, default: str) -> str:
    """"org.florisboard.layouts:qwertz" -> "qwertz"."""
    if not ref:
        return default
    return ref.split(":", 1)[-1]


# ---------------------------------------------------------------------------
# building

def build_pack(spec: dict, cfg: dict, fdata: FlorisData, fetch: Fetcher, dictc: str,
               out_dir: Path, allow_unlicensed: bool, log=print) -> dict:
    pid = spec["id"]
    if not re.fullmatch(r"[A-Za-z]{2,3}(_[A-Za-z0-9]{2,8})?", pid):
        raise PackError(f"invalid pack id {pid!r}")
    defaults = cfg.get("defaults", {})

    # ---- layouts + popups
    if "floris" in spec:
        preset = fdata.preset(spec["floris"])
        main_layout = component(preset.get("preferred", {}).get("characters"), "qwerty")
        popup_id = component(preset.get("popupMapping"), "default")
    else:
        main_layout = spec.get("layout", "qwerty")
        popup_id = spec.get("popupMapping", "default")
    layout_ids = [main_layout] + [l for l in spec.get("extraLayouts", []) if l != main_layout]
    popups = fdata.popup_mapping(popup_id)

    pack_dir = out_dir / pid
    if pack_dir.exists():
        shutil.rmtree(pack_dir)
    (pack_dir / "layouts").mkdir(parents=True)
    layouts_manifest = []
    for lid in layout_ids:
        meta = fdata.layout_meta(lid)
        rtl = meta.get("direction") == "rtl"
        converted = floris.convert_layout(fdata.characters(lid), lid, meta.get("label", lid),
                                          rtl=rtl, popup_mapping=popups)
        (pack_dir / "layouts" / f"{lid}.json").write_text(
            json.dumps(converted, ensure_ascii=False, indent=1) + "\n", encoding="utf-8")
        layouts_manifest.append({"id": lid, "name": converted["name"], "file": f"layouts/{lid}.json"})

    # ---- word list + license
    wl = spec["wordlist"]
    wbase = cfg["wordlists"]["base"].rstrip("/")
    source_text = (fetch.get(f"{wbase}/{wl}.source", required=False) or b"").decode("utf-8", "replace")
    word_license = spec.get("license") or parse_source_license(source_text)
    if not word_license and not allow_unlicensed:
        raise PackError(f"{pid}: word list {wl} has no stated license; refusing to build "
                        f"(add an explicit 'license' after checking, or --allow-unlicensed for private use)")
    combined = fetch.get(f"{wbase}/{wl}.combined")
    with tempfile.TemporaryDirectory() as tmp:
        src = Path(tmp) / f"{wl}.combined"
        src.write_bytes(combined)
        tkd = Path(tmp) / "words.tkd"
        cmd = [dictc, "--locale", pid, "--max-words", str(spec.get("maxWords", defaults.get("maxWords", 150000))),
               str(src), str(tkd)]
        res = subprocess.run(cmd, capture_output=True, text=True)
        if res.returncode != 0:
            raise PackError(f"{pid}: dictc failed: {res.stderr.strip() or res.stdout.strip()}")
        log("  " + res.stdout.strip())
        words = tkd.read_bytes()

    fl = cfg["florisboard"]
    manifest = {
        "id": pid,
        "name": spec["name"],
        "nativeName": spec.get("nativeName", spec["name"]),
        "version": int(spec.get("version", 1)),
        "layouts": layouts_manifest,
        "defaultLayout": main_layout,
        "dictionary": "words.tkd",
        "license": f"Word list: {word_license or 'UNKNOWN'}. Layouts: {fl.get('license', 'Apache-2.0')}.",
        "sources": [
            {
                "name": f"Helium314/aosp-dictionaries – {wl}.combined",
                "url": f"{cfg['wordlists'].get('browse', wbase)}/{wl}.combined",
                "license": word_license or "UNKNOWN",
                "attribution": source_text.strip(),
            },
            {
                "name": f"FlorisBoard {fl.get('ref', '')} layouts: {', '.join(layout_ids)}; popups: {popup_id}",
                "url": "https://github.com/florisboard/florisboard",
                "license": fl.get("license", "Apache-2.0"),
                "attribution": fl.get("attribution", ""),
            },
        ],
    }
    manifest_bytes = (json.dumps(manifest, ensure_ascii=False, indent=2) + "\n").encode("utf-8")
    (pack_dir / "manifest.json").write_bytes(manifest_bytes)
    (pack_dir / "words.tkd.qz").write_bytes(qcompress(words))

    files = [{"path": "manifest.json", "url": f"{pid}/manifest.json", "sha256": sha256(manifest_bytes),
              "size": len(manifest_bytes), "compressed": False}]
    for l in layouts_manifest:
        data = (pack_dir / l["file"]).read_bytes()
        files.append({"path": l["file"], "url": f"{pid}/{l['file']}", "sha256": sha256(data),
                      "size": len(data), "compressed": False})
    files.append({"path": "words.tkd", "url": f"{pid}/words.tkd.qz", "sha256": sha256(words),
                  "size": len(words), "compressed": True,
                  "download": (pack_dir / "words.tkd.qz").stat().st_size})
    entry = {k: manifest[k] for k in ("id", "name", "nativeName", "version", "license")}
    entry["files"] = files
    entry["downloadSize"] = sum(f.get("download", f["size"]) for f in files)
    return entry


def install_pack(pack_dir: Path, dest_root: Path) -> None:
    """Install a built pack uncompressed (for local testing / adb push)."""
    dest = dest_root / pack_dir.name
    if dest.exists():
        shutil.rmtree(dest)
    shutil.copytree(pack_dir, dest, ignore=shutil.ignore_patterns("*.qz"))
    (dest / "words.tkd").write_bytes(quncompress((pack_dir / "words.tkd.qz").read_bytes()))


def flatten_release(out: Path, dest: Path) -> Path:
    """Copy the packs into one flat folder (GitHub release assets cannot
    have sub-folders): "da/layouts/danish.json" becomes
    "da--layouts--danish.json", and index.json points at those names
    (relative to the index URL, so the folder can be hosted anywhere)."""
    index = json.loads((out / "index.json").read_text(encoding="utf-8"))
    if dest.exists():
        shutil.rmtree(dest)
    dest.mkdir(parents=True)
    for pack in index["packs"]:
        for f in pack["files"]:
            src = out / f["url"]
            flat = f["url"].replace("/", "--")
            if not src.is_file():
                raise PackError(f"missing {src}")
            shutil.copyfile(src, dest / flat)
            f["url"] = flat
    (dest / "index.json").write_text(json.dumps(index, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")
    return dest


def main(argv=None) -> int:
    here = Path(__file__).resolve().parent
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--config", default=str(here / "packs.json"))
    ap.add_argument("--dictc", required=True, help="path to the dictc binary")
    ap.add_argument("--out", required=True)
    ap.add_argument("--cache", default=None, help="download cache (default: <out>/.cache)")
    ap.add_argument("--only", default="", help="comma separated pack ids")
    ap.add_argument("--install-dir", default=None, help="also install uncompressed packs here")
    ap.add_argument("--offline", action="store_true", help="use the cache only")
    ap.add_argument("--allow-unlicensed", action="store_true")
    ap.add_argument("--flat", default=None,
                    help="also write a flat copy for hosting as GitHub release assets here")
    args = ap.parse_args(argv)

    cfg = json.loads(Path(args.config).read_text(encoding="utf-8"))
    out = Path(args.out)
    out.mkdir(parents=True, exist_ok=True)
    fetch = Fetcher(Path(args.cache) if args.cache else out / ".cache", args.offline)
    fdata = FlorisData(fetch, cfg["florisboard"])
    only = {s for s in args.only.split(",") if s}

    index_path = out / "index.json"
    index = {"version": 1, "packs": []}
    if index_path.exists():
        try:
            index = json.loads(index_path.read_text(encoding="utf-8"))
        except ValueError:
            pass
    existing = {p["id"]: p for p in index.get("packs", [])}

    failures = 0
    for spec in cfg["packs"]:
        if only and spec["id"] not in only:
            continue
        print(f"[{spec['id']}] building")
        try:
            existing[spec["id"]] = build_pack(spec, cfg, fdata, fetch, args.dictc, out, args.allow_unlicensed)
            if args.install_dir:
                install_pack(out / spec["id"], Path(args.install_dir).expanduser())
        except (PackError, ValueError, KeyError) as e:
            failures += 1
            print(f"[{spec['id']}] FAILED: {e}", file=sys.stderr)

    index["version"] = 1
    index["generated"] = _dt.datetime.now(_dt.timezone.utc).strftime("%Y-%m-%dT%H:%M:%SZ")
    index["packs"] = sorted(existing.values(), key=lambda p: p["name"])
    index_path.write_text(json.dumps(index, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")
    print(f"wrote {index_path} ({len(index['packs'])} packs, {failures} failed)")
    if args.flat:
        print(f"wrote flat release folder {flatten_release(out, Path(args.flat))}")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
