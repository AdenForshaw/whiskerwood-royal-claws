#!/usr/bin/env python3
"""Island trade probe (test build only): adds the trade-only "silver" resource row to Dist/RoyalClaws, so the probe's
custom island personality can offer it. Only the resource row and its strings: no gifts, rewards or quests.

Run after generate_mod_data.py (which calls it last on the probe branch). Idempotent: every run starts from the files
generate_mod_data.py has just written, and lines it adds carry the marker below so a second run changes nothing.

What it adds:
  startup.txt   ADD_ROW ResourceLookup silver + its columns (icon, steel ingot haul mesh, refined dry goods, value 55)
  strings*.txt  silver name and description in en/de/ja/ko/zh
"""
from __future__ import annotations

from pathlib import Path

MARK = "# silver resource (island trade probe)"
DIST_DIR = Path(__file__).resolve().parent.parent / "Dist" / "RoyalClaws"

RES = "silver"

RESOURCE_COLS = [
    ("stringKey", "rc.res.silver"),
    ("descriptionKey", "rc.res.silver.desc"),
    ("Category", "drygoods"),
    ("subCategory", "subcat.refined"),
    ("Icon", "/Script/Engine.Texture2D'/Game/Mods/RoyalClaws/Resources/T_Icon_Silver.T_Icon_Silver'"),
    ("haulMesh", "/Script/Engine.StaticMesh'/Game/Assets/Meshes/ResourceMeshes/ingotVariants/ingots_steel.ingots_steel'"),
    ("stackingHeight", "6"),
    ("storageVisualWidth", "1"),
    ("isNonPhysical", "false"),
    ("baseTradeValue", "55"),
    ("questItem", "false"),
    ("SortOrder", "101"),
    ("oceanFishNutrients", "0"),
    ("starRatingOverride", "0"),
]

STRINGS = {
    "": {  # strings.txt (English)
        "rc.res.silver": "Silver",
        "rc.res.silver.desc": "Fine silver from distant shores. No mine or workshop in the colony can make it: only trade, gifts and plunder bring it in.",
    },
    "de": {
        "rc.res.silver": "Silber",
        "rc.res.silver.desc": "Feines Silber von fernen Küsten. Keine Mine und keine Werkstatt der Kolonie kann es herstellen: Nur Handel, Geschenke und Beute bringen es ein.",
    },
    "ja": {
        "rc.res.silver": "銀",
        "rc.res.silver.desc": "遠い岸辺から届いた上質な銀。植民地の鉱山や工房では作れず、交易や贈り物、略奪でしか手に入らない。",
    },
    "ko": {
        "rc.res.silver": "은",
        "rc.res.silver.desc": "먼 해안에서 온 고급 은. 식민지의 광산이나 작업장에서는 만들 수 없으며, 교역과 선물, 약탈로만 얻을 수 있다.",
    },
    "zh": {
        "rc.res.silver": "白银",
        "rc.res.silver.desc": "来自远方海岸的上等白银。殖民地的矿井和作坊都造不出它，只能靠贸易、礼物和掠夺获得。",
    },
}


def startup_lines() -> list[str]:
    lines = [MARK, f"ADD_ROW\tResourceLookup\t{RES}"]
    lines += [f"WRITE\tResourceLookup\t{RES}|{col}\t{val}" for col, val in RESOURCE_COLS]
    return lines


def patch_startup() -> None:
    path = DIST_DIR / "startup.txt"
    text = path.read_text(encoding="utf-8")
    if MARK in text:
        return
    path.write_text(text.rstrip("\n") + "\n" + "\n".join(startup_lines()) + "\n", encoding="utf-8")



def patch_strings(lang: str, pairs: dict[str, str]) -> None:
    path = DIST_DIR / (f"strings_{lang}.txt" if lang else "strings.txt")
    lines = path.read_text(encoding="utf-8").splitlines()
    todo = dict(pairs)
    for i, line in enumerate(lines):
        key = line.split("\t", 1)[0]
        if key in todo:
            lines[i] = f"{key}\t{todo.pop(key)}"
    lines += [f"{k}\t{v}" for k, v in todo.items()]
    path.write_text("\n".join(lines) + "\n", encoding="utf-8")


def main() -> None:
    patch_startup()
    for lang, pairs in STRINGS.items():
        patch_strings(lang, pairs)
    print("[island trade probe] silver resource added to", DIST_DIR)


if __name__ == "__main__":
    main()
