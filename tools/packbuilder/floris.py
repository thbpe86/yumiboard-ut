"""Convert FlorisBoard layout data (v0.5.2 JSON format) to YumiBoard layouts.

FlorisBoard keys are JSON objects discriminated by "$" (a key without "$" is a
text_key). Selectors nest, so resolution is recursive:

    auto_text_key / text_key   {"code": 113, "label": "q"}
    multi_text_key             {"codePoints": [2509, 2480], "label": "..."}
    case_selector              {"lower": KEY, "upper": KEY}
    shift_state_selector       {"default"|"unshifted"|"shifted..."|"capsLock": KEY}
    variation_selector         {"default"|"email"|"uri"|"normal"|"password": KEY}
    layout_direction_selector  {"ltr": KEY, "rtl": KEY}
    char_width_selector        {"full": KEY, "half": KEY}
    kana_selector              {"hira": KEY, "kata": KEY}

Only character data is taken over; function keys (negative codes) are
supplied by the keyboard itself.
"""

from __future__ import annotations

import json
from dataclasses import dataclass, field

SELECTOR_PREFERENCE = {
    "case_selector": ("lower",),
    "shift_state_selector": ("unshifted", "default"),
    "variation_selector": ("default", "normal"),
    "layout_direction_selector": ("ltr",),
    "char_width_selector": ("full", "half"),
    "kana_selector": ("hira", "kata"),
}


@dataclass
class ResolvedKey:
    text: str
    upper: str = ""
    popup: list[str] = field(default_factory=list)


def _text_of(obj: dict) -> str:
    """Text committed by a leaf key ("" for function keys)."""
    if "codePoints" in obj:
        try:
            return "".join(chr(int(cp)) for cp in obj["codePoints"] if int(cp) > 0)
        except (TypeError, ValueError):
            return ""
    code = obj.get("code", 0)
    try:
        code = int(code)
    except (TypeError, ValueError):
        code = 0
    if code > 0:
        return chr(code)
    if code == 0 and obj.get("type") is None and obj.get("label") and "$" in obj:
        # auto/text keys without a code: fall back to the label
        return str(obj["label"])
    return ""


def resolve(obj, rtl: bool = False) -> dict | None:
    """Resolve selectors down to a leaf key object."""
    if not isinstance(obj, dict):
        return None
    kind = obj.get("$", "text_key")
    if kind in SELECTOR_PREFERENCE:
        prefs = SELECTOR_PREFERENCE[kind]
        if kind == "layout_direction_selector" and rtl:
            prefs = ("rtl", "ltr")
        for name in prefs:
            if name in obj:
                return resolve(obj[name], rtl)
        # Any remaining branch (e.g. shiftedManual only).
        for k, v in obj.items():
            if k != "$" and isinstance(v, dict):
                return resolve(v, rtl)
        return None
    return obj


def resolve_upper(obj, rtl: bool = False) -> str:
    """Explicit upper-case text, if the key defines one (case_selector)."""
    if not isinstance(obj, dict):
        return ""
    kind = obj.get("$")
    if kind == "case_selector" and "upper" in obj:
        leaf = resolve(obj["upper"], rtl)
        return _text_of(leaf) if leaf else ""
    if kind in SELECTOR_PREFERENCE:
        inner = resolve(obj, rtl)
        if inner is not obj:
            # Nested case selectors are rare; look one level down.
            for k, v in obj.items():
                if k != "$" and isinstance(v, dict) and v.get("$") == "case_selector":
                    return resolve_upper(v, rtl)
    return ""


def popup_texts(popup: dict, rtl: bool = False) -> list[str]:
    """main + relevant entries of a FlorisBoard PopupSet."""
    out: list[str] = []
    if not isinstance(popup, dict):
        return out
    entries = []
    if popup.get("main") is not None:
        entries.append(popup["main"])
    entries.extend(popup.get("relevant") or [])
    for e in entries:
        leaf = resolve(e, rtl)
        text = _text_of(leaf) if leaf else ""
        if text and text not in out:
            out.append(text)
    return out


def convert_key(obj, rtl: bool = False) -> ResolvedKey | None:
    leaf = resolve(obj, rtl)
    if leaf is None:
        return None
    text = _text_of(leaf)
    if not text:
        return None
    key = ResolvedKey(text=text, upper=resolve_upper(obj, rtl))
    if isinstance(leaf.get("popup"), dict):
        key.popup = popup_texts(leaf["popup"], rtl)
    elif isinstance(obj, dict) and isinstance(obj.get("popup"), dict):
        key.popup = popup_texts(obj["popup"], rtl)
    return key


def convert_popup_mapping(mapping: dict, rtl: bool = False) -> dict[str, list[str]]:
    """The "all" variation of a popupMappings file -> {base: [alternatives]}."""
    out: dict[str, list[str]] = {}
    for base, popup in (mapping.get("all") or {}).items():
        if base.startswith("~"):
            continue  # special keys (~right, ~enter, ...) are ours to define
        texts = popup_texts(popup, rtl)
        if texts:
            out[base] = texts
    return out


def convert_layout(characters: list, layout_id: str, name: str, *, rtl: bool = False,
                   popup_mapping: dict | None = None) -> dict:
    """FlorisBoard characters layout (+ popup mapping) -> YumiBoard layout JSON object."""
    if not isinstance(characters, list) or not characters:
        raise ValueError(f"layout {layout_id}: expected a non-empty list of rows")
    popups = convert_popup_mapping(popup_mapping or {}, rtl)
    rows: list[list] = []
    uppers: dict[str, str] = {}
    key_popups: dict[str, list[str]] = {}
    for row in characters:
        out_row: list = []
        for obj in row:
            k = convert_key(obj, rtl)
            if k is None:
                continue
            out_row.append(k.text)
            if k.upper and k.upper != k.text.upper():
                uppers[k.text] = k.upper
            merged = list(k.popup)
            for p in popups.get(k.text, []):
                if p not in merged and p != k.text:
                    merged.append(p)
            if merged:
                key_popups[k.text] = merged
        if out_row:
            rows.append(out_row)
    if not rows:
        raise ValueError(f"layout {layout_id}: no character keys")
    result = {
        "id": layout_id,
        "name": name,
        "direction": "rtl" if rtl else "ltr",
        "rows": rows,
        "popups": key_popups,
    }
    if uppers:
        result["upper"] = uppers
    return result


def load_json(path: str):
    with open(path, encoding="utf-8") as f:
        return json.load(f)
