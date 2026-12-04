# RoyalClaws — Unreal Engine 5.8 Blueprint Assembly & Test Guide

Everything outside of the cooked `.pak` file is **already generated, validated, and staged** in `/Users/aden/Library/Application Support/Epic/Whiskerwood/Saved/mods/RoyalClaws/`.

Because all 10 reward/sacrifice pools, payment thresholds, portrait swaps, and UI strings are driven by external `.txt` command tables via `UModAPI::ReadModTextFile`, **your Unreal Blueprints stay tiny (~25 nodes total)**—and once you cook `RoyalClaws.pak` **once**, you can tweak any item count, threshold, or string directly on your Mac by editing `scripts/generate_mod_data.py` and running `./scripts/install_to_game.sh` without reopening Unreal!

---

## Step 1: Set Up the Mod Folder in `Whiskerwood-Project` (Windows)

1. Follow the [Whiskerwood-Project README](https://github.com/Whiskerwood-Modding/Whiskerwood-Project) to open `Whiskerwood.uproject` in the custom UE 5.8 Editor.
2. Click the **Mod Tools** toolbar button -> **`New mod...`** -> enter **`RoyalClaws`** (exact casing).
   * This automatically creates `/Game/Mods/RoyalClaws/` and `PAL_RoyalClaws` with a dedicated non-zero Chunk ID.
3. Inside `/Game/Mods/RoyalClaws/`, create a subfolder named **`Portraits`**.
4. Drag and drop the three `2048x2048` PNGs from `Portraits/` into `/Game/Mods/RoyalClaws/Portraits/`:
   * `T_Portrait_Persiana`
   * `T_Portrait_Birman`
   * `T_Portrait_Tama`
   * *(Optional check)* Double-click each imported texture and set **Texture Group** to `UI` so mip/compression settings stay crisp in UI panels, then **Save All**.

*(Optional Workshop Self-Contained Alternative: `UnrealImport/DT_RoyalClawsPools.json` is also ready if you ever want to drag-and-drop import a standalone `UDataTable` asset using Row Type `ClawsGiftPool` instead of external `.txt` files.)*

---

## Step 2: Create Shared Helper Blueprint `BP_RoyalClawsLib` (or Actor Base)

Create an **Actor** Blueprint `/Game/Mods/RoyalClaws/BP_RoyalClawsHelper` (or a Blueprint Function Library) with one reusable function **`ApplyCommandFile(Filename : String)`**:

1. Call **`Get Mod API`** -> **`Read Mod Text File`** (`Mod Name = "RoyalClaws"`, `Filename = Filename`).
2. Create a local variable **`PendingStrings`** of type `Map<Name, String>` (Clear it at start).
3. **`Parse Into Array`** on the returned text using delimiter `"\n"` (`Cull Empty = true`).
4. **`For Each Loop`** over lines:
   * **`Trim`** and **`Trim Trailing`** on the line.
   * Skip if empty or **`Starts With`** `"#"` or `"[["`.
   * **`Parse Into Array`** on the line using tab delimiter `"\t"` (`Cull Empty = false`).
   * Read `Parts[0]` (`Op`), `Parts[1]` (`TableOrLang`), `Parts[2]` (`Target`), `Parts[3]` (`Value`):
     * **Branch `Op == "ADD_ROW"`**:
       * Call **`Add Data Table Row`** (`datatableName = Name(TableOrLang)`, `rowId = Name(Target)`).
     * **Branch `Op == "WRITE"`**:
       * **`Split`** `Target` on `"|"` -> `LeftS` = `RowId`, `RightS` = `ColName`.
       * Call **`Write Data Table Value`** (`datatableName = Name(TableOrLang)`, `rowId = Name(RowId)`, `ColumnName = Name(ColName)`, `valueStringified = Value`).
     * **Branch `Op == "STRING"`**:
       * **`Map Add`** onto `PendingStrings` (`Key = Name(Target)`, `Value = Value`).
5. On Loop **Completed**:
   * If `PendingStrings` **`Length > 0`**:
     * Call **`Add New Strings`** (`langId = "dev"`, `idStringPairs = PendingStrings`)
     * Call **`Add New Strings`** (`langId = "en"`, `idStringPairs = PendingStrings`)
     *(Per `Localization.md`, calling `dev` then `en` once at the end avoids widget-rebuild stutter and ensures overrides take priority.)*

---

## Step 3: Wire `BP_Startup` (`/Game/Mods/RoyalClaws/BP_Startup`)

Parent Class: **`Actor`**. On **`Event BeginPlay`**:

1. **`Get Mod API`**:
2. Register the three non-default DataTables (pick the game assets directly in the `Table` dropdown):
   * **`Add Data Table`**: `datatableName = "CommonIcons"`, `Table = /Game/Data/AssetLookups/CommonIcons`
   * **`Add Data Table`**: `datatableName = "ClawsGiftPools"`, `Table = /Game/Data/ClawsGiftPools`
   * **`Add Data Table`**: `datatableName = "TaxPaymentThresholds"`, `Table = /Game/Data/TaxPaymentThresholds`
3. Spawn or call **`ApplyCommandFile("startup.txt")`** (adds all 9 house gift pools + `pool_tama_sacrifice`).
4. Load `strings.txt`:
   * **`Read Mod Text File`** (`"RoyalClaws"`, `"strings.txt"`), split lines on `"\n"`, skip lines starting with `"[["`, split each line on `"\t"` into a `Map<Name, String>`, then call **`Add New Strings("dev", Map)`** and **`Add New Strings("en", Map)`**.
5. **`Log Message`** (`"[RoyalClaws] BP_Startup complete: 10 pools & strings registered"`, `doPrependDate = true`).

---

## Step 4: Wire `BP_MainMenuLoad` (`/Game/Mods/RoyalClaws/BP_MainMenuLoad`)

Parent Class: **`Actor`**. On **`Event BeginPlay`**:

1. Call **`Register Mod Options`** on `Get Mod API`:
   * `optionId`: `"RoyalClaws-Mode"`
   * `optionDisplayName`: `"Royal Claws: Rotation Order"`
   * `Values`: `["Cycle (Persiana -> Birman -> Maine)", "Random Each Ship", "Always Lady Persiana", "Always Admiral Birman", "Always Baron Maine"]`
   * `DefaultValue`: `"Cycle (Persiana -> Birman -> Maine)"`
   * `optionDescription`: `"Controls how the 3 Royal Cat Overlords visit your island."`

---

## Step 5: Wire `BP_MapLoad` (`/Game/Mods/RoyalClaws/BP_MapLoad`)

Parent Class: **`Actor`**. Variables:
* `ActiveHouse` (`Integer`, default `0`)
* `WasShipPresent` (`Boolean`, default `false`)

### Function `ApplyActiveHouse(HouseIndex : Integer)`
1. Check `Read Mod Option Value("RoyalClaws-Mode", "Cycle (Persiana -> Birman -> Maine)")`:
   * If `"Always Lady Persiana"` -> force `HouseIndex = 0`
   * If `"Always Admiral Birman"` -> force `HouseIndex = 1`
   * If `"Always Baron Maine"` -> force `HouseIndex = 2`
2. Select filename (`0 -> "house0.txt"`, `1 -> "house1.txt"`, `2 -> "house2.txt"`).
3. Call **`ApplyCommandFile(Filename)`**.
4. **`Write Mod Save Data`** (`modId = "RoyalClaws"`, `Key = "ActiveHouse"`, `Value = ToString(HouseIndex)`).
5. **`Log Message`** (`"[RoyalClaws] Applied House " + ToString(HouseIndex)`, `true`).

### `Event BeginPlay`
1. Bind an event **`OnLoaded`** to `Get Mod API` -> **`onLoadingFinished`**.
2. In **`OnLoaded`**:
   * Read saved index: `ActiveHouse = StringToInt(ReadModSaveData("RoyalClaws", "ActiveHouse", "0"))`.
   * Call **`ApplyActiveHouse(ActiveHouse)`**.
   * **`Set Timer by Event`** (`Time = 2.0`, `Looping = true`) -> **`CheckTaxShipState`**.

### Timer Event `CheckTaxShipState`
1. **`Get All Actors Of Class`** (`ActorClass = /Game/Code/Nautical/Ships/BP_Ship_TaxCollector`) -> check `Length > 0` (`IsPresent`).
2. **If `IsPresent == true` and `WasShipPresent == false`** *(Tax Ship just arrived!)*:
   * Set `WasShipPresent = true`.
   * **`Log Message`** (`"[RoyalClaws] Tax ship arrived for House " + ToString(ActiveHouse)`, `true`).
   * *(v0.2 Hook: Apply house Sail/Flag MaterialInstance to the ship actor here!)*
3. **If `IsPresent == false` and `WasShipPresent == true`** *(Tax Ship just departed!)*:
   * Set `WasShipPresent = false`.
   * *(Wait **1.5s Delay** first so `RewardSelectionScreen` / `pool_tama_sacrifice` finishes reading the departed ship's `TaxPaymentThresholds` before rotating to the next cat!)*
   * Advance `ActiveHouse`:
     * If `"Random Each Ship"` -> `Random Integer in Range (0, 2)`
     * Else -> `(ActiveHouse + 1) % 3`
   * Call **`ApplyActiveHouse(ActiveHouse)`** (so the *Tax Office / Tax Report* portrait immediately previews the *next* arriving Cat Overlord!).

---

## Step 6: Package & Test on Your Mac

1. In Unreal Editor, package the project (**Platforms -> Windows -> Package Project**).
2. Grab `Windows/Whiskerwood/Content/Paks/pakchunk<ID>-Windows.pak` (where `<ID>` is the Chunk ID inside `PAL_RoyalClaws`, **never** `pakchunk0`) and copy it to your Mac.
3. On your Mac, install it with one command:
   ```bash
   /Users/aden/general-admin/whiskerwood-royal-claws/scripts/install_to_game.sh ~/Downloads/pakchunk1-Windows.pak
   ```
4. Open a second terminal to watch live mod logs:
   ```bash
   /Users/aden/general-admin/whiskerwood-royal-claws/scripts/watch_modlog.sh
   ```
5. Reinstall/launch **Whiskerwood** via Steam and test:
   * **Test 1 (Portrait & Master Craftsman):** Set Mod Option to *Always Lady Persiana*, pay `>= 115%` on a tax ship, and verify her Persian portrait + the **"Sponsored Master Craftsman"** reward card.
   * **Test 2 (Baron Maine's Blood Tithe):** Set Mod Option to *Always Baron Maine*, intentionally pay `< 100%` (`50%`–`75%`), send the ship, and verify the **Blood Tithe** selection screen forces you to surrender a Whisker caste!
