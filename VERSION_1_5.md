# Royal Claws 1.5 (specification, draft)

The goal of 1.5 is to make the Claws something to play towards rather than a tax to survive. Two goals drive it:

1. **Lower your tax bill** by raising each Claw's Regard, through murals, posters and the Claws' missions.
2. **Unlock new trade islands** by capturing an island for a Claw. Each Claw's port sells goods the ordinary islands do
   not offer.

Everything below is built from pieces already tested in probe builds. The probe that proved each piece is named so the
code can be found: `probe/recon2` (Regard, mission letters, quest completion, grid labels), `probe/islandtrade`
(trade lists, island conversion, renaming, Claw flags) and `release/v1.4.0` (murals, posters, Blood Tithe cards).

Aden's answers (13 Dec) are written in below. Questions still open are marked **Decision** and collected at the end.

## 1. Regard

Regard is each Claw's opinion of the colony, shown as a band on the Upcoming Taxes dossier.

### Sources

| Source | Regard | Notes |
|---|---|---|
| Each standing portrait mural of the Claw | +1 | Counts while it stands, so demolishing one takes the point back. |
| Each standing poster of the Claw | +2 | As above. Murals and posters together give at most +5 per Claw. |
| Completing the Claw's island mission | +3 | Permanent. |

Tribute does not move Regard, whether paid in full or short. Regard comes only from murals, posters and missions.

Murals and posters no longer cause displeasure with any other Claw. The rival-pair rule from the favour probe
(building Maine's portrait costing Persiana Regard, and the reverse) is removed. Murals of every Claw can stand side by
side with no penalty.

The existing favour and displeasure counters (hidden resources `rc_favour_*` and `rc_disfavour_*` on `probe/recon2`)
hold the permanent part. The mural and poster part is counted live from the buildings, as the 1.4.0 discount already
does, so Regard always matches what stands.

### Bands

As tested on `probe/recon2`: net Regard into five bands, with an in-character notice when a Claw's band changes.

| Band | Regard | Tax effect at that Claw's visit |
|---|---|---|
| Cold | -3 or less | none (no surcharge) |
| Cool | -2 to -1 | none |
| Neutral | 0 to 2 | none |
| Warm | 3 to 5 | 10% off |
| Devoted | 6 or more | 20% off |

### Tax discount

The discount replaces the 1.4.0 flat mural discount (20 gold per mural, at most 100), so murals are not counted twice.
It works the same way: the game has no call to lower the bill, so the mod lowers each payment tier's share of the bill
(`TaxPaymentThresholds` Full, bonus1, bonus3) for the Claw who is collecting. Full never drops below 0.80, so it stays
above the game's "late" tier (0.75).

The dossier shows the Claw's band, the discount this visit, and how far it is to the next band, for example
"Regard: Warm (4). 10% off this visit. 2 more for Devoted." That line is what turns Regard into a goal.

## 2. Island missions

Each Claw offers one island mission per save. The reward is the island as that Claw's trade port, 100 gold and +3
Regard.

### When it is offered

- Only once the colony can fight pirates: the gate is the first cannon unlock, bronze cannons
  (`unlock.bronzecannons`). A probe must confirm the mod can read the colony's unlocks.
- **Decision**: saves already past bronze cannons get the offer at the Claw's next visit (proposed).
- **Decision**: in single-Claw modes, only that Claw offers a mission, or all three.
- The Claw offers it during their visit, in a voiced letter. The player can accept or decline. A declined mission is
  offered again at that Claw's next visit.
- Only one island mission is active per Claw. Different Claws' missions can run at once and never pick the same
  island.

### Target island

1. A random **discovered** pirate island, named in the letter with its map square (for example "Tanbrush, square I17"),
   as on `probe/recon2`.
2. If no discovered pirate island is left, an uninhabited (empty) discovered island. The mission is then to claim it:
   it completes when one of the colony's ships reaches it (within one map square). **Risk**: two things are untested.
   The probe 4 ship check never fired, so player ships need to be recognised properly (by owner, not by actor name).
   And it is not yet known whether an empty island takes a trade personality and trades once set to `whisker`.
   Both need a probe before this fallback is promised.
3. If neither exists, the mission waits until one is discovered.

While the mission runs, the target carries the Claw's **quest flag** (section 3).

### Completion

When the target stops being pirate (cleared) or the colony's ship reaches an empty target:

1. The island becomes the Claw's port: `SetFaction("whisker")`, the Claw's trade personality, and a new name.
2. The quest flag is replaced by the Claw's **port flag**.
3. The quest completes through the game's own goal check (as Birman's recon report does on `probe/recon2`), paying
   100 gold and +3 Regard.

Islands cleared outside a mission stay as the game leaves them (neutral), as in probe 5.

### Port names

The trade screen's island name shows the owner, kept short: "<island> (<Claw>)".

- Birman: "Tanbrush (Birman)"
- Maine: "Sharpcoast (Maine)"
- Persiana: "<island> (Persiana)"

The probe names "(Admiralty Dockyard)" and "(Royal Foundry)" are replaced.

Names are translated in the four languages, like the rest of the mod.

### Trade lists

Each port wants gold and the raw materials behind what it sells, so trading with it is a way to turn the colony's
raw output into processed goods. No silver (section 5). Keys checked against the game's ResourceLookup and
IndustryRecipes (Patch 34).

| Port | Offers | Desires |
|---|---|---|
| Birman | `iron_cannonball`, `stone_cannonball`, `bronze_cannonball`, `chainshot_cannonball`, `sail`, `rope`, `cannonframes` | `goldbar`, `ironore`, `stone`, `flax`, `wood` |
| Maine | `steel`, `bronze`, `ironbar`, `copperbar`, `steelplates`, `nails` | `goldbar`, `ironore`, `copperore`, `tinore`, `coal` |
| Persiana | `bedding`, `furniture`, `finetea`, `teaset`, `Fabric`, `trinkets` | `goldbar`, `cotton`, `tealeaves`, `spice`, `wood` |

Why these desires: cannonballs come from stone, iron bars and bronze; sails and rope from flax and fabric; cannon frames
from planks and nails. The foundry's bars and steel come from iron, copper and tin ore with coal. Bedding, fabric and
trinkets come from cotton thread, fine tea from tea leaves and spice, furniture from planks.

`goldbar` is the gold the game's own islands ask for. `goldCoin` also exists if coins read better.

## 3. Flags

Two styles per Claw, both with the Claw's portrait and colour (Birman light blue, Maine red, Persiana lilac):

- **Quest flag** (target of an active mission): the tested probe 5 flag, a tall pole with two crossed portrait
  banners. It is large so the target is easy to find on the map.
- **Port flag** (an island the Claw owns): a single wide banner hanging from a crossbar (a standard), about two
  thirds the height of the quest flag, so ownership reads at a glance and a map with three ports does not look
  cluttered.

Flags are spawned at each load from the mod's save data, scaled to the map square, and lit with the murals' banner
shader. If the shader does not load they show in plain colour (style B).

## 4. Murals and posters

- Murals and posters raise Regard only (section 1). No displeasure from building any Claw's mural.
- **Decision**: what is not working properly with them now. Known state on `release/v1.4.0`: buildable from the start
  in their own Decor folder, passing whiskers react (beauty or intimidation), and each mural of the collecting Claw
  lowers that visit's bill.

## 5. Removed for now

- **Silver**: the `silver` resource row and icon, the probe 2 silver trade list (Newfort), silver in Maine's port and
  the favour probe's silver smuggling quest. To come back with the statue models.
- **Rival displeasure** from murals and portrait quests.
- All probe logging and test shortcuts (the 60-second island conversion, random flags).

## 6. Also proposed for 1.5

1. **1.4.0 is folded into 1.5.** 1.4.0 (Blood Tithe cards, posters, mural discount) is not released on its own; its
   changes ship in 1.5.
2. **Dossier as the goal screen.** Each Claw's band, discount, next band, and their port (owned, mission active, or
   not yet offered). One place to see progress.
3. **Notices.** The band-change notice from `probe/recon2`, plus one when a port is founded ("Admiral Birman has
   raised his standard over Tanbrush. His dockyard is open for trade.").
4. **Voice.** Three new mission letters (one per Claw), and one completion line each if wanted, recorded in all five
   languages with the existing voices (`VOICE_IDS.md`).
5. **Save safety.** 1.4 saves upgrade without changes. Saves from the probe builds keep any islands already converted
   (re-registered on load), but are not supported.
6. **In-game version line** (already on the roadmap): "Royal Claws 1.5.0" in the mod option description and the modlog.
7. **Mod option** "Royal Claws: Island Missions" (On by default), for players who only want the tax rotation.
8. **Balance check.** 100 gold against a typical mid-game bill, and how quickly a player can reach Devoted with posters
   alone. Suggested target: Warm from murals alone, Devoted needs the island mission too.

## 7. Tests before release

- Regard counts murals and posters as they are built and demolished, and the dossier and bill follow within seconds.
- Each band's discount applies at the right Claw's visit and never takes Full below 0.80.
- Missions only appear after the gate, can be declined and are offered again, and never share a target.
- Clearing a target converts it, swaps the quest flag for the port flag, renames it and pays 100 gold and +3 Regard.
- The empty-island fallback, once probed.
- Ports, names, flags and trade lists survive save and reload; a fresh colony and a 1.4 save both work.
- No silver anywhere; no rival displeasure.
- **Blood Tithe still takes the whiskers.** Aden saw a tithe that no longer removed the whisker after the cards were
  restyled (13 Dec). The repaint only rewrites the cards' text (title, heading, loss lines) on the open Gift Supplies
  screen, so the first check is whether picking a repainted card still runs the card's own loss, against a 1.3.3
  build and with Portrait Patching Off.
- All new text in the four languages; voiced letters play in each language.

## Decisions needed

Decided (13 Dec): tribute does not move Regard; Cold has no surcharge; the gate is bronze cannons; the port flag is a
single banner on a crossbar; port names are "<island> (<Claw>)"; 1.4.0 is folded into 1.5.

Still open:

1. Single-Claw modes: only that Claw offers a mission, or all three.
2. Saves already past bronze cannons: offer at the Claw's next visit (proposed).
3. What is not working with murals and posters now.
4. Blood Tithe card design (section 7).
