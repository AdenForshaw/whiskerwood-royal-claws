#!/usr/bin/env python3
"""Silver probe (test build only): adds the data half of the trade-only "silver" resource test to Dist/RoyalClaws.

Run after generate_mod_data.py (which calls it last on the probe branch). Idempotent: every run starts from the files
generate_mod_data.py has just written, and lines it adds carry the marker below so a second run changes nothing.

What it adds:
  startup.txt   ADD_ROW ResourceLookup silver + its columns (icon, steel ingot haul mesh, refined dry goods, value 55)
                ADD_ROW ActionResults rc_reward_silver (log-only: does ADD_ROW work on that table?)
                reward_bricks_small (dead vanilla row: bricks are not in the game) rewritten to give 5 silver
                pirate radiant quests 1-13 get reward_bricks_small as an extra reward (successAction2 where free)
  house0-2.txt  the first resource bundle in each Claw's gift choices (pool_basic, else pool_medium) also gives 5 silver
  quests_manifest.tsv  slot 5 (Baron Maine) asks for 30 smuggling profit ("smuggle" goal) and pays 5 silver
  strings*.txt  silver name and description in en/de/ja/ko/zh, and a probe text for slot 5's letter
"""
from __future__ import annotations

import re
from pathlib import Path

MARK = "# silver probe"
DIST_DIR = Path(__file__).resolve().parent.parent / "Dist" / "RoyalClaws"

RES = "silver"
REWARD_ROW = "reward_bricks_small"
PROBE_SLOT = 5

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
        "rc.quest.t.5.body": "(Silver probe) Earn 30 in smuggling profits on your ships' trade runs, and Baron Maine will pay you 5 Silver.",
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
    lines.append("ADD_ROW\tActionResults\trc_reward_silver")
    lines += [
        f"WRITE\tActionResults\t{REWARD_ROW}|resource1\t{RES}",
        f"WRITE\tActionResults\t{REWARD_ROW}|resourceCt1\t5",
    ]
    # quest.radient.pirate.3 already uses successAction2 (impact_newpirateisland): it gets successAction3.
    for n in range(1, 14):
        col = "successAction3" if n == 3 else "successAction2"
        lines.append(f"WRITE\tQuests_Lookup\tquest.radient.pirate.{n}|{col}\t{REWARD_ROW}")
    return lines


def patch_startup() -> None:
    path = DIST_DIR / "startup.txt"
    text = path.read_text(encoding="utf-8")
    if MARK in text:
        return
    path.write_text(text.rstrip("\n") + "\n" + "\n".join(startup_lines()) + "\n", encoding="utf-8")


def patch_house(h: int) -> None:
    """Adds 5 silver to the first resource bundle of the first gift pool that has one (pool_basic, else pool_medium,
    else pool_advanced: Baron Maine's pool_basic is the Blood Tithe and holds no resources)."""
    path = DIST_DIR / f"house{h}.txt"
    lines = path.read_text(encoding="utf-8").splitlines()
    if any(f'("{RES}",' in l for l in lines):
        return
    for pool in ("pool_basic", "pool_medium", "pool_advanced"):
        for i, line in enumerate(lines):
            if line.startswith(f"WRITE\tClawsGiftPools\t{pool}|choices_resourceBundles\t"):
                new, n = re.subn(r"asResourceCollection=\(counts=\(\(", f'asResourceCollection=(counts=(("{RES}", 5),(', line, count=1)
                if n:
                    lines[i] = new
                    path.write_text("\n".join(lines) + "\n", encoding="utf-8")
                    print(f"[silver probe] house{h}: silver added to a {pool} gift")
                    return
    raise AssertionError(f"house{h}: no resource bundle in any gift pool")


def patch_manifest() -> None:
    path = DIST_DIR / "quests_manifest.tsv"
    want = {"goal1_type": "smuggle", "goal1_key": "None", "goal1_count": "30", "successAction1": REWARD_ROW}
    out = []
    for line in path.read_text(encoding="utf-8").splitlines():
        parts = line.split("\t")
        if len(parts) == 4 and parts[1] == str(PROBE_SLOT) and parts[2] in want:
            parts[3] = want.pop(parts[2])
            line = "\t".join(parts)
        out.append(line)
    owner = next(l.split("\t")[0] for l in out if l.split("\t")[1:2] == [str(PROBE_SLOT)])
    out += [f"{owner}\t{PROBE_SLOT}\t{col}\t{val}" for col, val in want.items()]  # columns slot 5 did not set yet
    path.write_text("\n".join(out) + "\n", encoding="utf-8")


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
    for h in range(3):
        patch_house(h)
    patch_manifest()
    for lang, pairs in STRINGS.items():
        patch_strings(lang, pairs)
    print("[silver probe] data added to", DIST_DIR)


if __name__ == "__main__":
    main()
