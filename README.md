# Royal Houses of the Claw

A Whiskerwood mod (`RoyalClaws`) that turns the tax collector into three rotating Royal Cat Overlords: **Lady Persiana**, **Admiral Birman** and **Baron Maine**. Each Claw has their own portrait, ship livery, tribute terms, rewards, penalties, mission letters and voice.

Version 1.3.0. Built for Whiskerwood on Unreal Engine 5.8 and tested on macOS.

## What it does

- **Three rotating Claws.** Each tax ship brings one Claw, chosen by the Rotation Order setting.
  - **Lady Persiana**, the benevolent patroness: forgiving on shortfalls, rewards Master Craftsmen and luxury goods.
  - **Admiral Birman**, the Royal Navy inspector: strict on trust, rewards trained sailors, officers and naval ordnance.
  - **Baron Maine**, the industrial tyrant: rich foundry hauls on surplus, and the Blood Tithe when you underpay.
- **Signature tribute goods.** Each Claw values four goods at +40% on the tribute screen. Every other good is worth 10% less.
- **Claw portraits across the interface.** The visiting Claw replaces the vanilla cat on the dock, payment screen, gift supplies, quest tracker, quest log and Messages list. The Upcoming Taxes screen shows a dossier on the next Claw.
- **Ship liveries.** The tax collector and its escorts sail in the visiting Claw's colours.
- **Claw missions with voiced letters.** Five fixed mission slots (two for Persiana, two for Birman, one for Maine). Each letter is written and voiced in its Claw's own character.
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
