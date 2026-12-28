# Royal Houses of the Claw: Roadmap

*Royal Houses of the Claw* (`RoyalClaws`) transforms Whiskerwood's tax collector into three revolving Royal Cat Overlords (**Lady Persiana**, **Admiral Birman** and **Baron Maine**), each with distinct portraits, ship heraldry, tribute thresholds, rewards, and penalties.

---

## Next: `v1.7` Claw ships (branch `release/1.7.0`, unreleased)

Released so far: up to **1.6.3** (2026-12-27). 1.7.0 also carries the 1.6.4 work (tiered supply weasel crates, Birman and Persiana gift balance), which was not released on its own. See `CHANGELOG.md`.

Each Claw's tax ship gets its own model in place of the vanilla tax ship. The art and models so far are in `~/general-admin/royalclaws-archive/2026-12-21_v1.7_claw-ships/` (see that archive's `INDEX.md`).

Aden's brief for the three ships (20 Dec): **Persiana's ships are fast, Birman's is a heavily armed ship of the line, Maine's is a big armed cargo ship.**

- [x] **Lady Persiana: tea clipper** (concept 2 of 5, picked 20 Dec because it looks fast).
  - Concepts: `persiana/ship_1..5.jpg` (galleon, clipper, state barge, xebec, yacht). The prompts, picks and costs are in `persiana/PROMPTS.md`.
  - Model: Meshy multi-image-to-3d from the Gemini front, side, back and 3/4 views, 7,000 triangles, 1K maps. It was split into hull (5,543) and sails (1,457) material groups. As a game asset it is `SM_RCShip_Persiana` plus `T_RCShip_Persiana_D/N/MS`, 1000 x 271 x 667 cm, bow on +X, main deck at z 138.9.
  - Code: branch `probe/claw-ship-persiana` (2 commits on top of the 1.6 tavern work).
    - `RcShipPass` runs every second. While Persiana is the displayed Claw, it attaches the clipper to the harbour `BP_TaxBarge` hull (`Boat2`) and to the sea-map tax collector's hull, fitted from the hull's bounds with the deck at the gangplank's top. It hides `Boat2`/`Boat3`, and swaps back for the other Claws.
    - `RcShipVis` runs every 0.05 s and keeps the clipper hidden whenever the game hides its hull.
  - Test builds: shipprobe1 worked, but the clipper first appeared at sea-map size over the colony until a zoom. shipprobe2 adds the visibility fix. Confirm in game that the oversized flash is gone.
  - Aden (21 Dec): "I like the ship", held back from 1.6 so the taverns could ship first.
- [x] **Admiral Birman: ship of the line.** In 1.7: built in code by `scripts/make_birman_ship.py` (Aden 24 Dec: flat like the base ship, detail in the texture), closed gunports. Original plan: Heavily armed: two gun decks, navy and brass, white sails, in the same style as the clipper. Same pipeline: Gemini concepts (about 5), Aden picks, a turnaround, then Meshy at about 4,000 to 8,000 triangles with 1K maps, split hull and sails.
- [x] **Baron Maine: armed cargo ship.** In 1.7: Meshy model rebuilt with closed gunports (23 Dec). Original plan: Big, broad and armed, in iron and red, with cargo on deck. Same pipeline.
- [x] **One ship pass for all three.** `RcShipPass`/`RcShipVis` fit a model per Claw (ships3). 1.7: the base game's tax collector keeps his own ship. The shipprobe logging is still in, logged once per ship or per change; trim it after the 1.7 test.
- [ ] **Known risks to check for each ship** (in the 1.7 test).
  - Gangplanks must meet the main deck. Keep a long flat deck amidships at a steady height.
  - No swap flash when the Claw changes or the ship docks.
  - Pak size against the 124,000,000 byte limit: 1.6.4 is 93.6 MB.
  - Sea-map scale and visibility (the shipprobe1 bug).
- [ ] **Idea (Aden, 22 Dec): earn a Claw's ship design.** A mission per Claw, offered only at high Regard with that Claw (for example Devoted or Exalted), whose reward is that Claw's ship design, so the player can build the ship themselves.
  - Research first: whether a mod can add a buildable ship type to the game's shipyard (data rows or a new ship Blueprint), how a design or blueprint unlock is granted (research unlock key, like the drinks), and whether the player's ship can take the Claw model while keeping vanilla stats or get its own.
  - A fast Persiana clipper, a heavily armed Birman ship of the line and a large Maine cargo hold would each give a reason to court a particular Claw.

---

## Released (`v1.0.0` / Steam Workshop)

- **3 Revolving Royal Cat Houses:**
  - **Lady Persiana** *(Benevolent Patroness)*: `1.0x` Full / `1.15x` Bonus1 / `1.50x` Bonus3, forgiving on shortfalls, grants **Master Craftsman** and luxury goods.
  - **Admiral Birman** *(Royal Navy Inspector)*: `1.0x` Full / `1.25x` Bonus1 / `1.65x` Bonus3, strict trust penalties, grants **Trained Sailors/Officers** and naval ordnance.
  - **Baron Maine** *(Cruel Industrial Tyrant)*: `1.10x` Full / `1.40x` Bonus1 / `1.85x` Bonus3, heavy foundry hauls on surplus, and **Blood Tithe** (`AgentLoss` mouse sacrifice) on underpayment.
- **Custom Visuals & Live UI Integration:**
  - Custom gouache-style portraits (`T_Portrait_Persiana`, `T_Portrait_Birman`, `T_Portrait_Tama`).
  - Live portrait patching across the **Dock Medallion**, **Tax Payment Screen**, and **Gift Supplies / HUD** (including while paused).
  - Per-house **Tax Collector Ship** sail and hull liveries.
  - Dismissible **Royal Envoy HUD Card** on load, settings change, and ship docking.
- **Rotation Settings:** Configurable in Mod Options (`Cycle`, `Random Each Ship`, or lock to any single Claw).

---

## Done in `v1.2.0` (unreleased)

- **Signature tribute goods:** four goods per Claw at +40%, all others 10% less (replaces the planned craved exports).
- **Claw missions:** five fixed slots with letters written and voiced in each Claw's character.
- **Portraits:** quest log, HUD tax tracker and Messages list; Portrait Patching setting; much lower frame-time cost.

See `CHANGELOG.md` for the full list.

---

## Planned (Diplomacy, Letters and Blood Tithe Roster)

- [x] **Pre-Arrival Royal Letters**
  - Folded into the Royal Envoy notice: a native notification (`FMailStyleNotif` on `AArcoSystems::m_pendingMailNotifs`) with the Claw's signature goods, shown when the next Claw is announced. A day-before letter was tried and dropped as too late to prepare.

- [ ] **Late-Game Diplomacy Path (`DiplomacyUpgrades` / `TechUnlocksV2` / `SystemTunes`)**
  - House-aligned charters and late-game diplomatic perks unlocked at high Claw Standing / Trust.
- [ ] **Named-Mouse Blood Tithe Roster (Method B)**
  - Upgrade Baron Maine's underpayment penalty from pool cards to an interactive `UAgentSelector` roster so the player must choose a specific named colony Whisker to surrender.
- [ ] **Localisation: Chinese, Japanese, Korean and German (text and voice)**
  - Plumbing built on branch `localisation` (2026-12-07) and tested in German with stand-ins: every mod string showed `[DE] ` and the modlog reported `Language: de` and `VO language: de`. Details in `MODDING_LEARNINGS.md` section 6 and `TRANSLATING.md`.
  - Text: `strings_<code>.txt` per language, baked as one `AddNewStrings` per language (`dev`, `en`, `de`, `ja`, `ko`, `zh`), then the active language is re-added so the game rebuilds its word map. The 13 vanilla house overrides are added per language too, because `Loc_De` and the others hide `Loc_En`. The overrides are also written in English for the game's 12 other languages, so they show there too.
  - Dossier and dock medallion: their text moved to `rc.dossier.*` and `rc.claw.*` keys, with the English baked in and the active language swapped in at runtime only when the key exists.
  - Voice: at save load `ApplyLanguage` rewrites each letter's `voiceover` cell from `vo_<code>.txt` when the active language has recordings, else from `vo_en.txt`. 13 recordings per language (the lines the letters use), about 6.5 MB of WAV each.
  - [x] Plumbing, cooked and tested in German with stand-ins.
  - [x] Draft translations for all four languages in `loc/<code>.tsv`, aligned with the game's own words (extracted from its `Loc_*` tables), with a side-by-side review sheet in `loc/REVIEW.tsv`.
  - [x] Quest-card portraits match the translated Claw names. House overrides written in English for the game's 12 untranslated languages.
  - [x] Translated build cooked and tested in all four languages (2026-12-07): text renders and fits, quest cards show the Claw portraits, letters play the English recordings as expected.
  - [x] Messages portraits outside English: the pass matches the game's own word for `event.questComplete` in the active language (built 2026-12-07, to be cooked and tested).
  - [x] Voice: 13 recordings per language with the Gemini voices in `VOICE_IDS.md`, from the draft text (2026-12-07, to be cooked and tested). Line texts in `loc/vo_lines.tsv`, recorded with `scripts/generate_vo.py`.
  - [ ] Native-speaker review of each language (`loc/REVIEW.md`), then re-record any voiced line whose text changes.
  - [ ] Mod Settings option names and values are still English (the mode value is compared as a string, so they need option IDs first).
  - [ ] Release: changelog, version, Workshop upload (see `BUILDING.md`).

---

## Planned: Visual and Audio Polish

- [ ] **In-game version display**
  - Add "Royal Claws <version>" to the Portrait Patching option description and a "[RoyalClaws] v<version> loaded" modlog line on save load, both from one version constant. Deferred from 1.2.1.
- [ ] **Payment screen header portrait (parked)**
  - The large portrait at the top of the tribute screen (`Details_FactionDock_New` > `PortraitImage`) stays the vanilla ginger cat with Portrait Patching On (seen 2026-12-07). The pass only swaps `Whiskerwood_Cats_*` textures, so this image probably uses another texture or a material. Next step if picked up: log that image's brush resource name.
- [ ] **Custom Royal Claws Loading Screen**
  - Replace/augment the loading screen with custom artwork featuring Lady Persiana, Admiral Birman, and Baron Maine.
- [ ] **House-Specific Audio Cues**
  - Custom arrival chimes and personality stingers using the staged assets in `Audio/`.
