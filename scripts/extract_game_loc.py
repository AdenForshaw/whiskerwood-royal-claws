"""Read the game's own text tables, for matching the mod's translations to the game's wording.

The game ships one cooked DataTable per language, /Game/Data/TextDB/Loc_<Code> in Whiskerwood-Mac.pak (codes are
capitalised there: Loc_De, Loc_Zh-Tw, Loc_Es-Mx). The game only dumps Loc_En.json to Saved/logs, so the others have
to come out of the pak: BUILDING.md ("The game's own text tables") pulls the .uasset/.uexp pairs out with UnrealPak
on the builder. This script then turns each pair into [{"Name", "Value"}] JSON, the format of the game's Loc_En.json.

    python3 scripts/extract_game_loc.py parse <dir with Loc_*.uasset/.uexp> scratch_dumps De Ja Ko Zh
    python3 scripts/extract_game_loc.py look scratch_dumps "Fine Tea" "Whisker" "~Tax Collector"

`look` prints the English value and its de/ja/ko/zh translations for every key whose English value is the term
(case ignored), or contains it when the term starts with ~.

Row layout in the cooked .uexp (unversioned properties), as found on game version 1.2: per row an FName (int32 name
map index, int32 number), a 2-byte unversioned property header, then the Value FString (int32 length, negative for
UTF-16, including the terminator). The name map in the .uasset is a run of FStrings each followed by a 4-byte hash.
Checked against the game's own Loc_En.json: 2,795 of 2,816 rows identical, the rest differ between pak and dump.
"""
from __future__ import annotations

import json
import re
import struct
import sys
from pathlib import Path


def read_fstring(b: bytes, o: int) -> tuple[str, int]:
    n = struct.unpack_from("<i", b, o)[0]
    o += 4
    if n == 0:
        return "", o
    if n > 0:
        if n > 100_000 or o + n > len(b) or b[o + n - 1] != 0:
            raise ValueError("not an FString")
        return b[o : o + n - 1].decode("latin-1"), o + n
    n = -n
    if n > 100_000 or o + 2 * n > len(b) or b[o + 2 * n - 2 : o + 2 * n] != b"\0\0":
        raise ValueError("not an FString")
    return b[o : o + 2 * n - 2].decode("utf-16-le"), o + 2 * n


def read_names(a: bytes, o: int) -> list[str]:
    names: list[str] = []
    try:
        while True:
            s, o2 = read_fstring(a, o)
            if not s or any(ord(c) < 32 for c in s):
                break
            names.append(s)
            o = o2 + 4  # skip the name hash
    except (ValueError, struct.error):
        pass
    return names


def name_map(a: bytes) -> list[str]:
    """The first run of 50 or more name entries in the .uasset."""
    for start in range(len(a) - 8):
        names = read_names(a, start)
        if len(names) >= 50:
            return names
    raise SystemExit("No name map found")


def rows(e: bytes, names: list[str]) -> list[dict[str, str]]:
    """Try each start offset near the top of the .uexp and keep the longest clean run of rows."""
    best: list[dict[str, str]] = []
    for start in range(64):
        o, out = start, []
        try:
            while o < len(e) - 8:
                idx, num = struct.unpack_from("<ii", e, o)
                if not 0 <= idx < len(names) or num != 0:
                    break
                value, o = read_fstring(e, o + 10)
                out.append({"Name": names[idx], "Value": value})
        except (ValueError, struct.error):
            pass
        if len(out) > len(best):
            best = out
    return best


def parse(src: Path, out: Path, codes: list[str]) -> None:
    for code in codes:
        a = (src / f"Loc_{code}.uasset").read_bytes()
        e = (src / f"Loc_{code}.uexp").read_bytes()
        table = rows(e, name_map(a))
        # Loc_En.json is the game's own (UTF-16) dump: never overwrite it.
        name = "Loc_En_pak.json" if code == "En" else f"Loc_{code}.json"
        (out / name).write_text(json.dumps(table, ensure_ascii=False, indent=1), encoding="utf-8")
        print(f"{code}: {len(table)} rows -> {out / name}")


def load(path: Path) -> dict[str, str]:
    raw = path.read_bytes()
    text = raw.decode("utf-16") if raw[:2] in (b"\xff\xfe", b"\xfe\xff") else raw.decode("utf-8")
    return {r["Name"]: r["Value"] for r in json.loads(text)}


def look(dumps: Path, terms: list[str]) -> None:
    en = load(dumps / "Loc_En.json")
    other = {c: load(dumps / f"Loc_{c}.json") for c in ("De", "Ja", "Ko", "Zh")}
    for term in terms:
        loose = term.startswith("~")
        t = term.lstrip("~")
        hits = [k for k, v in en.items() if (re.search(re.escape(t), v, re.I) if loose else v.strip().lower() == t.lower())]
        if not hits:
            print(f"{t!r}: no match")
        for k in hits[:6]:
            cells = " | ".join(other[c].get(k, "")[:60] for c in other)
            print(f"{t!r} {k}: {en[k][:60]} | {cells}")


if __name__ == "__main__":
    if len(sys.argv) >= 4 and sys.argv[1] == "parse":
        parse(Path(sys.argv[2]), Path(sys.argv[3]), sys.argv[4:] or ["De", "Ja", "Ko", "Zh"])
    elif len(sys.argv) >= 3 and sys.argv[1] == "look":
        look(Path(sys.argv[2]), sys.argv[3:])
    else:
        print(__doc__)
