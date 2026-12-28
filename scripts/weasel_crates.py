#!/usr/bin/env python3
"""The supply weasel's tiered crates (1.6.4), read from RcWGoods in cpp/RoyalClawsBuildCommandlet.cpp.

Prints every crate at 20, 40, 55, 120 and 250 Whiskers with its goods, the slot's price and goods value / price at
base trade values, and fails if a crate other than the Settler's Basket falls outside 1.2 to 2 (Claw crates are also
checked at Warm Regard). Same arithmetic as RcWeaselCheck: count = max(1, (A10 + B10 x band) / 1000), band = Whiskers
rounded down to a ten (at most 400); the game gives count to count + count / 5 (Machinery and the Settler's Basket:
exactly count); Claw crates +15% but Machinery at Warm Regard. Prices assume the ship docks on day 30, 70, 100, 250, 500.
"""
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
SRC = (ROOT / "cpp" / "RoyalClawsBuildCommandlet.cpp").read_text(encoding="utf-8")

# Base trade values, the game's own (7 December 2026 dump, before any Claw's goods values apply).
VALUE = dict(Tools=130, basicRations=12, simpleclothes=19, wood=7, planks=7, nails=12, bricks=19, rope=12, Bread=4,
             copperore=19, tinore=12, smokedfish=4, fishskewers=19, jampastry=19, cannedfood=7, ironore=19, potash=7,
             furniture=31, bedding=31, simplemeal=31, spice=31, medicine=130, soap=12, oil=19, fuel=3, tea=12, finetea=31,
             stone_cannonball=12, sail=19, ironbar=19, bronze=12, steel=31)
NAMES = {"T0": "Settler's Basket", "T1a": "Builder's Stores", "T1b": "Ore Barge", "T2a": "Provisioner's Hold",
         "T2b": "Foundry Ore", "T3a": "Merchant's Luxuries", "T3b": "Apothecary", "Fine": "Persiana's Fine Goods",
         "Adm": "Birman's Admiralty Stores", "Found": "Maine's Foundry Crate"}
SLOT = {"T0": "tier1", "T1a": "tier2", "T1b": "tier2", "T2a": "tier3", "T2b": "tier3", "T3a": "tier4", "T3b": "tier4"}
DAYS = {20: 30, 40: 70, 55: 100, 120: 250, 250: 500}

table = SRC[SRC.index("RCW-TABLE-BEGIN"):SRC.index("RCW-TABLE-END")]
cut_stone = re.search(r"const bool bRcWCutStone = (true|false);", SRC).group(1) == "true"
goods = {}
for crate, tag, res, a10, b10 in re.findall(r'\{ TEXT\("(\w+)"\), TEXT\("(\w*)"\), TEXT\("(\w+)"\), (\d+), (\d+) \}', table):
    if (tag == "stone" and not cut_stone) or (tag == "nails" and cut_stone):
        continue
    goods.setdefault(crate, []).append((res, int(a10), int(b10)))


def price(slot, pop, day):
    k = 3 * pop + day
    return {"tier1": 34 + k // 3, "tier2": 89 + k // 2, "tier3": 144 + k, "tier4": 233 + k * 2}[slot]


def crate(cid, pop, warm=False):
    band = min(pop // 10, 40) * 10
    out = []
    for res, a10, b10 in goods[cid]:
        n = max(1, (a10 + b10 * band) // 1000)
        claw = cid[:-1] in ("Fine", "Adm", "Found")
        if claw and warm and res != "Tools":
            n += n * 15 // 100
        hi = n if (res == "Tools" or cid == "T0A") else n + n // 5
        out.append((res, n, hi))
    return out


def main():
    bad = []
    print(f"Cut Stone in the Builder's Stores from 55 Whiskers: {cut_stone}")
    print("| Crate | Slot | Whiskers | Goods | Value | Price | Value / price |")
    print("|---|---|---|---|---|---|---|")
    for base in NAMES:
        for pop in DAYS:
            big = pop >= 55
            cid = base + ("B" if big else "A")
            if cid not in goods:
                continue
            slot = SLOT.get(base) or ("tier4" if big else "tier3")
            if (slot == "tier1" and big) or (slot == "tier3" and pop < 21) or (slot == "tier4" and not big):
                continue
            pr = price(slot, pop, DAYS[pop])
            for warm in ((False, True) if base in ("Fine", "Adm", "Found") else (False,)):
                cs = crate(cid, pop, warm)
                val = sum(VALUE[r] * (n + hi) / 2 for r, n, hi in cs)
                ratio = val / pr
                text = ", ".join(f"{r} {n}" + (f"-{hi}" if hi != n else "") for r, n, hi in cs)
                print(f"| {NAMES[base]}{' (Warm)' if warm else ''} | {slot} | {pop} | {text} | {val:.0f} | {pr} | {ratio:.2f} |")
                if base != "T0" and not 1.2 <= ratio <= 2.0:
                    bad.append(f"{NAMES[base]} at {pop}: {ratio:.2f}")
    if bad:
        print("Outside 1.2 to 2:", "; ".join(bad))
        sys.exit(1)


if __name__ == "__main__":
    main()
