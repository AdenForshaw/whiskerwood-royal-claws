# Building Royal Houses of the Claw

The mod's Blueprints, widgets and asset imports are not made by hand in the editor. A C++ commandlet (`cpp/RoyalClawsBuildCommandlet.cpp`) generates all of them from the data files in `Dist/RoyalClaws/`, then Unreal cooks them into `RoyalClaws.pak`. Cooking needs Windows and the Whiskerwood UE 5.8 project, so it runs on an EC2 Windows builder. Everything else happens on the Mac.

## How the pieces fit

| Step | Where | What |
| :--- | :--- | :--- |
| 1. Generate data | Mac | `scripts/generate_mod_data.py` writes `startup.txt`, `strings.txt`, `strings_<code>.txt`, `vo_<code>.txt`, `house0..2.txt` and `loc/en.tsv`, and validates them. |
| 2. Upload | Mac | Bundle the sources and sync them to the S3 `input/` prefix. |
| 3. Build and cook | EC2 | Compile the editor with the commandlet, run it, cook, upload the pak to S3 `output/`. |
| 4. Install | Mac | Download the pak, stop the builder, run `scripts/install_to_game.sh`. |
| 5. Test | Mac | Play, then read `modlog.txt`. |

The commandlet reads the `.txt` files at build time and bakes them into the Blueprints. Editing a `.txt` file and reinstalling without a new cook does not change what the game does.

## 1. Generate the data files

```bash
python3 scripts/generate_mod_data.py
```

Translations come from `loc/<code>.tsv` (see `TRANSLATING.md`). For each language in `VO_LANGS` the script also needs `Audio/VO_<line>_<code>.wav` for every letter line. All four languages have real recordings in `Audio/`. For a language on `STAND_IN_VO_LANGS` it copies the English WAVs to those names when they are missing, so run the script before bundling, as the bundle step below does not.

The script reads the game's own data from JSON dumps in `~/Library/Application Support/Epic/Whiskerwood/Saved/logs/` (`Resources.json`, `WorldEffects.json` and others). The game rewrites those dumps every time it starts, so launch Whiskerwood once on the Mac before running the script on a new machine or after a game update. The path is set by `LOGS_DIR` at the top of the script.

Things you will edit most often in the script:

- `STATIC_STRINGS`: every player-facing string, including the Claw letters (`rc.quest.{p,b,t}.N.body`) and the Upcoming Taxes dossier (`rc.dossier.*`, `rc.claw.*`).
- `LOC_LANGS`, `STAND_IN_LANGS`, `VO_LANGS` and `STAND_IN_VO_LANGS`: which languages get strings and voice-over, and which still use stand-ins. Translations come from `loc/<code>.tsv`; see `TRANSLATING.md`.
- `FIXED_QUEST_SLOTS`: which Claw owns each of the five radiant quest slots (see below).
- `*_SIGNATURE_MULT` and the signature goods lists: tribute values.

## 2 to 4. Cook on the EC2 builder

Settings:

- AWS profile `whiskerwood`, region `ap-southeast-2`.
- Builder instance `i-0230ad6fb6024befb` (Windows, UE 5.8 at `C:\WW\Engine58`, project at `C:\WW\Whiskerwood-Project`). `scripts/cloud_vm_setup.ps1` sets up a fresh builder.
- Bucket `whiskerwood-mod-build-579919531545-ap2`: sources go to `input/`, the cooked pak comes back as `output/v153/RoyalClaws.pak`.
- The builder's PowerShell steps are in `scripts/ec2_build_cook_params.json`.

```bash
export AWS_PROFILE=whiskerwood AWS_REGION=ap-southeast-2
I=i-0230ad6fb6024befb
BUCKET=s3://whiskerwood-mod-build-579919531545-ap2

# Bundle the sources the builder needs
B=$(mktemp -d)
mkdir -p "$B/Dist/RoyalClaws"
cp -R Audio Portraits UnrealImport cpp "$B/"
cp Dist/RoyalClaws/*.txt Dist/RoyalClaws/*.tsv Dist/RoyalClaws/*.uplugin "$B/Dist/RoyalClaws/"
aws s3 sync "$B" "$BUCKET/input" --delete
aws s3 rm "$BUCKET/output/v153/RoyalClaws.pak"

# Start the builder and wait for SSM
aws ec2 start-instances --instance-ids $I
aws ec2 wait instance-running --instance-ids $I
aws ssm describe-instance-information --filters Key=InstanceIds,Values=$I --query 'InstanceInformationList[0].PingStatus'   # repeat until Online

# Build and cook (about 5 to 10 minutes)
aws ssm send-command --instance-ids $I --document-name AWS-RunPowerShellScript --timeout-seconds 3600 \
  --parameters file://scripts/ec2_build_cook_params.json --query Command.CommandId --output text
aws ssm get-command-invocation --command-id <id> --instance-id $I --query Status   # until Success or Failed
aws ssm get-command-invocation --command-id <id> --instance-id $I --query StandardOutputContent --output text

# Collect the pak and stop the builder, whatever the result
aws s3 cp "$BUCKET/output/v153/RoyalClaws.pak" Dist/RoyalClaws/RoyalClaws.pak
aws ec2 stop-instances --instance-ids $I
```

On the builder the command:

1. swaps in the patched class dump (see below): it keeps the stock `Content\DynamicClasses\Whiskerwood-0.7.213.0.jmap.gz` in `C:\WW\jmap_backup_isle` and copies `output/v153/jmap/patched/Whiskerwood-0.7.213.0.jmap.gz` over it (`JMAP_STOCK`, `JMAP_PATCHED`);
2. syncs `input/` to `C:\WW\Input` and copies the commandlet into the `WWModTools` plugin;
3. deletes the previous `Content\Mods\RoyalClaws\*.uasset` (a partial load otherwise trips a package save assertion);
4. builds `WhiskerwoodEditor` (`UBT_EXIT`), runs `-run=RoyalClawsBuild` (`CMDLET_EXIT`), then cooks with `RunUAT BuildCookRun` (`UAT_EXIT`);
5. uploads `pakchunk177-Windows.pak` as `output/v153/RoyalClaws.pak` and prints `V110_BUILD_COOK_DONE`;
6. always puts the stock class dump back, even after a failure (`JMAP_RESTORED`).

**The patched class dump.** The builder's stand-in game classes come from a jmap dump of an older game build, which lacks the `ANauticalIsland` trade setters (`SetFaction`, `SetTradePersonality`, `SetTradePersonalityDefinition`) and the writable island `State`. Without them the commandlet still succeeds but leaves out the island missions and the portrait quests, logging `[Mission] ... setters=0/0/0 ... -> SKIPPED`. `scripts/patch_jmap_island.py` makes the patched copy kept in S3. It also opens `APrototype_Agent.m_characteristics` and its `traits` for writing, which the survivors' traits need (`[Trait] ... writable=1 ... -> built`), and the sea dock, ocean and terrain fields the ports' docks need (`[PortDock] <Claw>: ... -> built`). After a change to the script, make the patched copy again and upload it before the cook. The cook now fails after the commandlet, before cooking, if any `[Mission]`, `[PortDock]`, `[Portrait quest]`, `[Survivors]` or `[Trait]` line says `SKIPPED`, or an optional part did not compile: it prints `MISSIONS_SKIPPED` and no pak is uploaded. A good run logs `[Mission] ... setters=1/1/1 ... -> built`.

A good run shows all three exit codes as 0, `JMAP_RESTORED`, the `[Mission] ... -> built` line and the line `RoyalClaws v1.2.0 Asset, Widget & Blueprint Generation SUCCEEDED!`. If the commandlet fails, the output shows the `LogRoyalClawsBuild` lines and any `check()` that failed, usually a pin connection with the wrong type (see `MODDING_LEARNINGS.md`).

Always stop the instance after a cook, including after a failure. Stop it; never terminate it. `scripts/aws_teardown.sh` deletes the whole builder setup and is only for retiring it.

## 4. Install and test

```bash
./scripts/install_to_game.sh Dist/RoyalClaws/RoyalClaws.pak
```

This regenerates the data, then copies the pak, `RoyalClaws.uplugin` and the `.txt` files into `~/Library/Application Support/Epic/Whiskerwood/Saved/mods/RoyalClaws/`. Disable or unsubscribe the Workshop copy while testing a local build, or the game mounts both.

The mod logs to `~/Library/Application Support/Epic/Whiskerwood/Saved/logs/modlog.txt`, which is UTF-16. Read it with:

```bash
iconv -f UTF-16LE -t UTF-8 ~/Library/Application\ Support/Epic/Whiskerwood/Saved/logs/modlog.txt | grep RoyalClaws
```

`scripts/watch_modlog.sh` follows it live. On each save load the mod logs `[RoyalClaws] Language: <code>; languages: <list>` and `[RoyalClaws] VO language: <code or en>`. To test a language, switch the game to it, load a save and check those lines; while stand-ins are on, the mod's text shows with a `[DE] ` (and so on) prefix. In the cook output, the `[Loc]` lines say which localisation steps the builder could wire. The `[RoyalClaws] Perf:` line (about every 5 minutes) gives widget, target and image counts for checking frame-rate problems.

## The game's own text tables

Translations should use the game's own words. The game only dumps `Loc_En.json`, so the other languages come out of its pak. The builder's UnrealPak does the extraction (`scripts/ec2_loc_extract_params.json`), and `scripts/extract_game_loc.py` turns the files into JSON. Nothing is cooked, and the game pak must never be left in S3.

```bash
export AWS_PROFILE=whiskerwood AWS_REGION=ap-southeast-2
I=i-0230ad6fb6024befb
BUCKET=s3://whiskerwood-mod-build-579919531545-ap2
PAK=$(ls ~/Library/Application\ Support/Steam/steamapps/common/Whiskerwood/*/Contents/UE/Whiskerwood/Content/Paks/Whiskerwood-Mac.pak)

aws ec2 start-instances --instance-ids $I
aws s3 rm "$BUCKET/output/gamepak" --recursive
aws s3 cp "$PAK" "$BUCKET/gamepak/Whiskerwood-Mac.pak"      # about 4 GB, about 10 minutes
# wait for SSM Online as in the cook steps, then:
aws ssm send-command --instance-ids $I --document-name AWS-RunPowerShellScript --timeout-seconds 3600 \
  --parameters file://scripts/ec2_loc_extract_params.json --query Command.CommandId --output text
# poll until Success; the output lists every Loc_* file and ends with LOC_EXTRACT_DONE

mkdir -p scratch_dumps/loc_raw
aws s3 sync "$BUCKET/output/gamepak/loc" scratch_dumps/loc_raw
aws s3 rm "$BUCKET/gamepak/Whiskerwood-Mac.pak"            # always; the builder deletes its own copy
aws s3 rm "$BUCKET/output/gamepak" --recursive              # always; the tables are kept locally in scratch_dumps
aws ec2 stop-instances --instance-ids $I                    # unless a cook follows straight away

python3 scripts/extract_game_loc.py parse scratch_dumps/loc_raw/Whiskerwood/Content/Data/TextDB scratch_dumps De Ja Ko Zh
python3 scripts/extract_game_loc.py look scratch_dumps "Fine Tea" "Whisker" "~Tax Collector"
```

`scratch_dumps/` is not committed. Repeat the extraction after a game update, as the game's wording can change. `look` prints the English value and the de, ja, ko and zh translations for every key whose English is the term (or contains it, with a leading `~`).

## Fixed quest slots

The game only ever spawns `quest.radient.claw.1` to `.5`, and a save stores just that key. So each slot belongs to one Claw permanently, set in `FIXED_QUEST_SLOTS`:

| Slot | Claw | Quest | Voice line |
| :--- | :--- | :--- | :--- |
| 1 | Lady Persiana | 15 Fine Tea | `VO_Persiana_Slot1` |
| 2 | Lady Persiana | 12 decorations | `VO_Persiana_Slot2` |
| 3 | Admiral Birman | Sink 1 pirate ship | `VO_Birman_Slot3` |
| 4 | Admiral Birman | 15 Sails | `VO_Birman_Slot4` |
| 5 | Baron Maine | 40 Coal | `VO_Tama_Slot5` |

The letter for slot N is the vanilla `MailManLetters` row `radient.claw.N`: the script rewrites its `p2_key` to the Claw's letter text and its `voiceover` to the slot's recording. If you change a slot's quest or letter text, re-record its line. The commandlet refuses to build if a slot has no owner or two.

## Mod Options

Registered by `BP_Startup`:

- `RoyalClaws-Mode`, shown as **Royal Claws: Rotation Order**: Cycle (Persiana, Birman, Maine), Random Each Ship, or Always one Claw.
- `RoyalClaws-Portraits`, shown as **Royal Claws: Portrait Patching**: On (default) or Off. Off stops all portrait work and hides the Upcoming Taxes dossier.
- `RoyalClaws-Notice`, shown as **Royal Claws: Next Claw Notice**: On (default) or Off. Off stops the native modal that announces the next Claw and their signature goods. Read each time the notice would show.

## Engine limits worth knowing

The full list is in `MODDING_LEARNINGS.md`. The ones that shape the design:

- `ADD_ROW` on `MailManLetters` creates no row at runtime, so the mod can only reuse vanilla letter rows.
- `AArcoSystems::m_pendingMailNotifs` is `BlueprintReadOnly`, so pre-arrival letters cannot be queued from Blueprint. The build logs `Skipping m_pendingMailNotifs pre-arrival wiring`.
- `FMailStyleNotif` fields and `NauticalIsland::State` (an island's faction) are not Blueprint-visible.
- Only three Claw letter senders exist: `claw.birman`, `claw.captaintama` and `claw.dukemicalico`.
- Timers (`K2_SetTimer`) freeze while the game is paused, for example while a letter is open. Portrait work runs from `ReceiveTick`, which keeps going.

## Publishing to the Steam Workshop

1. Cook, install and test the build.
2. Update `CHANGELOG.md`, the version in `Dist/RoyalClaws/RoyalClaws.uplugin` and the commandlet's success line, and the `changenote` in `Dist/RoyalClaws.vdf`.
3. Check `Dist/RoyalClaws.vdf`:
   - `publishedfileid` must be `3850353765` so the upload updates the existing item instead of creating a new one.
   - `contentfolder` points at `Dist/RoyalClaws` (pak, uplugin and data files). Make sure the pak there is the build you tested.
   - `previewfile` is the Workshop preview image.
   - There are no `title` or `description` lines on purpose. The title and description are edited on the Workshop page, and leaving them out means an upload does not overwrite those edits. To set them from the file instead, add `"title"` and `"description"` lines, copying the current text from the Workshop page first.
   - There is no `visibility` line on purpose, so an update keeps the item's current visibility (0 public, 1 friends only, 2 private, 3 unlisted).
4. Upload with steamcmd, signed in as the account that owns the item. Steam Guard asks you to confirm the login in the Steam Mobile app:

```bash
steamcmd +login <steam-account> +workshop_build_item "$PWD/Dist/RoyalClaws.vdf" +quit
```

5. Add any new screenshots (the `Dist/WorkshopCarousel_*.jpg` images) on the item's Workshop page.

The upload changes what every subscriber downloads, so only publish a build that has been tested in game.
