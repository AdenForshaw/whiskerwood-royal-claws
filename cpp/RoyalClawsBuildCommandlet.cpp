#include "RoyalClawsBuildCommandlet.h"

#include "AssetRegistry/AssetRegistryModule.h"
#include "AssetToolsModule.h"
#include "AutomatedAssetImportData.h"
#include "Blueprint/UserWidget.h"
#include "Blueprint/WidgetBlueprintLibrary.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/BoxComponent.h"
#include "Components/Button.h"
#include "Components/ButtonSlot.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/Image.h"
#include "Components/Overlay.h"
#include "Components/OverlaySlot.h"
#include "Components/PrimitiveComponent.h"
#include "Components/ProgressBar.h"
#include "Components/SizeBox.h"
#include "Components/StaticMeshComponent.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Components/WidgetComponent.h"
#include "EdGraph/EdGraph.h"
#include "EdGraph/EdGraphPin.h"
#include "EdGraphSchema_K2.h"
#include "Engine/Blueprint.h"
#include "Engine/BlueprintGeneratedClass.h"
#include "Engine/DataTable.h"
#include "Engine/PrimaryAssetLabel.h"
#include "Engine/Texture2D.h"
#include "GameFramework/Actor.h"
#include "HAL/FileManager.h"
#include "IAssetTools.h"
#include "K2Node_AddDelegate.h"
#include "K2Node_BreakStruct.h"
#include "K2Node_CallArrayFunction.h"
#include "K2Node_CallFunction.h"
#include "K2Node_ClassDynamicCast.h"
#include "K2Node_ComponentBoundEvent.h"
#include "K2Node_CreateDelegate.h"
#include "K2Node_CustomEvent.h"
#include "K2Node_DynamicCast.h"
#include "K2Node_EnumEquality.h"
#include "K2Node_FunctionEntry.h"
#include "K2Node_Event.h"
#include "K2Node_ExecutionSequence.h"
#include "K2Node_IfThenElse.h"
#include "K2Node_MakeArray.h"
#include "K2Node_MakeMap.h"
#include "K2Node_MakeStruct.h"
#include "K2Node_Self.h"
#include "K2Node_VariableGet.h"
#include "K2Node_VariableSet.h"
#include "Kismet/BlueprintMapLibrary.h"
#include "Kismet/BlueprintSetLibrary.h"
#include "Kismet/KismetNodeHelperLibrary.h"
#include "Components/PanelWidget.h"
#include "Kismet/GameplayStatics.h"
#include "Kismet/KismetArrayLibrary.h"
#include "Kismet/KismetMathLibrary.h"
#include "Kismet/KismetStringLibrary.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Engine/CollisionProfile.h"
#include "Engine/SCS_Node.h"
#include "Engine/SimpleConstructionScript.h"
#include "Engine/InheritableComponentHandler.h"
#include "Engine/StaticMesh.h"
#include "Kismet/KismetTextLibrary.h"
#include "Materials/Material.h"
#include "Materials/MaterialInstanceConstant.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Kismet2/BlueprintEditorUtils.h"
#include "Kismet2/KismetEditorUtilities.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "Sound/SoundWave.h"
#include "UObject/SavePackage.h"
#include "UObject/UObjectIterator.h"
#include "UObject/UnrealType.h"
#include "WidgetBlueprint.h"
#include "WidgetBlueprintFactory.h"

DEFINE_LOG_CATEGORY_STATIC(LogRoyalClawsBuild, Log, All);

namespace
{
	// Text the quest-card portrait matchers look for, per Claw (0 Persiana, 1 Birman, 2 Maine): the English name
	// plus the form each translation uses in loc/<code>.tsv (de keeps the English names). Japanese and Korean use the
	// title too, as their bare "Maine" also means "main". Keep in step with the name table in TRANSLATING.md.
	// A survivors quest row names its Claw nowhere (its title leaves the name out and its goal is a Letter of
	// Recommendation), so before 1.5.3 it could keep another Claw's face. Its titles are matched as well;
	// generate_mod_data.py stops if one of them is missing here.
	const TCHAR* const ClawMatchNames0[] = {
		TEXT("Persiana"),
		TEXT("\u30DA\u30EB\u30B7\u30A2\u30CA"), // ja ペルシアナ
		TEXT("\uD398\uB974\uC2DC\uC544\uB098"), // ko 페르시아나
		TEXT("\u4F69\u5C14\u897F\u5B89\u5A1C"), // zh 佩尔西安娜
		TEXT("A Sad Little Colony"), // rc.s0.title en
		TEXT("Eine traurige kleine Kolonie"), // rc.s0.title de Eine traurige kleine Kolonie
		TEXT("\u54C0\u308C\u306A\u5C0F\u3055\u306A\u690D\u6C11\u5730"), // rc.s0.title ja 哀れな小さな植民地
		TEXT("\uAC00\uC5FE\uC740 \uC791\uC740 \uC2DD\uBBFC\uC9C0"), // rc.s0.title ko 가엾은 작은 식민지
		TEXT("\u53EF\u601C\u7684\u5C0F\u6B96\u6C11\u5730"), // rc.s0.title zh 可怜的小殖民地
	};
	const TCHAR* const ClawMatchNames1[] = {
		TEXT("Birman"),
		TEXT("Admiralty"),
		TEXT("\u30D0\u30FC\u30DE\u30F3"), // ja バーマン
		TEXT("\uBC84\uB9CC"), // ko 버만
		TEXT("\u4F2F\u66FC"), // zh 伯曼
		TEXT("Survivors at Sea"), // rc.s1.title en
		TEXT("\u00DCberlebende auf See"), // rc.s1.title de Überlebende auf See
		TEXT("\u6D77\u4E0A\u306E\u751F\u5B58\u8005"), // rc.s1.title ja 海上の生存者
		TEXT("\uBC14\uB2E4\uC758 \uC0DD\uC874\uC790\uB4E4"), // rc.s1.title ko 바다의 생존자들
		TEXT("\u6D77\u4E0A\u7684\u5E78\u5B58\u8005"), // rc.s1.title zh 海上的幸存者
	};
	const TCHAR* const ClawMatchNames2[] = {
		TEXT("Maine"),
		TEXT("\u30E1\u30A4\u30F3\u7537\u7235"), // ja メイン男爵
		TEXT("\uBA54\uC778 \uB0A8\uC791"), // ko 메인 남작
		TEXT("\u7F05\u56E0"), // zh 缅因
		TEXT("Miners for Hire"), // rc.s2.title en
		TEXT("Bergleute zu vermieten"), // rc.s2.title de Bergleute zu vermieten
		TEXT("\u96C7\u308F\u308C\u9271\u592B"), // rc.s2.title ja 雇われ鉱夫
		TEXT("\uACE0\uC6A9\uD560 \uAD11\uBD80\uB4E4"), // rc.s2.title ko 고용할 광부들
		TEXT("\u5F85\u96C7\u7684\u77FF\u5DE5"), // rc.s2.title zh 待雇的矿工
	};

	// ORs Has(name) over one Claw's match names, so a translated title finds the same portrait as the English one.
	template <typename FHas, typename FOr, size_t N>
	UEdGraphPin* AnyClawName(const TCHAR* const (&Names)[N], FHas&& Has, FOr&& Or)
	{
		UEdGraphPin* Result = Has(Names[0]);
		for (size_t i = 1; i < N; ++i)
		{
			Result = Or(Result, Has(Names[i]));
		}
		return Result;
	}

	// 1.6.3: the RoyalClaws-Mode choices with the base game's own tax collector ("Base Game": every Claw collects tax,
	// so "Tax Collector" did not say which one): after Baron Maine in the cycle, or on every visit. Added at the end of
	// the list, so players' saved choices (stored as the text) keep their meaning.
	static const TCHAR* const RcModeCollector = TEXT("Cycle (Persiana -> Birman -> Maine -> Base Game)");
	static const TCHAR* const RcModeAlwaysBase = TEXT("Always Base Game");

	// 1.6.3: the game's text table for a language id: "de" -> Loc_De, "es-mx" -> Loc_Es-Mx, "zh-tw" -> Loc_Zh-Tw.
	FString RcLocTableFor(const FString& Lang)
	{
		if (Lang == TEXT("en")) return TEXT("Loc_En");
		TArray<FString> Parts;
		Lang.ParseIntoArray(Parts, TEXT("-"));
		for (FString& Part : Parts) if (Part.Len()) Part = Part.Left(1).ToUpper() + Part.Mid(1);
		return TEXT("Loc_") + FString::Join(Parts, TEXT("-"));
	}

	struct FTsvCommand
	{
		FString Op;
		FString TableOrLang;
		FString Target;
		FString Value;
	};

	UEdGraphPin* FindPinCI(UEdGraphNode* Node, const FString& Name, EEdGraphPinDirection Dir = EGPD_MAX)
	{
		for (UEdGraphPin* Pin : Node->Pins)
		{
			if (Pin && (Dir == EGPD_MAX || Pin->Direction == Dir) &&
				Pin->PinName.ToString().Equals(Name, ESearchCase::IgnoreCase))
			{
				return Pin;
			}
		}
		UE_LOG(LogRoyalClawsBuild, Error, TEXT("Pin '%s' not found on node '%s'. Available pins:"), *Name, *Node->GetName());
		for (UEdGraphPin* Pin : Node->Pins)
		{
			if (Pin)
			{
				UE_LOG(LogRoyalClawsBuild, Error, TEXT("  - '%s' (Dir=%d, Cat=%s)"),
					*Pin->PinName.ToString(), (int32)Pin->Direction, *Pin->PinType.PinCategory.ToString());
			}
		}
		return nullptr;
	}

	UK2Node_CallFunction* MakeCall(UEdGraph* Graph, UFunction* Func)
	{
		check(Func);
		UK2Node_CallFunction* Node = NewObject<UK2Node_CallFunction>(Graph);
		Graph->AddNode(Node, false, false);
		Node->CreateNewGuid();
		Node->SetFromFunction(Func);
		Node->PostPlacedNewNode();
		Node->AllocateDefaultPins();
		return Node;
	}

	UK2Node_Self* MakeSelf(UEdGraph* Graph)
	{
		UK2Node_Self* Node = NewObject<UK2Node_Self>(Graph);
		Graph->AddNode(Node, false, false);
		Node->CreateNewGuid();
		Node->PostPlacedNewNode();
		Node->AllocateDefaultPins();
		return Node;
	}

	void LinkExec(UEdGraphPin*& TailExecPin, UEdGraphNode* NextNode)
	{
		UEdGraphPin* InExec = FindPinCI(NextNode, UEdGraphSchema_K2::PN_Execute.ToString(), EGPD_Input);
		check(TailExecPin && InExec);
		TailExecPin->MakeLinkTo(InExec);
		TailExecPin = FindPinCI(NextNode, UEdGraphSchema_K2::PN_Then.ToString(), EGPD_Output);
	}

	UK2Node_CallFunction* MakeModApiCall(
		UEdGraph* Graph,
		UClass* ModApiClass,
		const FString& FuncName,
		UEdGraphPin* ModApiObjPin,
		UEdGraphPin* ActorSelfPin)
	{
		UFunction* Func = ModApiClass->FindFunctionByName(FName(*FuncName));
		if (!Func)
		{
			for (TFieldIterator<UFunction> It(ModApiClass); It; ++It)
			{
				if (It->GetName().Equals(FuncName, ESearchCase::IgnoreCase))
				{
					Func = *It;
					break;
				}
			}
		}
		checkf(Func, TEXT("ModAPI function not found: %s"), *FuncName);

		UK2Node_CallFunction* Node = MakeCall(Graph, Func);
		if (UEdGraphPin* TargetPin = FindPinCI(Node, UEdGraphSchema_K2::PN_Self.ToString(), EGPD_Input))
		{
			if (ModApiObjPin)
			{
				ModApiObjPin->MakeLinkTo(TargetPin);
			}
		}
		if (UEdGraphPin* WcPin = FindPinCI(Node, TEXT("WorldContext"), EGPD_Input))
		{
			ActorSelfPin->MakeLinkTo(WcPin);
		}
		return Node;
	}

	void EmitGetModApi(
		UEdGraph* Graph,
		UClass* ModApiClass,
		UEdGraphPin*& TailExec,
		UEdGraphPin*& OutSelfPin,
		UEdGraphPin*& OutApiPin)
	{
		OutSelfPin = FindPinCI(MakeSelf(Graph), UEdGraphSchema_K2::PN_Self.ToString(), EGPD_Output);
		UK2Node_CallFunction* GetApi = MakeModApiCall(Graph, ModApiClass, TEXT("GetModAPI"), nullptr, OutSelfPin);
		if (GetApi->FindPin(UEdGraphSchema_K2::PN_Execute))
		{
			LinkExec(TailExec, GetApi);
		}
		OutApiPin = FindPinCI(GetApi, TEXT("ReturnValue"), EGPD_Output);
	}

	// Two-column lines (key<TAB>value, as in strings.txt and strings_<code>.txt) become STRING commands for DefaultLang.
	// A line break inside a value is written as the two characters \n, because each command is one line.
	bool ParseTsvFile(const FString& FilePath, TArray<FTsvCommand>& OutCmds, const FString& DefaultLang = TEXT("en"))
	{
		FString Content;
		if (!FFileHelper::LoadFileToString(Content, *FilePath))
		{
			UE_LOG(LogRoyalClawsBuild, Error, TEXT("Failed to read TSV file: %s"), *FilePath);
			return false;
		}
		TArray<FString> Lines;
		Content.ParseIntoArrayLines(Lines, true);
		for (FString Line : Lines)
		{
			Line.TrimStartAndEndInline();
			if (Line.IsEmpty() || Line.StartsWith(TEXT("#")) || Line.StartsWith(TEXT("[[")))
			{
				continue;
			}
			TArray<FString> Parts;
			Line.ParseIntoArray(Parts, TEXT("\t"), false);
			if (Parts.Num() >= 4)
			{
				OutCmds.Add({ Parts[0], Parts[1], Parts[2], Parts[3].Replace(TEXT("\\n"), TEXT("\n")) });
			}
			else if (Parts.Num() == 3 && Parts[0] == TEXT("ADD_ROW"))
			{
				// ADD_ROW <table> <row> has no value column; without this branch the line was dropped.
				OutCmds.Add({ Parts[0], Parts[1], Parts[2], FString() });
			}
			else if (Parts.Num() == 2)
			{
				OutCmds.Add({ TEXT("STRING"), DefaultLang, Parts[0], Parts[1].Replace(TEXT("\\n"), TEXT("\n")) });
			}
		}
		return true;
	}

	void EmitRegisterDataTable(
		UEdGraph* Graph,
		const UEdGraphSchema_K2* Schema,
		UClass* ModApiClass,
		UEdGraphPin*& TailExec,
		UEdGraphPin* ModApiPin,
		UEdGraphPin* SelfPin,
		const FString& TableAlias,
		const FString& AssetObjectPath,
		bool bContinueIfMissing = false)
	{
		UK2Node_CallFunction* MakePath = MakeCall(Graph, UKismetSystemLibrary::StaticClass()->FindFunctionByName(TEXT("MakeSoftObjectPath")));
		Schema->TrySetDefaultValue(*FindPinCI(MakePath, TEXT("PathString"), EGPD_Input), AssetObjectPath);

		UK2Node_CallFunction* ToSoftRef = MakeCall(Graph, UKismetSystemLibrary::StaticClass()->FindFunctionByName(TEXT("Conv_SoftObjPathToSoftObjRef")));
		Schema->TryCreateConnection(FindPinCI(MakePath, TEXT("ReturnValue"), EGPD_Output), FindPinCI(ToSoftRef, TEXT("SoftObjectPath"), EGPD_Input));

		UK2Node_CallFunction* LoadBlk = MakeCall(Graph, UKismetSystemLibrary::StaticClass()->FindFunctionByName(TEXT("LoadAsset_Blocking")));
		Schema->TryCreateConnection(FindPinCI(ToSoftRef, TEXT("ReturnValue"), EGPD_Output), FindPinCI(LoadBlk, TEXT("Asset"), EGPD_Input));
		LinkExec(TailExec, LoadBlk);

		UK2Node_DynamicCast* CastDT = NewObject<UK2Node_DynamicCast>(Graph);
		CastDT->TargetType = UDataTable::StaticClass();
		Graph->AddNode(CastDT, false, false);
		CastDT->CreateNewGuid();
		CastDT->PostPlacedNewNode();
		CastDT->SetPurity(false);
		CastDT->AllocateDefaultPins();
		TailExec->MakeLinkTo(FindPinCI(CastDT, UEdGraphSchema_K2::PN_Execute.ToString(), EGPD_Input));
		TailExec = FindPinCI(CastDT, UEdGraphSchema_K2::PN_CastSucceeded.ToString(), EGPD_Output);

		UEdGraphPin* CastObjIn = FindPinCI(CastDT, UEdGraphSchema_K2::PN_ObjectToCast.ToString(), EGPD_Input);
		Schema->TryCreateConnection(FindPinCI(LoadBlk, TEXT("ReturnValue"), EGPD_Output), CastObjIn);

		UEdGraphPin* CastOut = nullptr;
		for (UEdGraphPin* P : CastDT->Pins)
		{
			if (P && P->Direction == EGPD_Output && P->PinType.PinCategory == UEdGraphSchema_K2::PC_Object)
			{
				CastOut = P;
				break;
			}
		}
		check(CastOut);

		UK2Node_CallFunction* AddDT = MakeModApiCall(Graph, ModApiClass, TEXT("AddDataTable"), ModApiPin, SelfPin);
		Schema->TrySetDefaultValue(*FindPinCI(AddDT, TEXT("datatableName"), EGPD_Input), TableAlias);
		Schema->TryCreateConnection(CastOut, FindPinCI(AddDT, TEXT("Table"), EGPD_Input));
		LinkExec(TailExec, AddDT);
		if (bContinueIfMissing)
		{
			// A table that fails to load must not stop the rest of startup: the cast's failure pin rejoins the chain.
			UK2Node_ExecutionSequence* Join = NewObject<UK2Node_ExecutionSequence>(Graph);
			Graph->AddNode(Join, false, false);
			Join->CreateNewGuid();
			Join->PostPlacedNewNode();
			Join->AllocateDefaultPins();
			UEdGraphPin* JoinIn = Join->GetExecPin();
			TailExec->MakeLinkTo(JoinIn);
			FindPinCI(CastDT, UEdGraphSchema_K2::PN_CastFailed.ToString(), EGPD_Output)->MakeLinkTo(JoinIn);
			TailExec = Join->GetThenPinGivenIndex(0);
		}
	}

	void EmitRegisterAllFourTables(
		UEdGraph* Graph,
		const UEdGraphSchema_K2* Schema,
		UClass* ModApiClass,
		UEdGraphPin*& TailExec,
		UEdGraphPin* ModApiPin,
		UEdGraphPin* SelfPin)
	{
		EmitRegisterDataTable(Graph, Schema, ModApiClass, TailExec, ModApiPin, SelfPin,
			TEXT("CommonIcons"), TEXT("/Game/Data/AssetLookups/CommonIcons.CommonIcons"));
		EmitRegisterDataTable(Graph, Schema, ModApiClass, TailExec, ModApiPin, SelfPin,
			TEXT("ClawsGiftPools"), TEXT("/Game/Data/ClawsGiftPools.ClawsGiftPools"));
		EmitRegisterDataTable(Graph, Schema, ModApiClass, TailExec, ModApiPin, SelfPin,
			TEXT("TaxPaymentThresholds"), TEXT("/Game/Data/TaxPaymentThresholds.TaxPaymentThresholds"));
		EmitRegisterDataTable(Graph, Schema, ModApiClass, TailExec, ModApiPin, SelfPin,
			TEXT("Loc_En"), TEXT("/Game/Data/TextDB/Loc_En.Loc_En"));
		EmitRegisterDataTable(Graph, Schema, ModApiClass, TailExec, ModApiPin, SelfPin,
			TEXT("MailManLetters"), TEXT("/Game/Data/MailManLetters.MailManLetters"));
		EmitRegisterDataTable(Graph, Schema, ModApiClass, TailExec, ModApiPin, SelfPin,
			TEXT("ResourceLookup"), TEXT("/Game/Data/AssetLookups/ResourceLookup.ResourceLookup"));
		EmitRegisterDataTable(Graph, Schema, ModApiClass, TailExec, ModApiPin, SelfPin,
			TEXT("Quests_Lookup"), TEXT("/Game/Data/AssetLookups/Quests_Lookup.Quests_Lookup"));
		EmitRegisterDataTable(Graph, Schema, ModApiClass, TailExec, ModApiPin, SelfPin,
			TEXT("DiplomacyUpgrades"), TEXT("/Game/Data/DiplomacyUpgrades.DiplomacyUpgrades"));
		EmitRegisterDataTable(Graph, Schema, ModApiClass, TailExec, ModApiPin, SelfPin,
			TEXT("SystemTunes"), TEXT("/Game/Data/SystemTunes.SystemTunes"));
		// The build menu: the murals' folder in the Decor bar (the same table and name Fancy Decoratives registers).
		EmitRegisterDataTable(Graph, Schema, ModApiClass, TailExec, ModApiPin, SelfPin,
			TEXT("ToolbarDefinitions"), TEXT("/Game/Data/ToolbarDefinitions.ToolbarDefinitions"));
		// The supply weasel's crates (1.5): BP_MapLoad's RcWeaselCheck rewrites the second and third crate's goods.
		EmitRegisterDataTable(Graph, Schema, ModApiClass, TailExec, ModApiPin, SelfPin,
			TEXT("SupplyShipOffers"), TEXT("/Game/Data/SupplyShipOffers.SupplyShipOffers"));
		// The Claws' drinks (tavern step 1): the drink table, the resource groups and the building table the game syncs
		// from, under the names Whisker Church and the Apartments mod register them with. None of the three is in the
		// lookup by default, so without these the drink rows, the Claw Drinks group and the GridDefsSync recipe append
		// are refused. If one fails to load, startup carries on without it.
		EmitRegisterDataTable(Graph, Schema, ModApiClass, TailExec, ModApiPin, SelfPin,
			TEXT("Drinks_Lookup"), TEXT("/Game/Data/AssetLookups/Drinks_Lookup.Drinks_Lookup"), true);
		EmitRegisterDataTable(Graph, Schema, ModApiClass, TailExec, ModApiPin, SelfPin,
			TEXT("ResourceCategoryInfo"), TEXT("/Game/Data/ResourceCategoryInfo.ResourceCategoryInfo"), true);
		EmitRegisterDataTable(Graph, Schema, ModApiClass, TailExec, ModApiPin, SelfPin,
			TEXT("GridDefsSync"), TEXT("/Game/Data/GridactorDefs_Sync.GridactorDefs_Sync"), true);
	}

	// One AddNewStrings call per language. "en" also goes to "dev", as before. The game rebuilds its word map only when
	// langId is the active language, so after a batch the caller runs ReaddActiveLanguage (see WireReaddActiveLanguage).
	UK2Node_MakeMap* MakeStringMapInto(UEdGraph* Graph, const UEdGraphSchema_K2* Schema, UEdGraphPin* MapInPin, int32 NumPairs,
		TArray<UEdGraphPin*>& OutKeyPins, TArray<UEdGraphPin*>& OutValPins)
	{
		UK2Node_MakeMap* MakeMap = NewObject<UK2Node_MakeMap>(Graph);
		MakeMap->NumInputs = 1;
		Graph->AddNode(MakeMap, false, false);
		MakeMap->CreateNewGuid();
		MakeMap->PostPlacedNewNode();
		MakeMap->AllocateDefaultPins();

		UEdGraphPin* MapOutPin = MakeMap->GetOutputPin();
		const bool bConnected = Schema->TryCreateConnection(MapOutPin, MapInPin);
		check(bConnected);

		for (int32 i = 1; i < NumPairs; ++i)
		{
			MakeMap->AddInputPin();
		}
		MakeMap->GetKeyAndValuePins(OutKeyPins, OutValPins);
		check(OutKeyPins.Num() == NumPairs && OutValPins.Num() == NumPairs);
		return MakeMap;
	}

	void EmitAddStringsBatch(
		UEdGraph* Graph,
		const UEdGraphSchema_K2* Schema,
		UClass* ModApiClass,
		UEdGraphPin*& TailExec,
		UEdGraphPin* ModApiPin,
		UEdGraphPin* SelfPin,
		const FString& Lang,
		const TArray<TPair<FString, FString>>& StringPairs)
	{
		if (StringPairs.Num() == 0) return;

		TArray<FString> LangIds;
		if (Lang == TEXT("en"))
		{
			LangIds = { TEXT("dev"), TEXT("en") };
		}
		else
		{
			LangIds = { Lang };
		}
		for (const FString& LangId : LangIds)
		{
			UK2Node_CallFunction* AddStr = MakeModApiCall(Graph, ModApiClass, TEXT("AddNewStrings"), ModApiPin, SelfPin);
			Schema->TrySetDefaultValue(*FindPinCI(AddStr, TEXT("langId"), EGPD_Input), LangId);

			TArray<UEdGraphPin*> KeyPins, ValPins;
			MakeStringMapInto(Graph, Schema, FindPinCI(AddStr, TEXT("idStringPairs"), EGPD_Input), StringPairs.Num(), KeyPins, ValPins);
			for (int32 i = 0; i < StringPairs.Num(); ++i)
			{
				Schema->TrySetDefaultValue(*KeyPins[i], StringPairs[i].Key);
				Schema->TrySetDefaultValue(*ValPins[i], StringPairs[i].Value);
			}

			LinkExec(TailExec, AddStr);
		}
	}

	void EmitLogPin(UEdGraph* Graph, const UEdGraphSchema_K2* Schema, UClass* ModApiClass, UEdGraphPin*& TailExec,
		UEdGraphPin* ModApiPin, UEdGraphPin* SelfPin, const FString& Prefix, UEdGraphPin* StrPin);

	void EmitTsvCommands(
		UEdGraph* Graph,
		const UEdGraphSchema_K2* Schema,
		UClass* ModApiClass,
		UEdGraphPin*& TailExec,
		UEdGraphPin* ModApiPin,
		UEdGraphPin* SelfPin,
		const TArray<FTsvCommand>& Cmds)
	{
		// STRING commands are grouped by language and added once per language after the table writes. English goes
		// first, so the other languages always layer over a complete English set.
		TArray<FString> LangOrder = { TEXT("en") };
		TMap<FString, TArray<TPair<FString, FString>>> StringsByLang;
		for (const FTsvCommand& Cmd : Cmds)
		{
			if (Cmd.Op == TEXT("ADD_ROW"))
			{
				UK2Node_CallFunction* AddRow = MakeModApiCall(Graph, ModApiClass, TEXT("AddDataTableRow"), ModApiPin, SelfPin);
				Schema->TrySetDefaultValue(*FindPinCI(AddRow, TEXT("datatableName"), EGPD_Input), Cmd.TableOrLang);
				Schema->TrySetDefaultValue(*FindPinCI(AddRow, TEXT("rowId"), EGPD_Input), Cmd.Target);
				LinkExec(TailExec, AddRow);
				// Log whether each added row took: ADD_ROW does not work on every table (MailManLetters keeps no row).
				UK2Node_CallFunction* OkStr = MakeCall(Graph, UKismetStringLibrary::StaticClass()->FindFunctionByName(TEXT("Conv_BoolToString")));
				Schema->TryCreateConnection(FindPinCI(AddRow, TEXT("ReturnValue"), EGPD_Output), FindPinCI(OkStr, TEXT("InBool"), EGPD_Input));
				EmitLogPin(Graph, Schema, ModApiClass, TailExec, ModApiPin, SelfPin,
					FString::Printf(TEXT("[RoyalClaws] ADD_ROW %s %s ok="), *Cmd.TableOrLang, *Cmd.Target),
					FindPinCI(OkStr, TEXT("ReturnValue"), EGPD_Output));
			}
			else if (Cmd.Op == TEXT("WRITE"))
			{
				FString RowId, ColName;
				if (Cmd.Target.Split(TEXT("|"), &RowId, &ColName))
				{
					UK2Node_CallFunction* WriteVal = MakeModApiCall(Graph, ModApiClass, TEXT("WriteDataTableValue"), ModApiPin, SelfPin);
					Schema->TrySetDefaultValue(*FindPinCI(WriteVal, TEXT("datatableName"), EGPD_Input), Cmd.TableOrLang);
					Schema->TrySetDefaultValue(*FindPinCI(WriteVal, TEXT("rowId"), EGPD_Input), RowId);
					Schema->TrySetDefaultValue(*FindPinCI(WriteVal, TEXT("ColumnName"), EGPD_Input), ColName);
					Schema->TrySetDefaultValue(*FindPinCI(WriteVal, TEXT("valueStringified"), EGPD_Input), Cmd.Value);
					LinkExec(TailExec, WriteVal);
				}
			}
			else if (Cmd.Op == TEXT("APPEND_ITEM"))
			{
				// Appends one element to an array column, read live so other mods' additions stay (Fancy Decoratives also
				// adds a folder to toolbar_decor). Skipped when the array already holds the element, so it runs only once.
				FString RowId, ColName;
				if (Cmd.Target.Split(TEXT("|"), &RowId, &ColName))
				{
					UK2Node_CallFunction* ReadVal = MakeModApiCall(Graph, ModApiClass, TEXT("ReadDataTableValue"), ModApiPin, SelfPin);
					Schema->TrySetDefaultValue(*FindPinCI(ReadVal, TEXT("datatableName"), EGPD_Input), Cmd.TableOrLang);
					Schema->TrySetDefaultValue(*FindPinCI(ReadVal, TEXT("rowId"), EGPD_Input), RowId);
					Schema->TrySetDefaultValue(*FindPinCI(ReadVal, TEXT("ColumnName"), EGPD_Input), ColName);
					LinkExec(TailExec, ReadVal);
					UEdGraphPin* Cur = FindPinCI(ReadVal, TEXT("ReturnValue"), EGPD_Output);
					UK2Node_CallFunction* Has = MakeCall(Graph, UKismetStringLibrary::StaticClass()->FindFunctionByName(TEXT("Contains")));
					Schema->TryCreateConnection(Cur, FindPinCI(Has, TEXT("SearchIn"), EGPD_Input));
					Schema->TrySetDefaultValue(*FindPinCI(Has, TEXT("Substring"), EGPD_Input), Cmd.Value);
					UK2Node_CallFunction* Chop = MakeCall(Graph, UKismetStringLibrary::StaticClass()->FindFunctionByName(TEXT("LeftChop")));
					Schema->TryCreateConnection(Cur, FindPinCI(Chop, TEXT("SourceString"), EGPD_Input));
					Schema->TrySetDefaultValue(*FindPinCI(Chop, TEXT("Count"), EGPD_Input), TEXT("1"));
					UK2Node_CallFunction* Cat = MakeCall(Graph, UKismetStringLibrary::StaticClass()->FindFunctionByName(TEXT("Concat_StrStr")));
					Schema->TryCreateConnection(FindPinCI(Chop, TEXT("ReturnValue"), EGPD_Output), FindPinCI(Cat, TEXT("A"), EGPD_Input));
					Schema->TrySetDefaultValue(*FindPinCI(Cat, TEXT("B"), EGPD_Input), TEXT(",") + Cmd.Value + TEXT(")"));
					UK2Node_IfThenElse* Br = NewObject<UK2Node_IfThenElse>(Graph);
					Graph->AddNode(Br, false, false);
					Br->CreateNewGuid();
					Br->PostPlacedNewNode();
					Br->AllocateDefaultPins();
					Schema->TryCreateConnection(FindPinCI(Has, TEXT("ReturnValue"), EGPD_Output), Br->GetConditionPin());
					TailExec->MakeLinkTo(Br->GetExecPin());
					UEdGraphPin* AddExec = Br->GetElsePin();
					UK2Node_CallFunction* WriteVal = MakeModApiCall(Graph, ModApiClass, TEXT("WriteDataTableValue"), ModApiPin, SelfPin);
					Schema->TrySetDefaultValue(*FindPinCI(WriteVal, TEXT("datatableName"), EGPD_Input), Cmd.TableOrLang);
					Schema->TrySetDefaultValue(*FindPinCI(WriteVal, TEXT("rowId"), EGPD_Input), RowId);
					Schema->TrySetDefaultValue(*FindPinCI(WriteVal, TEXT("ColumnName"), EGPD_Input), ColName);
					Schema->TryCreateConnection(FindPinCI(Cat, TEXT("ReturnValue"), EGPD_Output), FindPinCI(WriteVal, TEXT("valueStringified"), EGPD_Input));
					LinkExec(AddExec, WriteVal);
					UK2Node_CallFunction* OkStr = MakeCall(Graph, UKismetStringLibrary::StaticClass()->FindFunctionByName(TEXT("Conv_BoolToString")));
					Schema->TryCreateConnection(FindPinCI(WriteVal, TEXT("ReturnValue"), EGPD_Output), FindPinCI(OkStr, TEXT("InBool"), EGPD_Input));
					EmitLogPin(Graph, Schema, ModApiClass, AddExec, ModApiPin, SelfPin,
						FString::Printf(TEXT("[RoyalClaws] APPEND_ITEM %s %s ok="), *Cmd.TableOrLang, *Cmd.Target), FindPinCI(OkStr, TEXT("ReturnValue"), EGPD_Output));
					// Rejoin both branches
					UK2Node_ExecutionSequence* Join = NewObject<UK2Node_ExecutionSequence>(Graph);
					Graph->AddNode(Join, false, false);
					Join->CreateNewGuid();
					Join->PostPlacedNewNode();
					Join->AllocateDefaultPins();
					UEdGraphPin* JoinIn = Join->GetExecPin();
					AddExec->MakeLinkTo(JoinIn);
					Br->GetThenPin()->MakeLinkTo(JoinIn);
					TailExec = Join->GetThenPinGivenIndex(0);
				}
			}
			else if (Cmd.Op == TEXT("STRING"))
			{
				LangOrder.AddUnique(Cmd.TableOrLang);
				StringsByLang.FindOrAdd(Cmd.TableOrLang).Add({ Cmd.Target, Cmd.Value });
			}
		}
		for (const FString& Lang : LangOrder)
		{
			if (const TArray<TPair<FString, FString>>* Pairs = StringsByLang.Find(Lang))
			{
				EmitAddStringsBatch(Graph, Schema, ModApiClass, TailExec, ModApiPin, SelfPin, Lang, *Pairs);
			}
		}
	}

	void EmitLog(
		UEdGraph* Graph,
		const UEdGraphSchema_K2* Schema,
		UClass* ModApiClass,
		UEdGraphPin*& TailExec,
		UEdGraphPin* ModApiPin,
		UEdGraphPin* SelfPin,
		const FString& Msg)
	{
		UK2Node_CallFunction* LogNode = MakeModApiCall(Graph, ModApiClass, TEXT("LogMessage"), ModApiPin, SelfPin);
		Schema->TrySetDefaultValue(*FindPinCI(LogNode, TEXT("Msg"), EGPD_Input), Msg);
		Schema->TrySetDefaultValue(*FindPinCI(LogNode, TEXT("doPrependDate"), EGPD_Input), TEXT("true"));
		LinkExec(TailExec, LogNode);
	}

	void EmitLogPin(
		UEdGraph* Graph,
		const UEdGraphSchema_K2* Schema,
		UClass* ModApiClass,
		UEdGraphPin*& TailExec,
		UEdGraphPin* ModApiPin,
		UEdGraphPin* SelfPin,
		const FString& Prefix,
		UEdGraphPin* StrPin)
	{
		UK2Node_CallFunction* Concat = MakeCall(Graph, UKismetStringLibrary::StaticClass()->FindFunctionByName(TEXT("Concat_StrStr")));
		Schema->TrySetDefaultValue(*FindPinCI(Concat, TEXT("A"), EGPD_Input), Prefix);
		Schema->TryCreateConnection(StrPin, FindPinCI(Concat, TEXT("B"), EGPD_Input));

		UK2Node_CallFunction* LogNode = MakeModApiCall(Graph, ModApiClass, TEXT("LogMessage"), ModApiPin, SelfPin);
		Schema->TryCreateConnection(FindPinCI(Concat, TEXT("ReturnValue"), EGPD_Output), FindPinCI(LogNode, TEXT("Msg"), EGPD_Input));
		Schema->TrySetDefaultValue(*FindPinCI(LogNode, TEXT("doPrependDate"), EGPD_Input), TEXT("true"));
		LinkExec(TailExec, LogNode);
	}

	// ---- Game localisation API --------------------------------------------------------------------------------
	// UBackbone::GetLocManager(worldContext) -> ULocManager, then GetActiveLanguage() / GetWordFromKey(key) / HasKey(key),
	// and UModAPI::ListLanguageIds(worldContext). Main looks them up on the builder's stand-in classes. Any of them can be
	// missing there: every use checks and falls back (English text stays, a build-log warning says what was skipped),
	// so a missing stand-in never fails the build.
	struct FLocApi
	{
		UFunction* GetLocManager = nullptr;     // static, on UBackbone
		UFunction* GetActiveLanguage = nullptr; // on ULocManager
		UFunction* GetWordFromKey = nullptr;    // on ULocManager
		UFunction* HasKey = nullptr;            // on ULocManager
		UFunction* ListLanguageIds = nullptr;   // on UModAPI
		bool CanReadActive() const { return GetLocManager && GetActiveLanguage; }
		bool CanReadWords() const { return GetLocManager && GetWordFromKey && HasKey; }
	};
	FLocApi GLocApi;

	FString DescribeFunction(const UFunction* Fn)
	{
		TArray<FString> Params;
		FString Ret = TEXT("void");
		for (TFieldIterator<FProperty> It(Fn); It && It->HasAnyPropertyFlags(CPF_Parm); ++It)
		{
			if (It->HasAnyPropertyFlags(CPF_ReturnParm)) Ret = It->GetCPPType();
			else Params.Add(FString::Printf(TEXT("%s %s"), *It->GetCPPType(), *It->GetName()));
		}
		return FString::Printf(TEXT("%s %s::%s(%s) static=%d pure=%d callable=%d"), *Ret, *Fn->GetOwnerClass()->GetName(), *Fn->GetName(),
			*FString::Join(Params, TEXT(", ")), Fn->HasAnyFunctionFlags(FUNC_Static) ? 1 : 0,
			Fn->HasAnyFunctionFlags(FUNC_BlueprintPure) ? 1 : 0, Fn->HasAnyFunctionFlags(FUNC_BlueprintCallable) ? 1 : 0);
	}

	UEdGraphPin* FindFirstOutputDataPin(UEdGraphNode* Node)
	{
		if (UEdGraphPin* Ret = Node->FindPin(UEdGraphSchema_K2::PN_ReturnValue, EGPD_Output)) return Ret;
		for (UEdGraphPin* P : Node->Pins)
		{
			if (P && P->Direction == EGPD_Output && P->PinType.PinCategory != UEdGraphSchema_K2::PC_Exec) return P;
		}
		return nullptr;
	}

	// First input data pin of one of the given categories that is not the target (self) pin.
	UEdGraphPin* FindParamPin(UEdGraphNode* Node, std::initializer_list<FName> Categories)
	{
		for (UEdGraphPin* P : Node->Pins)
		{
			if (!P || P->Direction != EGPD_Input || P->PinName == UEdGraphSchema_K2::PN_Self) continue;
			for (const FName& Cat : Categories)
			{
				if (P->PinType.PinCategory == Cat) return P;
			}
		}
		return nullptr;
	}

	void LinkIfImpure(UEdGraphPin*& TailExec, UK2Node_CallFunction* Node)
	{
		if (Node->FindPin(UEdGraphSchema_K2::PN_Execute, EGPD_Input))
		{
			LinkExec(TailExec, Node);
		}
	}

	UK2Node_IfThenElse* MakeBranchNode(UEdGraph* Graph, const UEdGraphSchema_K2* Schema, UEdGraphPin* CondPin)
	{
		UK2Node_IfThenElse* B = NewObject<UK2Node_IfThenElse>(Graph);
		Graph->AddNode(B, false, false);
		B->CreateNewGuid();
		B->PostPlacedNewNode();
		B->AllocateDefaultPins();
		// A branch whose condition failed to connect must not run its Then side (the default would be true).
		Schema->TrySetDefaultValue(*B->GetConditionPin(), TEXT("false"));
		if (!CondPin || !Schema->TryCreateConnection(CondPin, B->GetConditionPin()))
		{
			UE_LOG(LogRoyalClawsBuild, Error, TEXT("Branch condition did not connect; its Then side will never run"));
		}
		return B;
	}

	UK2Node_CustomEvent* MakeCustomEventNode(UEdGraph* Graph, const FName& EvtName)
	{
		UK2Node_CustomEvent* E = NewObject<UK2Node_CustomEvent>(Graph);
		E->CustomFunctionName = EvtName;
		Graph->AddNode(E, false, false);
		E->CreateNewGuid();
		E->PostPlacedNewNode();
		E->AllocateDefaultPins();
		return E;
	}

	// Calls a custom event of this Blueprint. The skeleton must have been compiled after the event node was added.
	void EmitCallSelfFunction(UBlueprint* BP, UEdGraph* Graph, UEdGraphPin*& ExecPin, const FName& EvtName)
	{
		UFunction* StubFn = BP->SkeletonGeneratedClass ? BP->SkeletonGeneratedClass->FindFunctionByName(EvtName) : nullptr;
		checkf(StubFn, TEXT("Custom event %s not on the skeleton of %s"), *EvtName.ToString(), *BP->GetName());
		LinkExec(ExecPin, MakeCall(Graph, StubFn));
	}

	// Converts between string, name and text pins with the Kismet conversion functions. Returns Src when it already has
	// the wanted category, nullptr (and an error) when there is no conversion.
	UEdGraphPin* ConvertStringLike(UEdGraph* Graph, const UEdGraphSchema_K2* Schema, UEdGraphPin* Src, const FName& WantCat)
	{
		if (!Src) return nullptr;
		const FName Have = Src->PinType.PinCategory;
		if (Have == WantCat) return Src;
		UClass* Lib = nullptr;
		const TCHAR* FnName = nullptr;
		if (Have == UEdGraphSchema_K2::PC_Name && WantCat == UEdGraphSchema_K2::PC_String) { Lib = UKismetStringLibrary::StaticClass(); FnName = TEXT("Conv_NameToString"); }
		else if (Have == UEdGraphSchema_K2::PC_String && WantCat == UEdGraphSchema_K2::PC_Name) { Lib = UKismetStringLibrary::StaticClass(); FnName = TEXT("Conv_StringToName"); }
		else if (Have == UEdGraphSchema_K2::PC_String && WantCat == UEdGraphSchema_K2::PC_Text) { Lib = UKismetTextLibrary::StaticClass(); FnName = TEXT("Conv_StringToText"); }
		else if (Have == UEdGraphSchema_K2::PC_Name && WantCat == UEdGraphSchema_K2::PC_Text) { Lib = UKismetTextLibrary::StaticClass(); FnName = TEXT("Conv_NameToText"); }
		else if (Have == UEdGraphSchema_K2::PC_Text && WantCat == UEdGraphSchema_K2::PC_String) { Lib = UKismetTextLibrary::StaticClass(); FnName = TEXT("Conv_TextToString"); }
		if (!Lib)
		{
			UE_LOG(LogRoyalClawsBuild, Error, TEXT("No conversion from pin category %s to %s"), *Have.ToString(), *WantCat.ToString());
			return nullptr;
		}
		UK2Node_CallFunction* Conv = MakeCall(Graph, Lib->FindFunctionByName(FnName));
		UEdGraphPin* In = FindParamPin(Conv, { Have });
		if (!In || !Schema->TryCreateConnection(Src, In))
		{
			UE_LOG(LogRoyalClawsBuild, Error, TEXT("%s: input did not connect"), FnName);
			return nullptr;
		}
		return FindFirstOutputDataPin(Conv);
	}

	// UBackbone::GetLocManager(worldContext). Only call when GLocApi.GetLocManager is set.
	UEdGraphPin* EmitGetLocManager(UEdGraph* Graph, const UEdGraphSchema_K2* Schema, UEdGraphPin*& TailExec, UEdGraphPin* WorldCtxPin)
	{
		UK2Node_CallFunction* GetLm = MakeCall(Graph, GLocApi.GetLocManager);
		if (UEdGraphPin* CtxPin = FindParamPin(GetLm, { UEdGraphSchema_K2::PC_Object }))
		{
			if (!Schema->TryCreateConnection(WorldCtxPin, CtxPin))
			{
				UE_LOG(LogRoyalClawsBuild, Error, TEXT("GetLocManager: world context did not connect"));
			}
		}
		LinkIfImpure(TailExec, GetLm);
		return FindFirstOutputDataPin(GetLm);
	}

	// A ULocManager call on LocMgrPin. A static variant is given the world context instead.
	UK2Node_CallFunction* EmitLocManagerCall(UEdGraph* Graph, const UEdGraphSchema_K2* Schema, UFunction* Fn,
		UEdGraphPin* LocMgrPin, UEdGraphPin* WorldCtxPin, UEdGraphPin*& TailExec)
	{
		UK2Node_CallFunction* N = MakeCall(Graph, Fn);
		if (Fn->HasAnyFunctionFlags(FUNC_Static))
		{
			if (UEdGraphPin* CtxPin = FindParamPin(N, { UEdGraphSchema_K2::PC_Object })) Schema->TryCreateConnection(WorldCtxPin, CtxPin);
		}
		else if (UEdGraphPin* Target = N->FindPin(UEdGraphSchema_K2::PN_Self, EGPD_Input); !LocMgrPin || !Target || !Schema->TryCreateConnection(LocMgrPin, Target))
		{
			UE_LOG(LogRoyalClawsBuild, Error, TEXT("%s: LocManager target did not connect"), *Fn->GetName());
		}
		LinkIfImpure(TailExec, N);
		return N;
	}

	UEdGraphPin* EmitIsValid(UEdGraph* Graph, const UEdGraphSchema_K2* Schema, UEdGraphPin* ObjPin)
	{
		UK2Node_CallFunction* IsVal = MakeCall(Graph, UKismetSystemLibrary::StaticClass()->FindFunctionByName(TEXT("IsValid")));
		if (!ObjPin || !Schema->TryCreateConnection(ObjPin, FindPinCI(IsVal, TEXT("Object"), EGPD_Input)))
		{
			UE_LOG(LogRoyalClawsBuild, Error, TEXT("IsValid: object did not connect"));
		}
		return FindPinCI(IsVal, TEXT("ReturnValue"), EGPD_Output);
	}

	// Body of the ReaddActiveLanguage custom event. AddNewStrings rebuilds the game's word map (root > dev > en > active,
	// later wins) only when its langId is the active language. After the mod has added dev, en, de, ja, ko and zh, a
	// player on any other language (or on dev) would otherwise have no rebuild, and the mod's keys would show raw. So
	// this adds one harmless key, rc.lang.active, to the active language, which triggers the rebuild.
	void WireReaddActiveLanguage(UEdGraph* Graph, const UEdGraphSchema_K2* Schema, UClass* ModApiClass, UK2Node_CustomEvent* Evt)
	{
		UEdGraphPin* Exec = FindPinCI(Evt, UEdGraphSchema_K2::PN_Then.ToString(), EGPD_Output);
		UEdGraphPin* SelfPin = nullptr;
		UEdGraphPin* ApiPin = nullptr;
		EmitGetModApi(Graph, ModApiClass, Exec, SelfPin, ApiPin);
		if (!GLocApi.CanReadActive())
		{
			EmitLog(Graph, Schema, ModApiClass, Exec, ApiPin, SelfPin,
				TEXT("[RoyalClaws] Language: built without ULocManager::GetActiveLanguage, so the active language is not re-added"));
			return;
		}
		UEdGraphPin* LmPin = EmitGetLocManager(Graph, Schema, Exec, SelfPin);
		UK2Node_IfThenElse* LmBr = MakeBranchNode(Graph, Schema, EmitIsValid(Graph, Schema, LmPin));
		Exec->MakeLinkTo(LmBr->GetExecPin());
		Exec = LmBr->GetThenPin();

		UK2Node_CallFunction* GetAct = EmitLocManagerCall(Graph, Schema, GLocApi.GetActiveLanguage, LmPin, SelfPin, Exec);
		UEdGraphPin* ActRaw = FindFirstOutputDataPin(GetAct);
		UEdGraphPin* ActStr = ConvertStringLike(Graph, Schema, ActRaw, UEdGraphSchema_K2::PC_String);
		if (!ActRaw || !ActStr)
		{
			UE_LOG(LogRoyalClawsBuild, Error, TEXT("ReaddActiveLanguage: GetActiveLanguage has no usable return value; skipped"));
			return;
		}

		// Never add to "None" or "": AddNewStrings would create that language.
		UK2Node_CallFunction* NotNone = MakeCall(Graph, UKismetStringLibrary::StaticClass()->FindFunctionByName(TEXT("NotEqual_StrStr")));
		Schema->TryCreateConnection(ActStr, FindPinCI(NotNone, TEXT("A"), EGPD_Input));
		Schema->TrySetDefaultValue(*FindPinCI(NotNone, TEXT("B"), EGPD_Input), TEXT("None"));
		UK2Node_CallFunction* NotEmpty = MakeCall(Graph, UKismetStringLibrary::StaticClass()->FindFunctionByName(TEXT("NotEqual_StrStr")));
		Schema->TryCreateConnection(ActStr, FindPinCI(NotEmpty, TEXT("A"), EGPD_Input));
		Schema->TrySetDefaultValue(*FindPinCI(NotEmpty, TEXT("B"), EGPD_Input), TEXT(""));
		UK2Node_CallFunction* Both = MakeCall(Graph, UKismetMathLibrary::StaticClass()->FindFunctionByName(TEXT("BooleanAND")));
		Schema->TryCreateConnection(FindPinCI(NotNone, TEXT("ReturnValue"), EGPD_Output), FindPinCI(Both, TEXT("A"), EGPD_Input));
		Schema->TryCreateConnection(FindPinCI(NotEmpty, TEXT("ReturnValue"), EGPD_Output), FindPinCI(Both, TEXT("B"), EGPD_Input));
		UK2Node_IfThenElse* NameBr = MakeBranchNode(Graph, Schema, FindPinCI(Both, TEXT("ReturnValue"), EGPD_Output));
		Exec->MakeLinkTo(NameBr->GetExecPin());
		Exec = NameBr->GetThenPin();

		UK2Node_CallFunction* AddStr = MakeModApiCall(Graph, ModApiClass, TEXT("AddNewStrings"), ApiPin, SelfPin);
		UEdGraphPin* LangPin = FindPinCI(AddStr, TEXT("langId"), EGPD_Input);
		UEdGraphPin* LangSrc = LangPin ? ConvertStringLike(Graph, Schema, ActRaw, LangPin->PinType.PinCategory) : nullptr;
		if (!LangSrc || !Schema->TryCreateConnection(LangSrc, LangPin))
		{
			// Never link it: an unconnected langId would add to "None" and create that language.
			UE_LOG(LogRoyalClawsBuild, Error, TEXT("ReaddActiveLanguage: active language did not connect to AddNewStrings.langId; skipped"));
			return;
		}
		TArray<UEdGraphPin*> KeyPins, ValPins;
		MakeStringMapInto(Graph, Schema, FindPinCI(AddStr, TEXT("idStringPairs"), EGPD_Input), 1, KeyPins, ValPins);
		Schema->TrySetDefaultValue(*KeyPins[0], TEXT("rc.lang.active"));
		Schema->TryCreateConnection(ActStr, ValPins[0]);
		LinkExec(Exec, AddStr);
	}

	bool SaveAssetPackage(UPackage* Pkg, UObject* Asset)
	{
		Pkg->MarkPackageDirty();
		FAssetRegistryModule::AssetCreated(Asset);
		const FString FilePath = FPackageName::LongPackageNameToFilename(Pkg->GetName(), FPackageName::GetAssetPackageExtension());
		IFileManager::Get().MakeDirectory(*FPaths::GetPath(FilePath), true);
		FSavePackageArgs SaveArgs;
		SaveArgs.TopLevelFlags = RF_Public | RF_Standalone;
		const bool bOk = UPackage::SavePackage(Pkg, Asset, *FilePath, SaveArgs);
		UE_LOG(LogRoyalClawsBuild, Display, TEXT("Saved package %s -> %s (ok=%d)"), *Pkg->GetName(), *FilePath, bOk ? 1 : 0);
		return bOk;
	}

	// Widget text from string keys. Each (TextBlock variable, key) pair is set to GetWordFromKey(key), but only when
	// HasKey(key) is true and the word is not empty, so the English default baked into the widget stays whenever the key,
	// the LocManager or the builder's loc stand-ins are missing: the text can never go blank or show a missing-key marker.
	// GateVar, if set, is a bool member set to true once the LocManager is found (for events that fire repeatedly).
	void EmitWidgetTextFromKeys(UEdGraph* G, const UEdGraphSchema_K2* K2, UEdGraphPin* StartExec,
		const TArray<TPair<FName, FString>>& WidgetKeys, const FName& GateVar = NAME_None)
	{
		if (!GLocApi.CanReadWords() || WidgetKeys.Num() == 0) return;
		UEdGraphPin* SelfPin = FindPinCI(MakeSelf(G), UEdGraphSchema_K2::PN_Self.ToString(), EGPD_Output);
		UEdGraphPin* Exec = StartExec;
		UEdGraphPin* LmPin = EmitGetLocManager(G, K2, Exec, SelfPin);
		if (!LmPin) return;
		UK2Node_IfThenElse* LmBr = MakeBranchNode(G, K2, EmitIsValid(G, K2, LmPin));
		Exec->MakeLinkTo(LmBr->GetExecPin());
		Exec = LmBr->GetThenPin();
		if (!GateVar.IsNone())
		{
			UK2Node_VariableSet* SetGate = NewObject<UK2Node_VariableSet>(G);
			SetGate->VariableReference.SetSelfMember(GateVar);
			G->AddNode(SetGate, false, false);
			SetGate->CreateNewGuid();
			SetGate->PostPlacedNewNode();
			SetGate->AllocateDefaultPins();
			K2->TrySetDefaultValue(*FindPinCI(SetGate, GateVar.ToString(), EGPD_Input), TEXT("true"));
			LinkExec(Exec, SetGate);
		}

		// One sequence output per text, so a key that is missing skips only its own text.
		UK2Node_ExecutionSequence* Seq = NewObject<UK2Node_ExecutionSequence>(G);
		G->AddNode(Seq, false, false);
		Seq->CreateNewGuid();
		Seq->PostPlacedNewNode();
		Seq->AllocateDefaultPins();
		while (!Seq->GetThenPinGivenIndex(WidgetKeys.Num() - 1))
		{
			Seq->AddInputPin();
		}
		Exec->MakeLinkTo(Seq->GetExecPin());

		for (int32 i = 0; i < WidgetKeys.Num(); ++i)
		{
			const FName& WName = WidgetKeys[i].Key;
			const FString& Key = WidgetKeys[i].Value;
			UEdGraphPin* E = Seq->GetThenPinGivenIndex(i);

			UK2Node_CallFunction* Has = EmitLocManagerCall(G, K2, GLocApi.HasKey, LmPin, SelfPin, E);
			if (UEdGraphPin* KeyPin = FindParamPin(Has, { UEdGraphSchema_K2::PC_Name, UEdGraphSchema_K2::PC_String })) K2->TrySetDefaultValue(*KeyPin, Key);
			UK2Node_IfThenElse* HasBr = MakeBranchNode(G, K2, FindFirstOutputDataPin(Has));
			E->MakeLinkTo(HasBr->GetExecPin());
			E = HasBr->GetThenPin();

			UK2Node_CallFunction* Word = EmitLocManagerCall(G, K2, GLocApi.GetWordFromKey, LmPin, SelfPin, E);
			if (UEdGraphPin* KeyPin = FindParamPin(Word, { UEdGraphSchema_K2::PC_Name, UEdGraphSchema_K2::PC_String })) K2->TrySetDefaultValue(*KeyPin, Key);
			UEdGraphPin* WordRaw = FindFirstOutputDataPin(Word);
			UEdGraphPin* WordStr = ConvertStringLike(G, K2, WordRaw, UEdGraphSchema_K2::PC_String);
			UEdGraphPin* WordText = ConvertStringLike(G, K2, WordRaw, UEdGraphSchema_K2::PC_Text);
			if (!WordStr || !WordText)
			{
				UE_LOG(LogRoyalClawsBuild, Error, TEXT("%s: GetWordFromKey has no usable return value; %s keeps its English text"), *Key, *WName.ToString());
				continue;
			}
			UK2Node_CallFunction* NotEmpty = MakeCall(G, UKismetStringLibrary::StaticClass()->FindFunctionByName(TEXT("NotEqual_StrStr")));
			K2->TryCreateConnection(WordStr, FindPinCI(NotEmpty, TEXT("A"), EGPD_Input));
			K2->TrySetDefaultValue(*FindPinCI(NotEmpty, TEXT("B"), EGPD_Input), TEXT(""));
			UK2Node_IfThenElse* WordBr = MakeBranchNode(G, K2, FindPinCI(NotEmpty, TEXT("ReturnValue"), EGPD_Output));
			E->MakeLinkTo(WordBr->GetExecPin());
			E = WordBr->GetThenPin();

			UK2Node_VariableGet* GetW = NewObject<UK2Node_VariableGet>(G);
			GetW->VariableReference.SetSelfMember(WName);
			G->AddNode(GetW, false, false);
			GetW->CreateNewGuid();
			GetW->PostPlacedNewNode();
			GetW->AllocateDefaultPins();
			UEdGraphPin* WPin = FindPinCI(GetW, WName.ToString(), EGPD_Output);

			UK2Node_CallFunction* SetT = MakeCall(G, UTextBlock::StaticClass()->FindFunctionByName(TEXT("SetText")));
			if (!WPin || !K2->TryCreateConnection(WPin, FindPinCI(SetT, UEdGraphSchema_K2::PN_Self.ToString(), EGPD_Input))
				|| !K2->TryCreateConnection(WordText, FindPinCI(SetT, TEXT("InText"), EGPD_Input)))
			{
				UE_LOG(LogRoyalClawsBuild, Error, TEXT("%s: SetText did not connect; %s keeps its English text"), *Key, *WName.ToString());
				continue;
			}
			LinkExec(E, SetT);
		}
	}

	UWidgetBlueprint* CreateTaxDossierWidget(
		const FString& PkgPath,
		const FString& AssetName,
		UTexture2D* PortraitTex,
		const FLinearColor& AccentColor,
		const TMap<FString, FString>& EnglishByKey,
		const FString& HeaderKey,
		const FString& ClawCode)
	{
		// Every text is a string key from strings.txt. Its English value is the widget's design-time text, and
		// Construct swaps in the active language's value (EmitWidgetTextFromKeys).
		TArray<TPair<FName, FString>> LocKeys;
		bool bMissingKey = false;
		auto English = [&](const FString& Key) -> FString
		{
			if (const FString* V = EnglishByKey.Find(Key)) return *V;
			UE_LOG(LogRoyalClawsBuild, Error, TEXT("%s: string key %s is not in strings.txt"), *AssetName, *Key);
			bMissingKey = true;
			return Key;
		};
		const FString HouseKey = FString::Printf(TEXT("rc.dossier.%s."), *ClawCode);

		UPackage* Pkg = CreatePackage(*PkgPath);
		UWidgetBlueprintFactory* Factory = NewObject<UWidgetBlueprintFactory>();
		Factory->ParentClass = UUserWidget::StaticClass();
		UWidgetBlueprint* WBP = CastChecked<UWidgetBlueprint>(
			Factory->FactoryCreateNew(UWidgetBlueprint::StaticClass(), Pkg, FName(*AssetName), RF_Public | RF_Standalone, nullptr, GWarn));

		UWidgetTree* Tree = WBP->WidgetTree;
		check(Tree);

		UCanvasPanel* Root = Tree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("RootCanvas"));
		Root->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
		Tree->RootWidget = Root;

		UBorder* OuterFrame = Tree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("OuterFrame"));
		OuterFrame->SetBrushColor(AccentColor);
		OuterFrame->SetPadding(FMargin(3.f));
		OuterFrame->SetVisibility(ESlateVisibility::SelfHitTestInvisible);

		UCanvasPanelSlot* CSlot = Root->AddChildToCanvas(OuterFrame);
		CSlot->SetAnchors(FAnchors(0.03f, 0.5f, 0.03f, 0.5f));
		CSlot->SetAlignment(FVector2D(0.0f, 0.5f));
		CSlot->SetPosition(FVector2D(0.f, 0.f));
		CSlot->SetAutoSize(true);

		USizeBox* CardWidthBox = Tree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("CardWidthBox"));
		CardWidthBox->SetWidthOverride(620.f);
		CardWidthBox->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
		OuterFrame->SetContent(CardWidthBox);

		UBorder* InnerBg = Tree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("InnerBg"));
		InnerBg->SetBrushColor(FLinearColor(0.035f, 0.042f, 0.062f, 0.94f));
		InnerBg->SetPadding(FMargin(20.f));
		InnerBg->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
		CardWidthBox->SetContent(InnerBg);

		UVerticalBox* MainCol = Tree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("MainCol"));
		MainCol->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
		InnerBg->SetContent(MainCol);

		// Top Row: 180x180 Portrait + Title & Motto
		UHorizontalBox* TopRow = Tree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), TEXT("TopRow"));
		TopRow->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
		UVerticalBoxSlot* TopSlot = MainCol->AddChildToVerticalBox(TopRow);
		TopSlot->SetPadding(FMargin(0.f, 0.f, 0.f, 16.f));

		USizeBox* PBox = Tree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("PortraitBox"));
		PBox->SetWidthOverride(180.f);
		PBox->SetHeightOverride(180.f);
		PBox->SetVisibility(ESlateVisibility::SelfHitTestInvisible);

		UImage* PImg = Tree->ConstructWidget<UImage>(UImage::StaticClass(), TEXT("PortraitImg"));
		FSlateBrush Brush;
		Brush.SetResourceObject(PortraitTex);
		Brush.ImageSize = FVector2D(180.f, 180.f);
		Brush.DrawAs = ESlateBrushDrawType::Image;
		PImg->SetBrush(Brush);
		PImg->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
		PBox->SetContent(PImg);

		UHorizontalBoxSlot* ImgSlot = TopRow->AddChildToHorizontalBox(PBox);
		ImgSlot->SetPadding(FMargin(0.f, 0.f, 18.f, 0.f));
		ImgSlot->SetVerticalAlignment(VAlign_Center);

		UVerticalBox* TitleCol = Tree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("TitleCol"));
		TitleCol->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
		UHorizontalBoxSlot* TitleSlot = TopRow->AddChildToHorizontalBox(TitleCol);
		TitleSlot->SetVerticalAlignment(VAlign_Center);
		TitleSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));

		auto AddTxt = [&](UVerticalBox* Parent, const FName& WName, const FString& Key, int32 FontSize, const FLinearColor& ColTint, float BottomPad) {
			UTextBlock* T = Tree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), WName);
			T->bIsVariable = true;
			T->SetText(FText::FromString(English(Key)));
			LocKeys.Add({ WName, Key });
			FSlateFontInfo F = T->GetFont();
			F.Size = FontSize;
			T->SetFont(F);
			T->SetColorAndOpacity(FSlateColor(ColTint));
			T->SetAutoWrapText(true);
			T->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
			UVerticalBoxSlot* VSlot = Parent->AddChildToVerticalBox(T);
			VSlot->SetPadding(FMargin(0.f, 0.f, 0.f, BottomPad));
			return T;
		};

		AddTxt(TitleCol, TEXT("HeaderTxt"), HeaderKey, 11, AccentColor, 4.f);
		AddTxt(TitleCol, TEXT("NameTxt"), FString::Printf(TEXT("rc.claw.%s.name"), *ClawCode), 20, FLinearColor(0.98f, 0.96f, 0.90f, 1.0f), 8.f);
		AddTxt(TitleCol, TEXT("MottoTxt"), HouseKey + TEXT("motto"), 12, FLinearColor(0.84f, 0.82f, 0.76f, 1.0f), 0.f);
		// Regard line (1.5), filled at runtime from BP_MapLoad's RcRegard_<house> when the dossier is created.
		{
			UTextBlock* RT = Tree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("RegardTxt"));
			RT->bIsVariable = true;
			RT->SetText(FText::GetEmpty());
			FSlateFontInfo RF = RT->GetFont();
			RF.Size = 13;
			RT->SetFont(RF);
			RT->SetColorAndOpacity(FSlateColor(FLinearColor(0.88f, 0.74f, 0.42f, 1.0f)));
			RT->SetAutoWrapText(true);
			RT->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
			UVerticalBoxSlot* RSlot = TitleCol->AddChildToVerticalBox(RT);
			RSlot->SetPadding(FMargin(0.f, 6.f, 0.f, 0.f));
			UTextBlock* GT = Tree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("RegardGoldTxt"));
			GT->bIsVariable = true;
			GT->SetText(FText::GetEmpty());
			FSlateFontInfo GF = GT->GetFont();
			GF.Size = 13;
			GT->SetFont(GF);
			GT->SetColorAndOpacity(FSlateColor(FLinearColor(0.98f, 0.86f, 0.52f, 1.0f)));
			GT->SetAutoWrapText(true);
			GT->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
			UVerticalBoxSlot* GSlot = TitleCol->AddChildToVerticalBox(GT);
			GSlot->SetPadding(FMargin(0.f, 2.f, 0.f, 0.f));
		}

		// Body Sections
		const FLinearColor GoldCol(0.88f, 0.74f, 0.42f, 1.0f);
		const FLinearColor BodyCol(0.90f, 0.89f, 0.85f, 1.0f);
		AddTxt(MainCol, TEXT("ThreshHdr"), TEXT("rc.dossier.heading.thresholds"), 12, GoldCol, 4.f);
		AddTxt(MainCol, TEXT("ThreshTxt"), HouseKey + TEXT("thresholds"), 11, BodyCol, 12.f);
		AddTxt(MainCol, TEXT("RewardsHdr"), TEXT("rc.dossier.heading.rewards"), 12, GoldCol, 4.f);
		AddTxt(MainCol, TEXT("RewardsTxt"), HouseKey + TEXT("rewards"), 11, BodyCol, 12.f);
		AddTxt(MainCol, TEXT("SpecialHdr"), TEXT("rc.dossier.heading.special"), 12, AccentColor, 4.f);
		AddTxt(MainCol, TEXT("SpecialTxt"), HouseKey + TEXT("special"), 11, BodyCol, 0.f);
		if (bMissingKey) return nullptr;

		FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(WBP);
		FKismetEditorUtilities::CompileBlueprint(WBP, EBlueprintCompileOptions::SkipGarbageCollection);

		// Construct: swap in the active language's text. The widget is created each time the Upcoming Taxes screen
		// opens, so a language change shows on the next open. The factory may already have placed a disabled
		// Construct node; reuse it rather than add a second one.
		if (GLocApi.CanReadWords())
		{
			UEdGraph* EvGraph = FBlueprintEditorUtils::FindEventGraph(WBP);
			const UEdGraphSchema_K2* K2 = GetDefault<UEdGraphSchema_K2>();
			UK2Node_Event* ConstructEvt = FBlueprintEditorUtils::FindOverrideForFunction(WBP, UUserWidget::StaticClass(), FName(TEXT("Construct")));
			if (!ConstructEvt && EvGraph)
			{
				ConstructEvt = NewObject<UK2Node_Event>(EvGraph);
				ConstructEvt->EventReference.SetExternalMember(FName(TEXT("Construct")), UUserWidget::StaticClass());
				ConstructEvt->bOverrideFunction = true;
				EvGraph->AddNode(ConstructEvt, false, false);
				ConstructEvt->CreateNewGuid();
				ConstructEvt->PostPlacedNewNode();
				ConstructEvt->AllocateDefaultPins();
			}
			if (ConstructEvt && EvGraph)
			{
				ConstructEvt->SetEnabledState(ENodeEnabledState::Enabled, false);
				ConstructEvt->NodeComment.Empty();
				ConstructEvt->bCommentBubbleVisible = false;
				UEdGraphPin* CExec = FindPinCI(ConstructEvt, UEdGraphSchema_K2::PN_Then.ToString(), EGPD_Output);
				EmitWidgetTextFromKeys(ConstructEvt->GetGraph(), K2, CExec, LocKeys);
				FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(WBP);
				FKismetEditorUtilities::CompileBlueprint(WBP, EBlueprintCompileOptions::SkipGarbageCollection);
			}
			else
			{
				UE_LOG(LogRoyalClawsBuild, Warning, TEXT("%s: no event graph for Construct; the dossier stays in English"), *AssetName);
			}
		}
		else
		{
			UE_LOG(LogRoyalClawsBuild, Warning, TEXT("%s: built without the loc lookups; the dossier stays in English"), *AssetName);
		}
		if (WBP->Status == BS_Error)
		{
			UE_LOG(LogRoyalClawsBuild, Error, TEXT("WidgetBlueprint %s compiled with errors!"), *AssetName);
			return nullptr;
		}
		if (!SaveAssetPackage(Pkg, WBP)) return nullptr;
		return WBP;
	}

	UWidgetBlueprint* CreateDockMedallionWidget(
		const FString& PkgPath,
		const FString& AssetName,
		UClass* SpatialDockNotifClass,
		UClass* ArcoWidgetBaseClass,
		UScriptStruct* HudActionStruct,
		UTexture2D* PortraitTex,
		const FLinearColor& AccentColor,
		const FString& ShortNameStr,
		const FString& ShortNameKey)
	{
		UPackage* Pkg = CreatePackage(*PkgPath);
		UWidgetBlueprintFactory* Factory = NewObject<UWidgetBlueprintFactory>();
		Factory->ParentClass = SpatialDockNotifClass;
		UWidgetBlueprint* WBP = CastChecked<UWidgetBlueprint>(
			Factory->FactoryCreateNew(UWidgetBlueprint::StaticClass(), Pkg, FName(*AssetName), RF_Public | RF_Standalone, nullptr, GWarn));

		FEdGraphPinType ArcoWidgetObjType(UEdGraphSchema_K2::PC_Object, NAME_None, ArcoWidgetBaseClass, EPinContainerType::None, false, FEdGraphTerminalType());
		FBlueprintEditorUtils::AddMemberVariable(WBP, TEXT("ForwardTargetWidget"), ArcoWidgetObjType);
		// Set once the Claw name has been looked up in the active language (see UpdateShipInfo below).
		FEdGraphPinType GateBoolType(UEdGraphSchema_K2::PC_Boolean, NAME_None, nullptr, EPinContainerType::None, false, FEdGraphTerminalType());
		FBlueprintEditorUtils::AddMemberVariable(WBP, TEXT("bNameLocalised"), GateBoolType, TEXT("false"));

		UWidgetTree* Tree = WBP->WidgetTree;
		check(Tree);

		UOverlay* RootOverlay = Tree->ConstructWidget<UOverlay>(UOverlay::StaticClass(), TEXT("RootOverlay"));
		RootOverlay->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
		Tree->RootWidget = RootOverlay;

		UVerticalBox* Col = Tree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("MedallionCol"));
		Col->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
		if (UOverlaySlot* ColOSlot = RootOverlay->AddChildToOverlay(Col))
		{
			ColOSlot->SetHorizontalAlignment(HAlign_Center);
			ColOSlot->SetVerticalAlignment(VAlign_Center);
		}

		USizeBox* PBox = Tree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("PortraitRingBox"));
		PBox->SetWidthOverride(72.f);
		PBox->SetHeightOverride(72.f);
		PBox->SetVisibility(ESlateVisibility::SelfHitTestInvisible);

		UImage* PImg = Tree->ConstructWidget<UImage>(UImage::StaticClass(), TEXT("MedallionPortraitImg"));
		FSlateBrush PBrush;
		PBrush.SetResourceObject(PortraitTex);
		PBrush.ImageSize = FVector2D(72.f, 72.f);
		PBrush.DrawAs = ESlateBrushDrawType::RoundedBox;
		PBrush.OutlineSettings.RoundingType = ESlateBrushRoundingType::HalfHeightRadius;
		PBrush.OutlineSettings.Width = 3.5f;
		PBrush.OutlineSettings.Color = FSlateColor(AccentColor);
		PBrush.OutlineSettings.bUseBrushTransparency = true;
		PImg->SetBrush(PBrush);
		PImg->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
		PBox->SetContent(PImg);

		if (UVerticalBoxSlot* PSlot = Col->AddChildToVerticalBox(PBox))
		{
			PSlot->SetHorizontalAlignment(HAlign_Center);
		}

		USizeBox* BarBox = Tree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("TimerBarBox"));
		BarBox->SetWidthOverride(58.f);
		BarBox->SetHeightOverride(5.f);
		BarBox->SetVisibility(ESlateVisibility::SelfHitTestInvisible);

		UProgressBar* DepartBar = Tree->ConstructWidget<UProgressBar>(UProgressBar::StaticClass(), TEXT("DepartBar"));
		DepartBar->bIsVariable = true;
		DepartBar->SetPercent(1.0f);
		DepartBar->SetFillColorAndOpacity(AccentColor);
		DepartBar->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
		BarBox->SetContent(DepartBar);

		if (UVerticalBoxSlot* BarSlot = Col->AddChildToVerticalBox(BarBox))
		{
			BarSlot->SetHorizontalAlignment(HAlign_Center);
			BarSlot->SetPadding(FMargin(0.f, -2.f, 0.f, 2.f));
		}

		UBorder* Pill = Tree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("LabelPill"));
		FSlateBrush PillBrush;
		PillBrush.DrawAs = ESlateBrushDrawType::RoundedBox;
		PillBrush.OutlineSettings.RoundingType = ESlateBrushRoundingType::HalfHeightRadius;
		PillBrush.TintColor = FSlateColor(FLinearColor(0.02f, 0.02f, 0.03f, 0.92f));
		Pill->SetBrush(PillBrush);
		Pill->SetPadding(FMargin(9.f, 2.f, 9.f, 2.f));
		Pill->SetVisibility(ESlateVisibility::SelfHitTestInvisible);

		UTextBlock* NameTxt = Tree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("ShortNameTxt"));
		NameTxt->bIsVariable = true;
		NameTxt->SetText(FText::FromString(ShortNameStr));
		{
			FSlateFontInfo F = NameTxt->GetFont();
			F.Size = 10;
			NameTxt->SetFont(F);
		}
		NameTxt->SetColorAndOpacity(FSlateColor(FLinearColor(0.98f, 0.95f, 0.86f, 1.0f)));
		NameTxt->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
		Pill->SetContent(NameTxt);

		if (UVerticalBoxSlot* PillSlot = Col->AddChildToVerticalBox(Pill))
		{
			PillSlot->SetHorizontalAlignment(HAlign_Center);
		}

		UButton* ClickBtn = Tree->ConstructWidget<UButton>(UButton::StaticClass(), TEXT("ClickBtn"));
		ClickBtn->bIsVariable = true;
		ClickBtn->SetBackgroundColor(FLinearColor(1.f, 1.f, 1.f, 0.f));
		ClickBtn->SetColorAndOpacity(FLinearColor(1.f, 1.f, 1.f, 0.f));
		ClickBtn->SetVisibility(ESlateVisibility::Visible);
		if (UOverlaySlot* BtnOSlot = RootOverlay->AddChildToOverlay(ClickBtn))
		{
			BtnOSlot->SetHorizontalAlignment(HAlign_Fill);
			BtnOSlot->SetVerticalAlignment(VAlign_Fill);
		}

		FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(WBP);
		FKismetEditorUtilities::CompileBlueprint(WBP, EBlueprintCompileOptions::SkipGarbageCollection);

		// Wire EventGraph:
		//   1) Event UpdateShipInfo(shipType, percentTimeLeft) -> DepartBar->SetPercent(percentTimeLeft)
		//   2) ClickBtn.OnClicked -> OwningDockActor->GetComponentByClass(UFactionDock)->SpatialHudAction(action="openFactionPort")
		{
			UEdGraph* EvGraph = FBlueprintEditorUtils::FindEventGraph(WBP);
			const UEdGraphSchema_K2* K2 = GetDefault<UEdGraphSchema_K2>();
			UClass* Skel = WBP->SkeletonGeneratedClass ? WBP->SkeletonGeneratedClass.Get() : WBP->GeneratedClass.Get();
			FObjectProperty* BtnProp = Skel ? FindFProperty<FObjectProperty>(Skel, TEXT("ClickBtn")) : nullptr;
			FMulticastDelegateProperty* ClickProp = FindFProperty<FMulticastDelegateProperty>(UButton::StaticClass(), TEXT("OnClicked"));
			if (!EvGraph || !BtnProp || !ClickProp)
			{
				UE_LOG(LogRoyalClawsBuild, Error, TEXT("%s: missing EvGraph/ClickBtn/OnClicked"), *AssetName);
				return nullptr;
			}

			// 1. Override UpdateShipInfo
			UK2Node_Event* UpdEvt = NewObject<UK2Node_Event>(EvGraph);
			UpdEvt->EventReference.SetExternalMember(FName("UpdateShipInfo"), SpatialDockNotifClass);
			UpdEvt->bOverrideFunction = true;
			EvGraph->AddNode(UpdEvt, false, false);
			UpdEvt->CreateNewGuid();
			UpdEvt->PostPlacedNewNode();
			UpdEvt->AllocateDefaultPins();

			UK2Node_VariableGet* GetBar = NewObject<UK2Node_VariableGet>(EvGraph);
			GetBar->VariableReference.SetSelfMember(TEXT("DepartBar"));
			EvGraph->AddNode(GetBar, false, false);
			GetBar->CreateNewGuid();
			GetBar->PostPlacedNewNode();
			GetBar->AllocateDefaultPins();

			UK2Node_CallFunction* SetPct = MakeCall(EvGraph, UProgressBar::StaticClass()->FindFunctionByName(TEXT("SetPercent")));
			K2->TryCreateConnection(FindPinCI(GetBar, TEXT("DepartBar"), EGPD_Output), FindPinCI(SetPct, UEdGraphSchema_K2::PN_Self.ToString(), EGPD_Input));
			K2->TryCreateConnection(FindPinCI(UpdEvt, TEXT("percentTimeLeft"), EGPD_Output), FindPinCI(SetPct, TEXT("InPercent"), EGPD_Input));
			K2->TryCreateConnection(FindPinCI(UpdEvt, UEdGraphSchema_K2::PN_Then.ToString(), EGPD_Output), FindPinCI(SetPct, UEdGraphSchema_K2::PN_Execute.ToString(), EGPD_Input));

			// 1b. Once per widget: the Claw name in the active language (English stays if the key is missing).
			// UpdateShipInfo rather than Construct, so the parent class's own Construct is left alone.
			if (GLocApi.CanReadWords())
			{
				UK2Node_VariableGet* GetGate = NewObject<UK2Node_VariableGet>(EvGraph);
				GetGate->VariableReference.SetSelfMember(TEXT("bNameLocalised"));
				EvGraph->AddNode(GetGate, false, false);
				GetGate->CreateNewGuid();
				GetGate->PostPlacedNewNode();
				GetGate->AllocateDefaultPins();
				UK2Node_CallFunction* NotDone = MakeCall(EvGraph, UKismetMathLibrary::StaticClass()->FindFunctionByName(TEXT("Not_PreBool")));
				K2->TryCreateConnection(FindPinCI(GetGate, TEXT("bNameLocalised"), EGPD_Output), FindPinCI(NotDone, TEXT("A"), EGPD_Input));
				UK2Node_IfThenElse* GateBr = MakeBranchNode(EvGraph, K2, FindPinCI(NotDone, TEXT("ReturnValue"), EGPD_Output));
				FindPinCI(SetPct, UEdGraphSchema_K2::PN_Then.ToString(), EGPD_Output)->MakeLinkTo(GateBr->GetExecPin());
				TArray<TPair<FName, FString>> NameKey;
				NameKey.Add(TPair<FName, FString>(FName(TEXT("ShortNameTxt")), ShortNameKey));
				EmitWidgetTextFromKeys(EvGraph, K2, GateBr->GetThenPin(), NameKey, FName(TEXT("bNameLocalised")));
			}

			// 2. ClickBtn.OnClicked -> ForwardTargetWidget->HudAction(action="openFactionPort")
			UK2Node_ComponentBoundEvent* ClickEvt = NewObject<UK2Node_ComponentBoundEvent>(EvGraph);
			ClickEvt->InitializeComponentBoundEventParams(BtnProp, ClickProp);
			EvGraph->AddNode(ClickEvt, false, false);
			ClickEvt->CreateNewGuid();
			ClickEvt->PostPlacedNewNode();
			ClickEvt->AllocateDefaultPins();
			UEdGraphPin* CExec = FindPinCI(ClickEvt, UEdGraphSchema_K2::PN_Then.ToString(), EGPD_Output);

			UK2Node_VariableGet* GetFwd = NewObject<UK2Node_VariableGet>(EvGraph);
			GetFwd->VariableReference.SetSelfMember(TEXT("ForwardTargetWidget"));
			EvGraph->AddNode(GetFwd, false, false);
			GetFwd->CreateNewGuid();
			GetFwd->PostPlacedNewNode();
			GetFwd->AllocateDefaultPins();
			UEdGraphPin* FwdPin = FindPinCI(GetFwd, TEXT("ForwardTargetWidget"), EGPD_Output);

			UK2Node_CallFunction* IsVal = MakeCall(EvGraph, UKismetSystemLibrary::StaticClass()->FindFunctionByName(TEXT("IsValid")));
			K2->TryCreateConnection(FwdPin, FindPinCI(IsVal, TEXT("Object"), EGPD_Input));

			UK2Node_IfThenElse* ValBr = NewObject<UK2Node_IfThenElse>(EvGraph);
			EvGraph->AddNode(ValBr, false, false);
			ValBr->CreateNewGuid();
			ValBr->PostPlacedNewNode();
			ValBr->AllocateDefaultPins();
			K2->TryCreateConnection(FindPinCI(IsVal, TEXT("ReturnValue"), EGPD_Output), ValBr->GetConditionPin());
			CExec->MakeLinkTo(ValBr->GetExecPin());
			UEdGraphPin* ValidExec = ValBr->GetThenPin();

			UK2Node_MakeStruct* MakeHud = NewObject<UK2Node_MakeStruct>(EvGraph);
			MakeHud->StructType = HudActionStruct;
			MakeHud->bMadeAfterOverridePinRemoval = true;
			EvGraph->AddNode(MakeHud, false, false);
			MakeHud->CreateNewGuid();
			MakeHud->PostPlacedNewNode();
			MakeHud->AllocateDefaultPins();
			K2->TrySetDefaultValue(*FindPinCI(MakeHud, TEXT("action"), EGPD_Input), TEXT("openFactionPort"));

			UEdGraphPin* HudStructOut = nullptr;
			for (UEdGraphPin* P : MakeHud->Pins)
			{
				if (P && P->Direction == EGPD_Output) { HudStructOut = P; break; }
			}
			check(HudStructOut);

			UFunction* HudActFn = ArcoWidgetBaseClass->FindFunctionByName(TEXT("HudAction"));
			check(HudActFn);
			UK2Node_CallFunction* CallAct = MakeCall(EvGraph, HudActFn);
			K2->TryCreateConnection(FwdPin, FindPinCI(CallAct, UEdGraphSchema_K2::PN_Self.ToString(), EGPD_Input));
			K2->TryCreateConnection(HudStructOut, FindPinCI(CallAct, TEXT("action"), EGPD_Input));
			LinkExec(ValidExec, CallAct);

			FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(WBP);
			FKismetEditorUtilities::CompileBlueprint(WBP, EBlueprintCompileOptions::SkipGarbageCollection);
		}
		if (WBP->Status == BS_Error)
		{
			UE_LOG(LogRoyalClawsBuild, Error, TEXT("DockMedallion %s compiled with errors!"), *AssetName);
			return nullptr;
		}
		if (!SaveAssetPackage(Pkg, WBP)) return nullptr;
		return WBP;
	}

	UBlueprint* CreateCleanActorBP(const FString& PackagePath, const FString& AssetName, UEdGraph*& OutGraph, UEdGraphPin*& OutBeginPlayThen)
	{
		UPackage* Pkg = CreatePackage(*PackagePath);
		UBlueprint* BP = FKismetEditorUtilities::CreateBlueprint(
			AActor::StaticClass(),
			Pkg,
			FName(*AssetName),
			BPTYPE_Normal,
			UBlueprint::StaticClass(),
			UBlueprintGeneratedClass::StaticClass(),
			FName("RoyalClawsCommandlet"));
		check(BP);

		OutGraph = FBlueprintEditorUtils::FindEventGraph(BP);
		check(OutGraph);
		OutGraph->Nodes.Empty();

		UK2Node_Event* BeginPlay = NewObject<UK2Node_Event>(OutGraph);
		BeginPlay->EventReference.SetExternalMember(FName("ReceiveBeginPlay"), AActor::StaticClass());
		BeginPlay->bOverrideFunction = true;
		OutGraph->AddNode(BeginPlay, false, false);
		BeginPlay->CreateNewGuid();
		BeginPlay->PostPlacedNewNode();
		BeginPlay->AllocateDefaultPins();
		OutBeginPlayThen = FindPinCI(BeginPlay, UEdGraphSchema_K2::PN_Then.ToString(), EGPD_Output);
		return BP;
	}

	void PinPortraitsToCDO(UBlueprint* BP, const TArray<UObject*>& ImportedTextures)
	{
		FEdGraphPinType TexType(UEdGraphSchema_K2::PC_Object, NAME_None, UTexture2D::StaticClass(), EPinContainerType::None, false, FEdGraphTerminalType());
		for (int32 i = 0; i < ImportedTextures.Num(); ++i)
		{
			const FName VarName(*FString::Printf(TEXT("PinnedPortrait_%d"), i));
			FBlueprintEditorUtils::AddMemberVariable(BP, VarName, TexType);
		}
		FKismetEditorUtilities::CompileBlueprint(BP, EBlueprintCompileOptions::RegenerateSkeletonOnly | EBlueprintCompileOptions::SkipGarbageCollection);
	}

	bool CompileAndSaveBP(UBlueprint* BP, const TArray<UObject*>* OptionalPinnedTextures = nullptr)
	{
		FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(BP);
		FKismetEditorUtilities::CompileBlueprint(BP, EBlueprintCompileOptions::SkipGarbageCollection);
		if (BP->Status == BS_Error)
		{
			UE_LOG(LogRoyalClawsBuild, Error, TEXT("Blueprint %s compiled with ERRORS!"), *BP->GetName());
			return false;
		}
		if (OptionalPinnedTextures && BP->GeneratedClass)
		{
			if (UObject* CDO = BP->GeneratedClass->GetDefaultObject())
			{
				for (int32 i = 0; i < OptionalPinnedTextures->Num(); ++i)
				{
					const FName VarName(*FString::Printf(TEXT("PinnedPortrait_%d"), i));
					if (FObjectProperty* Prop = FindFProperty<FObjectProperty>(BP->GeneratedClass, VarName))
					{
						Prop->SetObjectPropertyValue_InContainer(CDO, (*OptionalPinnedTextures)[i]);
					}
				}
				// Notices shown in the game's own modal (title, Claw icon, body, Close). customTitle and customText are
				// string keys from strings.txt; Key only has to be unique, it is not a MailManLetters row.
				struct FNoticeDef { const TCHAR* Var; const TCHAR* Key; const TCHAR* Title; const TCHAR* Body; };
				TArray<FNoticeDef> Notices = {
					{ TEXT("EnvoyNotif_0"), TEXT("letter.royalclaws.envoy.persiana"), TEXT("rc.envoy.persiana.title"), TEXT("rc.envoy.persiana.body") },
					{ TEXT("EnvoyNotif_1"), TEXT("letter.royalclaws.envoy.birman"), TEXT("rc.envoy.birman.title"), TEXT("rc.envoy.birman.body") },
					{ TEXT("EnvoyNotif_2"), TEXT("letter.royalclaws.envoy.tama"), TEXT("rc.envoy.tama.title"), TEXT("rc.envoy.tama.body") },
				};
				// Regard band-change notices: RcMood_<claw>_<band>, title and body keys rc.mood.<claw>.<band>.*
				static TArray<FString> MoodStore;
				if (MoodStore.Num() == 0)
					for (const TCHAR* C : { TEXT("p"), TEXT("b"), TEXT("t") })
						for (int32 B : { 1, 2, 3, 4 })
						{
							MoodStore.Add(FString::Printf(TEXT("RcMood_%s_%d"), C, B));
							MoodStore.Add(FString::Printf(TEXT("letter.royalclaws.mood.%s.%d"), C, B));
							MoodStore.Add(FString::Printf(TEXT("rc.mood.%s.%d.title"), C, B));
							MoodStore.Add(FString::Printf(TEXT("rc.mood.%s.%d.body"), C, B));
						}
				for (int32 m = 0; m + 3 < MoodStore.Num(); m += 4)
					Notices.Add({ *MoodStore[m], *MoodStore[m + 1], *MoodStore[m + 2], *MoodStore[m + 3] });
				for (const FNoticeDef& N : Notices)
				{
					const FName NotifVar(N.Var);
					if (FStructProperty* SP = FindFProperty<FStructProperty>(BP->GeneratedClass, NotifVar))
					{
						void* StructPtr = SP->ContainerPtrToValuePtr<void>(CDO);
						if (FProperty* PType = SP->Struct->FindPropertyByName(TEXT("NotifType")))
						{
							if (FEnumProperty* EP = CastField<FEnumProperty>(PType))
							{
								EP->GetUnderlyingProperty()->SetIntPropertyValue(EP->ContainerPtrToValuePtr<void>(StructPtr), (int64)5);
							}
							else if (FByteProperty* BPProp = CastField<FByteProperty>(PType))
							{
								BPProp->SetPropertyValue_InContainer(StructPtr, (uint8)5);
							}
						}
						if (FProperty* PKey = SP->Struct->FindPropertyByName(TEXT("Key")))
							PKey->ImportText_Direct(N.Key, PKey->ContainerPtrToValuePtr<void>(StructPtr), CDO, PPF_None);
						if (FProperty* PTitle = SP->Struct->FindPropertyByName(TEXT("customTitle")))
							PTitle->ImportText_Direct(N.Title, PTitle->ContainerPtrToValuePtr<void>(StructPtr), CDO, PPF_None);
						if (FProperty* PText = SP->Struct->FindPropertyByName(TEXT("customText")))
							PText->ImportText_Direct(N.Body, PText->ContainerPtrToValuePtr<void>(StructPtr), CDO, PPF_None);
						if (FProperty* PIcon = SP->Struct->FindPropertyByName(TEXT("customIconKey")))
						{
							// Regard notices carry their own Claw's poster (CommonIcons rc_face_*); the envoy shows the resident Claw
							// (rc_face_resident, rewritten by houseN.txt; the game's portrait_claws row stays vanilla for Duke Micalico).
							const FString V = N.Var;
							const TCHAR* Icon = V.StartsWith(TEXT("RcMood_p")) ? TEXT("rc_face_persiana") : V.StartsWith(TEXT("RcMood_b")) ? TEXT("rc_face_birman")
								: V.StartsWith(TEXT("RcMood_t")) ? TEXT("rc_face_maine") : TEXT("rc_face_resident");
							PIcon->ImportText_Direct(Icon, PIcon->ContainerPtrToValuePtr<void>(StructPtr), CDO, PPF_None);
						}
					}
				}
				// BP_MapLoad drives the per-frame portrait pass; BP_Startup has no Tick work and must not tick.
				AActor* ActCDO = BP->GetName() == TEXT("BP_MapLoad") ? Cast<AActor>(CDO) : nullptr;
				if (ActCDO)
				{
					ActCDO->PrimaryActorTick.bCanEverTick = true;
					ActCDO->PrimaryActorTick.bStartWithTickEnabled = true;
					ActCDO->PrimaryActorTick.bTickEvenWhenPaused = true;
					ActCDO->PrimaryActorTick.TickGroup = TG_PostUpdateWork;
				}
			}
		}
		UE_LOG(LogRoyalClawsBuild, Display, TEXT("Blueprint %s compiled cleanly (Status=%d)"), *BP->GetName(), (int32)BP->Status);
		return SaveAssetPackage(BP->GetOutermost(), BP);
	}

	// ---- Wall murals ------------------------------------------------------------------------------------------------
	// One wall mural per Claw in the Decor menu (/Game/Mods/RoyalClaws/Murals/BP_RCMural_<Claw>): a framed portrait on a
	// native GridActor with a 2 x 1 x 2 footprint. The portrait is lit: at BeginPlay the mural loads the MedievalKingdom
	// banner shader and puts a dynamic instance of it on the portrait panel, with the Claw's painting as its diffuse map
	// and neutral normal, AO and metallic/smoothness maps so the banner's own detail does not show through.

	// Footprints are 2 wide x 1 deep x HeightCells high: X 0..1, Y 0, Z 0..HeightCells-1 (2 for a portrait, 3 for a poster).

	// PrefabInfo.footprint.Cells on a GridActor class (and its value on Obj, when given).
	FMapProperty* MuralCellsProp(UClass* Cls, void*& OutCellsPtr, UObject* Obj)
	{
		OutCellsPtr = nullptr;
		FStructProperty* PrefabP = Cls ? CastField<FStructProperty>(Cls->FindPropertyByName(TEXT("PrefabInfo"))) : nullptr;
		FStructProperty* FootP = PrefabP ? CastField<FStructProperty>(PrefabP->Struct->FindPropertyByName(TEXT("footprint"))) : nullptr;
		FMapProperty* CellsP = FootP ? CastField<FMapProperty>(FootP->Struct->FindPropertyByName(TEXT("Cells"))) : nullptr;
		if (CellsP && Obj)
		{
			void* PrefabPtr = PrefabP->ContainerPtrToValuePtr<void>(Obj);
			void* FootPtr = FootP->ContainerPtrToValuePtr<void>(PrefabPtr);
			OutCellsPtr = CellsP->ContainerPtrToValuePtr<void>(FootPtr);
		}
		return CellsP;
	}

	// Collision copied from the game's own decorations (statue, stone wall, tombstone): QueryOnly, WorldDynamic, blocking
	// the cursor channels and ignoring PathDecoratives. The game adds its TracedByTerrainProxy tag itself when the
	// building is hooked in, which is what lets the delete tool pick the mural.
	void ApplyVanillaDecorCollision(UPrimitiveComponent* P)
	{
		P->SetCollisionProfileName(UCollisionProfile::CustomCollisionProfileName);
		P->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
		P->SetCollisionObjectType(ECC_WorldDynamic);
		P->SetCollisionResponseToAllChannels(ECR_Block);
		P->SetCollisionResponseToChannel(static_cast<ECollisionChannel>(17), ECR_Ignore); // PathDecoratives
		P->SetGenerateOverlapEvents(false);
	}

	// Fills the CDO's footprint with its cells, each marked fully occupied, so the cells count as taken.
	bool MuralFillCells(const FString& AssetName, UObject* CDO, int32 HeightCells)
	{
		void* CellsPtr = nullptr;
		FMapProperty* CellsP = MuralCellsProp(CDO->GetClass(), CellsPtr, CDO);
		const FStructProperty* KeyP = CellsP ? CastField<FStructProperty>(CellsP->KeyProp) : nullptr;
		if (!CellsPtr || !KeyP || KeyP->Struct != TBaseStructure<FIntVector>::Get())
		{
			UE_LOG(LogRoyalClawsBuild, Error, TEXT("Mural %s: PrefabInfo.footprint.Cells is not an FIntVector-keyed map"), *AssetName);
			return false;
		}
		CDO->Modify();
		FScriptMapHelper Map(CellsP, CellsPtr);
		Map.EmptyValues();
		const FStructProperty* CellSP = CastField<FStructProperty>(CellsP->ValueProp);
		const FEnumProperty* OccP = CellSP ? CastField<FEnumProperty>(CellSP->Struct->FindPropertyByName(TEXT("occupancy"))) : nullptr;
		const int64 Full = OccP ? OccP->GetEnum()->GetValueByNameString(TEXT("FULL_OCCUPATION")) : INDEX_NONE;
		for (int32 i = 0; i < 2 * HeightCells; ++i)
		{
			const int32 Idx = Map.AddDefaultValue_Invalid_NeedsRehash();
			*reinterpret_cast<FIntVector*>(Map.GetKeyPtr(Idx)) = FIntVector(i % 2, 0, i / 2);
			if (OccP && Full != INDEX_NONE)
			{
				OccP->GetUnderlyingProperty()->SetIntPropertyValue(OccP->ContainerPtrToValuePtr<void>(Map.GetValuePtr(Idx)), Full);
			}
		}
		Map.Rehash();
		if (Full == INDEX_NONE) UE_LOG(LogRoyalClawsBuild, Warning, TEXT("Mural %s: no FULL_OCCUPATION value, cells left at the default"), *AssetName);
		return true;
	}

	UMaterialInterface* CreateMuralFrameMIC(const FString& AssetName, const FLinearColor& Color)
	{
		UMaterialInterface* Parent = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
		if (!Parent)
		{
			UE_LOG(LogRoyalClawsBuild, Error, TEXT("Mural frame: BasicShapeMaterial not found"));
			return nullptr;
		}
		const FString PkgPath = TEXT("/Game/Mods/RoyalClaws/Murals/") + AssetName;
		UPackage* Pkg = CreatePackage(*PkgPath);
		UMaterialInstanceConstant* MIC = NewObject<UMaterialInstanceConstant>(Pkg, FName(*AssetName), RF_Public | RF_Standalone);
		MIC->SetParentEditorOnly(Parent);
		MIC->SetVectorParameterValueEditorOnly(FMaterialParameterInfo(FName(TEXT("Color"))), Color);
		MIC->PostEditChange();
		if (!SaveAssetPackage(Pkg, MIC)) return nullptr;
		return MIC;
	}

	struct FMuralLit { FString Path; TArray<FString> Params; TArray<TPair<FString, UTexture2D*>> Extra; };
	// frameflag1: a custom model in place of a mural's basic-shape frame or a flag's pole and finial, textured at BeginPlay
	// with a dynamic instance of the game's building shader (M_BaseShader) carrying its own maps, as the tavern model is.
	// frameflag2: each model carries where its portrait panel sits (a frame: square side, thickness and centre height, in
	// cm) or where its banner hangs (a pole: the BannerPivot location), measured from the converted OBJ.
	struct FPropModel
	{
		UStaticMesh* Mesh = nullptr; UTexture2D* Colour = nullptr; TArray<TPair<FString, UTexture2D*>> Maps;
		double PanelSide = 46.0, PanelThick = 1.2, PanelZ = 54.2;
		FVector Pivot = FVector(600.0, 0.0, 9300.0);
	};

	// Sets a model's colour and maps on a new dynamic instance of Shader on the component variable Var, after Exec.
	bool EmitModelShader(UEdGraph* G, const UEdGraphSchema_K2* K2, UEdGraphPin*& Exec, const TCHAR* Var, UEdGraphPin* Shader, const FPropModel& Model)
	{
		UK2Node_VariableGet* V = NewObject<UK2Node_VariableGet>(G);
		V->VariableReference.SetSelfMember(FName(Var));
		G->AddNode(V, false, false);
		V->CreateNewGuid();
		V->PostPlacedNewNode();
		V->AllocateDefaultPins();
		UK2Node_CallFunction* Dmi = MakeCall(G, UPrimitiveComponent::StaticClass()->FindFunctionByName(TEXT("CreateDynamicMaterialInstance")));
		const bool bOk = Shader && K2->TryCreateConnection(FindPinCI(V, Var, EGPD_Output), FindPinCI(Dmi, UEdGraphSchema_K2::PN_Self.ToString(), EGPD_Input))
			&& K2->TryCreateConnection(Shader, FindPinCI(Dmi, TEXT("SourceMaterial"), EGPD_Input));
		K2->TrySetDefaultValue(*FindPinCI(Dmi, TEXT("ElementIndex"), EGPD_Input), TEXT("0"));
		LinkExec(Exec, Dmi);
		TArray<TPair<FString, UTexture2D*>> Maps = { { TEXT("Diffuse/Alpha"), Model.Colour } };
		Maps.Append(Model.Maps);
		for (const TPair<FString, UTexture2D*>& X : Maps)
		{
			if (!X.Value) continue;
			UK2Node_CallFunction* SetX = MakeCall(G, UMaterialInstanceDynamic::StaticClass()->FindFunctionByName(TEXT("SetTextureParameterValue")));
			K2->TryCreateConnection(FindPinCI(Dmi, TEXT("ReturnValue"), EGPD_Output), FindPinCI(SetX, UEdGraphSchema_K2::PN_Self.ToString(), EGPD_Input));
			K2->TrySetDefaultValue(*FindPinCI(SetX, TEXT("ParameterName"), EGPD_Input), X.Key);
			K2->TrySetDefaultObject(*FindPinCI(SetX, TEXT("Value"), EGPD_Input), X.Value);
			LinkExec(Exec, SetX);
		}
		return bOk;
	}

	UBlueprint* CreateMuralBP(const FString& AssetName, UClass* ParentClass, UMaterialInterface* FrameMat, const TCHAR* RowKey,
		UClass* ModApiClass, UTexture2D* LitTex, const FMuralLit& Lit, int32 HeightCells, const TCHAR* DecorType, int32 DecorPower,
		const FPropModel* Model = nullptr)
	{
		if (!FKismetEditorUtilities::CanCreateBlueprintOfClass(ParentClass))
		{
			UE_LOG(LogRoyalClawsBuild, Error, TEXT("Mural: cannot make a Blueprint of %s"), *ParentClass->GetPathName());
			return nullptr;
		}
		const FString PkgPath = TEXT("/Game/Mods/RoyalClaws/Murals/") + AssetName;
		UPackage* Pkg = CreatePackage(*PkgPath);
		UBlueprint* BP = FKismetEditorUtilities::CreateBlueprint(ParentClass, Pkg, FName(*AssetName), BPTYPE_Normal,
			UBlueprint::StaticClass(), UBlueprintGeneratedClass::StaticClass(), FName("RoyalClawsCommandlet"));
		UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
		USCS_Node* RootNode = BP && BP->SimpleConstructionScript ? BP->SimpleConstructionScript->GetDefaultSceneRootNode() : nullptr;
		if (!BP || !Cube || !BP->SimpleConstructionScript)
		{
			UE_LOG(LogRoyalClawsBuild, Error, TEXT("Mural %s: blueprint=%d cube=%d"), *AssetName, BP != nullptr, Cube != nullptr);
			return nullptr;
		}
		USimpleConstructionScript* SCS = BP->SimpleConstructionScript;
		auto Attach = [&](USCS_Node* Node) { if (RootNode) RootNode->AddChildNode(Node); else SCS->AddNode(Node); };
		// 50 cm cells with the actor origin at the floor centre of cell (0,0,0): the face spans X -25..75 and Z 0..H, where
		// H is 50 cm per cell of height (100 for a portrait, 150 for a poster).
		const double H = 50.0 * HeightCells;
		auto AddMesh = [&](const TCHAR* Name, const FVector& Loc, const FVector& Scale, UStaticMesh* Mesh = nullptr)
		{
			USCS_Node* Node = SCS->CreateNode(UStaticMeshComponent::StaticClass(), Name);
			UStaticMeshComponent* T = CastChecked<UStaticMeshComponent>(Node->ComponentTemplate);
			T->SetStaticMesh(Mesh ? Mesh : Cube);
			T->SetRelativeLocation(Loc);
			T->SetRelativeScale3D(Scale);
			if (!Mesh) T->SetMaterial(0, FrameMat);
			ApplyVanillaDecorCollision(T);
			Attach(Node);
		};
		const bool bModel = Model && Model->Mesh;
		if (bModel)
		{
			// frameflag1, Maine's portrait: the iron frame (Portraits/SM_RCMuralFrame_Maine.obj, 72 x 20 cm and 100 cm
			// tall, base at z 0, both faces a recessed panel 49 x 58 cm whose centre is 54 cm up) stands on the face's
			// centre line, 14 cm in so its plinth stays inside the cell. The portrait panel, 46 cm square and 1.2 cm thick,
			// sits in the recess (the iron panel is at the frame's mid-plane, the lip 2.9 cm proud), so both faces show it.
			// frameflag2: Persiana's and Birman's frames do the same with their own panel (see the imports).
			AddMesh(TEXT("MuralFrame"), FVector(25.0, 14.0, 0.0), FVector(1.0, 1.0, 1.0), Model->Mesh);
			AddMesh(TEXT("MuralLit"), FVector(25.0, 14.0, Model->PanelZ), FVector(Model->PanelSide / 100.0, Model->PanelThick / 100.0, Model->PanelSide / 100.0));
			UE_LOG(LogRoyalClawsBuild, Display, TEXT("[RoyalClaws] FrameFlag mural %s: frame %s (%d triangles), portrait panel %.0f cm at %.1f cm in its recess"),
				*AssetName, *Model->Mesh->GetName(), Model->Mesh->GetNumTriangles(0), Model->PanelSide, Model->PanelZ);
		}
		else
		{
			AddMesh(TEXT("MuralFrame"), FVector(25.0, 19.0, H / 2), FVector(1.0, 0.08, H / 100.0));
			// The portrait panel runs through the frame, slightly thicker than it, so both faces carry the portrait. A
			// poster's panel is 0.9 x 1.35 m, the 2:3 shape of its painting.
			AddMesh(TEXT("MuralLit"), FVector(25.0, 19.0, H / 2), HeightCells == 3 ? FVector(0.9, 0.09, 1.35) : FVector(0.88, 0.09, 0.88));
		}
		// An invisible box over the whole face, like the tombstone's hidden box, so the cursor can pick the mural anywhere.
		{
			USCS_Node* Node = SCS->CreateNode(UBoxComponent::StaticClass(), TEXT("MuralPickBox"));
			UBoxComponent* Bx = CastChecked<UBoxComponent>(Node->ComponentTemplate);
			Bx->SetBoxExtent(FVector(49.0, 24.0, H / 2 - 1.0));
			Bx->SetRelativeLocation(FVector(25.0, 0.0, H / 2));
			ApplyVanillaDecorCollision(Bx);
			Bx->SetHiddenInGame(true);
			Attach(Node);
		}

		// The decoration effect itself: vanilla decorations carry the native Decorative component, whose
		// m_decorativeEffect {decorType, power} is what whiskers walking past react to (AgentBehavior_FollowPath::
		// processIntimidation takes a UDecorative). The GridActors decorType column alone does nothing.
		{
			UClass* DecorCls = FindObject<UClass>(nullptr, TEXT("/Script/ProjectArco.Decorative"));
			if (!DecorCls)
			{
				UE_LOG(LogRoyalClawsBuild, Error, TEXT("Mural %s: /Script/ProjectArco.Decorative not found"), *AssetName);
				return nullptr;
			}
			USCS_Node* Node = SCS->CreateNode(DecorCls, TEXT("MuralDecorative"));
			UObject* T = Node->ComponentTemplate;
			FStructProperty* EffP = CastField<FStructProperty>(DecorCls->FindPropertyByName(TEXT("m_decorativeEffect")));
			FEnumProperty* TypeP = EffP ? CastField<FEnumProperty>(EffP->Struct->FindPropertyByName(TEXT("decorType"))) : nullptr;
			FIntProperty* PowP = EffP ? CastField<FIntProperty>(EffP->Struct->FindPropertyByName(TEXT("power"))) : nullptr;
			int64 TypeV = TypeP ? TypeP->GetEnum()->GetValueByNameString(DecorType) : INDEX_NONE;
			if (TypeP && TypeV == INDEX_NONE) TypeV = TypeP->GetEnum()->GetValueByNameString(FString(TEXT("EDecorativeType::")) + DecorType);
			if (!T || !TypeP || !PowP || TypeV == INDEX_NONE)
			{
				UE_LOG(LogRoyalClawsBuild, Error, TEXT("Mural %s: Decorative effect fields missing (struct=%d type=%d power=%d value=%lld)"),
					*AssetName, EffP != nullptr, TypeP != nullptr, PowP != nullptr, TypeV);
				return nullptr;
			}
			void* EffPtr = EffP->ContainerPtrToValuePtr<void>(T);
			TypeP->GetUnderlyingProperty()->SetIntPropertyValue(TypeP->ContainerPtrToValuePtr<void>(EffPtr), TypeV);
			PowP->SetPropertyValue_InContainer(EffPtr, DecorPower);
			SCS->AddNode(Node);
			UE_LOG(LogRoyalClawsBuild, Display, TEXT("Mural %s: Decorative %s power %d"), *AssetName, DecorType, DecorPower);
		}

		// BeginPlay: load the banner shader, make a dynamic instance of it on the panel and set the portrait and neutral maps.
		// The component variables only exist on the skeleton class once it is regenerated.
		FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(BP);
		FKismetEditorUtilities::CompileBlueprint(BP, EBlueprintCompileOptions::RegenerateSkeletonOnly | EBlueprintCompileOptions::SkipGarbageCollection);
		UEdGraph* G = FBlueprintEditorUtils::FindEventGraph(BP);
		const UEdGraphSchema_K2* K2 = GetDefault<UEdGraphSchema_K2>();
		G->Nodes.Empty();
		UK2Node_Event* BeginPlay = NewObject<UK2Node_Event>(G);
		BeginPlay->EventReference.SetExternalMember(FName("ReceiveBeginPlay"), AActor::StaticClass());
		BeginPlay->bOverrideFunction = true;
		G->AddNode(BeginPlay, false, false);
		BeginPlay->CreateNewGuid();
		BeginPlay->PostPlacedNewNode();
		BeginPlay->AllocateDefaultPins();
		UEdGraphPin* E = FindPinCI(BeginPlay, UEdGraphSchema_K2::PN_Then.ToString(), EGPD_Output);

		UK2Node_CallFunction* MakePath = MakeCall(G, UKismetSystemLibrary::StaticClass()->FindFunctionByName(TEXT("MakeSoftObjectPath")));
		K2->TrySetDefaultValue(*FindPinCI(MakePath, TEXT("PathString"), EGPD_Input), Lit.Path);
		UK2Node_CallFunction* ToSoft = MakeCall(G, UKismetSystemLibrary::StaticClass()->FindFunctionByName(TEXT("Conv_SoftObjPathToSoftObjRef")));
		K2->TryCreateConnection(FindPinCI(MakePath, TEXT("ReturnValue"), EGPD_Output), FindPinCI(ToSoft, TEXT("SoftObjectPath"), EGPD_Input));
		UK2Node_CallFunction* LoadBlk = MakeCall(G, UKismetSystemLibrary::StaticClass()->FindFunctionByName(TEXT("LoadAsset_Blocking")));
		K2->TryCreateConnection(FindPinCI(ToSoft, TEXT("ReturnValue"), EGPD_Output), FindPinCI(LoadBlk, TEXT("Asset"), EGPD_Input));
		LinkExec(E, LoadBlk);

		UK2Node_DynamicCast* CastM = NewObject<UK2Node_DynamicCast>(G);
		CastM->TargetType = UMaterialInterface::StaticClass();
		G->AddNode(CastM, false, false);
		CastM->CreateNewGuid();
		CastM->PostPlacedNewNode();
		CastM->SetPurity(false);
		CastM->AllocateDefaultPins();
		E->MakeLinkTo(FindPinCI(CastM, UEdGraphSchema_K2::PN_Execute.ToString(), EGPD_Input));
		K2->TryCreateConnection(FindPinCI(LoadBlk, TEXT("ReturnValue"), EGPD_Output), FindPinCI(CastM, UEdGraphSchema_K2::PN_ObjectToCast.ToString(), EGPD_Input));
		UEdGraphPin* CastOut = nullptr;
		for (UEdGraphPin* P : CastM->Pins)
		{
			if (P && P->Direction == EGPD_Output && P->PinType.PinCategory == UEdGraphSchema_K2::PC_Object) { CastOut = P; break; }
		}
		UEdGraphPin* FailE = FindPinCI(CastM, UEdGraphSchema_K2::PN_CastFailed.ToString(), EGPD_Output);
		E = FindPinCI(CastM, UEdGraphSchema_K2::PN_CastSucceeded.ToString(), EGPD_Output);

		UK2Node_VariableGet* PanelVar = NewObject<UK2Node_VariableGet>(G);
		PanelVar->VariableReference.SetSelfMember(FName(TEXT("MuralLit")));
		G->AddNode(PanelVar, false, false);
		PanelVar->CreateNewGuid();
		PanelVar->PostPlacedNewNode();
		PanelVar->AllocateDefaultPins();
		UK2Node_CallFunction* MakeDmi = MakeCall(G, UPrimitiveComponent::StaticClass()->FindFunctionByName(TEXT("CreateDynamicMaterialInstance")));
		const bool bDmiOk = K2->TryCreateConnection(FindPinCI(PanelVar, TEXT("MuralLit"), EGPD_Output), FindPinCI(MakeDmi, UEdGraphSchema_K2::PN_Self.ToString(), EGPD_Input))
			&& CastOut && K2->TryCreateConnection(CastOut, FindPinCI(MakeDmi, TEXT("SourceMaterial"), EGPD_Input));
		K2->TrySetDefaultValue(*FindPinCI(MakeDmi, TEXT("ElementIndex"), EGPD_Input), TEXT("0"));
		LinkExec(E, MakeDmi);
		TArray<TPair<FString, UTexture2D*>> Textures;
		for (const FString& Param : Lit.Params) Textures.Add({ Param, LitTex });
		Textures.Append(Lit.Extra);
		for (const TPair<FString, UTexture2D*>& X : Textures)
		{
			if (!X.Value) continue;
			UK2Node_CallFunction* SetX = MakeCall(G, UMaterialInstanceDynamic::StaticClass()->FindFunctionByName(TEXT("SetTextureParameterValue")));
			K2->TryCreateConnection(FindPinCI(MakeDmi, TEXT("ReturnValue"), EGPD_Output), FindPinCI(SetX, UEdGraphSchema_K2::PN_Self.ToString(), EGPD_Input));
			K2->TrySetDefaultValue(*FindPinCI(SetX, TEXT("ParameterName"), EGPD_Input), X.Key);
			K2->TrySetDefaultObject(*FindPinCI(SetX, TEXT("Value"), EGPD_Input), X.Value);
			LinkExec(E, SetX);
		}
		if (bModel)
		{
			const bool bFrameOk = EmitModelShader(G, K2, E, TEXT("MuralFrame"), CastOut, *Model);
			UE_LOG(LogRoyalClawsBuild, Display, TEXT("[RoyalClaws] FrameFlag mural %s: frame shader %s"), *AssetName, bFrameOk ? TEXT("wired") : TEXT("NOT wired"));
		}
		if (ModApiClass && FailE)
		{
			UEdGraphPin* SelfPin = nullptr;
			UEdGraphPin* ApiPin = nullptr;
			EmitGetModApi(G, ModApiClass, FailE, SelfPin, ApiPin);
			EmitLog(G, K2, ModApiClass, FailE, ApiPin, SelfPin, FString::Printf(TEXT("[RoyalClaws] %s: portrait shader %s did not load"), *AssetName, *Lit.Path));
		}
		if (!bDmiOk) UE_LOG(LogRoyalClawsBuild, Warning, TEXT("Mural %s: portrait material nodes did not connect"), *AssetName);

		FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(BP);
		FKismetEditorUtilities::CompileBlueprint(BP, EBlueprintCompileOptions::SkipGarbageCollection);
		UObject* CDO = BP->GeneratedClass ? BP->GeneratedClass->GetDefaultObject() : nullptr;
		if (BP->Status == BS_Error || !CDO)
		{
			UE_LOG(LogRoyalClawsBuild, Error, TEXT("Mural %s compiled with errors"), *AssetName);
			return nullptr;
		}
		if (!MuralFillCells(AssetName, CDO, HeightCells)) return nullptr;
		// The bulldoze tool only accepts a grid actor whose isPlayerOwned is true (the native default is false), and
		// PrefabInfo.prefabKey points at the mural's GridActors row.
		UClass* GC = BP->GeneratedClass;
		FBoolProperty* OwnedP = CastField<FBoolProperty>(GC->FindPropertyByName(TEXT("isPlayerOwned")));
		FStructProperty* PrefabP = CastField<FStructProperty>(GC->FindPropertyByName(TEXT("PrefabInfo")));
		FNameProperty* KeyP = PrefabP ? CastField<FNameProperty>(PrefabP->Struct->FindPropertyByName(TEXT("prefabKey"))) : nullptr;
		if (!OwnedP || !KeyP)
		{
			UE_LOG(LogRoyalClawsBuild, Error, TEXT("Mural %s: isPlayerOwned=%d PrefabInfo.prefabKey=%d"), *AssetName, OwnedP != nullptr, KeyP != nullptr);
			return nullptr;
		}
		OwnedP->SetPropertyValue_InContainer(CDO, true);
		KeyP->SetPropertyValue_InContainer(PrefabP->ContainerPtrToValuePtr<void>(CDO), FName(RowKey));
		CDO->MarkPackageDirty();
		UE_LOG(LogRoyalClawsBuild, Display, TEXT("Mural %s built (row %s)"), *AssetName, RowKey);
		if (!SaveAssetPackage(Pkg, BP)) return nullptr;
		return BP;
	}

	// Dev builds (ROYALCLAWS_DEV=1 in the builder's environment) add the island missions' test mode option; release
	// builds leave it out.
	bool RcDevOptions()
	{
		return FPlatformMisc::GetEnvironmentVariable(TEXT("ROYALCLAWS_DEV")) == TEXT("1");
	}

	// A Claw's flags (1.5 island missions), spawned by BP_MapLoad, modelled for a 10,000-unit map square (the spawn
	// transform scales them to the real square). The quest flag, over a mission island: a tall pole in the Claw's colour
	// with two crossed banners carrying the Claw's portrait. The port flag (bPort), over a Claw's port: a pole two
	// thirds as tall with a crossbar and one wide banner hanging from it. At BeginPlay the banners take the murals' lit
	// banner shader (style A); if it does not load they keep the pole colour (style B). Both outcomes are logged.
	// 1.5 update: one thin double-sided banner (no crossed second banner) with a trim in the Claw's colour, a small gold
	// ball on the pole top, and a slow sway (BannerPivot turns a few degrees on a sine of game time, from ReceiveTick).
	// The game exposes no wind direction (WeatherPreset has wind speeds only), so the banner keeps a fixed heading.
	UBlueprint* CreateFlagBP(const FString& AssetName, UMaterialInterface* PoleMat, UTexture2D* Portrait, const FMuralLit& Lit, UClass* ModApiClass, bool bPort = false, UMaterialInterface* GoldMat = nullptr, UMaterialInterface* TargetMat = nullptr,
		const FPropModel* Model = nullptr)
	{
		const FString PkgPath = TEXT("/Game/Mods/RoyalClaws/Flags/") + AssetName;
		UPackage* Pkg = CreatePackage(*PkgPath);
		UBlueprint* BP = FKismetEditorUtilities::CreateBlueprint(AActor::StaticClass(), Pkg, FName(*AssetName), BPTYPE_Normal,
			UBlueprint::StaticClass(), UBlueprintGeneratedClass::StaticClass(), FName("RoyalClawsCommandlet"));
		UStaticMesh* Cyl = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
		UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
		UStaticMesh* Ball = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere"));
		UStaticMesh* Cone = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cone.Cone"));
		if (!BP || !BP->SimpleConstructionScript || !Cyl || !Cube || !Ball || !Cone || !PoleMat || !Portrait)
		{
			UE_LOG(LogRoyalClawsBuild, Error, TEXT("Flag %s: blueprint=%d cylinder=%d cube=%d colour=%d portrait=%d"), *AssetName, BP != nullptr, Cyl != nullptr, Cube != nullptr, PoleMat != nullptr, Portrait != nullptr);
			return nullptr;
		}
		USimpleConstructionScript* SCS = BP->SimpleConstructionScript;
		USCS_Node* RootNode = SCS->CreateNode(USceneComponent::StaticClass(), TEXT("FlagRoot"));
		CastChecked<USceneComponent>(RootNode->ComponentTemplate)->SetMobility(EComponentMobility::Movable);
		SCS->AddNode(RootNode);
		USCS_Node* PivotNode = SCS->CreateNode(USceneComponent::StaticClass(), TEXT("BannerPivot"));
		CastChecked<USceneComponent>(PivotNode->ComponentTemplate)->SetMobility(EComponentMobility::Movable);
		RootNode->AddChildNode(PivotNode);
		auto Part = [&](const TCHAR* Name, UStaticMesh* Mesh, const FVector& Loc, const FRotator& Rot, const FVector& Scale, USCS_Node* Parent = nullptr, UMaterialInterface* Mat = nullptr)
		{
			USCS_Node* N = SCS->CreateNode(UStaticMeshComponent::StaticClass(), Name);
			UStaticMeshComponent* T = CastChecked<UStaticMeshComponent>(N->ComponentTemplate);
			T->SetStaticMesh(Mesh);
			T->SetMobility(EComponentMobility::Movable);
			T->SetRelativeLocation(Loc);
			T->SetRelativeRotation(Rot);
			T->SetRelativeScale3D(Scale);
			T->SetMaterial(0, Mat ? Mat : PoleMat);
			T->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			T->SetCastShadow(false);
			(Parent ? Parent : RootNode)->AddChildNode(N);
		};
		UMaterialInterface* Gold = GoldMat ? GoldMat : PoleMat;
		// Both flags: pole 300 wide, 12,000 tall, a gold ball on top, and one thin banner 5,000 x 3,500 streaming off the
		// pole top from a pivot on the pole (the sway swings it about the pole), trimmed in the Claw's colour.
		// The mission target flag (not bPort) has a red pole and a red arrow round the pole's foot pointing down at the
		// island, standing still. The port flag, over a Claw's port, keeps the Claw's colour throughout.
		UMaterialInterface* PoleColour = (!bPort && TargetMat) ? TargetMat : PoleMat;
		const bool bModel = Model && Model->Mesh;
		if (bModel)
		{
			// frameflag1, Maine: the custom pole (Portraits/SM_RCFlag_Maine.obj: iron pole with brass bands, anvil finial,
			// seven rings on +X from 5,100 to 11,000 and a riveted round base 2,450 across, 12,400 tall with its axis on the
			// origin) replaces the cylinder and the gold ball, in its own textures. The banner hangs on the rings: its
			// pivot moves out to their outer edge (X 600) and down to their upper middle (Z 9,300).
			Part(TEXT("FlagPole"), Model->Mesh, FVector::ZeroVector, FRotator::ZeroRotator, FVector(1.0, 1.0, 1.0), nullptr, PoleColour);
			// frameflag2: Persiana's and Birman's poles carry their own pivot (see the imports).
			CastChecked<USceneComponent>(PivotNode->ComponentTemplate)->SetRelativeLocation(Model->Pivot);
			UE_LOG(LogRoyalClawsBuild, Display, TEXT("[RoyalClaws] FrameFlag flag %s: pole %s (%d triangles), banner pivot %s"),
				*AssetName, *Model->Mesh->GetName(), Model->Mesh->GetNumTriangles(0), *Model->Pivot.ToString());
		}
		else
		{
			Part(TEXT("FlagPole"), Cyl, FVector(0.0, 0.0, 6000.0), FRotator::ZeroRotator, FVector(3.0, 3.0, 120.0), nullptr, PoleColour);
			Part(TEXT("FlagFinial"), Ball, FVector(0.0, 0.0, 12150.0), FRotator::ZeroRotator, FVector(5.0, 5.0, 5.0), nullptr, Gold);
			CastChecked<USceneComponent>(PivotNode->ComponentTemplate)->SetRelativeLocation(FVector(0.0, 0.0, 10050.0));
		}
		Part(TEXT("FlagBannerA"), Cube, FVector(2650.0, 0.0, 0.0), FRotator::ZeroRotator, FVector(50.0, 0.4, 35.0), PivotNode);
		Part(TEXT("FlagTrim"), Cube, FVector(2650.0, 0.0, 0.0), FRotator::ZeroRotator, FVector(52.0, 0.3, 37.0), PivotNode);
		USCS_Node* ArrowNode = nullptr;
		if (!bPort)
		{
			ArrowNode = SCS->CreateNode(USceneComponent::StaticClass(), TEXT("ArrowPivot"));
			CastChecked<USceneComponent>(ArrowNode->ComponentTemplate)->SetMobility(EComponentMobility::Movable);
			CastChecked<USceneComponent>(ArrowNode->ComponentTemplate)->SetRelativeLocation(FVector(0.0, 0.0, 2600.0));
			RootNode->AddChildNode(ArrowNode);
			// Arrowhead: a cone 1,800 wide and 1,600 tall, point down; above it a short thick collar as the shaft.
			Part(TEXT("FlagArrowHead"), Cone, FVector(0.0, 0.0, 0.0), FRotator(180.0, 0.0, 0.0), FVector(18.0, 18.0, 16.0), ArrowNode, PoleColour);
			Part(TEXT("FlagArrowShaft"), Cyl, FVector(0.0, 0.0, 1500.0), FRotator::ZeroRotator, FVector(8.0, 8.0, 14.0), ArrowNode, PoleColour);
		}

		FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(BP);
		FKismetEditorUtilities::CompileBlueprint(BP, EBlueprintCompileOptions::RegenerateSkeletonOnly | EBlueprintCompileOptions::SkipGarbageCollection);
		UEdGraph* G = FBlueprintEditorUtils::FindEventGraph(BP);
		const UEdGraphSchema_K2* K2 = GetDefault<UEdGraphSchema_K2>();
		G->Nodes.Empty();
		UK2Node_Event* BeginPlay = NewObject<UK2Node_Event>(G);
		BeginPlay->EventReference.SetExternalMember(FName("ReceiveBeginPlay"), AActor::StaticClass());
		BeginPlay->bOverrideFunction = true;
		G->AddNode(BeginPlay, false, false);
		BeginPlay->CreateNewGuid();
		BeginPlay->PostPlacedNewNode();
		BeginPlay->AllocateDefaultPins();
		UEdGraphPin* E = FindPinCI(BeginPlay, UEdGraphSchema_K2::PN_Then.ToString(), EGPD_Output);
		UEdGraphPin* SelfPin = nullptr;
		UEdGraphPin* ApiPin = nullptr;
		if (ModApiClass) EmitGetModApi(G, ModApiClass, E, SelfPin, ApiPin);

		UK2Node_CallFunction* MakePath = MakeCall(G, UKismetSystemLibrary::StaticClass()->FindFunctionByName(TEXT("MakeSoftObjectPath")));
		K2->TrySetDefaultValue(*FindPinCI(MakePath, TEXT("PathString"), EGPD_Input), Lit.Path);
		UK2Node_CallFunction* ToSoft = MakeCall(G, UKismetSystemLibrary::StaticClass()->FindFunctionByName(TEXT("Conv_SoftObjPathToSoftObjRef")));
		K2->TryCreateConnection(FindPinCI(MakePath, TEXT("ReturnValue"), EGPD_Output), FindPinCI(ToSoft, TEXT("SoftObjectPath"), EGPD_Input));
		UK2Node_CallFunction* LoadBlk = MakeCall(G, UKismetSystemLibrary::StaticClass()->FindFunctionByName(TEXT("LoadAsset_Blocking")));
		K2->TryCreateConnection(FindPinCI(ToSoft, TEXT("ReturnValue"), EGPD_Output), FindPinCI(LoadBlk, TEXT("Asset"), EGPD_Input));
		LinkExec(E, LoadBlk);
		UK2Node_DynamicCast* CastM = NewObject<UK2Node_DynamicCast>(G);
		CastM->TargetType = UMaterialInterface::StaticClass();
		G->AddNode(CastM, false, false);
		CastM->CreateNewGuid();
		CastM->PostPlacedNewNode();
		CastM->SetPurity(false);
		CastM->AllocateDefaultPins();
		E->MakeLinkTo(FindPinCI(CastM, UEdGraphSchema_K2::PN_Execute.ToString(), EGPD_Input));
		K2->TryCreateConnection(FindPinCI(LoadBlk, TEXT("ReturnValue"), EGPD_Output), FindPinCI(CastM, UEdGraphSchema_K2::PN_ObjectToCast.ToString(), EGPD_Input));
		UEdGraphPin* CastOut = nullptr;
		for (UEdGraphPin* P : CastM->Pins)
		{
			if (P && P->Direction == EGPD_Output && P->PinType.PinCategory == UEdGraphSchema_K2::PC_Object) { CastOut = P; break; }
		}
		UEdGraphPin* FailE = FindPinCI(CastM, UEdGraphSchema_K2::PN_CastFailed.ToString(), EGPD_Output);
		E = FindPinCI(CastM, UEdGraphSchema_K2::PN_CastSucceeded.ToString(), EGPD_Output);
		int32 Wired = 0;
		TArray<const TCHAR*> Panels = { TEXT("FlagBannerA") };
		for (const TCHAR* Panel : Panels)
		{
			UK2Node_VariableGet* PanelVar = NewObject<UK2Node_VariableGet>(G);
			PanelVar->VariableReference.SetSelfMember(FName(Panel));
			G->AddNode(PanelVar, false, false);
			PanelVar->CreateNewGuid();
			PanelVar->PostPlacedNewNode();
			PanelVar->AllocateDefaultPins();
			UK2Node_CallFunction* MakeDmi = MakeCall(G, UPrimitiveComponent::StaticClass()->FindFunctionByName(TEXT("CreateDynamicMaterialInstance")));
			if (K2->TryCreateConnection(FindPinCI(PanelVar, Panel, EGPD_Output), FindPinCI(MakeDmi, UEdGraphSchema_K2::PN_Self.ToString(), EGPD_Input))
				&& CastOut && K2->TryCreateConnection(CastOut, FindPinCI(MakeDmi, TEXT("SourceMaterial"), EGPD_Input))) ++Wired;
			K2->TrySetDefaultValue(*FindPinCI(MakeDmi, TEXT("ElementIndex"), EGPD_Input), TEXT("0"));
			LinkExec(E, MakeDmi);
			TArray<TPair<FString, UTexture2D*>> Textures;
			for (const FString& Param : Lit.Params) Textures.Add({ Param, Portrait });
			Textures.Append(Lit.Extra);
			for (const TPair<FString, UTexture2D*>& X : Textures)
			{
				if (!X.Value) continue;
				UK2Node_CallFunction* SetX = MakeCall(G, UMaterialInstanceDynamic::StaticClass()->FindFunctionByName(TEXT("SetTextureParameterValue")));
				K2->TryCreateConnection(FindPinCI(MakeDmi, TEXT("ReturnValue"), EGPD_Output), FindPinCI(SetX, UEdGraphSchema_K2::PN_Self.ToString(), EGPD_Input));
				K2->TrySetDefaultValue(*FindPinCI(SetX, TEXT("ParameterName"), EGPD_Input), X.Key);
				K2->TrySetDefaultObject(*FindPinCI(SetX, TEXT("Value"), EGPD_Input), X.Value);
				LinkExec(E, SetX);
			}
		}
		if (bModel)
		{
			const bool bPoleOk = EmitModelShader(G, K2, E, TEXT("FlagPole"), CastOut, *Model);
			UE_LOG(LogRoyalClawsBuild, Display, TEXT("[RoyalClaws] FrameFlag flag %s: pole shader %s"), *AssetName, bPoleOk ? TEXT("wired") : TEXT("NOT wired"));
		}
		if (ApiPin)
		{
			EmitLog(G, K2, ModApiClass, E, ApiPin, SelfPin, FString::Printf(TEXT("[RoyalClaws] Mission flag %s raised, style A (portrait banners)"), *AssetName));
			EmitLog(G, K2, ModApiClass, FailE, ApiPin, SelfPin, FString::Printf(TEXT("[RoyalClaws] Mission flag %s raised, style B (banner shader did not load)"), *AssetName));
		}
		UE_LOG(LogRoyalClawsBuild, Display, TEXT("[Mission] flag %s: %d of %d banners wired"), *AssetName, Wired, Panels.Num());

		// Sway: each tick, BannerPivot turns to (pitch 0, yaw A*sin(0.7 t), roll B*sin(0.45 t)), t = game time. The quest
		// banner swings about the pole (yaw 8, roll 2 degrees); the port banner swings from its bar (yaw 3, roll 5).
		{
			UK2Node_Event* Tick = NewObject<UK2Node_Event>(G);
			Tick->EventReference.SetExternalMember(FName("ReceiveTick"), AActor::StaticClass());
			Tick->bOverrideFunction = true;
			G->AddNode(Tick, false, false);
			Tick->CreateNewGuid();
			Tick->PostPlacedNewNode();
			Tick->AllocateDefaultPins();
			UEdGraphPin* TE = FindPinCI(Tick, UEdGraphSchema_K2::PN_Then.ToString(), EGPD_Output);
			UK2Node_CallFunction* Time = MakeCall(G, UGameplayStatics::StaticClass()->FindFunctionByName(TEXT("GetTimeSeconds")));
			UEdGraphPin* TimeOut = FindPinCI(Time, TEXT("ReturnValue"), EGPD_Output);
			auto Wave = [&](double Rate, double Amp) -> UEdGraphPin* {
				UK2Node_CallFunction* Mul = MakeCall(G, UKismetMathLibrary::StaticClass()->FindFunctionByName(TEXT("Multiply_DoubleDouble")));
				K2->TryCreateConnection(TimeOut, FindPinCI(Mul, TEXT("A"), EGPD_Input));
				K2->TrySetDefaultValue(*FindPinCI(Mul, TEXT("B"), EGPD_Input), FString::SanitizeFloat(Rate));
				UK2Node_CallFunction* Sin = MakeCall(G, UKismetMathLibrary::StaticClass()->FindFunctionByName(TEXT("Sin")));
				K2->TryCreateConnection(FindPinCI(Mul, TEXT("ReturnValue"), EGPD_Output), FindPinCI(Sin, TEXT("A"), EGPD_Input));
				UK2Node_CallFunction* Scale = MakeCall(G, UKismetMathLibrary::StaticClass()->FindFunctionByName(TEXT("Multiply_DoubleDouble")));
				K2->TryCreateConnection(FindPinCI(Sin, TEXT("ReturnValue"), EGPD_Output), FindPinCI(Scale, TEXT("A"), EGPD_Input));
				K2->TrySetDefaultValue(*FindPinCI(Scale, TEXT("B"), EGPD_Input), FString::SanitizeFloat(Amp));
				return FindPinCI(Scale, TEXT("ReturnValue"), EGPD_Output);
			};
			UK2Node_CallFunction* MakeRot = MakeCall(G, UKismetMathLibrary::StaticClass()->FindFunctionByName(TEXT("MakeRotator")));
			K2->TryCreateConnection(Wave(0.7, 8.0), FindPinCI(MakeRot, TEXT("Yaw"), EGPD_Input));
			K2->TryCreateConnection(Wave(0.45, 2.0), FindPinCI(MakeRot, TEXT("Roll"), EGPD_Input));
			UK2Node_VariableGet* PivotVar = NewObject<UK2Node_VariableGet>(G);
			PivotVar->VariableReference.SetSelfMember(FName(TEXT("BannerPivot")));
			G->AddNode(PivotVar, false, false);
			PivotVar->CreateNewGuid();
			PivotVar->PostPlacedNewNode();
			PivotVar->AllocateDefaultPins();
			UK2Node_CallFunction* SetRot = MakeCall(G, USceneComponent::StaticClass()->FindFunctionByName(TEXT("K2_SetRelativeRotation")));
			const bool bSway = K2->TryCreateConnection(FindPinCI(PivotVar, TEXT("BannerPivot"), EGPD_Output), FindPinCI(SetRot, UEdGraphSchema_K2::PN_Self.ToString(), EGPD_Input))
				&& K2->TryCreateConnection(FindPinCI(MakeRot, TEXT("ReturnValue"), EGPD_Output), FindPinCI(SetRot, TEXT("NewRotation"), EGPD_Input));
			LinkExec(TE, SetRot);
			UE_LOG(LogRoyalClawsBuild, Display, TEXT("[Mission] flag %s: sway %s, %s"), *AssetName, bSway ? TEXT("wired") : TEXT("NOT wired"),
				bPort ? TEXT("port (no arrow)") : TEXT("target arrow, still"));
		}

		FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(BP);
		FKismetEditorUtilities::CompileBlueprint(BP, EBlueprintCompileOptions::SkipGarbageCollection);
		if (BP->Status == BS_Error || !BP->GeneratedClass)
		{
			UE_LOG(LogRoyalClawsBuild, Error, TEXT("Flag %s compiled with errors"), *AssetName);
			return nullptr;
		}
		if (!SaveAssetPackage(Pkg, BP)) return nullptr;
		return BP;
	}

}

URoyalClawsBuildCommandlet::URoyalClawsBuildCommandlet()
{
	IsClient = false;
	IsEditor = true;
	IsServer = false;
	LogToConsole = true;
}

int32 URoyalClawsBuildCommandlet::Main(const FString& Params)
{
	UE_LOG(LogRoyalClawsBuild, Display, TEXT("=== Starting RoyalClaws v0.1.4 Headless Builder ==="));

	// 1. Locate Suzie-generated UModAPI, AArcoSystems, Boat, NauticalShip, FactionDock, UI_SpatialDockNotification, FDockableShipData & FHudAction
	UClass* ModApiClass = nullptr;
	UClass* ArcoSystemsClass = nullptr;
	UClass* BoatClass = nullptr;
	UClass* NauticalShipClass = nullptr;
	UClass* FactionDockClass = nullptr;
	UClass* SpatialDockNotifClass = nullptr;
	UClass* ArcoWidgetBaseClass = nullptr;
	UClass* NaviUiClass = nullptr;
	UClass* BackboneClass = nullptr;   // optional: localisation, see FLocApi
	UClass* LocManagerClass = nullptr; // optional: localisation, see FLocApi
	for (TObjectIterator<UClass> It; It; ++It)
	{
		const FString CName = It->GetName();
		if (CName == TEXT("ModAPI")) ModApiClass = *It;
		else if (CName == TEXT("ArcoSystems")) ArcoSystemsClass = *It;
		else if (CName == TEXT("Boat") && It->GetPathName().Contains(TEXT("ProjectArco"))) BoatClass = *It;
		else if (CName == TEXT("NauticalShip")) NauticalShipClass = *It;
		else if (CName == TEXT("FactionDock")) FactionDockClass = *It;
		else if (CName == TEXT("UI_SpatialDockNotification")) SpatialDockNotifClass = *It;
		else if (CName == TEXT("ArcoWidgetBase")) ArcoWidgetBaseClass = *It;
		else if (CName == TEXT("NaviUi")) NaviUiClass = *It;
		else if (CName == TEXT("Backbone") && !BackboneClass) BackboneClass = *It;
		else if (CName == TEXT("LocManager") && !LocManagerClass) LocManagerClass = *It;
	}
	UScriptStruct* DockedShipStruct = nullptr;
	UScriptStruct* HudActionStruct = nullptr;
	UScriptStruct* MailStyleNotifStruct = nullptr;
	for (TObjectIterator<UScriptStruct> It; It; ++It)
	{
		if (It->GetName() == TEXT("DockableShipData")) DockedShipStruct = *It;
		else if (It->GetName() == TEXT("HudAction")) HudActionStruct = *It;
		else if (It->GetName() == TEXT("MailStyleNotif")) MailStyleNotifStruct = *It;
	}
	if (!ModApiClass || !ArcoSystemsClass || !BoatClass || !NauticalShipClass || !FactionDockClass || !SpatialDockNotifClass || !ArcoWidgetBaseClass || !NaviUiClass || !DockedShipStruct || !HudActionStruct)
	{
		UE_LOG(LogRoyalClawsBuild, Error,
			TEXT("Missing Suzie types: ModAPI=%p ArcoSystems=%p Boat=%p NauticalShip=%p FactionDock=%p SpatialNotif=%p NaviUi=%p DockShip=%p HudAction=%p"),
			ModApiClass, ArcoSystemsClass, BoatClass, NauticalShipClass, FactionDockClass, SpatialDockNotifClass, NaviUiClass, DockedShipStruct, HudActionStruct);
		return 1;
	}
	UE_LOG(LogRoyalClawsBuild, Display, TEXT("Found ModAPI=%s, Boat=%s, NauticalShip=%s, FactionDock=%s, SpatialNotif=%s"),
		*ModApiClass->GetPathName(), *BoatClass->GetPathName(), *NauticalShipClass->GetPathName(),
		*FactionDockClass->GetPathName(), *SpatialDockNotifClass->GetPathName());

	// Localisation API (optional). A missing class or function is logged and its feature skipped; the build goes on.
	{
		auto Usable = [](UFunction* Fn) { return Fn && Fn->HasAnyFunctionFlags(FUNC_BlueprintCallable | FUNC_BlueprintPure); };
		auto Find = [&Usable](UClass* Cls, const TCHAR* Name) -> UFunction*
		{
			UFunction* Fn = Cls ? Cls->FindFunctionByName(Name) : nullptr;
			if (Fn) UE_LOG(LogRoyalClawsBuild, Display, TEXT("[Loc] %s"), *DescribeFunction(Fn));
			if (!Usable(Fn))
			{
				UE_LOG(LogRoyalClawsBuild, Warning, TEXT("[Loc] %s::%s not found or not Blueprint-callable on the builder; its localisation step is skipped"),
					Cls ? *Cls->GetName() : TEXT("<missing class>"), Name);
				return nullptr;
			}
			return Fn;
		};
		UE_LOG(LogRoyalClawsBuild, Display, TEXT("[Loc] Backbone=%s LocManager=%s"),
			BackboneClass ? *BackboneClass->GetPathName() : TEXT("<missing>"), LocManagerClass ? *LocManagerClass->GetPathName() : TEXT("<missing>"));
		GLocApi.GetLocManager = Find(BackboneClass, TEXT("GetLocManager"));
		if (GLocApi.GetLocManager && (!GLocApi.GetLocManager->HasAnyFunctionFlags(FUNC_Static) || !CastField<FObjectProperty>(GLocApi.GetLocManager->GetReturnProperty())))
		{
			UE_LOG(LogRoyalClawsBuild, Warning, TEXT("[Loc] UBackbone::GetLocManager is not a static function returning an object; localisation lookups are skipped"));
			GLocApi.GetLocManager = nullptr;
		}
		GLocApi.GetActiveLanguage = Find(LocManagerClass, TEXT("GetActiveLanguage"));
		GLocApi.GetWordFromKey = Find(LocManagerClass, TEXT("GetWordFromKey"));
		GLocApi.HasKey = Find(LocManagerClass, TEXT("HasKey"));
		GLocApi.ListLanguageIds = Find(ModApiClass, TEXT("ListLanguageIds"));
		UE_LOG(LogRoyalClawsBuild, Display, TEXT("[Loc] re-add active language=%d, widget text from keys=%d, language list=%d"),
			GLocApi.CanReadActive() ? 1 : 0, GLocApi.CanReadWords() ? 1 : 0, GLocApi.ListLanguageIds ? 1 : 0);
	}

	// AArcoSystems::m_pendingMailNotifs is BlueprintReadOnly on the builder's Suzie stand-in, which makes the
	// Blueprint compiler refuse Array_Add on it. The flag is an editor-time rule only: the cooked graph adds to
	// the array through a plain property reference, which the game runs fine (the 4 Dec build, which had no
	// read-only check, showed the pre-arrival modal in game). Clear it on the stand-in so the notices compile.
	if (FProperty* MailQueueProp = ArcoSystemsClass->FindPropertyByName(TEXT("m_pendingMailNotifs")))
	{
		if (MailQueueProp->HasAnyPropertyFlags(CPF_BlueprintReadOnly))
		{
			MailQueueProp->ClearPropertyFlags(CPF_BlueprintReadOnly);
			UE_LOG(LogRoyalClawsBuild, Display, TEXT("Cleared BlueprintReadOnly on the AArcoSystems::m_pendingMailNotifs stand-in so the mod can queue notices"));
		}
	}

	// Diagnostic only: the tribute screen lists the goods in the native
	// FTaxTradeInformation::supportedResources. Dump how that struct and any class
	// property of its type are exposed so we know whether the mod can edit the list.
	// Logs only; never changes behaviour or fails the build.
	{
		UScriptStruct* TaxTradeInfoStruct = nullptr;
		for (TObjectIterator<UScriptStruct> It; It; ++It)
		{
			if (It->GetName() == TEXT("TaxTradeInformation"))
			{
				TaxTradeInfoStruct = *It;
				break;
			}
		}
		auto DescribeFlags = [](const FProperty* Prop) -> FString
		{
			return FString::Printf(TEXT("BlueprintVisible=%d BlueprintReadOnly=%d Edit=%d"),
				Prop->HasAnyPropertyFlags(CPF_BlueprintVisible) ? 1 : 0,
				Prop->HasAnyPropertyFlags(CPF_BlueprintReadOnly) ? 1 : 0,
				Prop->HasAnyPropertyFlags(CPF_Edit) ? 1 : 0);
		};
		if (!TaxTradeInfoStruct)
		{
			UE_LOG(LogRoyalClawsBuild, Display, TEXT("[TaxTradeInfo] UScriptStruct 'TaxTradeInformation' not found; skipping diagnostic"));
		}
		else
		{
			UE_LOG(LogRoyalClawsBuild, Display, TEXT("[TaxTradeInfo] Found %s"), *TaxTradeInfoStruct->GetPathName());
			for (TFieldIterator<FProperty> PropIt(TaxTradeInfoStruct); PropIt; ++PropIt)
			{
				const FProperty* Prop = *PropIt;
				UE_LOG(LogRoyalClawsBuild, Display, TEXT("[TaxTradeInfo]   member %s : %s (%s)"),
					*Prop->GetName(), *Prop->GetCPPType(), *DescribeFlags(Prop));
			}
			int32 UsageCount = 0;
			for (TObjectIterator<UClass> ClassIt; ClassIt; ++ClassIt)
			{
				for (TFieldIterator<FProperty> PropIt(*ClassIt, EFieldIteratorFlags::ExcludeSuper); PropIt; ++PropIt)
				{
					const FProperty* Prop = *PropIt;
					const FStructProperty* StructProp = CastField<FStructProperty>(Prop);
					if (const FArrayProperty* ArrayProp = CastField<FArrayProperty>(Prop))
					{
						StructProp = CastField<FStructProperty>(ArrayProp->Inner);
					}
					if (StructProp && StructProp->Struct == TaxTradeInfoStruct)
					{
						++UsageCount;
						UE_LOG(LogRoyalClawsBuild, Display, TEXT("[TaxTradeInfo]   used by %s.%s : %s (%s)"),
							*ClassIt->GetName(), *Prop->GetName(), *Prop->GetCPPType(), *DescribeFlags(Prop));
					}
				}
			}
			UE_LOG(LogRoyalClawsBuild, Display, TEXT("[TaxTradeInfo] %d class propert(ies) use this struct"), UsageCount);
		}
	}

	// Diagnostic only (never fails the build): map out island / trade data so we can tell whether the mod can give
	// each trading island to a House and change what it trades. Search the cook log for [TradeScan].
	{
		auto FlagsStr = [](const FProperty* P) -> FString
		{
			return FString::Printf(TEXT("BPVisible=%d ReadOnly=%d Edit=%d"),
				P->HasAnyPropertyFlags(CPF_BlueprintVisible) ? 1 : 0,
				P->HasAnyPropertyFlags(CPF_BlueprintReadOnly) ? 1 : 0,
				P->HasAnyPropertyFlags(CPF_Edit) ? 1 : 0);
		};
		const TArray<FString> Keywords = { TEXT("Island"), TEXT("Trade"), TEXT("Merchant"), TEXT("Faction"), TEXT("Port"), TEXT("Market"), TEXT("Offer"), TEXT("Export"), TEXT("Import") };
		auto Matches = [&Keywords](const FString& Name) -> bool
		{
			for (const FString& K : Keywords) { if (Name.Contains(K, ESearchCase::IgnoreCase)) return true; }
			return false;
		};

		// 1. Every DataTable under /Game: log all names (cheap), and full row layout for trade-looking ones.
		FAssetRegistryModule& ARM = FModuleManager::LoadModuleChecked<FAssetRegistryModule>("AssetRegistry");
		TArray<FAssetData> TableAssets;
		ARM.Get().GetAssetsByClass(UDataTable::StaticClass()->GetClassPathName(), TableAssets, true);
		UE_LOG(LogRoyalClawsBuild, Display, TEXT("[TradeScan] %d DataTable assets in the registry"), TableAssets.Num());
		for (const FAssetData& AD : TableAssets)
		{
			const FString PathStr = AD.GetObjectPathString();
			if (!PathStr.StartsWith(TEXT("/Game/"))) continue;
			UE_LOG(LogRoyalClawsBuild, Display, TEXT("[TradeScan] table %s"), *PathStr);
			if (!Matches(AD.AssetName.ToString())) continue;
			UDataTable* DT = Cast<UDataTable>(AD.GetAsset());
			if (!DT || !DT->GetRowStruct()) continue;
			UE_LOG(LogRoyalClawsBuild, Display, TEXT("[TradeScan]   rows=%d rowStruct=%s"), DT->GetRowMap().Num(), *DT->GetRowStruct()->GetName());
			for (TFieldIterator<FProperty> PropIt(DT->GetRowStruct()); PropIt; ++PropIt)
			{
				UE_LOG(LogRoyalClawsBuild, Display, TEXT("[TradeScan]   col %s : %s"), *PropIt->GetName(), *PropIt->GetCPPType());
			}
			int32 Shown = 0;
			for (const TPair<FName, uint8*>& Row : DT->GetRowMap())
			{
				if (Shown++ >= 5) break;
				UE_LOG(LogRoyalClawsBuild, Display, TEXT("[TradeScan]   row %s"), *Row.Key.ToString());
			}
		}

		// 2. Native structs and classes whose names look trade-related, with their members and Blueprint access.
		int32 TypeCount = 0;
		for (TObjectIterator<UStruct> It; It; ++It)
		{
			UStruct* St = *It;
			if (St->IsA<UFunction>() || !Matches(St->GetName())) continue;
			const FString PkgName = St->GetOutermost()->GetName();
			if (!PkgName.StartsWith(TEXT("/Script/")) || PkgName.StartsWith(TEXT("/Script/Engine")) || PkgName.StartsWith(TEXT("/Script/Core"))
				|| PkgName.StartsWith(TEXT("/Script/UnrealEd")) || PkgName.StartsWith(TEXT("/Script/Slate")) || PkgName.StartsWith(TEXT("/Script/UMG"))) continue;
			if (++TypeCount > 60) { UE_LOG(LogRoyalClawsBuild, Display, TEXT("[TradeScan] type list truncated at 60")); break; }
			UE_LOG(LogRoyalClawsBuild, Display, TEXT("[TradeScan] type %s (%s)"), *St->GetPathName(), St->IsA<UClass>() ? TEXT("class") : TEXT("struct"));
			for (TFieldIterator<FProperty> PropIt(St, EFieldIteratorFlags::ExcludeSuper); PropIt; ++PropIt)
			{
				UE_LOG(LogRoyalClawsBuild, Display, TEXT("[TradeScan]   %s : %s (%s)"), *PropIt->GetName(), *PropIt->GetCPPType(), *FlagsStr(*PropIt));
			}
			if (UClass* Cls = Cast<UClass>(St))
			{
				for (TFieldIterator<UFunction> FnIt(Cls, EFieldIteratorFlags::ExcludeSuper); FnIt; ++FnIt)
				{
					if (FnIt->HasAnyFunctionFlags(FUNC_BlueprintCallable | FUNC_BlueprintPure))
					{
						UE_LOG(LogRoyalClawsBuild, Display, TEXT("[TradeScan]   fn %s()"), *FnIt->GetName());
					}
				}
			}
		}
	}

	const FString InputRoot = TEXT("C:/WW/Input");
	const FString DistDir = InputRoot / TEXT("Dist");
	// Languages the mod localises. Only codes the game already ships: an unknown code makes the game create a new,
	// empty language that can show in its language menu.
	const TArray<FString> LocLangs = { TEXT("de"), TEXT("ja"), TEXT("ko"), TEXT("zh") };
	const FString PortraitsDir = InputRoot / TEXT("Portraits");
	const UEdGraphSchema_K2* Schema = GetDefault<UEdGraphSchema_K2>();

	// 2. Import the 3 2048x2048 PNG portraits in deterministic order (0=Persiana, 1=Birman, 2=Tama)
	FAssetToolsModule& AssetToolsModule = FModuleManager::LoadModuleChecked<FAssetToolsModule>("AssetTools");
	const TArray<FString> PortraitNames = {
		TEXT("T_Portrait_Persiana"),
		TEXT("T_Portrait_Birman"),
		TEXT("T_Portrait_Tama"),
	};
	TArray<UObject*> ImportedTextures;
	for (const FString& PName : PortraitNames)
	{
		UAutomatedAssetImportData* ImportData = NewObject<UAutomatedAssetImportData>();
		ImportData->bReplaceExisting = true;
		ImportData->DestinationPath = TEXT("/Game/Mods/RoyalClaws/Portraits");
		ImportData->Filenames = { PortraitsDir / (PName + TEXT(".png")) };
		TArray<UObject*> Raw = AssetToolsModule.Get().ImportAssetsAutomated(ImportData);
		UTexture2D* FoundTex = nullptr;
		for (UObject* Obj : Raw)
		{
			if (UTexture2D* Tex = Cast<UTexture2D>(Obj))
			{
				if (Tex->GetName() == PName)
				{
					FoundTex = Tex;
					break;
				}
			}
		}
		if (!FoundTex)
		{
			UE_LOG(LogRoyalClawsBuild, Error, TEXT("Failed to import portrait %s"), *PName);
			return 1;
		}
		FoundTex->LODGroup = TEXTUREGROUP_UI;
		FoundTex->SRGB = true;
		FoundTex->PostEditChange();
		if (!SaveAssetPackage(FoundTex->GetOutermost(), FoundTex)) return 1;
		ImportedTextures.Add(FoundTex);
	}

	// 2a. The weasel supplier's portrait (1.5), shown for both supply ships (CommonIcons portrait_SUPPLY_SHIP_EMBARK and
	// portrait_SUPPLY_SHIP_TRADE). Portraits/T_Portrait_Weasel.png is imported as T_Supplier_Weasel: PatchClawPortraits
	// treats any texture named "T_Portrait_*" as a Claw portrait and would swap it for the visiting Claw.
	{
		const FString WeaselTmp = FPaths::ProjectSavedDir() / TEXT("RoyalClawsImport/T_Supplier_Weasel.png");
		IFileManager::Get().Copy(*WeaselTmp, *(PortraitsDir / TEXT("T_Portrait_Weasel.png")), true, true);
		UAutomatedAssetImportData* ImportData = NewObject<UAutomatedAssetImportData>();
		ImportData->bReplaceExisting = true;
		ImportData->DestinationPath = TEXT("/Game/Mods/RoyalClaws/Portraits");
		ImportData->Filenames = { WeaselTmp };
		UTexture2D* WeaselTex = nullptr;
		for (UObject* Obj : AssetToolsModule.Get().ImportAssetsAutomated(ImportData))
		{
			if (UTexture2D* Tex = Cast<UTexture2D>(Obj)) { if (Tex->GetName() == TEXT("T_Supplier_Weasel")) { WeaselTex = Tex; break; } }
		}
		if (!WeaselTex)
		{
			UE_LOG(LogRoyalClawsBuild, Error, TEXT("Failed to import the weasel supplier portrait"));
			return 1;
		}
		WeaselTex->LODGroup = TEXTUREGROUP_UI;
		WeaselTex->SRGB = true;
		WeaselTex->PostEditChange();
		if (!SaveAssetPackage(WeaselTex->GetOutermost(), WeaselTex)) return 1;
		ImportedTextures.Add(WeaselTex);
		UE_LOG(LogRoyalClawsBuild, Display, TEXT("[Weasel] supplier portrait imported as T_Supplier_Weasel"));
	}

	// 2a2. The Claw drinks' icons (tavern step 1): Portraits/T_Drink_<Name>.png into /Game/Mods/RoyalClaws/Drinks. The
	// ResourceLookup rows rc_mainerbeer, rc_persianawine and rc_admiraltygin (startup.txt) point at them.
	// Step 5: the taverns' build-menu icons (Portraits/T_RCTavernIcon_<Claw>.png, renders of their models) come in the same way.
	for (const TCHAR* DrinkIcon : { TEXT("T_Drink_MainerBeer"), TEXT("T_Drink_PersianaWine"), TEXT("T_Drink_AdmiraltyGin"),
		TEXT("T_RCTavernIcon_Maine"), TEXT("T_RCTavernIcon_Persiana"), TEXT("T_RCTavernIcon_Birman") })
	{
		UAutomatedAssetImportData* ImportData = NewObject<UAutomatedAssetImportData>();
		ImportData->bReplaceExisting = true;
		ImportData->DestinationPath = TEXT("/Game/Mods/RoyalClaws/Drinks");
		ImportData->Filenames = { PortraitsDir / (FString(DrinkIcon) + TEXT(".png")) };
		UTexture2D* DrinkTex = nullptr;
		for (UObject* Obj : AssetToolsModule.Get().ImportAssetsAutomated(ImportData))
		{
			if (UTexture2D* Tex = Cast<UTexture2D>(Obj)) { if (Tex->GetName() == DrinkIcon) { DrinkTex = Tex; break; } }
		}
		if (!DrinkTex)
		{
			UE_LOG(LogRoyalClawsBuild, Error, TEXT("Failed to import the drink icon %s"), DrinkIcon);
			return 1;
		}
		DrinkTex->LODGroup = TEXTUREGROUP_UI;
		DrinkTex->SRGB = true;
		DrinkTex->PostEditChange();
		if (!SaveAssetPackage(DrinkTex->GetOutermost(), DrinkTex)) return 1;
		UE_LOG(LogRoyalClawsBuild, Display, TEXT("[Drinks] icon imported: %s"), *DrinkTex->GetPathName());
	}

	// 2b. Import the 3 Claw mission voiceover WAVs into /Game/Mods/RoyalClaws/Audio/
	const FString AudioDir = InputRoot / TEXT("Audio");
	TArray<FString> AudioNames = {
		TEXT("VO_Persiana_Mission"),
		TEXT("VO_Birman_Mission"),
		TEXT("VO_Tama_Mission"),
		TEXT("VO_Persiana_Q1"), TEXT("VO_Persiana_Q2"), TEXT("VO_Persiana_Q3"), TEXT("VO_Persiana_Q4"), TEXT("VO_Persiana_Q5"),
		TEXT("VO_Birman_Q1"),   TEXT("VO_Birman_Q2"),   TEXT("VO_Birman_Q3"),   TEXT("VO_Birman_Q4"),   TEXT("VO_Birman_Q5"),
		TEXT("VO_Tama_Q1"),     TEXT("VO_Tama_Q2"),     TEXT("VO_Tama_Q3"),     TEXT("VO_Tama_Q4"),     TEXT("VO_Tama_Q5"),
		// One line per live fixed quest slot (FIXED_QUEST_SLOTS in generate_mod_data.py), speaking that slot's letter body.
		TEXT("VO_Persiana_Slot1"), TEXT("VO_Persiana_Slot2"), TEXT("VO_Birman_Slot3"), TEXT("VO_Birman_Slot4"), TEXT("VO_Tama_Slot5"),
	};
	// Per-language voice-over: vo_<code>.txt (MailManLetters voiceover writes) is shipped only for languages with
	// recordings, and vo_en.txt puts the English lines back. ApplyLanguage in BP_MapLoad runs the one matching the
	// active language at save load. Every recording a vo_<code>.txt names is imported here.
	TArray<FString> VoLangs;
	TMap<FString, TArray<FTsvCommand>> VoCmdsByLang;
	TArray<FTsvCommand> VoEnCmds;
	{
		const FString VoEnFile = DistDir / TEXT("vo_en.txt");
		if (FPaths::FileExists(VoEnFile) && !ParseTsvFile(VoEnFile, VoEnCmds)) return 1;
		// English recordings that only vo_en.txt names (the 1.5 mission letters) are imported too.
		for (const FTsvCommand& Cmd : VoEnCmds)
		{
			FString PkgPath, ObjName;
			if (Cmd.Op == TEXT("WRITE") && Cmd.Value.Split(TEXT("."), &PkgPath, &ObjName, ESearchCase::CaseSensitive, ESearchDir::FromEnd)
				&& PkgPath == TEXT("/Game/Mods/RoyalClaws/Audio/") + ObjName)
			{
				AudioNames.AddUnique(ObjName);
			}
		}
		UE_LOG(LogRoyalClawsBuild, Display, TEXT("[Loc] English voice-over: %d letter rows, %d recordings to import so far"), VoEnCmds.Num(), AudioNames.Num());
		for (const FString& Lang : LocLangs)
		{
			const FString VoFile = DistDir / FString::Printf(TEXT("vo_%s.txt"), *Lang);
			if (!FPaths::FileExists(VoFile)) continue;
			TArray<FTsvCommand>& Cmds = VoCmdsByLang.Add(Lang);
			if (!ParseTsvFile(VoFile, Cmds)) return 1;
			for (const FTsvCommand& Cmd : Cmds)
			{
				FString PkgPath, ObjName;
				if (Cmd.Op != TEXT("WRITE") || !Cmd.Value.Split(TEXT("."), &PkgPath, &ObjName, ESearchCase::CaseSensitive, ESearchDir::FromEnd)
					|| PkgPath != TEXT("/Game/Mods/RoyalClaws/Audio/") + ObjName)
				{
					UE_LOG(LogRoyalClawsBuild, Error, TEXT("%s: unexpected line %s %s %s"), *VoFile, *Cmd.Op, *Cmd.Target, *Cmd.Value);
					return 1;
				}
				AudioNames.AddUnique(ObjName);
			}
			VoLangs.Add(Lang);
			UE_LOG(LogRoyalClawsBuild, Display, TEXT("[Loc] Voice-over for %s: %d letter rows"), *Lang, Cmds.Num());
		}
	}
	TArray<UObject*> ImportedAudio;
	for (const FString& AName : AudioNames)
	{
		UAutomatedAssetImportData* ImportData = NewObject<UAutomatedAssetImportData>();
		ImportData->bReplaceExisting = true;
		ImportData->DestinationPath = TEXT("/Game/Mods/RoyalClaws/Audio");
		ImportData->Filenames = { AudioDir / (AName + TEXT(".wav")) };
		TArray<UObject*> Raw = AssetToolsModule.Get().ImportAssetsAutomated(ImportData);
		USoundWave* FoundWave = nullptr;
		for (UObject* Obj : Raw)
		{
			if (USoundWave* Sw = Cast<USoundWave>(Obj))
			{
				if (Sw->GetName() == AName)
				{
					FoundWave = Sw;
					break;
				}
			}
		}
		if (!FoundWave)
		{
			UE_LOG(LogRoyalClawsBuild, Error, TEXT("Failed to import audio %s"), *AName);
			return 1;
		}
		FoundWave->PostEditChange();
		if (!SaveAssetPackage(FoundWave->GetOutermost(), FoundWave)) return 1;
		ImportedAudio.Add(FoundWave);
	}

	// 2c. Wall murals: one per Claw in the Decor menu, on the native GridActor (GridActors rows rc_mural_*).
	TArray<UObject*> MuralAssets;
	// The placeholder tavern (tavern step 3), imported in 2c2 and shown by BP_MapLoad's RcTavernPass: its mesh (null if
	// the OBJ import failed, then the engine cube stands in), its colour texture, the murals' neutral lit maps, and the
	// mesh's bounding box as imported.
	UStaticMesh* TavernMesh = nullptr;
	UTexture2D* TavernTex = nullptr;
	TArray<TPair<FString, UTexture2D*>> TavernMaps;
	FBox TavernBox(ForceInit);
	// Maine's Alehouse's own model (tavern12); null if it did not import, and then rc_tavern shows the placeholder.
	UStaticMesh* TavernMeshMaine = nullptr;
	UTexture2D* TavernTexMaine = nullptr;
	TArray<TPair<FString, UTexture2D*>> TavernMapsMaine;
	FBox TavernBoxMaine(ForceInit);
	// tavern16: Persiana's Wine Salon and the Admiral's Gin House have their own models too, converted the same way.
	UStaticMesh* TavernMeshPersiana = nullptr;
	UTexture2D* TavernTexPersiana = nullptr;
	TArray<TPair<FString, UTexture2D*>> TavernMapsPersiana;
	FBox TavernBoxPersiana(ForceInit);
	UStaticMesh* TavernMeshBirman = nullptr;
	UTexture2D* TavernTexBirman = nullptr;
	TArray<TPair<FString, UTexture2D*>> TavernMapsBirman;
	FBox TavernBoxBirman(ForceInit);
	// shipprobe1: Lady Persiana's own tax ship (the tea clipper, Portraits/SM_RCShip_Persiana.obj from
	// scripts/convert_model.py --prefix RCShip --width 1000 --yaw 180 --mirror-y, split into a hull group and a sails
	// group so the two can be tinted apart later). Bow on +X, keel at z = 0, main deck about 139 cm up. Shown by BP_MapLoad's
	// RcShipPass in place of the vanilla ship while Persiana is the displayed Claw; null if the import failed.
	UStaticMesh* ShipMeshPersiana = nullptr;
	UTexture2D* ShipTexPersiana = nullptr;
	TArray<TPair<FString, UTexture2D*>> ShipMapsPersiana;
	FBox ShipBoxPersiana(ForceInit);
	constexpr double ShipDeckZPersiana = 138.9;
	// ships3 (Aden 23 Dec): Admiral Birman's two-decker and Baron Maine's armed merchantman, made and converted the same
	// way (scripts/convert_model.py --prefix RCShip --width 1000 --yaw 180 --mirror-y, maps at 1K, then split into
	// hull and sails). Bow on +X, keel at z = 0; main deck amidships about 143 cm (Birman) and 174 cm (Maine) up (rebuilt closed-port models).
	UStaticMesh* ShipMeshBirman = nullptr;
	UTexture2D* ShipTexBirman = nullptr;
	TArray<TPair<FString, UTexture2D*>> ShipMapsBirman;
	FBox ShipBoxBirman(ForceInit);
	constexpr double ShipDeckZBirman = 143.0;
	UStaticMesh* ShipMeshMaine = nullptr;
	UTexture2D* ShipTexMaine = nullptr;
	TArray<TPair<FString, UTexture2D*>> ShipMapsMaine;
	FBox ShipBoxMaine(ForceInit);
	constexpr double ShipDeckZMaine = 174.0;
	// tavern18 (Aden 19 Dec): each tavern has a themed variant (SM_RCTavernV2_<Claw>, Maine, Persiana, Birman in that order),
	// and every tavern stands on the same stone base (SM_RCTavernBase, scripts/make_tavern_base.py).
	UStaticMesh* TavernMeshV2[3] = { nullptr, nullptr, nullptr };
	UTexture2D* TavernTexV2[3] = { nullptr, nullptr, nullptr };
	TArray<TPair<FString, UTexture2D*>> TavernMapsV2[3];
	FBox TavernBoxV2[3] = { FBox(ForceInit), FBox(ForceInit), FBox(ForceInit) };
	UStaticMesh* TavernMeshBase = nullptr;
	UTexture2D* TavernTexBase = nullptr;
	TArray<TPair<FString, UTexture2D*>> TavernMapsBase;
	FBox TavernBoxBase(ForceInit);
	// tavern13: a one-triangle mesh, 1 cm across and 20 cm under the floor, for the Alehouse's "merged" component. The game
	// draws every building's merged mesh through its own instance renderer, not the actor, so the eatery's dome showed
	// through the tavern model (FOOTPRINT.md); with this mesh there it draws nothing visible.
	UStaticMesh* TavernMeshHidden = nullptr;
	UClass* MuralClasses[3] = { nullptr, nullptr, nullptr };
	UClass* PosterClasses[3] = { nullptr, nullptr, nullptr };
	// Each Claw's tavern class (step 5), indexed like the murals (Persiana, Birman, Maine): a tavern adds 1 Regard.
	UClass* TavernClasses[3] = { nullptr, nullptr, nullptr };
	// Claw flags (1.5 island missions): one class per Claw (Persiana, Birman, Maine), indexed like the murals.
	UClass* FlagClasses[3] = { nullptr, nullptr, nullptr };
	UClass* PortFlagClasses[3] = { nullptr, nullptr, nullptr };
	{
		UClass* GridActorCls = FindObject<UClass>(nullptr, TEXT("/Script/ProjectArco.GridActor"));
		if (!GridActorCls)
		{
			UE_LOG(LogRoyalClawsBuild, Error, TEXT("Murals: /Script/ProjectArco.GridActor not found"));
			return 1;
		}
		auto ImportMuralTexture = [&](const TCHAR* Name, bool bColour, TextureCompressionSettings Comp) -> UTexture2D*
		{
			UAutomatedAssetImportData* ImportData = NewObject<UAutomatedAssetImportData>();
			ImportData->bReplaceExisting = true;
			ImportData->DestinationPath = TEXT("/Game/Mods/RoyalClaws/Murals");
			ImportData->Filenames = { PortraitsDir / (FString(Name) + TEXT(".png")) };
			UTexture2D* T = nullptr;
			for (UObject* Obj : AssetToolsModule.Get().ImportAssetsAutomated(ImportData))
			{
				UTexture2D* Tex = Cast<UTexture2D>(Obj);
				if (Tex && Tex->GetName() == Name) { T = Tex; break; }
			}
			if (!T)
			{
				UE_LOG(LogRoyalClawsBuild, Error, TEXT("Murals: failed to import %s"), Name);
				return nullptr;
			}
			if (bColour)
			{
				T->LODGroup = TEXTUREGROUP_UI;
				T->SRGB = true;
			}
			else
			{
				// Neutral maps are linear: a flat normal (128,128,255), white AO, and metallic 0 / smoothness 0.2 (matte paint).
				T->CompressionSettings = Comp;
				T->SRGB = false;
				T->LODGroup = TEXTUREGROUP_World;
				T->NeverStream = true;
			}
			T->PostEditChange();
			if (!SaveAssetPackage(T->GetOutermost(), T)) return nullptr;
			MuralAssets.Add(T);
			return T;
		};
		// Persiana's mural uses its own darker painting, so the dossier and medallion portraits stay unchanged.
		UTexture2D* PersianaMuralTex = ImportMuralTexture(TEXT("T_Portrait_Persiana_Mural"), true, TC_Default);
		UTexture2D* FlatNormalTex = ImportMuralTexture(TEXT("T_Mural_FlatNormal"), false, TC_Normalmap);
		UTexture2D* WhiteAOTex = ImportMuralTexture(TEXT("T_Mural_WhiteAO"), false, TC_Default);
		UTexture2D* MatteMSTex = ImportMuralTexture(TEXT("T_Mural_MatteMS"), false, TC_Default);
		// Poster murals: 2 wide x 3 high parodies of famous posters, one per Claw.
		UTexture2D* PosterTex[3] = {
			ImportMuralTexture(TEXT("T_Poster_Persiana"), true, TC_Default),
			ImportMuralTexture(TEXT("T_Poster_Birman"), true, TC_Default),
			ImportMuralTexture(TEXT("T_Poster_Tama"), true, TC_Default),
		};
		if (!PersianaMuralTex || !FlatNormalTex || !WhiteAOTex || !MatteMSTex || !PosterTex[0] || !PosterTex[1] || !PosterTex[2]) return 1;
		const FMuralLit Lit = {
			TEXT("/Game/ThirdParty/MedievalKingdom/Materials/Master_Materials/M_BaseShader.M_BaseShader"),
			{ TEXT("Diffuse/Alpha") },
			{ { TEXT("Normal"), FlatNormalTex }, { TEXT("Ambient_Occlusion"), WhiteAOTex }, { TEXT("MetallicSmoothness"), MatteMSTex } },
		};

		// 2c2. The tavern models: the placeholder (tavern step 3, Portraits/SM_RCTavern_Placeholder.obj and its colour
		// texture from scripts/make_tavern_placeholder.py) for every tavern, and Maine's own model (tavern12,
		// Portraits/SM_RCTavern_Maine.obj and its T_RCTavern_Maine_D/_N/_MS maps from scripts/convert_model.py) for
		// Maine's Alehouse (rc_tavern). Nothing here fails the build: a failed mesh import leaves that model's mesh null,
		// and RcTavernPass falls back to the placeholder (then the engine cube). The mesh's own material slots get the
		// engine default material (an OBJ import may make materials of its own); the lit banner shader goes on at runtime,
		// as on the murals, with the model's maps in place of the murals' neutral ones where it has them.
		auto ImportTavernModel = [&](const TCHAR* MeshName, const TCHAR* ColourName, const TCHAR* NormalName, const TCHAR* MSName,
			UStaticMesh*& OutMesh, UTexture2D*& OutTex, TArray<TPair<FString, UTexture2D*>>& OutMaps, FBox& OutBox)
		{
			auto ImportTex = [&](const TCHAR* TexName, bool bTexColour, TextureCompressionSettings TexComp) -> UTexture2D*
			{
				UAutomatedAssetImportData* TexData = NewObject<UAutomatedAssetImportData>();
				TexData->bReplaceExisting = true;
				TexData->DestinationPath = TEXT("/Game/Mods/RoyalClaws/Tavern");
				TexData->Filenames = { PortraitsDir / (FString(TexName) + TEXT(".png")) };
				UTexture2D* ImportedTex = nullptr;
				for (UObject* Obj : AssetToolsModule.Get().ImportAssetsAutomated(TexData))
				{
					UTexture2D* Tex = Cast<UTexture2D>(Obj);
					if (Tex && Tex->GetName() == TexName) { ImportedTex = Tex; break; }
				}
				if (ImportedTex)
				{
					ImportedTex->LODGroup = TEXTUREGROUP_World;
					ImportedTex->SRGB = bTexColour;
					if (!bTexColour) ImportedTex->CompressionSettings = TexComp;
					ImportedTex->PostEditChange();
					if (SaveAssetPackage(ImportedTex->GetOutermost(), ImportedTex)) MuralAssets.Add(ImportedTex);
					else ImportedTex = nullptr;
				}
				UE_LOG(LogRoyalClawsBuild, Display, TEXT("[Tavern] texture %s: %s"), TexName, ImportedTex ? TEXT("imported") : TEXT("FAILED"));
				return ImportedTex;
			};
			OutTex = ImportTex(ColourName, true, TC_Default);
			OutMaps = Lit.Extra;
			auto SwapMap = [&](const TCHAR* Param, UTexture2D* SwapTex) {
				if (!SwapTex) return;
				for (TPair<FString, UTexture2D*>& MapEntry : OutMaps) { if (MapEntry.Key == Param) MapEntry.Value = SwapTex; }
			};
			if (NormalName) SwapMap(TEXT("Normal"), ImportTex(NormalName, false, TC_Normalmap));
			if (MSName) SwapMap(TEXT("MetallicSmoothness"), ImportTex(MSName, false, TC_Default));

			UAutomatedAssetImportData* MeshData = NewObject<UAutomatedAssetImportData>();
			MeshData->bReplaceExisting = true;
			MeshData->DestinationPath = TEXT("/Game/Mods/RoyalClaws/Tavern");
			MeshData->Filenames = { PortraitsDir / (FString(MeshName) + TEXT(".obj")) };
			for (UObject* Obj : AssetToolsModule.Get().ImportAssetsAutomated(MeshData))
			{
				if (!Obj) continue;
				UE_LOG(LogRoyalClawsBuild, Display, TEXT("[Tavern] OBJ import made %s (%s)"), *Obj->GetPathName(), *Obj->GetClass()->GetName());
				if (UStaticMesh* NewMesh = Cast<UStaticMesh>(Obj)) { if (!OutMesh) OutMesh = NewMesh; }
			}
			if (!OutMesh)
			{
				for (TObjectIterator<UStaticMesh> It; It; ++It)
				{
					if (It->GetPathName().StartsWith(TEXT("/Game/Mods/RoyalClaws/Tavern/")) && It->GetName().Contains(MeshName)) { OutMesh = *It; break; }
				}
			}
			if (OutMesh)
			{
				for (FStaticMaterial& Slot : OutMesh->GetStaticMaterials()) Slot.MaterialInterface = UMaterial::GetDefaultMaterial(MD_Surface);
				// No Nanite: the game's own building meshes are plain meshes, and the Mac renderer is the one that matters.
				if (FStructProperty* NaniteP = CastField<FStructProperty>(UStaticMesh::StaticClass()->FindPropertyByName(TEXT("NaniteSettings"))))
				{
					if (FBoolProperty* EnabledP = CastField<FBoolProperty>(NaniteP->Struct->FindPropertyByName(TEXT("bEnabled"))))
						EnabledP->SetPropertyValue_InContainer(NaniteP->ContainerPtrToValuePtr<void>(OutMesh), false);
				}
				// Distance versions (Aden 20 Dec): LOD0 is the full model, LOD1 half the triangles from about a third of the
				// screen's height, LOD2 15% from about an eighth, so a zoomed-out colony draws the taverns cheaply.
				if (FCString::Strstr(MeshName, TEXT("Placeholder")) == nullptr)
				{
					OutMesh->bAutoComputeLODScreenSize = false;
					OutMesh->SetNumSourceModels(3);
					const float LodPercent[3] = { 1.0f, 0.5f, 0.15f };
					const float LodScreen[3] = { 1.0f, 0.35f, 0.12f };
					for (int32 Lod = 0; Lod < 3; ++Lod)
					{
						FStaticMeshSourceModel& SrcModel = OutMesh->GetSourceModel(Lod);
						SrcModel.ReductionSettings.PercentTriangles = LodPercent[Lod];
						SrcModel.ReductionSettings.PercentVertices = LodPercent[Lod];
						SrcModel.ScreenSize.Default = LodScreen[Lod];
						if (Lod > 0) SrcModel.BuildSettings = OutMesh->GetSourceModel(0).BuildSettings;
					}
				}
				OutMesh->PostEditChange();
				OutBox = OutMesh->GetBoundingBox();
				if (SaveAssetPackage(OutMesh->GetOutermost(), OutMesh)) MuralAssets.Add(OutMesh);
				else OutMesh = nullptr;
			}
			if (OutMesh)
			{
				UE_LOG(LogRoyalClawsBuild, Display, TEXT("[Tavern] mesh %s: %d material slot(s), %d triangles, bounds min %s max %s"), *OutMesh->GetPathName(),
					OutMesh->GetStaticMaterials().Num(), OutMesh->GetNumTriangles(0),
					*OutBox.Min.ToString(), *OutBox.Max.ToString());
				FString LodLine;
				for (int32 Lod = 0; Lod < OutMesh->GetNumLODs(); ++Lod) LodLine += FString::Printf(TEXT(" LOD%d=%d"), Lod, OutMesh->GetNumTriangles(Lod));
				UE_LOG(LogRoyalClawsBuild, Display, TEXT("[Tavern] %s LODs:%s"), MeshName, *LodLine);
			}
			else
			{
				UE_LOG(LogRoyalClawsBuild, Warning, TEXT("[Tavern] %s did not import"), MeshName);
			}
		};
		ImportTavernModel(TEXT("SM_RCTavern_Placeholder"), TEXT("T_RCTavern_Placeholder"), nullptr, nullptr, TavernMesh, TavernTex, TavernMaps, TavernBox);
		ImportTavernModel(TEXT("SM_RCTavern_Maine"), TEXT("T_RCTavern_Maine_D"), TEXT("T_RCTavern_Maine_N"), TEXT("T_RCTavern_Maine_MS"),
			TavernMeshMaine, TavernTexMaine, TavernMapsMaine, TavernBoxMaine);
		ImportTavernModel(TEXT("SM_RCTavern_Persiana"), TEXT("T_RCTavern_Persiana_D"), TEXT("T_RCTavern_Persiana_N"), TEXT("T_RCTavern_Persiana_MS"),
			TavernMeshPersiana, TavernTexPersiana, TavernMapsPersiana, TavernBoxPersiana);
		ImportTavernModel(TEXT("SM_RCTavern_Birman"), TEXT("T_RCTavern_Birman_D"), TEXT("T_RCTavern_Birman_N"), TEXT("T_RCTavern_Birman_MS"),
			TavernMeshBirman, TavernTexBirman, TavernMapsBirman, TavernBoxBirman);
		ImportTavernModel(TEXT("SM_RCShip_Persiana"), TEXT("T_RCShip_Persiana_D"), TEXT("T_RCShip_Persiana_N"), TEXT("T_RCShip_Persiana_MS"),
			ShipMeshPersiana, ShipTexPersiana, ShipMapsPersiana, ShipBoxPersiana);
		UE_LOG(LogRoyalClawsBuild, Display, TEXT("[Ship] Persiana clipper model: %s, bounds min %s max %s"), ShipMeshPersiana ? TEXT("imported") : TEXT("FAILED"),
			*ShipBoxPersiana.Min.ToString(), *ShipBoxPersiana.Max.ToString());
		ImportTavernModel(TEXT("SM_RCShip_Birman"), TEXT("T_RCShip_Birman_D"), TEXT("T_RCShip_Birman_N"), TEXT("T_RCShip_Birman_MS"),
			ShipMeshBirman, ShipTexBirman, ShipMapsBirman, ShipBoxBirman);
		UE_LOG(LogRoyalClawsBuild, Display, TEXT("[Ship] Birman two-decker model: %s, bounds min %s max %s"), ShipMeshBirman ? TEXT("imported") : TEXT("FAILED"),
			*ShipBoxBirman.Min.ToString(), *ShipBoxBirman.Max.ToString());
		ImportTavernModel(TEXT("SM_RCShip_Maine"), TEXT("T_RCShip_Maine_D"), TEXT("T_RCShip_Maine_N"), TEXT("T_RCShip_Maine_MS"),
			ShipMeshMaine, ShipTexMaine, ShipMapsMaine, ShipBoxMaine);
		UE_LOG(LogRoyalClawsBuild, Display, TEXT("[Ship] Maine merchantman model: %s, bounds min %s max %s"), ShipMeshMaine ? TEXT("imported") : TEXT("FAILED"),
			*ShipBoxMaine.Min.ToString(), *ShipBoxMaine.Max.ToString());
		// The themed models' assets. tavern18 did not load with them because its pak went past 100 MiB (every pak that
		// loaded was under it), so keep the pak under that. Off since tavern20 (one angular look per Claw, no variants);
		// turn on with NumTavernBps 6 and generate_mod_data.py's TAVERN_VARIANTS.
		constexpr bool bTavernV2Assets = false;
		if constexpr (bTavernV2Assets)
		{
			const TCHAR* V2Who[3] = { TEXT("Maine"), TEXT("Persiana"), TEXT("Birman") };
			for (int32 Vi = 0; Vi < 3; ++Vi)
			{
				ImportTavernModel(*FString::Printf(TEXT("SM_RCTavernV2_%s"), V2Who[Vi]), *FString::Printf(TEXT("T_RCTavernV2_%s_D"), V2Who[Vi]),
					*FString::Printf(TEXT("T_RCTavernV2_%s_N"), V2Who[Vi]), *FString::Printf(TEXT("T_RCTavernV2_%s_MS"), V2Who[Vi]),
					TavernMeshV2[Vi], TavernTexV2[Vi], TavernMapsV2[Vi], TavernBoxV2[Vi]);
			}
		}
		// tavern19 (Aden 19 Dec): no stone base. tavern25 (Aden 20 Dec): a thin dark flagstone floor over the whole plot instead,
		// to match the game's late-stage stone path (scripts/make_tavern_base.py, 1.5 cm high).
		ImportTavernModel(TEXT("SM_RCTavernBase"), TEXT("T_RCTavernBase_D"), nullptr, nullptr, TavernMeshBase, TavernTexBase, TavernMapsBase, TavernBoxBase);
		[&]()
		{
			const FString HiddenDir = FPaths::ProjectSavedDir() / TEXT("RoyalClawsHidden");
			const FString HiddenObj = HiddenDir / TEXT("SM_RCTavern_Hidden.obj");
			IFileManager::Get().MakeDirectory(*HiddenDir, true);
			FFileHelper::SaveStringToFile(TEXT("o RCTavernHidden\nv 0 0 -20\nv 1 0 -20\nv 0 1 -20\nvt 0 0\nvt 1 0\nvt 0 1\nvn 0 0 1\nf 1/1/1 2/2/1 3/3/1\n"), *HiddenObj);
			UAutomatedAssetImportData* HData = NewObject<UAutomatedAssetImportData>();
			HData->bReplaceExisting = true;
			HData->DestinationPath = TEXT("/Game/Mods/RoyalClaws/Tavern");
			HData->Filenames = { HiddenObj };
			for (UObject* Obj : AssetToolsModule.Get().ImportAssetsAutomated(HData))
			{
				if (UStaticMesh* M = Cast<UStaticMesh>(Obj)) { if (!TavernMeshHidden) TavernMeshHidden = M; }
			}
			if (!TavernMeshHidden)
			{
				for (TObjectIterator<UStaticMesh> It; It; ++It)
				{
					if (It->GetPathName().StartsWith(TEXT("/Game/Mods/RoyalClaws/Tavern/")) && It->GetName().Contains(TEXT("SM_RCTavern_Hidden"))) { TavernMeshHidden = *It; break; }
				}
			}
			if (TavernMeshHidden)
			{
				for (FStaticMaterial& Slot : TavernMeshHidden->GetStaticMaterials()) Slot.MaterialInterface = UMaterial::GetDefaultMaterial(MD_Surface);
				TavernMeshHidden->PostEditChange();
				if (SaveAssetPackage(TavernMeshHidden->GetOutermost(), TavernMeshHidden)) MuralAssets.Add(TavernMeshHidden);
				else TavernMeshHidden = nullptr;
			}
			UE_LOG(LogRoyalClawsBuild, Display, TEXT("[Tavern] hidden mesh for merged: %s"), TavernMeshHidden ? *TavernMeshHidden->GetPathName() : TEXT("FAILED"));
		}();
		// frameflag1: Maine's mural frame and flag pole (scripts/convert_model.py --prefix RCMuralFrame / RCFlag).
		// frameflag2 adds Persiana's and Birman's, indexed as the flags are (0 Persiana, 1 Birman, 2 Maine). A failed
		// import leaves the mesh null and that prop keeps its basic shapes.
		//   Persiana: carved birch frame with plum velvet, recess about 33 x 40 cm centred 54 cm up with a quilted panel
		//     1 cm either side of the mid-plane, so a 31 cm panel 3 cm thick; white and gold pole, crescent finial, rings
		//     5,000 to 11,000 on +X with their outer edge near 480.
		//   Birman: navy iron frame with brass bolts, recess about 44 x 56 cm centred 54 cm up, flat panel at the mid-plane,
		//     so a 43 cm panel; navy iron pole, compass finial, close-set rings 2,600 to 10,000 with their outer edge near 760.
		//   The pivot sits as far above the ring run's middle as Maine's does (1,250).
		FPropModel FrameModels[3], FlagModels[3];
		FrameModels[0].PanelSide = 31.0; FrameModels[0].PanelThick = 3.0; FrameModels[0].PanelZ = 54.0;
		FrameModels[1].PanelSide = 43.0; FrameModels[1].PanelZ = 54.0;
		FlagModels[0].Pivot = FVector(480.0, 0.0, 9300.0);
		FlagModels[1].Pivot = FVector(760.0, 0.0, 7600.0);
		for (int32 m = 0; m < 3; ++m)
		{
			const TCHAR* Who = m == 0 ? TEXT("Persiana") : m == 1 ? TEXT("Birman") : TEXT("Maine");
			FBox Box(ForceInit);
			ImportTavernModel(*FString::Printf(TEXT("SM_RCMuralFrame_%s"), Who), *FString::Printf(TEXT("T_RCMuralFrame_%s_D"), Who),
				*FString::Printf(TEXT("T_RCMuralFrame_%s_N"), Who), *FString::Printf(TEXT("T_RCMuralFrame_%s_MS"), Who),
				FrameModels[m].Mesh, FrameModels[m].Colour, FrameModels[m].Maps, Box);
			UE_LOG(LogRoyalClawsBuild, Display, TEXT("[RoyalClaws] FrameFlag frame model %s: %s, bounds %s"), Who, FrameModels[m].Mesh ? TEXT("imported") : TEXT("FAILED"), *Box.ToString());
			Box = FBox(ForceInit);
			ImportTavernModel(*FString::Printf(TEXT("SM_RCFlag_%s"), Who), *FString::Printf(TEXT("T_RCFlag_%s_D"), Who),
				*FString::Printf(TEXT("T_RCFlag_%s_N"), Who), *FString::Printf(TEXT("T_RCFlag_%s_MS"), Who),
				FlagModels[m].Mesh, FlagModels[m].Colour, FlagModels[m].Maps, Box);
			UE_LOG(LogRoyalClawsBuild, Display, TEXT("[RoyalClaws] FrameFlag flag model %s: %s, bounds %s"), Who, FlagModels[m].Mesh ? TEXT("imported") : TEXT("FAILED"), *Box.ToString());
		}
		struct FMuralDef { const TCHAR* Claw; UTexture2D* Portrait; FLinearColor Frame; const TCHAR* RowKey; const TCHAR* PosterRowKey; const TCHAR* Decor; };
		const FMuralDef Defs[] = {
			{ TEXT("Persiana"), PersianaMuralTex, FLinearColor(0.83f, 0.62f, 0.21f, 1.0f), TEXT("rc_mural_persiana"), TEXT("rc_poster_persiana"), TEXT("Beauty") },
			{ TEXT("Birman"), CastChecked<UTexture2D>(ImportedTextures[1]), FLinearColor(0.08f, 0.15f, 0.35f, 1.0f), TEXT("rc_mural_birman"), TEXT("rc_poster_birman"), TEXT("Beauty") },
			{ TEXT("Tama"), CastChecked<UTexture2D>(ImportedTextures[2]), FLinearColor(0.18f, 0.16f, 0.15f, 1.0f), TEXT("rc_mural_maine"), TEXT("rc_poster_maine"), TEXT("Intimidation") },
		};
		// Effect strength: a portrait like a vanilla flowerbed or planter (quality 1), a poster like the water statue (2).
		constexpr int32 PortraitPower = 1, PosterPower = 2;
		for (const FMuralDef& D : Defs)
		{
			UMaterialInterface* FrameMic = CreateMuralFrameMIC(FString::Printf(TEXT("MI_RCMuralFrame_%s"), D.Claw), D.Frame);
			if (!FrameMic) return 1;
			UBlueprint* MBP = CreateMuralBP(FString::Printf(TEXT("BP_RCMural_%s"), D.Claw), GridActorCls, FrameMic, D.RowKey, ModApiClass, D.Portrait, Lit,
				2, D.Decor, PortraitPower, &FrameModels[&D - Defs]);
			if (!MBP) return 1;
			MuralAssets.Add(FrameMic);
			MuralAssets.Add(MBP);
			MuralClasses[&D - Defs] = MBP->GeneratedClass;
			// The poster shares the Claw's frame colour.
			UBlueprint* PBP = CreateMuralBP(FString::Printf(TEXT("BP_RCPoster_%s"), D.Claw), GridActorCls, FrameMic, D.PosterRowKey, ModApiClass,
				PosterTex[&D - Defs], Lit, 3, D.Decor, PosterPower);
			if (!PBP) return 1;
			MuralAssets.Add(PBP);
			PosterClasses[&D - Defs] = PBP->GeneratedClass;
		}
		// Claw flags: the pole in each Claw's bright dossier accent (the dark mural frames vanish against the sea).
		const FLinearColor FlagColours[3] = { FLinearColor(0.76f, 0.65f, 0.92f, 1.0f), FLinearColor(0.35f, 0.72f, 0.88f, 1.0f), FLinearColor(0.92f, 0.22f, 0.18f, 1.0f) };
		const TCHAR* FlagNames[3] = { TEXT("Persiana"), TEXT("Birman"), TEXT("Maine") };
		UMaterialInterface* FlagGold = CreateMuralFrameMIC(TEXT("MI_RCFlag_Gold"), FLinearColor(0.95f, 0.72f, 0.22f, 1.0f));
		if (FlagGold) MuralAssets.Add(FlagGold);
		UMaterialInterface* FlagRed = CreateMuralFrameMIC(TEXT("MI_RCFlag_TargetRed"), FLinearColor(0.85f, 0.08f, 0.06f, 1.0f));
		if (FlagRed) MuralAssets.Add(FlagRed);
		for (int32 i = 0; i < 3; ++i)
		{
			UMaterialInterface* PoleMic = CreateMuralFrameMIC(FString::Printf(TEXT("MI_RCFlag_%s"), FlagNames[i]), FlagColours[i]);
			const FPropModel* PoleModel = &FlagModels[i];
			UBlueprint* FBP = PoleMic ? CreateFlagBP(FString::Printf(TEXT("BP_RCFlag_%s"), FlagNames[i]), PoleMic, Defs[i].Portrait, Lit, ModApiClass, false, FlagGold, FlagRed, PoleModel) : nullptr;
			if (FBP)
			{
				MuralAssets.Add(PoleMic);
				MuralAssets.Add(FBP);
				FlagClasses[i] = FBP->GeneratedClass;
			}
			UBlueprint* PBPF = PoleMic ? CreateFlagBP(FString::Printf(TEXT("BP_RCPortFlag_%s"), FlagNames[i]), PoleMic, Defs[i].Portrait, Lit, ModApiClass, true, FlagGold, nullptr, PoleModel) : nullptr;
			if (PBPF)
			{
				MuralAssets.Add(PBPF);
				PortFlagClasses[i] = PBPF->GeneratedClass;
			}
			UE_LOG(LogRoyalClawsBuild, Display, TEXT("[Mission] flag classes %s: quest %s, port %s"), FlagNames[i], FBP ? TEXT("built") : TEXT("FAILED"), PBPF ? TEXT("built") : TEXT("FAILED"));
		}
	}

	// 3. The Royal Envoy notice uses the game's own notification modal (FMailStyleNotif on
	//    AArcoSystems::m_pendingMailNotifs, see ShowEnvoyCard), so no envoy widget is built.

	// 3a. Create the 3 Upcoming Taxes Dossier WidgetBlueprints (WBP_TaxDossier_Persiana / Birman / Tama).
	//     Their text comes from string keys in strings.txt (rc.claw.*, rc.dossier.*): English is baked in, other
	//     languages are swapped in at Construct.
	TMap<FString, FString> EnglishByKey;
	{
		TArray<FTsvCommand> EnCmds;
		if (!ParseTsvFile(DistDir / TEXT("strings.txt"), EnCmds)) return 1;
		for (const FTsvCommand& C : EnCmds)
		{
			if (C.Op == TEXT("STRING")) EnglishByKey.Add(C.Target, C.Value);
		}
	}
	UWidgetBlueprint* TaxDossiers[3] = { nullptr, nullptr, nullptr };
	TaxDossiers[0] = CreateTaxDossierWidget(
		TEXT("/Game/Mods/RoyalClaws/WBP_TaxDossier_Persiana"), TEXT("WBP_TaxDossier_Persiana"),
		CastChecked<UTexture2D>(ImportedTextures[0]),
		FLinearColor(0.76f, 0.65f, 0.92f, 1.0f),
		EnglishByKey, TEXT("rc.dossier.header.envoy"), TEXT("p"));
	TaxDossiers[1] = CreateTaxDossierWidget(
		TEXT("/Game/Mods/RoyalClaws/WBP_TaxDossier_Birman"), TEXT("WBP_TaxDossier_Birman"),
		CastChecked<UTexture2D>(ImportedTextures[1]),
		FLinearColor(0.35f, 0.72f, 0.88f, 1.0f),
		EnglishByKey, TEXT("rc.dossier.header.envoy"), TEXT("b"));
	TaxDossiers[2] = CreateTaxDossierWidget(
		TEXT("/Game/Mods/RoyalClaws/WBP_TaxDossier_Tama"), TEXT("WBP_TaxDossier_Tama"),
		CastChecked<UTexture2D>(ImportedTextures[2]),
		FLinearColor(0.92f, 0.22f, 0.18f, 1.0f),
		EnglishByKey, TEXT("rc.dossier.header.tithe"), TEXT("t"));
	if (!TaxDossiers[0] || !TaxDossiers[1] || !TaxDossiers[2]) return 1;

	// 3b. Create the 3 Spatial Dock Medallion WidgetBlueprints (WBP_DockMedallion_Persiana / Birman / Tama)
	UWidgetBlueprint* DockMedallions[3] = { nullptr, nullptr, nullptr };
	DockMedallions[0] = CreateDockMedallionWidget(
		TEXT("/Game/Mods/RoyalClaws/WBP_DockMedallion_Persiana"), TEXT("WBP_DockMedallion_Persiana"),
		SpatialDockNotifClass, ArcoWidgetBaseClass, HudActionStruct,
		CastChecked<UTexture2D>(ImportedTextures[0]),
		FLinearColor(0.95f, 0.80f, 0.42f, 1.0f),
		EnglishByKey.FindRef(TEXT("rc.claw.p.name")), TEXT("rc.claw.p.name"));
	DockMedallions[1] = CreateDockMedallionWidget(
		TEXT("/Game/Mods/RoyalClaws/WBP_DockMedallion_Birman"), TEXT("WBP_DockMedallion_Birman"),
		SpatialDockNotifClass, ArcoWidgetBaseClass, HudActionStruct,
		CastChecked<UTexture2D>(ImportedTextures[1]),
		FLinearColor(0.28f, 0.68f, 0.95f, 1.0f),
		EnglishByKey.FindRef(TEXT("rc.claw.b.name")), TEXT("rc.claw.b.name"));
	DockMedallions[2] = CreateDockMedallionWidget(
		TEXT("/Game/Mods/RoyalClaws/WBP_DockMedallion_Tama"), TEXT("WBP_DockMedallion_Tama"),
		SpatialDockNotifClass, ArcoWidgetBaseClass, HudActionStruct,
		CastChecked<UTexture2D>(ImportedTextures[2]),
		FLinearColor(0.92f, 0.24f, 0.16f, 1.0f),
		EnglishByKey.FindRef(TEXT("rc.claw.t.name")), TEXT("rc.claw.t.name"));
	if (!DockMedallions[0] || !DockMedallions[1] || !DockMedallions[2]) return 1;

	// 2c3. The Claws' taverns' own Blueprints (tavern step 3), the way Whisker Church makes its church: children of the
	// vanilla fancy eatery (fancyVending_C) whose construction script edits its FoodDistributor's
	// m_supportedResourceSubCategories. The game builds an eatery's stock slots from that set in
	// UFoodDistributor::Initialize, which AArcoSystems::CreateGridActor calls after the spawn (construction script
	// included), for a new building and on save load alike. Each tavern clears the set and adds only its own Claw drink's
	// subcategory, so it stocks exactly one item: UFoodDistributor::GetSupplyDeficits ranks shortages with a fixed list
	// of vanilla items and crashes on any other once two items are short (tavern8, 17 Dec). Needs the game's own
	// Blueprints, which the builder only has when the game pak is mounted (C:/WW/EmptyGame/Whiskerwood/Content/Paks).
	// Without them nothing fails: the taverns stay on the vanilla class (no Claw drinks there) and the log says so.
	// Edu (tavern11, Aden 18 Dec): the education every worker slot of the tavern asks for (EAgentEducation), set on the
	// tavern's FoodDistributor template: the game refuses a hire that lacks it, in the slot UI and in AssignWorkerToSlot.
	// tavern18: the last three are the themed variants (GridActors rows <row>_variant1, listed in their parent row's
	// Variants, as house1 lists house1_variant1): the same tavern in every way but the model.
	struct FTavernBp { const TCHAR* Row; const TCHAR* Bp; const TCHAR* SubCat; const TCHAR* Edu; FString ClassPath; };
	// Bisect switch (19 Dec): 3 builds only the three Claws' own taverns, 6 adds the themed variants.
	constexpr int32 NumTavernBps = 3;  // 6 with the themed variants (bTavernV2Assets)
	FTavernBp TavernBps[6] = {
		{ TEXT("rc_tavern"), TEXT("BP_RCTavern_Maine"), TEXT("subcat.rc_mainerbeer"), TEXT("Apprentice"), FString() },
		{ TEXT("rc_tavern_persiana"), TEXT("BP_RCTavern_Persiana"), TEXT("subcat.rc_persianawine"), TEXT("Educated"), FString() },
		{ TEXT("rc_tavern_birman"), TEXT("BP_RCTavern_Birman"), TEXT("subcat.rc_admiraltygin"), TEXT("Sailor"), FString() },
		{ TEXT("rc_tavern_variant1"), TEXT("BP_RCTavern_Maine_V2"), TEXT("subcat.rc_mainerbeer"), TEXT("Apprentice"), FString() },
		{ TEXT("rc_tavern_persiana_variant1"), TEXT("BP_RCTavern_Persiana_V2"), TEXT("subcat.rc_persianawine"), TEXT("Educated"), FString() },
		{ TEXT("rc_tavern_birman_variant1"), TEXT("BP_RCTavern_Birman_V2"), TEXT("subcat.rc_admiraltygin"), TEXT("Sailor"), FString() },
	};
	// Built inside a lambda, which compiles as its own function, so Main stays under the compiler's size limit (C4883).
	[&]()
	{
		UClass* EateryCls = LoadObject<UClass>(nullptr, TEXT("/Game/GridActors/fancyVending.fancyVending_C"));
		UClass* FoodDistCls = FindObject<UClass>(nullptr, TEXT("/Script/ProjectArco.FoodDistributor"));
		FSetProperty* SubCatsP = FoodDistCls ? CastField<FSetProperty>(FoodDistCls->FindPropertyByName(TEXT("m_supportedResourceSubCategories"))) : nullptr;
		const bool bCanChild = EateryCls && FKismetEditorUtilities::CanCreateBlueprintOfClass(EateryCls);
		UE_LOG(LogRoyalClawsBuild, Display, TEXT("[Tavern] vanilla eatery class %s (can subclass=%d), FoodDistributor=%d, subcategory set=%d"),
			EateryCls ? *EateryCls->GetPathName() : TEXT("NOT LOADED"), bCanChild, FoodDistCls != nullptr, SubCatsP != nullptr);
		FSetProperty* CatsP = FoodDistCls ? CastField<FSetProperty>(FoodDistCls->FindPropertyByName(TEXT("m_supportedResourceCategories"))) : nullptr;
		FMapProperty* ReqP = FoodDistCls ? CastField<FMapProperty>(FoodDistCls->FindPropertyByName(TEXT("m_requestsPerCategory"))) : nullptr;
		UE_LOG(LogRoyalClawsBuild, Display, TEXT("[Tavern] category set=%d, requests map=%d"), CatsP != nullptr, ReqP != nullptr);
		if (!bCanChild || !FoodDistCls || !SubCatsP || !CatsP || !ReqP) return;
		// The worker slots: FoodDistributor.m_workers (FWorkerAssignment).m_workerSlots[].educationRequirement.
		FStructProperty* WorkersP = CastField<FStructProperty>(FoodDistCls->FindPropertyByName(TEXT("m_workers")));
		FArrayProperty* SlotsP = WorkersP ? CastField<FArrayProperty>(WorkersP->Struct->FindPropertyByName(TEXT("m_workerSlots"))) : nullptr;
		FStructProperty* SlotP = SlotsP ? CastField<FStructProperty>(SlotsP->Inner) : nullptr;
		FProperty* SlotEduP = SlotP ? SlotP->Struct->FindPropertyByName(TEXT("educationRequirement")) : nullptr;
		FNumericProperty* SlotEduNum = nullptr;
		if (FEnumProperty* EP = CastField<FEnumProperty>(SlotEduP)) SlotEduNum = EP->GetUnderlyingProperty();
		else SlotEduNum = CastField<FNumericProperty>(SlotEduP);
		UEnum* EduEnum = nullptr;
		for (TObjectIterator<UEnum> It; It; ++It) { if (It->GetName() == TEXT("EAgentEducation")) { EduEnum = *It; break; } }
		UE_LOG(LogRoyalClawsBuild, Display, TEXT("[Tavern] worker slots: workers=%d slots=%d education=%d enum=%d"), WorkersP != nullptr, SlotsP != nullptr, SlotEduNum != nullptr, EduEnum != nullptr);
		// Step 5 diagnostic: what a worker slot holds and who offers GetWorkerAssignmentDetails, for a "staffed" test in Regard.
		{
			FString SlotFields, AsgFields, Owners;
			if (SlotP) for (TFieldIterator<FProperty> F(SlotP->Struct); F; ++F) SlotFields += FString::Printf(TEXT("%s:%s(%s) "), *F->GetName(), *F->GetCPPType(), F->HasAnyPropertyFlags(CPF_BlueprintVisible) ? TEXT("bp") : TEXT("-"));
			if (WorkersP) for (TFieldIterator<FProperty> F(WorkersP->Struct); F; ++F) AsgFields += FString::Printf(TEXT("%s:%s(%s) "), *F->GetName(), *F->GetCPPType(), F->HasAnyPropertyFlags(CPF_BlueprintVisible) ? TEXT("bp") : TEXT("-"));
			for (TObjectIterator<UClass> It; It; ++It)
			{
				if (UFunction* Fn = It->FindFunctionByName(TEXT("GetWorkerAssignmentDetails"), EIncludeSuperFlag::ExcludeSuper))
				{
					FString Sig;
					for (TFieldIterator<FProperty> P(Fn); P; ++P) Sig += FString::Printf(TEXT("%s%s:%s "), P->HasAnyPropertyFlags(CPF_ReturnParm | CPF_OutParm) ? TEXT("out ") : TEXT(""), *P->GetName(), *P->GetCPPType());
					Owners += FString::Printf(TEXT("%s(flags=%x %s) "), *It->GetName(), (uint32)Fn->FunctionFlags, *Sig);
				}
			}
			UE_LOG(LogRoyalClawsBuild, Display, TEXT("[Tavern] staff probe: assignment=[ %s] slot=[ %s] GetWorkerAssignmentDetails=[ %s]"), *AsgFields, *SlotFields, *Owners);
		}
		// Sets every slot of one FoodDistributor (a template) to Edu. Returns the slot count, -1 if it cannot.
		auto SetSlotEdu = [&](UObject* Comp, int64 Edu, FString& Was) -> int32 {
			if (!Comp || !WorkersP || !SlotsP || !SlotP || !SlotEduP || !SlotEduNum) return -1;
			void* W = WorkersP->ContainerPtrToValuePtr<void>(Comp);
			FScriptArrayHelper Arr(SlotsP, SlotsP->ContainerPtrToValuePtr<void>(W));
			for (int32 i = 0; i < Arr.Num(); ++i)
			{
				void* V = SlotEduP->ContainerPtrToValuePtr<void>(Arr.GetRawPtr(i));
				Was += FString::Printf(TEXT("%lld "), SlotEduNum->GetSignedIntPropertyValue(V));
				SlotEduNum->SetIntPropertyValue(V, Edu);
			}
			return Arr.Num();
		};
		// BlueprintReadOnly on the class: an editor-time rule only, as with m_pendingMailNotifs.
		SubCatsP->ClearPropertyFlags(CPF_BlueprintReadOnly);
		CatsP->ClearPropertyFlags(CPF_BlueprintReadOnly);
		ReqP->ClearPropertyFlags(CPF_BlueprintReadOnly);
		for (FTavernBp& Tv : TavernBps)
		{
			if (&Tv - TavernBps >= NumTavernBps) break;
			const FString TvName = Tv.Bp;
			UPackage* TvPkg = CreatePackage(*(TEXT("/Game/Mods/RoyalClaws/Tavern/") + TvName));
			UBlueprint* TvBP = FKismetEditorUtilities::CreateBlueprint(EateryCls, TvPkg, FName(*TvName), BPTYPE_Normal,
				UBlueprint::StaticClass(), UBlueprintGeneratedClass::StaticClass(), FName("RoyalClawsCommandlet"));
			UEdGraph* Ucs = TvBP ? FBlueprintEditorUtils::FindUserConstructionScript(TvBP) : nullptr;
			UK2Node_FunctionEntry* Entry = nullptr;
			if (Ucs) for (UEdGraphNode* N : Ucs->Nodes) { if (UK2Node_FunctionEntry* E = Cast<UK2Node_FunctionEntry>(N)) { Entry = E; break; } }
			bool bWired = false;
			if (Entry)
			{
				// A new child's construction script already calls the parent's: go to the end of that chain.
				UEdGraphPin* E = FindPinCI(Entry, UEdGraphSchema_K2::PN_Then.ToString(), EGPD_Output);
				for (int32 Guard = 0; E && E->LinkedTo.Num() > 0 && Guard < 32; ++Guard)
				{
					UEdGraphNode* Next = E->LinkedTo[0]->GetOwningNode();
					UEdGraphPin* NextThen = nullptr;
					for (UEdGraphPin* P : Next->Pins)
						if (P && P->Direction == EGPD_Output && P->PinType.PinCategory == UEdGraphSchema_K2::PC_Exec) { NextThen = P; break; }
					E = NextThen;
				}
				UEdGraphPin* SelfOut = FindPinCI(MakeSelf(Ucs), UEdGraphSchema_K2::PN_Self.ToString(), EGPD_Output);
				UK2Node_CallFunction* GetComp = MakeCall(Ucs, AActor::StaticClass()->FindFunctionByName(TEXT("GetComponentByClass")));
				Schema->TryCreateConnection(SelfOut, FindPinCI(GetComp, UEdGraphSchema_K2::PN_Self.ToString(), EGPD_Input));
				FindPinCI(GetComp, TEXT("ComponentClass"), EGPD_Input)->DefaultObject = FoodDistCls;
				if (GetComp->FindPin(UEdGraphSchema_K2::PN_Execute)) LinkExec(E, GetComp);
				UK2Node_DynamicCast* CastFD = NewObject<UK2Node_DynamicCast>(Ucs);
				CastFD->TargetType = FoodDistCls;
				Ucs->AddNode(CastFD, false, false);
				CastFD->CreateNewGuid();
				CastFD->PostPlacedNewNode();
				CastFD->SetPurity(true);
				CastFD->AllocateDefaultPins();
				Schema->TryCreateConnection(FindPinCI(GetComp, TEXT("ReturnValue"), EGPD_Output), CastFD->GetCastSourcePin());
				// Each container edit reads the component's property through its own getter.
				auto ContainerOp = [&](FProperty* Prop, UClass* Lib, const TCHAR* Fn, const TCHAR* TargetPin,
					std::initializer_list<TPair<const TCHAR*, const TCHAR*>> Args) -> bool {
					UK2Node_VariableGet* GetSet = NewObject<UK2Node_VariableGet>(Ucs);
					GetSet->VariableReference.SetExternalMember(Prop->GetFName(), FoodDistCls);
					Ucs->AddNode(GetSet, false, false);
					GetSet->CreateNewGuid();
					GetSet->PostPlacedNewNode();
					GetSet->AllocateDefaultPins();
					if (UEdGraphPin* GSelf = GetSet->FindPin(UEdGraphSchema_K2::PN_Self, EGPD_Input)) Schema->TryCreateConnection(CastFD->GetCastResultPin(), GSelf);
					UK2Node_CallFunction* Op = MakeCall(Ucs, Lib->FindFunctionByName(Fn));
					UEdGraphPin* SetIn = FindPinCI(Op, TargetPin, EGPD_Input);
					bool bOk = Schema->TryCreateConnection(GetSet->FindPin(Prop->GetFName(), EGPD_Output), SetIn);
					Op->PinConnectionListChanged(SetIn);
					for (const TPair<const TCHAR*, const TCHAR*>& Arg : Args)
					{
						UEdGraphPin* Pin = FindPinCI(Op, Arg.Key, EGPD_Input);
						if (Pin) Schema->TrySetDefaultValue(*Pin, Arg.Value);
						bOk = bOk && Pin;
					}
					LinkExec(E, Op);
					if (!bOk) UE_LOG(LogRoyalClawsBuild, Warning, TEXT("[Tavern] %s: %s on %s not wired"), Tv.Bp, Fn, *Prop->GetName());
					return bOk;
				};
				UClass* SetLib = UBlueprintSetLibrary::StaticClass();
				// As Whisker Church's chapel does: categories = drink only, subcategories = the Claw's drink only, and a
				// "food" entry of 0 in m_requestsPerCategory. The tavern then stocks one item: any second item (a food
				// too) gives the game two shortages to rank, and ranking one of ours crashes (tavern8). Initialize only
				// puts a category into m_requestsPerCategory if the building stocks something in it, yet
				// GetSupplyDeficits reads the "food" entry unchecked (tavern9 crash), so it is added here.
				// One statement per step: the order of the edits matters (clear before add), and operands of & are unsequenced.
				bool bRemoved = ContainerOp(CatsP, SetLib, TEXT("Set_Clear"), TEXT("TargetSet"), {});
				bRemoved = ContainerOp(CatsP, SetLib, TEXT("Set_Add"), TEXT("TargetSet"), { { TEXT("NewItem"), TEXT("drink") } }) && bRemoved;
				bRemoved = ContainerOp(SubCatsP, SetLib, TEXT("Set_Clear"), TEXT("TargetSet"), {}) && bRemoved;
				bool bAdded = ContainerOp(SubCatsP, SetLib, TEXT("Set_Add"), TEXT("TargetSet"), { { TEXT("NewItem"), Tv.SubCat } });
				bAdded = ContainerOp(ReqP, UBlueprintMapLibrary::StaticClass(), TEXT("Map_Add"), TEXT("TargetMap"), { { TEXT("Key"), TEXT("food") }, { TEXT("Value"), TEXT("0") } }) && bAdded;
				bWired = bRemoved && bAdded;
			}
			// Worker education. The eatery's FoodDistributor is a component of the vanilla Blueprint (an SCS node of
			// fancyVending_C or a parent): the tavern gets its own copy of that template (inherited component override)
			// and every slot in it asks for Tv.Edu. If it is a native subobject instead, the tavern's class default is
			// edited after the compile. A failure here leaves the slots as the vanilla eatery's and the tavern still builds.
			const int64 EduVal = EduEnum ? EduEnum->GetValueByNameString(Tv.Edu) : INDEX_NONE;
			FString EduWas, EduWhere;
			int32 EduSlots = -1;
			if (TvBP && bWired && EduVal != INDEX_NONE)
			{
				for (UBlueprintGeneratedClass* C = Cast<UBlueprintGeneratedClass>(EateryCls); C && EduSlots < 0; C = Cast<UBlueprintGeneratedClass>(C->GetSuperClass()))
				{
					if (!C->SimpleConstructionScript) continue;
					for (USCS_Node* N : C->SimpleConstructionScript->GetAllNodes())
					{
						if (!N || !N->ComponentTemplate || !N->ComponentTemplate->IsA(FoodDistCls)) continue;
						UInheritableComponentHandler* Ich = TvBP->GetInheritableComponentHandler(true);
						UActorComponent* Tpl = Ich ? Ich->CreateOverridenComponentTemplate(FComponentKey(N)) : nullptr;
						EduSlots = SetSlotEdu(Tpl, EduVal, EduWas);
						EduWhere = FString::Printf(TEXT("override of %s.%s"), *C->GetName(), *N->GetVariableName().ToString());
						break;
					}
				}
			}
			// This tavern's own model (tavern16: every Claw's tavern has one; TavernBps is Maine, Persiana, Birman).
			const int32 TvIdx = static_cast<int32>(&Tv - TavernBps);
			const int32 TvClaw = TvIdx % 3;
			const bool bTvV2 = TvIdx >= 3;
			UStaticMesh* TvMesh = bTvV2 ? TavernMeshV2[TvClaw] : TvClaw == 0 ? TavernMeshMaine : TvClaw == 1 ? TavernMeshPersiana : TavernMeshBirman;
			UTexture2D* TvTex = bTvV2 ? TavernTexV2[TvClaw] : TvClaw == 0 ? TavernTexMaine : TvClaw == 1 ? TavernTexPersiana : TavernTexBirman;
			const TArray<TPair<FString, UTexture2D*>>& TvMaps = bTvV2 ? TavernMapsV2[TvClaw] : TvClaw == 0 ? TavernMapsMaine : TvClaw == 1 ? TavernMapsPersiana : TavernMapsBirman;
			const FBox TvBox = bTvV2 ? TavernBoxV2[TvClaw] : TvClaw == 0 ? TavernBoxMaine : TvClaw == 1 ? TavernBoxPersiana : TavernBoxBirman;
			// tavern18: the model's lamp spots (convert_model.py --lights, game space, cm): the eatery's point lights
			// move onto them, in order, and any light left over is switched off.
			TArray<FVector> TvLamps;
			// tavern24: a third brighter on every tavern; tavern25 (Aden: the Gin House is the darkest at night): half again on it.
			const double TavernLampBoost = TvClaw == 2 ? 2.0 : 1.35;
			constexpr bool bTavernLampMoves = true;  // tavern18 lamp spots from SM_<prefix>_<Claw>_lights.txt
			if constexpr (bTavernLampMoves)
			{
				const TCHAR* LampWho[3] = { TEXT("Maine"), TEXT("Persiana"), TEXT("Birman") };
				TArray<FString> LampLines;
				FFileHelper::LoadFileToStringArray(LampLines, *(PortraitsDir / FString::Printf(TEXT("SM_%s_%s_lights.txt"), bTvV2 ? TEXT("RCTavernV2") : TEXT("RCTavern"), LampWho[TvClaw])));
				for (const FString& LampLine : LampLines)
				{
					TArray<FString> LampParts;
					LampLine.ParseIntoArrayWS(LampParts);
					if (LampParts.Num() >= 3) TvLamps.Add(FVector(FCString::Atod(*LampParts[0]), FCString::Atod(*LampParts[1]), FCString::Atod(*LampParts[2])));
				}
			}
			int32 TvLampNext = 0;
			// tavern13 (Maine's Alehouse), tavern16 (every Claw's tavern) (FOOTPRINT.md): the eatery's components as the 3 x 2 plot needs them. The merged
			// mesh (the eatery's dome, drawn by the game's instance renderer) becomes the hidden one-triangle mesh; the heat
			// insulator covers the 12 body cells; lamps outside the plot (X -75..75, Y -75..25 cm) are switched off.
			const bool bPlot = true;
			// tavern17 (Aden 19 Dec: "slightly too small"): 5 wide by 3 deep by 3 high, X -2..2, Y -2..0, Z 0..2 in 50 cm
			// cells, so the door sits on the middle cell of the 5-wide front (+Y). No vanilla building has this shape with
			// its door mid long side (footprint_tools/allfp.txt), so it is built like the 3 x 2 was. 3 high, as the
			// Machinist (4 x 3) is: the models now stand 170 to 190 cm.
			constexpr int32 PlotX0 = -2, PlotX1 = 2, PlotY0 = -2, PlotY1 = 0, PlotZ1 = 2;
			FString PlotLog;
			if (TvBP && bWired && bPlot) [&]()
			{
				for (UBlueprintGeneratedClass* C = Cast<UBlueprintGeneratedClass>(EateryCls); C; C = Cast<UBlueprintGeneratedClass>(C->GetSuperClass()))
				{
					if (!C->SimpleConstructionScript) continue;
					for (USCS_Node* N : C->SimpleConstructionScript->GetAllNodes())
					{
						if (!N || !N->ComponentTemplate) continue;
						const FString Var = N->GetVariableName().ToString();
						const FString Cls = N->ComponentTemplate->GetClass()->GetName();
						const bool bMerged = Var == TEXT("merged") && N->ComponentTemplate->IsA(UStaticMeshComponent::StaticClass());
						const bool bHeat = Cls == TEXT("HeatInsulatorComponent");
						const bool bLamp = Cls.Contains(TEXT("LightComponent"));
						if (!bMerged && !bHeat && !bLamp) continue;
						UInheritableComponentHandler* Ich = TvBP->GetInheritableComponentHandler(true);
						UActorComponent* Tpl = Ich ? Ich->CreateOverridenComponentTemplate(FComponentKey(N)) : nullptr;
						if (!Tpl) { PlotLog += FString::Printf(TEXT("%s: no override; "), *Var); continue; }
						if (bMerged)
						{
							// SetStaticMesh, not the property: the component tracks its mesh and an unannounced change trips an ensure.
							UStaticMeshComponent* MergedTpl = Cast<UStaticMeshComponent>(Tpl);
							const bool bSet = MergedTpl && TavernMeshHidden && MergedTpl->SetStaticMesh(TavernMeshHidden);
							PlotLog += FString::Printf(TEXT("merged -> %s; "), bSet ? *TavernMeshHidden->GetName() : TEXT("NOT SET"));
						}
						else if (bHeat)
						{
							FArrayProperty* HeatP = CastField<FArrayProperty>(Tpl->GetClass()->FindPropertyByName(TEXT("footprint")));
							FStructProperty* HeatInner = HeatP ? CastField<FStructProperty>(HeatP->Inner) : nullptr;
							if (HeatInner && HeatInner->Struct == TBaseStructure<FIntVector>::Get())
							{
								FScriptArrayHelper Arr(HeatP, HeatP->ContainerPtrToValuePtr<void>(Tpl));
								const int32 Was = Arr.Num();
								Arr.EmptyValues();
								for (int32 Z = 0; Z <= PlotZ1; ++Z) for (int32 X = PlotX0; X <= PlotX1; ++X) for (int32 Y = PlotY0; Y <= PlotY1; ++Y)
								{
									const int32 I = Arr.AddValue();
									*reinterpret_cast<FIntVector*>(Arr.GetRawPtr(I)) = FIntVector(X, Y, Z);
								}
								PlotLog += FString::Printf(TEXT("heat footprint %d -> %d cells; "), Was, Arr.Num());
							}
							else PlotLog += TEXT("heat footprint NOT SET; ");
						}
						else if (USceneComponent* LampSc = Cast<USceneComponent>(Tpl); LampSc && TvLamps.Num() > 0)
						{
							// tavern18: onto the model's own lamp spots, with a shorter reach so they light the inn and its doorstep.
							FNumericProperty* IntensityP = CastField<FNumericProperty>(Tpl->GetClass()->FindPropertyByName(TEXT("Intensity")));
							FNumericProperty* RadiusP = CastField<FNumericProperty>(Tpl->GetClass()->FindPropertyByName(TEXT("AttenuationRadius")));
							const double Was = IntensityP ? IntensityP->GetFloatingPointPropertyValue(IntensityP->ContainerPtrToValuePtr<void>(Tpl)) : -1.0;
							const double WasR = RadiusP ? RadiusP->GetFloatingPointPropertyValue(RadiusP->ContainerPtrToValuePtr<void>(Tpl)) : -1.0;
							if (TvLampNext < TvLamps.Num())
							{
								LampSc->SetRelativeLocation_Direct(TvLamps[TvLampNext]);
								if (RadiusP && WasR > 160.0) RadiusP->SetFloatingPointPropertyValue(RadiusP->ContainerPtrToValuePtr<void>(Tpl), 160.0);
								// tavern24 (Aden: Maine's lamps "just about right, a tiny bit dim"): brighter (TavernLampBoost above).
								if (IntensityP && Was > 0.0) IntensityP->SetFloatingPointPropertyValue(IntensityP->ContainerPtrToValuePtr<void>(Tpl), Was * TavernLampBoost);
								PlotLog += FString::Printf(TEXT("%s (intensity %.1f -> %.1f, radius %.0f) -> lamp %d at %s; "), *Var, Was, Was * TavernLampBoost, WasR, TvLampNext, *TvLamps[TvLampNext].ToString());
								++TvLampNext;
							}
							else
							{
								if (IntensityP) IntensityP->SetFloatingPointPropertyValue(IntensityP->ContainerPtrToValuePtr<void>(Tpl), 0.0);
								PlotLog += FString::Printf(TEXT("%s spare, %s; "), *Var, IntensityP ? TEXT("off") : TEXT("NOT switched off"));
							}
						}
						else if (USceneComponent* Sc = Cast<USceneComponent>(Tpl))
						{
							const FVector L = Sc->GetRelativeLocation();
							const bool bOut = L.X < PlotX0 * 50.0 - 25.0 || L.X > PlotX1 * 50.0 + 25.0 || L.Y < PlotY0 * 50.0 - 25.0 || L.Y > PlotY1 * 50.0 + 25.0;
							FNumericProperty* IntensityP = CastField<FNumericProperty>(Tpl->GetClass()->FindPropertyByName(TEXT("Intensity")));
							if (bOut && IntensityP) IntensityP->SetFloatingPointPropertyValue(IntensityP->ContainerPtrToValuePtr<void>(Tpl), 0.0);
							PlotLog += FString::Printf(TEXT("%s at %s %s; "), *Var, *L.ToString(), bOut ? (IntensityP ? TEXT("off") : TEXT("outside, NOT switched off")) : TEXT("kept"));
						}
					}
				}
			}();
			// tavern14 (Maine's Alehouse), tavern16 (all three taverns): the source model is a component of the building itself (RcTavernModel, tagged
			// RcTavern, no collision), so the placement preview, which spawns the class and recolours its meshes, shows it
			// too. The game's building shader (M_BaseShader) only exists in the game, so the construction script loads it,
			// as the murals' BeginPlay does, and puts a dynamic instance of it with the model's maps on the component.
			if (TvBP && bWired && bPlot && TvMesh && TvBP->SimpleConstructionScript) [&]()
			{
				USimpleConstructionScript* McScs = TvBP->SimpleConstructionScript;
				USCS_Node* McNode = McScs->CreateNode(UStaticMeshComponent::StaticClass(), TEXT("RcTavernModel"));
				UStaticMeshComponent* McTpl = McNode ? Cast<UStaticMeshComponent>(McNode->ComponentTemplate) : nullptr;
				if (!McTpl) { PlotLog += TEXT("model component NOT made; "); return; }
				McTpl->SetStaticMesh(TvMesh);
				McTpl->SetMobility(EComponentMobility::Movable);
				McTpl->SetCollisionEnabled(ECollisionEnabled::NoCollision);
				McTpl->ComponentTags.Add(TEXT("RcTavern"));
				McScs->AddNode(McNode);
				// tavern18: the stone base under it, the whole 5 x 3 plot (tagged RcTavern too, so RcTavernPass keeps it shown).
				bool bBaseMade = false;
				if (TavernMeshBase)
				{
					if (USCS_Node* BaseNode = McScs->CreateNode(UStaticMeshComponent::StaticClass(), TEXT("RcTavernBase")))
					{
						if (UStaticMeshComponent* BaseTpl = Cast<UStaticMeshComponent>(BaseNode->ComponentTemplate))
						{
							BaseTpl->SetStaticMesh(TavernMeshBase);
							BaseTpl->SetMobility(EComponentMobility::Movable);
							BaseTpl->SetCollisionEnabled(ECollisionEnabled::NoCollision);
							BaseTpl->ComponentTags.Add(TEXT("RcTavern"));
							McScs->AddNode(BaseNode);
							bBaseMade = true;
						}
					}
				}
				PlotLog += FString::Printf(TEXT("base %s; "), bBaseMade ? TEXT("RcTavernBase added") : TEXT("NOT added"));
				// tavern15: an invisible box over the inn with the game's decoration collision (as the murals' MuralPickBox and
				// the tombstone's hidden box), so a click anywhere on the model picks the building. Query only: whiskers path by
				// the plot grid, so it does not block them or the entrance. It covers the model's bounds in the game (X -75..75,
				// Y -81..31, Z 0..132 cm).
				if (USCS_Node* PickNode = McScs->CreateNode(UBoxComponent::StaticClass(), TEXT("RcTavernPickBox")))
				{
					if (UBoxComponent* PickBx = Cast<UBoxComponent>(PickNode->ComponentTemplate))
					{
						// tavern16: from each model's own bounds as imported (Maine's: centre 0,-25,66, half size 75,56,66).
						// tavern18: over the base as well as the model.
						FBox PickArea = TvBox;
						if (bBaseMade && TavernBoxBase.IsValid) PickArea += TavernBoxBase;
						const bool bBoxOk = PickArea.IsValid && PickArea.GetExtent().GetMin() > 1.0;
						PickBx->SetBoxExtent(bBoxOk ? PickArea.GetExtent() : FVector(125.0, 75.0, 90.0));
						PickBx->SetRelativeLocation(bBoxOk ? PickArea.GetCenter() : FVector(0.0, -50.0, 90.0));
						ApplyVanillaDecorCollision(PickBx);
						PickBx->SetHiddenInGame(true);
						McScs->AddNode(PickNode);
						PlotLog += FString::Printf(TEXT("pick box over the model (centre %s, half size %s); "), *PickBx->GetRelativeLocation().ToString(), *PickBx->GetUnscaledBoxExtent().ToString());
					}
				}
				// The component variable only exists on the skeleton class once it is regenerated.
				FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(TvBP);
				FKismetEditorUtilities::CompileBlueprint(TvBP, EBlueprintCompileOptions::RegenerateSkeletonOnly | EBlueprintCompileOptions::SkipGarbageCollection);
				UEdGraph* McG = FBlueprintEditorUtils::FindUserConstructionScript(TvBP);
				UK2Node_FunctionEntry* McEntry = nullptr;
				if (McG) for (UEdGraphNode* McN : McG->Nodes) { if (UK2Node_FunctionEntry* McFe = Cast<UK2Node_FunctionEntry>(McN)) { McEntry = McFe; break; } }
				if (!McEntry) { PlotLog += TEXT("model component made, construction script NOT found; "); return; }
				// The end of the construction script's chain (the parent's call, then the stocking edits).
				UEdGraphPin* McE = FindPinCI(McEntry, UEdGraphSchema_K2::PN_Then.ToString(), EGPD_Output);
				for (int32 McGuard = 0; McE && McE->LinkedTo.Num() > 0 && McGuard < 64; ++McGuard)
				{
					UEdGraphNode* McNext = McE->LinkedTo[0]->GetOwningNode();
					UEdGraphPin* McThen = nullptr;
					for (UEdGraphPin* McP : McNext->Pins)
						if (McP && McP->Direction == EGPD_Output && McP->PinType.PinCategory == UEdGraphSchema_K2::PC_Exec) { McThen = McP; break; }
					McE = McThen;
				}
				UK2Node_CallFunction* McPath = MakeCall(McG, UKismetSystemLibrary::StaticClass()->FindFunctionByName(TEXT("MakeSoftObjectPath")));
				Schema->TrySetDefaultValue(*FindPinCI(McPath, TEXT("PathString"), EGPD_Input), TEXT("/Game/ThirdParty/MedievalKingdom/Materials/Master_Materials/M_BaseShader.M_BaseShader"));
				UK2Node_CallFunction* McSoft = MakeCall(McG, UKismetSystemLibrary::StaticClass()->FindFunctionByName(TEXT("Conv_SoftObjPathToSoftObjRef")));
				Schema->TryCreateConnection(FindPinCI(McPath, TEXT("ReturnValue"), EGPD_Output), FindPinCI(McSoft, TEXT("SoftObjectPath"), EGPD_Input));
				UK2Node_CallFunction* McLoad = MakeCall(McG, UKismetSystemLibrary::StaticClass()->FindFunctionByName(TEXT("LoadAsset_Blocking")));
				Schema->TryCreateConnection(FindPinCI(McSoft, TEXT("ReturnValue"), EGPD_Output), FindPinCI(McLoad, TEXT("Asset"), EGPD_Input));
				LinkExec(McE, McLoad);
				UK2Node_DynamicCast* McCast = NewObject<UK2Node_DynamicCast>(McG);
				McCast->TargetType = UMaterialInterface::StaticClass();
				McG->AddNode(McCast, false, false);
				McCast->CreateNewGuid();
				McCast->PostPlacedNewNode();
				McCast->SetPurity(false);
				McCast->AllocateDefaultPins();
				McE->MakeLinkTo(FindPinCI(McCast, UEdGraphSchema_K2::PN_Execute.ToString(), EGPD_Input));
				Schema->TryCreateConnection(FindPinCI(McLoad, TEXT("ReturnValue"), EGPD_Output), FindPinCI(McCast, UEdGraphSchema_K2::PN_ObjectToCast.ToString(), EGPD_Input));
				UEdGraphPin* McMat = nullptr;
				for (UEdGraphPin* McP : McCast->Pins)
					if (McP && McP->Direction == EGPD_Output && McP->PinType.PinCategory == UEdGraphSchema_K2::PC_Object) { McMat = McP; break; }
				McE = FindPinCI(McCast, UEdGraphSchema_K2::PN_CastSucceeded.ToString(), EGPD_Output);
				int32 McSet = 0;
				bool bMcOk = McMat && McE;
				struct FMcPart { const TCHAR* Var; UTexture2D* Tex; const TArray<TPair<FString, UTexture2D*>>* Maps; };
				TArray<FMcPart> McParts = { { TEXT("RcTavernModel"), TvTex, &TvMaps } };
				if (bBaseMade) McParts.Add({ TEXT("RcTavernBase"), TavernTexBase, &TavernMapsBase });
				for (const FMcPart& McPart : McParts)
				{
				UK2Node_VariableGet* McVar = NewObject<UK2Node_VariableGet>(McG);
				McVar->VariableReference.SetSelfMember(FName(McPart.Var));
				McG->AddNode(McVar, false, false);
				McVar->CreateNewGuid();
				McVar->PostPlacedNewNode();
				McVar->AllocateDefaultPins();
				UK2Node_CallFunction* McDmi = MakeCall(McG, UPrimitiveComponent::StaticClass()->FindFunctionByName(TEXT("CreateDynamicMaterialInstance")));
				bMcOk = bMcOk && McMat && McE
					&& Schema->TryCreateConnection(FindPinCI(McVar, McPart.Var, EGPD_Output), FindPinCI(McDmi, UEdGraphSchema_K2::PN_Self.ToString(), EGPD_Input))
					&& Schema->TryCreateConnection(McMat, FindPinCI(McDmi, TEXT("SourceMaterial"), EGPD_Input));
				Schema->TrySetDefaultValue(*FindPinCI(McDmi, TEXT("ElementIndex"), EGPD_Input), TEXT("0"));
				LinkExec(McE, McDmi);
				TArray<TPair<FString, UTexture2D*>> McMaps = { { TEXT("Diffuse/Alpha"), McPart.Tex } };
				McMaps.Append(*McPart.Maps);
				for (const TPair<FString, UTexture2D*>& McX : McMaps)
				{
					if (!McX.Value) continue;
					UK2Node_CallFunction* McSetX = MakeCall(McG, UMaterialInstanceDynamic::StaticClass()->FindFunctionByName(TEXT("SetTextureParameterValue")));
					Schema->TryCreateConnection(FindPinCI(McDmi, TEXT("ReturnValue"), EGPD_Output), FindPinCI(McSetX, UEdGraphSchema_K2::PN_Self.ToString(), EGPD_Input));
					Schema->TrySetDefaultValue(*FindPinCI(McSetX, TEXT("ParameterName"), EGPD_Input), McX.Key);
					Schema->TrySetDefaultObject(*FindPinCI(McSetX, TEXT("Value"), EGPD_Input), McX.Value);
					LinkExec(McE, McSetX);
					++McSet;
				}
				}
				PlotLog += FString::Printf(TEXT("model RcTavernModel (%s) added, construction script shader %s with %d maps; "),
					*TvMesh->GetName(), bMcOk ? TEXT("wired") : TEXT("NOT wired"), McSet);
			}();
			if (TvBP && bWired)
			{
				FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(TvBP);
				FKismetEditorUtilities::CompileBlueprint(TvBP, EBlueprintCompileOptions::SkipGarbageCollection);
			}
			// The plot itself (tavern17: 5 x 3 x 3, see PlotX0 above; tavern13 to 16 were 3 x 2 x 2): PrefabInfo on the class default, as the School, Supplier and Tax Office have it (3 x 2 x 2, body
			// X -1..1, Y -1..0) with the eatery's serving cell, (0,0,0) with FOOD_SOURCE | WATER_SOURCE (12), as the entrance:
			// its east boundary (+Y, a long side) is SPECIAL_INTERACTION. Every other boundary stays BLOCKED (0), as in vanilla.
			if (TvBP && bWired && bPlot && TvBP->GeneratedClass) [&]()
			{
				UObject* CDO = TvBP->GeneratedClass->GetDefaultObject();
				FStructProperty* PrefabP = CastField<FStructProperty>(TvBP->GeneratedClass->FindPropertyByName(TEXT("PrefabInfo")));
				FStructProperty* FootP = PrefabP ? CastField<FStructProperty>(PrefabP->Struct->FindPropertyByName(TEXT("footprint"))) : nullptr;
				FStructProperty* PathP = PrefabP ? CastField<FStructProperty>(PrefabP->Struct->FindPropertyByName(TEXT("pathability"))) : nullptr;
				FMapProperty* CellsP = FootP ? CastField<FMapProperty>(FootP->Struct->FindPropertyByName(TEXT("Cells"))) : nullptr;
				FMapProperty* NodesP = PathP ? CastField<FMapProperty>(PathP->Struct->FindPropertyByName(TEXT("pathability"))) : nullptr;
				FStructProperty* CellSP = CellsP ? CastField<FStructProperty>(CellsP->ValueProp) : nullptr;
				FStructProperty* NodeSP = NodesP ? CastField<FStructProperty>(NodesP->ValueProp) : nullptr;
				FEnumProperty* OccP = CellSP ? CastField<FEnumProperty>(CellSP->Struct->FindPropertyByName(TEXT("occupancy"))) : nullptr;
				FNumericProperty* FlagsP = NodeSP ? CastField<FNumericProperty>(NodeSP->Struct->FindPropertyByName(TEXT("Flags"))) : nullptr;
				FNumericProperty* CostP = NodeSP ? CastField<FNumericProperty>(NodeSP->Struct->FindPropertyByName(TEXT("costMultiplier"))) : nullptr;
				FEnumProperty* BndP = NodeSP ? CastField<FEnumProperty>(NodeSP->Struct->FindPropertyByName(TEXT("boundaries"))) : nullptr;
				const bool bKeys = CellsP && NodesP && CastField<FStructProperty>(CellsP->KeyProp) && CastField<FStructProperty>(NodesP->KeyProp)
					&& CastField<FStructProperty>(CellsP->KeyProp)->Struct == TBaseStructure<FIntVector>::Get()
					&& CastField<FStructProperty>(NodesP->KeyProp)->Struct == TBaseStructure<FIntVector>::Get();
				const int64 Full = OccP ? OccP->GetEnum()->GetValueByNameString(TEXT("FULL_OCCUPATION")) : INDEX_NONE;
				const int64 Special = BndP ? BndP->GetEnum()->GetValueByNameString(TEXT("SPECIAL_INTERACTION")) : INDEX_NONE;
				if (!CDO || !bKeys || !OccP || !FlagsP || !CostP || !BndP || BndP->ArrayDim < 2 || Full == INDEX_NONE || Special == INDEX_NONE)
				{
					UE_LOG(LogRoyalClawsBuild, Warning, TEXT("[Tavern] %s: plot NOT set (prefab=%d footprint=%d pathability=%d keys=%d occupancy=%d flags=%d cost=%d boundaries=%d full=%lld special=%lld): it keeps the eatery's"),
						Tv.Bp, PrefabP != nullptr, CellsP != nullptr, NodesP != nullptr, bKeys, OccP != nullptr, FlagsP != nullptr, CostP != nullptr, BndP != nullptr, Full, Special);
					return;
				}
				CDO->Modify();
				void* PrefabPtr = PrefabP->ContainerPtrToValuePtr<void>(CDO);
				FScriptMapHelper Cells(CellsP, CellsP->ContainerPtrToValuePtr<void>(FootP->ContainerPtrToValuePtr<void>(PrefabPtr)));
				FScriptMapHelper Nodes(NodesP, NodesP->ContainerPtrToValuePtr<void>(PathP->ContainerPtrToValuePtr<void>(PrefabPtr)));
				const int32 WasCells = Cells.Num(), WasNodes = Nodes.Num();
				Cells.EmptyValues();
				Nodes.EmptyValues();
				for (int32 Z = 0; Z <= PlotZ1; ++Z) for (int32 X = PlotX0; X <= PlotX1; ++X) for (int32 Y = PlotY0; Y <= PlotY1; ++Y)
				{
					const FIntVector Key(X, Y, Z);
					const int32 CI = Cells.AddDefaultValue_Invalid_NeedsRehash();
					*reinterpret_cast<FIntVector*>(Cells.GetKeyPtr(CI)) = Key;
					OccP->GetUnderlyingProperty()->SetIntPropertyValue(OccP->ContainerPtrToValuePtr<void>(Cells.GetValuePtr(CI)), Full);
					const int32 NI = Nodes.AddDefaultValue_Invalid_NeedsRehash();
					*reinterpret_cast<FIntVector*>(Nodes.GetKeyPtr(NI)) = Key;
					void* Node = Nodes.GetValuePtr(NI);
					CostP->SetFloatingPointPropertyValue(CostP->ContainerPtrToValuePtr<void>(Node), 1.0);
					if (Key == FIntVector(0, 0, 0))
					{
						FlagsP->SetIntPropertyValue(FlagsP->ContainerPtrToValuePtr<void>(Node), (int64)12);
						BndP->GetUnderlyingProperty()->SetIntPropertyValue(BndP->ContainerPtrToValuePtr<void>(Node, 1), Special);
					}
				}
				Cells.Rehash();
				Nodes.Rehash();
				CDO->MarkPackageDirty();
				UE_LOG(LogRoyalClawsBuild, Display, TEXT("[Tavern] %s: plot 5 x 3 x 3 set: %d footprint cells (were %d), %d pathability cells (were %d), entrance (0,0,0) flags 12, east boundary %lld; %s"),
					Tv.Bp, Cells.Num(), WasCells, Nodes.Num(), WasNodes, Special, *PlotLog);
			}();
			if (TvBP && bWired && EduVal != INDEX_NONE && EduSlots < 0 && TvBP->GeneratedClass)
			{
				TArray<UObject*> Subs;
				TvBP->GeneratedClass->GetDefaultObject()->GetDefaultSubobjects(Subs);
				for (UObject* Sub : Subs)
				{
					if (Sub && Sub->IsA(FoodDistCls)) { EduSlots = SetSlotEdu(Sub, EduVal, EduWas); EduWhere = FString::Printf(TEXT("class default subobject %s"), *Sub->GetName()); break; }
				}
			}
			if (EduSlots > 0)
			{
				UE_LOG(LogRoyalClawsBuild, Display, TEXT("[Tavern] %s: %d worker slot(s) now ask for %s (%lld), were [ %s] (%s)"), Tv.Bp, EduSlots, Tv.Edu, EduVal, *EduWas, *EduWhere);
			}
			else
			{
				UE_LOG(LogRoyalClawsBuild, Warning, TEXT("[Tavern] %s: worker education NOT set (slots=%d, value=%lld, where=%s): the slots stay as the vanilla eatery's"), Tv.Bp, EduSlots, EduVal, EduWhere.IsEmpty() ? TEXT("no FoodDistributor template found") : *EduWhere);
			}
			if (TvBP && bWired && TvBP->Status != BS_Error && TvBP->GeneratedClass && SaveAssetPackage(TvPkg, TvBP))
			{
				MuralAssets.Add(TvBP);
				{
					// TavernBps is Maine, Persiana, Birman; Regard counts Persiana, Birman, Maine.
					const int32 TvRow = static_cast<int32>(&Tv - TavernBps);
					if (TvRow < 3) TavernClasses[(TvRow + 2) % 3] = TvBP->GeneratedClass;
				}
				Tv.ClassPath = FString::Printf(TEXT("/Script/Engine.BlueprintGeneratedClass'%s'"), *TvBP->GeneratedClass->GetPathName());
				UE_LOG(LogRoyalClawsBuild, Display, TEXT("[Tavern] %s built: its construction script stocks only %s"), *Tv.ClassPath, Tv.SubCat);
			}
			else
			{
				UE_LOG(LogRoyalClawsBuild, Warning, TEXT("[Tavern] %s not built (blueprint=%d graph=%d wired=%d status=%d): %s stays on the vanilla class"),
					Tv.Bp, TvBP != nullptr, Entry != nullptr, bWired, TvBP ? (int32)TvBP->Status : -1, Tv.Row);
			}
		}
	}();

	TArray<FTsvCommand> StartupCmds, StringCmds, HouseCmds[3], QuestSlotCmds;
	if (!ParseTsvFile(DistDir / TEXT("startup.txt"), StartupCmds)) return 1;
	for (const FTavernBp& Tv : TavernBps)
	{
		if (&Tv - TavernBps >= NumTavernBps) break;
		if (Tv.ClassPath.IsEmpty()) continue;
		const FString Target = FString(Tv.Row) + TEXT("|GridActor");
		for (FTsvCommand& Cmd : StartupCmds)
		{
			if (Cmd.Op == TEXT("WRITE") && Cmd.TableOrLang == TEXT("GridActors") && Cmd.Target == Target)
			{
				Cmd.Value = Tv.ClassPath;
				UE_LOG(LogRoyalClawsBuild, Display, TEXT("[Tavern] GridActors %s now points at %s"), Tv.Row, *Tv.ClassPath);
			}
		}
	}
	if (!ParseTsvFile(DistDir / TEXT("strings.txt"), StringCmds)) return 1;
	if (!ParseTsvFile(DistDir / TEXT("house0.txt"), HouseCmds[0])) return 1;
	if (!ParseTsvFile(DistDir / TEXT("house1.txt"), HouseCmds[1])) return 1;
	if (!ParseTsvFile(DistDir / TEXT("house2.txt"), HouseCmds[2])) return 1;
	// 1.6.2: Admiral Birman's gift choices before bronze cannons (fish goods; no cannon stores). Only gift choice writes.
	TArray<FTsvCommand> BirmanEarlyCmds;
	if (!ParseTsvFile(DistDir / TEXT("house1_early.txt"), BirmanEarlyCmds)) return 1;
	for (const FTsvCommand& Cmd : BirmanEarlyCmds)
	{
		FString RowId, ColName;
		if (!(Cmd.Op == TEXT("WRITE") && Cmd.TableOrLang == TEXT("ClawsGiftPools") && Cmd.Target.Split(TEXT("|"), &RowId, &ColName)
			&& (ColName == TEXT("generationOptions") || ColName == TEXT("previewResources") || ColName.StartsWith(TEXT("choices_")))))
		{
			UE_LOG(LogRoyalClawsBuild, Error, TEXT("house1_early.txt may only write ClawsGiftPools gift choices, not %s %s"), *Cmd.TableOrLang, *Cmd.Target);
			return 1;
		}
	}
	UE_LOG(LogRoyalClawsBuild, Display, TEXT("[Rewards] Birman before bronze cannons: %d gift choice writes"), BirmanEarlyCmds.Num());
	// The reward screen's reroll reads ClawsGiftPools live, and the three pool rows are shared by all Claws
	// (UModAPI cannot add FClawsGiftPool rows). So the rows a reroll draws from (generationOptions and the
	// choices_* columns) are split out: a rotation leaves them with the Claw who was just paid, and they move to
	// the new Claw only when its ship docks (or on save load / mode change, which apply the whole house).
	TArray<FTsvCommand> HouseRotateCmds[3], GiftChoiceCmds[3];
	for (int32 h = 0; h < 3; ++h)
	{
		for (const FTsvCommand& Cmd : HouseCmds[h])
		{
			FString RowId, ColName;
			const bool bGiftChoice = Cmd.Op == TEXT("WRITE") && Cmd.TableOrLang == TEXT("ClawsGiftPools")
				&& Cmd.Target.Split(TEXT("|"), &RowId, &ColName)
				&& (ColName == TEXT("generationOptions") || ColName.StartsWith(TEXT("choices_")));
			(bGiftChoice ? GiftChoiceCmds[h] : HouseRotateCmds[h]).Add(Cmd);
		}
		if (GiftChoiceCmds[h].Num() == 0)
		{
			UE_LOG(LogRoyalClawsBuild, Error, TEXT("house%d.txt has no ClawsGiftPools generationOptions/choices_* writes"), h);
			return 1;
		}
		UE_LOG(LogRoyalClawsBuild, Display, TEXT("[Rewards] house%d: %d gift choice writes held until docking, %d applied on rotation"),
			h, GiftChoiceCmds[h].Num(), HouseRotateCmds[h].Num());
	}
	// 1.6.3: the base game's own tax collector. Every cell and string a Claw writes (the three house files write the
	// same targets) is read at startup, before the mod's first write, and kept in Loc_En rows rcv.c.<i> and
	// rcv.s.<lang>.<key>; his visit (ApplyTaxCollector) writes them back. Rows the mod adds itself (startup ADD_ROW,
	// such as CommonIcons rc_face_resident) are left out: they have no vanilla value.
	struct FRcVanillaCell { FString Table, Row, Col; bool bGiftChoice = false; };
	TArray<FRcVanillaCell> VanillaCells;
	TArray<FString> VanillaStrKeys, VanillaLangs;
	{
		TSet<FString> ModRows, SeenCells;
		for (const FTsvCommand& Cmd : StartupCmds)
			if (Cmd.Op == TEXT("ADD_ROW")) ModRows.Add(Cmd.TableOrLang + TEXT("|") + Cmd.Target);
		for (int32 h = 0; h < 3; ++h)
		{
			for (const FTsvCommand& Cmd : HouseCmds[h])
			{
				FString RowId, ColName;
				if (Cmd.Op == TEXT("WRITE") && Cmd.Target.Split(TEXT("|"), &RowId, &ColName))
				{
					if (ModRows.Contains(Cmd.TableOrLang + TEXT("|") + RowId)) continue;
					const FString CellKey = Cmd.TableOrLang + TEXT("|") + Cmd.Target;
					if (SeenCells.Contains(CellKey)) continue;
					SeenCells.Add(CellKey);
					FRcVanillaCell C;
					C.Table = Cmd.TableOrLang; C.Row = RowId; C.Col = ColName;
					C.bGiftChoice = Cmd.TableOrLang == TEXT("ClawsGiftPools") && (ColName == TEXT("generationOptions") || ColName.StartsWith(TEXT("choices_")));
					VanillaCells.Add(C);
				}
				else if (Cmd.Op == TEXT("STRING"))
				{
					VanillaStrKeys.AddUnique(Cmd.Target);
					VanillaLangs.AddUnique(Cmd.TableOrLang);
				}
			}
		}
		VanillaLangs.Remove(TEXT("en"));
		VanillaLangs.Insert(TEXT("en"), 0);
		UE_LOG(LogRoyalClawsBuild, Display, TEXT("[Collector] base game's tax collector: %d cells, %d strings in %d languages kept at startup"),
			VanillaCells.Num(), VanillaStrKeys.Num(), VanillaLangs.Num());
	}
	// strings_<code>.txt: the mod's own keys per language, added after the English set. A missing file is skipped:
	// that language then falls back to English.
	TArray<FTsvCommand> LocStringCmds;
	for (const FString& Lang : LocLangs)
	{
		const FString LangFile = DistDir / FString::Printf(TEXT("strings_%s.txt"), *Lang);
		if (!FPaths::FileExists(LangFile))
		{
			UE_LOG(LogRoyalClawsBuild, Warning, TEXT("[Loc] %s not found; %s falls back to English"), *LangFile, *Lang);
			continue;
		}
		if (!ParseTsvFile(LangFile, LocStringCmds, Lang)) return 1;
	}
	{
		TArray<FString> QLines;
		if (!FFileHelper::LoadFileToStringArray(QLines, *(DistDir / TEXT("quests_manifest.tsv"))))
		{
			UE_LOG(LogRoyalClawsBuild, Error, TEXT("Failed to read quests_manifest.tsv"));
			return 1;
		}
		// Fixed quest slots: each quest.radient.claw.N row belongs to one Claw for good and is written once,
		// before any save loads. The game rebuilds saved quests from these rows by key (FQuestBatchState::RecordLoad),
		// so static rows mean every save reloads every Claw mission correctly. Columns: OWNER_HOUSE, SLOT, COL, VALUE.
		int32 SlotOwner[5] = { -1, -1, -1, -1, -1 };
		for (const FString& RawLine : QLines)
		{
			FString Line = RawLine;
			Line.TrimStartAndEndInline();
			if (Line.IsEmpty() || Line.StartsWith(TEXT("#"))) continue;
			TArray<FString> Parts;
			Line.ParseIntoArray(Parts, TEXT("\t"), false);
			if (Parts.Num() < 4) continue;
			const int32 HIdx = FCString::Atoi(*Parts[0]);
			const int32 SIdx = FCString::Atoi(*Parts[1]); // 1..5
			if (HIdx < 0 || HIdx >= 3 || SIdx < 1 || SIdx > 5)
			{
				UE_LOG(LogRoyalClawsBuild, Error, TEXT("quests_manifest.tsv: bad house/slot in '%s'"), *Line);
				return 1;
			}
			if (SlotOwner[SIdx - 1] != -1 && SlotOwner[SIdx - 1] != HIdx)
			{
				UE_LOG(LogRoyalClawsBuild, Error, TEXT("quests_manifest.tsv: slot %d is given to two Claws (%d and %d)"), SIdx, SlotOwner[SIdx - 1], HIdx);
				return 1;
			}
			SlotOwner[SIdx - 1] = HIdx;
			FTsvCommand Cmd;
			Cmd.Op = TEXT("WRITE");
			Cmd.TableOrLang = TEXT("Quests_Lookup");
			Cmd.Target = FString::Printf(TEXT("quest.radient.claw.%d|%s"), SIdx, *Parts[2]);
			Cmd.Value = Parts[3];
			QuestSlotCmds.Add(Cmd);
		}
		for (int32 i = 0; i < 5; ++i)
		{
			if (SlotOwner[i] == -1)
			{
				UE_LOG(LogRoyalClawsBuild, Error, TEXT("quests_manifest.tsv: slot %d has no Claw"), i + 1);
				return 1;
			}
		}
	}

	// 4. Build BP_Startup: registers all 4 DataTables, seeds all 10 pools + strings, AND pre-applies selected House before any save loads!
	{
		UEdGraph* Graph = nullptr;
		UEdGraphPin* TailExec = nullptr;
		UBlueprint* BP = CreateCleanActorBP(TEXT("/Game/Mods/RoyalClaws/BP_Startup"), TEXT("BP_Startup"), Graph, TailExec);
		UK2Node_CustomEvent* ReaddLangEvt = MakeCustomEventNode(Graph, TEXT("ReaddActiveLanguage"));
		PinPortraitsToCDO(BP, ImportedTextures);
		FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(BP);
		FKismetEditorUtilities::CompileBlueprint(BP, EBlueprintCompileOptions::RegenerateSkeletonOnly | EBlueprintCompileOptions::SkipGarbageCollection);
		WireReaddActiveLanguage(Graph, Schema, ModApiClass, ReaddLangEvt);

		UEdGraphPin* SelfPin = nullptr;
		UEdGraphPin* ApiPin = nullptr;
		EmitGetModApi(Graph, ModApiClass, TailExec, SelfPin, ApiPin);

		EmitRegisterAllFourTables(Graph, Schema, ModApiClass, TailExec, ApiPin, SelfPin);
		// 1.6.3: keep the base game's own values before the mod's first write (see VanillaCells). Once per game launch:
		// rcv.done marks it, so a second run of BP_Startup never keeps the mod's own values as the game's.
		// Built inside a lambda, which compiles as its own function, so Main stays under the compiler's size limit (C4883).
		[&]()
		{
			for (const FString& Lang : VanillaLangs)
			{
				if (Lang == TEXT("en")) continue;
				const FString T = RcLocTableFor(Lang);
				EmitRegisterDataTable(Graph, Schema, ModApiClass, TailExec, ApiPin, SelfPin, T, FString::Printf(TEXT("/Game/Data/TextDB/%s.%s"), *T, *T), true);
			}
			auto Read = [&](UEdGraphPin*& E, const FString& Table, const FString& Row, const FString& Col) -> UEdGraphPin* {
				UK2Node_CallFunction* R = MakeModApiCall(Graph, ModApiClass, TEXT("ReadDataTableValue"), ApiPin, SelfPin);
				Schema->TrySetDefaultValue(*FindPinCI(R, TEXT("datatableName"), EGPD_Input), Table);
				Schema->TrySetDefaultValue(*FindPinCI(R, TEXT("rowId"), EGPD_Input), Row);
				Schema->TrySetDefaultValue(*FindPinCI(R, TEXT("ColumnName"), EGPD_Input), Col);
				LinkExec(E, R);
				return FindPinCI(R, TEXT("ReturnValue"), EGPD_Output);
			};
			auto Keep = [&](UEdGraphPin*& E, const FString& Key, UEdGraphPin* Val, const TCHAR* Lit) {
				UK2Node_CallFunction* A = MakeModApiCall(Graph, ModApiClass, TEXT("AddDataTableRow"), ApiPin, SelfPin);
				Schema->TrySetDefaultValue(*FindPinCI(A, TEXT("datatableName"), EGPD_Input), TEXT("Loc_En"));
				Schema->TrySetDefaultValue(*FindPinCI(A, TEXT("rowId"), EGPD_Input), Key);
				LinkExec(E, A);
				UK2Node_CallFunction* W = MakeModApiCall(Graph, ModApiClass, TEXT("WriteDataTableValue"), ApiPin, SelfPin);
				Schema->TrySetDefaultValue(*FindPinCI(W, TEXT("datatableName"), EGPD_Input), TEXT("Loc_En"));
				Schema->TrySetDefaultValue(*FindPinCI(W, TEXT("rowId"), EGPD_Input), Key);
				Schema->TrySetDefaultValue(*FindPinCI(W, TEXT("ColumnName"), EGPD_Input), TEXT("Value"));
				if (Val) Schema->TryCreateConnection(Val, FindPinCI(W, TEXT("valueStringified"), EGPD_Input));
				else Schema->TrySetDefaultValue(*FindPinCI(W, TEXT("valueStringified"), EGPD_Input), Lit);
				LinkExec(E, W);
			};
			// Never twice, and never once the mod has written: rcv.done is set, or startup.txt's own CommonIcons row
			// (rc_face_resident, which no other table reload would take away) already has its texture. Either way the
			// tables hold the mod's values, not the game's.
			UEdGraphPin* DonePin = Read(TailExec, TEXT("Loc_En"), TEXT("rcv.done"), TEXT("Value"));
			UEdGraphPin* MarkPin = Read(TailExec, TEXT("CommonIcons"), TEXT("rc_face_resident"), TEXT("iconTexture"));
			UK2Node_CallFunction* BothStr = MakeCall(Graph, UKismetStringLibrary::StaticClass()->FindFunctionByName(TEXT("Concat_StrStr")));
			Schema->TryCreateConnection(DonePin, FindPinCI(BothStr, TEXT("A"), EGPD_Input));
			Schema->TryCreateConnection(MarkPin, FindPinCI(BothStr, TEXT("B"), EGPD_Input));
			UK2Node_CallFunction* Len = MakeCall(Graph, UKismetStringLibrary::StaticClass()->FindFunctionByName(TEXT("Len")));
			Schema->TryCreateConnection(FindPinCI(BothStr, TEXT("ReturnValue"), EGPD_Output), FindPinCI(Len, TEXT("S"), EGPD_Input));
			UK2Node_CallFunction* IsNone = MakeCall(Graph, UKismetMathLibrary::StaticClass()->FindFunctionByName(TEXT("EqualEqual_IntInt")));
			Schema->TryCreateConnection(FindPinCI(Len, TEXT("ReturnValue"), EGPD_Output), FindPinCI(IsNone, TEXT("A"), EGPD_Input));
			Schema->TrySetDefaultValue(*FindPinCI(IsNone, TEXT("B"), EGPD_Input), TEXT("0"));
			UK2Node_IfThenElse* Br = NewObject<UK2Node_IfThenElse>(Graph);
			Graph->AddNode(Br, false, false);
			Br->CreateNewGuid();
			Br->PostPlacedNewNode();
			Br->AllocateDefaultPins();
			Schema->TryCreateConnection(FindPinCI(IsNone, TEXT("ReturnValue"), EGPD_Output), Br->GetConditionPin());
			TailExec->MakeLinkTo(Br->GetExecPin());
			UEdGraphPin* CapExec = Br->GetThenPin();
			for (int32 i = 0; i < VanillaCells.Num(); ++i)
			{
				const FRcVanillaCell& C = VanillaCells[i];
				Keep(CapExec, FString::Printf(TEXT("rcv.c.%d"), i), Read(CapExec, C.Table, C.Row, C.Col), nullptr);
			}
			for (const FString& Lang : VanillaLangs)
				for (const FString& Key : VanillaStrKeys)
					Keep(CapExec, FString::Printf(TEXT("rcv.s.%s.%s"), *Lang, *Key), Read(CapExec, RcLocTableFor(Lang), Key, TEXT("Value")), nullptr);
			// The supply weasel's own crates and portrait, for Royal Claws: Supply Weasel = Off (RcWeaselCheck). Its two
			// ships have no portrait rows of their own in the game (startup.txt adds them), so they show portrait_weasels.
			// 1.6.4: all four crates, since the tiers rewrite tier1 too, and the premium crate's price growth.
			for (const TCHAR* Tier : { TEXT("tier1"), TEXT("tier2"), TEXT("tier3"), TEXT("tier4") })
				Keep(CapExec, FString::Printf(TEXT("rcv.w.%s"), Tier), Read(CapExec, TEXT("SupplyShipOffers"), Tier, TEXT("Resources")), nullptr);
			Keep(CapExec, TEXT("rcv.w.tier4mult"), Read(CapExec, TEXT("SupplyShipOffers"), TEXT("tier4"), TEXT("costAddMultiplier")), nullptr);
			Keep(CapExec, TEXT("rcv.w.icon"), Read(CapExec, TEXT("CommonIcons"), TEXT("portrait_weasels"), TEXT("iconTexture")), nullptr);
			Keep(CapExec, TEXT("rcv.w.color"), Read(CapExec, TEXT("CommonIcons"), TEXT("portrait_weasels"), TEXT("defaultColor")), nullptr);
			Keep(CapExec, TEXT("rcv.done"), nullptr, TEXT("1"));
			EmitLog(Graph, Schema, ModApiClass, CapExec, ApiPin, SelfPin, FString::Printf(
				TEXT("[RoyalClaws] Kept the base game's tax collector: %d table cells, %d strings x %d languages"), VanillaCells.Num(), VanillaStrKeys.Num(), VanillaLangs.Num()));
			UK2Node_ExecutionSequence* Join = NewObject<UK2Node_ExecutionSequence>(Graph);
			Graph->AddNode(Join, false, false);
			Join->CreateNewGuid();
			Join->PostPlacedNewNode();
			Join->AllocateDefaultPins();
			CapExec->MakeLinkTo(Join->GetExecPin());
			UEdGraphPin* SkipExec = Br->GetElsePin();
			EmitLog(Graph, Schema, ModApiClass, SkipExec, ApiPin, SelfPin, TEXT("[RoyalClaws] Base game values already kept (or the mod has already written): not read again"));
			SkipExec->MakeLinkTo(Join->GetExecPin());
			TailExec = Join->GetThenPinGivenIndex(0);
		}();
		EmitTsvCommands(Graph, Schema, ModApiClass, TailExec, ApiPin, SelfPin, StartupCmds);
		EmitTsvCommands(Graph, Schema, ModApiClass, TailExec, ApiPin, SelfPin, StringCmds);
		EmitTsvCommands(Graph, Schema, ModApiClass, TailExec, ApiPin, SelfPin, LocStringCmds);

		// Pre-apply House 0 (or pinned option) right inside BP_Startup so level init caches our modified TaxPaymentThresholds!
		UK2Node_CallFunction* ReadOpt = MakeModApiCall(Graph, ModApiClass, TEXT("ReadModOptionValue"), ApiPin, SelfPin);
		Schema->TrySetDefaultValue(*FindPinCI(ReadOpt, TEXT("optionId"), EGPD_Input), TEXT("RoyalClaws-Mode"));
		Schema->TrySetDefaultValue(*FindPinCI(ReadOpt, TEXT("fallbackValue"), EGPD_Input), TEXT("Cycle (Persiana -> Birman -> Maine)"));
		LinkExec(TailExec, ReadOpt);
		UEdGraphPin* OptPin = FindPinCI(ReadOpt, TEXT("ReturnValue"), EGPD_Output);

		auto MakeBr = [&]() {
			UK2Node_IfThenElse* B = NewObject<UK2Node_IfThenElse>(Graph);
			Graph->AddNode(B, false, false);
			B->CreateNewGuid();
			B->PostPlacedNewNode();
			B->AllocateDefaultPins();
			return B;
		};

		UK2Node_CallFunction* IsB = MakeCall(Graph, UKismetStringLibrary::StaticClass()->FindFunctionByName(TEXT("EqualEqual_StrStr")));
		Schema->TryCreateConnection(OptPin, FindPinCI(IsB, TEXT("A"), EGPD_Input));
		Schema->TrySetDefaultValue(*FindPinCI(IsB, TEXT("B"), EGPD_Input), TEXT("Always Admiral Birman"));
		UK2Node_IfThenElse* BrB = MakeBr();
		Schema->TryCreateConnection(FindPinCI(IsB, TEXT("ReturnValue"), EGPD_Output), BrB->GetConditionPin());
		TailExec->MakeLinkTo(BrB->GetExecPin());
		UEdGraphPin* TB = BrB->GetThenPin();
		EmitTsvCommands(Graph, Schema, ModApiClass, TB, ApiPin, SelfPin, HouseCmds[1]);
		EmitTsvCommands(Graph, Schema, ModApiClass, TB, ApiPin, SelfPin, QuestSlotCmds);
		EmitCallSelfFunction(BP, Graph, TB, TEXT("ReaddActiveLanguage"));
		EmitLog(Graph, Schema, ModApiClass, TB, ApiPin, SelfPin, TEXT("[RoyalClaws] BP_Startup pre-seeded House 1 (Admiral Birman)"));

		UK2Node_CallFunction* IsT = MakeCall(Graph, UKismetStringLibrary::StaticClass()->FindFunctionByName(TEXT("EqualEqual_StrStr")));
		Schema->TryCreateConnection(OptPin, FindPinCI(IsT, TEXT("A"), EGPD_Input));
		Schema->TrySetDefaultValue(*FindPinCI(IsT, TEXT("B"), EGPD_Input), TEXT("Always Baron Maine"));
		UK2Node_IfThenElse* BrT = MakeBr();
		Schema->TryCreateConnection(FindPinCI(IsT, TEXT("ReturnValue"), EGPD_Output), BrT->GetConditionPin());
		BrB->GetElsePin()->MakeLinkTo(BrT->GetExecPin());
		UEdGraphPin* TT = BrT->GetThenPin();
		EmitTsvCommands(Graph, Schema, ModApiClass, TT, ApiPin, SelfPin, HouseCmds[2]);
		EmitTsvCommands(Graph, Schema, ModApiClass, TT, ApiPin, SelfPin, QuestSlotCmds);
		EmitCallSelfFunction(BP, Graph, TT, TEXT("ReaddActiveLanguage"));
		EmitLog(Graph, Schema, ModApiClass, TT, ApiPin, SelfPin, TEXT("[RoyalClaws] BP_Startup pre-seeded House 2 (Baron Maine)"));

		UEdGraphPin* TP = BrT->GetElsePin();
		EmitTsvCommands(Graph, Schema, ModApiClass, TP, ApiPin, SelfPin, HouseCmds[0]);
		EmitTsvCommands(Graph, Schema, ModApiClass, TP, ApiPin, SelfPin, QuestSlotCmds);
		EmitCallSelfFunction(BP, Graph, TP, TEXT("ReaddActiveLanguage"));
		EmitLog(Graph, Schema, ModApiClass, TP, ApiPin, SelfPin, TEXT("[RoyalClaws] BP_Startup pre-seeded House 0 (Lady Persiana)"));

		if (!CompileAndSaveBP(BP, &ImportedTextures)) return 1;
	}

	// 5. Build BP_MainMenuLoad (registers RoyalClaws-Mode Mod Settings dropdown)
	{
		UEdGraph* Graph = nullptr;
		UEdGraphPin* TailExec = nullptr;
		UBlueprint* BP = CreateCleanActorBP(TEXT("/Game/Mods/RoyalClaws/BP_MainMenuLoad"), TEXT("BP_MainMenuLoad"), Graph, TailExec);

		UEdGraphPin* SelfPin = nullptr;
		UEdGraphPin* ApiPin = nullptr;
		EmitGetModApi(Graph, ModApiClass, TailExec, SelfPin, ApiPin);

		UK2Node_CallFunction* RegOpt = MakeModApiCall(Graph, ModApiClass, TEXT("RegisterModOptions"), ApiPin, SelfPin);
		Schema->TrySetDefaultValue(*FindPinCI(RegOpt, TEXT("optionId"), EGPD_Input), TEXT("RoyalClaws-Mode"));
		Schema->TrySetDefaultValue(*FindPinCI(RegOpt, TEXT("optionDisplayName"), EGPD_Input), TEXT("Royal Claws: Rotation Order"));
		Schema->TrySetDefaultValue(*FindPinCI(RegOpt, TEXT("DefaultValue"), EGPD_Input), TEXT("Cycle (Persiana -> Birman -> Maine)"));
		Schema->TrySetDefaultValue(*FindPinCI(RegOpt, TEXT("optionDescription"), EGPD_Input),
			TEXT("Controls how Lady Persiana, Admiral Birman, and Baron Maine visit your colony. Base Game is the game's own tax collector: one choice adds him after Baron Maine, another sends only him."));

		UEdGraphPin* ValuesInPin = FindPinCI(RegOpt, TEXT("Values"), EGPD_Input);
		UK2Node_MakeArray* MakeArr = NewObject<UK2Node_MakeArray>(Graph);
		MakeArr->NumInputs = 1;
		Graph->AddNode(MakeArr, false, false);
		MakeArr->CreateNewGuid();
		MakeArr->PostPlacedNewNode();
		MakeArr->AllocateDefaultPins();
		check(Schema->TryCreateConnection(MakeArr->GetOutputPin(), ValuesInPin));

		const TArray<FString> Modes = {
			TEXT("Cycle (Persiana -> Birman -> Maine)"),
			TEXT("Random Each Ship"),
			TEXT("Always Lady Persiana"),
			TEXT("Always Admiral Birman"),
			TEXT("Always Baron Maine"),
			RcModeCollector, // 1.6.3, last so saved choices keep their meaning
			RcModeAlwaysBase, // 1.6.3
		};
		for (int32 i = 1; i < Modes.Num(); ++i) MakeArr->AddInputPin();

		int32 Idx = 0;
		for (UEdGraphPin* P : MakeArr->Pins)
		{
			if (P && P->Direction == EGPD_Input)
			{
				Schema->TrySetDefaultValue(*P, Modes[Idx++]);
			}
		}
		LinkExec(TailExec, RegOpt);

		// Diagnostic switch: "Off" stops every per-frame portrait pass in BP_MapLoad, so players can compare FPS.
		{
			UK2Node_CallFunction* RegPort = MakeModApiCall(Graph, ModApiClass, TEXT("RegisterModOptions"), ApiPin, SelfPin);
			Schema->TrySetDefaultValue(*FindPinCI(RegPort, TEXT("optionId"), EGPD_Input), TEXT("RoyalClaws-Portraits"));
			Schema->TrySetDefaultValue(*FindPinCI(RegPort, TEXT("optionDisplayName"), EGPD_Input), TEXT("Royal Claws: Portrait Patching"));
			Schema->TrySetDefaultValue(*FindPinCI(RegPort, TEXT("DefaultValue"), EGPD_Input), TEXT("On"));
			Schema->TrySetDefaultValue(*FindPinCI(RegPort, TEXT("optionDescription"), EGPD_Input),
				TEXT("Swaps vanilla cat portraits for the visiting Claw on game screens and shows the Claw dossier on the Upcoming Taxes screen. Turn Off to check whether it affects your frame rate; the dossier is hidden while Off."));
			UK2Node_MakeArray* PortArr = NewObject<UK2Node_MakeArray>(Graph);
			PortArr->NumInputs = 1;
			Graph->AddNode(PortArr, false, false);
			PortArr->CreateNewGuid();
			PortArr->PostPlacedNewNode();
			PortArr->AllocateDefaultPins();
			check(Schema->TryCreateConnection(PortArr->GetOutputPin(), FindPinCI(RegPort, TEXT("Values"), EGPD_Input)));
			PortArr->AddInputPin();
			const TCHAR* PortVals[2] = { TEXT("On"), TEXT("Off") };
			int32 VIdx = 0;
			for (UEdGraphPin* P : PortArr->Pins)
			{
				if (P && P->Direction == EGPD_Input && VIdx < 2) Schema->TrySetDefaultValue(*P, PortVals[VIdx++]);
			}
			LinkExec(TailExec, RegPort);
		}

		// Player switch for the next-Claw notice (the native modal queued by ShowEnvoyCard in BP_MapLoad).
		{
			UK2Node_CallFunction* RegNotice = MakeModApiCall(Graph, ModApiClass, TEXT("RegisterModOptions"), ApiPin, SelfPin);
			Schema->TrySetDefaultValue(*FindPinCI(RegNotice, TEXT("optionId"), EGPD_Input), TEXT("RoyalClaws-Notice"));
			Schema->TrySetDefaultValue(*FindPinCI(RegNotice, TEXT("optionDisplayName"), EGPD_Input), TEXT("Royal Claws: Next Claw Notice"));
			Schema->TrySetDefaultValue(*FindPinCI(RegNotice, TEXT("DefaultValue"), EGPD_Input), TEXT("On"));
			Schema->TrySetDefaultValue(*FindPinCI(RegNotice, TEXT("optionDescription"), EGPD_Input),
				TEXT("Shows a notice naming the next Claw and the goods they prize as soon as they are announced. Turn Off to skip it."));
			UK2Node_MakeArray* NoticeArr = NewObject<UK2Node_MakeArray>(Graph);
			NoticeArr->NumInputs = 1;
			Graph->AddNode(NoticeArr, false, false);
			NoticeArr->CreateNewGuid();
			NoticeArr->PostPlacedNewNode();
			NoticeArr->AllocateDefaultPins();
			check(Schema->TryCreateConnection(NoticeArr->GetOutputPin(), FindPinCI(RegNotice, TEXT("Values"), EGPD_Input)));
			NoticeArr->AddInputPin();
			const TCHAR* NoticeVals[2] = { TEXT("On"), TEXT("Off") };
			int32 NIdx = 0;
			for (UEdGraphPin* P : NoticeArr->Pins)
			{
				if (P && P->Direction == EGPD_Input && NIdx < 2) Schema->TrySetDefaultValue(*P, NoticeVals[NIdx++]);
			}
			LinkExec(TailExec, RegNotice);
		}

		// 1.6.3: player switch for the supply weasel's crates and portrait (RcWeaselCheck in BP_MapLoad). Off = the base
		// game's own supply ship, as kept by BP_Startup before the mod's first write.
		{
			UK2Node_CallFunction* RegWeasel = MakeModApiCall(Graph, ModApiClass, TEXT("RegisterModOptions"), ApiPin, SelfPin);
			Schema->TrySetDefaultValue(*FindPinCI(RegWeasel, TEXT("optionId"), EGPD_Input), TEXT("RoyalClaws-Weasel"));
			Schema->TrySetDefaultValue(*FindPinCI(RegWeasel, TEXT("optionDisplayName"), EGPD_Input), TEXT("Royal Claws: Supply Weasel"));
			Schema->TrySetDefaultValue(*FindPinCI(RegWeasel, TEXT("DefaultValue"), EGPD_Input), TEXT("On"));
			Schema->TrySetDefaultValue(*FindPinCI(RegWeasel, TEXT("optionDescription"), EGPD_Input),
				TEXT("The Claws' crates and the weasel's portrait on the supply ship. Turn Off for the base game's own supply ship; crates already chosen for a ship on its way stay as they are."));
			UK2Node_MakeArray* WeaselArr = NewObject<UK2Node_MakeArray>(Graph);
			WeaselArr->NumInputs = 1;
			Graph->AddNode(WeaselArr, false, false);
			WeaselArr->CreateNewGuid();
			WeaselArr->PostPlacedNewNode();
			WeaselArr->AllocateDefaultPins();
			check(Schema->TryCreateConnection(WeaselArr->GetOutputPin(), FindPinCI(RegWeasel, TEXT("Values"), EGPD_Input)));
			WeaselArr->AddInputPin();
			const TCHAR* WeaselVals[2] = { TEXT("On"), TEXT("Off") };
			int32 WIdx = 0;
			for (UEdGraphPin* P : WeaselArr->Pins)
			{
				if (P && P->Direction == EGPD_Input && WIdx < 2) Schema->TrySetDefaultValue(*P, WeaselVals[WIdx++]);
			}
			LinkExec(TailExec, RegWeasel);
		}

		// Test switch for the Claws' island missions (BP_MapLoad, RcMissionPoll_<c>), dev builds only: "On" offers each
		// Claw's mission at the first check after a load without waiting for the Claw's ship or bronze cannons. The island
		// must still really be taken. Off by default.
		if (RcDevOptions())
		{
			UK2Node_CallFunction* RegTest = MakeModApiCall(Graph, ModApiClass, TEXT("RegisterModOptions"), ApiPin, SelfPin);
			Schema->TrySetDefaultValue(*FindPinCI(RegTest, TEXT("optionId"), EGPD_Input), TEXT("RoyalClaws-MissionTest"));
			Schema->TrySetDefaultValue(*FindPinCI(RegTest, TEXT("optionDisplayName"), EGPD_Input), TEXT("Royal Claws: Mission Test Mode"));
			Schema->TrySetDefaultValue(*FindPinCI(RegTest, TEXT("DefaultValue"), EGPD_Input), TEXT("Off"));
			Schema->TrySetDefaultValue(*FindPinCI(RegTest, TEXT("optionDescription"), EGPD_Input),
				TEXT("For testing only. On: each Claw offers their island mission soon after a save loads, without waiting for their ship or bronze cannons. You still have to clear or claim the island. Leave Off to play normally."));
			UK2Node_MakeArray* TestArr = NewObject<UK2Node_MakeArray>(Graph);
			TestArr->NumInputs = 1;
			Graph->AddNode(TestArr, false, false);
			TestArr->CreateNewGuid();
			TestArr->PostPlacedNewNode();
			TestArr->AllocateDefaultPins();
			check(Schema->TryCreateConnection(TestArr->GetOutputPin(), FindPinCI(RegTest, TEXT("Values"), EGPD_Input)));
			TestArr->AddInputPin();
			const TCHAR* TestVals[2] = { TEXT("Off"), TEXT("On") };
			int32 TIdx = 0;
			for (UEdGraphPin* P : TestArr->Pins)
			{
				if (P && P->Direction == EGPD_Input && TIdx < 2) Schema->TrySetDefaultValue(*P, TestVals[TIdx++]);
			}
			LinkExec(TailExec, RegTest);
		}

		if (!CompileAndSaveBP(BP)) return 1;
	}

	// 6. Build BP_MapLoad:
	//    - Immediate BeginPlay setup (0s delay!) + 10s preview of active Envoy HUD Card on load
	//    - Instant live response when changing RoyalClaws-Mode in Settings (LastModeOption check every 1.0s)
	//    - Exact harbor Tax Ship detection via AArcoSystems::GetCurrentlyDockedShipInfo() (shipType == TAX_SHIP && shipState == AT_DOCK)
	//    - Queues the next-Claw notice in the native modal when a Claw is announced or the mode option changes (option RoyalClaws-Notice)
	{
		UEdGraph* Graph = nullptr;
		UEdGraphPin* BeginThen = nullptr;
		UBlueprint* BP = CreateCleanActorBP(TEXT("/Game/Mods/RoyalClaws/BP_MapLoad"), TEXT("BP_MapLoad"), Graph, BeginThen);
		PinPortraitsToCDO(BP, ImportedTextures);

		FEdGraphPinType IntType(UEdGraphSchema_K2::PC_Int, NAME_None, nullptr, EPinContainerType::None, false, FEdGraphTerminalType());
		FEdGraphPinType BoolType(UEdGraphSchema_K2::PC_Boolean, NAME_None, nullptr, EPinContainerType::None, false, FEdGraphTerminalType());
		FEdGraphPinType StrType(UEdGraphSchema_K2::PC_String, NAME_None, nullptr, EPinContainerType::None, false, FEdGraphTerminalType());
		FEdGraphPinType WidgetObjType(UEdGraphSchema_K2::PC_Object, NAME_None, UUserWidget::StaticClass(), EPinContainerType::None, false, FEdGraphTerminalType());
		FEdGraphPinType WidgetArrType(UEdGraphSchema_K2::PC_Object, NAME_None, UUserWidget::StaticClass(), EPinContainerType::Array, false, FEdGraphTerminalType());
		FEdGraphPinType ChildWidgetArrType(UEdGraphSchema_K2::PC_Object, NAME_None, UWidget::StaticClass(), EPinContainerType::Array, false, FEdGraphTerminalType());
		FEdGraphPinType ClassArrType(UEdGraphSchema_K2::PC_Class, NAME_None, UObject::StaticClass(), EPinContainerType::Array, false, FEdGraphTerminalType());
		FEdGraphPinType TexObjType(UEdGraphSchema_K2::PC_Object, NAME_None, UTexture2D::StaticClass(), EPinContainerType::None, false, FEdGraphTerminalType());
		FEdGraphPinType WidgetCompObjType(UEdGraphSchema_K2::PC_Object, NAME_None, UWidgetComponent::StaticClass(), EPinContainerType::None, false, FEdGraphTerminalType());
		FEdGraphPinType ActorObjType(UEdGraphSchema_K2::PC_Object, NAME_None, AActor::StaticClass(), EPinContainerType::None, false, FEdGraphTerminalType());
		FEdGraphPinType ActorArrType(UEdGraphSchema_K2::PC_Object, NAME_None, AActor::StaticClass(), EPinContainerType::Array, false, FEdGraphTerminalType());
		FEdGraphPinType CompArrType(UEdGraphSchema_K2::PC_Object, NAME_None, UActorComponent::StaticClass(), EPinContainerType::Array, false, FEdGraphTerminalType());
		FEdGraphPinType MatObjType(UEdGraphSchema_K2::PC_Object, NAME_None, UMaterialInterface::StaticClass(), EPinContainerType::None, false, FEdGraphTerminalType());
		FEdGraphPinType ColorType(UEdGraphSchema_K2::PC_Struct, NAME_None, TBaseStructure<FLinearColor>::Get(), EPinContainerType::None, false, FEdGraphTerminalType());

		FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("TextBlockClassArr"), ClassArrType);
		FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("TempTextWidgets"), ChildWidgetArrType);
		FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("TempTextLoopIdx"), IntType, TEXT("0"));
		FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("bIsQuestCardWidget"), BoolType, TEXT("false"));
		FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("bMatchedQuestOwner"), BoolType, TEXT("false"));
		// Images the last full portrait scan patched (or found already patched), re-asserted every frame by ReassertClawPortraits.
		// Soft (non-owning) references: a strong UPROPERTY array of widgets keeps orphaned widgets (and, through their
		// Outer chain, whole screens) alive, so the next GetAllWidgetsOfClass finds them again and GC never frees them.
		FEdGraphPinType SoftObjArrType(UEdGraphSchema_K2::PC_SoftObject, NAME_None, UObject::StaticClass(), EPinContainerType::Array, false, FEdGraphTerminalType());
		FEdGraphPinType TexArrType(UEdGraphSchema_K2::PC_Object, NAME_None, UTexture2D::StaticClass(), EPinContainerType::Array, false, FEdGraphTerminalType());
		FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("PatchedImages"), SoftObjArrType);
		FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("PatchedImageTex"), TexArrType);
		FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("ReassertIdx"), IntType, TEXT("0"));
		// 1.6.3: tax screen images (dock, payment, gifts; not quest cards) whose game portrait a Claw's replaced, with
		// that game texture, so RestoreVanillaPortraits can put it back for the Tax Collector.
		FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("PortraitOrigImgs"), SoftObjArrType);
		FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("PortraitOrigTex"), TexArrType);
		FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("VanPortIdx"), IntType, TEXT("0"));
		FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("PortraitMergeSink"), IntType, TEXT("0"));

		FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("ActiveHouse"), IntType, TEXT("0"));
		FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("DisplayedHouse"), IntType, TEXT("0"));
		FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("LastPaidHouse"), IntType, TEXT("0"));
		FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("PreviewTicks"), IntType, TEXT("0"));
		FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("RotateWaitTicks"), IntType, TEXT("0"));
		FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("WasShipDocked"), BoolType, TEXT("false"));
		FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("IsTaxShipPresent"), BoolType, TEXT("false"));
		FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("bRewardScreenOpen"), BoolType, TEXT("false"));
		// True only while a post-departure rotation runs ApplyHouseN: keeps the paid Claw's gift choices in ClawsGiftPools.
		FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("bKeepPaidGiftChoices"), BoolType, TEXT("false"));
		// 1.6.2: which Claw's gift choices ClawsGiftPools holds (-1 none yet), and whether Birman's are the pre-cannon ones.
		FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("GiftChoicesHouse"), IntType, TEXT("-1"));
		FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("bBirmanEarlyGifts"), BoolType, TEXT("false"));
		// 1.6.3: the base game's tax collector is the visitor (ActiveHouse stays at Baron Maine, 2, so every per-Claw
		// array stays in range); whether the last docked ship was his; and whether the portrait passes stand down.
		FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("bCollectorVisit"), BoolType, TEXT("false"));
		FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("bLastPaidCollector"), BoolType, TEXT("false"));
		FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("bVanillaPortraits"), BoolType, TEXT("false"));
		FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("LiveryLockTicks"), IntType, TEXT("0"));
		FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("bSaveLoaded"), BoolType, TEXT("false"));
		if (MailStyleNotifStruct)
		{
			FEdGraphPinType MailNotifType(UEdGraphSchema_K2::PC_Struct, NAME_None, MailStyleNotifStruct, EPinContainerType::None, false, FEdGraphTerminalType());
			FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("EnvoyNotif_0"), MailNotifType);
			FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("EnvoyNotif_1"), MailNotifType);
			FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("EnvoyNotif_2"), MailNotifType);
			// Regard band-change notices (1.5): RcMood_<p|b|t>_<1..4> for Cordial, Warm, Devoted and Exalted
			for (const TCHAR* C : { TEXT("p"), TEXT("b"), TEXT("t") })
				for (int32 B : { 1, 2, 3, 4 })
					FBlueprintEditorUtils::AddMemberVariable(BP, FName(*FString::Printf(TEXT("RcMood_%s_%d"), C, B)), MailNotifType);
		}
		FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("LastModeOption"), StrType, TEXT(""));
		FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("ActiveCardWidget"), WidgetObjType);
		FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("ActiveTaxDossierWidget"), WidgetObjType);
		FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("bTaxViewOpen"), BoolType, TEXT("false"));
		FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("ActiveTaxDossierHouse"), IntType, TEXT("-1"));
		FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("TargetSailColor"), ColorType);
		FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("TargetHullColor"), ColorType);
		FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("CachedClawSailMat"), MatObjType);
		// 1.6.3: the harbour barge's own hull and sail materials, kept before the first Claw tint replaces them.
		FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("BargeOrigHullMat"), MatObjType);
		FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("BargeOrigSailMat"), MatObjType);
		FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("CachedDockActor"), ActorObjType);
		FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("CachedDockWidgetComp"), WidgetCompObjType);
		FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("SavedVanillaDockWidget"), WidgetObjType);
		FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("CustomMedallionWidget"), WidgetObjType);
		FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("ActiveMedallionHouse"), IntType, TEXT("-1"));
		FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("TempActors"), ActorArrType);
		FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("TempComps"), CompArrType);
		FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("TempWidgets"), WidgetArrType);
		FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("TempChildWidgets"), ChildWidgetArrType);
		FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("ImageClassArr"), ClassArrType);
		FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("ActivePortraitTex"), TexObjType);
		FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("LastPaidPortraitTex"), TexObjType);
		FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("WidgetPortraitTex"), TexObjType);
		FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("PortraitTickCount"), IntType, TEXT("0"));
		FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("LiveryTickCount"), IntType, TEXT("0"));
		FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("TempPortraitIdxA"), IntType, TEXT("0"));
		FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("TempPortraitIdxB"), IntType, TEXT("0"));
		FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("LoopIdxA"), IntType, TEXT("0"));
		FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("LoopIdxB"), IntType, TEXT("0"));
		FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("LoopIdxC"), IntType, TEXT("0"));
		// Portrait widget discovery (see DiscoverPortraitWidgets / CheckPortraitWidgetChange):
		// TargetWidgets = widgets whose name matched the portrait filter on the last full discovery pass.
		// PendingTargets = the pass in progress. TempWidgets holds the GetAllWidgetsOfClass snapshot being scanned.
		// Both are soft references (see SoftObjArrType). TempWidgets is strong, so it is emptied as soon as a pass ends.
		FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("TargetWidgets"), SoftObjArrType);
		FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("PendingTargets"), SoftObjArrType);
		FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("bDiscoveryActive"), BoolType, TEXT("false"));
		FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("ScanIdx"), IntType, TEXT("0"));
		FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("ScanShardEnd"), IntType, TEXT("0"));
		FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("LastWidgetCount"), IntType, TEXT("-1"));
		FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("DiscoveryFallbackCount"), IntType, TEXT("0"));
		// Per-widget classification, written once per widget so the name filter's pure nodes run once.
		FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("CurWidgetName"), StrType, TEXT(""));
		FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("bWantWidget"), BoolType, TEXT("false"));
		FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("bIsAnyTaxWidget"), BoolType, TEXT("false"));
		// OnTimerTick looks AArcoSystems up once and re-fetches only when the cached ref goes invalid.
		FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("CachedArcoSystems"), ActorObjType);
		// Mod option RoyalClaws-Portraits ("Off" = no portrait work at all), refreshed by RefreshPortraitOption.
		FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("bPortraitsEnabled"), BoolType, TEXT("true"));
		// Names already classified as not wanted. The filter depends only on the name, so a name match is exact,
		// and strings hold no reference that would keep a widget alive.
		FEdGraphPinType StrSetType(UEdGraphSchema_K2::PC_String, NAME_None, nullptr, EPinContainerType::Set, false, FEdGraphTerminalType());
		FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("KnownNonTargetNames"), StrSetType);
		FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("bTaxFamilyWidget"), BoolType, TEXT("false"));
		FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("bQuestFamilyWidget"), BoolType, TEXT("false"));
		FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("WidgetLogTicks"), IntType, TEXT("0"));
		FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("LastLoggedWidgetCount"), IntType, TEXT("0"));
		// Messages list (EventQueue) quest portraits, see PatchEventQueuePortraits.
		FEdGraphPinType PanelObjType(UEdGraphSchema_K2::PC_Object, NAME_None, UPanelWidget::StaticClass(), EPinContainerType::None, false, FEdGraphTerminalType());
		FEdGraphPinType Tex2DObjType(UEdGraphSchema_K2::PC_Object, NAME_None, UTexture2D::StaticClass(), EPinContainerType::None, false, FEdGraphTerminalType());
		FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("EQTrackerPanel"), PanelObjType);
		FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("EQEventPanel"), PanelObjType);
		FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("EQRows"), ChildWidgetArrType);
		FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("EQTexts"), ChildWidgetArrType);
		FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("EQImgs"), ChildWidgetArrType);
		FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("EQCompletedTex"), TexArrType);
		FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("EQRowTex"), Tex2DObjType);
		FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("EQIdxA"), IntType, TEXT("0"));
		FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("EQIdxB"), IntType, TEXT("0"));
		FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("EQIdxC"), IntType, TEXT("0"));
		FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("EQQuestOrdinal"), IntType, TEXT("0"));
		FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("EQLastCount"), IntType, TEXT("0"));
		FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("bEQAllDone"), BoolType, TEXT("true"));
		FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("bEQQuestComplete"), BoolType, TEXT("false"));
		// The game's own word for "Quest Complete" (vanilla key event.questComplete) in the active language.
		FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("EQQuestCompleteWord"), StrType, TEXT("Quest Complete"));
		FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("bEQClawIcon"), BoolType, TEXT("false"));
		// ApplyLanguage (save load): active language code and the game's language list, for the modlog and the VO switch.
		FEdGraphPinType StrArrType(UEdGraphSchema_K2::PC_String, NAME_None, nullptr, EPinContainerType::Array, false, FEdGraphTerminalType());
		FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("ActiveLangStr"), StrType, TEXT("unknown"));
		FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("LangIdStrs"), StrArrType);
		FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("LangIdx"), IntType, TEXT("0"));
		// PatchTitheCards (Blood Tithe gift cards)
		FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("TitheWIdx"), IntType, TEXT("0"));
		FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("TitheTIdx"), IntType, TEXT("0"));
		FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("TitheIIdx"), IntType, TEXT("0"));
		FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("TitheTexts"), ChildWidgetArrType);
		FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("TitheImgs"), ChildWidgetArrType);
		FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("TitheCurKey"), StrType, TEXT(""));
		FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("TitheStr"), StrType, TEXT(""));
		FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("bTitheSeen"), BoolType, TEXT("false"));
		FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("bTitheAnyGift"), BoolType, TEXT("false"));
		FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("bTitheBadDef"), BoolType, TEXT("false"));
		FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("TitheWName"), StrType, TEXT(""));
		FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("TitheDone"), StrSetType);
		// Blood Tithe Regard (1.5): reads the game's open gift prompt to see which tithe card was chosen.
		UScriptStruct* GiftChoiceStruct = nullptr;
		UScriptStruct* GiftScreenStruct = nullptr;
		for (TObjectIterator<UScriptStruct> It; It; ++It)
		{
			if (It->GetName() == TEXT("ClawsGiftChoice")) GiftChoiceStruct = *It;
			else if (It->GetName() == TEXT("ActiveClawsSelectionScreen")) GiftScreenStruct = *It;
		}
		FProperty* GiftCalcProp = ArcoSystemsClass->FindPropertyByName(TEXT("m_giftPoolCalculator"));
		UClass* GiftPoolsClass = nullptr;
		if (FObjectPropertyBase* OP = CastField<FObjectPropertyBase>(GiftCalcProp)) GiftPoolsClass = OP->PropertyClass;
		if (!GiftPoolsClass || !GiftPoolsClass->FindPropertyByName(TEXT("m_activeChoicePrompt")))
		{
			for (TObjectIterator<UClass> It; It; ++It) { if (It->GetName() == TEXT("GiftPools")) { GiftPoolsClass = *It; break; } }
		}
		FProperty* GiftPromptProp = GiftPoolsClass ? GiftPoolsClass->FindPropertyByName(TEXT("m_activeChoicePrompt")) : nullptr;
		const bool bTitheLog = GiftChoiceStruct && GiftScreenStruct && GiftCalcProp && GiftPromptProp;
		UE_LOG(LogRoyalClawsBuild, Display, TEXT("Blood Tithe Regard: choice=%d screen=%d calc=%d prompt=%d"),
			GiftChoiceStruct != nullptr, GiftScreenStruct != nullptr, GiftCalcProp != nullptr, GiftPromptProp != nullptr);
		if (bTitheLog)
		{
			FEdGraphPinType ChoiceArrType(UEdGraphSchema_K2::PC_Struct, NAME_None, GiftChoiceStruct, EPinContainerType::Array, false, FEdGraphTerminalType());
			FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("TitheChoices"), ChoiceArrType);
		}
		FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("TitheLIdx"), IntType, TEXT("0"));
		FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("bTitheInPrompt"), BoolType, TEXT("false"));
		FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("bTitheLogOpen"), BoolType, TEXT("false"));
		FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("TitheLogKey"), StrType, TEXT(""));
		FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("TitheChosenKey"), StrType, TEXT(""));
		// Regard (1.5): per Claw points, band (-1 until the first pass), the dossier line, and the last log line.
		for (int32 i = 0; i < 3; ++i)
		{
			FBlueprintEditorUtils::AddMemberVariable(BP, FName(*FString::Printf(TEXT("RcBand_%d"), i)), IntType, TEXT("-1"));
			FBlueprintEditorUtils::AddMemberVariable(BP, FName(*FString::Printf(TEXT("RcPts_%d"), i)), IntType, TEXT("0"));
			FBlueprintEditorUtils::AddMemberVariable(BP, FName(*FString::Printf(TEXT("RcRegard_%d"), i)), StrType, TEXT(""));
		}
		FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("RcNewPts"), IntType, TEXT("0"));
		FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("RcDiscLine"), StrType, TEXT(""));
		FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("RcHdrOrig"), StrType, TEXT(""));
		FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("RcHdrLast"), StrType, TEXT(""));
		FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("RcOvKey"), IntType, TEXT("-1"));
		FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("RcOvPrev"), IntType, TEXT("-1"));
		FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("TitheChosenCount"), IntType, TEXT("0"));
		FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("bTitheStaleAtOpen"), BoolType, TEXT("false"));
		FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("RcNewBand"), IntType, TEXT("0"));
		// Variables of the 1.5 missions, weasel crates, taverns, favour and survivor traits, declared in a lambda so Main
		// stays under the compiler's size limit (C4883).
		[&]()
		{
		// The Claws' island missions (1.5), see RcMissionStart_<c> / RcMissionPoll_<c> / RcMissionRename_<c>. Every
		// variable is kept per Claw (suffix _0 Persiana, _1 Birman, _2 Maine), so their timers never share state.
		for (int32 MC = 0; MC < 3; ++MC)
		{
			auto VN = [MC](const TCHAR* B) { return FName(*FString::Printf(TEXT("%s_%d"), B, MC)); };
			FEdGraphPinType NameArrType(UEdGraphSchema_K2::PC_Name, NAME_None, nullptr, EPinContainerType::Array, false, FEdGraphTerminalType());
			FEdGraphPinType RealType(UEdGraphSchema_K2::PC_Real, UEdGraphSchema_K2::PC_Double, nullptr, EPinContainerType::None, false, FEdGraphTerminalType());
			for (const TCHAR* V : { TEXT("RcMIslands"), TEXT("RcMCands"), TEXT("RcMShips") }) FBlueprintEditorUtils::AddMemberVariable(BP, VN(V), ActorArrType);
			for (const TCHAR* V : { TEXT("RcMTarget"), TEXT("RcMOcean"), TEXT("RcMFlag") }) FBlueprintEditorUtils::AddMemberVariable(BP, VN(V), ActorObjType);
			for (const TCHAR* V : { TEXT("RcMIdx"), TEXT("RcMJ"), TEXT("RcMCount"), TEXT("RcMIX"), TEXT("RcMIY") }) FBlueprintEditorUtils::AddMemberVariable(BP, VN(V), IntType, TEXT("0"));
			for (const TCHAR* V : { TEXT("RcMState"), TEXT("RcMTgtId"), TEXT("RcMKind"), TEXT("RcMKey"), TEXT("RcMName"), TEXT("RcMLabel"), TEXT("RcMNewName"), TEXT("RcMBody") })
				FBlueprintEditorUtils::AddMemberVariable(BP, VN(V), StrType, TEXT(""));
			for (const TCHAR* V : { TEXT("bRcMDockSeen"), TEXT("bRcMActive"), TEXT("bRcMHit"), TEXT("bRcMTest") }) FBlueprintEditorUtils::AddMemberVariable(BP, VN(V), BoolType, TEXT("false"));
			FBlueprintEditorUtils::AddMemberVariable(BP, VN(TEXT("bRcMFirstPoll")), BoolType, TEXT("true"));
			// The port's own dock (1.7.1), see RcPortDock_<c>.
			FBlueprintEditorUtils::AddMemberVariable(BP, VN(TEXT("RcPdDock")), ActorObjType);
			FBlueprintEditorUtils::AddMemberVariable(BP, VN(TEXT("RcPdId")), IntType, TEXT("0"));
			// The portrait quest (1.5.1), see RcMissionPoll_<c>.
			FBlueprintEditorUtils::AddMemberVariable(BP, VN(TEXT("RcPCount")), IntType, TEXT("0"));
			for (const TCHAR* V : { TEXT("RcPState"), TEXT("RcPKey") }) FBlueprintEditorUtils::AddMemberVariable(BP, VN(V), StrType, TEXT(""));
			for (const TCHAR* V : { TEXT("bRcPDockSeen"), TEXT("bRcPActive"), TEXT("bRcPNow") }) FBlueprintEditorUtils::AddMemberVariable(BP, VN(V), BoolType, TEXT("false"));
			// The survivors offer (1.5.2), see RcMissionPoll_<c>.
			for (const TCHAR* V : { TEXT("RcSCount"), TEXT("RcSLetters") }) FBlueprintEditorUtils::AddMemberVariable(BP, VN(V), IntType, TEXT("0"));
			for (const TCHAR* V : { TEXT("RcSState"), TEXT("RcSKey") }) FBlueprintEditorUtils::AddMemberVariable(BP, VN(V), StrType, TEXT(""));
			FBlueprintEditorUtils::AddMemberVariable(BP, VN(TEXT("bRcSActive")), BoolType, TEXT("false"));
			// The bar-keeper order (step 5), see RcMissionPoll_<c>.
			for (const TCHAR* V : { TEXT("RcBCount"), TEXT("RcBTokens"), TEXT("RcBTaverns") }) FBlueprintEditorUtils::AddMemberVariable(BP, VN(V), IntType, TEXT("0"));
			for (const TCHAR* V : { TEXT("RcBState"), TEXT("RcBKey") }) FBlueprintEditorUtils::AddMemberVariable(BP, VN(V), StrType, TEXT(""));
			FBlueprintEditorUtils::AddMemberVariable(BP, VN(TEXT("bRcBActive")), BoolType, TEXT("false"));
			// The late-game gold quests (1.6.1), see RcMissionPoll_<c>.
			for (const TCHAR* V : { TEXT("RcGCount"), TEXT("RcGTokens"), TEXT("RcGGold") }) FBlueprintEditorUtils::AddMemberVariable(BP, VN(V), IntType, TEXT("0"));
			for (const TCHAR* V : { TEXT("RcGState"), TEXT("RcGKey") }) FBlueprintEditorUtils::AddMemberVariable(BP, VN(V), StrType, TEXT(""));
			FBlueprintEditorUtils::AddMemberVariable(BP, VN(TEXT("bRcGActive")), BoolType, TEXT("false"));
			FBlueprintEditorUtils::AddMemberVariable(BP, VN(TEXT("RcMScale")), RealType, TEXT("1.0"));
			FBlueprintEditorUtils::AddMemberVariable(BP, VN(TEXT("RcMCell")), RealType, TEXT("0.0"));
			FBlueprintEditorUtils::AddMemberVariable(BP, VN(TEXT("RcMOffer")), NameArrType);
			FBlueprintEditorUtils::AddMemberVariable(BP, VN(TEXT("RcMWant")), NameArrType);
			// The quest tracker's active quests, copied out of its map (keyed by quest id) to find ours by questDefKey.
			UScriptStruct* QuestStateStruct = nullptr;
			for (TObjectIterator<UScriptStruct> It; It; ++It) { if (It->GetName() == TEXT("QuestBatchState")) { QuestStateStruct = *It; break; } }
			if (QuestStateStruct)
			{
				FEdGraphPinType QArrType(UEdGraphSchema_K2::PC_Struct, NAME_None, QuestStateStruct, EPinContainerType::Array, false, FEdGraphTerminalType());
				FBlueprintEditorUtils::AddMemberVariable(BP, VN(TEXT("RcMQStates")), QArrType);
			}
		}
		// The supply weasel's crates (1.5), see RcWeaselCheck.
		{
			for (const TCHAR* V : { TEXT("RcWFood"), TEXT("RcWTools"), TEXT("RcWPop"), TEXT("RcWCI"), TEXT("RcWK"), TEXT("RcWBand"), TEXT("RcWVar"), TEXT("RcWVisits") }) FBlueprintEditorUtils::AddMemberVariable(BP, V, IntType, TEXT("0"));
			for (const TCHAR* V : { TEXT("RcWSig"), TEXT("RcWLine"), TEXT("RcWLast"), TEXT("RcWDesc") }) FBlueprintEditorUtils::AddMemberVariable(BP, V, StrType, TEXT(""));
			FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("bRcWOff"), BoolType, TEXT("false")); // 1.6.3: Royal Claws: Supply Weasel = Off
			FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("bRcWSecure"), BoolType, TEXT("false"));
			FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("RcWKeys"), FEdGraphPinType(UEdGraphSchema_K2::PC_Name, NAME_None, nullptr, EPinContainerType::Array, false, FEdGraphTerminalType()));
			FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("RcWVals"), FEdGraphPinType(UEdGraphSchema_K2::PC_Int, NAME_None, nullptr, EPinContainerType::Array, false, FEdGraphTerminalType()));
			UScriptStruct* ChoiceStruct = nullptr;
			for (TObjectIterator<UScriptStruct> It; It; ++It) { if (It->GetName() == TEXT("SupplyShipChoice")) { ChoiceStruct = *It; break; } }
			if (ChoiceStruct)
				FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("RcWChoices"), FEdGraphPinType(UEdGraphSchema_K2::PC_Struct, NAME_None, ChoiceStruct, EPinContainerType::Array, false, FEdGraphTerminalType()));
		}
		// The placeholder tavern (tavern step 3), see RcTavernPass.
		{
			for (const TCHAR* V : { TEXT("RcTvI"), TEXT("RcTvJ"), TEXT("RcTvN"), TEXT("RcTvHid") }) FBlueprintEditorUtils::AddMemberVariable(BP, V, IntType, TEXT("0"));
			for (const TCHAR* V : { TEXT("RcTvSig"), TEXT("RcTvLast"), TEXT("RcTvStr") }) FBlueprintEditorUtils::AddMemberVariable(BP, V, StrType, TEXT(""));
			const FEdGraphPinType DblType(UEdGraphSchema_K2::PC_Real, UEdGraphSchema_K2::PC_Double, nullptr, EPinContainerType::None, false, FEdGraphTerminalType());
			for (const TCHAR* V : { TEXT("RcTvLX"), TEXT("RcTvLY"), TEXT("RcTvSX"), TEXT("RcTvSY"), TEXT("RcTvSZ") }) FBlueprintEditorUtils::AddMemberVariable(BP, V, DblType, TEXT("1.0"));
			FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("RcTvO"), FEdGraphPinType(UEdGraphSchema_K2::PC_Struct, NAME_None, TBaseStructure<FVector>::Get(), EPinContainerType::None, false, FEdGraphTerminalType()));
			FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("RcTvClass"), FEdGraphPinType(UEdGraphSchema_K2::PC_Class, NAME_None, AActor::StaticClass(), EPinContainerType::None, false, FEdGraphTerminalType()));
			FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("RcTvMat"), FEdGraphPinType(UEdGraphSchema_K2::PC_Object, NAME_None, UMaterialInterface::StaticClass(), EPinContainerType::None, false, FEdGraphTerminalType()));
			FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("RcTvA"), FEdGraphPinType(UEdGraphSchema_K2::PC_Object, NAME_None, AActor::StaticClass(), EPinContainerType::None, false, FEdGraphTerminalType()));
			FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("RcTvSkin"), FEdGraphPinType(UEdGraphSchema_K2::PC_Object, NAME_None, UStaticMeshComponent::StaticClass(), EPinContainerType::None, false, FEdGraphTerminalType()));
			FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("RcTvAll"), FEdGraphPinType(UEdGraphSchema_K2::PC_Object, NAME_None, AActor::StaticClass(), EPinContainerType::Array, false, FEdGraphTerminalType()));
			FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("RcTvComps"), FEdGraphPinType(UEdGraphSchema_K2::PC_Object, NAME_None, UActorComponent::StaticClass(), EPinContainerType::Array, false, FEdGraphTerminalType()));
		}
		// shipprobe1: Persiana's clipper, see RcShipPass.
		{
			for (const TCHAR* V : { TEXT("RcShI"), TEXT("RcShJ") }) FBlueprintEditorUtils::AddMemberVariable(BP, V, IntType, TEXT("0"));
			for (const TCHAR* V : { TEXT("RcShStr"), TEXT("RcShVisOnWho"), TEXT("RcShVisOffWho") }) FBlueprintEditorUtils::AddMemberVariable(BP, V, StrType, TEXT(""));
			// 1.7: RcShipVis counts the ships it shows and hides in a pass, for its one log line.
			for (const TCHAR* V : { TEXT("RcShVisOnN"), TEXT("RcShVisOffN") }) FBlueprintEditorUtils::AddMemberVariable(BP, V, IntType, TEXT("0"));
			FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("bRcShWant"), BoolType, TEXT("false"));
			const FEdGraphPinType DblType(UEdGraphSchema_K2::PC_Real, UEdGraphSchema_K2::PC_Double, nullptr, EPinContainerType::None, false, FEdGraphTerminalType());
			for (const TCHAR* V : { TEXT("RcShS"), TEXT("RcShYaw"), TEXT("RcShZk"), TEXT("RcShZg"), TEXT("RcShZ"), TEXT("RcShL") }) FBlueprintEditorUtils::AddMemberVariable(BP, V, DblType, TEXT("0.0"));
			const FEdGraphPinType VecType(UEdGraphSchema_K2::PC_Struct, NAME_None, TBaseStructure<FVector>::Get(), EPinContainerType::None, false, FEdGraphTerminalType());
			for (const TCHAR* V : { TEXT("RcShMin"), TEXT("RcShMax"), TEXT("RcShGTop") }) FBlueprintEditorUtils::AddMemberVariable(BP, V, VecType);
			FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("RcShRot"), FEdGraphPinType(UEdGraphSchema_K2::PC_Struct, NAME_None, TBaseStructure<FRotator>::Get(), EPinContainerType::None, false, FEdGraphTerminalType()));
			FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("RcShMat"), FEdGraphPinType(UEdGraphSchema_K2::PC_Object, NAME_None, UMaterialInterface::StaticClass(), EPinContainerType::None, false, FEdGraphTerminalType()));
			FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("RcShA"), FEdGraphPinType(UEdGraphSchema_K2::PC_Object, NAME_None, AActor::StaticClass(), EPinContainerType::None, false, FEdGraphTerminalType()));
			for (const TCHAR* V : { TEXT("RcShHull"), TEXT("RcShGang"), TEXT("RcShSkin") })
				FBlueprintEditorUtils::AddMemberVariable(BP, V, FEdGraphPinType(UEdGraphSchema_K2::PC_Object, NAME_None, UStaticMeshComponent::StaticClass(), EPinContainerType::None, false, FEdGraphTerminalType()));
			FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("RcShAll"), FEdGraphPinType(UEdGraphSchema_K2::PC_Object, NAME_None, AActor::StaticClass(), EPinContainerType::Array, false, FEdGraphTerminalType()));
			FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("RcShComps"), FEdGraphPinType(UEdGraphSchema_K2::PC_Object, NAME_None, UActorComponent::StaticClass(), EPinContainerType::Array, false, FEdGraphTerminalType()));
			// shipprobe2: every clipper made, for RcShipVis; its index and wanted visibility there.
			FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("RcShSkins"), FEdGraphPinType(UEdGraphSchema_K2::PC_Object, NAME_None, UStaticMeshComponent::StaticClass(), EPinContainerType::Array, false, FEdGraphTerminalType()));
			FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("RcShK"), IntType, TEXT("0"));
			FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("bRcShV"), BoolType, TEXT("false"));
		}
		// The Claws' favour (tavern11), see RcFavourPass. In a lambda, so Main stays under the compiler's size limit (C4883).
		[&]()
		{
			for (const TCHAR* V : { TEXT("RcFvI"), TEXT("RcFvJ"), TEXT("RcFvBeer"), TEXT("RcFvWine"), TEXT("RcFvGin") }) FBlueprintEditorUtils::AddMemberVariable(BP, V, IntType, TEXT("0"));
			for (const TCHAR* V : { TEXT("RcFvMods"), TEXT("RcFvEdu"), TEXT("RcFvGuild"), TEXT("RcFvSig"), TEXT("RcFvLast") }) FBlueprintEditorUtils::AddMemberVariable(BP, V, StrType, TEXT(""));
			FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("RcFvA"), FEdGraphPinType(UEdGraphSchema_K2::PC_Object, NAME_None, AActor::StaticClass(), EPinContainerType::None, false, FEdGraphTerminalType()));
			FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("RcFvAll"), FEdGraphPinType(UEdGraphSchema_K2::PC_Object, NAME_None, AActor::StaticClass(), EPinContainerType::Array, false, FEdGraphTerminalType()));
			UScriptStruct* PairStruct = nullptr;
			for (TObjectIterator<UScriptStruct> It; It; ++It) { if (It->GetName() == TEXT("ModifierPair")) { PairStruct = *It; break; } }
			if (PairStruct)
			{
				PairStruct->SetMetaData(TEXT("BlueprintType"), TEXT("true"));
				FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("RcFvModArr"), FEdGraphPinType(UEdGraphSchema_K2::PC_Struct, NAME_None, PairStruct, EPinContainerType::Array, false, FEdGraphTerminalType()));
			}
		}();
		// Survivor traits (1.5.3), see RcTraitInit.
		{
			for (const TCHAR* V : { TEXT("RcTP"), TEXT("RcTT"), TEXT("RcTK"), TEXT("RcTClaw") }) FBlueprintEditorUtils::AddMemberVariable(BP, V, IntType, TEXT("0"));
			for (const TCHAR* V : { TEXT("RcTStr"), TEXT("RcTTag") }) FBlueprintEditorUtils::AddMemberVariable(BP, V, StrType, TEXT(""));
			FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("bRcTActive"), BoolType, TEXT("false"));
			FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("RcTTraits"), FEdGraphPinType(UEdGraphSchema_K2::PC_Name, NAME_None, nullptr, EPinContainerType::Array, false, FEdGraphTerminalType()));
			FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("RcTPend"), FEdGraphPinType(UEdGraphSchema_K2::PC_Object, NAME_None, AActor::StaticClass(), EPinContainerType::Array, false, FEdGraphTerminalType()));
			// When each Claw's survivors quest was last seen to end, in real seconds (set in RcMissionPoll_<c>).
			for (const TCHAR* V : { TEXT("RcTEndedAt_0"), TEXT("RcTEndedAt_1"), TEXT("RcTEndedAt_2") })
				FBlueprintEditorUtils::AddMemberVariable(BP, V, FEdGraphPinType(UEdGraphSchema_K2::PC_Real, UEdGraphSchema_K2::PC_Double, nullptr, EPinContainerType::None, false, FEdGraphTerminalType()), TEXT("-1000.0"));
			for (TObjectIterator<UScriptStruct> It; It; ++It)
			{
				if (It->GetName() != TEXT("QuestBatchState")) continue;
				FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("RcTQ"), FEdGraphPinType(UEdGraphSchema_K2::PC_Struct, NAME_None, *It, EPinContainerType::Array, false, FEdGraphTerminalType()));
				break;
			}
		}
		}();
		// ApplyMuralDiscount
		FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("MuralCount"), IntType, TEXT("0"));
		// ListLanguageIds' result type is read from the stand-in: a string array is used as is, any other array is
		// copied into LangIdsRaw and converted element by element.
		FEdGraphPinType LangListType;
		bool bLangListUsable = false;
		if (GLocApi.ListLanguageIds)
		{
			for (TFieldIterator<FProperty> It(GLocApi.ListLanguageIds); It && It->HasAnyPropertyFlags(CPF_Parm); ++It)
			{
				if (It->HasAnyPropertyFlags(CPF_ReturnParm | CPF_OutParm) && CastField<FArrayProperty>(*It))
				{
					bLangListUsable = Schema->ConvertPropertyToPinType(*It, LangListType);
					break;
				}
			}
			const FName ElemCat = LangListType.PinCategory;
			if (bLangListUsable && ElemCat != UEdGraphSchema_K2::PC_String && ElemCat != UEdGraphSchema_K2::PC_Name && ElemCat != UEdGraphSchema_K2::PC_Text)
			{
				bLangListUsable = false;
			}
			if (!bLangListUsable)
			{
				UE_LOG(LogRoyalClawsBuild, Warning, TEXT("[Loc] UModAPI::ListLanguageIds does not return a string, name or text array; the language list is not logged"));
			}
			else if (ElemCat != UEdGraphSchema_K2::PC_String)
			{
				FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("LangIdsRaw"), LangListType);
			}
		}

		auto MakeVarGet = [&](const FName& VarName) -> UEdGraphPin* {
			UK2Node_VariableGet* N = NewObject<UK2Node_VariableGet>(Graph);
			N->VariableReference.SetSelfMember(VarName);
			Graph->AddNode(N, false, false);
			N->CreateNewGuid();
			N->PostPlacedNewNode();
			N->AllocateDefaultPins();
			return FindPinCI(N, VarName.ToString(), EGPD_Output);
		};
		auto MakeVarSet = [&](const FName& VarName) -> UK2Node_VariableSet* {
			UK2Node_VariableSet* N = NewObject<UK2Node_VariableSet>(Graph);
			N->VariableReference.SetSelfMember(VarName);
			Graph->AddNode(N, false, false);
			N->CreateNewGuid();
			N->PostPlacedNewNode();
			N->AllocateDefaultPins();
			return N;
		};
		auto MakeBranch = [&]() -> UK2Node_IfThenElse* {
			UK2Node_IfThenElse* B = NewObject<UK2Node_IfThenElse>(Graph);
			Graph->AddNode(B, false, false);
			B->CreateNewGuid();
			B->PostPlacedNewNode();
			B->AllocateDefaultPins();
			return B;
		};
		auto MakeCustomEvt = [&](const FName& EvtName) -> UK2Node_CustomEvent* {
			UK2Node_CustomEvent* E = NewObject<UK2Node_CustomEvent>(Graph);
			E->CustomFunctionName = EvtName;
			Graph->AddNode(E, false, false);
			E->CreateNewGuid();
			E->PostPlacedNewNode();
			E->AllocateDefaultPins();
			return E;
		};
		auto EmitCallSelfEvt = [&](UEdGraphPin*& ExecPin, const FName& EvtName) {
			UFunction* StubFn = BP->SkeletonGeneratedClass ? BP->SkeletonGeneratedClass->FindFunctionByName(EvtName) : nullptr;
			check(StubFn);
			UK2Node_CallFunction* CallEvt = MakeCall(Graph, StubFn);
			LinkExec(ExecPin, CallEvt);
		};
		auto MakeArrayFn = [&](const TCHAR* FnName) -> UK2Node_CallArrayFunction* {
			UK2Node_CallArrayFunction* N = NewObject<UK2Node_CallArrayFunction>(Graph);
			N->SetFromFunction(UKismetArrayLibrary::StaticClass()->FindFunctionByName(FnName));
			Graph->AddNode(N, false, false);
			N->CreateNewGuid();
			N->PostPlacedNewNode();
			N->AllocateDefaultPins();
			return N;
		};
		// Exec merge point that touches nothing else (the older code merges via LoopIdxC, which is also a loop index).
		auto MakeMergeSink = [&]() -> UK2Node_VariableSet* {
			UK2Node_VariableSet* N = MakeVarSet(TEXT("PortraitMergeSink"));
			Schema->TrySetDefaultValue(*FindPinCI(N, TEXT("PortraitMergeSink"), EGPD_Input), TEXT("0"));
			return N;
		};
		auto MakeColorNode = [&](float R, float G, float B, float A = 1.0f) -> UEdGraphPin* {
			UK2Node_CallFunction* MC = MakeCall(Graph, UKismetMathLibrary::StaticClass()->FindFunctionByName(TEXT("MakeColor")));
			Schema->TrySetDefaultValue(*FindPinCI(MC, TEXT("R"), EGPD_Input), FString::SanitizeFloat(R));
			Schema->TrySetDefaultValue(*FindPinCI(MC, TEXT("G"), EGPD_Input), FString::SanitizeFloat(G));
			Schema->TrySetDefaultValue(*FindPinCI(MC, TEXT("B"), EGPD_Input), FString::SanitizeFloat(B));
			Schema->TrySetDefaultValue(*FindPinCI(MC, TEXT("A"), EGPD_Input), FString::SanitizeFloat(A));
			return FindPinCI(MC, TEXT("ReturnValue"), EGPD_Output);
		};
		auto EmitForEachVarArray = [&](UEdGraphPin*& ExecPin, const FName& ArrVarName, const FName& IdxVarName, TFunctionRef<void(UEdGraphPin*& BodyExec, UEdGraphPin* ElemPin)> BodyFn) {
			UK2Node_VariableSet* InitIdx = MakeVarSet(IdxVarName);
			Schema->TrySetDefaultValue(*FindPinCI(InitIdx, IdxVarName.ToString(), EGPD_Input), TEXT("0"));
			LinkExec(ExecPin, InitIdx);

			UK2Node_CallArrayFunction* LenNode = NewObject<UK2Node_CallArrayFunction>(Graph);
			LenNode->SetFromFunction(UKismetArrayLibrary::StaticClass()->FindFunctionByName(TEXT("Array_Length")));
			Graph->AddNode(LenNode, false, false);
			LenNode->CreateNewGuid();
			LenNode->PostPlacedNewNode();
			LenNode->AllocateDefaultPins();
			check(Schema->TryCreateConnection(MakeVarGet(ArrVarName), FindPinCI(LenNode, TEXT("TargetArray"), EGPD_Input)));

			UK2Node_CallFunction* LessNode = MakeCall(Graph, UKismetMathLibrary::StaticClass()->FindFunctionByName(TEXT("Less_IntInt")));
			Schema->TryCreateConnection(MakeVarGet(IdxVarName), FindPinCI(LessNode, TEXT("A"), EGPD_Input));
			Schema->TryCreateConnection(FindPinCI(LenNode, TEXT("ReturnValue"), EGPD_Output), FindPinCI(LessNode, TEXT("B"), EGPD_Input));

			UK2Node_IfThenElse* LoopBr = MakeBranch();
			Schema->TryCreateConnection(FindPinCI(LessNode, TEXT("ReturnValue"), EGPD_Output), LoopBr->GetConditionPin());
			ExecPin->MakeLinkTo(LoopBr->GetExecPin());

			UK2Node_CallArrayFunction* GetNode = NewObject<UK2Node_CallArrayFunction>(Graph);
			GetNode->SetFromFunction(UKismetArrayLibrary::StaticClass()->FindFunctionByName(TEXT("Array_Get")));
			Graph->AddNode(GetNode, false, false);
			GetNode->CreateNewGuid();
			GetNode->PostPlacedNewNode();
			GetNode->AllocateDefaultPins();
			check(Schema->TryCreateConnection(MakeVarGet(ArrVarName), FindPinCI(GetNode, TEXT("TargetArray"), EGPD_Input)));
			check(Schema->TryCreateConnection(MakeVarGet(IdxVarName), FindPinCI(GetNode, TEXT("Index"), EGPD_Input)));

			UEdGraphPin* BodyExec = LoopBr->GetThenPin();
			BodyFn(BodyExec, FindPinCI(GetNode, TEXT("Item"), EGPD_Output));

			UK2Node_CallFunction* AddIdx = MakeCall(Graph, UKismetMathLibrary::StaticClass()->FindFunctionByName(TEXT("Add_IntInt")));
			Schema->TryCreateConnection(MakeVarGet(IdxVarName), FindPinCI(AddIdx, TEXT("A"), EGPD_Input));
			Schema->TrySetDefaultValue(*FindPinCI(AddIdx, TEXT("B"), EGPD_Input), TEXT("1"));

			UK2Node_VariableSet* SaveIdx = MakeVarSet(IdxVarName);
			Schema->TryCreateConnection(FindPinCI(AddIdx, TEXT("ReturnValue"), EGPD_Output), FindPinCI(SaveIdx, IdxVarName.ToString(), EGPD_Input));
			LinkExec(BodyExec, SaveIdx);

			BodyExec->MakeLinkTo(LoopBr->GetExecPin());
			ExecPin = LoopBr->GetElsePin();
		};

		const FName HouseEvtNames[3] = { TEXT("ApplyHouse0"), TEXT("ApplyHouse1"), TEXT("ApplyHouse2") };
		UK2Node_CustomEvent* HouseEvts[3] = {
			MakeCustomEvt(HouseEvtNames[0]),
			MakeCustomEvt(HouseEvtNames[1]),
			MakeCustomEvt(HouseEvtNames[2]),
		};
		UK2Node_CustomEvent* BirmanGiftEvt = MakeCustomEvt(TEXT("CheckBirmanGifts"));
		UK2Node_CustomEvent* CollectorEvt = MakeCustomEvt(TEXT("ApplyTaxCollector"));
		UK2Node_CustomEvent* RestoreLiveryEvt = MakeCustomEvt(TEXT("RestoreShipLivery"));
		UK2Node_CustomEvent* RestorePortraitsEvt = MakeCustomEvt(TEXT("RestoreVanillaPortraits"));
		UK2Node_CustomEvent* HideCardEvt = MakeCustomEvt(TEXT("HideEnvoyCard"));
		UK2Node_CustomEvent* ShowCardEvt = MakeCustomEvt(TEXT("ShowEnvoyCard"));
		UK2Node_CustomEvent* UpdateTaxDossierEvt = MakeCustomEvt(TEXT("UpdateTaxDossier"));
		UK2Node_CustomEvent* ShipLiveryEvt = MakeCustomEvt(TEXT("UpdateShipLivery"));
		UK2Node_CustomEvent* DockMedallionEvt = MakeCustomEvt(TEXT("UpdateDockMedallion"));
		UK2Node_CustomEvent* PatchPortraitsEvt = MakeCustomEvt(TEXT("PatchClawPortraits"));
		UK2Node_CustomEvent* ReassertPortraitsEvt = MakeCustomEvt(TEXT("ReassertClawPortraits"));
		UK2Node_CustomEvent* DiscoverWidgetsEvt = MakeCustomEvt(TEXT("DiscoverPortraitWidgets"));
		UK2Node_CustomEvent* CheckWidgetChangeEvt = MakeCustomEvt(TEXT("CheckPortraitWidgetChange"));
		UK2Node_CustomEvent* RefreshPortraitOptEvt = MakeCustomEvt(TEXT("RefreshPortraitOption"));
		UK2Node_CustomEvent* LogPortraitStatsEvt = MakeCustomEvt(TEXT("LogPortraitStats"));
		UK2Node_CustomEvent* EventQueueEvt = MakeCustomEvt(TEXT("PatchEventQueuePortraits"));
		// Optional parts: Main drops their nodes and builds on if BP_MapLoad does not compile with them.
		TArray<UEdGraphNode*> TitheNodes;
		TArray<UEdGraphNode*> DiscountNodes;
		UK2Node_CustomEvent* TitheEvt = MakeCustomEvt(TEXT("PatchTitheCards"));
		UK2Node_CustomEvent* DiscEvt = MakeCustomEvt(TEXT("ApplyMuralDiscount"));
		// The 5 s loop runs RegardLoop, which asks for ApplyMuralDiscount: a one-shot timer by the same name (ApplyHouseN's
		// 0.2 s, a tithe choice) would otherwise replace the loop and stop the recount until the next Claw is applied.
		UK2Node_CustomEvent* RegardLoopEvt = MakeCustomEvt(TEXT("RegardLoop"));
		TitheNodes.Add(TitheEvt);
		DiscountNodes.Add(DiscEvt);
		TArray<UEdGraphNode*> TitheLogNodes;
		UK2Node_CustomEvent* TitheLogEvt = bTitheLog ? MakeCustomEvt(TEXT("TitheRegard")) : nullptr;
		if (bTitheLog) TitheLogNodes.Add(TitheLogEvt);
		// The Claws' island missions (1.5): two optional parts, so a failing State write drops only the renames.
		TArray<UEdGraphNode*> MissionNodes;
		TArray<UEdGraphNode*> MissionNameNodes;
		// The ports' docks (1.7.1): an optional part of its own, so a failing write drops only the docks.
		TArray<UEdGraphNode*> PortDockNodes;
		// The supply weasel's crates (1.5): the crate swap and the offers log are two optional parts.
		TArray<UEdGraphNode*> WeaselNodes;
		TArray<UEdGraphNode*> WeaselLogNodes;
		// The survivor traits (test build only): one optional part, dropped first if it breaks the compile.
		TArray<UEdGraphNode*> TraitNodes;
		// The placeholder tavern (tavern step 3): one optional part, dropped first if it breaks the compile.
		TArray<UEdGraphNode*> TavernNodes;
		TArray<UEdGraphNode*> ShipNodes;
		TArray<UEdGraphNode*> FavourNodes;
		UK2Node_CustomEvent* MissionStartEvts[3];
		UK2Node_CustomEvent* MissionPollEvts[3];
		UK2Node_CustomEvent* MissionRenameEvts[3];
		UK2Node_CustomEvent* PortDockEvts[3];
		for (int32 MC = 0; MC < 3; ++MC)
		{
			MissionStartEvts[MC] = MakeCustomEvt(FName(*FString::Printf(TEXT("RcMissionStart_%d"), MC)));
			MissionPollEvts[MC] = MakeCustomEvt(FName(*FString::Printf(TEXT("RcMissionPoll_%d"), MC)));
			MissionRenameEvts[MC] = MakeCustomEvt(FName(*FString::Printf(TEXT("RcMissionRename_%d"), MC)));
			MissionNodes.Add(MissionStartEvts[MC]);
			MissionNodes.Add(MissionPollEvts[MC]);
			MissionNameNodes.Add(MissionRenameEvts[MC]);
			PortDockEvts[MC] = MakeCustomEvt(FName(*FString::Printf(TEXT("RcPortDock_%d"), MC)));
			PortDockNodes.Add(PortDockEvts[MC]);
		}
		UK2Node_CustomEvent* DispatchEvt = MakeCustomEvt(TEXT("DispatchActiveHouse"));
		UK2Node_CustomEvent* ReaddLangEvt = MakeCustomEvt(TEXT("ReaddActiveLanguage"));
		UK2Node_CustomEvent* ApplyLangEvt = MakeCustomEvt(TEXT("ApplyLanguage"));
		UK2Node_CustomEvent* SaveLoadedEvt = MakeCustomEvt(TEXT("OnSaveLoaded"));
		UK2Node_CustomEvent* TimerEvt = MakeCustomEvt(TEXT("OnTimerTick"));
		UK2Node_CustomEvent* SaveLoadFallbackEvt = MakeCustomEvt(TEXT("SaveLoadFallback"));

		UK2Node_Event* TickEvt = NewObject<UK2Node_Event>(Graph);
		TickEvt->EventReference.SetExternalMember(FName("ReceiveTick"), AActor::StaticClass());
		TickEvt->bOverrideFunction = true;
		Graph->AddNode(TickEvt, false, false);
		TickEvt->CreateNewGuid();
		TickEvt->PostPlacedNewNode();
		TickEvt->AllocateDefaultPins();

		FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(BP);
		FKismetEditorUtilities::CompileBlueprint(BP, EBlueprintCompileOptions::RegenerateSkeletonOnly | EBlueprintCompileOptions::SkipGarbageCollection);

		// --- Wire ReaddActiveLanguage: rebuilds the game's word map after ApplyHouseN adds the house strings ---
		WireReaddActiveLanguage(Graph, Schema, ModApiClass, ReaddLangEvt);

		// --- Wire HideEnvoyCard: if (IsValid(ActiveCardWidget)) { ActiveCardWidget->RemoveFromParent(); ActiveCardWidget = nullptr; } ---
		{
			UEdGraphPin* HExec = FindPinCI(HideCardEvt, UEdGraphSchema_K2::PN_Then.ToString(), EGPD_Output);
			UK2Node_CallFunction* IsVal = MakeCall(Graph, UKismetSystemLibrary::StaticClass()->FindFunctionByName(TEXT("IsValid")));
			Schema->TryCreateConnection(MakeVarGet(TEXT("ActiveCardWidget")), FindPinCI(IsVal, TEXT("Object"), EGPD_Input));
			UK2Node_IfThenElse* Br = MakeBranch();
			Schema->TryCreateConnection(FindPinCI(IsVal, TEXT("ReturnValue"), EGPD_Output), Br->GetConditionPin());
			HExec->MakeLinkTo(Br->GetExecPin());

			UEdGraphPin* TExec = Br->GetThenPin();
			UK2Node_CallFunction* Rem = MakeCall(Graph, UWidget::StaticClass()->FindFunctionByName(TEXT("RemoveFromParent")));
			Schema->TryCreateConnection(MakeVarGet(TEXT("ActiveCardWidget")), FindPinCI(Rem, UEdGraphSchema_K2::PN_Self.ToString(), EGPD_Input));
			LinkExec(TExec, Rem);

			UK2Node_VariableSet* ClearW = MakeVarSet(TEXT("ActiveCardWidget"));
			LinkExec(TExec, ClearW);
		}

		// --- Wire UpdateTaxDossier: shows larger WBP_TaxDossier_[DisplayedHouse] on the left when Upcoming Taxes screen is open ---
		{
			UEdGraphPin* DExec = FindPinCI(UpdateTaxDossierEvt, UEdGraphSchema_K2::PN_Then.ToString(), EGPD_Output);
			UEdGraphPin* SelfPin = FindPinCI(MakeSelf(Graph), UEdGraphSchema_K2::PN_Self.ToString(), EGPD_Output);

			// 1.6.3: no Claw dossier for the base game's tax collector: treated as closed, so one already up is removed.
			UK2Node_CallFunction* NotCollD = MakeCall(Graph, UKismetMathLibrary::StaticClass()->FindFunctionByName(TEXT("Not_PreBool")));
			Schema->TryCreateConnection(MakeVarGet(TEXT("bCollectorVisit")), FindPinCI(NotCollD, TEXT("A"), EGPD_Input));
			UK2Node_CallFunction* OpenAnd = MakeCall(Graph, UKismetMathLibrary::StaticClass()->FindFunctionByName(TEXT("BooleanAND")));
			Schema->TryCreateConnection(MakeVarGet(TEXT("bTaxViewOpen")), FindPinCI(OpenAnd, TEXT("A"), EGPD_Input));
			Schema->TryCreateConnection(FindPinCI(NotCollD, TEXT("ReturnValue"), EGPD_Output), FindPinCI(OpenAnd, TEXT("B"), EGPD_Input));
			UK2Node_IfThenElse* OpenBr = MakeBranch();
			Schema->TryCreateConnection(FindPinCI(OpenAnd, TEXT("ReturnValue"), EGPD_Output), OpenBr->GetConditionPin());
			DExec->MakeLinkTo(OpenBr->GetExecPin());

			// Closed -> remove if valid
			UEdGraphPin* CloseExec = OpenBr->GetElsePin();
			UK2Node_CallFunction* IsValClose = MakeCall(Graph, UKismetSystemLibrary::StaticClass()->FindFunctionByName(TEXT("IsValid")));
			Schema->TryCreateConnection(MakeVarGet(TEXT("ActiveTaxDossierWidget")), FindPinCI(IsValClose, TEXT("Object"), EGPD_Input));
			UK2Node_IfThenElse* RemCloseBr = MakeBranch();
			Schema->TryCreateConnection(FindPinCI(IsValClose, TEXT("ReturnValue"), EGPD_Output), RemCloseBr->GetConditionPin());
			CloseExec->MakeLinkTo(RemCloseBr->GetExecPin());
			UEdGraphPin* DoRemClose = RemCloseBr->GetThenPin();
			UK2Node_CallFunction* RemClose = MakeCall(Graph, UWidget::StaticClass()->FindFunctionByName(TEXT("RemoveFromParent")));
			Schema->TryCreateConnection(MakeVarGet(TEXT("ActiveTaxDossierWidget")), FindPinCI(RemClose, UEdGraphSchema_K2::PN_Self.ToString(), EGPD_Input));
			LinkExec(DoRemClose, RemClose);
			UK2Node_VariableSet* ClrClose = MakeVarSet(TEXT("ActiveTaxDossierWidget"));
			LinkExec(DoRemClose, ClrClose);
			UK2Node_VariableSet* ClrHouse = MakeVarSet(TEXT("ActiveTaxDossierHouse"));
			Schema->TrySetDefaultValue(*FindPinCI(ClrHouse, TEXT("ActiveTaxDossierHouse"), EGPD_Input), TEXT("-1"));
			LinkExec(DoRemClose, ClrHouse);

			// Open -> if (!IsValid(ActiveTaxDossierWidget) || ActiveTaxDossierHouse != DisplayedHouse) recreate
			UEdGraphPin* OpenExec = OpenBr->GetThenPin();
			UK2Node_CallFunction* IsValOpen = MakeCall(Graph, UKismetSystemLibrary::StaticClass()->FindFunctionByName(TEXT("IsValid")));
			Schema->TryCreateConnection(MakeVarGet(TEXT("ActiveTaxDossierWidget")), FindPinCI(IsValOpen, TEXT("Object"), EGPD_Input));
			UK2Node_CallFunction* NotValOpen = MakeCall(Graph, UKismetMathLibrary::StaticClass()->FindFunctionByName(TEXT("Not_PreBool")));
			Schema->TryCreateConnection(FindPinCI(IsValOpen, TEXT("ReturnValue"), EGPD_Output), FindPinCI(NotValOpen, TEXT("A"), EGPD_Input));
			UK2Node_CallFunction* DiffHouse = MakeCall(Graph, UKismetMathLibrary::StaticClass()->FindFunctionByName(TEXT("NotEqual_IntInt")));
			Schema->TryCreateConnection(MakeVarGet(TEXT("ActiveTaxDossierHouse")), FindPinCI(DiffHouse, TEXT("A"), EGPD_Input));
			Schema->TryCreateConnection(MakeVarGet(TEXT("DisplayedHouse")), FindPinCI(DiffHouse, TEXT("B"), EGPD_Input));
			UK2Node_CallFunction* NeedRebuild = MakeCall(Graph, UKismetMathLibrary::StaticClass()->FindFunctionByName(TEXT("BooleanOR")));
			Schema->TryCreateConnection(FindPinCI(NotValOpen, TEXT("ReturnValue"), EGPD_Output), FindPinCI(NeedRebuild, TEXT("A"), EGPD_Input));
			Schema->TryCreateConnection(FindPinCI(DiffHouse, TEXT("ReturnValue"), EGPD_Output), FindPinCI(NeedRebuild, TEXT("B"), EGPD_Input));

			UK2Node_IfThenElse* RebuildBr = MakeBranch();
			Schema->TryCreateConnection(FindPinCI(NeedRebuild, TEXT("ReturnValue"), EGPD_Output), RebuildBr->GetConditionPin());
			OpenExec->MakeLinkTo(RebuildBr->GetExecPin());

			UEdGraphPin* DoReb = RebuildBr->GetThenPin();
			UK2Node_CallFunction* IsOldVal = MakeCall(Graph, UKismetSystemLibrary::StaticClass()->FindFunctionByName(TEXT("IsValid")));
			Schema->TryCreateConnection(MakeVarGet(TEXT("ActiveTaxDossierWidget")), FindPinCI(IsOldVal, TEXT("Object"), EGPD_Input));
			UK2Node_IfThenElse* RemOldBr = MakeBranch();
			Schema->TryCreateConnection(FindPinCI(IsOldVal, TEXT("ReturnValue"), EGPD_Output), RemOldBr->GetConditionPin());
			DoReb->MakeLinkTo(RemOldBr->GetExecPin());
			UEdGraphPin* DoRemOld = RemOldBr->GetThenPin();
			UK2Node_CallFunction* RemOld = MakeCall(Graph, UWidget::StaticClass()->FindFunctionByName(TEXT("RemoveFromParent")));
			Schema->TryCreateConnection(MakeVarGet(TEXT("ActiveTaxDossierWidget")), FindPinCI(RemOld, UEdGraphSchema_K2::PN_Self.ToString(), EGPD_Input));
			LinkExec(DoRemOld, RemOld);

			UK2Node_VariableSet* MergeOld = MakeVarSet(TEXT("LoopIdxC"));
			Schema->TrySetDefaultValue(*FindPinCI(MergeOld, TEXT("LoopIdxC"), EGPD_Input), TEXT("0"));
			UEdGraphPin* MergeOldIn = FindPinCI(MergeOld, UEdGraphSchema_K2::PN_Execute.ToString(), EGPD_Input);
			DoRemOld->MakeLinkTo(MergeOldIn);
			RemOldBr->GetElsePin()->MakeLinkTo(MergeOldIn);
			DoReb = FindPinCI(MergeOld, UEdGraphSchema_K2::PN_Then.ToString(), EGPD_Output);

			UK2Node_CallFunction* GetPC = MakeCall(Graph, UGameplayStatics::StaticClass()->FindFunctionByName(TEXT("GetPlayerController")));
			Schema->TryCreateConnection(SelfPin, FindPinCI(GetPC, TEXT("WorldContextObject"), EGPD_Input));
			Schema->TrySetDefaultValue(*FindPinCI(GetPC, TEXT("PlayerIndex"), EGPD_Input), TEXT("0"));

			auto EmitSpawnDossier = [&](UEdGraphPin*& BranchExec, UWidgetBlueprint* DossierWbp, int32 HouseIdx) {
				UK2Node_CallFunction* CreateW = MakeCall(Graph, UWidgetBlueprintLibrary::StaticClass()->FindFunctionByName(TEXT("Create")));
				Schema->TryCreateConnection(SelfPin, FindPinCI(CreateW, TEXT("WorldContextObject"), EGPD_Input));
				Schema->TryCreateConnection(FindPinCI(GetPC, TEXT("ReturnValue"), EGPD_Output), FindPinCI(CreateW, TEXT("OwningPlayer"), EGPD_Input));
				FindPinCI(CreateW, TEXT("WidgetType"), EGPD_Input)->DefaultObject = DossierWbp->GeneratedClass;
				LinkExec(BranchExec, CreateW);
				UEdGraphPin* NewWPin = FindPinCI(CreateW, TEXT("ReturnValue"), EGPD_Output);

				UK2Node_VariableSet* SaveW = MakeVarSet(TEXT("ActiveTaxDossierWidget"));
				Schema->TryCreateConnection(NewWPin, FindPinCI(SaveW, TEXT("ActiveTaxDossierWidget"), EGPD_Input));
				LinkExec(BranchExec, SaveW);

				UK2Node_VariableSet* SaveH = MakeVarSet(TEXT("ActiveTaxDossierHouse"));
				Schema->TryCreateConnection(MakeVarGet(TEXT("DisplayedHouse")), FindPinCI(SaveH, TEXT("ActiveTaxDossierHouse"), EGPD_Input));
				LinkExec(BranchExec, SaveH);

				UK2Node_CallFunction* AddVP = MakeCall(Graph, UUserWidget::StaticClass()->FindFunctionByName(TEXT("AddToViewport")));
				Schema->TryCreateConnection(NewWPin, FindPinCI(AddVP, UEdGraphSchema_K2::PN_Self.ToString(), EGPD_Input));
				Schema->TrySetDefaultValue(*FindPinCI(AddVP, TEXT("ZOrder"), EGPD_Input), TEXT("5"));
				LinkExec(BranchExec, AddVP);

				// Regard line: RcRegard_<house> (set by UpdateRegard) into the dossier's RegardTxt.
				if (FindFProperty<FObjectProperty>(DossierWbp->GeneratedClass, TEXT("RegardTxt")))
				{
					UK2Node_DynamicCast* CastD = NewObject<UK2Node_DynamicCast>(Graph);
					CastD->TargetType = DossierWbp->GeneratedClass;
					Graph->AddNode(CastD, false, false);
					CastD->CreateNewGuid();
					CastD->PostPlacedNewNode();
					CastD->SetPurity(true);
					CastD->AllocateDefaultPins();
					Schema->TryCreateConnection(NewWPin, FindPinCI(CastD, UEdGraphSchema_K2::PN_ObjectToCast.ToString(), EGPD_Input));
					UEdGraphPin* DObj = nullptr;
					for (UEdGraphPin* P : CastD->Pins) { if (P && P->Direction == EGPD_Output && P->PinType.PinCategory == UEdGraphSchema_K2::PC_Object) { DObj = P; break; } }
					UK2Node_VariableGet* GetRT = NewObject<UK2Node_VariableGet>(Graph);
					GetRT->VariableReference.SetExternalMember(TEXT("RegardTxt"), DossierWbp->GeneratedClass);
					Graph->AddNode(GetRT, false, false);
					GetRT->CreateNewGuid();
					GetRT->PostPlacedNewNode();
					GetRT->AllocateDefaultPins();
					Schema->TryCreateConnection(DObj, GetRT->FindPin(UEdGraphSchema_K2::PN_Self, EGPD_Input));
					UK2Node_CallFunction* S2T = MakeCall(Graph, UKismetTextLibrary::StaticClass()->FindFunctionByName(TEXT("Conv_StringToText")));
					Schema->TryCreateConnection(MakeVarGet(*FString::Printf(TEXT("RcRegard_%d"), HouseIdx)), FindPinCI(S2T, TEXT("InString"), EGPD_Input));
					UK2Node_CallFunction* SetT = MakeCall(Graph, UTextBlock::StaticClass()->FindFunctionByName(TEXT("SetText")));
					Schema->TryCreateConnection(GetRT->FindPin(TEXT("RegardTxt"), EGPD_Output), FindPinCI(SetT, UEdGraphSchema_K2::PN_Self.ToString(), EGPD_Input));
					Schema->TryCreateConnection(FindPinCI(S2T, TEXT("ReturnValue"), EGPD_Output), FindPinCI(SetT, TEXT("InText"), EGPD_Input));
					LinkExec(BranchExec, SetT);
					// The Regard bonus line (RcDiscLine, for the collecting Claw) into RegardGoldTxt
					if (FindFProperty<FObjectProperty>(DossierWbp->GeneratedClass, TEXT("RegardGoldTxt")))
					{
						UK2Node_VariableGet* GetGT = NewObject<UK2Node_VariableGet>(Graph);
						GetGT->VariableReference.SetExternalMember(TEXT("RegardGoldTxt"), DossierWbp->GeneratedClass);
						Graph->AddNode(GetGT, false, false);
						GetGT->CreateNewGuid();
						GetGT->PostPlacedNewNode();
						GetGT->AllocateDefaultPins();
						Schema->TryCreateConnection(DObj, GetGT->FindPin(UEdGraphSchema_K2::PN_Self, EGPD_Input));
						UK2Node_CallFunction* S2T2 = MakeCall(Graph, UKismetTextLibrary::StaticClass()->FindFunctionByName(TEXT("Conv_StringToText")));
						Schema->TryCreateConnection(MakeVarGet(TEXT("RcDiscLine")), FindPinCI(S2T2, TEXT("InString"), EGPD_Input));
						UK2Node_CallFunction* SetT2 = MakeCall(Graph, UTextBlock::StaticClass()->FindFunctionByName(TEXT("SetText")));
						Schema->TryCreateConnection(GetGT->FindPin(TEXT("RegardGoldTxt"), EGPD_Output), FindPinCI(SetT2, UEdGraphSchema_K2::PN_Self.ToString(), EGPD_Input));
						Schema->TryCreateConnection(FindPinCI(S2T2, TEXT("ReturnValue"), EGPD_Output), FindPinCI(SetT2, TEXT("InText"), EGPD_Input));
						LinkExec(BranchExec, SetT2);
					}
				}
				else UE_LOG(LogRoyalClawsBuild, Warning, TEXT("Dossier %d: no RegardTxt, regard line skipped"), HouseIdx);
			};

			UK2Node_CallFunction* Eq0 = MakeCall(Graph, UKismetMathLibrary::StaticClass()->FindFunctionByName(TEXT("EqualEqual_IntInt")));
			Schema->TryCreateConnection(MakeVarGet(TEXT("DisplayedHouse")), FindPinCI(Eq0, TEXT("A"), EGPD_Input));
			Schema->TrySetDefaultValue(*FindPinCI(Eq0, TEXT("B"), EGPD_Input), TEXT("0"));
			UK2Node_IfThenElse* Br0 = MakeBranch();
			Schema->TryCreateConnection(FindPinCI(Eq0, TEXT("ReturnValue"), EGPD_Output), Br0->GetConditionPin());
			DoReb->MakeLinkTo(Br0->GetExecPin());
			UEdGraphPin* T0 = Br0->GetThenPin();
			EmitSpawnDossier(T0, TaxDossiers[0], 0);

			UK2Node_CallFunction* Eq1 = MakeCall(Graph, UKismetMathLibrary::StaticClass()->FindFunctionByName(TEXT("EqualEqual_IntInt")));
			Schema->TryCreateConnection(MakeVarGet(TEXT("DisplayedHouse")), FindPinCI(Eq1, TEXT("A"), EGPD_Input));
			Schema->TrySetDefaultValue(*FindPinCI(Eq1, TEXT("B"), EGPD_Input), TEXT("1"));
			UK2Node_IfThenElse* Br1 = MakeBranch();
			Schema->TryCreateConnection(FindPinCI(Eq1, TEXT("ReturnValue"), EGPD_Output), Br1->GetConditionPin());
			Br0->GetElsePin()->MakeLinkTo(Br1->GetExecPin());
			UEdGraphPin* T1 = Br1->GetThenPin();
			EmitSpawnDossier(T1, TaxDossiers[1], 1);

			UEdGraphPin* T2 = Br1->GetElsePin();
			EmitSpawnDossier(T2, TaxDossiers[2], 2);
		}

		// --- Wire ShowEnvoyCard: queue EnvoyNotif_[DisplayedHouse] on AArcoSystems::m_pendingMailNotifs, so the game
		//     shows the envoy in its own notification modal (title, Claw icon, body, Close) instead of a custom card ---
		{
			UEdGraphPin* SExec = FindPinCI(ShowCardEvt, UEdGraphSchema_K2::PN_Then.ToString(), EGPD_Output);
			UEdGraphPin* SelfPin = nullptr;
			UEdGraphPin* ApiPin = nullptr;
			EmitGetModApi(Graph, ModApiClass, SExec, SelfPin, ApiPin);
			// Mod option RoyalClaws-Notice = "Off": queue nothing. Read here because the notice is rare.
			{
				UK2Node_CallFunction* ReadNotice = MakeModApiCall(Graph, ModApiClass, TEXT("ReadModOptionValue"), ApiPin, SelfPin);
				Schema->TrySetDefaultValue(*FindPinCI(ReadNotice, TEXT("optionId"), EGPD_Input), TEXT("RoyalClaws-Notice"));
				Schema->TrySetDefaultValue(*FindPinCI(ReadNotice, TEXT("fallbackValue"), EGPD_Input), TEXT("On"));
				LinkExec(SExec, ReadNotice);
				UK2Node_CallFunction* NoticeOn = MakeCall(Graph, UKismetStringLibrary::StaticClass()->FindFunctionByName(TEXT("NotEqual_StrStr")));
				Schema->TryCreateConnection(FindPinCI(ReadNotice, TEXT("ReturnValue"), EGPD_Output), FindPinCI(NoticeOn, TEXT("A"), EGPD_Input));
				Schema->TrySetDefaultValue(*FindPinCI(NoticeOn, TEXT("B"), EGPD_Input), TEXT("Off"));
				UK2Node_IfThenElse* NoticeBr = MakeBranch();
				Schema->TryCreateConnection(FindPinCI(NoticeOn, TEXT("ReturnValue"), EGPD_Output), NoticeBr->GetConditionPin());
				SExec->MakeLinkTo(NoticeBr->GetExecPin());
				SExec = NoticeBr->GetThenPin();
			}
			FProperty* EnvMailProp = ArcoSystemsClass->FindPropertyByName(TEXT("m_pendingMailNotifs"));
			const bool bEnvMailWritable = EnvMailProp && EnvMailProp->HasAnyPropertyFlags(CPF_BlueprintVisible) && !EnvMailProp->HasAnyPropertyFlags(CPF_BlueprintReadOnly);
			if (MailStyleNotifStruct && bEnvMailWritable)
			{
				UK2Node_CallFunction* GetSys = MakeCall(Graph, UGameplayStatics::StaticClass()->FindFunctionByName(TEXT("GetActorOfClass")));
				Schema->TryCreateConnection(SelfPin, FindPinCI(GetSys, TEXT("WorldContextObject"), EGPD_Input));
				FindPinCI(GetSys, TEXT("ActorClass"), EGPD_Input)->DefaultObject = ArcoSystemsClass;
				if (GetSys->FindPin(UEdGraphSchema_K2::PN_Execute))
				{
					LinkExec(SExec, GetSys);
				}

				UK2Node_DynamicCast* CastSys = NewObject<UK2Node_DynamicCast>(Graph);
				CastSys->TargetType = ArcoSystemsClass;
				Graph->AddNode(CastSys, false, false);
				CastSys->CreateNewGuid();
				CastSys->PostPlacedNewNode();
				CastSys->SetPurity(false);
				CastSys->AllocateDefaultPins();
				check(Schema->TryCreateConnection(FindPinCI(GetSys, TEXT("ReturnValue"), EGPD_Output), FindPinCI(CastSys, UEdGraphSchema_K2::PN_ObjectToCast.ToString(), EGPD_Input)));
				SExec->MakeLinkTo(FindPinCI(CastSys, UEdGraphSchema_K2::PN_Execute.ToString(), EGPD_Input));
				SExec = FindPinCI(CastSys, UEdGraphSchema_K2::PN_CastSucceeded.ToString(), EGPD_Output);

				UEdGraphPin* EnvSysPin = nullptr;
				for (UEdGraphPin* P : CastSys->Pins)
				{
					if (P && P->Direction == EGPD_Output && P->PinType.PinCategory == UEdGraphSchema_K2::PC_Object)
					{
						EnvSysPin = P;
						break;
					}
				}
				check(EnvSysPin);

				UK2Node_VariableGet* GetEnvMailArr = NewObject<UK2Node_VariableGet>(Graph);
				GetEnvMailArr->VariableReference.SetFromField<FProperty>(EnvMailProp, false);
				Graph->AddNode(GetEnvMailArr, false, false);
				GetEnvMailArr->CreateNewGuid();
				GetEnvMailArr->PostPlacedNewNode();
				GetEnvMailArr->AllocateDefaultPins();
				Schema->TryCreateConnection(EnvSysPin, FindPinCI(GetEnvMailArr, UEdGraphSchema_K2::PN_Self.ToString(), EGPD_Input));
				UEdGraphPin* EnvMailArrOut = FindPinCI(GetEnvMailArr, TEXT("m_pendingMailNotifs"), EGPD_Output);

				auto EmitAddEnvoy = [&](UEdGraphPin*& BranchExec, const FName& NotifVarName) {
					UK2Node_CallArrayFunction* AddMail = NewObject<UK2Node_CallArrayFunction>(Graph);
					AddMail->SetFromFunction(UKismetArrayLibrary::StaticClass()->FindFunctionByName(TEXT("Array_Add")));
					Graph->AddNode(AddMail, false, false);
					AddMail->CreateNewGuid();
					AddMail->PostPlacedNewNode();
					AddMail->AllocateDefaultPins();
					check(Schema->TryCreateConnection(EnvMailArrOut, FindPinCI(AddMail, TEXT("TargetArray"), EGPD_Input)));
					check(Schema->TryCreateConnection(MakeVarGet(NotifVarName), FindPinCI(AddMail, TEXT("NewItem"), EGPD_Input)));
					LinkExec(BranchExec, AddMail);
				};

				UK2Node_CallFunction* Eq0 = MakeCall(Graph, UKismetMathLibrary::StaticClass()->FindFunctionByName(TEXT("EqualEqual_IntInt")));
				Schema->TryCreateConnection(MakeVarGet(TEXT("DisplayedHouse")), FindPinCI(Eq0, TEXT("A"), EGPD_Input));
				Schema->TrySetDefaultValue(*FindPinCI(Eq0, TEXT("B"), EGPD_Input), TEXT("0"));
				UK2Node_IfThenElse* Br0 = MakeBranch();
				Schema->TryCreateConnection(FindPinCI(Eq0, TEXT("ReturnValue"), EGPD_Output), Br0->GetConditionPin());
				SExec->MakeLinkTo(Br0->GetExecPin());
				UEdGraphPin* T0 = Br0->GetThenPin();
				EmitAddEnvoy(T0, TEXT("EnvoyNotif_0"));

				UK2Node_CallFunction* Eq1 = MakeCall(Graph, UKismetMathLibrary::StaticClass()->FindFunctionByName(TEXT("EqualEqual_IntInt")));
				Schema->TryCreateConnection(MakeVarGet(TEXT("DisplayedHouse")), FindPinCI(Eq1, TEXT("A"), EGPD_Input));
				Schema->TrySetDefaultValue(*FindPinCI(Eq1, TEXT("B"), EGPD_Input), TEXT("1"));
				UK2Node_IfThenElse* Br1 = MakeBranch();
				Schema->TryCreateConnection(FindPinCI(Eq1, TEXT("ReturnValue"), EGPD_Output), Br1->GetConditionPin());
				Br0->GetElsePin()->MakeLinkTo(Br1->GetExecPin());
				UEdGraphPin* T1 = Br1->GetThenPin();
				EmitAddEnvoy(T1, TEXT("EnvoyNotif_1"));
				UEdGraphPin* T2 = Br1->GetElsePin();
				EmitAddEnvoy(T2, TEXT("EnvoyNotif_2"));
				UE_LOG(LogRoyalClawsBuild, Display, TEXT("Wired ShowEnvoyCard onto the native notification modal (m_pendingMailNotifs)"));
			}
			else
			{
				UE_LOG(LogRoyalClawsBuild, Warning, TEXT("ShowEnvoyCard has no native modal (MailStruct=%p Prop=%p): the envoy notice is skipped"), MailStyleNotifStruct, EnvMailProp);
			}
		}

		// --- Wire UpdateShipLivery: paints both Harbor BP_TaxBarge (Sails + Hull) and Ocean BP_Ship_TaxCollector + Claw escorts ---
		//     Skipped while LiveryLockTicks > 0 (25s after departure so departing ships keep their colors while sailing off)
		[&]() // own function, so Main stays under the compiler size limit (C4883)
		{
			UEdGraphPin* LExec = FindPinCI(ShipLiveryEvt, UEdGraphSchema_K2::PN_Then.ToString(), EGPD_Output);
			UEdGraphPin* SelfPin = FindPinCI(MakeSelf(Graph), UEdGraphSchema_K2::PN_Self.ToString(), EGPD_Output);

			UK2Node_CallFunction* LockLe0 = MakeCall(Graph, UKismetMathLibrary::StaticClass()->FindFunctionByName(TEXT("LessEqual_IntInt")));
			Schema->TryCreateConnection(MakeVarGet(TEXT("LiveryLockTicks")), FindPinCI(LockLe0, TEXT("A"), EGPD_Input));
			Schema->TrySetDefaultValue(*FindPinCI(LockLe0, TEXT("B"), EGPD_Input), TEXT("0"));

			UK2Node_IfThenElse* LockBr = MakeBranch();
			Schema->TryCreateConnection(FindPinCI(LockLe0, TEXT("ReturnValue"), EGPD_Output), LockBr->GetConditionPin());
			LExec->MakeLinkTo(LockBr->GetExecPin());
			LExec = LockBr->GetThenPin();

			// Part A: Harbor ABoat actors (BP_TaxBarge)
			UK2Node_CallFunction* GetBoats = MakeCall(Graph, UGameplayStatics::StaticClass()->FindFunctionByName(TEXT("GetAllActorsOfClass")));
			Schema->TryCreateConnection(SelfPin, FindPinCI(GetBoats, TEXT("WorldContextObject"), EGPD_Input));
			FindPinCI(GetBoats, TEXT("ActorClass"), EGPD_Input)->DefaultObject = BoatClass;
			LinkExec(LExec, GetBoats);

			UK2Node_VariableSet* SaveBoats = MakeVarSet(TEXT("TempActors"));
			Schema->TryCreateConnection(FindPinCI(GetBoats, TEXT("OutActors"), EGPD_Output), FindPinCI(SaveBoats, TEXT("TempActors"), EGPD_Input));
			LinkExec(LExec, SaveBoats);

			EmitForEachVarArray(LExec, TEXT("TempActors"), TEXT("LoopIdxA"), [&](UEdGraphPin*& BoatExec, UEdGraphPin* BoatPin) {
				UK2Node_CallFunction* BoatName = MakeCall(Graph, UKismetSystemLibrary::StaticClass()->FindFunctionByName(TEXT("GetObjectName")));
				Schema->TryCreateConnection(BoatPin, FindPinCI(BoatName, TEXT("Object"), EGPD_Input));

				UK2Node_CallFunction* IsTaxBarge = MakeCall(Graph, UKismetStringLibrary::StaticClass()->FindFunctionByName(TEXT("Contains")));
				Schema->TryCreateConnection(FindPinCI(BoatName, TEXT("ReturnValue"), EGPD_Output), FindPinCI(IsTaxBarge, TEXT("SearchIn"), EGPD_Input));
				Schema->TrySetDefaultValue(*FindPinCI(IsTaxBarge, TEXT("Substring"), EGPD_Input), TEXT("TaxBarge"));

				UK2Node_IfThenElse* BargeBr = MakeBranch();
				Schema->TryCreateConnection(FindPinCI(IsTaxBarge, TEXT("ReturnValue"), EGPD_Output), BargeBr->GetConditionPin());
				BoatExec->MakeLinkTo(BargeBr->GetExecPin());
				UEdGraphPin* TBarge = BargeBr->GetThenPin();

				UK2Node_CallFunction* GetMeshes = MakeCall(Graph, AActor::StaticClass()->FindFunctionByName(TEXT("K2_GetComponentsByClass")));
				Schema->TryCreateConnection(BoatPin, FindPinCI(GetMeshes, UEdGraphSchema_K2::PN_Self.ToString(), EGPD_Input));
				FindPinCI(GetMeshes, TEXT("ComponentClass"), EGPD_Input)->DefaultObject = UStaticMeshComponent::StaticClass();
				if (GetMeshes->FindPin(UEdGraphSchema_K2::PN_Execute)) LinkExec(TBarge, GetMeshes);

				UK2Node_VariableSet* SaveComps = MakeVarSet(TEXT("TempComps"));
				Schema->TryCreateConnection(FindPinCI(GetMeshes, TEXT("ReturnValue"), EGPD_Output), FindPinCI(SaveComps, TEXT("TempComps"), EGPD_Input));
				LinkExec(TBarge, SaveComps);

				// Pass 1: if CachedClawSailMat is not yet captured, grab M_ShipOfTheLine_ClawSail from Boat3 (SM_ShipOfTheLine_Sails)!
				EmitForEachVarArray(TBarge, TEXT("TempComps"), TEXT("LoopIdxB"), [&](UEdGraphPin*& P1Exec, UEdGraphPin* CompPin) {
					UK2Node_CallFunction* HasMat = MakeCall(Graph, UKismetSystemLibrary::StaticClass()->FindFunctionByName(TEXT("IsValid")));
					Schema->TryCreateConnection(MakeVarGet(TEXT("CachedClawSailMat")), FindPinCI(HasMat, TEXT("Object"), EGPD_Input));
					UK2Node_IfThenElse* NeedMatBr = MakeBranch();
					Schema->TryCreateConnection(FindPinCI(HasMat, TEXT("ReturnValue"), EGPD_Output), NeedMatBr->GetConditionPin());
					P1Exec->MakeLinkTo(NeedMatBr->GetExecPin());

					UEdGraphPin* GrabExec = NeedMatBr->GetElsePin();
					UK2Node_DynamicCast* CastSMC = NewObject<UK2Node_DynamicCast>(Graph);
					CastSMC->TargetType = UStaticMeshComponent::StaticClass();
					Graph->AddNode(CastSMC, false, false);
					CastSMC->CreateNewGuid();
					CastSMC->PostPlacedNewNode();
					CastSMC->SetPurity(false);
					CastSMC->AllocateDefaultPins();
					Schema->TryCreateConnection(CompPin, FindPinCI(CastSMC, UEdGraphSchema_K2::PN_ObjectToCast.ToString(), EGPD_Input));
					GrabExec->MakeLinkTo(FindPinCI(CastSMC, UEdGraphSchema_K2::PN_Execute.ToString(), EGPD_Input));
					UEdGraphPin* CastOkExec = FindPinCI(CastSMC, UEdGraphSchema_K2::PN_CastSucceeded.ToString(), EGPD_Output);
					UEdGraphPin* SMCPin = nullptr;
					for (UEdGraphPin* P : CastSMC->Pins)
					{
						if (P && P->Direction == EGPD_Output && P->PinType.PinCategory == UEdGraphSchema_K2::PC_Object) { SMCPin = P; break; }
					}
					check(SMCPin);

					UK2Node_CallFunction* CName = MakeCall(Graph, UKismetSystemLibrary::StaticClass()->FindFunctionByName(TEXT("GetObjectName")));
					Schema->TryCreateConnection(SMCPin, FindPinCI(CName, TEXT("Object"), EGPD_Input));
					UK2Node_CallFunction* IsSail = MakeCall(Graph, UKismetStringLibrary::StaticClass()->FindFunctionByName(TEXT("Contains")));
					Schema->TryCreateConnection(FindPinCI(CName, TEXT("ReturnValue"), EGPD_Output), FindPinCI(IsSail, TEXT("SearchIn"), EGPD_Input));
					Schema->TrySetDefaultValue(*FindPinCI(IsSail, TEXT("Substring"), EGPD_Input), TEXT("Boat3"));

					UK2Node_IfThenElse* SailBr = MakeBranch();
					Schema->TryCreateConnection(FindPinCI(IsSail, TEXT("ReturnValue"), EGPD_Output), SailBr->GetConditionPin());
					CastOkExec->MakeLinkTo(SailBr->GetExecPin());

					UEdGraphPin* SaveMatExec = SailBr->GetThenPin();
					UK2Node_CallFunction* GetMat0 = MakeCall(Graph, UPrimitiveComponent::StaticClass()->FindFunctionByName(TEXT("GetMaterial")));
					Schema->TryCreateConnection(SMCPin, FindPinCI(GetMat0, UEdGraphSchema_K2::PN_Self.ToString(), EGPD_Input));
					Schema->TrySetDefaultValue(*FindPinCI(GetMat0, TEXT("ElementIndex"), EGPD_Input), TEXT("0"));

					UK2Node_VariableSet* SetSailMat = MakeVarSet(TEXT("CachedClawSailMat"));
					Schema->TryCreateConnection(FindPinCI(GetMat0, TEXT("ReturnValue"), EGPD_Output), FindPinCI(SetSailMat, TEXT("CachedClawSailMat"), EGPD_Input));
					LinkExec(SaveMatExec, SetSailMat);

					// Merge branches cleanly into a no-op sequence via setting LoopIdxC = 0
					UK2Node_VariableSet* MergeNop = MakeVarSet(TEXT("LoopIdxC"));
					Schema->TrySetDefaultValue(*FindPinCI(MergeNop, TEXT("LoopIdxC"), EGPD_Input), TEXT("0"));
					UEdGraphPin* MergeIn = FindPinCI(MergeNop, UEdGraphSchema_K2::PN_Execute.ToString(), EGPD_Input);
					NeedMatBr->GetThenPin()->MakeLinkTo(MergeIn);
					FindPinCI(CastSMC, UEdGraphSchema_K2::PN_CastFailed.ToString(), EGPD_Output)->MakeLinkTo(MergeIn);
					SailBr->GetElsePin()->MakeLinkTo(MergeIn);
					SaveMatExec->MakeLinkTo(MergeIn);
					P1Exec = FindPinCI(MergeNop, UEdGraphSchema_K2::PN_Then.ToString(), EGPD_Output);
				});

				// Pass 2: Tint ONLY Boat3 (Sails -> TargetSailColor) and Boat2 (Hull -> TargetHullColor), leaving Boat4/Boat5 wooden gangplanks untouched!
				UK2Node_CallFunction* MatReady = MakeCall(Graph, UKismetSystemLibrary::StaticClass()->FindFunctionByName(TEXT("IsValid")));
				Schema->TryCreateConnection(MakeVarGet(TEXT("CachedClawSailMat")), FindPinCI(MatReady, TEXT("Object"), EGPD_Input));
				UK2Node_IfThenElse* MatReadyBr = MakeBranch();
				Schema->TryCreateConnection(FindPinCI(MatReady, TEXT("ReturnValue"), EGPD_Output), MatReadyBr->GetConditionPin());
				TBarge->MakeLinkTo(MatReadyBr->GetExecPin());
				UEdGraphPin* DoPaintExec = MatReadyBr->GetThenPin();

				EmitForEachVarArray(DoPaintExec, TEXT("TempComps"), TEXT("LoopIdxC"), [&](UEdGraphPin*& P2Exec, UEdGraphPin* CompPin) {
					UK2Node_DynamicCast* CastSMC = NewObject<UK2Node_DynamicCast>(Graph);
					CastSMC->TargetType = UStaticMeshComponent::StaticClass();
					Graph->AddNode(CastSMC, false, false);
					CastSMC->CreateNewGuid();
					CastSMC->PostPlacedNewNode();
					CastSMC->SetPurity(false);
					CastSMC->AllocateDefaultPins();
					Schema->TryCreateConnection(CompPin, FindPinCI(CastSMC, UEdGraphSchema_K2::PN_ObjectToCast.ToString(), EGPD_Input));
					P2Exec->MakeLinkTo(FindPinCI(CastSMC, UEdGraphSchema_K2::PN_Execute.ToString(), EGPD_Input));
					UEdGraphPin* OkExec = FindPinCI(CastSMC, UEdGraphSchema_K2::PN_CastSucceeded.ToString(), EGPD_Output);
					UEdGraphPin* SMCPin = nullptr;
					for (UEdGraphPin* P : CastSMC->Pins)
					{
						if (P && P->Direction == EGPD_Output && P->PinType.PinCategory == UEdGraphSchema_K2::PC_Object) { SMCPin = P; break; }
					}
					check(SMCPin);

					UK2Node_CallFunction* CName = MakeCall(Graph, UKismetSystemLibrary::StaticClass()->FindFunctionByName(TEXT("GetObjectName")));
					Schema->TryCreateConnection(SMCPin, FindPinCI(CName, TEXT("Object"), EGPD_Input));

					UK2Node_CallFunction* IsHull = MakeCall(Graph, UKismetStringLibrary::StaticClass()->FindFunctionByName(TEXT("Contains")));
					Schema->TryCreateConnection(FindPinCI(CName, TEXT("ReturnValue"), EGPD_Output), FindPinCI(IsHull, TEXT("SearchIn"), EGPD_Input));
					Schema->TrySetDefaultValue(*FindPinCI(IsHull, TEXT("Substring"), EGPD_Input), TEXT("Boat2"));

					UK2Node_CallFunction* IsSailC = MakeCall(Graph, UKismetStringLibrary::StaticClass()->FindFunctionByName(TEXT("Contains")));
					Schema->TryCreateConnection(FindPinCI(CName, TEXT("ReturnValue"), EGPD_Output), FindPinCI(IsSailC, TEXT("SearchIn"), EGPD_Input));
					Schema->TrySetDefaultValue(*FindPinCI(IsSailC, TEXT("Substring"), EGPD_Input), TEXT("Boat3"));

					UK2Node_CallFunction* IsShipPart = MakeCall(Graph, UKismetMathLibrary::StaticClass()->FindFunctionByName(TEXT("BooleanOR")));
					Schema->TryCreateConnection(FindPinCI(IsHull, TEXT("ReturnValue"), EGPD_Output), FindPinCI(IsShipPart, TEXT("A"), EGPD_Input));
					Schema->TryCreateConnection(FindPinCI(IsSailC, TEXT("ReturnValue"), EGPD_Output), FindPinCI(IsShipPart, TEXT("B"), EGPD_Input));

					UK2Node_IfThenElse* PartBr = MakeBranch();
					Schema->TryCreateConnection(FindPinCI(IsShipPart, TEXT("ReturnValue"), EGPD_Output), PartBr->GetConditionPin());
					OkExec->MakeLinkTo(PartBr->GetExecPin());
					UEdGraphPin* PaintPartExec = PartBr->GetThenPin();

					UK2Node_CallFunction* PickCol = MakeCall(Graph, UKismetMathLibrary::StaticClass()->FindFunctionByName(TEXT("SelectColor")));
					Schema->TryCreateConnection(MakeVarGet(TEXT("TargetHullColor")), FindPinCI(PickCol, TEXT("A"), EGPD_Input));
					Schema->TryCreateConnection(MakeVarGet(TEXT("TargetSailColor")), FindPinCI(PickCol, TEXT("B"), EGPD_Input));
					Schema->TryCreateConnection(FindPinCI(IsHull, TEXT("ReturnValue"), EGPD_Output), FindPinCI(PickCol, TEXT("bPickA"), EGPD_Input));
					UEdGraphPin* DesiredColPin = FindPinCI(PickCol, TEXT("ReturnValue"), EGPD_Output);

					// Check if slot 0 is already a UMaterialInstanceDynamic
					UK2Node_CallFunction* CurMat = MakeCall(Graph, UPrimitiveComponent::StaticClass()->FindFunctionByName(TEXT("GetMaterial")));
					Schema->TryCreateConnection(SMCPin, FindPinCI(CurMat, UEdGraphSchema_K2::PN_Self.ToString(), EGPD_Input));
					Schema->TrySetDefaultValue(*FindPinCI(CurMat, TEXT("ElementIndex"), EGPD_Input), TEXT("0"));

					UK2Node_DynamicCast* CastMID = NewObject<UK2Node_DynamicCast>(Graph);
					CastMID->TargetType = UMaterialInstanceDynamic::StaticClass();
					Graph->AddNode(CastMID, false, false);
					CastMID->CreateNewGuid();
					CastMID->PostPlacedNewNode();
					CastMID->SetPurity(false);
					CastMID->AllocateDefaultPins();
					Schema->TryCreateConnection(FindPinCI(CurMat, TEXT("ReturnValue"), EGPD_Output), FindPinCI(CastMID, UEdGraphSchema_K2::PN_ObjectToCast.ToString(), EGPD_Input));
					PaintPartExec->MakeLinkTo(FindPinCI(CastMID, UEdGraphSchema_K2::PN_Execute.ToString(), EGPD_Input));

					UEdGraphPin* ExistMIDPin = nullptr;
					for (UEdGraphPin* P : CastMID->Pins)
					{
						if (P && P->Direction == EGPD_Output && P->PinType.PinCategory == UEdGraphSchema_K2::PC_Object) { ExistMIDPin = P; break; }
					}
					check(ExistMIDPin);

					// Already dynamic -> SetScalarParameterValue("UseTint", 1.0) + SetVectorParameterValue("Tint", DesiredCol)
					UEdGraphPin* HasMIDExec = FindPinCI(CastMID, UEdGraphSchema_K2::PN_CastSucceeded.ToString(), EGPD_Output);
					UK2Node_CallFunction* SetUse1 = MakeCall(Graph, UMaterialInstanceDynamic::StaticClass()->FindFunctionByName(TEXT("SetScalarParameterValue")));
					Schema->TryCreateConnection(ExistMIDPin, FindPinCI(SetUse1, UEdGraphSchema_K2::PN_Self.ToString(), EGPD_Input));
					Schema->TrySetDefaultValue(*FindPinCI(SetUse1, TEXT("ParameterName"), EGPD_Input), TEXT("UseTint"));
					Schema->TrySetDefaultValue(*FindPinCI(SetUse1, TEXT("Value"), EGPD_Input), TEXT("1.0"));
					LinkExec(HasMIDExec, SetUse1);

					UK2Node_CallFunction* SetVec1 = MakeCall(Graph, UMaterialInstanceDynamic::StaticClass()->FindFunctionByName(TEXT("SetVectorParameterValue")));
					Schema->TryCreateConnection(ExistMIDPin, FindPinCI(SetVec1, UEdGraphSchema_K2::PN_Self.ToString(), EGPD_Input));
					Schema->TrySetDefaultValue(*FindPinCI(SetVec1, TEXT("ParameterName"), EGPD_Input), TEXT("Tint"));
					Schema->TryCreateConnection(DesiredColPin, FindPinCI(SetVec1, TEXT("Value"), EGPD_Input));
					LinkExec(HasMIDExec, SetVec1);

					// Not dynamic yet -> CreateDynamicMaterialInstance(0, CachedClawSailMat) -> SetScalarParameterValue("UseTint", 1.0) -> SetVectorParameterValue("Tint", DesiredCol)
					UEdGraphPin* MakeMIDExec = FindPinCI(CastMID, UEdGraphSchema_K2::PN_CastFailed.ToString(), EGPD_Output);
					// 1.6.3: not dynamic yet means it is still the game's own material: keep it for the Tax Collector's
					// visit (RestoreShipLivery), before CreateDynamicMaterialInstance replaces it with the Claw sail material.
					{
						UK2Node_IfThenElse* KeepBr = MakeBranch();
						Schema->TryCreateConnection(FindPinCI(IsHull, TEXT("ReturnValue"), EGPD_Output), KeepBr->GetConditionPin());
						MakeMIDExec->MakeLinkTo(KeepBr->GetExecPin());
						UK2Node_CallFunction* OrigHull = MakeCall(Graph, UPrimitiveComponent::StaticClass()->FindFunctionByName(TEXT("GetMaterial")));
						Schema->TryCreateConnection(SMCPin, FindPinCI(OrigHull, UEdGraphSchema_K2::PN_Self.ToString(), EGPD_Input));
						Schema->TrySetDefaultValue(*FindPinCI(OrigHull, TEXT("ElementIndex"), EGPD_Input), TEXT("0"));
						UK2Node_VariableSet* SetOH = MakeVarSet(TEXT("BargeOrigHullMat"));
						Schema->TryCreateConnection(FindPinCI(OrigHull, TEXT("ReturnValue"), EGPD_Output), FindPinCI(SetOH, TEXT("BargeOrigHullMat"), EGPD_Input));
						UEdGraphPin* KH = KeepBr->GetThenPin();
						LinkExec(KH, SetOH);
						UK2Node_CallFunction* OrigSail = MakeCall(Graph, UPrimitiveComponent::StaticClass()->FindFunctionByName(TEXT("GetMaterial")));
						Schema->TryCreateConnection(SMCPin, FindPinCI(OrigSail, UEdGraphSchema_K2::PN_Self.ToString(), EGPD_Input));
						Schema->TrySetDefaultValue(*FindPinCI(OrigSail, TEXT("ElementIndex"), EGPD_Input), TEXT("0"));
						UK2Node_VariableSet* SetOS = MakeVarSet(TEXT("BargeOrigSailMat"));
						Schema->TryCreateConnection(FindPinCI(OrigSail, TEXT("ReturnValue"), EGPD_Output), FindPinCI(SetOS, TEXT("BargeOrigSailMat"), EGPD_Input));
						UEdGraphPin* KS = KeepBr->GetElsePin();
						LinkExec(KS, SetOS);
						UK2Node_VariableSet* MergeKeep = MakeMergeSink();
						UEdGraphPin* MergeKeepIn = FindPinCI(MergeKeep, UEdGraphSchema_K2::PN_Execute.ToString(), EGPD_Input);
						KH->MakeLinkTo(MergeKeepIn);
						KS->MakeLinkTo(MergeKeepIn);
						MakeMIDExec = FindPinCI(MergeKeep, UEdGraphSchema_K2::PN_Then.ToString(), EGPD_Output);
					}
					UK2Node_CallFunction* CreateMID = MakeCall(Graph, UPrimitiveComponent::StaticClass()->FindFunctionByName(TEXT("CreateDynamicMaterialInstance")));
					Schema->TryCreateConnection(SMCPin, FindPinCI(CreateMID, UEdGraphSchema_K2::PN_Self.ToString(), EGPD_Input));
					Schema->TrySetDefaultValue(*FindPinCI(CreateMID, TEXT("ElementIndex"), EGPD_Input), TEXT("0"));
					Schema->TryCreateConnection(MakeVarGet(TEXT("CachedClawSailMat")), FindPinCI(CreateMID, TEXT("SourceMaterial"), EGPD_Input));
					LinkExec(MakeMIDExec, CreateMID);

					UK2Node_CallFunction* SetUse2 = MakeCall(Graph, UMaterialInstanceDynamic::StaticClass()->FindFunctionByName(TEXT("SetScalarParameterValue")));
					Schema->TryCreateConnection(FindPinCI(CreateMID, TEXT("ReturnValue"), EGPD_Output), FindPinCI(SetUse2, UEdGraphSchema_K2::PN_Self.ToString(), EGPD_Input));
					Schema->TrySetDefaultValue(*FindPinCI(SetUse2, TEXT("ParameterName"), EGPD_Input), TEXT("UseTint"));
					Schema->TrySetDefaultValue(*FindPinCI(SetUse2, TEXT("Value"), EGPD_Input), TEXT("1.0"));
					LinkExec(MakeMIDExec, SetUse2);

					UK2Node_CallFunction* SetVec2 = MakeCall(Graph, UMaterialInstanceDynamic::StaticClass()->FindFunctionByName(TEXT("SetVectorParameterValue")));
					Schema->TryCreateConnection(FindPinCI(CreateMID, TEXT("ReturnValue"), EGPD_Output), FindPinCI(SetVec2, UEdGraphSchema_K2::PN_Self.ToString(), EGPD_Input));
					Schema->TrySetDefaultValue(*FindPinCI(SetVec2, TEXT("ParameterName"), EGPD_Input), TEXT("Tint"));
					Schema->TryCreateConnection(DesiredColPin, FindPinCI(SetVec2, TEXT("Value"), EGPD_Input));
					LinkExec(MakeMIDExec, SetVec2);

					UK2Node_VariableSet* MergeP2 = MakeVarSet(TEXT("LoopIdxB"));
					Schema->TrySetDefaultValue(*FindPinCI(MergeP2, TEXT("LoopIdxB"), EGPD_Input), TEXT("0"));
					UEdGraphPin* MergeP2In = FindPinCI(MergeP2, UEdGraphSchema_K2::PN_Execute.ToString(), EGPD_Input);
					FindPinCI(CastSMC, UEdGraphSchema_K2::PN_CastFailed.ToString(), EGPD_Output)->MakeLinkTo(MergeP2In);
					PartBr->GetElsePin()->MakeLinkTo(MergeP2In);
					HasMIDExec->MakeLinkTo(MergeP2In);
					MakeMIDExec->MakeLinkTo(MergeP2In);
					P2Exec = FindPinCI(MergeP2, UEdGraphSchema_K2::PN_Then.ToString(), EGPD_Output);
				});

				UK2Node_VariableSet* MergeBoat = MakeVarSet(TEXT("LoopIdxB"));
				Schema->TrySetDefaultValue(*FindPinCI(MergeBoat, TEXT("LoopIdxB"), EGPD_Input), TEXT("0"));
				UEdGraphPin* MergeBoatIn = FindPinCI(MergeBoat, UEdGraphSchema_K2::PN_Execute.ToString(), EGPD_Input);
				BargeBr->GetElsePin()->MakeLinkTo(MergeBoatIn);
				MatReadyBr->GetElsePin()->MakeLinkTo(MergeBoatIn);
				DoPaintExec->MakeLinkTo(MergeBoatIn);
				BoatExec = FindPinCI(MergeBoat, UEdGraphSchema_K2::PN_Then.ToString(), EGPD_Output);
			});

			// Part B: Zoomed-out Nautical Ocean Ships (BP_Ship_TaxCollector)
			UK2Node_CallFunction* GetNaut = MakeCall(Graph, UGameplayStatics::StaticClass()->FindFunctionByName(TEXT("GetAllActorsOfClass")));
			Schema->TryCreateConnection(SelfPin, FindPinCI(GetNaut, TEXT("WorldContextObject"), EGPD_Input));
			FindPinCI(GetNaut, TEXT("ActorClass"), EGPD_Input)->DefaultObject = NauticalShipClass;
			LinkExec(LExec, GetNaut);

			UK2Node_VariableSet* SaveNaut = MakeVarSet(TEXT("TempActors"));
			Schema->TryCreateConnection(FindPinCI(GetNaut, TEXT("OutActors"), EGPD_Output), FindPinCI(SaveNaut, TEXT("TempActors"), EGPD_Input));
			LinkExec(LExec, SaveNaut);

			EmitForEachVarArray(LExec, TEXT("TempActors"), TEXT("LoopIdxA"), [&](UEdGraphPin*& NautExec, UEdGraphPin* ShipPin) {
				UK2Node_CallFunction* SName = MakeCall(Graph, UKismetSystemLibrary::StaticClass()->FindFunctionByName(TEXT("GetObjectName")));
				Schema->TryCreateConnection(ShipPin, FindPinCI(SName, TEXT("Object"), EGPD_Input));
				UK2Node_CallFunction* IsTaxCol = MakeCall(Graph, UKismetStringLibrary::StaticClass()->FindFunctionByName(TEXT("Contains")));
				Schema->TryCreateConnection(FindPinCI(SName, TEXT("ReturnValue"), EGPD_Output), FindPinCI(IsTaxCol, TEXT("SearchIn"), EGPD_Input));
				Schema->TrySetDefaultValue(*FindPinCI(IsTaxCol, TEXT("Substring"), EGPD_Input), TEXT("TaxCollector"));

				UK2Node_CallFunction* IsClawShip = MakeCall(Graph, UKismetStringLibrary::StaticClass()->FindFunctionByName(TEXT("Contains")));
				Schema->TryCreateConnection(FindPinCI(SName, TEXT("ReturnValue"), EGPD_Output), FindPinCI(IsClawShip, TEXT("SearchIn"), EGPD_Input));
				Schema->TrySetDefaultValue(*FindPinCI(IsClawShip, TEXT("Substring"), EGPD_Input), TEXT("Claw"));

				UK2Node_CallFunction* IsTargetShip = MakeCall(Graph, UKismetMathLibrary::StaticClass()->FindFunctionByName(TEXT("BooleanOR")));
				Schema->TryCreateConnection(FindPinCI(IsTaxCol, TEXT("ReturnValue"), EGPD_Output), FindPinCI(IsTargetShip, TEXT("A"), EGPD_Input));
				Schema->TryCreateConnection(FindPinCI(IsClawShip, TEXT("ReturnValue"), EGPD_Output), FindPinCI(IsTargetShip, TEXT("B"), EGPD_Input));

				UK2Node_IfThenElse* TaxColBr = MakeBranch();
				Schema->TryCreateConnection(FindPinCI(IsTargetShip, TEXT("ReturnValue"), EGPD_Output), TaxColBr->GetConditionPin());
				NautExec->MakeLinkTo(TaxColBr->GetExecPin());
				UEdGraphPin* TNaut = TaxColBr->GetThenPin();

				UK2Node_CallFunction* GetSMCs = MakeCall(Graph, AActor::StaticClass()->FindFunctionByName(TEXT("K2_GetComponentsByClass")));
				Schema->TryCreateConnection(ShipPin, FindPinCI(GetSMCs, UEdGraphSchema_K2::PN_Self.ToString(), EGPD_Input));
				FindPinCI(GetSMCs, TEXT("ComponentClass"), EGPD_Input)->DefaultObject = UStaticMeshComponent::StaticClass();
				if (GetSMCs->FindPin(UEdGraphSchema_K2::PN_Execute)) LinkExec(TNaut, GetSMCs);

				UK2Node_VariableSet* SaveNComps = MakeVarSet(TEXT("TempComps"));
				Schema->TryCreateConnection(FindPinCI(GetSMCs, TEXT("ReturnValue"), EGPD_Output), FindPinCI(SaveNComps, TEXT("TempComps"), EGPD_Input));
				LinkExec(TNaut, SaveNComps);

				EmitForEachVarArray(TNaut, TEXT("TempComps"), TEXT("LoopIdxB"), [&](UEdGraphPin*& NCExec, UEdGraphPin* CompPin) {
					UK2Node_DynamicCast* CastSMC = NewObject<UK2Node_DynamicCast>(Graph);
					CastSMC->TargetType = UStaticMeshComponent::StaticClass();
					Graph->AddNode(CastSMC, false, false);
					CastSMC->CreateNewGuid();
					CastSMC->PostPlacedNewNode();
					CastSMC->SetPurity(false);
					CastSMC->AllocateDefaultPins();
					Schema->TryCreateConnection(CompPin, FindPinCI(CastSMC, UEdGraphSchema_K2::PN_ObjectToCast.ToString(), EGPD_Input));
					NCExec->MakeLinkTo(FindPinCI(CastSMC, UEdGraphSchema_K2::PN_Execute.ToString(), EGPD_Input));
					UEdGraphPin* OkExec = FindPinCI(CastSMC, UEdGraphSchema_K2::PN_CastSucceeded.ToString(), EGPD_Output);
					UEdGraphPin* SMCPin = nullptr;
					for (UEdGraphPin* P : CastSMC->Pins)
					{
						if (P && P->Direction == EGPD_Output && P->PinType.PinCategory == UEdGraphSchema_K2::PC_Object) { SMCPin = P; break; }
					}
					check(SMCPin);

					UK2Node_CallFunction* NumMats = MakeCall(Graph, UPrimitiveComponent::StaticClass()->FindFunctionByName(TEXT("GetNumMaterials")));
					Schema->TryCreateConnection(SMCPin, FindPinCI(NumMats, UEdGraphSchema_K2::PN_Self.ToString(), EGPD_Input));
					UK2Node_CallFunction* Ge2 = MakeCall(Graph, UKismetMathLibrary::StaticClass()->FindFunctionByName(TEXT("GreaterEqual_IntInt")));
					Schema->TryCreateConnection(FindPinCI(NumMats, TEXT("ReturnValue"), EGPD_Output), FindPinCI(Ge2, TEXT("A"), EGPD_Input));
					Schema->TrySetDefaultValue(*FindPinCI(Ge2, TEXT("B"), EGPD_Input), TEXT("2"));

					UK2Node_IfThenElse* GeBr = MakeBranch();
					Schema->TryCreateConnection(FindPinCI(Ge2, TEXT("ReturnValue"), EGPD_Output), GeBr->GetConditionPin());
					OkExec->MakeLinkTo(GeBr->GetExecPin());
					UEdGraphPin* TwoSlotExec = GeBr->GetThenPin();

					// Slot 0 = Hull, Slot 1 = Sail: reuse existing MID if already dynamic, else create once!
					auto EmitPaintSlot = [&](int32 SlotIdx, const FName& ColorVarName) {
						UK2Node_CallFunction* GetSlotMat = MakeCall(Graph, UPrimitiveComponent::StaticClass()->FindFunctionByName(TEXT("GetMaterial")));
						Schema->TryCreateConnection(SMCPin, FindPinCI(GetSlotMat, UEdGraphSchema_K2::PN_Self.ToString(), EGPD_Input));
						Schema->TrySetDefaultValue(*FindPinCI(GetSlotMat, TEXT("ElementIndex"), EGPD_Input), FString::FromInt(SlotIdx));

						UK2Node_DynamicCast* CastSlotMID = NewObject<UK2Node_DynamicCast>(Graph);
						CastSlotMID->TargetType = UMaterialInstanceDynamic::StaticClass();
						Graph->AddNode(CastSlotMID, false, false);
						CastSlotMID->CreateNewGuid();
						CastSlotMID->PostPlacedNewNode();
						CastSlotMID->SetPurity(false);
						CastSlotMID->AllocateDefaultPins();
						Schema->TryCreateConnection(FindPinCI(GetSlotMat, TEXT("ReturnValue"), EGPD_Output), FindPinCI(CastSlotMID, UEdGraphSchema_K2::PN_ObjectToCast.ToString(), EGPD_Input));
						TwoSlotExec->MakeLinkTo(FindPinCI(CastSlotMID, UEdGraphSchema_K2::PN_Execute.ToString(), EGPD_Input));
						UEdGraphPin* ExistSlotMIDPin = nullptr;
						for (UEdGraphPin* P : CastSlotMID->Pins)
						{
							if (P && P->Direction == EGPD_Output && P->PinType.PinCategory == UEdGraphSchema_K2::PC_Object) { ExistSlotMIDPin = P; break; }
						}
						check(ExistSlotMIDPin);

						auto EmitApplyParams = [&](UEdGraphPin*& ExecRef, UEdGraphPin* MidPin) {
							for (const TCHAR* ScalarParam : { TEXT("UseTintint"), TEXT("UseTint") })
							{
								UK2Node_CallFunction* SetSc = MakeCall(Graph, UMaterialInstanceDynamic::StaticClass()->FindFunctionByName(TEXT("SetScalarParameterValue")));
								Schema->TryCreateConnection(MidPin, FindPinCI(SetSc, UEdGraphSchema_K2::PN_Self.ToString(), EGPD_Input));
								Schema->TrySetDefaultValue(*FindPinCI(SetSc, TEXT("ParameterName"), EGPD_Input), ScalarParam);
								Schema->TrySetDefaultValue(*FindPinCI(SetSc, TEXT("Value"), EGPD_Input), TEXT("1.0"));
								LinkExec(ExecRef, SetSc);
							}
							for (const TCHAR* VecParam : { TEXT("ColorTint"), TEXT("Tint") })
							{
								UK2Node_CallFunction* SetVc = MakeCall(Graph, UMaterialInstanceDynamic::StaticClass()->FindFunctionByName(TEXT("SetVectorParameterValue")));
								Schema->TryCreateConnection(MidPin, FindPinCI(SetVc, UEdGraphSchema_K2::PN_Self.ToString(), EGPD_Input));
								Schema->TrySetDefaultValue(*FindPinCI(SetVc, TEXT("ParameterName"), EGPD_Input), VecParam);
								Schema->TryCreateConnection(MakeVarGet(ColorVarName), FindPinCI(SetVc, TEXT("Value"), EGPD_Input));
								LinkExec(ExecRef, SetVc);
							}
						};

						UEdGraphPin* ReuseExec = FindPinCI(CastSlotMID, UEdGraphSchema_K2::PN_CastSucceeded.ToString(), EGPD_Output);
						EmitApplyParams(ReuseExec, ExistSlotMIDPin);

						UEdGraphPin* NewExec = FindPinCI(CastSlotMID, UEdGraphSchema_K2::PN_CastFailed.ToString(), EGPD_Output);
						UK2Node_CallFunction* MID = MakeCall(Graph, UPrimitiveComponent::StaticClass()->FindFunctionByName(TEXT("CreateDynamicMaterialInstance")));
						Schema->TryCreateConnection(SMCPin, FindPinCI(MID, UEdGraphSchema_K2::PN_Self.ToString(), EGPD_Input));
						Schema->TrySetDefaultValue(*FindPinCI(MID, TEXT("ElementIndex"), EGPD_Input), FString::FromInt(SlotIdx));
						LinkExec(NewExec, MID);
						EmitApplyParams(NewExec, FindPinCI(MID, TEXT("ReturnValue"), EGPD_Output));

						UK2Node_VariableSet* MergeSlot = MakeVarSet(TEXT("LoopIdxC"));
						Schema->TrySetDefaultValue(*FindPinCI(MergeSlot, TEXT("LoopIdxC"), EGPD_Input), TEXT("0"));
						UEdGraphPin* MergeSlotIn = FindPinCI(MergeSlot, UEdGraphSchema_K2::PN_Execute.ToString(), EGPD_Input);
						ReuseExec->MakeLinkTo(MergeSlotIn);
						NewExec->MakeLinkTo(MergeSlotIn);
						TwoSlotExec = FindPinCI(MergeSlot, UEdGraphSchema_K2::PN_Then.ToString(), EGPD_Output);
					};
					EmitPaintSlot(0, TEXT("TargetHullColor"));
					EmitPaintSlot(1, TEXT("TargetSailColor"));

					UK2Node_VariableSet* MergeNC = MakeVarSet(TEXT("LoopIdxC"));
					Schema->TrySetDefaultValue(*FindPinCI(MergeNC, TEXT("LoopIdxC"), EGPD_Input), TEXT("0"));
					UEdGraphPin* MergeNCIn = FindPinCI(MergeNC, UEdGraphSchema_K2::PN_Execute.ToString(), EGPD_Input);
					FindPinCI(CastSMC, UEdGraphSchema_K2::PN_CastFailed.ToString(), EGPD_Output)->MakeLinkTo(MergeNCIn);
					GeBr->GetElsePin()->MakeLinkTo(MergeNCIn);
					TwoSlotExec->MakeLinkTo(MergeNCIn);
					NCExec = FindPinCI(MergeNC, UEdGraphSchema_K2::PN_Then.ToString(), EGPD_Output);
				});

				UK2Node_VariableSet* MergeN = MakeVarSet(TEXT("LoopIdxC"));
				Schema->TrySetDefaultValue(*FindPinCI(MergeN, TEXT("LoopIdxC"), EGPD_Input), TEXT("0"));
				UEdGraphPin* MergeNIn = FindPinCI(MergeN, UEdGraphSchema_K2::PN_Execute.ToString(), EGPD_Input);
				TaxColBr->GetElsePin()->MakeLinkTo(MergeNIn);
				TNaut->MakeLinkTo(MergeNIn);
				NautExec = FindPinCI(MergeN, UEdGraphSchema_K2::PN_Then.ToString(), EGPD_Output);
			});
		}();

		// --- Wire RestoreShipLivery (1.6.3): the Tax Collector's ships in the game's own colours ---
		// The harbour barge's hull and sails get back the materials kept before the first Claw tint (BargeOrigHullMat,
		// BargeOrigSailMat); any tinted material left on the barge or on a sea-map tax ship or escort gets UseTint 0.
		// Skipped while LiveryLockTicks > 0 (a Claw's ships still sailing off keep their colours); ApplyTaxCollector runs
		// again when his ship docks, with the lock cleared.
		// Built inside a lambda, which compiles as its own function, so Main stays under the compiler's size limit (C4883).
		[&]()
		{
			UEdGraphPin* RExec = FindPinCI(RestoreLiveryEvt, UEdGraphSchema_K2::PN_Then.ToString(), EGPD_Output);
			UEdGraphPin* SelfPin = FindPinCI(MakeSelf(Graph), UEdGraphSchema_K2::PN_Self.ToString(), EGPD_Output);
			auto MergeExec = [&](std::initializer_list<UEdGraphPin*> Ins) -> UEdGraphPin* {
				UK2Node_VariableSet* M = MakeMergeSink();
				UEdGraphPin* MIn = FindPinCI(M, UEdGraphSchema_K2::PN_Execute.ToString(), EGPD_Input);
				for (UEdGraphPin* P : Ins) if (P) P->MakeLinkTo(MIn);
				return FindPinCI(M, UEdGraphSchema_K2::PN_Then.ToString(), EGPD_Output);
			};
			auto CastTo = [&](UEdGraphPin*& Exec, UEdGraphPin* Obj, UClass* Cls, UEdGraphPin*& OutFail) -> UEdGraphPin* {
				UK2Node_DynamicCast* C = NewObject<UK2Node_DynamicCast>(Graph);
				C->TargetType = Cls;
				Graph->AddNode(C, false, false);
				C->CreateNewGuid();
				C->PostPlacedNewNode();
				C->SetPurity(false);
				C->AllocateDefaultPins();
				Schema->TryCreateConnection(Obj, FindPinCI(C, UEdGraphSchema_K2::PN_ObjectToCast.ToString(), EGPD_Input));
				Exec->MakeLinkTo(FindPinCI(C, UEdGraphSchema_K2::PN_Execute.ToString(), EGPD_Input));
				Exec = FindPinCI(C, UEdGraphSchema_K2::PN_CastSucceeded.ToString(), EGPD_Output);
				OutFail = FindPinCI(C, UEdGraphSchema_K2::PN_CastFailed.ToString(), EGPD_Output);
				for (UEdGraphPin* P : C->Pins)
					if (P && P->Direction == EGPD_Output && P->PinType.PinCategory == UEdGraphSchema_K2::PC_Object) return P;
				check(false);
				return nullptr;
			};
			auto NameHas = [&](UEdGraphPin* Obj, const TCHAR* Sub) -> UEdGraphPin* {
				UK2Node_CallFunction* N = MakeCall(Graph, UKismetSystemLibrary::StaticClass()->FindFunctionByName(TEXT("GetObjectName")));
				Schema->TryCreateConnection(Obj, FindPinCI(N, TEXT("Object"), EGPD_Input));
				UK2Node_CallFunction* C = MakeCall(Graph, UKismetStringLibrary::StaticClass()->FindFunctionByName(TEXT("Contains")));
				Schema->TryCreateConnection(FindPinCI(N, TEXT("ReturnValue"), EGPD_Output), FindPinCI(C, TEXT("SearchIn"), EGPD_Input));
				Schema->TrySetDefaultValue(*FindPinCI(C, TEXT("Substring"), EGPD_Input), Sub);
				return FindPinCI(C, TEXT("ReturnValue"), EGPD_Output);
			};
			// Slot's material, if it is a dynamic instance: UseTint (and the sea-map ships' UseTintint) back to 0.
			auto Untint = [&](UEdGraphPin*& Exec, UEdGraphPin* SMC, int32 Slot) {
				UK2Node_CallFunction* GetM = MakeCall(Graph, UPrimitiveComponent::StaticClass()->FindFunctionByName(TEXT("GetMaterial")));
				Schema->TryCreateConnection(SMC, FindPinCI(GetM, UEdGraphSchema_K2::PN_Self.ToString(), EGPD_Input));
				Schema->TrySetDefaultValue(*FindPinCI(GetM, TEXT("ElementIndex"), EGPD_Input), FString::FromInt(Slot));
				UEdGraphPin* Fail = nullptr;
				UEdGraphPin* Mid = CastTo(Exec, FindPinCI(GetM, TEXT("ReturnValue"), EGPD_Output), UMaterialInstanceDynamic::StaticClass(), Fail);
				for (const TCHAR* Param : { TEXT("UseTint"), TEXT("UseTintint") })
				{
					UK2Node_CallFunction* SetSc = MakeCall(Graph, UMaterialInstanceDynamic::StaticClass()->FindFunctionByName(TEXT("SetScalarParameterValue")));
					Schema->TryCreateConnection(Mid, FindPinCI(SetSc, UEdGraphSchema_K2::PN_Self.ToString(), EGPD_Input));
					Schema->TrySetDefaultValue(*FindPinCI(SetSc, TEXT("ParameterName"), EGPD_Input), Param);
					Schema->TrySetDefaultValue(*FindPinCI(SetSc, TEXT("Value"), EGPD_Input), TEXT("0.0"));
					LinkExec(Exec, SetSc);
				}
				Exec = MergeExec({ Exec, Fail });
			};
			auto IfThen = [&](UEdGraphPin*& Exec, UEdGraphPin* Cond, TFunctionRef<void(UEdGraphPin*&)> Body) {
				UK2Node_IfThenElse* Br = MakeBranch();
				Schema->TryCreateConnection(Cond, Br->GetConditionPin());
				Exec->MakeLinkTo(Br->GetExecPin());
				UEdGraphPin* Yes = Br->GetThenPin();
				Body(Yes);
				Exec = MergeExec({ Yes, Br->GetElsePin() });
			};
			auto IsValidPin = [&](UEdGraphPin* Obj) -> UEdGraphPin* {
				UK2Node_CallFunction* V = MakeCall(Graph, UKismetSystemLibrary::StaticClass()->FindFunctionByName(TEXT("IsValid")));
				Schema->TryCreateConnection(Obj, FindPinCI(V, TEXT("Object"), EGPD_Input));
				return FindPinCI(V, TEXT("ReturnValue"), EGPD_Output);
			};

			UK2Node_CallFunction* LockLe0 = MakeCall(Graph, UKismetMathLibrary::StaticClass()->FindFunctionByName(TEXT("LessEqual_IntInt")));
			Schema->TryCreateConnection(MakeVarGet(TEXT("LiveryLockTicks")), FindPinCI(LockLe0, TEXT("A"), EGPD_Input));
			Schema->TrySetDefaultValue(*FindPinCI(LockLe0, TEXT("B"), EGPD_Input), TEXT("0"));
			IfThen(RExec, FindPinCI(LockLe0, TEXT("ReturnValue"), EGPD_Output), [&](UEdGraphPin*& LExec) {
				for (int32 Part = 0; Part < 2; ++Part)
				{
					UClass* ActorCls = Part == 0 ? BoatClass : NauticalShipClass;
					if (!ActorCls) continue;
					UK2Node_CallFunction* GetAll = MakeCall(Graph, UGameplayStatics::StaticClass()->FindFunctionByName(TEXT("GetAllActorsOfClass")));
					Schema->TryCreateConnection(SelfPin, FindPinCI(GetAll, TEXT("WorldContextObject"), EGPD_Input));
					FindPinCI(GetAll, TEXT("ActorClass"), EGPD_Input)->DefaultObject = ActorCls;
					LinkExec(LExec, GetAll);
					UK2Node_VariableSet* SaveAll = MakeVarSet(TEXT("TempActors"));
					Schema->TryCreateConnection(FindPinCI(GetAll, TEXT("OutActors"), EGPD_Output), FindPinCI(SaveAll, TEXT("TempActors"), EGPD_Input));
					LinkExec(LExec, SaveAll);
					EmitForEachVarArray(LExec, TEXT("TempActors"), TEXT("LoopIdxA"), [&](UEdGraphPin*& AExec, UEdGraphPin* ActorPin) {
						UEdGraphPin* Want = Part == 0 ? NameHas(ActorPin, TEXT("TaxBarge")) : nullptr;
						if (!Want)
						{
							UK2Node_CallFunction* Or = MakeCall(Graph, UKismetMathLibrary::StaticClass()->FindFunctionByName(TEXT("BooleanOR")));
							Schema->TryCreateConnection(NameHas(ActorPin, TEXT("TaxCollector")), FindPinCI(Or, TEXT("A"), EGPD_Input));
							Schema->TryCreateConnection(NameHas(ActorPin, TEXT("Claw")), FindPinCI(Or, TEXT("B"), EGPD_Input));
							Want = FindPinCI(Or, TEXT("ReturnValue"), EGPD_Output);
						}
						IfThen(AExec, Want, [&](UEdGraphPin*& WExec) {
							UK2Node_CallFunction* GetComps = MakeCall(Graph, AActor::StaticClass()->FindFunctionByName(TEXT("K2_GetComponentsByClass")));
							Schema->TryCreateConnection(ActorPin, FindPinCI(GetComps, UEdGraphSchema_K2::PN_Self.ToString(), EGPD_Input));
							FindPinCI(GetComps, TEXT("ComponentClass"), EGPD_Input)->DefaultObject = UStaticMeshComponent::StaticClass();
							if (GetComps->FindPin(UEdGraphSchema_K2::PN_Execute)) LinkExec(WExec, GetComps);
							UK2Node_VariableSet* SaveComps = MakeVarSet(TEXT("TempComps"));
							Schema->TryCreateConnection(FindPinCI(GetComps, TEXT("ReturnValue"), EGPD_Output), FindPinCI(SaveComps, TEXT("TempComps"), EGPD_Input));
							LinkExec(WExec, SaveComps);
							EmitForEachVarArray(WExec, TEXT("TempComps"), TEXT("LoopIdxC"), [&](UEdGraphPin*& CExec, UEdGraphPin* CompPin) {
								UEdGraphPin* NotSmc = nullptr;
								UEdGraphPin* Smc = CastTo(CExec, CompPin, UStaticMeshComponent::StaticClass(), NotSmc);
								if (Part == 0)
								{
									for (int32 k = 0; k < 2; ++k)
									{
										const TCHAR* PartName = k == 0 ? TEXT("Boat2") : TEXT("Boat3");
										const TCHAR* OrigVar = k == 0 ? TEXT("BargeOrigHullMat") : TEXT("BargeOrigSailMat");
										IfThen(CExec, NameHas(Smc, PartName), [&](UEdGraphPin*& PExec) {
											IfThen(PExec, IsValidPin(MakeVarGet(OrigVar)), [&](UEdGraphPin*& OExec) {
												UK2Node_CallFunction* SetM = MakeCall(Graph, UPrimitiveComponent::StaticClass()->FindFunctionByName(TEXT("SetMaterial")));
												Schema->TryCreateConnection(Smc, FindPinCI(SetM, UEdGraphSchema_K2::PN_Self.ToString(), EGPD_Input));
												Schema->TrySetDefaultValue(*FindPinCI(SetM, TEXT("ElementIndex"), EGPD_Input), TEXT("0"));
												Schema->TryCreateConnection(MakeVarGet(OrigVar), FindPinCI(SetM, TEXT("Material"), EGPD_Input));
												LinkExec(OExec, SetM);
											});
											Untint(PExec, Smc, 0);
										});
									}
								}
								else
								{
									UK2Node_CallFunction* NumMats = MakeCall(Graph, UPrimitiveComponent::StaticClass()->FindFunctionByName(TEXT("GetNumMaterials")));
									Schema->TryCreateConnection(Smc, FindPinCI(NumMats, UEdGraphSchema_K2::PN_Self.ToString(), EGPD_Input));
									UK2Node_CallFunction* Ge2 = MakeCall(Graph, UKismetMathLibrary::StaticClass()->FindFunctionByName(TEXT("GreaterEqual_IntInt")));
									Schema->TryCreateConnection(FindPinCI(NumMats, TEXT("ReturnValue"), EGPD_Output), FindPinCI(Ge2, TEXT("A"), EGPD_Input));
									Schema->TrySetDefaultValue(*FindPinCI(Ge2, TEXT("B"), EGPD_Input), TEXT("2"));
									IfThen(CExec, FindPinCI(Ge2, TEXT("ReturnValue"), EGPD_Output), [&](UEdGraphPin*& SExec) {
										Untint(SExec, Smc, 0);
										Untint(SExec, Smc, 1);
									});
								}
								CExec = MergeExec({ CExec, NotSmc });
							});
						});
					});
				}
			});
		}();

		// --- Wire UpdateDockMedallion: delegates to PatchClawPortraits so vanilla DockedShipSpatialNotif stays dock-only with active Claw portrait ---
		{
			UEdGraphPin* MExec = FindPinCI(DockMedallionEvt, UEdGraphSchema_K2::PN_Then.ToString(), EGPD_Output);
			EmitCallSelfEvt(MExec, TEXT("PatchClawPortraits"));
		}

		// Soft reference helpers for TargetWidgets / PendingTargets / PatchedImages (see SoftObjArrType).
		auto MakeToSoft = [&](UEdGraphPin* ObjPin) -> UEdGraphPin* {
			UK2Node_CallFunction* C = MakeCall(Graph, UKismetSystemLibrary::StaticClass()->FindFunctionByName(TEXT("Conv_ObjectToSoftObjectReference")));
			check(Schema->TryCreateConnection(ObjPin, FindPinCI(C, TEXT("Object"), EGPD_Input)));
			return FindPinCI(C, TEXT("ReturnValue"), EGPD_Output);
		};
		// Resolves SoftPin and casts it to Cls. Exec continues on success; OutFailExec fires when the object is gone
		// (garbage-collected) or of another class. Returns the typed object pin of the cast.
		auto EmitResolveSoft = [&](UEdGraphPin*& Exec, UEdGraphPin* SoftPin, UClass* Cls, UEdGraphPin*& OutFailExec) -> UEdGraphPin* {
			UK2Node_CallFunction* ToObj = MakeCall(Graph, UKismetSystemLibrary::StaticClass()->FindFunctionByName(TEXT("Conv_SoftObjectReferenceToObject")));
			check(Schema->TryCreateConnection(SoftPin, FindPinCI(ToObj, TEXT("SoftObject"), EGPD_Input)));
			UK2Node_DynamicCast* CastObj = NewObject<UK2Node_DynamicCast>(Graph);
			CastObj->TargetType = Cls;
			Graph->AddNode(CastObj, false, false);
			CastObj->CreateNewGuid();
			CastObj->PostPlacedNewNode();
			CastObj->SetPurity(false);
			CastObj->AllocateDefaultPins();
			check(Schema->TryCreateConnection(FindPinCI(ToObj, TEXT("ReturnValue"), EGPD_Output), FindPinCI(CastObj, UEdGraphSchema_K2::PN_ObjectToCast.ToString(), EGPD_Input)));
			Exec->MakeLinkTo(FindPinCI(CastObj, UEdGraphSchema_K2::PN_Execute.ToString(), EGPD_Input));
			OutFailExec = FindPinCI(CastObj, UEdGraphSchema_K2::PN_CastFailed.ToString(), EGPD_Output);
			Exec = FindPinCI(CastObj, UEdGraphSchema_K2::PN_CastSucceeded.ToString(), EGPD_Output);
			UEdGraphPin* ObjOut = nullptr;
			for (UEdGraphPin* P : CastObj->Pins)
			{
				if (P && P->Direction == EGPD_Output && P->PinType.PinCategory == UEdGraphSchema_K2::PC_Object) { ObjOut = P; break; }
			}
			check(ObjOut);
			return ObjOut;
		};

		// Portrait widget name filter, shared by DiscoverPortraitWidgets and PatchClawPortraits.
		// Blueprint re-runs pure nodes for every impure node that consumes them, so the old inline filter ran
		// GetObjectName ~4x and Contains ~24x per widget. Here GetObjectName is stored once in CurWidgetName and
		// each flag is written by one VariableSet, so every Contains runs at most once per widget.
		auto EmitStoreWidgetName = [&](UEdGraphPin*& Exec, UEdGraphPin* WPin) {
			UK2Node_CallFunction* WObjName = MakeCall(Graph, UKismetSystemLibrary::StaticClass()->FindFunctionByName(TEXT("GetObjectName")));
			Schema->TryCreateConnection(WPin, FindPinCI(WObjName, TEXT("Object"), EGPD_Input));
			UK2Node_VariableSet* SaveName = MakeVarSet(TEXT("CurWidgetName"));
			Schema->TryCreateConnection(FindPinCI(WObjName, TEXT("ReturnValue"), EGPD_Output), FindPinCI(SaveName, TEXT("CurWidgetName"), EGPD_Input));
			LinkExec(Exec, SaveName);
		};

		// Classifies CurWidgetName: sets bIsAnyTaxWidget, bIsQuestCardWidget and bWantWidget (plus the
		// bTaxFamilyWidget / bQuestFamilyWidget intermediates). The five tax targets all contain "Tax" and three
		// quest cards contain "Quest", so those specific checks only run behind a "Tax" / "Quest" branch:
		// a typical non-matching name costs 8 Contains instead of 16. Same result as the flat v1.1 filter
		// (Contains is case-insensitive, and "DockedShipSpatialNotif" is matched by "Notif").
		auto EmitClassifyName = [&](UEdGraphPin*& Exec) {
			auto HasSub = [&](const TCHAR* Sub) -> UEdGraphPin* {
				UK2Node_CallFunction* C = MakeCall(Graph, UKismetStringLibrary::StaticClass()->FindFunctionByName(TEXT("Contains")));
				Schema->TryCreateConnection(MakeVarGet(TEXT("CurWidgetName")), FindPinCI(C, TEXT("SearchIn"), EGPD_Input));
				Schema->TrySetDefaultValue(*FindPinCI(C, TEXT("Substring"), EGPD_Input), Sub);
				return FindPinCI(C, TEXT("ReturnValue"), EGPD_Output);
			};
			auto OrPins = [&](UEdGraphPin* A, UEdGraphPin* B) -> UEdGraphPin* {
				UK2Node_CallFunction* O = MakeCall(Graph, UKismetMathLibrary::StaticClass()->FindFunctionByName(TEXT("BooleanOR")));
				Schema->TryCreateConnection(A, FindPinCI(O, TEXT("A"), EGPD_Input));
				Schema->TryCreateConnection(B, FindPinCI(O, TEXT("B"), EGPD_Input));
				return FindPinCI(O, TEXT("ReturnValue"), EGPD_Output);
			};
			auto SetBool = [&](UEdGraphPin*& BExec, const TCHAR* Var, UEdGraphPin* ValuePin) {
				UK2Node_VariableSet* S = MakeVarSet(Var);
				UEdGraphPin* In = FindPinCI(S, Var, EGPD_Input);
				if (ValuePin) Schema->TryCreateConnection(ValuePin, In);
				else Schema->TrySetDefaultValue(*In, TEXT("false"));
				LinkExec(BExec, S);
			};
			auto MergeTo = [&](UEdGraphPin* A, UEdGraphPin* B) -> UEdGraphPin* {
				UK2Node_VariableSet* M = MakeMergeSink();
				UEdGraphPin* MIn = FindPinCI(M, UEdGraphSchema_K2::PN_Execute.ToString(), EGPD_Input);
				A->MakeLinkTo(MIn);
				B->MakeLinkTo(MIn);
				return FindPinCI(M, UEdGraphSchema_K2::PN_Then.ToString(), EGPD_Output);
			};

			// "Tax" family: Arcoview_TaxOffice, Arcoview_TaxReport, TaxBreakdown, BP_DockedBoatUI_TaxShip, TaxQuestTracker.
			UK2Node_IfThenElse* TaxBr = MakeBranch();
			Schema->TryCreateConnection(HasSub(TEXT("Tax")), TaxBr->GetConditionPin());
			Exec->MakeLinkTo(TaxBr->GetExecPin());
			UEdGraphPin* TaxYes = TaxBr->GetThenPin();
			SetBool(TaxYes, TEXT("bIsAnyTaxWidget"), OrPins(HasSub(TEXT("Arcoview_TaxOffice")), HasSub(TEXT("Arcoview_TaxReport"))));
			UEdGraphPin* TaxFam = OrPins(MakeVarGet(TEXT("bIsAnyTaxWidget")), HasSub(TEXT("TaxBreakdown")));
			TaxFam = OrPins(TaxFam, HasSub(TEXT("BP_DockedBoatUI_TaxShip")));
			// BP_PlayHud's TaxQuestTracker (HUD tax-visitor tracker): active Claw portrait, as in v1.0.
			TaxFam = OrPins(TaxFam, HasSub(TEXT("TaxQuestTracker")));
			SetBool(TaxYes, TEXT("bTaxFamilyWidget"), TaxFam);
			UEdGraphPin* TaxNo = TaxBr->GetElsePin();
			SetBool(TaxNo, TEXT("bIsAnyTaxWidget"), nullptr);
			SetBool(TaxNo, TEXT("bTaxFamilyWidget"), nullptr);
			Exec = MergeTo(TaxYes, TaxNo);

			// "Quest" family: HudQuestEntry, QuestCondensed, EmergencyQuest.
			UK2Node_IfThenElse* QuestBr = MakeBranch();
			Schema->TryCreateConnection(HasSub(TEXT("Quest")), QuestBr->GetConditionPin());
			Exec->MakeLinkTo(QuestBr->GetExecPin());
			UEdGraphPin* QYes = QuestBr->GetThenPin();
			UEdGraphPin* QFam = OrPins(HasSub(TEXT("HudQuestEntry")), HasSub(TEXT("QuestCondensed")));
			QFam = OrPins(QFam, HasSub(TEXT("EmergencyQuest")));
			SetBool(QYes, TEXT("bQuestFamilyWidget"), QFam);
			UEdGraphPin* QNo = QuestBr->GetElsePin();
			SetBool(QNo, TEXT("bQuestFamilyWidget"), nullptr);
			Exec = MergeTo(QYes, QNo);

			UEdGraphPin* QC = OrPins(MakeVarGet(TEXT("bQuestFamilyWidget")), HasSub(TEXT("MissionCard")));
			QC = OrPins(QC, HasSub(TEXT("MailLetter")));
			SetBool(Exec, TEXT("bIsQuestCardWidget"), QC);

			UEdGraphPin* Want = OrPins(MakeVarGet(TEXT("bTaxFamilyWidget")), MakeVarGet(TEXT("bIsQuestCardWidget")));
			Want = OrPins(Want, HasSub(TEXT("RewardSelectionScreen")));
			// The gift cards are user widgets of their own (Gift_BadDef, GiftOption_Frame, GiftOptionContent_*), which
			// PatchTitheCards searches directly.
			Want = OrPins(Want, OrPins(HasSub(TEXT("Gift_BadDef")), HasSub(TEXT("GiftOption"))));
			Want = OrPins(Want, HasSub(TEXT("GiftSelector")));
			Want = OrPins(Want, HasSub(TEXT("Notif")));
			// Details_FactionDock_New already scans its whole tree, NavalCalendar and every NavalCalendar_Entry
			// (PortraitImg) included. Matching the calendar widgets as well scanned each entry up to four times
			// (entry, day, calendar, dock screen), which grew with every escort ship in the calendar.
			Want = OrPins(Want, HasSub(TEXT("Details_FactionDock_New")));
			SetBool(Exec, TEXT("bWantWidget"), Want);
		};

		auto EmitClassifyWidget = [&](UEdGraphPin*& Exec, UEdGraphPin* WPin) {
			EmitStoreWidgetName(Exec, WPin);
			EmitClassifyName(Exec);
		};

		// --- Wire PatchClawPortraits: replaces any Whiskerwood_Cats_* (or stale T_Portrait_*) UImage in live UI (Dock Medallion, Payment Screen, Gift Supplies, etc.) ---
		// Walks TargetWidgets only (the few dozen widgets the last DiscoverPortraitWidgets pass matched), not every UUserWidget.
		[&]() // own function, so Main stays under the compiler size limit (C4883)
		{
			UEdGraphPin* PExec = FindPinCI(PatchPortraitsEvt, UEdGraphSchema_K2::PN_Then.ToString(), EGPD_Output);
			UEdGraphPin* SelfPin = FindPinCI(MakeSelf(Graph), UEdGraphSchema_K2::PN_Self.ToString(), EGPD_Output);

			// Portrait Patching = Off: patch nothing, but close the tax dossier so it cannot stay stuck on screen.
			{
				// 1.6.3: the base game's tax collector keeps his own portrait (bVanillaPortraits), as with patching off.
				UK2Node_CallFunction* NotVanP = MakeCall(Graph, UKismetMathLibrary::StaticClass()->FindFunctionByName(TEXT("Not_PreBool")));
				Schema->TryCreateConnection(MakeVarGet(TEXT("bVanillaPortraits")), FindPinCI(NotVanP, TEXT("A"), EGPD_Input));
				UK2Node_CallFunction* PortOnAnd = MakeCall(Graph, UKismetMathLibrary::StaticClass()->FindFunctionByName(TEXT("BooleanAND")));
				Schema->TryCreateConnection(MakeVarGet(TEXT("bPortraitsEnabled")), FindPinCI(PortOnAnd, TEXT("A"), EGPD_Input));
				Schema->TryCreateConnection(FindPinCI(NotVanP, TEXT("ReturnValue"), EGPD_Output), FindPinCI(PortOnAnd, TEXT("B"), EGPD_Input));
				UK2Node_IfThenElse* PortOnBr = MakeBranch();
				Schema->TryCreateConnection(FindPinCI(PortOnAnd, TEXT("ReturnValue"), EGPD_Output), PortOnBr->GetConditionPin());
				PExec->MakeLinkTo(PortOnBr->GetExecPin());
				UEdGraphPin* PortOffExec = PortOnBr->GetElsePin();
				UK2Node_VariableSet* OffTaxV = MakeVarSet(TEXT("bTaxViewOpen"));
				Schema->TrySetDefaultValue(*FindPinCI(OffTaxV, TEXT("bTaxViewOpen"), EGPD_Input), TEXT("false"));
				LinkExec(PortOffExec, OffTaxV);
				EmitCallSelfEvt(PortOffExec, TEXT("UpdateTaxDossier"));
				PExec = PortOnBr->GetThenPin();
			}

			// 1. Pick ActivePortraitTex from DisplayedHouse (0/1/2)
			UK2Node_CallFunction* Eq0 = MakeCall(Graph, UKismetMathLibrary::StaticClass()->FindFunctionByName(TEXT("EqualEqual_IntInt")));
			Schema->TryCreateConnection(MakeVarGet(TEXT("DisplayedHouse")), FindPinCI(Eq0, TEXT("A"), EGPD_Input));
			Schema->TrySetDefaultValue(*FindPinCI(Eq0, TEXT("B"), EGPD_Input), TEXT("0"));
			UK2Node_IfThenElse* Br0 = MakeBranch();
			Schema->TryCreateConnection(FindPinCI(Eq0, TEXT("ReturnValue"), EGPD_Output), Br0->GetConditionPin());
			PExec->MakeLinkTo(Br0->GetExecPin());

			UK2Node_VariableSet* SetTex0 = MakeVarSet(TEXT("ActivePortraitTex"));
			Schema->TryCreateConnection(MakeVarGet(TEXT("PinnedPortrait_0")), FindPinCI(SetTex0, TEXT("ActivePortraitTex"), EGPD_Input));
			UEdGraphPin* T0 = Br0->GetThenPin();
			LinkExec(T0, SetTex0);

			UK2Node_CallFunction* Eq1 = MakeCall(Graph, UKismetMathLibrary::StaticClass()->FindFunctionByName(TEXT("EqualEqual_IntInt")));
			Schema->TryCreateConnection(MakeVarGet(TEXT("DisplayedHouse")), FindPinCI(Eq1, TEXT("A"), EGPD_Input));
			Schema->TrySetDefaultValue(*FindPinCI(Eq1, TEXT("B"), EGPD_Input), TEXT("1"));
			UK2Node_IfThenElse* Br1 = MakeBranch();
			Schema->TryCreateConnection(FindPinCI(Eq1, TEXT("ReturnValue"), EGPD_Output), Br1->GetConditionPin());
			Br0->GetElsePin()->MakeLinkTo(Br1->GetExecPin());

			UK2Node_VariableSet* SetTex1 = MakeVarSet(TEXT("ActivePortraitTex"));
			Schema->TryCreateConnection(MakeVarGet(TEXT("PinnedPortrait_1")), FindPinCI(SetTex1, TEXT("ActivePortraitTex"), EGPD_Input));
			UEdGraphPin* T1 = Br1->GetThenPin();
			LinkExec(T1, SetTex1);

			UK2Node_VariableSet* SetTex2 = MakeVarSet(TEXT("ActivePortraitTex"));
			Schema->TryCreateConnection(MakeVarGet(TEXT("PinnedPortrait_2")), FindPinCI(SetTex2, TEXT("ActivePortraitTex"), EGPD_Input));
			UEdGraphPin* T2 = Br1->GetElsePin();
			LinkExec(T2, SetTex2);

			UK2Node_VariableSet* MergeTex = MakeVarSet(TEXT("LoopIdxC"));
			Schema->TrySetDefaultValue(*FindPinCI(MergeTex, TEXT("LoopIdxC"), EGPD_Input), TEXT("0"));
			UEdGraphPin* MergeTexIn = FindPinCI(MergeTex, UEdGraphSchema_K2::PN_Execute.ToString(), EGPD_Input);
			T0->MakeLinkTo(MergeTexIn);
			T1->MakeLinkTo(MergeTexIn);
			T2->MakeLinkTo(MergeTexIn);
			PExec = FindPinCI(MergeTex, UEdGraphSchema_K2::PN_Then.ToString(), EGPD_Output);

			// 1b. Pick LastPaidPortraitTex from LastPaidHouse (0/1/2) so RewardSelectionScreen always shows the Claw who was just paid!
			UK2Node_CallFunction* LpEq0 = MakeCall(Graph, UKismetMathLibrary::StaticClass()->FindFunctionByName(TEXT("EqualEqual_IntInt")));
			Schema->TryCreateConnection(MakeVarGet(TEXT("LastPaidHouse")), FindPinCI(LpEq0, TEXT("A"), EGPD_Input));
			Schema->TrySetDefaultValue(*FindPinCI(LpEq0, TEXT("B"), EGPD_Input), TEXT("0"));
			UK2Node_IfThenElse* LpBr0 = MakeBranch();
			Schema->TryCreateConnection(FindPinCI(LpEq0, TEXT("ReturnValue"), EGPD_Output), LpBr0->GetConditionPin());
			PExec->MakeLinkTo(LpBr0->GetExecPin());

			UK2Node_VariableSet* SetLp0 = MakeVarSet(TEXT("LastPaidPortraitTex"));
			Schema->TryCreateConnection(MakeVarGet(TEXT("PinnedPortrait_0")), FindPinCI(SetLp0, TEXT("LastPaidPortraitTex"), EGPD_Input));
			UEdGraphPin* LpT0 = LpBr0->GetThenPin();
			LinkExec(LpT0, SetLp0);

			UK2Node_CallFunction* LpEq1 = MakeCall(Graph, UKismetMathLibrary::StaticClass()->FindFunctionByName(TEXT("EqualEqual_IntInt")));
			Schema->TryCreateConnection(MakeVarGet(TEXT("LastPaidHouse")), FindPinCI(LpEq1, TEXT("A"), EGPD_Input));
			Schema->TrySetDefaultValue(*FindPinCI(LpEq1, TEXT("B"), EGPD_Input), TEXT("1"));
			UK2Node_IfThenElse* LpBr1 = MakeBranch();
			Schema->TryCreateConnection(FindPinCI(LpEq1, TEXT("ReturnValue"), EGPD_Output), LpBr1->GetConditionPin());
			LpBr0->GetElsePin()->MakeLinkTo(LpBr1->GetExecPin());

			UK2Node_VariableSet* SetLp1 = MakeVarSet(TEXT("LastPaidPortraitTex"));
			Schema->TryCreateConnection(MakeVarGet(TEXT("PinnedPortrait_1")), FindPinCI(SetLp1, TEXT("LastPaidPortraitTex"), EGPD_Input));
			UEdGraphPin* LpT1 = LpBr1->GetThenPin();
			LinkExec(LpT1, SetLp1);

			UK2Node_VariableSet* SetLp2 = MakeVarSet(TEXT("LastPaidPortraitTex"));
			Schema->TryCreateConnection(MakeVarGet(TEXT("PinnedPortrait_2")), FindPinCI(SetLp2, TEXT("LastPaidPortraitTex"), EGPD_Input));
			UEdGraphPin* LpT2 = LpBr1->GetElsePin();
			LinkExec(LpT2, SetLp2);

			UK2Node_VariableSet* MergeLp = MakeVarSet(TEXT("LoopIdxC"));
			Schema->TrySetDefaultValue(*FindPinCI(MergeLp, TEXT("LoopIdxC"), EGPD_Input), TEXT("0"));
			UEdGraphPin* MergeLpIn = FindPinCI(MergeLp, UEdGraphSchema_K2::PN_Execute.ToString(), EGPD_Input);
			LpT0->MakeLinkTo(MergeLpIn);
			LpT1->MakeLinkTo(MergeLpIn);
			LpT2->MakeLinkTo(MergeLpIn);
			PExec = FindPinCI(MergeLp, UEdGraphSchema_K2::PN_Then.ToString(), EGPD_Output);

			// 2. Populate ImageClassArr = { UImage::StaticClass() }
			UK2Node_CallArrayFunction* ClrCls = NewObject<UK2Node_CallArrayFunction>(Graph);
			ClrCls->SetFromFunction(UKismetArrayLibrary::StaticClass()->FindFunctionByName(TEXT("Array_Clear")));
			Graph->AddNode(ClrCls, false, false);
			ClrCls->CreateNewGuid();
			ClrCls->PostPlacedNewNode();
			ClrCls->AllocateDefaultPins();
			check(Schema->TryCreateConnection(MakeVarGet(TEXT("ImageClassArr")), FindPinCI(ClrCls, TEXT("TargetArray"), EGPD_Input)));
			LinkExec(PExec, ClrCls);

			UK2Node_CallArrayFunction* AddCls = NewObject<UK2Node_CallArrayFunction>(Graph);
			AddCls->SetFromFunction(UKismetArrayLibrary::StaticClass()->FindFunctionByName(TEXT("Array_Add")));
			Graph->AddNode(AddCls, false, false);
			AddCls->CreateNewGuid();
			AddCls->PostPlacedNewNode();
			AddCls->AllocateDefaultPins();
			check(Schema->TryCreateConnection(MakeVarGet(TEXT("ImageClassArr")), FindPinCI(AddCls, TEXT("TargetArray"), EGPD_Input)));
			FindPinCI(AddCls, TEXT("NewItem"), EGPD_Input)->DefaultObject = UImage::StaticClass();
			LinkExec(PExec, AddCls);

			// 2b. Populate TextBlockClassArr = { UTextBlock::StaticClass() }
			UK2Node_CallArrayFunction* ClrTxtCls = NewObject<UK2Node_CallArrayFunction>(Graph);
			ClrTxtCls->SetFromFunction(UKismetArrayLibrary::StaticClass()->FindFunctionByName(TEXT("Array_Clear")));
			Graph->AddNode(ClrTxtCls, false, false);
			ClrTxtCls->CreateNewGuid();
			ClrTxtCls->PostPlacedNewNode();
			ClrTxtCls->AllocateDefaultPins();
			check(Schema->TryCreateConnection(MakeVarGet(TEXT("TextBlockClassArr")), FindPinCI(ClrTxtCls, TEXT("TargetArray"), EGPD_Input)));
			LinkExec(PExec, ClrTxtCls);

			UK2Node_CallArrayFunction* AddTxtCls = NewObject<UK2Node_CallArrayFunction>(Graph);
			AddTxtCls->SetFromFunction(UKismetArrayLibrary::StaticClass()->FindFunctionByName(TEXT("Array_Add")));
			Graph->AddNode(AddTxtCls, false, false);
			AddTxtCls->CreateNewGuid();
			AddTxtCls->PostPlacedNewNode();
			AddTxtCls->AllocateDefaultPins();
			check(Schema->TryCreateConnection(MakeVarGet(TEXT("TextBlockClassArr")), FindPinCI(AddTxtCls, TEXT("TargetArray"), EGPD_Input)));
			FindPinCI(AddTxtCls, TEXT("NewItem"), EGPD_Input)->DefaultObject = UTextBlock::StaticClass();
			LinkExec(PExec, AddTxtCls);

			// 2c. Reset the per-frame re-assert cache; this scan rebuilds it.
			UK2Node_CallArrayFunction* ClrPatchedImgs = MakeArrayFn(TEXT("Array_Clear"));
			check(Schema->TryCreateConnection(MakeVarGet(TEXT("PatchedImages")), FindPinCI(ClrPatchedImgs, TEXT("TargetArray"), EGPD_Input)));
			LinkExec(PExec, ClrPatchedImgs);
			UK2Node_CallArrayFunction* ClrPatchedTex = MakeArrayFn(TEXT("Array_Clear"));
			check(Schema->TryCreateConnection(MakeVarGet(TEXT("PatchedImageTex")), FindPinCI(ClrPatchedTex, TEXT("TargetArray"), EGPD_Input)));
			LinkExec(PExec, ClrPatchedTex);

			// 3. The widget list comes from TargetWidgets (filled by DiscoverPortraitWidgets), not a fresh
			//    GetAllWidgetsOfClass(UUserWidget, TopLevelOnly=false) walk of 15,000+ widgets.
			(void)SelfPin;

			UK2Node_VariableSet* ResetRew = MakeVarSet(TEXT("bRewardScreenOpen"));
			Schema->TrySetDefaultValue(*FindPinCI(ResetRew, TEXT("bRewardScreenOpen"), EGPD_Input), TEXT("false"));
			LinkExec(PExec, ResetRew);

			UK2Node_VariableSet* ResetTaxV = MakeVarSet(TEXT("bTaxViewOpen"));
			Schema->TrySetDefaultValue(*FindPinCI(ResetTaxV, TEXT("bTaxViewOpen"), EGPD_Input), TEXT("false"));
			LinkExec(PExec, ResetTaxV);

			UFunction* FindDescFn = NaviUiClass->FindFunctionByName(TEXT("FindDecendentsOfClasses"));
			check(FindDescFn);
			UFunction* InViewportFn = UUserWidget::StaticClass()->FindFunctionByName(TEXT("IsInViewport"));
			if (!InViewportFn)
			{
				UE_LOG(LogRoyalClawsBuild, Warning, TEXT("IsInViewport not found: stale top-level widgets will still be scanned"));
			}
			FProperty* BrushProp = UImage::StaticClass()->FindPropertyByName(TEXT("Brush"));
			check(BrushProp);

			EmitForEachVarArray(PExec, TEXT("TargetWidgets"), TEXT("TempPortraitIdxA"), [&](UEdGraphPin*& WExec, UEdGraphPin* WPin) {
				// TargetWidgets holds soft references: a widget garbage-collected since discovery resolves to null and is skipped.
				// From here on WPin is the resolved UUserWidget (the cast's output), not the soft array element.
				UEdGraphPin* WInvalidExec = nullptr;
				WPin = EmitResolveSoft(WExec, WPin, UUserWidget::StaticClass(), WInvalidExec);

				EmitClassifyWidget(WExec, WPin);

				UK2Node_CallFunction* IsRew = MakeCall(Graph, UKismetStringLibrary::StaticClass()->FindFunctionByName(TEXT("Contains")));
				Schema->TryCreateConnection(MakeVarGet(TEXT("CurWidgetName")), FindPinCI(IsRew, TEXT("SearchIn"), EGPD_Input));
				Schema->TrySetDefaultValue(*FindPinCI(IsRew, TEXT("Substring"), EGPD_Input), TEXT("RewardSelectionScreen"));
				UK2Node_IfThenElse* RewBr = MakeBranch();
				Schema->TryCreateConnection(FindPinCI(IsRew, TEXT("ReturnValue"), EGPD_Output), RewBr->GetConditionPin());
				WExec->MakeLinkTo(RewBr->GetExecPin());
				UEdGraphPin* SetRewExec = RewBr->GetThenPin();
				UK2Node_VariableSet* MarkRew = MakeVarSet(TEXT("bRewardScreenOpen"));
				Schema->TrySetDefaultValue(*FindPinCI(MarkRew, TEXT("bRewardScreenOpen"), EGPD_Input), TEXT("true"));
				LinkExec(SetRewExec, MarkRew);
				UK2Node_VariableSet* SetWPT_Lp = MakeVarSet(TEXT("WidgetPortraitTex"));
				Schema->TryCreateConnection(MakeVarGet(TEXT("LastPaidPortraitTex")), FindPinCI(SetWPT_Lp, TEXT("WidgetPortraitTex"), EGPD_Input));
				LinkExec(SetRewExec, SetWPT_Lp);

				UEdGraphPin* NotRewExec = RewBr->GetElsePin();
				UK2Node_VariableSet* SetWPT_Act = MakeVarSet(TEXT("WidgetPortraitTex"));
				Schema->TryCreateConnection(MakeVarGet(TEXT("ActivePortraitTex")), FindPinCI(SetWPT_Act, TEXT("WidgetPortraitTex"), EGPD_Input));
				LinkExec(NotRewExec, SetWPT_Act);

				UK2Node_VariableSet* MergeRew = MakeVarSet(TEXT("LoopIdxC"));
				Schema->TrySetDefaultValue(*FindPinCI(MergeRew, TEXT("LoopIdxC"), EGPD_Input), TEXT("0"));
				UEdGraphPin* MergeRewIn = FindPinCI(MergeRew, UEdGraphSchema_K2::PN_Execute.ToString(), EGPD_Input);
				SetRewExec->MakeLinkTo(MergeRewIn);
				NotRewExec->MakeLinkTo(MergeRewIn);
				WExec = FindPinCI(MergeRew, UEdGraphSchema_K2::PN_Then.ToString(), EGPD_Output);

				auto MakeOrW = [&](UEdGraphPin* A, UEdGraphPin* B) -> UEdGraphPin* {
					UK2Node_CallFunction* O = MakeCall(Graph, UKismetMathLibrary::StaticClass()->FindFunctionByName(TEXT("BooleanOR")));
					Schema->TryCreateConnection(A, FindPinCI(O, TEXT("A"), EGPD_Input));
					Schema->TryCreateConnection(B, FindPinCI(O, TEXT("B"), EGPD_Input));
					return FindPinCI(O, TEXT("ReturnValue"), EGPD_Output);
				};

				// If WPin is a visible Arcoview_TaxOffice/TaxReport, mark bTaxViewOpen = true
				UK2Node_CallFunction* IsWVis = MakeCall(Graph, UWidget::StaticClass()->FindFunctionByName(TEXT("IsVisible")));
				Schema->TryCreateConnection(WPin, FindPinCI(IsWVis, UEdGraphSchema_K2::PN_Self.ToString(), EGPD_Input));
				UK2Node_CallFunction* IsTaxOpenNow = MakeCall(Graph, UKismetMathLibrary::StaticClass()->FindFunctionByName(TEXT("BooleanAND")));
				Schema->TryCreateConnection(MakeVarGet(TEXT("bIsAnyTaxWidget")), FindPinCI(IsTaxOpenNow, TEXT("A"), EGPD_Input));
				Schema->TryCreateConnection(FindPinCI(IsWVis, TEXT("ReturnValue"), EGPD_Output), FindPinCI(IsTaxOpenNow, TEXT("B"), EGPD_Input));
				UK2Node_IfThenElse* TaxVisBr = MakeBranch();
				Schema->TryCreateConnection(FindPinCI(IsTaxOpenNow, TEXT("ReturnValue"), EGPD_Output), TaxVisBr->GetConditionPin());
				WExec->MakeLinkTo(TaxVisBr->GetExecPin());
				UEdGraphPin* MarkTaxExec = TaxVisBr->GetThenPin();
				UK2Node_VariableSet* MarkTax = MakeVarSet(TEXT("bTaxViewOpen"));
				Schema->TrySetDefaultValue(*FindPinCI(MarkTax, TEXT("bTaxViewOpen"), EGPD_Input), TEXT("true"));
				LinkExec(MarkTaxExec, MarkTax);
				UK2Node_VariableSet* MergeTaxV = MakeVarSet(TEXT("LoopIdxC"));
				Schema->TrySetDefaultValue(*FindPinCI(MergeTaxV, TEXT("LoopIdxC"), EGPD_Input), TEXT("0"));
				UEdGraphPin* MergeTaxVIn = FindPinCI(MergeTaxV, UEdGraphSchema_K2::PN_Execute.ToString(), EGPD_Input);
				MarkTaxExec->MakeLinkTo(MergeTaxVIn);
				TaxVisBr->GetElsePin()->MakeLinkTo(MergeTaxVIn);
				WExec = FindPinCI(MergeTaxV, UEdGraphSchema_K2::PN_Then.ToString(), EGPD_Output);

				// Every TargetWidgets entry matched at discovery; the check stays so a renamed widget is dropped.
				// EventNotif (Messages list) icons are set by PatchEventQueuePortraits, which knows each entry's quest.
				UK2Node_CallFunction* IsEvNotif = MakeCall(Graph, UKismetStringLibrary::StaticClass()->FindFunctionByName(TEXT("Contains")));
				Schema->TryCreateConnection(MakeVarGet(TEXT("CurWidgetName")), FindPinCI(IsEvNotif, TEXT("SearchIn"), EGPD_Input));
				Schema->TrySetDefaultValue(*FindPinCI(IsEvNotif, TEXT("Substring"), EGPD_Input), TEXT("EventNotif"));
				UK2Node_CallFunction* NotEvNotif = MakeCall(Graph, UKismetMathLibrary::StaticClass()->FindFunctionByName(TEXT("Not_PreBool")));
				Schema->TryCreateConnection(FindPinCI(IsEvNotif, TEXT("ReturnValue"), EGPD_Output), FindPinCI(NotEvNotif, TEXT("A"), EGPD_Input));
				UK2Node_CallFunction* WantNotEv = MakeCall(Graph, UKismetMathLibrary::StaticClass()->FindFunctionByName(TEXT("BooleanAND")));
				Schema->TryCreateConnection(MakeVarGet(TEXT("bWantWidget")), FindPinCI(WantNotEv, TEXT("A"), EGPD_Input));
				Schema->TryCreateConnection(FindPinCI(NotEvNotif, TEXT("ReturnValue"), EGPD_Output), FindPinCI(WantNotEv, TEXT("B"), EGPD_Input));
				// Skip widgets that are not on screen. The dock screen is rebuilt while it is open and the old
				// copies (top-level, parent None) stay alive until garbage collection; the 2026-12-06 log had four
				// Details_FactionDock_New at once, each a full calendar of every ship. A top-level dock screen counts as
				// on screen only while IsInViewport (added with AddToViewport/AddToPlayerScreen); every other widget
				// while its own visibility allows it.
				UEdGraphPin* LiveW = nullptr;
				{
					UK2Node_CallFunction* VisW = MakeCall(Graph, UWidget::StaticClass()->FindFunctionByName(TEXT("IsVisible")));
					Schema->TryCreateConnection(WPin, FindPinCI(VisW, UEdGraphSchema_K2::PN_Self.ToString(), EGPD_Input));
					LiveW = FindPinCI(VisW, TEXT("ReturnValue"), EGPD_Output);
					if (InViewportFn)
					{
						UK2Node_CallFunction* GetParW = MakeCall(Graph, UWidget::StaticClass()->FindFunctionByName(TEXT("GetParent")));
						Schema->TryCreateConnection(WPin, FindPinCI(GetParW, UEdGraphSchema_K2::PN_Self.ToString(), EGPD_Input));
						UK2Node_CallFunction* HasParW = MakeCall(Graph, UKismetSystemLibrary::StaticClass()->FindFunctionByName(TEXT("IsValid")));
						check(Schema->TryCreateConnection(FindPinCI(GetParW, TEXT("ReturnValue"), EGPD_Output), FindPinCI(HasParW, TEXT("Object"), EGPD_Input)));
						UK2Node_CallFunction* InVpW = MakeCall(Graph, InViewportFn);
						Schema->TryCreateConnection(WPin, FindPinCI(InVpW, UEdGraphSchema_K2::PN_Self.ToString(), EGPD_Input));
						UEdGraphPin* Attached = MakeOrW(FindPinCI(HasParW, TEXT("ReturnValue"), EGPD_Output), FindPinCI(InVpW, TEXT("ReturnValue"), EGPD_Output));
						// Only the dock screen gets the viewport test: world-space widgets such as DockedShipSpatialNotif
						// are top-level too but never "in viewport", and must keep their portrait.
						UK2Node_CallFunction* IsDockScr = MakeCall(Graph, UKismetStringLibrary::StaticClass()->FindFunctionByName(TEXT("Contains")));
						Schema->TryCreateConnection(MakeVarGet(TEXT("CurWidgetName")), FindPinCI(IsDockScr, TEXT("SearchIn"), EGPD_Input));
						Schema->TrySetDefaultValue(*FindPinCI(IsDockScr, TEXT("Substring"), EGPD_Input), TEXT("Details_FactionDock_New"));
						UK2Node_CallFunction* NotDockScr = MakeCall(Graph, UKismetMathLibrary::StaticClass()->FindFunctionByName(TEXT("Not_PreBool")));
						Schema->TryCreateConnection(FindPinCI(IsDockScr, TEXT("ReturnValue"), EGPD_Output), FindPinCI(NotDockScr, TEXT("A"), EGPD_Input));
						Attached = MakeOrW(Attached, FindPinCI(NotDockScr, TEXT("ReturnValue"), EGPD_Output));
						UK2Node_CallFunction* LiveAnd = MakeCall(Graph, UKismetMathLibrary::StaticClass()->FindFunctionByName(TEXT("BooleanAND")));
						Schema->TryCreateConnection(LiveW, FindPinCI(LiveAnd, TEXT("A"), EGPD_Input));
						Schema->TryCreateConnection(Attached, FindPinCI(LiveAnd, TEXT("B"), EGPD_Input));
						LiveW = FindPinCI(LiveAnd, TEXT("ReturnValue"), EGPD_Output);
					}
				}
				UK2Node_CallFunction* WantLive = MakeCall(Graph, UKismetMathLibrary::StaticClass()->FindFunctionByName(TEXT("BooleanAND")));
				Schema->TryCreateConnection(FindPinCI(WantNotEv, TEXT("ReturnValue"), EGPD_Output), FindPinCI(WantLive, TEXT("A"), EGPD_Input));
				Schema->TryCreateConnection(LiveW, FindPinCI(WantLive, TEXT("B"), EGPD_Input));
				UK2Node_IfThenElse* WantWBr = MakeBranch();
				Schema->TryCreateConnection(FindPinCI(WantLive, TEXT("ReturnValue"), EGPD_Output), WantWBr->GetConditionPin());
				WExec->MakeLinkTo(WantWBr->GetExecPin());
				UEdGraphPin* ScanWExec = WantWBr->GetThenPin();

				// bIsQuestCardWidget was written by EmitClassifyWidget above.
				UK2Node_VariableSet* ResetMatchQO = MakeVarSet(TEXT("bMatchedQuestOwner"));
				Schema->TrySetDefaultValue(*FindPinCI(ResetMatchQO, TEXT("bMatchedQuestOwner"), EGPD_Input), TEXT("false"));
				LinkExec(ScanWExec, ResetMatchQO);

				// If this is an individual Quest / MailLetter card, inspect its child UTextBlocks to resolve the issuing Claw's portrait!
				UK2Node_IfThenElse* QCBr = MakeBranch();
				Schema->TryCreateConnection(MakeVarGet(TEXT("bIsQuestCardWidget")), QCBr->GetConditionPin());
				ScanWExec->MakeLinkTo(QCBr->GetExecPin());
				UEdGraphPin* DoQCExec = QCBr->GetThenPin();

				UK2Node_CallFunction* FindTxts = MakeCall(Graph, FindDescFn);
				Schema->TryCreateConnection(WPin, FindPinCI(FindTxts, TEXT("searchRoot"), EGPD_Input));
				Schema->TryCreateConnection(MakeVarGet(TEXT("TextBlockClassArr")), FindPinCI(FindTxts, TEXT("candidateClasses"), EGPD_Input));
				Schema->TrySetDefaultValue(*FindPinCI(FindTxts, TEXT("ignoreHidden"), EGPD_Input), TEXT("false"));
				if (FindTxts->FindPin(UEdGraphSchema_K2::PN_Execute)) LinkExec(DoQCExec, FindTxts);

				UK2Node_VariableSet* SaveTxtArr = MakeVarSet(TEXT("TempTextWidgets"));
				Schema->TryCreateConnection(FindPinCI(FindTxts, TEXT("ReturnValue"), EGPD_Output), FindPinCI(SaveTxtArr, TEXT("TempTextWidgets"), EGPD_Input));
				LinkExec(DoQCExec, SaveTxtArr);

				EmitForEachVarArray(DoQCExec, TEXT("TempTextWidgets"), TEXT("TempTextLoopIdx"), [&](UEdGraphPin*& TLoopExec, UEdGraphPin* TxtChildPin) {
					UK2Node_DynamicCast* CastTB = NewObject<UK2Node_DynamicCast>(Graph);
					CastTB->TargetType = UTextBlock::StaticClass();
					Graph->AddNode(CastTB, false, false);
					CastTB->CreateNewGuid();
					CastTB->PostPlacedNewNode();
					CastTB->SetPurity(false);
					CastTB->AllocateDefaultPins();
					Schema->TryCreateConnection(TxtChildPin, FindPinCI(CastTB, UEdGraphSchema_K2::PN_ObjectToCast.ToString(), EGPD_Input));
					TLoopExec->MakeLinkTo(FindPinCI(CastTB, UEdGraphSchema_K2::PN_Execute.ToString(), EGPD_Input));
					UEdGraphPin* TBOk = FindPinCI(CastTB, UEdGraphSchema_K2::PN_CastSucceeded.ToString(), EGPD_Output);
					UEdGraphPin* TBPin = nullptr;
					for (UEdGraphPin* P : CastTB->Pins)
					{
						if (P && P->Direction == EGPD_Output && P->PinType.PinCategory == UEdGraphSchema_K2::PC_Object) { TBPin = P; break; }
					}
					check(TBPin);

					UK2Node_CallFunction* GetTBText = MakeCall(Graph, UTextBlock::StaticClass()->FindFunctionByName(TEXT("GetText")));
					Schema->TryCreateConnection(TBPin, FindPinCI(GetTBText, UEdGraphSchema_K2::PN_Self.ToString(), EGPD_Input));
					if (GetTBText->FindPin(UEdGraphSchema_K2::PN_Execute)) LinkExec(TBOk, GetTBText);
					UK2Node_CallFunction* TxtToStr = MakeCall(Graph, UKismetTextLibrary::StaticClass()->FindFunctionByName(TEXT("Conv_TextToString")));
					Schema->TryCreateConnection(FindPinCI(GetTBText, TEXT("ReturnValue"), EGPD_Output), FindPinCI(TxtToStr, TEXT("InText"), EGPD_Input));
					UEdGraphPin* TBStrPin = FindPinCI(TxtToStr, TEXT("ReturnValue"), EGPD_Output);

					auto MakeHasSub = [&](const FString& Sub) -> UEdGraphPin* {
						UK2Node_CallFunction* C = MakeCall(Graph, UKismetStringLibrary::StaticClass()->FindFunctionByName(TEXT("Contains")));
						Schema->TryCreateConnection(TBStrPin, FindPinCI(C, TEXT("SearchIn"), EGPD_Input));
						Schema->TrySetDefaultValue(*FindPinCI(C, TEXT("Substring"), EGPD_Input), Sub);
						return FindPinCI(C, TEXT("ReturnValue"), EGPD_Output);
					};
					UEdGraphPin* HasP = AnyClawName(ClawMatchNames0, MakeHasSub, MakeOrW);
					UEdGraphPin* HasB = AnyClawName(ClawMatchNames1, MakeHasSub, MakeOrW);
					UEdGraphPin* HasT = AnyClawName(ClawMatchNames2, MakeHasSub, MakeOrW);
					// The first Claw named on the card (its title) owns it: a later text block that names another Claw (a
					// reward such as "Lady Persiana's Displeasure" on Maine's card) must not repaint the card with her face.
					auto UnlessMatched = [&](UEdGraphPin* Has) -> UEdGraphPin* {
						UK2Node_CallFunction* NotYet = MakeCall(Graph, UKismetMathLibrary::StaticClass()->FindFunctionByName(TEXT("Not_PreBool")));
						Schema->TryCreateConnection(MakeVarGet(TEXT("bMatchedQuestOwner")), FindPinCI(NotYet, TEXT("A"), EGPD_Input));
						UK2Node_CallFunction* Both = MakeCall(Graph, UKismetMathLibrary::StaticClass()->FindFunctionByName(TEXT("BooleanAND")));
						Schema->TryCreateConnection(Has, FindPinCI(Both, TEXT("A"), EGPD_Input));
						Schema->TryCreateConnection(FindPinCI(NotYet, TEXT("ReturnValue"), EGPD_Output), FindPinCI(Both, TEXT("B"), EGPD_Input));
						return FindPinCI(Both, TEXT("ReturnValue"), EGPD_Output);
					};
					HasP = UnlessMatched(HasP);
					HasB = UnlessMatched(HasB);
					HasT = UnlessMatched(HasT);

					UK2Node_IfThenElse* PBr = MakeBranch();
					Schema->TryCreateConnection(HasP, PBr->GetConditionPin());
					TBOk->MakeLinkTo(PBr->GetExecPin());
					UEdGraphPin* SetPExec = PBr->GetThenPin();
					UK2Node_VariableSet* SetWPTP = MakeVarSet(TEXT("WidgetPortraitTex"));
					Schema->TryCreateConnection(MakeVarGet(TEXT("PinnedPortrait_0")), FindPinCI(SetWPTP, TEXT("WidgetPortraitTex"), EGPD_Input));
					LinkExec(SetPExec, SetWPTP);
					UK2Node_VariableSet* MarkP = MakeVarSet(TEXT("bMatchedQuestOwner"));
					Schema->TrySetDefaultValue(*FindPinCI(MarkP, TEXT("bMatchedQuestOwner"), EGPD_Input), TEXT("true"));
					LinkExec(SetPExec, MarkP);

					UK2Node_IfThenElse* BBr = MakeBranch();
					Schema->TryCreateConnection(HasB, BBr->GetConditionPin());
					PBr->GetElsePin()->MakeLinkTo(BBr->GetExecPin());
					UEdGraphPin* SetBExec = BBr->GetThenPin();
					UK2Node_VariableSet* SetWPTB = MakeVarSet(TEXT("WidgetPortraitTex"));
					Schema->TryCreateConnection(MakeVarGet(TEXT("PinnedPortrait_1")), FindPinCI(SetWPTB, TEXT("WidgetPortraitTex"), EGPD_Input));
					LinkExec(SetBExec, SetWPTB);
					UK2Node_VariableSet* MarkB = MakeVarSet(TEXT("bMatchedQuestOwner"));
					Schema->TrySetDefaultValue(*FindPinCI(MarkB, TEXT("bMatchedQuestOwner"), EGPD_Input), TEXT("true"));
					LinkExec(SetBExec, MarkB);

					UK2Node_IfThenElse* TBr = MakeBranch();
					Schema->TryCreateConnection(HasT, TBr->GetConditionPin());
					BBr->GetElsePin()->MakeLinkTo(TBr->GetExecPin());
					UEdGraphPin* SetTExec = TBr->GetThenPin();
					UK2Node_VariableSet* SetWPTT = MakeVarSet(TEXT("WidgetPortraitTex"));
					Schema->TryCreateConnection(MakeVarGet(TEXT("PinnedPortrait_2")), FindPinCI(SetWPTT, TEXT("WidgetPortraitTex"), EGPD_Input));
					LinkExec(SetTExec, SetWPTT);
					UK2Node_VariableSet* MarkT = MakeVarSet(TEXT("bMatchedQuestOwner"));
					Schema->TrySetDefaultValue(*FindPinCI(MarkT, TEXT("bMatchedQuestOwner"), EGPD_Input), TEXT("true"));
					LinkExec(SetTExec, MarkT);

					UK2Node_VariableSet* MergeTB = MakeVarSet(TEXT("LoopIdxC"));
					Schema->TrySetDefaultValue(*FindPinCI(MergeTB, TEXT("LoopIdxC"), EGPD_Input), TEXT("0"));
					UEdGraphPin* MergeTBIn = FindPinCI(MergeTB, UEdGraphSchema_K2::PN_Execute.ToString(), EGPD_Input);
					FindPinCI(CastTB, UEdGraphSchema_K2::PN_CastFailed.ToString(), EGPD_Output)->MakeLinkTo(MergeTBIn);
					SetPExec->MakeLinkTo(MergeTBIn);
					SetBExec->MakeLinkTo(MergeTBIn);
					SetTExec->MakeLinkTo(MergeTBIn);
					TBr->GetElsePin()->MakeLinkTo(MergeTBIn);
					TLoopExec = FindPinCI(MergeTB, UEdGraphSchema_K2::PN_Then.ToString(), EGPD_Output);
				});

				UK2Node_VariableSet* MergeQC = MakeVarSet(TEXT("LoopIdxC"));
				Schema->TrySetDefaultValue(*FindPinCI(MergeQC, TEXT("LoopIdxC"), EGPD_Input), TEXT("0"));
				UEdGraphPin* MergeQCIn = FindPinCI(MergeQC, UEdGraphSchema_K2::PN_Execute.ToString(), EGPD_Input);
				QCBr->GetElsePin()->MakeLinkTo(MergeQCIn);
				DoQCExec->MakeLinkTo(MergeQCIn);
				ScanWExec = FindPinCI(MergeQC, UEdGraphSchema_K2::PN_Then.ToString(), EGPD_Output);

				UK2Node_CallFunction* FindImgs = MakeCall(Graph, FindDescFn);
				Schema->TryCreateConnection(WPin, FindPinCI(FindImgs, TEXT("searchRoot"), EGPD_Input));
				Schema->TryCreateConnection(MakeVarGet(TEXT("ImageClassArr")), FindPinCI(FindImgs, TEXT("candidateClasses"), EGPD_Input));
				Schema->TrySetDefaultValue(*FindPinCI(FindImgs, TEXT("ignoreHidden"), EGPD_Input), TEXT("false"));
				if (FindImgs->FindPin(UEdGraphSchema_K2::PN_Execute)) LinkExec(ScanWExec, FindImgs);

				UK2Node_VariableSet* SaveChildArr = MakeVarSet(TEXT("TempChildWidgets"));
				Schema->TryCreateConnection(FindPinCI(FindImgs, TEXT("ReturnValue"), EGPD_Output), FindPinCI(SaveChildArr, TEXT("TempChildWidgets"), EGPD_Input));
				LinkExec(ScanWExec, SaveChildArr);

				EmitForEachVarArray(ScanWExec, TEXT("TempChildWidgets"), TEXT("TempPortraitIdxB"), [&](UEdGraphPin*& CExec, UEdGraphPin* ChildPin) {
					UK2Node_DynamicCast* CastImg = NewObject<UK2Node_DynamicCast>(Graph);
					CastImg->TargetType = UImage::StaticClass();
					Graph->AddNode(CastImg, false, false);
					CastImg->CreateNewGuid();
					CastImg->PostPlacedNewNode();
					CastImg->SetPurity(false);
					CastImg->AllocateDefaultPins();
					Schema->TryCreateConnection(ChildPin, FindPinCI(CastImg, UEdGraphSchema_K2::PN_ObjectToCast.ToString(), EGPD_Input));
					CExec->MakeLinkTo(FindPinCI(CastImg, UEdGraphSchema_K2::PN_Execute.ToString(), EGPD_Input));
					UEdGraphPin* OkExec = FindPinCI(CastImg, UEdGraphSchema_K2::PN_CastSucceeded.ToString(), EGPD_Output);
					UEdGraphPin* ImgPin = nullptr;
					for (UEdGraphPin* P : CastImg->Pins)
					{
						if (P && P->Direction == EGPD_Output && P->PinType.PinCategory == UEdGraphSchema_K2::PC_Object) { ImgPin = P; break; }
					}
					check(ImgPin);

					UK2Node_VariableGet* GetBrush = NewObject<UK2Node_VariableGet>(Graph);
					GetBrush->VariableReference.SetFromField<FProperty>(BrushProp, false);
					Graph->AddNode(GetBrush, false, false);
					GetBrush->CreateNewGuid();
					GetBrush->PostPlacedNewNode();
					GetBrush->AllocateDefaultPins();
					Schema->TryCreateConnection(ImgPin, FindPinCI(GetBrush, UEdGraphSchema_K2::PN_Self.ToString(), EGPD_Input));

					UK2Node_CallFunction* GetTex = MakeCall(Graph, UWidgetBlueprintLibrary::StaticClass()->FindFunctionByName(TEXT("GetBrushResourceAsTexture2D")));
					Schema->TryCreateConnection(FindPinCI(GetBrush, TEXT("Brush"), EGPD_Output), FindPinCI(GetTex, TEXT("Brush"), EGPD_Input));
					UEdGraphPin* TexPin = FindPinCI(GetTex, TEXT("ReturnValue"), EGPD_Output);

					UK2Node_CallFunction* IsTexVal = MakeCall(Graph, UKismetSystemLibrary::StaticClass()->FindFunctionByName(TEXT("IsValid")));
					Schema->TryCreateConnection(TexPin, FindPinCI(IsTexVal, TEXT("Object"), EGPD_Input));
					UK2Node_IfThenElse* TexBr = MakeBranch();
					Schema->TryCreateConnection(FindPinCI(IsTexVal, TEXT("ReturnValue"), EGPD_Output), TexBr->GetConditionPin());
					OkExec->MakeLinkTo(TexBr->GetExecPin());

					UEdGraphPin* CheckNameExec = TexBr->GetThenPin();
					UK2Node_CallFunction* TexName = MakeCall(Graph, UKismetSystemLibrary::StaticClass()->FindFunctionByName(TEXT("GetObjectName")));
					Schema->TryCreateConnection(TexPin, FindPinCI(TexName, TEXT("Object"), EGPD_Input));

					UK2Node_CallFunction* IsVanCat = MakeCall(Graph, UKismetStringLibrary::StaticClass()->FindFunctionByName(TEXT("Contains")));
					Schema->TryCreateConnection(FindPinCI(TexName, TEXT("ReturnValue"), EGPD_Output), FindPinCI(IsVanCat, TEXT("SearchIn"), EGPD_Input));
					Schema->TrySetDefaultValue(*FindPinCI(IsVanCat, TEXT("Substring"), EGPD_Input), TEXT("Whiskerwood_Cats_"));

					UK2Node_CallFunction* IsModCat = MakeCall(Graph, UKismetStringLibrary::StaticClass()->FindFunctionByName(TEXT("Contains")));
					Schema->TryCreateConnection(FindPinCI(TexName, TEXT("ReturnValue"), EGPD_Output), FindPinCI(IsModCat, TEXT("SearchIn"), EGPD_Input));
					Schema->TrySetDefaultValue(*FindPinCI(IsModCat, TEXT("Substring"), EGPD_Input), TEXT("T_Portrait_"));

					UK2Node_CallFunction* TexDiff = MakeCall(Graph, UKismetMathLibrary::StaticClass()->FindFunctionByName(TEXT("NotEqual_ObjectObject")));
					Schema->TryCreateConnection(TexPin, FindPinCI(TexDiff, TEXT("A"), EGPD_Input));
					Schema->TryCreateConnection(MakeVarGet(TEXT("WidgetPortraitTex")), FindPinCI(TexDiff, TEXT("B"), EGPD_Input));

					UK2Node_CallFunction* NotQCard = MakeCall(Graph, UKismetMathLibrary::StaticClass()->FindFunctionByName(TEXT("Not_PreBool")));
					Schema->TryCreateConnection(MakeVarGet(TEXT("bIsQuestCardWidget")), FindPinCI(NotQCard, TEXT("A"), EGPD_Input));
					UK2Node_CallFunction* AllowModSwap = MakeCall(Graph, UKismetMathLibrary::StaticClass()->FindFunctionByName(TEXT("BooleanOR")));
					Schema->TryCreateConnection(FindPinCI(NotQCard, TEXT("ReturnValue"), EGPD_Output), FindPinCI(AllowModSwap, TEXT("A"), EGPD_Input));
					Schema->TryCreateConnection(MakeVarGet(TEXT("bMatchedQuestOwner")), FindPinCI(AllowModSwap, TEXT("B"), EGPD_Input));

					UK2Node_CallFunction* ModDiffBase = MakeCall(Graph, UKismetMathLibrary::StaticClass()->FindFunctionByName(TEXT("BooleanAND")));
					Schema->TryCreateConnection(FindPinCI(IsModCat, TEXT("ReturnValue"), EGPD_Output), FindPinCI(ModDiffBase, TEXT("A"), EGPD_Input));
					Schema->TryCreateConnection(FindPinCI(TexDiff, TEXT("ReturnValue"), EGPD_Output), FindPinCI(ModDiffBase, TEXT("B"), EGPD_Input));

					UK2Node_CallFunction* ModDiff = MakeCall(Graph, UKismetMathLibrary::StaticClass()->FindFunctionByName(TEXT("BooleanAND")));
					Schema->TryCreateConnection(FindPinCI(ModDiffBase, TEXT("ReturnValue"), EGPD_Output), FindPinCI(ModDiff, TEXT("A"), EGPD_Input));
					Schema->TryCreateConnection(FindPinCI(AllowModSwap, TEXT("ReturnValue"), EGPD_Output), FindPinCI(ModDiff, TEXT("B"), EGPD_Input));

					UK2Node_CallFunction* ShouldPatch = MakeCall(Graph, UKismetMathLibrary::StaticClass()->FindFunctionByName(TEXT("BooleanOR")));
					Schema->TryCreateConnection(FindPinCI(IsVanCat, TEXT("ReturnValue"), EGPD_Output), FindPinCI(ShouldPatch, TEXT("A"), EGPD_Input));
					Schema->TryCreateConnection(FindPinCI(ModDiff, TEXT("ReturnValue"), EGPD_Output), FindPinCI(ShouldPatch, TEXT("B"), EGPD_Input));

					// A quest card or letter that names no Claw (Duke Micalico's opening letters, "Underground Riches", the
					// game's own quests) keeps the game's portrait: only cards matched to a Claw, and the tax family
					// widgets, are painted. Before 1.5.0 an unmatched card took the visiting Claw's face.
					UK2Node_CallFunction* PatchAllowed = MakeCall(Graph, UKismetMathLibrary::StaticClass()->FindFunctionByName(TEXT("BooleanAND")));
					Schema->TryCreateConnection(FindPinCI(ShouldPatch, TEXT("ReturnValue"), EGPD_Output), FindPinCI(PatchAllowed, TEXT("A"), EGPD_Input));
					Schema->TryCreateConnection(FindPinCI(AllowModSwap, TEXT("ReturnValue"), EGPD_Output), FindPinCI(PatchAllowed, TEXT("B"), EGPD_Input));
					UK2Node_IfThenElse* PatchBr = MakeBranch();
					Schema->TryCreateConnection(FindPinCI(PatchAllowed, TEXT("ReturnValue"), EGPD_Output), PatchBr->GetConditionPin());
					CheckNameExec->MakeLinkTo(PatchBr->GetExecPin());

					UEdGraphPin* DoPatchExec = PatchBr->GetThenPin();
					// 1.6.3: a tax screen image still showing a game portrait: keep that texture (once per image) for the
					// Tax Collector's visit. Recorded before SetBrushFromTexture, while TexPin is still the game's.
					{
						UK2Node_CallArrayFunction* FindOrig = MakeArrayFn(TEXT("Array_Find"));
						check(Schema->TryCreateConnection(MakeVarGet(TEXT("PortraitOrigImgs")), FindPinCI(FindOrig, TEXT("TargetArray"), EGPD_Input)));
						check(Schema->TryCreateConnection(MakeToSoft(ImgPin), FindPinCI(FindOrig, TEXT("ItemToFind"), EGPD_Input)));
						UK2Node_CallFunction* NotKept = MakeCall(Graph, UKismetMathLibrary::StaticClass()->FindFunctionByName(TEXT("Less_IntInt")));
						Schema->TryCreateConnection(FindPinCI(FindOrig, TEXT("ReturnValue"), EGPD_Output), FindPinCI(NotKept, TEXT("A"), EGPD_Input));
						Schema->TrySetDefaultValue(*FindPinCI(NotKept, TEXT("B"), EGPD_Input), TEXT("0"));
						UK2Node_CallFunction* NotCard = MakeCall(Graph, UKismetMathLibrary::StaticClass()->FindFunctionByName(TEXT("Not_PreBool")));
						Schema->TryCreateConnection(MakeVarGet(TEXT("bIsQuestCardWidget")), FindPinCI(NotCard, TEXT("A"), EGPD_Input));
						UK2Node_CallFunction* KeepA = MakeCall(Graph, UKismetMathLibrary::StaticClass()->FindFunctionByName(TEXT("BooleanAND")));
						Schema->TryCreateConnection(FindPinCI(IsVanCat, TEXT("ReturnValue"), EGPD_Output), FindPinCI(KeepA, TEXT("A"), EGPD_Input));
						Schema->TryCreateConnection(FindPinCI(NotCard, TEXT("ReturnValue"), EGPD_Output), FindPinCI(KeepA, TEXT("B"), EGPD_Input));
						UK2Node_CallFunction* KeepB = MakeCall(Graph, UKismetMathLibrary::StaticClass()->FindFunctionByName(TEXT("BooleanAND")));
						Schema->TryCreateConnection(FindPinCI(KeepA, TEXT("ReturnValue"), EGPD_Output), FindPinCI(KeepB, TEXT("A"), EGPD_Input));
						Schema->TryCreateConnection(FindPinCI(NotKept, TEXT("ReturnValue"), EGPD_Output), FindPinCI(KeepB, TEXT("B"), EGPD_Input));
						// Only in the two Base Game modes: the other modes never need them, and stay as in 1.6.2.
						UK2Node_CallFunction* InCollMode = MakeCall(Graph, UKismetStringLibrary::StaticClass()->FindFunctionByName(TEXT("EqualEqual_StrStr")));
						Schema->TryCreateConnection(MakeVarGet(TEXT("LastModeOption")), FindPinCI(InCollMode, TEXT("A"), EGPD_Input));
						Schema->TrySetDefaultValue(*FindPinCI(InCollMode, TEXT("B"), EGPD_Input), RcModeCollector);
						UK2Node_CallFunction* InBaseMode = MakeCall(Graph, UKismetStringLibrary::StaticClass()->FindFunctionByName(TEXT("EqualEqual_StrStr")));
						Schema->TryCreateConnection(MakeVarGet(TEXT("LastModeOption")), FindPinCI(InBaseMode, TEXT("A"), EGPD_Input));
						Schema->TrySetDefaultValue(*FindPinCI(InBaseMode, TEXT("B"), EGPD_Input), RcModeAlwaysBase);
						UK2Node_CallFunction* InEither = MakeCall(Graph, UKismetMathLibrary::StaticClass()->FindFunctionByName(TEXT("BooleanOR")));
						Schema->TryCreateConnection(FindPinCI(InCollMode, TEXT("ReturnValue"), EGPD_Output), FindPinCI(InEither, TEXT("A"), EGPD_Input));
						Schema->TryCreateConnection(FindPinCI(InBaseMode, TEXT("ReturnValue"), EGPD_Output), FindPinCI(InEither, TEXT("B"), EGPD_Input));
						UK2Node_CallFunction* KeepC = MakeCall(Graph, UKismetMathLibrary::StaticClass()->FindFunctionByName(TEXT("BooleanAND")));
						Schema->TryCreateConnection(FindPinCI(KeepB, TEXT("ReturnValue"), EGPD_Output), FindPinCI(KeepC, TEXT("A"), EGPD_Input));
						Schema->TryCreateConnection(FindPinCI(InEither, TEXT("ReturnValue"), EGPD_Output), FindPinCI(KeepC, TEXT("B"), EGPD_Input));
						UK2Node_IfThenElse* KeepOrigBr = MakeBranch();
						Schema->TryCreateConnection(FindPinCI(KeepC, TEXT("ReturnValue"), EGPD_Output), KeepOrigBr->GetConditionPin());
						DoPatchExec->MakeLinkTo(KeepOrigBr->GetExecPin());
						UEdGraphPin* KeepOrigExec = KeepOrigBr->GetThenPin();
						UK2Node_CallArrayFunction* AddOrigImg = MakeArrayFn(TEXT("Array_Add"));
						check(Schema->TryCreateConnection(MakeVarGet(TEXT("PortraitOrigImgs")), FindPinCI(AddOrigImg, TEXT("TargetArray"), EGPD_Input)));
						check(Schema->TryCreateConnection(MakeToSoft(ImgPin), FindPinCI(AddOrigImg, TEXT("NewItem"), EGPD_Input)));
						LinkExec(KeepOrigExec, AddOrigImg);
						UK2Node_CallArrayFunction* AddOrigTex = MakeArrayFn(TEXT("Array_Add"));
						check(Schema->TryCreateConnection(MakeVarGet(TEXT("PortraitOrigTex")), FindPinCI(AddOrigTex, TEXT("TargetArray"), EGPD_Input)));
						check(Schema->TryCreateConnection(TexPin, FindPinCI(AddOrigTex, TEXT("NewItem"), EGPD_Input)));
						LinkExec(KeepOrigExec, AddOrigTex);
						UK2Node_VariableSet* MergeOrig = MakeMergeSink();
						UEdGraphPin* MergeOrigIn = FindPinCI(MergeOrig, UEdGraphSchema_K2::PN_Execute.ToString(), EGPD_Input);
						KeepOrigExec->MakeLinkTo(MergeOrigIn);
						KeepOrigBr->GetElsePin()->MakeLinkTo(MergeOrigIn);
						DoPatchExec = FindPinCI(MergeOrig, UEdGraphSchema_K2::PN_Then.ToString(), EGPD_Output);
					}
					UK2Node_CallFunction* SetImgTex = MakeCall(Graph, UImage::StaticClass()->FindFunctionByName(TEXT("SetBrushFromTexture")));
					Schema->TryCreateConnection(ImgPin, FindPinCI(SetImgTex, UEdGraphSchema_K2::PN_Self.ToString(), EGPD_Input));
					Schema->TryCreateConnection(MakeVarGet(TEXT("WidgetPortraitTex")), FindPinCI(SetImgTex, TEXT("Texture"), EGPD_Input));
					Schema->TrySetDefaultValue(*FindPinCI(SetImgTex, TEXT("bMatchSize"), EGPD_Input), TEXT("false"));
					LinkExec(DoPatchExec, SetImgTex);

					// Remember every image that now shows the portrait this widget wants, so the per-frame
					// ReassertClawPortraits pass can undo vanilla overwrites without another full widget scan.
					// (Pure nodes re-evaluate here, so this sees the texture after SetBrushFromTexture.)
					UK2Node_VariableGet* GetBrushRec = NewObject<UK2Node_VariableGet>(Graph);
					GetBrushRec->VariableReference.SetFromField<FProperty>(BrushProp, false);
					Graph->AddNode(GetBrushRec, false, false);
					GetBrushRec->CreateNewGuid();
					GetBrushRec->PostPlacedNewNode();
					GetBrushRec->AllocateDefaultPins();
					Schema->TryCreateConnection(ImgPin, FindPinCI(GetBrushRec, UEdGraphSchema_K2::PN_Self.ToString(), EGPD_Input));
					UK2Node_CallFunction* GetTexRec = MakeCall(Graph, UWidgetBlueprintLibrary::StaticClass()->FindFunctionByName(TEXT("GetBrushResourceAsTexture2D")));
					Schema->TryCreateConnection(FindPinCI(GetBrushRec, TEXT("Brush"), EGPD_Output), FindPinCI(GetTexRec, TEXT("Brush"), EGPD_Input));
					UEdGraphPin* TexRecPin = FindPinCI(GetTexRec, TEXT("ReturnValue"), EGPD_Output);
					UK2Node_CallFunction* TexNameRec = MakeCall(Graph, UKismetSystemLibrary::StaticClass()->FindFunctionByName(TEXT("GetObjectName")));
					Schema->TryCreateConnection(TexRecPin, FindPinCI(TexNameRec, TEXT("Object"), EGPD_Input));
					UK2Node_CallFunction* IsModCatRec = MakeCall(Graph, UKismetStringLibrary::StaticClass()->FindFunctionByName(TEXT("Contains")));
					Schema->TryCreateConnection(FindPinCI(TexNameRec, TEXT("ReturnValue"), EGPD_Output), FindPinCI(IsModCatRec, TEXT("SearchIn"), EGPD_Input));
					Schema->TrySetDefaultValue(*FindPinCI(IsModCatRec, TEXT("Substring"), EGPD_Input), TEXT("T_Portrait_"));
					UK2Node_CallFunction* SameTexRec = MakeCall(Graph, UKismetMathLibrary::StaticClass()->FindFunctionByName(TEXT("EqualEqual_ObjectObject")));
					Schema->TryCreateConnection(TexRecPin, FindPinCI(SameTexRec, TEXT("A"), EGPD_Input));
					Schema->TryCreateConnection(MakeVarGet(TEXT("WidgetPortraitTex")), FindPinCI(SameTexRec, TEXT("B"), EGPD_Input));
					UK2Node_CallFunction* RecCond = MakeCall(Graph, UKismetMathLibrary::StaticClass()->FindFunctionByName(TEXT("BooleanAND")));
					Schema->TryCreateConnection(FindPinCI(IsModCatRec, TEXT("ReturnValue"), EGPD_Output), FindPinCI(RecCond, TEXT("A"), EGPD_Input));
					Schema->TryCreateConnection(FindPinCI(SameTexRec, TEXT("ReturnValue"), EGPD_Output), FindPinCI(RecCond, TEXT("B"), EGPD_Input));
					UK2Node_IfThenElse* RecBr = MakeBranch();
					Schema->TryCreateConnection(FindPinCI(RecCond, TEXT("ReturnValue"), EGPD_Output), RecBr->GetConditionPin());
					PatchBr->GetElsePin()->MakeLinkTo(RecBr->GetExecPin());
					DoPatchExec->MakeLinkTo(RecBr->GetExecPin());
					UEdGraphPin* RecExec = RecBr->GetThenPin();
					UK2Node_CallArrayFunction* AddPatchedImg = MakeArrayFn(TEXT("Array_Add"));
					check(Schema->TryCreateConnection(MakeVarGet(TEXT("PatchedImages")), FindPinCI(AddPatchedImg, TEXT("TargetArray"), EGPD_Input)));
					check(Schema->TryCreateConnection(MakeToSoft(ImgPin), FindPinCI(AddPatchedImg, TEXT("NewItem"), EGPD_Input)));
					LinkExec(RecExec, AddPatchedImg);
					UK2Node_CallArrayFunction* AddPatchedTex = MakeArrayFn(TEXT("Array_Add"));
					check(Schema->TryCreateConnection(MakeVarGet(TEXT("PatchedImageTex")), FindPinCI(AddPatchedTex, TEXT("TargetArray"), EGPD_Input)));
					check(Schema->TryCreateConnection(MakeVarGet(TEXT("WidgetPortraitTex")), FindPinCI(AddPatchedTex, TEXT("NewItem"), EGPD_Input)));
					LinkExec(RecExec, AddPatchedTex);

					UK2Node_VariableSet* MergeChild = MakeMergeSink();
					UEdGraphPin* MergeChildIn = FindPinCI(MergeChild, UEdGraphSchema_K2::PN_Execute.ToString(), EGPD_Input);
					FindPinCI(CastImg, UEdGraphSchema_K2::PN_CastFailed.ToString(), EGPD_Output)->MakeLinkTo(MergeChildIn);
					TexBr->GetElsePin()->MakeLinkTo(MergeChildIn);
					RecBr->GetElsePin()->MakeLinkTo(MergeChildIn);
					RecExec->MakeLinkTo(MergeChildIn);
					CExec = FindPinCI(MergeChild, UEdGraphSchema_K2::PN_Then.ToString(), EGPD_Output);
				});

				UK2Node_VariableSet* MergeWantW = MakeVarSet(TEXT("LoopIdxC"));
				Schema->TrySetDefaultValue(*FindPinCI(MergeWantW, TEXT("LoopIdxC"), EGPD_Input), TEXT("0"));
				UEdGraphPin* MergeWantWIn = FindPinCI(MergeWantW, UEdGraphSchema_K2::PN_Execute.ToString(), EGPD_Input);
				WantWBr->GetElsePin()->MakeLinkTo(MergeWantWIn);
				ScanWExec->MakeLinkTo(MergeWantWIn);
				WInvalidExec->MakeLinkTo(MergeWantWIn);
				WExec = FindPinCI(MergeWantW, UEdGraphSchema_K2::PN_Then.ToString(), EGPD_Output);
			});

			// Drop the last target's child lists so these strong arrays do not keep a closed widget alive.
			UK2Node_CallArrayFunction* ClrTxts = MakeArrayFn(TEXT("Array_Clear"));
			check(Schema->TryCreateConnection(MakeVarGet(TEXT("TempTextWidgets")), FindPinCI(ClrTxts, TEXT("TargetArray"), EGPD_Input)));
			LinkExec(PExec, ClrTxts);
			UK2Node_CallArrayFunction* ClrKids = MakeArrayFn(TEXT("Array_Clear"));
			check(Schema->TryCreateConnection(MakeVarGet(TEXT("TempChildWidgets")), FindPinCI(ClrKids, TEXT("TargetArray"), EGPD_Input)));
			LinkExec(PExec, ClrKids);

			EmitCallSelfEvt(PExec, TEXT("PatchEventQueuePortraits"));
			EmitCallSelfEvt(PExec, TEXT("UpdateTaxDossier"));
		}();

		// --- Wire ReceiveTick (TG_PostUpdateWork, also while paused) ---
		// Portrait work is split so no frame walks the whole widget list in Blueprint:
		//  - every frame while bDiscoveryActive: DiscoverPortraitWidgets classifies up to PortraitDiscoveryShard
		//    widgets of the GetAllWidgetsOfClass snapshot and collects name matches into PendingTargets;
		//  - every PortraitFullScanFrames frames: PatchClawPortraits walks only TargetWidgets (a few dozen), then
		//    CheckPortraitWidgetChange starts a new discovery pass if the UUserWidget count changed, or after
		//    PortraitDiscoveryFallbackChecks quiet checks (~2 s at 60 fps) so swapped-in widgets are still found;
		//  - every other frame: ReassertClawPortraits re-applies the textures the last pass set on PatchedImages,
		//    which keeps vanilla per-frame overwrites (AArcoSystems::Tick) from showing.
		{
			constexpr int32 PortraitFullScanFrames = 10;
			UEdGraphPin* RTExec = FindPinCI(TickEvt, UEdGraphSchema_K2::PN_Then.ToString(), EGPD_Output);
			UK2Node_CallFunction* AddTC = MakeCall(Graph, UKismetMathLibrary::StaticClass()->FindFunctionByName(TEXT("Add_IntInt")));
			Schema->TryCreateConnection(MakeVarGet(TEXT("PortraitTickCount")), FindPinCI(AddTC, TEXT("A"), EGPD_Input));
			Schema->TrySetDefaultValue(*FindPinCI(AddTC, TEXT("B"), EGPD_Input), TEXT("1"));
			UK2Node_CallFunction* ModTC = MakeCall(Graph, UKismetMathLibrary::StaticClass()->FindFunctionByName(TEXT("Percent_IntInt")));
			Schema->TryCreateConnection(FindPinCI(AddTC, TEXT("ReturnValue"), EGPD_Output), FindPinCI(ModTC, TEXT("A"), EGPD_Input));
			Schema->TrySetDefaultValue(*FindPinCI(ModTC, TEXT("B"), EGPD_Input), FString::FromInt(PortraitFullScanFrames));
			UK2Node_VariableSet* SaveTC = MakeVarSet(TEXT("PortraitTickCount"));
			Schema->TryCreateConnection(FindPinCI(ModTC, TEXT("ReturnValue"), EGPD_Output), FindPinCI(SaveTC, TEXT("PortraitTickCount"), EGPD_Input));
			LinkExec(RTExec, SaveTC);

			// Mod option RoyalClaws-Portraits = "Off": no portrait work at all. Drop any pass in progress (and its
			// strong snapshot) and force a fresh discovery when the option comes back on.
			UK2Node_IfThenElse* EnabledBr = MakeBranch();
			Schema->TryCreateConnection(MakeVarGet(TEXT("bPortraitsEnabled")), EnabledBr->GetConditionPin());
			RTExec->MakeLinkTo(EnabledBr->GetExecPin());
			{
				UEdGraphPin* OffExec = EnabledBr->GetElsePin();
				UK2Node_CallArrayFunction* ClrOffSnap = MakeArrayFn(TEXT("Array_Clear"));
				check(Schema->TryCreateConnection(MakeVarGet(TEXT("TempWidgets")), FindPinCI(ClrOffSnap, TEXT("TargetArray"), EGPD_Input)));
				LinkExec(OffExec, ClrOffSnap);
				UK2Node_VariableSet* OffInactive = MakeVarSet(TEXT("bDiscoveryActive"));
				Schema->TrySetDefaultValue(*FindPinCI(OffInactive, TEXT("bDiscoveryActive"), EGPD_Input), TEXT("false"));
				LinkExec(OffExec, OffInactive);
				UK2Node_VariableSet* OffCount = MakeVarSet(TEXT("LastWidgetCount"));
				Schema->TrySetDefaultValue(*FindPinCI(OffCount, TEXT("LastWidgetCount"), EGPD_Input), TEXT("-1"));
				LinkExec(OffExec, OffCount);
			}
			RTExec = EnabledBr->GetThenPin();

			// Discovery shard (only while a pass is running).
			UK2Node_IfThenElse* DiscBr = MakeBranch();
			Schema->TryCreateConnection(MakeVarGet(TEXT("bDiscoveryActive")), DiscBr->GetConditionPin());
			RTExec->MakeLinkTo(DiscBr->GetExecPin());
			UEdGraphPin* DiscExec = DiscBr->GetThenPin();
			EmitCallSelfEvt(DiscExec, TEXT("DiscoverPortraitWidgets"));
			UK2Node_VariableSet* MergeDisc = MakeMergeSink();
			UEdGraphPin* MergeDiscIn = FindPinCI(MergeDisc, UEdGraphSchema_K2::PN_Execute.ToString(), EGPD_Input);
			DiscExec->MakeLinkTo(MergeDiscIn);
			DiscBr->GetElsePin()->MakeLinkTo(MergeDiscIn);
			RTExec = FindPinCI(MergeDisc, UEdGraphSchema_K2::PN_Then.ToString(), EGPD_Output);

			UK2Node_CallFunction* IsZeroTC = MakeCall(Graph, UKismetMathLibrary::StaticClass()->FindFunctionByName(TEXT("EqualEqual_IntInt")));
			Schema->TryCreateConnection(MakeVarGet(TEXT("PortraitTickCount")), FindPinCI(IsZeroTC, TEXT("A"), EGPD_Input));
			Schema->TrySetDefaultValue(*FindPinCI(IsZeroTC, TEXT("B"), EGPD_Input), TEXT("0"));
			UK2Node_IfThenElse* TickPatchBr = MakeBranch();
			Schema->TryCreateConnection(FindPinCI(IsZeroTC, TEXT("ReturnValue"), EGPD_Output), TickPatchBr->GetConditionPin());
			RTExec->MakeLinkTo(TickPatchBr->GetExecPin());
			UEdGraphPin* FullScanExec = TickPatchBr->GetThenPin();
			EmitCallSelfEvt(FullScanExec, TEXT("PatchClawPortraits"));
			EmitCallSelfEvt(FullScanExec, TEXT("CheckPortraitWidgetChange"));
			// The Blood Tithe card repair runs from this Tick, which keeps running while Gift Supplies pauses the game (a
			// looping timer does not). Last in the chain and counted with the Blood Tithe part, so the safety net can drop
			// it with that part.
			{
				const int32 TitheCallStart = Graph->Nodes.Num();
				EmitCallSelfEvt(FullScanExec, TEXT("PatchTitheCards"));
				for (int32 i = TitheCallStart; i < Graph->Nodes.Num(); ++i) TitheNodes.Add(Graph->Nodes[i]);
			}
			if (bTitheLog)
			{
				const int32 LogCallStart = Graph->Nodes.Num();
				EmitCallSelfEvt(FullScanExec, TEXT("TitheRegard"));
				for (int32 i = LogCallStart; i < Graph->Nodes.Num(); ++i) TitheLogNodes.Add(Graph->Nodes[i]);
			}
			UEdGraphPin* ReassertExec = TickPatchBr->GetElsePin();
			EmitCallSelfEvt(ReassertExec, TEXT("ReassertClawPortraits"));
		}

		// --- Wire CheckPortraitWidgetChange: start a discovery pass when the UUserWidget population changed ---
		// GetAllWidgetsOfClass itself is native and cheap; only the per-widget Blueprint loop was expensive.
		{
			constexpr int32 PortraitDiscoveryFallbackChecks = 12;
			UEdGraphPin* CExec = FindPinCI(CheckWidgetChangeEvt, UEdGraphSchema_K2::PN_Then.ToString(), EGPD_Output);
			UEdGraphPin* SelfPin = FindPinCI(MakeSelf(Graph), UEdGraphSchema_K2::PN_Self.ToString(), EGPD_Output);

			// A pass already running owns TempWidgets: leave it alone.
			UK2Node_IfThenElse* BusyBr = MakeBranch();
			Schema->TryCreateConnection(MakeVarGet(TEXT("bDiscoveryActive")), BusyBr->GetConditionPin());
			CExec->MakeLinkTo(BusyBr->GetExecPin());
			CExec = BusyBr->GetElsePin();

			UK2Node_CallFunction* GetAllW = MakeCall(Graph, UWidgetBlueprintLibrary::StaticClass()->FindFunctionByName(TEXT("GetAllWidgetsOfClass")));
			Schema->TryCreateConnection(SelfPin, FindPinCI(GetAllW, TEXT("WorldContextObject"), EGPD_Input));
			FindPinCI(GetAllW, TEXT("WidgetClass"), EGPD_Input)->DefaultObject = UUserWidget::StaticClass();
			Schema->TrySetDefaultValue(*FindPinCI(GetAllW, TEXT("TopLevelOnly"), EGPD_Input), TEXT("false"));
			LinkExec(CExec, GetAllW);

			UK2Node_VariableSet* SaveWArr = MakeVarSet(TEXT("TempWidgets"));
			Schema->TryCreateConnection(FindPinCI(GetAllW, TEXT("FoundWidgets"), EGPD_Output), FindPinCI(SaveWArr, TEXT("TempWidgets"), EGPD_Input));
			LinkExec(CExec, SaveWArr);
			// Event-graph outputs live in the persistent ubergraph frame, which GC treats as a reference, so empty
			// FoundWidgets now rather than let it hold every widget until the next check.
			UK2Node_CallArrayFunction* ClrFound = MakeArrayFn(TEXT("Array_Clear"));
			check(Schema->TryCreateConnection(FindPinCI(GetAllW, TEXT("FoundWidgets"), EGPD_Output), FindPinCI(ClrFound, TEXT("TargetArray"), EGPD_Input)));
			LinkExec(CExec, ClrFound);

			UK2Node_CallArrayFunction* LenW = MakeArrayFn(TEXT("Array_Length"));
			check(Schema->TryCreateConnection(MakeVarGet(TEXT("TempWidgets")), FindPinCI(LenW, TEXT("TargetArray"), EGPD_Input)));
			UEdGraphPin* LenWPin = FindPinCI(LenW, TEXT("ReturnValue"), EGPD_Output);

			UK2Node_CallFunction* CountChanged = MakeCall(Graph, UKismetMathLibrary::StaticClass()->FindFunctionByName(TEXT("NotEqual_IntInt")));
			Schema->TryCreateConnection(LenWPin, FindPinCI(CountChanged, TEXT("A"), EGPD_Input));
			Schema->TryCreateConnection(MakeVarGet(TEXT("LastWidgetCount")), FindPinCI(CountChanged, TEXT("B"), EGPD_Input));
			UK2Node_CallFunction* FallbackDue = MakeCall(Graph, UKismetMathLibrary::StaticClass()->FindFunctionByName(TEXT("GreaterEqual_IntInt")));
			Schema->TryCreateConnection(MakeVarGet(TEXT("DiscoveryFallbackCount")), FindPinCI(FallbackDue, TEXT("A"), EGPD_Input));
			Schema->TrySetDefaultValue(*FindPinCI(FallbackDue, TEXT("B"), EGPD_Input), FString::FromInt(PortraitDiscoveryFallbackChecks - 1));
			UK2Node_CallFunction* StartDisc = MakeCall(Graph, UKismetMathLibrary::StaticClass()->FindFunctionByName(TEXT("BooleanOR")));
			Schema->TryCreateConnection(FindPinCI(CountChanged, TEXT("ReturnValue"), EGPD_Output), FindPinCI(StartDisc, TEXT("A"), EGPD_Input));
			Schema->TryCreateConnection(FindPinCI(FallbackDue, TEXT("ReturnValue"), EGPD_Output), FindPinCI(StartDisc, TEXT("B"), EGPD_Input));

			UK2Node_IfThenElse* StartBr = MakeBranch();
			Schema->TryCreateConnection(FindPinCI(StartDisc, TEXT("ReturnValue"), EGPD_Output), StartBr->GetConditionPin());
			CExec->MakeLinkTo(StartBr->GetExecPin());

			UEdGraphPin* GoExec = StartBr->GetThenPin();
			UK2Node_VariableSet* SaveCount = MakeVarSet(TEXT("LastWidgetCount"));
			Schema->TryCreateConnection(LenWPin, FindPinCI(SaveCount, TEXT("LastWidgetCount"), EGPD_Input));
			LinkExec(GoExec, SaveCount);
			UK2Node_VariableSet* ResetFallback = MakeVarSet(TEXT("DiscoveryFallbackCount"));
			Schema->TrySetDefaultValue(*FindPinCI(ResetFallback, TEXT("DiscoveryFallbackCount"), EGPD_Input), TEXT("0"));
			LinkExec(GoExec, ResetFallback);
			UK2Node_VariableSet* ResetScan = MakeVarSet(TEXT("ScanIdx"));
			Schema->TrySetDefaultValue(*FindPinCI(ResetScan, TEXT("ScanIdx"), EGPD_Input), TEXT("0"));
			LinkExec(GoExec, ResetScan);
			UK2Node_CallArrayFunction* ClrPending = MakeArrayFn(TEXT("Array_Clear"));
			check(Schema->TryCreateConnection(MakeVarGet(TEXT("PendingTargets")), FindPinCI(ClrPending, TEXT("TargetArray"), EGPD_Input)));
			LinkExec(GoExec, ClrPending);
			UK2Node_VariableSet* SetActive = MakeVarSet(TEXT("bDiscoveryActive"));
			Schema->TrySetDefaultValue(*FindPinCI(SetActive, TEXT("bDiscoveryActive"), EGPD_Input), TEXT("true"));
			LinkExec(GoExec, SetActive);

			// Generated widget names (WBP_X_C_1234) never repeat, so KnownNonTargetNames only grows: empty it
			// past PortraitNameCacheMax entries (a few MB of strings at most) and let it refill.
			constexpr int32 PortraitNameCacheMax = 50000;
			UK2Node_CallFunction* CacheLen = MakeCall(Graph, UBlueprintSetLibrary::StaticClass()->FindFunctionByName(TEXT("Set_Length")));
			check(Schema->TryCreateConnection(MakeVarGet(TEXT("KnownNonTargetNames")), FindPinCI(CacheLen, TEXT("TargetSet"), EGPD_Input)));
			UK2Node_CallFunction* CacheFull = MakeCall(Graph, UKismetMathLibrary::StaticClass()->FindFunctionByName(TEXT("Greater_IntInt")));
			Schema->TryCreateConnection(FindPinCI(CacheLen, TEXT("ReturnValue"), EGPD_Output), FindPinCI(CacheFull, TEXT("A"), EGPD_Input));
			Schema->TrySetDefaultValue(*FindPinCI(CacheFull, TEXT("B"), EGPD_Input), FString::FromInt(PortraitNameCacheMax));
			UK2Node_IfThenElse* CacheFullBr = MakeBranch();
			Schema->TryCreateConnection(FindPinCI(CacheFull, TEXT("ReturnValue"), EGPD_Output), CacheFullBr->GetConditionPin());
			GoExec->MakeLinkTo(CacheFullBr->GetExecPin());
			UEdGraphPin* ClrCacheExec = CacheFullBr->GetThenPin();
			UK2Node_CallFunction* ClrCache = MakeCall(Graph, UBlueprintSetLibrary::StaticClass()->FindFunctionByName(TEXT("Set_Clear")));
			check(Schema->TryCreateConnection(MakeVarGet(TEXT("KnownNonTargetNames")), FindPinCI(ClrCache, TEXT("TargetSet"), EGPD_Input)));
			LinkExec(ClrCacheExec, ClrCache);

			// Nothing changed: count towards the fallback and drop the snapshot's widget references.
			UEdGraphPin* IdleExec = StartBr->GetElsePin();
			UK2Node_CallFunction* AddFb = MakeCall(Graph, UKismetMathLibrary::StaticClass()->FindFunctionByName(TEXT("Add_IntInt")));
			Schema->TryCreateConnection(MakeVarGet(TEXT("DiscoveryFallbackCount")), FindPinCI(AddFb, TEXT("A"), EGPD_Input));
			Schema->TrySetDefaultValue(*FindPinCI(AddFb, TEXT("B"), EGPD_Input), TEXT("1"));
			UK2Node_VariableSet* SaveFb = MakeVarSet(TEXT("DiscoveryFallbackCount"));
			Schema->TryCreateConnection(FindPinCI(AddFb, TEXT("ReturnValue"), EGPD_Output), FindPinCI(SaveFb, TEXT("DiscoveryFallbackCount"), EGPD_Input));
			LinkExec(IdleExec, SaveFb);
			UK2Node_CallArrayFunction* ClrSnap = MakeArrayFn(TEXT("Array_Clear"));
			check(Schema->TryCreateConnection(MakeVarGet(TEXT("TempWidgets")), FindPinCI(ClrSnap, TEXT("TargetArray"), EGPD_Input)));
			LinkExec(IdleExec, ClrSnap);
		}

		// --- Wire DiscoverPortraitWidgets: classify the next PortraitDiscoveryShard widgets of TempWidgets ---
		// ScanIdx persists across frames; when it reaches the end, PendingTargets becomes TargetWidgets and
		// PatchClawPortraits runs straight away so newly found widgets are patched this frame.
		{
			constexpr int32 PortraitDiscoveryShard = 2000;
			UEdGraphPin* DExec = FindPinCI(DiscoverWidgetsEvt, UEdGraphSchema_K2::PN_Then.ToString(), EGPD_Output);

			UK2Node_CallArrayFunction* LenA = MakeArrayFn(TEXT("Array_Length"));
			check(Schema->TryCreateConnection(MakeVarGet(TEXT("TempWidgets")), FindPinCI(LenA, TEXT("TargetArray"), EGPD_Input)));
			UK2Node_CallFunction* AddShard = MakeCall(Graph, UKismetMathLibrary::StaticClass()->FindFunctionByName(TEXT("Add_IntInt")));
			Schema->TryCreateConnection(MakeVarGet(TEXT("ScanIdx")), FindPinCI(AddShard, TEXT("A"), EGPD_Input));
			Schema->TrySetDefaultValue(*FindPinCI(AddShard, TEXT("B"), EGPD_Input), FString::FromInt(PortraitDiscoveryShard));
			UK2Node_CallFunction* MinEnd = MakeCall(Graph, UKismetMathLibrary::StaticClass()->FindFunctionByName(TEXT("Min")));
			Schema->TryCreateConnection(FindPinCI(AddShard, TEXT("ReturnValue"), EGPD_Output), FindPinCI(MinEnd, TEXT("A"), EGPD_Input));
			Schema->TryCreateConnection(FindPinCI(LenA, TEXT("ReturnValue"), EGPD_Output), FindPinCI(MinEnd, TEXT("B"), EGPD_Input));
			UK2Node_VariableSet* SaveEnd = MakeVarSet(TEXT("ScanShardEnd"));
			Schema->TryCreateConnection(FindPinCI(MinEnd, TEXT("ReturnValue"), EGPD_Output), FindPinCI(SaveEnd, TEXT("ScanShardEnd"), EGPD_Input));
			LinkExec(DExec, SaveEnd);

			// while (ScanIdx < ScanShardEnd)
			UK2Node_CallFunction* LessEnd = MakeCall(Graph, UKismetMathLibrary::StaticClass()->FindFunctionByName(TEXT("Less_IntInt")));
			Schema->TryCreateConnection(MakeVarGet(TEXT("ScanIdx")), FindPinCI(LessEnd, TEXT("A"), EGPD_Input));
			Schema->TryCreateConnection(MakeVarGet(TEXT("ScanShardEnd")), FindPinCI(LessEnd, TEXT("B"), EGPD_Input));
			UK2Node_IfThenElse* ShardBr = MakeBranch();
			Schema->TryCreateConnection(FindPinCI(LessEnd, TEXT("ReturnValue"), EGPD_Output), ShardBr->GetConditionPin());
			DExec->MakeLinkTo(ShardBr->GetExecPin());

			UK2Node_CallArrayFunction* GetW = MakeArrayFn(TEXT("Array_Get"));
			check(Schema->TryCreateConnection(MakeVarGet(TEXT("TempWidgets")), FindPinCI(GetW, TEXT("TargetArray"), EGPD_Input)));
			check(Schema->TryCreateConnection(MakeVarGet(TEXT("ScanIdx")), FindPinCI(GetW, TEXT("Index"), EGPD_Input)));
			UEdGraphPin* ItemPin = FindPinCI(GetW, TEXT("Item"), EGPD_Output);

			UEdGraphPin* BodyExec = ShardBr->GetThenPin();
			EmitStoreWidgetName(BodyExec, ItemPin);

			// Known non-match by name: one Set_Contains instead of the classifier.
			UK2Node_CallFunction* IsKnown = MakeCall(Graph, UBlueprintSetLibrary::StaticClass()->FindFunctionByName(TEXT("Set_Contains")));
			check(Schema->TryCreateConnection(MakeVarGet(TEXT("KnownNonTargetNames")), FindPinCI(IsKnown, TEXT("TargetSet"), EGPD_Input)));
			check(Schema->TryCreateConnection(MakeVarGet(TEXT("CurWidgetName")), FindPinCI(IsKnown, TEXT("ItemToFind"), EGPD_Input)));
			UK2Node_IfThenElse* KnownBr = MakeBranch();
			Schema->TryCreateConnection(FindPinCI(IsKnown, TEXT("ReturnValue"), EGPD_Output), KnownBr->GetConditionPin());
			if (IsKnown->FindPin(UEdGraphSchema_K2::PN_Execute)) LinkExec(BodyExec, IsKnown);
			BodyExec->MakeLinkTo(KnownBr->GetExecPin());
			UEdGraphPin* NewNameExec = KnownBr->GetElsePin();

			EmitClassifyName(NewNameExec);
			UK2Node_IfThenElse* KeepBr = MakeBranch();
			Schema->TryCreateConnection(MakeVarGet(TEXT("bWantWidget")), KeepBr->GetConditionPin());
			NewNameExec->MakeLinkTo(KeepBr->GetExecPin());
			UEdGraphPin* KeepExec = KeepBr->GetThenPin();
			UK2Node_CallArrayFunction* AddTarget = MakeArrayFn(TEXT("Array_Add"));
			check(Schema->TryCreateConnection(MakeVarGet(TEXT("PendingTargets")), FindPinCI(AddTarget, TEXT("TargetArray"), EGPD_Input)));
			check(Schema->TryCreateConnection(MakeToSoft(ItemPin), FindPinCI(AddTarget, TEXT("NewItem"), EGPD_Input)));
			LinkExec(KeepExec, AddTarget);
			UEdGraphPin* RememberExec = KeepBr->GetElsePin();
			UK2Node_CallFunction* AddKnown = MakeCall(Graph, UBlueprintSetLibrary::StaticClass()->FindFunctionByName(TEXT("Set_Add")));
			check(Schema->TryCreateConnection(MakeVarGet(TEXT("KnownNonTargetNames")), FindPinCI(AddKnown, TEXT("TargetSet"), EGPD_Input)));
			check(Schema->TryCreateConnection(MakeVarGet(TEXT("CurWidgetName")), FindPinCI(AddKnown, TEXT("NewItem"), EGPD_Input)));
			LinkExec(RememberExec, AddKnown);

			UK2Node_VariableSet* MergeKeep = MakeMergeSink();
			UEdGraphPin* MergeKeepIn = FindPinCI(MergeKeep, UEdGraphSchema_K2::PN_Execute.ToString(), EGPD_Input);
			KnownBr->GetThenPin()->MakeLinkTo(MergeKeepIn);
			KeepExec->MakeLinkTo(MergeKeepIn);
			RememberExec->MakeLinkTo(MergeKeepIn);
			BodyExec = FindPinCI(MergeKeep, UEdGraphSchema_K2::PN_Then.ToString(), EGPD_Output);

			UK2Node_CallFunction* IncScan = MakeCall(Graph, UKismetMathLibrary::StaticClass()->FindFunctionByName(TEXT("Add_IntInt")));
			Schema->TryCreateConnection(MakeVarGet(TEXT("ScanIdx")), FindPinCI(IncScan, TEXT("A"), EGPD_Input));
			Schema->TrySetDefaultValue(*FindPinCI(IncScan, TEXT("B"), EGPD_Input), TEXT("1"));
			UK2Node_VariableSet* SaveScan = MakeVarSet(TEXT("ScanIdx"));
			Schema->TryCreateConnection(FindPinCI(IncScan, TEXT("ReturnValue"), EGPD_Output), FindPinCI(SaveScan, TEXT("ScanIdx"), EGPD_Input));
			LinkExec(BodyExec, SaveScan);
			BodyExec->MakeLinkTo(ShardBr->GetExecPin());

			// Shard done: finished the whole snapshot?
			UEdGraphPin* AfterExec = ShardBr->GetElsePin();
			UK2Node_CallArrayFunction* LenB = MakeArrayFn(TEXT("Array_Length"));
			check(Schema->TryCreateConnection(MakeVarGet(TEXT("TempWidgets")), FindPinCI(LenB, TEXT("TargetArray"), EGPD_Input)));
			UK2Node_CallFunction* AtEnd = MakeCall(Graph, UKismetMathLibrary::StaticClass()->FindFunctionByName(TEXT("GreaterEqual_IntInt")));
			Schema->TryCreateConnection(MakeVarGet(TEXT("ScanIdx")), FindPinCI(AtEnd, TEXT("A"), EGPD_Input));
			Schema->TryCreateConnection(FindPinCI(LenB, TEXT("ReturnValue"), EGPD_Output), FindPinCI(AtEnd, TEXT("B"), EGPD_Input));
			UK2Node_IfThenElse* DoneBr = MakeBranch();
			Schema->TryCreateConnection(FindPinCI(AtEnd, TEXT("ReturnValue"), EGPD_Output), DoneBr->GetConditionPin());
			AfterExec->MakeLinkTo(DoneBr->GetExecPin());

			UEdGraphPin* FinishExec = DoneBr->GetThenPin();
			UK2Node_VariableSet* PublishTargets = MakeVarSet(TEXT("TargetWidgets"));
			check(Schema->TryCreateConnection(MakeVarGet(TEXT("PendingTargets")), FindPinCI(PublishTargets, TEXT("TargetWidgets"), EGPD_Input)));
			LinkExec(FinishExec, PublishTargets);
			UK2Node_CallArrayFunction* ClrPend = MakeArrayFn(TEXT("Array_Clear"));
			check(Schema->TryCreateConnection(MakeVarGet(TEXT("PendingTargets")), FindPinCI(ClrPend, TEXT("TargetArray"), EGPD_Input)));
			LinkExec(FinishExec, ClrPend);
			UK2Node_CallArrayFunction* ClrSnap = MakeArrayFn(TEXT("Array_Clear"));
			check(Schema->TryCreateConnection(MakeVarGet(TEXT("TempWidgets")), FindPinCI(ClrSnap, TEXT("TargetArray"), EGPD_Input)));
			LinkExec(FinishExec, ClrSnap);
			UK2Node_VariableSet* ClearActive = MakeVarSet(TEXT("bDiscoveryActive"));
			Schema->TrySetDefaultValue(*FindPinCI(ClearActive, TEXT("bDiscoveryActive"), EGPD_Input), TEXT("false"));
			LinkExec(FinishExec, ClearActive);
			EmitCallSelfEvt(FinishExec, TEXT("PatchClawPortraits"));
		}

		// --- Wire RefreshPortraitOption: bPortraitsEnabled = (ReadModOptionValue("RoyalClaws-Portraits") != "Off") ---
		// Called from OnSaveLoaded and at the start of every OnTimerTick, so a change in Mod Settings applies within 1 s.
		{
			UEdGraphPin* OExec = FindPinCI(RefreshPortraitOptEvt, UEdGraphSchema_K2::PN_Then.ToString(), EGPD_Output);
			UEdGraphPin* SelfPin = nullptr;
			UEdGraphPin* ApiPin = nullptr;
			EmitGetModApi(Graph, ModApiClass, OExec, SelfPin, ApiPin);
			UK2Node_CallFunction* ReadPort = MakeModApiCall(Graph, ModApiClass, TEXT("ReadModOptionValue"), ApiPin, SelfPin);
			Schema->TrySetDefaultValue(*FindPinCI(ReadPort, TEXT("optionId"), EGPD_Input), TEXT("RoyalClaws-Portraits"));
			Schema->TrySetDefaultValue(*FindPinCI(ReadPort, TEXT("fallbackValue"), EGPD_Input), TEXT("On"));
			LinkExec(OExec, ReadPort);
			UK2Node_CallFunction* NotOff = MakeCall(Graph, UKismetStringLibrary::StaticClass()->FindFunctionByName(TEXT("NotEqual_StrStr")));
			Schema->TryCreateConnection(FindPinCI(ReadPort, TEXT("ReturnValue"), EGPD_Output), FindPinCI(NotOff, TEXT("A"), EGPD_Input));
			Schema->TrySetDefaultValue(*FindPinCI(NotOff, TEXT("B"), EGPD_Input), TEXT("Off"));
			UK2Node_VariableSet* SaveEnabled = MakeVarSet(TEXT("bPortraitsEnabled"));
			Schema->TryCreateConnection(FindPinCI(NotOff, TEXT("ReturnValue"), EGPD_Output), FindPinCI(SaveEnabled, TEXT("bPortraitsEnabled"), EGPD_Input));
			LinkExec(OExec, SaveEnabled);
		}

		// --- Wire LogPortraitStats (every 300 OnTimerTick ticks, about 5 min): one modlog.txt line for FPS / leak checks ---
		// "[RoyalClaws] Perf: widgets=N targets=N images=N nameCache=N portraits=On|Off". A widget count that keeps
		// climbing over a session means something is holding orphaned widgets alive again.
		{
			UEdGraphPin* SExec = FindPinCI(LogPortraitStatsEvt, UEdGraphSchema_K2::PN_Then.ToString(), EGPD_Output);
			UEdGraphPin* SelfPin = nullptr;
			UEdGraphPin* ApiPin = nullptr;
			EmitGetModApi(Graph, ModApiClass, SExec, SelfPin, ApiPin);

			UK2Node_CallFunction* GetAllW = MakeCall(Graph, UWidgetBlueprintLibrary::StaticClass()->FindFunctionByName(TEXT("GetAllWidgetsOfClass")));
			Schema->TryCreateConnection(SelfPin, FindPinCI(GetAllW, TEXT("WorldContextObject"), EGPD_Input));
			FindPinCI(GetAllW, TEXT("WidgetClass"), EGPD_Input)->DefaultObject = UUserWidget::StaticClass();
			Schema->TrySetDefaultValue(*FindPinCI(GetAllW, TEXT("TopLevelOnly"), EGPD_Input), TEXT("false"));
			LinkExec(SExec, GetAllW);
			UK2Node_CallArrayFunction* LenAll = MakeArrayFn(TEXT("Array_Length"));
			check(Schema->TryCreateConnection(FindPinCI(GetAllW, TEXT("FoundWidgets"), EGPD_Output), FindPinCI(LenAll, TEXT("TargetArray"), EGPD_Input)));
			// Snapshot the count before emptying FoundWidgets (same GC reason as in CheckPortraitWidgetChange).
			UK2Node_VariableSet* SaveLen = MakeVarSet(TEXT("LastLoggedWidgetCount"));
			Schema->TryCreateConnection(FindPinCI(LenAll, TEXT("ReturnValue"), EGPD_Output), FindPinCI(SaveLen, TEXT("LastLoggedWidgetCount"), EGPD_Input));
			LinkExec(SExec, SaveLen);
			UK2Node_CallArrayFunction* ClrFound = MakeArrayFn(TEXT("Array_Clear"));
			check(Schema->TryCreateConnection(FindPinCI(GetAllW, TEXT("FoundWidgets"), EGPD_Output), FindPinCI(ClrFound, TEXT("TargetArray"), EGPD_Input)));
			LinkExec(SExec, ClrFound);

			auto IntStr = [&](UEdGraphPin* IntPin) -> UEdGraphPin* {
				UK2Node_CallFunction* C = MakeCall(Graph, UKismetStringLibrary::StaticClass()->FindFunctionByName(TEXT("Conv_IntToString")));
				Schema->TryCreateConnection(IntPin, FindPinCI(C, TEXT("InInt"), EGPD_Input));
				return FindPinCI(C, TEXT("ReturnValue"), EGPD_Output);
			};
			auto ArrLen = [&](const TCHAR* ArrVar) -> UEdGraphPin* {
				UK2Node_CallArrayFunction* L = MakeArrayFn(TEXT("Array_Length"));
				check(Schema->TryCreateConnection(MakeVarGet(ArrVar), FindPinCI(L, TEXT("TargetArray"), EGPD_Input)));
				return FindPinCI(L, TEXT("ReturnValue"), EGPD_Output);
			};
			UK2Node_CallFunction* SetLen = MakeCall(Graph, UBlueprintSetLibrary::StaticClass()->FindFunctionByName(TEXT("Set_Length")));
			check(Schema->TryCreateConnection(MakeVarGet(TEXT("KnownNonTargetNames")), FindPinCI(SetLen, TEXT("TargetSet"), EGPD_Input)));
			UK2Node_CallFunction* OnOff = MakeCall(Graph, UKismetStringLibrary::StaticClass()->FindFunctionByName(TEXT("Conv_BoolToString")));
			Schema->TryCreateConnection(MakeVarGet(TEXT("bPortraitsEnabled")), FindPinCI(OnOff, TEXT("InBool"), EGPD_Input));

			// Build the line left to right with Concat_StrStr.
			UEdGraphPin* Line = nullptr;
			auto Append = [&](const TCHAR* Literal, UEdGraphPin* ValuePin) {
				UK2Node_CallFunction* C1 = MakeCall(Graph, UKismetStringLibrary::StaticClass()->FindFunctionByName(TEXT("Concat_StrStr")));
				if (Line) Schema->TryCreateConnection(Line, FindPinCI(C1, TEXT("A"), EGPD_Input));
				Schema->TrySetDefaultValue(*FindPinCI(C1, TEXT("B"), EGPD_Input), Literal);
				UK2Node_CallFunction* C2 = MakeCall(Graph, UKismetStringLibrary::StaticClass()->FindFunctionByName(TEXT("Concat_StrStr")));
				Schema->TryCreateConnection(FindPinCI(C1, TEXT("ReturnValue"), EGPD_Output), FindPinCI(C2, TEXT("A"), EGPD_Input));
				Schema->TryCreateConnection(ValuePin, FindPinCI(C2, TEXT("B"), EGPD_Input));
				Line = FindPinCI(C2, TEXT("ReturnValue"), EGPD_Output);
			};
			Append(TEXT("widgets="), IntStr(MakeVarGet(TEXT("LastLoggedWidgetCount"))));
			Append(TEXT(" targets="), IntStr(ArrLen(TEXT("TargetWidgets"))));
			Append(TEXT(" images="), IntStr(ArrLen(TEXT("PatchedImages"))));
			Append(TEXT(" nameCache="), IntStr(FindPinCI(SetLen, TEXT("ReturnValue"), EGPD_Output)));
			Append(TEXT(" portraitsEnabled="), FindPinCI(OnOff, TEXT("ReturnValue"), EGPD_Output));
			EmitLogPin(Graph, Schema, ModApiClass, SExec, ApiPin, SelfPin, TEXT("[RoyalClaws] Perf: "), Line);
		}

		// --- Wire PatchTitheCards: Baron Maine's Blood Tithe gift cards ---
		// The gift screen cannot draw AgentLoss cards: each shows the raw title key, the placeholder texts "Title" and
		// "AgentLoss", and a missing-image icon. Every 10 frames (ReceiveTick, also while the gift screen pauses the game),
		// each visible gift widget's text blocks are rewritten by their current text: a "sacrifice." key becomes its
		// translated title, "Title" the Blood Tithe heading (one line) and "AgentLoss" that card's cost line
		// (rc.tithe.<card>.cost), in parchment instead of magenta. The card's warning icon becomes Baron Maine's portrait,
		// untinted, at card-icon size. Main removes these nodes if they fail.
		[&]() // own function, so Main stays under the compiler size limit (C4883)
		{
			const int32 TitheStart = Graph->Nodes.Num();
			UEdGraphPin* TExec = FindPinCI(TitheEvt, UEdGraphSchema_K2::PN_Then.ToString(), EGPD_Output);
			UEdGraphPin* TSelf = nullptr;
			UEdGraphPin* TApi = nullptr;
			EmitGetModApi(Graph, ModApiClass, TExec, TSelf, TApi);
			UFunction* FindDescFn = NaviUiClass ? NaviUiClass->FindFunctionByName(TEXT("FindDecendentsOfClasses")) : nullptr;
			UE_LOG(LogRoyalClawsBuild, Display, TEXT("Blood Tithe cards: FindDecendentsOfClasses=%d LocWords=%d"),
				FindDescFn != nullptr, GLocApi.CanReadWords() ? 1 : 0);
			if (FindDescFn && GLocApi.CanReadWords())
			{
				auto Lit = [&](const FString& Str) -> UEdGraphPin* {
					UK2Node_CallFunction* C = MakeCall(Graph, UKismetStringLibrary::StaticClass()->FindFunctionByName(TEXT("Concat_StrStr")));
					Schema->TrySetDefaultValue(*FindPinCI(C, TEXT("A"), EGPD_Input), Str);
					return FindPinCI(C, TEXT("ReturnValue"), EGPD_Output);
				};
				auto Cat = [&](UEdGraphPin* A, UEdGraphPin* B) -> UEdGraphPin* {
					UK2Node_CallFunction* C = MakeCall(Graph, UKismetStringLibrary::StaticClass()->FindFunctionByName(TEXT("Concat_StrStr")));
					Schema->TryCreateConnection(A, FindPinCI(C, TEXT("A"), EGPD_Input));
					Schema->TryCreateConnection(B, FindPinCI(C, TEXT("B"), EGPD_Input));
					return FindPinCI(C, TEXT("ReturnValue"), EGPD_Output);
				};
				auto ObjName = [&](UEdGraphPin* Obj) -> UEdGraphPin* {
					UK2Node_CallFunction* N = MakeCall(Graph, UKismetSystemLibrary::StaticClass()->FindFunctionByName(TEXT("GetObjectName")));
					Schema->TryCreateConnection(Obj, FindPinCI(N, TEXT("Object"), EGPD_Input));
					return FindPinCI(N, TEXT("ReturnValue"), EGPD_Output);
				};
				auto StrFn2 = [&](const TCHAR* Fn, UEdGraphPin* A, UEdGraphPin* B, const TCHAR* BLit, const TCHAR* APin, const TCHAR* BPin) -> UEdGraphPin* {
					UK2Node_CallFunction* C = MakeCall(Graph, UKismetStringLibrary::StaticClass()->FindFunctionByName(Fn));
					Schema->TryCreateConnection(A, FindPinCI(C, APin, EGPD_Input));
					if (B) Schema->TryCreateConnection(B, FindPinCI(C, BPin, EGPD_Input));
					else Schema->TrySetDefaultValue(*FindPinCI(C, BPin, EGPD_Input), BLit);
					return FindPinCI(C, TEXT("ReturnValue"), EGPD_Output);
				};
				auto Eq = [&](UEdGraphPin* A, UEdGraphPin* B, const TCHAR* BLit) { return StrFn2(TEXT("EqualEqual_StrStr"), A, B, BLit, TEXT("A"), TEXT("B")); };
				auto Ne = [&](UEdGraphPin* A, UEdGraphPin* B, const TCHAR* BLit) { return StrFn2(TEXT("NotEqual_StrStr"), A, B, BLit, TEXT("A"), TEXT("B")); };
				auto Has = [&](UEdGraphPin* A, const TCHAR* Sub) { return StrFn2(TEXT("Contains"), A, nullptr, Sub, TEXT("SearchIn"), TEXT("Substring")); };
				auto And = [&](UEdGraphPin* A, UEdGraphPin* B) -> UEdGraphPin* {
					UK2Node_CallFunction* O = MakeCall(Graph, UKismetMathLibrary::StaticClass()->FindFunctionByName(TEXT("BooleanAND")));
					Schema->TryCreateConnection(A, FindPinCI(O, TEXT("A"), EGPD_Input));
					Schema->TryCreateConnection(B, FindPinCI(O, TEXT("B"), EGPD_Input));
					return FindPinCI(O, TEXT("ReturnValue"), EGPD_Output);
				};
				auto Or = [&](UEdGraphPin* A, UEdGraphPin* B) -> UEdGraphPin* {
					UK2Node_CallFunction* O = MakeCall(Graph, UKismetMathLibrary::StaticClass()->FindFunctionByName(TEXT("BooleanOR")));
					Schema->TryCreateConnection(A, FindPinCI(O, TEXT("A"), EGPD_Input));
					Schema->TryCreateConnection(B, FindPinCI(O, TEXT("B"), EGPD_Input));
					return FindPinCI(O, TEXT("ReturnValue"), EGPD_Output);
				};
				auto If = [&](UEdGraphPin*& Exec, UEdGraphPin* Cond, TFunctionRef<void(UEdGraphPin*&)> Body) {
					UK2Node_IfThenElse* Br = MakeBranch();
					Schema->TryCreateConnection(Cond, Br->GetConditionPin());
					Exec->MakeLinkTo(Br->GetExecPin());
					UEdGraphPin* Yes = Br->GetThenPin();
					Body(Yes);
					UK2Node_VariableSet* M = MakeMergeSink();
					UEdGraphPin* MIn = FindPinCI(M, UEdGraphSchema_K2::PN_Execute.ToString(), EGPD_Input);
					Yes->MakeLinkTo(MIn);
					Br->GetElsePin()->MakeLinkTo(MIn);
					Exec = FindPinCI(M, UEdGraphSchema_K2::PN_Then.ToString(), EGPD_Output);
				};
				auto SetVar = [&](UEdGraphPin*& Exec, const TCHAR* Var, UEdGraphPin* Val, const TCHAR* ValLit) {
					UK2Node_VariableSet* S = MakeVarSet(Var);
					if (Val) Schema->TryCreateConnection(Val, FindPinCI(S, Var, EGPD_Input));
					else Schema->TrySetDefaultValue(*FindPinCI(S, Var, EGPD_Input), ValLit);
					LinkExec(Exec, S);
				};
				auto Log = [&](UEdGraphPin*& Exec, const TCHAR* Prefix, UEdGraphPin* Line) {
					EmitLogPin(Graph, Schema, ModApiClass, Exec, TApi, TSelf, Prefix, Line);
				};

				// Runs from ReceiveTick, which keeps going while Gift Supplies pauses the game. Each gift card is a user
				// widget of its own (Gift_BadDef, GiftOption_Frame, GiftOptionContent_*) that DiscoverPortraitWidgets adds to
				// TargetWidgets, so each card is searched from its own widget tree, and every pass re-applies the repaint.
				UEdGraphPin* OExec = TExec;

				UEdGraphPin* LmPin = EmitGetLocManager(Graph, Schema, OExec, TSelf);
				auto Word = [&](UEdGraphPin*& Exec, UEdGraphPin* KeyStr) -> UEdGraphPin* {
					UK2Node_CallFunction* N = EmitLocManagerCall(Graph, Schema, GLocApi.GetWordFromKey, LmPin, TSelf, Exec);
					if (UEdGraphPin* KP = FindParamPin(N, { UEdGraphSchema_K2::PC_Name, UEdGraphSchema_K2::PC_String }))
					{
						Schema->TryCreateConnection(ConvertStringLike(Graph, Schema, KeyStr, KP->PinType.PinCategory), KP);
					}
					return ConvertStringLike(Graph, Schema, FindFirstOutputDataPin(N), UEdGraphSchema_K2::PC_String);
				};
				auto IfElse = [&](UEdGraphPin*& Exec, UEdGraphPin* Cond, TFunctionRef<void(UEdGraphPin*&)> Yes, TFunctionRef<void(UEdGraphPin*&)> No) {
					UK2Node_IfThenElse* Br = MakeBranch();
					Schema->TryCreateConnection(Cond, Br->GetConditionPin());
					Exec->MakeLinkTo(Br->GetExecPin());
					UEdGraphPin* Y = Br->GetThenPin();
					UEdGraphPin* N = Br->GetElsePin();
					Yes(Y);
					No(N);
					UK2Node_VariableSet* M = MakeMergeSink();
					UEdGraphPin* MIn = FindPinCI(M, UEdGraphSchema_K2::PN_Execute.ToString(), EGPD_Input);
					Y->MakeLinkTo(MIn);
					N->MakeLinkTo(MIn);
					Exec = FindPinCI(M, UEdGraphSchema_K2::PN_Then.ToString(), EGPD_Output);
				};
				auto Not = [&](UEdGraphPin* A) -> UEdGraphPin* {
					UK2Node_CallFunction* N = MakeCall(Graph, UKismetMathLibrary::StaticClass()->FindFunctionByName(TEXT("Not_PreBool")));
					Schema->TryCreateConnection(A, FindPinCI(N, TEXT("A"), EGPD_Input));
					return FindPinCI(N, TEXT("ReturnValue"), EGPD_Output);
				};
				auto IntStr = [&](UEdGraphPin* A) -> UEdGraphPin* {
					UK2Node_CallFunction* N = MakeCall(Graph, UKismetStringLibrary::StaticClass()->FindFunctionByName(TEXT("Conv_IntToString")));
					Schema->TryCreateConnection(A, FindPinCI(N, TEXT("InInt"), EGPD_Input));
					return FindPinCI(N, TEXT("ReturnValue"), EGPD_Output);
				};
				auto CastPure = [&](UEdGraphPin* Obj, UClass* Cls) -> UEdGraphPin* {
					UK2Node_DynamicCast* C = NewObject<UK2Node_DynamicCast>(Graph);
					C->TargetType = Cls;
					Graph->AddNode(C, false, false);
					C->CreateNewGuid();
					C->PostPlacedNewNode();
					C->SetPurity(true);
					C->AllocateDefaultPins();
					Schema->TryCreateConnection(Obj, FindPinCI(C, UEdGraphSchema_K2::PN_ObjectToCast.ToString(), EGPD_Input));
					UEdGraphPin* Out = nullptr;
					for (UEdGraphPin* P : C->Pins) { if (P && P->Direction == EGPD_Output && P->PinType.PinCategory == UEdGraphSchema_K2::PC_Object) { Out = P; break; } }
					check(Out);
					return Out;
				};
				auto Valid = [&](UEdGraphPin* Obj) -> UEdGraphPin* {
					UK2Node_CallFunction* V = MakeCall(Graph, UKismetSystemLibrary::StaticClass()->FindFunctionByName(TEXT("IsValid")));
					Schema->TryCreateConnection(Obj, FindPinCI(V, TEXT("Object"), EGPD_Input));
					return FindPinCI(V, TEXT("ReturnValue"), EGPD_Output);
				};
				auto TextOf = [&](UEdGraphPin*& Exec, UEdGraphPin* TB) -> UEdGraphPin* {
					UK2Node_CallFunction* GetT = MakeCall(Graph, UTextBlock::StaticClass()->FindFunctionByName(TEXT("GetText")));
					Schema->TryCreateConnection(TB, FindPinCI(GetT, UEdGraphSchema_K2::PN_Self.ToString(), EGPD_Input));
					if (GetT->FindPin(UEdGraphSchema_K2::PN_Execute)) LinkExec(Exec, GetT);
					UK2Node_CallFunction* ToStr = MakeCall(Graph, UKismetTextLibrary::StaticClass()->FindFunctionByName(TEXT("Conv_TextToString")));
					Schema->TryCreateConnection(FindPinCI(GetT, TEXT("ReturnValue"), EGPD_Output), FindPinCI(ToStr, TEXT("InText"), EGPD_Input));
					return FindPinCI(ToStr, TEXT("ReturnValue"), EGPD_Output);
				};
				FProperty* BrushProp = UImage::StaticClass()->FindPropertyByName(TEXT("Brush"));
				check(BrushProp);
				auto BrushName = [&](UEdGraphPin* Img) -> UEdGraphPin* {
					UK2Node_VariableGet* GetBrush = NewObject<UK2Node_VariableGet>(Graph);
					GetBrush->VariableReference.SetFromField<FProperty>(BrushProp, false);
					Graph->AddNode(GetBrush, false, false);
					GetBrush->CreateNewGuid();
					GetBrush->PostPlacedNewNode();
					GetBrush->AllocateDefaultPins();
					Schema->TryCreateConnection(Img, FindPinCI(GetBrush, UEdGraphSchema_K2::PN_Self.ToString(), EGPD_Input));
					UK2Node_CallFunction* GetRes = MakeCall(Graph, UWidgetBlueprintLibrary::StaticClass()->FindFunctionByName(TEXT("GetBrushResource")));
					Schema->TryCreateConnection(FindPinCI(GetBrush, TEXT("Brush"), EGPD_Output), FindPinCI(GetRes, TEXT("Brush"), EGPD_Input));
					return ObjName(FindPinCI(GetRes, TEXT("ReturnValue"), EGPD_Output));
				};
				auto SetStrVar = [&](UEdGraphPin*& Exec, const TCHAR* Var, UEdGraphPin* Val) { SetVar(Exec, Var, Val, nullptr); };
				// A warm parchment colour, close to the vanilla card text; the bad-definition card draws its text in magenta.
				auto Recolour = [&](UEdGraphPin*& Exec, UEdGraphPin* TB) {
					UK2Node_CallFunction* SetC = MakeCall(Graph, UTextBlock::StaticClass()->FindFunctionByName(TEXT("SetColorAndOpacity")));
					if (!SetC) return;
					Schema->TryCreateConnection(TB, FindPinCI(SetC, UEdGraphSchema_K2::PN_Self.ToString(), EGPD_Input));
					if (UEdGraphPin* CP = FindPinCI(SetC, TEXT("InColorAndOpacity"), EGPD_Input))
					{
						Schema->TrySetDefaultValue(*CP, TEXT("(SpecifiedColor=(R=0.930000,G=0.800000,B=0.560000,A=1.000000),ColorUseRule=UseColor_Specified)"));
					}
					LinkExec(Exec, SetC);
				};

				// Per card: title key, English title, cost key, English cost (strings.txt). The English is a fallback for
				// when the loc lookup returns nothing or the key itself.
				struct FTitheCard { const TCHAR* Id; const TCHAR* TitleEn; const TCHAR* CostEn; };
				// 1.5: the game takes asCount random whiskers for an AgentLoss card (it ignores any profession), so the
				// three cards take 1, 2 or 3 whiskers and say so.
				const FTitheCard Cards[3] = {
					{ TEXT("one"), TEXT("BLOOD TITHE: Maine Takes 1 Whisker"), TEXT("Lose 1 Random Whisker") },
					{ TEXT("two"), TEXT("BLOOD TITHE: Maine Takes 2 Whiskers"), TEXT("Lose 2 Random Whiskers, +1 Regard") },
					{ TEXT("three"), TEXT("BLOOD TITHE: Maine Takes 3 Whiskers"), TEXT("Lose 3 Random Whiskers, +2 Regard") },
				};

				// After a text is set: parchment colour, the heading kept on one line, and the card counted for the log line.
				auto Finish = [&](UEdGraphPin*& Exec, UEdGraphPin* TB, bool bOneLine) {
					Recolour(Exec, TB);
					if (bOneLine)
					{
						if (UFunction* WrapFn = UTextBlock::StaticClass()->FindFunctionByName(TEXT("SetAutoWrapText")))
						{
							UK2Node_CallFunction* Wrap = MakeCall(Graph, WrapFn);
							Schema->TryCreateConnection(TB, FindPinCI(Wrap, UEdGraphSchema_K2::PN_Self.ToString(), EGPD_Input));
							Schema->TrySetDefaultValue(*FindPinCI(Wrap, TEXT("InAutoTextWrap"), EGPD_Input), TEXT("false"));
							LinkExec(Exec, Wrap);
						}
					}
					UK2Node_CallFunction* AddDone = MakeCall(Graph, UBlueprintSetLibrary::StaticClass()->FindFunctionByName(TEXT("Set_Add")));
					check(Schema->TryCreateConnection(MakeVarGet(TEXT("TitheDone")), FindPinCI(AddDone, TEXT("TargetSet"), EGPD_Input)));
					check(Schema->TryCreateConnection(MakeVarGet(TEXT("TitheCurKey")), FindPinCI(AddDone, TEXT("NewItem"), EGPD_Input)));
					LinkExec(Exec, AddDone);
				};
				// Sets the text block to Word(key), or to the English fallback when the lookup fails.
				auto SetFromKey = [&](UEdGraphPin*& Exec, UEdGraphPin* TB, const FString& Key, const TCHAR* Fallback, bool bOneLine) {
					UEdGraphPin* W = Word(Exec, Lit(Key));
					UEdGraphPin* Good = And(Ne(W, nullptr, TEXT("")), Ne(W, Lit(Key), nullptr));
					IfElse(Exec, Good, [&](UEdGraphPin*& E) {
						UK2Node_CallFunction* SetT = MakeCall(Graph, UTextBlock::StaticClass()->FindFunctionByName(TEXT("SetText")));
						Schema->TryCreateConnection(TB, FindPinCI(SetT, UEdGraphSchema_K2::PN_Self.ToString(), EGPD_Input));
						Schema->TryCreateConnection(ConvertStringLike(Graph, Schema, W, UEdGraphSchema_K2::PC_Text), FindPinCI(SetT, TEXT("InText"), EGPD_Input));
						LinkExec(E, SetT);
						Finish(E, TB, bOneLine);
					}, [&](UEdGraphPin*& E) {
						UK2Node_CallFunction* SetT = MakeCall(Graph, UTextBlock::StaticClass()->FindFunctionByName(TEXT("SetText")));
						Schema->TryCreateConnection(TB, FindPinCI(SetT, UEdGraphSchema_K2::PN_Self.ToString(), EGPD_Input));
						Schema->TryCreateConnection(ConvertStringLike(Graph, Schema, Lit(Fallback), UEdGraphSchema_K2::PC_Text), FindPinCI(SetT, TEXT("InText"), EGPD_Input));
						LinkExec(E, SetT);
						Finish(E, TB, bOneLine);
					});
				};

				SetVar(OExec, TEXT("bTitheSeen"), nullptr, TEXT("false"));
				SetVar(OExec, TEXT("bTitheAnyGift"), nullptr, TEXT("false"));
				EmitForEachVarArray(OExec, TEXT("TargetWidgets"), TEXT("TitheWIdx"), [&](UEdGraphPin*& WExec, UEdGraphPin* WSoft) {
					UEdGraphPin* WFail = nullptr;
					UEdGraphPin* WPin = EmitResolveSoft(WExec, WSoft, UUserWidget::StaticClass(), WFail);
					SetStrVar(WExec, TEXT("TitheWName"), ObjName(WPin));
					UEdGraphPin* NameP = MakeVarGet(TEXT("TitheWName"));
					UEdGraphPin* IsGift = Or(Or(Has(NameP, TEXT("RewardSelectionScreen")), Has(MakeVarGet(TEXT("TitheWName")), TEXT("Gift_BadDef"))),
						Or(Has(MakeVarGet(TEXT("TitheWName")), TEXT("GiftOption")), Has(MakeVarGet(TEXT("TitheWName")), TEXT("GiftSelector"))));
					UK2Node_CallFunction* Vis = MakeCall(Graph, UWidget::StaticClass()->FindFunctionByName(TEXT("IsVisible")));
					Schema->TryCreateConnection(WPin, FindPinCI(Vis, UEdGraphSchema_K2::PN_Self.ToString(), EGPD_Input));
					If(WExec, And(IsGift, FindPinCI(Vis, TEXT("ReturnValue"), EGPD_Output)), [&](UEdGraphPin*& RExec) {
						SetVar(RExec, TEXT("bTitheAnyGift"), nullptr, TEXT("true"));
						UEdGraphPin* IsBadDef = Has(MakeVarGet(TEXT("TitheWName")), TEXT("Gift_BadDef"));
						SetVar(RExec, TEXT("bTitheBadDef"), IsBadDef, nullptr);

						// --- Repaint: text blocks ---
						UK2Node_CallFunction* FindTxts = MakeCall(Graph, FindDescFn);
						Schema->TryCreateConnection(WPin, FindPinCI(FindTxts, TEXT("searchRoot"), EGPD_Input));
						Schema->TryCreateConnection(MakeVarGet(TEXT("TextBlockClassArr")), FindPinCI(FindTxts, TEXT("candidateClasses"), EGPD_Input));
						Schema->TrySetDefaultValue(*FindPinCI(FindTxts, TEXT("ignoreHidden"), EGPD_Input), TEXT("false"));
						if (FindTxts->FindPin(UEdGraphSchema_K2::PN_Execute)) LinkExec(RExec, FindTxts);
						SetVar(RExec, TEXT("TitheTexts"), FindPinCI(FindTxts, TEXT("ReturnValue"), EGPD_Output), nullptr);
						SetVar(RExec, TEXT("TitheCurKey"), nullptr, TEXT(""));
						EmitForEachVarArray(RExec, TEXT("TitheTexts"), TEXT("TitheTIdx"), [&](UEdGraphPin*& LExec, UEdGraphPin* Child) {
							UEdGraphPin* TB = CastPure(Child, UTextBlock::StaticClass());
							If(LExec, Valid(TB), [&](UEdGraphPin*& E) {
								SetVar(E, TEXT("TitheStr"), TextOf(E, TB), nullptr);
								for (const FTitheCard& C : Cards)
								{
									const FString Key = FString(TEXT("sacrifice.tama.")) + C.Id;
									// A raw key: this card's title
									If(E, Eq(MakeVarGet(TEXT("TitheStr")), nullptr, *Key), [&](UEdGraphPin*& E2) {
										SetVar(E2, TEXT("TitheCurKey"), nullptr, *Key);
										SetVar(E2, TEXT("bTitheSeen"), nullptr, TEXT("true"));
										SetFromKey(E2, TB, Key, C.TitleEn, false);
									});
									// An already-patched title (after a reroll or an earlier pass) still marks its card
									UEdGraphPin* W = Word(E, Lit(Key));
									UEdGraphPin* IsDone = Or(And(Eq(MakeVarGet(TEXT("TitheStr")), W, nullptr), Ne(W, nullptr, TEXT(""))), Eq(MakeVarGet(TEXT("TitheStr")), nullptr, C.TitleEn));
									If(E, IsDone, [&](UEdGraphPin*& E2) {
										SetVar(E2, TEXT("TitheCurKey"), nullptr, *Key);
										SetVar(E2, TEXT("bTitheSeen"), nullptr, TEXT("true"));
									});
								}
								UEdGraphPin* HaveCard = Ne(MakeVarGet(TEXT("TitheCurKey")), nullptr, TEXT(""));
								If(E, And(HaveCard, Eq(MakeVarGet(TEXT("TitheStr")), nullptr, TEXT("Title"))), [&](UEdGraphPin*& E2) {
									SetFromKey(E2, TB, TEXT("rc.tithe.heading"), TEXT("Blood Tithe"), true);
								});
								for (const FTitheCard& C : Cards)
								{
									const FString Key = FString(TEXT("sacrifice.tama.")) + C.Id;
									UEdGraphPin* Mine = Eq(MakeVarGet(TEXT("TitheCurKey")), nullptr, *Key);
									If(E, And(Mine, Eq(MakeVarGet(TEXT("TitheStr")), nullptr, TEXT("AgentLoss"))), [&](UEdGraphPin*& E2) {
										SetFromKey(E2, TB, FString(TEXT("rc.tithe.")) + C.Id + TEXT(".cost"), C.CostEn, true);
									});
								}
							});
						});

						// --- Repaint: the warning icon becomes Baron Maine's portrait ---
						// Matches a brush named like an error/warning/alert icon, or, inside a Gift_BadDef card that showed a
						// tithe key, an image widget whose own name contains "icon".
						If(RExec, MakeVarGet(TEXT("bTitheSeen")), [&](UEdGraphPin*& IExec) {
							UK2Node_CallFunction* FindImgs = MakeCall(Graph, FindDescFn);
							Schema->TryCreateConnection(WPin, FindPinCI(FindImgs, TEXT("searchRoot"), EGPD_Input));
							Schema->TryCreateConnection(MakeVarGet(TEXT("ImageClassArr")), FindPinCI(FindImgs, TEXT("candidateClasses"), EGPD_Input));
							Schema->TrySetDefaultValue(*FindPinCI(FindImgs, TEXT("ignoreHidden"), EGPD_Input), TEXT("false"));
							if (FindImgs->FindPin(UEdGraphSchema_K2::PN_Execute)) LinkExec(IExec, FindImgs);
							SetVar(IExec, TEXT("TitheImgs"), FindPinCI(FindImgs, TEXT("ReturnValue"), EGPD_Output), nullptr);
							EmitForEachVarArray(IExec, TEXT("TitheImgs"), TEXT("TitheIIdx"), [&](UEdGraphPin*& LExec, UEdGraphPin* Child) {
								UEdGraphPin* Img = CastPure(Child, UImage::StaticClass());
								If(LExec, Valid(Img), [&](UEdGraphPin*& E) {
									SetVar(E, TEXT("TitheStr"), BrushName(Img), nullptr);
									UEdGraphPin* S = MakeVarGet(TEXT("TitheStr"));
									UEdGraphPin* Broken = Or(Or(Has(S, TEXT("error")), Has(MakeVarGet(TEXT("TitheStr")), TEXT("warning"))),
										Or(Has(MakeVarGet(TEXT("TitheStr")), TEXT("alert")), Has(MakeVarGet(TEXT("TitheStr")), TEXT("missing"))));
									UEdGraphPin* CardIcon = And(And(MakeVarGet(TEXT("bTitheBadDef")), Ne(MakeVarGet(TEXT("TitheCurKey")), nullptr, TEXT(""))), Has(ObjName(Img), TEXT("icon")));
									UEdGraphPin* NotYet = Not(Has(MakeVarGet(TEXT("TitheStr")), TEXT("Whiskerwood_Cats")));
									If(E, And(And(MakeVarGet(TEXT("bTitheSeen")), NotYet), Or(Broken, CardIcon)), [&](UEdGraphPin*& E2) {
										UK2Node_CallFunction* SetTex = MakeCall(Graph, UImage::StaticClass()->FindFunctionByName(TEXT("SetBrushFromTexture")));
										Schema->TryCreateConnection(Img, FindPinCI(SetTex, UEdGraphSchema_K2::PN_Self.ToString(), EGPD_Input));
										Schema->TryCreateConnection(MakeVarGet(TEXT("PinnedPortrait_2")), FindPinCI(SetTex, TEXT("Texture"), EGPD_Input));
										Schema->TrySetDefaultValue(*FindPinCI(SetTex, TEXT("bMatchSize"), EGPD_Input), TEXT("false"));
										LinkExec(E2, SetTex);
										UK2Node_CallFunction* White = MakeCall(Graph, UImage::StaticClass()->FindFunctionByName(TEXT("SetColorAndOpacity")));
										Schema->TryCreateConnection(Img, FindPinCI(White, UEdGraphSchema_K2::PN_Self.ToString(), EGPD_Input));
										Schema->TrySetDefaultValue(*FindPinCI(White, TEXT("InColorAndOpacity"), EGPD_Input), TEXT("(R=1.000000,G=1.000000,B=1.000000,A=1.000000)"));
										LinkExec(E2, White);
										// The bad-definition icon is small and tinted: clear the brush tint and draw the portrait at card-icon size.
										if (UFunction* TintFn = UImage::StaticClass()->FindFunctionByName(TEXT("SetBrushTintColor")))
										{
											UK2Node_CallFunction* Tint = MakeCall(Graph, TintFn);
											Schema->TryCreateConnection(Img, FindPinCI(Tint, UEdGraphSchema_K2::PN_Self.ToString(), EGPD_Input));
											Schema->TrySetDefaultValue(*FindPinCI(Tint, TEXT("TintColor"), EGPD_Input), TEXT("(SpecifiedColor=(R=1.000000,G=1.000000,B=1.000000,A=1.000000),ColorUseRule=UseColor_Specified)"));
											LinkExec(E2, Tint);
										}
										if (UFunction* SizeFn = UImage::StaticClass()->FindFunctionByName(TEXT("SetDesiredSizeOverride")))
										{
											UK2Node_CallFunction* Size = MakeCall(Graph, SizeFn);
											Schema->TryCreateConnection(Img, FindPinCI(Size, UEdGraphSchema_K2::PN_Self.ToString(), EGPD_Input));
											Schema->TrySetDefaultValue(*FindPinCI(Size, TEXT("DesiredSize"), EGPD_Input), TEXT("(X=128.000000,Y=128.000000)"));
											LinkExec(E2, Size);
										}
									});
								});
							});
							UK2Node_CallArrayFunction* ClrI = MakeArrayFn(TEXT("Array_Clear"));
							check(Schema->TryCreateConnection(MakeVarGet(TEXT("TitheImgs")), FindPinCI(ClrI, TEXT("TargetArray"), EGPD_Input)));
							LinkExec(IExec, ClrI);
						});
						UK2Node_CallArrayFunction* ClrT = MakeArrayFn(TEXT("Array_Clear"));
						check(Schema->TryCreateConnection(MakeVarGet(TEXT("TitheTexts")), FindPinCI(ClrT, TEXT("TargetArray"), EGPD_Input)));
						LinkExec(RExec, ClrT);
					});
					UK2Node_VariableSet* M = MakeMergeSink();
					UEdGraphPin* MIn = FindPinCI(M, UEdGraphSchema_K2::PN_Execute.ToString(), EGPD_Input);
					WExec->MakeLinkTo(MIn);
					WFail->MakeLinkTo(MIn);
					WExec = FindPinCI(M, UEdGraphSchema_K2::PN_Then.ToString(), EGPD_Output);
				});

				// When the gift screen has closed: one line for the cards repainted while it was open, then reset.
				If(OExec, Not(MakeVarGet(TEXT("bTitheAnyGift"))), [&](UEdGraphPin*& E) {
					UK2Node_CallFunction* Len = MakeCall(Graph, UBlueprintSetLibrary::StaticClass()->FindFunctionByName(TEXT("Set_Length")));
					check(Schema->TryCreateConnection(MakeVarGet(TEXT("TitheDone")), FindPinCI(Len, TEXT("TargetSet"), EGPD_Input)));
					UK2Node_CallFunction* Any = MakeCall(Graph, UKismetMathLibrary::StaticClass()->FindFunctionByName(TEXT("Greater_IntInt")));
					Schema->TryCreateConnection(FindPinCI(Len, TEXT("ReturnValue"), EGPD_Output), FindPinCI(Any, TEXT("A"), EGPD_Input));
					Schema->TrySetDefaultValue(*FindPinCI(Any, TEXT("B"), EGPD_Input), TEXT("0"));
					If(E, FindPinCI(Any, TEXT("ReturnValue"), EGPD_Output), [&](UEdGraphPin*& E2) {
						Log(E2, TEXT("[RoyalClaws] Tithe cards repainted n="), IntStr(FindPinCI(Len, TEXT("ReturnValue"), EGPD_Output)));
						UK2Node_CallFunction* Clr = MakeCall(Graph, UBlueprintSetLibrary::StaticClass()->FindFunctionByName(TEXT("Set_Clear")));
						check(Schema->TryCreateConnection(MakeVarGet(TEXT("TitheDone")), FindPinCI(Clr, TEXT("TargetSet"), EGPD_Input)));
						LinkExec(E2, Clr);
					});
				});
			}
			else
			{
				UE_LOG(LogRoyalClawsBuild, Warning, TEXT("Blood Tithe cards not wired: FindDecendentsOfClasses or the loc word functions are missing"));
			}
			for (int32 i = TitheStart; i < Graph->Nodes.Num(); ++i) TitheNodes.Add(Graph->Nodes[i]);
			UE_LOG(LogRoyalClawsBuild, Display, TEXT("Blood Tithe cards wired %d nodes"), TitheNodes.Num());
		}();


		// --- Wire TitheRegard (1.5) ---
		// Every 10 frames from ReceiveTick (which runs while Gift Supplies pauses the game), after PatchTitheCards: reads
		// the game's gift prompt (ArcoSystems.m_giftPoolCalculator.m_activeChoicePrompt). The prompt stays in the save
		// after a choice, so this follows the gift screen itself (bTitheAnyGift, set by PatchTitheCards): it notes when
		// the screen opens with tithe cards, and when it closes it reads the tithe card marked Chosen and its count and
		// grants Maine's Regard. Main removes these nodes if they fail.
		if (bTitheLog)
		[&]() // own function, so Main stays under the compiler size limit (C4883)
		{
			const int32 LogStart = Graph->Nodes.Num();
			auto Str = [&](const FString& V) -> UEdGraphPin* {
				UK2Node_CallFunction* C = MakeCall(Graph, UKismetStringLibrary::StaticClass()->FindFunctionByName(TEXT("Concat_StrStr")));
				Schema->TrySetDefaultValue(*FindPinCI(C, TEXT("A"), EGPD_Input), V);
				return FindPinCI(C, TEXT("ReturnValue"), EGPD_Output);
			};
			auto Cat = [&](UEdGraphPin* A, UEdGraphPin* B) -> UEdGraphPin* {
				UK2Node_CallFunction* C = MakeCall(Graph, UKismetStringLibrary::StaticClass()->FindFunctionByName(TEXT("Concat_StrStr")));
				Schema->TryCreateConnection(A, FindPinCI(C, TEXT("A"), EGPD_Input));
				Schema->TryCreateConnection(B, FindPinCI(C, TEXT("B"), EGPD_Input));
				return FindPinCI(C, TEXT("ReturnValue"), EGPD_Output);
			};
			auto Conv = [&](const TCHAR* Fn, const TCHAR* InPin, UEdGraphPin* V) -> UEdGraphPin* {
				UK2Node_CallFunction* C = MakeCall(Graph, UKismetStringLibrary::StaticClass()->FindFunctionByName(Fn));
				Schema->TryCreateConnection(V, FindPinCI(C, InPin, EGPD_Input));
				return FindPinCI(C, TEXT("ReturnValue"), EGPD_Output);
			};
			auto BoolFn = [&](const TCHAR* Fn, UEdGraphPin* A, UEdGraphPin* B) -> UEdGraphPin* {
				UK2Node_CallFunction* C = MakeCall(Graph, UKismetMathLibrary::StaticClass()->FindFunctionByName(Fn));
				Schema->TryCreateConnection(A, FindPinCI(C, TEXT("A"), EGPD_Input));
				if (B) Schema->TryCreateConnection(B, FindPinCI(C, TEXT("B"), EGPD_Input));
				return FindPinCI(C, TEXT("ReturnValue"), EGPD_Output);
			};
			auto If = [&](UEdGraphPin*& Exec, UEdGraphPin* Cond, TFunctionRef<void(UEdGraphPin*&)> Body) {
				UK2Node_IfThenElse* Br = MakeBranch();
				Schema->TryCreateConnection(Cond, Br->GetConditionPin());
				Exec->MakeLinkTo(Br->GetExecPin());
				UEdGraphPin* Yes = Br->GetThenPin();
				Body(Yes);
				UK2Node_VariableSet* M = MakeMergeSink();
				UEdGraphPin* MIn = FindPinCI(M, UEdGraphSchema_K2::PN_Execute.ToString(), EGPD_Input);
				Yes->MakeLinkTo(MIn);
				Br->GetElsePin()->MakeLinkTo(MIn);
				Exec = FindPinCI(M, UEdGraphSchema_K2::PN_Then.ToString(), EGPD_Output);
			};
			auto SetV = [&](UEdGraphPin*& Exec, const TCHAR* Var, UEdGraphPin* Val, const TCHAR* Lit) {
				UK2Node_VariableSet* S = MakeVarSet(Var);
				if (Val) Schema->TryCreateConnection(Val, FindPinCI(S, Var, EGPD_Input));
				else Schema->TrySetDefaultValue(*FindPinCI(S, Var, EGPD_Input), Lit);
				LinkExec(Exec, S);
			};
			auto Break = [&](UEdGraphPin* StructPin, UScriptStruct* St) -> UK2Node_BreakStruct* {
				UK2Node_BreakStruct* Brk = NewObject<UK2Node_BreakStruct>(Graph);
				Brk->StructType = St;
				Brk->bMadeAfterOverridePinRemoval = true;
				Graph->AddNode(Brk, false, false);
				Brk->CreateNewGuid();
				Brk->PostPlacedNewNode();
				Brk->AllocateDefaultPins();
				for (UEdGraphPin* P : Brk->Pins) { if (P && P->Direction == EGPD_Input) { Schema->TryCreateConnection(StructPin, P); break; } }
				return Brk;
			};
			auto Field = [&](UK2Node* N, const TCHAR* Name) -> UEdGraphPin* {
				for (UEdGraphPin* P : N->Pins) { if (P && P->Direction == EGPD_Output && P->PinName.ToString().Equals(Name, ESearchCase::IgnoreCase)) return P; }
				for (UEdGraphPin* P : N->Pins) { if (P && P->Direction == EGPD_Output && P->PinName.ToString().StartsWith(Name, ESearchCase::IgnoreCase)) return P; }
				return nullptr;
			};
			auto GetProp = [&](UEdGraphPin* Obj, FProperty* Prop) -> UEdGraphPin* {
				UK2Node_VariableGet* G = NewObject<UK2Node_VariableGet>(Graph);
				G->VariableReference.SetFromField<FProperty>(Prop, false);
				Graph->AddNode(G, false, false);
				G->CreateNewGuid();
				G->PostPlacedNewNode();
				G->AllocateDefaultPins();
				Schema->TryCreateConnection(Obj, FindPinCI(G, UEdGraphSchema_K2::PN_Self.ToString(), EGPD_Input));
				return FindPinCI(G, Prop->GetName(), EGPD_Output);
			};
			// ArcoSystems actor (impure cast, so later nodes run only when it exists) and the population as a string.
			auto GetSysPin = [&](UEdGraphPin*& Exec, UEdGraphPin* SelfP) -> UEdGraphPin* {
				UK2Node_CallFunction* GetSys = MakeCall(Graph, UGameplayStatics::StaticClass()->FindFunctionByName(TEXT("GetActorOfClass")));
				Schema->TryCreateConnection(SelfP, FindPinCI(GetSys, TEXT("WorldContextObject"), EGPD_Input));
				FindPinCI(GetSys, TEXT("ActorClass"), EGPD_Input)->DefaultObject = ArcoSystemsClass;
				if (GetSys->FindPin(UEdGraphSchema_K2::PN_Execute)) LinkExec(Exec, GetSys);
				UK2Node_DynamicCast* CastSys = NewObject<UK2Node_DynamicCast>(Graph);
				CastSys->TargetType = ArcoSystemsClass;
				Graph->AddNode(CastSys, false, false);
				CastSys->CreateNewGuid();
				CastSys->PostPlacedNewNode();
				CastSys->SetPurity(false);
				CastSys->AllocateDefaultPins();
				Schema->TryCreateConnection(FindPinCI(GetSys, TEXT("ReturnValue"), EGPD_Output), FindPinCI(CastSys, UEdGraphSchema_K2::PN_ObjectToCast.ToString(), EGPD_Input));
				Exec->MakeLinkTo(FindPinCI(CastSys, UEdGraphSchema_K2::PN_Execute.ToString(), EGPD_Input));
				Exec = FindPinCI(CastSys, UEdGraphSchema_K2::PN_CastSucceeded.ToString(), EGPD_Output);
				for (UEdGraphPin* P : CastSys->Pins) { if (P && P->Direction == EGPD_Output && P->PinType.PinCategory == UEdGraphSchema_K2::PC_Object) return P; }
				return nullptr;
			};
			auto Timer = [&](UEdGraphPin*& Exec, UEdGraphPin* SelfP, const TCHAR* Fn, const TCHAR* Secs) {
				UK2Node_CallFunction* T = MakeCall(Graph, UKismetSystemLibrary::StaticClass()->FindFunctionByName(TEXT("K2_SetTimer")));
				Schema->TryCreateConnection(SelfP, FindPinCI(T, TEXT("Object"), EGPD_Input));
				Schema->TrySetDefaultValue(*FindPinCI(T, TEXT("FunctionName"), EGPD_Input), Fn);
				Schema->TrySetDefaultValue(*FindPinCI(T, TEXT("Time"), EGPD_Input), Secs);
				Schema->TrySetDefaultValue(*FindPinCI(T, TEXT("bLooping"), EGPD_Input), TEXT("false"));
				LinkExec(Exec, T);
			};

			UEdGraphPin* LExec = FindPinCI(TitheLogEvt, UEdGraphSchema_K2::PN_Then.ToString(), EGPD_Output);
			UEdGraphPin* LSelf = nullptr;
			UEdGraphPin* LApi = nullptr;
			EmitGetModApi(Graph, ModApiClass, LExec, LSelf, LApi);
			UEdGraphPin* Sys = GetSysPin(LExec, LSelf);
			UEdGraphPin* Calc = GetProp(Sys, GiftCalcProp);
			UK2Node_CallFunction* CalcOk = MakeCall(Graph, UKismetSystemLibrary::StaticClass()->FindFunctionByName(TEXT("IsValid")));
			Schema->TryCreateConnection(Calc, FindPinCI(CalcOk, TEXT("Object"), EGPD_Input));
			If(LExec, FindPinCI(CalcOk, TEXT("ReturnValue"), EGPD_Output), [&](UEdGraphPin*& E) {
				UK2Node_BreakStruct* Screen = Break(GetProp(Calc, GiftPromptProp), GiftScreenStruct);
				SetV(E, TEXT("TitheChoices"), Field(Screen, TEXT("choices")), nullptr);
				SetV(E, TEXT("bTitheInPrompt"), nullptr, TEXT("false"));
				SetV(E, TEXT("TitheChosenKey"), nullptr, TEXT(""));
				SetV(E, TEXT("TitheChosenCount"), nullptr, TEXT("0"));
				EmitForEachVarArray(E, TEXT("TitheChoices"), TEXT("TitheLIdx"), [&](UEdGraphPin*& CExec, UEdGraphPin* Elem) {
					UK2Node_BreakStruct* Ch = Break(Elem, GiftChoiceStruct);
					SetV(CExec, TEXT("TitheLogKey"), Conv(TEXT("Conv_NameToString"), TEXT("InName"), Field(Ch, TEXT("titleKey"))), nullptr);
					UK2Node_CallFunction* Starts = MakeCall(Graph, UKismetStringLibrary::StaticClass()->FindFunctionByName(TEXT("StartsWith")));
					Schema->TryCreateConnection(MakeVarGet(TEXT("TitheLogKey")), FindPinCI(Starts, TEXT("SourceString"), EGPD_Input));
					Schema->TrySetDefaultValue(*FindPinCI(Starts, TEXT("InPrefix"), EGPD_Input), TEXT("sacrifice."));
					If(CExec, FindPinCI(Starts, TEXT("ReturnValue"), EGPD_Output), [&](UEdGraphPin*& T) {
						SetV(T, TEXT("bTitheInPrompt"), nullptr, TEXT("true"));
						If(T, Field(Ch, TEXT("Chosen")), [&](UEdGraphPin*& P) {
							UK2Node_BreakStruct* Res = Break(Field(Ch, TEXT("ActionResult")), CastChecked<UScriptStruct>(CastField<FStructProperty>(GiftChoiceStruct->FindPropertyByName(TEXT("ActionResult")))->Struct));
							SetV(P, TEXT("TitheChosenKey"), Cat(Cat(MakeVarGet(TEXT("TitheLogKey")), Str(TEXT(" count="))),
								Conv(TEXT("Conv_IntToString"), TEXT("InInt"), Field(Res, TEXT("asCount")))), nullptr);
							SetV(P, TEXT("TitheChosenCount"), Field(Res, TEXT("asCount")), nullptr);
						});
					});
				});
				// Opened: the gift screen is up with tithe cards
				UEdGraphPin* Opened = BoolFn(TEXT("BooleanAND"), BoolFn(TEXT("BooleanAND"), MakeVarGet(TEXT("bTitheAnyGift")), MakeVarGet(TEXT("bTitheInPrompt"))),
					BoolFn(TEXT("Not_PreBool"), MakeVarGet(TEXT("bTitheLogOpen")), nullptr));
				If(E, Opened, [&](UEdGraphPin*& O) {
					SetV(O, TEXT("bTitheLogOpen"), nullptr, TEXT("true"));
					// A prompt that already holds a choice when the screen opens is the last one, not this one
					UK2Node_CallFunction* HadChoice = MakeCall(Graph, UKismetStringLibrary::StaticClass()->FindFunctionByName(TEXT("NotEqual_StrStr")));
					Schema->TryCreateConnection(MakeVarGet(TEXT("TitheChosenKey")), FindPinCI(HadChoice, TEXT("A"), EGPD_Input));
					SetV(O, TEXT("bTitheStaleAtOpen"), FindPinCI(HadChoice, TEXT("ReturnValue"), EGPD_Output), nullptr);
				});
				// Closed: the gift screen has gone; the prompt still holds the choice
				UEdGraphPin* Closed = BoolFn(TEXT("BooleanAND"), MakeVarGet(TEXT("bTitheLogOpen")), BoolFn(TEXT("Not_PreBool"), MakeVarGet(TEXT("bTitheAnyGift")), nullptr));
				If(E, Closed, [&](UEdGraphPin*& C) {
					SetV(C, TEXT("bTitheLogOpen"), nullptr, TEXT("false"));
					// Regard (1.5): the 2-whisker card gives Maine +1 Regard, the 3-whisker card +2, kept in the save as
					// RegardTithe_2, outside the decoration cap and at most +5 in all. Once per screen, and never for a choice already made when
					// the screen opened.
					UEdGraphPin* Bonus = nullptr;
					{
						UK2Node_CallFunction* Sub = MakeCall(Graph, UKismetMathLibrary::StaticClass()->FindFunctionByName(TEXT("Subtract_IntInt")));
						Schema->TryCreateConnection(MakeVarGet(TEXT("TitheChosenCount")), FindPinCI(Sub, TEXT("A"), EGPD_Input));
						Schema->TrySetDefaultValue(*FindPinCI(Sub, TEXT("B"), EGPD_Input), TEXT("1"));
						UK2Node_CallFunction* Mx = MakeCall(Graph, UKismetMathLibrary::StaticClass()->FindFunctionByName(TEXT("Max")));
						Schema->TryCreateConnection(FindPinCI(Sub, TEXT("ReturnValue"), EGPD_Output), FindPinCI(Mx, TEXT("A"), EGPD_Input));
						Schema->TrySetDefaultValue(*FindPinCI(Mx, TEXT("B"), EGPD_Input), TEXT("0"));
						Bonus = FindPinCI(Mx, TEXT("ReturnValue"), EGPD_Output);
					}
					UK2Node_CallFunction* Pos = MakeCall(Graph, UKismetMathLibrary::StaticClass()->FindFunctionByName(TEXT("Greater_IntInt")));
					Schema->TryCreateConnection(Bonus, FindPinCI(Pos, TEXT("A"), EGPD_Input));
					Schema->TrySetDefaultValue(*FindPinCI(Pos, TEXT("B"), EGPD_Input), TEXT("0"));
					UEdGraphPin* Grant = BoolFn(TEXT("BooleanAND"), FindPinCI(Pos, TEXT("ReturnValue"), EGPD_Output), BoolFn(TEXT("Not_PreBool"), MakeVarGet(TEXT("bTitheStaleAtOpen")), nullptr));
					If(C, Grant, [&](UEdGraphPin*& G) {
						UK2Node_CallFunction* ReadT = MakeModApiCall(Graph, ModApiClass, TEXT("ReadModSaveData"), LApi, LSelf);
						Schema->TrySetDefaultValue(*FindPinCI(ReadT, TEXT("modId"), EGPD_Input), TEXT("RoyalClaws"));
						Schema->TrySetDefaultValue(*FindPinCI(ReadT, TEXT("Key"), EGPD_Input), TEXT("RegardTithe_2"));
						Schema->TrySetDefaultValue(*FindPinCI(ReadT, TEXT("fallbackValue"), EGPD_Input), TEXT("0"));
						LinkExec(G, ReadT);
						UK2Node_CallFunction* TInt = MakeCall(Graph, UKismetStringLibrary::StaticClass()->FindFunctionByName(TEXT("Conv_StringToInt")));
						Schema->TryCreateConnection(FindPinCI(ReadT, TEXT("ReturnValue"), EGPD_Output), FindPinCI(TInt, TEXT("InString"), EGPD_Input));
						UK2Node_CallFunction* Sum = MakeCall(Graph, UKismetMathLibrary::StaticClass()->FindFunctionByName(TEXT("Add_IntInt")));
						Schema->TryCreateConnection(FindPinCI(TInt, TEXT("ReturnValue"), EGPD_Output), FindPinCI(Sum, TEXT("A"), EGPD_Input));
						Schema->TryCreateConnection(Bonus, FindPinCI(Sum, TEXT("B"), EGPD_Input));
						// At most +5 Regard from the Blood Tithe in all
						UK2Node_CallFunction* CapT = MakeCall(Graph, UKismetMathLibrary::StaticClass()->FindFunctionByName(TEXT("Min")));
						Schema->TryCreateConnection(FindPinCI(Sum, TEXT("ReturnValue"), EGPD_Output), FindPinCI(CapT, TEXT("A"), EGPD_Input));
						Schema->TrySetDefaultValue(*FindPinCI(CapT, TEXT("B"), EGPD_Input), TEXT("5"));
						UEdGraphPin* NewT = Conv(TEXT("Conv_IntToString"), TEXT("InInt"), FindPinCI(CapT, TEXT("ReturnValue"), EGPD_Output));
						UK2Node_CallFunction* WriteT = MakeModApiCall(Graph, ModApiClass, TEXT("WriteModSaveData"), LApi, LSelf);
						Schema->TrySetDefaultValue(*FindPinCI(WriteT, TEXT("modId"), EGPD_Input), TEXT("RoyalClaws"));
						Schema->TrySetDefaultValue(*FindPinCI(WriteT, TEXT("Key"), EGPD_Input), TEXT("RegardTithe_2"));
						Schema->TryCreateConnection(NewT, FindPinCI(WriteT, TEXT("Value"), EGPD_Input));
						LinkExec(G, WriteT);
						EmitLogPin(Graph, Schema, ModApiClass, G, LApi, LSelf, TEXT("[RoyalClaws] Blood Tithe: Maine's tithe Regard now "), NewT);
						Timer(G, LSelf, TEXT("ApplyMuralDiscount"), TEXT("0.2"));
					});
				});
			});
			for (int32 i = LogStart; i < Graph->Nodes.Num(); ++i) TitheLogNodes.Add(Graph->Nodes[i]);
			UE_LOG(LogRoyalClawsBuild, Display, TEXT("Blood Tithe Regard wired %d nodes"), TitheLogNodes.Num());
		}();

		// --- Wire ApplyMuralDiscount (1.5: Regard): each Claw's Regard comes from its standing murals (+1) and posters
		// (+2), capped at +5, plus mission and Blood Tithe points from the save. While the collecting Claw is Cordial or
		// better, the tax goods are worth more to them (see the Regard bonus block), and the payment screen's
		// header and the dossier say so. Runs 0.2 s after ApplyHouseN and every 5 s, so building or demolishing a mural
		// shows within seconds. Main removes these nodes if they fail to compile.
		[&]() // own function, so Main stays under the compiler size limit (C4883)
		{
			const int32 DiscStart = Graph->Nodes.Num();
			UE_LOG(LogRoyalClawsBuild, Display, TEXT("Regard: murals=%d,%d,%d posters=%d,%d,%d taverns=%d,%d,%d"),
				MuralClasses[0] != nullptr, MuralClasses[1] != nullptr, MuralClasses[2] != nullptr,
				PosterClasses[0] != nullptr, PosterClasses[1] != nullptr, PosterClasses[2] != nullptr,
				TavernClasses[0] != nullptr, TavernClasses[1] != nullptr, TavernClasses[2] != nullptr);
			if (MuralClasses[0] && MuralClasses[1] && MuralClasses[2] && PosterClasses[0] && PosterClasses[1] && PosterClasses[2])
			{
				UEdGraphPin* QExec = FindPinCI(DiscEvt, UEdGraphSchema_K2::PN_Then.ToString(), EGPD_Output);
				UEdGraphPin* QSelf = nullptr;
				UEdGraphPin* QApi = nullptr;
				EmitGetModApi(Graph, ModApiClass, QExec, QSelf, QApi);
				auto Math = [&](const TCHAR* Fn) { return MakeCall(Graph, UKismetMathLibrary::StaticClass()->FindFunctionByName(Fn)); };
				auto Out = [&](UK2Node_CallFunction* N) { return FindPinCI(N, TEXT("ReturnValue"), EGPD_Output); };
				auto HouseIs = [&](int32 h) -> UEdGraphPin* {
					UK2Node_CallFunction* Eq = Math(TEXT("EqualEqual_IntInt"));
					Schema->TryCreateConnection(MakeVarGet(TEXT("DisplayedHouse")), FindPinCI(Eq, TEXT("A"), EGPD_Input));
					Schema->TrySetDefaultValue(*FindPinCI(Eq, TEXT("B"), EGPD_Input), FString::FromInt(h));
					return Out(Eq);
				};
				auto Str = [&](const FString& S) -> UEdGraphPin* {
					UK2Node_CallFunction* C = MakeCall(Graph, UKismetStringLibrary::StaticClass()->FindFunctionByName(TEXT("Concat_StrStr")));
					Schema->TrySetDefaultValue(*FindPinCI(C, TEXT("A"), EGPD_Input), S);
					return Out(C);
				};
				auto Cat = [&](UEdGraphPin* A, UEdGraphPin* B) -> UEdGraphPin* {
					UK2Node_CallFunction* C = MakeCall(Graph, UKismetStringLibrary::StaticClass()->FindFunctionByName(TEXT("Concat_StrStr")));
					Schema->TryCreateConnection(A, FindPinCI(C, TEXT("A"), EGPD_Input));
					Schema->TryCreateConnection(B, FindPinCI(C, TEXT("B"), EGPD_Input));
					return Out(C);
				};
				auto IntStr = [&](UEdGraphPin* I) -> UEdGraphPin* {
					UK2Node_CallFunction* C = MakeCall(Graph, UKismetStringLibrary::StaticClass()->FindFunctionByName(TEXT("Conv_IntToString")));
					Schema->TryCreateConnection(I, FindPinCI(C, TEXT("InInt"), EGPD_Input));
					return Out(C);
				};
				// --- Regard (1.5): per Claw points = min(murals + 2 x posters, 5) + mission points (RegardMission_<c> in the
				//     save, written when that Claw's island mission completes) + Maine's Blood Tithe points (at most 5).
				//     Counted from standing buildings every pass, so a 1.4.0 save's murals count at once and demolishing one
				//     takes its points away. Bands: 0 Neutral (0..1), 1 Cordial (2..4), 2 Warm (5..7), 3 Devoted (8..9),
				//     4 Exalted (10+, only once the Claw's island mission is done). While a Cordial or better Claw's tax ship
				//     is docked, the tax goods are worth 5, 11, 18 or 25% more (see below). The points go into the save as
				//     Regard_<c>, the dossier shows RcRegard_<c>, and a rise into a new band queues that Claw's notice. ---
				auto IfB = [&](UEdGraphPin*& Exec, UEdGraphPin* Cond, TFunctionRef<void(UEdGraphPin*&)> Body) {
					UK2Node_IfThenElse* Br = MakeBranch();
					Schema->TryCreateConnection(Cond, Br->GetConditionPin());
					Exec->MakeLinkTo(Br->GetExecPin());
					UEdGraphPin* Yes = Br->GetThenPin();
					Body(Yes);
					UK2Node_VariableSet* M = MakeMergeSink();
					UEdGraphPin* MIn = FindPinCI(M, UEdGraphSchema_K2::PN_Execute.ToString(), EGPD_Input);
					Yes->MakeLinkTo(MIn);
					Br->GetElsePin()->MakeLinkTo(MIn);
					Exec = FindPinCI(M, UEdGraphSchema_K2::PN_Then.ToString(), EGPD_Output);
				};
				auto IntOp = [&](const TCHAR* Fn, UEdGraphPin* A, UEdGraphPin* B, int32 BLit = 0) -> UEdGraphPin* {
					UK2Node_CallFunction* C = Math(Fn);
					Schema->TryCreateConnection(A, FindPinCI(C, TEXT("A"), EGPD_Input));
					if (B) Schema->TryCreateConnection(B, FindPinCI(C, TEXT("B"), EGPD_Input));
					else Schema->TrySetDefaultValue(*FindPinCI(C, TEXT("B"), EGPD_Input), FString::FromInt(BLit));
					return Out(C);
				};
				auto SelInt = [&](UEdGraphPin* Pick, UEdGraphPin* A, int32 ALit, UEdGraphPin* B, int32 BLit) -> UEdGraphPin* {
					UK2Node_CallFunction* C = Math(TEXT("SelectInt"));
					if (A) Schema->TryCreateConnection(A, FindPinCI(C, TEXT("A"), EGPD_Input)); else Schema->TrySetDefaultValue(*FindPinCI(C, TEXT("A"), EGPD_Input), FString::FromInt(ALit));
					if (B) Schema->TryCreateConnection(B, FindPinCI(C, TEXT("B"), EGPD_Input)); else Schema->TrySetDefaultValue(*FindPinCI(C, TEXT("B"), EGPD_Input), FString::FromInt(BLit));
					Schema->TryCreateConnection(Pick, FindPinCI(C, TEXT("bPickA"), EGPD_Input));
					return Out(C);
				};
				auto SelStr = [&](UEdGraphPin* Pick, UEdGraphPin* A, UEdGraphPin* B) -> UEdGraphPin* {
					UK2Node_CallFunction* C = Math(TEXT("SelectString"));
					Schema->TryCreateConnection(A, FindPinCI(C, TEXT("A"), EGPD_Input));
					Schema->TryCreateConnection(B, FindPinCI(C, TEXT("B"), EGPD_Input));
					Schema->TryCreateConnection(Pick, FindPinCI(C, TEXT("bPickA"), EGPD_Input));
					return Out(C);
				};
				auto SetI = [&](UEdGraphPin*& Exec, const FString& Var, UEdGraphPin* Val) {
					UK2Node_VariableSet* S = MakeVarSet(*Var);
					Schema->TryCreateConnection(Val, FindPinCI(S, Var, EGPD_Input));
					LinkExec(Exec, S);
				};
				auto CountOf = [&](UEdGraphPin*& Exec, UClass* Cls) -> UEdGraphPin* {
					UK2Node_CallFunction* All = MakeCall(Graph, UGameplayStatics::StaticClass()->FindFunctionByName(TEXT("GetAllActorsOfClass")));
					Schema->TryCreateConnection(QSelf, FindPinCI(All, TEXT("WorldContextObject"), EGPD_Input));
					FindPinCI(All, TEXT("ActorClass"), EGPD_Input)->DefaultObject = Cls;
					LinkExec(Exec, All);
					UK2Node_CallArrayFunction* Len = MakeArrayFn(TEXT("Array_Length"));
					Schema->TryCreateConnection(FindPinCI(All, TEXT("OutActors"), EGPD_Output), FindPinCI(Len, TEXT("TargetArray"), EGPD_Input));
					Len->PinConnectionListChanged(FindPinCI(Len, TEXT("TargetArray"), EGPD_Input));
					return FindPinCI(Len, TEXT("ReturnValue"), EGPD_Output);
				};
				auto Word = [&](UEdGraphPin*& Exec, UEdGraphPin* KeyStr) -> UEdGraphPin* {
					UEdGraphPin* Lm = EmitGetLocManager(Graph, Schema, Exec, QSelf);
					UK2Node_CallFunction* W = EmitLocManagerCall(Graph, Schema, GLocApi.GetWordFromKey, Lm, QSelf, Exec);
					if (UEdGraphPin* KeyPin = FindParamPin(W, { UEdGraphSchema_K2::PC_Name, UEdGraphSchema_K2::PC_String }))
						Schema->TryCreateConnection(ConvertStringLike(Graph, Schema, KeyStr, KeyPin->PinType.PinCategory), KeyPin);
					return ConvertStringLike(Graph, Schema, FindFirstOutputDataPin(W), UEdGraphSchema_K2::PC_String);
				};
				auto Repl = [&](UEdGraphPin* Src, const TCHAR* From, UEdGraphPin* To) -> UEdGraphPin* {
					UK2Node_CallFunction* C = MakeCall(Graph, UKismetStringLibrary::StaticClass()->FindFunctionByName(TEXT("Replace")));
					Schema->TryCreateConnection(Src, FindPinCI(C, TEXT("SourceString"), EGPD_Input));
					Schema->TrySetDefaultValue(*FindPinCI(C, TEXT("From"), EGPD_Input), From);
					Schema->TryCreateConnection(To, FindPinCI(C, TEXT("To"), EGPD_Input));
					return Out(C);
				};
				FProperty* MoodMailProp = ArcoSystemsClass->FindPropertyByName(TEXT("m_pendingMailNotifs"));
				const bool bMood = MailStyleNotifStruct && MoodMailProp && MoodMailProp->HasAnyPropertyFlags(CPF_BlueprintVisible) && !MoodMailProp->HasAnyPropertyFlags(CPF_BlueprintReadOnly);
				const bool bWords = GLocApi.CanReadWords();
				UE_LOG(LogRoyalClawsBuild, Display, TEXT("Regard: notices=%d dossier words=%d"), bMood ? 1 : 0, bWords ? 1 : 0);
				auto QueueNotice = [&](UEdGraphPin*& Exec, const FString& VarName) {
					UK2Node_CallFunction* GetSysN = MakeCall(Graph, UGameplayStatics::StaticClass()->FindFunctionByName(TEXT("GetActorOfClass")));
					Schema->TryCreateConnection(QSelf, FindPinCI(GetSysN, TEXT("WorldContextObject"), EGPD_Input));
					FindPinCI(GetSysN, TEXT("ActorClass"), EGPD_Input)->DefaultObject = ArcoSystemsClass;
					if (GetSysN->FindPin(UEdGraphSchema_K2::PN_Execute)) LinkExec(Exec, GetSysN);
					UK2Node_DynamicCast* CastN = NewObject<UK2Node_DynamicCast>(Graph);
					CastN->TargetType = ArcoSystemsClass;
					Graph->AddNode(CastN, false, false);
					CastN->CreateNewGuid();
					CastN->PostPlacedNewNode();
					CastN->SetPurity(false);
					CastN->AllocateDefaultPins();
					Schema->TryCreateConnection(FindPinCI(GetSysN, TEXT("ReturnValue"), EGPD_Output), FindPinCI(CastN, UEdGraphSchema_K2::PN_ObjectToCast.ToString(), EGPD_Input));
					Exec->MakeLinkTo(FindPinCI(CastN, UEdGraphSchema_K2::PN_Execute.ToString(), EGPD_Input));
					Exec = FindPinCI(CastN, UEdGraphSchema_K2::PN_CastSucceeded.ToString(), EGPD_Output);
					UEdGraphPin* NSys = nullptr;
					for (UEdGraphPin* P : CastN->Pins) { if (P && P->Direction == EGPD_Output && P->PinType.PinCategory == UEdGraphSchema_K2::PC_Object) { NSys = P; break; } }
					UK2Node_VariableGet* GetArr = NewObject<UK2Node_VariableGet>(Graph);
					GetArr->VariableReference.SetFromField<FProperty>(MoodMailProp, false);
					Graph->AddNode(GetArr, false, false);
					GetArr->CreateNewGuid();
					GetArr->PostPlacedNewNode();
					GetArr->AllocateDefaultPins();
					Schema->TryCreateConnection(NSys, FindPinCI(GetArr, UEdGraphSchema_K2::PN_Self.ToString(), EGPD_Input));
					UK2Node_CallArrayFunction* Add = MakeArrayFn(TEXT("Array_Add"));
					Schema->TryCreateConnection(FindPinCI(GetArr, TEXT("m_pendingMailNotifs"), EGPD_Output), FindPinCI(Add, TEXT("TargetArray"), EGPD_Input));
					Add->PinConnectionListChanged(FindPinCI(Add, TEXT("TargetArray"), EGPD_Input));
					Schema->TryCreateConnection(MakeVarGet(*VarName), FindPinCI(Add, TEXT("NewItem"), EGPD_Input));
					LinkExec(Exec, Add);
				};

				// Goods bonus per band, in percent: Cordial 5, Warm 11, Devoted 18, Exalted 25
				auto BandPct = [&](UEdGraphPin* B) -> UEdGraphPin* {
					return SelInt(IntOp(TEXT("GreaterEqual_IntInt"), B, nullptr, 4), nullptr, 25,
						SelInt(IntOp(TEXT("GreaterEqual_IntInt"), B, nullptr, 3), nullptr, 18,
							SelInt(IntOp(TEXT("GreaterEqual_IntInt"), B, nullptr, 2), nullptr, 11,
								SelInt(IntOp(TEXT("GreaterEqual_IntInt"), B, nullptr, 1), nullptr, 5, nullptr, 0), 0), 0), 0);
				};
				const TCHAR* ClawCodes[3] = { TEXT("p"), TEXT("b"), TEXT("t") };
				for (int32 c = 0; c < 3; ++c)
				{
					const FString PtsVar = FString::Printf(TEXT("RcPts_%d"), c);
					const FString BandVar = FString::Printf(TEXT("RcBand_%d"), c);
					const FString RegVar = FString::Printf(TEXT("RcRegard_%d"), c);
					UEdGraphPin* Murals = CountOf(QExec, MuralClasses[c]);
					UEdGraphPin* Posters = CountOf(QExec, PosterClasses[c]);
					UEdGraphPin* DecoSum = IntOp(TEXT("Add_IntInt"), Murals, IntOp(TEXT("Multiply_IntInt"), Posters, nullptr, 2));
					// Step 5: the Claw's own tavern adds 1 (one tavern counts, however many are built), inside the cap of 5.
					if (TavernClasses[c])
						DecoSum = IntOp(TEXT("Add_IntInt"), DecoSum, IntOp(TEXT("Min"), CountOf(QExec, TavernClasses[c]), nullptr, 1));
					UEdGraphPin* Deco = IntOp(TEXT("Min"), DecoSum, nullptr, 5);
					UK2Node_CallFunction* ReadMission = MakeModApiCall(Graph, ModApiClass, TEXT("ReadModSaveData"), QApi, QSelf);
					Schema->TrySetDefaultValue(*FindPinCI(ReadMission, TEXT("modId"), EGPD_Input), TEXT("RoyalClaws"));
					Schema->TrySetDefaultValue(*FindPinCI(ReadMission, TEXT("Key"), EGPD_Input), FString::Printf(TEXT("RegardMission_%d"), c));
					Schema->TrySetDefaultValue(*FindPinCI(ReadMission, TEXT("fallbackValue"), EGPD_Input), TEXT("0"));
					LinkExec(QExec, ReadMission);
					UK2Node_CallFunction* MissionInt = MakeCall(Graph, UKismetStringLibrary::StaticClass()->FindFunctionByName(TEXT("Conv_StringToInt")));
					Schema->TryCreateConnection(Out(ReadMission), FindPinCI(MissionInt, TEXT("InString"), EGPD_Input));
					UEdGraphPin* Extra = Out(MissionInt);
					{
						// Step 5: the delivered bar-keeper order (RegardBar_<c>, 2), outside the decoration cap
						UK2Node_CallFunction* ReadBar = MakeModApiCall(Graph, ModApiClass, TEXT("ReadModSaveData"), QApi, QSelf);
						Schema->TrySetDefaultValue(*FindPinCI(ReadBar, TEXT("modId"), EGPD_Input), TEXT("RoyalClaws"));
						Schema->TrySetDefaultValue(*FindPinCI(ReadBar, TEXT("Key"), EGPD_Input), FString::Printf(TEXT("RegardBar_%d"), c));
						Schema->TrySetDefaultValue(*FindPinCI(ReadBar, TEXT("fallbackValue"), EGPD_Input), TEXT("0"));
						LinkExec(QExec, ReadBar);
						UK2Node_CallFunction* BarInt = MakeCall(Graph, UKismetStringLibrary::StaticClass()->FindFunctionByName(TEXT("Conv_StringToInt")));
						Schema->TryCreateConnection(Out(ReadBar), FindPinCI(BarInt, TEXT("InString"), EGPD_Input));
						Extra = IntOp(TEXT("Add_IntInt"), Extra, IntOp(TEXT("Min"), Out(BarInt), nullptr, 2));
					}
					{
						// 1.6.1: the delivered late-game gold quest (RegardGold_<c>, 2), outside the decoration cap
						UK2Node_CallFunction* ReadGold = MakeModApiCall(Graph, ModApiClass, TEXT("ReadModSaveData"), QApi, QSelf);
						Schema->TrySetDefaultValue(*FindPinCI(ReadGold, TEXT("modId"), EGPD_Input), TEXT("RoyalClaws"));
						Schema->TrySetDefaultValue(*FindPinCI(ReadGold, TEXT("Key"), EGPD_Input), FString::Printf(TEXT("RegardGold_%d"), c));
						Schema->TrySetDefaultValue(*FindPinCI(ReadGold, TEXT("fallbackValue"), EGPD_Input), TEXT("0"));
						LinkExec(QExec, ReadGold);
						UK2Node_CallFunction* GoldInt = MakeCall(Graph, UKismetStringLibrary::StaticClass()->FindFunctionByName(TEXT("Conv_StringToInt")));
						Schema->TryCreateConnection(Out(ReadGold), FindPinCI(GoldInt, TEXT("InString"), EGPD_Input));
						Extra = IntOp(TEXT("Add_IntInt"), Extra, IntOp(TEXT("Min"), Out(GoldInt), nullptr, 2));
					}
					if (c == 2)
					{
						// Maine also keeps the Regard his Blood Tithe cards gave (RegardTithe_2, at most 5), outside the decoration cap
						UK2Node_CallFunction* ReadTithe = MakeModApiCall(Graph, ModApiClass, TEXT("ReadModSaveData"), QApi, QSelf);
						Schema->TrySetDefaultValue(*FindPinCI(ReadTithe, TEXT("modId"), EGPD_Input), TEXT("RoyalClaws"));
						Schema->TrySetDefaultValue(*FindPinCI(ReadTithe, TEXT("Key"), EGPD_Input), TEXT("RegardTithe_2"));
						Schema->TrySetDefaultValue(*FindPinCI(ReadTithe, TEXT("fallbackValue"), EGPD_Input), TEXT("0"));
						LinkExec(QExec, ReadTithe);
						UK2Node_CallFunction* TitheInt = MakeCall(Graph, UKismetStringLibrary::StaticClass()->FindFunctionByName(TEXT("Conv_StringToInt")));
						Schema->TryCreateConnection(Out(ReadTithe), FindPinCI(TitheInt, TEXT("InString"), EGPD_Input));
						Extra = IntOp(TEXT("Add_IntInt"), Extra, IntOp(TEXT("Min"), Out(TitheInt), nullptr, 5));
					}
					SetI(QExec, TEXT("RcNewPts"), IntOp(TEXT("Add_IntInt"), Deco, Extra));

					// Band = how many of 2, 5, 8 the points reach, plus Exalted at 10 once this Claw's island mission is done
					// (RegardMission_<c> above 0): 0 Neutral, 1 Cordial, 2 Warm, 3 Devoted, 4 Exalted
					UEdGraphPin* Band = nullptr;
					for (int32 Th : { 2, 5, 8 })
					{
						UK2Node_CallFunction* B2I = Math(TEXT("Conv_BoolToInt"));
						Schema->TryCreateConnection(IntOp(TEXT("GreaterEqual_IntInt"), MakeVarGet(TEXT("RcNewPts")), nullptr, Th), FindPinCI(B2I, TEXT("InBool"), EGPD_Input));
						Band = Band ? IntOp(TEXT("Add_IntInt"), Band, Out(B2I)) : Out(B2I);
					}
					{
						UK2Node_CallFunction* Ex = Math(TEXT("BooleanAND"));
						Schema->TryCreateConnection(IntOp(TEXT("GreaterEqual_IntInt"), MakeVarGet(TEXT("RcNewPts")), nullptr, 10), FindPinCI(Ex, TEXT("A"), EGPD_Input));
						Schema->TryCreateConnection(IntOp(TEXT("Greater_IntInt"), Out(MissionInt), nullptr, 0), FindPinCI(Ex, TEXT("B"), EGPD_Input));
						UK2Node_CallFunction* B2I = Math(TEXT("Conv_BoolToInt"));
						Schema->TryCreateConnection(Out(Ex), FindPinCI(B2I, TEXT("InBool"), EGPD_Input));
						Band = IntOp(TEXT("Add_IntInt"), Band, Out(B2I));
					}
					SetI(QExec, TEXT("RcNewBand"), Band);

					// Into the save when the points change
					IfB(QExec, IntOp(TEXT("NotEqual_IntInt"), MakeVarGet(TEXT("RcNewPts")), MakeVarGet(*PtsVar)), [&](UEdGraphPin*& WExec) {
						UK2Node_CallFunction* Save = MakeModApiCall(Graph, ModApiClass, TEXT("WriteModSaveData"), QApi, QSelf);
						Schema->TrySetDefaultValue(*FindPinCI(Save, TEXT("modId"), EGPD_Input), TEXT("RoyalClaws"));
						Schema->TrySetDefaultValue(*FindPinCI(Save, TEXT("Key"), EGPD_Input), FString::Printf(TEXT("Regard_%d"), c));
						Schema->TryCreateConnection(IntStr(MakeVarGet(TEXT("RcNewPts"))), FindPinCI(Save, TEXT("Value"), EGPD_Input));
						LinkExec(WExec, Save);
						SetI(WExec, PtsVar, MakeVarGet(TEXT("RcNewPts")));
					});

					// A rise into a new band (not on the first pass after loading) queues the Claw's notice for that band
					if (bMood)
					{
						UEdGraphPin* Rose = IntOp(TEXT("Greater_IntInt"), MakeVarGet(TEXT("RcNewBand")), MakeVarGet(*BandVar));
						UK2Node_CallFunction* NotFirst = Math(TEXT("BooleanAND"));
						Schema->TryCreateConnection(Rose, FindPinCI(NotFirst, TEXT("A"), EGPD_Input));
						Schema->TryCreateConnection(IntOp(TEXT("NotEqual_IntInt"), MakeVarGet(*BandVar), nullptr, -1), FindPinCI(NotFirst, TEXT("B"), EGPD_Input));
						IfB(QExec, Out(NotFirst), [&](UEdGraphPin*& NExec) {
							for (int32 B : { 1, 2, 3, 4 })
							{
								IfB(NExec, IntOp(TEXT("EqualEqual_IntInt"), MakeVarGet(TEXT("RcNewBand")), nullptr, B), [&](UEdGraphPin*& BExec) {
									QueueNotice(BExec, FString::Printf(TEXT("RcMood_%s_%d"), ClawCodes[c], B));
								});
							}
						});
					}
					SetI(QExec, BandVar, MakeVarGet(TEXT("RcNewBand")));

					// Dossier line: "Regard: Devoted (8). Goods worth 18% more to this Claw. Exalted also needs Admiral Birman's
					// island mission." or "... 2 more for Exalted."
					if (bWords)
					{
						UEdGraphPin* BandNow = MakeVarGet(*BandVar);
						UEdGraphPin* Prefix = Word(QExec, Str(TEXT("rc.regard.prefix")));
						UEdGraphPin* BandWord = Word(QExec, Cat(Str(TEXT("rc.regard.band.")), IntStr(MakeVarGet(*BandVar))));
						UEdGraphPin* NextWord = Word(QExec, Cat(Str(TEXT("rc.regard.band.")), IntStr(IntOp(TEXT("Add_IntInt"), MakeVarGet(*BandVar), nullptr, 1))));
						UEdGraphPin* OffTpl = Word(QExec, Str(TEXT("rc.regard.off")));
						UEdGraphPin* NextTpl = Word(QExec, Str(TEXT("rc.regard.next")));
						UEdGraphPin* Pct = BandPct(MakeVarGet(*BandVar));
						UEdGraphPin* OffPart = SelStr(IntOp(TEXT("GreaterEqual_IntInt"), MakeVarGet(*BandVar), nullptr, 1), Cat(Str(TEXT(" ")), Repl(OffTpl, TEXT("{n}"), IntStr(Pct))), Str(TEXT("")));
						// Points needed for the next band: its threshold (2, 5, 8, 10 for bands 0..3) minus the points
						UEdGraphPin* NextTh = SelInt(IntOp(TEXT("EqualEqual_IntInt"), MakeVarGet(*BandVar), nullptr, 0), nullptr, 2,
							SelInt(IntOp(TEXT("EqualEqual_IntInt"), MakeVarGet(*BandVar), nullptr, 1), nullptr, 5,
								SelInt(IntOp(TEXT("EqualEqual_IntInt"), MakeVarGet(*BandVar), nullptr, 2), nullptr, 8, nullptr, 10), 0), 0);
						UEdGraphPin* Need = IntOp(TEXT("Subtract_IntInt"), NextTh, MakeVarGet(*PtsVar));
						UEdGraphPin* NeedTxt = Cat(Str(TEXT(" ")), Repl(Repl(NextTpl, TEXT("{n}"), IntStr(Need)), TEXT("{band}"), NextWord));
						// Devoted without the island mission: Exalted needs the mission, whatever the points
						UEdGraphPin* MissionTxt = Cat(Str(TEXT(" ")), Repl(Repl(Word(QExec, Str(TEXT("rc.regard.needmission"))), TEXT("{band}"), NextWord),
							TEXT("{claw}"), Word(QExec, Str(*FString::Printf(TEXT("rc.claw.%s.name"), ClawCodes[c])))));
						UK2Node_CallFunction* NeedsMission = Math(TEXT("BooleanAND"));
						Schema->TryCreateConnection(IntOp(TEXT("EqualEqual_IntInt"), BandNow, nullptr, 3), FindPinCI(NeedsMission, TEXT("A"), EGPD_Input));
						Schema->TryCreateConnection(IntOp(TEXT("LessEqual_IntInt"), Out(MissionInt), nullptr, 0), FindPinCI(NeedsMission, TEXT("B"), EGPD_Input));
						UEdGraphPin* NextPart = SelStr(IntOp(TEXT("Less_IntInt"), BandNow, nullptr, 4), SelStr(Out(NeedsMission), MissionTxt, NeedTxt), Str(TEXT("")));
						UEdGraphPin* Head = Cat(Cat(Cat(Prefix, Str(TEXT(" "))), BandWord), Cat(Cat(Str(TEXT(" (")), IntStr(MakeVarGet(*PtsVar))), Str(TEXT(")."))));
						SetI(QExec, RegVar, Cat(Cat(Head, OffPart), NextPart));
					}
				}

				// The collecting Claw's band
				UEdGraphPin* HouseBand = SelInt(HouseIs(0), MakeVarGet(TEXT("RcBand_0")), 0, SelInt(HouseIs(1), MakeVarGet(TEXT("RcBand_1")), 0, MakeVarGet(TEXT("RcBand_2")), 0), 0);

				// Regard bonus (1.5): while a Cordial or better Claw's tax ship is docked, the tax goods are worth more: x1.05
				// (Cordial), x1.11 (Warm), x1.18 (Devoted) and x1.25 (Exalted) on top of that house's own ResourceLookup.baseTradeValue, always, prized goods included; the total
				// is capped at 1.5 x the house value (not the vanilla value), so the bonus never vanishes on a house's prized goods. The builder's ModAPI has no SetTaxOverrideValues, so the
				// values are written with WriteDataTableValue like the house's own: every pass while Cordial or better (ApplyHouseN
				// rewrites the house values on each apply), and the house values once when the Claw drops to Neutral.
				{
					static const TCHAR* Goods[] = { TEXT("rawfish"), TEXT("trinkets"), TEXT("wood"), TEXT("coal"), TEXT("potash"), TEXT("copperore"), TEXT("goldore"), TEXT("nails"), TEXT("sail"), TEXT("berries"), TEXT("flax"), TEXT("cotton"), TEXT("rocksalt"), TEXT("tinore"), TEXT("ironore"), TEXT("goldbar"), TEXT("cannedfood") };
					struct FOv { int32 House; int32 Band; int32 V[17]; };
					static const FOv Ovs[] = {
						{ 0, 0, { 2, 4, 7, 7, 7, 19, 80, 12, 19, 4, 7, 29, 7, 12, 19, 326, 7 } },
						{ 1, 0, { 2, 3, 11, 7, 7, 19, 80, 18, 29, 4, 4, 19, 7, 12, 19, 210, 11 } },
						{ 2, 0, { 2, 3, 7, 11, 7, 29, 80, 12, 19, 4, 4, 19, 7, 18, 29, 210, 7 } },
						{ 0, 1, { 2, 4, 7, 7, 7, 20, 84, 13, 20, 4, 7, 30, 7, 13, 20, 342, 7 } },
						{ 0, 2, { 2, 4, 8, 8, 8, 21, 89, 13, 21, 4, 8, 32, 8, 13, 21, 362, 8 } },
						{ 0, 3, { 2, 5, 8, 8, 8, 22, 94, 14, 22, 5, 8, 34, 8, 14, 22, 385, 8 } },
						{ 0, 4, { 3, 5, 9, 9, 9, 24, 100, 15, 24, 5, 9, 36, 9, 15, 24, 408, 9 } },
						{ 1, 1, { 2, 3, 12, 7, 7, 20, 84, 19, 30, 4, 4, 20, 7, 13, 20, 221, 12 } },
						{ 1, 2, { 2, 3, 12, 8, 8, 21, 89, 20, 32, 4, 4, 21, 8, 13, 21, 233, 12 } },
						{ 1, 3, { 2, 4, 13, 8, 8, 22, 94, 21, 34, 5, 5, 22, 8, 14, 22, 248, 13 } },
						{ 1, 4, { 3, 4, 14, 9, 9, 24, 100, 23, 36, 5, 5, 24, 9, 15, 24, 263, 14 } },
						{ 2, 1, { 2, 3, 7, 12, 7, 30, 84, 13, 20, 4, 4, 20, 7, 19, 30, 221, 7 } },
						{ 2, 2, { 2, 3, 8, 12, 8, 32, 89, 13, 21, 4, 4, 21, 8, 20, 32, 233, 8 } },
						{ 2, 3, { 2, 4, 8, 13, 8, 34, 94, 14, 22, 5, 5, 22, 8, 21, 34, 248, 8 } },
						{ 2, 4, { 3, 4, 9, 14, 9, 36, 100, 15, 24, 5, 5, 24, 9, 23, 36, 263, 9 } },
					};
					// Only while the tax ship is at the dock (IsTaxShipPresent, the same test as the dock medallion), so sales to
					// other ships between visits pay the house values. Docking runs ApplyHouseN and this pass 0.2 s later;
					// departure is picked up by the 5 s recount.
					UEdGraphPin* BandIfDocked = SelInt(MakeVarGet(TEXT("IsTaxShipPresent")), HouseBand, 0, nullptr, 0);
					UEdGraphPin* OvBand = BandIfDocked;
					UEdGraphPin* OvKey = IntOp(TEXT("Add_IntInt"), IntOp(TEXT("Multiply_IntInt"), MakeVarGet(TEXT("DisplayedHouse")), nullptr, 10), OvBand);
					UK2Node_CallFunction* Due = Math(TEXT("BooleanOR"));
					Schema->TryCreateConnection(IntOp(TEXT("Greater_IntInt"), OvBand, nullptr, 0), FindPinCI(Due, TEXT("A"), EGPD_Input));
					Schema->TryCreateConnection(IntOp(TEXT("NotEqual_IntInt"), OvKey, MakeVarGet(TEXT("RcOvKey"))), FindPinCI(Due, TEXT("B"), EGPD_Input));
					// 1.6.3: never on the base game's tax collector's visit: ApplyTaxCollector put the game's own goods values
					// back and set RcOvKey to -1, so the next Claw's visit writes its values afresh.
					UK2Node_CallFunction* OvNotColl = Math(TEXT("Not_PreBool"));
					Schema->TryCreateConnection(MakeVarGet(TEXT("bCollectorVisit")), FindPinCI(OvNotColl, TEXT("A"), EGPD_Input));
					UK2Node_CallFunction* DueClaw = Math(TEXT("BooleanAND"));
					Schema->TryCreateConnection(Out(Due), FindPinCI(DueClaw, TEXT("A"), EGPD_Input));
					Schema->TryCreateConnection(Out(OvNotColl), FindPinCI(DueClaw, TEXT("B"), EGPD_Input));
					IfB(QExec, Out(DueClaw), [&](UEdGraphPin*& OExec) {
						SetI(OExec, TEXT("RcOvPrev"), MakeVarGet(TEXT("RcOvKey")));
						SetI(OExec, TEXT("RcOvKey"), OvKey);
						for (const FOv& O : Ovs)
						{
							IfB(OExec, IntOp(TEXT("EqualEqual_IntInt"), MakeVarGet(TEXT("RcOvKey")), nullptr, O.House * 10 + O.Band), [&](UEdGraphPin*& SExec) {
								FString Desc;
								for (int32 g = 0; g < UE_ARRAY_COUNT(Goods); ++g)
								{
									UK2Node_CallFunction* W = MakeModApiCall(Graph, ModApiClass, TEXT("WriteDataTableValue"), QApi, QSelf);
									Schema->TrySetDefaultValue(*FindPinCI(W, TEXT("datatableName"), EGPD_Input), TEXT("ResourceLookup"));
									Schema->TrySetDefaultValue(*FindPinCI(W, TEXT("rowId"), EGPD_Input), Goods[g]);
									Schema->TrySetDefaultValue(*FindPinCI(W, TEXT("ColumnName"), EGPD_Input), TEXT("baseTradeValue"));
									Schema->TrySetDefaultValue(*FindPinCI(W, TEXT("valueStringified"), EGPD_Input), FString::FromInt(O.V[g]));
									LinkExec(SExec, W);
									Desc += FString::Printf(TEXT(" %s=%d"), Goods[g], O.V[g]);
								}
								IfB(SExec, IntOp(TEXT("NotEqual_IntInt"), MakeVarGet(TEXT("RcOvPrev")), MakeVarGet(TEXT("RcOvKey"))), [&](UEdGraphPin*& LExec) {
									EmitLog(Graph, Schema, ModApiClass, LExec, QApi, QSelf, FString::Printf(TEXT("[RoyalClaws] Regard: tax goods values for house %d band %d:%s"), O.House, O.Band, *Desc));
								});
							});
						}
					});
				}
				// Dossier line and payment screen header for a Cordial or better collecting Claw
				{
					if (bWords)
					{
						UEdGraphPin* BandW = Word(QExec, Cat(Str(TEXT("rc.regard.band.")), IntStr(HouseBand)));
						UEdGraphPin* PctV = IntStr(BandPct(HouseBand));
						UEdGraphPin* ValTxt = Repl(Repl(Word(QExec, Str(TEXT("rc.regard.valline"))), TEXT("{band}"), BandW), TEXT("{pct}"), PctV);
						SetI(QExec, TEXT("RcDiscLine"), SelStr(IntOp(TEXT("GreaterEqual_IntInt"), HouseBand, nullptr, 1), ValTxt, Str(TEXT(""))));
					}
					// Payment screen header (debt.inventorydesc) for a Cordial or better collecting Claw. Whatever the game or
					// ApplyHouseN last wrote there is kept as RcHdrOrig and put back when the Claw is Neutral.
					if (bWords && GLocApi.CanReadActive())
					{
						// 1.6.3: never over the base game's tax collector's own payment screen text.
						UK2Node_CallFunction* HdrNotColl = Math(TEXT("Not_PreBool"));
						Schema->TryCreateConnection(MakeVarGet(TEXT("bCollectorVisit")), FindPinCI(HdrNotColl, TEXT("A"), EGPD_Input));
						IfB(QExec, Out(HdrNotColl), [&](UEdGraphPin*& HdrQ) {
							UEdGraphPin* ClawW = Word(HdrQ, SelStr(HouseIs(0), Str(TEXT("rc.claw.p.name")), SelStr(HouseIs(1), Str(TEXT("rc.claw.b.name")), Str(TEXT("rc.claw.t.name")))));
							UEdGraphPin* BandW2 = Word(HdrQ, Cat(Str(TEXT("rc.regard.band.")), IntStr(HouseBand)));
							UEdGraphPin* PctV2 = IntStr(BandPct(HouseBand));
							UEdGraphPin* Ours = Repl(Repl(Repl(Word(HdrQ, Str(TEXT("rc.regard.valhdr"))), TEXT("{claw}"), ClawW), TEXT("{pct}"), PctV2), TEXT("{band}"), BandW2);
							auto CurHdr = [&](UEdGraphPin*& X) { return Word(X, Str(TEXT("debt.inventorydesc"))); };
							IfB(HdrQ, Out([&]() { UK2Node_CallFunction* N = MakeCall(Graph, UKismetStringLibrary::StaticClass()->FindFunctionByName(TEXT("NotEqual_StrStr")));
									Schema->TryCreateConnection(CurHdr(HdrQ), FindPinCI(N, TEXT("A"), EGPD_Input));
									Schema->TryCreateConnection(MakeVarGet(TEXT("RcHdrLast")), FindPinCI(N, TEXT("B"), EGPD_Input)); return N; }()),
								[&](UEdGraphPin*& OExec) { SetI(OExec, TEXT("RcHdrOrig"), CurHdr(OExec)); });
							SetI(HdrQ, TEXT("RcHdrLast"), SelStr(IntOp(TEXT("GreaterEqual_IntInt"), HouseBand, nullptr, 1), Ours, MakeVarGet(TEXT("RcHdrOrig"))));
							UK2Node_CallFunction* Differs = MakeCall(Graph, UKismetStringLibrary::StaticClass()->FindFunctionByName(TEXT("NotEqual_StrStr")));
							Schema->TryCreateConnection(CurHdr(HdrQ), FindPinCI(Differs, TEXT("A"), EGPD_Input));
							Schema->TryCreateConnection(MakeVarGet(TEXT("RcHdrLast")), FindPinCI(Differs, TEXT("B"), EGPD_Input));
							IfB(HdrQ, Out(Differs), [&](UEdGraphPin*& HExec) {
								UEdGraphPin* Lm = EmitGetLocManager(Graph, Schema, HExec, QSelf);
								UK2Node_CallFunction* GetAct = EmitLocManagerCall(Graph, Schema, GLocApi.GetActiveLanguage, Lm, QSelf, HExec);
								UEdGraphPin* ActRaw = FindFirstOutputDataPin(GetAct);
								UEdGraphPin* ActStr = ConvertStringLike(Graph, Schema, ActRaw, UEdGraphSchema_K2::PC_String);
								UK2Node_CallFunction* NotNone = MakeCall(Graph, UKismetStringLibrary::StaticClass()->FindFunctionByName(TEXT("NotEqual_StrStr")));
								Schema->TryCreateConnection(ActStr, FindPinCI(NotNone, TEXT("A"), EGPD_Input));
								Schema->TrySetDefaultValue(*FindPinCI(NotNone, TEXT("B"), EGPD_Input), TEXT("None"));
								UK2Node_CallFunction* NotEmpty = MakeCall(Graph, UKismetStringLibrary::StaticClass()->FindFunctionByName(TEXT("NotEqual_StrStr")));
								Schema->TryCreateConnection(ActStr, FindPinCI(NotEmpty, TEXT("A"), EGPD_Input));
								Schema->TrySetDefaultValue(*FindPinCI(NotEmpty, TEXT("B"), EGPD_Input), TEXT(""));
								UK2Node_CallFunction* Both = Math(TEXT("BooleanAND"));
								Schema->TryCreateConnection(Out(NotNone), FindPinCI(Both, TEXT("A"), EGPD_Input));
								Schema->TryCreateConnection(Out(NotEmpty), FindPinCI(Both, TEXT("B"), EGPD_Input));
								IfB(HExec, Out(Both), [&](UEdGraphPin*& AExec) {
									UK2Node_CallFunction* AddStr = MakeModApiCall(Graph, ModApiClass, TEXT("AddNewStrings"), QApi, QSelf);
									UEdGraphPin* LangPin = FindPinCI(AddStr, TEXT("langId"), EGPD_Input);
									UEdGraphPin* LangSrc = LangPin ? ConvertStringLike(Graph, Schema, ActRaw, LangPin->PinType.PinCategory) : nullptr;
									if (!LangSrc || !Schema->TryCreateConnection(LangSrc, LangPin))
									{
										UE_LOG(LogRoyalClawsBuild, Error, TEXT("Regard header: active language did not connect; header not wired"));
										return;
									}
									TArray<UEdGraphPin*> KeyPins, ValPins;
									MakeStringMapInto(Graph, Schema, FindPinCI(AddStr, TEXT("idStringPairs"), EGPD_Input), 1, KeyPins, ValPins);
									Schema->TrySetDefaultValue(*KeyPins[0], TEXT("debt.inventorydesc"));
									Schema->TryCreateConnection(MakeVarGet(TEXT("RcHdrLast")), ValPins[0]);
									LinkExec(AExec, AddStr);
								});
							});
											});
					}
				}
			}
			else
			{
				UE_LOG(LogRoyalClawsBuild, Warning, TEXT("Regard not wired: see the line above"));
			}
			for (int32 i = DiscStart; i < Graph->Nodes.Num(); ++i) DiscountNodes.Add(Graph->Nodes[i]);
		}();

		// --- Wire PatchEventQueuePortraits: Messages-list "Quest Complete" entries get their quest's Claw ---
		// An EventNotif holds no quest key (only EventType, ToolTip and an eventIcon image), but the EventQueue's
		// "Quest Complete" entries appear in the same order as the completable quests in HudQuestTracker, and the
		// tracker entries carry the quest title. So: walk the tracker rows in order, and for each completable one
		// (every count >= its MaxAsDivVal) push its Claw portrait (or None for a non-Claw quest). Then walk the
		// EventQueue rows in order and give the k-th "Quest Complete" entry the k-th pushed portrait. Other
		// entries keep the old rule: a vanilla cat icon becomes the visiting Claw. Each set image is recorded in
		// PatchedImages so ReassertClawPortraits holds it.
		[&]() // own function, so Main stays under the compiler size limit (C4883)
		{
			UEdGraphPin* QExec = FindPinCI(EventQueueEvt, UEdGraphSchema_K2::PN_Then.ToString(), EGPD_Output);
			UFunction* EqFindDesc = NaviUiClass->FindFunctionByName(TEXT("FindDecendentsOfClasses"));
			check(EqFindDesc);
			FProperty* EqBrushProp = UImage::StaticClass()->FindPropertyByName(TEXT("Brush"));
			check(EqBrushProp);

			auto StrFn = [&](const TCHAR* Fn) -> UK2Node_CallFunction* {
				UK2Node_CallFunction* C = MakeCall(Graph, UKismetStringLibrary::StaticClass()->FindFunctionByName(Fn));
				check(C);
				return C;
			};
			auto HasSubPin = [&](UEdGraphPin* StrPin, const TCHAR* Sub) -> UEdGraphPin* {
				UK2Node_CallFunction* C = StrFn(TEXT("Contains"));
				Schema->TryCreateConnection(StrPin, FindPinCI(C, TEXT("SearchIn"), EGPD_Input));
				Schema->TrySetDefaultValue(*FindPinCI(C, TEXT("Substring"), EGPD_Input), Sub);
				return FindPinCI(C, TEXT("ReturnValue"), EGPD_Output);
			};
			auto NameEq = [&](UEdGraphPin* ObjPin, const TCHAR* Name) -> UEdGraphPin* {
				UK2Node_CallFunction* N = MakeCall(Graph, UKismetSystemLibrary::StaticClass()->FindFunctionByName(TEXT("GetObjectName")));
				Schema->TryCreateConnection(ObjPin, FindPinCI(N, TEXT("Object"), EGPD_Input));
				UK2Node_CallFunction* C = StrFn(TEXT("EqualEqual_StrStr"));
				Schema->TryCreateConnection(FindPinCI(N, TEXT("ReturnValue"), EGPD_Output), FindPinCI(C, TEXT("A"), EGPD_Input));
				Schema->TrySetDefaultValue(*FindPinCI(C, TEXT("B"), EGPD_Input), Name);
				return FindPinCI(C, TEXT("ReturnValue"), EGPD_Output);
			};
			auto OrB = [&](UEdGraphPin* A, UEdGraphPin* B) -> UEdGraphPin* {
				UK2Node_CallFunction* O = MakeCall(Graph, UKismetMathLibrary::StaticClass()->FindFunctionByName(TEXT("BooleanOR")));
				Schema->TryCreateConnection(A, FindPinCI(O, TEXT("A"), EGPD_Input));
				Schema->TryCreateConnection(B, FindPinCI(O, TEXT("B"), EGPD_Input));
				return FindPinCI(O, TEXT("ReturnValue"), EGPD_Output);
			};
			auto AndB = [&](UEdGraphPin* A, UEdGraphPin* B) -> UEdGraphPin* {
				UK2Node_CallFunction* O = MakeCall(Graph, UKismetMathLibrary::StaticClass()->FindFunctionByName(TEXT("BooleanAND")));
				Schema->TryCreateConnection(A, FindPinCI(O, TEXT("A"), EGPD_Input));
				Schema->TryCreateConnection(B, FindPinCI(O, TEXT("B"), EGPD_Input));
				return FindPinCI(O, TEXT("ReturnValue"), EGPD_Output);
			};
			auto TextOf = [&](UEdGraphPin*& Exec, UEdGraphPin* TBPin) -> UEdGraphPin* {
				UK2Node_CallFunction* GetT = MakeCall(Graph, UTextBlock::StaticClass()->FindFunctionByName(TEXT("GetText")));
				Schema->TryCreateConnection(TBPin, FindPinCI(GetT, UEdGraphSchema_K2::PN_Self.ToString(), EGPD_Input));
				if (GetT->FindPin(UEdGraphSchema_K2::PN_Execute)) LinkExec(Exec, GetT);
				UK2Node_CallFunction* T2S = MakeCall(Graph, UKismetTextLibrary::StaticClass()->FindFunctionByName(TEXT("Conv_TextToString")));
				Schema->TryCreateConnection(FindPinCI(GetT, TEXT("ReturnValue"), EGPD_Output), FindPinCI(T2S, TEXT("InText"), EGPD_Input));
				return FindPinCI(T2S, TEXT("ReturnValue"), EGPD_Output);
			};
			auto ToInt = [&](UEdGraphPin* StrPin) -> UEdGraphPin* {
				UK2Node_CallFunction* C = StrFn(TEXT("Conv_StringToInt"));
				Schema->TryCreateConnection(StrPin, FindPinCI(C, TEXT("InString"), EGPD_Input));
				return FindPinCI(C, TEXT("ReturnValue"), EGPD_Output);
			};
			auto EmitCastQ = [&](UEdGraphPin*& Exec, UEdGraphPin* ObjPin, UClass* Cls, UEdGraphPin*& OutFail) -> UEdGraphPin* {
				UK2Node_DynamicCast* CastN = NewObject<UK2Node_DynamicCast>(Graph);
				CastN->TargetType = Cls;
				Graph->AddNode(CastN, false, false);
				CastN->CreateNewGuid();
				CastN->PostPlacedNewNode();
				CastN->SetPurity(false);
				CastN->AllocateDefaultPins();
				Schema->TryCreateConnection(ObjPin, FindPinCI(CastN, UEdGraphSchema_K2::PN_ObjectToCast.ToString(), EGPD_Input));
				Exec->MakeLinkTo(FindPinCI(CastN, UEdGraphSchema_K2::PN_Execute.ToString(), EGPD_Input));
				Exec = FindPinCI(CastN, UEdGraphSchema_K2::PN_CastSucceeded.ToString(), EGPD_Output);
				OutFail = FindPinCI(CastN, UEdGraphSchema_K2::PN_CastFailed.ToString(), EGPD_Output);
				UEdGraphPin* Typed = nullptr;
				for (UEdGraphPin* P : CastN->Pins)
				{
					if (P && P->Direction == EGPD_Output && P->PinType.PinCategory == UEdGraphSchema_K2::PC_Object) { Typed = P; break; }
				}
				check(Typed);
				return Typed;
			};
			auto Join = [&](UEdGraphPin*& Exec, UEdGraphPin* Other) {
				UK2Node_VariableSet* M = MakeMergeSink();
				UEdGraphPin* MIn = FindPinCI(M, UEdGraphSchema_K2::PN_Execute.ToString(), EGPD_Input);
				Exec->MakeLinkTo(MIn);
				if (Other) Other->MakeLinkTo(MIn);
				Exec = FindPinCI(M, UEdGraphSchema_K2::PN_Then.ToString(), EGPD_Output);
			};
			// Branch on Cond; Body runs on true; both paths rejoin. Exec continues after.
			auto EmitIf = [&](UEdGraphPin*& Exec, UEdGraphPin* Cond, TFunctionRef<void(UEdGraphPin*&)> Body) {
				UK2Node_IfThenElse* Br = MakeBranch();
				Schema->TryCreateConnection(Cond, Br->GetConditionPin());
				Exec->MakeLinkTo(Br->GetExecPin());
				UEdGraphPin* T = Br->GetThenPin();
				Body(T);
				Exec = T;
				Join(Exec, Br->GetElsePin());
			};
			auto SetVarPin = [&](UEdGraphPin*& Exec, const TCHAR* Var, UEdGraphPin* ValPin, const TCHAR* Literal) {
				UK2Node_VariableSet* V = MakeVarSet(Var);
				if (ValPin) Schema->TryCreateConnection(ValPin, FindPinCI(V, Var, EGPD_Input));
				else Schema->TrySetDefaultValue(*FindPinCI(V, Var, EGPD_Input), Literal);
				LinkExec(Exec, V);
			};
			auto ClearArr = [&](UEdGraphPin*& Exec, const TCHAR* Var) {
				UK2Node_CallArrayFunction* C = MakeArrayFn(TEXT("Array_Clear"));
				check(Schema->TryCreateConnection(MakeVarGet(Var), FindPinCI(C, TEXT("TargetArray"), EGPD_Input)));
				LinkExec(Exec, C);
			};
			auto GetParentOf = [&](UEdGraphPin* WPin) -> UEdGraphPin* {
				UK2Node_CallFunction* GP = MakeCall(Graph, UWidget::StaticClass()->FindFunctionByName(TEXT("GetParent")));
				Schema->TryCreateConnection(WPin, FindPinCI(GP, UEdGraphSchema_K2::PN_Self.ToString(), EGPD_Input));
				return FindPinCI(GP, TEXT("ReturnValue"), EGPD_Output);
			};
			auto FindDesc = [&](UEdGraphPin*& Exec, UEdGraphPin* Root, const TCHAR* ClassArrVar, const TCHAR* OutVar) {
				UK2Node_CallFunction* F = MakeCall(Graph, EqFindDesc);
				Schema->TryCreateConnection(Root, FindPinCI(F, TEXT("searchRoot"), EGPD_Input));
				Schema->TryCreateConnection(MakeVarGet(ClassArrVar), FindPinCI(F, TEXT("candidateClasses"), EGPD_Input));
				Schema->TrySetDefaultValue(*FindPinCI(F, TEXT("ignoreHidden"), EGPD_Input), TEXT("false"));
				if (F->FindPin(UEdGraphSchema_K2::PN_Execute)) LinkExec(Exec, F);
				UK2Node_VariableSet* S = MakeVarSet(OutVar);
				Schema->TryCreateConnection(FindPinCI(F, TEXT("ReturnValue"), EGPD_Output), FindPinCI(S, OutVar, EGPD_Input));
				LinkExec(Exec, S);
			};

			// 1. Find the two panels from the discovered targets.
			SetVarPin(QExec, TEXT("EQTrackerPanel"), nullptr, TEXT(""));
			SetVarPin(QExec, TEXT("EQEventPanel"), nullptr, TEXT(""));
			EmitForEachVarArray(QExec, TEXT("TargetWidgets"), TEXT("EQIdxA"), [&](UEdGraphPin*& WExec, UEdGraphPin* SoftPin) {
				UEdGraphPin* Gone = nullptr;
				UEdGraphPin* WPin = EmitResolveSoft(WExec, SoftPin, UUserWidget::StaticClass(), Gone);
				UK2Node_CallFunction* WN = MakeCall(Graph, UKismetSystemLibrary::StaticClass()->FindFunctionByName(TEXT("GetObjectName")));
				Schema->TryCreateConnection(WPin, FindPinCI(WN, TEXT("Object"), EGPD_Input));
				UEdGraphPin* WNPin = FindPinCI(WN, TEXT("ReturnValue"), EGPD_Output);
				// HudQuestTracker rows: HudQuestEntry widgets whose parent panel is inside HudQuestTracker
				// (TaxQuestTracker is also a HudQuestEntry, but sits directly in BP_PlayHud).
				UK2Node_CallFunction* O1 = MakeCall(Graph, UKismetSystemLibrary::StaticClass()->FindFunctionByName(TEXT("GetOuterObject")));
				Schema->TryCreateConnection(WPin, FindPinCI(O1, TEXT("Object"), EGPD_Input));
				UK2Node_CallFunction* O2 = MakeCall(Graph, UKismetSystemLibrary::StaticClass()->FindFunctionByName(TEXT("GetOuterObject")));
				Schema->TryCreateConnection(FindPinCI(O1, TEXT("ReturnValue"), EGPD_Output), FindPinCI(O2, TEXT("Object"), EGPD_Input));
				UK2Node_CallFunction* ON = MakeCall(Graph, UKismetSystemLibrary::StaticClass()->FindFunctionByName(TEXT("GetObjectName")));
				Schema->TryCreateConnection(FindPinCI(O2, TEXT("ReturnValue"), EGPD_Output), FindPinCI(ON, TEXT("Object"), EGPD_Input));
				UEdGraphPin* IsRow = AndB(HasSubPin(WNPin, TEXT("HudQuestEntry")), HasSubPin(FindPinCI(ON, TEXT("ReturnValue"), EGPD_Output), TEXT("HudQuestTracker")));
				EmitIf(WExec, IsRow, [&](UEdGraphPin*& E) { SetVarPin(E, TEXT("EQTrackerPanel"), GetParentOf(WPin), nullptr); });
				EmitIf(WExec, HasSubPin(WNPin, TEXT("EventNotif")), [&](UEdGraphPin*& E) { SetVarPin(E, TEXT("EQEventPanel"), GetParentOf(WPin), nullptr); });
				Join(WExec, Gone);
			});

			// Both panels are needed; otherwise stop here (nothing else to do this pass).
			UK2Node_CallFunction* TrkOk = MakeCall(Graph, UKismetSystemLibrary::StaticClass()->FindFunctionByName(TEXT("IsValid")));
			Schema->TryCreateConnection(MakeVarGet(TEXT("EQTrackerPanel")), FindPinCI(TrkOk, TEXT("Object"), EGPD_Input));
			UK2Node_CallFunction* EvOk = MakeCall(Graph, UKismetSystemLibrary::StaticClass()->FindFunctionByName(TEXT("IsValid")));
			Schema->TryCreateConnection(MakeVarGet(TEXT("EQEventPanel")), FindPinCI(EvOk, TEXT("Object"), EGPD_Input));
			UK2Node_IfThenElse* HaveBr = MakeBranch();
			Schema->TryCreateConnection(AndB(FindPinCI(TrkOk, TEXT("ReturnValue"), EGPD_Output), FindPinCI(EvOk, TEXT("ReturnValue"), EGPD_Output)), HaveBr->GetConditionPin());
			QExec->MakeLinkTo(HaveBr->GetExecPin());
			UEdGraphPin* GoExec = HaveBr->GetThenPin();
			UEdGraphPin* NoPanels = HaveBr->GetElsePin();

			// 2. Tracker rows in order -> EQCompletedTex (one entry per completable quest).
			ClearArr(GoExec, TEXT("EQCompletedTex"));
			{
				UK2Node_CallFunction* Kids = MakeCall(Graph, UPanelWidget::StaticClass()->FindFunctionByName(TEXT("GetAllChildren")));
				check(Kids);
				Schema->TryCreateConnection(MakeVarGet(TEXT("EQTrackerPanel")), FindPinCI(Kids, UEdGraphSchema_K2::PN_Self.ToString(), EGPD_Input));
				if (Kids->FindPin(UEdGraphSchema_K2::PN_Execute)) LinkExec(GoExec, Kids);
				UK2Node_VariableSet* SaveRows = MakeVarSet(TEXT("EQRows"));
				Schema->TryCreateConnection(FindPinCI(Kids, TEXT("ReturnValue"), EGPD_Output), FindPinCI(SaveRows, TEXT("EQRows"), EGPD_Input));
				LinkExec(GoExec, SaveRows);
			}
			EmitForEachVarArray(GoExec, TEXT("EQRows"), TEXT("EQIdxB"), [&](UEdGraphPin*& RExec, UEdGraphPin* RowPin) {
				SetVarPin(RExec, TEXT("bEQAllDone"), nullptr, TEXT("true"));
				SetVarPin(RExec, TEXT("EQRowTex"), nullptr, TEXT(""));
				FindDesc(RExec, RowPin, TEXT("TextBlockClassArr"), TEXT("EQTexts"));
				EmitForEachVarArray(RExec, TEXT("EQTexts"), TEXT("EQIdxC"), [&](UEdGraphPin*& TExec, UEdGraphPin* TPin) {
					UEdGraphPin* NotTB = nullptr;
					UEdGraphPin* TB = EmitCastQ(TExec, TPin, UTextBlock::StaticClass(), NotTB);
					UEdGraphPin* Str = TextOf(TExec, TB);
					// questTitle_1 -> owner portrait
					EmitIf(TExec, NameEq(TB, TEXT("questTitle_1")), [&](UEdGraphPin*& E) {
						auto HasInStr = [&](const TCHAR* Sub) { return HasSubPin(Str, Sub); };
						EmitIf(E, AnyClawName(ClawMatchNames0, HasInStr, OrB), [&](UEdGraphPin*& E2) { SetVarPin(E2, TEXT("EQRowTex"), MakeVarGet(TEXT("PinnedPortrait_0")), nullptr); });
						EmitIf(E, AnyClawName(ClawMatchNames1, HasInStr, OrB), [&](UEdGraphPin*& E2) { SetVarPin(E2, TEXT("EQRowTex"), MakeVarGet(TEXT("PinnedPortrait_1")), nullptr); });
						EmitIf(E, AnyClawName(ClawMatchNames2, HasInStr, OrB), [&](UEdGraphPin*& E2) { SetVarPin(E2, TEXT("EQRowTex"), MakeVarGet(TEXT("PinnedPortrait_2")), nullptr); });
					});
					// count, then its MaxAsDivVal: any goal short of its target makes the quest not completable
					EmitIf(TExec, NameEq(TB, TEXT("count")), [&](UEdGraphPin*& E) { SetVarPin(E, TEXT("EQLastCount"), ToInt(Str), nullptr); });
					EmitIf(TExec, NameEq(TB, TEXT("MaxAsDivVal")), [&](UEdGraphPin*& E) {
						UK2Node_CallFunction* Lt = MakeCall(Graph, UKismetMathLibrary::StaticClass()->FindFunctionByName(TEXT("Less_IntInt")));
						Schema->TryCreateConnection(MakeVarGet(TEXT("EQLastCount")), FindPinCI(Lt, TEXT("A"), EGPD_Input));
						Schema->TryCreateConnection(ToInt(Str), FindPinCI(Lt, TEXT("B"), EGPD_Input));
						EmitIf(E, FindPinCI(Lt, TEXT("ReturnValue"), EGPD_Output), [&](UEdGraphPin*& E2) { SetVarPin(E2, TEXT("bEQAllDone"), nullptr, TEXT("false")); });
					});
					Join(TExec, NotTB);
				});
				EmitIf(RExec, MakeVarGet(TEXT("bEQAllDone")), [&](UEdGraphPin*& E) {
					UK2Node_CallArrayFunction* Push = MakeArrayFn(TEXT("Array_Add"));
					check(Schema->TryCreateConnection(MakeVarGet(TEXT("EQCompletedTex")), FindPinCI(Push, TEXT("TargetArray"), EGPD_Input)));
					check(Schema->TryCreateConnection(MakeVarGet(TEXT("EQRowTex")), FindPinCI(Push, TEXT("NewItem"), EGPD_Input)));
					LinkExec(E, Push);
				});
			});

			// 3. EventQueue rows in order.
			SetVarPin(GoExec, TEXT("EQQuestOrdinal"), nullptr, TEXT("0"));
			// The entry's EventType shows the game's word for vanilla key event.questComplete, which is "Quest Complete"
			// only in English (de "Quest abgeschlossen"; ja, ko and zh in MODDING_LEARNINGS.md section 6). Read the
			// active language's word each pass; the English text is matched as well, so English works without it.
			SetVarPin(GoExec, TEXT("EQQuestCompleteWord"), nullptr, TEXT("Quest Complete"));
			if (GLocApi.CanReadWords())
			{
				UEdGraphPin* QcSelf = FindPinCI(MakeSelf(Graph), UEdGraphSchema_K2::PN_Self.ToString(), EGPD_Output);
				UEdGraphPin* LmPin = EmitGetLocManager(Graph, Schema, GoExec, QcSelf);
				if (LmPin)
				{
					EmitIf(GoExec, EmitIsValid(Graph, Schema, LmPin), [&](UEdGraphPin*& E) {
						UK2Node_CallFunction* Has = EmitLocManagerCall(Graph, Schema, GLocApi.HasKey, LmPin, QcSelf, E);
						if (UEdGraphPin* KeyPin = FindParamPin(Has, { UEdGraphSchema_K2::PC_Name, UEdGraphSchema_K2::PC_String })) Schema->TrySetDefaultValue(*KeyPin, TEXT("event.questComplete"));
						EmitIf(E, FindFirstOutputDataPin(Has), [&](UEdGraphPin*& E2) {
							UK2Node_CallFunction* Word = EmitLocManagerCall(Graph, Schema, GLocApi.GetWordFromKey, LmPin, QcSelf, E2);
							if (UEdGraphPin* KeyPin = FindParamPin(Word, { UEdGraphSchema_K2::PC_Name, UEdGraphSchema_K2::PC_String })) Schema->TrySetDefaultValue(*KeyPin, TEXT("event.questComplete"));
							UEdGraphPin* WordStr = ConvertStringLike(Graph, Schema, FindFirstOutputDataPin(Word), UEdGraphSchema_K2::PC_String);
							if (!WordStr)
							{
								UE_LOG(LogRoyalClawsBuild, Error, TEXT("event.questComplete: GetWordFromKey has no usable return value; Messages portraits match English only"));
								return;
							}
							UK2Node_CallFunction* NotEmpty = StrFn(TEXT("NotEqual_StrStr"));
							Schema->TryCreateConnection(WordStr, FindPinCI(NotEmpty, TEXT("A"), EGPD_Input));
							Schema->TrySetDefaultValue(*FindPinCI(NotEmpty, TEXT("B"), EGPD_Input), TEXT(""));
							EmitIf(E2, FindPinCI(NotEmpty, TEXT("ReturnValue"), EGPD_Output), [&](UEdGraphPin*& E3) {
								SetVarPin(E3, TEXT("EQQuestCompleteWord"), WordStr, nullptr);
							});
						});
					});
					UE_LOG(LogRoyalClawsBuild, Display, TEXT("[Loc] Messages portraits match the active language's event.questComplete=1"));
				}
			}
			{
				UK2Node_CallFunction* Kids = MakeCall(Graph, UPanelWidget::StaticClass()->FindFunctionByName(TEXT("GetAllChildren")));
				Schema->TryCreateConnection(MakeVarGet(TEXT("EQEventPanel")), FindPinCI(Kids, UEdGraphSchema_K2::PN_Self.ToString(), EGPD_Input));
				if (Kids->FindPin(UEdGraphSchema_K2::PN_Execute)) LinkExec(GoExec, Kids);
				UK2Node_VariableSet* SaveRows = MakeVarSet(TEXT("EQRows"));
				Schema->TryCreateConnection(FindPinCI(Kids, TEXT("ReturnValue"), EGPD_Output), FindPinCI(SaveRows, TEXT("EQRows"), EGPD_Input));
				LinkExec(GoExec, SaveRows);
			}
			EmitForEachVarArray(GoExec, TEXT("EQRows"), TEXT("EQIdxB"), [&](UEdGraphPin*& RExec, UEdGraphPin* RowPin) {
				SetVarPin(RExec, TEXT("bEQQuestComplete"), nullptr, TEXT("false"));
				SetVarPin(RExec, TEXT("EQRowTex"), nullptr, TEXT(""));
				FindDesc(RExec, RowPin, TEXT("TextBlockClassArr"), TEXT("EQTexts"));
				EmitForEachVarArray(RExec, TEXT("EQTexts"), TEXT("EQIdxC"), [&](UEdGraphPin*& TExec, UEdGraphPin* TPin) {
					UEdGraphPin* NotTB = nullptr;
					UEdGraphPin* TB = EmitCastQ(TExec, TPin, UTextBlock::StaticClass(), NotTB);
					UEdGraphPin* Str = TextOf(TExec, TB);
					UK2Node_CallFunction* HasWord = StrFn(TEXT("Contains"));
					Schema->TryCreateConnection(Str, FindPinCI(HasWord, TEXT("SearchIn"), EGPD_Input));
					Schema->TryCreateConnection(MakeVarGet(TEXT("EQQuestCompleteWord")), FindPinCI(HasWord, TEXT("Substring"), EGPD_Input));
					UEdGraphPin* IsQc = OrB(HasSubPin(Str, TEXT("Quest Complete")), FindPinCI(HasWord, TEXT("ReturnValue"), EGPD_Output));
					EmitIf(TExec, AndB(NameEq(TB, TEXT("EventType")), IsQc), [&](UEdGraphPin*& E) {
						SetVarPin(E, TEXT("bEQQuestComplete"), nullptr, TEXT("true"));
					});
					Join(TExec, NotTB);
				});
				// "Quest Complete": take the next completable quest's portrait, if there is one.
				EmitIf(RExec, MakeVarGet(TEXT("bEQQuestComplete")), [&](UEdGraphPin*& E) {
					UK2Node_CallArrayFunction* Len = MakeArrayFn(TEXT("Array_Length"));
					check(Schema->TryCreateConnection(MakeVarGet(TEXT("EQCompletedTex")), FindPinCI(Len, TEXT("TargetArray"), EGPD_Input)));
					UK2Node_CallFunction* InRange = MakeCall(Graph, UKismetMathLibrary::StaticClass()->FindFunctionByName(TEXT("Less_IntInt")));
					Schema->TryCreateConnection(MakeVarGet(TEXT("EQQuestOrdinal")), FindPinCI(InRange, TEXT("A"), EGPD_Input));
					Schema->TryCreateConnection(FindPinCI(Len, TEXT("ReturnValue"), EGPD_Output), FindPinCI(InRange, TEXT("B"), EGPD_Input));
					EmitIf(E, FindPinCI(InRange, TEXT("ReturnValue"), EGPD_Output), [&](UEdGraphPin*& E2) {
						UK2Node_CallArrayFunction* Get = MakeArrayFn(TEXT("Array_Get"));
						check(Schema->TryCreateConnection(MakeVarGet(TEXT("EQCompletedTex")), FindPinCI(Get, TEXT("TargetArray"), EGPD_Input)));
						check(Schema->TryCreateConnection(MakeVarGet(TEXT("EQQuestOrdinal")), FindPinCI(Get, TEXT("Index"), EGPD_Input)));
						SetVarPin(E2, TEXT("EQRowTex"), FindPinCI(Get, TEXT("Item"), EGPD_Output), nullptr);
					});
					UK2Node_CallFunction* Inc = MakeCall(Graph, UKismetMathLibrary::StaticClass()->FindFunctionByName(TEXT("Add_IntInt")));
					Schema->TryCreateConnection(MakeVarGet(TEXT("EQQuestOrdinal")), FindPinCI(Inc, TEXT("A"), EGPD_Input));
					Schema->TrySetDefaultValue(*FindPinCI(Inc, TEXT("B"), EGPD_Input), TEXT("1"));
					SetVarPin(E, TEXT("EQQuestOrdinal"), FindPinCI(Inc, TEXT("ReturnValue"), EGPD_Output), nullptr);
				});

				// The entry's eventIcon image.
				FindDesc(RExec, RowPin, TEXT("ImageClassArr"), TEXT("EQImgs"));
				EmitForEachVarArray(RExec, TEXT("EQImgs"), TEXT("EQIdxC"), [&](UEdGraphPin*& IExec, UEdGraphPin* IPin) {
					UEdGraphPin* NotImg = nullptr;
					UEdGraphPin* Img = EmitCastQ(IExec, IPin, UImage::StaticClass(), NotImg);
					EmitIf(IExec, NameEq(Img, TEXT("eventIcon")), [&](UEdGraphPin*& E) {
						UK2Node_VariableGet* GB = NewObject<UK2Node_VariableGet>(Graph);
						GB->VariableReference.SetFromField<FProperty>(EqBrushProp, false);
						Graph->AddNode(GB, false, false);
						GB->CreateNewGuid();
						GB->PostPlacedNewNode();
						GB->AllocateDefaultPins();
						Schema->TryCreateConnection(Img, FindPinCI(GB, UEdGraphSchema_K2::PN_Self.ToString(), EGPD_Input));
						UK2Node_CallFunction* CurTex = MakeCall(Graph, UWidgetBlueprintLibrary::StaticClass()->FindFunctionByName(TEXT("GetBrushResourceAsTexture2D")));
						Schema->TryCreateConnection(FindPinCI(GB, TEXT("Brush"), EGPD_Output), FindPinCI(CurTex, TEXT("Brush"), EGPD_Input));
						UK2Node_CallFunction* CurName = MakeCall(Graph, UKismetSystemLibrary::StaticClass()->FindFunctionByName(TEXT("GetObjectName")));
						Schema->TryCreateConnection(FindPinCI(CurTex, TEXT("ReturnValue"), EGPD_Output), FindPinCI(CurName, TEXT("Object"), EGPD_Input));
						UEdGraphPin* CurNamePin = FindPinCI(CurName, TEXT("ReturnValue"), EGPD_Output);
						// A Claw icon: the vanilla cat the game draws, or one of ours from an earlier pass.
						UEdGraphPin* IsClawIcon = OrB(HasSubPin(CurNamePin, TEXT("Whiskerwood_Cats_")), HasSubPin(CurNamePin, TEXT("T_Portrait_")));
						SetVarPin(E, TEXT("bEQClawIcon"), IsClawIcon, nullptr);
						// Non-quest entries with a Claw icon keep the old rule: the visiting Claw.
						UK2Node_CallFunction* NotQC = MakeCall(Graph, UKismetMathLibrary::StaticClass()->FindFunctionByName(TEXT("Not_PreBool")));
						Schema->TryCreateConnection(MakeVarGet(TEXT("bEQQuestComplete")), FindPinCI(NotQC, TEXT("A"), EGPD_Input));
						EmitIf(E, AndB(MakeVarGet(TEXT("bEQClawIcon")), FindPinCI(NotQC, TEXT("ReturnValue"), EGPD_Output)), [&](UEdGraphPin*& E2) {
							SetVarPin(E2, TEXT("EQRowTex"), MakeVarGet(TEXT("ActivePortraitTex")), nullptr);
						});
						// Apply only to Claw icons and only with a portrait to show (a non-Claw quest keeps its own icon).
						UK2Node_CallFunction* HasTex = MakeCall(Graph, UKismetSystemLibrary::StaticClass()->FindFunctionByName(TEXT("IsValid")));
						Schema->TryCreateConnection(MakeVarGet(TEXT("EQRowTex")), FindPinCI(HasTex, TEXT("Object"), EGPD_Input));
						EmitIf(E, AndB(MakeVarGet(TEXT("bEQClawIcon")), FindPinCI(HasTex, TEXT("ReturnValue"), EGPD_Output)), [&](UEdGraphPin*& E2) {
							UK2Node_CallFunction* SetTex = MakeCall(Graph, UImage::StaticClass()->FindFunctionByName(TEXT("SetBrushFromTexture")));
							Schema->TryCreateConnection(Img, FindPinCI(SetTex, UEdGraphSchema_K2::PN_Self.ToString(), EGPD_Input));
							Schema->TryCreateConnection(MakeVarGet(TEXT("EQRowTex")), FindPinCI(SetTex, TEXT("Texture"), EGPD_Input));
							Schema->TrySetDefaultValue(*FindPinCI(SetTex, TEXT("bMatchSize"), EGPD_Input), TEXT("false"));
							LinkExec(E2, SetTex);
							UK2Node_CallArrayFunction* AddImg = MakeArrayFn(TEXT("Array_Add"));
							check(Schema->TryCreateConnection(MakeVarGet(TEXT("PatchedImages")), FindPinCI(AddImg, TEXT("TargetArray"), EGPD_Input)));
							check(Schema->TryCreateConnection(MakeToSoft(Img), FindPinCI(AddImg, TEXT("NewItem"), EGPD_Input)));
							LinkExec(E2, AddImg);
							UK2Node_CallArrayFunction* AddTex = MakeArrayFn(TEXT("Array_Add"));
							check(Schema->TryCreateConnection(MakeVarGet(TEXT("PatchedImageTex")), FindPinCI(AddTex, TEXT("TargetArray"), EGPD_Input)));
							check(Schema->TryCreateConnection(MakeVarGet(TEXT("EQRowTex")), FindPinCI(AddTex, TEXT("NewItem"), EGPD_Input)));
							LinkExec(E2, AddTex);
						});
					});
					Join(IExec, NotImg);
				});
			});

			// Drop every strong reference this pass took.
			ClearArr(GoExec, TEXT("EQRows"));
			ClearArr(GoExec, TEXT("EQTexts"));
			ClearArr(GoExec, TEXT("EQImgs"));
			Join(GoExec, NoPanels);
			SetVarPin(GoExec, TEXT("EQTrackerPanel"), nullptr, TEXT(""));
			SetVarPin(GoExec, TEXT("EQEventPanel"), nullptr, TEXT(""));
			SetVarPin(GoExec, TEXT("EQRowTex"), nullptr, TEXT(""));
		}();

		// --- Wire ReassertClawPortraits: cheap per-frame pass over PatchedImages only ---
		{
			UEdGraphPin* RAExec = FindPinCI(ReassertPortraitsEvt, UEdGraphSchema_K2::PN_Then.ToString(), EGPD_Output);
			FProperty* BrushPropRA = UImage::StaticClass()->FindPropertyByName(TEXT("Brush"));
			check(BrushPropRA);
			EmitForEachVarArray(RAExec, TEXT("PatchedImages"), TEXT("ReassertIdx"), [&](UEdGraphPin*& RBodyExec, UEdGraphPin* RImgPin) {
				// PatchedImages holds soft references; from here on RImgPin is the resolved UImage.
				UEdGraphPin* PruneExec = nullptr;
				RImgPin = EmitResolveSoft(RBodyExec, RImgPin, UImage::StaticClass(), PruneExec);

				UK2Node_CallArrayFunction* GetWantTex = MakeArrayFn(TEXT("Array_Get"));
				check(Schema->TryCreateConnection(MakeVarGet(TEXT("PatchedImageTex")), FindPinCI(GetWantTex, TEXT("TargetArray"), EGPD_Input)));
				check(Schema->TryCreateConnection(MakeVarGet(TEXT("ReassertIdx")), FindPinCI(GetWantTex, TEXT("Index"), EGPD_Input)));
				UEdGraphPin* WantTexPin = FindPinCI(GetWantTex, TEXT("Item"), EGPD_Output);

				UK2Node_VariableGet* GetBrushRA = NewObject<UK2Node_VariableGet>(Graph);
				GetBrushRA->VariableReference.SetFromField<FProperty>(BrushPropRA, false);
				Graph->AddNode(GetBrushRA, false, false);
				GetBrushRA->CreateNewGuid();
				GetBrushRA->PostPlacedNewNode();
				GetBrushRA->AllocateDefaultPins();
				Schema->TryCreateConnection(RImgPin, FindPinCI(GetBrushRA, UEdGraphSchema_K2::PN_Self.ToString(), EGPD_Input));
				UK2Node_CallFunction* GetCurTex = MakeCall(Graph, UWidgetBlueprintLibrary::StaticClass()->FindFunctionByName(TEXT("GetBrushResourceAsTexture2D")));
				Schema->TryCreateConnection(FindPinCI(GetBrushRA, TEXT("Brush"), EGPD_Output), FindPinCI(GetCurTex, TEXT("Brush"), EGPD_Input));
				UK2Node_CallFunction* TexDiffRA = MakeCall(Graph, UKismetMathLibrary::StaticClass()->FindFunctionByName(TEXT("NotEqual_ObjectObject")));
				Schema->TryCreateConnection(FindPinCI(GetCurTex, TEXT("ReturnValue"), EGPD_Output), FindPinCI(TexDiffRA, TEXT("A"), EGPD_Input));
				Schema->TryCreateConnection(WantTexPin, FindPinCI(TexDiffRA, TEXT("B"), EGPD_Input));
				UK2Node_IfThenElse* DiffBr = MakeBranch();
				Schema->TryCreateConnection(FindPinCI(TexDiffRA, TEXT("ReturnValue"), EGPD_Output), DiffBr->GetConditionPin());
				RBodyExec->MakeLinkTo(DiffBr->GetExecPin());

				UEdGraphPin* DoSetExec = DiffBr->GetThenPin();
				UK2Node_CallFunction* SetImgTexRA = MakeCall(Graph, UImage::StaticClass()->FindFunctionByName(TEXT("SetBrushFromTexture")));
				Schema->TryCreateConnection(RImgPin, FindPinCI(SetImgTexRA, UEdGraphSchema_K2::PN_Self.ToString(), EGPD_Input));
				Schema->TryCreateConnection(WantTexPin, FindPinCI(SetImgTexRA, TEXT("Texture"), EGPD_Input));
				Schema->TrySetDefaultValue(*FindPinCI(SetImgTexRA, TEXT("bMatchSize"), EGPD_Input), TEXT("false"));
				LinkExec(DoSetExec, SetImgTexRA);

				// Image gone (garbage-collected): drop it from both parallel arrays and step the index back so the
				// loop's increment lands on the entry that slid into this slot.
				UK2Node_CallArrayFunction* RemImg = MakeArrayFn(TEXT("Array_Remove"));
				check(Schema->TryCreateConnection(MakeVarGet(TEXT("PatchedImages")), FindPinCI(RemImg, TEXT("TargetArray"), EGPD_Input)));
				Schema->TryCreateConnection(MakeVarGet(TEXT("ReassertIdx")), FindPinCI(RemImg, TEXT("IndexToRemove"), EGPD_Input));
				LinkExec(PruneExec, RemImg);
				UK2Node_CallArrayFunction* RemTex = MakeArrayFn(TEXT("Array_Remove"));
				check(Schema->TryCreateConnection(MakeVarGet(TEXT("PatchedImageTex")), FindPinCI(RemTex, TEXT("TargetArray"), EGPD_Input)));
				Schema->TryCreateConnection(MakeVarGet(TEXT("ReassertIdx")), FindPinCI(RemTex, TEXT("IndexToRemove"), EGPD_Input));
				LinkExec(PruneExec, RemTex);
				UK2Node_CallFunction* DecRA = MakeCall(Graph, UKismetMathLibrary::StaticClass()->FindFunctionByName(TEXT("Subtract_IntInt")));
				Schema->TryCreateConnection(MakeVarGet(TEXT("ReassertIdx")), FindPinCI(DecRA, TEXT("A"), EGPD_Input));
				Schema->TrySetDefaultValue(*FindPinCI(DecRA, TEXT("B"), EGPD_Input), TEXT("1"));
				UK2Node_VariableSet* SaveDecRA = MakeVarSet(TEXT("ReassertIdx"));
				Schema->TryCreateConnection(FindPinCI(DecRA, TEXT("ReturnValue"), EGPD_Output), FindPinCI(SaveDecRA, TEXT("ReassertIdx"), EGPD_Input));
				LinkExec(PruneExec, SaveDecRA);

				UK2Node_VariableSet* MergeRA = MakeMergeSink();
				UEdGraphPin* MergeRAIn = FindPinCI(MergeRA, UEdGraphSchema_K2::PN_Execute.ToString(), EGPD_Input);
				PruneExec->MakeLinkTo(MergeRAIn);
				DiffBr->GetElsePin()->MakeLinkTo(MergeRAIn);
				DoSetExec->MakeLinkTo(MergeRAIn);
				RBodyExec = FindPinCI(MergeRA, UEdGraphSchema_K2::PN_Then.ToString(), EGPD_Output);
			});
		}

		// --- Wire RestoreVanillaPortraits (1.6.3): the Tax Collector's visit starts, or his reward screen opens ---
		// Each kept tax screen image that still shows a Claw portrait (T_Portrait_*) gets its game texture back. Then the
		// kept list and the reassert cache are emptied: the next Claw's patch pass finds the game portraits again.
		{
			UEdGraphPin* VPExec = FindPinCI(RestorePortraitsEvt, UEdGraphSchema_K2::PN_Then.ToString(), EGPD_Output);
			FProperty* BrushPropVP = UImage::StaticClass()->FindPropertyByName(TEXT("Brush"));
			check(BrushPropVP);
			EmitForEachVarArray(VPExec, TEXT("PortraitOrigImgs"), TEXT("VanPortIdx"), [&](UEdGraphPin*& VBodyExec, UEdGraphPin* VSoftPin) {
				UEdGraphPin* GoneExec = nullptr;
				UEdGraphPin* VImgPin = EmitResolveSoft(VBodyExec, VSoftPin, UImage::StaticClass(), GoneExec);
				UK2Node_VariableGet* GetBrushVP = NewObject<UK2Node_VariableGet>(Graph);
				GetBrushVP->VariableReference.SetFromField<FProperty>(BrushPropVP, false);
				Graph->AddNode(GetBrushVP, false, false);
				GetBrushVP->CreateNewGuid();
				GetBrushVP->PostPlacedNewNode();
				GetBrushVP->AllocateDefaultPins();
				Schema->TryCreateConnection(VImgPin, FindPinCI(GetBrushVP, UEdGraphSchema_K2::PN_Self.ToString(), EGPD_Input));
				UK2Node_CallFunction* GetCurTexVP = MakeCall(Graph, UWidgetBlueprintLibrary::StaticClass()->FindFunctionByName(TEXT("GetBrushResourceAsTexture2D")));
				Schema->TryCreateConnection(FindPinCI(GetBrushVP, TEXT("Brush"), EGPD_Output), FindPinCI(GetCurTexVP, TEXT("Brush"), EGPD_Input));
				UK2Node_CallFunction* CurNameVP = MakeCall(Graph, UKismetSystemLibrary::StaticClass()->FindFunctionByName(TEXT("GetObjectName")));
				Schema->TryCreateConnection(FindPinCI(GetCurTexVP, TEXT("ReturnValue"), EGPD_Output), FindPinCI(CurNameVP, TEXT("Object"), EGPD_Input));
				UK2Node_CallFunction* IsClawTexVP = MakeCall(Graph, UKismetStringLibrary::StaticClass()->FindFunctionByName(TEXT("Contains")));
				Schema->TryCreateConnection(FindPinCI(CurNameVP, TEXT("ReturnValue"), EGPD_Output), FindPinCI(IsClawTexVP, TEXT("SearchIn"), EGPD_Input));
				Schema->TrySetDefaultValue(*FindPinCI(IsClawTexVP, TEXT("Substring"), EGPD_Input), TEXT("T_Portrait_"));
				UK2Node_CallArrayFunction* GetOrigVP = MakeArrayFn(TEXT("Array_Get"));
				check(Schema->TryCreateConnection(MakeVarGet(TEXT("PortraitOrigTex")), FindPinCI(GetOrigVP, TEXT("TargetArray"), EGPD_Input)));
				check(Schema->TryCreateConnection(MakeVarGet(TEXT("VanPortIdx")), FindPinCI(GetOrigVP, TEXT("Index"), EGPD_Input)));
				UEdGraphPin* OrigTexVP = FindPinCI(GetOrigVP, TEXT("Item"), EGPD_Output);
				UK2Node_CallFunction* OrigOkVP = MakeCall(Graph, UKismetSystemLibrary::StaticClass()->FindFunctionByName(TEXT("IsValid")));
				Schema->TryCreateConnection(OrigTexVP, FindPinCI(OrigOkVP, TEXT("Object"), EGPD_Input));
				UK2Node_CallFunction* DoVP = MakeCall(Graph, UKismetMathLibrary::StaticClass()->FindFunctionByName(TEXT("BooleanAND")));
				Schema->TryCreateConnection(FindPinCI(IsClawTexVP, TEXT("ReturnValue"), EGPD_Output), FindPinCI(DoVP, TEXT("A"), EGPD_Input));
				Schema->TryCreateConnection(FindPinCI(OrigOkVP, TEXT("ReturnValue"), EGPD_Output), FindPinCI(DoVP, TEXT("B"), EGPD_Input));
				UK2Node_IfThenElse* VPBr = MakeBranch();
				Schema->TryCreateConnection(FindPinCI(DoVP, TEXT("ReturnValue"), EGPD_Output), VPBr->GetConditionPin());
				VBodyExec->MakeLinkTo(VPBr->GetExecPin());
				UEdGraphPin* SetVPExec = VPBr->GetThenPin();
				UK2Node_CallFunction* SetTexVP = MakeCall(Graph, UImage::StaticClass()->FindFunctionByName(TEXT("SetBrushFromTexture")));
				Schema->TryCreateConnection(VImgPin, FindPinCI(SetTexVP, UEdGraphSchema_K2::PN_Self.ToString(), EGPD_Input));
				Schema->TryCreateConnection(OrigTexVP, FindPinCI(SetTexVP, TEXT("Texture"), EGPD_Input));
				Schema->TrySetDefaultValue(*FindPinCI(SetTexVP, TEXT("bMatchSize"), EGPD_Input), TEXT("false"));
				LinkExec(SetVPExec, SetTexVP);
				UK2Node_VariableSet* MergeVP = MakeMergeSink();
				UEdGraphPin* MergeVPIn = FindPinCI(MergeVP, UEdGraphSchema_K2::PN_Execute.ToString(), EGPD_Input);
				SetVPExec->MakeLinkTo(MergeVPIn);
				VPBr->GetElsePin()->MakeLinkTo(MergeVPIn);
				GoneExec->MakeLinkTo(MergeVPIn);
				VBodyExec = FindPinCI(MergeVP, UEdGraphSchema_K2::PN_Then.ToString(), EGPD_Output);
			});
			for (const TCHAR* Arr : { TEXT("PortraitOrigImgs"), TEXT("PortraitOrigTex"), TEXT("PatchedImages"), TEXT("PatchedImageTex") })
			{
				UK2Node_CallArrayFunction* ClrVP = MakeArrayFn(TEXT("Array_Clear"));
				check(Schema->TryCreateConnection(MakeVarGet(Arr), FindPinCI(ClrVP, TEXT("TargetArray"), EGPD_Input)));
				LinkExec(VPExec, ClrVP);
			}
		}

		// --- Wire ApplyHouse0, ApplyHouse1, ApplyHouse2 (sets DisplayedHouse, ship colors, writes tables, logs live ReadDataTableValue proof!) ---
		const FString HouseNames[3] = { TEXT("0 (Lady Persiana)"), TEXT("1 (Admiral Birman)"), TEXT("2 (Baron Maine)") };
		const FLinearColor HouseSailColors[3] = {
			FLinearColor(1.10f, 0.85f, 0.35f, 1.0f), // Persiana: Champagne-Gold Silk Sails
			FLinearColor(0.05f, 0.25f, 0.90f, 1.0f), // Birman:   Royal Admiralty Sapphire Sails
			FLinearColor(0.06f, 0.05f, 0.05f, 1.0f), // Tama:     Soot-Black Obsidian Sails
		};
		const FLinearColor HouseHullColors[3] = {
			FLinearColor(1.45f, 1.35f, 1.25f, 1.0f), // Persiana: Pale Alabaster-Cream Hull
			FLinearColor(0.28f, 0.48f, 0.92f, 1.0f), // Birman:   Dark Slate-Navy Hull
			FLinearColor(0.75f, 0.08f, 0.05f, 1.0f), // Tama:     Scorched Blood-Crimson Hull
		};
		for (int32 h = 0; h < 3; ++h)
		{
			UEdGraphPin* HExec = FindPinCI(HouseEvts[h], UEdGraphSchema_K2::PN_Then.ToString(), EGPD_Output);
			UEdGraphPin* SelfPin = nullptr;
			UEdGraphPin* ApiPin = nullptr;
			EmitGetModApi(Graph, ModApiClass, HExec, SelfPin, ApiPin);

			UK2Node_VariableSet* SetDisp = MakeVarSet(TEXT("DisplayedHouse"));
			Schema->TrySetDefaultValue(*FindPinCI(SetDisp, TEXT("DisplayedHouse"), EGPD_Input), FString::FromInt(h));
			LinkExec(HExec, SetDisp);

			// ActiveHouse follows the Claw actually applied. "Always <Claw>" modes never set it otherwise, so it stayed
			// at the save's value (0 on a new colony), and LastPaidHouse, copied from it at docking, departure and load,
			// put Lady Persiana's portrait on the reward screen. Cycle and Random already apply ActiveHouse, so for them
			// this changes nothing.
			UK2Node_VariableSet* SetActive = MakeVarSet(TEXT("ActiveHouse"));
			Schema->TrySetDefaultValue(*FindPinCI(SetActive, TEXT("ActiveHouse"), EGPD_Input), FString::FromInt(h));
			LinkExec(HExec, SetActive);

			UK2Node_VariableSet* SetSailC = MakeVarSet(TEXT("TargetSailColor"));
			Schema->TryCreateConnection(
				MakeColorNode(HouseSailColors[h].R, HouseSailColors[h].G, HouseSailColors[h].B, 1.0f),
				FindPinCI(SetSailC, TEXT("TargetSailColor"), EGPD_Input));
			LinkExec(HExec, SetSailC);

			UK2Node_VariableSet* SetHullC = MakeVarSet(TEXT("TargetHullColor"));
			Schema->TryCreateConnection(
				MakeColorNode(HouseHullColors[h].R, HouseHullColors[h].G, HouseHullColors[h].B, 1.0f),
				FindPinCI(SetHullC, TEXT("TargetHullColor"), EGPD_Input));
			LinkExec(HExec, SetHullC);

			EmitTsvCommands(Graph, Schema, ModApiClass, HExec, ApiPin, SelfPin, HouseRotateCmds[h]);
			// Gift choices: skipped during a rotation so rerolls on a late reward screen still offer the paid Claw's gifts.
			{
				UK2Node_IfThenElse* KeepBr = MakeBranch();
				Schema->TryCreateConnection(MakeVarGet(TEXT("bKeepPaidGiftChoices")), KeepBr->GetConditionPin());
				HExec->MakeLinkTo(KeepBr->GetExecPin());
				UEdGraphPin* WriteChoicesExec = KeepBr->GetElsePin();
				EmitTsvCommands(Graph, Schema, ModApiClass, WriteChoicesExec, ApiPin, SelfPin, GiftChoiceCmds[h]);
				{
					UK2Node_VariableSet* SetGch = MakeVarSet(TEXT("GiftChoicesHouse"));
					Schema->TrySetDefaultValue(*FindPinCI(SetGch, TEXT("GiftChoicesHouse"), EGPD_Input), FString::FromInt(h));
					LinkExec(WriteChoicesExec, SetGch);
					UK2Node_VariableSet* SetEarly = MakeVarSet(TEXT("bBirmanEarlyGifts"));
					Schema->TrySetDefaultValue(*FindPinCI(SetEarly, TEXT("bBirmanEarlyGifts"), EGPD_Input), TEXT("false"));
					LinkExec(WriteChoicesExec, SetEarly);
					// Birman: swap in the pre-cannon lists straight away if the colony has no bronze cannons yet.
					if (h == 1) EmitCallSelfEvt(WriteChoicesExec, TEXT("CheckBirmanGifts"));
				}
				UK2Node_VariableSet* MergeKeep = MakeMergeSink();
				UEdGraphPin* MergeKeepIn = FindPinCI(MergeKeep, UEdGraphSchema_K2::PN_Execute.ToString(), EGPD_Input);
				WriteChoicesExec->MakeLinkTo(MergeKeepIn);
				KeepBr->GetThenPin()->MakeLinkTo(MergeKeepIn);
				HExec = FindPinCI(MergeKeep, UEdGraphSchema_K2::PN_Then.ToString(), EGPD_Output);
			}
			EmitCallSelfEvt(HExec, TEXT("ReaddActiveLanguage"));

			UK2Node_CallFunction* SaveNode = MakeModApiCall(Graph, ModApiClass, TEXT("WriteModSaveData"), ApiPin, SelfPin);
			Schema->TrySetDefaultValue(*FindPinCI(SaveNode, TEXT("modId"), EGPD_Input), TEXT("RoyalClaws"));
			Schema->TrySetDefaultValue(*FindPinCI(SaveNode, TEXT("Key"), EGPD_Input), TEXT("ActiveHouse"));
			Schema->TrySetDefaultValue(*FindPinCI(SaveNode, TEXT("Value"), EGPD_Input), FString::FromInt(h));
			LinkExec(HExec, SaveNode);
			// 1.6.3: a Claw's visit ends the base game's tax collector's.
			{
				UK2Node_VariableSet* ClrColl = MakeVarSet(TEXT("bCollectorVisit"));
				Schema->TrySetDefaultValue(*FindPinCI(ClrColl, TEXT("bCollectorVisit"), EGPD_Input), TEXT("false"));
				LinkExec(HExec, ClrColl);
				UK2Node_CallFunction* SaveColl = MakeModApiCall(Graph, ModApiClass, TEXT("WriteModSaveData"), ApiPin, SelfPin);
				Schema->TrySetDefaultValue(*FindPinCI(SaveColl, TEXT("modId"), EGPD_Input), TEXT("RoyalClaws"));
				Schema->TrySetDefaultValue(*FindPinCI(SaveColl, TEXT("Key"), EGPD_Input), TEXT("CollectorVisit"));
				Schema->TrySetDefaultValue(*FindPinCI(SaveColl, TEXT("Value"), EGPD_Input), TEXT("0"));
				LinkExec(HExec, SaveColl);
			}

			EmitCallSelfEvt(HExec, TEXT("UpdateShipLivery"));
			EmitCallSelfEvt(HExec, TEXT("UpdateDockMedallion"));

			// Read back live giftPoolKey from TaxPaymentThresholds to prove mutation in modlog.txt!
			UK2Node_CallFunction* ReadBack = MakeModApiCall(Graph, ModApiClass, TEXT("ReadDataTableValue"), ApiPin, SelfPin);
			Schema->TrySetDefaultValue(*FindPinCI(ReadBack, TEXT("datatableName"), EGPD_Input), TEXT("ClawsGiftPools"));
			Schema->TrySetDefaultValue(*FindPinCI(ReadBack, TEXT("rowId"), EGPD_Input), TEXT("pool_basic"));
			Schema->TrySetDefaultValue(*FindPinCI(ReadBack, TEXT("ColumnName"), EGPD_Input), TEXT("previewResources"));
			LinkExec(HExec, ReadBack);

			EmitLogPin(Graph, Schema, ModApiClass, HExec, ApiPin, SelfPin,
				FString::Printf(TEXT("[RoyalClaws] Applied House %s | Verified pool_basic.previewResources="), *HouseNames[h]),
				FindPinCI(ReadBack, TEXT("ReturnValue"), EGPD_Output));

			// 0.2 s after this Claw's thresholds are written, apply its mural discount on top.
			UK2Node_CallFunction* DiscTimer = MakeCall(Graph, UKismetSystemLibrary::StaticClass()->FindFunctionByName(TEXT("K2_SetTimer")));
			Schema->TryCreateConnection(SelfPin, FindPinCI(DiscTimer, TEXT("Object"), EGPD_Input));
			Schema->TrySetDefaultValue(*FindPinCI(DiscTimer, TEXT("FunctionName"), EGPD_Input), TEXT("ApplyMuralDiscount"));
			Schema->TrySetDefaultValue(*FindPinCI(DiscTimer, TEXT("Time"), EGPD_Input), TEXT("0.2"));
			Schema->TrySetDefaultValue(*FindPinCI(DiscTimer, TEXT("bLooping"), EGPD_Input), TEXT("false"));
			LinkExec(HExec, DiscTimer);
		}

		// --- Wire CheckBirmanGifts (1.6.2) ---
		// While ClawsGiftPools holds Admiral Birman's gift choices, they follow the colony's bronze cannons
		// (ArcoSystems.HasUnlock("unlock.bronzecannons"), the island missions' gate): fish goods before, today's lists
		// after. Runs from ApplyHouse1 (docking, save load, mode change) and every OnTimerTick (1 s), so a reload, a
		// reroll (which reads the live table) and cannons unlocked mid-visit all see the right lists.
		// Built inside a lambda, which compiles as its own function, so Main stays under the compiler's size limit (C4883).
		[&]()
		{
			UEdGraphPin* GExec = FindPinCI(BirmanGiftEvt, UEdGraphSchema_K2::PN_Then.ToString(), EGPD_Output);
			UEdGraphPin* SelfPin = nullptr;
			UEdGraphPin* ApiPin = nullptr;
			EmitGetModApi(Graph, ModApiClass, GExec, SelfPin, ApiPin);
			UFunction* FnHasUnlockB = ArcoSystemsClass ? ArcoSystemsClass->FindFunctionByName(TEXT("HasUnlock")) : nullptr;
			if (FnHasUnlockB && !FnHasUnlockB->HasAnyFunctionFlags(FUNC_BlueprintCallable | FUNC_BlueprintPure)) FnHasUnlockB = nullptr;
			UE_LOG(LogRoyalClawsBuild, Display, TEXT("[Rewards] Birman pre-cannon gifts: HasUnlock=%d writes=%d -> %s"),
				FnHasUnlockB != nullptr, BirmanEarlyCmds.Num(), (FnHasUnlockB && BirmanEarlyCmds.Num()) ? TEXT("built") : TEXT("SKIPPED"));
			if (FnHasUnlockB && BirmanEarlyCmds.Num())
			{
				UK2Node_CallFunction* IsB = MakeCall(Graph, UKismetMathLibrary::StaticClass()->FindFunctionByName(TEXT("EqualEqual_IntInt")));
				Schema->TryCreateConnection(MakeVarGet(TEXT("GiftChoicesHouse")), FindPinCI(IsB, TEXT("A"), EGPD_Input));
				Schema->TrySetDefaultValue(*FindPinCI(IsB, TEXT("B"), EGPD_Input), TEXT("1"));
				UK2Node_IfThenElse* BrB = MakeBranch();
				Schema->TryCreateConnection(FindPinCI(IsB, TEXT("ReturnValue"), EGPD_Output), BrB->GetConditionPin());
				GExec->MakeLinkTo(BrB->GetExecPin());
				GExec = BrB->GetThenPin();
				// ArcoSystems, impure cast: nothing happens until the colony exists.
				UK2Node_CallFunction* GetSys = MakeCall(Graph, UGameplayStatics::StaticClass()->FindFunctionByName(TEXT("GetActorOfClass")));
				Schema->TryCreateConnection(SelfPin, FindPinCI(GetSys, TEXT("WorldContextObject"), EGPD_Input));
				FindPinCI(GetSys, TEXT("ActorClass"), EGPD_Input)->DefaultObject = ArcoSystemsClass;
				if (GetSys->FindPin(UEdGraphSchema_K2::PN_Execute)) LinkExec(GExec, GetSys);
				UK2Node_DynamicCast* CastSys = NewObject<UK2Node_DynamicCast>(Graph);
				CastSys->TargetType = ArcoSystemsClass;
				Graph->AddNode(CastSys, false, false);
				CastSys->CreateNewGuid();
				CastSys->PostPlacedNewNode();
				CastSys->SetPurity(false);
				CastSys->AllocateDefaultPins();
				Schema->TryCreateConnection(FindPinCI(GetSys, TEXT("ReturnValue"), EGPD_Output), FindPinCI(CastSys, UEdGraphSchema_K2::PN_ObjectToCast.ToString(), EGPD_Input));
				GExec->MakeLinkTo(FindPinCI(CastSys, UEdGraphSchema_K2::PN_Execute.ToString(), EGPD_Input));
				GExec = FindPinCI(CastSys, UEdGraphSchema_K2::PN_CastSucceeded.ToString(), EGPD_Output);
				UEdGraphPin* SysObj = nullptr;
				for (UEdGraphPin* P : CastSys->Pins) { if (P && P->Direction == EGPD_Output && P->PinType.PinCategory == UEdGraphSchema_K2::PC_Object) { SysObj = P; break; } }
				UK2Node_CallFunction* Has = MakeCall(Graph, FnHasUnlockB);
				if (UEdGraphPin* HSelf = Has->FindPin(UEdGraphSchema_K2::PN_Self, EGPD_Input)) Schema->TryCreateConnection(SysObj, HSelf);
				for (UEdGraphPin* P : Has->Pins)
				{
					if (!P || P->Direction != EGPD_Input) continue;
					if (P->PinType.PinCategory == UEdGraphSchema_K2::PC_Name)
					{
						UK2Node_CallFunction* ToName = MakeCall(Graph, UKismetStringLibrary::StaticClass()->FindFunctionByName(TEXT("Conv_StringToName")));
						Schema->TrySetDefaultValue(*FindPinCI(ToName, TEXT("InString"), EGPD_Input), TEXT("unlock.bronzecannons"));
						Schema->TryCreateConnection(FindPinCI(ToName, TEXT("ReturnValue"), EGPD_Output), P);
					}
					else if (P->PinType.PinCategory == UEdGraphSchema_K2::PC_String) Schema->TrySetDefaultValue(*P, TEXT("unlock.bronzecannons"));
				}
				if (Has->FindPin(UEdGraphSchema_K2::PN_Execute)) LinkExec(GExec, Has);
				UEdGraphPin* Cannons = nullptr;
				for (UEdGraphPin* P : Has->Pins) { if (P && P->Direction == EGPD_Output && P->PinType.PinCategory == UEdGraphSchema_K2::PC_Boolean) { Cannons = P; break; } }
				// Switch only when the lists in the table are the wrong ones: early written and cannons, or full and none.
				UK2Node_CallFunction* Wrong = MakeCall(Graph, UKismetMathLibrary::StaticClass()->FindFunctionByName(TEXT("EqualEqual_BoolBool")));
				Schema->TryCreateConnection(Cannons, FindPinCI(Wrong, TEXT("A"), EGPD_Input));
				Schema->TryCreateConnection(MakeVarGet(TEXT("bBirmanEarlyGifts")), FindPinCI(Wrong, TEXT("B"), EGPD_Input));
				UK2Node_IfThenElse* BrW = MakeBranch();
				Schema->TryCreateConnection(FindPinCI(Wrong, TEXT("ReturnValue"), EGPD_Output), BrW->GetConditionPin());
				GExec->MakeLinkTo(BrW->GetExecPin());
				UEdGraphPin* SwitchExec = BrW->GetThenPin();
				UK2Node_IfThenElse* BrC = MakeBranch();
				Schema->TryCreateConnection(Cannons, BrC->GetConditionPin());
				SwitchExec->MakeLinkTo(BrC->GetExecPin());
				UEdGraphPin* FullExec = BrC->GetThenPin();
				UEdGraphPin* EarlyExec = BrC->GetElsePin();
				// previewResources is a rotation write (the docked card), so it is swapped only while Birman is displayed.
				TArray<FTsvCommand> FullPreview, EarlyChoice, EarlyPreview;
				for (const FTsvCommand& Cmd : HouseRotateCmds[1])
					if (Cmd.TableOrLang == TEXT("ClawsGiftPools") && Cmd.Target.EndsWith(TEXT("|previewResources"))) FullPreview.Add(Cmd);
				for (const FTsvCommand& Cmd : BirmanEarlyCmds)
					(Cmd.Target.EndsWith(TEXT("|previewResources")) ? EarlyPreview : EarlyChoice).Add(Cmd);
				auto PreviewIfShown = [&](UEdGraphPin*& Exec, const TArray<FTsvCommand>& Cmds) {
					UK2Node_CallFunction* Shown = MakeCall(Graph, UKismetMathLibrary::StaticClass()->FindFunctionByName(TEXT("EqualEqual_IntInt")));
					Schema->TryCreateConnection(MakeVarGet(TEXT("DisplayedHouse")), FindPinCI(Shown, TEXT("A"), EGPD_Input));
					Schema->TrySetDefaultValue(*FindPinCI(Shown, TEXT("B"), EGPD_Input), TEXT("1"));
					UK2Node_IfThenElse* Br = MakeBranch();
					Schema->TryCreateConnection(FindPinCI(Shown, TEXT("ReturnValue"), EGPD_Output), Br->GetConditionPin());
					Exec->MakeLinkTo(Br->GetExecPin());
					UEdGraphPin* YesExec = Br->GetThenPin();
					EmitTsvCommands(Graph, Schema, ModApiClass, YesExec, ApiPin, SelfPin, Cmds);
					UK2Node_VariableSet* Merge = MakeMergeSink();
					UEdGraphPin* MergeIn = FindPinCI(Merge, UEdGraphSchema_K2::PN_Execute.ToString(), EGPD_Input);
					YesExec->MakeLinkTo(MergeIn);
					Br->GetElsePin()->MakeLinkTo(MergeIn);
					Exec = FindPinCI(Merge, UEdGraphSchema_K2::PN_Then.ToString(), EGPD_Output);
				};
				EmitTsvCommands(Graph, Schema, ModApiClass, FullExec, ApiPin, SelfPin, GiftChoiceCmds[1]);
				PreviewIfShown(FullExec, FullPreview);
				{
					UK2Node_VariableSet* S = MakeVarSet(TEXT("bBirmanEarlyGifts"));
					Schema->TrySetDefaultValue(*FindPinCI(S, TEXT("bBirmanEarlyGifts"), EGPD_Input), TEXT("false"));
					LinkExec(FullExec, S);
				}
				EmitLog(Graph, Schema, ModApiClass, FullExec, ApiPin, SelfPin, TEXT("[RoyalClaws] Birman gifts: bronze cannons unlocked, full lists"));
				EmitTsvCommands(Graph, Schema, ModApiClass, EarlyExec, ApiPin, SelfPin, EarlyChoice);
				PreviewIfShown(EarlyExec, EarlyPreview);
				{
					UK2Node_VariableSet* S = MakeVarSet(TEXT("bBirmanEarlyGifts"));
					Schema->TrySetDefaultValue(*FindPinCI(S, TEXT("bBirmanEarlyGifts"), EGPD_Input), TEXT("true"));
					LinkExec(EarlyExec, S);
				}
				EmitLog(Graph, Schema, ModApiClass, EarlyExec, ApiPin, SelfPin, TEXT("[RoyalClaws] Birman gifts: no bronze cannons yet, fish lists"));
			}
		}();

		// --- Wire ApplyTaxCollector (1.6.3): the base game's own tax collector visits ---
		// Writes back what BP_Startup kept (rcv.c.<i>, rcv.s.<lang>.<key>): gift lists, payment thresholds, goods values,
		// the pirate interval and gift scaling tunes, diplomacy costs and the dock, tax and reward text in every language.
		// The gift choices follow the same rule as a Claw's: kept for the paid visitor's reward screen during a rotation.
		// ActiveHouse and DisplayedHouse stay at Baron Maine, so nothing indexed by them goes out of range; what must not
		// run on his visit is gated on bCollectorVisit (IsTaxShipPresent stays false, so no Claw sees a docked ship).
		// Built inside a lambda, which compiles as its own function, so Main stays under the compiler's size limit (C4883).
		[&]()
		{
			UEdGraphPin* CExec = FindPinCI(CollectorEvt, UEdGraphSchema_K2::PN_Then.ToString(), EGPD_Output);
			UEdGraphPin* SelfPin = nullptr;
			UEdGraphPin* ApiPin = nullptr;
			EmitGetModApi(Graph, ModApiClass, CExec, SelfPin, ApiPin);
			auto SetBool = [&](UEdGraphPin*& E, const TCHAR* Var, const TCHAR* Val) {
				UK2Node_VariableSet* S = MakeVarSet(Var);
				Schema->TrySetDefaultValue(*FindPinCI(S, Var, EGPD_Input), Val);
				LinkExec(E, S);
			};
			auto ReadKept = [&](UEdGraphPin*& E, const FString& Key) -> UEdGraphPin* {
				UK2Node_CallFunction* R = MakeModApiCall(Graph, ModApiClass, TEXT("ReadDataTableValue"), ApiPin, SelfPin);
				Schema->TrySetDefaultValue(*FindPinCI(R, TEXT("datatableName"), EGPD_Input), TEXT("Loc_En"));
				Schema->TrySetDefaultValue(*FindPinCI(R, TEXT("rowId"), EGPD_Input), Key);
				Schema->TrySetDefaultValue(*FindPinCI(R, TEXT("ColumnName"), EGPD_Input), TEXT("Value"));
				LinkExec(E, R);
				return FindPinCI(R, TEXT("ReturnValue"), EGPD_Output);
			};
			auto RestoreCells = [&](UEdGraphPin*& E, bool bChoice) {
				for (int32 i = 0; i < VanillaCells.Num(); ++i)
				{
					const FRcVanillaCell& C = VanillaCells[i];
					if (C.bGiftChoice != bChoice) continue;
					UEdGraphPin* V = ReadKept(E, FString::Printf(TEXT("rcv.c.%d"), i));
					UK2Node_CallFunction* W = MakeModApiCall(Graph, ModApiClass, TEXT("WriteDataTableValue"), ApiPin, SelfPin);
					Schema->TrySetDefaultValue(*FindPinCI(W, TEXT("datatableName"), EGPD_Input), C.Table);
					Schema->TrySetDefaultValue(*FindPinCI(W, TEXT("rowId"), EGPD_Input), C.Row);
					Schema->TrySetDefaultValue(*FindPinCI(W, TEXT("ColumnName"), EGPD_Input), C.Col);
					Schema->TryCreateConnection(V, FindPinCI(W, TEXT("valueStringified"), EGPD_Input));
					LinkExec(E, W);
				}
			};
			SetBool(CExec, TEXT("bCollectorVisit"), TEXT("true"));
			// Nothing to write back if the startup read never happened (or its rows were lost): the Claw's values stay,
			// never blanks. The visit itself still counts (no Claw features); a log line says so.
			UEdGraphPin* NoKeptExec = nullptr;
			{
				UEdGraphPin* Kept = ReadKept(CExec, TEXT("rcv.done"));
				UK2Node_CallFunction* IsKept = MakeCall(Graph, UKismetStringLibrary::StaticClass()->FindFunctionByName(TEXT("EqualEqual_StrStr")));
				Schema->TryCreateConnection(Kept, FindPinCI(IsKept, TEXT("A"), EGPD_Input));
				Schema->TrySetDefaultValue(*FindPinCI(IsKept, TEXT("B"), EGPD_Input), TEXT("1"));
				UK2Node_IfThenElse* KeptBr = MakeBranch();
				Schema->TryCreateConnection(FindPinCI(IsKept, TEXT("ReturnValue"), EGPD_Output), KeptBr->GetConditionPin());
				CExec->MakeLinkTo(KeptBr->GetExecPin());
				NoKeptExec = KeptBr->GetElsePin();
				EmitLog(Graph, Schema, ModApiClass, NoKeptExec, ApiPin, SelfPin,
					TEXT("[RoyalClaws] Tax Collector: the base game's values were not kept at startup, so the last Claw's values stay"));
				CExec = KeptBr->GetThenPin();
			}
			RestoreCells(CExec, false);
			{
				UK2Node_IfThenElse* KeepBr = MakeBranch();
				Schema->TryCreateConnection(MakeVarGet(TEXT("bKeepPaidGiftChoices")), KeepBr->GetConditionPin());
				CExec->MakeLinkTo(KeepBr->GetExecPin());
				UEdGraphPin* WriteChoicesExec = KeepBr->GetElsePin();
				RestoreCells(WriteChoicesExec, true);
				{
					UK2Node_VariableSet* SetGch = MakeVarSet(TEXT("GiftChoicesHouse"));
					Schema->TrySetDefaultValue(*FindPinCI(SetGch, TEXT("GiftChoicesHouse"), EGPD_Input), TEXT("-1"));
					LinkExec(WriteChoicesExec, SetGch);
				}
				SetBool(WriteChoicesExec, TEXT("bBirmanEarlyGifts"), TEXT("false"));
				UK2Node_VariableSet* MergeKeep = MakeMergeSink();
				UEdGraphPin* MergeKeepIn = FindPinCI(MergeKeep, UEdGraphSchema_K2::PN_Execute.ToString(), EGPD_Input);
				WriteChoicesExec->MakeLinkTo(MergeKeepIn);
				KeepBr->GetThenPin()->MakeLinkTo(MergeKeepIn);
				CExec = FindPinCI(MergeKeep, UEdGraphSchema_K2::PN_Then.ToString(), EGPD_Output);
			}
			// Text: each language's own words, or the English ones where the game's table for it had no such key.
			// Only when the English words were kept (a read that came back empty would blank the text): else a log line.
			TMap<FString, UEdGraphPin*> English;
			for (const FString& Key : VanillaStrKeys) English.Add(Key, ReadKept(CExec, FString::Printf(TEXT("rcv.s.en.%s"), *Key)));
			UEdGraphPin* AfterStrExec = nullptr;
			if (VanillaStrKeys.Num() > 0)
			{
				UK2Node_CallFunction* EnLen = MakeCall(Graph, UKismetStringLibrary::StaticClass()->FindFunctionByName(TEXT("Len")));
				Schema->TryCreateConnection(English[VanillaStrKeys[0]], FindPinCI(EnLen, TEXT("S"), EGPD_Input));
				UK2Node_CallFunction* EnHas = MakeCall(Graph, UKismetMathLibrary::StaticClass()->FindFunctionByName(TEXT("Greater_IntInt")));
				Schema->TryCreateConnection(FindPinCI(EnLen, TEXT("ReturnValue"), EGPD_Output), FindPinCI(EnHas, TEXT("A"), EGPD_Input));
				Schema->TrySetDefaultValue(*FindPinCI(EnHas, TEXT("B"), EGPD_Input), TEXT("0"));
				UK2Node_IfThenElse* EnBr = MakeBranch();
				Schema->TryCreateConnection(FindPinCI(EnHas, TEXT("ReturnValue"), EGPD_Output), EnBr->GetConditionPin());
				CExec->MakeLinkTo(EnBr->GetExecPin());
				AfterStrExec = EnBr->GetElsePin();
				EmitLog(Graph, Schema, ModApiClass, AfterStrExec, ApiPin, SelfPin,
					TEXT("[RoyalClaws] Tax Collector: the game's own text was not kept at startup, so the Claw's text stays"));
				CExec = EnBr->GetThenPin();
			}
			for (const FString& Lang : VanillaLangs)
			{
				TArray<UEdGraphPin*> Vals;
				for (const FString& Key : VanillaStrKeys)
				{
					if (Lang == TEXT("en")) { Vals.Add(English[Key]); continue; }
					UEdGraphPin* Own = ReadKept(CExec, FString::Printf(TEXT("rcv.s.%s.%s"), *Lang, *Key));
					UK2Node_CallFunction* Len = MakeCall(Graph, UKismetStringLibrary::StaticClass()->FindFunctionByName(TEXT("Len")));
					Schema->TryCreateConnection(Own, FindPinCI(Len, TEXT("S"), EGPD_Input));
					UK2Node_CallFunction* Has = MakeCall(Graph, UKismetMathLibrary::StaticClass()->FindFunctionByName(TEXT("Greater_IntInt")));
					Schema->TryCreateConnection(FindPinCI(Len, TEXT("ReturnValue"), EGPD_Output), FindPinCI(Has, TEXT("A"), EGPD_Input));
					Schema->TrySetDefaultValue(*FindPinCI(Has, TEXT("B"), EGPD_Input), TEXT("0"));
					UK2Node_CallFunction* Sel = MakeCall(Graph, UKismetMathLibrary::StaticClass()->FindFunctionByName(TEXT("SelectString")));
					Schema->TryCreateConnection(Own, FindPinCI(Sel, TEXT("A"), EGPD_Input));
					Schema->TryCreateConnection(English[Key], FindPinCI(Sel, TEXT("B"), EGPD_Input));
					Schema->TryCreateConnection(FindPinCI(Has, TEXT("ReturnValue"), EGPD_Output), FindPinCI(Sel, TEXT("bPickA"), EGPD_Input));
					Vals.Add(FindPinCI(Sel, TEXT("ReturnValue"), EGPD_Output));
				}
				TArray<FString> LangIds;
				if (Lang == TEXT("en")) LangIds = { TEXT("dev"), TEXT("en") };
				else LangIds = { Lang };
				for (const FString& LangId : LangIds)
				{
					UK2Node_CallFunction* AddStr = MakeModApiCall(Graph, ModApiClass, TEXT("AddNewStrings"), ApiPin, SelfPin);
					Schema->TrySetDefaultValue(*FindPinCI(AddStr, TEXT("langId"), EGPD_Input), LangId);
					TArray<UEdGraphPin*> KeyPins, ValPins;
					MakeStringMapInto(Graph, Schema, FindPinCI(AddStr, TEXT("idStringPairs"), EGPD_Input), VanillaStrKeys.Num(), KeyPins, ValPins);
					for (int32 k = 0; k < VanillaStrKeys.Num(); ++k)
					{
						Schema->TrySetDefaultValue(*KeyPins[k], VanillaStrKeys[k]);
						Schema->TryCreateConnection(Vals[k], ValPins[k]);
					}
					LinkExec(CExec, AddStr);
				}
			}
			{
				UK2Node_VariableSet* MergeKeptV = MakeMergeSink();
				UEdGraphPin* MergeKeptIn = FindPinCI(MergeKeptV, UEdGraphSchema_K2::PN_Execute.ToString(), EGPD_Input);
				CExec->MakeLinkTo(MergeKeptIn);
				NoKeptExec->MakeLinkTo(MergeKeptIn);
				if (AfterStrExec) AfterStrExec->MakeLinkTo(MergeKeptIn);
				CExec = FindPinCI(MergeKeptV, UEdGraphSchema_K2::PN_Then.ToString(), EGPD_Output);
				AfterStrExec = nullptr;
			}
			if (AfterStrExec)
			{
				UK2Node_VariableSet* MergeStr = MakeMergeSink();
				UEdGraphPin* MergeStrIn = FindPinCI(MergeStr, UEdGraphSchema_K2::PN_Execute.ToString(), EGPD_Input);
				CExec->MakeLinkTo(MergeStrIn);
				AfterStrExec->MakeLinkTo(MergeStrIn);
				CExec = FindPinCI(MergeStr, UEdGraphSchema_K2::PN_Then.ToString(), EGPD_Output);
			}
			EmitCallSelfEvt(CExec, TEXT("ReaddActiveLanguage"));
			// The goods values are the game's again: the next Claw's Regard pass writes its own afresh.
			{
				UK2Node_VariableSet* ClrOv = MakeVarSet(TEXT("RcOvKey"));
				Schema->TrySetDefaultValue(*FindPinCI(ClrOv, TEXT("RcOvKey"), EGPD_Input), TEXT("-1"));
				LinkExec(CExec, ClrOv);
			}
			UK2Node_CallFunction* SaveColl = MakeModApiCall(Graph, ModApiClass, TEXT("WriteModSaveData"), ApiPin, SelfPin);
			Schema->TrySetDefaultValue(*FindPinCI(SaveColl, TEXT("modId"), EGPD_Input), TEXT("RoyalClaws"));
			Schema->TrySetDefaultValue(*FindPinCI(SaveColl, TEXT("Key"), EGPD_Input), TEXT("CollectorVisit"));
			Schema->TrySetDefaultValue(*FindPinCI(SaveColl, TEXT("Value"), EGPD_Input), TEXT("1"));
			LinkExec(CExec, SaveColl);
			EmitCallSelfEvt(CExec, TEXT("HideEnvoyCard"));
			EmitCallSelfEvt(CExec, TEXT("RestoreShipLivery"));
			// 1.7: hand the portraits back to the game now, not on the next 1s timer tick. The timer picks up
			// bCollectorVisit one tick late (its portrait step runs before the mode watcher), and it stops while the game
			// is paused, while ReceiveTick's patch pass does not: switching to the base game mid-visit and pausing kept
			// the Claw's face on his dock marker (Aden's 21:48 screenshot). Same rule as the timer's: not while a reward
			// screen is open (that one keeps the paid visitor's face), and only if the game's portraits are not back yet.
			{
				UK2Node_CallFunction* NoRew = MakeCall(Graph, UKismetMathLibrary::StaticClass()->FindFunctionByName(TEXT("Not_PreBool")));
				Schema->TryCreateConnection(MakeVarGet(TEXT("bRewardScreenOpen")), FindPinCI(NoRew, TEXT("A"), EGPD_Input));
				UK2Node_CallFunction* NotYet = MakeCall(Graph, UKismetMathLibrary::StaticClass()->FindFunctionByName(TEXT("Not_PreBool")));
				Schema->TryCreateConnection(MakeVarGet(TEXT("bVanillaPortraits")), FindPinCI(NotYet, TEXT("A"), EGPD_Input));
				UK2Node_CallFunction* Both = MakeCall(Graph, UKismetMathLibrary::StaticClass()->FindFunctionByName(TEXT("BooleanAND")));
				Schema->TryCreateConnection(FindPinCI(NoRew, TEXT("ReturnValue"), EGPD_Output), FindPinCI(Both, TEXT("A"), EGPD_Input));
				Schema->TryCreateConnection(FindPinCI(NotYet, TEXT("ReturnValue"), EGPD_Output), FindPinCI(Both, TEXT("B"), EGPD_Input));
				UK2Node_IfThenElse* VanBr = MakeBranch();
				Schema->TryCreateConnection(FindPinCI(Both, TEXT("ReturnValue"), EGPD_Output), VanBr->GetConditionPin());
				CExec->MakeLinkTo(VanBr->GetExecPin());
				UEdGraphPin* VanExec = VanBr->GetThenPin();
				UK2Node_VariableSet* SetVan = MakeVarSet(TEXT("bVanillaPortraits"));
				Schema->TrySetDefaultValue(*FindPinCI(SetVan, TEXT("bVanillaPortraits"), EGPD_Input), TEXT("true"));
				LinkExec(VanExec, SetVan);
				EmitCallSelfEvt(VanExec, TEXT("RestoreVanillaPortraits"));
				UK2Node_VariableSet* MergeVan = MakeMergeSink();
				UEdGraphPin* MergeVanIn = FindPinCI(MergeVan, UEdGraphSchema_K2::PN_Execute.ToString(), EGPD_Input);
				VanExec->MakeLinkTo(MergeVanIn);
				VanBr->GetElsePin()->MakeLinkTo(MergeVanIn);
				CExec = FindPinCI(MergeVan, UEdGraphSchema_K2::PN_Then.ToString(), EGPD_Output);
			}
			UK2Node_CallFunction* ReadBack = MakeModApiCall(Graph, ModApiClass, TEXT("ReadDataTableValue"), ApiPin, SelfPin);
			Schema->TrySetDefaultValue(*FindPinCI(ReadBack, TEXT("datatableName"), EGPD_Input), TEXT("ClawsGiftPools"));
			Schema->TrySetDefaultValue(*FindPinCI(ReadBack, TEXT("rowId"), EGPD_Input), TEXT("pool_basic"));
			Schema->TrySetDefaultValue(*FindPinCI(ReadBack, TEXT("ColumnName"), EGPD_Input), TEXT("previewResources"));
			LinkExec(CExec, ReadBack);
			EmitLogPin(Graph, Schema, ModApiClass, CExec, ApiPin, SelfPin,
				TEXT("[RoyalClaws] Applied the base game's tax collector | Verified pool_basic.previewResources="),
				FindPinCI(ReadBack, TEXT("ReturnValue"), EGPD_Output));
			UE_LOG(LogRoyalClawsBuild, Display, TEXT("[Collector] ApplyTaxCollector built: %d cells, %d strings x %d languages"),
				VanillaCells.Num(), VanillaStrKeys.Num(), VanillaLangs.Num());
		}();

		// --- Wire DispatchActiveHouse ---
		{
			UEdGraphPin* DExec = FindPinCI(DispatchEvt, UEdGraphSchema_K2::PN_Then.ToString(), EGPD_Output);
			UEdGraphPin* SelfPin = nullptr;
			UEdGraphPin* ApiPin = nullptr;
			EmitGetModApi(Graph, ModApiClass, DExec, SelfPin, ApiPin);

			UK2Node_CallFunction* ReadOpt = MakeModApiCall(Graph, ModApiClass, TEXT("ReadModOptionValue"), ApiPin, SelfPin);
			Schema->TrySetDefaultValue(*FindPinCI(ReadOpt, TEXT("optionId"), EGPD_Input), TEXT("RoyalClaws-Mode"));
			Schema->TrySetDefaultValue(*FindPinCI(ReadOpt, TEXT("fallbackValue"), EGPD_Input), TEXT("Cycle (Persiana -> Birman -> Maine)"));
			LinkExec(DExec, ReadOpt);
			UEdGraphPin* OptValPin = FindPinCI(ReadOpt, TEXT("ReturnValue"), EGPD_Output);

			// 1.6.3: in the collector cycle while it is his visit, or always in "Always Base Game", apply him instead of a
			// Claw. In any other mode a leftover visit flag is dropped by the Claw that ApplyHouseN applies.
			{
				UK2Node_CallFunction* IsColl = MakeCall(Graph, UKismetStringLibrary::StaticClass()->FindFunctionByName(TEXT("EqualEqual_StrStr")));
				Schema->TryCreateConnection(OptValPin, FindPinCI(IsColl, TEXT("A"), EGPD_Input));
				Schema->TrySetDefaultValue(*FindPinCI(IsColl, TEXT("B"), EGPD_Input), RcModeCollector);
				UK2Node_CallFunction* Both = MakeCall(Graph, UKismetMathLibrary::StaticClass()->FindFunctionByName(TEXT("BooleanAND")));
				Schema->TryCreateConnection(FindPinCI(IsColl, TEXT("ReturnValue"), EGPD_Output), FindPinCI(Both, TEXT("A"), EGPD_Input));
				Schema->TryCreateConnection(MakeVarGet(TEXT("bCollectorVisit")), FindPinCI(Both, TEXT("B"), EGPD_Input));
				UK2Node_CallFunction* IsAlwaysBase = MakeCall(Graph, UKismetStringLibrary::StaticClass()->FindFunctionByName(TEXT("EqualEqual_StrStr")));
				Schema->TryCreateConnection(OptValPin, FindPinCI(IsAlwaysBase, TEXT("A"), EGPD_Input));
				Schema->TrySetDefaultValue(*FindPinCI(IsAlwaysBase, TEXT("B"), EGPD_Input), RcModeAlwaysBase);
				UK2Node_CallFunction* AnyBase = MakeCall(Graph, UKismetMathLibrary::StaticClass()->FindFunctionByName(TEXT("BooleanOR")));
				Schema->TryCreateConnection(FindPinCI(Both, TEXT("ReturnValue"), EGPD_Output), FindPinCI(AnyBase, TEXT("A"), EGPD_Input));
				Schema->TryCreateConnection(FindPinCI(IsAlwaysBase, TEXT("ReturnValue"), EGPD_Output), FindPinCI(AnyBase, TEXT("B"), EGPD_Input));
				UK2Node_IfThenElse* CollBr = MakeBranch();
				Schema->TryCreateConnection(FindPinCI(AnyBase, TEXT("ReturnValue"), EGPD_Output), CollBr->GetConditionPin());
				DExec->MakeLinkTo(CollBr->GetExecPin());
				UEdGraphPin* CollExec = CollBr->GetThenPin();
				EmitCallSelfEvt(CollExec, TEXT("ApplyTaxCollector"));
				DExec = CollBr->GetElsePin();
			}

			auto EmitOptCheck = [&](const FString& TargetStr, const FName& TargetHouseEvt, UEdGraphPin*& OutFalseExec) {
				UK2Node_CallFunction* Eq = MakeCall(Graph, UKismetStringLibrary::StaticClass()->FindFunctionByName(TEXT("EqualEqual_StrStr")));
				Schema->TryCreateConnection(OptValPin, FindPinCI(Eq, TEXT("A"), EGPD_Input));
				Schema->TrySetDefaultValue(*FindPinCI(Eq, TEXT("B"), EGPD_Input), TargetStr);

				UK2Node_IfThenElse* Br = MakeBranch();
				Schema->TryCreateConnection(FindPinCI(Eq, TEXT("ReturnValue"), EGPD_Output), Br->GetConditionPin());
				DExec->MakeLinkTo(Br->GetExecPin());

				UEdGraphPin* TrueExec = Br->GetThenPin();
				EmitCallSelfEvt(TrueExec, TargetHouseEvt);
				OutFalseExec = Br->GetElsePin();
			};

			UEdGraphPin* NextFalse = nullptr;
			EmitOptCheck(TEXT("Always Lady Persiana"), HouseEvtNames[0], NextFalse);
			DExec = NextFalse;
			EmitOptCheck(TEXT("Always Admiral Birman"), HouseEvtNames[1], NextFalse);
			DExec = NextFalse;
			EmitOptCheck(TEXT("Always Baron Maine"), HouseEvtNames[2], NextFalse);
			DExec = NextFalse;

			UK2Node_CallFunction* Eq0 = MakeCall(Graph, UKismetMathLibrary::StaticClass()->FindFunctionByName(TEXT("EqualEqual_IntInt")));
			Schema->TryCreateConnection(MakeVarGet(TEXT("ActiveHouse")), FindPinCI(Eq0, TEXT("A"), EGPD_Input));
			Schema->TrySetDefaultValue(*FindPinCI(Eq0, TEXT("B"), EGPD_Input), TEXT("0"));
			UK2Node_IfThenElse* Br0 = MakeBranch();
			Schema->TryCreateConnection(FindPinCI(Eq0, TEXT("ReturnValue"), EGPD_Output), Br0->GetConditionPin());
			DExec->MakeLinkTo(Br0->GetExecPin());
			UEdGraphPin* T0 = Br0->GetThenPin();
			EmitCallSelfEvt(T0, HouseEvtNames[0]);

			UK2Node_CallFunction* Eq1 = MakeCall(Graph, UKismetMathLibrary::StaticClass()->FindFunctionByName(TEXT("EqualEqual_IntInt")));
			Schema->TryCreateConnection(MakeVarGet(TEXT("ActiveHouse")), FindPinCI(Eq1, TEXT("A"), EGPD_Input));
			Schema->TrySetDefaultValue(*FindPinCI(Eq1, TEXT("B"), EGPD_Input), TEXT("1"));
			UK2Node_IfThenElse* Br1 = MakeBranch();
			Schema->TryCreateConnection(FindPinCI(Eq1, TEXT("ReturnValue"), EGPD_Output), Br1->GetConditionPin());
			Br0->GetElsePin()->MakeLinkTo(Br1->GetExecPin());
			UEdGraphPin* T1 = Br1->GetThenPin();
			EmitCallSelfEvt(T1, HouseEvtNames[1]);
			UEdGraphPin* T2 = Br1->GetElsePin();
			EmitCallSelfEvt(T2, HouseEvtNames[2]);
		}

		// --- Wire BeginPlay: register tables, patch LoadingScreen, bind onLoadingFinished -> OnSaveLoaded ---
		{
			UEdGraphPin* SelfPin = nullptr;
			UEdGraphPin* ApiPin = nullptr;
			EmitGetModApi(Graph, ModApiClass, BeginThen, SelfPin, ApiPin);

			EmitRegisterAllFourTables(Graph, Schema, ModApiClass, BeginThen, ApiPin, SelfPin);

			// Re-seed the fixed Claw quest rows before UQuestTracker::RecordLoad rebuilds saved quests from them
			// (BP_Startup already wrote them; this keeps them right even if a vanilla path touched Quests_Lookup).
			EmitTsvCommands(Graph, Schema, ModApiClass, BeginThen, ApiPin, SelfPin, QuestSlotCmds);

			UK2Node_CallFunction* SetTickPaused = MakeCall(Graph, AActor::StaticClass()->FindFunctionByName(TEXT("SetTickableWhenPaused")));
			Schema->TryCreateConnection(SelfPin, FindPinCI(SetTickPaused, UEdGraphSchema_K2::PN_Self.ToString(), EGPD_Input));
			Schema->TrySetDefaultValue(*FindPinCI(SetTickPaused, TEXT("bTickableWhenPaused"), EGPD_Input), TEXT("true"));
			LinkExec(BeginThen, SetTickPaused);

			FMulticastDelegateProperty* LoadFinProp = FindFProperty<FMulticastDelegateProperty>(ModApiClass, TEXT("onLoadingFinished"));
			check(LoadFinProp);
			UK2Node_AddDelegate* AddDel = NewObject<UK2Node_AddDelegate>(Graph);
			AddDel->SetFromProperty(LoadFinProp, false, ModApiClass);
			Graph->AddNode(AddDel, false, false);
			AddDel->CreateNewGuid();
			AddDel->PostPlacedNewNode();
			AddDel->AllocateDefaultPins();
			Schema->TryCreateConnection(ApiPin, FindPinCI(AddDel, UEdGraphSchema_K2::PN_Self.ToString(), EGPD_Input));
			LinkExec(BeginThen, AddDel);

			UK2Node_CreateDelegate* CreateDel = NewObject<UK2Node_CreateDelegate>(Graph);
			Graph->AddNode(CreateDel, false, false);
			CreateDel->CreateNewGuid();
			CreateDel->PostPlacedNewNode();
			CreateDel->AllocateDefaultPins();
			Schema->TryCreateConnection(SelfPin, CreateDel->GetObjectInPin());
			Schema->TryCreateConnection(CreateDel->GetDelegateOutPin(), AddDel->GetDelegatePin());
			CreateDel->SetFunction(TEXT("OnSaveLoaded"));
			CreateDel->HandleAnyChange(true);

			// A new colony may never fire onLoadingFinished (Discord report, 2026-12-08: only Lady Persiana on new
			// colonies, whatever the mode). Without OnSaveLoaded nothing else starts: no mode check, no rotation, no
			// timer, so BP_Startup's House 0 stays. A saved game fires the signal inside the same load call as this
			// BeginPlay, so a one-shot fallback 5 s later only acts when the signal never came.
			UK2Node_CallFunction* FallbackTimer = MakeCall(Graph, UKismetSystemLibrary::StaticClass()->FindFunctionByName(TEXT("K2_SetTimer")));
			Schema->TryCreateConnection(SelfPin, FindPinCI(FallbackTimer, TEXT("Object"), EGPD_Input));
			Schema->TrySetDefaultValue(*FindPinCI(FallbackTimer, TEXT("FunctionName"), EGPD_Input), TEXT("SaveLoadFallback"));
			Schema->TrySetDefaultValue(*FindPinCI(FallbackTimer, TEXT("Time"), EGPD_Input), TEXT("5.0"));
			Schema->TrySetDefaultValue(*FindPinCI(FallbackTimer, TEXT("bLooping"), EGPD_Input), TEXT("false"));
			LinkExec(BeginThen, FallbackTimer);

			// RegardLoop every 5 s (it runs ApplyMuralDiscount). PatchTitheCards runs from ReceiveTick, which keeps running while the game is paused.
			{
				UEdGraphPin* RExec = FindPinCI(RegardLoopEvt, UEdGraphSchema_K2::PN_Then.ToString(), EGPD_Output);
				UK2Node_CallFunction* Soon = MakeCall(Graph, UKismetSystemLibrary::StaticClass()->FindFunctionByName(TEXT("K2_SetTimer")));
				Schema->TryCreateConnection(SelfPin, FindPinCI(Soon, TEXT("Object"), EGPD_Input));
				Schema->TrySetDefaultValue(*FindPinCI(Soon, TEXT("FunctionName"), EGPD_Input), TEXT("ApplyMuralDiscount"));
				Schema->TrySetDefaultValue(*FindPinCI(Soon, TEXT("Time"), EGPD_Input), TEXT("0.05"));
				Schema->TrySetDefaultValue(*FindPinCI(Soon, TEXT("bLooping"), EGPD_Input), TEXT("false"));
				LinkExec(RExec, Soon);
			}
			for (const TPair<const TCHAR*, const TCHAR*>& T : { TPair<const TCHAR*, const TCHAR*>(TEXT("RegardLoop"), TEXT("5.0")) })
			{
				UK2Node_CallFunction* LoopTimer = MakeCall(Graph, UKismetSystemLibrary::StaticClass()->FindFunctionByName(TEXT("K2_SetTimer")));
				Schema->TryCreateConnection(SelfPin, FindPinCI(LoopTimer, TEXT("Object"), EGPD_Input));
				Schema->TrySetDefaultValue(*FindPinCI(LoopTimer, TEXT("FunctionName"), EGPD_Input), T.Key);
				Schema->TrySetDefaultValue(*FindPinCI(LoopTimer, TEXT("Time"), EGPD_Input), T.Value);
				Schema->TrySetDefaultValue(*FindPinCI(LoopTimer, TEXT("bLooping"), EGPD_Input), TEXT("true"));
				LinkExec(BeginThen, LoopTimer);
			}
		}

		// --- Wire SaveLoadFallback: if OnSaveLoaded has not run yet, log it and run it now (bSaveLoaded guards both) ---
		{
			UEdGraphPin* FExec = FindPinCI(SaveLoadFallbackEvt, UEdGraphSchema_K2::PN_Then.ToString(), EGPD_Output);
			UK2Node_IfThenElse* NotYetBr = MakeBranch();
			Schema->TryCreateConnection(MakeVarGet(TEXT("bSaveLoaded")), NotYetBr->GetConditionPin());
			FExec->MakeLinkTo(NotYetBr->GetExecPin());
			UEdGraphPin* StartExec = NotYetBr->GetElsePin();
			UEdGraphPin* SelfPin = nullptr;
			UEdGraphPin* ApiPin = nullptr;
			EmitGetModApi(Graph, ModApiClass, StartExec, SelfPin, ApiPin);
			EmitLog(Graph, Schema, ModApiClass, StartExec, ApiPin, SelfPin,
				TEXT("[RoyalClaws] No save-load signal 5 s after map start (new colony?): starting Claw rotation now"));
			EmitCallSelfEvt(StartExec, TEXT("OnSaveLoaded"));
		}

		// --- Wire ApplyLanguage (from OnSaveLoaded, after BP_Startup's startup.txt writes):
		//     1. ActiveLangStr = ULocManager::GetActiveLanguage(), "unknown" if the lookup is missing;
		//     2. modlog "[RoyalClaws] Language: <active>; languages: <ListLanguageIds>";
		//     3. VO switch: run vo_<code>.txt when the active language has shipped voice-over, else vo_en.txt;
		//        modlog "[RoyalClaws] VO language: <code or en>". ---
		{
			UEdGraphPin* AExec = FindPinCI(ApplyLangEvt, UEdGraphSchema_K2::PN_Then.ToString(), EGPD_Output);
			UEdGraphPin* SelfPin = nullptr;
			UEdGraphPin* ApiPin = nullptr;
			EmitGetModApi(Graph, ModApiClass, AExec, SelfPin, ApiPin);

			UK2Node_VariableSet* SetUnknown = MakeVarSet(TEXT("ActiveLangStr"));
			Schema->TrySetDefaultValue(*FindPinCI(SetUnknown, TEXT("ActiveLangStr"), EGPD_Input), TEXT("unknown"));
			LinkExec(AExec, SetUnknown);
			if (GLocApi.CanReadActive())
			{
				UEdGraphPin* LmPin = EmitGetLocManager(Graph, Schema, AExec, SelfPin);
				UK2Node_IfThenElse* LmBr = MakeBranchNode(Graph, Schema, EmitIsValid(Graph, Schema, LmPin));
				AExec->MakeLinkTo(LmBr->GetExecPin());
				UEdGraphPin* ValidExec = LmBr->GetThenPin();
				UK2Node_CallFunction* GetAct = EmitLocManagerCall(Graph, Schema, GLocApi.GetActiveLanguage, LmPin, SelfPin, ValidExec);
				UEdGraphPin* ActStr = ConvertStringLike(Graph, Schema, FindFirstOutputDataPin(GetAct), UEdGraphSchema_K2::PC_String);
				UK2Node_VariableSet* SetAct = MakeVarSet(TEXT("ActiveLangStr"));
				if (ActStr && Schema->TryCreateConnection(ActStr, FindPinCI(SetAct, TEXT("ActiveLangStr"), EGPD_Input)))
				{
					LinkExec(ValidExec, SetAct);
				}
				else
				{
					UE_LOG(LogRoyalClawsBuild, Error, TEXT("ApplyLanguage: GetActiveLanguage did not connect; the active language logs as unknown"));
				}
				UK2Node_VariableSet* MergeAct = MakeMergeSink();
				UEdGraphPin* MergeActIn = FindPinCI(MergeAct, UEdGraphSchema_K2::PN_Execute.ToString(), EGPD_Input);
				ValidExec->MakeLinkTo(MergeActIn);
				LmBr->GetElsePin()->MakeLinkTo(MergeActIn);
				AExec = FindPinCI(MergeAct, UEdGraphSchema_K2::PN_Then.ToString(), EGPD_Output);
			}

			// The game's language list, as strings in LangIdStrs.
			UK2Node_CallArrayFunction* ClrLangs = MakeArrayFn(TEXT("Array_Clear"));
			check(Schema->TryCreateConnection(MakeVarGet(TEXT("LangIdStrs")), FindPinCI(ClrLangs, TEXT("TargetArray"), EGPD_Input)));
			LinkExec(AExec, ClrLangs);
			if (bLangListUsable)
			{
				UK2Node_CallFunction* ListLangs = MakeModApiCall(Graph, ModApiClass, GLocApi.ListLanguageIds->GetName(), ApiPin, SelfPin);
				LinkIfImpure(AExec, ListLangs);
				UEdGraphPin* ListOut = FindFirstOutputDataPin(ListLangs);
				if (LangListType.PinCategory == UEdGraphSchema_K2::PC_String)
				{
					UK2Node_VariableSet* SetLangs = MakeVarSet(TEXT("LangIdStrs"));
					check(Schema->TryCreateConnection(ListOut, FindPinCI(SetLangs, TEXT("LangIdStrs"), EGPD_Input)));
					LinkExec(AExec, SetLangs);
				}
				else
				{
					UK2Node_VariableSet* SetRaw = MakeVarSet(TEXT("LangIdsRaw"));
					check(Schema->TryCreateConnection(ListOut, FindPinCI(SetRaw, TEXT("LangIdsRaw"), EGPD_Input)));
					LinkExec(AExec, SetRaw);
					EmitForEachVarArray(AExec, TEXT("LangIdsRaw"), TEXT("LangIdx"), [&](UEdGraphPin*& BodyExec, UEdGraphPin* ItemPin) {
						UK2Node_CallArrayFunction* AddLang = MakeArrayFn(TEXT("Array_Add"));
						check(Schema->TryCreateConnection(MakeVarGet(TEXT("LangIdStrs")), FindPinCI(AddLang, TEXT("TargetArray"), EGPD_Input)));
						check(Schema->TryCreateConnection(ConvertStringLike(Graph, Schema, ItemPin, UEdGraphSchema_K2::PC_String), FindPinCI(AddLang, TEXT("NewItem"), EGPD_Input)));
						LinkExec(BodyExec, AddLang);
					});
				}
			}
			UK2Node_CallFunction* JoinLangs = MakeCall(Graph, UKismetStringLibrary::StaticClass()->FindFunctionByName(TEXT("JoinStringArray")));
			check(Schema->TryCreateConnection(MakeVarGet(TEXT("LangIdStrs")), FindPinCI(JoinLangs, TEXT("SourceArray"), EGPD_Input)));
			Schema->TrySetDefaultValue(*FindPinCI(JoinLangs, TEXT("Separator"), EGPD_Input), TEXT(", "));
			UK2Node_CallFunction* CatA = MakeCall(Graph, UKismetStringLibrary::StaticClass()->FindFunctionByName(TEXT("Concat_StrStr")));
			Schema->TryCreateConnection(MakeVarGet(TEXT("ActiveLangStr")), FindPinCI(CatA, TEXT("A"), EGPD_Input));
			Schema->TrySetDefaultValue(*FindPinCI(CatA, TEXT("B"), EGPD_Input), TEXT("; languages: "));
			UK2Node_CallFunction* CatB = MakeCall(Graph, UKismetStringLibrary::StaticClass()->FindFunctionByName(TEXT("Concat_StrStr")));
			Schema->TryCreateConnection(FindPinCI(CatA, TEXT("ReturnValue"), EGPD_Output), FindPinCI(CatB, TEXT("A"), EGPD_Input));
			Schema->TryCreateConnection(FindPinCI(JoinLangs, TEXT("ReturnValue"), EGPD_Output), FindPinCI(CatB, TEXT("B"), EGPD_Input));
			EmitLogPin(Graph, Schema, ModApiClass, AExec, ApiPin, SelfPin, TEXT("[RoyalClaws] Language: "), FindPinCI(CatB, TEXT("ReturnValue"), EGPD_Output));

			// VO switch, one branch per language with shipped voice-over.
			for (const FString& Lang : VoLangs)
			{
				UK2Node_CallFunction* IsLang = MakeCall(Graph, UKismetStringLibrary::StaticClass()->FindFunctionByName(TEXT("EqualEqual_StrStr")));
				Schema->TryCreateConnection(MakeVarGet(TEXT("ActiveLangStr")), FindPinCI(IsLang, TEXT("A"), EGPD_Input));
				Schema->TrySetDefaultValue(*FindPinCI(IsLang, TEXT("B"), EGPD_Input), Lang);
				UK2Node_IfThenElse* LangBr = MakeBranchNode(Graph, Schema, FindPinCI(IsLang, TEXT("ReturnValue"), EGPD_Output));
				AExec->MakeLinkTo(LangBr->GetExecPin());
				UEdGraphPin* LangExec = LangBr->GetThenPin();
				EmitTsvCommands(Graph, Schema, ModApiClass, LangExec, ApiPin, SelfPin, VoCmdsByLang[Lang]);
				EmitLog(Graph, Schema, ModApiClass, LangExec, ApiPin, SelfPin, FString::Printf(TEXT("[RoyalClaws] VO language: %s"), *Lang));
				AExec = LangBr->GetElsePin();
			}
			EmitTsvCommands(Graph, Schema, ModApiClass, AExec, ApiPin, SelfPin, VoEnCmds);
			EmitLog(Graph, Schema, ModApiClass, AExec, ApiPin, SelfPin, TEXT("[RoyalClaws] VO language: en"));
		}

		// --- Wire OnSaveLoaded: runs after save mod data is deserialized (restores ActiveHouse without resetting to 0!) ---
		{
			UEdGraphPin* LExec = FindPinCI(SaveLoadedEvt, UEdGraphSchema_K2::PN_Then.ToString(), EGPD_Output);
			UK2Node_CallFunction* NotLoaded = MakeCall(Graph, UKismetMathLibrary::StaticClass()->FindFunctionByName(TEXT("Not_PreBool")));
			Schema->TryCreateConnection(MakeVarGet(TEXT("bSaveLoaded")), FindPinCI(NotLoaded, TEXT("A"), EGPD_Input));
			UK2Node_IfThenElse* OnceBr = MakeBranch();
			Schema->TryCreateConnection(FindPinCI(NotLoaded, TEXT("ReturnValue"), EGPD_Output), OnceBr->GetConditionPin());
			LExec->MakeLinkTo(OnceBr->GetExecPin());
			LExec = OnceBr->GetThenPin();

			UK2Node_VariableSet* MarkLoaded = MakeVarSet(TEXT("bSaveLoaded"));
			Schema->TrySetDefaultValue(*FindPinCI(MarkLoaded, TEXT("bSaveLoaded"), EGPD_Input), TEXT("true"));
			LinkExec(LExec, MarkLoaded);
			EmitCallSelfEvt(LExec, TEXT("RefreshPortraitOption"));
			EmitCallSelfEvt(LExec, TEXT("ApplyLanguage"));

			UEdGraphPin* SelfPin = nullptr;
			UEdGraphPin* ApiPin = nullptr;
			EmitGetModApi(Graph, ModApiClass, LExec, SelfPin, ApiPin);

			// 1.7 (28 Dec): one line per colony load with the buildings standing, as evidence that an update loses
			// none: every building (GridActor, construction sites included), Cafes, Dining Halls (the vanilla class
			// only: the taverns are its children, so they are taken off) and each Claw's tavern. Read only. A class
			// the builder cannot load is left out of the line.
			{
				auto CountCls = [&](UClass* Cls) -> UEdGraphPin* {
					UK2Node_CallFunction* All = MakeCall(Graph, UGameplayStatics::StaticClass()->FindFunctionByName(TEXT("GetAllActorsOfClass")));
					Schema->TryCreateConnection(SelfPin, FindPinCI(All, TEXT("WorldContextObject"), EGPD_Input));
					FindPinCI(All, TEXT("ActorClass"), EGPD_Input)->DefaultObject = Cls;
					LinkExec(LExec, All);
					UK2Node_CallArrayFunction* Len = MakeArrayFn(TEXT("Array_Length"));
					Schema->TryCreateConnection(FindPinCI(All, TEXT("OutActors"), EGPD_Output), FindPinCI(Len, TEXT("TargetArray"), EGPD_Input));
					Len->PinConnectionListChanged(FindPinCI(Len, TEXT("TargetArray"), EGPD_Input));
					return FindPinCI(Len, TEXT("ReturnValue"), EGPD_Output);
				};
				auto IntStr = [&](UEdGraphPin* I) -> UEdGraphPin* {
					UK2Node_CallFunction* C = MakeCall(Graph, UKismetStringLibrary::StaticClass()->FindFunctionByName(TEXT("Conv_IntToString")));
					Schema->TryCreateConnection(I, FindPinCI(C, TEXT("InInt"), EGPD_Input));
					return FindPinCI(C, TEXT("ReturnValue"), EGPD_Output);
				};
				UEdGraphPin* Line = nullptr;
				auto Append = [&](const FString& Label, UEdGraphPin* I) {
					UK2Node_CallFunction* C = MakeCall(Graph, UKismetStringLibrary::StaticClass()->FindFunctionByName(TEXT("Concat_StrStr")));
					if (Line) Schema->TryCreateConnection(Line, FindPinCI(C, TEXT("A"), EGPD_Input));
					Schema->TrySetDefaultValue(*FindPinCI(C, TEXT("B"), EGPD_Input), Label);
					UK2Node_CallFunction* C2 = MakeCall(Graph, UKismetStringLibrary::StaticClass()->FindFunctionByName(TEXT("Concat_StrStr")));
					Schema->TryCreateConnection(FindPinCI(C, TEXT("ReturnValue"), EGPD_Output), FindPinCI(C2, TEXT("A"), EGPD_Input));
					Schema->TryCreateConnection(IntStr(I), FindPinCI(C2, TEXT("B"), EGPD_Input));
					Line = FindPinCI(C2, TEXT("ReturnValue"), EGPD_Output);
				};
				UClass* GridCls = FindObject<UClass>(nullptr, TEXT("/Script/ProjectArco.GridActor"));
				UClass* CafeCls = LoadObject<UClass>(nullptr, TEXT("/Game/GridActors/slimActors/FoodVending.FoodVending_C"));
				UClass* HallCls = LoadObject<UClass>(nullptr, TEXT("/Game/GridActors/fancyVending.fancyVending_C"));
				if (GridCls) Append(TEXT("buildings="), CountCls(GridCls));
				if (CafeCls) Append(TEXT(" cafes="), CountCls(CafeCls));
				UEdGraphPin* TavSum = nullptr;
				const TCHAR* TavLabel[3] = { TEXT(" taverns Persiana="), TEXT(" Birman="), TEXT(" Maine=") };
				for (int32 c = 0; c < 3; ++c)
				{
					if (!TavernClasses[c]) continue;
					UEdGraphPin* N = CountCls(TavernClasses[c]);
					Append(TavLabel[c], N);
					if (!TavSum) TavSum = N;
					else
					{
						UK2Node_CallFunction* Add = MakeCall(Graph, UKismetMathLibrary::StaticClass()->FindFunctionByName(TEXT("Add_IntInt")));
						Schema->TryCreateConnection(TavSum, FindPinCI(Add, TEXT("A"), EGPD_Input));
						Schema->TryCreateConnection(N, FindPinCI(Add, TEXT("B"), EGPD_Input));
						TavSum = FindPinCI(Add, TEXT("ReturnValue"), EGPD_Output);
					}
				}
				if (HallCls)
				{
					UEdGraphPin* Halls = CountCls(HallCls);
					if (TavSum)
					{
						UK2Node_CallFunction* Sub = MakeCall(Graph, UKismetMathLibrary::StaticClass()->FindFunctionByName(TEXT("Subtract_IntInt")));
						Schema->TryCreateConnection(Halls, FindPinCI(Sub, TEXT("A"), EGPD_Input));
						Schema->TryCreateConnection(TavSum, FindPinCI(Sub, TEXT("B"), EGPD_Input));
						Halls = FindPinCI(Sub, TEXT("ReturnValue"), EGPD_Output);
					}
					Append(TEXT(" dining halls="), Halls);
				}
				if (Line) EmitLogPin(Graph, Schema, ModApiClass, LExec, ApiPin, SelfPin, TEXT("[RoyalClaws] Colony loaded: "), Line);
				UE_LOG(LogRoyalClawsBuild, Display, TEXT("[Census] colony-load line: grid=%d cafe=%d hall=%d taverns=%d/%d/%d"),
					GridCls != nullptr, CafeCls != nullptr, HallCls != nullptr, TavernClasses[0] != nullptr, TavernClasses[1] != nullptr, TavernClasses[2] != nullptr);
			}

			UK2Node_CallFunction* ReadSave = MakeModApiCall(Graph, ModApiClass, TEXT("ReadModSaveData"), ApiPin, SelfPin);
			Schema->TrySetDefaultValue(*FindPinCI(ReadSave, TEXT("modId"), EGPD_Input), TEXT("RoyalClaws"));
			Schema->TrySetDefaultValue(*FindPinCI(ReadSave, TEXT("Key"), EGPD_Input), TEXT("ActiveHouse"));
			Schema->TrySetDefaultValue(*FindPinCI(ReadSave, TEXT("fallbackValue"), EGPD_Input), TEXT("0"));
			LinkExec(LExec, ReadSave);

			UK2Node_CallFunction* StrToInt = MakeCall(Graph, UKismetStringLibrary::StaticClass()->FindFunctionByName(TEXT("Conv_StringToInt")));
			Schema->TryCreateConnection(FindPinCI(ReadSave, TEXT("ReturnValue"), EGPD_Output), FindPinCI(StrToInt, TEXT("InString"), EGPD_Input));

			UK2Node_VariableSet* SetLoaded = MakeVarSet(TEXT("ActiveHouse"));
			Schema->TryCreateConnection(FindPinCI(StrToInt, TEXT("ReturnValue"), EGPD_Output), FindPinCI(SetLoaded, TEXT("ActiveHouse"), EGPD_Input));
			LinkExec(LExec, SetLoaded);
			// 1.6.3: was the base game's tax collector the visitor? A save from before 1.6.3 has no key: a Claw.
			{
				UK2Node_CallFunction* ReadColl = MakeModApiCall(Graph, ModApiClass, TEXT("ReadModSaveData"), ApiPin, SelfPin);
				Schema->TrySetDefaultValue(*FindPinCI(ReadColl, TEXT("modId"), EGPD_Input), TEXT("RoyalClaws"));
				Schema->TrySetDefaultValue(*FindPinCI(ReadColl, TEXT("Key"), EGPD_Input), TEXT("CollectorVisit"));
				Schema->TrySetDefaultValue(*FindPinCI(ReadColl, TEXT("fallbackValue"), EGPD_Input), TEXT("0"));
				LinkExec(LExec, ReadColl);
				UK2Node_CallFunction* IsOne = MakeCall(Graph, UKismetStringLibrary::StaticClass()->FindFunctionByName(TEXT("EqualEqual_StrStr")));
				Schema->TryCreateConnection(FindPinCI(ReadColl, TEXT("ReturnValue"), EGPD_Output), FindPinCI(IsOne, TEXT("A"), EGPD_Input));
				Schema->TrySetDefaultValue(*FindPinCI(IsOne, TEXT("B"), EGPD_Input), TEXT("1"));
				for (const TCHAR* Var : { TEXT("bCollectorVisit"), TEXT("bLastPaidCollector") })
				{
					UK2Node_VariableSet* S = MakeVarSet(Var);
					Schema->TryCreateConnection(FindPinCI(IsOne, TEXT("ReturnValue"), EGPD_Output), FindPinCI(S, Var, EGPD_Input));
					LinkExec(LExec, S);
				}
			}


			UK2Node_CallFunction* ReadCurOpt = MakeModApiCall(Graph, ModApiClass, TEXT("ReadModOptionValue"), ApiPin, SelfPin);
			Schema->TrySetDefaultValue(*FindPinCI(ReadCurOpt, TEXT("optionId"), EGPD_Input), TEXT("RoyalClaws-Mode"));
			Schema->TrySetDefaultValue(*FindPinCI(ReadCurOpt, TEXT("fallbackValue"), EGPD_Input), TEXT("Cycle (Persiana -> Birman -> Maine)"));
			LinkExec(LExec, ReadCurOpt);

			UK2Node_VariableSet* InitOpt = MakeVarSet(TEXT("LastModeOption"));
			Schema->TryCreateConnection(FindPinCI(ReadCurOpt, TEXT("ReturnValue"), EGPD_Output), FindPinCI(InitOpt, TEXT("LastModeOption"), EGPD_Input));
			LinkExec(LExec, InitOpt);

			EmitCallSelfEvt(LExec, TEXT("DispatchActiveHouse"));

			// After the dispatch, so an "Always <Claw>" mode has already set ActiveHouse to that Claw (ApplyHouseN).
			// Before 1.3.2 this ran first, and a new colony's reward screen showed Lady Persiana (house 0).
			UK2Node_VariableSet* InitLP = MakeVarSet(TEXT("LastPaidHouse"));
			Schema->TryCreateConnection(MakeVarGet(TEXT("ActiveHouse")), FindPinCI(InitLP, TEXT("LastPaidHouse"), EGPD_Input));
			LinkExec(LExec, InitLP);

			// No envoy notice on save load: the native modal pauses the game, and a pop-up on every load would nag.
			// It still appears when a new Claw is announced and when the mode option changes.

			UK2Node_CallFunction* SetTimer = MakeCall(Graph, UKismetSystemLibrary::StaticClass()->FindFunctionByName(TEXT("K2_SetTimer")));
			Schema->TryCreateConnection(SelfPin, FindPinCI(SetTimer, TEXT("Object"), EGPD_Input));
			Schema->TrySetDefaultValue(*FindPinCI(SetTimer, TEXT("FunctionName"), EGPD_Input), TEXT("OnTimerTick"));
			Schema->TrySetDefaultValue(*FindPinCI(SetTimer, TEXT("Time"), EGPD_Input), TEXT("1.0"));
			Schema->TrySetDefaultValue(*FindPinCI(SetTimer, TEXT("bLooping"), EGPD_Input), TEXT("true"));
			LinkExec(LExec, SetTimer);

			// The supply weasel's crates: RcWeaselCheck every 10 s, on its own branch of a Sequence so that removing the
			// weasel part never cuts this chain.
			{
				UK2Node_ExecutionSequence* WSeq = NewObject<UK2Node_ExecutionSequence>(Graph);
				Graph->AddNode(WSeq, false, false);
				WSeq->CreateNewGuid();
				WSeq->PostPlacedNewNode();
				WSeq->AllocateDefaultPins();
				LExec->MakeLinkTo(WSeq->GetExecPin());
				LExec = WSeq->GetThenPinGivenIndex(0);
				UEdGraphPin* WExec = WSeq->GetThenPinGivenIndex(1);
				UK2Node_CallFunction* WTimer = MakeCall(Graph, UKismetSystemLibrary::StaticClass()->FindFunctionByName(TEXT("K2_SetTimer")));
				Schema->TryCreateConnection(SelfPin, FindPinCI(WTimer, TEXT("Object"), EGPD_Input));
				Schema->TrySetDefaultValue(*FindPinCI(WTimer, TEXT("FunctionName"), EGPD_Input), TEXT("RcWeaselCheck"));
				Schema->TrySetDefaultValue(*FindPinCI(WTimer, TEXT("Time"), EGPD_Input), TEXT("10.0"));
				Schema->TrySetDefaultValue(*FindPinCI(WTimer, TEXT("bLooping"), EGPD_Input), TEXT("true"));
				WExec->MakeLinkTo(WTimer->FindPin(UEdGraphSchema_K2::PN_Execute));
				WeaselNodes.Add(WTimer);
			}

			// The survivor traits: RcTraitInit 7 s after the load, on its own branch.
			{
				UK2Node_ExecutionSequence* BSeq = NewObject<UK2Node_ExecutionSequence>(Graph);
				Graph->AddNode(BSeq, false, false);
				BSeq->CreateNewGuid();
				BSeq->PostPlacedNewNode();
				BSeq->AllocateDefaultPins();
				LExec->MakeLinkTo(BSeq->GetExecPin());
				LExec = BSeq->GetThenPinGivenIndex(0);
				UEdGraphPin* BExec = BSeq->GetThenPinGivenIndex(1);
				for (const TPair<const TCHAR*, const TCHAR*>& T : { TPair<const TCHAR*, const TCHAR*>(TEXT("RcTraitInit"), TEXT("7.0")) })
				{
					UK2Node_CallFunction* BTimer = MakeCall(Graph, UKismetSystemLibrary::StaticClass()->FindFunctionByName(TEXT("K2_SetTimer")));
					Schema->TryCreateConnection(SelfPin, FindPinCI(BTimer, TEXT("Object"), EGPD_Input));
					Schema->TrySetDefaultValue(*FindPinCI(BTimer, TEXT("FunctionName"), EGPD_Input), T.Key);
					Schema->TrySetDefaultValue(*FindPinCI(BTimer, TEXT("Time"), EGPD_Input), T.Value);
					Schema->TrySetDefaultValue(*FindPinCI(BTimer, TEXT("bLooping"), EGPD_Input), TEXT("false"));
					LinkExec(BExec, BTimer);
					TraitNodes.Add(BTimer);
				}
				TraitNodes.Add(BSeq);
			}

			// The placeholder tavern: RcTavernPass every 5 s from 5 s after the load, on its own branch.
			{
				UK2Node_ExecutionSequence* TSeq = NewObject<UK2Node_ExecutionSequence>(Graph);
				Graph->AddNode(TSeq, false, false);
				TSeq->CreateNewGuid();
				TSeq->PostPlacedNewNode();
				TSeq->AllocateDefaultPins();
				LExec->MakeLinkTo(TSeq->GetExecPin());
				LExec = TSeq->GetThenPinGivenIndex(0);
				UEdGraphPin* TExec = TSeq->GetThenPinGivenIndex(1);
				UK2Node_CallFunction* TTimer = MakeCall(Graph, UKismetSystemLibrary::StaticClass()->FindFunctionByName(TEXT("K2_SetTimer")));
				Schema->TryCreateConnection(SelfPin, FindPinCI(TTimer, TEXT("Object"), EGPD_Input));
				Schema->TrySetDefaultValue(*FindPinCI(TTimer, TEXT("FunctionName"), EGPD_Input), TEXT("RcTavernPass"));
				Schema->TrySetDefaultValue(*FindPinCI(TTimer, TEXT("Time"), EGPD_Input), TEXT("5.0"));
				Schema->TrySetDefaultValue(*FindPinCI(TTimer, TEXT("bLooping"), EGPD_Input), TEXT("true"));
				LinkExec(TExec, TTimer);
				TavernNodes.Add(TTimer);
				TavernNodes.Add(TSeq);
			}
			// 1.7 Claw ships: RcShipPass every second from a second after the load, on its own branch, so a tax ship that has
			// just appeared shows its Claw's ship within a second (the livery repaint runs every 5 s). In a lambda (C4883).
			[&]()
			{
				UK2Node_ExecutionSequence* SSeq = NewObject<UK2Node_ExecutionSequence>(Graph);
				Graph->AddNode(SSeq, false, false);
				SSeq->CreateNewGuid();
				SSeq->PostPlacedNewNode();
				SSeq->AllocateDefaultPins();
				LExec->MakeLinkTo(SSeq->GetExecPin());
				LExec = SSeq->GetThenPinGivenIndex(0);
				UEdGraphPin* SExec = SSeq->GetThenPinGivenIndex(1);
				UK2Node_CallFunction* STimer = MakeCall(Graph, UKismetSystemLibrary::StaticClass()->FindFunctionByName(TEXT("K2_SetTimer")));
				Schema->TryCreateConnection(SelfPin, FindPinCI(STimer, TEXT("Object"), EGPD_Input));
				Schema->TrySetDefaultValue(*FindPinCI(STimer, TEXT("FunctionName"), EGPD_Input), TEXT("RcShipPass"));
				Schema->TrySetDefaultValue(*FindPinCI(STimer, TEXT("Time"), EGPD_Input), TEXT("1.0"));
				Schema->TrySetDefaultValue(*FindPinCI(STimer, TEXT("bLooping"), EGPD_Input), TEXT("true"));
				LinkExec(SExec, STimer);
				// shipprobe2: RcShipVis every 0.05 s (two or three frames), so a clipper follows its hull's hide and show
				// at once when the view zooms between the colony and the sea map.
				UK2Node_CallFunction* VTimer = MakeCall(Graph, UKismetSystemLibrary::StaticClass()->FindFunctionByName(TEXT("K2_SetTimer")));
				Schema->TryCreateConnection(SelfPin, FindPinCI(VTimer, TEXT("Object"), EGPD_Input));
				Schema->TrySetDefaultValue(*FindPinCI(VTimer, TEXT("FunctionName"), EGPD_Input), TEXT("RcShipVis"));
				Schema->TrySetDefaultValue(*FindPinCI(VTimer, TEXT("Time"), EGPD_Input), TEXT("0.05"));
				Schema->TrySetDefaultValue(*FindPinCI(VTimer, TEXT("bLooping"), EGPD_Input), TEXT("true"));
				LinkExec(SExec, VTimer);
				ShipNodes.Add(STimer);
				ShipNodes.Add(VTimer);
				ShipNodes.Add(SSeq);
			}();
			// The Claws' favour: RcFavourPass every 30 s from 30 s after the load, on its own branch. In a lambda (C4883).
			[&]()
			{
				UK2Node_ExecutionSequence* FSeq = NewObject<UK2Node_ExecutionSequence>(Graph);
				Graph->AddNode(FSeq, false, false);
				FSeq->CreateNewGuid();
				FSeq->PostPlacedNewNode();
				FSeq->AllocateDefaultPins();
				LExec->MakeLinkTo(FSeq->GetExecPin());
				LExec = FSeq->GetThenPinGivenIndex(0);
				UEdGraphPin* FExec = FSeq->GetThenPinGivenIndex(1);
				UK2Node_CallFunction* FTimer = MakeCall(Graph, UKismetSystemLibrary::StaticClass()->FindFunctionByName(TEXT("K2_SetTimer")));
				Schema->TryCreateConnection(SelfPin, FindPinCI(FTimer, TEXT("Object"), EGPD_Input));
				Schema->TrySetDefaultValue(*FindPinCI(FTimer, TEXT("FunctionName"), EGPD_Input), TEXT("RcFavourPass"));
				Schema->TrySetDefaultValue(*FindPinCI(FTimer, TEXT("Time"), EGPD_Input), TEXT("30.0"));
				Schema->TrySetDefaultValue(*FindPinCI(FTimer, TEXT("bLooping"), EGPD_Input), TEXT("true"));
				LinkExec(FExec, FTimer);
				FavourNodes.Add(FTimer);
				FavourNodes.Add(FSeq);
			}();

			// The Claws' island missions: RcMissionStart_<c> 8 to 9 s after the save has loaded. Last in this chain, so if the
			// safety net drops the mission part, nothing after it is cut off.
			for (int32 MC = 0; MC < 3; ++MC)
			{
				UK2Node_CallFunction* MissionTimer = MakeCall(Graph, UKismetSystemLibrary::StaticClass()->FindFunctionByName(TEXT("K2_SetTimer")));
				Schema->TryCreateConnection(SelfPin, FindPinCI(MissionTimer, TEXT("Object"), EGPD_Input));
				Schema->TrySetDefaultValue(*FindPinCI(MissionTimer, TEXT("FunctionName"), EGPD_Input), FString::Printf(TEXT("RcMissionStart_%d"), MC));
				// 8, 8.5 and 9 s: Persiana, Birman, Maine start (and so check) in that order.
				Schema->TrySetDefaultValue(*FindPinCI(MissionTimer, TEXT("Time"), EGPD_Input), FString::Printf(TEXT("%.1f"), 8.0 + 0.5 * MC));
				Schema->TrySetDefaultValue(*FindPinCI(MissionTimer, TEXT("bLooping"), EGPD_Input), TEXT("false"));
				LinkExec(LExec, MissionTimer);
				MissionNodes.Add(MissionTimer);
			}
		}

		// --- Wire OnTimerTick (runs every 1.0s) ---
		// 1. Live Mod Option watcher: if ReadModOptionValue != LastModeOption -> update LastModeOption, DispatchActiveHouse, PreviewTicks=10, ShowEnvoyCard
		// 2. Post-departure rotation countdown: if RotateWaitTicks > 0 -> decrement; when hitting 0 -> advance ActiveHouse, DispatchActiveHouse, PreviewTicks=8, ShowEnvoyCard
		// 3. Harbor Dock Watcher: AArcoSystems::GetCurrentlyDockedShipInfo() -> (shipType == TAX_SHIP && shipState == AT_DOCK):
		//      - If newly docked: DispatchActiveHouse + ShowEnvoyCard + log!
		//      - If newly departed: HideEnvoyCard + set RotateWaitTicks=15 (waits 15s so RewardSelectionScreen / Blood Tithe reads departed cat's pool!)
		//      - If not docked and PreviewTicks > 0: decrement PreviewTicks; when hitting 0 -> HideEnvoyCard
		{
			UEdGraphPin* TExec = FindPinCI(TimerEvt, UEdGraphSchema_K2::PN_Then.ToString(), EGPD_Output);
			UEdGraphPin* SelfPin = nullptr;
			UEdGraphPin* ApiPin = nullptr;
			EmitGetModApi(Graph, ModApiClass, TExec, SelfPin, ApiPin);

			// Step 0: pick up the Portrait Patching option, and write the perf line to modlog.txt every 300 timer ticks
			// (about 5 minutes at normal game speed; the timer follows game speed).
			EmitCallSelfEvt(TExec, TEXT("RefreshPortraitOption"));
			EmitCallSelfEvt(TExec, TEXT("CheckBirmanGifts"));
			// 1.6.3: the portrait passes stand down for the base game's tax collector: on his reward screen (the last
			// docked ship was his), and otherwise while he is the visitor.
			{
				UK2Node_CallFunction* OnRew = MakeCall(Graph, UKismetMathLibrary::StaticClass()->FindFunctionByName(TEXT("BooleanAND")));
				Schema->TryCreateConnection(MakeVarGet(TEXT("bRewardScreenOpen")), FindPinCI(OnRew, TEXT("A"), EGPD_Input));
				Schema->TryCreateConnection(MakeVarGet(TEXT("bLastPaidCollector")), FindPinCI(OnRew, TEXT("B"), EGPD_Input));
				UK2Node_CallFunction* NoRew = MakeCall(Graph, UKismetMathLibrary::StaticClass()->FindFunctionByName(TEXT("Not_PreBool")));
				Schema->TryCreateConnection(MakeVarGet(TEXT("bRewardScreenOpen")), FindPinCI(NoRew, TEXT("A"), EGPD_Input));
				UK2Node_CallFunction* OffRew = MakeCall(Graph, UKismetMathLibrary::StaticClass()->FindFunctionByName(TEXT("BooleanAND")));
				Schema->TryCreateConnection(FindPinCI(NoRew, TEXT("ReturnValue"), EGPD_Output), FindPinCI(OffRew, TEXT("A"), EGPD_Input));
				Schema->TryCreateConnection(MakeVarGet(TEXT("bCollectorVisit")), FindPinCI(OffRew, TEXT("B"), EGPD_Input));
				UK2Node_CallFunction* AnyV = MakeCall(Graph, UKismetMathLibrary::StaticClass()->FindFunctionByName(TEXT("BooleanOR")));
				Schema->TryCreateConnection(FindPinCI(OnRew, TEXT("ReturnValue"), EGPD_Output), FindPinCI(AnyV, TEXT("A"), EGPD_Input));
				Schema->TryCreateConnection(FindPinCI(OffRew, TEXT("ReturnValue"), EGPD_Output), FindPinCI(AnyV, TEXT("B"), EGPD_Input));
				// Turning on: put back the game portraits a Claw's patch left on screens that stayed open.
				{
					UK2Node_CallFunction* WasOff = MakeCall(Graph, UKismetMathLibrary::StaticClass()->FindFunctionByName(TEXT("Not_PreBool")));
					Schema->TryCreateConnection(MakeVarGet(TEXT("bVanillaPortraits")), FindPinCI(WasOff, TEXT("A"), EGPD_Input));
					UK2Node_CallFunction* TurnsOn = MakeCall(Graph, UKismetMathLibrary::StaticClass()->FindFunctionByName(TEXT("BooleanAND")));
					Schema->TryCreateConnection(FindPinCI(AnyV, TEXT("ReturnValue"), EGPD_Output), FindPinCI(TurnsOn, TEXT("A"), EGPD_Input));
					Schema->TryCreateConnection(FindPinCI(WasOff, TEXT("ReturnValue"), EGPD_Output), FindPinCI(TurnsOn, TEXT("B"), EGPD_Input));
					UK2Node_IfThenElse* OnBr = MakeBranch();
					Schema->TryCreateConnection(FindPinCI(TurnsOn, TEXT("ReturnValue"), EGPD_Output), OnBr->GetConditionPin());
					TExec->MakeLinkTo(OnBr->GetExecPin());
					UEdGraphPin* OnExec = OnBr->GetThenPin();
					EmitCallSelfEvt(OnExec, TEXT("RestoreVanillaPortraits"));
					UK2Node_VariableSet* MergeOn = MakeMergeSink();
					UEdGraphPin* MergeOnIn = FindPinCI(MergeOn, UEdGraphSchema_K2::PN_Execute.ToString(), EGPD_Input);
					OnExec->MakeLinkTo(MergeOnIn);
					OnBr->GetElsePin()->MakeLinkTo(MergeOnIn);
					TExec = FindPinCI(MergeOn, UEdGraphSchema_K2::PN_Then.ToString(), EGPD_Output);
				}
				UK2Node_VariableSet* SetV = MakeVarSet(TEXT("bVanillaPortraits"));
				Schema->TryCreateConnection(FindPinCI(AnyV, TEXT("ReturnValue"), EGPD_Output), FindPinCI(SetV, TEXT("bVanillaPortraits"), EGPD_Input));
				LinkExec(TExec, SetV);
			}
			{
				UK2Node_CallFunction* AddLog = MakeCall(Graph, UKismetMathLibrary::StaticClass()->FindFunctionByName(TEXT("Add_IntInt")));
				Schema->TryCreateConnection(MakeVarGet(TEXT("WidgetLogTicks")), FindPinCI(AddLog, TEXT("A"), EGPD_Input));
				Schema->TrySetDefaultValue(*FindPinCI(AddLog, TEXT("B"), EGPD_Input), TEXT("1"));
				UK2Node_CallFunction* ModLog = MakeCall(Graph, UKismetMathLibrary::StaticClass()->FindFunctionByName(TEXT("Percent_IntInt")));
				Schema->TryCreateConnection(FindPinCI(AddLog, TEXT("ReturnValue"), EGPD_Output), FindPinCI(ModLog, TEXT("A"), EGPD_Input));
				Schema->TrySetDefaultValue(*FindPinCI(ModLog, TEXT("B"), EGPD_Input), TEXT("300"));
				UK2Node_VariableSet* SaveLog = MakeVarSet(TEXT("WidgetLogTicks"));
				Schema->TryCreateConnection(FindPinCI(ModLog, TEXT("ReturnValue"), EGPD_Output), FindPinCI(SaveLog, TEXT("WidgetLogTicks"), EGPD_Input));
				LinkExec(TExec, SaveLog);
				UK2Node_CallFunction* LogDue = MakeCall(Graph, UKismetMathLibrary::StaticClass()->FindFunctionByName(TEXT("EqualEqual_IntInt")));
				Schema->TryCreateConnection(MakeVarGet(TEXT("WidgetLogTicks")), FindPinCI(LogDue, TEXT("A"), EGPD_Input));
				Schema->TrySetDefaultValue(*FindPinCI(LogDue, TEXT("B"), EGPD_Input), TEXT("0"));
				UK2Node_IfThenElse* LogBr = MakeBranch();
				Schema->TryCreateConnection(FindPinCI(LogDue, TEXT("ReturnValue"), EGPD_Output), LogBr->GetConditionPin());
				TExec->MakeLinkTo(LogBr->GetExecPin());
				UEdGraphPin* DoLogExec = LogBr->GetThenPin();
				EmitCallSelfEvt(DoLogExec, TEXT("LogPortraitStats"));
				UK2Node_VariableSet* MergeLog = MakeMergeSink();
				UEdGraphPin* MergeLogIn = FindPinCI(MergeLog, UEdGraphSchema_K2::PN_Execute.ToString(), EGPD_Input);
				DoLogExec->MakeLinkTo(MergeLogIn);
				LogBr->GetElsePin()->MakeLinkTo(MergeLogIn);
				TExec = FindPinCI(MergeLog, UEdGraphSchema_K2::PN_Then.ToString(), EGPD_Output);
			}
			// Step 1: Check if player changed RoyalClaws-Mode in Settings!
			UK2Node_CallFunction* CurOpt = MakeModApiCall(Graph, ModApiClass, TEXT("ReadModOptionValue"), ApiPin, SelfPin);
			Schema->TrySetDefaultValue(*FindPinCI(CurOpt, TEXT("optionId"), EGPD_Input), TEXT("RoyalClaws-Mode"));
			Schema->TrySetDefaultValue(*FindPinCI(CurOpt, TEXT("fallbackValue"), EGPD_Input), TEXT("Cycle (Persiana -> Birman -> Maine)"));
			LinkExec(TExec, CurOpt);
			UEdGraphPin* CurOptPin = FindPinCI(CurOpt, TEXT("ReturnValue"), EGPD_Output);

			UK2Node_CallFunction* OptDiff = MakeCall(Graph, UKismetStringLibrary::StaticClass()->FindFunctionByName(TEXT("NotEqual_StrStr")));
			Schema->TryCreateConnection(CurOptPin, FindPinCI(OptDiff, TEXT("A"), EGPD_Input));
			Schema->TryCreateConnection(MakeVarGet(TEXT("LastModeOption")), FindPinCI(OptDiff, TEXT("B"), EGPD_Input));

			UK2Node_IfThenElse* OptBr = MakeBranch();
			Schema->TryCreateConnection(FindPinCI(OptDiff, TEXT("ReturnValue"), EGPD_Output), OptBr->GetConditionPin());
			TExec->MakeLinkTo(OptBr->GetExecPin());

			// Option changed! Update LastModeOption, DispatchActiveHouse, PreviewTicks=10, ShowEnvoyCard
			UEdGraphPin* OptChgExec = OptBr->GetThenPin();
			UK2Node_VariableSet* SaveOpt = MakeVarSet(TEXT("LastModeOption"));
			Schema->TryCreateConnection(CurOptPin, FindPinCI(SaveOpt, TEXT("LastModeOption"), EGPD_Input));
			LinkExec(OptChgExec, SaveOpt);
			EmitCallSelfEvt(OptChgExec, TEXT("DispatchActiveHouse"));
			UK2Node_VariableSet* SetOptPrev = MakeVarSet(TEXT("PreviewTicks"));
			Schema->TrySetDefaultValue(*FindPinCI(SetOptPrev, TEXT("PreviewTicks"), EGPD_Input), TEXT("10"));
			LinkExec(OptChgExec, SetOptPrev);
			EmitCallSelfEvt(OptChgExec, TEXT("ShowEnvoyCard"));

			// Step 2 (Option unchanged): Refresh Tax/LoadingScreen backgrounds (1s), decrement LiveryLockTicks, refresh ship livery every 5s, and check RotateWaitTicks
			UEdGraphPin* Step2Exec = OptBr->GetElsePin();

			UK2Node_CallFunction* LckGt0 = MakeCall(Graph, UKismetMathLibrary::StaticClass()->FindFunctionByName(TEXT("Greater_IntInt")));
			Schema->TryCreateConnection(MakeVarGet(TEXT("LiveryLockTicks")), FindPinCI(LckGt0, TEXT("A"), EGPD_Input));
			Schema->TrySetDefaultValue(*FindPinCI(LckGt0, TEXT("B"), EGPD_Input), TEXT("0"));
			UK2Node_IfThenElse* LckDecBr = MakeBranch();
			Schema->TryCreateConnection(FindPinCI(LckGt0, TEXT("ReturnValue"), EGPD_Output), LckDecBr->GetConditionPin());
			Step2Exec->MakeLinkTo(LckDecBr->GetExecPin());
			UEdGraphPin* DoDecLck = LckDecBr->GetThenPin();
			UK2Node_CallFunction* SubLck = MakeCall(Graph, UKismetMathLibrary::StaticClass()->FindFunctionByName(TEXT("Subtract_IntInt")));
			Schema->TryCreateConnection(MakeVarGet(TEXT("LiveryLockTicks")), FindPinCI(SubLck, TEXT("A"), EGPD_Input));
			Schema->TrySetDefaultValue(*FindPinCI(SubLck, TEXT("B"), EGPD_Input), TEXT("1"));
			UK2Node_VariableSet* SaveLck = MakeVarSet(TEXT("LiveryLockTicks"));
			Schema->TryCreateConnection(FindPinCI(SubLck, TEXT("ReturnValue"), EGPD_Output), FindPinCI(SaveLck, TEXT("LiveryLockTicks"), EGPD_Input));
			LinkExec(DoDecLck, SaveLck);
			UK2Node_VariableSet* MergeLck = MakeVarSet(TEXT("LoopIdxC"));
			Schema->TrySetDefaultValue(*FindPinCI(MergeLck, TEXT("LoopIdxC"), EGPD_Input), TEXT("0"));
			UEdGraphPin* MergeLckIn = FindPinCI(MergeLck, UEdGraphSchema_K2::PN_Execute.ToString(), EGPD_Input);
			DoDecLck->MakeLinkTo(MergeLckIn);
			LckDecBr->GetElsePin()->MakeLinkTo(MergeLckIn);
			Step2Exec = FindPinCI(MergeLck, UEdGraphSchema_K2::PN_Then.ToString(), EGPD_Output);

			UK2Node_CallFunction* AddLC = MakeCall(Graph, UKismetMathLibrary::StaticClass()->FindFunctionByName(TEXT("Add_IntInt")));
			Schema->TryCreateConnection(MakeVarGet(TEXT("LiveryTickCount")), FindPinCI(AddLC, TEXT("A"), EGPD_Input));
			Schema->TrySetDefaultValue(*FindPinCI(AddLC, TEXT("B"), EGPD_Input), TEXT("1"));
			UK2Node_CallFunction* ModLC = MakeCall(Graph, UKismetMathLibrary::StaticClass()->FindFunctionByName(TEXT("Percent_IntInt")));
			Schema->TryCreateConnection(FindPinCI(AddLC, TEXT("ReturnValue"), EGPD_Output), FindPinCI(ModLC, TEXT("A"), EGPD_Input));
			Schema->TrySetDefaultValue(*FindPinCI(ModLC, TEXT("B"), EGPD_Input), TEXT("5"));
			UK2Node_VariableSet* SaveLC = MakeVarSet(TEXT("LiveryTickCount"));
			Schema->TryCreateConnection(FindPinCI(ModLC, TEXT("ReturnValue"), EGPD_Output), FindPinCI(SaveLC, TEXT("LiveryTickCount"), EGPD_Input));
			LinkExec(Step2Exec, SaveLC);

			UK2Node_CallFunction* IsZeroLC = MakeCall(Graph, UKismetMathLibrary::StaticClass()->FindFunctionByName(TEXT("EqualEqual_IntInt")));
			Schema->TryCreateConnection(MakeVarGet(TEXT("LiveryTickCount")), FindPinCI(IsZeroLC, TEXT("A"), EGPD_Input));
			Schema->TrySetDefaultValue(*FindPinCI(IsZeroLC, TEXT("B"), EGPD_Input), TEXT("0"));
			UK2Node_IfThenElse* LivBr = MakeBranch();
			Schema->TryCreateConnection(FindPinCI(IsZeroLC, TEXT("ReturnValue"), EGPD_Output), LivBr->GetConditionPin());
			Step2Exec->MakeLinkTo(LivBr->GetExecPin());
			UEdGraphPin* DoLivExec = LivBr->GetThenPin();
			EmitCallSelfEvt(DoLivExec, TEXT("UpdateShipLivery"));

			UK2Node_VariableSet* MergeLiv = MakeVarSet(TEXT("LoopIdxC"));
			Schema->TrySetDefaultValue(*FindPinCI(MergeLiv, TEXT("LoopIdxC"), EGPD_Input), TEXT("0"));
			UEdGraphPin* MergeLivIn = FindPinCI(MergeLiv, UEdGraphSchema_K2::PN_Execute.ToString(), EGPD_Input);
			DoLivExec->MakeLinkTo(MergeLivIn);
			LivBr->GetElsePin()->MakeLinkTo(MergeLivIn);
			Step2Exec = FindPinCI(MergeLiv, UEdGraphSchema_K2::PN_Then.ToString(), EGPD_Output);

			UK2Node_CallFunction* WaitGt0 = MakeCall(Graph, UKismetMathLibrary::StaticClass()->FindFunctionByName(TEXT("Greater_IntInt")));
			Schema->TryCreateConnection(MakeVarGet(TEXT("RotateWaitTicks")), FindPinCI(WaitGt0, TEXT("A"), EGPD_Input));
			Schema->TrySetDefaultValue(*FindPinCI(WaitGt0, TEXT("B"), EGPD_Input), TEXT("0"));

			UK2Node_IfThenElse* WaitBr = MakeBranch();
			Schema->TryCreateConnection(FindPinCI(WaitGt0, TEXT("ReturnValue"), EGPD_Output), WaitBr->GetConditionPin());
			Step2Exec->MakeLinkTo(WaitBr->GetExecPin());

			// Decrement RotateWaitTicks; if == 0 -> rotate ActiveHouse + DispatchActiveHouse + PreviewTicks=8 + ShowEnvoyCard
			UEdGraphPin* DecWaitExec = WaitBr->GetThenPin();
			UK2Node_CallFunction* SubWait = MakeCall(Graph, UKismetMathLibrary::StaticClass()->FindFunctionByName(TEXT("Subtract_IntInt")));
			Schema->TryCreateConnection(MakeVarGet(TEXT("RotateWaitTicks")), FindPinCI(SubWait, TEXT("A"), EGPD_Input));
			Schema->TrySetDefaultValue(*FindPinCI(SubWait, TEXT("B"), EGPD_Input), TEXT("1"));
			UK2Node_VariableSet* SetWait = MakeVarSet(TEXT("RotateWaitTicks"));
			Schema->TryCreateConnection(FindPinCI(SubWait, TEXT("ReturnValue"), EGPD_Output), FindPinCI(SetWait, TEXT("RotateWaitTicks"), EGPD_Input));
			LinkExec(DecWaitExec, SetWait);

			UK2Node_CallFunction* WaitEq0 = MakeCall(Graph, UKismetMathLibrary::StaticClass()->FindFunctionByName(TEXT("EqualEqual_IntInt")));
			Schema->TryCreateConnection(MakeVarGet(TEXT("RotateWaitTicks")), FindPinCI(WaitEq0, TEXT("A"), EGPD_Input));
			Schema->TrySetDefaultValue(*FindPinCI(WaitEq0, TEXT("B"), EGPD_Input), TEXT("0"));
			UK2Node_IfThenElse* DoRotBr = MakeBranch();
			Schema->TryCreateConnection(FindPinCI(WaitEq0, TEXT("ReturnValue"), EGPD_Output), DoRotBr->GetConditionPin());
			DecWaitExec->MakeLinkTo(DoRotBr->GetExecPin());

			UEdGraphPin* DoRotExec = DoRotBr->GetThenPin();
			UK2Node_CallFunction* IsRand = MakeCall(Graph, UKismetStringLibrary::StaticClass()->FindFunctionByName(TEXT("EqualEqual_StrStr")));
			Schema->TryCreateConnection(CurOptPin, FindPinCI(IsRand, TEXT("A"), EGPD_Input));
			Schema->TrySetDefaultValue(*FindPinCI(IsRand, TEXT("B"), EGPD_Input), TEXT("Random Each Ship"));

			UK2Node_CallFunction* RandInt = MakeCall(Graph, UKismetMathLibrary::StaticClass()->FindFunctionByName(TEXT("RandomIntegerInRange")));
			Schema->TrySetDefaultValue(*FindPinCI(RandInt, TEXT("Min"), EGPD_Input), TEXT("0"));
			Schema->TrySetDefaultValue(*FindPinCI(RandInt, TEXT("Max"), EGPD_Input), TEXT("2"));

			UK2Node_CallFunction* Add1 = MakeCall(Graph, UKismetMathLibrary::StaticClass()->FindFunctionByName(TEXT("Add_IntInt")));
			Schema->TryCreateConnection(MakeVarGet(TEXT("ActiveHouse")), FindPinCI(Add1, TEXT("A"), EGPD_Input));
			Schema->TrySetDefaultValue(*FindPinCI(Add1, TEXT("B"), EGPD_Input), TEXT("1"));

			UK2Node_CallFunction* Mod3 = MakeCall(Graph, UKismetMathLibrary::StaticClass()->FindFunctionByName(TEXT("Percent_IntInt")));
			Schema->TryCreateConnection(FindPinCI(Add1, TEXT("ReturnValue"), EGPD_Output), FindPinCI(Mod3, TEXT("A"), EGPD_Input));
			Schema->TrySetDefaultValue(*FindPinCI(Mod3, TEXT("B"), EGPD_Input), TEXT("3"));

			UK2Node_CallFunction* PickInt = MakeCall(Graph, UKismetMathLibrary::StaticClass()->FindFunctionByName(TEXT("SelectInt")));
			Schema->TryCreateConnection(FindPinCI(RandInt, TEXT("ReturnValue"), EGPD_Output), FindPinCI(PickInt, TEXT("A"), EGPD_Input));
			Schema->TryCreateConnection(FindPinCI(Mod3, TEXT("ReturnValue"), EGPD_Output), FindPinCI(PickInt, TEXT("B"), EGPD_Input));
			Schema->TryCreateConnection(FindPinCI(IsRand, TEXT("ReturnValue"), EGPD_Output), FindPinCI(PickInt, TEXT("bPickA"), EGPD_Input));

			// 1.6.3: in the collector cycle, after Baron Maine comes the base game's tax collector (ActiveHouse stays 2,
			// so the visit after his goes on to Lady Persiana, (2 + 1) % 3).
			UK2Node_CallFunction* RotColl = MakeCall(Graph, UKismetStringLibrary::StaticClass()->FindFunctionByName(TEXT("EqualEqual_StrStr")));
			Schema->TryCreateConnection(CurOptPin, FindPinCI(RotColl, TEXT("A"), EGPD_Input));
			Schema->TrySetDefaultValue(*FindPinCI(RotColl, TEXT("B"), EGPD_Input), RcModeCollector);
			UK2Node_CallFunction* RotMaine = MakeCall(Graph, UKismetMathLibrary::StaticClass()->FindFunctionByName(TEXT("EqualEqual_IntInt")));
			Schema->TryCreateConnection(MakeVarGet(TEXT("ActiveHouse")), FindPinCI(RotMaine, TEXT("A"), EGPD_Input));
			Schema->TrySetDefaultValue(*FindPinCI(RotMaine, TEXT("B"), EGPD_Input), TEXT("2"));
			UK2Node_CallFunction* RotNotColl = MakeCall(Graph, UKismetMathLibrary::StaticClass()->FindFunctionByName(TEXT("Not_PreBool")));
			Schema->TryCreateConnection(MakeVarGet(TEXT("bCollectorVisit")), FindPinCI(RotNotColl, TEXT("A"), EGPD_Input));
			UK2Node_CallFunction* RotAnd1 = MakeCall(Graph, UKismetMathLibrary::StaticClass()->FindFunctionByName(TEXT("BooleanAND")));
			Schema->TryCreateConnection(FindPinCI(RotColl, TEXT("ReturnValue"), EGPD_Output), FindPinCI(RotAnd1, TEXT("A"), EGPD_Input));
			Schema->TryCreateConnection(FindPinCI(RotMaine, TEXT("ReturnValue"), EGPD_Output), FindPinCI(RotAnd1, TEXT("B"), EGPD_Input));
			UK2Node_CallFunction* RotAnd2 = MakeCall(Graph, UKismetMathLibrary::StaticClass()->FindFunctionByName(TEXT("BooleanAND")));
			Schema->TryCreateConnection(FindPinCI(RotAnd1, TEXT("ReturnValue"), EGPD_Output), FindPinCI(RotAnd2, TEXT("A"), EGPD_Input));
			Schema->TryCreateConnection(FindPinCI(RotNotColl, TEXT("ReturnValue"), EGPD_Output), FindPinCI(RotAnd2, TEXT("B"), EGPD_Input));
			// "Always Base Game": every visit is his, and ActiveHouse stays where it was (the Claw a switch back starts from).
			UK2Node_CallFunction* RotAlwaysBase = MakeCall(Graph, UKismetStringLibrary::StaticClass()->FindFunctionByName(TEXT("EqualEqual_StrStr")));
			Schema->TryCreateConnection(CurOptPin, FindPinCI(RotAlwaysBase, TEXT("A"), EGPD_Input));
			Schema->TrySetDefaultValue(*FindPinCI(RotAlwaysBase, TEXT("B"), EGPD_Input), RcModeAlwaysBase);
			UK2Node_CallFunction* RotAny = MakeCall(Graph, UKismetMathLibrary::StaticClass()->FindFunctionByName(TEXT("BooleanOR")));
			Schema->TryCreateConnection(FindPinCI(RotAnd2, TEXT("ReturnValue"), EGPD_Output), FindPinCI(RotAny, TEXT("A"), EGPD_Input));
			Schema->TryCreateConnection(FindPinCI(RotAlwaysBase, TEXT("ReturnValue"), EGPD_Output), FindPinCI(RotAny, TEXT("B"), EGPD_Input));
			UK2Node_IfThenElse* RotCollBr = MakeBranch();
			Schema->TryCreateConnection(FindPinCI(RotAny, TEXT("ReturnValue"), EGPD_Output), RotCollBr->GetConditionPin());
			DoRotExec->MakeLinkTo(RotCollBr->GetExecPin());
			UEdGraphPin* ToCollExec = RotCollBr->GetThenPin();
			UK2Node_VariableSet* SetColl = MakeVarSet(TEXT("bCollectorVisit"));
			Schema->TrySetDefaultValue(*FindPinCI(SetColl, TEXT("bCollectorVisit"), EGPD_Input), TEXT("true"));
			LinkExec(ToCollExec, SetColl);
			UEdGraphPin* ToClawExec = RotCollBr->GetElsePin();
			UK2Node_VariableSet* ClrCollRot = MakeVarSet(TEXT("bCollectorVisit"));
			Schema->TrySetDefaultValue(*FindPinCI(ClrCollRot, TEXT("bCollectorVisit"), EGPD_Input), TEXT("false"));
			LinkExec(ToClawExec, ClrCollRot);
			UK2Node_VariableSet* SetNextHouse = MakeVarSet(TEXT("ActiveHouse"));
			Schema->TryCreateConnection(FindPinCI(PickInt, TEXT("ReturnValue"), EGPD_Output), FindPinCI(SetNextHouse, TEXT("ActiveHouse"), EGPD_Input));
			LinkExec(ToClawExec, SetNextHouse);
			{
				UK2Node_VariableSet* MergeRot = MakeMergeSink();
				UEdGraphPin* MergeRotIn = FindPinCI(MergeRot, UEdGraphSchema_K2::PN_Execute.ToString(), EGPD_Input);
				ToCollExec->MakeLinkTo(MergeRotIn);
				ToClawExec->MakeLinkTo(MergeRotIn);
				DoRotExec = FindPinCI(MergeRot, UEdGraphSchema_K2::PN_Then.ToString(), EGPD_Output);
			}
			// The reward screen can open after this rotation (the next-Claw notice may come first), and its rerolls
			// read ClawsGiftPools live: keep the paid Claw's gift choices until the next tax ship docks.
			UK2Node_VariableSet* KeepGifts = MakeVarSet(TEXT("bKeepPaidGiftChoices"));
			Schema->TrySetDefaultValue(*FindPinCI(KeepGifts, TEXT("bKeepPaidGiftChoices"), EGPD_Input), TEXT("true"));
			LinkExec(DoRotExec, KeepGifts);
			EmitCallSelfEvt(DoRotExec, TEXT("DispatchActiveHouse"));
			UK2Node_VariableSet* ReleaseGifts = MakeVarSet(TEXT("bKeepPaidGiftChoices"));
			Schema->TrySetDefaultValue(*FindPinCI(ReleaseGifts, TEXT("bKeepPaidGiftChoices"), EGPD_Input), TEXT("false"));
			LinkExec(DoRotExec, ReleaseGifts);
			EmitLog(Graph, Schema, ModApiClass, DoRotExec, ApiPin, SelfPin, TEXT("[RoyalClaws] Rotated to the next Claw; reward choices stay with the paid Claw until the next tax ship docks"));
			UK2Node_VariableSet* SetRotPrev = MakeVarSet(TEXT("PreviewTicks"));
			Schema->TrySetDefaultValue(*FindPinCI(SetRotPrev, TEXT("PreviewTicks"), EGPD_Input), TEXT("8"));
			LinkExec(DoRotExec, SetRotPrev);
			EmitCallSelfEvt(DoRotExec, TEXT("ShowEnvoyCard"));

			// Step 3: Query AArcoSystems::GetCurrentlyDockedShipInfo()
			UEdGraphPin* Step3Exec = WaitBr->GetElsePin();
			// AArcoSystems lives for the whole level: look it up once, and again only if the cached ref goes invalid.
			UK2Node_CallFunction* HasSys = MakeCall(Graph, UKismetSystemLibrary::StaticClass()->FindFunctionByName(TEXT("IsValid")));
			Schema->TryCreateConnection(MakeVarGet(TEXT("CachedArcoSystems")), FindPinCI(HasSys, TEXT("Object"), EGPD_Input));
			UK2Node_IfThenElse* HasSysBr = MakeBranch();
			Schema->TryCreateConnection(FindPinCI(HasSys, TEXT("ReturnValue"), EGPD_Output), HasSysBr->GetConditionPin());
			Step3Exec->MakeLinkTo(HasSysBr->GetExecPin());
			UEdGraphPin* FetchSysExec = HasSysBr->GetElsePin();
			UK2Node_CallFunction* GetSys = MakeCall(Graph, UGameplayStatics::StaticClass()->FindFunctionByName(TEXT("GetActorOfClass")));
			Schema->TryCreateConnection(SelfPin, FindPinCI(GetSys, TEXT("WorldContextObject"), EGPD_Input));
			FindPinCI(GetSys, TEXT("ActorClass"), EGPD_Input)->DefaultObject = ArcoSystemsClass;
			if (GetSys->FindPin(UEdGraphSchema_K2::PN_Execute))
			{
				LinkExec(FetchSysExec, GetSys);
			}
			UK2Node_VariableSet* SaveSys = MakeVarSet(TEXT("CachedArcoSystems"));
			check(Schema->TryCreateConnection(FindPinCI(GetSys, TEXT("ReturnValue"), EGPD_Output), FindPinCI(SaveSys, TEXT("CachedArcoSystems"), EGPD_Input)));
			LinkExec(FetchSysExec, SaveSys);
			UK2Node_VariableSet* MergeSys = MakeMergeSink();
			UEdGraphPin* MergeSysIn = FindPinCI(MergeSys, UEdGraphSchema_K2::PN_Execute.ToString(), EGPD_Input);
			HasSysBr->GetThenPin()->MakeLinkTo(MergeSysIn);
			FetchSysExec->MakeLinkTo(MergeSysIn);
			Step3Exec = FindPinCI(MergeSys, UEdGraphSchema_K2::PN_Then.ToString(), EGPD_Output);

			UK2Node_DynamicCast* CastSys = NewObject<UK2Node_DynamicCast>(Graph);
			CastSys->TargetType = ArcoSystemsClass;
			Graph->AddNode(CastSys, false, false);
			CastSys->CreateNewGuid();
			CastSys->PostPlacedNewNode();
			CastSys->SetPurity(false);
			CastSys->AllocateDefaultPins();
			Schema->TryCreateConnection(MakeVarGet(TEXT("CachedArcoSystems")), FindPinCI(CastSys, UEdGraphSchema_K2::PN_ObjectToCast.ToString(), EGPD_Input));
			Step3Exec->MakeLinkTo(FindPinCI(CastSys, UEdGraphSchema_K2::PN_Execute.ToString(), EGPD_Input));
			Step3Exec = FindPinCI(CastSys, UEdGraphSchema_K2::PN_CastSucceeded.ToString(), EGPD_Output);

			UEdGraphPin* SysObjPin = nullptr;
			for (UEdGraphPin* P : CastSys->Pins)
			{
				if (P && P->Direction == EGPD_Output && P->PinType.PinCategory == UEdGraphSchema_K2::PC_Object)
				{
					SysObjPin = P;
					break;
				}
			}
			check(SysObjPin);

			// No day-before letter: the Claw's notice, craved goods included, shows when the Claw is announced
			// (ShowEnvoyCard after rotation), which gives the player the whole visit to prepare.

			UFunction* GetDockedFn = ArcoSystemsClass->FindFunctionByName(TEXT("GetCurrentlyDockedShipInfo"));
			check(GetDockedFn);
			UK2Node_CallFunction* GetDocked = MakeCall(Graph, GetDockedFn);
			Schema->TryCreateConnection(SysObjPin, FindPinCI(GetDocked, UEdGraphSchema_K2::PN_Self.ToString(), EGPD_Input));
			if (GetDocked->FindPin(UEdGraphSchema_K2::PN_Execute))
			{
				LinkExec(Step3Exec, GetDocked);
			}

			UK2Node_BreakStruct* BreakShip = NewObject<UK2Node_BreakStruct>(Graph);
			BreakShip->StructType = DockedShipStruct;
			BreakShip->bMadeAfterOverridePinRemoval = true;
			Graph->AddNode(BreakShip, false, false);
			BreakShip->CreateNewGuid();
			BreakShip->PostPlacedNewNode();
			BreakShip->AllocateDefaultPins();
			UEdGraphPin* BreakStructInPin = nullptr;
			for (UEdGraphPin* P : BreakShip->Pins)
			{
				if (P && P->Direction == EGPD_Input) { BreakStructInPin = P; break; }
			}
			check(BreakStructInPin);
			check(Schema->TryCreateConnection(FindPinCI(GetDocked, TEXT("ReturnValue"), EGPD_Output), BreakStructInPin));

			UEdGraphPin* ShipTypePin = FindPinCI(BreakShip, TEXT("shipType"), EGPD_Output);
			UEdGraphPin* ShipStatePin = FindPinCI(BreakShip, TEXT("shipState"), EGPD_Output);

			auto MakeEnumEq = [&](UEdGraphPin* EnumOutPin, const FString& TargetEnumeratorName) -> UEdGraphPin* {
				UK2Node_EnumEquality* EqNode = NewObject<UK2Node_EnumEquality>(Graph);
				Graph->AddNode(EqNode, false, false);
				EqNode->CreateNewGuid();
				EqNode->PostPlacedNewNode();
				EqNode->AllocateDefaultPins();
				TArray<UEdGraphPin*> InPins;
				UEdGraphPin* OutBoolPin = nullptr;
				for (UEdGraphPin* P : EqNode->Pins)
				{
					if (!P) continue;
					if (P->Direction == EGPD_Input) InPins.Add(P);
					else if (P->Direction == EGPD_Output) OutBoolPin = P;
				}
				check(InPins.Num() >= 2 && OutBoolPin);
				check(Schema->TryCreateConnection(EnumOutPin, InPins[0]));
				Schema->TrySetDefaultValue(*InPins[1], TargetEnumeratorName);
				return OutBoolPin;
			};

			UEdGraphPin* IsTaxShipPin = MakeEnumEq(ShipTypePin, TEXT("TAX_SHIP"));
			UEdGraphPin* IsAtDockPin = MakeEnumEq(ShipStatePin, TEXT("AT_DOCK"));

			UK2Node_CallFunction* BothAnd = MakeCall(Graph, UKismetMathLibrary::StaticClass()->FindFunctionByName(TEXT("BooleanAND")));
			Schema->TryCreateConnection(IsTaxShipPin, FindPinCI(BothAnd, TEXT("A"), EGPD_Input));
			Schema->TryCreateConnection(IsAtDockPin, FindPinCI(BothAnd, TEXT("B"), EGPD_Input));
			UEdGraphPin* DockedNowPin = FindPinCI(BothAnd, TEXT("ReturnValue"), EGPD_Output);

			// Only mount the Custom Claw Medallion when the Tax Ship is actually AT_DOCK (matching vanilla DockedShipSpatialNotif)!
			// 1.6.3: never while the base game's tax collector is the visitor, so no Claw's missions, quests, orders,
			// survivors or Regard discount see a docked ship.
			UK2Node_VariableSet* SaveTaxPres = MakeVarSet(TEXT("IsTaxShipPresent"));
			{
				UK2Node_CallFunction* NotColl = MakeCall(Graph, UKismetMathLibrary::StaticClass()->FindFunctionByName(TEXT("Not_PreBool")));
				Schema->TryCreateConnection(MakeVarGet(TEXT("bCollectorVisit")), FindPinCI(NotColl, TEXT("A"), EGPD_Input));
				UK2Node_CallFunction* ClawDocked = MakeCall(Graph, UKismetMathLibrary::StaticClass()->FindFunctionByName(TEXT("BooleanAND")));
				Schema->TryCreateConnection(DockedNowPin, FindPinCI(ClawDocked, TEXT("A"), EGPD_Input));
				Schema->TryCreateConnection(FindPinCI(NotColl, TEXT("ReturnValue"), EGPD_Output), FindPinCI(ClawDocked, TEXT("B"), EGPD_Input));
				Schema->TryCreateConnection(FindPinCI(ClawDocked, TEXT("ReturnValue"), EGPD_Output), FindPinCI(SaveTaxPres, TEXT("IsTaxShipPresent"), EGPD_Input));
			}
			LinkExec(Step3Exec, SaveTaxPres);

			// No per-second UpdateDockMedallion here any more: ReceiveTick already runs PatchClawPortraits every
			// PortraitFullScanFrames frames (and keeps ticking while paused, unlike this timer). Arrival goes through
			// DispatchActiveHouse -> ApplyHouseN -> UpdateDockMedallion, and departure calls it below.

			UK2Node_CallFunction* DockChanged = MakeCall(Graph, UKismetMathLibrary::StaticClass()->FindFunctionByName(TEXT("NotEqual_BoolBool")));
			Schema->TryCreateConnection(DockedNowPin, FindPinCI(DockChanged, TEXT("A"), EGPD_Input));
			Schema->TryCreateConnection(MakeVarGet(TEXT("WasShipDocked")), FindPinCI(DockChanged, TEXT("B"), EGPD_Input));

			UK2Node_IfThenElse* DockChgBr = MakeBranch();
			Schema->TryCreateConnection(FindPinCI(DockChanged, TEXT("ReturnValue"), EGPD_Output), DockChgBr->GetConditionPin());
			Step3Exec->MakeLinkTo(DockChgBr->GetExecPin());

			// Dock state changed!
			UEdGraphPin* ChgExec = DockChgBr->GetThenPin();
			UK2Node_VariableSet* SetWasDock = MakeVarSet(TEXT("WasShipDocked"));
			Schema->TryCreateConnection(DockedNowPin, FindPinCI(SetWasDock, TEXT("WasShipDocked"), EGPD_Input));
			LinkExec(ChgExec, SetWasDock);

			UK2Node_IfThenElse* ArrOrDepBr = MakeBranch();
			Schema->TryCreateConnection(DockedNowPin, ArrOrDepBr->GetConditionPin());
			ChgExec->MakeLinkTo(ArrOrDepBr->GetExecPin());

			// Tax Ship just DOCKED at harbor! Unlock livery, record LastPaidHouse, pin Envoy Card & log!
			UEdGraphPin* ArrExec = ArrOrDepBr->GetThenPin();
			UK2Node_VariableSet* UnlockLiv = MakeVarSet(TEXT("LiveryLockTicks"));
			Schema->TrySetDefaultValue(*FindPinCI(UnlockLiv, TEXT("LiveryLockTicks"), EGPD_Input), TEXT("0"));
			LinkExec(ArrExec, UnlockLiv);
			UK2Node_VariableSet* SetLpArr = MakeVarSet(TEXT("LastPaidHouse"));
			Schema->TryCreateConnection(MakeVarGet(TEXT("ActiveHouse")), FindPinCI(SetLpArr, TEXT("LastPaidHouse"), EGPD_Input));
			LinkExec(ArrExec, SetLpArr);
			{
				UK2Node_VariableSet* SetLpColl = MakeVarSet(TEXT("bLastPaidCollector"));
				Schema->TryCreateConnection(MakeVarGet(TEXT("bCollectorVisit")), FindPinCI(SetLpColl, TEXT("bLastPaidCollector"), EGPD_Input));
				LinkExec(ArrExec, SetLpColl);
			}
			EmitCallSelfEvt(ArrExec, TEXT("DispatchActiveHouse"));
			// No envoy notice on docking: the player already had it when this Claw was announced.
			EmitLog(Graph, Schema, ModApiClass, ArrExec, ApiPin, SelfPin, TEXT("[RoyalClaws] TAX_SHIP docked at harbor — Ship Livery & Dock Medallion active!"));

			// Tax Ship just DEPARTED! Lock livery for 25s while departing ships sail off, record LastPaidHouse, hide card & wait 15s before rotating!
			UEdGraphPin* DepExec = ArrOrDepBr->GetElsePin();
			UK2Node_VariableSet* LockLiv = MakeVarSet(TEXT("LiveryLockTicks"));
			Schema->TrySetDefaultValue(*FindPinCI(LockLiv, TEXT("LiveryLockTicks"), EGPD_Input), TEXT("25"));
			LinkExec(DepExec, LockLiv);
			UK2Node_VariableSet* SetLpDep = MakeVarSet(TEXT("LastPaidHouse"));
			Schema->TryCreateConnection(MakeVarGet(TEXT("ActiveHouse")), FindPinCI(SetLpDep, TEXT("LastPaidHouse"), EGPD_Input));
			LinkExec(DepExec, SetLpDep);
			{
				UK2Node_VariableSet* SetLpColl = MakeVarSet(TEXT("bLastPaidCollector"));
				Schema->TryCreateConnection(MakeVarGet(TEXT("bCollectorVisit")), FindPinCI(SetLpColl, TEXT("bLastPaidCollector"), EGPD_Input));
				LinkExec(DepExec, SetLpColl);
			}
			EmitCallSelfEvt(DepExec, TEXT("HideEnvoyCard"));
			UK2Node_VariableSet* ClearTaxPres = MakeVarSet(TEXT("IsTaxShipPresent"));
			Schema->TrySetDefaultValue(*FindPinCI(ClearTaxPres, TEXT("IsTaxShipPresent"), EGPD_Input), TEXT("false"));
			LinkExec(DepExec, ClearTaxPres);
			EmitCallSelfEvt(DepExec, TEXT("UpdateDockMedallion"));
			UK2Node_VariableSet* SetRotWait = MakeVarSet(TEXT("RotateWaitTicks"));
			Schema->TrySetDefaultValue(*FindPinCI(SetRotWait, TEXT("RotateWaitTicks"), EGPD_Input), TEXT("15"));
			LinkExec(DepExec, SetRotWait);
			EmitLog(Graph, Schema, ModApiClass, DepExec, ApiPin, SelfPin, TEXT("[RoyalClaws] TAX_SHIP departed harbor — rotating after reward prompt!"));

			// Dock state unchanged: if (!DockedNow && PreviewTicks > 0) -> decrement PreviewTicks; if == 0 -> HideEnvoyCard
			UEdGraphPin* IdleExec = DockChgBr->GetElsePin();
			UK2Node_IfThenElse* NotDockedBr = MakeBranch();
			Schema->TryCreateConnection(DockedNowPin, NotDockedBr->GetConditionPin());
			IdleExec->MakeLinkTo(NotDockedBr->GetExecPin());

			UEdGraphPin* CheckPrevExec = NotDockedBr->GetElsePin();
			UK2Node_CallFunction* PrevGt0 = MakeCall(Graph, UKismetMathLibrary::StaticClass()->FindFunctionByName(TEXT("Greater_IntInt")));
			Schema->TryCreateConnection(MakeVarGet(TEXT("PreviewTicks")), FindPinCI(PrevGt0, TEXT("A"), EGPD_Input));
			Schema->TrySetDefaultValue(*FindPinCI(PrevGt0, TEXT("B"), EGPD_Input), TEXT("0"));
			UK2Node_IfThenElse* PrevBr = MakeBranch();
			Schema->TryCreateConnection(FindPinCI(PrevGt0, TEXT("ReturnValue"), EGPD_Output), PrevBr->GetConditionPin());
			CheckPrevExec->MakeLinkTo(PrevBr->GetExecPin());

			UEdGraphPin* DecPrevExec = PrevBr->GetThenPin();
			UK2Node_CallFunction* SubPrev = MakeCall(Graph, UKismetMathLibrary::StaticClass()->FindFunctionByName(TEXT("Subtract_IntInt")));
			Schema->TryCreateConnection(MakeVarGet(TEXT("PreviewTicks")), FindPinCI(SubPrev, TEXT("A"), EGPD_Input));
			Schema->TrySetDefaultValue(*FindPinCI(SubPrev, TEXT("B"), EGPD_Input), TEXT("1"));
			UK2Node_VariableSet* SavePrev = MakeVarSet(TEXT("PreviewTicks"));
			Schema->TryCreateConnection(FindPinCI(SubPrev, TEXT("ReturnValue"), EGPD_Output), FindPinCI(SavePrev, TEXT("PreviewTicks"), EGPD_Input));
			LinkExec(DecPrevExec, SavePrev);

			UK2Node_CallFunction* PrevEq0 = MakeCall(Graph, UKismetMathLibrary::StaticClass()->FindFunctionByName(TEXT("EqualEqual_IntInt")));
			Schema->TryCreateConnection(MakeVarGet(TEXT("PreviewTicks")), FindPinCI(PrevEq0, TEXT("A"), EGPD_Input));
			Schema->TrySetDefaultValue(*FindPinCI(PrevEq0, TEXT("B"), EGPD_Input), TEXT("0"));
			UK2Node_IfThenElse* HidePrevBr = MakeBranch();
			Schema->TryCreateConnection(FindPinCI(PrevEq0, TEXT("ReturnValue"), EGPD_Output), HidePrevBr->GetConditionPin());
			DecPrevExec->MakeLinkTo(HidePrevBr->GetExecPin());
			UEdGraphPin* DoHideExec = HidePrevBr->GetThenPin();
			EmitCallSelfEvt(DoHideExec, TEXT("HideEnvoyCard"));
		}

		// --- The Claws' island missions (1.5): Lady Persiana (0), Admiral Birman (1), Baron Maine (2) ---
		// When a Claw's tax ship docks (IsTaxShipPresent with DisplayedHouse <c>, so single-Claw modes only ever offer that
		// Claw's) and the colony has bronze cannons (ArcoSystems.HasUnlock("unlock.bronzecannons")), the Claw offers a
		// mission: clear a random discovered pirate island, or, with none, claim a discovered empty ("neutral") island by
		// bringing a ship within one square of it. An island another Claw has asked for or holds is never offered. The
		// letter names the island and its square (written into rc.m<c>.letter at runtime with AddNewStrings) and the quest
		// is started with the game's dev_startQuest HUD action. Quest keys rotate (quest.rc.m<c>.<kind>.1..5) so a refused
		// offer can be made again: refused means the tracker has started the key but it is not among its active quests,
		// checked at that Claw's next visit. When the island is taken while the quest is active, it becomes the Claw's
		// port: SetFaction("whisker"), the trade personality rc.<claw>, the name "<island> (<Claw>)" (RcMissionRename_<c>
		// writes State.DisplayName), and the Claw's port flag (one wide banner on a crossbar) in place of the tall
		// quest flag. RegardMission_<c> = 5, and the OK-only report quest quest.rc.m<c>.report gives the hidden token
		// rc_m<c>_token, which completes the main quest through the game's own goal check (pirate rows give 20 gold
		// bars, empty rows none). Every load re-registers rc.<claw> on the port and raises its flag; a port is known by
		// its personality or its "(<Claw>)" name as well as by the mod save, so it comes back even if the mod save data
		// was lost (and the save is then repaired). Mod save keys: rc_m<c>_state (""/offered/done), rc_m<c>_target (island
		// ID), rc_m<c>_kind (pirate/empty), rc_m<c>_key, rc_m<c>_offers. Log prefix "[RoyalClaws] Mission <Claw>".
		// Dev builds only (ROYALCLAWS_DEV=1 at build time): mod option RoyalClaws-MissionTest "On" offers each Claw's
		// mission at the first check after a load without the ship or the cannons; the island must still really be taken.
		// Built inside a lambda, which compiles as its own function, so Main stays under the compiler's size limit (C4883).
		[&]()
		{
			UClass* IslandClass = nullptr;
			UClass* OceanClass = nullptr;
			UClass* PcPlayClass = nullptr;
			UClass* TrackerClass = nullptr;
			for (TObjectIterator<UClass> It; It; ++It)
			{
				const FString CN = It->GetName();
				if (CN == TEXT("NauticalIsland")) IslandClass = *It;
				else if (CN == TEXT("NauticalOcean")) OceanClass = *It;
				else if (CN == TEXT("PlayerController_Play")) PcPlayClass = *It;
				else if (CN == TEXT("QuestTracker")) TrackerClass = *It;
			}
			UScriptStruct* IslStateStruct = nullptr;
			UScriptStruct* PersStruct = nullptr;
			UScriptStruct* QuestStateStruct = nullptr;
			for (TObjectIterator<UScriptStruct> It; It; ++It)
			{
				if (It->GetName() == TEXT("NauticalIslandState")) IslStateStruct = *It;
				else if (It->GetName() == TEXT("NauticalIslandTradePersonality")) PersStruct = *It;
				else if (It->GetName() == TEXT("QuestBatchState")) QuestStateStruct = *It;
			}
			FProperty* StateProp = IslandClass ? FindFProperty<FProperty>(IslandClass, TEXT("State")) : nullptr;
			UFunction* FnSetDef = IslandClass ? IslandClass->FindFunctionByName(TEXT("SetTradePersonalityDefinition")) : nullptr;
			UFunction* FnSetPers = IslandClass ? IslandClass->FindFunctionByName(TEXT("SetTradePersonality")) : nullptr;
			UFunction* FnSetFaction = IslandClass ? IslandClass->FindFunctionByName(TEXT("SetFaction")) : nullptr;
			UFunction* FnGrid = OceanClass ? OceanClass->FindFunctionByName(TEXT("CalcMapGridFromWorld")) : nullptr;
			UFunction* FnLabel = OceanClass ? OceanClass->FindFunctionByName(TEXT("AssembleMapGridLabel")) : nullptr;
			UFunction* FnCell = OceanClass ? OceanClass->FindFunctionByName(TEXT("CalcWorldCellCenterFromMapGrid")) : nullptr;
			UFunction* FnHandle = PcPlayClass ? PcPlayClass->FindFunctionByName(TEXT("HandleHudAction")) : nullptr;
			UFunction* FnHasUnlock = ArcoSystemsClass->FindFunctionByName(TEXT("HasUnlock"));
			if (FnHasUnlock && !FnHasUnlock->HasAnyFunctionFlags(FUNC_BlueprintCallable | FUNC_BlueprintPure)) FnHasUnlock = nullptr;
			// The colony's stock of one resource (ArcoSystems.m_playerBank.GetResourceCount), as RcWeaselCheck reads it:
			// the survivors offer (1.5.2) is only made while the colony holds a Letter of Recommendation.
			UClass* SBankClass = nullptr;
			for (TObjectIterator<UClass> It; It; ++It) { if (It->GetName() == TEXT("PlayerBank")) { SBankClass = *It; break; } }
			FObjectProperty* SBankProp = CastField<FObjectProperty>(FindFProperty<FProperty>(ArcoSystemsClass, TEXT("m_playerBank")));
			UFunction* FnSResCount = SBankClass ? SBankClass->FindFunctionByName(TEXT("GetResourceCount")) : nullptr;
			UE_LOG(LogRoyalClawsBuild, Display, TEXT("[Survivors] bank=%d m_playerBank=%d GetResourceCount=%d"), SBankClass != nullptr, SBankProp != nullptr, FnSResCount != nullptr);
			FObjectProperty* OwningP = NauticalShipClass ? CastField<FObjectProperty>(FindFProperty<FProperty>(NauticalShipClass, TEXT("owningIsland"))) : nullptr;
			// Read-only Blueprint access to a ship's home island; the patched class dump carries the same flags into the cook.
			if (OwningP) OwningP->SetPropertyFlags(CPF_BlueprintVisible | CPF_BlueprintReadOnly);
			FObjectProperty* TrackerProp = nullptr;
			if (TrackerClass)
			{
				for (TFieldIterator<FObjectProperty> P(ArcoSystemsClass); P; ++P)
				{
					if (P->PropertyClass && P->PropertyClass->IsChildOf(TrackerClass)) { TrackerProp = *P; break; }
				}
			}
			if (TrackerProp && !TrackerProp->HasAnyPropertyFlags(CPF_BlueprintVisible)) TrackerProp = nullptr;
			FProperty* StartedProp = TrackerClass ? FindFProperty<FProperty>(TrackerClass, TEXT("m_startedQuests")) : nullptr;
			FProperty* ActiveProp = TrackerClass ? FindFProperty<FProperty>(TrackerClass, TEXT("m_activeQuests")) : nullptr;
			const bool bStartedSet = TrackerProp && CastField<FSetProperty>(StartedProp) && StartedProp->HasAnyPropertyFlags(CPF_BlueprintVisible);
			const bool bActiveMap = TrackerProp && CastField<FMapProperty>(ActiveProp) && ActiveProp->HasAnyPropertyFlags(CPF_BlueprintVisible) && QuestStateStruct;
			const bool bReady = IslandClass && OceanClass && IslStateStruct && PersStruct && StateProp && FnSetDef && FnSetPers && FnSetFaction
				&& FnGrid && FnLabel && FnCell && FnHandle && HudActionStruct && GLocApi.CanReadWords()
				&& FlagClasses[0] && FlagClasses[1] && FlagClasses[2] && PortFlagClasses[0] && PortFlagClasses[1] && PortFlagClasses[2];
			UE_LOG(LogRoyalClawsBuild, Display, TEXT("[Mission] island=%d ocean=%d state=%d personality=%d setters=%d/%d/%d grid=%d/%d/%d hud=%d flag=%d words=%d hasUnlock=%d owningIsland=%d started=%d active=%d -> %s"),
				IslandClass != nullptr, OceanClass != nullptr, StateProp != nullptr, PersStruct != nullptr, FnSetDef != nullptr, FnSetPers != nullptr, FnSetFaction != nullptr,
				FnGrid != nullptr, FnLabel != nullptr, FnCell != nullptr, FnHandle != nullptr, FlagClasses[0] && FlagClasses[1] && FlagClasses[2] && PortFlagClasses[0] && PortFlagClasses[1] && PortFlagClasses[2], GLocApi.CanReadWords() ? 1 : 0,
				FnHasUnlock != nullptr, OwningP != nullptr, bStartedSet ? 1 : 0, bActiveMap ? 1 : 0, bReady ? TEXT("built") : TEXT("SKIPPED"));

			if (bReady)
			{
				// The State is written back by RcMissionRename, so it and its members are writable here; the patched class
				// dump (scripts/patch_jmap_island.py) carries the same flags into the cook.
				StateProp->SetPropertyFlags(CPF_BlueprintVisible);
				StateProp->ClearPropertyFlags(CPF_BlueprintReadOnly | CPF_EditConst);
				IslStateStruct->SetMetaData(TEXT("BlueprintType"), TEXT("true"));
				for (TFieldIterator<FProperty> It(IslStateStruct); It; ++It)
				{
					It->SetPropertyFlags(CPF_BlueprintVisible);
					It->ClearPropertyFlags(CPF_BlueprintReadOnly | CPF_EditConst);
				}
				PersStruct->SetMetaData(TEXT("BlueprintType"), TEXT("true"));
				for (TFieldIterator<FProperty> It(PersStruct); It; ++It)
				{
					It->SetPropertyFlags(CPF_BlueprintVisible);
					It->ClearPropertyFlags(CPF_BlueprintReadOnly);
				}

				// Never offer a good the game has switched off (Category drygoods_disabled: teaset, chainshot_cannonball and so
				// on): no warehouse takes it, so the ship that bought it can never be unloaded (Discord, 1 Jan 2027).
				// Each Claw's port: what it offers the colony and what it wants (volume 99 and margin 0.1, as miner.basic).
				// Step 5: each port also sells its Claw's drink and buys its main ingredient (Persiana berries, Birman flax, Maine wheat).
				struct FRcMissionClaw { const TCHAR* Name; const TCHAR* Pers; const TCHAR* Note; TArray<const TCHAR*> Offers; TArray<const TCHAR*> Wants; };
				const FRcMissionClaw MissionClaws[3] = {
					{ TEXT("Persiana"), TEXT("rc.persiana"), TEXT("Royal Claws: Lady Persiana's atelier"),
						{ TEXT("bedding"), TEXT("furniture"), TEXT("clothes"), TEXT("finetea"), TEXT("rc_persianawine") },
						{ TEXT("goldbar"), TEXT("cotton"), TEXT("tealeaves"), TEXT("wood"), TEXT("flax"), TEXT("berries") } },
					{ TEXT("Birman"), TEXT("rc.birman"), TEXT("Royal Claws: Admiral Birman's dockyard"),
						{ TEXT("iron_cannonball"), TEXT("stone_cannonball"), TEXT("bronze_cannonball"), TEXT("sail"), TEXT("rope"), TEXT("cannonframes"), TEXT("rc_admiraltygin") },
						{ TEXT("goldbar"), TEXT("ironore"), TEXT("stone"), TEXT("flax"), TEXT("wood") } },
					{ TEXT("Maine"), TEXT("rc.maine"), TEXT("Royal Claws: Baron Maine's foundry"),
						{ TEXT("bronze"), TEXT("steel"), TEXT("ironbar"), TEXT("steelplates"), TEXT("rc_mainerbeer") },
						{ TEXT("ironore"), TEXT("copperore"), TEXT("tinore"), TEXT("coal"), TEXT("goldbar"), TEXT("wheat") } },
				};
				const bool bDevMission = RcDevOptions();
				UE_LOG(LogRoyalClawsBuild, Display, TEXT("[Mission] test mode option %s"), bDevMission ? TEXT("built (dev build)") : TEXT("left out (release build)"));
				for (int32 MC = 0; MC < 3; ++MC)
				{
				const int32 MB = Graph->Nodes.Num();
				auto VN = [MC](const TCHAR* B) { return FString::Printf(TEXT("%s_%d"), B, MC); };
				const FRcMissionClaw& MCfg = MissionClaws[MC];
				auto KeyN = [MC](const TCHAR* Pattern) { return FString(Pattern).Replace(TEXT("%d"), *FString::FromInt(MC)); };
				auto Out = [&](UK2Node* N) -> UEdGraphPin* { return FindPinCI(N, TEXT("ReturnValue"), EGPD_Output); };
				auto Lit = [&](const FString& S) -> UEdGraphPin* {
					UK2Node_CallFunction* C = MakeCall(Graph, UKismetStringLibrary::StaticClass()->FindFunctionByName(TEXT("Concat_StrStr")));
					Schema->TrySetDefaultValue(*FindPinCI(C, TEXT("A"), EGPD_Input), S);
					return Out(C);
				};
				auto Cat = [&](UEdGraphPin* A, UEdGraphPin* B) -> UEdGraphPin* {
					UK2Node_CallFunction* C = MakeCall(Graph, UKismetStringLibrary::StaticClass()->FindFunctionByName(TEXT("Concat_StrStr")));
					Schema->TryCreateConnection(A, FindPinCI(C, TEXT("A"), EGPD_Input));
					Schema->TryCreateConnection(B, FindPinCI(C, TEXT("B"), EGPD_Input));
					return Out(C);
				};
				auto Conv = [&](UClass* Lib, const TCHAR* FnName, const TCHAR* Arg, UEdGraphPin* In) -> UEdGraphPin* {
					UK2Node_CallFunction* C = MakeCall(Graph, Lib->FindFunctionByName(FnName));
					if (!Schema->TryCreateConnection(In, FindPinCI(C, Arg, EGPD_Input))) UE_LOG(LogRoyalClawsBuild, Warning, TEXT("[Mission] could not wire %s.%s"), FnName, Arg);
					return Out(C);
				};
				auto NameS = [&](UEdGraphPin* P) { return Conv(UKismetStringLibrary::StaticClass(), TEXT("Conv_NameToString"), TEXT("InName"), P); };
				auto StrName = [&](UEdGraphPin* P) { return Conv(UKismetStringLibrary::StaticClass(), TEXT("Conv_StringToName"), TEXT("InString"), P); };
				auto IntS = [&](UEdGraphPin* P) { return Conv(UKismetStringLibrary::StaticClass(), TEXT("Conv_IntToString"), TEXT("InInt"), P); };
				auto DblS = [&](UEdGraphPin* P) { return Conv(UKismetStringLibrary::StaticClass(), TEXT("Conv_DoubleToString"), TEXT("InDouble"), P); };
				auto BoolS = [&](UEdGraphPin* P) { return Conv(UKismetStringLibrary::StaticClass(), TEXT("Conv_BoolToString"), TEXT("InBool"), P); };
				auto StrInt = [&](UEdGraphPin* P) { return Conv(UKismetStringLibrary::StaticClass(), TEXT("Conv_StringToInt"), TEXT("InString"), P); };
				auto NotB = [&](UEdGraphPin* B) { return Conv(UKismetMathLibrary::StaticClass(), TEXT("Not_PreBool"), TEXT("A"), B); };
				auto Line = [&](std::initializer_list<TPair<const TCHAR*, UEdGraphPin*>> Parts) -> UEdGraphPin* {
					UEdGraphPin* Res = nullptr;
					for (const TPair<const TCHAR*, UEdGraphPin*>& Part : Parts)
					{
						UEdGraphPin* Piece = Cat(Lit(Part.Key), Part.Value);
						Res = Res ? Cat(Res, Piece) : Piece;
					}
					return Res;
				};
				auto StrEq = [&](UEdGraphPin* A, UEdGraphPin* B, const TCHAR* BLit) -> UEdGraphPin* {
					UK2Node_CallFunction* C = MakeCall(Graph, UKismetStringLibrary::StaticClass()->FindFunctionByName(TEXT("EqualEqual_StriStri")));
					Schema->TryCreateConnection(A, FindPinCI(C, TEXT("A"), EGPD_Input));
					if (B) Schema->TryCreateConnection(B, FindPinCI(C, TEXT("B"), EGPD_Input));
					else Schema->TrySetDefaultValue(*FindPinCI(C, TEXT("B"), EGPD_Input), BLit);
					return Out(C);
				};
				auto BoolOp = [&](const TCHAR* FnName, UEdGraphPin* A, UEdGraphPin* B) -> UEdGraphPin* {
					UK2Node_CallFunction* C = MakeCall(Graph, UKismetMathLibrary::StaticClass()->FindFunctionByName(FnName));
					Schema->TryCreateConnection(A, FindPinCI(C, TEXT("A"), EGPD_Input));
					Schema->TryCreateConnection(B, FindPinCI(C, TEXT("B"), EGPD_Input));
					return Out(C);
				};
				auto IntOp = [&](const TCHAR* FnName, UEdGraphPin* A, const TCHAR* BLit) -> UEdGraphPin* {
					UK2Node_CallFunction* C = MakeCall(Graph, UKismetMathLibrary::StaticClass()->FindFunctionByName(FnName));
					Schema->TryCreateConnection(A, FindPinCI(C, TEXT("A"), EGPD_Input));
					Schema->TrySetDefaultValue(*FindPinCI(C, TEXT("B"), EGPD_Input), BLit);
					return Out(C);
				};
				auto Repl = [&](UEdGraphPin* Src, const TCHAR* From, UEdGraphPin* To) -> UEdGraphPin* {
					UK2Node_CallFunction* C = MakeCall(Graph, UKismetStringLibrary::StaticClass()->FindFunctionByName(TEXT("Replace")));
					Schema->TryCreateConnection(Src, FindPinCI(C, TEXT("SourceString"), EGPD_Input));
					Schema->TrySetDefaultValue(*FindPinCI(C, TEXT("From"), EGPD_Input), From);
					Schema->TryCreateConnection(To, FindPinCI(C, TEXT("To"), EGPD_Input));
					return Out(C);
				};
				auto CastPure = [&](UEdGraphPin* Obj, UClass* Cls) -> UEdGraphPin* {
					UK2Node_DynamicCast* C = NewObject<UK2Node_DynamicCast>(Graph);
					C->TargetType = Cls;
					Graph->AddNode(C, false, false);
					C->CreateNewGuid();
					C->PostPlacedNewNode();
					C->SetPurity(true);
					C->AllocateDefaultPins();
					Schema->TryCreateConnection(Obj, FindPinCI(C, UEdGraphSchema_K2::PN_ObjectToCast.ToString(), EGPD_Input));
					for (UEdGraphPin* P : C->Pins) { if (P && P->Direction == EGPD_Output && P->PinType.PinCategory == UEdGraphSchema_K2::PC_Object) return P; }
					check(false);
					return nullptr;
				};
				auto StartsWithS = [&](UEdGraphPin* Src, const TCHAR* Prefix) -> UEdGraphPin* {
					UK2Node_CallFunction* C = MakeCall(Graph, UKismetStringLibrary::StaticClass()->FindFunctionByName(TEXT("StartsWith")));
					Schema->TryCreateConnection(Src, FindPinCI(C, TEXT("SourceString"), EGPD_Input));
					Schema->TrySetDefaultValue(*FindPinCI(C, TEXT("InPrefix"), EGPD_Input), Prefix);
					return Out(C);
				};
				auto EndsWithP = [&](UEdGraphPin* Src, UEdGraphPin* Suffix) -> UEdGraphPin* {
					UK2Node_CallFunction* C = MakeCall(Graph, UKismetStringLibrary::StaticClass()->FindFunctionByName(TEXT("EndsWith")));
					Schema->TryCreateConnection(Src, FindPinCI(C, TEXT("SourceString"), EGPD_Input));
					Schema->TryCreateConnection(Suffix, FindPinCI(C, TEXT("InSuffix"), EGPD_Input));
					return Out(C);
				};
				auto Valid = [&](UEdGraphPin* Obj) { return Conv(UKismetSystemLibrary::StaticClass(), TEXT("IsValid"), TEXT("Object"), Obj); };
				auto ActorLoc = [&](UEdGraphPin* ActorPin) -> UEdGraphPin* {
					UK2Node_CallFunction* C = MakeCall(Graph, AActor::StaticClass()->FindFunctionByName(TEXT("K2_GetActorLocation")));
					Schema->TryCreateConnection(ActorPin, FindPinCI(C, UEdGraphSchema_K2::PN_Self.ToString(), EGPD_Input));
					return Out(C);
				};
				auto SetVarPin = [&](UEdGraphPin*& Exec, const TCHAR* Var, UEdGraphPin* Val) {
					UK2Node_VariableSet* S = MakeVarSet(Var);
					if (Val) Schema->TryCreateConnection(Val, FindPinCI(S, Var, EGPD_Input));
					LinkExec(Exec, S);
				};
				auto SetVarLit = [&](UEdGraphPin*& Exec, const TCHAR* Var, const TCHAR* Val) {
					UK2Node_VariableSet* S = MakeVarSet(Var);
					Schema->TrySetDefaultValue(*FindPinCI(S, Var, EGPD_Input), Val);
					LinkExec(Exec, S);
				};
				auto IfThen = [&](UEdGraphPin*& Exec, UEdGraphPin* Cond, TFunctionRef<void(UEdGraphPin*&)> Yes, TFunctionRef<void(UEdGraphPin*&)> No) {
					UK2Node_IfThenElse* Br = MakeBranch();
					Schema->TryCreateConnection(Cond, Br->GetConditionPin());
					Exec->MakeLinkTo(Br->GetExecPin());
					UEdGraphPin* T = Br->GetThenPin();
					UEdGraphPin* E = Br->GetElsePin();
					Yes(T);
					No(E);
					UK2Node_VariableSet* M = MakeMergeSink();
					UEdGraphPin* MIn = FindPinCI(M, UEdGraphSchema_K2::PN_Execute.ToString(), EGPD_Input);
					T->MakeLinkTo(MIn);
					E->MakeLinkTo(MIn);
					Exec = FindPinCI(M, UEdGraphSchema_K2::PN_Then.ToString(), EGPD_Output);
				};
				auto NoOp = [](UEdGraphPin*&) {};
				auto ArrLen = [&](UEdGraphPin* Arr) -> UEdGraphPin* {
					UK2Node_CallArrayFunction* L = MakeArrayFn(TEXT("Array_Length"));
					Schema->TryCreateConnection(Arr, FindPinCI(L, TEXT("TargetArray"), EGPD_Input));
					return Out(L);
				};
				auto SetTimerOn = [&](UEdGraphPin*& Exec, UEdGraphPin* SelfPin, const TCHAR* FnName, const TCHAR* Secs, bool bLoop) {
					UK2Node_CallFunction* T = MakeCall(Graph, UKismetSystemLibrary::StaticClass()->FindFunctionByName(TEXT("K2_SetTimer")));
					Schema->TryCreateConnection(SelfPin, FindPinCI(T, TEXT("Object"), EGPD_Input));
					Schema->TrySetDefaultValue(*FindPinCI(T, TEXT("FunctionName"), EGPD_Input), FnName);
					Schema->TrySetDefaultValue(*FindPinCI(T, TEXT("Time"), EGPD_Input), Secs);
					Schema->TrySetDefaultValue(*FindPinCI(T, TEXT("bLooping"), EGPD_Input), bLoop ? TEXT("true") : TEXT("false"));
					LinkExec(Exec, T);
				};
				// The island's State, broken into its members (a fresh read each call).
				auto StateOf = [&](UEdGraphPin* ActorPin) -> UK2Node_BreakStruct* {
					UK2Node_VariableGet* G = NewObject<UK2Node_VariableGet>(Graph);
					G->VariableReference.SetExternalMember(StateProp->GetFName(), IslandClass);
					Graph->AddNode(G, false, false);
					G->CreateNewGuid();
					G->PostPlacedNewNode();
					G->AllocateDefaultPins();
					Schema->TryCreateConnection(CastPure(ActorPin, IslandClass), G->FindPin(UEdGraphSchema_K2::PN_Self, EGPD_Input));
					UK2Node_BreakStruct* B = NewObject<UK2Node_BreakStruct>(Graph);
					B->StructType = IslStateStruct;
					B->bMadeAfterOverridePinRemoval = true;
					Graph->AddNode(B, false, false);
					B->CreateNewGuid();
					B->PostPlacedNewNode();
					B->AllocateDefaultPins();
					UEdGraphPin* In = nullptr;
					for (UEdGraphPin* P : B->Pins) { if (P && P->Direction == EGPD_Input && P->PinType.PinCategory == UEdGraphSchema_K2::PC_Struct) { In = P; break; } }
					UEdGraphPin* SOut = G->FindPin(StateProp->GetFName(), EGPD_Output);
					if (!In || !SOut || !Schema->TryCreateConnection(SOut, In)) UE_LOG(LogRoyalClawsBuild, Warning, TEXT("[Mission] could not break the island State"));
					return B;
				};
				auto Field = [&](UEdGraphPin* Isl, const TCHAR* Name) -> UEdGraphPin* {
					UEdGraphPin* P = FindPinCI(StateOf(Isl), Name, EGPD_Output);
					if (!P) UE_LOG(LogRoyalClawsBuild, Warning, TEXT("[Mission] island state member %s has no pin"), Name);
					return P;
				};
				auto IdOf = [&](UEdGraphPin* Isl) { return IntS(Field(Isl, TEXT("ID"))); };
				auto FactionOf = [&](UEdGraphPin* Isl) { return NameS(Field(Isl, TEXT("faction"))); };
				// The map square label of an actor ("I17"), from the ocean in RcMOcean.
				auto GridLabel = [&](UEdGraphPin*& Exec, UEdGraphPin* ActorPin) -> UEdGraphPin* {
					UK2Node_CallFunction* G = MakeCall(Graph, FnGrid);
					Schema->TryCreateConnection(CastPure(MakeVarGet(*VN(TEXT("RcMOcean"))), OceanClass), FindPinCI(G, UEdGraphSchema_K2::PN_Self.ToString(), EGPD_Input));
					Schema->TryCreateConnection(ActorLoc(ActorPin), FindPinCI(G, TEXT("worldLoc"), EGPD_Input));
					if (G->FindPin(UEdGraphSchema_K2::PN_Execute)) LinkExec(Exec, G);
					UK2Node_CallFunction* L = MakeCall(Graph, FnLabel);
					Schema->TryCreateConnection(CastPure(MakeVarGet(*VN(TEXT("RcMOcean"))), OceanClass), FindPinCI(L, UEdGraphSchema_K2::PN_Self.ToString(), EGPD_Input));
					Schema->TryCreateConnection(Out(G), FindPinCI(L, TEXT("gridLoc"), EGPD_Input));
					if (L->FindPin(UEdGraphSchema_K2::PN_Execute)) LinkExec(Exec, L);
					return Out(L);
				};
				// One island as text for the log: display name, id, owner, square, discovered, personality.
				auto IslandLine = [&](UEdGraphPin*& Exec, UEdGraphPin* Isl) -> UEdGraphPin* {
					UEdGraphPin* Sq = GridLabel(Exec, Isl);
					return Line({ { TEXT("'"), Field(Isl, TEXT("DisplayName")) }, { TEXT("' id="), IdOf(Isl) }, { TEXT(" owner="), FactionOf(Isl) },
						{ TEXT(" square="), Sq }, { TEXT(" discovered="), BoolS(Field(Isl, TEXT("isKnownIsland"))) },
						{ TEXT(" personality="), NameS(Field(Isl, TEXT("personalityId"))) } });
				};
				auto FindIslands = [&](UEdGraphPin*& Exec, UEdGraphPin* SelfPin) {
					UK2Node_CallFunction* GetAll = MakeCall(Graph, UGameplayStatics::StaticClass()->FindFunctionByName(TEXT("GetAllActorsOfClass")));
					Schema->TryCreateConnection(SelfPin, FindPinCI(GetAll, TEXT("WorldContextObject"), EGPD_Input));
					FindPinCI(GetAll, TEXT("ActorClass"), EGPD_Input)->DefaultObject = IslandClass;
					LinkExec(Exec, GetAll);
					SetVarPin(Exec, *VN(TEXT("RcMIslands")), FindPinCI(GetAll, TEXT("OutActors"), EGPD_Output));
					UK2Node_CallFunction* GetOcean = MakeCall(Graph, UGameplayStatics::StaticClass()->FindFunctionByName(TEXT("GetActorOfClass")));
					Schema->TryCreateConnection(SelfPin, FindPinCI(GetOcean, TEXT("WorldContextObject"), EGPD_Input));
					FindPinCI(GetOcean, TEXT("ActorClass"), EGPD_Input)->DefaultObject = OceanClass;
					if (GetOcean->FindPin(UEdGraphSchema_K2::PN_Execute)) LinkExec(Exec, GetOcean);
					SetVarPin(Exec, *VN(TEXT("RcMOcean")), Out(GetOcean));
				};
				auto ReadSave = [&](UEdGraphPin*& Exec, UEdGraphPin* ApiPin, UEdGraphPin* SelfPin, const TCHAR* Key) -> UEdGraphPin* {
					UK2Node_CallFunction* R = MakeModApiCall(Graph, ModApiClass, TEXT("ReadModSaveData"), ApiPin, SelfPin);
					Schema->TrySetDefaultValue(*FindPinCI(R, TEXT("modId"), EGPD_Input), TEXT("RoyalClaws"));
					Schema->TrySetDefaultValue(*FindPinCI(R, TEXT("Key"), EGPD_Input), Key);
					Schema->TrySetDefaultValue(*FindPinCI(R, TEXT("fallbackValue"), EGPD_Input), TEXT(""));
					LinkExec(Exec, R);
					return Out(R);
				};
				auto WriteSave = [&](UEdGraphPin*& Exec, UEdGraphPin* ApiPin, UEdGraphPin* SelfPin, const TCHAR* Key, UEdGraphPin* Val, const TCHAR* ValLit) {
					UK2Node_CallFunction* W = MakeModApiCall(Graph, ModApiClass, TEXT("WriteModSaveData"), ApiPin, SelfPin);
					Schema->TrySetDefaultValue(*FindPinCI(W, TEXT("modId"), EGPD_Input), TEXT("RoyalClaws"));
					Schema->TrySetDefaultValue(*FindPinCI(W, TEXT("Key"), EGPD_Input), Key);
					if (Val) Schema->TryCreateConnection(Val, FindPinCI(W, TEXT("Value"), EGPD_Input));
					else Schema->TrySetDefaultValue(*FindPinCI(W, TEXT("Value"), EGPD_Input), ValLit);
					LinkExec(Exec, W);
				};
				auto MLog = [&](UEdGraphPin*& Exec, UEdGraphPin* ApiPin, UEdGraphPin* SelfPin, const TCHAR* Prefix, UEdGraphPin* Val) {
					EmitLogPin(Graph, Schema, ModApiClass, Exec, ApiPin, SelfPin, FString::Printf(TEXT("[RoyalClaws] Mission %s "), MCfg.Name) + Prefix, Val);
				};
				auto MLogText = [&](UEdGraphPin*& Exec, UEdGraphPin* ApiPin, UEdGraphPin* SelfPin, const TCHAR* Msg) {
					EmitLog(Graph, Schema, ModApiClass, Exec, ApiPin, SelfPin, FString::Printf(TEXT("[RoyalClaws] Mission %s "), MCfg.Name) + Msg);
				};
				auto Word = [&](UEdGraphPin*& Exec, UEdGraphPin* SelfPin, UEdGraphPin* KeyStr) -> UEdGraphPin* {
					UEdGraphPin* Lm = EmitGetLocManager(Graph, Schema, Exec, SelfPin);
					UK2Node_CallFunction* N = EmitLocManagerCall(Graph, Schema, GLocApi.GetWordFromKey, Lm, SelfPin, Exec);
					if (UEdGraphPin* KP = FindParamPin(N, { UEdGraphSchema_K2::PC_Name, UEdGraphSchema_K2::PC_String }))
						Schema->TryCreateConnection(ConvertStringLike(Graph, Schema, KeyStr, KP->PinType.PinCategory), KP);
					return ConvertStringLike(Graph, Schema, FindFirstOutputDataPin(N), UEdGraphSchema_K2::PC_String);
				};
				auto GetSys = [&](UEdGraphPin*& Exec, UEdGraphPin* SelfPin) -> UEdGraphPin* {
					UK2Node_CallFunction* G = MakeCall(Graph, UGameplayStatics::StaticClass()->FindFunctionByName(TEXT("GetActorOfClass")));
					Schema->TryCreateConnection(SelfPin, FindPinCI(G, TEXT("WorldContextObject"), EGPD_Input));
					FindPinCI(G, TEXT("ActorClass"), EGPD_Input)->DefaultObject = ArcoSystemsClass;
					if (G->FindPin(UEdGraphSchema_K2::PN_Execute)) LinkExec(Exec, G);
					return CastPure(Out(G), ArcoSystemsClass);
				};
				auto GetMember = [&](UEdGraphPin* Obj, FProperty* Prop, UClass* Owner) -> UEdGraphPin* {
					UK2Node_VariableGet* N = NewObject<UK2Node_VariableGet>(Graph);
					N->VariableReference.SetExternalMember(Prop->GetFName(), Owner);
					Graph->AddNode(N, false, false);
					N->CreateNewGuid();
					N->PostPlacedNewNode();
					N->AllocateDefaultPins();
					if (UEdGraphPin* Self = N->FindPin(UEdGraphSchema_K2::PN_Self, EGPD_Input)) Schema->TryCreateConnection(Obj, Self);
					return N->FindPin(Prop->GetFName(), EGPD_Output);
				};
				// ArcoSystems.HasUnlock(Key), or nullptr if the call is missing.
				auto HasUnlockKey = [&](UEdGraphPin*& Exec, UEdGraphPin* SelfPin, const TCHAR* Key) -> UEdGraphPin* {
					if (!FnHasUnlock) return nullptr;
					UEdGraphPin* Sys = GetSys(Exec, SelfPin);
					UK2Node_CallFunction* N = MakeCall(Graph, FnHasUnlock);
					if (UEdGraphPin* Self = N->FindPin(UEdGraphSchema_K2::PN_Self, EGPD_Input)) Schema->TryCreateConnection(Sys, Self);
					// The name is passed by reference, so it is wired from a node, not set as a default.
					for (UEdGraphPin* P : N->Pins)
					{
						if (P && P->Direction == EGPD_Input && P->PinType.PinCategory == UEdGraphSchema_K2::PC_Name)
							Schema->TryCreateConnection(StrName(Lit(Key)), P);
						else if (P && P->Direction == EGPD_Input && P->PinType.PinCategory == UEdGraphSchema_K2::PC_String)
							Schema->TryCreateConnection(Lit(Key), P);
					}
					if (N->FindPin(UEdGraphSchema_K2::PN_Execute)) LinkExec(Exec, N);
					for (UEdGraphPin* P : N->Pins) { if (P && P->Direction == EGPD_Output && P->PinType.PinCategory == UEdGraphSchema_K2::PC_Boolean) return P; }
					return nullptr;
				};
				// HasUnlock("unlock.bronzecannons"): the island missions' gate.
				auto HasCannons = [&](UEdGraphPin*& Exec, UEdGraphPin* SelfPin) -> UEdGraphPin* { return HasUnlockKey(Exec, SelfPin, TEXT("unlock.bronzecannons")); };
				// Whether the quest tracker has started the quest in KeyVar (refused, unanswered, active or done), or nullptr.
				auto KeyStarted = [&](UEdGraphPin*& Exec, UEdGraphPin* SelfPin, const TCHAR* KeyVar = TEXT("RcMKey")) -> UEdGraphPin* {
					if (!bStartedSet) return nullptr;
					UEdGraphPin* Tracker = GetMember(GetSys(Exec, SelfPin), TrackerProp, ArcoSystemsClass);
					UK2Node_CallFunction* Has = MakeCall(Graph, UBlueprintSetLibrary::StaticClass()->FindFunctionByName(TEXT("Set_Contains")));
					UEdGraphPin* SetIn = FindPinCI(Has, TEXT("TargetSet"), EGPD_Input);
					Schema->TryCreateConnection(GetMember(Tracker, StartedProp, TrackerClass), SetIn);
					Has->PinConnectionListChanged(SetIn);
					UEdGraphPin* Item = FindPinCI(Has, TEXT("ItemToFind"), EGPD_Input);
					if (!Item || Item->PinType.PinCategory == UEdGraphSchema_K2::PC_Wildcard)
					{
						UE_LOG(LogRoyalClawsBuild, Warning, TEXT("[Mission] Set_Contains kept a wildcard pin: started check skipped"));
						return nullptr;
					}
					Schema->TryCreateConnection(StrName(MakeVarGet(*VN(KeyVar))), Item);
					return Out(Has);
				};
				// ActVar = the quest in KeyVar is among the tracker's active quests (accepted, not finished).
				auto CheckActive = [&](UEdGraphPin*& Exec, UEdGraphPin* SelfPin, const TCHAR* KeyVar = TEXT("RcMKey"), const TCHAR* ActVar = TEXT("bRcMActive")) -> bool {
					SetVarLit(Exec, *VN(ActVar), TEXT("false"));
					if (!bActiveMap) return false;
					UEdGraphPin* Tracker = GetMember(GetSys(Exec, SelfPin), TrackerProp, ArcoSystemsClass);
					UK2Node_CallFunction* Vals = MakeCall(Graph, UBlueprintMapLibrary::StaticClass()->FindFunctionByName(TEXT("Map_Values")));
					UEdGraphPin* MapIn = FindPinCI(Vals, TEXT("TargetMap"), EGPD_Input);
					Schema->TryCreateConnection(GetMember(Tracker, ActiveProp, TrackerClass), MapIn);
					Vals->PinConnectionListChanged(MapIn);
					UEdGraphPin* ValsOut = FindPinCI(Vals, TEXT("Values"), EGPD_Output);
					if (!ValsOut || ValsOut->PinType.PinCategory == UEdGraphSchema_K2::PC_Wildcard)
					{
						UE_LOG(LogRoyalClawsBuild, Warning, TEXT("[Mission] Map_Values kept a wildcard pin: active check skipped"));
						return false;
					}
					if (Vals->FindPin(UEdGraphSchema_K2::PN_Execute)) LinkExec(Exec, Vals);
					SetVarPin(Exec, *VN(TEXT("RcMQStates")), ValsOut);
					EmitForEachVarArray(Exec, *VN(TEXT("RcMQStates")), *VN(TEXT("RcMJ")), [&](UEdGraphPin*& QExec, UEdGraphPin* QState) {
						UK2Node_BreakStruct* B = NewObject<UK2Node_BreakStruct>(Graph);
						B->StructType = QuestStateStruct;
						B->bMadeAfterOverridePinRemoval = true;
						Graph->AddNode(B, false, false);
						B->CreateNewGuid();
						B->PostPlacedNewNode();
						B->AllocateDefaultPins();
						for (UEdGraphPin* P : B->Pins) { if (P && P->Direction == EGPD_Input) { Schema->TryCreateConnection(QState, P); break; } }
						UEdGraphPin* DefKey = FindPinCI(B, TEXT("questDefKey"), EGPD_Output);
						if (!DefKey) { UE_LOG(LogRoyalClawsBuild, Warning, TEXT("[Mission] QuestBatchState has no questDefKey pin")); return; }
						IfThen(QExec, StrEq(NameS(DefKey), MakeVarGet(*VN(KeyVar)), nullptr), [&](UEdGraphPin*& YExec) {
							SetVarLit(YExec, *VN(ActVar), TEXT("true"));
						}, NoOp);
					});
					return true;
				};
				// The game's dev_startQuest HUD action on player controller 0, for a quest key in a string pin.
				auto StartQuest = [&](UEdGraphPin*& Exec, UEdGraphPin* ApiPin, UEdGraphPin* SelfPin, TFunctionRef<UEdGraphPin*()> KeyStr) {
					UK2Node_CallFunction* GetPc = MakeCall(Graph, UGameplayStatics::StaticClass()->FindFunctionByName(TEXT("GetPlayerController")));
					Schema->TryCreateConnection(SelfPin, FindPinCI(GetPc, TEXT("WorldContextObject"), EGPD_Input));
					Schema->TrySetDefaultValue(*FindPinCI(GetPc, TEXT("PlayerIndex"), EGPD_Input), TEXT("0"));
					UEdGraphPin* PcPin = CastPure(Out(GetPc), PcPlayClass);
					IfThen(Exec, Valid(PcPin), [&](UEdGraphPin*& VExec) {
						UK2Node_MakeStruct* MakeHud = NewObject<UK2Node_MakeStruct>(Graph);
						MakeHud->StructType = HudActionStruct;
						MakeHud->bMadeAfterOverridePinRemoval = true;
						Graph->AddNode(MakeHud, false, false);
						MakeHud->CreateNewGuid();
						MakeHud->PostPlacedNewNode();
						MakeHud->AllocateDefaultPins();
						if (UEdGraphPin* A = FindPinCI(MakeHud, TEXT("action"), EGPD_Input)) Schema->TrySetDefaultValue(*A, TEXT("dev_startQuest"));
						if (UEdGraphPin* PN = FindPinCI(MakeHud, TEXT("paramName"), EGPD_Input)) Schema->TryCreateConnection(StrName(KeyStr()), PN);
						if (UEdGraphPin* PS = FindPinCI(MakeHud, TEXT("paramString"), EGPD_Input)) Schema->TryCreateConnection(KeyStr(), PS);
						UEdGraphPin* HudOut = nullptr;
						for (UEdGraphPin* P : MakeHud->Pins) { if (P && P->Direction == EGPD_Output) { HudOut = P; break; } }
						UK2Node_CallFunction* Call = MakeCall(Graph, FnHandle);
						Schema->TryCreateConnection(PcPin, Call->FindPin(UEdGraphSchema_K2::PN_Self, EGPD_Input));
						for (UEdGraphPin* P : Call->Pins)
						{
							if (P && P->Direction == EGPD_Input && P->PinType.PinCategory == UEdGraphSchema_K2::PC_Struct && P->PinType.PinSubCategoryObject == HudActionStruct)
							{
								Schema->TryCreateConnection(HudOut, P);
								break;
							}
						}
						LinkExec(VExec, Call);
						MLog(VExec, ApiPin, SelfPin, TEXT("dev_startQuest sent: "), KeyStr());
					}, [&](UEdGraphPin*& NExec) {
						MLog(NExec, ApiPin, SelfPin, TEXT("dev_startQuest NOT sent (no PlayerController_Play): "), KeyStr());
					});
				};
				// The Claw's port: trade personality MCfg.Pers (see MissionClaws above).
				auto AddName = [&](UEdGraphPin*& Exec, const TCHAR* ArrVar, const TCHAR* Item) {
					UK2Node_CallArrayFunction* A = MakeArrayFn(TEXT("Array_Add"));
					check(Schema->TryCreateConnection(MakeVarGet(ArrVar), FindPinCI(A, TEXT("TargetArray"), EGPD_Input)));
					Schema->TrySetDefaultValue(*FindPinCI(A, TEXT("NewItem"), EGPD_Input), Item);
					LinkExec(Exec, A);
				};
				auto ClearArr = [&](UEdGraphPin*& Exec, const TCHAR* ArrVar) {
					UK2Node_CallArrayFunction* C = MakeArrayFn(TEXT("Array_Clear"));
					check(Schema->TryCreateConnection(MakeVarGet(ArrVar), FindPinCI(C, TEXT("TargetArray"), EGPD_Input)));
					LinkExec(Exec, C);
				};
				// Registers rc.birman on the island in RcMTarget and switches it to that personality.
				auto RegisterPort = [&](UEdGraphPin*& Exec, UEdGraphPin* ApiPin, UEdGraphPin* SelfPin, const TCHAR* Why) {
					ClearArr(Exec, *VN(TEXT("RcMOffer")));
					for (const TCHAR* R : MCfg.Offers) AddName(Exec, *VN(TEXT("RcMOffer")), R);
					ClearArr(Exec, *VN(TEXT("RcMWant")));
					for (const TCHAR* R : MCfg.Wants) AddName(Exec, *VN(TEXT("RcMWant")), R);
					UK2Node_MakeStruct* Mk = NewObject<UK2Node_MakeStruct>(Graph);
					Mk->StructType = PersStruct;
					Mk->bMadeAfterOverridePinRemoval = true;
					Graph->AddNode(Mk, false, false);
					Mk->CreateNewGuid();
					Mk->PostPlacedNewNode();
					Mk->AllocateDefaultPins();
					int32 MkWired = 0;
					auto MkPin = [&](const TCHAR* Name) { UEdGraphPin* P = FindPinCI(Mk, Name, EGPD_Input); if (P) ++MkWired; return P; };
					if (UEdGraphPin* P = MkPin(TEXT("ID"))) Schema->TrySetDefaultValue(*P, MCfg.Pers);
					if (UEdGraphPin* P = MkPin(TEXT("Note"))) Schema->TrySetDefaultValue(*P, MCfg.Note);
					if (UEdGraphPin* P = MkPin(TEXT("offeredItems"))) Schema->TryCreateConnection(MakeVarGet(*VN(TEXT("RcMOffer"))), P);
					if (UEdGraphPin* P = MkPin(TEXT("desiredItems"))) Schema->TryCreateConnection(MakeVarGet(*VN(TEXT("RcMWant"))), P);
					if (UEdGraphPin* P = MkPin(TEXT("offerVolumeStart"))) Schema->TrySetDefaultValue(*P, TEXT("99"));
					if (UEdGraphPin* P = MkPin(TEXT("protiftMargin"))) Schema->TrySetDefaultValue(*P, TEXT("0.1"));
					UE_LOG(LogRoyalClawsBuild, Display, TEXT("[Mission] %s personality: %d of 6 members wired"), MCfg.Pers, MkWired);
					UEdGraphPin* MkOut = nullptr;
					for (UEdGraphPin* P : Mk->Pins) { if (P && P->Direction == EGPD_Output) { MkOut = P; break; } }
					UK2Node_CallFunction* CallDef = MakeCall(Graph, FnSetDef);
					Schema->TryCreateConnection(CastPure(MakeVarGet(*VN(TEXT("RcMTarget"))), IslandClass), FindPinCI(CallDef, UEdGraphSchema_K2::PN_Self.ToString(), EGPD_Input));
					if (!Schema->TryCreateConnection(MkOut, FindPinCI(CallDef, TEXT("personality"), EGPD_Input))) UE_LOG(LogRoyalClawsBuild, Warning, TEXT("[Mission] could not wire rc.birman into SetTradePersonalityDefinition"));
					LinkExec(Exec, CallDef);
					UK2Node_CallFunction* CallSw = MakeCall(Graph, FnSetPers);
					Schema->TryCreateConnection(CastPure(MakeVarGet(*VN(TEXT("RcMTarget"))), IslandClass), FindPinCI(CallSw, UEdGraphSchema_K2::PN_Self.ToString(), EGPD_Input));
					Schema->TrySetDefaultValue(*FindPinCI(CallSw, TEXT("personalityId"), EGPD_Input), MCfg.Pers);
					LinkExec(Exec, CallSw);
					UEdGraphPin* After = IslandLine(Exec, MakeVarGet(*VN(TEXT("RcMTarget"))));
					MLog(Exec, ApiPin, SelfPin, *FString::Printf(TEXT("port (%s): SetTradePersonality(%s) returned "), Why, MCfg.Pers),
						Line({ { TEXT(""), BoolS(FindPinCI(CallSw, TEXT("ReturnValue"), EGPD_Output)) }, { TEXT(", now "), After } }));
					// Give the port a dock if it has none (after the rename, which writes the island's State back at 0.5 s).
					SetTimerOn(Exec, SelfPin, *VN(TEXT("RcPortDock")), TEXT("1.5"), false);
				};
				// Map square size and flag scale (BP_RCFlag is modelled for a 10,000-unit square): the distance between the
				// centres of the first island's cell and its neighbour.
				auto MeasureSquare = [&](UEdGraphPin*& Exec) {
					UK2Node_CallArrayFunction* G0 = MakeArrayFn(TEXT("Array_Get"));
					check(Schema->TryCreateConnection(MakeVarGet(*VN(TEXT("RcMIslands"))), FindPinCI(G0, TEXT("TargetArray"), EGPD_Input)));
					Schema->TrySetDefaultValue(*FindPinCI(G0, TEXT("Index"), EGPD_Input), TEXT("0"));
					UK2Node_CallFunction* GridN = MakeCall(Graph, FnGrid);
					Schema->TryCreateConnection(CastPure(MakeVarGet(*VN(TEXT("RcMOcean"))), OceanClass), FindPinCI(GridN, UEdGraphSchema_K2::PN_Self.ToString(), EGPD_Input));
					Schema->TryCreateConnection(ActorLoc(FindPinCI(G0, TEXT("Item"), EGPD_Output)), FindPinCI(GridN, TEXT("worldLoc"), EGPD_Input));
					if (GridN->FindPin(UEdGraphSchema_K2::PN_Execute)) LinkExec(Exec, GridN);
					UEdGraphPin* GridPin = Out(GridN);
					UScriptStruct* GS = GridPin ? Cast<UScriptStruct>(GridPin->PinType.PinSubCategoryObject.Get()) : nullptr;
					UK2Node_BreakStruct* Br = NewObject<UK2Node_BreakStruct>(Graph);
					Br->StructType = GS;
					Br->bMadeAfterOverridePinRemoval = true;
					Graph->AddNode(Br, false, false);
					Br->CreateNewGuid();
					Br->PostPlacedNewNode();
					Br->AllocateDefaultPins();
					for (UEdGraphPin* P : Br->Pins) { if (P && P->Direction == EGPD_Input) { Schema->TryCreateConnection(GridPin, P); break; } }
					SetVarPin(Exec, *VN(TEXT("RcMIX")), FindPinCI(Br, TEXT("X"), EGPD_Output));
					SetVarPin(Exec, *VN(TEXT("RcMIY")), FindPinCI(Br, TEXT("Y"), EGPD_Output));
					auto Centre = [&](int32 DX) -> UEdGraphPin* {
						UK2Node_MakeStruct* Mk = NewObject<UK2Node_MakeStruct>(Graph);
						Mk->StructType = GS;
						Mk->bMadeAfterOverridePinRemoval = true;
						Graph->AddNode(Mk, false, false);
						Mk->CreateNewGuid();
						Mk->PostPlacedNewNode();
						Mk->AllocateDefaultPins();
						Schema->TryCreateConnection(DX ? IntOp(TEXT("Add_IntInt"), MakeVarGet(*VN(TEXT("RcMIX"))), TEXT("1")) : MakeVarGet(*VN(TEXT("RcMIX"))), FindPinCI(Mk, TEXT("X"), EGPD_Input));
						Schema->TryCreateConnection(MakeVarGet(*VN(TEXT("RcMIY"))), FindPinCI(Mk, TEXT("Y"), EGPD_Input));
						UEdGraphPin* MkOut = nullptr;
						for (UEdGraphPin* P : Mk->Pins) { if (P && P->Direction == EGPD_Output) { MkOut = P; break; } }
						UK2Node_CallFunction* C = MakeCall(Graph, FnCell);
						Schema->TryCreateConnection(CastPure(MakeVarGet(*VN(TEXT("RcMOcean"))), OceanClass), FindPinCI(C, UEdGraphSchema_K2::PN_Self.ToString(), EGPD_Input));
						Schema->TryCreateConnection(MkOut, FindPinCI(C, TEXT("gridLoc"), EGPD_Input));
						if (C->FindPin(UEdGraphSchema_K2::PN_Execute)) LinkExec(Exec, C);
						return Out(C);
					};
					UK2Node_CallFunction* D = MakeCall(Graph, UKismetMathLibrary::StaticClass()->FindFunctionByName(TEXT("Vector_Distance")));
					Schema->TryCreateConnection(Centre(0), FindPinCI(D, TEXT("v1"), EGPD_Input));
					Schema->TryCreateConnection(Centre(1), FindPinCI(D, TEXT("v2"), EGPD_Input));
					SetVarPin(Exec, *VN(TEXT("RcMCell")), Out(D));
					UK2Node_CallFunction* Div = MakeCall(Graph, UKismetMathLibrary::StaticClass()->FindFunctionByName(TEXT("Divide_DoubleDouble")));
					Schema->TryCreateConnection(MakeVarGet(*VN(TEXT("RcMCell"))), FindPinCI(Div, TEXT("A"), EGPD_Input));
					Schema->TrySetDefaultValue(*FindPinCI(Div, TEXT("B"), EGPD_Input), TEXT("10000.0"));
					UK2Node_CallFunction* Clamp = MakeCall(Graph, UKismetMathLibrary::StaticClass()->FindFunctionByName(TEXT("FClamp")));
					Schema->TryCreateConnection(Out(Div), FindPinCI(Clamp, TEXT("Value"), EGPD_Input));
					Schema->TrySetDefaultValue(*FindPinCI(Clamp, TEXT("Min"), EGPD_Input), TEXT("0.2"));
					Schema->TrySetDefaultValue(*FindPinCI(Clamp, TEXT("Max"), EGPD_Input), TEXT("50.0"));
					SetVarPin(Exec, *VN(TEXT("RcMScale")), Out(Clamp));
				};
				// A Claw flag (FlagCls: the tall quest flag or the port flag) over the island in RcMTarget, at Factor x the
				// square's scale; RcMFlag keeps it, so the quest flag can be taken down when the port is founded.
				auto SpawnFlag = [&](UEdGraphPin*& Exec, UEdGraphPin* SelfPin, const TCHAR* Factor, UClass* FlagCls) {
					UK2Node_CallFunction* Mul = MakeCall(Graph, UKismetMathLibrary::StaticClass()->FindFunctionByName(TEXT("Multiply_DoubleDouble")));
					Schema->TryCreateConnection(MakeVarGet(*VN(TEXT("RcMScale"))), FindPinCI(Mul, TEXT("A"), EGPD_Input));
					Schema->TrySetDefaultValue(*FindPinCI(Mul, TEXT("B"), EGPD_Input), Factor);
					UK2Node_CallFunction* Vec = MakeCall(Graph, UKismetMathLibrary::StaticClass()->FindFunctionByName(TEXT("MakeVector")));
					for (const TCHAR* Ax : { TEXT("X"), TEXT("Y"), TEXT("Z") }) Schema->TryCreateConnection(Out(Mul), FindPinCI(Vec, Ax, EGPD_Input));
					UK2Node_CallFunction* Xf = MakeCall(Graph, UKismetMathLibrary::StaticClass()->FindFunctionByName(TEXT("MakeTransform")));
					// Planted at the middle of the island's bounds (the island actor's origin sits off to one side), at its height.
					UK2Node_CallFunction* Bounds = MakeCall(Graph, AActor::StaticClass()->FindFunctionByName(TEXT("GetActorBounds")));
					Schema->TryCreateConnection(MakeVarGet(*VN(TEXT("RcMTarget"))), FindPinCI(Bounds, UEdGraphSchema_K2::PN_Self.ToString(), EGPD_Input));
					Schema->TrySetDefaultValue(*FindPinCI(Bounds, TEXT("bOnlyCollidingComponents"), EGPD_Input), TEXT("false"));
					UK2Node_CallFunction* BrkB = MakeCall(Graph, UKismetMathLibrary::StaticClass()->FindFunctionByName(TEXT("BreakVector")));
					Schema->TryCreateConnection(FindPinCI(Bounds, TEXT("Origin"), EGPD_Output), FindPinCI(BrkB, TEXT("InVec"), EGPD_Input));
					UK2Node_CallFunction* BrkA = MakeCall(Graph, UKismetMathLibrary::StaticClass()->FindFunctionByName(TEXT("BreakVector")));
					Schema->TryCreateConnection(ActorLoc(MakeVarGet(*VN(TEXT("RcMTarget")))), FindPinCI(BrkA, TEXT("InVec"), EGPD_Input));
					UK2Node_CallFunction* Mid = MakeCall(Graph, UKismetMathLibrary::StaticClass()->FindFunctionByName(TEXT("MakeVector")));
					const bool bMid = Bounds->IsNodePure()
						&& Schema->TryCreateConnection(FindPinCI(BrkB, TEXT("X"), EGPD_Output), FindPinCI(Mid, TEXT("X"), EGPD_Input))
						&& Schema->TryCreateConnection(FindPinCI(BrkB, TEXT("Y"), EGPD_Output), FindPinCI(Mid, TEXT("Y"), EGPD_Input))
						&& Schema->TryCreateConnection(FindPinCI(BrkA, TEXT("Z"), EGPD_Output), FindPinCI(Mid, TEXT("Z"), EGPD_Input));
					if (bMid) Schema->TryCreateConnection(Out(Mid), FindPinCI(Xf, TEXT("Location"), EGPD_Input));
					else Schema->TryCreateConnection(ActorLoc(MakeVarGet(*VN(TEXT("RcMTarget")))), FindPinCI(Xf, TEXT("Location"), EGPD_Input));
					static bool bMidLogged = false;
					if (!bMidLogged) { bMidLogged = true; UE_LOG(LogRoyalClawsBuild, Display, TEXT("[Mission] flags planted at the island's bounds centre: %s"), bMid ? TEXT("yes") : TEXT("no, at its origin")); }
					Schema->TryCreateConnection(Out(Vec), FindPinCI(Xf, TEXT("Scale"), EGPD_Input));
					// Deferred spawn by call (the SpawnActor node does not allocate in this commandlet).
					UK2Node_CallFunction* Begin = MakeCall(Graph, UGameplayStatics::StaticClass()->FindFunctionByName(TEXT("BeginDeferredActorSpawnFromClass")));
					Schema->TryCreateConnection(SelfPin, FindPinCI(Begin, TEXT("WorldContextObject"), EGPD_Input));
					FindPinCI(Begin, TEXT("ActorClass"), EGPD_Input)->DefaultObject = FlagCls;
					const bool bXf = Schema->TryCreateConnection(Out(Xf), FindPinCI(Begin, TEXT("SpawnTransform"), EGPD_Input));
					if (UEdGraphPin* Coll = FindPinCI(Begin, TEXT("CollisionHandlingOverride"), EGPD_Input)) Schema->TrySetDefaultValue(*Coll, TEXT("AlwaysSpawn"));
					LinkExec(Exec, Begin);
					UK2Node_CallFunction* Finish = MakeCall(Graph, UGameplayStatics::StaticClass()->FindFunctionByName(TEXT("FinishSpawningActor")));
					const bool bActor = Schema->TryCreateConnection(Out(Begin), FindPinCI(Finish, TEXT("Actor"), EGPD_Input));
					const bool bXf2 = Schema->TryCreateConnection(Out(Xf), FindPinCI(Finish, TEXT("SpawnTransform"), EGPD_Input));
					LinkExec(Exec, Finish);
					SetVarPin(Exec, *VN(TEXT("RcMFlag")), Out(Finish));
					if (!bXf || !bActor || !bXf2) UE_LOG(LogRoyalClawsBuild, Warning, TEXT("[Mission] flag spawn calls: transform=%d actor=%d finish transform=%d"), bXf, bActor, bXf2);
				};
				auto TestMode = [&](UEdGraphPin*& Exec, UEdGraphPin* ApiPin, UEdGraphPin* SelfPin) {
					if (!bDevMission) { SetVarLit(Exec, *VN(TEXT("bRcMTest")), TEXT("false")); return; }
					UK2Node_CallFunction* R = MakeModApiCall(Graph, ModApiClass, TEXT("ReadModOptionValue"), ApiPin, SelfPin);
					Schema->TrySetDefaultValue(*FindPinCI(R, TEXT("optionId"), EGPD_Input), TEXT("RoyalClaws-MissionTest"));
					Schema->TrySetDefaultValue(*FindPinCI(R, TEXT("fallbackValue"), EGPD_Input), TEXT("Off"));
					LinkExec(Exec, R);
					SetVarPin(Exec, *VN(TEXT("bRcMTest")), StrEq(Out(R), nullptr, TEXT("On")));
				};
				auto ReadState = [&](UEdGraphPin*& Exec, UEdGraphPin* ApiPin, UEdGraphPin* SelfPin) {
					SetVarPin(Exec, *VN(TEXT("RcMState")), ReadSave(Exec, ApiPin, SelfPin, *KeyN(TEXT("rc_m%d_state"))));
					SetVarPin(Exec, *VN(TEXT("RcMTgtId")), ReadSave(Exec, ApiPin, SelfPin, *KeyN(TEXT("rc_m%d_target"))));
					SetVarPin(Exec, *VN(TEXT("RcMKind")), ReadSave(Exec, ApiPin, SelfPin, *KeyN(TEXT("rc_m%d_kind"))));
					SetVarPin(Exec, *VN(TEXT("RcMKey")), ReadSave(Exec, ApiPin, SelfPin, *KeyN(TEXT("rc_m%d_key"))));
					SetVarPin(Exec, *VN(TEXT("RcMCount")), StrInt(ReadSave(Exec, ApiPin, SelfPin, *KeyN(TEXT("rc_m%d_offers")))));
				};
				auto SaveState = [&](UEdGraphPin*& Exec, UEdGraphPin* ApiPin, UEdGraphPin* SelfPin) {
					WriteSave(Exec, ApiPin, SelfPin, *KeyN(TEXT("rc_m%d_state")), MakeVarGet(*VN(TEXT("RcMState"))), nullptr);
					WriteSave(Exec, ApiPin, SelfPin, *KeyN(TEXT("rc_m%d_target")), MakeVarGet(*VN(TEXT("RcMTgtId"))), nullptr);
					WriteSave(Exec, ApiPin, SelfPin, *KeyN(TEXT("rc_m%d_kind")), MakeVarGet(*VN(TEXT("RcMKind"))), nullptr);
					WriteSave(Exec, ApiPin, SelfPin, *KeyN(TEXT("rc_m%d_key")), MakeVarGet(*VN(TEXT("RcMKey"))), nullptr);
					WriteSave(Exec, ApiPin, SelfPin, *KeyN(TEXT("rc_m%d_offers")), IntS(MakeVarGet(*VN(TEXT("RcMCount")))), nullptr);
				};
				// RcMTarget = the island whose ID is RcMTgtId (left unset if none).
				auto FindTarget = [&](UEdGraphPin*& Exec) {
					SetVarPin(Exec, *VN(TEXT("RcMTarget")), nullptr);
					EmitForEachVarArray(Exec, *VN(TEXT("RcMIslands")), *VN(TEXT("RcMIdx")), [&](UEdGraphPin*& IExec, UEdGraphPin* Isl) {
						IfThen(IExec, StrEq(IdOf(Isl), MakeVarGet(*VN(TEXT("RcMTgtId"))), nullptr), [&](UEdGraphPin*& YExec) {
							SetVarPin(YExec, *VN(TEXT("RcMTarget")), Isl);
						}, NoOp);
					});
				};
				auto IsPirate = [&](UEdGraphPin* Isl) { return StrEq(FactionOf(Isl), nullptr, TEXT("pirate")); };

				// RcMissionStart: 8 s after a load. Re-registers the port, raises the flag, starts the 10 s check.
				{
					UEdGraphPin* SExec = FindPinCI(MissionStartEvts[MC], UEdGraphSchema_K2::PN_Then.ToString(), EGPD_Output);
					UEdGraphPin* SelfPin = nullptr;
					UEdGraphPin* ApiPin = nullptr;
					EmitGetModApi(Graph, ModApiClass, SExec, SelfPin, ApiPin);
					TestMode(SExec, ApiPin, SelfPin);
					ReadState(SExec, ApiPin, SelfPin);
					SetVarPin(SExec, *VN(TEXT("RcPState")), ReadSave(SExec, ApiPin, SelfPin, *KeyN(TEXT("rc_w%d_state"))));
					SetVarPin(SExec, *VN(TEXT("RcPKey")), ReadSave(SExec, ApiPin, SelfPin, *KeyN(TEXT("rc_w%d_key"))));
					SetVarPin(SExec, *VN(TEXT("RcPCount")), StrInt(ReadSave(SExec, ApiPin, SelfPin, *KeyN(TEXT("rc_w%d_offers")))));
					SetVarPin(SExec, *VN(TEXT("RcSState")), ReadSave(SExec, ApiPin, SelfPin, *KeyN(TEXT("rc_s%d_state"))));
					SetVarPin(SExec, *VN(TEXT("RcSKey")), ReadSave(SExec, ApiPin, SelfPin, *KeyN(TEXT("rc_s%d_key"))));
					SetVarPin(SExec, *VN(TEXT("RcSCount")), StrInt(ReadSave(SExec, ApiPin, SelfPin, *KeyN(TEXT("rc_s%d_offers")))));
					SetVarPin(SExec, *VN(TEXT("RcBState")), ReadSave(SExec, ApiPin, SelfPin, *KeyN(TEXT("rc_b%d_state"))));
					SetVarPin(SExec, *VN(TEXT("RcBKey")), ReadSave(SExec, ApiPin, SelfPin, *KeyN(TEXT("rc_b%d_key"))));
					SetVarPin(SExec, *VN(TEXT("RcBCount")), StrInt(ReadSave(SExec, ApiPin, SelfPin, *KeyN(TEXT("rc_b%d_offers")))));
					SetVarPin(SExec, *VN(TEXT("RcGState")), ReadSave(SExec, ApiPin, SelfPin, *KeyN(TEXT("rc_g%d_state"))));
					SetVarPin(SExec, *VN(TEXT("RcGKey")), ReadSave(SExec, ApiPin, SelfPin, *KeyN(TEXT("rc_g%d_key"))));
					SetVarPin(SExec, *VN(TEXT("RcGCount")), StrInt(ReadSave(SExec, ApiPin, SelfPin, *KeyN(TEXT("rc_g%d_offers")))));
					SetVarLit(SExec, *VN(TEXT("bRcPDockSeen")), TEXT("false"));
					FindIslands(SExec, SelfPin);
					UEdGraphPin* Cannons = HasCannons(SExec, SelfPin);
					MLog(SExec, ApiPin, SelfPin, TEXT("start: state="), Line({ { TEXT("'"), MakeVarGet(*VN(TEXT("RcMState"))) }, { TEXT("' target="), MakeVarGet(*VN(TEXT("RcMTgtId"))) },
						{ TEXT(" kind="), MakeVarGet(*VN(TEXT("RcMKind"))) }, { TEXT(" key="), MakeVarGet(*VN(TEXT("RcMKey"))) }, { TEXT(" offers="), IntS(MakeVarGet(*VN(TEXT("RcMCount")))) },
						{ TEXT(" test mode="), BoolS(MakeVarGet(*VN(TEXT("bRcMTest")))) }, { TEXT(" islands="), IntS(ArrLen(MakeVarGet(*VN(TEXT("RcMIslands"))))) },
						{ TEXT(" ArcoSystems.HasUnlock(unlock.bronzecannons)="), Cannons ? BoolS(Cannons) : Lit(TEXT("not built")) } }));
					IfThen(SExec, IntOp(TEXT("Greater_IntInt"), ArrLen(MakeVarGet(*VN(TEXT("RcMIslands")))), TEXT("0")), [&](UEdGraphPin*& VExec) {
						MeasureSquare(VExec);
						// The Claw's port, known by its trade personality or its "(<Claw>)" name. If the mod save does not
						// have it as done (save data lost), the save is repaired, so the port, its flag and the Regard return.
						SetVarPin(VExec, *VN(TEXT("RcMName")), Repl(Word(VExec, SelfPin, Lit(KeyN(TEXT("rc.m%d.portname")))), TEXT("{island}"), Lit(TEXT(""))));
						EmitForEachVarArray(VExec, *VN(TEXT("RcMIslands")), *VN(TEXT("RcMIdx")), [&](UEdGraphPin*& IExec, UEdGraphPin* Isl) {
							UEdGraphPin* ByPers = StrEq(NameS(Field(Isl, TEXT("personalityId"))), nullptr, MCfg.Pers);
							UEdGraphPin* ByName = BoolOp(TEXT("BooleanAND"), IntOp(TEXT("Greater_IntInt"), Conv(UKismetStringLibrary::StaticClass(), TEXT("Len"), TEXT("S"), MakeVarGet(*VN(TEXT("RcMName")))), TEXT("3")),
								EndsWithP(Field(Isl, TEXT("DisplayName")), MakeVarGet(*VN(TEXT("RcMName")))));
							IfThen(IExec, BoolOp(TEXT("BooleanOR"), ByPers, ByName), [&](UEdGraphPin*& PExec2) {
								IfThen(PExec2, StrEq(MakeVarGet(*VN(TEXT("RcMState"))), nullptr, TEXT("done")), NoOp, [&](UEdGraphPin*& RExec) {
									MLog(RExec, ApiPin, SelfPin, TEXT("start: port found without a done mod save, repairing: "), IslandLine(RExec, Isl));
									SetVarLit(RExec, *VN(TEXT("RcMState")), TEXT("done"));
									SetVarPin(RExec, *VN(TEXT("RcMTgtId")), IdOf(Isl));
									SaveState(RExec, ApiPin, SelfPin);
									WriteSave(RExec, ApiPin, SelfPin, *KeyN(TEXT("RegardMission_%d")), nullptr, TEXT("5"));
								});
							}, NoOp);
						});
						FindTarget(VExec);
						IfThen(VExec, Valid(MakeVarGet(*VN(TEXT("RcMTarget")))), [&](UEdGraphPin*& TExec) {
							IfThen(TExec, StrEq(MakeVarGet(*VN(TEXT("RcMState"))), nullptr, TEXT("done")), [&](UEdGraphPin*& DExec) {
								RegisterPort(DExec, ApiPin, SelfPin, TEXT("load"));
								SpawnFlag(DExec, SelfPin, TEXT("1.0"), PortFlagClasses[MC]);
								MLog(DExec, ApiPin, SelfPin, TEXT("port flag raised, square size "), DblS(MakeVarGet(*VN(TEXT("RcMCell")))));
							}, [&](UEdGraphPin*& OExec) {
								IfThen(OExec, StrEq(MakeVarGet(*VN(TEXT("RcMState"))), nullptr, TEXT("offered")), [&](UEdGraphPin*& QExec) {
									SpawnFlag(QExec, SelfPin, TEXT("1.0"), FlagClasses[MC]);
									MLog(QExec, ApiPin, SelfPin, TEXT("mission flag raised over "), IslandLine(QExec, MakeVarGet(*VN(TEXT("RcMTarget")))));
								}, NoOp);
							});
						}, [&](UEdGraphPin*& NExec) {
							IfThen(NExec, NotB(StrEq(MakeVarGet(*VN(TEXT("RcMTgtId"))), nullptr, TEXT(""))), [&](UEdGraphPin*& MExec) {
								MLog(MExec, ApiPin, SelfPin, TEXT("start: no island has the saved target id "), MakeVarGet(*VN(TEXT("RcMTgtId"))));
							}, NoOp);
						});
					}, [&](UEdGraphPin*& NExec) {
						MLogText(NExec, ApiPin, SelfPin, TEXT("start: no islands found"));
					});
					SetVarLit(SExec, *VN(TEXT("bRcMFirstPoll")), TEXT("true"));
					SetTimerOn(SExec, SelfPin, *VN(TEXT("RcMissionPoll")), TEXT("10.0"), true);
				}

				// RcMissionPoll: every 10 s.
				{
					UEdGraphPin* PExec = FindPinCI(MissionPollEvts[MC], UEdGraphSchema_K2::PN_Then.ToString(), EGPD_Output);
					UEdGraphPin* SelfPin = nullptr;
					UEdGraphPin* ApiPin = nullptr;
					EmitGetModApi(Graph, ModApiClass, PExec, SelfPin, ApiPin);
					// --- The portrait quest (1.5.1): when this Claw's tax ship docks and the colony has none of their murals or
					//     posters, the Claw asks for two portraits (quest.rc.w<c>.<n>, Regard 2 = Cordial, 2 Gold Bars). Once per
					//     save; refused (started, never active) is offered again at a later visit. State in the mod save:
					//     rc_w<c>_state ""/offered/accepted/done, rc_w<c>_key, rc_w<c>_offers. If it is offered on a visit,
					//     the island mission waits for the next one (bRcPNow). 1.5.2: only once the colony has researched
					//     Fabric (HasUnlock("unlock.fabric")), as the murals and posters stay locked and hidden until then. ---
					SetVarLit(PExec, *VN(TEXT("bRcPNow")), TEXT("false"));
					UEdGraphPin* PDocked = BoolOp(TEXT("BooleanAND"), MakeVarGet(TEXT("IsTaxShipPresent")), IntOp(TEXT("EqualEqual_IntInt"), MakeVarGet(TEXT("DisplayedHouse")), *FString::FromInt(MC)));
					// Built inside a lambda, which compiles as its own function, so Main stays under the compiler's size limit (C4883).
					[&]() {
					if (MuralClasses[MC] && PosterClasses[MC])
					{
						auto SaveP = [&](UEdGraphPin*& Exec) {
							WriteSave(Exec, ApiPin, SelfPin, *KeyN(TEXT("rc_w%d_state")), MakeVarGet(*VN(TEXT("RcPState"))), nullptr);
							WriteSave(Exec, ApiPin, SelfPin, *KeyN(TEXT("rc_w%d_key")), MakeVarGet(*VN(TEXT("RcPKey"))), nullptr);
							WriteSave(Exec, ApiPin, SelfPin, *KeyN(TEXT("rc_w%d_offers")), IntS(MakeVarGet(*VN(TEXT("RcPCount")))), nullptr);
						};
						auto CountP = [&](UEdGraphPin*& Exec, UClass* Cls) -> UEdGraphPin* {
							UK2Node_CallFunction* All = MakeCall(Graph, UGameplayStatics::StaticClass()->FindFunctionByName(TEXT("GetAllActorsOfClass")));
							Schema->TryCreateConnection(SelfPin, FindPinCI(All, TEXT("WorldContextObject"), EGPD_Input));
							FindPinCI(All, TEXT("ActorClass"), EGPD_Input)->DefaultObject = Cls;
							LinkExec(Exec, All);
							UK2Node_CallArrayFunction* Len = MakeArrayFn(TEXT("Array_Length"));
							Schema->TryCreateConnection(FindPinCI(All, TEXT("OutActors"), EGPD_Output), FindPinCI(Len, TEXT("TargetArray"), EGPD_Input));
							Len->PinConnectionListChanged(FindPinCI(Len, TEXT("TargetArray"), EGPD_Input));
							return Out(Len);
						};
						IfThen(PExec, StrEq(MakeVarGet(*VN(TEXT("RcPState"))), nullptr, TEXT("done")), NoOp, [&](UEdGraphPin*& QExec) {
							// Offered and now accepted, or accepted and now finished (completed, or dropped by the player).
							IfThen(QExec, StrEq(MakeVarGet(*VN(TEXT("RcPState"))), nullptr, TEXT("offered")), [&](UEdGraphPin*& OExec) {
								if (CheckActive(OExec, SelfPin, TEXT("RcPKey"), TEXT("bRcPActive")))
								{
									IfThen(OExec, MakeVarGet(*VN(TEXT("bRcPActive"))), [&](UEdGraphPin*& AExec) {
										SetVarLit(AExec, *VN(TEXT("RcPState")), TEXT("accepted"));
										SaveP(AExec);
										MLog(AExec, ApiPin, SelfPin, TEXT("portrait quest accepted: "), MakeVarGet(*VN(TEXT("RcPKey"))));
									}, NoOp);
								}
							}, NoOp);
							IfThen(QExec, StrEq(MakeVarGet(*VN(TEXT("RcPState"))), nullptr, TEXT("accepted")), [&](UEdGraphPin*& AExec) {
								if (CheckActive(AExec, SelfPin, TEXT("RcPKey"), TEXT("bRcPActive")))
								{
									IfThen(AExec, MakeVarGet(*VN(TEXT("bRcPActive"))), NoOp, [&](UEdGraphPin*& DExec) {
										SetVarLit(DExec, *VN(TEXT("RcPState")), TEXT("done"));
										SaveP(DExec);
										MLog(DExec, ApiPin, SelfPin, TEXT("portrait quest finished: "), MakeVarGet(*VN(TEXT("RcPKey"))));
									});
								}
							}, NoOp);
							// A visit: this Claw's tax ship has just docked.
							IfThen(QExec, BoolOp(TEXT("BooleanAND"), PDocked, NotB(MakeVarGet(*VN(TEXT("bRcPDockSeen"))))), [&](UEdGraphPin*& VExec) {
								IfThen(VExec, StrEq(MakeVarGet(*VN(TEXT("RcPState"))), nullptr, TEXT("offered")), [&](UEdGraphPin*& OExec) {
									UEdGraphPin* Started = KeyStarted(OExec, SelfPin, TEXT("RcPKey"));
									const bool bAct = CheckActive(OExec, SelfPin, TEXT("RcPKey"), TEXT("bRcPActive"));
									if (Started && bAct)
									{
										IfThen(OExec, BoolOp(TEXT("BooleanAND"), Started, NotB(MakeVarGet(*VN(TEXT("bRcPActive"))))), [&](UEdGraphPin*& RExec) {
											MLog(RExec, ApiPin, SelfPin, TEXT("portrait quest refused (or never answered), may ask again: "), MakeVarGet(*VN(TEXT("RcPKey"))));
											SetVarLit(RExec, *VN(TEXT("RcPState")), TEXT(""));
										}, NoOp);
									}
								}, NoOp);
								IfThen(VExec, StrEq(MakeVarGet(*VN(TEXT("RcPState"))), nullptr, TEXT("")), [&](UEdGraphPin*& NExec) {
									UEdGraphPin* Fabric = HasUnlockKey(NExec, SelfPin, TEXT("unlock.fabric"));
									if (!Fabric) UE_LOG(LogRoyalClawsBuild, Warning, TEXT("[Portrait quest] %s: HasUnlock missing, offered without the Fabric gate"), MCfg.Name);
									MLog(NExec, ApiPin, SelfPin, TEXT("portrait quest visit: ArcoSystems.HasUnlock(unlock.fabric)="), Fabric ? BoolS(Fabric) : Lit(TEXT("not built")));
									// Without HasUnlock the condition is the docked ship itself (true here), so the 1.5.1 behaviour stays.
									IfThen(NExec, Fabric ? Fabric : MakeVarGet(TEXT("IsTaxShipPresent")), [&](UEdGraphPin*& FExec) {
									UEdGraphPin* Murals = CountP(FExec, MuralClasses[MC]);
									UEdGraphPin* Posters = CountP(FExec, PosterClasses[MC]);
									UK2Node_CallFunction* Sum = MakeCall(Graph, UKismetMathLibrary::StaticClass()->FindFunctionByName(TEXT("Add_IntInt")));
									Schema->TryCreateConnection(Murals, FindPinCI(Sum, TEXT("A"), EGPD_Input));
									Schema->TryCreateConnection(Posters, FindPinCI(Sum, TEXT("B"), EGPD_Input));
									SetVarPin(FExec, *VN(TEXT("RcMIdx")), Out(Sum));
									MLog(FExec, ApiPin, SelfPin, TEXT("portrait quest visit: murals and posters standing="), IntS(MakeVarGet(*VN(TEXT("RcMIdx")))));
									IfThen(FExec, IntOp(TEXT("EqualEqual_IntInt"), MakeVarGet(*VN(TEXT("RcMIdx"))), TEXT("0")), [&](UEdGraphPin*& YExec) {
										// Keys rotate 1..5 by offers made so far (a refused key stays in the started set).
										UK2Node_CallFunction* Clamp = MakeCall(Graph, UKismetMathLibrary::StaticClass()->FindFunctionByName(TEXT("Clamp")));
										Schema->TryCreateConnection(MakeVarGet(*VN(TEXT("RcPCount"))), FindPinCI(Clamp, TEXT("Value"), EGPD_Input));
										Schema->TrySetDefaultValue(*FindPinCI(Clamp, TEXT("Min"), EGPD_Input), TEXT("0"));
										Schema->TrySetDefaultValue(*FindPinCI(Clamp, TEXT("Max"), EGPD_Input), TEXT("4"));
										SetVarPin(YExec, *VN(TEXT("RcPKey")), Cat(Lit(KeyN(TEXT("quest.rc.w%d."))), IntS(IntOp(TEXT("Add_IntInt"), Out(Clamp), TEXT("1")))));
										StartQuest(YExec, ApiPin, SelfPin, [&]() { return MakeVarGet(*VN(TEXT("RcPKey"))); });
										SetVarLit(YExec, *VN(TEXT("RcPState")), TEXT("offered"));
										SetVarPin(YExec, *VN(TEXT("RcPCount")), IntOp(TEXT("Add_IntInt"), MakeVarGet(*VN(TEXT("RcPCount"))), TEXT("1")));
										SaveP(YExec);
										SetVarLit(YExec, *VN(TEXT("bRcPNow")), TEXT("true"));
										MLog(YExec, ApiPin, SelfPin, TEXT("portrait quest offered: "), MakeVarGet(*VN(TEXT("RcPKey"))));
									}, NoOp);
									}, NoOp);
								}, NoOp);
							}, NoOp);
						});
						UE_LOG(LogRoyalClawsBuild, Display, TEXT("[Portrait quest] %s: offered at a tax visit with no murals or posters standing, once Fabric is researched"), MCfg.Name);
					}
					else UE_LOG(LogRoyalClawsBuild, Warning, TEXT("[Portrait quest] %s: SKIPPED (no mural or poster class)"), MCfg.Name);
					}();
					// --- Survivors of a failed colony (1.5.2): when this Claw's tax ship docks and the colony holds a Letter
					//     of Recommendation, the Claw offers 3 skilled whiskers of their guild for 1 Letter (quest.rc.s<c>.<n>,
					//     a ResourceTurnIn). Once per visit; a refused or ignored offer is made again at the next visit, and
					//     once the quest ends (whiskers delivered, or dropped) a new one can be offered. State in the mod save:
					//     rc_s<c>_state ""/offered/accepted, rc_s<c>_key, rc_s<c>_offers. Same visit as the portrait quest
					//     or the island mission: offered as well. ---
					[&]() {
					if (!SBankProp || !FnSResCount)
					{
						UE_LOG(LogRoyalClawsBuild, Warning, TEXT("[Survivors] %s: SKIPPED (no player bank read)"), MCfg.Name);
						return;
					}
					auto SaveS = [&](UEdGraphPin*& Exec) {
						WriteSave(Exec, ApiPin, SelfPin, *KeyN(TEXT("rc_s%d_state")), MakeVarGet(*VN(TEXT("RcSState"))), nullptr);
						WriteSave(Exec, ApiPin, SelfPin, *KeyN(TEXT("rc_s%d_key")), MakeVarGet(*VN(TEXT("RcSKey"))), nullptr);
						WriteSave(Exec, ApiPin, SelfPin, *KeyN(TEXT("rc_s%d_offers")), IntS(MakeVarGet(*VN(TEXT("RcSCount")))), nullptr);
					};
					auto SLog = [&](UEdGraphPin*& Exec, const TCHAR* Prefix, UEdGraphPin* Val) {
						EmitLogPin(Graph, Schema, ModApiClass, Exec, ApiPin, SelfPin, FString::Printf(TEXT("[RoyalClaws] Survivors %s "), MCfg.Name) + Prefix, Val);
					};
					// Offered and now accepted, or accepted and now ended (delivered, or dropped by the player).
					IfThen(PExec, StrEq(MakeVarGet(*VN(TEXT("RcSState"))), nullptr, TEXT("offered")), [&](UEdGraphPin*& OExec) {
						if (CheckActive(OExec, SelfPin, TEXT("RcSKey"), TEXT("bRcSActive")))
						{
							IfThen(OExec, MakeVarGet(*VN(TEXT("bRcSActive"))), [&](UEdGraphPin*& AExec) {
								SetVarLit(AExec, *VN(TEXT("RcSState")), TEXT("accepted"));
								SaveS(AExec);
								SLog(AExec, TEXT("offer accepted: "), MakeVarGet(*VN(TEXT("RcSKey"))));
							}, NoOp);
						}
					}, NoOp);
					IfThen(PExec, StrEq(MakeVarGet(*VN(TEXT("RcSState"))), nullptr, TEXT("accepted")), [&](UEdGraphPin*& AExec) {
						if (CheckActive(AExec, SelfPin, TEXT("RcSKey"), TEXT("bRcSActive")))
						{
							IfThen(AExec, MakeVarGet(*VN(TEXT("bRcSActive"))), NoOp, [&](UEdGraphPin*& DExec) {
								SetVarLit(DExec, *VN(TEXT("RcSState")), TEXT(""));
								SaveS(DExec);
								UK2Node_CallFunction* Now = MakeCall(Graph, UGameplayStatics::StaticClass()->FindFunctionByName(TEXT("GetRealTimeSeconds")));
								Schema->TryCreateConnection(SelfPin, FindPinCI(Now, TEXT("WorldContextObject"), EGPD_Input));
								SetVarPin(DExec, *VN(TEXT("RcTEndedAt")), Out(Now));
								SLog(DExec, TEXT("quest ended (letter handed over and whiskers sent, or dropped): "), MakeVarGet(*VN(TEXT("RcSKey"))));
							});
						}
					}, NoOp);
					// A visit: this Claw's tax ship has just docked.
					IfThen(PExec, BoolOp(TEXT("BooleanAND"), PDocked, NotB(MakeVarGet(*VN(TEXT("bRcPDockSeen"))))), [&](UEdGraphPin*& VExec) {
						IfThen(VExec, StrEq(MakeVarGet(*VN(TEXT("RcSState"))), nullptr, TEXT("offered")), [&](UEdGraphPin*& OExec) {
							UEdGraphPin* Started = KeyStarted(OExec, SelfPin, TEXT("RcSKey"));
							const bool bAct = CheckActive(OExec, SelfPin, TEXT("RcSKey"), TEXT("bRcSActive"));
							if (Started && bAct)
							{
								IfThen(OExec, BoolOp(TEXT("BooleanAND"), Started, NotB(MakeVarGet(*VN(TEXT("bRcSActive"))))), [&](UEdGraphPin*& RExec) {
									SLog(RExec, TEXT("offer refused (or never answered), may offer again: "), MakeVarGet(*VN(TEXT("RcSKey"))));
									SetVarLit(RExec, *VN(TEXT("RcSState")), TEXT(""));
								}, NoOp);
							}
						}, NoOp);
						IfThen(VExec, StrEq(MakeVarGet(*VN(TEXT("RcSState"))), nullptr, TEXT("")), [&](UEdGraphPin*& FExec) {
							UK2Node_CallFunction* C = MakeCall(Graph, FnSResCount);
							Schema->TryCreateConnection(GetMember(GetSys(FExec, SelfPin), SBankProp, ArcoSystemsClass), C->FindPin(UEdGraphSchema_K2::PN_Self, EGPD_Input));
							// The name may be passed by reference, so it is wired from a node, not set as a default.
							Schema->TryCreateConnection(StrName(Lit(TEXT("claw_letterofrecomendation"))), FindPinCI(C, TEXT("Resource"), EGPD_Input));
							if (C->FindPin(UEdGraphSchema_K2::PN_Execute)) LinkExec(FExec, C);
							SetVarPin(FExec, *VN(TEXT("RcSLetters")), Out(C));
							SLog(FExec, TEXT("visit: Letters of Recommendation held="), IntS(MakeVarGet(*VN(TEXT("RcSLetters")))));
							// 1.6.0 (Aden 22 Dec): the base game reads the Letters the colony holds. Once it has 8 pirate favour it hands
							// out Letter 1 (when 0 are held) and Letter 2 (when exactly 1 is held), grants Cannon Production
							// (unlock.cannonDefenses) at 2 held, and offers a Claw letter quest each season only while 2 are held. So the
							// offer waits until Cannon Production is granted, and is made only while the colony holds 3 or more: spending
							// 1 still leaves the 2 the base game needs.
							UEdGraphPin* LettersOk = IntOp(TEXT("GreaterEqual_IntInt"), MakeVarGet(*VN(TEXT("RcSLetters"))), TEXT("3"));
							UEdGraphPin* CannonProd = HasUnlockKey(FExec, SelfPin, TEXT("unlock.cannonDefenses"));
							if (!CannonProd) UE_LOG(LogRoyalClawsBuild, Warning, TEXT("[Survivors] %s: HasUnlock missing, gating on Letters held only"), MCfg.Name);
							IfThen(FExec, CannonProd ? BoolOp(TEXT("BooleanAND"), CannonProd, LettersOk) : LettersOk, [&](UEdGraphPin*& YExec) {
								// Keys rotate 1..10 by offers made so far (a refused key stays in the started set).
								SetVarPin(YExec, *VN(TEXT("RcSKey")), Cat(Lit(KeyN(TEXT("quest.rc.s%d."))),
									IntS(IntOp(TEXT("Add_IntInt"), IntOp(TEXT("Percent_IntInt"), MakeVarGet(*VN(TEXT("RcSCount"))), TEXT("10")), TEXT("1")))));
								StartQuest(YExec, ApiPin, SelfPin, [&]() { return MakeVarGet(*VN(TEXT("RcSKey"))); });
								SetVarLit(YExec, *VN(TEXT("RcSState")), TEXT("offered"));
								SetVarPin(YExec, *VN(TEXT("RcSCount")), IntOp(TEXT("Add_IntInt"), MakeVarGet(*VN(TEXT("RcSCount"))), TEXT("1")));
								SaveS(YExec);
								SLog(YExec, TEXT("offered: "), MakeVarGet(*VN(TEXT("RcSKey"))));
							}, NoOp);
						}, NoOp);
					}, NoOp);
					UE_LOG(LogRoyalClawsBuild, Display, TEXT("[Survivors] %s: offered at a tax visit once Cannon Production is granted, while the colony holds 3+ Letters of Recommendation"), MCfg.Name);
					}();
					// --- The bar-keeper order (step 5): once this Claw's tavern stands, their tax ship brings a letter asking for 30 of
					//     their drink (quest.rc.b<c>.<n>, a ResourceTurnIn) for a Letter of Recommendation (1.6.0) and 2 Regard. The reward also pays
					//     the hidden token rc_b<c>_token, so a delivered order (token held) is told from a dropped one. Once per
					//     save; refused, ignored or dropped, it is offered again at a later visit. State in the mod save:
					//     rc_b<c>_state ""/offered/accepted/done, rc_b<c>_key, rc_b<c>_offers; RegardBar_<c> = 2 once done. ---
					[&]() {
					if (!SBankProp || !FnSResCount || !TavernClasses[MC])
					{
						UE_LOG(LogRoyalClawsBuild, Warning, TEXT("[Barkeep] %s: SKIPPED (bank read %d, tavern class %d)"), MCfg.Name, SBankProp && FnSResCount, TavernClasses[MC] != nullptr);
						return;
					}
					auto SaveB = [&](UEdGraphPin*& Exec) {
						WriteSave(Exec, ApiPin, SelfPin, *KeyN(TEXT("rc_b%d_state")), MakeVarGet(*VN(TEXT("RcBState"))), nullptr);
						WriteSave(Exec, ApiPin, SelfPin, *KeyN(TEXT("rc_b%d_key")), MakeVarGet(*VN(TEXT("RcBKey"))), nullptr);
						WriteSave(Exec, ApiPin, SelfPin, *KeyN(TEXT("rc_b%d_offers")), IntS(MakeVarGet(*VN(TEXT("RcBCount")))), nullptr);
					};
					auto BLog = [&](UEdGraphPin*& Exec, const TCHAR* Prefix, UEdGraphPin* Val) {
						EmitLogPin(Graph, Schema, ModApiClass, Exec, ApiPin, SelfPin, FString::Printf(TEXT("[RoyalClaws] Barkeep %s "), MCfg.Name) + Prefix, Val);
					};
					// The hidden token the order's reward pays: held means the order was delivered.
					auto ReadTokens = [&](UEdGraphPin*& Exec) {
						UK2Node_CallFunction* C = MakeCall(Graph, FnSResCount);
						Schema->TryCreateConnection(GetMember(GetSys(Exec, SelfPin), SBankProp, ArcoSystemsClass), C->FindPin(UEdGraphSchema_K2::PN_Self, EGPD_Input));
						Schema->TryCreateConnection(StrName(Lit(KeyN(TEXT("rc_b%d_token")))), FindPinCI(C, TEXT("Resource"), EGPD_Input));
						if (C->FindPin(UEdGraphSchema_K2::PN_Execute)) LinkExec(Exec, C);
						SetVarPin(Exec, *VN(TEXT("RcBTokens")), Out(C));
					};
					auto MarkDone = [&](UEdGraphPin*& Exec, const TCHAR* Why) {
						SetVarLit(Exec, *VN(TEXT("RcBState")), TEXT("done"));
						SaveB(Exec);
						WriteSave(Exec, ApiPin, SelfPin, *KeyN(TEXT("RegardBar_%d")), nullptr, TEXT("2"));
						BLog(Exec, Why, MakeVarGet(*VN(TEXT("RcBKey"))));
					};
					IfThen(PExec, StrEq(MakeVarGet(*VN(TEXT("RcBState"))), nullptr, TEXT("offered")), [&](UEdGraphPin*& OExec) {
						if (CheckActive(OExec, SelfPin, TEXT("RcBKey"), TEXT("bRcBActive")))
						{
							IfThen(OExec, MakeVarGet(*VN(TEXT("bRcBActive"))), [&](UEdGraphPin*& AExec) {
								SetVarLit(AExec, *VN(TEXT("RcBState")), TEXT("accepted"));
								SaveB(AExec);
								BLog(AExec, TEXT("order accepted: "), MakeVarGet(*VN(TEXT("RcBKey"))));
							}, NoOp);
						}
					}, NoOp);
					IfThen(PExec, StrEq(MakeVarGet(*VN(TEXT("RcBState"))), nullptr, TEXT("accepted")), [&](UEdGraphPin*& AExec) {
						if (CheckActive(AExec, SelfPin, TEXT("RcBKey"), TEXT("bRcBActive")))
						{
							IfThen(AExec, MakeVarGet(*VN(TEXT("bRcBActive"))), NoOp, [&](UEdGraphPin*& DExec) {
								ReadTokens(DExec);
								IfThen(DExec, IntOp(TEXT("GreaterEqual_IntInt"), MakeVarGet(*VN(TEXT("RcBTokens"))), TEXT("1")), [&](UEdGraphPin*& YExec) {
									MarkDone(YExec, TEXT("order delivered, Regard +2: "));
								}, [&](UEdGraphPin*& NExec) {
									SetVarLit(NExec, *VN(TEXT("RcBState")), TEXT(""));
									SaveB(NExec);
									BLog(NExec, TEXT("order dropped, may offer again: "), MakeVarGet(*VN(TEXT("RcBKey"))));
								});
							});
						}
					}, NoOp);
					// A visit: this Claw's tax ship has just docked.
					IfThen(PExec, BoolOp(TEXT("BooleanAND"), PDocked, NotB(MakeVarGet(*VN(TEXT("bRcPDockSeen"))))), [&](UEdGraphPin*& VExec) {
						IfThen(VExec, StrEq(MakeVarGet(*VN(TEXT("RcBState"))), nullptr, TEXT("offered")), [&](UEdGraphPin*& OExec) {
							UEdGraphPin* Started = KeyStarted(OExec, SelfPin, TEXT("RcBKey"));
							const bool bAct = CheckActive(OExec, SelfPin, TEXT("RcBKey"), TEXT("bRcBActive"));
							if (Started && bAct)
							{
								IfThen(OExec, BoolOp(TEXT("BooleanAND"), Started, NotB(MakeVarGet(*VN(TEXT("bRcBActive"))))), [&](UEdGraphPin*& RExec) {
									BLog(RExec, TEXT("order refused (or never answered), may offer again: "), MakeVarGet(*VN(TEXT("RcBKey"))));
									SetVarLit(RExec, *VN(TEXT("RcBState")), TEXT(""));
								}, NoOp);
							}
						}, NoOp);
						IfThen(VExec, StrEq(MakeVarGet(*VN(TEXT("RcBState"))), nullptr, TEXT("")), [&](UEdGraphPin*& FExec) {
							// Save data lost but the order was delivered (token held): repair, so the Regard stays.
							ReadTokens(FExec);
							IfThen(FExec, IntOp(TEXT("GreaterEqual_IntInt"), MakeVarGet(*VN(TEXT("RcBTokens"))), TEXT("1")), [&](UEdGraphPin*& TExec) {
								MarkDone(TExec, TEXT("token held without a done mod save, repaired: "));
							}, [&](UEdGraphPin*& NExec) {
								UK2Node_CallFunction* All = MakeCall(Graph, UGameplayStatics::StaticClass()->FindFunctionByName(TEXT("GetAllActorsOfClass")));
								Schema->TryCreateConnection(SelfPin, FindPinCI(All, TEXT("WorldContextObject"), EGPD_Input));
								FindPinCI(All, TEXT("ActorClass"), EGPD_Input)->DefaultObject = TavernClasses[MC];
								LinkExec(NExec, All);
								UK2Node_CallArrayFunction* Len = MakeArrayFn(TEXT("Array_Length"));
								Schema->TryCreateConnection(FindPinCI(All, TEXT("OutActors"), EGPD_Output), FindPinCI(Len, TEXT("TargetArray"), EGPD_Input));
								Len->PinConnectionListChanged(FindPinCI(Len, TEXT("TargetArray"), EGPD_Input));
								SetVarPin(NExec, *VN(TEXT("RcBTaverns")), FindPinCI(Len, TEXT("ReturnValue"), EGPD_Output));
								BLog(NExec, TEXT("visit: taverns standing="), IntS(MakeVarGet(*VN(TEXT("RcBTaverns")))));
								// 1.6.0 (Aden 22 Dec): the order pays a Letter of Recommendation. The base game hands out Letters 1 and 2
								// itself (only while 0 or exactly 1 are held, with the export options unlock and "News of Stormie") and
								// grants Cannon Production at 2 held, so a Letter earned earlier would make it skip those. The order
								// therefore waits until Cannon Production (unlock.cannonDefenses) is granted.
								UEdGraphPin* TavernUp = IntOp(TEXT("GreaterEqual_IntInt"), MakeVarGet(*VN(TEXT("RcBTaverns"))), TEXT("1"));
								UEdGraphPin* BCannonProd = HasUnlockKey(NExec, SelfPin, TEXT("unlock.cannonDefenses"));
								if (!BCannonProd) UE_LOG(LogRoyalClawsBuild, Warning, TEXT("[Barkeep] %s: HasUnlock missing, gating on the tavern only"), MCfg.Name);
								IfThen(NExec, BCannonProd ? BoolOp(TEXT("BooleanAND"), TavernUp, BCannonProd) : TavernUp, [&](UEdGraphPin*& YExec) {
									SetVarPin(YExec, *VN(TEXT("RcBKey")), Cat(Lit(KeyN(TEXT("quest.rc.b%d."))),
										IntS(IntOp(TEXT("Add_IntInt"), IntOp(TEXT("Percent_IntInt"), MakeVarGet(*VN(TEXT("RcBCount"))), TEXT("10")), TEXT("1")))));
									StartQuest(YExec, ApiPin, SelfPin, [&]() { return MakeVarGet(*VN(TEXT("RcBKey"))); });
									SetVarLit(YExec, *VN(TEXT("RcBState")), TEXT("offered"));
									SetVarPin(YExec, *VN(TEXT("RcBCount")), IntOp(TEXT("Add_IntInt"), MakeVarGet(*VN(TEXT("RcBCount"))), TEXT("1")));
									SaveB(YExec);
									BLog(YExec, TEXT("offered: "), MakeVarGet(*VN(TEXT("RcBKey"))));
								}, NoOp);
							});
						}, NoOp);
					}, NoOp);
					UE_LOG(LogRoyalClawsBuild, Display, TEXT("[Barkeep] %s: order offered at a tax visit once the tavern stands and Cannon Production is granted"), MCfg.Name);
					}();
					// --- The late-game gold quests (1.6.1, Aden 22 Dec): at this Claw's tax visit, once Cannon Production is granted
					//     (so the Letter never pre-empts the base game's own Letters 1 and 2), this Claw's island mission is done
					//     (RcMState "done": their port exists) and the colony holds at least the gold asked, the Claw asks for
					//     Gold Bars (quest.rc.g<c>.<n>, a ResourceTurnIn: Persiana 8, Birman 12, Maine 21, as GOLD_QUESTS in
					//     generate_mod_data.py) for a Letter of Recommendation and 2 Regard. The reward also pays the hidden token
					//     rc_g<c>_token, so a delivered quest is told from a dropped one. Once per save; refused, ignored or
					//     dropped, it is offered again at a later visit. Test mode (the island missions' option) skips the Cannon
					//     Production and port conditions, never the gold. State in the mod save: rc_g<c>_state
					//     ""/offered/accepted/done, rc_g<c>_key, rc_g<c>_offers; RegardGold_<c> = 2 once done. ---
					[&]() {
					static const int32 GoldAsk[3] = { 8, 12, 21 };
					if (!SBankProp || !FnSResCount)
					{
						UE_LOG(LogRoyalClawsBuild, Warning, TEXT("[GoldQuest] %s: SKIPPED (no player bank read)"), MCfg.Name);
						return;
					}
					auto SaveG = [&](UEdGraphPin*& Exec) {
						WriteSave(Exec, ApiPin, SelfPin, *KeyN(TEXT("rc_g%d_state")), MakeVarGet(*VN(TEXT("RcGState"))), nullptr);
						WriteSave(Exec, ApiPin, SelfPin, *KeyN(TEXT("rc_g%d_key")), MakeVarGet(*VN(TEXT("RcGKey"))), nullptr);
						WriteSave(Exec, ApiPin, SelfPin, *KeyN(TEXT("rc_g%d_offers")), IntS(MakeVarGet(*VN(TEXT("RcGCount")))), nullptr);
					};
					auto GoldLog = [&](UEdGraphPin*& Exec, const TCHAR* Prefix, UEdGraphPin* Val) {
						EmitLogPin(Graph, Schema, ModApiClass, Exec, ApiPin, SelfPin, FString::Printf(TEXT("[RoyalClaws] GoldQuest %s "), MCfg.Name) + Prefix, Val);
					};
					auto ReadRes = [&](UEdGraphPin*& Exec, const FString& Res, const TCHAR* Var) {
						UK2Node_CallFunction* C = MakeCall(Graph, FnSResCount);
						Schema->TryCreateConnection(GetMember(GetSys(Exec, SelfPin), SBankProp, ArcoSystemsClass), C->FindPin(UEdGraphSchema_K2::PN_Self, EGPD_Input));
						Schema->TryCreateConnection(StrName(Lit(Res)), FindPinCI(C, TEXT("Resource"), EGPD_Input));
						if (C->FindPin(UEdGraphSchema_K2::PN_Execute)) LinkExec(Exec, C);
						SetVarPin(Exec, *VN(Var), Out(C));
					};
					auto MarkDone = [&](UEdGraphPin*& Exec, const TCHAR* Why) {
						SetVarLit(Exec, *VN(TEXT("RcGState")), TEXT("done"));
						SaveG(Exec);
						WriteSave(Exec, ApiPin, SelfPin, *KeyN(TEXT("RegardGold_%d")), nullptr, TEXT("2"));
						GoldLog(Exec, Why, MakeVarGet(*VN(TEXT("RcGKey"))));
					};
					IfThen(PExec, StrEq(MakeVarGet(*VN(TEXT("RcGState"))), nullptr, TEXT("offered")), [&](UEdGraphPin*& OExec) {
						if (CheckActive(OExec, SelfPin, TEXT("RcGKey"), TEXT("bRcGActive")))
						{
							IfThen(OExec, MakeVarGet(*VN(TEXT("bRcGActive"))), [&](UEdGraphPin*& AExec) {
								SetVarLit(AExec, *VN(TEXT("RcGState")), TEXT("accepted"));
								SaveG(AExec);
								GoldLog(AExec, TEXT("accepted: "), MakeVarGet(*VN(TEXT("RcGKey"))));
							}, NoOp);
						}
					}, NoOp);
					IfThen(PExec, StrEq(MakeVarGet(*VN(TEXT("RcGState"))), nullptr, TEXT("accepted")), [&](UEdGraphPin*& AExec) {
						if (CheckActive(AExec, SelfPin, TEXT("RcGKey"), TEXT("bRcGActive")))
						{
							IfThen(AExec, MakeVarGet(*VN(TEXT("bRcGActive"))), NoOp, [&](UEdGraphPin*& DExec) {
								ReadRes(DExec, KeyN(TEXT("rc_g%d_token")), TEXT("RcGTokens"));
								IfThen(DExec, IntOp(TEXT("GreaterEqual_IntInt"), MakeVarGet(*VN(TEXT("RcGTokens"))), TEXT("1")), [&](UEdGraphPin*& YExec) {
									MarkDone(YExec, TEXT("gold delivered, Letter and Regard +2: "));
								}, [&](UEdGraphPin*& NExec) {
									SetVarLit(NExec, *VN(TEXT("RcGState")), TEXT(""));
									SaveG(NExec);
									GoldLog(NExec, TEXT("dropped, may offer again: "), MakeVarGet(*VN(TEXT("RcGKey"))));
								});
							});
						}
					}, NoOp);
					// A visit: this Claw's tax ship has just docked.
					IfThen(PExec, BoolOp(TEXT("BooleanAND"), PDocked, NotB(MakeVarGet(*VN(TEXT("bRcPDockSeen"))))), [&](UEdGraphPin*& VExec) {
						IfThen(VExec, StrEq(MakeVarGet(*VN(TEXT("RcGState"))), nullptr, TEXT("offered")), [&](UEdGraphPin*& OExec) {
							UEdGraphPin* Started = KeyStarted(OExec, SelfPin, TEXT("RcGKey"));
							const bool bAct = CheckActive(OExec, SelfPin, TEXT("RcGKey"), TEXT("bRcGActive"));
							if (Started && bAct)
							{
								IfThen(OExec, BoolOp(TEXT("BooleanAND"), Started, NotB(MakeVarGet(*VN(TEXT("bRcGActive"))))), [&](UEdGraphPin*& RExec) {
									GoldLog(RExec, TEXT("refused (or never answered), may offer again: "), MakeVarGet(*VN(TEXT("RcGKey"))));
									SetVarLit(RExec, *VN(TEXT("RcGState")), TEXT(""));
								}, NoOp);
							}
						}, NoOp);
						IfThen(VExec, StrEq(MakeVarGet(*VN(TEXT("RcGState"))), nullptr, TEXT("")), [&](UEdGraphPin*& FExec) {
							// Save data lost but the quest was delivered (token held): repair, so the Regard stays.
							ReadRes(FExec, KeyN(TEXT("rc_g%d_token")), TEXT("RcGTokens"));
							IfThen(FExec, IntOp(TEXT("GreaterEqual_IntInt"), MakeVarGet(*VN(TEXT("RcGTokens"))), TEXT("1")), [&](UEdGraphPin*& TExec) {
								MarkDone(TExec, TEXT("token held without a done mod save, repaired: "));
							}, [&](UEdGraphPin*& NExec) {
								ReadRes(NExec, TEXT("goldbar"), TEXT("RcGGold"));
								TestMode(NExec, ApiPin, SelfPin);
								UEdGraphPin* GCannonProd = HasUnlockKey(NExec, SelfPin, TEXT("unlock.cannonDefenses"));
								if (!GCannonProd) UE_LOG(LogRoyalClawsBuild, Warning, TEXT("[GoldQuest] %s: HasUnlock missing, gating on the port and gold only"), MCfg.Name);
								UEdGraphPin* PortDone = StrEq(MakeVarGet(*VN(TEXT("RcMState"))), nullptr, TEXT("done"));
								UEdGraphPin* Late = GCannonProd ? BoolOp(TEXT("BooleanAND"), GCannonProd, PortDone) : PortDone;
								Late = BoolOp(TEXT("BooleanOR"), Late, MakeVarGet(*VN(TEXT("bRcMTest"))));
								UEdGraphPin* GoldOk = IntOp(TEXT("GreaterEqual_IntInt"), MakeVarGet(*VN(TEXT("RcGGold"))), *FString::FromInt(GoldAsk[MC]));
								GoldLog(NExec, TEXT("visit: gold held="), IntS(MakeVarGet(*VN(TEXT("RcGGold")))));
								IfThen(NExec, BoolOp(TEXT("BooleanAND"), Late, GoldOk), [&](UEdGraphPin*& YExec) {
									SetVarPin(YExec, *VN(TEXT("RcGKey")), Cat(Lit(KeyN(TEXT("quest.rc.g%d."))),
										IntS(IntOp(TEXT("Add_IntInt"), IntOp(TEXT("Percent_IntInt"), MakeVarGet(*VN(TEXT("RcGCount"))), TEXT("10")), TEXT("1")))));
									StartQuest(YExec, ApiPin, SelfPin, [&]() { return MakeVarGet(*VN(TEXT("RcGKey"))); });
									SetVarLit(YExec, *VN(TEXT("RcGState")), TEXT("offered"));
									SetVarPin(YExec, *VN(TEXT("RcGCount")), IntOp(TEXT("Add_IntInt"), MakeVarGet(*VN(TEXT("RcGCount"))), TEXT("1")));
									SaveG(YExec);
									GoldLog(YExec, TEXT("offered: "), MakeVarGet(*VN(TEXT("RcGKey"))));
								}, NoOp);
							});
						}, NoOp);
					}, NoOp);
					UE_LOG(LogRoyalClawsBuild, Display, TEXT("[GoldQuest] %s: %d Gold Bars offered at a tax visit once Cannon Production is granted and the island mission is done"), MCfg.Name, GoldAsk[MC]);
					}();
					SetVarPin(PExec, *VN(TEXT("bRcPDockSeen")), PDocked);
					IfThen(PExec, StrEq(MakeVarGet(*VN(TEXT("RcMState"))), nullptr, TEXT("done")), NoOp, [&](UEdGraphPin*& WExec) {
						TestMode(WExec, ApiPin, SelfPin);
						// A visit: Birman's tax ship has just docked, or (test mode) the first check after a load.
						UEdGraphPin* BirmanDocked = BoolOp(TEXT("BooleanAND"), MakeVarGet(TEXT("IsTaxShipPresent")), IntOp(TEXT("EqualEqual_IntInt"), MakeVarGet(TEXT("DisplayedHouse")), *FString::FromInt(MC)));
						UEdGraphPin* Visit = BoolOp(TEXT("BooleanOR"), BoolOp(TEXT("BooleanAND"), BoolOp(TEXT("BooleanAND"), BirmanDocked, NotB(MakeVarGet(*VN(TEXT("bRcMDockSeen"))))),
								NotB(MakeVarGet(*VN(TEXT("bRcPNow"))))),
							BoolOp(TEXT("BooleanAND"), MakeVarGet(*VN(TEXT("bRcMTest"))), MakeVarGet(*VN(TEXT("bRcMFirstPoll")))));
						IfThen(WExec, Visit, [&](UEdGraphPin*& VExec) {
							UEdGraphPin* Cannons = HasCannons(VExec, SelfPin);
							// 1.6.0 (Aden 22 Dec): a cleared pirate island pays a Letter of Recommendation, so the missions also wait for
							// Cannon Production (unlock.cannonDefenses): the base game hands out its own Letters 1 and 2 only while 0 or
							// exactly 1 are held, and an earlier Letter would make it skip them (and the export options unlock).
							UEdGraphPin* MCannonProd = HasUnlockKey(VExec, SelfPin, TEXT("unlock.cannonDefenses"));
							if (Cannons && MCannonProd) Cannons = BoolOp(TEXT("BooleanAND"), Cannons, MCannonProd);
							UEdGraphPin* Gate = Cannons ? BoolOp(TEXT("BooleanOR"), Cannons, MakeVarGet(*VN(TEXT("bRcMTest")))) : MakeVarGet(*VN(TEXT("bRcMTest")));
							MLog(VExec, ApiPin, SelfPin, TEXT("visit: state="), Line({ { TEXT("'"), MakeVarGet(*VN(TEXT("RcMState"))) },
								{ TEXT("' bronze cannons and Cannon Production="), Cannons ? BoolS(Cannons) : Lit(TEXT("not built")) },
								{ TEXT(" test mode="), BoolS(MakeVarGet(*VN(TEXT("bRcMTest")))) } }));
							IfThen(VExec, Gate, [&](UEdGraphPin*& GExec) {
								// An earlier offer: still running, or refused (started but not active) and made again below.
								IfThen(GExec, StrEq(MakeVarGet(*VN(TEXT("RcMState"))), nullptr, TEXT("offered")), [&](UEdGraphPin*& OExec) {
									UEdGraphPin* Started = KeyStarted(OExec, SelfPin);
									const bool bAct = CheckActive(OExec, SelfPin);
									MLog(OExec, ApiPin, SelfPin, TEXT("visit: earlier offer "), Line({ { TEXT(""), MakeVarGet(*VN(TEXT("RcMKey"))) },
										{ TEXT(" started="), Started ? BoolS(Started) : Lit(TEXT("?")) }, { TEXT(" active="), bAct ? BoolS(MakeVarGet(*VN(TEXT("bRcMActive")))) : Lit(TEXT("?")) } }));
									if (Started && bAct)
									{
										IfThen(OExec, BoolOp(TEXT("BooleanAND"), Started, NotB(MakeVarGet(*VN(TEXT("bRcMActive"))))), [&](UEdGraphPin*& RExec) {
											MLog(RExec, ApiPin, SelfPin, TEXT("refused (or never answered), offering again: "), MakeVarGet(*VN(TEXT("RcMKey"))));
											SetVarLit(RExec, *VN(TEXT("RcMState")), TEXT(""));
										}, NoOp);
									}
								}, NoOp);
								// The offer.
								IfThen(GExec, StrEq(MakeVarGet(*VN(TEXT("RcMState"))), nullptr, TEXT("")), [&](UEdGraphPin*& FExec) {
									FindIslands(FExec, SelfPin);
									SetVarLit(FExec, *VN(TEXT("RcMKind")), TEXT("pirate"));
									ClearArr(FExec, *VN(TEXT("RcMCands")));
									for (int32 Pass = 0; Pass < 2; ++Pass)
									{
										auto Collect = [&](UEdGraphPin*& CExec) {
											EmitForEachVarArray(CExec, *VN(TEXT("RcMIslands")), *VN(TEXT("RcMIdx")), [&](UEdGraphPin*& IExec, UEdGraphPin* Isl) {
												UEdGraphPin* Fits = Pass == 0 ? IsPirate(Isl) : StrEq(FactionOf(Isl), nullptr, TEXT("neutral"));
												// Never a Claw's port, nor an island another Claw has asked for or holds.
												UEdGraphPin* Free = NotB(StartsWithS(NameS(Field(Isl, TEXT("personalityId"))), TEXT("rc.")));
												for (int32 OC = 0; OC < 3; ++OC)
												{
													if (OC == MC) continue;
													UEdGraphPin* Theirs = BoolOp(TEXT("BooleanAND"), StrEq(IdOf(Isl), MakeVarGet(*FString::Printf(TEXT("RcMTgtId_%d"), OC)), nullptr),
														NotB(StrEq(MakeVarGet(*FString::Printf(TEXT("RcMState_%d"), OC)), nullptr, TEXT(""))));
													Free = BoolOp(TEXT("BooleanAND"), Free, NotB(Theirs));
												}
												IfThen(IExec, BoolOp(TEXT("BooleanAND"), BoolOp(TEXT("BooleanAND"), Fits, Field(Isl, TEXT("isKnownIsland"))), Free), [&](UEdGraphPin*& YExec) {
													UK2Node_CallArrayFunction* A = MakeArrayFn(TEXT("Array_Add"));
													check(Schema->TryCreateConnection(MakeVarGet(*VN(TEXT("RcMCands"))), FindPinCI(A, TEXT("TargetArray"), EGPD_Input)));
													Schema->TryCreateConnection(Isl, FindPinCI(A, TEXT("NewItem"), EGPD_Input));
													LinkExec(YExec, A);
												}, NoOp);
											});
										};
										if (Pass == 0) Collect(FExec);
										else
										{
											// No discovered pirate island: a discovered empty island to claim instead.
											IfThen(FExec, IntOp(TEXT("EqualEqual_IntInt"), ArrLen(MakeVarGet(*VN(TEXT("RcMCands")))), TEXT("0")), [&](UEdGraphPin*& EExec) {
												SetVarLit(EExec, *VN(TEXT("RcMKind")), TEXT("empty"));
												Collect(EExec);
											}, NoOp);
										}
									}
									IfThen(FExec, IntOp(TEXT("Greater_IntInt"), ArrLen(MakeVarGet(*VN(TEXT("RcMCands")))), TEXT("0")), [&](UEdGraphPin*& YExec) {
										UK2Node_CallFunction* Rnd = MakeCall(Graph, UKismetMathLibrary::StaticClass()->FindFunctionByName(TEXT("RandomIntegerInRange")));
										Schema->TrySetDefaultValue(*FindPinCI(Rnd, TEXT("Min"), EGPD_Input), TEXT("0"));
										Schema->TryCreateConnection(IntOp(TEXT("Subtract_IntInt"), ArrLen(MakeVarGet(*VN(TEXT("RcMCands")))), TEXT("1")), FindPinCI(Rnd, TEXT("Max"), EGPD_Input));
										SetVarPin(YExec, *VN(TEXT("RcMIdx")), Out(Rnd));
										UK2Node_CallArrayFunction* G = MakeArrayFn(TEXT("Array_Get"));
										check(Schema->TryCreateConnection(MakeVarGet(*VN(TEXT("RcMCands"))), FindPinCI(G, TEXT("TargetArray"), EGPD_Input)));
										Schema->TryCreateConnection(MakeVarGet(*VN(TEXT("RcMIdx"))), FindPinCI(G, TEXT("Index"), EGPD_Input));
										SetVarPin(YExec, *VN(TEXT("RcMTarget")), FindPinCI(G, TEXT("Item"), EGPD_Output));
										SetVarPin(YExec, *VN(TEXT("RcMTgtId")), IdOf(MakeVarGet(*VN(TEXT("RcMTarget")))));
										SetVarPin(YExec, *VN(TEXT("RcMName")), Field(MakeVarGet(*VN(TEXT("RcMTarget"))), TEXT("DisplayName")));
										SetVarPin(YExec, *VN(TEXT("RcMLabel")), GridLabel(YExec, MakeVarGet(*VN(TEXT("RcMTarget")))));
										// Keys rotate 1..5 by offers made so far (a refused key stays in the started set).
										UK2Node_CallFunction* Clamp = MakeCall(Graph, UKismetMathLibrary::StaticClass()->FindFunctionByName(TEXT("Clamp")));
										Schema->TryCreateConnection(MakeVarGet(*VN(TEXT("RcMCount"))), FindPinCI(Clamp, TEXT("Value"), EGPD_Input));
										Schema->TrySetDefaultValue(*FindPinCI(Clamp, TEXT("Min"), EGPD_Input), TEXT("0"));
										Schema->TrySetDefaultValue(*FindPinCI(Clamp, TEXT("Max"), EGPD_Input), TEXT("4"));
										SetVarPin(YExec, *VN(TEXT("RcMKey")), Cat(Cat(Lit(KeyN(TEXT("quest.rc.m%d."))), MakeVarGet(*VN(TEXT("RcMKind")))), Cat(Lit(TEXT(".")), IntS(IntOp(TEXT("Add_IntInt"), Out(Clamp), TEXT("1"))))));
										// The letter, in the active language, with the island and its square.
										UEdGraphPin* Tpl = Word(YExec, SelfPin, Cat(Lit(KeyN(TEXT("rc.m%d.body."))), MakeVarGet(*VN(TEXT("RcMKind")))));
										SetVarPin(YExec, *VN(TEXT("RcMBody")), Repl(Repl(Tpl, TEXT("{island}"), MakeVarGet(*VN(TEXT("RcMName")))), TEXT("{square}"), MakeVarGet(*VN(TEXT("RcMLabel")))));
										auto AddLetter = [&](UEdGraphPin*& AExec, UEdGraphPin* LangPin, const TCHAR* LangLit) {
											UK2Node_CallFunction* AddStr = MakeModApiCall(Graph, ModApiClass, TEXT("AddNewStrings"), ApiPin, SelfPin);
											if (LangPin) Schema->TryCreateConnection(LangPin, FindPinCI(AddStr, TEXT("langId"), EGPD_Input));
											else Schema->TrySetDefaultValue(*FindPinCI(AddStr, TEXT("langId"), EGPD_Input), LangLit);
											TArray<UEdGraphPin*> KeyPins, ValPins;
											MakeStringMapInto(Graph, Schema, FindPinCI(AddStr, TEXT("idStringPairs"), EGPD_Input), 1, KeyPins, ValPins);
											Schema->TrySetDefaultValue(*KeyPins[0], KeyN(TEXT("rc.m%d.letter")));
											Schema->TryCreateConnection(MakeVarGet(*VN(TEXT("RcMBody"))), ValPins[0]);
											LinkExec(AExec, AddStr);
										};
										AddLetter(YExec, nullptr, TEXT("en"));
										UEdGraphPin* OtherLang = BoolOp(TEXT("BooleanAND"), NotB(StrEq(MakeVarGet(TEXT("ActiveLangStr")), nullptr, TEXT("en"))),
											NotB(StrEq(MakeVarGet(TEXT("ActiveLangStr")), nullptr, TEXT("unknown"))));
										IfThen(YExec, OtherLang, [&](UEdGraphPin*& LExec2) { AddLetter(LExec2, MakeVarGet(TEXT("ActiveLangStr")), nullptr); }, NoOp);
										MLog(YExec, ApiPin, SelfPin, TEXT("letter ("), Line({ { TEXT(""), MakeVarGet(TEXT("ActiveLangStr")) }, { TEXT("): "), MakeVarGet(*VN(TEXT("RcMBody"))) } }));
										StartQuest(YExec, ApiPin, SelfPin, [&]() { return MakeVarGet(*VN(TEXT("RcMKey"))); });
										UEdGraphPin* After = KeyStarted(YExec, SelfPin);
										SetVarLit(YExec, *VN(TEXT("RcMState")), TEXT("offered"));
										SetVarPin(YExec, *VN(TEXT("RcMCount")), IntOp(TEXT("Add_IntInt"), MakeVarGet(*VN(TEXT("RcMCount"))), TEXT("1")));
										SaveState(YExec, ApiPin, SelfPin);
										SpawnFlag(YExec, SelfPin, TEXT("1.0"), FlagClasses[MC]);
										MLog(YExec, ApiPin, SelfPin, TEXT("offered: "), Line({ { TEXT(""), MakeVarGet(*VN(TEXT("RcMKey"))) }, { TEXT(" started now="), After ? BoolS(After) : Lit(TEXT("?")) },
											{ TEXT(" kind="), MakeVarGet(*VN(TEXT("RcMKind"))) }, { TEXT(" of "), IntS(ArrLen(MakeVarGet(*VN(TEXT("RcMCands"))))) },
											{ TEXT(" candidates, target "), IslandLine(YExec, MakeVarGet(*VN(TEXT("RcMTarget")))) } }));
									}, [&](UEdGraphPin*& NExec) {
										MLogText(NExec, ApiPin, SelfPin, TEXT("no discovered pirate or empty island yet; Birman will ask at his next visit"));
									});
								}, NoOp);
							}, NoOp);
						}, NoOp);
						SetVarPin(WExec, *VN(TEXT("bRcMDockSeen")), BirmanDocked);
						SetVarLit(WExec, *VN(TEXT("bRcMFirstPoll")), TEXT("false"));

						// While offered: has the island been taken?
						IfThen(WExec, StrEq(MakeVarGet(*VN(TEXT("RcMState"))), nullptr, TEXT("offered")), [&](UEdGraphPin*& CExec) {
							FindIslands(CExec, SelfPin);
							FindTarget(CExec);
							CheckActive(CExec, SelfPin);
							SetVarLit(CExec, *VN(TEXT("bRcMHit")), TEXT("false"));
							IfThen(CExec, Valid(MakeVarGet(*VN(TEXT("RcMTarget")))), [&](UEdGraphPin*& TExec) {
								IfThen(TExec, StrEq(MakeVarGet(*VN(TEXT("RcMKind"))), nullptr, TEXT("pirate")), [&](UEdGraphPin*& PExec2) {
									SetVarPin(PExec2, *VN(TEXT("bRcMHit")), NotB(IsPirate(MakeVarGet(*VN(TEXT("RcMTarget"))))));
								}, [&](UEdGraphPin*& EExec) {
									// Empty island: a player ship (its home island's faction is "Player") within one square.
									if (OwningP)
									{
										UK2Node_CallFunction* GetAll = MakeCall(Graph, UGameplayStatics::StaticClass()->FindFunctionByName(TEXT("GetAllActorsOfClass")));
										Schema->TryCreateConnection(SelfPin, FindPinCI(GetAll, TEXT("WorldContextObject"), EGPD_Input));
										FindPinCI(GetAll, TEXT("ActorClass"), EGPD_Input)->DefaultObject = NauticalShipClass;
										LinkExec(EExec, GetAll);
										SetVarPin(EExec, *VN(TEXT("RcMShips")), FindPinCI(GetAll, TEXT("OutActors"), EGPD_Output));
										EmitForEachVarArray(EExec, *VN(TEXT("RcMShips")), *VN(TEXT("RcMJ")), [&](UEdGraphPin*& SExec2, UEdGraphPin* Ship) {
											UEdGraphPin* Home = GetMember(CastPure(Ship, NauticalShipClass), OwningP, NauticalShipClass);
											IfThen(SExec2, Valid(Home), [&](UEdGraphPin*& HExec) {
												UEdGraphPin* Mine = StrEq(FactionOf(GetMember(CastPure(Ship, NauticalShipClass), OwningP, NauticalShipClass)), nullptr, TEXT("Player"));
												UK2Node_CallFunction* D = MakeCall(Graph, UKismetMathLibrary::StaticClass()->FindFunctionByName(TEXT("Vector_Distance")));
												Schema->TryCreateConnection(ActorLoc(Ship), FindPinCI(D, TEXT("v1"), EGPD_Input));
												Schema->TryCreateConnection(ActorLoc(MakeVarGet(*VN(TEXT("RcMTarget")))), FindPinCI(D, TEXT("v2"), EGPD_Input));
												UK2Node_CallFunction* Reach = MakeCall(Graph, UKismetMathLibrary::StaticClass()->FindFunctionByName(TEXT("Multiply_DoubleDouble")));
												Schema->TryCreateConnection(MakeVarGet(*VN(TEXT("RcMCell"))), FindPinCI(Reach, TEXT("A"), EGPD_Input));
												Schema->TrySetDefaultValue(*FindPinCI(Reach, TEXT("B"), EGPD_Input), TEXT("1.5"));
												UEdGraphPin* Near = BoolOp(TEXT("LessEqual_DoubleDouble"), Out(D), Out(Reach));
												IfThen(HExec, Near, [&](UEdGraphPin*& NExec) {
													IfThen(NExec, Mine, [&](UEdGraphPin*& MExec) {
														SetVarLit(MExec, *VN(TEXT("bRcMHit")), TEXT("true"));
													}, [&](UEdGraphPin*& OExec) {
														MLog(OExec, ApiPin, SelfPin, TEXT("a ship not counted as the player's is near the target, its home island's owner is "),
															FactionOf(GetMember(CastPure(Ship, NauticalShipClass), OwningP, NauticalShipClass)));
													});
												}, NoOp);
											}, NoOp);
										});
									}
								});
							}, NoOp);
							// Taken while the quest is active (or, if the active check could not be built, while offered).
							UEdGraphPin* Done = bActiveMap ? BoolOp(TEXT("BooleanAND"), MakeVarGet(*VN(TEXT("bRcMHit"))), MakeVarGet(*VN(TEXT("bRcMActive")))) : MakeVarGet(*VN(TEXT("bRcMHit")));
							IfThen(CExec, Done, [&](UEdGraphPin*& DExec) {
								MLog(DExec, ApiPin, SelfPin, TEXT("island taken ("), Line({ { TEXT(""), MakeVarGet(*VN(TEXT("RcMKind"))) }, { TEXT(", test mode "), BoolS(MakeVarGet(*VN(TEXT("bRcMTest")))) },
									{ TEXT("), before: "), IslandLine(DExec, MakeVarGet(*VN(TEXT("RcMTarget")))) } }));
								UK2Node_CallFunction* CallF = MakeCall(Graph, FnSetFaction);
								Schema->TryCreateConnection(CastPure(MakeVarGet(*VN(TEXT("RcMTarget"))), IslandClass), FindPinCI(CallF, UEdGraphSchema_K2::PN_Self.ToString(), EGPD_Input));
								Schema->TrySetDefaultValue(*FindPinCI(CallF, TEXT("faction"), EGPD_Input), TEXT("whisker"));
								LinkExec(DExec, CallF);
								RegisterPort(DExec, ApiPin, SelfPin, TEXT("founded"));
								SetVarPin(DExec, *VN(TEXT("RcMNewName")), Repl(Word(DExec, SelfPin, Lit(KeyN(TEXT("rc.m%d.portname")))), TEXT("{island}"), Field(MakeVarGet(*VN(TEXT("RcMTarget"))), TEXT("DisplayName"))));
								MLog(DExec, ApiPin, SelfPin, TEXT("rename requested: "), MakeVarGet(*VN(TEXT("RcMNewName"))));
								SetTimerOn(DExec, SelfPin, *VN(TEXT("RcMissionRename")), TEXT("0.5"), false);
								IfThen(DExec, Valid(MakeVarGet(*VN(TEXT("RcMFlag")))), [&](UEdGraphPin*& FExec) {
									UK2Node_CallFunction* Kill = MakeCall(Graph, AActor::StaticClass()->FindFunctionByName(TEXT("K2_DestroyActor")));
									Schema->TryCreateConnection(MakeVarGet(*VN(TEXT("RcMFlag"))), FindPinCI(Kill, UEdGraphSchema_K2::PN_Self.ToString(), EGPD_Input));
									LinkExec(FExec, Kill);
								}, NoOp);
								SpawnFlag(DExec, SelfPin, TEXT("1.0"), PortFlagClasses[MC]);
								MLogText(DExec, ApiPin, SelfPin, TEXT("quest flag taken down, port flag raised"));
								WriteSave(DExec, ApiPin, SelfPin, *KeyN(TEXT("RegardMission_%d")), nullptr, TEXT("5"));
								SetVarLit(DExec, *VN(TEXT("RcMState")), TEXT("done"));
								SaveState(DExec, ApiPin, SelfPin);
								StartQuest(DExec, ApiPin, SelfPin, [&]() { return Lit(KeyN(TEXT("quest.rc.m%d.report"))); });
								MLog(DExec, ApiPin, SelfPin, TEXT("done: Regard +5 written, report quest sent; 20 gold bars only on the pirate rows, kind="), MakeVarGet(*VN(TEXT("RcMKind"))));
							}, NoOp);
							// A pirate island cleared before the quest was accepted: no reward; a new offer at the next visit.
							if (bActiveMap)
							{
								UEdGraphPin* Lost = BoolOp(TEXT("BooleanAND"), BoolOp(TEXT("BooleanAND"), MakeVarGet(*VN(TEXT("bRcMHit"))), NotB(MakeVarGet(*VN(TEXT("bRcMActive"))))),
									StrEq(MakeVarGet(*VN(TEXT("RcMKind"))), nullptr, TEXT("pirate")));
								IfThen(CExec, BoolOp(TEXT("BooleanAND"), Lost, StrEq(MakeVarGet(*VN(TEXT("RcMState"))), nullptr, TEXT("offered"))), [&](UEdGraphPin*& LExec2) {
									MLog(LExec2, ApiPin, SelfPin, TEXT("target cleared while the quest was not active (refused or unanswered); no reward, new offer at the next visit: "), MakeVarGet(*VN(TEXT("RcMKey"))));
									SetVarLit(LExec2, *VN(TEXT("RcMState")), TEXT(""));
									SaveState(LExec2, ApiPin, SelfPin);
								}, NoOp);
							}
						}, NoOp);
					});
				}
				for (int32 i = MB; i < Graph->Nodes.Num(); ++i) MissionNodes.Add(Graph->Nodes[i]);

			// RcMissionRename_<c>: write RcMTarget's State back with DisplayName = RcMNewName (every other member as read).
			const int32 RenameBegin = Graph->Nodes.Num();
			{
				UEdGraphPin* NExec = FindPinCI(MissionRenameEvts[MC], UEdGraphSchema_K2::PN_Then.ToString(), EGPD_Output);
				UEdGraphPin* SelfPin = nullptr;
				UEdGraphPin* ApiPin = nullptr;
				EmitGetModApi(Graph, ModApiClass, NExec, SelfPin, ApiPin);
				auto CastIsl = [&]() -> UEdGraphPin* {
					UK2Node_DynamicCast* C = NewObject<UK2Node_DynamicCast>(Graph);
					C->TargetType = IslandClass;
					Graph->AddNode(C, false, false);
					C->CreateNewGuid();
					C->PostPlacedNewNode();
					C->SetPurity(true);
					C->AllocateDefaultPins();
					Schema->TryCreateConnection(MakeVarGet(*VN(TEXT("RcMTarget"))), FindPinCI(C, UEdGraphSchema_K2::PN_ObjectToCast.ToString(), EGPD_Input));
					for (UEdGraphPin* P : C->Pins) { if (P && P->Direction == EGPD_Output && P->PinType.PinCategory == UEdGraphSchema_K2::PC_Object) return P; }
					return nullptr;
				};
				UK2Node_VariableGet* G = NewObject<UK2Node_VariableGet>(Graph);
				G->VariableReference.SetExternalMember(StateProp->GetFName(), IslandClass);
				Graph->AddNode(G, false, false);
				G->CreateNewGuid();
				G->PostPlacedNewNode();
				G->AllocateDefaultPins();
				Schema->TryCreateConnection(CastIsl(), G->FindPin(UEdGraphSchema_K2::PN_Self, EGPD_Input));
				UK2Node_BreakStruct* Cur = NewObject<UK2Node_BreakStruct>(Graph);
				Cur->StructType = IslStateStruct;
				Cur->bMadeAfterOverridePinRemoval = true;
				Graph->AddNode(Cur, false, false);
				Cur->CreateNewGuid();
				Cur->PostPlacedNewNode();
				Cur->AllocateDefaultPins();
				for (UEdGraphPin* P : Cur->Pins) { if (P && P->Direction == EGPD_Input && P->PinType.PinCategory == UEdGraphSchema_K2::PC_Struct) { Schema->TryCreateConnection(G->FindPin(StateProp->GetFName(), EGPD_Output), P); break; } }
				UK2Node_MakeStruct* Mk = NewObject<UK2Node_MakeStruct>(Graph);
				Mk->StructType = IslStateStruct;
				Mk->bMadeAfterOverridePinRemoval = true;
				Graph->AddNode(Mk, false, false);
				Mk->CreateNewGuid();
				Mk->PostPlacedNewNode();
				Mk->AllocateDefaultPins();
				int32 Members = 0, Wired = 0;
				for (TFieldIterator<FProperty> It(IslStateStruct); It; ++It) ++Members;
				for (UEdGraphPin* P : Mk->Pins)
				{
					if (!P || P->Direction != EGPD_Input || P->PinType.PinCategory == UEdGraphSchema_K2::PC_Exec) continue;
					if (P->PinName == TEXT("DisplayName")) { if (Schema->TryCreateConnection(MakeVarGet(*VN(TEXT("RcMNewName"))), P)) ++Wired; continue; }
					UEdGraphPin* From = Cur->FindPin(P->PinName, EGPD_Output);
					if (From && Schema->TryCreateConnection(From, P)) ++Wired;
					else UE_LOG(LogRoyalClawsBuild, Warning, TEXT("[Mission] rename: state member %s not carried over"), *P->PinName.ToString());
				}
				UE_LOG(LogRoyalClawsBuild, Display, TEXT("[Mission] rename: %d of %d state members wired"), Wired, Members);
				UEdGraphPin* MkOut = nullptr;
				for (UEdGraphPin* P : Mk->Pins) { if (P && P->Direction == EGPD_Output) { MkOut = P; break; } }
				UK2Node_VariableSet* Set = NewObject<UK2Node_VariableSet>(Graph);
				Set->VariableReference.SetExternalMember(StateProp->GetFName(), IslandClass);
				Graph->AddNode(Set, false, false);
				Set->CreateNewGuid();
				Set->PostPlacedNewNode();
				Set->AllocateDefaultPins();
				Schema->TryCreateConnection(CastIsl(), Set->FindPin(UEdGraphSchema_K2::PN_Self, EGPD_Input));
				if (!MkOut || !Schema->TryCreateConnection(MkOut, Set->FindPin(StateProp->GetFName(), EGPD_Input))) UE_LOG(LogRoyalClawsBuild, Warning, TEXT("[Mission] rename: could not wire the State write"));
				UK2Node_CallFunction* IsV = MakeCall(Graph, UKismetSystemLibrary::StaticClass()->FindFunctionByName(TEXT("IsValid")));
				Schema->TryCreateConnection(MakeVarGet(*VN(TEXT("RcMTarget"))), FindPinCI(IsV, TEXT("Object"), EGPD_Input));
				UK2Node_IfThenElse* Br = MakeBranch();
				Schema->TryCreateConnection(FindPinCI(IsV, TEXT("ReturnValue"), EGPD_Output), Br->GetConditionPin());
				NExec->MakeLinkTo(Br->GetExecPin());
				UEdGraphPin* YExec = Br->GetThenPin();
				LinkExec(YExec, Set);
				EmitLogPin(Graph, Schema, ModApiClass, YExec, ApiPin, SelfPin, FString::Printf(TEXT("[RoyalClaws] Mission %s renamed the port: "), MCfg.Name), MakeVarGet(*VN(TEXT("RcMNewName"))));
			}
			for (int32 i = RenameBegin; i < Graph->Nodes.Num(); ++i) MissionNameNodes.Add(Graph->Nodes[i]);

			// RcPortDock_<c> (1.7.1): a dock for a port that has none, so ships sail there. The game builds sea docks only
			// when it makes a world, and ReturnIslandToEmpty destroys a pirate island's docks as its last building falls. A
			// trade voyage to an island without a dock gets no route, and the game takes that for an arrival. This does what
			// ANauticalOcean::GenerateRandomOcean does for a whisker island's first dock: ocean.config.dockClass, collision
			// off, at the island's first dock spot, scale 10, then id, ocean and island on the dock, and the dock in the
			// ocean's map, the ids in use and the island's set. The ocean saves every dock in its map and builds them again
			// itself on load, so the dock is made once per port and stays without the mod. An island's save lists its docks'
			// ids, and an id the ocean does not hold loads as an empty entry, so all three lists are checked and a dock that
			// is not in every one is taken out again.
			[&]()
			{
				const int32 DockBegin = Graph->Nodes.Num();
				UClass* DockClass = nullptr;
				UClass* TerrainClass = nullptr;
				for (TObjectIterator<UClass> It; It; ++It)
				{
					if (It->GetName() == TEXT("NauticalDock")) DockClass = *It;
					else if (It->GetName() == TEXT("TiledVoxelTerrain")) TerrainClass = *It;
				}
				// Opened for the Blueprint compiler; patch_jmap_island.py carries the same flags into the cook.
				bool bProps = DockClass && TerrainClass;
				auto Open = [&](UClass* Cls, const TCHAR* Name) -> FProperty* {
					FProperty* P = Cls ? FindFProperty<FProperty>(Cls, Name) : nullptr;
					if (!P) { bProps = false; UE_LOG(LogRoyalClawsBuild, Warning, TEXT("[PortDock] no property %s"), Name); return nullptr; }
					P->SetPropertyFlags(CPF_BlueprintVisible);
					P->ClearPropertyFlags(CPF_BlueprintReadOnly | CPF_EditConst);
					if (FStructProperty* SP = CastField<FStructProperty>(P))
					{
						SP->Struct->SetMetaData(TEXT("BlueprintType"), TEXT("true"));
						for (TFieldIterator<FProperty> It(SP->Struct); It; ++It)
						{
							It->SetPropertyFlags(CPF_BlueprintVisible);
							It->ClearPropertyFlags(CPF_BlueprintReadOnly | CPF_EditConst);
						}
					}
					return P;
				};
				FProperty* DockOceanP = Open(DockClass, TEXT("ocean"));
				FProperty* DockIslandP = Open(DockClass, TEXT("owningIsland"));
				FProperty* DockStateP = Open(DockClass, TEXT("State"));
				FProperty* DockBerthP = Open(DockClass, TEXT("primeBerth"));
				FProperty* OceanConfigP = Open(OceanClass, TEXT("config"));
				FProperty* OceanStateP = Open(OceanClass, TEXT("State"));
				FProperty* IslTerrainP = Open(IslandClass, TEXT("terrain"));
				FProperty* IslSpotsP = Open(IslandClass, TEXT("buildingSpots"));
				FProperty* TerrainCfgP = Open(TerrainClass, TEXT("ImposterConfig"));
				if (!bProps)
				{
					UE_LOG(LogRoyalClawsBuild, Warning, TEXT("[PortDock] %s SKIPPED: dock=%d terrain=%d, or a property above"), MCfg.Name, DockClass != nullptr, TerrainClass != nullptr);
					return;
				}
				bool bWired = true;
				auto Wire = [&](UEdGraphPin* From, UEdGraphPin* To, const TCHAR* What) {
					if (From && To && Schema->TryCreateConnection(From, To)) return;
					bWired = false;
					UE_LOG(LogRoyalClawsBuild, Warning, TEXT("[PortDock] could not wire %s (from=%d to=%d)"), What, From != nullptr, To != nullptr);
				};
				auto BreakStructPin = [&](UEdGraphPin* In) -> UK2Node_BreakStruct* {
					UK2Node_BreakStruct* B = NewObject<UK2Node_BreakStruct>(Graph);
					B->StructType = In ? Cast<UScriptStruct>(In->PinType.PinSubCategoryObject.Get()) : nullptr;
					B->bMadeAfterOverridePinRemoval = true;
					Graph->AddNode(B, false, false);
					B->CreateNewGuid();
					B->PostPlacedNewNode();
					B->AllocateDefaultPins();
					UEdGraphPin* BIn = nullptr;
					for (UEdGraphPin* P : B->Pins) { if (P && P->Direction == EGPD_Input && P->PinType.PinCategory == UEdGraphSchema_K2::PC_Struct) { BIn = P; break; } }
					Wire(In, BIn, TEXT("a struct break"));
					return B;
				};
				auto Member = [&](UEdGraphPin* StructPin, const TCHAR* Name) -> UEdGraphPin* {
					UEdGraphPin* P = FindPinCI(BreakStructPin(StructPin), Name, EGPD_Output);
					if (!P) { bWired = false; UE_LOG(LogRoyalClawsBuild, Warning, TEXT("[PortDock] no struct member %s"), Name); }
					return P;
				};
				// Fresh reads each time, so the container calls below work on the live maps and sets, never on a copy.
				auto Isl = [&]() { return CastPure(MakeVarGet(*VN(TEXT("RcMTarget"))), IslandClass); };
				auto Ocn = [&]() { return CastPure(MakeVarGet(*VN(TEXT("RcMOcean"))), OceanClass); };
				auto Dck = [&]() { return CastPure(MakeVarGet(*VN(TEXT("RcPdDock"))), DockClass); };
				auto DockId = [&]() { return MakeVarGet(*VN(TEXT("RcPdId"))); };
				auto IslDocks = [&]() { return Member(GetMember(Isl(), StateProp, IslandClass), TEXT("docks")); };
				auto OcnState = [&](const TCHAR* Name) { return Member(GetMember(Ocn(), OceanStateP, OceanClass), Name); };
				auto DockState = [&]() { return GetMember(Dck(), DockStateP, DockClass); };
				auto Spots = [&]() { return Member(GetMember(Isl(), IslSpotsP, IslandClass), TEXT("docks")); };
				// A map or set call: Target goes in first, so the other pins take their types from it.
				auto Container = [&](UEdGraphPin** Exec, UClass* Lib, const TCHAR* Fn, UEdGraphPin* Target, std::initializer_list<TPair<const TCHAR*, UEdGraphPin*>> Args) -> UK2Node_CallFunction* {
					UK2Node_CallFunction* C = MakeCall(Graph, Lib->FindFunctionByName(Fn));
					UEdGraphPin* In = FindPinCI(C, Lib == UBlueprintMapLibrary::StaticClass() ? TEXT("TargetMap") : TEXT("TargetSet"), EGPD_Input);
					Wire(Target, In, Fn);
					if (In) C->PinConnectionListChanged(In);
					for (const TPair<const TCHAR*, UEdGraphPin*>& A : Args) Wire(A.Value, FindPinCI(C, A.Key, EGPD_Input), Fn);
					if (Exec && C->FindPin(UEdGraphSchema_K2::PN_Execute)) LinkExec(*Exec, C);
					return C;
				};
				UClass* MapLib = UBlueprintMapLibrary::StaticClass();
				UClass* SetLib = UBlueprintSetLibrary::StaticClass();
				auto And = [&](UEdGraphPin* A, UEdGraphPin* B) { return BoolOp(TEXT("BooleanAND"), A, B); };
				auto InOcean = [&]() { return Out(Container(nullptr, MapLib, TEXT("Map_Contains"), OcnState(TEXT("docks")), { { TEXT("Key"), DockId() } })); };
				auto InIds = [&]() { return Out(Container(nullptr, SetLib, TEXT("Set_Contains"), OcnState(TEXT("inUseIds")), { { TEXT("ItemToFind"), DockId() } })); };
				auto InIsland = [&]() { return Out(Container(nullptr, SetLib, TEXT("Set_Contains"), IslDocks(), { { TEXT("ItemToFind"), Dck() } })); };
				auto DockCount = [&]() { return Out(Container(nullptr, SetLib, TEXT("Set_Length"), IslDocks(), {})); };
				auto SetOn = [&](UEdGraphPin*& Exec, UEdGraphPin* Obj, FProperty* Prop, UClass* Owner, UEdGraphPin* Val) {
					UK2Node_VariableSet* S = NewObject<UK2Node_VariableSet>(Graph);
					S->VariableReference.SetExternalMember(Prop->GetFName(), Owner);
					Graph->AddNode(S, false, false);
					S->CreateNewGuid();
					S->PostPlacedNewNode();
					S->AllocateDefaultPins();
					Wire(Obj, S->FindPin(UEdGraphSchema_K2::PN_Self, EGPD_Input), TEXT("a dock property's owner"));
					Wire(Val, S->FindPin(Prop->GetFName(), EGPD_Input), *Prop->GetName());
					LinkExec(Exec, S);
				};
				auto ActorFlag = [&](UEdGraphPin*& Exec, const TCHAR* Fn, const TCHAR* PinName, UEdGraphPin* Val) {
					UK2Node_CallFunction* C = MakeCall(Graph, AActor::StaticClass()->FindFunctionByName(Fn));
					Wire(MakeVarGet(*VN(TEXT("RcPdDock"))), FindPinCI(C, UEdGraphSchema_K2::PN_Self.ToString(), EGPD_Input), Fn);
					UEdGraphPin* P = FindPinCI(C, PinName, EGPD_Input);
					if (Val) Wire(Val, P, Fn);
					else if (P) Schema->TrySetDefaultValue(*P, TEXT("false"));
					LinkExec(Exec, C);
				};
				auto DLog = [&](UEdGraphPin*& Exec, UEdGraphPin* ApiPin, UEdGraphPin* SelfPin, const TCHAR* Msg, UEdGraphPin* Val) {
					EmitLogPin(Graph, Schema, ModApiClass, Exec, ApiPin, SelfPin, FString::Printf(TEXT("[RoyalClaws] PortDock %s: "), MCfg.Name) + Msg, Val);
				};
				// The island's first dock spot, broken into its voxel location and its heading.
				auto Spot = [&]() -> UK2Node_BreakStruct* {
					UK2Node_CallArrayFunction* G0 = MakeArrayFn(TEXT("Array_Get"));
					UEdGraphPin* Arr = FindPinCI(G0, TEXT("TargetArray"), EGPD_Input);
					Wire(Spots(), Arr, TEXT("the dock spots"));
					if (Arr) G0->PinConnectionListChanged(Arr);
					Schema->TrySetDefaultValue(*FindPinCI(G0, TEXT("Index"), EGPD_Input), TEXT("0"));
					return BreakStructPin(FindPinCI(G0, TEXT("Item"), EGPD_Output));
				};
				auto IntVec = [&](UEdGraphPin* P) { return Conv(UKismetMathLibrary::StaticClass(), TEXT("Conv_IntVectorToVector"), TEXT("InIntVector"), P); };
				auto AddVec = [&](UEdGraphPin* A, UEdGraphPin* B) { return BoolOp(TEXT("Add_VectorVector"), A, B); };
				auto VecS = [&](UEdGraphPin* P) { return Conv(UKismetStringLibrary::StaticClass(), TEXT("Conv_VectorToString"), TEXT("InVec"), P); };

				UEdGraphPin* Exec = FindPinCI(PortDockEvts[MC], UEdGraphSchema_K2::PN_Then.ToString(), EGPD_Output);
				UEdGraphPin* SelfPin = nullptr;
				UEdGraphPin* ApiPin = nullptr;
				EmitGetModApi(Graph, ModApiClass, Exec, SelfPin, ApiPin);
				IfThen(Exec, And(Valid(Isl()), Valid(Ocn())), [&](UEdGraphPin*& AExec) {
					IfThen(AExec, IntOp(TEXT("Greater_IntInt"), DockCount(), TEXT("0")), [&](UEdGraphPin*& HExec) {
						DLog(HExec, ApiPin, SelfPin, TEXT("nothing to do, docks already there: "), Line({ { TEXT(""), IntS(DockCount()) }, { TEXT(" at "), IslandLine(HExec, MakeVarGet(*VN(TEXT("RcMTarget")))) } }));
					}, [&](UEdGraphPin*& BExec) {
						// An id far above the game's own counter (it counts up from the start of the world) and below 2^24, as
						// the save keeps ids as floats. One port per island, so the island's id makes it unique.
						SetVarPin(BExec, *VN(TEXT("RcPdId")), IntOp(TEXT("Add_IntInt"), Member(GetMember(Isl(), StateProp, IslandClass), TEXT("ID")), TEXT("9000000")));
						SetVarPin(BExec, *VN(TEXT("RcPdDock")), nullptr);
						auto HasSpot = [&]() { return IntOp(TEXT("Greater_IntInt"), ArrLen(Spots()), TEXT("0")); };
						auto DockCls = [&]() { return Member(GetMember(Ocn(), OceanConfigP, OceanClass), TEXT("dockClass")); };
						auto HasCls = [&]() { return Conv(UKismetSystemLibrary::StaticClass(), TEXT("IsValidClass"), TEXT("Class"), DockCls()); };
						auto Terrain = [&]() { return CastPure(GetMember(Isl(), IslTerrainP, IslandClass), TerrainClass); };
						auto IdFree = [&]() { return NotB(BoolOp(TEXT("BooleanOR"), InOcean(), InIds())); };
						IfThen(BExec, And(And(HasSpot(), HasCls()), And(Valid(Terrain()), IdFree())), [&](UEdGraphPin*& SExec) {
							// World place = island + (spot + terrain origin) x 50; heading = (spot heading + 2) x 45 degrees.
							UK2Node_CallFunction* Mul = MakeCall(Graph, UKismetMathLibrary::StaticClass()->FindFunctionByName(TEXT("Multiply_VectorFloat")));
							Wire(AddVec(IntVec(FindPinCI(Spot(), TEXT("Location"), EGPD_Output)), IntVec(Member(GetMember(Terrain(), TerrainCfgP, TerrainClass), TEXT("Origin")))), FindPinCI(Mul, TEXT("A"), EGPD_Input), TEXT("the spot's offset"));
							Schema->TrySetDefaultValue(*FindPinCI(Mul, TEXT("B"), EGPD_Input), TEXT("50.0"));
							UK2Node_CallFunction* B2I = MakeCall(Graph, UKismetMathLibrary::StaticClass()->FindFunctionByName(TEXT("Conv_ByteToInt")));
							Wire(FindPinCI(Spot(), TEXT("Rotation"), EGPD_Output), FindPinCI(B2I, TEXT("InByte"), EGPD_Input), TEXT("the spot's heading"));
							UEdGraphPin* Yaw = Conv(UKismetMathLibrary::StaticClass(), TEXT("Conv_IntToDouble"), TEXT("InInt"),
								IntOp(TEXT("Multiply_IntInt"), IntOp(TEXT("Percent_IntInt"), IntOp(TEXT("Add_IntInt"), Out(B2I), TEXT("2")), TEXT("8")), TEXT("45")));
							UK2Node_CallFunction* Rot = MakeCall(Graph, UKismetMathLibrary::StaticClass()->FindFunctionByName(TEXT("MakeRotator")));
							Wire(Yaw, FindPinCI(Rot, TEXT("Yaw"), EGPD_Input), TEXT("the yaw"));
							UK2Node_CallFunction* Ten = MakeCall(Graph, UKismetMathLibrary::StaticClass()->FindFunctionByName(TEXT("MakeVector")));
							for (const TCHAR* Ax : { TEXT("X"), TEXT("Y"), TEXT("Z") }) Schema->TrySetDefaultValue(*FindPinCI(Ten, Ax, EGPD_Input), TEXT("10.0"));
							UK2Node_CallFunction* Xf = MakeCall(Graph, UKismetMathLibrary::StaticClass()->FindFunctionByName(TEXT("MakeTransform")));
							Wire(AddVec(ActorLoc(MakeVarGet(*VN(TEXT("RcMTarget")))), Out(Mul)), FindPinCI(Xf, TEXT("Location"), EGPD_Input), TEXT("the dock's place"));
							Wire(Out(Rot), FindPinCI(Xf, TEXT("Rotation"), EGPD_Input), TEXT("the dock's heading"));
							Wire(Out(Ten), FindPinCI(Xf, TEXT("Scale"), EGPD_Input), TEXT("the dock's scale"));
							// Deferred spawn by call, as SpawnFlag.
							UK2Node_CallFunction* Begin = MakeCall(Graph, UGameplayStatics::StaticClass()->FindFunctionByName(TEXT("BeginDeferredActorSpawnFromClass")));
							Wire(SelfPin, FindPinCI(Begin, TEXT("WorldContextObject"), EGPD_Input), TEXT("the world"));
							Wire(DockCls(), FindPinCI(Begin, TEXT("ActorClass"), EGPD_Input), TEXT("the dock class"));
							Wire(Out(Xf), FindPinCI(Begin, TEXT("SpawnTransform"), EGPD_Input), TEXT("the spawn transform"));
							if (UEdGraphPin* Coll = FindPinCI(Begin, TEXT("CollisionHandlingOverride"), EGPD_Input)) Schema->TrySetDefaultValue(*Coll, TEXT("AlwaysSpawn"));
							LinkExec(SExec, Begin);
							UK2Node_CallFunction* Finish = MakeCall(Graph, UGameplayStatics::StaticClass()->FindFunctionByName(TEXT("FinishSpawningActor")));
							Wire(Out(Begin), FindPinCI(Finish, TEXT("Actor"), EGPD_Input), TEXT("the spawned dock"));
							Wire(Out(Xf), FindPinCI(Finish, TEXT("SpawnTransform"), EGPD_Input), TEXT("the finish transform"));
							LinkExec(SExec, Finish);
							SetVarPin(SExec, *VN(TEXT("RcPdDock")), Out(Finish));
							IfThen(SExec, Valid(Dck()), [&](UEdGraphPin*& DExec) {
								ActorFlag(DExec, TEXT("SetActorEnableCollision"), TEXT("bNewActorEnableCollision"), nullptr);
								// Docks are hidden while the sea map is closed (ANauticalOcean::SetVisibleAll).
								ActorFlag(DExec, TEXT("SetActorHiddenInGame"), TEXT("bNewHidden"), NotB(OcnState(TEXT("IsVisible"))));
								SetOn(DExec, Dck(), DockOceanP, DockClass, Ocn());
								SetOn(DExec, Dck(), DockIslandP, DockClass, Isl());
								// The dock's State with our id, every other member as the class made it.
								UK2Node_BreakStruct* Cur = BreakStructPin(DockState());
								UK2Node_MakeStruct* Mk = NewObject<UK2Node_MakeStruct>(Graph);
								Mk->StructType = CastField<FStructProperty>(DockStateP)->Struct;
								Mk->bMadeAfterOverridePinRemoval = true;
								Graph->AddNode(Mk, false, false);
								Mk->CreateNewGuid();
								Mk->PostPlacedNewNode();
								Mk->AllocateDefaultPins();
								UEdGraphPin* MkOut = nullptr;
								bool bId = false;
								for (UEdGraphPin* P : Mk->Pins)
								{
									if (!P) continue;
									if (P->Direction == EGPD_Output) { MkOut = P; continue; }
									if (P->PinType.PinCategory == UEdGraphSchema_K2::PC_Exec) continue;
									if (P->PinName.ToString().Equals(TEXT("ID"), ESearchCase::IgnoreCase)) { Wire(DockId(), P, TEXT("the dock's id")); bId = true; }
									else Wire(Cur->FindPin(P->PinName, EGPD_Output), P, *P->PinName.ToString());
								}
								if (!bId) { bWired = false; UE_LOG(LogRoyalClawsBuild, Warning, TEXT("[PortDock] the dock's State has no ID pin")); }
								SetOn(DExec, Dck(), DockStateP, DockClass, MkOut);
								Container(&DExec, MapLib, TEXT("Map_Add"), OcnState(TEXT("docks")), { { TEXT("Key"), DockId() }, { TEXT("Value"), Dck() } });
								Container(&DExec, SetLib, TEXT("Set_Add"), OcnState(TEXT("inUseIds")), { { TEXT("NewItem"), DockId() } });
								Container(&DExec, SetLib, TEXT("Set_Add"), IslDocks(), { { TEXT("NewItem"), Dck() } });
								auto IdSet = [&]() { return BoolOp(TEXT("EqualEqual_IntInt"), Member(DockState(), TEXT("ID")), DockId()); };
								auto Linked = [&]() { return And(Valid(GetMember(Dck(), DockOceanP, DockClass)), Valid(GetMember(Dck(), DockIslandP, DockClass))); };
								auto Checks = [&]() {
									return Line({ { TEXT("in ocean="), BoolS(InOcean()) }, { TEXT(" id in use="), BoolS(InIds()) }, { TEXT(" on island="), BoolS(InIsland()) },
										{ TEXT(" id set="), BoolS(IdSet()) }, { TEXT(" linked="), BoolS(Linked()) } });
								};
								IfThen(DExec, And(And(And(InOcean(), InIds()), And(InIsland(), IdSet())), Linked()), [&](UEdGraphPin*& GExec) {
									UK2Node_CallFunction* Berth = MakeCall(Graph, USceneComponent::StaticClass()->FindFunctionByName(TEXT("K2_GetComponentLocation")));
									Wire(GetMember(Dck(), DockBerthP, DockClass), FindPinCI(Berth, UEdGraphSchema_K2::PN_Self.ToString(), EGPD_Input), TEXT("the berth"));
									DLog(GExec, ApiPin, SelfPin, TEXT("dock built, id "), Line({ { TEXT(""), IntS(DockId()) }, { TEXT(" at "), VecS(ActorLoc(MakeVarGet(*VN(TEXT("RcPdDock"))))) },
										{ TEXT(", berth "), VecS(Out(Berth)) }, { TEXT(", "), Checks() }, { TEXT(", "), IslandLine(GExec, MakeVarGet(*VN(TEXT("RcMTarget")))) } }));
								}, [&](UEdGraphPin*& RExec) {
									DLog(RExec, ApiPin, SelfPin, TEXT("dock NOT kept, taken out again: "), Checks());
									Container(&RExec, SetLib, TEXT("Set_Remove"), IslDocks(), { { TEXT("Item"), Dck() } });
									Container(&RExec, SetLib, TEXT("Set_Remove"), OcnState(TEXT("inUseIds")), { { TEXT("Item"), DockId() } });
									Container(&RExec, MapLib, TEXT("Map_Remove"), OcnState(TEXT("docks")), { { TEXT("Key"), DockId() } });
									UK2Node_CallFunction* Kill = MakeCall(Graph, AActor::StaticClass()->FindFunctionByName(TEXT("K2_DestroyActor")));
									Wire(MakeVarGet(*VN(TEXT("RcPdDock"))), FindPinCI(Kill, UEdGraphSchema_K2::PN_Self.ToString(), EGPD_Input), TEXT("the dock to destroy"));
									LinkExec(RExec, Kill);
								});
							}, [&](UEdGraphPin*& NExec) {
								DLog(NExec, ApiPin, SelfPin, TEXT("dock NOT built, the spawn returned no NauticalDock, id "), IntS(DockId()));
							});
						}, [&](UEdGraphPin*& NExec) {
							DLog(NExec, ApiPin, SelfPin, TEXT("dock NOT built, trade stays instant: "), Line({ { TEXT("dock spots="), IntS(ArrLen(Spots())) }, { TEXT(" dock class="), BoolS(HasCls()) },
								{ TEXT(" terrain="), BoolS(Valid(Terrain())) }, { TEXT(" id free="), BoolS(IdFree()) }, { TEXT(", "), IslandLine(NExec, MakeVarGet(*VN(TEXT("RcMTarget")))) } }));
						});
					});
				}, [&](UEdGraphPin*& NExec) {
					DLog(NExec, ApiPin, SelfPin, TEXT("no port island or no ocean, nothing done"), Lit(TEXT("")));
				});
				if (!bWired)
				{
					// Nothing half-wired may touch the docks: the event is left empty.
					for (int32 i = Graph->Nodes.Num() - 1; i >= DockBegin; --i) FBlueprintEditorUtils::RemoveNode(BP, Graph->Nodes[i], true);
				}
				for (int32 i = DockBegin; i < Graph->Nodes.Num(); ++i) PortDockNodes.Add(Graph->Nodes[i]);
				UE_LOG(LogRoyalClawsBuild, Display, TEXT("[PortDock] %s: %d nodes -> %s"), MCfg.Name, Graph->Nodes.Num() - DockBegin, bWired ? TEXT("built") : TEXT("SKIPPED"));
			}();
				} // each Claw
			} // bReady
			UE_LOG(LogRoyalClawsBuild, Display, TEXT("[Mission] missions wired %d nodes, renames %d nodes"), MissionNodes.Num(), MissionNameNodes.Num());
		}();

		// --- The supply weasel's crates (1.5) ---
		// The weasel's crates are the SupplyShipOffers rows that qualify by population, in table order, then a Reject
		// choice the game adds: tier1 (below 55 Whiskers), tier2 (any), tier3 (21 or more), tier4 (55 or more). Its
		// cost is the row's base plus (population * 3 + day) * multiplier / divisor, so it never depends on the goods.
		// RcWeaselCheck runs every 10 s from the save load: it counts every food, Machinery (Tools) and the Whiskers.
		// 1.6.4, tiered crates, from day one while Royal Claws: Supply Weasel is On: tier1 the Settler's Basket (exactly
		// one Machinery), tier2 the Builder's Stores or the Ore Barge, tier3 the Provisioner's Hold or Foundry Ore, tier4
		// Merchant's Luxuries or the Apothecary at half the game's price growth; the version alternates with every weasel
		// that arrives (WeaselVisits in the save; the game rolls the next weasel's crates when one leaves). The goods are
		// in RcWGoods below. The colony is secure from 8 food per Whisker and 1 Machinery per 10 Whiskers, and stays
		// secure until it drops below 6 food per Whisker or 1 Machinery per 14 (1.6.4; was 1 per 5 and 1 per 7, since the
		// tiered crates bring far less Machinery). While secure, the visiting Claw's crate (DisplayedHouse: Lady Persiana's Fine Goods, Admiral Birman's
		// Admiralty Stores, Baron Maine's Foundry Crate) takes the premium slot, tier3 below 55 Whiskers and tier4 from
		// 55, with 15% more of everything but Machinery at Warm Regard or better (RcPts_<c> >= 5). Off: the game's own
		// four crates and price, as BP_Startup kept them.
		// The rows are written only when that choice changes (RcWSig). While a weasel is docked, its offers are logged
		// whenever they change (arrival and every reroll). The game rolls a ship's crates when it is scheduled, a few
		// days before it docks, so a change reaches the next weasel after that. Log prefix "[RoyalClaws] Weasel".
		// Built inside a lambda, which compiles as its own function, so Main stays under the compiler's size limit (C4883).
		[&]()
		{
			UClass* BankClass = nullptr;
			for (TObjectIterator<UClass> It; It; ++It) { if (It->GetName() == TEXT("PlayerBank")) { BankClass = *It; break; } }
			UScriptStruct* SsStateStruct = nullptr;
			UScriptStruct* SsChoiceStruct = nullptr;
			UScriptStruct* ResCollStruct = nullptr;
			for (TObjectIterator<UScriptStruct> It; It; ++It)
			{
				if (It->GetName() == TEXT("SupplyShipState")) SsStateStruct = *It;
				else if (It->GetName() == TEXT("SupplyShipChoice")) SsChoiceStruct = *It;
				else if (It->GetName() == TEXT("ResourceCollection")) ResCollStruct = *It;
			}
			FObjectProperty* BankProp = CastField<FObjectProperty>(FindFProperty<FProperty>(ArcoSystemsClass, TEXT("m_playerBank")));
			UFunction* FnResCount = BankClass ? BankClass->FindFunctionByName(TEXT("GetResourceCount")) : nullptr;
			UFunction* FnPop = ArcoSystemsClass->FindFunctionByName(TEXT("GetPopulationTotal"));
			UFunction* FnDocked = ArcoSystemsClass->FindFunctionByName(TEXT("GetCurrentlyDockedShipInfo"));
			UFunction* FnSelStr = UKismetMathLibrary::StaticClass()->FindFunctionByName(TEXT("SelectString"));
			UFunction* FnSelInt = UKismetMathLibrary::StaticClass()->FindFunctionByName(TEXT("SelectInt"));
			const bool bWReady = BankClass && BankProp && FnResCount && FnPop && FnSelStr && FnSelInt;
			const bool bWLogReady = bWReady && FnDocked && DockedShipStruct && SsStateStruct && SsChoiceStruct && ResCollStruct;
			UE_LOG(LogRoyalClawsBuild, Display, TEXT("[Weasel] bank=%d count=%d population=%d select=%d/%d docked=%d structs=%d/%d/%d -> crates %s, offers log %s"),
				BankProp != nullptr, FnResCount != nullptr, FnPop != nullptr, FnSelStr != nullptr, FnSelInt != nullptr, FnDocked != nullptr,
				SsStateStruct != nullptr, SsChoiceStruct != nullptr, ResCollStruct != nullptr, bWReady ? TEXT("built") : TEXT("SKIPPED"), bWLogReady ? TEXT("built") : TEXT("SKIPPED"));

			if (bWReady)
			{
				for (UScriptStruct* S : { SsStateStruct, SsChoiceStruct, ResCollStruct }) { if (S) S->SetMetaData(TEXT("BlueprintType"), TEXT("true")); }

				// One crate as the SupplyShipOffers resources text: { resource, minCount, MaxCount, popScaleHalves }.
				struct FRcWItem { const TCHAR* Res; int32 Min; int32 Max; int32 Psh; };
				auto CrateText = [](std::initializer_list<FRcWItem> Items) -> FString {
					FString T = TEXT("(");
					bool bFirst = true;
					for (const FRcWItem& I : Items)
					{
						T += FString::Printf(TEXT("%s(Resource=\"%s\",minCount=%d,MaxCount=%d,popScaleHalves=%d)"), bFirst ? TEXT("") : TEXT(","), I.Res, I.Min, I.Max, I.Psh);
						bFirst = false;
					}
					return T + TEXT(")");
				};
				// The game's own crates (SupplyShipOffers as shipped): the fallback for Supply Weasel = Off when BP_Startup
				// kept nothing (rcv.w.*).
				const FString Van1 = CrateText({ { TEXT("Tools"), 1, 1, 1 }, { TEXT("basicRations"), 3, 8, 6 }, { TEXT("tea"), 5, 5, 4 } });
				const FString Van2 = CrateText({ { TEXT("basicRations"), 8, 13, 2 }, { TEXT("wood"), 8, 13, 2 }, { TEXT("planks"), 13, 21, 6 }, { TEXT("simpleclothes"), 3, 5, 4 } });
				const FString Van3 = CrateText({ { TEXT("Tools"), 2, 3, 1 }, { TEXT("basicRations"), 13, 21, 6 }, { TEXT("finetea"), 8, 13, 4 }, { TEXT("clothes"), 5, 5, 4 } });
				const FString Van4 = CrateText({ { TEXT("tea"), 8, 13, 10 }, { TEXT("finetea"), 8, 13, 6 }, { TEXT("clothes"), 13, 8, 6 }, { TEXT("Tools"), 5, 8, 2 } });
				// 1.6.4: the tiered crates. Every good's count is (A10 + B10 x Band) / 1000, at least 1, where Band is the
				// Whiskers rounded down to a ten (at most 400). The crate then holds count to count + count / 5 of it, chosen
				// by the game (popScaleHalves 0, so the population adds nothing more); Machinery (Tools) and the Settler's
				// Basket hold exactly the count. Claw crates hold 15% more of everything but Machinery at Warm Regard.
				// A crate id ends in A (below 55 Whiskers) or B (55 or more). Tag "stone"/"nails": the Builder's Stores'
				// Cut Stone, or the Bronze Nails it replaces at equal value (bRcWCutStone). Sized for 1.2 to 2 times the slot's
				// price at base trade values (Settler's Basket excepted, for its Machinery): scripts/weasel_crates.py reads
				// this table and prints the crates, prices and ratios at 20, 40, 55, 120 and 250 Whiskers.
				// Slots: tier1 Settler's Basket (below 55); tier2 Builder's Stores or Ore Barge; tier3 Provisioner's Hold or
				// Foundry Ore (21 or more); tier4 Merchant's Luxuries or Apothecary (55 or more), at half the game's price
				// growth. Once the colony is secure, the visiting Claw's crate takes the premium slot (tier3 below 55, tier4
				// from 55): Persiana's Fine Goods, Birman's Admiralty Stores, Maine's Foundry Crate.
				// 1.6.4: false: Cut Stone is the resource "bricks", which crashes the game when anything hands it out
				// (MODDING_LEARNINGS.md, MISSING_RESOURCES in generate_mod_data.py), so the Builder's Stores keeps Bronze Nails.
				// Set true only once a test shows a crate can carry it.
				const bool bRcWCutStone = false;
				// 1.7 Machinery (Aden 28 Dec, "might not be enough" next to the game's crates): the cheapest crate has exactly
				// 1 at every size; the middle crate (Provisioner's Hold, Foundry Ore) 3 below 55 Whiskers, then 4 / 7 / 12 at
				// 55 / 120 / 250; the premium crate and a secure colony's Claw crate from 55, 3 / 5 / 8. The Claws' crates below
				// 55 have none (their themes; the colony is secure, so it has Machinery). The other goods were cut to keep each
				// crate at 1.2 to 2 times its price.
				struct FRcWGood { const TCHAR* Crate; const TCHAR* Tag; const TCHAR* Res; int32 A10; int32 B10; };
				static const FRcWGood RcWGoods[] = {
					// RCW-TABLE-BEGIN
					{ TEXT("T0A"), TEXT(""), TEXT("Tools"), 1000, 0 },
					{ TEXT("T0A"), TEXT(""), TEXT("basicRations"), 1000, 100 },
					{ TEXT("T0A"), TEXT(""), TEXT("simpleclothes"), 1000, 50 },
					{ TEXT("T0A"), TEXT(""), TEXT("wood"), 2000, 100 },
					{ TEXT("T1aA"), TEXT(""), TEXT("planks"), 3000, 150 },
					{ TEXT("T1aA"), TEXT(""), TEXT("nails"), 3000, 150 },
					{ TEXT("T1aA"), TEXT(""), TEXT("rope"), 2000, 100 },
					{ TEXT("T1aA"), TEXT(""), TEXT("Bread"), 4000, 200 },
					{ TEXT("T1aB"), TEXT(""), TEXT("Tools"), 1000, 0 },
					{ TEXT("T1aB"), TEXT("stone"), TEXT("bricks"), 1895, 82 },
					{ TEXT("T1aB"), TEXT("nails"), TEXT("nails"), 3000, 130 },
					{ TEXT("T1aB"), TEXT(""), TEXT("rope"), 2000, 65 },
					{ TEXT("T1aB"), TEXT(""), TEXT("planks"), 3000, 130 },
					{ TEXT("T1bA"), TEXT(""), TEXT("copperore"), 2000, 100 },
					{ TEXT("T1bA"), TEXT(""), TEXT("tinore"), 3000, 100 },
					{ TEXT("T1bA"), TEXT(""), TEXT("smokedfish"), 5000, 250 },
					{ TEXT("T1bB"), TEXT(""), TEXT("Tools"), 1000, 0 },
					{ TEXT("T1bB"), TEXT(""), TEXT("copperore"), 2000, 80 },
					{ TEXT("T1bB"), TEXT(""), TEXT("tinore"), 3000, 90 },
					{ TEXT("T1bB"), TEXT(""), TEXT("smokedfish"), 3000, 130 },
					{ TEXT("T2aA"), TEXT(""), TEXT("Tools"), 3000, 0 },
					{ TEXT("T2aA"), TEXT(""), TEXT("fishskewers"), 0, 66 },
					{ TEXT("T2aA"), TEXT(""), TEXT("jampastry"), 0, 50 },
					{ TEXT("T2aA"), TEXT(""), TEXT("cannedfood"), 0, 82 },
					{ TEXT("T2aB"), TEXT(""), TEXT("Tools"), 2000, 42 },
					{ TEXT("T2aB"), TEXT(""), TEXT("fishskewers"), 2000, 40 },
					{ TEXT("T2aB"), TEXT(""), TEXT("jampastry"), 1200, 34 },
					{ TEXT("T2aB"), TEXT(""), TEXT("cannedfood"), 1200, 60 },
					{ TEXT("T2bA"), TEXT(""), TEXT("Tools"), 3000, 0 },
					{ TEXT("T2bA"), TEXT(""), TEXT("ironore"), 0, 64 },
					{ TEXT("T2bA"), TEXT(""), TEXT("tinore"), 0, 64 },
					{ TEXT("T2bA"), TEXT(""), TEXT("potash"), 0, 80 },
					{ TEXT("T2bB"), TEXT(""), TEXT("Tools"), 2000, 42 },
					{ TEXT("T2bB"), TEXT(""), TEXT("ironore"), 620, 40 },
					{ TEXT("T2bB"), TEXT(""), TEXT("tinore"), 620, 31 },
					{ TEXT("T2bB"), TEXT(""), TEXT("potash"), 930, 40 },
					{ TEXT("T3aB"), TEXT(""), TEXT("Tools"), 1700, 28 },
					{ TEXT("T3aB"), TEXT(""), TEXT("furniture"), 1700, 102 },
					{ TEXT("T3aB"), TEXT(""), TEXT("bedding"), 1700, 94 },
					{ TEXT("T3aB"), TEXT(""), TEXT("simplemeal"), 1700, 119 },
					{ TEXT("T3aB"), TEXT(""), TEXT("spice"), 1700, 34 },
					{ TEXT("T3bB"), TEXT(""), TEXT("Tools"), 1700, 28 },
					{ TEXT("T3bB"), TEXT(""), TEXT("medicine"), 740, 41 },
					{ TEXT("T3bB"), TEXT(""), TEXT("soap"), 5920, 148 },
					{ TEXT("T3bB"), TEXT(""), TEXT("oil"), 4440, 126 },
					{ TEXT("T3bB"), TEXT(""), TEXT("fuel"), 7400, 266 },
					{ TEXT("FineA"), TEXT(""), TEXT("tea"), 2100, 315 },
					{ TEXT("FineA"), TEXT(""), TEXT("finetea"), 0, 158 },
					{ TEXT("FineA"), TEXT(""), TEXT("spice"), 0, 84 },
					{ TEXT("FineB"), TEXT(""), TEXT("finetea"), 3330, 133 },
					{ TEXT("FineB"), TEXT(""), TEXT("tea"), 3330, 133 },
					{ TEXT("FineB"), TEXT(""), TEXT("bedding"), 1110, 89 },
					{ TEXT("FineB"), TEXT(""), TEXT("spice"), 1110, 89 },
					{ TEXT("FineB"), TEXT(""), TEXT("Tools"), 1700, 28 },
					{ TEXT("AdmA"), TEXT(""), TEXT("stone_cannonball"), 0, 400 },
					{ TEXT("AdmA"), TEXT(""), TEXT("sail"), 0, 160 },
					{ TEXT("AdmA"), TEXT(""), TEXT("rope"), 0, 320 },
					{ TEXT("AdmB"), TEXT(""), TEXT("stone_cannonball"), 7200, 288 },
					{ TEXT("AdmB"), TEXT(""), TEXT("sail"), 4320, 173 },
					{ TEXT("AdmB"), TEXT(""), TEXT("rope"), 4320, 230 },
					{ TEXT("AdmB"), TEXT(""), TEXT("Tools"), 1700, 28 },
					{ TEXT("FoundA"), TEXT(""), TEXT("ironbar"), 0, 270 },
					{ TEXT("FoundA"), TEXT(""), TEXT("bronze"), 0, 270 },
					{ TEXT("FoundA"), TEXT(""), TEXT("nails"), 0, 270 },
					{ TEXT("FoundB"), TEXT(""), TEXT("ironbar"), 4818, 161 },
					{ TEXT("FoundB"), TEXT(""), TEXT("bronze"), 4818, 161 },
					{ TEXT("FoundB"), TEXT(""), TEXT("steel"), 1606, 96 },
					{ TEXT("FoundB"), TEXT(""), TEXT("nails"), 4818, 161 },
					{ TEXT("FoundB"), TEXT(""), TEXT("Tools"), 1700, 28 },
					// RCW-TABLE-END
				};
				const TCHAR* FoodRes[] = { TEXT("berries"), TEXT("Bread"), TEXT("platter"), TEXT("stew"), TEXT("basicRations"), TEXT("mushroom"), TEXT("smokedfish"),
					TEXT("rawfish"), TEXT("berrysoup"), TEXT("jampastry"), TEXT("fishskewers"), TEXT("simplemeal"), TEXT("heartymeal"), TEXT("cannedfood"), TEXT("advancedRations") };

				const int32 WB = Graph->Nodes.Num();
				auto Out = [&](UK2Node* N) -> UEdGraphPin* { return FindPinCI(N, TEXT("ReturnValue"), EGPD_Output); };
				auto Lit = [&](const FString& S) -> UEdGraphPin* {
					UK2Node_CallFunction* C = MakeCall(Graph, UKismetStringLibrary::StaticClass()->FindFunctionByName(TEXT("Concat_StrStr")));
					Schema->TrySetDefaultValue(*FindPinCI(C, TEXT("A"), EGPD_Input), S);
					return Out(C);
				};
				auto Cat = [&](UEdGraphPin* A, UEdGraphPin* B) -> UEdGraphPin* {
					UK2Node_CallFunction* C = MakeCall(Graph, UKismetStringLibrary::StaticClass()->FindFunctionByName(TEXT("Concat_StrStr")));
					Schema->TryCreateConnection(A, FindPinCI(C, TEXT("A"), EGPD_Input));
					Schema->TryCreateConnection(B, FindPinCI(C, TEXT("B"), EGPD_Input));
					return Out(C);
				};
				auto Conv = [&](UClass* Lib, const TCHAR* FnName, const TCHAR* Arg, UEdGraphPin* In) -> UEdGraphPin* {
					UK2Node_CallFunction* C = MakeCall(Graph, Lib->FindFunctionByName(FnName));
					if (!Schema->TryCreateConnection(In, FindPinCI(C, Arg, EGPD_Input))) UE_LOG(LogRoyalClawsBuild, Warning, TEXT("[Weasel] could not wire %s.%s"), FnName, Arg);
					return Out(C);
				};
				auto NameS = [&](UEdGraphPin* P) { return Conv(UKismetStringLibrary::StaticClass(), TEXT("Conv_NameToString"), TEXT("InName"), P); };
				auto StrName = [&](UEdGraphPin* P) { return Conv(UKismetStringLibrary::StaticClass(), TEXT("Conv_StringToName"), TEXT("InString"), P); };
				auto IntS = [&](UEdGraphPin* P) { return Conv(UKismetStringLibrary::StaticClass(), TEXT("Conv_IntToString"), TEXT("InInt"), P); };
				auto BoolS = [&](UEdGraphPin* P) { return Conv(UKismetStringLibrary::StaticClass(), TEXT("Conv_BoolToString"), TEXT("InBool"), P); };
				auto NotB = [&](UEdGraphPin* B) { return Conv(UKismetMathLibrary::StaticClass(), TEXT("Not_PreBool"), TEXT("A"), B); };
				auto Line = [&](std::initializer_list<TPair<const TCHAR*, UEdGraphPin*>> Parts) -> UEdGraphPin* {
					UEdGraphPin* Res = nullptr;
					for (const TPair<const TCHAR*, UEdGraphPin*>& Part : Parts)
					{
						UEdGraphPin* Piece = Cat(Lit(Part.Key), Part.Value);
						Res = Res ? Cat(Res, Piece) : Piece;
					}
					return Res;
				};
				auto StrEq = [&](UEdGraphPin* A, UEdGraphPin* B, const TCHAR* BLit) -> UEdGraphPin* {
					UK2Node_CallFunction* C = MakeCall(Graph, UKismetStringLibrary::StaticClass()->FindFunctionByName(TEXT("EqualEqual_StrStr")));
					Schema->TryCreateConnection(A, FindPinCI(C, TEXT("A"), EGPD_Input));
					if (B) Schema->TryCreateConnection(B, FindPinCI(C, TEXT("B"), EGPD_Input));
					else Schema->TrySetDefaultValue(*FindPinCI(C, TEXT("B"), EGPD_Input), BLit);
					return Out(C);
				};
				auto BoolOp = [&](const TCHAR* FnName, UEdGraphPin* A, UEdGraphPin* B) -> UEdGraphPin* {
					UK2Node_CallFunction* C = MakeCall(Graph, UKismetMathLibrary::StaticClass()->FindFunctionByName(FnName));
					Schema->TryCreateConnection(A, FindPinCI(C, TEXT("A"), EGPD_Input));
					Schema->TryCreateConnection(B, FindPinCI(C, TEXT("B"), EGPD_Input));
					return Out(C);
				};
				// An int operation with B wired (BPin) or literal (BLit).
				auto IntOp = [&](const TCHAR* FnName, UEdGraphPin* A, UEdGraphPin* BPin, const TCHAR* BLit) -> UEdGraphPin* {
					UK2Node_CallFunction* C = MakeCall(Graph, UKismetMathLibrary::StaticClass()->FindFunctionByName(FnName));
					Schema->TryCreateConnection(A, FindPinCI(C, TEXT("A"), EGPD_Input));
					if (BPin) Schema->TryCreateConnection(BPin, FindPinCI(C, TEXT("B"), EGPD_Input));
					else Schema->TrySetDefaultValue(*FindPinCI(C, TEXT("B"), EGPD_Input), BLit);
					return Out(C);
				};
				// SelectString(A, B, bPickA), each side wired or literal.
				auto SelS = [&](UEdGraphPin* Pick, UEdGraphPin* APin, const FString& ALit, UEdGraphPin* BPin, const FString& BLit) -> UEdGraphPin* {
					UK2Node_CallFunction* C = MakeCall(Graph, FnSelStr);
					Schema->TryCreateConnection(Pick, FindPinCI(C, TEXT("bPickA"), EGPD_Input));
					if (APin) Schema->TryCreateConnection(APin, FindPinCI(C, TEXT("A"), EGPD_Input));
					else Schema->TrySetDefaultValue(*FindPinCI(C, TEXT("A"), EGPD_Input), ALit);
					if (BPin) Schema->TryCreateConnection(BPin, FindPinCI(C, TEXT("B"), EGPD_Input));
					else Schema->TrySetDefaultValue(*FindPinCI(C, TEXT("B"), EGPD_Input), BLit);
					return Out(C);
				};
				auto SelI = [&](UEdGraphPin* Pick, UEdGraphPin* A, UEdGraphPin* B) -> UEdGraphPin* {
					UK2Node_CallFunction* C = MakeCall(Graph, FnSelInt);
					Schema->TryCreateConnection(Pick, FindPinCI(C, TEXT("bPickA"), EGPD_Input));
					Schema->TryCreateConnection(A, FindPinCI(C, TEXT("A"), EGPD_Input));
					Schema->TryCreateConnection(B, FindPinCI(C, TEXT("B"), EGPD_Input));
					return Out(C);
				};
				auto SetVarPin = [&](UEdGraphPin*& Exec, const TCHAR* Var, UEdGraphPin* Val) {
					UK2Node_VariableSet* S = MakeVarSet(Var);
					if (Val) Schema->TryCreateConnection(Val, FindPinCI(S, Var, EGPD_Input));
					LinkExec(Exec, S);
				};
				auto SetVarLit = [&](UEdGraphPin*& Exec, const TCHAR* Var, const TCHAR* Val) {
					UK2Node_VariableSet* S = MakeVarSet(Var);
					Schema->TrySetDefaultValue(*FindPinCI(S, Var, EGPD_Input), Val);
					LinkExec(Exec, S);
				};
				auto IfThen = [&](UEdGraphPin*& Exec, UEdGraphPin* Cond, TFunctionRef<void(UEdGraphPin*&)> Yes, TFunctionRef<void(UEdGraphPin*&)> No) {
					UK2Node_IfThenElse* Br = MakeBranch();
					Schema->TryCreateConnection(Cond, Br->GetConditionPin());
					Exec->MakeLinkTo(Br->GetExecPin());
					UEdGraphPin* T = Br->GetThenPin();
					UEdGraphPin* E = Br->GetElsePin();
					Yes(T);
					No(E);
					UK2Node_VariableSet* M = MakeMergeSink();
					UEdGraphPin* MIn = FindPinCI(M, UEdGraphSchema_K2::PN_Execute.ToString(), EGPD_Input);
					T->MakeLinkTo(MIn);
					E->MakeLinkTo(MIn);
					Exec = FindPinCI(M, UEdGraphSchema_K2::PN_Then.ToString(), EGPD_Output);
				};
				auto NoOp = [](UEdGraphPin*&) {};
				auto CastPure = [&](UEdGraphPin* Obj, UClass* Cls) -> UEdGraphPin* {
					UK2Node_DynamicCast* C = NewObject<UK2Node_DynamicCast>(Graph);
					C->TargetType = Cls;
					Graph->AddNode(C, false, false);
					C->CreateNewGuid();
					C->PostPlacedNewNode();
					C->SetPurity(true);
					C->AllocateDefaultPins();
					Schema->TryCreateConnection(Obj, FindPinCI(C, UEdGraphSchema_K2::PN_ObjectToCast.ToString(), EGPD_Input));
					for (UEdGraphPin* P : C->Pins) { if (P && P->Direction == EGPD_Output && P->PinType.PinCategory == UEdGraphSchema_K2::PC_Object) return P; }
					check(false);
					return nullptr;
				};
				auto GetMember = [&](UEdGraphPin* Obj, FProperty* Prop, UClass* Owner) -> UEdGraphPin* {
					UK2Node_VariableGet* N = NewObject<UK2Node_VariableGet>(Graph);
					N->VariableReference.SetExternalMember(Prop->GetFName(), Owner);
					Graph->AddNode(N, false, false);
					N->CreateNewGuid();
					N->PostPlacedNewNode();
					N->AllocateDefaultPins();
					if (UEdGraphPin* Self = N->FindPin(UEdGraphSchema_K2::PN_Self, EGPD_Input)) Schema->TryCreateConnection(Obj, Self);
					return N->FindPin(Prop->GetFName(), EGPD_Output);
				};
				auto BreakOf = [&](UScriptStruct* St, UEdGraphPin* In) -> UK2Node_BreakStruct* {
					UK2Node_BreakStruct* B = NewObject<UK2Node_BreakStruct>(Graph);
					B->StructType = St;
					B->bMadeAfterOverridePinRemoval = true;
					Graph->AddNode(B, false, false);
					B->CreateNewGuid();
					B->PostPlacedNewNode();
					B->AllocateDefaultPins();
					bool bWired = false;
					for (UEdGraphPin* P : B->Pins) { if (P && P->Direction == EGPD_Input) { bWired = Schema->TryCreateConnection(In, P); break; } }
					if (!bWired) UE_LOG(LogRoyalClawsBuild, Warning, TEXT("[Weasel] could not break %s"), *St->GetName());
					return B;
				};
				auto WLog = [&](UEdGraphPin*& Exec, UEdGraphPin* ApiPin, UEdGraphPin* SelfPin, const TCHAR* Prefix, UEdGraphPin* Val) {
					EmitLogPin(Graph, Schema, ModApiClass, Exec, ApiPin, SelfPin, FString(TEXT("[RoyalClaws] Weasel ")) + Prefix, Val);
				};

				UK2Node_CustomEvent* WEvt = MakeCustomEvt(TEXT("RcWeaselCheck"));
				UEdGraphPin* Exec = FindPinCI(WEvt, UEdGraphSchema_K2::PN_Then.ToString(), EGPD_Output);
				UEdGraphPin* SelfPin = nullptr;
				UEdGraphPin* ApiPin = nullptr;
				EmitGetModApi(Graph, ModApiClass, Exec, SelfPin, ApiPin);
				UK2Node_CallFunction* GetSysN = MakeCall(Graph, UGameplayStatics::StaticClass()->FindFunctionByName(TEXT("GetActorOfClass")));
				Schema->TryCreateConnection(SelfPin, FindPinCI(GetSysN, TEXT("WorldContextObject"), EGPD_Input));
				FindPinCI(GetSysN, TEXT("ActorClass"), EGPD_Input)->DefaultObject = ArcoSystemsClass;
				if (GetSysN->FindPin(UEdGraphSchema_K2::PN_Execute)) LinkExec(Exec, GetSysN);
				UEdGraphPin* SysAny = Out(GetSysN);
				UK2Node_CallFunction* SysValid = MakeCall(Graph, UKismetSystemLibrary::StaticClass()->FindFunctionByName(TEXT("IsValid")));
				Schema->TryCreateConnection(SysAny, FindPinCI(SysValid, TEXT("Object"), EGPD_Input));
				UK2Node_IfThenElse* SysBr = MakeBranch();
				Schema->TryCreateConnection(Out(SysValid), SysBr->GetConditionPin());
				Exec->MakeLinkTo(SysBr->GetExecPin());
				Exec = SysBr->GetThenPin();
				auto Sys = [&]() { return CastPure(SysAny, ArcoSystemsClass); };
				auto Count = [&](const TCHAR* Res) -> UEdGraphPin* {
					UK2Node_CallFunction* C = MakeCall(Graph, FnResCount);
					Schema->TryCreateConnection(GetMember(Sys(), BankProp, ArcoSystemsClass), C->FindPin(UEdGraphSchema_K2::PN_Self, EGPD_Input));
					// The name may be passed by reference, so it is wired from a node, not set as a default.
					Schema->TryCreateConnection(StrName(Lit(Res)), FindPinCI(C, TEXT("Resource"), EGPD_Input));
					if (C->FindPin(UEdGraphSchema_K2::PN_Execute)) LinkExec(Exec, C);
					return Out(C);
				};

				// Counts: every food, Machinery and the Whiskers.
				UEdGraphPin* FoodSum = nullptr;
				for (const TCHAR* F : FoodRes) { UEdGraphPin* N = Count(F); FoodSum = FoodSum ? IntOp(TEXT("Add_IntInt"), FoodSum, N, nullptr) : N; }
				SetVarPin(Exec, TEXT("RcWFood"), FoodSum);
				SetVarPin(Exec, TEXT("RcWTools"), Count(TEXT("Tools")));
				{
					UK2Node_CallFunction* PopN = MakeCall(Graph, FnPop);
					Schema->TryCreateConnection(Sys(), PopN->FindPin(UEdGraphSchema_K2::PN_Self, EGPD_Input));
					if (PopN->FindPin(UEdGraphSchema_K2::PN_Execute)) LinkExec(Exec, PopN);
					SetVarPin(Exec, TEXT("RcWPop"), Out(PopN));
				}
				auto Food = [&]() { return MakeVarGet(TEXT("RcWFood")); };
				auto Tools = [&]() { return MakeVarGet(TEXT("RcWTools")); };
				auto Pop = [&]() { return MakeVarGet(TEXT("RcWPop")); };
				// Secure with hysteresis: in from 8 food per Whisker and 1 Machinery per 10, out below 6 and 1 per 14.
				// 1.6.4: was 1 per 5 and 1 per 7; halved because the tiered crates bring far less Machinery, so a colony
				// secure under 1.6.3 stays secure.
				auto Enough = [&](const TCHAR* FoodPer, const TCHAR* PerTool) -> UEdGraphPin* {
					return BoolOp(TEXT("BooleanAND"),
						IntOp(TEXT("GreaterEqual_IntInt"), Food(), IntOp(TEXT("Multiply_IntInt"), Pop(), nullptr, FoodPer), nullptr),
						IntOp(TEXT("GreaterEqual_IntInt"), IntOp(TEXT("Multiply_IntInt"), Tools(), nullptr, PerTool), Pop(), nullptr));
				};
				UEdGraphPin* Was = MakeVarGet(TEXT("bRcWSecure"));
				UEdGraphPin* NowSecure = BoolOp(TEXT("BooleanAND"), IntOp(TEXT("Greater_IntInt"), Pop(), nullptr, TEXT("0")),
					BoolOp(TEXT("BooleanOR"), BoolOp(TEXT("BooleanAND"), Was, Enough(TEXT("6"), TEXT("14"))),
						BoolOp(TEXT("BooleanAND"), NotB(MakeVarGet(TEXT("bRcWSecure"))), Enough(TEXT("8"), TEXT("10")))));
				SetVarPin(Exec, TEXT("bRcWSecure"), NowSecure);

				auto Secure = [&]() { return MakeVarGet(TEXT("bRcWSecure")); };
				auto Big = [&]() { return IntOp(TEXT("GreaterEqual_IntInt"), Pop(), nullptr, TEXT("55")); };
				auto House = [&]() { return MakeVarGet(TEXT("DisplayedHouse")); };
				auto IsPersiana = [&]() { return IntOp(TEXT("EqualEqual_IntInt"), House(), nullptr, TEXT("0")); };
				auto IsBirman = [&]() { return IntOp(TEXT("EqualEqual_IntInt"), House(), nullptr, TEXT("1")); };
				auto Warm = [&]() {
					UEdGraphPin* Pts = SelI(IsPersiana(), MakeVarGet(TEXT("RcPts_0")), SelI(IsBirman(), MakeVarGet(TEXT("RcPts_1")), MakeVarGet(TEXT("RcPts_2"))));
					return IntOp(TEXT("GreaterEqual_IntInt"), Pts, nullptr, TEXT("5"));
				};
				// 1.6.4: the Whisker band the crates are sized for (Whiskers rounded down to a ten, at most 400).
				SetVarPin(Exec, TEXT("RcWBand"), IntOp(TEXT("Multiply_IntInt"), IntOp(TEXT("Min"), IntOp(TEXT("Divide_IntInt"), Pop(), nullptr, TEXT("10")), nullptr, TEXT("40")), nullptr, TEXT("10")));
				auto Band = [&]() { return MakeVarGet(TEXT("RcWBand")); };
				// 1.6.4: which version of each tier (Builder's Stores or Ore Barge, and so on): the number of weasels that have
				// arrived, kept in the save (WeaselVisits), so a reload brings the same version back. No random number:
				// the game rolls the crates from these rows with its own.
				auto SaveRead = [&](UEdGraphPin*& E, const TCHAR* Key, const TCHAR* Fallback) -> UEdGraphPin* {
					UK2Node_CallFunction* R = MakeModApiCall(Graph, ModApiClass, TEXT("ReadModSaveData"), ApiPin, SelfPin);
					Schema->TrySetDefaultValue(*FindPinCI(R, TEXT("modId"), EGPD_Input), TEXT("RoyalClaws"));
					Schema->TrySetDefaultValue(*FindPinCI(R, TEXT("Key"), EGPD_Input), Key);
					Schema->TrySetDefaultValue(*FindPinCI(R, TEXT("fallbackValue"), EGPD_Input), Fallback);
					LinkExec(E, R);
					return Out(R);
				};
				auto SaveWrite = [&](UEdGraphPin*& E, const TCHAR* Key, UEdGraphPin* Val, const TCHAR* ValLit) {
					UK2Node_CallFunction* W = MakeModApiCall(Graph, ModApiClass, TEXT("WriteModSaveData"), ApiPin, SelfPin);
					Schema->TrySetDefaultValue(*FindPinCI(W, TEXT("modId"), EGPD_Input), TEXT("RoyalClaws"));
					Schema->TrySetDefaultValue(*FindPinCI(W, TEXT("Key"), EGPD_Input), Key);
					if (Val) Schema->TryCreateConnection(Val, FindPinCI(W, TEXT("Value"), EGPD_Input));
					else Schema->TrySetDefaultValue(*FindPinCI(W, TEXT("Value"), EGPD_Input), ValLit);
					LinkExec(E, W);
				};
				SetVarPin(Exec, TEXT("RcWVisits"), Conv(UKismetStringLibrary::StaticClass(), TEXT("Conv_StringToInt"), TEXT("InString"), SaveRead(Exec, TEXT("WeaselVisits"), TEXT("0"))));
				SetVarPin(Exec, TEXT("RcWVar"), IntOp(TEXT("Percent_IntInt"), MakeVarGet(TEXT("RcWVisits")), nullptr, TEXT("2")));
				auto V0 = [&]() { return IntOp(TEXT("EqualEqual_IntInt"), MakeVarGet(TEXT("RcWVar")), nullptr, TEXT("0")); };
				// 1.6.3: Royal Claws: Supply Weasel = Off: the base game's own crates and portrait, as BP_Startup kept them
				// (rcv.w.*). A kept value that is missing falls back to the crates as shipped (Van1..4) or our weasel portrait.
				// 1.6.4: all four crates, and the premium crate's price growth (tier4 costAddMultiplier, the game's 4).
				UK2Node_CallFunction* ReadWOpt = MakeModApiCall(Graph, ModApiClass, TEXT("ReadModOptionValue"), ApiPin, SelfPin);
				Schema->TrySetDefaultValue(*FindPinCI(ReadWOpt, TEXT("optionId"), EGPD_Input), TEXT("RoyalClaws-Weasel"));
				Schema->TrySetDefaultValue(*FindPinCI(ReadWOpt, TEXT("fallbackValue"), EGPD_Input), TEXT("On"));
				LinkExec(Exec, ReadWOpt);
				SetVarPin(Exec, TEXT("bRcWOff"), StrEq(Out(ReadWOpt), nullptr, TEXT("Off")));
				auto WOff = [&]() { return MakeVarGet(TEXT("bRcWOff")); };
				auto ReadKeptW = [&](const TCHAR* Key) -> UEdGraphPin* {
					UK2Node_CallFunction* R = MakeModApiCall(Graph, ModApiClass, TEXT("ReadDataTableValue"), ApiPin, SelfPin);
					Schema->TrySetDefaultValue(*FindPinCI(R, TEXT("datatableName"), EGPD_Input), TEXT("Loc_En"));
					Schema->TrySetDefaultValue(*FindPinCI(R, TEXT("rowId"), EGPD_Input), Key);
					Schema->TrySetDefaultValue(*FindPinCI(R, TEXT("ColumnName"), EGPD_Input), TEXT("Value"));
					LinkExec(Exec, R);
					return Out(R);
				};
				auto HasText = [&](UEdGraphPin* P) { return IntOp(TEXT("Greater_IntInt"), Conv(UKismetStringLibrary::StaticClass(), TEXT("Len"), TEXT("S"), P), nullptr, TEXT("0")); };
				UEdGraphPin* KeptW[4];
				{
					const TCHAR* Keys[4] = { TEXT("rcv.w.tier1"), TEXT("rcv.w.tier2"), TEXT("rcv.w.tier3"), TEXT("rcv.w.tier4") };
					const FString* Shipped[4] = { &Van1, &Van2, &Van3, &Van4 };
					for (int32 r = 0; r < 4; ++r) { UEdGraphPin* K = ReadKeptW(Keys[r]); KeptW[r] = SelS(HasText(K), K, TEXT(""), nullptr, *Shipped[r]); }
				}
				UEdGraphPin* KeptMult = nullptr;
				{
					UEdGraphPin* K = ReadKeptW(TEXT("rcv.w.tier4mult"));
					KeptMult = SelS(HasText(K), K, TEXT(""), nullptr, TEXT("4"));
				}
				UEdGraphPin* KeptIcon = ReadKeptW(TEXT("rcv.w.icon"));
				UEdGraphPin* KeptColor = ReadKeptW(TEXT("rcv.w.color"));
				// One tiered crate as the rows' text, from RcWGoods at the current band. bClaw: 15% more but Machinery at Warm.
				auto CrateExpr = [&](const TCHAR* Id, bool bExact, bool bClaw) -> UEdGraphPin* {
					UEdGraphPin* T = nullptr;
					for (const FRcWGood& G : RcWGoods)
					{
						if (FCString::Strcmp(G.Crate, Id) != 0) continue;
						if (FCString::Strcmp(G.Tag, TEXT("stone")) == 0 && !bRcWCutStone) continue;
						if (FCString::Strcmp(G.Tag, TEXT("nails")) == 0 && bRcWCutStone) continue;
						const bool bTools = FCString::Strcmp(G.Res, TEXT("Tools")) == 0;
						UEdGraphPin* N = IntOp(TEXT("Max"), IntOp(TEXT("Divide_IntInt"), IntOp(TEXT("Add_IntInt"),
							IntOp(TEXT("Multiply_IntInt"), Band(), nullptr, *FString::FromInt(G.B10)), nullptr, *FString::FromInt(G.A10)), nullptr, TEXT("1000")), nullptr, TEXT("1"));
						if (bClaw && !bTools)
						{
							UEdGraphPin* WarmI = Conv(UKismetMathLibrary::StaticClass(), TEXT("Conv_BoolToInt"), TEXT("InBool"), Warm());
							N = IntOp(TEXT("Add_IntInt"), N, IntOp(TEXT("Divide_IntInt"), IntOp(TEXT("Multiply_IntInt"), IntOp(TEXT("Multiply_IntInt"), N, nullptr, TEXT("15")), WarmI, nullptr), nullptr, TEXT("100")), nullptr);
						}
						UEdGraphPin* Hi = (bExact || bTools) ? N : IntOp(TEXT("Add_IntInt"), N, IntOp(TEXT("Divide_IntInt"), N, nullptr, TEXT("5")), nullptr);
						const FString Pre = FString::Printf(TEXT("%s(Resource=\"%s\",minCount="), T ? TEXT(",") : TEXT("("), G.Res);
						UEdGraphPin* Piece = Line({ { *Pre, IntS(N) }, { TEXT(",MaxCount="), IntS(Hi) }, { TEXT(",popScaleHalves=0)"), Lit(TEXT("")) } });
						T = T ? Cat(T, Piece) : Piece;
					}
					check(T);
					return Cat(T, Lit(TEXT(")")));
				};
				auto Pick2 = [&](UEdGraphPin* Cond, UEdGraphPin* A, UEdGraphPin* B) { return SelS(Cond, A, TEXT(""), B, TEXT("")); };
				auto PickLit = [&](UEdGraphPin* Cond, const TCHAR* A, const TCHAR* B) { return SelS(Cond, nullptr, A, nullptr, B); };
				auto Claw = [&](bool bB) {
					return Pick2(IsPersiana(), CrateExpr(bB ? TEXT("FineB") : TEXT("FineA"), false, true),
						Pick2(IsBirman(), CrateExpr(bB ? TEXT("AdmB") : TEXT("AdmA"), false, true), CrateExpr(bB ? TEXT("FoundB") : TEXT("FoundA"), false, true)));
				};
				auto ClawSlotA = [&]() { return BoolOp(TEXT("BooleanAND"), Secure(), NotB(Big())); };
				auto ClawSlotB = [&]() { return BoolOp(TEXT("BooleanAND"), Secure(), Big()); };
				// What the rows should hold, as a short tag: "off", or "tiers b<band> v<version>" plus " big" from 55 Whiskers
				// and " secure <house>" (" warm") once the colony is secure.
				UEdGraphPin* TierSig = Line({ { TEXT("tiers b"), IntS(Band()) }, { TEXT(" v"), IntS(MakeVarGet(TEXT("RcWVar"))) },
					{ TEXT(""), PickLit(Big(), TEXT(" big"), TEXT("")) },
					{ TEXT(""), Pick2(Secure(), Line({ { TEXT(" secure "), IntS(House()) }, { TEXT(""), PickLit(Warm(), TEXT(" warm"), TEXT("")) } }), Lit(TEXT(""))) } });
				UEdGraphPin* Sig = SelS(WOff(), nullptr, TEXT("off"), TierSig, TEXT(""));
				IfThen(Exec, NotB(StrEq(Sig, MakeVarGet(TEXT("RcWSig")), nullptr)), [&](UEdGraphPin*& CExec) {
					SetVarPin(CExec, TEXT("RcWSig"), Sig);
					// Which crate each row now holds, for the log: version 0 or 1 of each tier, or the Claw's crate.
					UEdGraphPin* ClawName = Line({ { TEXT(""), PickLit(IsPersiana(), TEXT("Fine Goods (Persiana)"), TEXT("")) },
						{ TEXT(""), PickLit(BoolOp(TEXT("BooleanAND"), NotB(IsPersiana()), IsBirman()), TEXT("Admiralty Stores (Birman)"), TEXT("")) },
						{ TEXT(""), PickLit(BoolOp(TEXT("BooleanAND"), NotB(IsPersiana()), NotB(IsBirman())), TEXT("Foundry Crate (Maine)"), TEXT("")) },
						{ TEXT(""), PickLit(Warm(), TEXT(" warm"), TEXT("")) } });
					UEdGraphPin* Desc = Line({ { TEXT("tier1 Settler's Basket; tier2 "), Pick2(V0(), Lit(TEXT("Builder's Stores v0")), Lit(TEXT("Ore Barge v1"))) },
						{ TEXT("; tier3 "), Pick2(ClawSlotA(), ClawName, Pick2(V0(), Lit(TEXT("Provisioner's Hold v0")), Lit(TEXT("Foundry Ore v1")))) },
						{ TEXT("; tier4 "), Pick2(ClawSlotB(), ClawName, Pick2(V0(), Lit(TEXT("Merchant's Luxuries v0")), Lit(TEXT("Apothecary v1")))) },
						{ TEXT(" at half price growth"), Lit(TEXT("")) } });
					SetVarPin(CExec, TEXT("RcWDesc"), SelS(WOff(), nullptr, TEXT("the base game's own crates and prices"), Desc, TEXT("")));
					UEdGraphPin* T1 = Pick2(Big(), Pick2(V0(), CrateExpr(TEXT("T1aB"), false, false), CrateExpr(TEXT("T1bB"), false, false)),
						Pick2(V0(), CrateExpr(TEXT("T1aA"), false, false), CrateExpr(TEXT("T1bA"), false, false)));
					UEdGraphPin* T2 = Pick2(Big(), Pick2(V0(), CrateExpr(TEXT("T2aB"), false, false), CrateExpr(TEXT("T2bB"), false, false)),
						Pick2(V0(), CrateExpr(TEXT("T2aA"), false, false), CrateExpr(TEXT("T2bA"), false, false)));
					UEdGraphPin* T3 = Pick2(V0(), CrateExpr(TEXT("T3aB"), false, false), CrateExpr(TEXT("T3bB"), false, false));
					UEdGraphPin* Rows[4] = {
						Pick2(WOff(), KeptW[0], CrateExpr(TEXT("T0A"), true, false)),
						Pick2(WOff(), KeptW[1], T1),
						Pick2(WOff(), KeptW[2], Pick2(ClawSlotA(), Claw(false), T2)),
						Pick2(WOff(), KeptW[3], Pick2(ClawSlotB(), Claw(true), T3)) };
					const TCHAR* RowIds[4] = { TEXT("tier1"), TEXT("tier2"), TEXT("tier3"), TEXT("tier4") };
					auto WriteRow = [&](const TCHAR* RowId, const TCHAR* Col, UEdGraphPin* Val) {
						UK2Node_CallFunction* W = MakeModApiCall(Graph, ModApiClass, TEXT("WriteDataTableValue"), ApiPin, SelfPin);
						Schema->TrySetDefaultValue(*FindPinCI(W, TEXT("datatableName"), EGPD_Input), TEXT("SupplyShipOffers"));
						Schema->TrySetDefaultValue(*FindPinCI(W, TEXT("rowId"), EGPD_Input), RowId);
						Schema->TrySetDefaultValue(*FindPinCI(W, TEXT("ColumnName"), EGPD_Input), Col);
						Schema->TryCreateConnection(Val, FindPinCI(W, TEXT("valueStringified"), EGPD_Input));
						LinkExec(CExec, W);
					};
					for (int32 r = 0; r < 4; ++r) WriteRow(RowIds[r], TEXT("Resources"), Rows[r]);
					// The premium crate's price: tune + (3 x Whiskers + day) x 2 instead of the game's x 4. Off: the kept value.
					WriteRow(TEXT("tier4"), TEXT("costAddMultiplier"), SelS(WOff(), KeptMult, TEXT(""), nullptr, TEXT("2")));
					// The supply ships' portrait: the game's own (portrait_weasels, kept) while Off, else our weasel.
					{
						UEdGraphPin* UseKept = BoolOp(TEXT("BooleanAND"), WOff(), HasText(KeptIcon));
						UEdGraphPin* Icon = SelS(UseKept, KeptIcon, TEXT(""), nullptr, TEXT("/Script/Engine.Texture2D'/Game/Mods/RoyalClaws/Portraits/T_Supplier_Weasel.T_Supplier_Weasel'"));
						UEdGraphPin* Color = SelS(BoolOp(TEXT("BooleanAND"), UseKept, HasText(KeptColor)), KeptColor, TEXT(""), nullptr, TEXT("(B=0,G=0,R=0,A=0)"));
						for (const TCHAR* ShipRow : { TEXT("portrait_SUPPLY_SHIP_EMBARK"), TEXT("portrait_SUPPLY_SHIP_TRADE") })
						{
							for (int32 c = 0; c < 2; ++c)
							{
								UK2Node_CallFunction* W = MakeModApiCall(Graph, ModApiClass, TEXT("WriteDataTableValue"), ApiPin, SelfPin);
								Schema->TrySetDefaultValue(*FindPinCI(W, TEXT("datatableName"), EGPD_Input), TEXT("CommonIcons"));
								Schema->TrySetDefaultValue(*FindPinCI(W, TEXT("rowId"), EGPD_Input), ShipRow);
								Schema->TrySetDefaultValue(*FindPinCI(W, TEXT("ColumnName"), EGPD_Input), c == 0 ? TEXT("iconTexture") : TEXT("defaultColor"));
								Schema->TryCreateConnection(c == 0 ? Icon : Color, FindPinCI(W, TEXT("valueStringified"), EGPD_Input));
								LinkExec(CExec, W);
							}
						}
					}
					WLog(CExec, ApiPin, SelfPin, TEXT("crates: "), Line({ { TEXT(""), MakeVarGet(TEXT("RcWSig")) }, { TEXT(" = "), MakeVarGet(TEXT("RcWDesc")) },
						{ TEXT(" (food="), IntS(Food()) }, { TEXT(" machinery="), IntS(Tools()) }, { TEXT(" whiskers="), IntS(Pop()) },
						{ TEXT(" weasels so far="), IntS(MakeVarGet(TEXT("RcWVisits"))) },
						{ TEXT("; secure from 8 food and 1 machinery per 10 whiskers, stays secure down to 6 and 1 per 14)"), Lit(TEXT("")) } }));
					// Read the rows back from the live table, so the log proves the swap took.
					auto ReadBack = [&](const TCHAR* RowId, const TCHAR* Col) {
						UK2Node_CallFunction* R = MakeModApiCall(Graph, ModApiClass, TEXT("ReadDataTableValue"), ApiPin, SelfPin);
						Schema->TrySetDefaultValue(*FindPinCI(R, TEXT("datatableName"), EGPD_Input), TEXT("SupplyShipOffers"));
						Schema->TrySetDefaultValue(*FindPinCI(R, TEXT("rowId"), EGPD_Input), RowId);
						Schema->TrySetDefaultValue(*FindPinCI(R, TEXT("ColumnName"), EGPD_Input), Col);
						LinkExec(CExec, R);
						WLog(CExec, ApiPin, SelfPin, *FString::Printf(TEXT("row %s %s now: "), RowId, Col), Out(R));
					};
					for (int32 r = 0; r < 4; ++r) ReadBack(RowIds[r], TEXT("Resources"));
					ReadBack(TEXT("tier4"), TEXT("costAddMultiplier"));
				}, NoOp);
				for (int32 i = WB; i < Graph->Nodes.Num(); ++i) WeaselNodes.Add(Graph->Nodes[i]);

				// The offers of a docked weasel, logged when they change: arrival and every reroll.
				if (bWLogReady)
				{
					const int32 LB = Graph->Nodes.Num();
					UK2Node_CallFunction* GetDocked = MakeCall(Graph, FnDocked);
					Schema->TryCreateConnection(Sys(), GetDocked->FindPin(UEdGraphSchema_K2::PN_Self, EGPD_Input));
					if (GetDocked->FindPin(UEdGraphSchema_K2::PN_Execute)) LinkExec(Exec, GetDocked);
					UK2Node_BreakStruct* Ship = BreakOf(DockedShipStruct, Out(GetDocked));
					UK2Node_BreakStruct* SsState = BreakOf(SsStateStruct, FindPinCI(Ship, TEXT("asSupplyShip"), EGPD_Output));
					SetVarPin(Exec, TEXT("RcWChoices"), FindPinCI(SsState, TEXT("choices"), EGPD_Output));
					UK2Node_EnumEquality* AtDock = NewObject<UK2Node_EnumEquality>(Graph);
					Graph->AddNode(AtDock, false, false);
					AtDock->CreateNewGuid();
					AtDock->PostPlacedNewNode();
					AtDock->AllocateDefaultPins();
					UEdGraphPin* AtDockOut = nullptr;
					{
						TArray<UEdGraphPin*> InPins;
						for (UEdGraphPin* P : AtDock->Pins) { if (!P) continue; if (P->Direction == EGPD_Input) InPins.Add(P); else AtDockOut = P; }
						if (InPins.Num() >= 2)
						{
							Schema->TryCreateConnection(FindPinCI(Ship, TEXT("shipState"), EGPD_Output), InPins[0]);
							Schema->TrySetDefaultValue(*InPins[1], TEXT("AT_DOCK"));
						}
					}
					UK2Node_CallArrayFunction* NChoices = MakeArrayFn(TEXT("Array_Length"));
					Schema->TryCreateConnection(MakeVarGet(TEXT("RcWChoices")), FindPinCI(NChoices, TEXT("TargetArray"), EGPD_Input));
					UEdGraphPin* WeaselHere = BoolOp(TEXT("BooleanAND"), AtDockOut, IntOp(TEXT("Greater_IntInt"), Out(NChoices), nullptr, TEXT("0")));
					IfThen(Exec, WeaselHere, [&](UEdGraphPin*& DExec) {
						// 1.6.4: a weasel has arrived (WeaselDocked in the save, so it is counted once, reloads included). It is
						// counted now, not when it leaves: the game rolls the next weasel's crates the moment this one leaves
						// (1.6.4 test, 28 Dec: rows written 15 s after a departure reached the weasel after next), so the rows
						// must already hold the next version by then. 1.7.0 test (28 Dec, weasels 8 to 10): each weasel carried
						// the version the rows switched to on its own arrival, so the log lines say that; the switch is unchanged.
						IfThen(DExec, NotB(StrEq(SaveRead(DExec, TEXT("WeaselDocked"), TEXT("0")), nullptr, TEXT("1"))), [&](UEdGraphPin*& AExec) {
							UEdGraphPin* Next = IntS(IntOp(TEXT("Add_IntInt"), MakeVarGet(TEXT("RcWVisits")), nullptr, TEXT("1")));
							SaveWrite(AExec, TEXT("WeaselDocked"), nullptr, TEXT("1"));
							SaveWrite(AExec, TEXT("WeaselVisits"), Next, nullptr);
							WLog(AExec, ApiPin, SelfPin, TEXT("arrived; weasels so far: "), Line({ { TEXT(""), IntS(IntOp(TEXT("Add_IntInt"), MakeVarGet(TEXT("RcWVisits")), nullptr, TEXT("1"))) },
								{ TEXT(" (the rows switch to the other version now; this weasel's crates match it)"), Lit(TEXT("")) } }));
						}, NoOp);
						SetVarLit(DExec, TEXT("RcWLine"), TEXT(""));
						EmitForEachVarArray(DExec, TEXT("RcWChoices"), TEXT("RcWCI"), [&](UEdGraphPin*& CExec, UEdGraphPin* Choice) {
							UK2Node_BreakStruct* Ch = BreakOf(SsChoiceStruct, Choice);
							UK2Node_BreakStruct* Rc = BreakOf(ResCollStruct, FindPinCI(Ch, TEXT("Resources"), EGPD_Output));
							UEdGraphPin* MapOut = FindPinCI(Rc, TEXT("counts"), EGPD_Output);
							UK2Node_CallFunction* Keys = MakeCall(Graph, UBlueprintMapLibrary::StaticClass()->FindFunctionByName(TEXT("Map_Keys")));
							UEdGraphPin* KIn = FindPinCI(Keys, TEXT("TargetMap"), EGPD_Input);
							Schema->TryCreateConnection(MapOut, KIn);
							Keys->PinConnectionListChanged(KIn);
							UK2Node_CallFunction* Vals = MakeCall(Graph, UBlueprintMapLibrary::StaticClass()->FindFunctionByName(TEXT("Map_Values")));
							UEdGraphPin* VIn = FindPinCI(Vals, TEXT("TargetMap"), EGPD_Input);
							Schema->TryCreateConnection(MapOut, VIn);
							Vals->PinConnectionListChanged(VIn);
							if (Keys->FindPin(UEdGraphSchema_K2::PN_Execute)) LinkExec(CExec, Keys);
							if (Vals->FindPin(UEdGraphSchema_K2::PN_Execute)) LinkExec(CExec, Vals);
							SetVarPin(CExec, TEXT("RcWKeys"), FindPinCI(Keys, TEXT("Keys"), EGPD_Output));
							SetVarPin(CExec, TEXT("RcWVals"), FindPinCI(Vals, TEXT("Values"), EGPD_Output));
							SetVarPin(CExec, TEXT("RcWLine"), Cat(MakeVarGet(TEXT("RcWLine")), Line({ { TEXT("["), IntS(MakeVarGet(TEXT("RcWCI"))) }, { TEXT("] "), Lit(TEXT("")) } })));
							EmitForEachVarArray(CExec, TEXT("RcWKeys"), TEXT("RcWK"), [&](UEdGraphPin*& KExec, UEdGraphPin* Key) {
								UK2Node_CallArrayFunction* GetV = MakeArrayFn(TEXT("Array_Get"));
								Schema->TryCreateConnection(MakeVarGet(TEXT("RcWVals")), FindPinCI(GetV, TEXT("TargetArray"), EGPD_Input));
								Schema->TryCreateConnection(MakeVarGet(TEXT("RcWK")), FindPinCI(GetV, TEXT("Index"), EGPD_Input));
								SetVarPin(KExec, TEXT("RcWLine"), Cat(MakeVarGet(TEXT("RcWLine")), Line({ { TEXT(""), NameS(Key) }, { TEXT(" x"), IntS(FindPinCI(GetV, TEXT("Item"), EGPD_Output)) }, { TEXT(", "), Lit(TEXT("")) } })));
							});
							SetVarPin(CExec, TEXT("RcWLine"), Cat(MakeVarGet(TEXT("RcWLine")), Line({ { TEXT("cost "), IntS(FindPinCI(Ch, TEXT("Cost"), EGPD_Output)) },
								{ TEXT(" reject="), BoolS(FindPinCI(Ch, TEXT("isRejectChoice"), EGPD_Output)) }, { TEXT(" rejectionCost="), IntS(FindPinCI(Ch, TEXT("rejectionCost"), EGPD_Output)) }, { TEXT("; "), Lit(TEXT("")) } })));
						});
						IfThen(DExec, NotB(StrEq(MakeVarGet(TEXT("RcWLine")), MakeVarGet(TEXT("RcWLast")), nullptr)), [&](UEdGraphPin*& NExec) {
							SetVarPin(NExec, TEXT("RcWLast"), MakeVarGet(TEXT("RcWLine")));
							// One line per ship (and per reroll): every crate's goods, amounts and price as this ship carries
							// them, then which crates the rows hold now. The game rolls a ship's crates when it is scheduled,
							// so a ship scheduled before the rows last changed (a 1.6.3 save, a new band or version) can
							// carry older crates than the rows name.
							WLog(NExec, ApiPin, SelfPin, TEXT("offers: "), Line({ { TEXT(""), MakeVarGet(TEXT("RcWLine")) }, { TEXT("(rows now "), MakeVarGet(TEXT("RcWSig")) },
								{ TEXT(" = "), MakeVarGet(TEXT("RcWDesc")) }, { TEXT("; this ship's crates were rolled when it was scheduled and may predate them"), Lit(TEXT("")) }, { TEXT(", food="), IntS(Food()) }, { TEXT(" machinery="), IntS(Tools()) }, { TEXT(" whiskers="), IntS(Pop()) },
								{ TEXT(" weasels so far="), IntS(MakeVarGet(TEXT("RcWVisits"))) }, { TEXT(")"), Lit(TEXT("")) } }));
						}, NoOp);
					}, [&](UEdGraphPin*& GExec) {
						SetVarLit(GExec, TEXT("RcWLast"), TEXT(""));
						// 1.6.4: the weasel has left. The next one carries the version the rows switch to when it arrives.
						IfThen(GExec, StrEq(SaveRead(GExec, TEXT("WeaselDocked"), TEXT("0")), nullptr, TEXT("1")), [&](UEdGraphPin*& LExec) {
							SaveWrite(LExec, TEXT("WeaselDocked"), nullptr, TEXT("0"));
							WLog(LExec, ApiPin, SelfPin, TEXT("left the harbour; the next weasel carries the other version, as the rows switch on its arrival (rows now: "),
								Cat(MakeVarGet(TEXT("RcWDesc")), Lit(TEXT(")"))));
						}, NoOp);
					});
					for (int32 i = LB; i < Graph->Nodes.Num(); ++i) { WeaselLogNodes.Add(Graph->Nodes[i]); WeaselNodes.Remove(Graph->Nodes[i]); }
				}
				UE_LOG(LogRoyalClawsBuild, Display, TEXT("[Weasel] crates wired %d nodes, offers log %d nodes"), WeaselNodes.Num(), WeaselLogNodes.Num());
			}
		}();

		// --- Survivor traits (1.5.3) ---
		// The 3 whiskers a survivors quest pays (quest.rc.s<c>.<n>) all get the game's "nosmell" trait (can't smell) and
		// their Claw's own trait (Kinds below), and lose the negative traits that carry no stat modifier. This edits the
		// live set on the whisker (Prototype_Agent.m_characteristics.traits), which the game saves with it.
		//   RcTraitInit (7 s after a load): binds ModAPI.onWhiskerSpawned.
		//   RcTraitSpawned: a whisker whose guild and education match a Claw's survivors, while that Claw's offer is open
		//     (or within 30 s of its quest ending), is held for RcTraitApply, 2 s after the last one.
		//   RcTraitApply: only if 3 or more are held and that quest is no longer active: edits them, and logs one
		//     "[RoyalClaws] Survivors traits" line per whisker, read back from the whisker.
		// slow, weak and mypace stay: their stat penalty is a separate modifier a Blueprint cannot remove. For the same
		// reason the stat bonus of diligent, swift and strongshoulders only starts once the whisker is next loaded from a
		// save, when the game adds the modifiers of the traits it finds.
		// Built inside a lambda, which compiles as its own function, so Main stays under the compiler's size limit (C4883).
		[&]()
		{
			UClass* AgentClass = nullptr;
			UClass* TrackerCls = nullptr;
			for (TObjectIterator<UClass> It; It; ++It)
			{
				if (It->GetName() == TEXT("Prototype_Agent")) AgentClass = *It;
				else if (It->GetName() == TEXT("QuestTracker")) TrackerCls = *It;
			}
			UScriptStruct* CharStruct = nullptr;
			UScriptStruct* QuestStruct = nullptr;
			for (TObjectIterator<UScriptStruct> It; It; ++It)
			{
				if (It->GetName() == TEXT("AgentCharacteristics")) CharStruct = *It;
				else if (It->GetName() == TEXT("QuestBatchState")) QuestStruct = *It;
			}
			UEnum* EduEnum = nullptr;
			for (TObjectIterator<UEnum> It; It; ++It) { if (It->GetName() == TEXT("EAgentEducation")) { EduEnum = *It; break; } }
			FObjectProperty* TrackProp = nullptr;
			if (TrackerCls) for (TFieldIterator<FObjectProperty> P(ArcoSystemsClass); P; ++P) { if (P->PropertyClass && P->PropertyClass->IsChildOf(TrackerCls)) { TrackProp = *P; break; } }
			FProperty* QuestsProp = TrackerCls ? FindFProperty<FProperty>(TrackerCls, TEXT("m_activeQuests")) : nullptr;
			FProperty* CharProp = AgentClass ? FindFProperty<FProperty>(AgentClass, TEXT("m_characteristics")) : nullptr;
			FMulticastDelegateProperty* SpawnProp = FindFProperty<FMulticastDelegateProperty>(ModApiClass, TEXT("onWhiskerSpawned"));
			UFunction* FnEnumName = UKismetNodeHelperLibrary::StaticClass()->FindFunctionByName(TEXT("GetEnumeratorUserFriendlyName"));
			UFunction* FnToArray = UBlueprintSetLibrary::StaticClass()->FindFunctionByName(TEXT("Set_ToArray"));
			const FSetProperty* TraitsSet = CharStruct ? CastField<FSetProperty>(CharStruct->FindPropertyByName(TEXT("traits"))) : nullptr;
			const bool bTraitNames = TraitsSet && CastField<FNameProperty>(TraitsSet->ElementProp) != nullptr;
			// Both must be writable in the class dump (scripts/patch_jmap_island.py), here and in the cook.
			const bool bWritable = CharProp && TraitsSet && !CharProp->HasAnyPropertyFlags(CPF_BlueprintReadOnly) && !TraitsSet->HasAnyPropertyFlags(CPF_BlueprintReadOnly);
			const bool bReady = bTraitNames && bWritable && QuestStruct && EduEnum && TrackProp && QuestsProp && SpawnProp && SpawnProp->SignatureFunction && FnEnumName && FnToArray;
			UE_LOG(LogRoyalClawsBuild, Display, TEXT("[Trait] agent=%d characteristics=%d traitNames=%d writable=%d quests=%d/%d/%d eduEnum=%d spawned=%d -> %s"), AgentClass != nullptr, CharProp != nullptr,
				bTraitNames, bWritable, QuestStruct != nullptr, TrackProp != nullptr, QuestsProp != nullptr, EduEnum != nullptr, SpawnProp != nullptr, bReady ? TEXT("built") : TEXT("SKIPPED"));
			if (!bReady) return;
			CharStruct->SetMetaData(TEXT("BlueprintType"), TEXT("true"));

			// What each Claw's survivors are (reward_rc_s<c> in scripts/generate_mod_data.py), and the trait they bring
			// (named in the rc.s<c>.body letters).
			struct FSurvivors { const TCHAR* Claw; const TCHAR* Guild; const TCHAR* Education; const TCHAR* Trait; };
			const FSurvivors Kinds[3] = { { TEXT("Persiana"), TEXT("guild_farmers"), TEXT("EducatedMaster"), TEXT("diligent") }, { TEXT("Birman"), TEXT("guild_explorers"), TEXT("MasterSailor"), TEXT("swift") }, { TEXT("Maine"), TEXT("guild_miners"), TEXT("Master"), TEXT("strongshoulders") } };

			const int32 NB = Graph->Nodes.Num();
			auto Out = [&](UK2Node* N) -> UEdGraphPin* { return FindPinCI(N, TEXT("ReturnValue"), EGPD_Output); };
			auto Lit = [&](const FString& S) -> UEdGraphPin* {
				UK2Node_CallFunction* C = MakeCall(Graph, UKismetStringLibrary::StaticClass()->FindFunctionByName(TEXT("Concat_StrStr")));
				Schema->TrySetDefaultValue(*FindPinCI(C, TEXT("A"), EGPD_Input), S);
				return Out(C);
			};
			auto Cat = [&](UEdGraphPin* A, UEdGraphPin* B) -> UEdGraphPin* {
				UK2Node_CallFunction* C = MakeCall(Graph, UKismetStringLibrary::StaticClass()->FindFunctionByName(TEXT("Concat_StrStr")));
				Schema->TryCreateConnection(A, FindPinCI(C, TEXT("A"), EGPD_Input));
				Schema->TryCreateConnection(B, FindPinCI(C, TEXT("B"), EGPD_Input));
				return Out(C);
			};
			auto Conv = [&](UClass* Lib, const TCHAR* FnName, const TCHAR* Arg, UEdGraphPin* In) -> UEdGraphPin* {
				UK2Node_CallFunction* C = MakeCall(Graph, Lib->FindFunctionByName(FnName));
				if (!Schema->TryCreateConnection(In, FindPinCI(C, Arg, EGPD_Input))) UE_LOG(LogRoyalClawsBuild, Warning, TEXT("[Trait] could not wire %s.%s"), FnName, Arg);
				return Out(C);
			};
			auto NameS = [&](UEdGraphPin* P) { return Conv(UKismetStringLibrary::StaticClass(), TEXT("Conv_NameToString"), TEXT("InName"), P); };
			auto IntS = [&](UEdGraphPin* P) { return Conv(UKismetStringLibrary::StaticClass(), TEXT("Conv_IntToString"), TEXT("InInt"), P); };
			auto Valid = [&](UEdGraphPin* Obj) { return Conv(UKismetSystemLibrary::StaticClass(), TEXT("IsValid"), TEXT("Object"), Obj); };
			auto Line = [&](std::initializer_list<TPair<const TCHAR*, UEdGraphPin*>> Parts) -> UEdGraphPin* {
				UEdGraphPin* Res = nullptr;
				for (const TPair<const TCHAR*, UEdGraphPin*>& Part : Parts)
				{
					UEdGraphPin* Piece = Cat(Lit(Part.Key), Part.Value);
					Res = Res ? Cat(Res, Piece) : Piece;
				}
				return Res;
			};
			auto StrEqI = [&](UEdGraphPin* A, UEdGraphPin* B, const TCHAR* BLit) -> UEdGraphPin* {
				UK2Node_CallFunction* C = MakeCall(Graph, UKismetStringLibrary::StaticClass()->FindFunctionByName(TEXT("EqualEqual_StriStri")));
				Schema->TryCreateConnection(A, FindPinCI(C, TEXT("A"), EGPD_Input));
				if (B) Schema->TryCreateConnection(B, FindPinCI(C, TEXT("B"), EGPD_Input));
				else Schema->TrySetDefaultValue(*FindPinCI(C, TEXT("B"), EGPD_Input), BLit);
				return Out(C);
			};
			auto NotB = [&](UEdGraphPin* B) { return Conv(UKismetMathLibrary::StaticClass(), TEXT("Not_PreBool"), TEXT("A"), B); };
			auto BoolOp = [&](const TCHAR* FnName, UEdGraphPin* A, UEdGraphPin* B) -> UEdGraphPin* {
				UK2Node_CallFunction* C = MakeCall(Graph, UKismetMathLibrary::StaticClass()->FindFunctionByName(FnName));
				Schema->TryCreateConnection(A, FindPinCI(C, TEXT("A"), EGPD_Input));
				Schema->TryCreateConnection(B, FindPinCI(C, TEXT("B"), EGPD_Input));
				return Out(C);
			};
			auto SetVarPin = [&](UEdGraphPin*& Exec, const TCHAR* Var, UEdGraphPin* Val) {
				UK2Node_VariableSet* S = MakeVarSet(Var);
				if (!Schema->TryCreateConnection(Val, FindPinCI(S, Var, EGPD_Input))) UE_LOG(LogRoyalClawsBuild, Warning, TEXT("[Trait] could not set %s"), Var);
				LinkExec(Exec, S);
			};
			auto SetVarLit = [&](UEdGraphPin*& Exec, const TCHAR* Var, const TCHAR* Val) {
				UK2Node_VariableSet* S = MakeVarSet(Var);
				Schema->TrySetDefaultValue(*FindPinCI(S, Var, EGPD_Input), Val);
				LinkExec(Exec, S);
			};
			auto IfThen = [&](UEdGraphPin*& Exec, UEdGraphPin* Cond, TFunctionRef<void(UEdGraphPin*&)> Yes, TFunctionRef<void(UEdGraphPin*&)> No) {
				UK2Node_IfThenElse* Br = MakeBranch();
				Schema->TryCreateConnection(Cond, Br->GetConditionPin());
				Exec->MakeLinkTo(Br->GetExecPin());
				UEdGraphPin* T = Br->GetThenPin();
				UEdGraphPin* E = Br->GetElsePin();
				Yes(T);
				No(E);
				UK2Node_VariableSet* M = MakeMergeSink();
				UEdGraphPin* MIn = FindPinCI(M, UEdGraphSchema_K2::PN_Execute.ToString(), EGPD_Input);
				T->MakeLinkTo(MIn);
				E->MakeLinkTo(MIn);
				Exec = FindPinCI(M, UEdGraphSchema_K2::PN_Then.ToString(), EGPD_Output);
			};
			auto NoOp = [](UEdGraphPin*&) {};
			auto CastPure = [&](UEdGraphPin* Obj, UClass* Cls) -> UEdGraphPin* {
				UK2Node_DynamicCast* C = NewObject<UK2Node_DynamicCast>(Graph);
				C->TargetType = Cls;
				Graph->AddNode(C, false, false);
				C->CreateNewGuid();
				C->PostPlacedNewNode();
				C->SetPurity(true);
				C->AllocateDefaultPins();
				Schema->TryCreateConnection(Obj, FindPinCI(C, UEdGraphSchema_K2::PN_ObjectToCast.ToString(), EGPD_Input));
				for (UEdGraphPin* P : C->Pins) { if (P && P->Direction == EGPD_Output && P->PinType.PinCategory == UEdGraphSchema_K2::PC_Object) return P; }
				check(false);
				return nullptr;
			};
			auto GetMember = [&](UEdGraphPin* Obj, FProperty* Prop, UClass* Owner) -> UEdGraphPin* {
				UK2Node_VariableGet* N = NewObject<UK2Node_VariableGet>(Graph);
				N->VariableReference.SetExternalMember(Prop->GetFName(), Owner);
				Graph->AddNode(N, false, false);
				N->CreateNewGuid();
				N->PostPlacedNewNode();
				N->AllocateDefaultPins();
				if (UEdGraphPin* Self = N->FindPin(UEdGraphSchema_K2::PN_Self, EGPD_Input)) Schema->TryCreateConnection(Obj, Self);
				return N->FindPin(Prop->GetFName(), EGPD_Output);
			};
			auto BreakOf = [&](UScriptStruct* St, UEdGraphPin* In) -> UK2Node_BreakStruct* {
				UK2Node_BreakStruct* B = NewObject<UK2Node_BreakStruct>(Graph);
				B->StructType = St;
				B->bMadeAfterOverridePinRemoval = true;
				Graph->AddNode(B, false, false);
				B->CreateNewGuid();
				B->PostPlacedNewNode();
				B->AllocateDefaultPins();
				bool bWired = false;
				for (UEdGraphPin* P : B->Pins) { if (P && P->Direction == EGPD_Input) { bWired = Schema->TryCreateConnection(In, P); break; } }
				if (!bWired) UE_LOG(LogRoyalClawsBuild, Warning, TEXT("[Trait] could not break %s"), *St->GetName());
				return B;
			};
			auto F = [&](UK2Node* N, const TCHAR* Name) -> UEdGraphPin* {
				UEdGraphPin* P = FindPinCI(N, Name, EGPD_Output);
				if (!P) UE_LOG(LogRoyalClawsBuild, Warning, TEXT("[Trait] no field %s"), Name);
				return P;
			};
			// An enum value as its display name (GetEnumeratorUserFriendlyName), or "?" if the pin will not wire.
			auto EnumS = [&](UEnum* En, UEdGraphPin* Val) -> UEdGraphPin* {
				UK2Node_CallFunction* C = MakeCall(Graph, FnEnumName);
				FindPinCI(C, TEXT("Enum"), EGPD_Input)->DefaultObject = En;
				if (!Val || !Schema->TryCreateConnection(Val, FindPinCI(C, TEXT("EnumeratorValue"), EGPD_Input)))
				{
					UE_LOG(LogRoyalClawsBuild, Warning, TEXT("[Trait] %s value does not wire to GetEnumeratorUserFriendlyName"), En ? *En->GetName() : TEXT("?"));
					return Lit(TEXT("?"));
				}
				return Out(C);
			};
			auto Math2 = [&](UClass* Lib, const TCHAR* FnName, UEdGraphPin* A, UEdGraphPin* B, const TCHAR* BLit) -> UEdGraphPin* {
				UK2Node_CallFunction* C = MakeCall(Graph, Lib->FindFunctionByName(FnName));
				Schema->TryCreateConnection(A, FindPinCI(C, TEXT("A"), EGPD_Input));
				if (B) Schema->TryCreateConnection(B, FindPinCI(C, TEXT("B"), EGPD_Input));
				else Schema->TrySetDefaultValue(*FindPinCI(C, TEXT("B"), EGPD_Input), BLit);
				return Out(C);
			};
			auto Timer = [&](UEdGraphPin*& Exec, UEdGraphPin* SelfPin, const TCHAR* Fn, const TCHAR* Secs) {
				UK2Node_CallFunction* T = MakeCall(Graph, UKismetSystemLibrary::StaticClass()->FindFunctionByName(TEXT("K2_SetTimer")));
				Schema->TryCreateConnection(SelfPin, FindPinCI(T, TEXT("Object"), EGPD_Input));
				Schema->TrySetDefaultValue(*FindPinCI(T, TEXT("FunctionName"), EGPD_Input), Fn);
				Schema->TrySetDefaultValue(*FindPinCI(T, TEXT("Time"), EGPD_Input), Secs);
				LinkExec(Exec, T);
			};
			// A fresh read of the whisker's own characteristics each time, never a stored copy.
			auto CharOf = [&](UEdGraphPin* Actor) { return BreakOf(CharStruct, GetMember(CastPure(Actor, AgentClass), CharProp, AgentClass)); };
			// Set_Add / Set_Remove / Set_Contains on the live trait set of a whisker.
			auto TraitOp = [&](UEdGraphPin*& Exec, const TCHAR* FnName, const TCHAR* ItemPin, UEdGraphPin* Actor, const TCHAR* Trait) -> UK2Node_CallFunction* {
				UK2Node_CallFunction* C = MakeCall(Graph, UBlueprintSetLibrary::StaticClass()->FindFunctionByName(FnName));
				UEdGraphPin* SetIn = FindPinCI(C, TEXT("TargetSet"), EGPD_Input);
				const bool bSet = Schema->TryCreateConnection(F(CharOf(Actor), TEXT("traits")), SetIn);
				C->PinConnectionListChanged(SetIn);
				UEdGraphPin* Item = FindPinCI(C, ItemPin, EGPD_Input);
				const bool bItem = Item && Schema->TryCreateConnection(Conv(UKismetStringLibrary::StaticClass(), TEXT("Conv_StringToName"), TEXT("InString"), Lit(Trait)), Item);
				if (!bSet || !bItem) UE_LOG(LogRoyalClawsBuild, Warning, TEXT("[Trait] SKIPPED %s %s: set=%d item=%d"), FnName, Trait, bSet, bItem);
				if (C->FindPin(UEdGraphSchema_K2::PN_Execute)) LinkExec(Exec, C);
				return C;
			};
			// One whisker as text. Loops over its trait set, so it takes the exec chain; store the result before the next call.
			auto Describe = [&](UEdGraphPin*& Exec, UEdGraphPin* Actor) -> UEdGraphPin* {
				UK2Node_BreakStruct* Ch = CharOf(Actor);
				UK2Node_CallFunction* ToArr = MakeCall(Graph, FnToArray);
				UEdGraphPin* SetIn = FindPinCI(ToArr, TEXT("A"), EGPD_Input);
				Schema->TryCreateConnection(F(Ch, TEXT("traits")), SetIn);
				ToArr->PinConnectionListChanged(SetIn);
				if (ToArr->FindPin(UEdGraphSchema_K2::PN_Execute)) LinkExec(Exec, ToArr);
				SetVarPin(Exec, TEXT("RcTTraits"), FindPinCI(ToArr, TEXT("Result"), EGPD_Output));
				SetVarLit(Exec, TEXT("RcTStr"), TEXT(""));
				EmitForEachVarArray(Exec, TEXT("RcTTraits"), TEXT("RcTT"), [&](UEdGraphPin*& TExec, UEdGraphPin* Trait) {
					SetVarPin(TExec, TEXT("RcTStr"), Cat(MakeVarGet(TEXT("RcTStr")), Cat(NameS(Trait), Lit(TEXT(" ")))));
				});
				return Line({ { TEXT(""), F(Ch, TEXT("agentName")) }, { TEXT(" id="), IntS(F(Ch, TEXT("ID"))) }, { TEXT(" guild="), NameS(F(Ch, TEXT("guild"))) },
					{ TEXT(" education="), EnumS(EduEnum, F(Ch, TEXT("education"))) }, { TEXT(" traits=[ "), MakeVarGet(TEXT("RcTStr")) }, { TEXT("]"), Lit(TEXT("")) } });
			};
			auto ArrLen = [&](const TCHAR* Var) -> UEdGraphPin* {
				UK2Node_CallArrayFunction* N = MakeArrayFn(TEXT("Array_Length"));
				Schema->TryCreateConnection(MakeVarGet(Var), FindPinCI(N, TEXT("TargetArray"), EGPD_Input));
				return Out(N);
			};

			UK2Node_CustomEvent* InitEvt = MakeCustomEvt(TEXT("RcTraitInit"));
			UK2Node_CustomEvent* ApplyEvt = MakeCustomEvt(TEXT("RcTraitApply"));
			UK2Node_CustomEvent* SpawnEvt = UK2Node_CustomEvent::CreateFromFunction(FVector2D(0.f, 0.f), Graph, TEXT("RcTraitSpawned"), SpawnProp->SignatureFunction, false);
			check(SpawnEvt);
			// The spawn handler must be in the skeleton before a delegate can name it.
			FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(BP);
			FKismetEditorUtilities::CompileBlueprint(BP, EBlueprintCompileOptions::RegenerateSkeletonOnly | EBlueprintCompileOptions::SkipGarbageCollection);

			// --- RcTraitInit ---
			{
				UEdGraphPin* Exec = FindPinCI(InitEvt, UEdGraphSchema_K2::PN_Then.ToString(), EGPD_Output);
				UEdGraphPin* SelfPin = nullptr;
				UEdGraphPin* ApiPin = nullptr;
				EmitGetModApi(Graph, ModApiClass, Exec, SelfPin, ApiPin);
				UK2Node_AddDelegate* AddDel = NewObject<UK2Node_AddDelegate>(Graph);
				AddDel->SetFromProperty(SpawnProp, false, ModApiClass);
				Graph->AddNode(AddDel, false, false);
				AddDel->CreateNewGuid();
				AddDel->PostPlacedNewNode();
				AddDel->AllocateDefaultPins();
				Schema->TryCreateConnection(ApiPin, FindPinCI(AddDel, UEdGraphSchema_K2::PN_Self.ToString(), EGPD_Input));
				LinkExec(Exec, AddDel);
				UK2Node_CreateDelegate* CreateDel = NewObject<UK2Node_CreateDelegate>(Graph);
				Graph->AddNode(CreateDel, false, false);
				CreateDel->CreateNewGuid();
				CreateDel->PostPlacedNewNode();
				CreateDel->AllocateDefaultPins();
				Schema->TryCreateConnection(SelfPin, CreateDel->GetObjectInPin());
				Schema->TryCreateConnection(CreateDel->GetDelegateOutPin(), AddDel->GetDelegatePin());
				CreateDel->SetFunction(TEXT("RcTraitSpawned"));
				CreateDel->HandleAnyChange(true);
			}

			// --- RcTraitSpawned ---
			{
				UEdGraphPin* Exec = FindPinCI(SpawnEvt, UEdGraphSchema_K2::PN_Then.ToString(), EGPD_Output);
				UEdGraphPin* WhiskerPin = nullptr;
				for (UEdGraphPin* P : SpawnEvt->Pins) { if (P && P->Direction == EGPD_Output && P->PinType.PinCategory == UEdGraphSchema_K2::PC_Object) { WhiskerPin = P; break; } }
				check(WhiskerPin);
				UEdGraphPin* SelfPin = nullptr;
				UEdGraphPin* ApiPin = nullptr;
				EmitGetModApi(Graph, ModApiClass, Exec, SelfPin, ApiPin);
				IfThen(Exec, Valid(CastPure(WhiskerPin, AgentClass)), [&](UEdGraphPin*& AExec) {
					for (int32 C = 0; C < 3; ++C)
					{
						const FString StateVar = FString::Printf(TEXT("RcSState_%d"), C);
						UK2Node_CallFunction* Now = MakeCall(Graph, UGameplayStatics::StaticClass()->FindFunctionByName(TEXT("GetRealTimeSeconds")));
						Schema->TryCreateConnection(SelfPin, FindPinCI(Now, TEXT("WorldContextObject"), EGPD_Input));
						UEdGraphPin* Since = Math2(UKismetMathLibrary::StaticClass(), TEXT("Subtract_DoubleDouble"), Out(Now), MakeVarGet(*FString::Printf(TEXT("RcTEndedAt_%d"), C)), nullptr);
						UEdGraphPin* Open = BoolOp(TEXT("BooleanOR"), BoolOp(TEXT("BooleanOR"), StrEqI(MakeVarGet(*StateVar), nullptr, TEXT("offered")), StrEqI(MakeVarGet(*StateVar), nullptr, TEXT("accepted"))),
							Math2(UKismetMathLibrary::StaticClass(), TEXT("Less_DoubleDouble"), Since, nullptr, TEXT("30.0")));
						UK2Node_BreakStruct* Ch = CharOf(WhiskerPin);
						UK2Node_EnumEquality* Edu = NewObject<UK2Node_EnumEquality>(Graph);
						Graph->AddNode(Edu, false, false);
						Edu->CreateNewGuid();
						Edu->PostPlacedNewNode();
						Edu->AllocateDefaultPins();
						UEdGraphPin* EduOut = nullptr;
						TArray<UEdGraphPin*> InPins;
						for (UEdGraphPin* P : Edu->Pins) { if (!P) continue; if (P->Direction == EGPD_Input) InPins.Add(P); else EduOut = P; }
						check(InPins.Num() >= 2 && EduOut);
						const bool bEdu = Schema->TryCreateConnection(F(Ch, TEXT("education")), InPins[0]);
						Schema->TrySetDefaultValue(*InPins[1], Kinds[C].Education);
						if (!bEdu || EduEnum->GetValueByNameString(Kinds[C].Education) == INDEX_NONE) UE_LOG(LogRoyalClawsBuild, Warning, TEXT("[Trait] SKIPPED %s: education check not wired (%s)"), Kinds[C].Claw, *InPins[1]->DefaultValue);
						UEdGraphPin* Match = BoolOp(TEXT("BooleanAND"), EduOut, StrEqI(NameS(F(Ch, TEXT("guild"))), nullptr, Kinds[C].Guild));
						IfThen(AExec, BoolOp(TEXT("BooleanAND"), Open, Match), [&](UEdGraphPin*& MExec) {
							UK2Node_CallArrayFunction* Add = MakeArrayFn(TEXT("Array_Add"));
							Schema->TryCreateConnection(MakeVarGet(TEXT("RcTPend")), FindPinCI(Add, TEXT("TargetArray"), EGPD_Input));
							if (!Schema->TryCreateConnection(WhiskerPin, FindPinCI(Add, TEXT("NewItem"), EGPD_Input))) UE_LOG(LogRoyalClawsBuild, Warning, TEXT("[Trait] SKIPPED: whisker does not wire to the held list"));
							LinkExec(MExec, Add);
							SetVarLit(MExec, TEXT("RcTClaw"), *FString::FromInt(C));
							Timer(MExec, SelfPin, TEXT("RcTraitApply"), TEXT("2.0"));
						}, NoOp);
					}
				}, NoOp);
			}

			// --- RcTraitApply ---
			{
				UEdGraphPin* Exec = FindPinCI(ApplyEvt, UEdGraphSchema_K2::PN_Then.ToString(), EGPD_Output);
				UEdGraphPin* SelfPin = nullptr;
				UEdGraphPin* ApiPin = nullptr;
				EmitGetModApi(Graph, ModApiClass, Exec, SelfPin, ApiPin);
				// Is that Claw's survivors quest still active? (The same read as CheckActive in RcMissionPoll_<c>.)
				SetVarLit(Exec, TEXT("bRcTActive"), TEXT("false"));
				SetVarLit(Exec, TEXT("RcTTag"), TEXT(""));
				for (int32 C = 0; C < 3; ++C)
				{
					IfThen(Exec, Math2(UKismetMathLibrary::StaticClass(), TEXT("EqualEqual_IntInt"), MakeVarGet(TEXT("RcTClaw")), nullptr, *FString::FromInt(C)), [&](UEdGraphPin*& KExec) {
						SetVarPin(KExec, TEXT("RcTTag"), MakeVarGet(*FString::Printf(TEXT("RcSKey_%d"), C)));
					}, NoOp);
				}
				UK2Node_CallFunction* GetSysN = MakeCall(Graph, UGameplayStatics::StaticClass()->FindFunctionByName(TEXT("GetActorOfClass")));
				Schema->TryCreateConnection(SelfPin, FindPinCI(GetSysN, TEXT("WorldContextObject"), EGPD_Input));
				FindPinCI(GetSysN, TEXT("ActorClass"), EGPD_Input)->DefaultObject = ArcoSystemsClass;
				if (GetSysN->FindPin(UEdGraphSchema_K2::PN_Execute)) LinkExec(Exec, GetSysN);
				UK2Node_CallFunction* Vals = MakeCall(Graph, UBlueprintMapLibrary::StaticClass()->FindFunctionByName(TEXT("Map_Values")));
				UEdGraphPin* MapIn = FindPinCI(Vals, TEXT("TargetMap"), EGPD_Input);
				Schema->TryCreateConnection(GetMember(GetMember(CastPure(Out(GetSysN), ArcoSystemsClass), TrackProp, ArcoSystemsClass), QuestsProp, TrackerCls), MapIn);
				Vals->PinConnectionListChanged(MapIn);
				if (Vals->FindPin(UEdGraphSchema_K2::PN_Execute)) LinkExec(Exec, Vals);
				SetVarPin(Exec, TEXT("RcTQ"), FindPinCI(Vals, TEXT("Values"), EGPD_Output));
				EmitForEachVarArray(Exec, TEXT("RcTQ"), TEXT("RcTK"), [&](UEdGraphPin*& QExec, UEdGraphPin* Q) {
					IfThen(QExec, StrEqI(NameS(F(BreakOf(QuestStruct, Q), TEXT("questDefKey"))), MakeVarGet(TEXT("RcTTag")), nullptr), [&](UEdGraphPin*& YExec) {
						SetVarLit(YExec, TEXT("bRcTActive"), TEXT("true"));
					}, NoOp);
				});
				UEdGraphPin* Enough = Math2(UKismetMathLibrary::StaticClass(), TEXT("GreaterEqual_IntInt"), ArrLen(TEXT("RcTPend")), nullptr, TEXT("3"));
				IfThen(Exec, BoolOp(TEXT("BooleanAND"), Enough, NotB(MakeVarGet(TEXT("bRcTActive")))), [&](UEdGraphPin*& YExec) {
					EmitForEachVarArray(YExec, TEXT("RcTPend"), TEXT("RcTP"), [&](UEdGraphPin*& WExec, UEdGraphPin* Whisker) {
						IfThen(WExec, Valid(Whisker), [&](UEdGraphPin*& VExec) {
							for (const TCHAR* Bad : { TEXT("Rude"), TEXT("greedy"), TEXT("sickly"), TEXT("loner"), TEXT("nosey"), TEXT("pessimest"), TEXT("heavyeater"), TEXT("unsafeworker"), TEXT("monarchist"), TEXT("weakknees") })
								TraitOp(VExec, TEXT("Set_Remove"), TEXT("Item"), Whisker, Bad);
							TraitOp(VExec, TEXT("Set_Add"), TEXT("NewItem"), Whisker, TEXT("nosmell"));
							// A set holds each trait once, so a whisker that came with the trait keeps just the one.
							for (int32 C = 0; C < 3; ++C)
							{
								IfThen(VExec, Math2(UKismetMathLibrary::StaticClass(), TEXT("EqualEqual_IntInt"), MakeVarGet(TEXT("RcTClaw")), nullptr, *FString::FromInt(C)), [&](UEdGraphPin*& TExec) {
									TraitOp(TExec, TEXT("Set_Add"), TEXT("NewItem"), Whisker, Kinds[C].Trait);
								}, NoOp);
							}
							UEdGraphPin* Now = Describe(VExec, Whisker);
							EmitLogPin(Graph, Schema, ModApiClass, VExec, ApiPin, SelfPin, TEXT("[RoyalClaws] Survivors traits: "), Now);
						}, NoOp);
					});
				}, NoOp);
				UK2Node_CallArrayFunction* Clear = MakeArrayFn(TEXT("Array_Clear"));
				Schema->TryCreateConnection(MakeVarGet(TEXT("RcTPend")), FindPinCI(Clear, TEXT("TargetArray"), EGPD_Input));
				LinkExec(Exec, Clear);
			}

			for (int32 i = NB; i < Graph->Nodes.Num(); ++i) TraitNodes.Add(Graph->Nodes[i]);
			UE_LOG(LogRoyalClawsBuild, Display, TEXT("[Trait] survivor traits wired %d nodes"), TraitNodes.Num());
		}();

		// --- The placeholder tavern (tavern step 3) ---
		// GridActors row rc_tavern copies the vanilla fancyEatery row onto the same Blueprint class (fancyVending_C), so a
		// tavern works exactly like that eatery. RcTavernPass (every 5 s after a load) finds the placed eateries whose
		// PrefabInfo.prefabKey is rc_tavern, and on each one, once:
		//   logs its size (actor bounds, rotation, scale) and its components, which is what the source model is sized from;
		//   adds a StaticMeshComponent with the placeholder tavern mesh (TavernMesh, or the engine cube if the import
		//   failed), fitted to the eatery's footprint, base on the ground, no collision, with the murals' lit banner shader
		//   carrying the tavern texture; and tags the actor and the component "RcTavern".
		// Every pass it hides the eatery's own static meshes again (the game may show them again, e.g. when construction
		// ends) and keeps the tavern mesh visible. The added component is not saved: the next load adds it again. Hidden
		// meshes keep their collision, so the building is still picked and bulldozed as before. A line
		// "[RoyalClaws] Tavern pass:" lists the eateries' prefab keys whenever that list changes.
		// Built inside a lambda, which compiles as its own function, so Main stays under the compiler's size limit (C4883).
		[&]()
		{
			UClass* GridActorCls = FindObject<UClass>(nullptr, TEXT("/Script/ProjectArco.GridActor"));
			FStructProperty* PrefabP = GridActorCls ? CastField<FStructProperty>(GridActorCls->FindPropertyByName(TEXT("PrefabInfo"))) : nullptr;
			FNameProperty* KeyP = PrefabP ? CastField<FNameProperty>(PrefabP->Struct->FindPropertyByName(TEXT("prefabKey"))) : nullptr;
			FProperty* TagsP = FindFProperty<FProperty>(AActor::StaticClass(), TEXT("Tags"));
			FProperty* CompTagsP = FindFProperty<FProperty>(UActorComponent::StaticClass(), TEXT("ComponentTags"));
			UFunction* FnAddComp = AActor::StaticClass()->FindFunctionByName(TEXT("AddComponentByClass"));
			const bool bReady = PrefabP && KeyP && TagsP && CompTagsP && FnAddComp;
			UE_LOG(LogRoyalClawsBuild, Display, TEXT("[Tavern] gridActor=%d prefabInfo=%d (visible=%d) prefabKey=%d (visible=%d) tags=%d addComponent=%d mesh=%s texture=%d -> %s"),
				GridActorCls != nullptr, PrefabP != nullptr, PrefabP && PrefabP->HasAnyPropertyFlags(CPF_BlueprintVisible), KeyP != nullptr, KeyP && KeyP->HasAnyPropertyFlags(CPF_BlueprintVisible),
				TagsP && CompTagsP, FnAddComp != nullptr, TavernMesh ? *TavernMesh->GetName() : TEXT("engine cube"), TavernTex != nullptr, bReady ? TEXT("built") : TEXT("SKIPPED"));
			if (!bReady) return;
			// Reading the prefab key needs PrefabInfo and its prefabKey visible to Blueprints on the builder's stand-in. As
			// with m_pendingMailNotifs, the flags are an editor-time rule: the cooked graph reads the property by name.
			PrefabP->SetPropertyFlags(CPF_BlueprintVisible);
			KeyP->SetPropertyFlags(CPF_BlueprintVisible);
			PrefabP->Struct->SetMetaData(TEXT("BlueprintType"), TEXT("true"));
			// The models: Maine's Alehouse (rc_tavern) has its own (tavern12); the other taverns, and Maine's if its model
			// did not import, show the placeholder, or the engine cube if that failed too. Each is fitted from its imported
			// bounds (the cube: 100 cm, centred).
			struct FTvSkin { UStaticMesh* Mesh; UTexture2D* Tex; TArray<TPair<FString, UTexture2D*>> Maps; FBox Box; FString Info; bool bBaked = false; };
			auto MakeSkin = [](UStaticMesh* SkinMesh, UTexture2D* SkinTex, const TArray<TPair<FString, UTexture2D*>>& SkinMaps, const FBox& SkinBox) {
				FTvSkin Made{ SkinMesh, SkinTex, SkinMaps, SkinBox, FString() };
				if (!Made.Mesh)
				{
					Made.Mesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
					Made.Box = FBox(FVector(-50.0, -50.0, -50.0), FVector(50.0, 50.0, 50.0));
				}
				Made.Info = FString::Printf(TEXT("%s, bounds min %s max %s"), *Made.Mesh->GetName(), *Made.Box.Min.ToString(), *Made.Box.Max.ToString());
				return Made;
			};
			const FTvSkin PlaceholderSkin = MakeSkin(TavernMesh, TavernTex, TavernMaps, TavernBox);
			FTvSkin MaineSkin = TavernMeshMaine ? MakeSkin(TavernMeshMaine, TavernTexMaine, TavernMapsMaine, TavernBoxMaine) : PlaceholderSkin;
			// tavern14 (tavern17: 5 x 3, --centre 0,50, widths in convert_model.py): Maine's model is converted already turned, sized and placed for its 3 x 2 plot (convert_model.py
			// --width 150 --yaw 0 --centre 0,25) and is a component of BP_RCTavern_Maine itself (RcTavernModel, textured by
			// its construction script), so the placement preview shows it too. This pass adds nothing to Maine's Alehouse:
			// it logs it, and its every-pass step keeps RcTavernModel (tagged RcTavern) shown and the rest hidden.
			MaineSkin.bBaked = TavernMeshMaine != nullptr;
			// tavern16: Persiana's and the Admiral's taverns carry their own models the same way, so this pass only logs a
			// tavern whose model is part of its building; the placeholder is added only to one whose model did not import.
			TArray<const TCHAR*> BakedRows;
			if (TavernMeshMaine) BakedRows.Add(TEXT("rc_tavern"));
			if (TavernMeshPersiana) BakedRows.Add(TEXT("rc_tavern_persiana"));
			if (TavernMeshBirman) BakedRows.Add(TEXT("rc_tavern_birman"));
			// tavern18: the themed variants.
			if (NumTavernBps > 3 && TavernMeshV2[0]) BakedRows.Add(TEXT("rc_tavern_variant1"));
			if (NumTavernBps > 3 && TavernMeshV2[1]) BakedRows.Add(TEXT("rc_tavern_persiana_variant1"));
			if (NumTavernBps > 3 && TavernMeshV2[2]) BakedRows.Add(TEXT("rc_tavern_birman_variant1"));
			const FString MeshInfo = FString::Printf(TEXT("Maine %s; %d of 6 taverns carry their own model; others %s"), *MaineSkin.Info, BakedRows.Num(), *PlaceholderSkin.Info);

			const int32 NB = Graph->Nodes.Num();
			UK2Node_CustomEvent* PassEvt = MakeCustomEvt(TEXT("RcTavernPass"));
			auto Out = [&](UK2Node* N) -> UEdGraphPin* { return FindPinCI(N, TEXT("ReturnValue"), EGPD_Output); };
			auto Lit = [&](const FString& S) -> UEdGraphPin* {
				UK2Node_CallFunction* C = MakeCall(Graph, UKismetStringLibrary::StaticClass()->FindFunctionByName(TEXT("Concat_StrStr")));
				Schema->TrySetDefaultValue(*FindPinCI(C, TEXT("A"), EGPD_Input), S);
				return Out(C);
			};
			auto Cat = [&](UEdGraphPin* A, UEdGraphPin* B) -> UEdGraphPin* {
				UK2Node_CallFunction* C = MakeCall(Graph, UKismetStringLibrary::StaticClass()->FindFunctionByName(TEXT("Concat_StrStr")));
				Schema->TryCreateConnection(A, FindPinCI(C, TEXT("A"), EGPD_Input));
				Schema->TryCreateConnection(B, FindPinCI(C, TEXT("B"), EGPD_Input));
				return Out(C);
			};
			// A call whose first named input takes In (pure or not: an exec call is linked into Exec).
			auto Call1 = [&](UEdGraphPin*& Exec, UClass* Lib, const TCHAR* FnName, const TCHAR* Arg, UEdGraphPin* In) -> UK2Node_CallFunction* {
				UFunction* Fn = Lib->FindFunctionByName(FnName);
				if (!Fn) { UE_LOG(LogRoyalClawsBuild, Warning, TEXT("[Tavern] no function %s"), FnName); return nullptr; }
				UK2Node_CallFunction* C = MakeCall(Graph, Fn);
				UEdGraphPin* P = FindPinCI(C, Arg, EGPD_Input);
				if (!P || !In || !Schema->TryCreateConnection(In, P)) UE_LOG(LogRoyalClawsBuild, Warning, TEXT("[Tavern] could not wire %s.%s"), FnName, Arg);
				if (C->FindPin(UEdGraphSchema_K2::PN_Execute))
				{
					if (Exec) LinkExec(Exec, C);
					else UE_LOG(LogRoyalClawsBuild, Warning, TEXT("[Tavern] %s is not pure and has no exec chain here"), FnName);
				}
				return C;
			};
			UEdGraphPin* NoExec = nullptr;
			auto Conv = [&](UClass* Lib, const TCHAR* FnName, const TCHAR* Arg, UEdGraphPin* In) -> UEdGraphPin* {
				UK2Node_CallFunction* C = Call1(NoExec, Lib, FnName, Arg, In);
				return C ? Out(C) : nullptr;
			};
			auto NameS = [&](UEdGraphPin* P) { return Conv(UKismetStringLibrary::StaticClass(), TEXT("Conv_NameToString"), TEXT("InName"), P); };
			auto IntS = [&](UEdGraphPin* P) { return Conv(UKismetStringLibrary::StaticClass(), TEXT("Conv_IntToString"), TEXT("InInt"), P); };
			auto DblS = [&](UEdGraphPin* P) { return Conv(UKismetStringLibrary::StaticClass(), TEXT("Conv_DoubleToString"), TEXT("InDouble"), P); };
			auto VecS = [&](UEdGraphPin* P) { return Conv(UKismetStringLibrary::StaticClass(), TEXT("Conv_VectorToString"), TEXT("InVec"), P); };
			auto ObjName = [&](UEdGraphPin* P) { return Conv(UKismetSystemLibrary::StaticClass(), TEXT("GetObjectName"), TEXT("Object"), P); };
			auto Valid = [&](UEdGraphPin* Obj) { return Conv(UKismetSystemLibrary::StaticClass(), TEXT("IsValid"), TEXT("Object"), Obj); };
			auto ValidCls = [&](UEdGraphPin* Cls) { return Conv(UKismetSystemLibrary::StaticClass(), TEXT("IsValidClass"), TEXT("Class"), Cls); };
			auto Line = [&](std::initializer_list<TPair<const TCHAR*, UEdGraphPin*>> Parts) -> UEdGraphPin* {
				UEdGraphPin* Res = nullptr;
				for (const TPair<const TCHAR*, UEdGraphPin*>& Part : Parts)
				{
					UEdGraphPin* Piece = Part.Value ? Cat(Lit(Part.Key), Part.Value) : Lit(Part.Key);
					Res = Res ? Cat(Res, Piece) : Piece;
				}
				return Res;
			};
			auto Math2 = [&](const TCHAR* FnName, UEdGraphPin* A, UEdGraphPin* B, const TCHAR* BLit) -> UEdGraphPin* {
				UK2Node_CallFunction* C = MakeCall(Graph, UKismetMathLibrary::StaticClass()->FindFunctionByName(FnName));
				Schema->TryCreateConnection(A, FindPinCI(C, TEXT("A"), EGPD_Input));
				if (B) Schema->TryCreateConnection(B, FindPinCI(C, TEXT("B"), EGPD_Input));
				else Schema->TrySetDefaultValue(*FindPinCI(C, TEXT("B"), EGPD_Input), BLit);
				return Out(C);
			};
			auto NotB = [&](UEdGraphPin* B) { return Conv(UKismetMathLibrary::StaticClass(), TEXT("Not_PreBool"), TEXT("A"), B); };
			auto StrEq = [&](UEdGraphPin* A, UEdGraphPin* B, const TCHAR* BLit) -> UEdGraphPin* {
				UK2Node_CallFunction* C = MakeCall(Graph, UKismetStringLibrary::StaticClass()->FindFunctionByName(TEXT("EqualEqual_StrStr")));
				Schema->TryCreateConnection(A, FindPinCI(C, TEXT("A"), EGPD_Input));
				if (B) Schema->TryCreateConnection(B, FindPinCI(C, TEXT("B"), EGPD_Input));
				else Schema->TrySetDefaultValue(*FindPinCI(C, TEXT("B"), EGPD_Input), BLit);
				return Out(C);
			};
			auto SetVarPin = [&](UEdGraphPin*& Exec, const TCHAR* Var, UEdGraphPin* Val) {
				UK2Node_VariableSet* S = MakeVarSet(Var);
				if (!Val || !Schema->TryCreateConnection(Val, FindPinCI(S, Var, EGPD_Input))) UE_LOG(LogRoyalClawsBuild, Warning, TEXT("[Tavern] could not set %s"), Var);
				LinkExec(Exec, S);
			};
			auto SetVarLit = [&](UEdGraphPin*& Exec, const TCHAR* Var, const TCHAR* Val) {
				UK2Node_VariableSet* S = MakeVarSet(Var);
				Schema->TrySetDefaultValue(*FindPinCI(S, Var, EGPD_Input), Val);
				LinkExec(Exec, S);
			};
			auto IfThen = [&](UEdGraphPin*& Exec, UEdGraphPin* Cond, TFunctionRef<void(UEdGraphPin*&)> Yes, TFunctionRef<void(UEdGraphPin*&)> No) {
				UK2Node_IfThenElse* Br = MakeBranch();
				Schema->TryCreateConnection(Cond, Br->GetConditionPin());
				Exec->MakeLinkTo(Br->GetExecPin());
				UEdGraphPin* T = Br->GetThenPin();
				UEdGraphPin* E = Br->GetElsePin();
				Yes(T);
				No(E);
				UK2Node_VariableSet* M = MakeMergeSink();
				UEdGraphPin* MIn = FindPinCI(M, UEdGraphSchema_K2::PN_Execute.ToString(), EGPD_Input);
				T->MakeLinkTo(MIn);
				E->MakeLinkTo(MIn);
				Exec = FindPinCI(M, UEdGraphSchema_K2::PN_Then.ToString(), EGPD_Output);
			};
			auto NoOp = [](UEdGraphPin*&) {};
			auto CastPure = [&](UEdGraphPin* Obj, UClass* Cls) -> UEdGraphPin* {
				UK2Node_DynamicCast* C = NewObject<UK2Node_DynamicCast>(Graph);
				C->TargetType = Cls;
				Graph->AddNode(C, false, false);
				C->CreateNewGuid();
				C->PostPlacedNewNode();
				C->SetPurity(true);
				C->AllocateDefaultPins();
				Schema->TryCreateConnection(Obj, FindPinCI(C, UEdGraphSchema_K2::PN_ObjectToCast.ToString(), EGPD_Input));
				for (UEdGraphPin* P : C->Pins) { if (P && P->Direction == EGPD_Output && P->PinType.PinCategory == UEdGraphSchema_K2::PC_Object) return P; }
				check(false);
				return nullptr;
			};
			auto GetMember = [&](UEdGraphPin* Obj, FProperty* Prop, UClass* Owner) -> UEdGraphPin* {
				UK2Node_VariableGet* N = NewObject<UK2Node_VariableGet>(Graph);
				N->VariableReference.SetExternalMember(Prop->GetFName(), Owner);
				Graph->AddNode(N, false, false);
				N->CreateNewGuid();
				N->PostPlacedNewNode();
				N->AllocateDefaultPins();
				if (UEdGraphPin* Self = N->FindPin(UEdGraphSchema_K2::PN_Self, EGPD_Input)) Schema->TryCreateConnection(Obj, Self);
				return N->FindPin(Prop->GetFName(), EGPD_Output);
			};
			auto PrefabKeyOf = [&](UEdGraphPin* Actor) -> UEdGraphPin* {
				UK2Node_BreakStruct* B = NewObject<UK2Node_BreakStruct>(Graph);
				B->StructType = PrefabP->Struct;
				B->bMadeAfterOverridePinRemoval = true;
				Graph->AddNode(B, false, false);
				B->CreateNewGuid();
				B->PostPlacedNewNode();
				B->AllocateDefaultPins();
				UEdGraphPin* In = GetMember(CastPure(Actor, GridActorCls), PrefabP, GridActorCls);
				bool bWired = false;
				for (UEdGraphPin* P : B->Pins) { if (P && P->Direction == EGPD_Input) { bWired = Schema->TryCreateConnection(In, P); break; } }
				UEdGraphPin* Key = FindPinCI(B, TEXT("prefabKey"), EGPD_Output);
				if (!bWired || !Key) UE_LOG(LogRoyalClawsBuild, Warning, TEXT("[Tavern] prefab key read not wired (struct=%d key=%d)"), bWired, Key != nullptr);
				return NameS(Key);
			};
			auto HasTag = [&](UEdGraphPin* Target, UClass* Owner, const TCHAR* FnName, const TCHAR* Tag) -> UEdGraphPin* {
				UK2Node_CallFunction* C = MakeCall(Graph, Owner->FindFunctionByName(FnName));
				Schema->TryCreateConnection(Target, FindPinCI(C, UEdGraphSchema_K2::PN_Self.ToString(), EGPD_Input));
				Schema->TrySetDefaultValue(*FindPinCI(C, TEXT("Tag"), EGPD_Input), Tag);
				return Out(C);
			};
			auto AddTag = [&](UEdGraphPin*& Exec, UEdGraphPin* Target, FProperty* Prop, UClass* Owner, const TCHAR* Tag) {
				UK2Node_CallArrayFunction* Add = MakeArrayFn(TEXT("Array_Add"));
				UEdGraphPin* Arr = FindPinCI(Add, TEXT("TargetArray"), EGPD_Input);
				const bool bArr = Schema->TryCreateConnection(GetMember(Target, Prop, Owner), Arr);
				Add->PinConnectionListChanged(Arr);
				UEdGraphPin* Item = FindPinCI(Add, TEXT("NewItem"), EGPD_Input);
				if (Item) Schema->TrySetDefaultValue(*Item, Tag);
				if (!bArr || !Item) UE_LOG(LogRoyalClawsBuild, Warning, TEXT("[Tavern] tag %s not wired (array=%d item=%d)"), Tag, bArr, Item != nullptr);
				LinkExec(Exec, Add);
			};
			auto CallOn = [&](UEdGraphPin*& Exec, UClass* Owner, const TCHAR* FnName, UEdGraphPin* Target) -> UK2Node_CallFunction* {
				UFunction* Fn = Owner->FindFunctionByName(FnName);
				if (!Fn) { UE_LOG(LogRoyalClawsBuild, Warning, TEXT("[Tavern] no function %s.%s"), *Owner->GetName(), FnName); return nullptr; }
				UK2Node_CallFunction* C = MakeCall(Graph, Fn);
				if (!Schema->TryCreateConnection(Target, FindPinCI(C, UEdGraphSchema_K2::PN_Self.ToString(), EGPD_Input)))
					UE_LOG(LogRoyalClawsBuild, Warning, TEXT("[Tavern] %s target not wired"), FnName);
				if (C->FindPin(UEdGraphSchema_K2::PN_Execute))
				{
					if (Exec) LinkExec(Exec, C);
					else UE_LOG(LogRoyalClawsBuild, Warning, TEXT("[Tavern] %s is not pure and has no exec chain here"), FnName);
				}
				return C;
			};
			auto SetPin = [&](UK2Node* N, const TCHAR* PinName, const FString& Val) {
				UEdGraphPin* P = N ? FindPinCI(N, PinName, EGPD_Input) : nullptr;
				if (P) Schema->TrySetDefaultValue(*P, Val);
				else UE_LOG(LogRoyalClawsBuild, Warning, TEXT("[Tavern] no pin %s"), PinName);
			};
			auto Wire = [&](UEdGraphPin* From, UK2Node* N, const TCHAR* PinName) {
				UEdGraphPin* P = N ? FindPinCI(N, PinName, EGPD_Input) : nullptr;
				if (!P || !From || !Schema->TryCreateConnection(From, P)) UE_LOG(LogRoyalClawsBuild, Warning, TEXT("[Tavern] could not wire %s"), PinName);
			};
			auto ArrLen = [&](const TCHAR* Var) -> UEdGraphPin* {
				UK2Node_CallArrayFunction* N = MakeArrayFn(TEXT("Array_Length"));
				Schema->TryCreateConnection(MakeVarGet(Var), FindPinCI(N, TEXT("TargetArray"), EGPD_Input));
				N->PinConnectionListChanged(FindPinCI(N, TEXT("TargetArray"), EGPD_Input));
				return Out(N);
			};
			auto Load = [&](UEdGraphPin*& Exec, const TCHAR* MakeFn, const TCHAR* ConvFn, const TCHAR* ConvArg, const TCHAR* LoadFn, const TCHAR* LoadArg, const TCHAR* Path) -> UEdGraphPin* {
				UK2Node_CallFunction* MakeP = MakeCall(Graph, UKismetSystemLibrary::StaticClass()->FindFunctionByName(MakeFn));
				SetPin(MakeP, TEXT("PathString"), Path);
				UK2Node_CallFunction* ToSoft = Call1(Exec, UKismetSystemLibrary::StaticClass(), ConvFn, ConvArg, Out(MakeP));
				UK2Node_CallFunction* L = Call1(Exec, UKismetSystemLibrary::StaticClass(), LoadFn, LoadArg, ToSoft ? Out(ToSoft) : nullptr);
				return L ? Out(L) : nullptr;
			};

			UEdGraphPin* Exec = FindPinCI(PassEvt, UEdGraphSchema_K2::PN_Then.ToString(), EGPD_Output);
			UEdGraphPin* SelfPin = nullptr;
			UEdGraphPin* ApiPin = nullptr;
			EmitGetModApi(Graph, ModApiClass, Exec, SelfPin, ApiPin);
			auto TLog = [&](UEdGraphPin*& E, const TCHAR* Prefix, UEdGraphPin* Val) {
				EmitLogPin(Graph, Schema, ModApiClass, E, ApiPin, SelfPin, FString(TEXT("[RoyalClaws] Tavern ")) + Prefix, Val);
			};

			// Once per load: the eatery class and the banner shader.
			IfThen(Exec, NotB(ValidCls(MakeVarGet(TEXT("RcTvClass")))), [&](UEdGraphPin*& LExec) {
				UEdGraphPin* Cls = Load(LExec, TEXT("MakeSoftClassPath"), TEXT("Conv_SoftClassPathToSoftClassRef"), TEXT("SoftClassPath"),
					TEXT("LoadClassAsset_Blocking"), TEXT("AssetClass"), TEXT("/Game/GridActors/fancyVending.fancyVending_C"));
				UK2Node_ClassDynamicCast* CC = NewObject<UK2Node_ClassDynamicCast>(Graph);
				CC->TargetType = AActor::StaticClass();
				Graph->AddNode(CC, false, false);
				CC->CreateNewGuid();
				CC->PostPlacedNewNode();
				CC->SetPurity(true);
				CC->AllocateDefaultPins();
				if (!Cls || !Schema->TryCreateConnection(Cls, CC->GetCastSourcePin())) UE_LOG(LogRoyalClawsBuild, Warning, TEXT("[Tavern] eatery class cast not wired"));
				SetVarPin(LExec, TEXT("RcTvClass"), CC->GetCastResultPin());
				UEdGraphPin* Mat = Load(LExec, TEXT("MakeSoftObjectPath"), TEXT("Conv_SoftObjPathToSoftObjRef"), TEXT("SoftObjectPath"),
					TEXT("LoadAsset_Blocking"), TEXT("Asset"), TEXT("/Game/ThirdParty/MedievalKingdom/Materials/Master_Materials/M_BaseShader.M_BaseShader"));
				SetVarPin(LExec, TEXT("RcTvMat"), CastPure(Mat, UMaterialInterface::StaticClass()));
				TLog(LExec, TEXT("start: eatery class loaded="), Line({ { TEXT(""), Conv(UKismetStringLibrary::StaticClass(), TEXT("Conv_BoolToString"), TEXT("InBool"), ValidCls(MakeVarGet(TEXT("RcTvClass")))) },
					{ TEXT(" banner shader loaded="), Conv(UKismetStringLibrary::StaticClass(), TEXT("Conv_BoolToString"), TEXT("InBool"), Valid(MakeVarGet(TEXT("RcTvMat")))) },
					{ *FString::Printf(TEXT(" mesh %s"), *MeshInfo), static_cast<UEdGraphPin*>(nullptr) } }));
			}, NoOp);

			IfThen(Exec, ValidCls(MakeVarGet(TEXT("RcTvClass"))), [&](UEdGraphPin*& PExec) {
				UK2Node_CallFunction* All = MakeCall(Graph, UGameplayStatics::StaticClass()->FindFunctionByName(TEXT("GetAllActorsOfClass")));
				Schema->TryCreateConnection(SelfPin, FindPinCI(All, TEXT("WorldContextObject"), EGPD_Input));
				Wire(MakeVarGet(TEXT("RcTvClass")), All, TEXT("ActorClass"));
				LinkExec(PExec, All);
				SetVarPin(PExec, TEXT("RcTvAll"), FindPinCI(All, TEXT("OutActors"), EGPD_Output));
				SetVarLit(PExec, TEXT("RcTvSig"), TEXT(""));
				SetVarLit(PExec, TEXT("RcTvN"), TEXT("0"));
				SetVarLit(PExec, TEXT("RcTvHid"), TEXT("0"));
				EmitForEachVarArray(PExec, TEXT("RcTvAll"), TEXT("RcTvI"), [&](UEdGraphPin*& AExec, UEdGraphPin* Item) {
					SetVarPin(AExec, TEXT("RcTvA"), Item);
					SetVarPin(AExec, TEXT("RcTvStr"), PrefabKeyOf(MakeVarGet(TEXT("RcTvA"))));
					SetVarPin(AExec, TEXT("RcTvSig"), Cat(MakeVarGet(TEXT("RcTvSig")), Cat(MakeVarGet(TEXT("RcTvStr")), Lit(TEXT(" ")))));
					// Every Claw's tavern: rc_tavern, rc_tavern_persiana, rc_tavern_birman.
					UK2Node_CallFunction* IsTavern = MakeCall(Graph, UKismetStringLibrary::StaticClass()->FindFunctionByName(TEXT("StartsWith")));
					Schema->TryCreateConnection(MakeVarGet(TEXT("RcTvStr")), FindPinCI(IsTavern, TEXT("SourceString"), EGPD_Input));
					Schema->TrySetDefaultValue(*FindPinCI(IsTavern, TEXT("InPrefix"), EGPD_Input), TEXT("rc_tavern"));
					IfThen(AExec, Out(IsTavern), [&](UEdGraphPin*& TExec) {
						SetVarPin(TExec, TEXT("RcTvN"), Math2(TEXT("Add_IntInt"), MakeVarGet(TEXT("RcTvN")), nullptr, TEXT("1")));
						// --- First sight of this tavern: measure, log, add the tavern mesh. ---
						IfThen(TExec, NotB(HasTag(MakeVarGet(TEXT("RcTvA")), AActor::StaticClass(), TEXT("ActorHasTag"), TEXT("RcTavern"))), [&](UEdGraphPin*& SExec) {
							UEdGraphPin* A = MakeVarGet(TEXT("RcTvA"));
							UK2Node_CallFunction* Bounds = CallOn(SExec, AActor::StaticClass(), TEXT("GetActorBounds"), A);
							SetPin(Bounds, TEXT("bOnlyCollidingComponents"), TEXT("false"));
							UEdGraphPin* Origin = FindPinCI(Bounds, TEXT("Origin"), EGPD_Output);
							UEdGraphPin* Extent = FindPinCI(Bounds, TEXT("BoxExtent"), EGPD_Output);
							// Kept now: a pure bounds read after the tavern mesh is added would include it.
							SetVarPin(SExec, TEXT("RcTvO"), Origin);
							UK2Node_CallFunction* Rot = CallOn(SExec, AActor::StaticClass(), TEXT("K2_GetActorRotation"), MakeVarGet(TEXT("RcTvA")));
							UK2Node_CallFunction* BrkR = Call1(SExec, UKismetMathLibrary::StaticClass(), TEXT("BreakRotator"), TEXT("InRot"), Out(Rot));
							UEdGraphPin* Yaw = FindPinCI(BrkR, TEXT("Yaw"), EGPD_Output);
							UK2Node_CallFunction* BrkE = Call1(SExec, UKismetMathLibrary::StaticClass(), TEXT("BreakVector"), TEXT("InVec"), Extent);
							UEdGraphPin* EX = FindPinCI(BrkE, TEXT("X"), EGPD_Output);
							UEdGraphPin* EY = FindPinCI(BrkE, TEXT("Y"), EGPD_Output);
							auto AbsTrig = [&](const TCHAR* Fn) { return Conv(UKismetMathLibrary::StaticClass(), TEXT("Abs"), TEXT("A"), Conv(UKismetMathLibrary::StaticClass(), Fn, TEXT("A"), Yaw)); };
							// The footprint's half sizes in the building's own axes (it turns in quarter turns).
							SetVarPin(SExec, TEXT("RcTvLX"), Math2(TEXT("Add_DoubleDouble"), Math2(TEXT("Multiply_DoubleDouble"), AbsTrig(TEXT("DegCos")), EX, nullptr), Math2(TEXT("Multiply_DoubleDouble"), AbsTrig(TEXT("DegSin")), EY, nullptr), nullptr));
							SetVarPin(SExec, TEXT("RcTvLY"), Math2(TEXT("Add_DoubleDouble"), Math2(TEXT("Multiply_DoubleDouble"), AbsTrig(TEXT("DegSin")), EX, nullptr), Math2(TEXT("Multiply_DoubleDouble"), AbsTrig(TEXT("DegCos")), EY, nullptr), nullptr));
							UK2Node_CallFunction* Scale = CallOn(SExec, AActor::StaticClass(), TEXT("GetActorScale3D"), MakeVarGet(TEXT("RcTvA")));
							TLog(SExec, TEXT("found: "), Line({ { TEXT(""), ObjName(MakeVarGet(TEXT("RcTvA"))) },
								{ TEXT(" at "), VecS(Out(CallOn(SExec, AActor::StaticClass(), TEXT("K2_GetActorLocation"), MakeVarGet(TEXT("RcTvA"))))) },
								{ TEXT(" yaw "), DblS(Yaw) }, { TEXT(" scale "), VecS(Out(Scale)) },
								{ TEXT(" bounds centre "), VecS(Origin) }, { TEXT(" half size "), VecS(Extent) },
								{ TEXT(" footprint half size in its own axes X "), DblS(MakeVarGet(TEXT("RcTvLX"))) }, { TEXT(" Y "), DblS(MakeVarGet(TEXT("RcTvLY"))) } }));
							// Its components, for the model brief.
							UK2Node_CallFunction* Comps = CallOn(SExec, AActor::StaticClass(), TEXT("K2_GetComponentsByClass"), MakeVarGet(TEXT("RcTvA")));
							if (UEdGraphPin* CP = FindPinCI(Comps, TEXT("ComponentClass"), EGPD_Input)) CP->DefaultObject = UActorComponent::StaticClass();
							SetVarPin(SExec, TEXT("RcTvComps"), Out(Comps));
							SetVarLit(SExec, TEXT("RcTvStr"), TEXT(""));
							EmitForEachVarArray(SExec, TEXT("RcTvComps"), TEXT("RcTvJ"), [&](UEdGraphPin*& CExec, UEdGraphPin* Comp) {
								UEdGraphPin* ClsName = Conv(UKismetSystemLibrary::StaticClass(), TEXT("GetClassDisplayName"), TEXT("Class"), Conv(UGameplayStatics::StaticClass(), TEXT("GetObjectClass"), TEXT("Object"), Comp));
								SetVarPin(CExec, TEXT("RcTvStr"), Cat(MakeVarGet(TEXT("RcTvStr")), Line({ { TEXT(""), ObjName(Comp) }, { TEXT(" ("), ClsName }, { TEXT("); "), static_cast<UEdGraphPin*>(nullptr) } })));
							});
							TLog(SExec, TEXT("components: "), MakeVarGet(TEXT("RcTvStr")));

							// The tavern mesh.
							AddTag(SExec, MakeVarGet(TEXT("RcTvA")), TagsP, AActor::StaticClass(), TEXT("RcTavern"));
							auto AddTvMesh = [&](UEdGraphPin*& AmExec) {
							UK2Node_CallFunction* AddC = MakeCall(Graph, FnAddComp);
							Wire(MakeVarGet(TEXT("RcTvA")), AddC, *UEdGraphSchema_K2::PN_Self.ToString());
							if (UEdGraphPin* CP = FindPinCI(AddC, TEXT("Class"), EGPD_Input)) CP->DefaultObject = UStaticMeshComponent::StaticClass();
							SetPin(AddC, TEXT("bManualAttachment"), TEXT("false"));
							SetPin(AddC, TEXT("bDeferredFinish"), TEXT("false"));
							UK2Node_CallFunction* Ident = MakeCall(Graph, UKismetMathLibrary::StaticClass()->FindFunctionByName(TEXT("MakeTransform")));
							SetPin(Ident, TEXT("Scale"), TEXT("1.000000,1.000000,1.000000"));
							Wire(Out(Ident), AddC, TEXT("RelativeTransform"));
							LinkExec(AmExec, AddC);
							SetVarPin(AmExec, TEXT("RcTvSkin"), CastPure(Out(AddC), UStaticMeshComponent::StaticClass()));
							IfThen(AmExec, Valid(MakeVarGet(TEXT("RcTvSkin"))), [&](UEdGraphPin*& KExec) {
								auto Skin = [&]() { return MakeVarGet(TEXT("RcTvSkin")); };
								AddTag(KExec, Skin(), CompTagsP, UActorComponent::StaticClass(), TEXT("RcTavern"));
								SetPin(CallOn(KExec, USceneComponent::StaticClass(), TEXT("SetMobility"), Skin()), TEXT("NewMobility"), TEXT("Movable"));
								SetPin(CallOn(KExec, UPrimitiveComponent::StaticClass(), TEXT("SetCollisionEnabled"), Skin()), TEXT("NewType"), TEXT("NoCollision"));
								// Fit inside the footprint without stretching (the same scale on all three axes), centred on it, base on
								// the ground; then the mesh and its maps. Maine's Alehouse has its own model.
								auto EmitSkin = [&](UEdGraphPin*& SkExec, const FTvSkin& Sk) {
									const double HalfX = FMath::Max(1.0, Sk.Box.GetExtent().X), HalfY = FMath::Max(1.0, Sk.Box.GetExtent().Y);
									if (Sk.bBaked) SetVarLit(SkExec, TEXT("RcTvSX"), TEXT("1.0"));
									else SetVarPin(SkExec, TEXT("RcTvSX"), Math2(TEXT("FMin"), Math2(TEXT("Divide_DoubleDouble"), MakeVarGet(TEXT("RcTvLX")), nullptr, *FString::SanitizeFloat(HalfX)),
										Math2(TEXT("Divide_DoubleDouble"), MakeVarGet(TEXT("RcTvLY")), nullptr, *FString::SanitizeFloat(HalfY)), nullptr));
									SetVarPin(SkExec, TEXT("RcTvSY"), MakeVarGet(TEXT("RcTvSX")));
									SetVarPin(SkExec, TEXT("RcTvSZ"), MakeVarGet(TEXT("RcTvSX")));
									UK2Node_CallFunction* SetMesh = CallOn(SkExec, UStaticMeshComponent::StaticClass(), TEXT("SetStaticMesh"), Skin());
									if (UEdGraphPin* MP = SetMesh ? FindPinCI(SetMesh, TEXT("NewMesh"), EGPD_Input) : nullptr) MP->DefaultObject = Sk.Mesh;
									// Centre on the footprint (bounds centre in the building's own space), base on the ground.
									UK2Node_CallFunction* Xf = CallOn(SkExec, AActor::StaticClass(), TEXT("GetTransform"), MakeVarGet(TEXT("RcTvA")));
									UK2Node_CallFunction* Inv = MakeCall(Graph, UKismetMathLibrary::StaticClass()->FindFunctionByName(TEXT("InverseTransformLocation")));
									Wire(Out(Xf), Inv, TEXT("T"));
									Wire(MakeVarGet(TEXT("RcTvO")), Inv, TEXT("Location"));
									UK2Node_CallFunction* BrkL = Call1(SkExec, UKismetMathLibrary::StaticClass(), TEXT("BreakVector"), TEXT("InVec"), Out(Inv));
									UK2Node_CallFunction* RelLoc = MakeCall(Graph, UKismetMathLibrary::StaticClass()->FindFunctionByName(TEXT("MakeVector")));
									if (!Sk.bBaked)
									{
									Wire(Math2(TEXT("Subtract_DoubleDouble"), FindPinCI(BrkL, TEXT("X"), EGPD_Output), Math2(TEXT("Multiply_DoubleDouble"), MakeVarGet(TEXT("RcTvSX")), nullptr, *FString::SanitizeFloat(Sk.Box.GetCenter().X)), nullptr), RelLoc, TEXT("X"));
									Wire(Math2(TEXT("Subtract_DoubleDouble"), FindPinCI(BrkL, TEXT("Y"), EGPD_Output), Math2(TEXT("Multiply_DoubleDouble"), MakeVarGet(TEXT("RcTvSY")), nullptr, *FString::SanitizeFloat(Sk.Box.GetCenter().Y)), nullptr), RelLoc, TEXT("Y"));
									Wire(Math2(TEXT("Multiply_DoubleDouble"), MakeVarGet(TEXT("RcTvSZ")), nullptr, *FString::SanitizeFloat(-Sk.Box.Min.Z)), RelLoc, TEXT("Z"));
									}
									UK2Node_CallFunction* SetLoc = CallOn(SkExec, USceneComponent::StaticClass(), TEXT("K2_SetRelativeLocation"), Skin());
									Wire(Out(RelLoc), SetLoc, TEXT("NewLocation"));
									SetPin(SetLoc, TEXT("bSweep"), TEXT("false"));
									SetPin(SetLoc, TEXT("bTeleport"), TEXT("true"));
									UK2Node_CallFunction* MkS = MakeCall(Graph, UKismetMathLibrary::StaticClass()->FindFunctionByName(TEXT("MakeVector")));
									Wire(MakeVarGet(TEXT("RcTvSX")), MkS, TEXT("X"));
									Wire(MakeVarGet(TEXT("RcTvSY")), MkS, TEXT("Y"));
									Wire(MakeVarGet(TEXT("RcTvSZ")), MkS, TEXT("Z"));
									UK2Node_CallFunction* SetS = CallOn(SkExec, USceneComponent::StaticClass(), TEXT("SetRelativeScale3D"), Skin());
									Wire(Out(MkS), SetS, TEXT("NewScale3D"));
									// The lit banner shader with the tavern texture (as on the murals); without it the mesh keeps the
									// engine's default material.
									IfThen(SkExec, Valid(MakeVarGet(TEXT("RcTvMat"))), [&](UEdGraphPin*& MExec) {
										UK2Node_CallFunction* Dmi = CallOn(MExec, UPrimitiveComponent::StaticClass(), TEXT("CreateDynamicMaterialInstance"), Skin());
										SetPin(Dmi, TEXT("ElementIndex"), TEXT("0"));
										Wire(MakeVarGet(TEXT("RcTvMat")), Dmi, TEXT("SourceMaterial"));
										TArray<TPair<FString, UTexture2D*>> Textures = { { TEXT("Diffuse/Alpha"), Sk.Tex } };
										Textures.Append(Sk.Maps);
										for (const TPair<FString, UTexture2D*>& X : Textures)
										{
											if (!X.Value) continue;
											UK2Node_CallFunction* SetX = CallOn(MExec, UMaterialInstanceDynamic::StaticClass(), TEXT("SetTextureParameterValue"), Out(Dmi));
											SetPin(SetX, TEXT("ParameterName"), X.Key);
											if (UEdGraphPin* VP = FindPinCI(SetX, TEXT("Value"), EGPD_Input)) VP->DefaultObject = X.Value;
										}
									}, NoOp);
									TLog(SkExec, TEXT("skinned: "), Line({ { TEXT(""), ObjName(MakeVarGet(TEXT("RcTvA"))) }, { *FString::Printf(TEXT(" with %s"), *Sk.Mesh->GetName()), static_cast<UEdGraphPin*>(nullptr) },
										{ TEXT(" tavern mesh scale X "), DblS(MakeVarGet(TEXT("RcTvSX"))) }, { TEXT(" Y "), DblS(MakeVarGet(TEXT("RcTvSY"))) }, { TEXT(" Z "), DblS(MakeVarGet(TEXT("RcTvSZ"))) },
										{ TEXT(" at "), VecS(Out(RelLoc)) } }));
								};
								IfThen(KExec, StrEq(PrefabKeyOf(MakeVarGet(TEXT("RcTvA"))), nullptr, TEXT("rc_tavern")),
									[&](UEdGraphPin*& MaineExec) { EmitSkin(MaineExec, MaineSkin); }, [&](UEdGraphPin*& OtherExec) { EmitSkin(OtherExec, PlaceholderSkin); });
							}, [&](UEdGraphPin*& FExec) {
								TLog(FExec, TEXT("could not add the tavern mesh to "), ObjName(MakeVarGet(TEXT("RcTvA"))));
							});
							};
							if (BakedRows.Num() == 6)
							{
								TLog(SExec, TEXT("model is part of the building: "), ObjName(MakeVarGet(TEXT("RcTvA"))));
							}
							else if (BakedRows.Num() > 0)
							{
								UEdGraphPin* IsBaked = StrEq(PrefabKeyOf(MakeVarGet(TEXT("RcTvA"))), nullptr, BakedRows[0]);
								for (int32 Bi = 1; Bi < BakedRows.Num(); ++Bi)
									IsBaked = Math2(TEXT("BooleanOR"), IsBaked, StrEq(PrefabKeyOf(MakeVarGet(TEXT("RcTvA"))), nullptr, BakedRows[Bi]), nullptr);
								IfThen(SExec, IsBaked, [&](UEdGraphPin*& BkExec) {
									TLog(BkExec, TEXT("model is part of the building: "), ObjName(MakeVarGet(TEXT("RcTvA"))));
								}, AddTvMesh);
							}
							else
							{
								AddTvMesh(SExec);
							}
						}, NoOp);
						// --- Every pass: the eatery's meshes hidden, the tavern mesh shown. ---
						UK2Node_CallFunction* Meshes = CallOn(TExec, AActor::StaticClass(), TEXT("K2_GetComponentsByClass"), MakeVarGet(TEXT("RcTvA")));
						if (UEdGraphPin* CP = FindPinCI(Meshes, TEXT("ComponentClass"), EGPD_Input)) CP->DefaultObject = UStaticMeshComponent::StaticClass();
						SetVarPin(TExec, TEXT("RcTvComps"), Out(Meshes));
						EmitForEachVarArray(TExec, TEXT("RcTvComps"), TEXT("RcTvJ"), [&](UEdGraphPin*& CExec, UEdGraphPin* Comp) {
							UEdGraphPin* Mine = HasTag(Comp, UActorComponent::StaticClass(), TEXT("ComponentHasTag"), TEXT("RcTavern"));
							UK2Node_CallFunction* Vis = CallOn(NoExec, USceneComponent::StaticClass(), TEXT("IsVisible"), CastPure(Comp, USceneComponent::StaticClass()));
							UK2Node_CallFunction* Ne = MakeCall(Graph, UKismetMathLibrary::StaticClass()->FindFunctionByName(TEXT("NotEqual_BoolBool")));
							Wire(Mine, Ne, TEXT("A"));
							Wire(Out(Vis), Ne, TEXT("B"));
							// Visible and not ours, or ours and hidden: set it right.
							IfThen(CExec, Out(Ne), [&](UEdGraphPin*& VExec) {
								UK2Node_CallFunction* SetV = CallOn(VExec, USceneComponent::StaticClass(), TEXT("SetVisibility"), CastPure(Comp, USceneComponent::StaticClass()));
								Wire(Mine, SetV, TEXT("bNewVisibility"));
								SetPin(SetV, TEXT("bPropagateToChildren"), TEXT("false"));
								SetVarPin(VExec, TEXT("RcTvHid"), Math2(TEXT("Add_IntInt"), MakeVarGet(TEXT("RcTvHid")), nullptr, TEXT("1")));
							}, NoOp);
						});
					}, NoOp);
				});
				IfThen(PExec, StrEq(MakeVarGet(TEXT("RcTvSig")), MakeVarGet(TEXT("RcTvLast")), nullptr), NoOp, [&](UEdGraphPin*& CExec) {
					TLog(CExec, TEXT("pass: eateries="), Line({ { TEXT(""), IntS(ArrLen(TEXT("RcTvAll"))) }, { TEXT(" taverns="), IntS(MakeVarGet(TEXT("RcTvN"))) },
						{ TEXT(" meshes switched this pass="), IntS(MakeVarGet(TEXT("RcTvHid"))) }, { TEXT(" prefab keys: "), MakeVarGet(TEXT("RcTvSig")) } }));
					SetVarPin(CExec, TEXT("RcTvLast"), MakeVarGet(TEXT("RcTvSig")));
				});
			}, NoOp);

			for (int32 i = NB; i < Graph->Nodes.Num(); ++i) TavernNodes.Add(Graph->Nodes[i]);
			UE_LOG(LogRoyalClawsBuild, Display, TEXT("[Tavern] placeholder tavern wired %d nodes (mesh %s)"), TavernNodes.Num(), *MeshInfo);
		}();

		// --- 1.7 Claw ships (shipprobe1, shipprobe2, ships3): each Claw's own tax ship in place of the vanilla one ---
		// 1.7: on the base game's tax collector's visit (bCollectorVisit) no Claw ship is wanted, so his ships keep, or
		// get back within a second, their own hull and sails (RestoreShipLivery puts back their materials), and every
		// Claw model is hidden within 0.05 s; a Claw's next visit, a mode change or a reload brings the Claw ship back.
		// RcShipPass (every second after a load): while the displayed Claw is Persiana (DisplayedHouse 0), every harbour
		// tax ship (ABoat named *TaxBarge*) and every sea-map tax ship (ANauticalShip named *TaxCollector*, not an escort)
		// shows the clipper. The first time, a StaticMeshComponent with SM_RCShip_Persiana is attached to the vanilla hull
		// component (Boat2 in the harbour; at sea the ship's mesh with two material slots, hull and sail) and fitted in the
		// hull's own space from its local bounds: the same length along the hull's longer axis, centred on it, keel on its
		// keel; in the harbour the clipper's main deck goes to the top of the gangplank Boat4 instead, if that is within a
		// tenth of the length of the keel fit. It gets dynamic instances of the game's building shader (M_BaseShader) with
		// the clipper's maps on both slots, as the taverns do (our own lit materials render grey on the Mac). Every pass the
		// vanilla hull and sails (Boat2 and Boat3; at sea the two-slot mesh) are hidden and the clipper shown; when another
		// Claw is displayed, a ship that has the clipper gets its vanilla parts back and the clipper hidden. The gangplanks
		// (Boat4, Boat5) and the escorts are never touched. Logs each ship's static meshes once ("[RoyalClaws] Ship
		// vanilla (harbour|ocean)") and the fit once ("[RoyalClaws] Ship model: Persiana clipper applied (harbour|ocean)"). 1.7: those
		// lines are gone; RcShipVis writes one "[RoyalClaws] Ship visibility:" line per change, and a failed fit still logs.
		// Built inside a lambda, which compiles as its own function, so Main stays under the compiler's size limit (C4883).
		[&]()
		{
			UFunction* FnAddComp = AActor::StaticClass()->FindFunctionByName(TEXT("AddComponentByClass"));
			UFunction* FnSetRot = USceneComponent::StaticClass()->FindFunctionByName(TEXT("K2_SetWorldRotation"));
			UFunction* FnAttach = USceneComponent::StaticClass()->FindFunctionByName(TEXT("K2_AttachToComponent"));
			UFunction* FnBounds = UKismetSystemLibrary::StaticClass()->FindFunctionByName(TEXT("GetComponentBounds"));
			FProperty* TagsP = FindFProperty<FProperty>(AActor::StaticClass(), TEXT("Tags"));
			FProperty* CompTagsP = FindFProperty<FProperty>(UActorComponent::StaticClass(), TEXT("ComponentTags"));
			FProperty* HidGameP = FindFProperty<FProperty>(USceneComponent::StaticClass(), TEXT("bHiddenInGame"));
			UFunction* FnSetHid = USceneComponent::StaticClass()->FindFunctionByName(TEXT("SetHiddenInGame"));
			UFunction* FnParent = USceneComponent::StaticClass()->FindFunctionByName(TEXT("GetAttachParent"));
			const bool bReady = (ShipMeshPersiana || ShipMeshBirman || ShipMeshMaine) && BoatClass && NauticalShipClass && FnAddComp && FnSetRot && FnAttach && FnBounds && TagsP && CompTagsP && HidGameP && FnSetHid && FnParent;
			UE_LOG(LogRoyalClawsBuild, Display, TEXT("[Ship] mesh=%d boat=%d nautical=%d addComponent=%d setWorldRotation=%d attach=%d bounds=%d tags=%d hiddenInGame=%d setHidden=%d attachParent=%d -> %s"),
				(ShipMeshPersiana != nullptr) + (ShipMeshBirman != nullptr) + (ShipMeshMaine != nullptr), BoatClass != nullptr, NauticalShipClass != nullptr, FnAddComp != nullptr, FnSetRot != nullptr, FnAttach != nullptr,
				FnBounds != nullptr, TagsP && CompTagsP, HidGameP != nullptr, FnSetHid != nullptr, FnParent != nullptr, bReady ? TEXT("built") : TEXT("SKIPPED"));
			if (!bReady) return;
			const int32 NB = Graph->Nodes.Num();
			UK2Node_CustomEvent* PassEvt = MakeCustomEvt(TEXT("RcShipPass"));
			auto Out = [&](UK2Node* N) -> UEdGraphPin* { return FindPinCI(N, TEXT("ReturnValue"), EGPD_Output); };
			auto Lit = [&](const FString& S) -> UEdGraphPin* {
				UK2Node_CallFunction* C = MakeCall(Graph, UKismetStringLibrary::StaticClass()->FindFunctionByName(TEXT("Concat_StrStr")));
				Schema->TrySetDefaultValue(*FindPinCI(C, TEXT("A"), EGPD_Input), S);
				return Out(C);
			};
			auto Cat = [&](UEdGraphPin* A, UEdGraphPin* B) -> UEdGraphPin* {
				UK2Node_CallFunction* C = MakeCall(Graph, UKismetStringLibrary::StaticClass()->FindFunctionByName(TEXT("Concat_StrStr")));
				Schema->TryCreateConnection(A, FindPinCI(C, TEXT("A"), EGPD_Input));
				Schema->TryCreateConnection(B, FindPinCI(C, TEXT("B"), EGPD_Input));
				return Out(C);
			};
			// A call whose first named input takes In (pure or not: an exec call is linked into Exec).
			auto Call1 = [&](UEdGraphPin*& Exec, UClass* Lib, const TCHAR* FnName, const TCHAR* Arg, UEdGraphPin* In) -> UK2Node_CallFunction* {
				UFunction* Fn = Lib->FindFunctionByName(FnName);
				if (!Fn) { UE_LOG(LogRoyalClawsBuild, Warning, TEXT("[Ship] no function %s"), FnName); return nullptr; }
				UK2Node_CallFunction* C = MakeCall(Graph, Fn);
				UEdGraphPin* P = FindPinCI(C, Arg, EGPD_Input);
				if (!P || !In || !Schema->TryCreateConnection(In, P)) UE_LOG(LogRoyalClawsBuild, Warning, TEXT("[Ship] could not wire %s.%s"), FnName, Arg);
				if (C->FindPin(UEdGraphSchema_K2::PN_Execute))
				{
					if (Exec) LinkExec(Exec, C);
					else UE_LOG(LogRoyalClawsBuild, Warning, TEXT("[Ship] %s is not pure and has no exec chain here"), FnName);
				}
				return C;
			};
			UEdGraphPin* NoExec = nullptr;
			auto Conv = [&](UClass* Lib, const TCHAR* FnName, const TCHAR* Arg, UEdGraphPin* In) -> UEdGraphPin* {
				UK2Node_CallFunction* C = Call1(NoExec, Lib, FnName, Arg, In);
				return C ? Out(C) : nullptr;
			};
			auto NameS = [&](UEdGraphPin* P) { return Conv(UKismetStringLibrary::StaticClass(), TEXT("Conv_NameToString"), TEXT("InName"), P); };
			auto IntS = [&](UEdGraphPin* P) { return Conv(UKismetStringLibrary::StaticClass(), TEXT("Conv_IntToString"), TEXT("InInt"), P); };
			auto DblS = [&](UEdGraphPin* P) { return Conv(UKismetStringLibrary::StaticClass(), TEXT("Conv_DoubleToString"), TEXT("InDouble"), P); };
			auto VecS = [&](UEdGraphPin* P) { return Conv(UKismetStringLibrary::StaticClass(), TEXT("Conv_VectorToString"), TEXT("InVec"), P); };
			auto ObjName = [&](UEdGraphPin* P) { return Conv(UKismetSystemLibrary::StaticClass(), TEXT("GetObjectName"), TEXT("Object"), P); };
			auto Valid = [&](UEdGraphPin* Obj) { return Conv(UKismetSystemLibrary::StaticClass(), TEXT("IsValid"), TEXT("Object"), Obj); };
			auto ValidCls = [&](UEdGraphPin* Cls) { return Conv(UKismetSystemLibrary::StaticClass(), TEXT("IsValidClass"), TEXT("Class"), Cls); };
			auto Line = [&](std::initializer_list<TPair<const TCHAR*, UEdGraphPin*>> Parts) -> UEdGraphPin* {
				UEdGraphPin* Res = nullptr;
				for (const TPair<const TCHAR*, UEdGraphPin*>& Part : Parts)
				{
					UEdGraphPin* Piece = Part.Value ? Cat(Lit(Part.Key), Part.Value) : Lit(Part.Key);
					Res = Res ? Cat(Res, Piece) : Piece;
				}
				return Res;
			};
			auto Math2 = [&](const TCHAR* FnName, UEdGraphPin* A, UEdGraphPin* B, const TCHAR* BLit) -> UEdGraphPin* {
				UK2Node_CallFunction* C = MakeCall(Graph, UKismetMathLibrary::StaticClass()->FindFunctionByName(FnName));
				Schema->TryCreateConnection(A, FindPinCI(C, TEXT("A"), EGPD_Input));
				if (B) Schema->TryCreateConnection(B, FindPinCI(C, TEXT("B"), EGPD_Input));
				else Schema->TrySetDefaultValue(*FindPinCI(C, TEXT("B"), EGPD_Input), BLit);
				return Out(C);
			};
			auto NotB = [&](UEdGraphPin* B) { return Conv(UKismetMathLibrary::StaticClass(), TEXT("Not_PreBool"), TEXT("A"), B); };
			auto StrEq = [&](UEdGraphPin* A, UEdGraphPin* B, const TCHAR* BLit) -> UEdGraphPin* {
				UK2Node_CallFunction* C = MakeCall(Graph, UKismetStringLibrary::StaticClass()->FindFunctionByName(TEXT("EqualEqual_StrStr")));
				Schema->TryCreateConnection(A, FindPinCI(C, TEXT("A"), EGPD_Input));
				if (B) Schema->TryCreateConnection(B, FindPinCI(C, TEXT("B"), EGPD_Input));
				else Schema->TrySetDefaultValue(*FindPinCI(C, TEXT("B"), EGPD_Input), BLit);
				return Out(C);
			};
			auto SetVarPin = [&](UEdGraphPin*& Exec, const TCHAR* Var, UEdGraphPin* Val) {
				UK2Node_VariableSet* S = MakeVarSet(Var);
				if (!Val || !Schema->TryCreateConnection(Val, FindPinCI(S, Var, EGPD_Input))) UE_LOG(LogRoyalClawsBuild, Warning, TEXT("[Ship] could not set %s"), Var);
				LinkExec(Exec, S);
			};
			auto SetVarLit = [&](UEdGraphPin*& Exec, const TCHAR* Var, const TCHAR* Val) {
				UK2Node_VariableSet* S = MakeVarSet(Var);
				Schema->TrySetDefaultValue(*FindPinCI(S, Var, EGPD_Input), Val);
				LinkExec(Exec, S);
			};
			auto IfThen = [&](UEdGraphPin*& Exec, UEdGraphPin* Cond, TFunctionRef<void(UEdGraphPin*&)> Yes, TFunctionRef<void(UEdGraphPin*&)> No) {
				UK2Node_IfThenElse* Br = MakeBranch();
				Schema->TryCreateConnection(Cond, Br->GetConditionPin());
				Exec->MakeLinkTo(Br->GetExecPin());
				UEdGraphPin* T = Br->GetThenPin();
				UEdGraphPin* E = Br->GetElsePin();
				Yes(T);
				No(E);
				UK2Node_VariableSet* M = MakeMergeSink();
				UEdGraphPin* MIn = FindPinCI(M, UEdGraphSchema_K2::PN_Execute.ToString(), EGPD_Input);
				T->MakeLinkTo(MIn);
				E->MakeLinkTo(MIn);
				Exec = FindPinCI(M, UEdGraphSchema_K2::PN_Then.ToString(), EGPD_Output);
			};
			auto NoOp = [](UEdGraphPin*&) {};
			auto CastPure = [&](UEdGraphPin* Obj, UClass* Cls) -> UEdGraphPin* {
				UK2Node_DynamicCast* C = NewObject<UK2Node_DynamicCast>(Graph);
				C->TargetType = Cls;
				Graph->AddNode(C, false, false);
				C->CreateNewGuid();
				C->PostPlacedNewNode();
				C->SetPurity(true);
				C->AllocateDefaultPins();
				Schema->TryCreateConnection(Obj, FindPinCI(C, UEdGraphSchema_K2::PN_ObjectToCast.ToString(), EGPD_Input));
				for (UEdGraphPin* P : C->Pins) { if (P && P->Direction == EGPD_Output && P->PinType.PinCategory == UEdGraphSchema_K2::PC_Object) return P; }
				check(false);
				return nullptr;
			};
			auto GetMember = [&](UEdGraphPin* Obj, FProperty* Prop, UClass* Owner) -> UEdGraphPin* {
				UK2Node_VariableGet* N = NewObject<UK2Node_VariableGet>(Graph);
				N->VariableReference.SetExternalMember(Prop->GetFName(), Owner);
				Graph->AddNode(N, false, false);
				N->CreateNewGuid();
				N->PostPlacedNewNode();
				N->AllocateDefaultPins();
				if (UEdGraphPin* Self = N->FindPin(UEdGraphSchema_K2::PN_Self, EGPD_Input)) Schema->TryCreateConnection(Obj, Self);
				return N->FindPin(Prop->GetFName(), EGPD_Output);
			};
			auto HasTag = [&](UEdGraphPin* Target, UClass* Owner, const TCHAR* FnName, const TCHAR* Tag) -> UEdGraphPin* {
				UK2Node_CallFunction* C = MakeCall(Graph, Owner->FindFunctionByName(FnName));
				Schema->TryCreateConnection(Target, FindPinCI(C, UEdGraphSchema_K2::PN_Self.ToString(), EGPD_Input));
				Schema->TrySetDefaultValue(*FindPinCI(C, TEXT("Tag"), EGPD_Input), Tag);
				return Out(C);
			};
			auto AddTag = [&](UEdGraphPin*& Exec, UEdGraphPin* Target, FProperty* Prop, UClass* Owner, const TCHAR* Tag) {
				UK2Node_CallArrayFunction* Add = MakeArrayFn(TEXT("Array_Add"));
				UEdGraphPin* Arr = FindPinCI(Add, TEXT("TargetArray"), EGPD_Input);
				const bool bArr = Schema->TryCreateConnection(GetMember(Target, Prop, Owner), Arr);
				Add->PinConnectionListChanged(Arr);
				UEdGraphPin* Item = FindPinCI(Add, TEXT("NewItem"), EGPD_Input);
				if (Item) Schema->TrySetDefaultValue(*Item, Tag);
				if (!bArr || !Item) UE_LOG(LogRoyalClawsBuild, Warning, TEXT("[Ship] tag %s not wired (array=%d item=%d)"), Tag, bArr, Item != nullptr);
				LinkExec(Exec, Add);
			};
			auto CallOn = [&](UEdGraphPin*& Exec, UClass* Owner, const TCHAR* FnName, UEdGraphPin* Target) -> UK2Node_CallFunction* {
				UFunction* Fn = Owner->FindFunctionByName(FnName);
				if (!Fn) { UE_LOG(LogRoyalClawsBuild, Warning, TEXT("[Ship] no function %s.%s"), *Owner->GetName(), FnName); return nullptr; }
				UK2Node_CallFunction* C = MakeCall(Graph, Fn);
				if (!Schema->TryCreateConnection(Target, FindPinCI(C, UEdGraphSchema_K2::PN_Self.ToString(), EGPD_Input)))
					UE_LOG(LogRoyalClawsBuild, Warning, TEXT("[Ship] %s target not wired"), FnName);
				if (C->FindPin(UEdGraphSchema_K2::PN_Execute))
				{
					if (Exec) LinkExec(Exec, C);
					else UE_LOG(LogRoyalClawsBuild, Warning, TEXT("[Ship] %s is not pure and has no exec chain here"), FnName);
				}
				return C;
			};
			auto SetPin = [&](UK2Node* N, const TCHAR* PinName, const FString& Val) {
				UEdGraphPin* P = N ? FindPinCI(N, PinName, EGPD_Input) : nullptr;
				if (P) Schema->TrySetDefaultValue(*P, Val);
				else UE_LOG(LogRoyalClawsBuild, Warning, TEXT("[Ship] no pin %s"), PinName);
			};
			auto Wire = [&](UEdGraphPin* From, UK2Node* N, const TCHAR* PinName) {
				UEdGraphPin* P = N ? FindPinCI(N, PinName, EGPD_Input) : nullptr;
				if (!P || !From || !Schema->TryCreateConnection(From, P)) UE_LOG(LogRoyalClawsBuild, Warning, TEXT("[Ship] could not wire %s"), PinName);
			};
			auto ArrLen = [&](const TCHAR* Var) -> UEdGraphPin* {
				UK2Node_CallArrayFunction* N = MakeArrayFn(TEXT("Array_Length"));
				Schema->TryCreateConnection(MakeVarGet(Var), FindPinCI(N, TEXT("TargetArray"), EGPD_Input));
				N->PinConnectionListChanged(FindPinCI(N, TEXT("TargetArray"), EGPD_Input));
				return Out(N);
			};
			auto Load = [&](UEdGraphPin*& Exec, const TCHAR* MakeFn, const TCHAR* ConvFn, const TCHAR* ConvArg, const TCHAR* LoadFn, const TCHAR* LoadArg, const TCHAR* Path) -> UEdGraphPin* {
				UK2Node_CallFunction* MakeP = MakeCall(Graph, UKismetSystemLibrary::StaticClass()->FindFunctionByName(MakeFn));
				SetPin(MakeP, TEXT("PathString"), Path);
				UK2Node_CallFunction* ToSoft = Call1(Exec, UKismetSystemLibrary::StaticClass(), ConvFn, ConvArg, Out(MakeP));
				UK2Node_CallFunction* L = Call1(Exec, UKismetSystemLibrary::StaticClass(), LoadFn, LoadArg, ToSoft ? Out(ToSoft) : nullptr);
				return L ? Out(L) : nullptr;
			};

			auto ClearVar = [&](UEdGraphPin*& E, const TCHAR* Var) { LinkExec(E, MakeVarSet(Var)); };
			auto Contains = [&](UEdGraphPin* In, const TCHAR* Sub) -> UEdGraphPin* {
				UK2Node_CallFunction* C = MakeCall(Graph, UKismetStringLibrary::StaticClass()->FindFunctionByName(TEXT("Contains")));
				Wire(In, C, TEXT("SearchIn"));
				SetPin(C, TEXT("Substring"), Sub);
				return Out(C);
			};
			auto Brk = [&](UEdGraphPin* Vec, const TCHAR* Axis) -> UEdGraphPin* {
				UK2Node_CallFunction* B = Call1(NoExec, UKismetMathLibrary::StaticClass(), TEXT("BreakVector"), TEXT("InVec"), Vec);
				return B ? FindPinCI(B, Axis, EGPD_Output) : nullptr;
			};
			auto SelectD = [&](UEdGraphPin* A, const TCHAR* ALit, UEdGraphPin* B, const TCHAR* BLit, UEdGraphPin* PickA) -> UEdGraphPin* {
				UK2Node_CallFunction* C = MakeCall(Graph, UKismetMathLibrary::StaticClass()->FindFunctionByName(TEXT("SelectFloat")));
				if (A) Wire(A, C, TEXT("A")); else SetPin(C, TEXT("A"), ALit);
				if (B) Wire(B, C, TEXT("B")); else SetPin(C, TEXT("B"), BLit);
				Wire(PickA, C, TEXT("bPickA"));
				return Out(C);
			};
			auto Var = [&](const TCHAR* V) { return MakeVarGet(V); };
			// ships3: one model per Claw, indexed as DisplayedHouse (0 Persiana, 1 Birman, 2 Maine). A Claw whose model did
			// not import keeps the vanilla ship.
			UStaticMesh* const ShipMeshes[3] = { ShipMeshPersiana, ShipMeshBirman, ShipMeshMaine };
			UTexture2D* const ShipTexs[3] = { ShipTexPersiana, ShipTexBirman, ShipTexMaine };
			const TArray<TPair<FString, UTexture2D*>>* const ShipMapsAll[3] = { &ShipMapsPersiana, &ShipMapsBirman, &ShipMapsMaine };
			const FBox ShipBoxes[3] = { ShipBoxPersiana, ShipBoxBirman, ShipBoxMaine };
			const double ShipDecks[3] = { ShipDeckZPersiana, ShipDeckZBirman, ShipDeckZMaine };
			const TCHAR* const ShipWho[3] = { TEXT("Persiana clipper"), TEXT("Birman two-decker"), TEXT("Maine merchantman") };
			FString ClipInfo;
			for (int32 H = 0; H < 3; ++H)
				ClipInfo += FString::Printf(TEXT("%s%s %s bounds min %s max %s, deck z %.1f"), H ? TEXT("; ") : TEXT(""), ShipWho[H], ShipMeshes[H] ? TEXT("imported") : TEXT("MISSING"),
					*ShipBoxes[H].Min.ToString(), *ShipBoxes[H].Max.ToString(), ShipDecks[H]);

			UEdGraphPin* Exec = FindPinCI(PassEvt, UEdGraphSchema_K2::PN_Then.ToString(), EGPD_Output);
			UEdGraphPin* SelfPin = nullptr;
			UEdGraphPin* ApiPin = nullptr;
			EmitGetModApi(Graph, ModApiClass, Exec, SelfPin, ApiPin);
			auto SLog = [&](UEdGraphPin*& E, const FString& Prefix, UEdGraphPin* Val) {
				EmitLogPin(Graph, Schema, ModApiClass, E, ApiPin, SelfPin, FString(TEXT("[RoyalClaws] ")) + Prefix, Val);
			};

			// Once per load: the game's building shader.
			IfThen(Exec, NotB(Valid(Var(TEXT("RcShMat")))), [&](UEdGraphPin*& LExec) {
				UEdGraphPin* Mat = Load(LExec, TEXT("MakeSoftObjectPath"), TEXT("Conv_SoftObjPathToSoftObjRef"), TEXT("SoftObjectPath"),
					TEXT("LoadAsset_Blocking"), TEXT("Asset"), TEXT("/Game/ThirdParty/MedievalKingdom/Materials/Master_Materials/M_BaseShader.M_BaseShader"));
				SetVarPin(LExec, TEXT("RcShMat"), CastPure(Mat, UMaterialInterface::StaticClass()));
			}, NoOp);
			// ships3: a Claw with a ship model is displayed.
			{
				UEdGraphPin* WantAny = nullptr;
				for (int32 H = 0; H < 3; ++H)
				{
					if (!ShipMeshes[H]) continue;
					UEdGraphPin* Is = Math2(TEXT("EqualEqual_IntInt"), Var(TEXT("DisplayedHouse")), nullptr, *FString::FromInt(H));
					WantAny = WantAny ? Math2(TEXT("BooleanOR"), WantAny, Is, nullptr) : Is;
				}
				// 1.7: never on the base game's tax collector's visit (bCollectorVisit; DisplayedHouse stays at Baron Maine
				// then): his ship stays the game's own, in harbour and at sea, and a Claw's model on it is hidden.
				SetVarPin(Exec, TEXT("bRcShWant"), Math2(TEXT("BooleanAND"), WantAny, NotB(Var(TEXT("bCollectorVisit"))), nullptr));
			}

			auto EmitKind = [&](UEdGraphPin*& KExec, UClass* Cls, bool bHarbour) {
				const FString Where = bHarbour ? TEXT("harbour") : TEXT("ocean");
				UK2Node_CallFunction* All = MakeCall(Graph, UGameplayStatics::StaticClass()->FindFunctionByName(TEXT("GetAllActorsOfClass")));
				Schema->TryCreateConnection(SelfPin, FindPinCI(All, TEXT("WorldContextObject"), EGPD_Input));
				FindPinCI(All, TEXT("ActorClass"), EGPD_Input)->DefaultObject = Cls;
				LinkExec(KExec, All);
				SetVarPin(KExec, TEXT("RcShAll"), FindPinCI(All, TEXT("OutActors"), EGPD_Output));
				EmitForEachVarArray(KExec, TEXT("RcShAll"), TEXT("RcShI"), [&](UEdGraphPin*& AExec, UEdGraphPin* Item) {
					SetVarPin(AExec, TEXT("RcShA"), Item);
					auto A = [&]() { return Var(TEXT("RcShA")); };
					UEdGraphPin* IsTax = bHarbour ? Contains(ObjName(A()), TEXT("TaxBarge"))
						: Math2(TEXT("BooleanAND"), Contains(ObjName(A()), TEXT("TaxCollector")), NotB(Contains(ObjName(A()), TEXT("Escort"))), nullptr);
					IfThen(AExec, IsTax, [&](UEdGraphPin*& TExec) {
						UK2Node_CallFunction* Comps = CallOn(TExec, AActor::StaticClass(), TEXT("K2_GetComponentsByClass"), A());
						if (UEdGraphPin* CP = FindPinCI(Comps, TEXT("ComponentClass"), EGPD_Input)) CP->DefaultObject = UStaticMeshComponent::StaticClass();
						SetVarPin(TExec, TEXT("RcShComps"), Out(Comps));

						// ships3: for each Claw with a model, while that Claw is displayed and this ship has no model of theirs yet:
						// find the hull, fit the Claw's ship to it (the first was Persiana's clipper, shipprobe1). The ship also
						// gets RcShBuilt, so its vanilla parts come back when a Claw without a model is displayed.
						for (int32 H = 0; H < 3; ++H)
						{
						if (!ShipMeshes[H]) continue;
						const FString BuiltTag = FString::Printf(TEXT("RcShBuilt%d"), H);
						const FString SkinTag = FString::Printf(TEXT("RcShipH%d"), H);
						const double ClipLen = FMath::Max(1.0, ShipBoxes[H].GetSize().X);
						const double ClipMinZ = ShipBoxes[H].Min.Z;
						IfThen(TExec, Math2(TEXT("BooleanAND"), Math2(TEXT("BooleanAND"), Math2(TEXT("EqualEqual_IntInt"), Var(TEXT("DisplayedHouse")), nullptr, *FString::FromInt(H)),
							NotB(Var(TEXT("bCollectorVisit"))), nullptr),
							NotB(HasTag(A(), AActor::StaticClass(), TEXT("ActorHasTag"), *BuiltTag)), nullptr), [&](UEdGraphPin*& BExec) {
							AddTag(BExec, A(), TagsP, AActor::StaticClass(), *BuiltTag);
							AddTag(BExec, A(), TagsP, AActor::StaticClass(), TEXT("RcShBuilt"));
							ClearVar(BExec, TEXT("RcShHull"));
							ClearVar(BExec, TEXT("RcShGang"));
							EmitForEachVarArray(BExec, TEXT("RcShComps"), TEXT("RcShJ"), [&](UEdGraphPin*& CExec, UEdGraphPin* Comp) {
								UEdGraphPin* Smc = CastPure(Comp, UStaticMeshComponent::StaticClass());
								if (bHarbour)
								{
									IfThen(CExec, Contains(ObjName(Comp), TEXT("Boat2")), [&](UEdGraphPin*& E) { SetVarPin(E, TEXT("RcShHull"), Smc); }, NoOp);
									IfThen(CExec, Contains(ObjName(Comp), TEXT("Boat4")), [&](UEdGraphPin*& E) { SetVarPin(E, TEXT("RcShGang"), Smc); }, NoOp);
								}
								else
								{
									UK2Node_CallFunction* NMat = CallOn(NoExec, UPrimitiveComponent::StaticClass(), TEXT("GetNumMaterials"), CastPure(Comp, UPrimitiveComponent::StaticClass()));
									IfThen(CExec, Math2(TEXT("BooleanAND"), NotB(Valid(Var(TEXT("RcShHull")))), Math2(TEXT("GreaterEqual_IntInt"), Out(NMat), nullptr, TEXT("2")), nullptr),
										[&](UEdGraphPin*& E) { SetVarPin(E, TEXT("RcShHull"), Smc); }, NoOp);
								}
							});
							IfThen(BExec, Valid(Var(TEXT("RcShHull"))), [&](UEdGraphPin*& HExec) {
								// Fit in the hull component's own space (the clipper is attached to it). The engine has no Blueprint
								// call for a component's local bounds here, so the hull is turned square to the world for an instant
								// (same frame, never drawn), its world box read and taken into its own space, and it is turned back.
								UK2Node_CallFunction* GetRot = CallOn(NoExec, USceneComponent::StaticClass(), TEXT("K2_GetComponentRotation"), Var(TEXT("RcShHull")));
								SetVarPin(HExec, TEXT("RcShRot"), Out(GetRot));
								UK2Node_CallFunction* Square = CallOn(HExec, USceneComponent::StaticClass(), TEXT("K2_SetWorldRotation"), Var(TEXT("RcShHull")));
								SetPin(Square, TEXT("NewRotation"), TEXT("0, 0, 0"));
								SetPin(Square, TEXT("bSweep"), TEXT("false"));
								SetPin(Square, TEXT("bTeleport"), TEXT("true"));
								{
									UK2Node_CallFunction* HB = Call1(HExec, UKismetSystemLibrary::StaticClass(), TEXT("GetComponentBounds"), TEXT("Component"), Var(TEXT("RcShHull")));
									UEdGraphPin* HO = HB ? FindPinCI(HB, TEXT("Origin"), EGPD_Output) : nullptr;
									UEdGraphPin* HE = HB ? FindPinCI(HB, TEXT("BoxExtent"), EGPD_Output) : nullptr;
									for (int32 Side = 0; Side < 2; ++Side)
									{
										UK2Node_CallFunction* Corner = MakeCall(Graph, UKismetMathLibrary::StaticClass()->FindFunctionByName(Side == 0 ? TEXT("Subtract_VectorVector") : TEXT("Add_VectorVector")));
										Wire(HO, Corner, TEXT("A"));
										Wire(HE, Corner, TEXT("B"));
										UK2Node_CallFunction* HullXf0 = CallOn(NoExec, USceneComponent::StaticClass(), TEXT("K2_GetComponentToWorld"), Var(TEXT("RcShHull")));
										UK2Node_CallFunction* InvC = MakeCall(Graph, UKismetMathLibrary::StaticClass()->FindFunctionByName(TEXT("InverseTransformLocation")));
										Wire(Out(HullXf0), InvC, TEXT("T"));
										Wire(Out(Corner), InvC, TEXT("Location"));
										SetVarPin(HExec, Side == 0 ? TEXT("RcShMin") : TEXT("RcShMax"), Out(InvC));
									}
								}
								UK2Node_CallFunction* Unsquare = CallOn(HExec, USceneComponent::StaticClass(), TEXT("K2_SetWorldRotation"), Var(TEXT("RcShHull")));
								Wire(Var(TEXT("RcShRot")), Unsquare, TEXT("NewRotation"));
								SetPin(Unsquare, TEXT("bSweep"), TEXT("false"));
								SetPin(Unsquare, TEXT("bTeleport"), TEXT("true"));
								UEdGraphPin* Lx = Math2(TEXT("Subtract_DoubleDouble"), Brk(Var(TEXT("RcShMax")), TEXT("X")), Brk(Var(TEXT("RcShMin")), TEXT("X")), nullptr);
								UEdGraphPin* Ly = Math2(TEXT("Subtract_DoubleDouble"), Brk(Var(TEXT("RcShMax")), TEXT("Y")), Brk(Var(TEXT("RcShMin")), TEXT("Y")), nullptr);
								UEdGraphPin* AlongX = Math2(TEXT("GreaterEqual_DoubleDouble"), Lx, Ly, nullptr);
								SetVarPin(HExec, TEXT("RcShL"), SelectD(Lx, nullptr, Ly, nullptr, AlongX));
								// The clipper's bow is on +X; a hull longer in Y gets the clipper turned a quarter.
								SetVarPin(HExec, TEXT("RcShYaw"), SelectD(nullptr, TEXT("0.0"), nullptr, TEXT("90.0"), Math2(TEXT("GreaterEqual_DoubleDouble"), Lx, Ly, nullptr)));
								SetVarPin(HExec, TEXT("RcShS"), Math2(TEXT("Divide_DoubleDouble"), Var(TEXT("RcShL")), nullptr, *FString::SanitizeFloat(ClipLen)));
								// Keel on the hull's keel.
								SetVarPin(HExec, TEXT("RcShZk"), Math2(TEXT("Subtract_DoubleDouble"), Brk(Var(TEXT("RcShMin")), TEXT("Z")),
									Math2(TEXT("Multiply_DoubleDouble"), Var(TEXT("RcShS")), nullptr, *FString::SanitizeFloat(ClipMinZ)), nullptr));
								SetVarPin(HExec, TEXT("RcShZg"), Var(TEXT("RcShZk")));
								SetVarPin(HExec, TEXT("RcShZ"), Var(TEXT("RcShZk")));
								if (bHarbour)
								{
									// Main deck at the top of the gangplank (Boat4), in the hull's space, within a tenth of the length of the keel fit.
									IfThen(HExec, Valid(Var(TEXT("RcShGang"))), [&](UEdGraphPin*& GExec) {
										UK2Node_CallFunction* GB = Call1(GExec, UKismetSystemLibrary::StaticClass(), TEXT("GetComponentBounds"), TEXT("Component"), Var(TEXT("RcShGang")));
										UEdGraphPin* GO = GB ? FindPinCI(GB, TEXT("Origin"), EGPD_Output) : nullptr;
										UEdGraphPin* GE = GB ? FindPinCI(GB, TEXT("BoxExtent"), EGPD_Output) : nullptr;
										UK2Node_CallFunction* Top = MakeCall(Graph, UKismetMathLibrary::StaticClass()->FindFunctionByName(TEXT("MakeVector")));
										Wire(Brk(GO, TEXT("X")), Top, TEXT("X"));
										Wire(Brk(GO, TEXT("Y")), Top, TEXT("Y"));
										Wire(Math2(TEXT("Add_DoubleDouble"), Brk(GO, TEXT("Z")), Brk(GE, TEXT("Z")), nullptr), Top, TEXT("Z"));
										UK2Node_CallFunction* HullXf = CallOn(NoExec, USceneComponent::StaticClass(), TEXT("K2_GetComponentToWorld"), Var(TEXT("RcShHull")));
										UK2Node_CallFunction* Inv = MakeCall(Graph, UKismetMathLibrary::StaticClass()->FindFunctionByName(TEXT("InverseTransformLocation")));
										Wire(Out(HullXf), Inv, TEXT("T"));
										Wire(Out(Top), Inv, TEXT("Location"));
										SetVarPin(GExec, TEXT("RcShGTop"), Out(Inv));
										SetVarPin(GExec, TEXT("RcShZg"), Math2(TEXT("Subtract_DoubleDouble"), Brk(Var(TEXT("RcShGTop")), TEXT("Z")),
											Math2(TEXT("Multiply_DoubleDouble"), Var(TEXT("RcShS")), nullptr, *FString::SanitizeFloat(ShipDecks[H])), nullptr));
										UK2Node_CallFunction* Cl = MakeCall(Graph, UKismetMathLibrary::StaticClass()->FindFunctionByName(TEXT("FClamp")));
										Wire(Var(TEXT("RcShZg")), Cl, TEXT("Value"));
										UEdGraphPin* Tol = Math2(TEXT("Multiply_DoubleDouble"), Var(TEXT("RcShL")), nullptr, TEXT("0.1"));
										Wire(Math2(TEXT("Subtract_DoubleDouble"), Var(TEXT("RcShZk")), Tol, nullptr), Cl, TEXT("Min"));
										Wire(Math2(TEXT("Add_DoubleDouble"), Var(TEXT("RcShZk")), Math2(TEXT("Multiply_DoubleDouble"), Var(TEXT("RcShL")), nullptr, TEXT("0.1")), nullptr), Cl, TEXT("Max"));
										SetVarPin(GExec, TEXT("RcShZ"), Out(Cl));
									}, NoOp);
								}
								// The clipper: a new static mesh component, attached to the hull, fitted, textured.
								UK2Node_CallFunction* AddC = MakeCall(Graph, FnAddComp);
								Wire(A(), AddC, *UEdGraphSchema_K2::PN_Self.ToString());
								if (UEdGraphPin* CP = FindPinCI(AddC, TEXT("Class"), EGPD_Input)) CP->DefaultObject = UStaticMeshComponent::StaticClass();
								SetPin(AddC, TEXT("bManualAttachment"), TEXT("true"));
								SetPin(AddC, TEXT("bDeferredFinish"), TEXT("false"));
								UK2Node_CallFunction* Ident = MakeCall(Graph, UKismetMathLibrary::StaticClass()->FindFunctionByName(TEXT("MakeTransform")));
								SetPin(Ident, TEXT("Scale"), TEXT("1.000000,1.000000,1.000000"));
								Wire(Out(Ident), AddC, TEXT("RelativeTransform"));
								LinkExec(HExec, AddC);
								SetVarPin(HExec, TEXT("RcShSkin"), CastPure(Out(AddC), UStaticMeshComponent::StaticClass()));
								IfThen(HExec, Valid(Var(TEXT("RcShSkin"))), [&](UEdGraphPin*& KExec2) {
									auto Skin = [&]() { return Var(TEXT("RcShSkin")); };
									AddTag(KExec2, Skin(), CompTagsP, UActorComponent::StaticClass(), TEXT("RcShip"));
									AddTag(KExec2, Skin(), CompTagsP, UActorComponent::StaticClass(), *SkinTag);
									// Starts hidden; RcShipVis shows it within 0.05 s if its hull is shown (shipprobe2).
									{
										UK2Node_CallFunction* Hide0 = CallOn(KExec2, USceneComponent::StaticClass(), TEXT("SetVisibility"), Skin());
										SetPin(Hide0, TEXT("bNewVisibility"), TEXT("false"));
										SetPin(Hide0, TEXT("bPropagateToChildren"), TEXT("false"));
										UK2Node_CallArrayFunction* AddSkin = MakeArrayFn(TEXT("Array_Add"));
										UEdGraphPin* SkArr = FindPinCI(AddSkin, TEXT("TargetArray"), EGPD_Input);
										const bool bSkArr = Schema->TryCreateConnection(Var(TEXT("RcShSkins")), SkArr);
										AddSkin->PinConnectionListChanged(SkArr);
										UEdGraphPin* SkItem = FindPinCI(AddSkin, TEXT("NewItem"), EGPD_Input);
										if (!bSkArr || !SkItem || !Schema->TryCreateConnection(Skin(), SkItem)) UE_LOG(LogRoyalClawsBuild, Warning, TEXT("[Ship] RcShSkins add not wired"));
										LinkExec(KExec2, AddSkin);
									}
									SetPin(CallOn(KExec2, USceneComponent::StaticClass(), TEXT("SetMobility"), Skin()), TEXT("NewMobility"), TEXT("Movable"));
									SetPin(CallOn(KExec2, UPrimitiveComponent::StaticClass(), TEXT("SetCollisionEnabled"), Skin()), TEXT("NewType"), TEXT("NoCollision"));
									UK2Node_CallFunction* SetMesh = CallOn(KExec2, UStaticMeshComponent::StaticClass(), TEXT("SetStaticMesh"), Skin());
									if (UEdGraphPin* MP = SetMesh ? FindPinCI(SetMesh, TEXT("NewMesh"), EGPD_Input) : nullptr) MP->DefaultObject = ShipMeshes[H];
									UK2Node_CallFunction* Att = CallOn(KExec2, USceneComponent::StaticClass(), TEXT("K2_AttachToComponent"), Skin());
									Wire(Var(TEXT("RcShHull")), Att, TEXT("Parent"));
									SetPin(Att, TEXT("LocationRule"), TEXT("KeepRelative"));
									SetPin(Att, TEXT("RotationRule"), TEXT("KeepRelative"));
									SetPin(Att, TEXT("ScaleRule"), TEXT("KeepRelative"));
									SetPin(Att, TEXT("bWeldSimulatedBodies"), TEXT("false"));
									UK2Node_CallFunction* Loc = MakeCall(Graph, UKismetMathLibrary::StaticClass()->FindFunctionByName(TEXT("MakeVector")));
									Wire(Math2(TEXT("Multiply_DoubleDouble"), Math2(TEXT("Add_DoubleDouble"), Brk(Var(TEXT("RcShMin")), TEXT("X")), Brk(Var(TEXT("RcShMax")), TEXT("X")), nullptr), nullptr, TEXT("0.5")), Loc, TEXT("X"));
									Wire(Math2(TEXT("Multiply_DoubleDouble"), Math2(TEXT("Add_DoubleDouble"), Brk(Var(TEXT("RcShMin")), TEXT("Y")), Brk(Var(TEXT("RcShMax")), TEXT("Y")), nullptr), nullptr, TEXT("0.5")), Loc, TEXT("Y"));
									Wire(Var(TEXT("RcShZ")), Loc, TEXT("Z"));
									UK2Node_CallFunction* SetLoc = CallOn(KExec2, USceneComponent::StaticClass(), TEXT("K2_SetRelativeLocation"), Skin());
									Wire(Out(Loc), SetLoc, TEXT("NewLocation"));
									SetPin(SetLoc, TEXT("bSweep"), TEXT("false"));
									SetPin(SetLoc, TEXT("bTeleport"), TEXT("true"));
									UK2Node_CallFunction* MkR = MakeCall(Graph, UKismetMathLibrary::StaticClass()->FindFunctionByName(TEXT("MakeRotator")));
									Wire(Var(TEXT("RcShYaw")), MkR, TEXT("Yaw"));
									UK2Node_CallFunction* SetRot = CallOn(KExec2, USceneComponent::StaticClass(), TEXT("K2_SetRelativeRotation"), Skin());
									Wire(Out(MkR), SetRot, TEXT("NewRotation"));
									SetPin(SetRot, TEXT("bSweep"), TEXT("false"));
									SetPin(SetRot, TEXT("bTeleport"), TEXT("true"));
									UK2Node_CallFunction* MkS = MakeCall(Graph, UKismetMathLibrary::StaticClass()->FindFunctionByName(TEXT("MakeVector")));
									Wire(Var(TEXT("RcShS")), MkS, TEXT("X"));
									Wire(Var(TEXT("RcShS")), MkS, TEXT("Y"));
									Wire(Var(TEXT("RcShS")), MkS, TEXT("Z"));
									UK2Node_CallFunction* SetS = CallOn(KExec2, USceneComponent::StaticClass(), TEXT("SetRelativeScale3D"), Skin());
									Wire(Out(MkS), SetS, TEXT("NewScale3D"));
									// Hull (slot 0) and sails (slot 1): the borrowed building shader with the clipper's maps.
									IfThen(KExec2, Valid(Var(TEXT("RcShMat"))), [&](UEdGraphPin*& MExec) {
										for (int32 Slot = 0; Slot < 2; ++Slot)
										{
											UK2Node_CallFunction* Dmi = CallOn(MExec, UPrimitiveComponent::StaticClass(), TEXT("CreateDynamicMaterialInstance"), Skin());
											SetPin(Dmi, TEXT("ElementIndex"), FString::FromInt(Slot));
											Wire(Var(TEXT("RcShMat")), Dmi, TEXT("SourceMaterial"));
											TArray<TPair<FString, UTexture2D*>> Textures = { { TEXT("Diffuse/Alpha"), ShipTexs[H] } };
											Textures.Append(*ShipMapsAll[H]);
											for (const TPair<FString, UTexture2D*>& X : Textures)
											{
												if (!X.Value) continue;
												UK2Node_CallFunction* SetX = CallOn(MExec, UMaterialInstanceDynamic::StaticClass(), TEXT("SetTextureParameterValue"), Out(Dmi));
												SetPin(SetX, TEXT("ParameterName"), X.Key);
												if (UEdGraphPin* VP = FindPinCI(SetX, TEXT("Value"), EGPD_Input)) VP->DefaultObject = X.Value;
											}
										}
									}, NoOp);
								}, [&](UEdGraphPin*& FExec) {
									SLog(FExec, FString::Printf(TEXT("Ship model: could not add the %s (%s) to "), ShipWho[H], *Where), ObjName(A()));
								});
							}, [&](UEdGraphPin*& NExec) {
								SLog(NExec, FString::Printf(TEXT("Ship model: no hull component found (%s) on "), *Where), ObjName(A()));
							});
						}, NoOp);
					}

						// Every pass, on a ship that carries the clipper or should: the vanilla hull and sails hidden (their own
						// visibility flag) while Persiana is displayed, shown otherwise. The game hides and shows ships between the
						// colony and the sea map with the hidden-in-game flag, which is left to it; the clipper itself is shown and
						// hidden by RcShipVis, from its hull's hidden-in-game flag (shipprobe2).
						IfThen(TExec, Math2(TEXT("BooleanOR"), Var(TEXT("bRcShWant")), HasTag(A(), AActor::StaticClass(), TEXT("ActorHasTag"), TEXT("RcShBuilt")), nullptr), [&](UEdGraphPin*& VExec) {
							EmitForEachVarArray(VExec, TEXT("RcShComps"), TEXT("RcShJ"), [&](UEdGraphPin*& CExec, UEdGraphPin* Comp) {
								UEdGraphPin* Mine = HasTag(Comp, UActorComponent::StaticClass(), TEXT("ComponentHasTag"), TEXT("RcShip"));
								UEdGraphPin* Part = nullptr;
								if (bHarbour)
									Part = Math2(TEXT("BooleanOR"), Contains(ObjName(Comp), TEXT("Boat2")), Contains(ObjName(Comp), TEXT("Boat3")), nullptr);
								else
								{
									UK2Node_CallFunction* NMat = CallOn(NoExec, UPrimitiveComponent::StaticClass(), TEXT("GetNumMaterials"), CastPure(Comp, UPrimitiveComponent::StaticClass()));
									Part = Math2(TEXT("GreaterEqual_IntInt"), Out(NMat), nullptr, TEXT("2"));
								}
								IfThen(CExec, Math2(TEXT("BooleanAND"), NotB(Mine), Part, nullptr), [&](UEdGraphPin*& PExec) {
									UEdGraphPin* Want = NotB(Var(TEXT("bRcShWant")));
									// IsVisible is false while the game has the part hidden in game, so only a part the game shows and
									// we want hidden, or the reverse with the game showing it, is changed.
									UK2Node_CallFunction* Vis = CallOn(NoExec, USceneComponent::StaticClass(), TEXT("IsVisible"), CastPure(Comp, USceneComponent::StaticClass()));
									UEdGraphPin* GameHid = GetMember(CastPure(Comp, USceneComponent::StaticClass()), HidGameP, USceneComponent::StaticClass());
									IfThen(PExec, Math2(TEXT("BooleanAND"), NotB(GameHid), Math2(TEXT("NotEqual_BoolBool"), Out(Vis), Want, nullptr), nullptr), [&](UEdGraphPin*& SvExec) {
										UK2Node_CallFunction* SetV = CallOn(SvExec, USceneComponent::StaticClass(), TEXT("SetVisibility"), CastPure(Comp, USceneComponent::StaticClass()));
										Wire(NotB(Var(TEXT("bRcShWant"))), SetV, TEXT("bNewVisibility"));
										SetPin(SetV, TEXT("bPropagateToChildren"), TEXT("false"));
									}, NoOp);
								}, NoOp);
							});
						}, NoOp);
					}, NoOp);
				});
			};
			EmitKind(Exec, BoatClass, true);
			EmitKind(Exec, NauticalShipClass, false);

			// RcShipVis (every 0.05 s, shipprobe2): each clipper is shown only while Persiana is displayed and the game shows
			// its hull. The game hides a ship it does not draw in the current view (the sea-map tax ship in the colony view,
			// the harbour ship on the sea map) with the hidden-in-game flag, passed down to what is attached to the hull;
			// shipprobe1 forced only the clipper's own visibility flag, so a clipper made while its ship was hidden showed
			// at sea-map size over the colony until the next zoom. Both of the clipper's flags are set here from the hull's
			// hidden-in-game flag; 1.7: each pass that changes any logs one line, with every ship named.
			{
				UK2Node_CustomEvent* VisEvt = MakeCustomEvt(TEXT("RcShipVis"));
				UEdGraphPin* VExec = FindPinCI(VisEvt, UEdGraphSchema_K2::PN_Then.ToString(), EGPD_Output);
				UEdGraphPin* VSelf = nullptr;
				UEdGraphPin* VApi = nullptr;
				EmitGetModApi(Graph, ModApiClass, VExec, VSelf, VApi);
				SetVarLit(VExec, TEXT("RcShVisOnN"), TEXT("0"));
				SetVarLit(VExec, TEXT("RcShVisOffN"), TEXT("0"));
				SetVarLit(VExec, TEXT("RcShVisOnWho"), TEXT("none"));
				SetVarLit(VExec, TEXT("RcShVisOffWho"), TEXT("none"));
				EmitForEachVarArray(VExec, TEXT("RcShSkins"), TEXT("RcShK"), [&](UEdGraphPin*& SkExec, UEdGraphPin* Sk) {
					IfThen(SkExec, Valid(Sk), [&](UEdGraphPin*& OkExec) {
						UK2Node_CallFunction* Par = CallOn(NoExec, USceneComponent::StaticClass(), TEXT("GetAttachParent"), Sk);
						UEdGraphPin* ParHid = GetMember(Out(Par), HidGameP, USceneComponent::StaticClass());
						// ships3: shown only while its own Claw (component tag RcShipH<n>) is the displayed one; 1.7: never on the
						// base game's tax collector's visit.
						UEdGraphPin* Mine = nullptr;
						for (int32 H = 0; H < 3; ++H)
						{
							if (!ShipMeshes[H]) continue;
							UEdGraphPin* M = Math2(TEXT("BooleanAND"), HasTag(Sk, UActorComponent::StaticClass(), TEXT("ComponentHasTag"), *FString::Printf(TEXT("RcShipH%d"), H)),
								Math2(TEXT("EqualEqual_IntInt"), Var(TEXT("DisplayedHouse")), nullptr, *FString::FromInt(H)), nullptr);
							Mine = Mine ? Math2(TEXT("BooleanOR"), Mine, M, nullptr) : M;
						}
						Mine = Math2(TEXT("BooleanAND"), Mine, NotB(Var(TEXT("bCollectorVisit"))), nullptr);
						SetVarPin(OkExec, TEXT("bRcShV"), Math2(TEXT("BooleanAND"), Mine, Math2(TEXT("BooleanAND"), Valid(Out(Par)), NotB(ParHid), nullptr), nullptr));
						UK2Node_CallFunction* SkVis = CallOn(NoExec, USceneComponent::StaticClass(), TEXT("IsVisible"), Sk);
						IfThen(OkExec, Math2(TEXT("NotEqual_BoolBool"), Out(SkVis), Var(TEXT("bRcShV")), nullptr), [&](UEdGraphPin*& ChExec) {
							UK2Node_CallFunction* SetH = CallOn(ChExec, USceneComponent::StaticClass(), TEXT("SetHiddenInGame"), Sk);
							Wire(NotB(Var(TEXT("bRcShV"))), SetH, TEXT("NewHidden"));
							SetPin(SetH, TEXT("bPropagateToChildren"), TEXT("false"));
							UK2Node_CallFunction* SetV = CallOn(ChExec, USceneComponent::StaticClass(), TEXT("SetVisibility"), Sk);
							Wire(Var(TEXT("bRcShV")), SetV, TEXT("bNewVisibility"));
							SetPin(SetV, TEXT("bPropagateToChildren"), TEXT("false"));
							// Counted, with the ship's own name (its Claw's tag RcShipH<n>), for the one line after the pass.
							IfThen(ChExec, Var(TEXT("bRcShV")), [&](UEdGraphPin*& OnExec) {
								SetVarPin(OnExec, TEXT("RcShVisOnN"), Math2(TEXT("Add_IntInt"), Var(TEXT("RcShVisOnN")), nullptr, TEXT("1")));
								for (int32 H = 0; H < 3; ++H)
									if (ShipMeshes[H])
										IfThen(OnExec, HasTag(Sk, UActorComponent::StaticClass(), TEXT("ComponentHasTag"), *FString::Printf(TEXT("RcShipH%d"), H)),
											[&](UEdGraphPin*& WExec) { SetVarLit(WExec, TEXT("RcShVisOnWho"), ShipWho[H]); }, NoOp);
							}, [&](UEdGraphPin*& OffExec) {
								SetVarPin(OffExec, TEXT("RcShVisOffN"), Math2(TEXT("Add_IntInt"), Var(TEXT("RcShVisOffN")), nullptr, TEXT("1")));
								for (int32 H = 0; H < 3; ++H)
									if (ShipMeshes[H])
										IfThen(OffExec, HasTag(Sk, UActorComponent::StaticClass(), TEXT("ComponentHasTag"), *FString::Printf(TEXT("RcShipH%d"), H)),
											[&](UEdGraphPin*& WExec) { SetVarLit(WExec, TEXT("RcShVisOffWho"), ShipWho[H]); }, NoOp);
							});
						}, NoOp);
					}, NoOp);
				});
				// 1.7: one line per change, naming each Claw's ship (it said "clipper" for all three, one line per ship).
				IfThen(VExec, Math2(TEXT("Greater_IntInt"), Math2(TEXT("Add_IntInt"), Var(TEXT("RcShVisOnN")), Var(TEXT("RcShVisOffN")), nullptr), nullptr, TEXT("0")), [&](UEdGraphPin*& LExec) {
					auto BoolS = [&](UEdGraphPin* B) { return Conv(UKismetStringLibrary::StaticClass(), TEXT("Conv_BoolToString"), TEXT("InBool"), B); };
					EmitLogPin(Graph, Schema, ModApiClass, LExec, VApi, VSelf, TEXT("[RoyalClaws] Ship visibility: "), Line({
						{ TEXT("shown "), IntS(Var(TEXT("RcShVisOnN"))) }, { TEXT(" ("), Var(TEXT("RcShVisOnWho")) },
						{ TEXT("), hidden "), IntS(Var(TEXT("RcShVisOffN"))) }, { TEXT(" ("), Var(TEXT("RcShVisOffWho")) },
						{ TEXT("); displayed Claw "), IntS(Var(TEXT("DisplayedHouse"))) },
						{ TEXT(", base game collector "), BoolS(Var(TEXT("bCollectorVisit"))) } }));
				}, NoOp);
			}

			for (int32 i = NB; i < Graph->Nodes.Num(); ++i) ShipNodes.Add(Graph->Nodes[i]);
			UE_LOG(LogRoyalClawsBuild, Display, TEXT("[Ship] Claw ship pass wired %d nodes (%s)"), ShipNodes.Num(), *ClipInfo);
		}();

		// --- The Claws' favour (tavern11) ---
		// Aden 18 Dec: each Claw's drink pleases one kind of Whisker more. RcFavourPass (every 30 s after a load) walks
		// every whisker (GetAllActorsOfClass Prototype_Agent). A whisker's active modifiers (UAgentDetails::GetAgentModifiers,
		// minor and hidden ones included) show which Claw drinks they have had lately: each has its own modifier
		// mod.drink.<drink>, wine's hidden and all zeros. One who has a drink's modifier and is of that Claw's kind
		// (FavourKinds: guild name, or a word in the education's name) gets the Claw's favour thought
		// thought.rc.tavernfavour.<drink> (UModAPI::AddThoughtToWhisker, no stacking: a whisker who has it keeps the one).
		// A line "[RoyalClaws] Tavern favour:" gives the whisker count and how many of each kind had their drink, whenever
		// that changes. Keep FavourKinds in step with the comment in scripts/generate_mod_data.py.
		// Built inside a lambda, which compiles as its own function, so Main stays under the compiler's size limit (C4883).
		[&]()
		{
			UClass* AgentClass = nullptr;
			for (TObjectIterator<UClass> It; It; ++It) { if (It->GetName() == TEXT("Prototype_Agent")) { AgentClass = *It; break; } }
			UClass* DetailsCls = FindObject<UClass>(nullptr, TEXT("/Script/ProjectArco.AgentDetails"));
			UFunction* FnMods = DetailsCls ? DetailsCls->FindFunctionByName(TEXT("GetAgentModifiers")) : nullptr;
			UScriptStruct* CharStruct = nullptr;
			UScriptStruct* PairStruct = nullptr;
			for (TObjectIterator<UScriptStruct> It; It; ++It)
			{
				if (It->GetName() == TEXT("AgentCharacteristics")) CharStruct = *It;
				else if (It->GetName() == TEXT("ModifierPair")) PairStruct = *It;
			}
			UEnum* EduEnum = nullptr;
			for (TObjectIterator<UEnum> It; It; ++It) { if (It->GetName() == TEXT("EAgentEducation")) { EduEnum = *It; break; } }
			FProperty* CharProp = AgentClass ? FindFProperty<FProperty>(AgentClass, TEXT("m_characteristics")) : nullptr;
			UFunction* FnEnumName = UKismetNodeHelperLibrary::StaticClass()->FindFunctionByName(TEXT("GetEnumeratorUserFriendlyName"));
			UFunction* FnThought = nullptr;
			for (TFieldIterator<UFunction> It(ModApiClass); It; ++It) { if (It->GetName() == TEXT("AddThoughtToWhisker")) { FnThought = *It; break; } }
			// PairStruct also decides whether the RcFvModArr variable was added (see the variables above).
			const bool bReady = AgentClass && FnMods && CharStruct && PairStruct && EduEnum && CharProp && FnEnumName && FnThought;
			UE_LOG(LogRoyalClawsBuild, Display, TEXT("[Tavern] favour: agent=%d modifiers=%d characteristics=%d pair=%d eduEnum=%d thought=%d -> %s"), AgentClass != nullptr, FnMods != nullptr,
				CharProp != nullptr, PairStruct != nullptr, EduEnum != nullptr, FnThought != nullptr, bReady ? TEXT("built") : TEXT("SKIPPED"));
			if (!bReady) return;
			CharStruct->SetMetaData(TEXT("BlueprintType"), TEXT("true"));
			PairStruct->SetMetaData(TEXT("BlueprintType"), TEXT("true"));

			struct FFavourKind { const TCHAR* Drink; const TCHAR* Counter; const TCHAR* Guild; const TCHAR* EduWords[2]; };
			// Apprentice and Craftsmaster (EAgentEducation Master = Apprentice + 2) both name "Apprentice" or "Master";
			// Educated (and SchoolEducated) name "Educated"; Officer is Sailor + 32.
			const FFavourKind FavourKinds[3] = {
				{ TEXT("rc_mainerbeer"), TEXT("RcFvBeer"), TEXT("guild_miners"), { TEXT("Apprentice"), TEXT("Master") } },
				{ TEXT("rc_persianawine"), TEXT("RcFvWine"), TEXT("guild_farmers"), { TEXT("Educated"), nullptr } },
				{ TEXT("rc_admiraltygin"), TEXT("RcFvGin"), TEXT("guild_explorers"), { TEXT("Sailor"), TEXT("Officer") } },
			};

			const int32 NB = Graph->Nodes.Num();
			auto Out = [&](UK2Node* N) -> UEdGraphPin* { return FindPinCI(N, TEXT("ReturnValue"), EGPD_Output); };
			auto Lit = [&](const FString& S) -> UEdGraphPin* {
				UK2Node_CallFunction* C = MakeCall(Graph, UKismetStringLibrary::StaticClass()->FindFunctionByName(TEXT("Concat_StrStr")));
				Schema->TrySetDefaultValue(*FindPinCI(C, TEXT("A"), EGPD_Input), S);
				return Out(C);
			};
			auto Cat = [&](UEdGraphPin* A, UEdGraphPin* B) -> UEdGraphPin* {
				UK2Node_CallFunction* C = MakeCall(Graph, UKismetStringLibrary::StaticClass()->FindFunctionByName(TEXT("Concat_StrStr")));
				Schema->TryCreateConnection(A, FindPinCI(C, TEXT("A"), EGPD_Input));
				Schema->TryCreateConnection(B, FindPinCI(C, TEXT("B"), EGPD_Input));
				return Out(C);
			};
			auto Conv = [&](UClass* Lib, const TCHAR* FnName, const TCHAR* Arg, UEdGraphPin* In) -> UEdGraphPin* {
				UK2Node_CallFunction* C = MakeCall(Graph, Lib->FindFunctionByName(FnName));
				if (!In || !Schema->TryCreateConnection(In, FindPinCI(C, Arg, EGPD_Input))) UE_LOG(LogRoyalClawsBuild, Warning, TEXT("[Tavern] favour: could not wire %s.%s"), FnName, Arg);
				return Out(C);
			};
			auto NameS = [&](UEdGraphPin* P) { return Conv(UKismetStringLibrary::StaticClass(), TEXT("Conv_NameToString"), TEXT("InName"), P); };
			auto IntS = [&](UEdGraphPin* P) { return Conv(UKismetStringLibrary::StaticClass(), TEXT("Conv_IntToString"), TEXT("InInt"), P); };
			auto Valid = [&](UEdGraphPin* Obj) { return Conv(UKismetSystemLibrary::StaticClass(), TEXT("IsValid"), TEXT("Object"), Obj); };
			auto BoolOp = [&](const TCHAR* FnName, UEdGraphPin* A, UEdGraphPin* B) -> UEdGraphPin* {
				UK2Node_CallFunction* C = MakeCall(Graph, UKismetMathLibrary::StaticClass()->FindFunctionByName(FnName));
				Schema->TryCreateConnection(A, FindPinCI(C, TEXT("A"), EGPD_Input));
				Schema->TryCreateConnection(B, FindPinCI(C, TEXT("B"), EGPD_Input));
				return Out(C);
			};
			auto Has = [&](UEdGraphPin* In, const FString& Sub) -> UEdGraphPin* {
				UK2Node_CallFunction* C = MakeCall(Graph, UKismetStringLibrary::StaticClass()->FindFunctionByName(TEXT("Contains")));
				Schema->TryCreateConnection(In, FindPinCI(C, TEXT("SearchIn"), EGPD_Input));
				Schema->TrySetDefaultValue(*FindPinCI(C, TEXT("Substring"), EGPD_Input), Sub);
				return Out(C);
			};
			auto StrEqI = [&](UEdGraphPin* A, const TCHAR* BLit) -> UEdGraphPin* {
				UK2Node_CallFunction* C = MakeCall(Graph, UKismetStringLibrary::StaticClass()->FindFunctionByName(TEXT("EqualEqual_StriStri")));
				Schema->TryCreateConnection(A, FindPinCI(C, TEXT("A"), EGPD_Input));
				Schema->TrySetDefaultValue(*FindPinCI(C, TEXT("B"), EGPD_Input), BLit);
				return Out(C);
			};
			auto AddInt = [&](UEdGraphPin* A) -> UEdGraphPin* {
				UK2Node_CallFunction* C = MakeCall(Graph, UKismetMathLibrary::StaticClass()->FindFunctionByName(TEXT("Add_IntInt")));
				Schema->TryCreateConnection(A, FindPinCI(C, TEXT("A"), EGPD_Input));
				Schema->TrySetDefaultValue(*FindPinCI(C, TEXT("B"), EGPD_Input), TEXT("1"));
				return Out(C);
			};
			auto SetVarPin = [&](UEdGraphPin*& Exec, const TCHAR* Var, UEdGraphPin* Val) {
				UK2Node_VariableSet* S = MakeVarSet(Var);
				if (!Val || !Schema->TryCreateConnection(Val, FindPinCI(S, Var, EGPD_Input))) UE_LOG(LogRoyalClawsBuild, Warning, TEXT("[Tavern] favour: could not set %s"), Var);
				LinkExec(Exec, S);
			};
			auto SetVarLit = [&](UEdGraphPin*& Exec, const TCHAR* Var, const TCHAR* Val) {
				UK2Node_VariableSet* S = MakeVarSet(Var);
				Schema->TrySetDefaultValue(*FindPinCI(S, Var, EGPD_Input), Val);
				LinkExec(Exec, S);
			};
			auto IfThen = [&](UEdGraphPin*& Exec, UEdGraphPin* Cond, TFunctionRef<void(UEdGraphPin*&)> Yes) {
				UK2Node_IfThenElse* Br = MakeBranch();
				Schema->TryCreateConnection(Cond, Br->GetConditionPin());
				Exec->MakeLinkTo(Br->GetExecPin());
				UEdGraphPin* T = Br->GetThenPin();
				UEdGraphPin* E = Br->GetElsePin();
				Yes(T);
				UK2Node_VariableSet* M = MakeMergeSink();
				UEdGraphPin* MIn = FindPinCI(M, UEdGraphSchema_K2::PN_Execute.ToString(), EGPD_Input);
				T->MakeLinkTo(MIn);
				E->MakeLinkTo(MIn);
				Exec = FindPinCI(M, UEdGraphSchema_K2::PN_Then.ToString(), EGPD_Output);
			};
			auto CastPure = [&](UEdGraphPin* Obj, UClass* Cls) -> UEdGraphPin* {
				UK2Node_DynamicCast* C = NewObject<UK2Node_DynamicCast>(Graph);
				C->TargetType = Cls;
				Graph->AddNode(C, false, false);
				C->CreateNewGuid();
				C->PostPlacedNewNode();
				C->SetPurity(true);
				C->AllocateDefaultPins();
				Schema->TryCreateConnection(Obj, FindPinCI(C, UEdGraphSchema_K2::PN_ObjectToCast.ToString(), EGPD_Input));
				for (UEdGraphPin* P : C->Pins) { if (P && P->Direction == EGPD_Output && P->PinType.PinCategory == UEdGraphSchema_K2::PC_Object) return P; }
				check(false);
				return nullptr;
			};
			auto BreakOf = [&](UScriptStruct* St, UEdGraphPin* In) -> UK2Node_BreakStruct* {
				UK2Node_BreakStruct* B = NewObject<UK2Node_BreakStruct>(Graph);
				B->StructType = St;
				B->bMadeAfterOverridePinRemoval = true;
				Graph->AddNode(B, false, false);
				B->CreateNewGuid();
				B->PostPlacedNewNode();
				B->AllocateDefaultPins();
				bool bWired = false;
				for (UEdGraphPin* P : B->Pins) { if (P && P->Direction == EGPD_Input) { bWired = Schema->TryCreateConnection(In, P); break; } }
				if (!bWired) UE_LOG(LogRoyalClawsBuild, Warning, TEXT("[Tavern] favour: could not break %s"), *St->GetName());
				return B;
			};
			auto F = [&](UK2Node* N, const TCHAR* Name) -> UEdGraphPin* {
				UEdGraphPin* P = FindPinCI(N, Name, EGPD_Output);
				if (!P) UE_LOG(LogRoyalClawsBuild, Warning, TEXT("[Tavern] favour: no field %s"), Name);
				return P;
			};
			auto GetMember = [&](UEdGraphPin* Obj, FProperty* Prop, UClass* Owner) -> UEdGraphPin* {
				UK2Node_VariableGet* N = NewObject<UK2Node_VariableGet>(Graph);
				N->VariableReference.SetExternalMember(Prop->GetFName(), Owner);
				Graph->AddNode(N, false, false);
				N->CreateNewGuid();
				N->PostPlacedNewNode();
				N->AllocateDefaultPins();
				if (UEdGraphPin* Self = N->FindPin(UEdGraphSchema_K2::PN_Self, EGPD_Input)) Schema->TryCreateConnection(Obj, Self);
				return N->FindPin(Prop->GetFName(), EGPD_Output);
			};

			UK2Node_CustomEvent* PassEvt = MakeCustomEvt(TEXT("RcFavourPass"));
			UEdGraphPin* Exec = FindPinCI(PassEvt, UEdGraphSchema_K2::PN_Then.ToString(), EGPD_Output);
			UEdGraphPin* SelfPin = nullptr;
			UEdGraphPin* ApiPin = nullptr;
			EmitGetModApi(Graph, ModApiClass, Exec, SelfPin, ApiPin);

			UK2Node_CallFunction* All = MakeCall(Graph, UGameplayStatics::StaticClass()->FindFunctionByName(TEXT("GetAllActorsOfClass")));
			Schema->TryCreateConnection(SelfPin, FindPinCI(All, TEXT("WorldContextObject"), EGPD_Input));
			FindPinCI(All, TEXT("ActorClass"), EGPD_Input)->DefaultObject = AgentClass;
			LinkExec(Exec, All);
			SetVarPin(Exec, TEXT("RcFvAll"), FindPinCI(All, TEXT("OutActors"), EGPD_Output));
			for (const FFavourKind& K : FavourKinds) SetVarLit(Exec, K.Counter, TEXT("0"));
			EmitForEachVarArray(Exec, TEXT("RcFvAll"), TEXT("RcFvI"), [&](UEdGraphPin*& AExec, UEdGraphPin* Item) {
				SetVarPin(AExec, TEXT("RcFvA"), Item);
				IfThen(AExec, Valid(CastPure(MakeVarGet(TEXT("RcFvA")), AgentClass)), [&](UEdGraphPin*& VExec) {
					// The whisker's modifiers as one string of keys.
					UK2Node_CallFunction* Mods = MakeCall(Graph, FnMods);
					if (!Schema->TryCreateConnection(CastPure(MakeVarGet(TEXT("RcFvA")), AgentClass), FindPinCI(Mods, TEXT("Agent"), EGPD_Input)))
						UE_LOG(LogRoyalClawsBuild, Warning, TEXT("[Tavern] favour: GetAgentModifiers agent not wired"));
					Schema->TrySetDefaultValue(*FindPinCI(Mods, TEXT("hideMinorMods"), EGPD_Input), TEXT("false"));
					if (Mods->FindPin(UEdGraphSchema_K2::PN_Execute)) LinkExec(VExec, Mods);
					SetVarPin(VExec, TEXT("RcFvModArr"), Out(Mods));
					SetVarLit(VExec, TEXT("RcFvMods"), TEXT(" "));
					EmitForEachVarArray(VExec, TEXT("RcFvModArr"), TEXT("RcFvJ"), [&](UEdGraphPin*& MExec, UEdGraphPin* Pair) {
						SetVarPin(MExec, TEXT("RcFvMods"), Cat(MakeVarGet(TEXT("RcFvMods")), Cat(NameS(F(BreakOf(PairStruct, Pair), TEXT("Key"))), Lit(TEXT(" ")))));
					});
					// Only a whisker who has had a Claw drink is read further.
					IfThen(VExec, Has(MakeVarGet(TEXT("RcFvMods")), TEXT(" mod.drink.rc_")), [&](UEdGraphPin*& DExec) {
						UK2Node_BreakStruct* Ch = BreakOf(CharStruct, GetMember(CastPure(MakeVarGet(TEXT("RcFvA")), AgentClass), CharProp, AgentClass));
						SetVarPin(DExec, TEXT("RcFvGuild"), NameS(F(Ch, TEXT("guild"))));
						UK2Node_CallFunction* En = MakeCall(Graph, FnEnumName);
						FindPinCI(En, TEXT("Enum"), EGPD_Input)->DefaultObject = EduEnum;
						if (!Schema->TryCreateConnection(F(Ch, TEXT("education")), FindPinCI(En, TEXT("EnumeratorValue"), EGPD_Input)))
							UE_LOG(LogRoyalClawsBuild, Warning, TEXT("[Tavern] favour: education does not wire to GetEnumeratorUserFriendlyName"));
						SetVarPin(DExec, TEXT("RcFvEdu"), Out(En));
						for (const FFavourKind& K : FavourKinds)
						{
							UEdGraphPin* Kind = StrEqI(MakeVarGet(TEXT("RcFvGuild")), K.Guild);
							for (const TCHAR* W : K.EduWords) if (W) Kind = BoolOp(TEXT("BooleanOR"), Kind, Has(MakeVarGet(TEXT("RcFvEdu")), W));
							UEdGraphPin* Drank = Has(MakeVarGet(TEXT("RcFvMods")), FString::Printf(TEXT(" mod.drink.%s "), K.Drink));
							IfThen(DExec, BoolOp(TEXT("BooleanAND"), Drank, Kind), [&](UEdGraphPin*& GExec) {
								UK2Node_CallFunction* Th = MakeModApiCall(Graph, ModApiClass, TEXT("AddThoughtToWhisker"), ApiPin, SelfPin);
								if (!Schema->TryCreateConnection(MakeVarGet(TEXT("RcFvA")), FindPinCI(Th, TEXT("whisker"), EGPD_Input)))
									UE_LOG(LogRoyalClawsBuild, Warning, TEXT("[Tavern] favour: AddThoughtToWhisker whisker not wired"));
								Schema->TrySetDefaultValue(*FindPinCI(Th, TEXT("thoughtId"), EGPD_Input), FString::Printf(TEXT("thought.rc.tavernfavour.%s"), K.Drink));
								Schema->TrySetDefaultValue(*FindPinCI(Th, TEXT("allowStacking"), EGPD_Input), TEXT("false"));
								LinkExec(GExec, Th);
								IfThen(GExec, Out(Th), [&](UEdGraphPin*& OkExec) {
									SetVarPin(OkExec, K.Counter, AddInt(MakeVarGet(K.Counter)));
								});
							});
						}
					});
				});
			});
			// "whiskers=N beer=a wine=b gin=c": whiskers of a Claw's kind who have its drink (and so its favour) right now.
			UK2Node_CallArrayFunction* Len = MakeArrayFn(TEXT("Array_Length"));
			Schema->TryCreateConnection(MakeVarGet(TEXT("RcFvAll")), FindPinCI(Len, TEXT("TargetArray"), EGPD_Input));
			Len->PinConnectionListChanged(FindPinCI(Len, TEXT("TargetArray"), EGPD_Input));
			SetVarPin(Exec, TEXT("RcFvSig"), Cat(Cat(Cat(Lit(TEXT("whiskers=")), IntS(Out(Len))), Cat(Lit(TEXT(" beer (miners, apprentices, craftsmasters)=")), IntS(MakeVarGet(TEXT("RcFvBeer"))))),
				Cat(Cat(Lit(TEXT(" wine (farmers, educated)=")), IntS(MakeVarGet(TEXT("RcFvWine")))), Cat(Lit(TEXT(" gin (explorers, sailors)=")), IntS(MakeVarGet(TEXT("RcFvGin")))))));
			UK2Node_CallFunction* Same = MakeCall(Graph, UKismetStringLibrary::StaticClass()->FindFunctionByName(TEXT("EqualEqual_StrStr")));
			Schema->TryCreateConnection(MakeVarGet(TEXT("RcFvSig")), FindPinCI(Same, TEXT("A"), EGPD_Input));
			Schema->TryCreateConnection(MakeVarGet(TEXT("RcFvLast")), FindPinCI(Same, TEXT("B"), EGPD_Input));
			IfThen(Exec, Conv(UKismetMathLibrary::StaticClass(), TEXT("Not_PreBool"), TEXT("A"), Out(Same)), [&](UEdGraphPin*& LExec) {
				EmitLogPin(Graph, Schema, ModApiClass, LExec, ApiPin, SelfPin, TEXT("[RoyalClaws] Tavern favour: "), MakeVarGet(TEXT("RcFvSig")));
				SetVarPin(LExec, TEXT("RcFvLast"), MakeVarGet(TEXT("RcFvSig")));
			});

			for (int32 i = NB; i < Graph->Nodes.Num(); ++i) FavourNodes.Add(Graph->Nodes[i]);
			UE_LOG(LogRoyalClawsBuild, Display, TEXT("[Tavern] favour pass wired %d nodes"), FavourNodes.Num());
		}();

		// Safety net for the optional parts: trial compile; if BP_MapLoad has errors, log them and drop that part's nodes.
		// 1.6.3: what stands down for the base game's tax collector. Each event gets a branch in front of its body:
		// skipped while the flag is set. The envoy notice and the ship's colours on his visit; the portrait reassert
		// and messages-list portrait passes on his visit and his reward screen (bVanillaPortraits; PatchClawPortraits and the dossier check their
		// own flags, so a Claw portrait or dossier already up is put away); the Blood Tithe cards and Regard after his
		// reward screen. ApplyMuralDiscount keeps running (Regard is still counted): its goods values need a Claw's ship
		// at the dock (IsTaxShipPresent, never true on his visit) and its payment screen header checks bCollectorVisit.
		{
			auto GateEvt = [&](UK2Node_CustomEvent* E, const TCHAR* SkipVar, TArray<UEdGraphNode*>* Part) {
				if (!E) return;
				UEdGraphPin* Then = FindPinCI(E, UEdGraphSchema_K2::PN_Then.ToString(), EGPD_Output);
				if (!Then || Then->LinkedTo.Num() == 0) return;
				TArray<UEdGraphPin*> Old = Then->LinkedTo;
				Then->BreakAllPinLinks();
				const int32 NB = Graph->Nodes.Num();
				UK2Node_IfThenElse* Br = MakeBranch();
				Schema->TryCreateConnection(MakeVarGet(SkipVar), Br->GetConditionPin());
				Then->MakeLinkTo(Br->GetExecPin());
				for (UEdGraphPin* P : Old) Br->GetElsePin()->MakeLinkTo(P);
				if (Part) for (int32 i = NB; i < Graph->Nodes.Num(); ++i) Part->Add(Graph->Nodes[i]);
			};
			GateEvt(ShowCardEvt, TEXT("bCollectorVisit"), nullptr);
			GateEvt(ShipLiveryEvt, TEXT("bCollectorVisit"), nullptr);
			GateEvt(ReassertPortraitsEvt, TEXT("bVanillaPortraits"), nullptr);
			GateEvt(EventQueueEvt, TEXT("bVanillaPortraits"), nullptr);
			GateEvt(TitheEvt, TEXT("bLastPaidCollector"), &TitheNodes);
			GateEvt(TitheLogEvt, TEXT("bLastPaidCollector"), &TitheLogNodes);
			UE_LOG(LogRoyalClawsBuild, Display, TEXT("[Collector] gates: envoy, livery, portrait reassert, messages-list portraits, Blood Tithe"));
		}
		for (const TPair<const TCHAR*, TArray<UEdGraphNode*>*>& Part : { TPair<const TCHAR*, TArray<UEdGraphNode*>*>(TEXT("Claw ship model"), &ShipNodes),
			TPair<const TCHAR*, TArray<UEdGraphNode*>*>(TEXT("Claws' favour"), &FavourNodes),
			TPair<const TCHAR*, TArray<UEdGraphNode*>*>(TEXT("placeholder tavern"), &TavernNodes),
			TPair<const TCHAR*, TArray<UEdGraphNode*>*>(TEXT("survivor traits"), &TraitNodes),
			TPair<const TCHAR*, TArray<UEdGraphNode*>*>(TEXT("weasel offers log"), &WeaselLogNodes),
			TPair<const TCHAR*, TArray<UEdGraphNode*>*>(TEXT("weasel crates"), &WeaselNodes),
			TPair<const TCHAR*, TArray<UEdGraphNode*>*>(TEXT("Claw port docks"), &PortDockNodes),
			TPair<const TCHAR*, TArray<UEdGraphNode*>*>(TEXT("Claw port renames"), &MissionNameNodes),
			TPair<const TCHAR*, TArray<UEdGraphNode*>*>(TEXT("Claw missions"), &MissionNodes),
			TPair<const TCHAR*, TArray<UEdGraphNode*>*>(TEXT("Blood Tithe Regard"), &TitheLogNodes),
			TPair<const TCHAR*, TArray<UEdGraphNode*>*>(TEXT("Blood Tithe cards"), &TitheNodes),
			TPair<const TCHAR*, TArray<UEdGraphNode*>*>(TEXT("mural discount"), &DiscountNodes) })
		{
			FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(BP);
			FKismetEditorUtilities::CompileBlueprint(BP, EBlueprintCompileOptions::SkipGarbageCollection);
			if (BP->Status != BS_Error)
			{
				UE_LOG(LogRoyalClawsBuild, Display, TEXT("BP_MapLoad compiles with the %s (%d nodes)"), Part.Key, Part.Value->Num());
				break;
			}
			for (UEdGraphNode* N : Graph->Nodes)
			{
				if (N && N->bHasCompilerMessage && N->ErrorType <= 1 /* EMessageSeverity::Error */)
				{
					UE_LOG(LogRoyalClawsBuild, Warning, TEXT("BP_MapLoad compile error on %s (%s): %s"), *N->GetName(),
						FavourNodes.Contains(N) ? TEXT("Claws' favour") : ShipNodes.Contains(N) ? TEXT("Claw ship model") : TavernNodes.Contains(N) ? TEXT("placeholder tavern") : TraitNodes.Contains(N) ? TEXT("survivor traits") : WeaselLogNodes.Contains(N) ? TEXT("weasel offers log") : WeaselNodes.Contains(N) ? TEXT("weasel crates") : PortDockNodes.Contains(N) ? TEXT("Claw port docks") : MissionNameNodes.Contains(N) ? TEXT("Claw port renames") : MissionNodes.Contains(N) ? TEXT("Claw missions") : TitheLogNodes.Contains(N) ? TEXT("Blood Tithe Regard") : TitheNodes.Contains(N) ? TEXT("Blood Tithe cards") : (DiscountNodes.Contains(N) ? TEXT("mural discount") : TEXT("main")), *N->ErrorMsg);
				}
			}
			int32 Removed = 0;
			for (UEdGraphNode* N : *Part.Value)
			{
				if (N && Graph->Nodes.Contains(N)) { FBlueprintEditorUtils::RemoveNode(BP, N, true); ++Removed; }
			}
			UE_LOG(LogRoyalClawsBuild, Warning, TEXT("BP_MapLoad did not compile: removed the %s (%d nodes) and building on"), Part.Key, Removed);
		}

		if (!CompileAndSaveBP(BP, &ImportedTextures)) return 1;
	}

	// 7. Create PAL_RoyalClaws (ChunkId = 177, AlwaysCook, ExplicitAssets for portraits + widgets)
	{
		UPackage* PalPkg = CreatePackage(TEXT("/Game/Mods/RoyalClaws/PAL_RoyalClaws"));
		UPrimaryAssetLabel* Pal = NewObject<UPrimaryAssetLabel>(PalPkg, TEXT("PAL_RoyalClaws"), RF_Public | RF_Standalone);
		Pal->Rules.CookRule = EPrimaryAssetCookRule::AlwaysCook;
		Pal->Rules.ChunkId = 177;
		Pal->Rules.bApplyRecursively = true;
		Pal->bLabelAssetsInMyDirectory = true;
		Pal->bIsRuntimeLabel = false;
		for (UObject* Obj : ImportedTextures) Pal->ExplicitAssets.Add(Obj);
		for (UObject* Obj : ImportedAudio) Pal->ExplicitAssets.Add(Obj);
		for (UObject* Obj : MuralAssets) Pal->ExplicitAssets.Add(Obj);
		for (int32 i = 0; i < 3; ++i) Pal->ExplicitAssets.Add(TaxDossiers[i]);
		for (int32 i = 0; i < 3; ++i) Pal->ExplicitAssets.Add(DockMedallions[i]);
		Pal->PostEditChange();
		if (!SaveAssetPackage(PalPkg, Pal)) return 1;
	}

	// 8. Copy RoyalClaws.uplugin into Content/Mods/RoyalClaws/RoyalClaws.uplugin
	{
		const FString SrcUPlugin = DistDir / TEXT("RoyalClaws.uplugin");
		const FString DstUPlugin = FPaths::ProjectContentDir() / TEXT("Mods/RoyalClaws/RoyalClaws.uplugin");
		IFileManager::Get().Copy(*DstUPlugin, *SrcUPlugin, true, true);
	}

	UE_LOG(LogRoyalClawsBuild, Display, TEXT("=== RoyalClaws v1.5.3 Asset, Widget & Blueprint Generation SUCCEEDED! ==="));
	return 0;
}
