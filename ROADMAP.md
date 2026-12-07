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
- [ ] **Named-Mouse Blood Tithe Roster (Method B)**
  - Upgrade Baron Maine's underpayment penalty from pool cards to an interactive `UAgentSelector` roster so the player must choose a specific named colony Whisker to surrender.
- [ ] **Localisation: Chinese, Japanese, Korean and German (text and voice)**
  - Text: the game ships `Loc_En` plus 14 other `Loc_*` tables, but the mod writes only to `en` / `Loc_En` (13 vanilla overrides and 68 of its own keys). The dossier text and a Claw title are hard-coded in the commandlet.
  - Voice: vanilla has no localised voice-over, so at startup rewrite each letter's `voiceover` cell to `VO_*_zh`, `VO_*_ja`, `VO_*_ko` or `VO_*_de` by the game's active language (`GetActiveLanguage` / `HasLanguage` seen in the binary, not yet confirmed callable from Blueprint; Unreal's `GetCurrentLanguage` as the fallback). 92 WAVs (23 lines x 4), roughly 40 to 50 MB.
  - Order: build the language switch with English stand-ins, translate and native-check the text, record last. Check CJK glyphs render in the mod's widgets.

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
