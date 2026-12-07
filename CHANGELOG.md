# Changelog

## Next update (in progress, not cooked)

### Changed
- The Royal Envoy notice now opens in the game's own notification window with a Close button, in place of the card in the top right corner. It names the Claw's signature goods and appears as soon as the next Claw is announced, so there is the whole visit to prepare. It also shows when the rotation option changes, but no longer when the ship docks or on every save load.

### Added
- Mod Option "Royal Claws: Next Claw Notice" (On by default) to turn the notice off.

### Fixed
- Lady Persiana's decorations mission counted every decoration already built, so a mid-game colony finished it at once. It now counts decorations raised after the mission starts.

## 1.2.0 (unreleased)

### Added
- Signature goods. Each Claw now prizes four goods worth 40% more as tribute, while everything else is worth 10% less.
  - Lady Persiana: trinkets, gold bars, cotton, flax.
  - Admiral Birman: sails, nails, wood, canned food.
  - Baron Maine: coal, iron ore, copper ore, tin ore.
- Fully voiced Claw missions: five fixed mission slots (Persiana 1 and 2, Birman 3 and 4, Maine 5), each with its own letter written and voiced in the Claw's own character.
- Claw portraits on the quest log, mission cards, the HUD tax tracker and the Messages list. Older messages keep the portrait of the Claw who set them.
- Mod Option "Royal Claws: Portrait Patching" (On by default) to turn the portrait swaps off. The Claw dossier on Upcoming Taxes is hidden while it is Off.

### Fixed
- Big frame-rate drop. The portrait pass rescanned the whole interface far too often and held on to old UI elements, so the slowdown grew the longer you played. Both are fixed.
- Lag when a Claw arrives with escort ships and you open the dock.
- Mission letters that showed blank text or played the wrong voice line.
- Claw missions now load correctly in every save.
- The upcoming tax visitor notification and mission cards showing the generic cat instead of the Claw.
- Older messages switching to the portrait of whichever Claw is visiting now.

### Changed
- Portrait textures are 1024 px instead of 2048 px, so the download is smaller.

### Removed
- The Island Probe test setting.

## 1.0.0 (2026-12-04)

First release on the Steam Workshop.

- Three rotating Royal Cat Overlords: Lady Persiana, Admiral Birman and Baron Maine, each with their own tribute terms, rewards and penalties.
- Custom portraits on the dock, payment screen and gift supplies, and a Claw dossier on the Upcoming Taxes screen.
- Per-Claw tax ship liveries.
- Royal Envoy card on load, on a settings change and when the tax ship docks.
- Mod Option "Royal Claws: Rotation Order": cycle, random, or one Claw.
