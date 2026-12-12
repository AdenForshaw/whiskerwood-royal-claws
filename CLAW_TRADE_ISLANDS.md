# Claw Trade Islands (design, pending tests)

Each Claw can send the player to clear a pirate island. If the player clears it, the island becomes that Claw's trade
port and sells goods the player cannot normally buy from the ordinary trade islands. Nothing here goes into a release
until the tests at the end pass; island probe 3 (`probe/islandtrade`) is the first of them.

## The three quests

Every quest works the same way:

1. The Claw's letter (the Royal Envoy notice, with the Claw's portrait) names a pirate island picked at random from
   the pirate islands still on the map, by name and map grid label (for example "Skullrock, grid X14"). The recon
   probe already names an island this way (`AssembleMapGridLabel`).
2. The player can accept or decline. Declining is allowed and costs nothing beyond the usual displeasure rules.
3. The quest completes when the island is no longer a pirate island: the game sets a cleared island to `neutral` when
   its last pirate structure is destroyed (`ANauticalOcean::DestroyStructure` -> `ReturnIslandToEmpty`).
4. On completion the island becomes the Claw's port: owned by the colony (`SetFaction("whisker")`, since only whisker
   islands are trade partners), given the Claw's trade list (a custom trade personality), and renamed so the trade
   screen shows whose port it is.
5. Each Claw offers this quest once per save and gets one island. The three islands are different.

| Claw | Quest | Port name (draft) | Sells | Wants |
|---|---|---|---|---|
| Admiral Birman | Clear the pirates from an island for the Admiralty | "<island> (Admiralty Dockyard)" | Naval stores: cannonballs of each type, sails, rope, cannon frames | Gold and food supplies, canned goods |
| Baron Maine | Clear a different pirate island for the Foundry | "<island> (Royal Foundry)" | Refined metal: bronze, steel, iron bars, copper bars, steel plates | Raw materials and gold |
| Lady Persiana | Clear a third pirate island for the Court | "<island> (Persiana's Emporium)" | Finer goods: bedding and quilts, furniture, fine tea, tea sets, candles | Gold and raw goods (to settle) |

Ores stay with the ordinary islands; the Claw ports sell what sits above them in the chain.

### Draft trade lists (game resource keys)

These keys exist in the game's ResourceLookup (Patch 34). Volumes and margins are to be tuned after testing.

- **Birman, Admiralty Dockyard**
  - Sells: `iron_cannonball`, `stone_cannonball`, `bronze_cannonball`, `chainshot_cannonball`, `sail`, `rope`,
    `cannonframes`. Possibly `bronzecannons` and `steelcannons` as a premium tier.
  - Wants: `goldCoin` or `goldbar`, `cannedfood`, `basicRations`, `advancedRations`, `smokedfish`, `Bread`.
- **Maine, Royal Foundry**
  - Sells: `bronze`, `steel`, `ironbar`, `copperbar`, `steelplates`.
  - Wants: `ironore`, `copperore`, `tinore`, `coal`, `potash`, `wood`, `stone`, and gold.
- **Persiana, Persiana's Emporium**
  - Sells: `bedding` (the game has no separate quilt item), `furniture`, `finetea`, `teaset`, `candles`.
  - Wants: gold and raw goods to be settled, for example `cotton`, `flax`, `tealeaves`, `Fabric`.

## How it would be built

- **Picking the island:** at quest offer, list pirate islands (`GetAllActorsOfClass(NauticalIsland)`, State.faction ==
  `pirate`), skip islands another Claw has claimed, pick one at random, store its id in the mod save data.
- **Completion:** a 30 s check of that island's faction (as probe 3 does), then the game's turn-in for the quest.
- **Conversion:** `SetFaction("whisker")`, then `SetTradePersonalityDefinition` with the Claw's list, then
  `SetTradePersonality` (the definition call alone only registers it), then write `State.DisplayName`.
- **Every load:** re-register each Claw personality on its island, because the save keeps the island's personality id
  and goods but not the definition.
- **Icon:** not possible as far as the game data shows. The trade card carries only the faction, and there are no
  faction icon rows; switching to the `claw` faction would remove the island from the trade list. The name marks it.

## Tests before this goes in

Island probes 1 to 3 (`scratch_probe/api_1211/ISLAND_TRADE.md`) cover the mechanics. Each must pass in game:

- [x] A custom trade list appears on an island's trade screen (probe 2, rc.silver on Newfort, 12 Dec).
- [x] A switch to one of the game's own personalities survives save and reload (probe 1 and 2, Squeakton).
- [ ] A custom trade list survives save and reload with the definition re-registered on load (probe 2, rc.silver).
- [ ] A cleared pirate island is detected (probe 3, poll every 30 s).
- [ ] `SetFaction("whisker")` makes an ex-pirate island a trade partner (probe 3).
- [ ] The rename shows on the trade screen and survives save and reload (probe 3, needs the patched class dump).
- [ ] A trade with the new port completes: the ship buys the Claw's goods and they arrive (cannonballs, steel,
      bedding are all tradable resources).
- [ ] Side effects are acceptable: leftover pirate towers on a converted island, Birman's recon quest, and anything
      that counts pirate islands (`IsPirateFactionAlive`).
- [ ] The quest offer and turn-in work with the game's quest system (accept, decline, complete), building on the
      recon probe.

If any of the conversion tests fail, the fallback is to keep the quests and pay the reward as a one-off shipment of the
Claw's goods instead of a permanent port.
