#!/usr/bin/env python3
"""Favour and sea-missions probe (test build only), on top of the silver and own-quest probes.

Run last by generate_mod_data.py on the probe branch. Idempotent. Every new row copies all columns from a vanilla row
in the game's own dumps first, then our values are written over them.

  Hidden favour:  rc_favour_persiana, rc_favour_birman, rc_favour_maine (ResourceLookup, copied from pirate_favor:
                  non-physical, no icon), given by ResourceReward rows and taken by ResourceLoss rows.
  Rival pair:     quest.rc.probe.v2 (Maine, build his portrait): 5 silver, +3 Maine, -2 Persiana.
                  quest.rc.persiana.v2 (Persiana, build her portrait): +3 Persiana, -2 Maine.
  Sea missions:   quest.rc.recon.v2 (Birman, find a pirate island): 5 silver, +3 Birman.
                  quest.rc.smuggle.v2 (Maine, smuggle 30, as the vanilla Claw quest): 5 silver, +2 Maine.
  Sign-offs:      each letter closes with its own Claw's sign-off instead of story.common.outro1 (Duke Micalico's).

Penalties are displeasure gains (net favour = favour - displeasure), names and portraits make them readable on cards.
reward_bricks_small pays 5 silver on the silver probe branch.
"""
from __future__ import annotations

import importlib.util
from pathlib import Path

MARK = "# favour probe"
HERE = Path(__file__).resolve().parent
spec = importlib.util.spec_from_file_location("oq", HERE / "own_quest_probe_data.py")
oq = importlib.util.module_from_spec(spec)
spec.loader.exec_module(oq)
DIST_DIR = oq.DIST_DIR
VO = "/Game/Mods/RoyalClaws/Audio/{0}.{0}"

# Cropped face images, not T_Portrait_*: the quest-card painter repaints T_Portrait_* images with the card owner's face.
PORTRAIT = "/Script/Engine.Texture2D'/Game/Mods/RoyalClaws/Murals/{0}.{0}'"
# Hidden favour and displeasure per Claw: (resource, name key, portrait). A penalty is a gain of displeasure, never a
# take: the first favour probe showed a take the player cannot pay cancels the quest's other rewards too.
FAVOUR_RES = [
    ("rc_favour_persiana", "rc.res.favour.p", "T_Face_Persiana"),
    ("rc_favour_birman", "rc.res.favour.b", "T_Face_Birman"),
    ("rc_favour_maine", "rc.res.favour.t", "T_Face_Tama"),
    ("rc_disfavour_persiana", "rc.res.disfavour.p", "T_Face_Persiana"),
    ("rc_disfavour_maine", "rc.res.disfavour.t", "T_Face_Tama"),
    ("rc_recon_token", "rc.res.recon", "T_Face_Birman"),
    ("rc_report_delivered", "rc.res.report", "T_Face_Birman"),
]
GAINS = {  # ActionResults key: (resource, amount)
    "rc_favour_persiana_up3": ("rc_favour_persiana", 3),
    "rc_favour_birman_up3": ("rc_favour_birman", 3),
    "rc_favour_maine_up3": ("rc_favour_maine", 3),
    "rc_favour_maine_up2": ("rc_favour_maine", 2),
    "rc_recon_token_up1": ("rc_recon_token", 1),
    "rc_favour_persiana_down2": ("rc_disfavour_persiana", 2),
    "rc_favour_maine_down2": ("rc_disfavour_maine", 2),
}

LETTERS = {  # key: (sender, VO, body key, sign-off key)
    "letter.rc.persiana": ("claw.dukemicalico", "VO_Persiana_Mission", "rc.fav.persiana.body", "rc.signoff.persiana"),
    "letter.rc.recon": ("claw.birman", "VO_Birman_Mission", "rc.fav.recon.body", "rc.signoff.birman"),
    "letter.rc.smuggle": ("claw.captaintama", "VO_Tama_Q3", "rc.fav.smuggle.body", "rc.signoff.maine"),
    "letter.rc.recon2": ("claw.birman", "VO_Birman_Q2", "rc.fav.recon2.body", "rc.signoff.birman"),
    "letter.rc.recon2.report": ("claw.birman", "VO_Birman_Mission", "rc.fav.recon2.report.body", "rc.signoff.birman"),
}
QUESTS = {  # key: (template, letter, title, goal type, goal key, goal count, rewards)
    "quest.rc.persiana.v2": ("quest.shipyard", "letter.rc.persiana", "rc.fav.persiana.title", "BuildingTypeCount", "rc_mural_persiana", 1,
                          ["rc_favour_persiana_up3", "rc_favour_maine_down2", "None"]),
    "quest.rc.recon.v2": ("quest.radient.pirate.1", "letter.rc.recon", "rc.fav.recon.title", "findIslands", "pirate", 1,
                       ["reward_bricks_small", "rc_favour_birman_up3", "None"]),
    "quest.rc.smuggle.v2": ("quest.radient.claw.5", "letter.rc.smuggle", "rc.fav.smuggle.title", "smuggle", "None", 30,
                         ["reward_bricks_small", "rc_favour_maine_up2", "None"]),
    # Named-island recon: the goal is a hidden token nobody gives, so only the mod completes it (it writes the goal
    # count to 0 when a ship reaches the island it picked, or that island becomes discovered).
    "quest.rc.recon2.v2": ("quest.radient.pirate.1", "letter.rc.recon2", "rc.fav.recon2.title", "ResourceEarned", "rc_recon_token", 1,
                        ["reward_bricks_small", "rc_favour_birman_up3", "None"]),
    # Notice (OK only, like the story's quest.32) the mod starts when a ship reaches the target: dismissing it gives the
    # Recon report, which completes quest.rc.recon2.v2 through the game's own goal check.
    "quest.rc.recon2.report.v2": ("quest.32", "letter.rc.recon2.report", "rc.fav.recon2.report.title", "ResourceEarned", "rc_report_delivered", 0,
                               ["rc_recon_token_up1", "None", "None"]),
}
STRINGS = {
    "rc.signoff.persiana": "With warmest regards from the salon,\\nLady Persiana",
    "rc.signoff.birman": "By order of the Royal Navy,\\nAdmiral Birman",
    "rc.signoff.maine": "Yours in confidence,\\nBaron Maine",
    "rc.fav.persiana.title": "Lady Persiana: A Proper Likeness (probe)",
    "rc.fav.persiana.body": "(Favour probe) Baron Maine has his face on your walls, I hear. Hang mine instead: build one portrait of me, and my court will remember it. The Baron will not be pleased.",
    "rc.fav.recon.title": "Admiral Birman: Reconnaissance (probe)",
    "rc.fav.recon.body": "(Favour probe) Pirates are nesting somewhere in these waters. Sail out and find one of their islands. No need to fight: just mark it on the chart. 5 Silver for your trouble.",
    "rc.fav.recon2.title": "Admiral Birman: Eyes on the Pirates (probe)",
    "rc.fav.recon2.body": "(Recon probe) The island to scout will be named here once the mod has read your sea map.",
    "rc.fav.recon2.report.title": "Admiral Birman: Report Received (probe)",
    "rc.fav.recon2.report.body": "(Recon probe) Your captain's report is on my desk and the charts are updated. Well sailed. Your payment follows with the closing of the mission.",
    "rc.res.favour.p": "Lady Persiana's Favour",
    "rc.res.favour.b": "Admiral Birman's Favour",
    "rc.res.favour.t": "Baron Maine's Favour",
    "rc.res.disfavour.p": "Lady Persiana's Displeasure",
    "rc.res.disfavour.t": "Baron Maine's Displeasure",
    "rc.res.recon": "Recon report",
    "rc.res.report": "Captain's report delivered",
    "rc.fav.smuggle.title": "Baron Maine: A Quiet Run (probe)",
    "rc.fav.smuggle.body": "(Favour probe) A few crates must leave your docks without the Duke's clerks counting them. Smuggle 30 worth of goods, and 5 Silver will find its way to you.",
}

# Regard: net favour (favour minus displeasure) in five bands, shown on the Upcoming Taxes dossier and announced by a
# notice when a Claw's band changes. Band 0..4 = Cold (-3 or less), Cool (-2..-1), Neutral (0..2), Warm (3..5), Devoted (6+).
REGARD_EN = {
    "rc.regard.prefix": "Regard:",
    "rc.regard.band.0": "Cold", "rc.regard.band.1": "Cool", "rc.regard.band.2": "Neutral", "rc.regard.band.3": "Warm", "rc.regard.band.4": "Devoted",
    "rc.mood.p.0.title": "Lady Persiana Is Cold to You",
    "rc.mood.p.0.body": "The salon no longer speaks your colony's name. Lady Persiana has let it be known that her patience with you is spent.",
    "rc.mood.p.1.title": "Lady Persiana Is Displeased",
    "rc.mood.p.1.body": "A note in violet ink: Lady Persiana has heard of your recent choices and finds them rather common.",
    "rc.mood.p.3.title": "Lady Persiana Is Pleased",
    "rc.mood.p.3.body": "Lady Persiana mentions your colony at supper, warmly. Her workshops will remember the favour.",
    "rc.mood.p.4.title": "Lady Persiana Is Devoted to You",
    "rc.mood.p.4.body": "Your colony is the talk of the salon. Lady Persiana counts you among her dearest friends.",
    "rc.mood.b.0.title": "Admiral Birman Is Cold to You",
    "rc.mood.b.0.body": "The Admiralty has struck your colony from its list of reliable ports. Admiral Birman will not say so twice.",
    "rc.mood.b.1.title": "Admiral Birman Is Displeased",
    "rc.mood.b.1.body": "A curt signal from the flagship: Admiral Birman expected better of you.",
    "rc.mood.b.3.title": "Admiral Birman Is Pleased",
    "rc.mood.b.3.body": "Admiral Birman notes your colony as a dependable port. High praise, by naval standards.",
    "rc.mood.b.4.title": "Admiral Birman Is Devoted to You",
    "rc.mood.b.4.body": "The fleet drinks to your colony's health. Admiral Birman trusts you with his charts.",
    "rc.mood.t.0.title": "Baron Maine Is Cold to You",
    "rc.mood.t.0.body": "Baron Maine's friends have stopped calling. That is never a good sign.",
    "rc.mood.t.1.title": "Baron Maine Is Displeased",
    "rc.mood.t.1.body": "Baron Maine sends no letter, only a crate, empty. You understand his meaning.",
    "rc.mood.t.3.title": "Baron Maine Is Pleased",
    "rc.mood.t.3.body": "Baron Maine sends a bottle of something fine and unlabelled. He is pleased with you.",
    "rc.mood.t.4.title": "Baron Maine Is Devoted to You",
    "rc.mood.t.4.body": "Baron Maine calls you a friend of the family. Few hear those words and fewer forget them.",
}
STRINGS.update(REGARD_EN)

LANG_NAMES = {
    "de": {"rc.res.favour.p": "Gunst von Lady Persiana", "rc.res.favour.b": "Gunst von Admiral Birman", "rc.res.favour.t": "Gunst von Baron Maine",
           "rc.res.disfavour.p": "Unmut von Lady Persiana", "rc.res.disfavour.t": "Unmut von Baron Maine", "rc.res.recon": "Aufklärungsbericht", "rc.res.report": "Bericht des Kapitäns überbracht"},
    "ja": {"rc.res.favour.p": "レディ・ペルシアナの寵愛", "rc.res.favour.b": "バーマン提督の寵愛", "rc.res.favour.t": "メイン男爵の寵愛",
           "rc.res.disfavour.p": "レディ・ペルシアナの不興", "rc.res.disfavour.t": "メイン男爵の不興", "rc.res.recon": "偵察報告", "rc.res.report": "船長の報告を届けた"},
    "ko": {"rc.res.favour.p": "레이디 페르시아나의 총애", "rc.res.favour.b": "버만 제독의 총애", "rc.res.favour.t": "메인 남작의 총애",
           "rc.res.disfavour.p": "레이디 페르시아나의 불만", "rc.res.disfavour.t": "메인 남작의 불만", "rc.res.recon": "정찰 보고서", "rc.res.report": "선장의 보고서 전달됨"},
    "zh": {"rc.res.favour.p": "佩尔西安娜夫人的青睐", "rc.res.favour.b": "伯曼上将的青睐", "rc.res.favour.t": "缅因男爵的青睐",
           "rc.res.disfavour.p": "佩尔西安娜夫人的不满", "rc.res.disfavour.t": "缅因男爵的不满", "rc.res.recon": "侦察报告", "rc.res.report": "船长报告已送达"},
}

# Stand-in translations of the regard strings, for review by the translators.
REGARD_L = {
    "de": ["Ansehen:", "Kalt", "Kühl", "Neutral", "Warm", "Ergeben",
           {"0": ("ist Euch gegenüber kalt", "hat mit Euch abgeschlossen."), "1": ("ist verstimmt", "ist mit Euren jüngsten Entscheidungen unzufrieden."),
            "3": ("ist erfreut", "spricht wohlwollend von Eurer Kolonie."), "4": ("ist Euch ergeben", "zählt Euch zu den engsten Freunden.")}],
    "ja": ["評価：", "冷淡", "不満", "普通", "好意", "心酔",
           {"0": ("あなたに冷淡です", "あなたに見切りをつけました。"), "1": ("不機嫌です", "最近のあなたの選択に不満です。"),
            "3": ("喜んでいます", "あなたの植民地を好意的に語っています。"), "4": ("あなたに心酔しています", "あなたを最も親しい友の一人と見なしています。")}],
    "ko": ["평판:", "냉담", "불만", "보통", "호의", "헌신",
           {"0": ("님이 당신에게 냉담합니다", "님이 당신에게 등을 돌렸습니다."), "1": ("님이 불쾌해합니다", "님은 최근 당신의 선택이 못마땅합니다."),
            "3": ("님이 기뻐합니다", "님이 당신의 식민지를 호의적으로 이야기합니다."), "4": ("님이 당신에게 헌신합니다", "님은 당신을 가장 가까운 친구로 여깁니다.")}],
    "zh": ["好感：", "冷淡", "不悦", "中立", "友好", "倾心",
           {"0": ("对你态度冷淡", "已不再理会你的殖民地。"), "1": ("感到不悦", "对你最近的选择很不满意。"),
            "3": ("感到满意", "对你的殖民地赞赏有加。"), "4": ("对你倾心相待", "视你为最亲密的朋友之一。")}],
}
for _lang, (_pre, *_rest) in REGARD_L.items():
    _bands, _moods = _rest[:5], _rest[5]
    _names = LANG_NAMES[_lang]
    _names["rc.regard.prefix"] = _pre
    for _i, _w in enumerate(_bands):
        _names[f"rc.regard.band.{_i}"] = _w


def main() -> None:
    path = DIST_DIR / "startup.txt"
    text = path.read_text(encoding="utf-8")
    if MARK not in text:
        lines = [MARK]
        res_tpl = oq.template_row("ResourceLookup.json", "pirate_favor")
        for key, name, tex in FAVOUR_RES:
            lines += oq.row_lines("ResourceLookup", key, res_tpl, {"stringKey": name, "descriptionKey": name, "Icon": PORTRAIT.format(tex)})
        gain_tpl = oq.template_row("ActionResults.json", "reward_protection_8")
        for key, (res, n) in GAINS.items():
            lines += oq.row_lines("ActionResults", key, gain_tpl, {
                "EffectType": "ResourceReward", "resource1": res, "resourceCt1": str(n),
                "resource2": "None", "resourceCt2": "0", "resource3": "None", "resourceCt3": "0"})
        # Icon keys for the mood notices, one per Claw (cropped faces: the portrait painter leaves T_Face_* alone).
        icon_tpl = oq.template_row("CommonIcons.json", "portrait_claws")
        for code, tex in (("persiana", "T_Face_Persiana"), ("birman", "T_Face_Birman"), ("maine", "T_Face_Tama")):
            lines += oq.row_lines("CommonIcons", f"rc_face_{code}", icon_tpl, {"iconTexture": PORTRAIT.format(tex)})
        letter_tpl = oq.template_row("MailManLetters.json", oq.LETTER_TEMPLATE)
        for key, (sender, vo, body, signoff) in LETTERS.items():
            lines += oq.row_lines("MailManLetters", key, letter_tpl, {
                "ID": key, "sender": sender, "voiceover": VO.format(vo), "voiceover_extra": "None",
                "p1_key": "story.common.intro1", "p2_key": body, "p3_key": signoff, "p4_key": "None"})
        for key, (tpl, letter, title, gtype, gkey, gcount, rewards) in QUESTS.items():
            lines += oq.row_lines("Quests_Lookup", key, oq.template_row("Quests_Lookup.json", tpl), {
                "questTitle": title, "questDesc": letter, "demoLocked": "false", "issuingFaction": "claws",
                "goal1_type": gtype, "goal1_key": gkey, "goal1_count": str(gcount),
                "goal2_type": "None", "goal2_key": "None", "goal2_count": "0",
                "successAction1": rewards[0], "successAction2": rewards[1], "successAction3": rewards[2],
                "failureAction1": "None", "failureAction2": "None", "failureAction3": "None"})
        # The own-quest probe's Maine quest joins the rival pair, and its letter gets Maine's sign-off.
        lines += [
            "WRITE\tMailManLetters\tletter.rc.probe|p3_key\trc.signoff.maine",
            "WRITE\tQuests_Lookup\tquest.rc.probe.v2|successAction2\trc_favour_maine_up3",
            "WRITE\tQuests_Lookup\tquest.rc.probe.v2|successAction3\trc_favour_persiana_down2",
        ]
        path.write_text(text.rstrip("\n") + "\n" + "\n".join(lines) + "\n", encoding="utf-8")

    spath = DIST_DIR / "strings.txt"
    slines = spath.read_text(encoding="utf-8").splitlines()
    have = {l.split("\t", 1)[0] for l in slines}
    slines += [f"{k}\t{v}" for k, v in STRINGS.items() if k not in have]
    spath.write_text("\n".join(slines) + "\n", encoding="utf-8")
    for lang, names in LANG_NAMES.items():
        lpath = DIST_DIR / f"strings_{lang}.txt"
        llines = lpath.read_text(encoding="utf-8").splitlines()
        claw = {l.split("\t", 1)[0]: l.split("\t", 1)[1] for l in llines if l.startswith("rc.claw.") and "\t" in l}
        sep = "" if lang in ("ja", "zh", "ko") else " "
        for c in "pbt":
            who = claw.get(f"rc.claw.{c}.name", "")
            for band, (title, body) in REGARD_L[lang][6].items():
                names[f"rc.mood.{c}.{band}.title"] = f"{who}{'は' if lang == 'ja' else sep}{title}"
                names[f"rc.mood.{c}.{band}.body"] = f"{who}{'は' if lang == 'ja' else sep}{body}"
        lhave = {l.split("\t", 1)[0] for l in llines}
        llines += [f"{k}\t{v}" for k, v in names.items() if k not in lhave]
        lpath.write_text("\n".join(llines) + "\n", encoding="utf-8")
    print("[favour probe] favour resources, rewards, letters and quests added to", DIST_DIR)


if __name__ == "__main__":
    main()
