#!/usr/bin/env python3
"""Add the Patch 34 ANauticalIsland trade setters the builder's class dump lacks (1.5 island missions: Birman's port).

The builder generates its stand-in game classes from a jmap dump of an older game build, so its Blueprint compiler
cannot see functions added since. This adds them to a copy of the dump, with the signatures and flags read from the
Patch 34 Mac executable's reflection data (12 Dec 2026):

  void SetFaction(FName faction)                                                     BlueprintCallable
  bool SetTradePersonality(FName personalityId)                                      BlueprintCallable
  void SetTradePersonalityDefinition(const FNauticalIslandTradePersonality& personality)  BlueprintCallable

Only names and types matter: the cooked Blueprint calls the game's own function by name. Members already present are
left alone.

It also opens ANauticalIsland.State for Blueprint writing (BP_MapLoad's RcMissionRename names the port by writing
State.DisplayName): State becomes Blueprint visible and not EditConst, and each FNauticalIslandState member loses
EditConst (a Make node hides EditConst members, and a member without a pin would be reset by the write). These are
editor flags only; the layout is untouched and matches the Patch 34 executable (State at 0x2d0, faction at +40,
personalityId at +216).

And it makes ANauticalShip.owningIsland Blueprint readable (BlueprintVisible, BlueprintReadOnly): the mission tells the
player's ships from others by their home island's faction.

It adds UModAPI::AddThoughtToWhisker (Patch 34, read from the Mac executable 18 Dec 2026), which the Claws' favour
(tavern11, BP_MapLoad's RcFavourPass) calls:

  bool AddThoughtToWhisker(UObject* WorldContext, AActor* whisker, FName thoughtId, bool allowStacking)   BlueprintCallable

Last, it opens APrototype_Agent.m_characteristics and FAgentCharacteristics.traits for Blueprint writing: the survivor
traits (RcTraitApply) edit the trait set of a whisker that has just arrived. Editor flags only again.

The ports' docks (1.7.1, BP_MapLoad's RcPortDock) need more opened the same way: ANauticalDock's ocean, owningIsland and
State, ANauticalOcean's config and State, ANauticalIsland's terrain and buildingSpots, ATiledVoxelTerrain's
ImposterConfig, and the members of those structs.

  python3 patch_jmap_island.py <in.jmap[.gz]> <out.jmap.gz>
"""
from __future__ import annotations

import gzip
import json
import sys

CLS = "/Script/NauticalKit.NauticalIsland"
PERSONALITY = "/Script/NauticalKit.NauticalIslandTradePersonality"
STATE = "/Script/NauticalKit.NauticalIslandState"
SHIP = "/Script/NauticalKit.NauticalShip"
AGENT = "/Script/ProjectArco.Prototype_Agent"
CHARACTERISTICS = "/Script/ProjectArco.AgentCharacteristics"
NAME_PARM = "CPF_Parm | CPF_ZeroConstructor | CPF_IsPlainOldData | CPF_NoDestructor | CPF_HasGetValueTypeHash | CPF_NativeAccessSpecifierPublic"
RET_BOOL = "CPF_Parm | CPF_OutParm | CPF_ZeroConstructor | CPF_ReturnParm | CPF_IsPlainOldData | CPF_NoDestructor | CPF_HasGetValueTypeHash | CPF_NativeAccessSpecifierPublic"
CONST_REF = "CPF_ConstParm | CPF_Parm | CPF_OutParm | CPF_ReferenceParm | CPF_NativeAccessSpecifierPublic"
CALLABLE = "FUNC_Final | FUNC_Native | FUNC_Public | FUNC_BlueprintCallable"


def prop(name, offset, size, ptype, flags, **extra):
    p = {"address": "0x0", "name": name, "offset": offset, "array_dim": 1, "size": size, "type": ptype, "flags": flags}
    p.update(extra)
    return p


def func(flags, props, size, outer=CLS):
    return {
        "type": "Function", "address": "0x0", "vtable": "0x0", "object_flags": "RF_Public | RF_Transient",
        "outer": outer, "class": "/Script/CoreUObject.Function", "children": [],
        "property_values": {"SuperStruct": None, "Children": None, "ScriptAndPropertyObjectReferences": [], "Next": None},
        "super_struct": None, "properties": props, "properties_size": size, "min_alignment": 8, "script": "",
        "function_flags": flags, "func": "0x0",
    }


DOCK = "/Script/NauticalKit.NauticalDock"
OCEAN = "/Script/NauticalKit.NauticalOcean"
TERRAIN = "/Script/SystemCore.TiledVoxelTerrain"
PORT_DOCK = {
    DOCK: ("ocean", "owningIsland", "State", "primeBerth"),
    OCEAN: ("config", "State"),
    CLS: ("terrain", "buildingSpots"),
    TERRAIN: ("ImposterConfig",),
}

FUNCS = {
    "SetFaction": func(CALLABLE, [prop("faction", 0, 8, "NameProperty", NAME_PARM)], 8),
    "SetTradePersonality": func(CALLABLE, [
        prop("personalityId", 0, 8, "NameProperty", NAME_PARM),
        prop("ReturnValue", 8, 1, "BoolProperty", RET_BOOL, field_size=1, byte_offset=0, byte_mask=1, field_mask=255),
    ], 16),
    "SetTradePersonalityDefinition": func(CALLABLE + " | FUNC_HasOutParms", [
        prop("personality", 0, 72, "StructProperty", CONST_REF, struct=PERSONALITY),
    ], 72),
}

MODAPI = "/Script/SystemCore.ModAPI"
OBJ_PARM = "CPF_Parm | CPF_ZeroConstructor | CPF_NoDestructor | CPF_HasGetValueTypeHash | CPF_NativeAccessSpecifierPublic"
MODAPI_FUNCS = {
    "AddThoughtToWhisker": func(CALLABLE, [
        prop("WorldContext", 0, 8, "ObjectProperty", OBJ_PARM, property_class="/Script/CoreUObject.Object"),
        prop("whisker", 8, 8, "ObjectProperty", OBJ_PARM, property_class="/Script/Engine.Actor"),
        prop("thoughtId", 16, 8, "NameProperty", NAME_PARM),
        prop("allowStacking", 24, 1, "BoolProperty", NAME_PARM, field_size=1, byte_offset=0, byte_mask=1, field_mask=255),
        prop("ReturnValue", 25, 1, "BoolProperty", RET_BOOL, field_size=1, byte_offset=0, byte_mask=1, field_mask=255),
    ], 32, outer=MODAPI),
}


def main() -> None:
    src, dst = sys.argv[1], sys.argv[2]
    raw = open(src, "rb").read()
    if raw[:2] == b"\x1f\x8b":
        raw = gzip.decompress(raw)
    root = json.loads(raw)
    objs = root["objects"]
    cls = objs[CLS]
    if PERSONALITY not in objs:
        raise SystemExit(f"{PERSONALITY} missing from the dump")
    added = []
    for name, f in FUNCS.items():
        path = f"{CLS}:{name}"
        if path in objs:
            continue
        objs[path] = f
        cls["children"].append(path)
        added.append(name)
    for name, f in MODAPI_FUNCS.items():
        path = f"{MODAPI}:{name}"
        if path in objs:
            continue
        objs[path] = f
        objs[MODAPI]["children"].append(path)
        added.append(f"ModAPI.{name}")
    def reflag(flags: str, add: list[str], drop: list[str]) -> str:
        parts = [f.strip() for f in flags.split("|") if f.strip() and f.strip() not in drop]
        parts += [f for f in add if f not in parts]
        return " | ".join(parts)

    opened = []
    for p in cls["properties"]:
        if p["name"] == "State":
            p["flags"] = reflag(p["flags"], ["CPF_BlueprintVisible"], ["CPF_EditConst", "CPF_BlueprintReadOnly"])
            opened.append("State")
    for p in objs[STATE]["properties"]:
        p["flags"] = reflag(p["flags"], ["CPF_BlueprintVisible"], ["CPF_EditConst", "CPF_BlueprintReadOnly"])
        opened.append(p["name"])
    for p in objs[SHIP]["properties"]:
        if p["name"] == "owningIsland":
            p["flags"] = reflag(p["flags"], ["CPF_BlueprintVisible", "CPF_BlueprintReadOnly"], [])
            opened.append("NauticalShip.owningIsland (read)")
    for owner, name in ((AGENT, "m_characteristics"), (CHARACTERISTICS, "traits")):
        for p in objs[owner]["properties"]:
            if p["name"] == name:
                p["flags"] = reflag(p["flags"], ["CPF_BlueprintVisible"], ["CPF_EditConst", "CPF_BlueprintReadOnly"])
                opened.append(f"{owner.rsplit('.', 1)[1]}.{name}")
    for owner, names in PORT_DOCK.items():
        props = {p["name"]: p for p in objs[owner]["properties"]}
        for name in names:
            if name not in props:
                raise SystemExit(f"{owner}.{name} missing from the dump")
            members = objs[props[name]["struct"]]["properties"] if "struct" in props[name] else []
            for p in [props[name], *members]:
                p["flags"] = reflag(p["flags"], ["CPF_BlueprintVisible"], ["CPF_EditConst", "CPF_BlueprintReadOnly"])
            opened.append(f"{owner.rsplit('.', 1)[1]}.{name}" + (f" (+{len(members)})" if members else ""))
    with gzip.open(dst, "wb") as out:
        out.write(json.dumps(root).encode("utf-8"))
    have = sorted(k.split(":", 1)[1] for k in objs if k.startswith(CLS + ":"))
    print(f"added: {', '.join(added) or 'nothing'}")
    print(f"opened for writing: {' '.join(opened)}")
    print(f"NauticalIsland functions now ({len(have)}): {' '.join(have)}")


if __name__ == "__main__":
    main()
