# Royal Houses of the Claw

A Whiskerwood mod (`RoyalClaws`) that turns the tax collector into three rotating Royal Cat Overlords: **Lady Persiana**, **Admiral Birman** and **Baron Maine**. Each Claw has their own portrait, ship livery, tribute terms, rewards, penalties, mission letters, voice and, in 1.5, their own trading port.

Version 1.6.1. Built for Whiskerwood on Unreal Engine 5.8 and tested on macOS.

## What it does

- **Three rotating Claws.** Each tax ship brings one Claw, chosen by the Rotation Order setting.
  - **Lady Persiana**, the benevolent patroness: forgiving on shortfalls, rewards Master Craftsmen and luxury goods.
  - **Admiral Birman**, the Royal Navy inspector: strict on trust, rewards trained sailors, officers and naval ordnance.
  - **Baron Maine**, the industrial tyrant: rich foundry hauls on surplus, and the Blood Tithe when you underpay.
- **Signature tribute goods.** Each Claw values four goods at +40% on the tribute screen. Every other good is worth 10% less.
- **Claw portraits across the interface.** The visiting Claw replaces the vanilla cat on the dock, payment screen, gift supplies, quest tracker, quest log and Messages list. The Upcoming Taxes screen shows a dossier on the next Claw.
- **Ship liveries.** The tax collector and its escorts sail in the visiting Claw's colours.
- **Claw missions with voiced letters.** Five fixed mission slots (two for Persiana, two for Birman, one for Maine). Each letter is written and voiced in its Claw's own character.
- **Island missions and Claw ports.** Once your colony has bronze cannons and Cannon Production, the visiting Claw names a pirate island (or an empty one) and its square on your sea map. Clear the pirates, or sail within one square of an empty island, and it becomes their port: Lady Persiana's atelier, Admiral Birman's dockyard or Baron Maine's foundry. Each port joins your trade partners with its own goods, and a cleared pirate island pays 20 Gold Bars and a Letter of Recommendation. A red-poled flag marks the target island; the Claw's own banner flies over their port.
- **Regard.** Each Claw keeps their own Regard, earned from their murals and posters, their tavern, their bar-keeper order, their gold quest, their island mission and the Blood Tithe. Five tiers (Neutral, Cordial, Warm, Devoted, Exalted) make your goods worth 5% to 25% more to that Claw; Exalted also needs their island mission. The dossier shows how far the next tier is.
- **Murals and posters.** Each Claw has a wall mural and a poster in the Royal Claw Murals folder of the Decor build bar, buildable from the start. A Claw who finds none of their murals or posters when their tax ship docks asks for two portraits, and pays a Gold Bar when they stand.
- **Taverns and drinks.** Each Claw has a drink brewed at the Soup Kitchen (Baron Maine's Mainer Beer from wheat, Lady Persiana's Berry Wine from berries, Admiral Birman's Admiralty Gin from flax and spice) and a tavern of their own in the build menu next to the eateries: Maine's Alehouse, Persiana's Wine Salon and the Admiral's Gin House, each with its own model, plot and build icon. Only these taverns stock the drinks, and each hires its own kind of Whisker. A Whisker of the Claw's kind who drinks their drink gets a happy thought. A standing tavern adds 1 to its Claw's Regard, the Claw ports trade the drinks, and once a tavern stands its Claw's tax ship brings a voiced bar-keeper order for 30 of their drink, paying a Letter of Recommendation and 2 Regard. It comes once the game has granted Cannon Production, so it never upsets the Letters the base game hands out itself.
  - For modders: the drinks are ordinary resources with the keys `rc_mainerbeer`, `rc_persianawine` and `rc_admiraltygin`. Other mods may use them (list this mod as a required item), and these keys will not change.
- **Late-game gold quests.** Once Cannon Production is unlocked and a Claw's island mission is done, that Claw asks for Gold Bars at a tax visit while you hold them: Lady Persiana's Golden Seal (8), Admiral Birman's Fleet fund (12), Baron Maine's tribute (21). Each pays a Letter of Recommendation and 2 Regard, once per game.
- **The supply weasel.** Once the colony is secure, the weasel's second and third crates become the Admiralty Stores and the next Claw's own crate. He has his own portrait on the supply ships.
- **Next Claw notice** in the game's own notice window as soon as the next Claw is announced, naming the goods they prize.
- **Languages.** English, German, Japanese, Korean and Simplified Chinese, text and voice, following the game's language setting. In the game's other languages the mod's text and voice are English. See `TRANSLATING.md`.

## Settings

All three settings are in the game's Mod Options.

- **Royal Claws: Rotation Order.** Cycle (Persiana, then Birman, then Maine), Random Each Ship, or always one Claw.
- **Royal Claws: Portrait Patching.** On by default. Off stops all portrait swapping, which is useful to check frame rate. The Upcoming Taxes dossier is hidden while it is Off.
- **Royal Claws: Next Claw Notice.** On by default. Shows a notice naming the next Claw and the goods they prize as soon as they are announced. Off skips it.

## Installing

Subscribe on the Steam Workshop, or copy the contents of `Dist/RoyalClaws/` (with a cooked `RoyalClaws.pak`) into the game's `mods/RoyalClaws` folder. On macOS that is:

```
~/Library/Application Support/Epic/Whiskerwood/Saved/mods/RoyalClaws
```

`scripts/install_to_game.sh path/to/RoyalClaws.pak` regenerates the data files and stages everything there.

## Known issues

- The large portrait at the top of the tribute screen still shows the vanilla cat.

Report problems on the Workshop page with your `modlog.txt` (see `BUILDING.md` for where it lives).

## Repository layout

- `cpp/`: the build commandlet that generates every Blueprint, widget and asset import.
- `scripts/generate_mod_data.py`: writes the data tables and strings in `Dist/RoyalClaws/`.
- `Audio/`, `Portraits/`, `UnrealImport/`: source assets.
- `Dist/`: the files shipped to players, plus Workshop images and the upload config.
- `MODDING_LEARNINGS.md`: what we learned about the game's internals.
- `BUILDING.md`: how to build and cook the mod.
- `VOICE_IDS.md`: the text-to-speech voices used for each Claw.

## Credits

Made by Aden. Claw voice lines are generated with Gemini text-to-speech using custom voices (see `VOICE_IDS.md`).
