#!/usr/bin/env python3
"""Add the Patch 34 ModAPI members the builder's class dump lacks.

The builder generates its stand-in game classes (Suzie) from a jmap dump of an older game build, so the Blueprint
compiler there cannot see ModAPI calls added since. This adds them to a copy of the dump, with the exact signatures
read from the Patch 34 Mac executable's reflection data (12 Dec 2026, build 27319521):

  bool QueueMailNotif(Object worldContext, FName title, FName text, FName iconKey)
  onTaxPaid(Object ship, Object dock, FName faction, FName thresholdRowName, int32 amountPaid, int32 amountOwed,
            const TArray<FName>& goodsNames, const TArray<int32>& goodsCounts)

Only names and types matter: the cooked Blueprint calls the game's own function and binds the game's own delegate
by name. Members already present are left alone.

  python3 patch_jmap_modapi.py <in.jmap[.gz]> <out.jmap.gz>
"""
from __future__ import annotations

import gzip
import json
import sys

CLS = "/Script/SystemCore.ModAPI"
PARM = "CPF_Parm | CPF_ZeroConstructor | CPF_NoDestructor | CPF_HasGetValueTypeHash | CPF_NativeAccessSpecifierPublic"
NAME_PARM = "CPF_Parm | CPF_ZeroConstructor | CPF_IsPlainOldData | CPF_NoDestructor | CPF_HasGetValueTypeHash | CPF_NativeAccessSpecifierPublic"
CONST_REF = "CPF_ConstParm | CPF_Parm | CPF_OutParm | CPF_ZeroConstructor | CPF_ReferenceParm | CPF_NativeAccessSpecifierPublic"
POD = "CPF_ZeroConstructor | CPF_IsPlainOldData | CPF_NoDestructor | CPF_HasGetValueTypeHash"


def prop(name, offset, size, ptype, flags, **extra):
    p = {"address": "0x0", "name": name, "offset": offset, "array_dim": 1, "size": size, "type": ptype, "flags": flags}
    p.update(extra)
    return p


def func(outer, cls, flags, props, size):
    return {
        "type": "Function", "address": "0x0", "vtable": "0x0", "object_flags": "RF_Public | RF_Transient",
        "outer": outer, "class": cls, "children": [],
        "property_values": {"SuperStruct": None, "Children": None, "ScriptAndPropertyObjectReferences": [], "Next": None},
        "super_struct": None, "properties": props, "properties_size": size, "min_alignment": 1, "script": "",
        "function_flags": flags, "func": "0x0",
    }


def main() -> None:
    src, dst = sys.argv[1], sys.argv[2]
    raw = open(src, "rb").read()
    if raw[:2] == b"\x1f\x8b":
        raw = gzip.decompress(raw)
    root = json.loads(raw)
    objs = root["objects"]
    cls = objs[CLS]
    added = []

    qpath = CLS + ":QueueMailNotif"
    if qpath not in objs:
        objs[qpath] = func(CLS, "/Script/CoreUObject.Function", "FUNC_Final | FUNC_Native | FUNC_Public | FUNC_BlueprintCallable", [
            prop("WorldContext", 0, 8, "ObjectProperty", PARM, property_class="/Script/CoreUObject.Object"),
            prop("title", 8, 8, "NameProperty", NAME_PARM),
            prop("text", 16, 8, "NameProperty", NAME_PARM),
            prop("iconKey", 24, 8, "NameProperty", NAME_PARM),
            prop("ReturnValue", 32, 1, "BoolProperty",
                 "CPF_Parm | CPF_OutParm | CPF_ZeroConstructor | CPF_ReturnParm | CPF_IsPlainOldData | CPF_NoDestructor | CPF_HasGetValueTypeHash | CPF_NativeAccessSpecifierPublic",
                 field_size=1, byte_offset=0, byte_mask=1, field_mask=255),
        ], 40)
        cls["children"].append(qpath)
        added.append("QueueMailNotif")

    sig = "/Script/SystemCore.ModAPI_OnTaxPaid__DelegateSignature"
    if sig not in objs:
        objs[sig] = func("/Script/SystemCore", "/Script/CoreUObject.DelegateFunction", "FUNC_MulticastDelegate | FUNC_Public | FUNC_Delegate", [
            prop("ship", 0, 8, "ObjectProperty", PARM, property_class="/Script/Engine.Actor"),
            prop("dock", 8, 8, "ObjectProperty", PARM, property_class="/Script/Engine.Actor"),
            prop("faction", 16, 8, "NameProperty", NAME_PARM),
            prop("thresholdRowName", 24, 8, "NameProperty", NAME_PARM),
            prop("amountPaid", 32, 4, "IntProperty", NAME_PARM),
            prop("amountOwed", 36, 4, "IntProperty", NAME_PARM),
            prop("goodsNames", 40, 16, "ArrayProperty", CONST_REF, inner=prop("goodsNames", 0, 8, "NameProperty", POD)),
            prop("goodsCounts", 56, 16, "ArrayProperty", CONST_REF, inner=prop("goodsCounts", 0, 4, "IntProperty", POD)),
        ], 72)
        added.append("ModAPI_OnTaxPaid__DelegateSignature")

    if not any(p["name"] == "onTaxPaid" for p in cls["properties"]):
        last = max(cls["properties"], key=lambda p: p["offset"])
        off = last["offset"] + last["size"]
        cls["properties"].append(prop("onTaxPaid", off, 16, "MulticastInlineDelegateProperty",
                                      "CPF_ZeroConstructor | CPF_InstancedReference | CPF_BlueprintAssignable | CPF_NativeAccessSpecifierPublic",
                                      signature_function=sig))
        cls["properties_size"] = max(cls.get("properties_size", 0), off + 16)
        added.append("onTaxPaid")

    with gzip.open(dst, "wb") as f:
        f.write(json.dumps(root).encode("utf-8"))
    have = sorted(k.split(":", 1)[1] for k in objs if k.startswith(CLS + ":"))
    print(f"added: {', '.join(added) or 'nothing'}")
    print(f"ModAPI functions now ({len(have)}): {' '.join(have)}")
    print(f"ModAPI delegates: {' '.join(p['name'] for p in cls['properties'] if 'Delegate' in p['type'])}")


if __name__ == "__main__":
    main()
