#!/usr/bin/env python3
"""API1 probe (test build only): data for the Patch 34 ModAPI probe, on top of the favour probe.

Run last by generate_mod_data.py on the probe branch. Idempotent.

  Test letter:   rc.api1.letter.{p,b,t}.title / .body, sent once per save by QueueMailNotif from the resident Claw.
  Sixth quest:   quest.radient.claw.6 and its letter radient.claw.6, every column copied from slot 5 first, then a
                 clearly marked probe errand for Baron Maine (turn in 10 Coal, small influence reward). Nothing starts
                 it: the probe only watches whether the game offers it among the radiant Claw quests.
"""
from __future__ import annotations

import importlib.util
from pathlib import Path

MARK = "# api1 probe"
HERE = Path(__file__).resolve().parent
spec = importlib.util.spec_from_file_location("oq", HERE / "own_quest_probe_data.py")
oq = importlib.util.module_from_spec(spec)
spec.loader.exec_module(oq)
DIST_DIR = oq.DIST_DIR

QUEST, QUEST_TEMPLATE = "quest.radient.claw.6", "quest.radient.claw.5"
LETTER, LETTER_TEMPLATE = "radient.claw.6", "radient.claw.5"

# Per language: letter title (with {who}), letter body, quest title, quest letter body.
TEXT = {
    "en": ("A Word from {who}",
           "The royal post now runs on time. From today my letters reach you directly, and promptly.",
           "(probe) Baron Maine's Small Errand",
           "(probe) A small errand from Baron Maine: send 10 Coal. This sixth Claw quest only tests whether the game offers it."),
    "de": ("Ein Wort von {who}",
           "Die königliche Post ist jetzt pünktlich. Ab heute erreichen dich meine Briefe direkt und ohne Verzug.",
           "(Test) Baron Maines kleiner Auftrag",
           "(Test) Ein kleiner Auftrag von Baron Maine: Schicke 10 Kohle. Diese sechste Klauen-Quest prüft nur, ob das Spiel sie anbietet."),
    "ja": ("{who}からの一言",
           "王室の郵便は今や時間通りに届く。今日から私の手紙は直接、速やかに届くだろう。",
           "（テスト）メイン男爵のささやかな用事",
           "（テスト）メイン男爵からのささやかな用事：石炭を10送ること。この6番目のクローのクエストは、ゲームが提示するかどうかを確かめるためだけのものです。"),
    "ko": ("{who}의 한마디",
           "이제 왕실 우편이 제시간에 도착한다. 오늘부터 내 편지는 곧바로, 지체 없이 전해질 것이다.",
           "(테스트) 메인 남작의 작은 심부름",
           "(테스트) 메인 남작의 작은 심부름: 석탄 10개를 보내라. 이 여섯 번째 클로 퀘스트는 게임이 제안하는지만 확인합니다."),
    "zh": ("{who}的问候",
           "王室邮政如今准时送达。从今天起，我的信会直接、及时地送到你手中。",
           "（测试）缅因男爵的小差事",
           "（测试）缅因男爵的小差事：送来10份煤炭。这第六个利爪任务只用于测试游戏是否会发布它。"),
}


def strings_for(lang: str, names: dict[str, str]) -> dict[str, str]:
    title, body, qtitle, qbody = TEXT[lang]
    out = {}
    for c in "pbt":
        out[f"rc.api1.letter.{c}.title"] = title.format(who=names.get(f"rc.claw.{c}.name", ""))
        out[f"rc.api1.letter.{c}.body"] = body
    out["rc.api1.q6.title"] = qtitle
    out["rc.api1.q6.body"] = qbody
    return out


def add_strings(path: Path, lang: str) -> None:
    lines = path.read_text(encoding="utf-8").splitlines()
    kv = {l.split("\t", 1)[0]: l.split("\t", 1)[1] for l in lines if "\t" in l}
    have = set(kv)
    lines += [f"{k}\t{v}" for k, v in strings_for(lang, kv).items() if k not in have]
    path.write_text("\n".join(lines) + "\n", encoding="utf-8")


def main() -> None:
    path = DIST_DIR / "startup.txt"
    text = path.read_text(encoding="utf-8")
    if MARK not in text:
        lines = [MARK]
        lines += oq.row_lines("MailManLetters", LETTER, oq.template_row("MailManLetters.json", LETTER_TEMPLATE), {
            "ID": LETTER, "sender": "claw.captaintama",
            "voiceover": "/Game/Mods/RoyalClaws/Audio/VO_Tama_Mission.VO_Tama_Mission", "voiceover_extra": "None",
            "p1_key": "story.common.intro1", "p2_key": "rc.api1.q6.body", "p3_key": "rc.signoff.maine", "p4_key": "None"})
        lines += oq.row_lines("Quests_Lookup", QUEST, oq.template_row("Quests_Lookup.json", QUEST_TEMPLATE), {
            "questTitle": "rc.api1.q6.title", "questDesc": LETTER, "issuingFaction": "claws",
            "goal1_type": "ResourceTurnIn", "goal1_key": "coal", "goal1_count": "10",
            "goal2_type": "None", "goal2_key": "None", "goal2_count": "0",
            "successAction1": "reward_influence_small", "successAction2": "None", "successAction3": "None",
            "failureAction1": "None", "failureAction2": "None", "failureAction3": "None"})
        path.write_text(text.rstrip("\n") + "\n" + "\n".join(lines) + "\n", encoding="utf-8")

    add_strings(DIST_DIR / "strings.txt", "en")
    for lang in ("de", "ja", "ko", "zh"):
        add_strings(DIST_DIR / f"strings_{lang}.txt", lang)
    print("[api1 probe] test letter strings and quest.radient.claw.6 added to", DIST_DIR)


if __name__ == "__main__":
    main()
