# Royal Houses of the Claw: Roadmap

*Royal Houses of the Claw* (`RoyalClaws`) transforms Whiskerwood's tax collector into three revolving Royal Cat Overlords (**Lady Persiana**, **Admiral Birman** and **Baron Maine**), each with distinct portraits, ship heraldry, tribute thresholds, rewards, and penalties.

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
- [ ] **Claw Trade Islands (pending tests)**
  - Each Claw offers a quest to clear a random pirate island; once cleared it becomes that Claw's trade port (Birman: naval stores; Maine: refined metal; Persiana: finer goods). Design and the test list in `CLAW_TRADE_ISLANDS.md`. Goes in only if the island probes pass.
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
