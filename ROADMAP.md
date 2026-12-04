# Royal Houses of the Claw — Roadmap

*Royal Houses of the Claw* (`RoyalClaws`) transforms Whiskerwood's tax collector into three revolving Royal Cat Overlords—**Lady Persiana**, **Admiral Birman**, and **Baron Tama**—each with distinct portraits, ship heraldry, tribute thresholds, rewards, and penalties.

---

## Released (`v1.0.0` / Steam Workshop)

- **3 Revolving Royal Cat Houses:**
  - **Lady Persiana** *(Benevolent Patroness)*: `1.0x` Full / `1.15x` Bonus1 / `1.50x` Bonus3, forgiving on shortfalls, grants **Master Craftsman** and luxury goods.
  - **Admiral Birman** *(Royal Navy Inspector)*: `1.0x` Full / `1.25x` Bonus1 / `1.65x` Bonus3, strict trust penalties, grants **Trained Sailors/Officers** and naval ordnance.
  - **Baron Tama** *(Cruel Industrial Tyrant)*: `1.10x` Full / `1.40x` Bonus1 / `1.85x` Bonus3, heavy foundry hauls on surplus, and **Blood Tithe** (`AgentLoss` mouse sacrifice) on underpayment.
- **Custom Visuals & Live UI Integration:**
  - Custom gouache-style portraits (`T_Portrait_Persiana`, `T_Portrait_Birman`, `T_Portrait_Tama`).
  - Live portrait patching across the **Dock Medallion**, **Tax Payment Screen**, and **Gift Supplies / HUD** (including while paused).
  - Per-house **Tax Collector Ship** sail and hull liveries.
  - Dismissible **Royal Envoy HUD Card** on load, settings change, and ship docking.
- **Rotation Settings:** Configurable in Mod Options (`Cycle`, `Random Each Ship`, or lock to any single Claw).

---

## Planned — `v0.2` (Diplomacy, Letters & Blood Tithe Roster)

- [ ] **Pre-Arrival Royal Letters (`MailManLetters`)**
  - Early-warning dispatches delivered 1–2 days before the Tax Ship docks, announcing the incoming Claw, their tribute multiplier, and flavor lore.
- [ ] **House-Specific Craved Exports (`Resources`)**
  - Each Claw prizes specific colonial goods (e.g., Persiana: *Fine Tea, Jam Pastries, Tailored Cloaks*; Birman: *Sails, Bronze Cannons, Canned Food*; Tama: *Steel Bars, Coal, Bricks*) for bonus tribute value or Trust.
- [ ] **Late-Game Diplomacy Path (`DiplomacyUpgrades` / `TechUnlocksV2` / `SystemTunes`)**
  - House-aligned charters and late-game diplomatic perks unlocked at high Claw Standing / Trust.
- [ ] **Named-Mouse Blood Tithe Roster (Method B)**
  - Upgrade Baron Tama's underpayment penalty from pool cards to an interactive `UAgentSelector` roster so the player must choose a specific named colony Whisker to surrender.

---

## Planned — Visual & Audio Polish

- [ ] **Custom Royal Claws Loading Screen**
  - Replace/augment the loading screen with custom artwork featuring Lady Persiana, Admiral Birman, and Baron Tama.
- [ ] **House-Specific Audio Cues**
  - Custom arrival chimes and personality stingers using the staged assets in `Audio/`.
