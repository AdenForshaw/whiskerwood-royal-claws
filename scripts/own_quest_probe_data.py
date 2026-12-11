#!/usr/bin/env python3
"""Own quest probe (test build only): one mod-added letter and quest row in Dist/RoyalClaws.

Run after generate_mod_data.py (which calls it last on the probe branch). Idempotent like silver_probe_data.py.

MODDING_LEARNINGS says ADD_ROW on MailManLetters leaves no row. This probe tests whether a new row works when every
column is written first, copied from a vanilla row in the game's own dumps (letter.respect for the letter,
quest.shipyard for the quest, both read from LOGS_DIR), with the ID column set to the new key, and only then our
own values written over them. BP_MapLoad starts the quest itself (see OwnQuest in the commandlet).

  letter.rc.probe   sender claw.captaintama (Baron Maine), VO_Tama_Mission, p2 = rc.ownquest.body
  quest.rc.probe.v2    issuingFaction claws, "build Baron Maine's portrait" (rc_mural_maine x1), reward 5 silver
"""
from __future__ import annotations

import json
from pathlib import Path

MARK = "# own quest probe"
DIST_DIR = Path(__file__).resolve().parent.parent / "Dist" / "RoyalClaws"
LOGS_DIR = Path("/Users/aden/Library/Application Support/Epic/Whiskerwood/Saved/logs")

LETTER, LETTER_TEMPLATE = "letter.rc.probe", "letter.respect"
QUEST, QUEST_TEMPLATE = "quest.rc.probe.v2", "quest.shipyard"

LETTER_VALUES = {
    "ID": LETTER,
    "sender": "claw.captaintama",
    "voiceover": "/Game/Mods/RoyalClaws/Audio/VO_Tama_Mission.VO_Tama_Mission",
    "voiceover_extra": "None",
    "p1_key": "story.common.intro1",
    "p2_key": "rc.ownquest.body",
    "p3_key": "story.common.outro1",
    "p4_key": "None",
}
QUEST_VALUES = {
    "questTitle": "rc.ownquest.title",
    "questDesc": LETTER,
    "demoLocked": "false",
    "issuingFaction": "claws",
    "goal1_type": "BuildingTypeCount",
    "goal1_key": "rc_mural_maine",
    "goal1_count": "1",
    "successAction1": "reward_bricks_small",
    "successAction2": "None",
    "successAction3": "None",
}
STRINGS = {
    "rc.ownquest.title": "Baron Maine: My Likeness (probe)",
    "rc.ownquest.body": "(Own quest probe) A colony that loves its Baron hangs his portrait. Build one portrait of Baron Maine, and I shall send you 5 Silver for the frame.",
}


def text_value(v) -> str:
    """A dump value as the text the WRITE op imports: bools lower case, lists as (a,b), None as None."""
    if isinstance(v, bool):
        return "true" if v else "false"
    if isinstance(v, list):
        return "(" + ",".join(f'"{x}"' if isinstance(x, str) else str(x) for x in v) + ")"
    if v is None:
        return "None"
    return str(v)


def template_row(table_json: str, key: str) -> dict:
    data = json.loads((LOGS_DIR / table_json).read_text(encoding="utf-8"))
    rows = {r["Name"]: r for r in data} if isinstance(data, list) else data
    row = dict(rows[key])
    row.pop("Name", None)
    return row


def row_lines(table: str, key: str, template: dict, values: dict) -> list[str]:
    lines = [f"ADD_ROW\t{table}\t{key}"]
    merged = {col: text_value(v) for col, v in template.items()}
    merged.update(values)
    lines += [f"WRITE\t{table}\t{key}|{col}\t{val}" for col, val in merged.items()]
    return lines


def main() -> None:
    path = DIST_DIR / "startup.txt"
    text = path.read_text(encoding="utf-8")
    if MARK not in text:
        lines = [MARK]
        lines += row_lines("MailManLetters", LETTER, template_row("MailManLetters.json", LETTER_TEMPLATE), LETTER_VALUES)
        lines += row_lines("Quests_Lookup", QUEST, template_row("Quests_Lookup.json", QUEST_TEMPLATE), QUEST_VALUES)
        path.write_text(text.rstrip("\n") + "\n" + "\n".join(lines) + "\n", encoding="utf-8")

    spath = DIST_DIR / "strings.txt"
    slines = spath.read_text(encoding="utf-8").splitlines()
    have = {l.split("\t", 1)[0] for l in slines}
    slines += [f"{k}\t{v}" for k, v in STRINGS.items() if k not in have]
    spath.write_text("\n".join(slines) + "\n", encoding="utf-8")
    print("[own quest probe] letter and quest rows added to", DIST_DIR)


if __name__ == "__main__":
    main()
