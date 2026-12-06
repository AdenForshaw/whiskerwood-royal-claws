# Whiskerwood Modding Learnings & Handoff Guide (`RoyalClaws`)

This document captures the technical findings, engine internals, and UE 5.8 C++ Blueprint-generation gotchas discovered while building **Royal Houses of the Claw** (`RoyalClaws`). Read this first in any new session to avoid re-deriving engine behavior or burning EC2 cook cycles.

---

## 1. Recommended Model & Thinking Level by Task

| Task Type | Recommended Model / Thinking Level | Why |
| :--- | :--- | :--- |
| **C++ K2 Blueprint graph generation (`RoyalClawsBuildCommandlet.cpp`), save/load lifecycle bugs, or binary/pak reverse-engineering** | **High / Pro (e.g. Gemini Carbon — High)** | UE 5.8 K2 node wiring (`UK2Node_*`), `EPropertyFlags` reflection, and save-load ordering are unforgiving; getting them right on the first pass saves 5–10 minute EC2 compile/cook cycles and prevents in-game crashes. |
| **Balance/string tweaks (`scripts/generate_mod_data.py`), asset swaps, Steam Workshop uploads, docs, or routine EC2 recooks** | **Medium / Flash (e.g. Gemini Hydrogen — Medium)** | Well-bounded execution where patterns already exist; uses significantly less quota while staying fast. |

---

## 2. Build & Deployment Pipeline Gotchas

1. **`.txt` Commands Are Baked at Cook Time (`RoyalClaws.pak`):**
   - `RoyalClawsBuildCommandlet.cpp` reads `startup.txt`, `strings.txt`, `house0..2.txt`, and `quests_manifest.tsv` **on the EC2 builder during `-run=RoyalClawsBuild`** and compiles them into static Blueprint nodes (`EmitTsvCommands`) inside `BP_Startup.uasset` and `BP_MapLoad.uasset`.
   - Editing `.txt` files locally and running `./scripts/install_to_game.sh` **without** recompiling/recooking `RoyalClaws.pak` on EC2 **does NOT update runtime Blueprint logic**.
2. **EC2 Windows Builder (`i-0230ad6fb6024befb`, `ap-southeast-2`, `AWS_PROFILE=whiskerwood`):**
   - S3 staging bucket: `s3://whiskerwood-mod-build-579919531545-ap2` (`input/` -> `C:\WW\Input\`, `output/RoyalClaws.pak` <- `pakchunk177-Windows.pak`).
   - **Always delete** `C:\WW\Whiskerwood-Project\Content\Mods\RoyalClaws\*.uasset` before running `-run=RoyalClawsBuild` to avoid UE5 partial-load package save assertions.
   - **Always stop** `i-0230ad6fb6024befb` (`aws ec2 stop-instances`) immediately after downloading `RoyalClaws.pak`.
3. **Local Install & Workshop Collision:**
   - `./scripts/install_to_game.sh Dist/RoyalClaws/RoyalClaws.pak` requires the `.pak` path as `$1` to overwrite `/Users/aden/Library/Application Support/Epic/Whiskerwood/Saved/mods/RoyalClaws/RoyalClaws.pak`.
   - **Unsubscribe or disable** the Steam Workshop copy (`~/Library/Application Support/Steam/steamapps/workshop/content/2489330/3850353765`) when testing local builds — having both active mounts duplicate `/Game/Mods/RoyalClaws/` paks and spawns conflicting `BP_Startup` / `BP_MapLoad` actors.

---

## 3. Quest System & Save/Load Lifecycle (Verified via `Whiskerwood-Mac-Shipping` Disassembly)

1. **Radiant Claw Quest Spawner (`AArcoSystems::_considerQuestSpawnsForDay`):**
   - Hardcodes a 5-slot loop (`1..5`) constructing **`quest.radient.claw.1` .. `quest.radient.claw.5`** (`((rng + i) % 5) + 1`). Arbitrary new row keys in `Quests_Lookup` will **not** be spawned automatically by the radiant quest generator.
   - When spawned via `UEventQueue::PushEventToQueue` (`TimeDelay = 0.0f`), `UQuestTracker::AddNewQuest` immediately inserts an `FQuestBatchState` into `UQuestTracker::m_activeQuests` (`TMap<int32, FQuestBatchState>`), snapshotting `questDef` from `Quests_Lookup`.
2. **Save/Load Serialization Gotcha (`FQuestBatchState::RecordLoad`):**
   - Whiskerwood save files do **NOT** serialize `FQuestBatchDef questDef`. They only serialize `FName questDefKey` (`"quest.radient.claw.1..5"`) and call **`UArcoGameInstance::GetQuestDef(ArcoSys, questDefKey)`** during `RecordLoad`, rebuilding `questDef` from `Quests_Lookup[questDefKey]`.
3. **Exact Save-Load Execution Order (`AArcoSystems::Initialize_FromRecRec`):**
   1. `AArcoSystems::commonBaselineInit` -> `UModManager::TriggerMapMods` (`0x105370a78`) -> **`BP_MapLoad::ReceiveBeginPlay` runs FIRST!**
   2. `UQuestTracker::RecordLoad` (`0x1053ad0c0`) -> rebuilds active quests from `Quests_Lookup[questDefKey]`!
   3. `UModManager::LoadModSaveData` (`0x1053ad86c`) -> loads `ReadModSaveData` from the `.sav` file, then fires `UModAPI::onLoadingFinished` (`OnSaveLoaded`)!
   - **Implication: fixed quest slots (v1.2.0 design).** Nothing identifies the save before `RecordLoad`, so any scheme that rewrites `quest.radient.claw.1..5` at runtime (the earlier pin cache) can rebuild a save's quests from the wrong Claw's row. Instead each slot belongs to one Claw permanently (`FIXED_QUEST_SLOTS` in `scripts/generate_mod_data.py` -> `quests_manifest.tsv`: Persiana 1-2, Birman 3-4, Maine 5). The rows are written once in `BP_Startup` and again in `BP_MapLoad::ReceiveBeginPlay` (still before `RecordLoad`), and never by `house0..2.txt`.
     - Consequence: Claw missions are offered by their slot's owner whoever is visiting, and only 5 of the 15 authored quests are live. Change the table to swap which ones.
     - The commandlet fails the build if a slot has no owner or two owners.
     - Letters: `questDesc` is **not** body text. It is a `MailManLetters` row ID that `Ui_MailLetter` resolves to build the mission letter (sender, `p1_key`..`p3_key`, `voiceover`). So `quests_manifest.tsv` leaves the vanilla `questDesc = radient.claw.N` alone, and `startup.txt` rewrites the vanilla `radient.claw.N` row's `p2_key` to the slot owner's `rc.quest.{h}.{q}.body`, its `voiceover` to that Claw's `VO_<Name>_Q<q>`, and `voiceover_extra` to `None`. `sender`, `p1_key` and `p3_key` stay vanilla: only `claw.birman`, `claw.captaintama` and `claw.dukemicalico` exist as senders. The `Loc_En` keys (`rc.quest.{p,b,t}.title`, `rc.quest.{p,b,t}.1..5.body`) reach the game through `AddNewStrings` from `strings.txt`.
     - **`ADD_ROW` on `MailManLetters` does not work at runtime:** `AddDataTableRow` leaves no row behind, so a `questDesc` pointing at a mod-added letter ID (the old `rc.letter.{p,b,t}.q1..5`) opens nothing. Reuse vanilla rows instead.

---

## 4. UI, Portrait Patching & Pausing Internals (`Whiskerwood-Mac.pak`)

1. **Portraits Ignore `CommonIcons.portrait_claws` on Most Screens:**
   - `Details_FactionDock_New` (`PortraitImage`), `NavalCalendar_Entry` (`PortraitImg`), `DockedShipSpatialNotif`, and `RewardSelectionScreen` call `Common_UI_Functions::ShipToPortrait` / `FactionToPortrait`, which hardcode `Whiskerwood_Cats_Ginger_Final` / `Whiskerwood_Cats_Persian_Final` via `UImage::SetBrushFromTexture`.
   - `UNaviUi::FindDecendentsOfClasses` walks both `UPanelWidget` children and nested `UUserWidget::WidgetTree`.
2. **Tick Group, Frequency & Pause Handling:**
   - `FTimerManager` timers (`K2_SetTimer`) **freeze** while the game is paused! `BP_MapLoad` must set `PrimaryActorTick.bCanEverTick = true`, `SetTickableWhenPaused(true)`, and `PrimaryActorTick.TickGroup = TG_PostUpdateWork`.
   - Do **not** walk every `UUserWidget` in Blueprint on a regular cadence. See section 6 for how `BP_MapLoad` splits the portrait work so no single frame pays for the whole widget list.
3. **Per-Quest Portrait Pinning:**
   - Do **not** match `"Quest"` broadly in `PatchClawPortraits` (that matches parent containers `HudQuestTracker` and `Arcoview_QuestLog`, painting every quest with the same portrait).
   - Match individual leaf cards (`HudQuestEntry`, `MissionCard`, `QuestCondensed`, `MailLetter`, `EmergencyQuest`) and inspect their child `UTextBlock` text (`"Persiana"` -> `PinnedPortrait_0`, `"Birman"`/`"Admiralty"` -> `PinnedPortrait_1`, `"Maine"` -> `PinnedPortrait_2`) so concurrent quests from different Claws display their respective Claw's portrait simultaneously.
   - `"MissionCard"` (not `"MessageQuestMissionCard"`) matches both the `MessageQuestMissionCard` class and the quest-log detail card: `Arcoview_QuestLog` > `MissionCard` is a widget *instance* named `MissionCard`, and it resolves its portrait from its own text (the Claw name in the title).
   - Without the mod, these cards get their portrait from `FactionToPortrait`, which hardcodes Ginger for the claws faction, so every Claw mission shows the same cat until the patch runs.
4. **HUD Tax-Visitor Tracker:** `BP_PlayHud` > `TaxQuestTracker` is matched as a normal (non-quest-card) widget and takes the active Claw's portrait, as in v1.0.

---

## 5. Pre-Arrival Mail, Economy & Ship Livery Gotchas

- **Pre-arrival letter guard:** the commandlet only wires the `Array_Add` onto `AArcoSystems::m_pendingMailNotifs` if that property is Blueprint-visible and not `BlueprintReadOnly`; otherwise it logs a warning and skips the letter so the cook still succeeds. Check the build log for `Skipping m_pendingMailNotifs`.
- **`FMailStyleNotif` Reflection:** Fields of `FMailStyleNotif` are **not** `CPF_BlueprintVisible` (`UK2Node_MakeStruct` exposes no input pins). Populate `PreArrivalNotif_0..2` on `BP_MapLoad`'s CDO in C++ using `FEnumProperty::GetUnderlyingProperty()->SetIntPropertyValue(..., 5)` (`EMailType::NOTIF = 5`) and `ImportText_Direct` for `Key`, `customTitle`, `customText`, and `customIconKey` (`portrait_claws`).
- **Tax Payment Export List:** `Details_FactionDock_New` only displays the 17 items in `FTaxTradeInformation::supportedResources` (`rawfish`, `trinkets`, `wood`, `coal`, `potash`, `copperore`, `goldore`, `nails`, `sail`, `berries`, `flax`, `cotton`, `rocksalt`, `tinore`, `ironore`, `goldbar`, `cannedfood`). Include items from this set in craved exports so price bonuses are visible on the Payment screen.
- **Disabled Resources Crash:** Never reference `Category = drygoods_disabled` or `DISABLED` items (`amber`, `amethyst`, `candles`, `teaset`, `blubber`, `cobaltore`, `steelcannons`) in `ClawsGiftPools`, `ActionResults`, or `Quests_Lookup`.
- **World Effects Duration:** Only use `EffectsLookup` effects with `nDays > 0` in `ClawsGiftPools` (`worldeffect.pirateProtection` has `nDays = 0` and displays `"Effect Lasts 0"`).
- **Mac Metal Ship Livery (`BP_TaxBarge`):** Tint only `Boat3` (sails, sourcing `M_ShipOfTheLine_ClawSail` which compiles `UseTint = true` on macOS Metal SM5/SM6) and `Boat2` (hull); never tint `Boat4`/`Boat5` (wooden gangplanks).
- **Islands (from the IslandProbe test, 99c6e95, removed after v1.2.0 testing):** a loaded save has 27 `NauticalIsland` actors (NauticalKit): 25 `BP_Island_NPC_C`, one `BP_Island_PlayerHidden_C` and one `BP_Island_ClawHomeland_C` (logged on three loads, 2026-12-05 and 2026-12-06). `NauticalIsland::State` (faction, offeredItems and so on) is not Blueprint-visible, so a Blueprint cannot read an island's faction; tell islands apart by object name. `NauticalIsland::ApplyFaction(faction)` is Blueprint-callable and runs with `faction=claw` on an NPC island without error (the first probe build picked `PlayerHidden` by mistake, so filter on `Island_NPC`). The modlog does not show what the change looked like in game or whether it survives a save and reload; test that before building a feature on it. To bring the probe back, see commit 99c6e95.

---

## 6. Performance (v1.2.0)

Players reported much lower FPS with the mod. Nearly all of it came from `BP_MapLoad`'s portrait pass. Everything below is an estimate from reading the generated graph: none of it has been profiled in game yet.

- **Blueprint pure nodes re-run for every impure node that consumes them.** A `GetObjectName` feeding four branches runs four times, and a `BooleanOR` chain never short-circuits, so every `Contains` in it runs every time. Write a value that several nodes need into a member variable once (`CurWidgetName`, `bWantWidget`, `bIsAnyTaxWidget`, `bIsQuestCardWidget`) and read the variable.
- **Native calls are cheap, the Blueprint loop is not.** `GetAllWidgetsOfClass(UUserWidget, TopLevelOnly=false)` gathers 15,000+ widgets natively in well under a millisecond. The cost was the Blueprint loop doing ~4 `GetObjectName`, ~24 `Contains` and ~20 `BooleanOR` per widget, every 10 frames and again every second from `OnTimerTick` via `UpdateDockMedallion`.
- **Strong widget arrays leak.** A `UPROPERTY` array of widgets keeps orphaned widgets (and, through their Outer chain, whole screens) alive. The old `TempWidgets` was never emptied and was refilled from `GetAllWidgetsOfClass` while still holding the previous list, so no orphaned `UUserWidget` in the level was ever garbage-collected; the widget count and the scan cost grew over a session. `PatchedImages` had the same cycle on a smaller scale. Persistent widget lists are now soft references (`TargetWidgets`, `PendingTargets`, `PatchedImages`, resolved with `Conv_SoftObjectReferenceToObject` + cast), and the strong `TempWidgets` snapshot is emptied as soon as each pass ends.
- **Current portrait pipeline in `BP_MapLoad`:**
  - `CheckPortraitWidgetChange` (every 10 frames, when no pass is running): takes the `GetAllWidgetsOfClass` snapshot and starts a discovery pass if the widget count changed, or after 12 quiet checks (~2 s at 60 fps) so a widget swapped in at an unchanged count is still found.
  - `DiscoverPortraitWidgets` (every frame while a pass runs): classifies at most 2,000 widgets of the snapshot by name and collects matches into `PendingTargets`. A full 15,000-widget pass takes ~8 frames. When it finishes, `PendingTargets` becomes `TargetWidgets` and `PatchClawPortraits` runs at once.
  - `PatchClawPortraits` (every 10 frames, and from `UpdateDockMedallion`): walks only `TargetWidgets` (typically a few dozen) with the same per-widget logic as before.
  - `ReassertClawPortraits` (all other frames): re-applies the recorded textures and prunes images that have been garbage-collected.
  - Worst-case delay before a newly created widget shows the Claw portrait is about 20 frames (10 to the next change check plus ~8 of discovery), up from 10.
- **Why not scan only top-level widgets?** `GetAllWidgetsOfClass(TopLevelOnly=true)` only returns widgets in the viewport. `DockedShipSpatialNotif` and `BP_DockedBoatUI_TaxShip` are likely hosted by world-space `UWidgetComponent`s, which that call does not return, and `FindDecendentsOfClasses` from `BP_PlayHud` would still hand thousands of widgets back to a Blueprint loop. The change-gated, sharded full scan keeps the old coverage.
- **`OnTimerTick`:** `AArcoSystems` is cached in `CachedArcoSystems` and only re-fetched when invalid. The per-second `UpdateDockMedallion` call is gone because `ReceiveTick` already runs `PatchClawPortraits` every 10 frames (and keeps ticking while paused). `UpdateShipLivery` (every 5 s: two `GetAllActorsOfClass` plus component loops over a handful of ships) is cheap and unchanged.
- **Known-non-match cache (round 2):** discovery stores each widget's name and checks a String Set, `KnownNonTargetNames`, before classifying. A miss adds the name, so each non-target object name is classified once per session. The set is cleared if it passes 50,000 entries. Names are keyed by object name, not widget pointer, so the set holds no references and cannot leak widgets.
- **Tax / Quest early check:** the classifier branches on `Contains("Tax")` and `Contains("Quest")` before testing the specific Tax and Quest families, so most new widgets cost two `Contains` calls rather than the full list.
- **Function output terminals are GC roots too:** the ubergraph keeps `GetAllWidgetsOfClass`'s `FoundWidgets` output alive after the call. `Array_Clear` on the output pin itself, not just on the variable it was copied into.
- **Player switch:** Mod Settings has "Royal Claws: Portrait Patching" (optionId `RoyalClaws-Portraits`, On/Off, default On). Off skips discovery, patching and reassert entirely, and hides the tax dossier too: the dossier only knows the Upcoming Taxes screen is open because the portrait pass sees a visible Arcoview_TaxOffice/TaxReport in TargetWidgets, so keeping it alive while Off would mean keeping the scan the switch exists to test and resets the change counter, so turning it back On triggers a fresh discovery. It is re-read on save load and every timer tick.
- **Perf log line:** every 300 timer ticks (about 5 minutes at normal speed; the timer follows game speed) `modlog.txt` gets `[RoyalClaws] Perf: widgets=N targets=N images=N nameCache=N portraitsEnabled=true|false`. A `widgets` count that only climbs points to a leak; `targets` should stay small.
- **Portrait size:** the three Claw portraits are 1024², down from 2048² (about 4 MB to 1.4 MB each source). UI-group textures have no mips and the largest mod draw is a 180 px dossier brush, so 2048 was only memory cost. Originals are in git history.
- **Untested node types (round 2):** `UBlueprintSetLibrary` `Set_Contains` / `Set_Add` / `Set_Length` / `Set_Clear` through `UK2Node_CallFunction`, `Array_Clear` wired to a function output pin, `Conv_IntToString`, `Conv_BoolToString`. Check these first if the commandlet fails to compile.
- **Messages list (`EventNotif_C`, owner `EventQueue_Display`):** an entry holds only `EventType` ("Quest Complete", "Message", "World Event!", "Obituaries"), `ToolTip` and an `eventIcon` image; nothing names its quest. The vanilla icon is the quest giver's `FactionToPortrait` (pirate quests show `whiskerwood_pirate_temp`, Claw quests the vanilla cat). The "Quest Complete" entries appear in the same order as the completable rows of `HudQuestTracker` (`HudQuestEntry_C` rows with `questTitle_1`, `count`, `MaxAsDivVal`), seen in the 2026-12-06 diagnostic: tracker Birman, Pirate, Birman matched Messages Claw, pirate, Claw. `PatchEventQueuePortraits` pairs them by order and gives each "Quest Complete" entry its quest's Claw; the main pass no longer touches `EventNotif` icons. Single observation so far: if a later log shows the orders diverge, this pairing is the thing to revisit.
- **Escort lag on the dock screen (2026-12-06):** a Claw arriving with 6 or 7 escorts made clicking the dock lag; visits without escorts were fine. Two things scaled with ship count. (1) `NavalCalendar`, `NavalCalendarDay` and `NavalCalendar_Entry` were portrait targets as well as `Details_FactionDock_New`, whose scan already covers the whole calendar, so each entry's images were walked up to four times every pass. Only `Details_FactionDock_New` is matched now. (2) The game rebuilds the dock screen while it is open and old copies (top-level, parent `None`) live until garbage collection: the log had four at once. The pass now skips any target that is not visible, and a dock screen that is not `IsInViewport`. If the dock portrait ever stops changing, the viewport test is the first suspect: world-space widgets such as `DockedShipSpatialNotif` are deliberately exempt.
- **Slot voiceovers:** each live fixed quest slot has its own recording, `Audio/VO_<Name>_Slot<N>.wav` (Persiana 1 and 2, Birman 3 and 4, Tama 5), which reads that slot's `rc.quest.{h}.{q}.body` word for word (since 2026-12-06 a short in-character letter of two or three sentences, goal and count kept explicit; the body is shown only on the letter, not on quest cards); `radient.claw.N|voiceover` points at it. The older `VO_<Name>_Q1..5` lines are generic and match none of the live goals. Recorded with the Claws' custom Gemini TTS voices and styles listed in `VOICE_IDS.md` (24 kHz mono, loudness matched to each Claw's Mission file). If a slot's body text changes, re-record its line, and add any new file to `AudioNames` in the commandlet or it will not be imported.
- **Timers freeze while a letter is open:** opening a letter pauses the game, so anything driven by `OnTimerTick` (`K2_SetTimer`) does not run then. `DiagDumpTargets` is also called from `PatchClawPortraits` (tick-driven) for that reason.
- **Diagnostic build (temporary):** `DiagDumpTargets` runs from `OnTimerTick` while portraits are On and logs each newly visible `TargetWidgets` entry once (at most 60 per session): `[RoyalClaws] Diag: widget=... class=... owner=... parent=...`, then every descendant text block (`Diag:   text <name> = <text>`) and image (`Diag:   img <name> visible=... res=<brush resource path> resClass=...`). It exists to find what identifies the quest behind a Messages-list entry and what draws the large header portrait on quest letters. Remove it with the real fix.
- **Still open:** overriding `Common_UI_Functions` so the vanilla portrait lookup returns the Claw directly would remove the widget scan altogether.
