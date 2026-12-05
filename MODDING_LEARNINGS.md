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
   - **Implication for Mission Pinning:**
     - Never overwrite all 5 `quest.radient.claw.1..5` rows blindly in `house0..2.txt`.
     - Track `QuestSlotOwner_1..5` (`-1` = free, `0` = Persiana, `1` = Birman, `2` = Baron Maine) by inspecting `AArcoSystems::m_questTracker->m_activeQuests` (all `BlueprintReadOnly`, `EPropertyFlags = 0x15`, readable via `UBlueprintMapLibrary::Map_Values` + `UK2Node_BreakStruct`).
     - Mirror `QuestSlotOwner_1..5` into **both** a `USaveGame` cache (`BP_RoyalClawsSaveGame` in slot `"RoyalClaws_QuestPinCache"`, loaded in `ReceiveBeginPlay` *before* `UQuestTracker::RecordLoad` runs!) **and** `WriteModSaveData("RoyalClaws", "QuestSlotOwner_1..5")` (reconciled in `OnSaveLoaded` for multi-save-slot accuracy).
     - **Known limit:** that cache is one global slot, and nothing identifies the save before `RecordLoad`, so the first load of a *different* save rebuilds its pinned quests from the wrong rows. `QuestPinToken` (in `.sav` and the cache) detects this in `OnSaveLoaded` and logs a WARNING; the cache is then rewritten for that save, so its next load is right. `SaveQuestPins` does nothing until `bSaveLoaded`. The cache is written when pins change, not when the game saves, so quitting without saving can also leave it ahead of the `.sav`.
     - Use permanent per-house `MailManLetters` rows (`rc.letter.{p,b,t}.q1..5`) and permanent `Loc_En` keys (`rc.quest.{p,b,t}.title`, `rc.quest.{p,b,t}.1..5.body`) seeded once in `startup.txt` / `strings.txt`.

---

## 4. UI, Portrait Patching & Pausing Internals (`Whiskerwood-Mac.pak`)

1. **Portraits Ignore `CommonIcons.portrait_claws` on Most Screens:**
   - `Details_FactionDock_New` (`PortraitImage`), `NavalCalendar_Entry` (`PortraitImg`), `DockedShipSpatialNotif`, and `RewardSelectionScreen` call `Common_UI_Functions::ShipToPortrait` / `FactionToPortrait`, which hardcode `Whiskerwood_Cats_Ginger_Final` / `Whiskerwood_Cats_Persian_Final` via `UImage::SetBrushFromTexture`.
   - `UNaviUi::FindDecendentsOfClasses` walks both `UPanelWidget` children and nested `UUserWidget::WidgetTree`.
2. **Tick Group, Frequency & Pause Handling:**
   - `FTimerManager` timers (`K2_SetTimer`) **freeze** while the game is paused! `BP_MapLoad` must set `PrimaryActorTick.bCanEverTick = true`, `SetTickableWhenPaused(true)`, and `PrimaryActorTick.TickGroup = TG_PostUpdateWork`.
   - Do **not** run the full `PatchClawPortraits` scan every frame: the name filter runs *after* `GetAllWidgetsOfClass(UUserWidget)`, so Blueprint still walks 15,000+ widgets with ~15 string checks each. `ReceiveTick` (in `TG_PostUpdateWork`) runs the full scan every 10 frames; the other frames run `ReassertClawPortraits`, which only re-applies the textures the last scan set on the images it recorded (`PatchedImages` / `PatchedImageTex`). That still beats `AArcoSystems::Tick` overwrites on `Details_FactionDock_New` / `NavalCalendar_Entry` before Slate renders; a newly opened widget can show the vanilla portrait for up to 10 frames.
3. **Per-Quest Portrait Pinning:**
   - Do **not** match `"Quest"` broadly in `PatchClawPortraits` (that matches parent containers `HudQuestTracker` and `Arcoview_QuestLog`, painting every quest with the same portrait).
   - Match individual leaf cards (`HudQuestEntry`, `MessageQuestMissionCard`, `QuestCondensed`, `MailLetter`) and inspect their child `UTextBlock` text (`"Persiana"` -> `PinnedPortrait_0`, `"Birman"`/`"Admiralty"` -> `PinnedPortrait_1`, `"Maine"` -> `PinnedPortrait_2`) so concurrent quests from different Claws display their respective Claw's portrait simultaneously.

---

## 5. Pre-Arrival Mail, Economy & Ship Livery Gotchas

- **`FMailStyleNotif` Reflection:** Fields of `FMailStyleNotif` are **not** `CPF_BlueprintVisible` (`UK2Node_MakeStruct` exposes no input pins). Populate `PreArrivalNotif_0..2` on `BP_MapLoad`'s CDO in C++ using `FEnumProperty::GetUnderlyingProperty()->SetIntPropertyValue(..., 5)` (`EMailType::NOTIF = 5`) and `ImportText_Direct` for `Key`, `customTitle`, `customText`, and `customIconKey` (`portrait_claws`).
- **Tax Payment Export List:** `Details_FactionDock_New` only displays the 17 items in `FTaxTradeInformation::supportedResources` (`rawfish`, `trinkets`, `wood`, `coal`, `potash`, `copperore`, `goldore`, `nails`, `sail`, `berries`, `flax`, `cotton`, `rocksalt`, `tinore`, `ironore`, `goldbar`, `cannedfood`). Include items from this set in craved exports so price bonuses are visible on the Payment screen.
- **Disabled Resources Crash:** Never reference `Category = drygoods_disabled` or `DISABLED` items (`amber`, `amethyst`, `candles`, `teaset`, `blubber`, `cobaltore`, `steelcannons`) in `ClawsGiftPools`, `ActionResults`, or `Quests_Lookup`.
- **World Effects Duration:** Only use `EffectsLookup` effects with `nDays > 0` in `ClawsGiftPools` (`worldeffect.pirateProtection` has `nDays = 0` and displays `"Effect Lasts 0"`).
- **Mac Metal Ship Livery (`BP_TaxBarge`):** Tint only `Boat3` (sails, sourcing `M_ShipOfTheLine_ClawSail` which compiles `UseTint = true` on macOS Metal SM5/SM6) and `Boat2` (hull); never tint `Boat4`/`Boat5` (wooden gangplanks).
