#!/usr/bin/env python3
"""Generates all data payloads for RoyalClaws v1.7.0:
Instead of AddDataTableRow on ClawsGiftPools (which UModAPI rejects on FClawsGiftPool),
each House directly mutates the 3 existing rows in ClawsGiftPools:
  - Persiana: pool_basic (Full 1.0x), pool_medium (Bonus1 1.15x), pool_advanced (Bonus3 1.50x)
  - Birman:   pool_basic (Full 1.0x), pool_medium (Bonus1 1.25x), pool_advanced (Bonus3 1.65x)
  - Tama:     pool_basic = BLOOD TITHE SACRIFICE POOL (late/half/cantpay!),
              pool_medium = Tama Standard/Bonus1 Tribute (Full 1.10x, Bonus1 1.40x),
              pool_advanced = Tama Heavy Foundry (Bonus3 1.85x)
Uses the exact UE ExportText syntax verified from Whiskerwood's live ClawsGiftPools.json dump.
"""

from __future__ import annotations

import json
import shutil
from pathlib import Path

LOGS_DIR = Path("/Users/aden/Library/Application Support/Epic/Whiskerwood/Saved/logs")
MOD_ROOT = Path(__file__).resolve().parent.parent  # the checkout this script is in (worktrees included)
DIST_DIR = MOD_ROOT / "Dist" / "RoyalClaws"

DIST_DIR.mkdir(parents=True, exist_ok=True)

# Resources the game's Resources.json lists in a live category but that do not
# exist in game: referencing them in a quest, gift pool or preview crashes it.
MISSING_RESOURCES = {"bricks", "candles"}

# Goods the game has switched off (Category drygoods_disabled) that the Claw ports sold in 1.5.0 to 1.7.0. No
# warehouse takes them, so a ship that bought some could not be unloaded. The ports no longer sell them, and
# startup.txt files them under drygoods so that the ones already bought can be stored. Named here, not read from
# Resources.json, because a dump made with the mod on lists them as drygoods.
RELEASED_RESOURCES = ("teaset", "chainshot_cannonball")

with open(LOGS_DIR / "Resources.json") as f:
    # Only resources in live, enabled categories are safe to gift.
    # Categories like "drygoods_disabled" / "Disabled" (amber, amethyst, candles, teaset...)
    # display in the gift UI but crash the game when selected.
    VALID_RESOURCES = {
        r["Name"] for r in json.load(f)
        if r.get("Category") in ("drygoods", "food", "drink") and not r.get("isNonPhysical")
        and r["Name"] not in MISSING_RESOURCES and r["Name"] not in RELEASED_RESOURCES
    }
with open(LOGS_DIR / "WorldEffects.json") as f:
    # Only allow WorldEffects with nDays > 0 so EffectSpawn cards never display "Effect Lasts 0"!
    VALID_EFFECTS = {w["Name"] for w in json.load(f) if w.get("nDays", 0) > 0}

VALID_GUILDS = {"", "None", "guild_engineering", "guild_explorers", "guild_farmers", "guild_miners"}
VALID_EDUCATIONS = {
    "None", "Apprentice", "Master", "Educated", "EducatedApprentice", "EducatedMaster",
    "Schooled", "SchooledApprentice", "SchooledMaster", "Sailor", "Officer", "ApprenticeSailor",
}


def validate_resource(res_id: str) -> None:
    assert res_id in VALID_RESOURCES, f"Invalid resource ID: {res_id}"


def validate_effect(eff_id: str) -> None:
    if eff_id not in ("", "None"):
        assert eff_id in VALID_EFFECTS, f"Invalid worldEffect ID: {eff_id}"


def fmt_agent_param(edu: str = "None", guild: str = "") -> str:
    assert edu in VALID_EDUCATIONS, f"Invalid education: {edu}"
    assert guild in VALID_GUILDS, f"Invalid guild: {guild}"
    b_edu = "True" if edu != "None" else "False"
    b_guild = "True" if guild not in ("", "None") else "False"
    g_str = "" if guild == "None" else guild
    return (
        f'(bOverrideEducation={b_edu},education={edu},'
        f'bOverrideGuild={b_guild},guild="{g_str}",'
        f'bOverrideName=False,Name="")'
    )


# Matches exact UE ExportText format from live ClawsGiftPools.json dump!
def fmt_bundle_choice(title_key: str, counts: dict[str, int]) -> str:
    for r in counts:
        validate_resource(r)
    pairs = ",".join(f'("{r}", {c})' for r, c in counts.items())
    return (
        f'(titleKey="{title_key}",ActionResult=('
        f'resultType=ResourceReward,asCount=0,asEffectToSpawn="",asUnlock="",'
        f'asResourceCollection=(counts=({pairs})),mustHaveResourceToTrigger=False,'
        f'agentSpawnParams=),Chosen=False)'
    )


def fmt_agent_choice(
    title_key: str, result_type: str, as_count: int, params: list[tuple[str, str]], weight: float | None = None
) -> str:
    if params:
        if result_type == "AgentReward":
            assert as_count == len(params), "AgentReward asCount must equal len(params) so GiftOptionContent_Whisker shows Gain N!"
        else:
            assert as_count == 0, "AgentLoss asCount must be 0 when agentSpawnParams is non-empty"
        params_str = "(" + ",".join(fmt_agent_param(edu, guild) for edu, guild in params) + ")"
    else:
        params_str = ""
    return (
        f'(titleKey="{title_key}",ActionResult=('
        f'resultType={result_type},asCount={as_count},asEffectToSpawn="",asUnlock="",'
        f'asResourceCollection=(counts=()),mustHaveResourceToTrigger=False,'
        f'agentSpawnParams={params_str}),Chosen=False'
        # Weight (Patch 35): the roll chance against the pool's other cards (default 1.0).
        + (f',Weight={weight:.6f})' if weight is not None else ')')
    )


def fmt_effect_choice(effect_id: str) -> str:
    validate_effect(effect_id)
    return (
        f'(titleKey="",ActionResult=('
        f'resultType=EffectSpawn,asCount=0,asEffectToSpawn="{effect_id}",asUnlock="",'
        f'asResourceCollection=(counts=()),mustHaveResourceToTrigger=False,'
        f'agentSpawnParams=),Chosen=False)'
    )


def pool_write_ops(
    row_name: str,  # MUST be one of existing rows: pool_basic, pool_medium, pool_advanced
    n_options: int,
    tech_chance: float,
    min_tech: int,
    max_tech: int,
    eff_chance: float,
    min_eff: int,
    max_eff: int,
    preview_res: list[str],
    bundles: list[str],
    effects: list[str],
) -> list[str]:
    assert row_name in ("pool_basic", "pool_medium", "pool_advanced")
    for r in preview_res:
        if r != "Agent":  # "Agent" is the vanilla preview icon for Whisker rewards
            validate_resource(r)
    gen_opts_str = (
        f"(nOptions={n_options},"
        f"percentChanceToShowTechnology={tech_chance:.6f},"
        f"nMinTechnologies={min_tech},nMaxTechnologies={max_tech},"
        f"percentChanceToShowWorldEffect={eff_chance:.6f},"
        f"nMinWorldEffects={min_eff},nMaxWorldEffects={max_eff})"
    )
    preview_str = "(" + ",".join(f'"{r}"' for r in preview_res) + ")"
    bundles_str = "(" + ",".join(bundles) + ")"
    effects_str = "(" + ",".join(fmt_effect_choice(e) for e in effects) + ")" if effects else "()"

    return [
        f"WRITE\tClawsGiftPools\t{row_name}|descriptorKey\tNone",
        f"WRITE\tClawsGiftPools\t{row_name}|generationOptions\t{gen_opts_str}",
        f"WRITE\tClawsGiftPools\t{row_name}|previewResources\t{preview_str}",
        f"WRITE\tClawsGiftPools\t{row_name}|choices_resourceBundles\t{bundles_str}",
        f"WRITE\tClawsGiftPools\t{row_name}|choices_worldEffects\t{effects_str}",
    ]


VOICE_ASSETS = {
    0: "/Game/Mods/RoyalClaws/Audio/VO_Persiana_Mission.VO_Persiana_Mission",
    1: "/Game/Mods/RoyalClaws/Audio/VO_Birman_Mission.VO_Birman_Mission",
    2: "/Game/Mods/RoyalClaws/Audio/VO_Tama_Mission.VO_Tama_Mission",
}

PERSIANA_LETTERS = [  # not written: see the note above the voiceover writes
    "letter.tut1", "letter.tut2", "letter.tut3", "letter.resources",
    "letter.pop1", "letter.pirateattack", "letter.nonegotiate", "letter.respect",
]
BIRMAN_LETTERS = [
    "letter.38", "letter.39", "letter.40", "letter.41", "letter.42",
    "letter.43", "letter.44", "letter.45", "letter.46",
    "radient.claw.1", "radient.claw.2", "radient.claw.3", "radient.claw.4", "radient.claw.5",
]
TAMA_LETTERS = [
    "letter.cotton", "letter.extratax", "letter.pop2", "letter.needwork",
]

startup_lines = [
    "# Pools are written directly onto pool_basic/pool_medium/pool_advanced per active House",
    "# Override Claw mission voiceovers in MailManLetters with custom RoyalClaws audio",
]
# Fixed Claw quest slots. The radiant spawner only ever uses quest.radient.claw.1..5, and a save stores just
# that key, rebuilding the quest from Quests_Lookup on load. So each slot belongs to one Claw permanently and
# its row never changes after startup: every save reloads every Claw mission correctly.
# (slot, house index 0=Persiana 1=Birman 2=Maine, quest number in HOUSE_MISSIONS[house]["quests"], 1-based)
FIXED_QUEST_SLOTS = [
    (1, 0, 1),  # Persiana: Fine Tea for her court salon
    (2, 0, 4),  # Persiana: decorate the colony
    (3, 1, 1),  # Birman: sink a pirate
    (4, 1, 3),  # Birman: sails for the fleet
    (5, 2, 1),  # Maine: coal for the foundries
]
assert sorted(slot for slot, _h, _q in FIXED_QUEST_SLOTS) == [1, 2, 3, 4, 5]
CLAW_VO_NAMES = ("Persiana", "Birman", "Tama")

# PERSIANA_LETTERS are vanilla Duke Micalico letters (sender claw.dukemicalico: the opening tutorial letters and
# "Underground Riches"), so they keep the game's own voice-over. Before 1.3.2 they played VO_Persiana_Mission.
for row in BIRMAN_LETTERS:
    if row.startswith("radient.claw."):
        # The vanilla radiant letter row carries the letter of the Claw that owns this fixed slot. Quests_Lookup
        # keeps its vanilla questDesc (= radient.claw.N), which Ui_MailLetter reads as a MailManLetters ID, so
        # rewriting this row's p2_key and voiceover is how the mission letter shows the Claw's text and audio.
        # sender, p1_key and p3_key stay vanilla (only claw.birman/captaintama/dukemicalico exist as senders).
        slot = int(row.split(".")[-1])
        _s, owner, q_idx = next(t for t in FIXED_QUEST_SLOTS if t[0] == slot)
        h_code = ("p", "b", "t")[owner]
        startup_lines.append(f"WRITE\tMailManLetters\t{row}|p2_key\trc.quest.{h_code}.{q_idx}.body")
        # The VO_<Name>_Q1..5 recordings are generic combat/tribute lines that do not match the live slots' goals
        # (e.g. VO_Persiana_Q1 says "sink a pirate ship" while slot 1 asks for Fine Tea). Each live slot has its
        # own recording, VO_<Name>_Slot<N>, which speaks its rc.quest.{h}.{q}.body above word for word.
        # Re-record a slot whenever its body text changes.
        slot_vo = f"VO_{CLAW_VO_NAMES[owner]}_Slot{slot}"
        startup_lines.append(f"WRITE\tMailManLetters\t{row}|voiceover\t/Game/Mods/RoyalClaws/Audio/{slot_vo}.{slot_vo}")
        startup_lines.append(f"WRITE\tMailManLetters\t{row}|voiceover_extra\tNone")
    elif row in ("letter.40", "letter.41", "letter.42", "letter.43", "letter.44"):
        q_idx = int(row.split(".")[-1]) - 39
        startup_lines.append(f"WRITE\tMailManLetters\t{row}|voiceover\t/Game/Mods/RoyalClaws/Audio/VO_Birman_Q{q_idx}.VO_Birman_Q{q_idx}")
    else:
        startup_lines.append(f"WRITE\tMailManLetters\t{row}|voiceover\t{VOICE_ASSETS[1]}")
for row in TAMA_LETTERS:
    startup_lines.append(f"WRITE\tMailManLetters\t{row}|voiceover\t{VOICE_ASSETS[2]}")

# Pre-arrival letters were dropped: ADD_ROW on MailManLetters leaves no row at runtime (see MODDING_LEARNINGS.md),
# so mod-added letter IDs never resolve. The rows that used to be written here are gone.

# --- Wall murals -------------------------------------------------------------------------------------------------------
# One wall mural per Claw in the Decor menu. The commandlet builds /Game/Mods/RoyalClaws/Murals/BP_RCMural_<Name>; the
# rows use the game's own GridActors / BuildingIcons aliases, as Fancy Decoratives does. Every column except the arrays
# is written, copied from the vanilla smallstatue. Each standing mural gives that Claw +1 Regard (posters +2), to at most
# +5 from decorations (see ApplyMuralDiscount in the commandlet).
# 1.5.2: the murals and posters stay hidden until the colony researches Fabric (MURAL_UNLOCK), as most of them cost
# Fabric. Maine's cost stone, planks and coal, but are gated with the rest so the folder appears all at once. The row's
# unlockPrerequisite locks each building and the Decor folder is hidden while locked (as vanilla does for the Nautical
# and Science folders); the commandlet holds back the portrait quest letters until then too.
MURAL_UNLOCK = "unlock.fabric"
MURALS = [
    # (row, asset name, claw code, house index, icon portrait, decorType, toolbar sort, costs)
    ("rc_mural_persiana", "BP_RCMural_Persiana", "p", 0, "T_Portrait_Persiana", "beauty", 26,
     [("planks", 8), ("Fabric", 4)]),
    ("rc_mural_birman", "BP_RCMural_Birman", "b", 1, "T_Portrait_Birman", "beauty", 27,
     [("planks", 8), ("rope", 4), ("Fabric", 2)]),
    ("rc_mural_maine", "BP_RCMural_Tama", "t", 2, "T_Portrait_Tama", "intimidation", 28,
     [("stone", 8), ("planks", 4), ("coal", 2)]),
]
# Poster murals: 2 wide x 3 high parodies of famous posters (Portraits/T_Poster_<Name>.png). They cost 1.5 times the
# Claw's small mural and count towards the same Regard. Recipes use early to mid-game goods only (vanilla decorations
# cost 1 or 2 Wood, Planks or Bricks; ours carry Regard, so they cost a step more). No bricks: see MISSING_RESOURCES.
POSTERS = [
    # (row, asset name, claw code, house index, decorType, toolbar sort, costs)
    ("rc_poster_persiana", "BP_RCPoster_Persiana", "p", 0, "beauty", 29,
     [("planks", 12), ("Fabric", 6)]),
    ("rc_poster_birman", "BP_RCPoster_Birman", "b", 1, "beauty", 30,
     [("planks", 12), ("rope", 6), ("Fabric", 3)]),
    ("rc_poster_maine", "BP_RCPoster_Tama", "t", 2, "intimidation", 31,
     [("stone", 12), ("planks", 6), ("coal", 3)]),
]
# The murals sit in their own folder in the Decor bar, so more can be added without widening it (the Fancy Decoratives
# pattern): a ToolbarDefinitions row holding one GRIDACTOR_GROUP of MURAL_TOOLBAR_GROUP, and a FOLDER item opening it,
# appended to vanilla toolbar_decor at startup (APPEND_ITEM reads the row live, so other mods' folders stay).
MURAL_TOOLBAR_GROUP = "royal_claws_murals"
MURAL_TOOLBAR_ROW = "toolbar_rc_murals"
_TOOLBAR_HUD = ('HudAction=(action="",paramString="",paramName="",paramInt=0,paramFloat=0.000000,paramGrid=(X=0,Y=0,Z=0),'
                'paramBool=False,paramVector=(X=0.000000,Y=0.000000,Z=0.000000))')


def toolbar_item(item_type: str, loc_key: str = "", icon: str = "None", category: str = "", group: str = "",
                 tint: bool = True, required_unlock: str = "", hide_if_locked: bool = False) -> str:
    return (f'(ItemType={item_type},itemKey="",LocKey="{loc_key}",Icon={icon},{_TOOLBAR_HUD},categoryToOpen="{category}",'
            f'gridActorGroup="{group}",gridActorName="",RequiredUnlock="{required_unlock}",hideIfLocked={hide_if_locked},shouldTintIcon={tint},'
            'hotkeyStr="",showInWheel=True,customTooltip="",associatedShortcutVerb=INVALID)')


# Regard notices (1.5): one icon key per Claw, the Claw's poster (the portrait painter leaves posters alone).
for _code, _tex in (("persiana", "T_Poster_Persiana"), ("birman", "T_Poster_Birman"), ("maine", "T_Poster_Tama")):
    startup_lines.append(f"ADD_ROW\tCommonIcons\trc_face_{_code}")
    startup_lines.append(f"WRITE\tCommonIcons\trc_face_{_code}|iconTexture\t/Script/Engine.Texture2D'/Game/Mods/RoyalClaws/Murals/{_tex}.{_tex}'")
    startup_lines.append(f"WRITE\tCommonIcons\trc_face_{_code}|defaultColor\t(B=0,G=0,R=0,A=0)")
# The resident Claw's face for the next Claw notice (1.5.0): houseN.txt rewrites it as the Claws rotate. The game's
# own portrait_claws row is left alone, so Duke Micalico's letters keep his portrait.
startup_lines.append("ADD_ROW\tCommonIcons\trc_face_resident")
startup_lines.append("WRITE\tCommonIcons\trc_face_resident|iconTexture\t/Script/Engine.Texture2D'/Game/Mods/RoyalClaws/Portraits/T_Portrait_Persiana.T_Portrait_Persiana'")
startup_lines.append("WRITE\tCommonIcons\trc_face_resident|defaultColor\t(B=0,G=0,R=0,A=0)")
# The weasel supplier's portrait (1.5) on both supply ships, through the game's per-ship portrait rows. The texture
# is imported as T_Supplier_Weasel (from Portraits/T_Portrait_Weasel.png): a "T_Portrait_" name would look like a Claw
# portrait to the live portrait painter, which swaps those for the visiting Claw. portrait_weasels is left alone, as
# pirate ships fall back to it.
for _ship in ("SUPPLY_SHIP_EMBARK", "SUPPLY_SHIP_TRADE"):
    startup_lines.append(f"ADD_ROW\tCommonIcons\tportrait_{_ship}")
    startup_lines.append(f"WRITE\tCommonIcons\tportrait_{_ship}|iconTexture\t/Script/Engine.Texture2D'/Game/Mods/RoyalClaws/Portraits/T_Supplier_Weasel.T_Supplier_Weasel'")
    startup_lines.append(f"WRITE\tCommonIcons\tportrait_{_ship}|defaultColor\t(B=0,G=0,R=0,A=0)")
startup_lines.append(f"ADD_ROW\tToolbarDefinitions\t{MURAL_TOOLBAR_ROW}")
startup_lines.append(f"WRITE\tToolbarDefinitions\t{MURAL_TOOLBAR_ROW}|toolbarItems\t({toolbar_item('GRIDACTOR_GROUP', group=MURAL_TOOLBAR_GROUP)})")
startup_lines.append("APPEND_ITEM\tToolbarDefinitions\ttoolbar_decor|toolbarItems\t" + toolbar_item(
    "FOLDER", loc_key="rc.toolbar.murals", category=MURAL_TOOLBAR_ROW, tint=False,
    required_unlock=MURAL_UNLOCK, hide_if_locked=True,
    icon="\"/Script/Engine.Texture2D'/Game/Mods/RoyalClaws/Portraits/T_Portrait_Persiana.T_Portrait_Persiana'\""))
_MURAL_ITEMS = [
    (_row, _asset, f"rc.mural.{_code}", _house, f"/Game/Mods/RoyalClaws/Portraits/{_portrait}.{_portrait}", _decor, _sort,
     _costs)
    for _row, _asset, _code, _house, _portrait, _decor, _sort, _costs in MURALS
] + [
    (_row, _asset, f"rc.poster.{_code}", _house,
     f"/Game/Mods/RoyalClaws/Murals/T_Poster_{_asset.split('_')[-1]}.T_Poster_{_asset.split('_')[-1]}", _decor, _sort,
     _costs)
    for _row, _asset, _code, _house, _decor, _sort, _costs in POSTERS
]
for _row, _asset, _key, _house, _icon, _decor, _sort, _costs in _MURAL_ITEMS:
    for _res, _ct in _costs:
        assert _res in VALID_RESOURCES, f"Mural {_row} costs {_res}, which is not a live resource"
    _cost_cols = []
    for _i in range(4):
        _res, _ct = _costs[_i] if _i < len(_costs) else ("None", 0)
        _cost_cols += [(f"cost{_i + 1}", _res), (f"ct{_i + 1}", str(_ct))]
    _cols = [
        ("GridActor", f"/Script/Engine.BlueprintGeneratedClass'/Game/Mods/RoyalClaws/Murals/{_asset}.{_asset}_C'"),
        ("stringKey", f"{_key}.name"),
        ("Description", f"{_key}.desc"),
        *_cost_cols,
        ("unlockPrerequisite", MURAL_UNLOCK),
        ("toolbarGroup", MURAL_TOOLBAR_GROUP), ("toolbarGroupSort", str(_sort)),
        ("useCustomIcon", "true"),
        ("Icon", f"/Script/Engine.Texture2D'{_icon}'"),
        ("detailCue", "None"), ("structureType", "aesthetic"), ("maxAgents_contextual", "0"), ("asHouseTier", "0"),
        ("asIndustryDef", "None"), ("maxHealth", "1"), ("minMaintenanceInterval", "0"),
        ("workerColor", "(B=255,G=255,R=255,A=255)"), ("limitOne", "false"), ("customBuildCue", "None"),
        ("requiresConstruction", "false"), ("decorType", _decor), ("guildSpecialty", "None"), ("hardLabor", "false"),
        ("industrialLabor", "false"), ("constructionTime", "0"), ("catalyst", "None"), ("norefund", "false"),
        ("randomlyRotate", "false"), ("refundRule", "fullrefund"),
        # quality matches the beauty power of the Decorative component (1 portrait, 2 poster), as vanilla beauty decor
        # does; the vanilla intimidating statue has 0.
        ("quality", "0" if _decor == "intimidation" else ("2" if _row.startswith("rc_poster") else "1")),
        ("TooltipTags", '("tag.intimidating")' if _decor == "intimidation" else '("tag.decorative")'), ("isDraggableWall", "false"),
    ]
    startup_lines.append(f"ADD_ROW\tGridActors\t{_row}")
    for _col, _val in _cols:
        startup_lines.append(f"WRITE\tGridActors\t{_row}|{_col}\t{_val}")
    startup_lines.append(f"ADD_ROW\tBuildingIcons\t{_row}")
    startup_lines.append(
        f"WRITE\tBuildingIcons\t{_row}|Icon\t/Script/Engine.Texture2D'{_icon}'")

# --- The Claws' island missions (1.5) --------------------------------------------------------------------------------
# New rows copy every column from a vanilla row in the game's own dumps first (an ADD_ROW with columns left unwritten
# leaves no usable row), then our values are written over them. BP_MapLoad (RcMissionStart_<c> / RcMissionPoll_<c>)
# starts the quests with the game's dev_startQuest HUD action and writes the letter text into rc.m<c>.letter at runtime.
# c is the house index: 0 Lady Persiana, 1 Admiral Birman, 2 Baron Maine.
#   quest.rc.m<c>.pirate.1..5  clear a pirate island: 20 gold bars and 1 Letter of Recommendation (reward_rc_m<c>_gold)
#   quest.rc.m<c>.empty.1..5   claim an empty island: no gold
#   Keys rotate so a refused offer can be made again. Both are completed by the hidden token rc_m<c>_token, which the
#   OK-only notice quest.rc.m<c>.report gives when the mod sees the island taken. The +5 Regard is written by the mod.
# Senders: the vanilla Claw senders the house letters already use (claw.dukemicalico for Persiana, claw.captaintama for
# Maine). Each letter has its own recording (English); other languages play the Claw's Mission recording for now.
def _dump_rows(table_json: str) -> dict:
    with open(LOGS_DIR / table_json, encoding="utf-8") as f:
        data = json.load(f)
    return {r["Name"]: r for r in data} if isinstance(data, list) else data


def _cell(v) -> str:
    if isinstance(v, bool):
        return "true" if v else "false"
    if isinstance(v, list):
        return "(" + ",".join(f'"{x}"' if isinstance(x, str) else str(x) for x in v) + ")"
    return "None" if v is None else str(v)


def _copied_row(table: str, key: str, template: dict, values: dict[str, str]) -> list[str]:
    merged = {col: _cell(v) for col, v in template.items() if col != "Name"}
    for col in values:
        assert col in merged, f"{table} has no column {col}"
    merged.update(values)
    return [f"ADD_ROW\t{table}\t{key}"] + [f"WRITE\t{table}\t{key}|{col}\t{val}" for col, val in merged.items()]


_RES = _dump_rows("ResourceLookup.json")
_ACT = _dump_rows("ActionResults.json")
_LET = _dump_rows("MailManLetters.json")
_QST = _dump_rows("Quests_Lookup.json")
MISSION_CLAWS = (
    # (house, sender, poster texture, port trades: offers + wants, as in the commandlet's MissionClaws)
    (0, "claw.dukemicalico", "T_Poster_Persiana", ("bedding", "furniture", "clothes", "finetea", "goldbar", "cotton", "tealeaves", "wood", "flax")),
    (1, "claw.birman", "T_Poster_Birman", ("iron_cannonball", "stone_cannonball", "bronze_cannonball", "sail", "rope",
                                           "cannonframes", "goldbar", "ironore", "stone", "flax", "wood")),
    (2, "claw.captaintama", "T_Poster_Tama", ("bronze", "steel", "ironbar", "steelplates", "ironore", "copperore", "tinore", "coal", "goldbar")),
)
# Lets ships that bought the switched-off goods before 1.7.1 unload them (see RELEASED_RESOURCES).
for _r in RELEASED_RESOURCES:
    startup_lines.append(f"WRITE\tResourceLookup\t{_r}|Category\tdrygoods")
MISSION_GOLD_BARS = 20
# With the gold, a cleared pirate island pays a Letter of Recommendation (a quest reward, so a fixed count: the game
# scales only gift-card goods with population). Claiming an empty island pays neither.
MISSION_LETTER = "claw_letterofrecomendation"
MISSION_LETTERS = 1
VO_LANG_FALLBACK: dict[str, str] = {}  # English-only recording -> the recording other languages play instead
_M_QUEST = {"demoLocked": "false", "issuingFaction": "claws", "daysToComplete": "0", "useLocalTracking": "false",
            "goal2_type": "None", "goal2_key": "None", "goal2_count": "0",
            "failureAction1": "None", "failureAction2": "None", "failureAction3": "None"}
for _c, _sender, _poster, _trades in MISSION_CLAWS:
    _icon = f"/Script/Engine.Texture2D'/Game/Mods/RoyalClaws/Murals/{_poster}.{_poster}'"
    for _key, _name in ((f"rc_m{_c}_token", f"rc.res.m{_c}token"), (f"rc_m{_c}_report", f"rc.res.m{_c}report")):
        startup_lines += _copied_row("ResourceLookup", _key, _RES["pirate_favor"], {"stringKey": _name, "descriptionKey": _name, "Icon": _icon})
    startup_lines += _copied_row("ActionResults", f"reward_rc_m{_c}_gold", _ACT["reward_protection_8"], {
        "EffectType": "ResourceReward", "resource1": "goldbar", "resourceCt1": str(MISSION_GOLD_BARS),
        "resource2": MISSION_LETTER, "resourceCt2": str(MISSION_LETTERS), "resource3": "None", "resourceCt3": "0"})
    startup_lines += _copied_row("ActionResults", f"reward_rc_m{_c}_token", _ACT["reward_protection_8"], {
        "EffectType": "ResourceReward", "resource1": f"rc_m{_c}_token", "resourceCt1": "1",
        "resource2": "None", "resourceCt2": "0", "resource3": "None", "resourceCt3": "0"})
    # One letter row per recording: the pirate and empty offers show the same runtime text (rc.m<c>.letter) but each
    # has its own voice-over, which names no island (VO_<Claw>_MPirate / MEmpty / MReport, English only so far).
    _vo = CLAW_VO_NAMES[_c]
    for _key, _body, _line in ((f"letter.rc.m{_c}", f"rc.m{_c}.letter", "MPirate"), (f"letter.rc.m{_c}.empty", f"rc.m{_c}.letter", "MEmpty"),
                               (f"letter.rc.m{_c}.report", f"rc.m{_c}.report.body", "MReport")):
        _asset = f"VO_{_vo}_{_line}"
        VO_LANG_FALLBACK[_asset] = f"VO_{_vo}_Mission"
        startup_lines += _copied_row("MailManLetters", _key, _LET["radient.claw.3"], {
            "ID": _key, "sender": _sender, "voiceover": f"/Game/Mods/RoyalClaws/Audio/{_asset}.{_asset}", "voiceover_extra": "None",
            "p1_key": "story.common.intro1", "p2_key": _body, "p3_key": "None", "p4_key": "None"})
    for _kind, _gold in (("pirate", f"reward_rc_m{_c}_gold"), ("empty", "None")):
        for _n in range(1, 6):
            startup_lines += _copied_row("Quests_Lookup", f"quest.rc.m{_c}.{_kind}.{_n}", _QST["quest.radient.claw.3"], {
                **_M_QUEST, "questTitle": f"rc.m{_c}.title.{_kind}", "questDesc": f"letter.rc.m{_c}" + ("" if _kind == "pirate" else ".empty"),
                "goal1_type": "ResourceEarned", "goal1_key": f"rc_m{_c}_token", "goal1_count": "1",
                "successAction1": _gold, "successAction2": "None", "successAction3": "None"})
    startup_lines += _copied_row("Quests_Lookup", f"quest.rc.m{_c}.report", _QST["quest.32"], {
        **_M_QUEST, "questTitle": f"rc.m{_c}.report.title", "questDesc": f"letter.rc.m{_c}.report",
        "goal1_type": "ResourceEarned", "goal1_key": f"rc_m{_c}_report", "goal1_count": "0",
        "successAction1": f"reward_rc_m{_c}_token", "successAction2": "None", "successAction3": "None"})
    for _r in _trades:
        assert _r in VALID_RESOURCES, f"Claw {_c}'s port trades {_r}, which is switched off or not in the game"
    assert _sender in {str(r.get("sender")) for r in _LET.values()}, f"no vanilla letter uses sender {_sender}"

# --- The Claws' portrait quests (1.5.1) -----------------------------------------------------------------------------
# Players did not know the murals exist, so a Claw whose tax ship docks while the colony has none of their murals or
# posters asks for two portraits: Regard 2, Cordial, the first tier (+5% goods value). The quest's goal is the game's
# own BuildingTypeCount on the Claw's mural row (it counts murals placed while the quest runs); the reward is 1 Gold
# Bar in all (1.6.0, Aden 21 Dec; was 2). BP_MapLoad (RcMissionPoll_<c>) starts it with dev_startQuest, once per save, and offers it again
# at a later visit if it was refused (keys rotate quest.rc.w<c>.1..5, as the island missions' do). If the island
# mission is due on the same visit, the portrait quest goes first and the mission waits for the next visit.
# Letters: the Claw's own sender and recording, VO_<Claw>_Murals, which reads the letter without its sign-off.
PORTRAIT_QUEST_COUNT = 2
PORTRAIT_QUEST_GOLD = 1
_PORTRAIT_COSTS = {0: [("planks", 8), ("Fabric", 4)], 1: [("planks", 8), ("rope", 4), ("Fabric", 2)], 2: [("stone", 8), ("planks", 4), ("coal", 2)]}
for _row, _asset, _code, _house, _portrait, _decor, _sort, _costs in MURALS:
    # The letters quote these costs word for word: change the letters (and their recordings) with the recipes.
    assert _costs == _PORTRAIT_COSTS[_house], f"{_row} costs changed: update rc.w{_house}.body in every language"
startup_lines += _copied_row("ActionResults", "reward_rc_w_gold", _ACT["reward_protection_8"], {
    "EffectType": "ResourceReward", "resource1": "goldbar", "resourceCt1": str(PORTRAIT_QUEST_GOLD),
    "resource2": "None", "resourceCt2": "0", "resource3": "None", "resourceCt3": "0"})
for _c, _sender, _poster, _trades in MISSION_CLAWS:
    _mural_row = MURALS[_c][0]
    _asset = f"VO_{CLAW_VO_NAMES[_c]}_Murals"
    startup_lines += _copied_row("MailManLetters", f"letter.rc.w{_c}", _LET["radient.claw.3"], {
        "ID": f"letter.rc.w{_c}", "sender": _sender, "voiceover": f"/Game/Mods/RoyalClaws/Audio/{_asset}.{_asset}", "voiceover_extra": "None",
        "p1_key": "story.common.intro1", "p2_key": f"rc.w{_c}.body", "p3_key": "None", "p4_key": "None"})
    for _n in range(1, 6):
        startup_lines += _copied_row("Quests_Lookup", f"quest.rc.w{_c}.{_n}", _QST["quest.shipyard"], {
            **_M_QUEST, "questTitle": f"rc.w{_c}.title", "questDesc": f"letter.rc.w{_c}",
            "goal1_type": "BuildingTypeCount", "goal1_key": _mural_row, "goal1_count": str(PORTRAIT_QUEST_COUNT),
            "successAction1": "reward_rc_w_gold", "successAction2": "None", "successAction3": "None"})

# --- Survivors of a failed colony (1.5.2) ---------------------------------------------------------------------------
# When a Claw's tax ship docks, Cannon Production is granted and the colony holds 3+ Letters of Recommendation, that Claw offers the
# survivors of a failed colony: hand over 1 Letter (ResourceTurnIn, as the vanilla quest.radient.claw.1 does with fine
# tea) for 3 whiskers of the Claw's guild and education (AgentReward with both overridden). BP_MapLoad
# (RcMissionPoll_<c>) starts quest.rc.s<c>.<n> with dev_startQuest once per visit; a refused or ignored offer comes
# back at the next visit, and once the whiskers are delivered the offer can be made again. Keys rotate 1..10 by
# offers made so far. Each letter has its own recording, VO_<Claw>_Survivors (1.5.3), which leaves out the sign-off.
# Once the whiskers arrive, BP_MapLoad (RcTraitApply) gives them nosmell and the Claw's own trait (Persiana diligent,
# Birman swift, Maine strongshoulders) and takes off the bad traits it can: the letters say so.
SURVIVOR_LETTER = "claw_letterofrecomendation"
SURVIVOR_COUNT = 3
SURVIVOR_PRICE = 1  # Letters of Recommendation for the three whiskers.
# 1.6.0: BP_MapLoad offers only once the base game has granted Cannon Production (unlock.cannonDefenses) and while the
# colony holds 3 or more Letters, so spending 1 never takes it below the 2 the base game's Claw phase reads.
# (guild, education): the education names are the game's EAgentEducation values.
SURVIVOR_GUILDS = {0: ("guild_farmers", "EducatedMaster"), 1: ("guild_explorers", "MasterSailor"), 2: ("guild_miners", "Master")}
SURVIVOR_KEYS = 10
assert SURVIVOR_LETTER in _RES, "Letters of Recommendation are not in ResourceLookup"
assert _QST["quest.radient.claw.1"]["goal1_type"] == "ResourceTurnIn", "the turn-in quest template changed"
for _c, _sender, _poster, _trades in MISSION_CLAWS:
    _g, _edu = SURVIVOR_GUILDS[_c]
    startup_lines += _copied_row("ActionResults", f"reward_rc_s{_c}", _ACT["reward_agent_master_generic"], {
        "asCount": str(SURVIVOR_COUNT),
        # One spawn-params entry per whisker: with a single entry only the first whisker took the education and guild
        # (1.5.2 test: Birman's reward gave one Master Sailor explorer and two random whiskers).
        "agentSpawnParams": "(" + ",".join([f'(bOverrideEducation=True,education={_edu},bOverrideGuild=True,guild="{_g}",bOverrideName=False,Name="")'] * SURVIVOR_COUNT) + ")"})
    _asset = f"VO_{CLAW_VO_NAMES[_c]}_Survivors"
    startup_lines += _copied_row("MailManLetters", f"letter.rc.s{_c}", _LET["radient.claw.3"], {
        "ID": f"letter.rc.s{_c}", "sender": _sender, "voiceover": f"/Game/Mods/RoyalClaws/Audio/{_asset}.{_asset}", "voiceover_extra": "None",
        "p1_key": "story.common.intro1", "p2_key": f"rc.s{_c}.body", "p3_key": "None", "p4_key": "None"})
    for _n in range(1, SURVIVOR_KEYS + 1):
        startup_lines += _copied_row("Quests_Lookup", f"quest.rc.s{_c}.{_n}", _QST["quest.radient.claw.1"], {
            **_M_QUEST, "demoLocked": "false", "questTitle": f"rc.s{_c}.title", "questDesc": f"letter.rc.s{_c}",
            "goal1_type": "ResourceTurnIn", "goal1_key": SURVIVOR_LETTER, "goal1_count": str(SURVIVOR_PRICE),
            "successAction1": f"reward_rc_s{_c}", "successAction2": "None", "successAction3": "None"})

# --- The Claws' drinks (tavern step 1) --------------------------------------------------------------------------------
# One drink per Claw, brewed from a crop the colony already grows, at the vanilla Stewery (Aden's pick), and drunk the way tea is: each
# has a ResourceLookup row (category drink, copied from finetea), a recipe (IndustryRecipes), its own research
# (unlocks), a Drinks_Lookup row (copied from drink_finetea) and a mood thought (AgentThoughts, copied from
# thought.drink.finetea; useResourceData shows the drink's own name and icon). The recipes are appended to the
# buildings' supportedIndustryRecipes in both building tables (Whisker Church appends its wine to GridDefsSync).
# Keys start rc_ so they never meet Whisker Church's "berrywine".
# Step 2: a drink with a work buff gets its own AgentModifiers row (copied from the bread meal's, so it expires the way
# meal buffs do and shows the drink's name and icon), named in its Drinks_Lookup row. Aden 17 Dec: beer +1 carry, gin
# +15% speed, wine none (it gives the most mood). Every drink keeps a modifier row (tavern11): the class favour below
# finds who has drunk a Claw's drink by that drink's active modifier. 1.7 (Aden 28 Dec, "a little extra, just to make it
# slightly better than tea"): wine +10 productivityMod, the game's Work Speed (as stew, smoked fish, basic rations and the
# Inspired and Diligent bonuses), so its row is visible now too.
# Approval per difficulty is (Cozy, Default, Hard, Dire); tea is (3, 3, 2, 1), Fine tea (6, 5, 3, 2).
# Each drink has its own subcategory (subcat.<resource>), and each Claw's tavern stocks only its own (see the taverns below).
DRINKS = [
    # (resource, claw house, icon, building, recipe inputs, output count, recipe time, recipe template,
    #  unlock prerequisites, research tier, science cost, trade value, drink quality order, approval,
    #  work buff as (productivity %, speed %, carry) or None)
    ("rc_mainerbeer", 2, "T_Drink_MainerBeer", "stewery", [("wheat", 2), ("fuel", 1), ("fluid_water", 5)], 8, 144,
     "recipe.stewery", ["unlock.stewery", "unlock.mill"], 1, 55, 13, 28, (4, 4, 2, 1), (0, 0, 1)),
    ("rc_persianawine", 0, "T_Drink_PersianaWine", "stewery", [("berries", 3), ("fuel", 1)], 8, 144,
     "recipe.stewery", ["unlock.stewery"], 1, 55, 21, 33, (6, 5, 3, 2), (10, 0, 0)),
    ("rc_admiraltygin", 1, "T_Drink_AdmiraltyGin", "stewery", [("flax", 2), ("spice", 1), ("fuel", 1)], 8, 144,
     "recipe.stewery", ["unlock.stewery", "unlock.flaxspinner"], 2, 89, 34, 30, (5, 4, 3, 1), (0, 15, 0)),
]
# 1.7 (Aden 28 Dec, new game: tea got there first and outcompeted the tavern drinks): Maine's beer and Persiana's wine
# research sit in Soup's tier (1, the Soup Kitchen's own 55 science), Birman's gin one tier after (2, 89). The gin no
# longer waits for Spice (a tier 3 farm research); it still needs spice to brew, so it is brewed once Spice is grown.
# Each drink's research also unlocks its Claw's tavern (TAVERNS below), so the taverns come with their drinks.
DRINK_STRINGS = {
    "subcat.rc_mainerbeer": "Baron Maine's Drink",
    "subcat.rc_persianawine": "Lady Persiana's Drink",
    "subcat.rc_admiraltygin": "Admiral Birman's Drink",
    "resource.rc_mainerbeer": "Mainer Beer",
    "resource.desc.rc_mainerbeer": "Baron Maine's foundry beer, brewed from wheat at the Soup Kitchen. A pint lifts a Whisker's mood and lets them carry 1 more for a while.",
    "resource.rc_persianawine": "Persiana's Berry Wine",
    "resource.desc.rc_persianawine": "Lady Persiana's favourite, pressed from berries at the Soup Kitchen and served in her salon. Lifts a Whisker's mood as much as Fine Tea and makes them work 10% faster for a while.",
    "resource.rc_admiraltygin": "Admiralty Gin",
    "resource.desc.rc_admiraltygin": "Admiral Birman's navy gin, distilled from flax and spice at the Soup Kitchen. Lifts a Whisker's mood and makes them 15% faster for a while.",
}
_THO = _dump_rows("AgentThoughts.json")
_DRK = _dump_rows("Drinks_Lookup.json")
_REC = _dump_rows("IndustryRecipes.json")
_UNL = _dump_rows("unlocks.json")
_CAT = _dump_rows("ResourceCategoryInfo.json")
_BLD = _dump_rows("GridActors.json")
_MOD = _dump_rows("AgentModifiers.json")
for _i, (_res, _house, _icon, _bld, _ins, _out, _time, _rtpl, _pre, _tier, _cost, _value, _quality, _approval, _buff) in enumerate(DRINKS):
    # The game's dumps list our own rows once a build with them has loaded, so only the rc_ prefix is checked here.
    assert _res.startswith("rc_"), f"{_res}: drink keys start rc_ (Whisker Church already uses berrywine)"
    assert len(_ins) <= 4 and all(r in _RES for r, _ct in _ins), f"{_res}: unknown recipe input"
    assert all(u in _UNL for u in _pre), f"{_res}: unknown unlock prerequisite"
    assert _bld in _BLD and _BLD[_bld]["structureType"] == "Industry", f"{_res}: {_bld} is not an industry building"
    _recipe, _unlock, _thought = f"recipe.rc.{_res[3:]}", f"unlock.rc.{_res[3:]}", f"thought.drink.{_res}"
    startup_lines += _copied_row("ResourceCategoryInfo", f"subcat.{_res}", _CAT["subcat.tea"], {"SortPriority": str(278 + _i)})
    startup_lines += _copied_row("ResourceLookup", _res, _RES["finetea"], {
        "stringKey": f"resource.{_res}", "descriptionKey": f"resource.desc.{_res}",
        "Icon": f"/Script/Engine.Texture2D'/Game/Mods/RoyalClaws/Drinks/{_icon}.{_icon}'",
        "subCategory": f"subcat.{_res}", "baseTradeValue": str(_value), "SortOrder": str(30 + _i)})
    _in_cols: dict[str, str] = {}
    for _n in range(4):
        _r, _ct = _ins[_n] if _n < len(_ins) else ("None", 0)
        _in_cols |= {f"in{_n + 1}": _r, f"inCt{_n + 1}": str(_ct)}
    startup_lines += _copied_row("IndustryRecipes", _recipe, _REC[_rtpl], {
        "recipeTime": str(_time), **_in_cols, "out1": _res, "outCt1": str(_out), "out2": "None", "outCt2": "0",
        "out3": "None", "outCt3": "0", "RequiredUnlock": _unlock, "hideUnlessUnlocked": "true"})
    startup_lines += _copied_row("unlocks", _unlock, _UNL["unlock.jampastry"], {
        "useGridActorForLoc": "false", "Title": f"resource.{_res}", "Description": f"resource.desc.{_res}",
        "demoLocked": "false", "giftable": "false", "giftPool": "0", "researchable": "true",
        "scienceCost": str(_cost), "researchTier": str(_tier), "subCategory": "techCategory.foodProduction",
        "associatedGridActor": _bld, "prerequisiteUnlocks": _cell(_pre), "tierSortOrder": str(70 + 2 * _i),
        "associatedRecipe": _recipe})
    startup_lines += _copied_row("AgentThoughts", _thought, _THO["thought.drink.finetea"], dict(zip(
        ("approvalCozy", "approvalDefault", "approvalHard", "approvalDire"), map(str, _approval))))
    # Every drink has a modifier (the class favour needs one to see who drank it); one with no work buff is hidden.
    _modifier = f"mod.drink.{_res}"
    startup_lines += _copied_row("AgentModifiers", _modifier, _MOD["mod.meal.bread"], {
        **dict(zip(("productivityMod", "speedMod", "carryMod"), map(str, _buff))), "hiddenMod": "false" if any(_buff) else "true"})
    startup_lines += _copied_row("Drinks_Lookup", f"drink_{_res}", _DRK["drink_finetea"], {
        "qualityOrder": str(_quality), "associatedResource": _res, "associatedModifier": _modifier, "associatedThought": _thought})
    for _table in ("GridActors", "GridDefsSync"):
        startup_lines.append(f'APPEND_ITEM\t{_table}\t{_bld}|supportedIndustryRecipes\t"{_recipe}"')

# --- The Claws' favour (tavern11) ------------------------------------------------------------------------------------
# Aden 18 Dec: each Claw's drink pleases one kind of Whisker more. BP_MapLoad's RcFavourPass (about once an in-game
# hour) walks every whisker and, for one who has that drink's modifier active and is of the Claw's kind, adds the
# Claw's favour thought (AddThoughtToWhisker, no stacking). The kinds, as the game stores them (guild name, or an
# education bit read from the education's name), are wired in the commandlet (FavourKinds); keep the two in step.
#   beer: Miners Guild, Apprentice, Craftsmaster;  wine: Farmers Guild, Educated;  gin: Explorers Guild, Sailor (and Officer).
# Each thought copies the vanilla thought.favFood row (+2 on every difficulty) with the drink's icon.
FAVOUR_APPROVAL = 2
FAVOUR_STRINGS = {
    "thought.rc.tavernfavour.rc_mainerbeer": "Baron Maine's Favourite",
    "thought.desc.rc.tavernfavour.rc_mainerbeer": "A pint of Mainer Beer suits a miner, an apprentice or a craftsmaster down to the ground.",
    "thought.rc.tavernfavour.rc_persianawine": "Lady Persiana's Favourite",
    "thought.desc.rc.tavernfavour.rc_persianawine": "Persiana's Berry Wine is wasted on most, but a farmer or an educated Whisker can taste the berries.",
    "thought.rc.tavernfavour.rc_admiraltygin": "The Admiral's Favourite",
    "thought.desc.rc.tavernfavour.rc_admiraltygin": "Admiralty Gin is the explorer's and the sailor's drink, and it tastes of the sea.",
}
for _res, _house, _icon, *_rest in DRINKS:
    _key = f"thought.rc.tavernfavour.{_res}"
    assert _key in FAVOUR_STRINGS and f"thought.desc.rc.tavernfavour.{_res}" in FAVOUR_STRINGS, f"{_res}: favour strings missing"
    startup_lines += _copied_row("AgentThoughts", _key, _THO["thought.favFood"], {
        "Icon": f"/Script/Engine.Texture2D'/Game/Mods/RoyalClaws/Drinks/{_icon}.{_icon}'", "tintIcon": "false",
        "DisplayName": _key, "Description": f"thought.desc.rc.tavernfavour.{_res}", "useResourceData": "false",
        **{c: str(FAVOUR_APPROVAL) for c in ("approvalCozy", "approvalDefault", "approvalHard", "approvalDire")}})

# --- The Claws' taverns (tavern step 3, placeholder model) ------------------------------------------------------------
# Aden 17 Dec: no separate brewery (the drinks stay at the Soup Kitchen). Each Claw has a tavern that pours only that
# Claw's drink. The game cannot stock two drinks it does not know: UFoodDistributor::GetSupplyDeficits ranks an eatery's
# shortages with a fixed list of the vanilla foods, tea and fine tea, and crashes on any other resource once two drinks
# are short (tavern8, 17 Dec), and food shortages are ranked with them. With one item there is nothing to rank. So each
# tavern row copies the vanilla fancyEatery row (1.7: but unlocks with its Claw's drink research, not the Dining Hall's), and the commandlet's BP_RCTavern_<house> construction
# script empties its FoodDistributor's subcategories and adds only that Claw's drink (Whisker Church's method).
# rc_tavern stays Maine's, so saves holding a tavern8 Tavern load into the alehouse. Each tavern's Blueprint carries its
# Claw's own model (tavern12 Maine, tavern16 Persiana and Birman); BP_MapLoad's RcTavernPass only falls back to the
# placeholder model for a tavern whose model did not import.
TAVERN_ICON = "/Script/Engine.Texture2D'/Game/Mods/RoyalClaws/Drinks/{icon}.{icon}'"
TAVERNS = [
    # (GridActors row, drink resource, build-menu icon (step 5: a render of the model), toolbar sort)
    ("rc_tavern", "rc_mainerbeer", "T_RCTavernIcon_Maine", 55),
    ("rc_tavern_persiana", "rc_persianawine", "T_RCTavernIcon_Persiana", 56),
    ("rc_tavern_birman", "rc_admiraltygin", "T_RCTavernIcon_Birman", 57),
]
TAVERN_STRINGS = {
    "rc.tavern.name": "Maine's Alehouse",
    "rc.tavern.desc": "Baron Maine's alehouse. It serves no food, only Mainer Beer, and it is the one place that pours it.\n\nWhiskers drink at the nearest place that pours one, so keep Tea and Fine Tea out of the Cafes and Dining Halls near it.",
    "rc.tavern_persiana.name": "Persiana's Wine Salon",
    "rc.tavern_persiana.desc": "Lady Persiana's wine salon. It serves no food, only Persiana's Berry Wine, and it is the one place that pours it.\n\nWhiskers drink at the nearest place that pours one, so keep Tea and Fine Tea out of the Cafes and Dining Halls near it.",
    "rc.tavern_birman.name": "Admiral's Gin House",
    "rc.tavern_birman.desc": "Admiral Birman's gin house. It serves no food, only Admiralty Gin, and it is the one place that pours it.\n\nWhiskers drink at the nearest place that pours one, so keep Tea and Fine Tea out of the Cafes and Dining Halls near it.",
}
assert _BLD["fancyEatery"]["structureType"] == "vending", "fancyEatery is no longer an eatery"
assert {d[0] for d in DRINKS} == {t[1] for t in TAVERNS}, "one tavern per Claw drink"
# tavern18 (Aden 19 Dec): each tavern has a themed variant, <row>_variant1, which the toolbar's variant control cycles
# to, as the game's own buildings do (house1 lists house1_variant1 in Variants; the variant row has no toolbarGroup). It
# is the same tavern (name, cost, research, drink, workers); only its Blueprint and so its model differ (the commandlet
# points each row at its own BP_RCTavern_<Claw>[_V2]).
assert _BLD["house1"]["Variants"] == ["house1_variant1"] and _BLD["house1_variant1"]["toolbarGroup"] == "None", "vanilla variants changed"
# tavern20 (Aden 19 Dec): the angular redraw has one look per Claw for now, so no variant rows; set True to bring them
# back (the commandlet's NumTavernBps must then be 6 and its themed V2 models built).
TAVERN_VARIANTS = False
for _row, _drink, _icon, _sort in TAVERNS:
    _key = "rc.tavern" if _row == "rc_tavern" else f"rc.{_row[3:]}"
    _ico = TAVERN_ICON.format(icon=_icon)
    _variant = f"{_row}_variant1"
    _extra = {"Variants": f'("{_variant}")'} if TAVERN_VARIANTS else {}
    startup_lines += _copied_row("GridActors", _row, _BLD["fancyEatery"], {
        "stringKey": f"{_key}.name", "Description": f"{_key}.desc", "toolbarGroupSort": str(_sort),
        "useCustomIcon": "true", "Icon": _ico, "unlockPrerequisite": f"unlock.rc.{_drink[3:]}", **_extra})
    if TAVERN_VARIANTS:
        startup_lines += _copied_row("GridActors", _variant, _BLD["fancyEatery"], {
            "stringKey": f"{_key}.name", "Description": f"{_key}.desc", "toolbarGroupSort": str(_sort),
            "useCustomIcon": "true", "Icon": _ico, "unlockPrerequisite": f"unlock.rc.{_drink[3:]}", "toolbarGroup": "None"})
    for _r in (_row, _variant) if TAVERN_VARIANTS else (_row,):
        startup_lines.append(f"ADD_ROW\tBuildingIcons\t{_r}")
        startup_lines.append(f"WRITE\tBuildingIcons\t{_r}|Icon\t{_ico}")

# --- The bar-keeper orders (step 5, Aden 20 Dec) ----------------------------------------------------------------------
# Once a Claw's tavern stands, that Claw's tax ship brings a voiced letter: hand over 30 of their drink (ResourceTurnIn,
# as the survivors quest does) for 5 Gold Bars and 2 Regard. Once per save; a refused, ignored or dropped order is
# offered again at a later visit. The reward also pays the hidden token rc_b<c>_token, which is how BP_MapLoad
# (RcMissionPoll_<c>) tells a delivered order from a dropped one: it then writes RegardBar_<c> = 2 to the mod save,
# which Regard adds outside the decoration cap. Keys rotate quest.rc.b<c>.1..10 by offers made so far. Each letter has
# its own recording, VO_<Claw>_Barkeep, which leaves out the sign-off.
BARKEEP_COUNT = 30
BARKEEP_REWARD = "claw_letterofrecomendation"  # 1.6.0 (Aden 22 Dec): a Letter of Recommendation; the letters and recordings say so.
BARKEEP_REWARD_COUNT = 1  # The commandlet offers the order only once Cannon Production is granted (see the [Barkeep] gate).
BARKEEP_REGARD = 2  # the commandlet writes this into RegardBar_<c>; the letters quote it
BARKEEP_KEYS = 10
BARKEEP_DRINK = {0: "rc_persianawine", 1: "rc_admiraltygin", 2: "rc_mainerbeer"}
assert {d[0]: d[1] for d in DRINKS} == {v: k for k, v in BARKEEP_DRINK.items()}, "bar-keeper drinks out of step with DRINKS"
for _c, _sender, _poster, _trades in MISSION_CLAWS:
    _icon = f"/Script/Engine.Texture2D'/Game/Mods/RoyalClaws/Murals/{_poster}.{_poster}'"
    startup_lines += _copied_row("ResourceLookup", f"rc_b{_c}_token", _RES["pirate_favor"], {
        "stringKey": f"rc.res.b{_c}token", "descriptionKey": f"rc.res.b{_c}token", "Icon": _icon})
    startup_lines += _copied_row("ActionResults", f"reward_rc_b{_c}", _ACT["reward_protection_8"], {
        "EffectType": "ResourceReward", "resource1": BARKEEP_REWARD, "resourceCt1": str(BARKEEP_REWARD_COUNT),
        "resource2": f"rc_b{_c}_token", "resourceCt2": "1", "resource3": "None", "resourceCt3": "0"})
    _asset = f"VO_{CLAW_VO_NAMES[_c]}_Barkeep"
    startup_lines += _copied_row("MailManLetters", f"letter.rc.b{_c}", _LET["radient.claw.3"], {
        "ID": f"letter.rc.b{_c}", "sender": _sender, "voiceover": f"/Game/Mods/RoyalClaws/Audio/{_asset}.{_asset}", "voiceover_extra": "None",
        "p1_key": "story.common.intro1", "p2_key": f"rc.b{_c}.body", "p3_key": "None", "p4_key": "None"})
    for _n in range(1, BARKEEP_KEYS + 1):
        startup_lines += _copied_row("Quests_Lookup", f"quest.rc.b{_c}.{_n}", _QST["quest.radient.claw.1"], {
            **_M_QUEST, "demoLocked": "false", "questTitle": f"rc.b{_c}.title", "questDesc": f"letter.rc.b{_c}",
            "goal1_type": "ResourceTurnIn", "goal1_key": BARKEEP_DRINK[_c], "goal1_count": str(BARKEEP_COUNT),
            "successAction1": f"reward_rc_b{_c}", "successAction2": "None", "successAction3": "None"})

# --- Late-game gold quests (1.6.1, Aden 22 Dec) ---------------------------------------------------------------------
# The two gold-tribute quests dropped with the fixed slots in 1.2.0 (Persiana's Golden Seal, Maine's 21 Gold Bars), plus
# one for Birman, come back on our own trigger, outside the base game's five Claw slots and its timer. BP_MapLoad
# (RcMissionPoll_<c>) offers quest.rc.g<c>.<n> at that Claw's tax visit once Cannon Production is granted (so the Letter
# never pre-empts the base game's own Letters 1 and 2), that Claw's island mission is done (their port exists) and the
# colony holds at least the gold asked. Hand over the Gold Bars (ResourceTurnIn) for a Letter of Recommendation and
# 2 Regard. Once per save; a refused, ignored or dropped offer comes back at a later visit. As the bar-keeper order: the
# reward also pays the hidden token rc_g<c>_token, which tells a delivered quest from a dropped one, and BP_MapLoad then
# writes RegardGold_<c> = 2 to the mod save. Keys rotate quest.rc.g<c>.1..10. Recording: VO_<Claw>_Gold, no sign-off.
# The commandlet holds the same gold amounts (GoldAsk) for its "holds enough gold" check: change both together.
GOLD_QUESTS = {0: 8, 1: 12, 2: 21}  # Gold Bars asked; the letters and their recordings quote them
GOLD_REWARD = "claw_letterofrecomendation"
GOLD_REGARD = 2
GOLD_KEYS = 10
for _c, _sender, _poster, _trades in MISSION_CLAWS:
    _icon = f"/Script/Engine.Texture2D'/Game/Mods/RoyalClaws/Murals/{_poster}.{_poster}'"
    startup_lines += _copied_row("ResourceLookup", f"rc_g{_c}_token", _RES["pirate_favor"], {
        "stringKey": f"rc.res.g{_c}token", "descriptionKey": f"rc.res.g{_c}token", "Icon": _icon})
    startup_lines += _copied_row("ActionResults", f"reward_rc_g{_c}", _ACT["reward_protection_8"], {
        "EffectType": "ResourceReward", "resource1": GOLD_REWARD, "resourceCt1": "1",
        "resource2": f"rc_g{_c}_token", "resourceCt2": "1", "resource3": "None", "resourceCt3": "0"})
    _asset = f"VO_{CLAW_VO_NAMES[_c]}_Gold"
    startup_lines += _copied_row("MailManLetters", f"letter.rc.g{_c}", _LET["radient.claw.3"], {
        "ID": f"letter.rc.g{_c}", "sender": _sender, "voiceover": f"/Game/Mods/RoyalClaws/Audio/{_asset}.{_asset}", "voiceover_extra": "None",
        "p1_key": "story.common.intro1", "p2_key": f"rc.g{_c}.body", "p3_key": "None", "p4_key": "None"})
    for _n in range(1, GOLD_KEYS + 1):
        startup_lines += _copied_row("Quests_Lookup", f"quest.rc.g{_c}.{_n}", _QST["quest.radient.claw.1"], {
            **_M_QUEST, "demoLocked": "false", "questTitle": f"rc.g{_c}.title", "questDesc": f"letter.rc.g{_c}",
            "goal1_type": "ResourceTurnIn", "goal1_key": "goldbar", "goal1_count": str(GOLD_QUESTS[_c]),
            "successAction1": f"reward_rc_g{_c}", "successAction2": "None", "successAction3": "None"})

(DIST_DIR / "startup.txt").write_text("\n".join(startup_lines) + "\n", encoding="utf-8")

# --- Voice-over per language -----------------------------------------------------------------------------------------
# startup.txt sets every letter's voiceover to the English recording. At save load BP_MapLoad (ApplyLanguage) runs
# vo_<code>.txt when the game's active language is <code> and that file was built in, or vo_en.txt otherwise, so a
# switch back to English also restores the English lines. vo_<code>.txt names VO_<line>_<code>, imported by the
# commandlet from Audio/VO_<line>_<code>.wav. Only languages listed here ship voice-over.
VO_LANGS = ("de", "ja", "ko", "zh")
# Stand-in recordings: copies of the English WAVs under a language's names, made here when missing, so a first test of
# a new language proves the switch before its recordings exist. Git-ignore them (Audio/*_<code>.wav) while in use.
# Real recordings go in Audio/.
STAND_IN_VO_LANGS: set[str] = set()
AUDIO_DIR = MOD_ROOT / "Audio"
VO_PREFIX = "/Game/Mods/RoyalClaws/Audio/"

VO_ROWS: list[tuple[str, str]] = []  # (MailManLetters row|voiceover, English asset name)
for _line in startup_lines:
    _parts = _line.split("\t")
    if len(_parts) == 4 and _parts[0] == "WRITE" and _parts[1] == "MailManLetters" and _parts[2].endswith("|voiceover"):
        _path, _, _obj = _parts[3].rpartition(".")
        assert _path.startswith(VO_PREFIX) and _path[len(VO_PREFIX):] == _obj, f"Unexpected voiceover path: {_parts[3]}"
        VO_ROWS.append((_parts[2], _obj))
assert VO_ROWS, "No voiceover writes found in startup.txt"
def write_vo_file(lang: str, suffix: str) -> None:
    lines = [f"# Voice-over for language {lang}: MailManLetters voiceover writes, run at save load by BP_MapLoad."]
    for target, asset in VO_ROWS:
        name = asset + suffix
        if suffix and not (AUDIO_DIR / f"{name}.wav").exists() and asset in VO_LANG_FALLBACK:
            name = VO_LANG_FALLBACK[asset] + suffix
        if suffix:
            wav = AUDIO_DIR / f"{name}.wav"
            if not wav.exists() and lang in STAND_IN_VO_LANGS:
                shutil.copyfile(AUDIO_DIR / f"{asset}.wav", wav)
            assert wav.exists(), f"Missing recording for {lang}: {wav}"
        lines.append(f"WRITE\tMailManLetters\t{target}\t{VO_PREFIX}{name}.{name}")
    (DIST_DIR / f"vo_{lang}.txt").write_text("\n".join(lines) + "\n", encoding="utf-8")


write_vo_file("en", "")
for _lang in VO_LANGS:
    write_vo_file(_lang, f"_{_lang}")

STATIC_STRINGS = {
    # Wall murals (see MURALS)
    "rc.toolbar.murals": "Royal Claw Murals",
    "rc.mural.p.name": "Portrait of Lady Persiana",
    "rc.mural.p.desc": f"A gilded portrait of Lady Persiana, the benevolent patroness. Each one standing adds 1 to her Regard (decorations count up to 5).",
    "rc.mural.b.name": "Portrait of Admiral Birman",
    "rc.mural.b.desc": f"A portrait of Admiral Birman, the Royal Navy inspector, framed in navy blue. Each one standing adds 1 to the Admiral's Regard (decorations count up to 5).",
    "rc.mural.t.name": "Portrait of Baron Maine",
    "rc.poster.p.name": "Poster: Keep Calm and Pour the Tea",
    "rc.poster.p.desc": f"A grand poster of Lady Persiana, teapot and all, urging calm and tea. Each one standing adds 2 to her Regard (decorations count up to 5).",
    "rc.poster.b.name": "Poster: Your Claws Need You",
    "rc.poster.b.desc": f"A towering recruiting poster of Admiral Birman, pointing at every passer-by. Each one standing adds 2 to the Admiral's Regard (decorations count up to 5).",
    "rc.poster.t.name": "Poster: Workers of the Whiskerwood, Produce!",
    "rc.poster.t.desc": f"A towering propaganda poster of Baron Maine looming over his toiling workers. Each one standing adds 2 to the Baron's Regard (decorations count up to 5).",
    "rc.mural.t.desc": f"A soot-dark portrait of Baron Maine, the industrial tyrant. Each one standing adds 1 to the Baron's Regard (decorations count up to 5).",
    "reward.persian.master": "Sponsored Master Craftsman",
    "reward.persian.grandmaster": "Royal Guild Master",
    "reward.persian.tea": "Royal Tea & Soaps",
    "reward.persian.banquet": "Warm Bakery Hampers",
    "reward.persian.wardrobe": "Tailored Winter Finery",
    "reward.persian.care": "Apothecary Care Chest",
    "reward.persian.gems": "Courtly Gold Casket",
    "reward.birman.sailors": "Transferred Navy Deckhand",
    "reward.birman.officers": "Commissioned Naval Officer",
    "reward.birman.rigging": "Decommissioned Rigging",
    "reward.birman.armory": "Surplus Naval Ordnance",
    "reward.birman.sailcloth": "Admiralty Sailcloth",
    "reward.birman.rations": "Quartermaster's Sea Stores",
    "reward.birman.commendation": "Navigator's Instruments",
    "reward.birman.catch": "Fleet's Catch",
    "reward.birman.nets": "Fishing Fleet Stores",
    "reward.tama.foundry": "Foundry Ingots & Steel",
    "reward.tama.hardware": "Heavy Workshop Crates",
    "reward.tama.masonry": "Quarry & Boiler Ballast",
    "reward.tama.foreman": "Indentured Pit Foreman",
    "sacrifice.tama.one": "BLOOD TITHE: Maine Takes 1 Whisker",
    "sacrifice.tama.two": "BLOOD TITHE: Maine Takes 2 Whiskers",
    "sacrifice.tama.three": "BLOOD TITHE: Maine Takes 3 Whiskers",
    # Blood Tithe gift cards: the heading and each card's cost line (the commandlet patches the cards in place)
    "rc.tithe.heading": "Blood Tithe",
    "rc.tithe.one.cost": "Lose 1 Random Whisker",
    "rc.tithe.two.cost": "Lose 2 Random Whiskers, +1 Regard",
    "rc.tithe.three.cost": "Lose 3 Random Whiskers, +2 Regard",
    "rc.p.sendfull": "Present Tribute",
    "rc.p.sendingfull": "Presenting Tribute to Lady Persiana",
    "rc.p.sendbonus": "Generous Offering",
    "rc.p.sendingbonus": "Earning Lady Persiana's Patronage",
    "rc.p.sendpartial": "Partial (Forgiven)",
    "rc.p.sendingpartial": "Lady Persiana Excuses Shortfall",
    "rc.b.sendfull": "Dispatch Full Quota",
    "rc.b.sendingfull": "Meeting Admiral Birman's Quota",
    "rc.b.sendbonus": "Naval Surplus",
    "rc.b.sendingbonus": "Requisitioning Admiralty Surplus",
    "rc.b.sendpartial": "Short Quota (-Trust)",
    "rc.b.sendingpartial": "Admiralty Logs Quota Shortfall",
    "rc.t.sendfull": "Appease the Baron",
    "rc.t.sendingfull": "Satisfying Baron Maine's Greed",
    "rc.t.sendbonus": "Heap Tribute",
    "rc.t.sendingbonus": "Bribing Baron Maine's Foundry",
    "rc.t.sendpartial": "Pay Blood Tithe!",
    "rc.t.sendingpartial": "WARNING: Baron Maine Will Seize 1 Whisker!",
    "rc.t.sendcantpay": "Double Blood Tithe!",
    "rc.t.insufficient": "CRITICAL: Baron Maine Will Seize 2 Whiskers!",
    "setting.RoyalClaws-Mode.name": "Royal Claws: Rotation Order",
    "setting.RoyalClaws-Mode.description": "Controls how Lady Persiana, Admiral Birman, and Baron Maine rotate across tax visits. Base Game is the game's own tax collector: one choice adds him after Baron Maine, another sends only him.",
    "setting.RoyalClaws-Weasel.name": "Royal Claws: Supply Weasel",
    "setting.RoyalClaws-Weasel.description": "The Claws' crates and the weasel's portrait on the supply ship. Turn Off for the base game's own supply ship; crates already chosen for a ship on its way stay as they are.",
    "rc.envoy.persiana.title": "Royal Envoy: Lady Persiana",
    "rc.envoy.persiana.body": "Lady Persiana, the Benevolent Patroness, collects the next tax. She prizes Trinkets, Gold Bars, Cotton and Flax, worth 40% more as tribute; other goods are worth 10% less. Pay 115% or more for two gifts. She forgives a shortfall.",
    "rc.envoy.birman.title": "Royal Envoy: Admiral Birman",
    "rc.envoy.birman.body": "Admiral Birman, the Royal Navy Inspector, collects the next tax. He prizes Sails, Nails, Wood and Canned Food, worth 40% more as tribute; other goods are worth 10% less. Pay 125% or more for two gifts. He punishes a shortfall hard.",
    "rc.envoy.tama.title": "Blood Tithe Warning: Baron Maine",
    "rc.envoy.tama.body": "Baron Maine, the Cruel Industrial Tyrant, collects the next tax and demands 110% tribute. He prizes Coal, Iron Ore, Copper Ore and Tin Ore, worth 40% more; other goods are worth 10% less. Pay under 100% and he takes a Blood Tithe of your Whiskers. Pay 140% or more for the Heavy Foundry.",
    "rc.quest.p.title": "Lady Persiana's Royal Commission",
    "rc.quest.p.1.body": "Darlings, my salon gathers at week's end, and I simply refuse to pour anything common. Send me 15 Fine Tea, properly steeped and promptly delivered. Do not keep me waiting; it is so very ageing.",
    "rc.quest.p.2.body": "Bake 20 Jam Pastries for Lady Persiana's coastal gala.",
    "rc.quest.p.3.body": "Deliver 12 Tailored Cloaks for Lady Persiana's silk yacht crew.",
    "rc.quest.p.4.body": "I sailed past your little colony and, forgive me, I winced. Raise 12 decorations worthy of a lady's gaze. Beauty is not optional when Lady Persiana visits.",
    "rc.quest.p.5.body": "Send 8 Gold Bullion to earn Lady Persiana's Golden Seal.",
    "rc.quest.b.title": "Admiral Birman's Fleet Orders",
    "rc.quest.b.1.body": "A pirate vessel is harrying my shipping lanes, and I will not tolerate it. Sink 1 Pirate ship and report the moment it is done. Admiral Birman expects nothing less.",
    "rc.quest.b.2.body": "Scout and chart 1 Pirate island for Admiral Birman's fleet.",
    "rc.quest.b.3.body": "My fleet limps home with its canvas in tatters. Supply 15 Sails for the Royal Navy's repairs, cut true and stitched fast. A fleet without sails is a fleet without honour.",
    "rc.quest.b.4.body": "Destroy 1 Pirate stronghold for Admiral Birman's Admiralty.",
    "rc.quest.b.5.body": "Deliver 30 Canned Food to victual Admiral Birman's squadron.",
    "rc.quest.t.title": "Baron Maine's Iron Mandate",
    "rc.quest.t.1.body": "My furnaces are going cold, and cold furnaces cost me money. Deliver 40 Coal to my foundries, and be quick about it. Baron Maine does not pay for excuses.",
    "rc.quest.t.2.body": "Surrender 15 Steel Bars for Baron Maine's armored hulls.",
    "rc.quest.t.3.body": "Ship 35 Iron Bars to satisfy Baron Maine's fortress quota.",
    "rc.quest.t.4.body": "Sink 1 Smuggler ship undermining Baron Maine's monopoly.",
    "rc.quest.t.5.body": "Tribute 21 Gold Bullion to appease Baron Maine's greed.",
    # Claw names on the Upcoming Taxes dossier and the dock medallion. The commandlet bakes the English text below into
    # those widgets as their default, and at runtime swaps in the active language's value when the key exists.
    "rc.claw.p.name": "Lady Persiana",
    "rc.claw.b.name": "Admiral Birman",
    "rc.claw.t.name": "Baron Maine",
    # Regard (1.5): band names, the dossier line and the band-change notices (Warm and Devoted)
    "rc.regard.prefix": "Regard:",
    "rc.regard.band.0": "Neutral",
    "rc.regard.band.1": "Cordial",
    "rc.regard.band.2": "Warm",
    "rc.regard.band.3": "Devoted",
    "rc.regard.band.4": "Exalted",
    "rc.regard.off": "Goods worth {n}% more to this Claw.",
    "rc.regard.valhdr": "{claw} values your goods {pct}% more ({band} Regard).",
    "rc.regard.valline": "Regard bonus ({band}): your goods are worth {pct}% more while this Claw's tax ship is docked.",
    "rc.regard.next": "{n} more for {band}.",
    "rc.mood.p.1.title": "Lady Persiana Takes Notice",
    "rc.mood.p.1.body": "Lady Persiana has heard pleasant things about your colony and told her clerks to be civil: your goods are worth 5% more to her.",
    "rc.mood.p.2.title": "Lady Persiana Is Pleased",
    "rc.mood.p.2.body": "Lady Persiana mentions your colony at supper, warmly. Her tax clerks will be generous: your goods are worth 11% more to her.",
    "rc.regard.needmission": "{band} also needs {claw}'s island mission.",
    "rc.m1.title.pirate": "Take the Pirate Nest",
    "rc.m1.title.empty": "Claim an Island",
    "rc.m1.report.title": "A Dockyard for the Fleet",
    "rc.m1.letter": "Admiral Birman's orders will name an island here once your sea charts have been read.",
    "rc.m1.body.pirate": "Your bronze cannons have caught the Admiralty's eye. Pirates hold {island}, square {square} on your sea map. Clear them out and the island becomes my dockyard, trading cannonballs, sail and rope with your colony. The Admiralty will pay you 20 Gold Bars and a Letter of Recommendation when it is done.\nAdmiral Birman",
    "rc.m1.body.empty": "Your bronze cannons have caught the Admiralty's eye. {island}, square {square} on your sea map, has no master. Bring a ship within one square of it to claim it, and the island becomes my dockyard, trading cannonballs, sail and rope with your colony.\nAdmiral Birman",
    "rc.m1.report.body": "The island flies the Admiralty's colours and my dockyard is open for trade. Close the mission to have your service entered in the Admiralty's books.\nAdmiral Birman",
    "rc.m1.portname": "{island} (Birman)",
    "rc.res.m1token": "Admiral Birman's dockyard",
    "rc.res.m1report": "the Admiralty's report",
    "rc.m0.title.pirate": "Rid an Island of Pirates",
    "rc.m0.title.empty": "Claim an Island",
    "rc.m0.report.title": "The Atelier Opens",
    "rc.m0.letter": "Lady Persiana's request will name an island here once your sea charts have been read.",
    "rc.m0.body.pirate": "Darlings, those dreadful pirates have taken {island}, square {square} on your sea map, and it is far too pretty for them. Clear them out and I shall open my atelier there, trading fine bedding, furniture and tea with your colony. You will have 20 Gold Bars and a Letter of Recommendation for your trouble.\nLady Persiana",
    "rc.m0.body.empty": "Darlings, {island}, square {square} on your sea map, has nobody at all, which is simply a waste of a view. Bring a ship within one square of it to claim it, and I shall open my atelier there, trading fine bedding, furniture and tea with your colony.\nLady Persiana",
    "rc.m0.report.body": "My atelier is open and my colours fly over the island. Close the mission and I shall tell the whole salon what a treasure your colony is.\nLady Persiana",
    "rc.m0.portname": "{island} (Persiana)",
    "rc.res.m0token": "Lady Persiana's atelier",
    "rc.res.m0report": "Lady Persiana's note",
    "rc.m2.title.pirate": "Smoke Out the Pirates",
    "rc.m2.title.empty": "Claim an Island",
    "rc.m2.report.title": "The Foundry Is Lit",
    "rc.m2.letter": "Baron Maine's orders will name an island here once your sea charts have been read.",
    "rc.m2.body.pirate": "Pirates are squatting on {island}, square {square} on your sea map, and they are sitting on good ore. Clear them out and I will build a foundry there, trading bronze, steel and iron bars with your colony. Do it and you get 20 Gold Bars and a Letter of Recommendation.\nBaron Maine",
    "rc.m2.body.empty": "Nobody holds {island}, square {square} on your sea map, and empty ground makes me no money. Bring a ship within one square of it to claim it, and I will build a foundry there, trading bronze, steel and iron bars with your colony.\nBaron Maine",
    "rc.m2.report.body": "My furnaces are lit and my colours fly over the island. Close the mission and the foundry is open for business.\nBaron Maine",
    # Portrait quests (1.5.1): see PORTRAIT_QUEST_COUNT. Each names its Claw, so the card painter gives it their face.
    "rc.w0.title": "A Portrait for Lady Persiana",
    "rc.w0.body": "Darlings, I have looked all over your colony and found not one portrait of me. Do put that right. My portraits are under Decorations, in the Royal Claw Murals folder, and each costs only 8 Planks and 4 Fabric. Build two and I shall be Cordial: each portrait adds 1 to my Regard and each poster 2, and while I am Cordial your goods are worth 5% more to me. I shall send a Gold Bar for the frames.\nLady Persiana",
    "rc.w1.title": "A Portrait for Admiral Birman",
    "rc.w1.body": "I have inspected your colony and found no likeness of the Admiralty anywhere. That will be corrected. My portraits are under Decorations, in the Royal Claw Murals folder: 8 Planks, 4 Rope and 2 Fabric each. Build two and I shall be Cordial: each portrait adds 1 to my Regard and each poster 2, and while I am Cordial your goods are worth 5% more to the Navy. A Gold Bar will follow for your trouble.\nAdmiral Birman",
    "rc.w2.title": "A Portrait for Baron Maine",
    "rc.w2.body": "Not one portrait of me in this whole colony. Workers forget who they work for. Mine are under Decorations, in the Royal Claw Murals folder: 8 Stone, 4 Planks and 2 Coal each. Build two and I will be Cordial: each portrait adds 1 to my Regard and each poster 2, and while I am Cordial your goods are worth 5% more to me. I will pay 1 Gold Bar, no more.\nBaron Maine",
    # Survivors of a failed colony (1.5.2, see SURVIVOR_GUILDS)
    "rc.s0.title": "A Sad Little Colony",
    "rc.s0.body": "Darlings, a dear little colony up the coast has failed, and its farmers came to me with nothing but their skills. Three of them are educated Master farmers, and they would be wasted anywhere but a colony as charming as yours. They are diligent little things, and none of them can smell, so your chimneys will not trouble them. Send me one Letter of Recommendation and they are yours.\nLady Persiana",
    "rc.s1.title": "Survivors at Sea",
    "rc.s1.body": "A colony on the outer reefs has been abandoned, and the Navy picked up its survivors. Three of them are master sailors of the Explorers' Guild who know these waters. They are swift on their feet, and none of them can smell, so your colony's smoke will not trouble them. One Letter of Recommendation and I will see them landed at your docks.\nAdmiral Birman",
    "rc.s2.title": "Miners for Hire",
    "rc.s2.body": "Another colony has gone bust, and its miners are sitting on my deck eating my rations. Three Masters, good with a pick. Strong shoulders, the lot of them, and no sense of smell, so they will not whine about the smoke. Hand over one Letter of Recommendation and take them off my hands.\nBaron Maine",
    # Bar-keeper orders (step 5, see BARKEEP_COUNT). Each title names its Claw, so the card painter gives it their face.
    "rc.b0.title": "Wine for Lady Persiana's Salon",
    "rc.b0.body": "Darlings, my Wine Salon is open at last, and my guests are already asking for more. Do send me 30 bottles of my Berry Wine, brewed at your Soup Kitchen from your sweetest berries. My Regard for you will rise by 2, and I shall send you a Letter of Recommendation.\nLady Persiana",
    "rc.b1.title": "Gin for the Admiralty",
    "rc.b1.body": "Your Gin House is open, and the Fleet is thirsty. Deliver 30 bottles of Admiralty Gin, distilled at your Soup Kitchen from flax and spice. The Admiralty will raise its Regard for your colony by 2, and a Letter of Recommendation will follow.\nAdmiral Birman",
    "rc.b2.title": "Beer for Baron Maine",
    "rc.b2.body": "So the Alehouse is pouring at last. Good. My foundry crews have a thirst. Send me 30 pints of Mainer Beer, brewed at your Soup Kitchen from wheat, and my Regard goes up by 2. You will get a Letter of Recommendation from me. Do not water it down.\nBaron Maine",
    "rc.res.b0token": "Lady Persiana's wine order",
    "rc.res.b1token": "Admiral Birman's gin order",
    "rc.res.b2token": "Baron Maine's beer order",
    # Late-game gold quests (1.6.1, see GOLD_QUESTS). Each title names its Claw, so the card painter gives it their face.
    "rc.g0.title": "Lady Persiana's Golden Seal",
    "rc.g0.body": "Darlings, your little port has finally become rather fashionable, and I am minded to say so in writing. My Golden Seal on a Letter of Recommendation opens doors that gold alone cannot. Send me 8 Gold Bars, a trifle for such a favour, and it is yours. My Regard for you will rise by 2 as well.\nLady Persiana",
    "rc.g1.title": "Fund Admiral Birman's Fleet",
    "rc.g1.body": "Your port flies my colours, and the sea lanes are quieter for it. Now the Fleet must be paid. Send 12 Gold Bars to the Admiralty purse and I will put my name to a Letter of Recommendation, and the Admiralty will raise its Regard for your colony by 2. A captain who pays his crew is remembered.\nAdmiral Birman",
    "rc.g2.title": "Appease Baron Maine",
    "rc.g2.body": "Your foundry port makes me money, which is the only reason I am writing. I want more. Send me 21 Gold Bars and I will sign a Letter of Recommendation with my own hand, and my Regard goes up by 2. Do not mistake this for generosity.\nBaron Maine",
    "rc.res.g0token": "Lady Persiana's Golden Seal",
    "rc.res.g1token": "Admiral Birman's fleet fund",
    "rc.res.g2token": "Baron Maine's tribute",
    "rc.m2.portname": "{island} (Maine)",
    "rc.res.m2token": "Baron Maine's foundry",
    "rc.res.m2report": "Baron Maine's report",
    "rc.mood.p.3.title": "Lady Persiana Is Devoted to You",
    "rc.mood.p.3.body": "Your colony is the talk of the salon. Lady Persiana counts you among her dearest friends: your goods are worth 18% more to her.",
    "rc.mood.p.4.title": "Lady Persiana Holds You in the Highest Esteem",
    "rc.mood.p.4.body": "Your port flies her colours and your name is toasted in her salon. Nothing is too good for her favourite colony: your goods are worth 25% more to her.",
    "rc.mood.b.1.title": "Admiral Birman Takes Notice",
    "rc.mood.b.1.body": "Admiral Birman has marked your colony on his charts. A start: your goods are worth 5% more to him.",
    "rc.mood.b.2.title": "Admiral Birman Is Pleased",
    "rc.mood.b.2.body": "Admiral Birman notes your colony as a dependable port. High praise, by naval standards: your goods are worth 11% more to him.",
    "rc.mood.b.3.title": "Admiral Birman Is Devoted to You",
    "rc.mood.b.3.body": "The fleet drinks to your colony's health. Admiral Birman trusts you with his charts: your goods are worth 18% more to him.",
    "rc.mood.b.4.title": "Admiral Birman Holds You in the Highest Esteem",
    "rc.mood.b.4.body": "Your dockyard flies the Admiralty's colours. Admiral Birman counts your colony as one of the fleet: your goods are worth 25% more to him.",
    "rc.mood.t.1.title": "Baron Maine Takes Notice",
    "rc.mood.t.1.body": "Baron Maine has learnt your colony's name. That is rarely good news, but today it is: your goods are worth 5% more to him.",
    "rc.mood.t.2.title": "Baron Maine Is Pleased",
    "rc.mood.t.2.body": "Baron Maine sends a bottle of something fine and unlabelled. He is pleased with you: your goods are worth 11% more to him.",
    "rc.mood.t.3.title": "Baron Maine Is Devoted to You",
    "rc.mood.t.3.body": "Baron Maine calls you a friend of the family. Few hear those words and fewer forget them: your goods are worth 18% more to him.",
    "rc.mood.t.4.title": "Baron Maine Holds You in the Highest Esteem",
    "rc.mood.t.4.body": "Your port answers to the Baron and its furnaces never cool. He calls you family, and means it: your goods are worth 25% more to him.",
    # Upcoming Taxes dossier (WBP_TaxDossier_*). A line break is a real \n here.
    "rc.dossier.header.envoy": "ROYAL HOUSE OF THE CLAW • UPCOMING ENVOY",
    "rc.dossier.header.tithe": "ROYAL HOUSE OF THE CLAW • BLOOD TITHE WARNING",
    "rc.dossier.heading.thresholds": "TAX & STANDING THRESHOLDS",
    "rc.dossier.heading.rewards": "GIFT SUPPLIES & PATRONAGE POOLS",
    "rc.dossier.heading.special": "HOUSE DECREE & MODIFIERS",
    "rc.dossier.p.motto": "Benevolent Patroness of the Silk Fleet — rewards flourishing workshops and cultured colonies.",
    "rc.dossier.p.thresholds": "• 100% Full Payment: Basic Gift Pool + Standing Gain\n• 115%+ Bonus Payment: Medium Gift Pool (2 Choices!)\n• 150%+ Grand Surplus: Advanced Gift Pool\n• Forgiving on Shortfalls: Mild standing penalties",
    "rc.dossier.p.rewards": "• Fine Tea, Jam Pastries, Tailored Cloaks & Soap\n• Sponsored Master Craftsman (Educated Master Whisker)\n• Guild & Workshop Patronage + Good Weather Blessings",
    "rc.dossier.p.special": "• Champagne-Gold Silk Sails & Alabaster Hulls\n• Gentle tax inspections — ideal for expanding artisan districts.",
    "rc.dossier.b.motto": "Royal Navy Inspector — demands punctual quotas and rewards maritime industry.",
    "rc.dossier.b.thresholds": "• 100% Full Payment: Basic Naval Supply Pool\n• 125%+ Surplus: Medium Naval Pool (2 Choices!)\n• 165%+ Fleet Excess: Advanced Admiralty Pool\n• Strict Penalties on late or partial tax deliveries",
    "rc.dossier.b.rewards": "• Rope, Nails, Sails, Canned Food & Steel\n• Trained Sailors & Shipwright Apprentices\n• Fair Winds & Admiralty Fleet Buffs",
    "rc.dossier.b.special": "• Royal Admiralty Sapphire Sails & Slate-Navy Hulls\n• Expects full exports — stock surplus bullion or ore before arrival.",
    "rc.dossier.t.motto": "Cruel Industrial Tyrant — extracts heavy tribute from his iron foundries and demands flesh for shortfalls.",
    "rc.dossier.t.thresholds": "• 110% Standard Tribute: Required to avoid punishment!\n• 140%+ Foundry Bonus: Medium Pool (2 Choices!)\n• 185%+ Overdrive: Advanced Heavy Foundry Pool\n• <100% Shortfall / Late: TRIGGERS BLOOD TITHE!",
    "rc.dossier.t.rewards": "• Iron & Copper Bars, Steel, Machinery & Workshop Tools\n• Heavy Foundry Blueprints & Industrial Workforce\n• High-yield industrial shipments when quotas are exceeded",
    "rc.dossier.t.special": "• BLOOD TITHE: Paying <100% forces a Colony Whisker Sacrifice!\n• Soot-Black Obsidian Sails & Scorched Blood-Crimson Hulls.",
}
STATIC_STRINGS |= DRINK_STRINGS | TAVERN_STRINGS | FAVOUR_STRINGS

# --- Localisation ---------------------------------------------------------------------------------------------------
# The commandlet bakes strings.txt into AddNewStrings for "dev" and "en", and each strings_<code>.txt into AddNewStrings
# for that code. Use only codes the game already ships: an unknown code makes the game create a new, empty language
# that can show up in its language menu (see MODDING_LEARNINGS.md). A key missing from a language falls back to English.
LOC_LANGS = ("de", "ja", "ko", "zh")
# The game's other languages, as UModAPI::ListLanguageIds reports them (modlog "[RoyalClaws] Language:" line). The mod
# has no translation for them, so its own keys fall back to English, but the house overrides replace vanilla keys that
# each of these languages also defines. Each gets the English override, or its vanilla line would hide ours.
ENGLISH_OVERRIDE_LANGS = ("fr", "it", "es", "es-mx", "pt", "ru", "pl", "tr", "cs", "hu", "ua", "zh-tw")
# Languages with no finished translation get a visible stand-in, the English text prefixed with "[DE] " etc., so a
# test in that language proves its layer loads. Take a code out once loc/<code>.tsv is complete: keys it still lacks
# are then left out of strings_<code>.txt and fall back to English in game. See TRANSLATING.md.
STAND_IN_LANGS: set[str] = set()
LOC_DIR = MOD_ROOT / "loc"


def escape_loc(value: str) -> str:
    """Strings files are one entry per line, tab separated: a line break is written as the two characters \\n and
    the commandlet turns it back into a real line break before baking it."""
    assert "\t" not in value and "\r" not in value, f"Tab or carriage return in string: {value!r}"
    assert "\\n" not in value, f"Literal backslash-n in string (it would become a line break): {value!r}"
    return value.replace("\n", "\\n")


def load_translations(lang: str) -> dict[str, str]:
    path = LOC_DIR / f"{lang}.tsv"
    if not path.exists():
        return {}
    out: dict[str, str] = {}
    for n, raw in enumerate(path.read_text(encoding="utf-8").splitlines(), 1):
        if not raw.strip() or raw.startswith("#"):
            continue
        key, sep, value = raw.partition("\t")
        assert sep, f"{path.name} line {n}: expected key<TAB>value"
        out[key.strip()] = value.replace("\\n", "\n")
    return out


TRANSLATIONS = {lang: load_translations(lang) for lang in LOC_LANGS}
# Every translatable key and its English text, in the order the mod uses them. Written to loc/en.tsv at the end.
LOC_TEMPLATE: dict[str, str] = {}


def localised(lang: str, key: str, english: str) -> str | None:
    """The text for key in lang: the translation if there is one, else a stand-in, else None (English fallback)."""
    LOC_TEMPLATE.setdefault(key, english)
    if key in TRANSLATIONS[lang]:
        return TRANSLATIONS[lang][key]
    if lang in STAND_IN_LANGS:
        return f"[{lang.upper()}] {english}"
    return None


strings_lines = ["[[Key,English Value]]"]
for k, v in STATIC_STRINGS.items():
    strings_lines.append(f"{k}\t{escape_loc(v)}")
# The card painter knows a survivors quest by its title (ClawMatchNames0..2 in the commandlet), in every language.
_CPP = (MOD_ROOT / "cpp" / "RoyalClawsBuildCommandlet.cpp").read_text(encoding="utf-8")
for _c in range(3):
    _key = f"rc.s{_c}.title"
    for _title in [STATIC_STRINGS[_key]] + [TRANSLATIONS[_l][_key] for _l in LOC_LANGS if _key in TRANSLATIONS[_l]]:
        _lit = "".join(ch if ord(ch) < 128 else f"\\u{ord(ch):04X}" for ch in _title)
        assert f'TEXT("{_lit}"), // {_key}' in _CPP, f"{_key} {_title!r} is not in ClawMatchNames{_c}: add it and cook again"

(DIST_DIR / "strings.txt").write_text("\n".join(strings_lines) + "\n", encoding="utf-8")

for _lang in LOC_LANGS:
    _lines = [f"[[Key,{_lang} Value]]"]
    for k, v in STATIC_STRINGS.items():
        lv = localised(_lang, k, v)
        if lv is not None:
            _lines.append(f"{k}\t{escape_loc(lv)}")
    (DIST_DIR / f"strings_{_lang}.txt").write_text("\n".join(_lines) + "\n", encoding="utf-8")


VANILLA_BASE_TRADE_VALUES: dict[str, int] = {
    "advancedRations": 34, "basicRations": 13, "bedding": 34, "berries": 5, "berrysoup": 8,
    "bread": 5, "bricks": 21, "bronze": 13, "bronze_cannonball": 34, "bronzecannons": 4674,
    "cannedfood": 8, "cannonframes": 2584, "clothes": 55, "coal": 8, "copperbar": 8,
    "copperore": 21, "cotton": 21, "fabric": 21, "fertilizer": 21, "finetea": 34,
    "firetongs": 21, "fishingnet": 34, "fishskewers": 21, "flax": 5, "flour": 5,
    "fuel": 3, "furniture": 34, "goldbar": 233, "goldore": 89, "guano": 34,
    "heartymeal": 34, "iron_cannonball": 55, "ironbar": 21, "ironore": 21, "ironpots": 21,
    "jampastry": 21, "medicine": 144, "mushroom": 2, "nails": 13, "oil": 21,
    "peppers": 3, "planks": 8, "platter": 34, "potash": 8, "precisionscales": 34,
    "rawfish": 2, "rocksalt": 8, "rope": 13, "sail": 21, "salinesolution": 8,
    "scissors": 13, "simpleclothes": 21, "simplemeal": 34, "smokedfish": 5, "soap": 13,
    "spice": 34, "steel": 34, "steelplates": 55, "stew": 21, "stone": 1,
    "stone_cannonball": 13, "tablesalt": 21, "tea": 13, "tealeaves": 3, "thread": 5,
    "tinore": 13, "tools": 144, "trinkets": 3, "vises": 13, "wheat": 3, "wood": 8,
}

# Per-Claw "signature goods" for tribute.
#
# The tribute (payment) screen, Details_FactionDock_New, only lists the 17 goods
# hardcoded in the game's native FTaxTradeInformation::supportedResources:
#   rawfish, trinkets, wood, coal, potash, copperore, goldore, nails, sail,
#   berries, flax, cotton, rocksalt, tinore, ironore, goldbar, cannedfood
# A signature good outside that list would never show up as a tribute option,
# so every "signature" entry below must come from it.
#
# baseTradeValue is a global ResourceLookup column: these prices apply to all
# trade while that Claw is active, not only tribute. Signature goods are paid at
# base * signature_mult; every other good (including goods outside the 17) at
# base * other_mult. Results are rounded and floored at 1.
TRIBUTE_SUPPORTED_RESOURCES = frozenset({
    "rawfish", "trinkets", "wood", "coal", "potash", "copperore", "goldore", "nails", "sail",
    "berries", "flax", "cotton", "rocksalt", "tinore", "ironore", "goldbar", "cannedfood",
})

# Tune each Claw's signature premium between 1.35 and 1.50 here.
PERSIANA_SIGNATURE_MULT = 1.40
BIRMAN_SIGNATURE_MULT = 1.40
MAINE_SIGNATURE_MULT = 1.40
OTHER_GOODS_MULT = 0.90

for _c, _gold in GOLD_QUESTS.items():
    assert f"{_gold} Gold Bars" in STATIC_STRINGS[f"rc.g{_c}.body"], f"rc.g{_c}.body must quote {_gold} Gold Bars"

HOUSE_TRADE_PROFILES = {
    # Persiana: luxury and artisan goods
    0: {"signature": {"trinkets", "goldbar", "cotton", "flax"},
        "signature_mult": PERSIANA_SIGNATURE_MULT, "other_mult": OTHER_GOODS_MULT},
    # Birman: naval stores and ordnance
    1: {"signature": {"sail", "nails", "wood", "cannedfood"},
        "signature_mult": BIRMAN_SIGNATURE_MULT, "other_mult": OTHER_GOODS_MULT},
    # Maine: heavy industry
    2: {"signature": {"coal", "ironore", "copperore", "tinore"},
        "signature_mult": MAINE_SIGNATURE_MULT, "other_mult": OTHER_GOODS_MULT},
}
for _idx, _prof in HOUSE_TRADE_PROFILES.items():
    _bad = _prof["signature"] - TRIBUTE_SUPPORTED_RESOURCES
    assert not _bad, f"House {_idx} signature goods not on tribute screen: {sorted(_bad)}"

HOUSE_SYSTEM_TUNES = {
    0: {
        "shipTaxes_missedPaymentRolloverFraction": "0.05",
        "debt_productionTaxMultiplier": "0.03",
        "gift_populationPerDouble": "45",
        "shipPirates_interval": "6",
    },
    1: {
        "shipTaxes_missedPaymentRolloverFraction": "0.15",
        "debt_productionTaxMultiplier": "0.04",
        "gift_populationPerDouble": "55",
        "shipPirates_interval": "8",
    },
    2: {
        "shipTaxes_missedPaymentRolloverFraction": "0.25",
        "debt_productionTaxMultiplier": "0.05",
        "gift_populationPerDouble": "65",
        "shipPirates_interval": "6",
    },
}

HOUSE_DIPLOMACY_COSTS = {
    0: {"unlock.priorityExports": "4", "unlock.largershipments": "8", "unlock.relaxedseas": "18"},
    1: {"unlock.priorityExports": "5", "unlock.largershipments": "9", "unlock.relaxedseas": "14"},
    2: {"unlock.priorityExports": "7", "unlock.largershipments": "12", "unlock.relaxedseas": "24"},
}

HOUSE_MISSIONS = {
    0: {
        "title": "Lady Persiana's Royal Commission",
        "quests": [
            ("ResourceTurnIn", "finetea", "15", "reward_agent_master_generic", "Lady Persiana requests 15 Fine Tea for her court salon."),
            ("ResourceTurnIn", "jampastry", "20", "reward_debtReduction_small", "Bake 20 Jam Pastries for the Patroness's coastal gala."),
            ("ResourceTurnIn", "clothes", "12", "reward_protection_8", "Deliver 12 Tailored Cloaks to outfit her silk yacht crew."),
            ("decorCount", "None", "12", "reward_influence_small", "Beautify the colony with 12 decorations to impress Lady Persiana."),
            ("ResourceTurnIn", "goldbar", "8", "reward_letterofrecomendation", "Send 8 Gold Bullion to earn Lady Persiana's Golden Seal."),
        ],
    },
    1: {
        "title": "Admiralty Fleet Orders",
        "quests": [
            ("SinkShip", "pirate", "1", "reward_letterofrecomendation", "Sink 1 Pirate vessel threatening Admiralty shipping lanes."),
            ("findIslands", "pirate", "1", "reward_agent_sailor_generic", "Scout and chart 1 Pirate island for Admiral Birman's fleet."),
            ("ResourceTurnIn", "sail", "15", "reward_protection_13", "Supply 15 Sails for emergency Royal Navy fleet repairs."),
            ("DestroyPirateIsland", "None", "1", "reward_agent_officer_generic", "Destroy 1 Pirate stronghold to earn an Admiralty Officer."),
            ("ResourceTurnIn", "cannedfood", "30", "reward_tools_large", "Deliver 30 Canned Food to victual Admiral Birman's squadron."),
        ],
    },
    2: {
        "title": "Baron Maine's Iron Mandate",
        "quests": [
            ("ResourceTurnIn", "coal", "40", "reward_debtReduction_small", "Deliver 40 Coal to stoke Baron Maine's foundry furnaces."),
            ("ResourceTurnIn", "steel", "15", "reward_tools_large", "Surrender 15 Steel Bars for the Baron's armored hulls."),
            ("ResourceTurnIn", "ironbar", "35", "reward_debtReduction_medium", "Ship 35 Iron Bars to satisfy Baron Maine's fortress quota."),
            ("SinkShip", "visitingSmuggler_weasels", "1", "reward_gold_large", "Sink 1 Smuggler ship undermining Baron Maine's monopoly."),
            ("ResourceTurnIn", "goldbar", "21", "reward_letterofrecomendation", "Tribute 21 Gold Bullion to appease Baron Maine's greed."),
        ],
    },
}


def write_house_file(
    filename: str,
    portrait_asset: str,
    pool_ops: list[str],
    thresholds: dict[str, dict],
    ui_strings: dict[str, str],
) -> None:
    lines = ["# OP\tTABLE_OR_LANG\tTARGET\tVALUE"]
    lines.append(
        f"WRITE\tCommonIcons\trc_face_resident|iconTexture\t"
        f"/Script/Engine.Texture2D'/Game/Mods/RoyalClaws/Portraits/{portrait_asset}.{portrait_asset}'"
    )
    lines.extend(pool_ops)
    for row_id, cols in thresholds.items():
        for col, val in cols.items():
            lines.append(f"WRITE\tTaxPaymentThresholds\t{row_id}|{col}\t{val}")
    house_idx = 0 if filename == "house0.txt" else (1 if filename == "house1.txt" else 2)
    for sk, sv in ui_strings.items():
        lines.append(f"WRITE\tLoc_En\t{sk}|Value\t{escape_loc(sv)}")
        lines.append(f"STRING\ten\t{sk}\t{escape_loc(sv)}")
    # These keys are vanilla ones, so each language ships its own value in Loc_<code>, which sits above the English
    # layer and would hide the Loc_En write and the en string under that language. Add them per language as well.
    # Translators see them as rc.house.<p|b|t>.<vanilla key>, because the same key has a different value per Claw.
    house_code = ("p", "b", "t")[house_idx]
    for lang in LOC_LANGS:
        for sk, sv in ui_strings.items():
            lv = localised(lang, f"rc.house.{house_code}.{sk}", sv)
            if lv is not None:
                lines.append(f"STRING\t{lang}\t{sk}\t{escape_loc(lv)}")
    for lang in ENGLISH_OVERRIDE_LANGS:
        for sk, sv in ui_strings.items():
            lines.append(f"STRING\t{lang}\t{sk}\t{escape_loc(sv)}")
    claw_short = ("Persiana", "Birman", "Tama")[house_idx]

    # Signature goods at the Claw's premium, everything else at the discount
    trade_prof = HOUSE_TRADE_PROFILES[house_idx]
    for res_id, base_val in VANILLA_BASE_TRADE_VALUES.items():
        if res_id in MISSING_RESOURCES:
            continue
        if res_id in trade_prof["signature"]:
            new_val = max(1, round(base_val * trade_prof["signature_mult"]))
        else:
            new_val = max(1, round(base_val * trade_prof["other_mult"]))
        lines.append(f"WRITE\tResourceLookup\t{res_id}|baseTradeValue\t{new_val}")

    # SystemTunes & DiplomacyUpgrades per house
    for tune_k, tune_v in HOUSE_SYSTEM_TUNES[house_idx].items():
        lines.append(f"WRITE\tSystemTunes\t{tune_k}|FloatValue\t{tune_v}")
    for dip_k, dip_v in HOUSE_DIPLOMACY_COSTS[house_idx].items():
        lines.append(f"WRITE\tDiplomacyUpgrades\t{dip_k}|Cost\t{dip_v}")

    # NOTE: Quests_Lookup is never written in house0/1/2.txt. The fixed Claw quest slots come from
    # quests_manifest.tsv, written once at startup (see FIXED_QUEST_SLOTS).
    (DIST_DIR / filename).write_text("\n".join(lines) + "\n", encoding="utf-8")


LOCAL_TRACKING_GOALS = {"decorCount", "pathDecorCount"}

# Generate quests_manifest.tsv (consumed by RoyalClawsBuildCommandlet: written once into Quests_Lookup at startup)
quest_manifest_lines = ["# OWNER_HOUSE\tSLOT\tCOL\tVALUE"]
for slot, h_idx, q_idx in FIXED_QUEST_SLOTS:
    h_code = ("p", "b", "t")[h_idx]
    g_type, g_key, g_cnt, succ_act, _desc_txt = HOUSE_MISSIONS[h_idx]["quests"][q_idx - 1]
    # questDesc is deliberately not written: the vanilla value radient.claw.N is the MailManLetters ID the
    # mission letter opens, and that row carries this Claw's letter (see BIRMAN_LETTERS above).
    quest_manifest_lines.extend([
        f"{h_idx}\t{slot}\tquestTitle\trc.quest.{h_code}.title",
        f"{h_idx}\t{slot}\tgoal1_type\t{g_type}",
        f"{h_idx}\t{slot}\tgoal1_key\t{g_key}",
        f"{h_idx}\t{slot}\tgoal1_count\t{g_cnt}",
        f"{h_idx}\t{slot}\tsuccessAction1\t{succ_act}",
    ])
    # Count goals that measure the colony's running total (decorations) from when the quest starts, as the vanilla
    # quest.decorations row does, so a mid-game colony that already has 40 decorations still has to raise 12 more.
    if g_type in LOCAL_TRACKING_GOALS:
        quest_manifest_lines.append(f"{h_idx}\t{slot}\tuseLocalTracking\ttrue")
(DIST_DIR / "quests_manifest.tsv").write_text("\n".join(quest_manifest_lines) + "\n", encoding="utf-8")


# --- HOUSE 0: LADY PERSIANA ---
# 1.6.4: smaller gifts, about 1.5 times the base game's average card at the top tier (was 1.9) and 2.1 to 2.3 times
# below it (was 2.7 to 3.9), mainly less Medicine and Fertiliser in Care. She keeps three picks at the top tier.
# Measured against the base game's own pools (scratch_probe/gift_balance/PROPOSAL.md).
persiana_pools = (
    pool_write_ops(
        "pool_basic", n_options=3, tech_chance=0.45, min_tech=0, max_tech=1, eff_chance=0.25, min_eff=0, max_eff=1,
        preview_res=["finetea", "jampastry", "clothes"],
        bundles=[
            fmt_agent_choice("reward.persian.master", "AgentReward", 1, [("Master", "")]),
            fmt_bundle_choice("reward.persian.tea", {"finetea": 6, "soap": 4}),
            fmt_bundle_choice("reward.persian.banquet", {"jampastry": 12, "Bread": 10}),
            fmt_bundle_choice("reward.persian.wardrobe", {"clothes": 5, "soap": 6}),
        ],
        effects=["pleasantWeather"],
    )
    + pool_write_ops(
        "pool_medium", n_options=4, tech_chance=0.50, min_tech=1, max_tech=1, eff_chance=0.40, min_eff=1, max_eff=1,
        preview_res=["finetea", "jampastry", "clothes", "medicine"],
        bundles=[
            fmt_agent_choice("reward.persian.master", "AgentReward", 1, [("Master", "")]),
            fmt_bundle_choice("reward.persian.tea", {"finetea": 10, "tea": 3, "soap": 5}),
            fmt_bundle_choice("reward.persian.banquet", {"jampastry": 12, "heartymeal": 6, "spice": 5}),
            fmt_bundle_choice("reward.persian.wardrobe", {"clothes": 8, "bedding": 6, "soap": 10}),
            fmt_bundle_choice("reward.persian.care", {"medicine": 4, "fertilizer": 12}),
        ],
        effects=["pleasantWeather", "worldeffect.goodwill", "worldeffect.researchBooks"],
    )
    + pool_write_ops(
        "pool_advanced", n_options=5, tech_chance=0.60, min_tech=1, max_tech=2, eff_chance=0.50, min_eff=1, max_eff=1,
        preview_res=["finetea", "soap", "clothes", "medicine", "goldore"],
        bundles=[
            fmt_agent_choice("reward.persian.grandmaster", "AgentReward", 1, [("EducatedMaster", "guild_engineering")]),
            fmt_bundle_choice("reward.persian.tea", {"finetea": 21, "tea": 5, "soap": 8}),
            fmt_bundle_choice("reward.persian.banquet", {"jampastry": 25, "heartymeal": 15, "spice": 15}),
            fmt_bundle_choice("reward.persian.wardrobe", {"clothes": 16, "bedding": 15, "furniture": 8}),
            fmt_bundle_choice("reward.persian.gems", {"trinkets": 10, "goldore": 2}),
            fmt_bundle_choice("reward.persian.care", {"medicine": 8, "fertilizer": 15}),
        ],
        # Patch 35's Mouldy Books (cheaper research for a few days) suits the scholarly Lady.
        effects=["pleasantWeather", "worldeffect.goodwill", "worldeffect.researchBooks"],
    )
)

write_house_file(
    "house0.txt",
    portrait_asset="T_Portrait_Persiana",
    pool_ops=persiana_pools,
    thresholds={
        "Full": {"percentForReward": "1.0", "giftPoolKey": "pool_basic", "nGifts": "1", "trustDelta": "2", "diplomacyDelta": "2", "binAcceptKey": "rc.p.sendfull", "binLabel": "rc.p.sendingfull"},
        "bonus1": {"percentForReward": "1.15", "giftPoolKey": "pool_medium", "nGifts": "2", "trustDelta": "2", "diplomacyDelta": "3", "binAcceptKey": "rc.p.sendbonus", "binLabel": "rc.p.sendingbonus"},
        "bonus3": {"percentForReward": "1.50", "giftPoolKey": "pool_advanced", "nGifts": "3", "trustDelta": "3", "diplomacyDelta": "4", "binAcceptKey": "rc.p.sendbonus", "binLabel": "rc.p.sendingbonus"},
        "late": {"percentForReward": "0.75", "giftPoolKey": "punishmentPool", "nGifts": "0", "trustDelta": "0", "diplomacyDelta": "1", "binAcceptKey": "rc.p.sendpartial", "binLabel": "rc.p.sendingpartial"},
        "half": {"percentForReward": "0.50", "giftPoolKey": "punishmentPool", "nGifts": "0", "trustDelta": "-1", "diplomacyDelta": "0", "binAcceptKey": "rc.p.sendpartial", "binLabel": "rc.p.sendingpartial"},
        "cantpay(hidden)": {"percentForReward": "0.25", "giftPoolKey": "punishmentPool", "nGifts": "0", "trustDelta": "-2", "diplomacyDelta": "0", "binAcceptKey": "rc.p.sendpartial", "binLabel": "rc.p.sendingpartial"},
    },
    ui_strings={
        "dockedship.tax.shipname": "Lady Persiana",
        "dockedship.tax.flavorquote": "Ah, how lovely your little colony grows...",
        "value.tax.shiparriveToday": "Lady Persiana arrives Today!",
        "value.tax.shiparriveTomorrow": "Lady Persiana arrives Tomorrow",
        "value.tax.shiparriveTime": "Lady Persiana in <0> Days",
        "message.taxshiparrived": "Lady Persiana's Patronage Yacht has anchored",
        "tooltip.title.gifts": "Patronage of Lady Persiana",
        "tooltip.desc.gifts": "Lady Persiana rewards generous colonies with fine provisions and Master Craftsmen.",
        "debt.inventorydesc": "Load tribute for Lady Persiana. Even a modest 115% bonus earns her warm patronage.",
        "debt.sendfull": "Present Tribute",
        "debt.sendbonus": "Generous Offering",
        "debt.sendpartial": "Partial Shipment",
        "debt.sendship": "Send Shipment",
    },
)

# --- HOUSE 1: ADMIRAL BIRMAN ---
# 1.6.4: his gifts once the colony has bronze cannons were worth about half the base game's at the top tier. Now about
# 1.3 to 1.5 times at the top tier, 1.4 to 1.65 in the middle (three even cards instead of one carrying Medicine) and
# 1.3 to 1.5 at the bottom, still naval: shot, sails, rope, steel, bronze, nets, scales. The top tier's fourth card
# reuses the Rations title. The lists before bronze cannons (below) are unchanged.
birman_pools = (
    pool_write_ops(
        "pool_basic", n_options=3, tech_chance=0.40, min_tech=0, max_tech=1, eff_chance=0.0, min_eff=0, max_eff=0,
        preview_res=["planks", "rope", "cannedfood", "sail"],
        bundles=[
            fmt_agent_choice("reward.birman.sailors", "AgentReward", 1, [("Sailor", "guild_explorers")]),
            fmt_bundle_choice("reward.birman.rigging", {"rope": 6, "nails": 6, "planks": 12}),
            fmt_bundle_choice("reward.birman.rations", {"cannedfood": 18, "smokedfish": 15}),
            fmt_bundle_choice("reward.birman.sailcloth", {"sail": 6, "rope": 5}),
        ],
        effects=[],
    )
    + pool_write_ops(
        "pool_medium", n_options=4, tech_chance=0.45, min_tech=1, max_tech=1, eff_chance=0.45, min_eff=1, max_eff=1,
        preview_res=["sail", "steel", "cannedfood", "medicine"],
        bundles=[
            fmt_agent_choice("reward.birman.sailors", "AgentReward", 1, [("Sailor", "guild_explorers")]),
            fmt_bundle_choice("reward.birman.rigging", {"sail": 8, "rope": 12, "nails": 6}),
            fmt_bundle_choice("reward.birman.armory", {"steel": 8, "bronze": 10}),
            fmt_bundle_choice("reward.birman.rations", {"cannedfood": 21, "smokedfish": 15, "medicine": 3}),
        ],
        # Patch 35's Fish Seeding (fish stocks recover faster for a few days) suits the Admiral.
        effects=["worldeffect.qualityMachinery", "pleasantWeather", "worldeffect.fishStocking"],
    )
    + pool_write_ops(
        "pool_advanced", n_options=4, tech_chance=0.50, min_tech=1, max_tech=2, eff_chance=0.60, min_eff=1, max_eff=1,
        preview_res=["sail", "steel", "stone_cannonball", "fishingnet"],
        bundles=[
            fmt_agent_choice("reward.birman.officers", "AgentReward", 1, [("Officer", "guild_engineering")]),
            # Cannon Tower Plans (an unlock) may replace this card once a probe finds the tower's unlock key.
            fmt_bundle_choice("reward.birman.armory", {"steel": 18, "bronze": 14, "stone_cannonball": 24}),
            fmt_bundle_choice("reward.birman.rigging", {"sail": 22, "rope": 22, "steelplates": 9}),
            # 1.5.2: no Letters of Recommendation here. The game multiplies every resource in a gift card by its population
            # bonus and rounds up (1 + (population - 21) / gift_populationPerDouble), so 1 Letter became 6 at 249 whiskers.
            fmt_bundle_choice("reward.birman.commendation", {"precisionscales": 16, "fishingnet": 16}),
            fmt_bundle_choice("reward.birman.rations", {"cannedfood": 40, "fishskewers": 24, "medicine": 2}),
        ],
        effects=["worldeffect.qualityMachinery", "pleasantWeather", "worldeffect.goodwill", "worldeffect.fishStocking"],
    )
)

# 1.6.2: Admiral Birman's gift choices until the colony has bronze cannons (unlock.bronzecannons, the island missions'
# gate). Players found his cannon stores, steel and sailcloth of little use early on, so these lean on fish goods and
# building stores, valued near Lady Persiana's at the same tier (VANILLA_BASE_TRADE_VALUES). Same rows, options,
# technology and world-effect chances as the full lists; BP_MapLoad swaps them in and out (CheckBirmanGifts).
birman_early_pools = (
    pool_write_ops(
        "pool_basic", n_options=3, tech_chance=0.40, min_tech=0, max_tech=1, eff_chance=0.0, min_eff=0, max_eff=0,
        preview_res=["smokedfish", "cannedfood", "fishingnet", "planks"],
        bundles=[
            fmt_agent_choice("reward.birman.sailors", "AgentReward", 1, [("Sailor", "guild_explorers")]),
            fmt_bundle_choice("reward.birman.catch", {"smokedfish": 40, "fishskewers": 8}),
            fmt_bundle_choice("reward.birman.rations", {"cannedfood": 30, "smokedfish": 25}),
            fmt_bundle_choice("reward.birman.nets", {"fishingnet": 8, "rope": 6}),
            fmt_bundle_choice("reward.birman.rigging", {"rope": 8, "nails": 8, "planks": 16}),
        ],
        effects=[],
    )
    + pool_write_ops(
        "pool_medium", n_options=4, tech_chance=0.45, min_tech=1, max_tech=1, eff_chance=0.45, min_eff=1, max_eff=1,
        preview_res=["fishskewers", "cannedfood", "fishingnet", "medicine"],
        bundles=[
            fmt_agent_choice("reward.birman.sailors", "AgentReward", 1, [("Sailor", "guild_explorers")]),
            fmt_bundle_choice("reward.birman.catch", {"smokedfish": 60, "fishskewers": 30}),
            fmt_bundle_choice("reward.birman.rations", {"cannedfood": 40, "smokedfish": 30, "medicine": 4}),
            fmt_bundle_choice("reward.birman.nets", {"fishingnet": 20, "rope": 15}),
            fmt_bundle_choice("reward.birman.rigging", {"planks": 50, "nails": 25, "rope": 12}),
        ],
        effects=["worldeffect.qualityMachinery", "pleasantWeather", "worldeffect.fishStocking"],
    )
    + pool_write_ops(
        "pool_advanced", n_options=4, tech_chance=0.50, min_tech=1, max_tech=2, eff_chance=0.60, min_eff=1, max_eff=1,
        preview_res=["fishskewers", "cannedfood", "fishingnet", "precisionscales"],
        bundles=[
            fmt_agent_choice("reward.birman.officers", "AgentReward", 1, [("Officer", "guild_engineering")]),
            fmt_bundle_choice("reward.birman.catch", {"smokedfish": 80, "fishskewers": 40}),
            fmt_bundle_choice("reward.birman.rations", {"cannedfood": 60, "fishskewers": 20, "medicine": 4}),
            fmt_bundle_choice("reward.birman.nets", {"fishingnet": 30, "rope": 20}),
            fmt_bundle_choice("reward.birman.commendation", {"precisionscales": 15, "fishingnet": 15}),
        ],
        effects=["worldeffect.qualityMachinery", "pleasantWeather", "worldeffect.goodwill", "worldeffect.fishStocking"],
    )
)
# Gift choices and the docked card's preview only: the commandlet refuses any other write in this file.
(DIST_DIR / "house1_early.txt").write_text(
    "\n".join(["# OP\tTABLE_OR_LANG\tTARGET\tVALUE"] + [op for op in birman_early_pools if "|descriptorKey\t" not in op]) + "\n",
    encoding="utf-8",
)

write_house_file(
    "house1.txt",
    portrait_asset="T_Portrait_Birman",
    pool_ops=birman_pools,
    thresholds={
        "Full": {"percentForReward": "1.0", "giftPoolKey": "pool_basic", "nGifts": "1", "trustDelta": "1", "diplomacyDelta": "2", "binAcceptKey": "rc.b.sendfull", "binLabel": "rc.b.sendingfull"},
        "bonus1": {"percentForReward": "1.25", "giftPoolKey": "pool_medium", "nGifts": "2", "trustDelta": "2", "diplomacyDelta": "2", "binAcceptKey": "rc.b.sendbonus", "binLabel": "rc.b.sendingbonus"},
        "bonus3": {"percentForReward": "1.65", "giftPoolKey": "pool_advanced", "nGifts": "2", "trustDelta": "2", "diplomacyDelta": "3", "binAcceptKey": "rc.b.sendbonus", "binLabel": "rc.b.sendingbonus"},
        "late": {"percentForReward": "0.75", "giftPoolKey": "punishmentPool", "nGifts": "0", "trustDelta": "-2", "diplomacyDelta": "0", "binAcceptKey": "rc.b.sendpartial", "binLabel": "rc.b.sendingpartial"},
        "half": {"percentForReward": "0.50", "giftPoolKey": "punishmentPool", "nGifts": "0", "trustDelta": "-3", "diplomacyDelta": "0", "binAcceptKey": "rc.b.sendpartial", "binLabel": "rc.b.sendingpartial"},
        "cantpay(hidden)": {"percentForReward": "0.25", "giftPoolKey": "punishmentPool", "nGifts": "0", "trustDelta": "-6", "diplomacyDelta": "0", "binAcceptKey": "rc.b.sendpartial", "binLabel": "rc.b.sendingpartial"},
    },
    ui_strings={
        "dockedship.tax.shipname": "Admiral Birman",
        "dockedship.tax.flavorquote": "Have your manifests ready for Admiralty audit.",
        "value.tax.shiparriveToday": "Admiral Birman arrives Today!",
        "value.tax.shiparriveTomorrow": "Admiral Birman arrives Tomorrow",
        "value.tax.shiparriveTime": "Admiral Birman in <0> Days",
        "message.taxshiparrived": "Admiral Birman's Royal Tax Frigate demands inspection",
        "tooltip.title.gifts": "Admiralty Surplus Requisition",
        "tooltip.desc.gifts": "Admiral Birman authorizes naval stores, trained Sailors, Quality Machinery, and Fair Sailing Winds.",
        "debt.inventorydesc": "Stage cargo for Admiral Birman's inspection. Shortfalls are logged harshly by the Admiralty.",
        "debt.sendfull": "Dispatch Full Quota",
        "debt.sendbonus": "Naval Surplus",
        "debt.sendpartial": "Partial Shipment",
        "debt.sendship": "Send Shipment",
    },
)

# --- HOUSE 2: BARON TAMA (pool_basic = BLOOD TITHE SACRIFICE, pool_medium = Standard/Bonus1, pool_advanced = Heavy Foundry) ---
tama_pools = (
    pool_write_ops(
        "pool_basic", n_options=3, tech_chance=0.0, min_tech=0, max_tech=0, eff_chance=0.0, min_eff=0, max_eff=0,
        preview_res=["Agent"],
        bundles=[
            # The game applies AgentLoss as asCount random whiskers asked to leave; it ignores agentSpawnParams,
            # so a profession cannot be targeted. Three cards of rising cost.
            fmt_agent_choice("sacrifice.tama.one", "AgentLoss", 1, []),
            fmt_agent_choice("sacrifice.tama.two", "AgentLoss", 2, []),
            fmt_agent_choice("sacrifice.tama.three", "AgentLoss", 3, []),
        ],
        effects=[],
    )
    + pool_write_ops(
        "pool_medium", n_options=4, tech_chance=0.35, min_tech=1, max_tech=1, eff_chance=0.45, min_eff=1, max_eff=1,
        preview_res=["ironbar", "Tools", "stone", "fuel"],
        bundles=[
            fmt_bundle_choice("reward.tama.foundry", {"ironbar": 18, "copperbar": 13, "steel": 4}),
            fmt_bundle_choice("reward.tama.hardware", {"Tools": 6, "vises": 4, "firetongs": 4}),
            fmt_bundle_choice("reward.tama.masonry", {"stone": 80, "steelplates": 5, "fuel": 28}),
            fmt_agent_choice("reward.tama.foreman", "AgentReward", 1, [("Apprentice", "guild_miners")]),
            # Patch 35's Transferred Debtor, as the game's own medium pool has it: its key (reward.workRelease),
            # one Apprentice or one Educated Apprentice, each at a quarter of the usual chance (Weight 0.25).
            fmt_agent_choice("reward.workRelease", "AgentReward", 1, [("Apprentice", "")], weight=0.25),
            fmt_agent_choice("reward.workRelease", "AgentReward", 1, [("EducatedApprentice", "")], weight=0.25),
        ],
        effects=["worldeffect.easymining", "worldeffect.richFuel"],
    )
    + pool_write_ops(
        "pool_advanced", n_options=5, tech_chance=0.40, min_tech=1, max_tech=2, eff_chance=0.55, min_eff=1, max_eff=1,
        preview_res=["ironbar", "steelplates", "Tools", "fuel", "steel"],
        bundles=[
            fmt_bundle_choice("reward.tama.foundry", {"ironbar": 25, "copperbar": 18, "steel": 8}),
            fmt_bundle_choice("reward.tama.hardware", {"Tools": 10, "vises": 6, "firetongs": 6, "nails": 10}),
            fmt_bundle_choice("reward.tama.masonry", {"stone": 120, "steelplates": 10, "fuel": 35}),
            fmt_agent_choice("reward.tama.foreman", "AgentReward", 1, [("Master", "guild_miners")]),
            fmt_agent_choice("reward.workRelease", "AgentReward", 1, [("EducatedApprentice", "")], weight=0.25),
        ],
        effects=["worldeffect.easymining", "worldeffect.richFuel", "moltingtrees"],
    )
)

write_house_file(
    "house2.txt",
    portrait_asset="T_Portrait_Tama",
    pool_ops=tama_pools,
    thresholds={
        "Full": {"percentForReward": "1.10", "giftPoolKey": "pool_medium", "nGifts": "1", "trustDelta": "1", "diplomacyDelta": "1", "binAcceptKey": "rc.t.sendfull", "binLabel": "rc.t.sendingfull"},
        "bonus1": {"percentForReward": "1.40", "giftPoolKey": "pool_medium", "nGifts": "2", "trustDelta": "2", "diplomacyDelta": "2", "binAcceptKey": "rc.t.sendbonus", "binLabel": "rc.t.sendingbonus"},
        "bonus3": {"percentForReward": "1.85", "giftPoolKey": "pool_advanced", "nGifts": "2", "trustDelta": "2", "diplomacyDelta": "3", "binAcceptKey": "rc.t.sendbonus", "binLabel": "rc.t.sendingbonus"},
        "late": {"percentForReward": "0.75", "giftPoolKey": "pool_basic", "nGifts": "1", "trustDelta": "-3", "diplomacyDelta": "0", "binAcceptKey": "rc.t.sendpartial", "binLabel": "rc.t.sendingpartial"},
        "half": {"percentForReward": "0.50", "giftPoolKey": "pool_basic", "nGifts": "1", "trustDelta": "-5", "diplomacyDelta": "0", "binAcceptKey": "rc.t.sendpartial", "binLabel": "rc.t.sendingpartial"},
        "cantpay(hidden)": {"percentForReward": "0.25", "giftPoolKey": "pool_basic", "nGifts": "2", "trustDelta": "-8", "diplomacyDelta": "0", "binAcceptKey": "rc.t.sendcantpay", "binLabel": "rc.t.insufficient"},
    },
    ui_strings={
        "dockedship.tax.shipname": "Baron Maine",
        "dockedship.tax.flavorquote": "Fill my hold — or fill my oar-benches.",
        "value.tax.shiparriveToday": "Baron Maine arrives Today!",
        "value.tax.shiparriveTomorrow": "Baron Maine arrives Tomorrow",
        "value.tax.shiparriveTime": "Baron Maine in <0> Days",
        "message.taxshiparrived": "Baron Maine's Blood-Tithe Galleon looms at the docks!",
        "tooltip.title.gifts": "Baron Maine's Spoils (or Blood Tithe)",
        "tooltip.desc.gifts": "WARNING: Paying under 110% triggers Baron Maine's Blood Tithe — you must choose Whiskers to surrender!",
        "debt.inventorydesc": "Baron Maine demands 110% tribute! Fail his quota and he will seize Whiskers from your colony.",
        "debt.sendfull": "Appease the Baron",
        "debt.sendbonus": "Heap Tribute",
        "debt.sendpartial": "Pay Blood Tithe",
        "debt.sendship": "Pay Blood Tithe",
    },
)

for _lang in VO_LANGS:
    assert _lang in LOC_LANGS, f"VO language {_lang} is not in LOC_LANGS (the commandlet only looks for those codes)"

# Translator template: every translatable key with its English text. Generated, so never edit it by hand.
_unknown = {lang: sorted(set(t) - set(LOC_TEMPLATE)) for lang, t in TRANSLATIONS.items()}
for _lang, _keys in _unknown.items():
    if _keys:
        print(f"Warning: loc/{_lang}.tsv has keys the mod no longer uses: {', '.join(_keys)}")
LOC_DIR.mkdir(exist_ok=True)
_tmpl = [
    "# Generated by scripts/generate_mod_data.py: do not edit. Copy to loc/<code>.tsv and translate (see TRANSLATING.md).",
    "# key<TAB>English text. A line break in the text is written as \\n.",
]
_tmpl += [f"{k}\t{escape_loc(v)}" for k, v in LOC_TEMPLATE.items()]
(LOC_DIR / "en.tsv").write_text("\n".join(_tmpl) + "\n", encoding="utf-8")

print("Generated and validated RoyalClaws v1.7.0 data files (direct pool_basic/medium/advanced mutation)!")
