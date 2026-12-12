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
#include "K2Node_ComponentBoundEvent.h"
#include "K2Node_CreateDelegate.h"
#include "K2Node_CustomEvent.h"
#include "K2Node_DynamicCast.h"
#include "K2Node_EnumEquality.h"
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
#include "Components/PanelWidget.h"
#include "Kismet/GameplayStatics.h"
#include "Kismet/KismetArrayLibrary.h"
#include "Kismet/KismetMathLibrary.h"
#include "Kismet/KismetStringLibrary.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Engine/CollisionProfile.h"
#include "Engine/SCS_Node.h"
#include "Engine/SimpleConstructionScript.h"
#include "Engine/StaticMesh.h"
#include "Kismet/KismetTextLibrary.h"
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

// Main() is one very large function (every graph is built inline); MSVC stops optimising it and warns C4883, which
// UBT treats as an error. The commandlet runs once per build, so the unoptimised function is fine.
#ifdef _MSC_VER
#pragma warning(disable : 4883)
#endif

DEFINE_LOG_CATEGORY_STATIC(LogRoyalClawsBuild, Log, All);

namespace
{
	// Text the quest-card portrait matchers look for, per Claw (0 Persiana, 1 Birman, 2 Maine): the English name
	// plus the form each translation uses in loc/<code>.tsv (de keeps the English names). Japanese and Korean use the
	// title too, as their bare "Maine" also means "main". Keep in step with the name table in TRANSLATING.md.
	const TCHAR* const ClawMatchNames0[] = {
		TEXT("Persiana"),
		TEXT("\u30DA\u30EB\u30B7\u30A2\u30CA"), // ja ペルシアナ
		TEXT("\uD398\uB974\uC2DC\uC544\uB098"), // ko 페르시아나
		TEXT("\u4F69\u5C14\u897F\u5B89\u5A1C"), // zh 佩尔西安娜
	};
	const TCHAR* const ClawMatchNames1[] = {
		TEXT("Birman"),
		TEXT("Admiralty"),
		TEXT("\u30D0\u30FC\u30DE\u30F3"), // ja バーマン
		TEXT("\uBC84\uB9CC"), // ko 버만
		TEXT("\u4F2F\u66FC"), // zh 伯曼
	};
	const TCHAR* const ClawMatchNames2[] = {
		TEXT("Maine"),
		TEXT("\u30E1\u30A4\u30F3\u7537\u7235"), // ja メイン男爵
		TEXT("\uBA54\uC778 \uB0A8\uC791"), // ko 메인 남작
		TEXT("\u7F05\u56E0"), // zh 缅因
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
		const FString& AssetObjectPath)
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
		// Regard line, filled at runtime from BP_MapLoad's RcRegard_<house> when the dossier is created.
		{
			UTextBlock* RT = Tree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("RegardTxt"));
			RT->bIsVariable = true;
			RT->SetText(FText::GetEmpty());
			FSlateFontInfo RF = RT->GetFont();
			RF.Size = 13;
			RT->SetFont(RF);
			RT->SetColorAndOpacity(FSlateColor(FLinearColor(0.88f, 0.74f, 0.42f, 1.0f)));
			RT->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
			UVerticalBoxSlot* RSlot = TitleCol->AddChildToVerticalBox(RT);
			RSlot->SetPadding(FMargin(0.f, 6.f, 0.f, 0.f));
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
				// Mood notices (regard band changes): RcMood_<claw>_<band>, title and body keys rc.mood.<claw>.<band>.*
				static TArray<FString> MoodStore;
				if (MoodStore.Num() == 0)
					for (const TCHAR* C : { TEXT("p"), TEXT("b"), TEXT("t") })
						for (int32 B : { 0, 1, 3, 4 })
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
							// Mood notices carry their own Claw's face (CommonIcons rc_face_*); the envoy keeps the resident Claw.
							const FString V = N.Var;
							const TCHAR* Icon = V.StartsWith(TEXT("RcMood_p")) ? TEXT("rc_face_persiana") : V.StartsWith(TEXT("RcMood_b")) ? TEXT("rc_face_birman")
								: V.StartsWith(TEXT("RcMood_t")) ? TEXT("rc_face_maine") : TEXT("portrait_claws");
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

	UBlueprint* CreateMuralBP(const FString& AssetName, UClass* ParentClass, UMaterialInterface* FrameMat, const TCHAR* RowKey,
		UClass* ModApiClass, UTexture2D* LitTex, const FMuralLit& Lit, int32 HeightCells, const TCHAR* DecorType, int32 DecorPower)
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
		auto AddMesh = [&](const TCHAR* Name, const FVector& Loc, const FVector& Scale)
		{
			USCS_Node* Node = SCS->CreateNode(UStaticMeshComponent::StaticClass(), Name);
			UStaticMeshComponent* T = CastChecked<UStaticMeshComponent>(Node->ComponentTemplate);
			T->SetStaticMesh(Cube);
			T->SetRelativeLocation(Loc);
			T->SetRelativeScale3D(Scale);
			T->SetMaterial(0, FrameMat);
			ApplyVanillaDecorCollision(T);
			Attach(Node);
		};
		AddMesh(TEXT("MuralFrame"), FVector(25.0, 19.0, H / 2), FVector(1.0, 0.08, H / 100.0));
		// The portrait panel runs through the frame, slightly thicker than it, so both faces carry the portrait. A poster's
		// panel is 0.9 x 1.35 m, the 2:3 shape of its painting.
		AddMesh(TEXT("MuralLit"), FVector(25.0, 19.0, H / 2), HeightCells == 3 ? FVector(0.9, 0.09, 1.35) : FVector(0.88, 0.09, 0.88));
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
	// the array through a plain property reference, which the game runs fine (Gemini's 4 Dec build, which had no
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

	// 2a. Silver probe (test build only): the icon of the trade-only resource "silver" (ResourceLookup row added at startup).
	UTexture2D* SilverIconTex = nullptr;
	{
		UAutomatedAssetImportData* ImportData = NewObject<UAutomatedAssetImportData>();
		ImportData->bReplaceExisting = true;
		ImportData->DestinationPath = TEXT("/Game/Mods/RoyalClaws/Resources");
		ImportData->Filenames = { PortraitsDir / TEXT("T_Icon_Silver.png") };
		for (UObject* Obj : AssetToolsModule.Get().ImportAssetsAutomated(ImportData))
		{
			UTexture2D* Tex = Cast<UTexture2D>(Obj);
			if (Tex && Tex->GetName() == TEXT("T_Icon_Silver")) { SilverIconTex = Tex; break; }
		}
		if (SilverIconTex)
		{
			SilverIconTex->LODGroup = TEXTUREGROUP_UI;
			SilverIconTex->SRGB = true;
			SilverIconTex->PostEditChange();
			if (!SaveAssetPackage(SilverIconTex->GetOutermost(), SilverIconTex)) SilverIconTex = nullptr;
		}
		UE_LOG(LogRoyalClawsBuild, Display, TEXT("[SilverProbe] icon %s"), SilverIconTex ? *SilverIconTex->GetPathName() : TEXT("NOT imported"));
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
	UClass* MuralClasses[3] = { nullptr, nullptr, nullptr };
	UClass* PosterClasses[3] = { nullptr, nullptr, nullptr };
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
		// Cropped Claw faces for small icons (favour and displeasure); not named T_Portrait_*, so the card painter leaves them.
		for (const TCHAR* Face : { TEXT("T_Face_Persiana"), TEXT("T_Face_Birman"), TEXT("T_Face_Tama") }) ImportMuralTexture(Face, true, TC_Default);
		// Diagnostic: the variables each candidate Messages-list widget holds, to map a row to its quest by key.
		for (const TCHAR* WPath : {
			TEXT("/Game/UI/Events_Revisit/EventNotif.EventNotif_C"),
			TEXT("/Game/UI/EventRelated/EventCard_Notification.EventCard_Notification_C"),
			TEXT("/Game/UI/Quest/MessageQuestMissionCard.MessageQuestMissionCard_C"),
			TEXT("/Game/UI/DebugUI_Components/HudQuestEntry.HudQuestEntry_C"),
			TEXT("/Game/UI/ArcoViews/announcementView/AnnouncementContent_Notif.AnnouncementContent_Notif_C"),
			TEXT("/Game/UI/NewUnlockPreviewer/EmergencyQuestNotif.EmergencyQuestNotif_C") })
		{
			UClass* WC = StaticLoadClass(UObject::StaticClass(), nullptr, WPath);
			if (!WC) { UE_LOG(LogRoyalClawsBuild, Display, TEXT("[RowProbe] %s: not found"), WPath); continue; }
			FString Props;
			for (TFieldIterator<FProperty> It(WC, EFieldIteratorFlags::ExcludeSuper); It; ++It)
				Props += FString::Printf(TEXT(" %s:%s"), *It->GetName(), *It->GetCPPType());
			for (TFieldIterator<UFunction> It(WC, EFieldIteratorFlags::ExcludeSuper); It; ++It)
				Props += FString::Printf(TEXT(" fn:%s"), *It->GetName());
			UE_LOG(LogRoyalClawsBuild, Display, TEXT("[RowProbe] %s parent=%s:%s"), WPath, WC->GetSuperClass() ? *WC->GetSuperClass()->GetName() : TEXT("-"), *Props);
		}
		if (!PersianaMuralTex || !FlatNormalTex || !WhiteAOTex || !MatteMSTex || !PosterTex[0] || !PosterTex[1] || !PosterTex[2]) return 1;
		const FMuralLit Lit = {
			TEXT("/Game/ThirdParty/MedievalKingdom/Materials/Master_Materials/M_BaseShader.M_BaseShader"),
			{ TEXT("Diffuse/Alpha") },
			{ { TEXT("Normal"), FlatNormalTex }, { TEXT("Ambient_Occlusion"), WhiteAOTex }, { TEXT("MetallicSmoothness"), MatteMSTex } },
		};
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
				2, D.Decor, PortraitPower);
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

	TArray<FTsvCommand> StartupCmds, StringCmds, HouseCmds[3], QuestSlotCmds;
	if (!ParseTsvFile(DistDir / TEXT("startup.txt"), StartupCmds)) return 1;
	if (!ParseTsvFile(DistDir / TEXT("strings.txt"), StringCmds)) return 1;
	if (!ParseTsvFile(DistDir / TEXT("house0.txt"), HouseCmds[0])) return 1;
	if (!ParseTsvFile(DistDir / TEXT("house1.txt"), HouseCmds[1])) return 1;
	if (!ParseTsvFile(DistDir / TEXT("house2.txt"), HouseCmds[2])) return 1;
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
			TEXT("Controls how Lady Persiana, Admiral Birman, and Baron Maine visit your colony."));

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
		FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("LiveryLockTicks"), IntType, TEXT("0"));
		FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("bSaveLoaded"), BoolType, TEXT("false"));
		// Silver probe state (test build only), see SilverProbe.
		{
			FEdGraphPinType NameArrType(UEdGraphSchema_K2::PC_Name, NAME_None, nullptr, EPinContainerType::Array, false, FEdGraphTerminalType());
			FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("SilverProbePass"), IntType, TEXT("0"));
			FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("RcWidgets"), FEdGraphPinType(UEdGraphSchema_K2::PC_Object, NAME_None, UUserWidget::StaticClass(), EPinContainerType::Array, false, FEdGraphTerminalType()));
			// Named-island recon probe state (test build only), see the recon block in SilverProbe.
			for (const TCHAR* V : std::initializer_list<const TCHAR*>{ TEXT("RcTgtName"), TEXT("RcTgtLabel"), TEXT("RcPirates"), TEXT("RcNearShip"), TEXT("RcSlot"), TEXT("RcSaved"), TEXT("RcSeenClasses") }) FBlueprintEditorUtils::AddMemberVariable(BP, V, StrType);
			for (const TCHAR* V : std::initializer_list<const TCHAR*>{ TEXT("RcTgtX"), TEXT("RcTgtY"), TEXT("RcTgtBest"), TEXT("RcHomeX"), TEXT("RcHomeY"), TEXT("RcNear") }) FBlueprintEditorUtils::AddMemberVariable(BP, V, IntType, TEXT("0"));
			for (const TCHAR* V : std::initializer_list<const TCHAR*>{ TEXT("bRcTgtPicked"), TEXT("bRcTgtKnown"), TEXT("bRcReconHit"), TEXT("bRcReconDone"), TEXT("bRcReportDue"), TEXT("bRcTgtStored") }) FBlueprintEditorUtils::AddMemberVariable(BP, V, BoolType, TEXT("false"));
			FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("bSilverIslandDone"), BoolType, TEXT("false"));
			FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("SilverIslands"), ActorArrType);
			FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("SilverIslIdx"), IntType, TEXT("0"));
			FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("SilverItems"), NameArrType);
		}
		if (MailStyleNotifStruct)
		{
			FEdGraphPinType MailNotifType(UEdGraphSchema_K2::PC_Struct, NAME_None, MailStyleNotifStruct, EPinContainerType::None, false, FEdGraphTerminalType());
			FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("EnvoyNotif_0"), MailNotifType);
			FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("EnvoyNotif_1"), MailNotifType);
			FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("EnvoyNotif_2"), MailNotifType);
			for (const TCHAR* C : { TEXT("p"), TEXT("b"), TEXT("t") })
				for (int32 B : { 0, 1, 3, 4 })
					FBlueprintEditorUtils::AddMemberVariable(BP, FName(*FString::Printf(TEXT("RcMood_%s_%d"), C, B)), MailNotifType);
		}
		for (int32 i = 0; i < 3; ++i)
		{
			FBlueprintEditorUtils::AddMemberVariable(BP, FName(*FString::Printf(TEXT("RcBand_%d"), i)), IntType, TEXT("-1"));
			FBlueprintEditorUtils::AddMemberVariable(BP, FName(*FString::Printf(TEXT("RcRegard_%d"), i)), StrType, TEXT(""));
		}
		// API1 probe (Patch 34 ModAPI, test build only).
		for (const TCHAR* V : std::initializer_list<const TCHAR*>{ TEXT("Api1Pass"), TEXT("Api1TaxHouse"), TEXT("Api1TaxLast"), TEXT("Api1TaxWait"), TEXT("Api1GoodsIdx") }) FBlueprintEditorUtils::AddMemberVariable(BP, V, IntType, TEXT("0"));
		FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("Api1Day"), IntType, TEXT("-1"));
		for (const TCHAR* V : std::initializer_list<const TCHAR*>{ TEXT("bApi1TaxPending"), TEXT("bApi1Dumped"), TEXT("bApi1LetterOk") }) FBlueprintEditorUtils::AddMemberVariable(BP, V, BoolType, TEXT("false"));
		for (const TCHAR* V : std::initializer_list<const TCHAR*>{ TEXT("Api1QuestState"), TEXT("Api1GoodsStr") }) FBlueprintEditorUtils::AddMemberVariable(BP, V, StrType, TEXT(""));
		FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("Api1GoodsNames"), FEdGraphPinType(UEdGraphSchema_K2::PC_Name, NAME_None, nullptr, EPinContainerType::Array, false, FEdGraphTerminalType()));
		FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("Api1GoodsCounts"), FEdGraphPinType(UEdGraphSchema_K2::PC_Int, NAME_None, nullptr, EPinContainerType::Array, false, FEdGraphTerminalType()));
		FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("LastModeOption"), StrType, TEXT(""));
		FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("ActiveCardWidget"), WidgetObjType);
		FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("ActiveTaxDossierWidget"), WidgetObjType);
		FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("bTaxViewOpen"), BoolType, TEXT("false"));
		FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("ActiveTaxDossierHouse"), IntType, TEXT("-1"));
		FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("TargetSailColor"), ColorType);
		FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("TargetHullColor"), ColorType);
		FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("CachedClawSailMat"), MatObjType);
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
		// API2 probe: gift screen dump and card repaint
		FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("bApi2AnyGift"), BoolType, TEXT("false"));
		FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("bApi2BadDef"), BoolType, TEXT("false"));
		FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("bApi2LocDumped"), BoolType, TEXT("false"));
		FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("Api2DumpedNames"), StrSetType);
		FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("Api2RepaintLogged"), StrSetType);
		FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("Api2Kids"), ChildWidgetArrType);
		FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("Api2KIdx"), IntType, TEXT("0"));
		FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("Api2Name"), StrType, TEXT(""));
		FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("Api2Line"), StrType, TEXT(""));
		FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("AnyWidgetClassArr"), ClassArrType);
		// ApplyMuralDiscount
		FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("MuralCount"), IntType, TEXT("0"));
		FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("MuralDiscountLog"), StrType, TEXT(""));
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
		TitheNodes.Add(TitheEvt);
		DiscountNodes.Add(DiscEvt);
		TArray<UEdGraphNode*> SilverNodes;
		UK2Node_CustomEvent* SilverEvt = MakeCustomEvt(TEXT("SilverProbe"));
		SilverNodes.Add(SilverEvt);
		UK2Node_CustomEvent* RegardEvt = MakeCustomEvt(TEXT("RcComputeRegard"));
		SilverNodes.Add(RegardEvt);
		// API1 probe (Patch 34 ModAPI, test build only): its own optional part. Api1DayStart and Api1TaxPaid take the
		// parameters of the ModAPI delegates they are bound to (onDayStart, onTaxPaid).
		TArray<UEdGraphNode*> Api1Nodes;
		int32 Api1Start = -1, Api1End = -1;
		auto MakeSigEvt = [&](const FName& EvtName, const TCHAR* DelegateName) -> UK2Node_CustomEvent* {
			FMulticastDelegateProperty* DP = FindFProperty<FMulticastDelegateProperty>(ModApiClass, DelegateName);
			if (!DP || !DP->SignatureFunction)
			{
				UE_LOG(LogRoyalClawsBuild, Warning, TEXT("[API1] ModAPI.%s not found on the builder's stand-in: %s not built"), DelegateName, *EvtName.ToString());
				return nullptr;
			}
			UK2Node_CustomEvent* E = MakeCustomEvt(EvtName);
			FString Sig;
			for (TFieldIterator<FProperty> It(DP->SignatureFunction); It && It->HasAnyPropertyFlags(CPF_Parm); ++It)
			{
				FEdGraphPinType PT;
				if (!Schema->ConvertPropertyToPinType(*It, PT)) { UE_LOG(LogRoyalClawsBuild, Warning, TEXT("[API1] %s param %s has no pin type"), DelegateName, *It->GetName()); continue; }
				E->CreateUserDefinedPin(It->GetFName(), PT, EGPD_Output, false);
				Sig += FString::Printf(TEXT(" %s:%s%s"), *It->GetName(), *It->GetCPPType(), PT.bIsReference ? TEXT("&") : TEXT(""));
			}
			E->ReconstructNode();
			UE_LOG(LogRoyalClawsBuild, Display, TEXT("[API1] %s bound to ModAPI.%s (%s):%s"), *EvtName.ToString(), DelegateName, *DP->SignatureFunction->GetName(), *Sig);
			return E;
		};
		UK2Node_CustomEvent* Api1LoadEvt = MakeCustomEvt(TEXT("Api1Loaded"));
		UK2Node_CustomEvent* Api1WatchEvt = MakeCustomEvt(TEXT("Api1Watch"));
		UK2Node_CustomEvent* Api1DayEvt = MakeSigEvt(TEXT("Api1DayStart"), TEXT("onDayStart"));
		UK2Node_CustomEvent* Api1TaxEvt = MakeSigEvt(TEXT("Api1TaxPaid"), TEXT("onTaxPaid"));
		for (UEdGraphNode* N : { (UEdGraphNode*)Api1LoadEvt, (UEdGraphNode*)Api1WatchEvt, (UEdGraphNode*)Api1DayEvt, (UEdGraphNode*)Api1TaxEvt }) if (N) Api1Nodes.Add(N);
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

			UK2Node_IfThenElse* OpenBr = MakeBranch();
			Schema->TryCreateConnection(MakeVarGet(TEXT("bTaxViewOpen")), OpenBr->GetConditionPin());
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

				// Regard line: RcRegard_<house> (set by the favour pass) into the dossier's RegardTxt.
				if (FindFProperty<FObjectProperty>(DossierWbp->GeneratedClass, TEXT("RegardTxt")))
				{
					EmitCallSelfEvt(BranchExec, TEXT("RcComputeRegard"));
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
		}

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
			// The HUD messages list (Quest Start / Quest Complete rows) shows the issuing faction's face, which for every
			// "claws" quest is the Claw in residence; scanning its text for a Claw name puts the right face on our rows.
			QC = OrPins(QC, HasSub(TEXT("EventNotif")));
			SetBool(Exec, TEXT("bIsQuestCardWidget"), QC);

			UEdGraphPin* Want = OrPins(MakeVarGet(TEXT("bTaxFamilyWidget")), MakeVarGet(TEXT("bIsQuestCardWidget")));
			Want = OrPins(Want, HasSub(TEXT("RewardSelectionScreen")));
			// API2 probe: the gift cards are user widgets of their own (Gift_BadDef, GiftOption_Frame, GiftOptionContent_*),
			// which PatchTitheCards searches directly.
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
		{
			UEdGraphPin* PExec = FindPinCI(PatchPortraitsEvt, UEdGraphSchema_K2::PN_Then.ToString(), EGPD_Output);
			UEdGraphPin* SelfPin = FindPinCI(MakeSelf(Graph), UEdGraphSchema_K2::PN_Self.ToString(), EGPD_Output);

			// Portrait Patching = Off: patch nothing, but close the tax dossier so it cannot stay stuck on screen.
			{
				UK2Node_IfThenElse* PortOnBr = MakeBranch();
				Schema->TryCreateConnection(MakeVarGet(TEXT("bPortraitsEnabled")), PortOnBr->GetConditionPin());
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

				// Messages-list rows (EventNotif) carry their quest key in data.quest, and some ("Quest Completable") name no
				// Claw at all. For the mod's own quests (keys with "rc."), the row's Claw comes from the quest's letter sender:
				// Quests.questDesc -> MailManLetters.sender (claw.dukemicalico = Persiana, claw.birman, claw.captaintama = Maine).
				if (UClass* EvCls = StaticLoadClass(UObject::StaticClass(), nullptr, TEXT("/Game/UI/Events_Revisit/EventNotif.EventNotif_C")))
				{
					FStructProperty* DataP = FindFProperty<FStructProperty>(EvCls, TEXT("data"));
					FString Members;
					if (DataP) for (TFieldIterator<FProperty> It(DataP->Struct); It; ++It) Members += FString::Printf(TEXT(" %s:%s"), *It->GetName(), *It->GetCPPType());
					UE_LOG(LogRoyalClawsBuild, Display, TEXT("[RowPainter] EventNotif data=%s members:%s"), DataP ? *DataP->Struct->GetName() : TEXT("missing"), *Members);
					FProperty* QuestM = nullptr;
					if (DataP) for (TFieldIterator<FProperty> It(DataP->Struct); It; ++It) { if (It->GetName().StartsWith(TEXT("quest"))) { QuestM = *It; break; } }
					UScriptStruct* DataS = DataP ? Cast<UScriptStruct>(DataP->Struct) : nullptr;
					if (DataS && QuestM)
					{
						UK2Node_DynamicCast* CastEv = NewObject<UK2Node_DynamicCast>(Graph);
						CastEv->TargetType = EvCls;
						Graph->AddNode(CastEv, false, false);
						CastEv->CreateNewGuid();
						CastEv->PostPlacedNewNode();
						CastEv->SetPurity(false);
						CastEv->AllocateDefaultPins();
						Schema->TryCreateConnection(WPin, FindPinCI(CastEv, UEdGraphSchema_K2::PN_ObjectToCast.ToString(), EGPD_Input));
						DoQCExec->MakeLinkTo(FindPinCI(CastEv, UEdGraphSchema_K2::PN_Execute.ToString(), EGPD_Input));
						UEdGraphPin* EvObj = nullptr;
						for (UEdGraphPin* P : CastEv->Pins) { if (P && P->Direction == EGPD_Output && P->PinType.PinCategory == UEdGraphSchema_K2::PC_Object) { EvObj = P; break; } }
						UEdGraphPin* EvExec = FindPinCI(CastEv, UEdGraphSchema_K2::PN_CastSucceeded.ToString(), EGPD_Output);

						UK2Node_VariableGet* GetData = NewObject<UK2Node_VariableGet>(Graph);
						GetData->VariableReference.SetExternalMember(DataP->GetFName(), EvCls);
						Graph->AddNode(GetData, false, false);
						GetData->CreateNewGuid();
						GetData->PostPlacedNewNode();
						GetData->AllocateDefaultPins();
						Schema->TryCreateConnection(EvObj, GetData->FindPin(UEdGraphSchema_K2::PN_Self, EGPD_Input));
						UK2Node_BreakStruct* BrData = NewObject<UK2Node_BreakStruct>(Graph);
						BrData->StructType = DataS;
						Graph->AddNode(BrData, false, false);
						BrData->CreateNewGuid();
						BrData->PostPlacedNewNode();
						BrData->AllocateDefaultPins();
						for (UEdGraphPin* In : BrData->Pins) { if (In && In->Direction == EGPD_Input) { Schema->TryCreateConnection(GetData->FindPin(DataP->GetFName(), EGPD_Output), In); break; } }
						UEdGraphPin* QPin = FindPinCI(BrData, QuestM->GetName(), EGPD_Output);
						check(QPin);
						UEdGraphPin* QStr = QPin;
						if (QPin->PinType.PinCategory == UEdGraphSchema_K2::PC_Name)
						{
							UK2Node_CallFunction* N2S = MakeCall(Graph, UKismetStringLibrary::StaticClass()->FindFunctionByName(TEXT("Conv_NameToString")));
							Schema->TryCreateConnection(QPin, FindPinCI(N2S, TEXT("InName"), EGPD_Input));
							QStr = FindPinCI(N2S, TEXT("ReturnValue"), EGPD_Output);
						}
						auto StrHas = [&](UEdGraphPin* In, const TCHAR* Sub) -> UEdGraphPin* {
							UK2Node_CallFunction* C = MakeCall(Graph, UKismetStringLibrary::StaticClass()->FindFunctionByName(TEXT("Contains")));
							Schema->TryCreateConnection(In, FindPinCI(C, TEXT("SearchIn"), EGPD_Input));
							Schema->TrySetDefaultValue(*FindPinCI(C, TEXT("Substring"), EGPD_Input), Sub);
							return FindPinCI(C, TEXT("ReturnValue"), EGPD_Output);
						};
						UK2Node_IfThenElse* IsRc = MakeBranch();
						Schema->TryCreateConnection(StrHas(QStr, TEXT("rc.")), IsRc->GetConditionPin());
						EvExec->MakeLinkTo(IsRc->GetExecPin());
						UEdGraphPin* RcExec = IsRc->GetThenPin();

						UEdGraphPin *RSelf = nullptr, *RApi = nullptr;
						EmitGetModApi(Graph, ModApiClass, RcExec, RSelf, RApi);
						auto ReadCell = [&](const TCHAR* Table, UEdGraphPin* Row, const TCHAR* Col) -> UEdGraphPin* {
							UK2Node_CallFunction* R = MakeModApiCall(Graph, ModApiClass, TEXT("ReadDataTableValue"), RApi, RSelf);
							Schema->TrySetDefaultValue(*FindPinCI(R, TEXT("datatableName"), EGPD_Input), Table);
							UEdGraphPin* RowIn = FindPinCI(R, TEXT("rowId"), EGPD_Input);
							if (RowIn->PinType.PinCategory == UEdGraphSchema_K2::PC_Name)
							{
								UK2Node_CallFunction* S2N = MakeCall(Graph, UKismetStringLibrary::StaticClass()->FindFunctionByName(TEXT("Conv_StringToName")));
								Schema->TryCreateConnection(Row, FindPinCI(S2N, TEXT("InString"), EGPD_Input));
								Schema->TryCreateConnection(FindPinCI(S2N, TEXT("ReturnValue"), EGPD_Output), RowIn);
							}
							else Schema->TryCreateConnection(Row, RowIn);
							Schema->TrySetDefaultValue(*FindPinCI(R, TEXT("ColumnName"), EGPD_Input), Col);
							LinkExec(RcExec, R);
							return FindPinCI(R, TEXT("ReturnValue"), EGPD_Output);
						};
						UEdGraphPin* Letter = ReadCell(TEXT("Quests"), QStr, TEXT("questDesc"));
						UEdGraphPin* Sender = ReadCell(TEXT("MailManLetters"), Letter, TEXT("sender"));

						UK2Node_VariableSet* EvMerge = MakeVarSet(TEXT("LoopIdxC"));
						Schema->TrySetDefaultValue(*FindPinCI(EvMerge, TEXT("LoopIdxC"), EGPD_Input), TEXT("0"));
						UEdGraphPin* EvMergeIn = FindPinCI(EvMerge, UEdGraphSchema_K2::PN_Execute.ToString(), EGPD_Input);
						FindPinCI(CastEv, UEdGraphSchema_K2::PN_CastFailed.ToString(), EGPD_Output)->MakeLinkTo(EvMergeIn);
						IsRc->GetElsePin()->MakeLinkTo(EvMergeIn);
						const TPair<const TCHAR*, const TCHAR*> SenderClaw[] = {
							{ TEXT("dukemicalico"), TEXT("PinnedPortrait_0") }, { TEXT("birman"), TEXT("PinnedPortrait_1") }, { TEXT("captaintama"), TEXT("PinnedPortrait_2") } };
						for (const TPair<const TCHAR*, const TCHAR*>& SC : SenderClaw)
						{
							UK2Node_IfThenElse* SBr = MakeBranch();
							Schema->TryCreateConnection(StrHas(Sender, SC.Key), SBr->GetConditionPin());
							RcExec->MakeLinkTo(SBr->GetExecPin());
							UEdGraphPin* Hit = SBr->GetThenPin();
							UK2Node_VariableSet* SetTex = MakeVarSet(TEXT("WidgetPortraitTex"));
							Schema->TryCreateConnection(MakeVarGet(SC.Value), FindPinCI(SetTex, TEXT("WidgetPortraitTex"), EGPD_Input));
							LinkExec(Hit, SetTex);
							UK2Node_VariableSet* Mark = MakeVarSet(TEXT("bMatchedQuestOwner"));
							Schema->TrySetDefaultValue(*FindPinCI(Mark, TEXT("bMatchedQuestOwner"), EGPD_Input), TEXT("true"));
							LinkExec(Hit, Mark);
							Hit->MakeLinkTo(EvMergeIn);
							RcExec = SBr->GetElsePin();
						}
						RcExec->MakeLinkTo(EvMergeIn);
						DoQCExec = FindPinCI(EvMerge, UEdGraphSchema_K2::PN_Then.ToString(), EGPD_Output);
					}
				}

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

					UK2Node_IfThenElse* PatchBr = MakeBranch();
					Schema->TryCreateConnection(FindPinCI(ShouldPatch, TEXT("ReturnValue"), EGPD_Output), PatchBr->GetConditionPin());
					CheckNameExec->MakeLinkTo(PatchBr->GetExecPin());

					UEdGraphPin* DoPatchExec = PatchBr->GetThenPin();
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
		}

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
			// API3 probe: the Blood Tithe card repair runs from this Tick, which keeps running while Gift Supplies pauses
			// the game (a looping timer does not). Last in the chain and counted with the Blood Tithe part, so the safety
			// net can drop it with that part.
			{
				const int32 TitheCallStart = Graph->Nodes.Num();
				EmitCallSelfEvt(FullScanExec, TEXT("PatchTitheCards"));
				for (int32 i = TitheCallStart; i < Graph->Nodes.Num(); ++i) TitheNodes.Add(Graph->Nodes[i]);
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
		// "AgentLoss", and a missing-image icon. Every 0.25 s while the reward screen is open, find its text blocks and
		// rewrite them by their current text: a "sacrifice." key becomes its translated title, "Title" the Blood Tithe
		// heading and "AgentLoss" that card's cost line (rc.tithe.<card>.cost). On a screen with tithe cards, an image whose
		// texture name contains "error" or "warning" gets Baron Maine's portrait. Main removes these nodes if they fail.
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

				// API2 probe: no longer gated on bRewardScreenOpen. The game's gift cards are separate user widgets
				// (Gift_BadDef, GiftOption_Frame, GiftOptionContent_*), which DiscoverPortraitWidgets now adds to
				// TargetWidgets, so each card is searched from its own widget tree as well as from RewardSelectionScreen.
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
				auto BoolStr = [&](UEdGraphPin* A) -> UEdGraphPin* {
					UK2Node_CallFunction* N = MakeCall(Graph, UKismetStringLibrary::StaticClass()->FindFunctionByName(TEXT("Conv_BoolToString")));
					Schema->TryCreateConnection(A, FindPinCI(N, TEXT("InBool"), EGPD_Input));
					return FindPinCI(N, TEXT("ReturnValue"), EGPD_Output);
				};
				auto IntStr = [&](UEdGraphPin* A) -> UEdGraphPin* {
					UK2Node_CallFunction* N = MakeCall(Graph, UKismetStringLibrary::StaticClass()->FindFunctionByName(TEXT("Conv_IntToString")));
					Schema->TryCreateConnection(A, FindPinCI(N, TEXT("InInt"), EGPD_Input));
					return FindPinCI(N, TEXT("ReturnValue"), EGPD_Output);
				};
				auto ArrLen = [&](const TCHAR* Var) -> UEdGraphPin* {
					UK2Node_CallArrayFunction* L = MakeArrayFn(TEXT("Array_Length"));
					check(Schema->TryCreateConnection(MakeVarGet(Var), FindPinCI(L, TEXT("TargetArray"), EGPD_Input)));
					return FindPinCI(L, TEXT("ReturnValue"), EGPD_Output);
				};
				auto ClassPath = [&](UEdGraphPin* Obj) -> UEdGraphPin* {
					UK2Node_CallFunction* GC = MakeCall(Graph, UGameplayStatics::StaticClass()->FindFunctionByName(TEXT("GetObjectClass")));
					Schema->TryCreateConnection(Obj, FindPinCI(GC, TEXT("Object"), EGPD_Input));
					UK2Node_CallFunction* PN = MakeCall(Graph, UKismetSystemLibrary::StaticClass()->FindFunctionByName(TEXT("GetPathName")));
					Schema->TryCreateConnection(FindPinCI(GC, TEXT("ReturnValue"), EGPD_Output), FindPinCI(PN, TEXT("Object"), EGPD_Input));
					return FindPinCI(PN, TEXT("ReturnValue"), EGPD_Output);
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
				auto AppendVar = [&](UEdGraphPin*& Exec, const TCHAR* Var, UEdGraphPin* Val) { SetVar(Exec, Var, Cat(MakeVarGet(Var), Val), nullptr); };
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
				const FTitheCard Cards[4] = {
					{ TEXT("craftsman"), TEXT("BLOOD TITHE: Surrender 1 Apprentice Artisan"), TEXT("Lose 1 apprentice artisan") },
					{ TEXT("miner"), TEXT("BLOOD TITHE: Chain 1 Miner to Maine's Oars"), TEXT("Lose 1 miner") },
					{ TEXT("sailor"), TEXT("BLOOD TITHE: Press-Gang 1 Trained Sailor"), TEXT("Lose 1 trained sailor") },
					{ TEXT("laborers"), TEXT("BLOOD TITHE: Surrender 2 Common Whiskers"), TEXT("Lose 2 Whiskers") },
				};

				// Logs once per opening for each tag: the repair re-applies every pass, so a game overwrite would repeat the line.
				auto LogOnce = [&](UEdGraphPin*& Exec, UEdGraphPin* Tag, const TCHAR* Prefix, UEdGraphPin* Line) {
					UK2Node_CallFunction* Has1 = MakeCall(Graph, UBlueprintSetLibrary::StaticClass()->FindFunctionByName(TEXT("Set_Contains")));
					check(Schema->TryCreateConnection(MakeVarGet(TEXT("Api2RepaintLogged")), FindPinCI(Has1, TEXT("TargetSet"), EGPD_Input)));
					check(Schema->TryCreateConnection(Tag, FindPinCI(Has1, TEXT("ItemToFind"), EGPD_Input)));
					If(Exec, Not(FindPinCI(Has1, TEXT("ReturnValue"), EGPD_Output)), [&](UEdGraphPin*& E) {
						UK2Node_CallFunction* Add1 = MakeCall(Graph, UBlueprintSetLibrary::StaticClass()->FindFunctionByName(TEXT("Set_Add")));
						check(Schema->TryCreateConnection(MakeVarGet(TEXT("Api2RepaintLogged")), FindPinCI(Add1, TEXT("TargetSet"), EGPD_Input)));
						check(Schema->TryCreateConnection(Tag, FindPinCI(Add1, TEXT("NewItem"), EGPD_Input)));
						LinkExec(E, Add1);
						Log(E, Prefix, Line);
					});
				};
				// Sets the text block to Word(key), or to the English fallback when the lookup fails, and logs
				// "[RoyalClaws] API2 repaint card=<key> part=<what> ok=<true|fallback> -> <text>". The text changes, so
				// the line is written once per card part, not every pass.
				auto SetFromKey = [&](UEdGraphPin*& Exec, UEdGraphPin* TB, const FString& Key, const TCHAR* Fallback, const TCHAR* What) {
					UEdGraphPin* W = Word(Exec, Lit(Key));
					UEdGraphPin* Good = And(Ne(W, nullptr, TEXT("")), Ne(W, Lit(Key), nullptr));
					IfElse(Exec, Good, [&](UEdGraphPin*& E) {
						UK2Node_CallFunction* SetT = MakeCall(Graph, UTextBlock::StaticClass()->FindFunctionByName(TEXT("SetText")));
						Schema->TryCreateConnection(TB, FindPinCI(SetT, UEdGraphSchema_K2::PN_Self.ToString(), EGPD_Input));
						Schema->TryCreateConnection(ConvertStringLike(Graph, Schema, W, UEdGraphSchema_K2::PC_Text), FindPinCI(SetT, TEXT("InText"), EGPD_Input));
						LinkExec(E, SetT);
						Recolour(E, TB);
						LogOnce(E, Cat(MakeVarGet(TEXT("TitheCurKey")), Lit(What)), TEXT("[RoyalClaws] API2 repaint card="), Cat(MakeVarGet(TEXT("TitheCurKey")), Cat(Lit(FString(TEXT(" part=")) + What + TEXT(" ok=true -> ")), W)));
					}, [&](UEdGraphPin*& E) {
						UK2Node_CallFunction* SetT = MakeCall(Graph, UTextBlock::StaticClass()->FindFunctionByName(TEXT("SetText")));
						Schema->TryCreateConnection(TB, FindPinCI(SetT, UEdGraphSchema_K2::PN_Self.ToString(), EGPD_Input));
						Schema->TryCreateConnection(ConvertStringLike(Graph, Schema, Lit(Fallback), UEdGraphSchema_K2::PC_Text), FindPinCI(SetT, TEXT("InText"), EGPD_Input));
						LinkExec(E, SetT);
						Recolour(E, TB);
						LogOnce(E, Cat(MakeVarGet(TEXT("TitheCurKey")), Lit(What)), TEXT("[RoyalClaws] API2 repaint card="), Cat(MakeVarGet(TEXT("TitheCurKey")), Cat(Lit(FString(TEXT(" part=")) + What + TEXT(" ok=fallback lookup=")), W)));
					});
				};

				// AnyWidgetClassArr = { UWidget }: the dump lists every descendant, whatever its class.
				{
					UK2Node_CallArrayFunction* Clr = MakeArrayFn(TEXT("Array_Clear"));
					check(Schema->TryCreateConnection(MakeVarGet(TEXT("AnyWidgetClassArr")), FindPinCI(Clr, TEXT("TargetArray"), EGPD_Input)));
					LinkExec(OExec, Clr);
					UK2Node_CallArrayFunction* Add = MakeArrayFn(TEXT("Array_Add"));
					check(Schema->TryCreateConnection(MakeVarGet(TEXT("AnyWidgetClassArr")), FindPinCI(Add, TEXT("TargetArray"), EGPD_Input)));
					FindPinCI(Add, TEXT("NewItem"), EGPD_Input)->DefaultObject = UWidget::StaticClass();
					LinkExec(OExec, Add);
				}

				SetVar(OExec, TEXT("bTitheSeen"), nullptr, TEXT("false"));
				SetVar(OExec, TEXT("bApi2AnyGift"), nullptr, TEXT("false"));
				EmitForEachVarArray(OExec, TEXT("TargetWidgets"), TEXT("TitheWIdx"), [&](UEdGraphPin*& WExec, UEdGraphPin* WSoft) {
					UEdGraphPin* WFail = nullptr;
					UEdGraphPin* WPin = EmitResolveSoft(WExec, WSoft, UUserWidget::StaticClass(), WFail);
					SetStrVar(WExec, TEXT("Api2Name"), ObjName(WPin));
					UEdGraphPin* NameP = MakeVarGet(TEXT("Api2Name"));
					UEdGraphPin* IsGift = Or(Or(Has(NameP, TEXT("RewardSelectionScreen")), Has(MakeVarGet(TEXT("Api2Name")), TEXT("Gift_BadDef"))),
						Or(Has(MakeVarGet(TEXT("Api2Name")), TEXT("GiftOption")), Has(MakeVarGet(TEXT("Api2Name")), TEXT("GiftSelector"))));
					UK2Node_CallFunction* Vis = MakeCall(Graph, UWidget::StaticClass()->FindFunctionByName(TEXT("IsVisible")));
					Schema->TryCreateConnection(WPin, FindPinCI(Vis, UEdGraphSchema_K2::PN_Self.ToString(), EGPD_Input));
					If(WExec, And(IsGift, FindPinCI(Vis, TEXT("ReturnValue"), EGPD_Output)), [&](UEdGraphPin*& RExec) {
						SetVar(RExec, TEXT("bApi2AnyGift"), nullptr, TEXT("true"));
						UEdGraphPin* IsBadDef = Has(MakeVarGet(TEXT("Api2Name")), TEXT("Gift_BadDef"));
						SetVar(RExec, TEXT("bApi2BadDef"), IsBadDef, nullptr);

						// --- Diagnostic dump: once per widget per opening of the gift screen ---
						UK2Node_CallFunction* Seen = MakeCall(Graph, UBlueprintSetLibrary::StaticClass()->FindFunctionByName(TEXT("Set_Contains")));
						check(Schema->TryCreateConnection(MakeVarGet(TEXT("Api2DumpedNames")), FindPinCI(Seen, TEXT("TargetSet"), EGPD_Input)));
						check(Schema->TryCreateConnection(MakeVarGet(TEXT("Api2Name")), FindPinCI(Seen, TEXT("ItemToFind"), EGPD_Input)));
						If(RExec, Not(FindPinCI(Seen, TEXT("ReturnValue"), EGPD_Output)), [&](UEdGraphPin*& DExec) {
							UK2Node_CallFunction* AddSeen = MakeCall(Graph, UBlueprintSetLibrary::StaticClass()->FindFunctionByName(TEXT("Set_Add")));
							check(Schema->TryCreateConnection(MakeVarGet(TEXT("Api2DumpedNames")), FindPinCI(AddSeen, TEXT("TargetSet"), EGPD_Input)));
							check(Schema->TryCreateConnection(MakeVarGet(TEXT("Api2Name")), FindPinCI(AddSeen, TEXT("NewItem"), EGPD_Input)));
							LinkExec(DExec, AddSeen);
							UK2Node_CallFunction* FindAll = MakeCall(Graph, FindDescFn);
							Schema->TryCreateConnection(WPin, FindPinCI(FindAll, TEXT("searchRoot"), EGPD_Input));
							Schema->TryCreateConnection(MakeVarGet(TEXT("AnyWidgetClassArr")), FindPinCI(FindAll, TEXT("candidateClasses"), EGPD_Input));
							Schema->TrySetDefaultValue(*FindPinCI(FindAll, TEXT("ignoreHidden"), EGPD_Input), TEXT("false"));
							if (FindAll->FindPin(UEdGraphSchema_K2::PN_Execute)) LinkExec(DExec, FindAll);
							SetVar(DExec, TEXT("Api2Kids"), FindPinCI(FindAll, TEXT("ReturnValue"), EGPD_Output), nullptr);
							UEdGraphPin* Head = Cat(MakeVarGet(TEXT("Api2Name")), Cat(Lit(TEXT(" class=")), ClassPath(WPin)));
							Head = Cat(Head, Cat(Lit(TEXT(" rewardScreenOpen=")), BoolStr(MakeVarGet(TEXT("bRewardScreenOpen")))));
							Head = Cat(Head, Cat(Lit(TEXT(" descendants=")), IntStr(ArrLen(TEXT("Api2Kids")))));
							Head = Cat(Head, Cat(Lit(TEXT(" targets=")), IntStr(ArrLen(TEXT("TargetWidgets")))));
							Log(DExec, TEXT("[RoyalClaws] API2 gift widget="), Head);
							EmitForEachVarArray(DExec, TEXT("Api2Kids"), TEXT("Api2KIdx"), [&](UEdGraphPin*& KExec, UEdGraphPin* Kid) {
								SetStrVar(KExec, TEXT("Api2Line"), Cat(IntStr(MakeVarGet(TEXT("Api2KIdx"))), Cat(Lit(TEXT(" ")), Cat(ClassPath(Kid), Cat(Lit(TEXT(" ")), ObjName(Kid))))));
								UEdGraphPin* KTB = CastPure(Kid, UTextBlock::StaticClass());
								If(KExec, Valid(KTB), [&](UEdGraphPin*& E) {
									UEdGraphPin* T = TextOf(E, KTB);
									AppendVar(E, TEXT("Api2Line"), Cat(Lit(TEXT(" text=\"")), Cat(T, Lit(TEXT("\"")))));
								});
								UEdGraphPin* KImg = CastPure(Kid, UImage::StaticClass());
								If(KExec, Valid(KImg), [&](UEdGraphPin*& E) {
									AppendVar(E, TEXT("Api2Line"), Cat(Lit(TEXT(" brush=")), BrushName(KImg)));
								});
								UK2Node_CallFunction* KVis = MakeCall(Graph, UWidget::StaticClass()->FindFunctionByName(TEXT("IsVisible")));
								Schema->TryCreateConnection(Kid, FindPinCI(KVis, UEdGraphSchema_K2::PN_Self.ToString(), EGPD_Input));
								AppendVar(KExec, TEXT("Api2Line"), Cat(Lit(TEXT(" vis=")), BoolStr(FindPinCI(KVis, TEXT("ReturnValue"), EGPD_Output))));
								Log(KExec, TEXT("[RoyalClaws] API2 gift   "), MakeVarGet(TEXT("Api2Line")));
							});
							UK2Node_CallArrayFunction* ClrK = MakeArrayFn(TEXT("Array_Clear"));
							check(Schema->TryCreateConnection(MakeVarGet(TEXT("Api2Kids")), FindPinCI(ClrK, TEXT("TargetArray"), EGPD_Input)));
							LinkExec(DExec, ClrK);
						});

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
										SetFromKey(E2, TB, Key, C.TitleEn, TEXT("title"));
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
									SetFromKey(E2, TB, TEXT("rc.tithe.heading"), TEXT("Blood Tithe"), TEXT("heading"));
								});
								for (const FTitheCard& C : Cards)
								{
									const FString Key = FString(TEXT("sacrifice.tama.")) + C.Id;
									UEdGraphPin* Mine = Eq(MakeVarGet(TEXT("TitheCurKey")), nullptr, *Key);
									If(E, And(Mine, Eq(MakeVarGet(TEXT("TitheStr")), nullptr, TEXT("AgentLoss"))), [&](UEdGraphPin*& E2) {
										SetFromKey(E2, TB, FString(TEXT("rc.tithe.")) + C.Id + TEXT(".cost"), C.CostEn, TEXT("cost"));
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
									UEdGraphPin* CardIcon = And(And(MakeVarGet(TEXT("bApi2BadDef")), Ne(MakeVarGet(TEXT("TitheCurKey")), nullptr, TEXT(""))), Has(ObjName(Img), TEXT("icon")));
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
										LogOnce(E2, Cat(MakeVarGet(TEXT("Api2Name")), ObjName(Img)), TEXT("[RoyalClaws] API2 repaint card="), Cat(MakeVarGet(TEXT("TitheCurKey")), Cat(Lit(TEXT(" part=icon ok=true img=")), Cat(ObjName(Img), Cat(Lit(TEXT(" was ")), MakeVarGet(TEXT("TitheStr")))))));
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

				// Once per opening: the loc lookups the repaint relies on. When no gift widget is visible, reset so the
				// next opening dumps again.
				IfElse(OExec, MakeVarGet(TEXT("bApi2AnyGift")), [&](UEdGraphPin*& E) {
					If(E, Not(MakeVarGet(TEXT("bApi2LocDumped"))), [&](UEdGraphPin*& E2) {
						SetVar(E2, TEXT("bApi2LocDumped"), nullptr, TEXT("true"));
						UEdGraphPin* L = Cat(Lit(TEXT("lang=")), MakeVarGet(TEXT("ActiveLangStr")));
						L = Cat(L, Cat(Lit(TEXT(" rewardScreenOpen=")), BoolStr(MakeVarGet(TEXT("bRewardScreenOpen")))));
						L = Cat(L, Cat(Lit(TEXT(" targets=")), IntStr(ArrLen(TEXT("TargetWidgets")))));
						{
							UK2Node_CallFunction* Paused = MakeCall(Graph, UGameplayStatics::StaticClass()->FindFunctionByName(TEXT("IsGamePaused")));
							Schema->TryCreateConnection(TSelf, FindPinCI(Paused, TEXT("WorldContextObject"), EGPD_Input));
							L = Cat(L, Cat(Lit(TEXT(" paused=")), BoolStr(FindPinCI(Paused, TEXT("ReturnValue"), EGPD_Output))));
						}
						for (const TCHAR* K : { TEXT("sacrifice.tama.laborers"), TEXT("sacrifice.tama.miner"), TEXT("sacrifice.tama.craftsman"), TEXT("sacrifice.tama.sailor"), TEXT("rc.tithe.heading"), TEXT("rc.tithe.laborers.cost"), TEXT("reward.tama.foundry") })
						{
							L = Cat(L, Cat(Lit(FString(TEXT(" | ")) + K + TEXT("=")), Word(E2, Lit(K))));
						}
						Log(E2, TEXT("[RoyalClaws] API2 gift loc "), L);
					});
				}, [&](UEdGraphPin*& E) {
					SetVar(E, TEXT("bApi2LocDumped"), nullptr, TEXT("false"));
					UK2Node_CallFunction* ClrSet = MakeCall(Graph, UBlueprintSetLibrary::StaticClass()->FindFunctionByName(TEXT("Set_Clear")));
					check(Schema->TryCreateConnection(MakeVarGet(TEXT("Api2DumpedNames")), FindPinCI(ClrSet, TEXT("TargetSet"), EGPD_Input)));
					LinkExec(E, ClrSet);
					UK2Node_CallFunction* ClrLogged = MakeCall(Graph, UBlueprintSetLibrary::StaticClass()->FindFunctionByName(TEXT("Set_Clear")));
					check(Schema->TryCreateConnection(MakeVarGet(TEXT("Api2RepaintLogged")), FindPinCI(ClrLogged, TEXT("TargetSet"), EGPD_Input)));
					LinkExec(E, ClrLogged);
				});
			}
			else
			{
				UE_LOG(LogRoyalClawsBuild, Warning, TEXT("Blood Tithe cards not wired: FindDecendentsOfClasses or the loc word functions are missing"));
			}
			for (int32 i = TitheStart; i < Graph->Nodes.Num(); ++i) TitheNodes.Add(Graph->Nodes[i]);
			UE_LOG(LogRoyalClawsBuild, Display, TEXT("Blood Tithe cards wired %d nodes"), TitheNodes.Num());
		}

		// --- Wire ApplyMuralDiscount: each standing mural of the collecting Claw lowers that Claw's payment targets ---
		// There is no call that lowers the tax bill itself, but TaxPaymentThresholds holds each tier's target as a share
		// of the bill. With N murals of the Claw in DisplayedHouse standing, the discount is D = min(20 N, 100) and each
		// of Full, bonus1 and bonus3 becomes (its base share - D / bill), the base being what ApplyHouseN writes. Runs
		// 0.2 s after ApplyHouseN and every 5 s, so building or deleting a mural shows within seconds; with no murals
		// it writes the base shares back. Full never drops below 0.80, so it stays above the "late" tier (0.75).
		// Test build: logs the bill estimate fields and the shares written whenever they change. Main removes these
		// nodes if they fail to compile.
		{
			const int32 DiscStart = Graph->Nodes.Num();
			UFunction* BillFn = ArcoSystemsClass->FindFunctionByName(TEXT("GetTaxBillEstimate"));
			const TCHAR* TierRows[3] = { TEXT("Full"), TEXT("bonus1"), TEXT("bonus3") };
			const double TierFloor[3] = { 0.80, 0.85, 0.90 };
			double BaseShare[3][3] = {};
			bool bBasesOk = true;
			for (int32 h = 0; h < 3; ++h)
			{
				for (int32 r = 0; r < 3; ++r)
				{
					const FString Target = FString(TierRows[r]) + TEXT("|percentForReward");
					const FTsvCommand* Cmd = HouseRotateCmds[h].FindByPredicate([&](const FTsvCommand& C) {
						return C.Op == TEXT("WRITE") && C.TableOrLang == TEXT("TaxPaymentThresholds") && C.Target == Target; });
					if (Cmd) BaseShare[h][r] = FCString::Atod(*Cmd->Value);
					else bBasesOk = false;
				}
			}
			UE_LOG(LogRoyalClawsBuild, Display, TEXT("Mural discount: GetTaxBillEstimate=%d murals=%d,%d,%d posters=%d,%d,%d bases=%d (Full %.2f/%.2f/%.2f)"),
				BillFn != nullptr, MuralClasses[0] != nullptr, MuralClasses[1] != nullptr, MuralClasses[2] != nullptr,
				PosterClasses[0] != nullptr, PosterClasses[1] != nullptr, PosterClasses[2] != nullptr, bBasesOk ? 1 : 0,
				BaseShare[0][0], BaseShare[1][0], BaseShare[2][0]);
			if (BillFn && bBasesOk && MuralClasses[0] && MuralClasses[1] && MuralClasses[2] && PosterClasses[0] && PosterClasses[1] && PosterClasses[2])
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
				auto DblStr = [&](UEdGraphPin* D) -> UEdGraphPin* {
					UK2Node_CallFunction* C = MakeCall(Graph, UKismetStringLibrary::StaticClass()->FindFunctionByName(TEXT("Conv_DoubleToString")));
					Schema->TryCreateConnection(D, FindPinCI(C, TEXT("InDouble"), EGPD_Input));
					return Out(C);
				};
				auto IntStr = [&](UEdGraphPin* I) -> UEdGraphPin* {
					UK2Node_CallFunction* C = MakeCall(Graph, UKismetStringLibrary::StaticClass()->FindFunctionByName(TEXT("Conv_IntToString")));
					Schema->TryCreateConnection(I, FindPinCI(C, TEXT("InInt"), EGPD_Input));
					return Out(C);
				};
				// Any numeric pin as a double (the bill estimate's field types come from the game's class dump).
				auto ToDbl = [&](UEdGraphPin* P) -> UEdGraphPin* {
					if (!P) return nullptr;
					if (P->PinType.PinCategory == UEdGraphSchema_K2::PC_Real) return P;
					const TCHAR* Fn = P->PinType.PinCategory == UEdGraphSchema_K2::PC_Int64 ? TEXT("Conv_Int64ToDouble")
						: P->PinType.PinCategory == UEdGraphSchema_K2::PC_Byte ? TEXT("Conv_ByteToDouble") : TEXT("Conv_IntToDouble");
					UK2Node_CallFunction* C = Math(Fn);
					for (UEdGraphPin* In : C->Pins) { if (In->Direction == EGPD_Input) { Schema->TryCreateConnection(P, In); break; } }
					return Out(C);
				};

				// MuralCount = number of standing murals (portraits and posters) of the Claw in DisplayedHouse
				UK2Node_VariableSet* Zero = MakeVarSet(TEXT("MuralCount"));
				Schema->TrySetDefaultValue(*FindPinCI(Zero, TEXT("MuralCount"), EGPD_Input), TEXT("0"));
				LinkExec(QExec, Zero);
				for (int32 h = 0; h < 3; ++h)
				{
					UK2Node_IfThenElse* Br = MakeBranch();
					Schema->TryCreateConnection(HouseIs(h), Br->GetConditionPin());
					QExec->MakeLinkTo(Br->GetExecPin());
					UEdGraphPin* Yes = Br->GetThenPin();
					UK2Node_CallFunction* All = MakeCall(Graph, UGameplayStatics::StaticClass()->FindFunctionByName(TEXT("GetAllActorsOfClass")));
					Schema->TryCreateConnection(QSelf, FindPinCI(All, TEXT("WorldContextObject"), EGPD_Input));
					FindPinCI(All, TEXT("ActorClass"), EGPD_Input)->DefaultObject = MuralClasses[h];
					LinkExec(Yes, All);
					UK2Node_CallArrayFunction* Len = MakeArrayFn(TEXT("Array_Length"));
					Schema->TryCreateConnection(FindPinCI(All, TEXT("OutActors"), EGPD_Output), FindPinCI(Len, TEXT("TargetArray"), EGPD_Input));
					Len->PinConnectionListChanged(FindPinCI(Len, TEXT("TargetArray"), EGPD_Input));
					UK2Node_CallFunction* AllP = MakeCall(Graph, UGameplayStatics::StaticClass()->FindFunctionByName(TEXT("GetAllActorsOfClass")));
					Schema->TryCreateConnection(QSelf, FindPinCI(AllP, TEXT("WorldContextObject"), EGPD_Input));
					FindPinCI(AllP, TEXT("ActorClass"), EGPD_Input)->DefaultObject = PosterClasses[h];
					LinkExec(Yes, AllP);
					UK2Node_CallArrayFunction* LenP = MakeArrayFn(TEXT("Array_Length"));
					Schema->TryCreateConnection(FindPinCI(AllP, TEXT("OutActors"), EGPD_Output), FindPinCI(LenP, TEXT("TargetArray"), EGPD_Input));
					LenP->PinConnectionListChanged(FindPinCI(LenP, TEXT("TargetArray"), EGPD_Input));
					UK2Node_CallFunction* Sum = Math(TEXT("Add_IntInt"));
					Schema->TryCreateConnection(FindPinCI(Len, TEXT("ReturnValue"), EGPD_Output), FindPinCI(Sum, TEXT("A"), EGPD_Input));
					Schema->TryCreateConnection(FindPinCI(LenP, TEXT("ReturnValue"), EGPD_Output), FindPinCI(Sum, TEXT("B"), EGPD_Input));
					UK2Node_VariableSet* SetN = MakeVarSet(TEXT("MuralCount"));
					Schema->TryCreateConnection(Out(Sum), FindPinCI(SetN, TEXT("MuralCount"), EGPD_Input));
					LinkExec(Yes, SetN);
					UK2Node_VariableSet* M = MakeMergeSink();
					UEdGraphPin* MIn = FindPinCI(M, UEdGraphSchema_K2::PN_Execute.ToString(), EGPD_Input);
					Yes->MakeLinkTo(MIn);
					Br->GetElsePin()->MakeLinkTo(MIn);
					QExec = FindPinCI(M, UEdGraphSchema_K2::PN_Then.ToString(), EGPD_Output);
				}
				// Discount D = min(20 * MuralCount, 100)
				UK2Node_CallFunction* Mul = Math(TEXT("Multiply_IntInt"));
				Schema->TryCreateConnection(MakeVarGet(TEXT("MuralCount")), FindPinCI(Mul, TEXT("A"), EGPD_Input));
				Schema->TrySetDefaultValue(*FindPinCI(Mul, TEXT("B"), EGPD_Input), TEXT("20"));
				UK2Node_CallFunction* Cap = Math(TEXT("Min"));
				Schema->TryCreateConnection(Out(Mul), FindPinCI(Cap, TEXT("A"), EGPD_Input));
				Schema->TrySetDefaultValue(*FindPinCI(Cap, TEXT("B"), EGPD_Input), TEXT("100"));
				UEdGraphPin* DiscInt = Out(Cap);
				UEdGraphPin* DiscDbl = ToDbl(DiscInt);

				// The bill estimate from AArcoSystems
				UK2Node_CallFunction* GetSys = MakeCall(Graph, UGameplayStatics::StaticClass()->FindFunctionByName(TEXT("GetActorOfClass")));
				Schema->TryCreateConnection(QSelf, FindPinCI(GetSys, TEXT("WorldContextObject"), EGPD_Input));
				FindPinCI(GetSys, TEXT("ActorClass"), EGPD_Input)->DefaultObject = ArcoSystemsClass;
				if (GetSys->FindPin(UEdGraphSchema_K2::PN_Execute)) LinkExec(QExec, GetSys);
				UK2Node_DynamicCast* CastSys = NewObject<UK2Node_DynamicCast>(Graph);
				CastSys->TargetType = ArcoSystemsClass;
				Graph->AddNode(CastSys, false, false);
				CastSys->CreateNewGuid();
				CastSys->PostPlacedNewNode();
				CastSys->SetPurity(false);
				CastSys->AllocateDefaultPins();
				Schema->TryCreateConnection(FindPinCI(GetSys, TEXT("ReturnValue"), EGPD_Output), FindPinCI(CastSys, UEdGraphSchema_K2::PN_ObjectToCast.ToString(), EGPD_Input));
				QExec->MakeLinkTo(FindPinCI(CastSys, UEdGraphSchema_K2::PN_Execute.ToString(), EGPD_Input));
				QExec = FindPinCI(CastSys, UEdGraphSchema_K2::PN_CastSucceeded.ToString(), EGPD_Output);
				UEdGraphPin* SysPin = nullptr;
				for (UEdGraphPin* P : CastSys->Pins) { if (P && P->Direction == EGPD_Output && P->PinType.PinCategory == UEdGraphSchema_K2::PC_Object) { SysPin = P; break; } }
				UK2Node_CallFunction* Bill = MakeCall(Graph, BillFn);
				Schema->TryCreateConnection(SysPin, FindPinCI(Bill, UEdGraphSchema_K2::PN_Self.ToString(), EGPD_Input));
				if (Bill->FindPin(UEdGraphSchema_K2::PN_Execute)) LinkExec(QExec, Bill);
				UEdGraphPin* BillOut = FindFirstOutputDataPin(Bill);
				UScriptStruct* BillStruct = BillOut ? Cast<UScriptStruct>(BillOut->PinType.PinSubCategoryObject.Get()) : nullptr;
				UK2Node_BreakStruct* Brk = NewObject<UK2Node_BreakStruct>(Graph);
				Brk->StructType = BillStruct;
				Brk->bMadeAfterOverridePinRemoval = true;
				Graph->AddNode(Brk, false, false);
				Brk->CreateNewGuid();
				Brk->PostPlacedNewNode();
				Brk->AllocateDefaultPins();
				for (UEdGraphPin* P : Brk->Pins) { if (P && P->Direction == EGPD_Input) { Schema->TryCreateConnection(BillOut, P); break; } }
				auto Field = [&](const TCHAR* Name) -> UEdGraphPin* {
					for (UEdGraphPin* P : Brk->Pins) { if (P && P->Direction == EGPD_Output && P->PinName.ToString().StartsWith(Name, ESearchCase::IgnoreCase)) return P; }
					return nullptr;
				};
				UEdGraphPin* Estimate = ToDbl(Field(TEXT("estimate")));
				UE_LOG(LogRoyalClawsBuild, Display, TEXT("Mural discount: bill struct=%s estimate pin=%d"), BillStruct ? *BillStruct->GetName() : TEXT("none"), Estimate != nullptr);

				// Only with a positive bill
				UK2Node_CallFunction* Pos = Math(TEXT("Greater_DoubleDouble"));
				Schema->TryCreateConnection(Estimate, FindPinCI(Pos, TEXT("A"), EGPD_Input));
				Schema->TrySetDefaultValue(*FindPinCI(Pos, TEXT("B"), EGPD_Input), TEXT("0.0"));
				UK2Node_IfThenElse* PosBr = MakeBranch();
				Schema->TryCreateConnection(Out(Pos), PosBr->GetConditionPin());
				QExec->MakeLinkTo(PosBr->GetExecPin());
				QExec = PosBr->GetThenPin();
				UK2Node_CallFunction* Share = Math(TEXT("Divide_DoubleDouble"));
				Schema->TryCreateConnection(DiscDbl, FindPinCI(Share, TEXT("A"), EGPD_Input));
				Schema->TryCreateConnection(Estimate, FindPinCI(Share, TEXT("B"), EGPD_Input));

				UEdGraphPin* Line = Cat(Str(TEXT("house=")), IntStr(MakeVarGet(TEXT("DisplayedHouse"))));
				Line = Cat(Line, Cat(Str(TEXT(" murals=")), IntStr(MakeVarGet(TEXT("MuralCount")))));
				Line = Cat(Line, Cat(Str(TEXT(" discount=")), IntStr(DiscInt)));
				for (const TCHAR* F : { TEXT("estimate"), TEXT("plannedPayment"), TEXT("currentDebt"), TEXT("lastTaxBill"), TEXT("projectedIncrease"), TEXT("daysUntilTaxShip") })
				{
					if (UEdGraphPin* P = ToDbl(Field(F))) Line = Cat(Line, Cat(Str(FString::Printf(TEXT(" %s="), F)), DblStr(P)));
				}
				for (int32 r = 0; r < 3; ++r)
				{
					UK2Node_CallFunction* Sel1 = Math(TEXT("SelectFloat"));
					Schema->TrySetDefaultValue(*FindPinCI(Sel1, TEXT("A"), EGPD_Input), FString::SanitizeFloat(BaseShare[1][r]));
					Schema->TrySetDefaultValue(*FindPinCI(Sel1, TEXT("B"), EGPD_Input), FString::SanitizeFloat(BaseShare[2][r]));
					Schema->TryCreateConnection(HouseIs(1), FindPinCI(Sel1, TEXT("bPickA"), EGPD_Input));
					UK2Node_CallFunction* Sel0 = Math(TEXT("SelectFloat"));
					Schema->TrySetDefaultValue(*FindPinCI(Sel0, TEXT("A"), EGPD_Input), FString::SanitizeFloat(BaseShare[0][r]));
					Schema->TryCreateConnection(Out(Sel1), FindPinCI(Sel0, TEXT("B"), EGPD_Input));
					Schema->TryCreateConnection(HouseIs(0), FindPinCI(Sel0, TEXT("bPickA"), EGPD_Input));
					UK2Node_CallFunction* Sub = Math(TEXT("Subtract_DoubleDouble"));
					Schema->TryCreateConnection(Out(Sel0), FindPinCI(Sub, TEXT("A"), EGPD_Input));
					Schema->TryCreateConnection(Out(Share), FindPinCI(Sub, TEXT("B"), EGPD_Input));
					UK2Node_CallFunction* Floor = Math(TEXT("FMax"));
					Schema->TryCreateConnection(Out(Sub), FindPinCI(Floor, TEXT("A"), EGPD_Input));
					Schema->TrySetDefaultValue(*FindPinCI(Floor, TEXT("B"), EGPD_Input), FString::SanitizeFloat(TierFloor[r]));
					UEdGraphPin* NewShare = DblStr(Out(Floor));
					UK2Node_CallFunction* W = MakeModApiCall(Graph, ModApiClass, TEXT("WriteDataTableValue"), QApi, QSelf);
					Schema->TrySetDefaultValue(*FindPinCI(W, TEXT("datatableName"), EGPD_Input), TEXT("TaxPaymentThresholds"));
					Schema->TrySetDefaultValue(*FindPinCI(W, TEXT("rowId"), EGPD_Input), TierRows[r]);
					Schema->TrySetDefaultValue(*FindPinCI(W, TEXT("ColumnName"), EGPD_Input), TEXT("percentForReward"));
					Schema->TryCreateConnection(NewShare, FindPinCI(W, TEXT("valueStringified"), EGPD_Input));
					LinkExec(QExec, W);
					Line = Cat(Line, Cat(Str(FString::Printf(TEXT(" %s="), TierRows[r])), NewShare));
				}
				// Test build: log the line when it changes
				UK2Node_CallFunction* Changed = MakeCall(Graph, UKismetStringLibrary::StaticClass()->FindFunctionByName(TEXT("NotEqual_StrStr")));
				Schema->TryCreateConnection(Line, FindPinCI(Changed, TEXT("A"), EGPD_Input));
				Schema->TryCreateConnection(MakeVarGet(TEXT("MuralDiscountLog")), FindPinCI(Changed, TEXT("B"), EGPD_Input));
				UK2Node_IfThenElse* ChBr = MakeBranch();
				Schema->TryCreateConnection(Out(Changed), ChBr->GetConditionPin());
				QExec->MakeLinkTo(ChBr->GetExecPin());
				UEdGraphPin* LExec = ChBr->GetThenPin();
				UK2Node_VariableSet* Remember = MakeVarSet(TEXT("MuralDiscountLog"));
				Schema->TryCreateConnection(Line, FindPinCI(Remember, TEXT("MuralDiscountLog"), EGPD_Input));
				LinkExec(LExec, Remember);
				EmitLogPin(Graph, Schema, ModApiClass, LExec, QApi, QSelf, TEXT("[RoyalClaws] Mural discount (test): "), MakeVarGet(TEXT("MuralDiscountLog")));
			}
			else
			{
				UE_LOG(LogRoyalClawsBuild, Warning, TEXT("Mural discount not wired: see the line above"));
			}
			for (int32 i = DiscStart; i < Graph->Nodes.Num(); ++i) DiscountNodes.Add(Graph->Nodes[i]);
		}

		// --- Wire PatchEventQueuePortraits: Messages-list "Quest Complete" entries get their quest's Claw ---
		// An EventNotif holds no quest key (only EventType, ToolTip and an eventIcon image), but the EventQueue's
		// "Quest Complete" entries appear in the same order as the completable quests in HudQuestTracker, and the
		// tracker entries carry the quest title. So: walk the tracker rows in order, and for each completable one
		// (every count >= its MaxAsDivVal) push its Claw portrait (or None for a non-Claw quest). Then walk the
		// EventQueue rows in order and give the k-th "Quest Complete" entry the k-th pushed portrait. Other
		// entries keep the old rule: a vanilla cat icon becomes the visiting Claw. Each set image is recorded in
		// PatchedImages so ReassertClawPortraits holds it.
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
		}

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

			// ApplyMuralDiscount every 5 s and SilverProbe every 30 s. PatchTitheCards runs from ReceiveTick (API3 probe).
			for (const TPair<const TCHAR*, const TCHAR*>& T : { TPair<const TCHAR*, const TCHAR*>(TEXT("ApplyMuralDiscount"), TEXT("5.0")), TPair<const TCHAR*, const TCHAR*>(TEXT("SilverProbe"), TEXT("30.0")) })
			{
				UK2Node_CallFunction* LoopTimer = MakeCall(Graph, UKismetSystemLibrary::StaticClass()->FindFunctionByName(TEXT("K2_SetTimer")));
				Schema->TryCreateConnection(SelfPin, FindPinCI(LoopTimer, TEXT("Object"), EGPD_Input));
				Schema->TrySetDefaultValue(*FindPinCI(LoopTimer, TEXT("FunctionName"), EGPD_Input), T.Key);
				Schema->TrySetDefaultValue(*FindPinCI(LoopTimer, TEXT("Time"), EGPD_Input), T.Value);
				Schema->TrySetDefaultValue(*FindPinCI(LoopTimer, TEXT("bLooping"), EGPD_Input), TEXT("true"));
				LinkExec(BeginThen, LoopTimer);
			}

			// API1 probe: bind onLoadingFinished, onDayStart and onTaxPaid to the probe's own events and start its 5 s
			// watch. Last in BeginPlay, so dropping these nodes leaves the chain above whole.
			const int32 BindStart = Graph->Nodes.Num();
			auto BindApi = [&](const TCHAR* DelegateName, const TCHAR* EvtName) {
				FMulticastDelegateProperty* DP = FindFProperty<FMulticastDelegateProperty>(ModApiClass, DelegateName);
				if (!DP) return;
				UK2Node_AddDelegate* Add = NewObject<UK2Node_AddDelegate>(Graph);
				Add->SetFromProperty(DP, false, ModApiClass);
				Graph->AddNode(Add, false, false);
				Add->CreateNewGuid();
				Add->PostPlacedNewNode();
				Add->AllocateDefaultPins();
				Schema->TryCreateConnection(ApiPin, FindPinCI(Add, UEdGraphSchema_K2::PN_Self.ToString(), EGPD_Input));
				LinkExec(BeginThen, Add);
				UK2Node_CreateDelegate* Cd = NewObject<UK2Node_CreateDelegate>(Graph);
				Graph->AddNode(Cd, false, false);
				Cd->CreateNewGuid();
				Cd->PostPlacedNewNode();
				Cd->AllocateDefaultPins();
				Schema->TryCreateConnection(SelfPin, Cd->GetObjectInPin());
				Schema->TryCreateConnection(Cd->GetDelegateOutPin(), Add->GetDelegatePin());
				Cd->SetFunction(EvtName);
				Cd->HandleAnyChange(true);
			};
			BindApi(TEXT("onLoadingFinished"), TEXT("Api1Loaded"));
			if (Api1DayEvt) BindApi(TEXT("onDayStart"), TEXT("Api1DayStart"));
			if (Api1TaxEvt) BindApi(TEXT("onTaxPaid"), TEXT("Api1TaxPaid"));
			{
				UK2Node_CallFunction* WatchTimer = MakeCall(Graph, UKismetSystemLibrary::StaticClass()->FindFunctionByName(TEXT("K2_SetTimer")));
				Schema->TryCreateConnection(SelfPin, FindPinCI(WatchTimer, TEXT("Object"), EGPD_Input));
				Schema->TrySetDefaultValue(*FindPinCI(WatchTimer, TEXT("FunctionName"), EGPD_Input), TEXT("Api1Watch"));
				Schema->TrySetDefaultValue(*FindPinCI(WatchTimer, TEXT("Time"), EGPD_Input), TEXT("5.0"));
				Schema->TrySetDefaultValue(*FindPinCI(WatchTimer, TEXT("bLooping"), EGPD_Input), TEXT("true"));
				LinkExec(BeginThen, WatchTimer);
			}
			for (int32 i = BindStart; i < Graph->Nodes.Num(); ++i) Api1Nodes.Add(Graph->Nodes[i]);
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

			UK2Node_VariableSet* SetNextHouse = MakeVarSet(TEXT("ActiveHouse"));
			Schema->TryCreateConnection(FindPinCI(PickInt, TEXT("ReturnValue"), EGPD_Output), FindPinCI(SetNextHouse, TEXT("ActiveHouse"), EGPD_Input));
			LinkExec(DoRotExec, SetNextHouse);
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
			UK2Node_VariableSet* SaveTaxPres = MakeVarSet(TEXT("IsTaxShipPresent"));
			Schema->TryCreateConnection(DockedNowPin, FindPinCI(SaveTaxPres, TEXT("IsTaxShipPresent"), EGPD_Input));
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

		// --- Wire SilverProbe (silver probe, test build only; 30 s timer from BeginPlay) ---
		// Trade-only resource test. Data (scripts/silver_probe_data.py) adds the ResourceLookup row "silver", its strings,
		// a silver gift in each Claw's basic pool, a silver pirate quest reward and a smuggle-goal Claw quest. This event
		// logs "[RoyalClaws] SilverProbe ..." lines:
		//  - pass 1 and every 10th: the game's own resource definition for silver (UArcoGameInstance::GetResourceDefCopy),
		//    its category, and the colony's silver count if a PlayerBank getter is found;
		//  - pass 2, once per session: APlayerController_Play::Arco_GiveResource(silver, 5), the game's cheat command;
		//  - pass 2, once per session: islands. If one already offers silver (a save from an earlier session) it is logged;
		//    otherwise silver is added to the offered items of the first known, traded island that is not the player's
		//    or the Claws'.
		// Optional: if BP_MapLoad does not compile with these nodes, Main drops them (SilverNodes) and builds on.
		{
			const int32 SvStart = Graph->Nodes.Num();
			UEdGraphPin* SExec = FindPinCI(SilverEvt, UEdGraphSchema_K2::PN_Then.ToString(), EGPD_Output);
			UEdGraphPin* SSelf = nullptr;
			UEdGraphPin* SApi = nullptr;
			EmitGetModApi(Graph, ModApiClass, SExec, SSelf, SApi);
			const FString SilverId = TEXT("silver");

			auto SvFindClass = [](const TCHAR* Name) -> UClass* {
				for (TObjectIterator<UClass> It; It; ++It) { if (It->GetName() == Name) return *It; }
				return nullptr;
			};
			auto SvFn = [&](UClass* Lib, const TCHAR* Name) -> UK2Node_CallFunction* {
				UFunction* F = Lib->FindFunctionByName(Name);
				check(F);
				return MakeCall(Graph, F);
			};
			auto SvOut = [&](UEdGraphNode* N) -> UEdGraphPin* { return FindPinCI(N, TEXT("ReturnValue"), EGPD_Output); };
			auto SvLit = [&](const FString& S) -> UEdGraphPin* {
				UK2Node_CallFunction* C = SvFn(UKismetStringLibrary::StaticClass(), TEXT("Concat_StrStr"));
				Schema->TrySetDefaultValue(*FindPinCI(C, TEXT("A"), EGPD_Input), S);
				return SvOut(C);
			};
			auto SvCat = [&](UEdGraphPin* A, UEdGraphPin* B) -> UEdGraphPin* {
				UK2Node_CallFunction* C = SvFn(UKismetStringLibrary::StaticClass(), TEXT("Concat_StrStr"));
				Schema->TryCreateConnection(A, FindPinCI(C, TEXT("A"), EGPD_Input));
				Schema->TryCreateConnection(B, FindPinCI(C, TEXT("B"), EGPD_Input));
				return SvOut(C);
			};
			// Any pin as text: scalars, names, objects (by name), arrays (length, or the names joined for a name
			// array), structs (Blueprint-visible members, two levels deep).
			TFunction<UEdGraphPin*(UEdGraphPin*, int32)> SvStr;
			SvStr = [&](UEdGraphPin* P, int32 Depth) -> UEdGraphPin* {
				if (!P) return SvLit(TEXT("null"));
				const FEdGraphPinType T = P->PinType;
				const FName C = T.PinCategory;
				auto Conv = [&](UClass* Lib, const TCHAR* FnName, const TCHAR* Arg) -> UEdGraphPin* {
					UFunction* F = Lib->FindFunctionByName(FnName);
					if (!F) return SvLit(TEXT("?"));
					UK2Node_CallFunction* N = MakeCall(Graph, F);
					if (!Schema->TryCreateConnection(P, FindPinCI(N, Arg, EGPD_Input))) return SvLit(TEXT("?"));
					return SvOut(N);
				};
				if (T.IsArray())
				{
					UK2Node_CallArrayFunction* Len = MakeArrayFn(TEXT("Array_Length"));
					if (!Schema->TryCreateConnection(P, FindPinCI(Len, TEXT("TargetArray"), EGPD_Input))) return SvLit(TEXT("[?]"));
					UK2Node_CallFunction* I2S = SvFn(UKismetStringLibrary::StaticClass(), TEXT("Conv_IntToString"));
					Schema->TryCreateConnection(SvOut(Len), FindPinCI(I2S, TEXT("InInt"), EGPD_Input));
					return SvCat(SvCat(SvLit(TEXT("[")), SvOut(I2S)), SvLit(TEXT("]")));
				}
				if (T.IsSet() || T.IsMap()) return SvLit(TEXT("{set/map}"));
				if (C == UEdGraphSchema_K2::PC_String) return P;
				if (C == UEdGraphSchema_K2::PC_Text) return Conv(UKismetTextLibrary::StaticClass(), TEXT("Conv_TextToString"), TEXT("InText"));
				if (C == UEdGraphSchema_K2::PC_Name) return Conv(UKismetStringLibrary::StaticClass(), TEXT("Conv_NameToString"), TEXT("InName"));
				if (C == UEdGraphSchema_K2::PC_Int) return Conv(UKismetStringLibrary::StaticClass(), TEXT("Conv_IntToString"), TEXT("InInt"));
				if (C == UEdGraphSchema_K2::PC_Int64) return Conv(UKismetStringLibrary::StaticClass(), TEXT("Conv_Int64ToString"), TEXT("InInt"));
				if (C == UEdGraphSchema_K2::PC_Real) return Conv(UKismetStringLibrary::StaticClass(), TEXT("Conv_DoubleToString"), TEXT("InDouble"));
				if (C == UEdGraphSchema_K2::PC_Boolean) return Conv(UKismetStringLibrary::StaticClass(), TEXT("Conv_BoolToString"), TEXT("InBool"));
				if (C == UEdGraphSchema_K2::PC_Byte && !T.PinSubCategoryObject.IsValid()) return Conv(UKismetStringLibrary::StaticClass(), TEXT("Conv_ByteToString"), TEXT("InByte"));
				if (C == UEdGraphSchema_K2::PC_Byte || C == UEdGraphSchema_K2::PC_Enum)
				{
					UK2Node_CallFunction* N = MakeCall(Graph, UKismetStringLibrary::StaticClass()->FindFunctionByName(TEXT("Conv_ByteToString")));
					if (Schema->TryCreateConnection(P, FindPinCI(N, TEXT("InByte"), EGPD_Input))) return SvCat(SvLit(TEXT("enum#")), SvOut(N));
					return SvLit(TEXT("<enum>"));
				}
				if (C == UEdGraphSchema_K2::PC_Object) return Conv(UKismetSystemLibrary::StaticClass(), TEXT("GetObjectName"), TEXT("Object"));
				if (C == UEdGraphSchema_K2::PC_SoftObject) return Conv(UKismetSystemLibrary::StaticClass(), TEXT("Conv_SoftObjectReferenceToString"), TEXT("SoftObjectReference"));
				if (C == UEdGraphSchema_K2::PC_Class) return Conv(UKismetSystemLibrary::StaticClass(), TEXT("GetClassDisplayName"), TEXT("Class"));
				if (C == UEdGraphSchema_K2::PC_Struct)
				{
					UScriptStruct* S = Cast<UScriptStruct>(T.PinSubCategoryObject.Get());
					if (S == TBaseStructure<FVector>::Get()) return Conv(UKismetStringLibrary::StaticClass(), TEXT("Conv_VectorToString"), TEXT("InVec"));
					if (!S || Depth > 1 || S->HasMetaData(TEXT("HasNativeBreak")) || !UEdGraphSchema_K2::IsAllowableBlueprintVariableType(S, false))
					{
						return SvLit(FString::Printf(TEXT("<%s>"), S ? *S->GetName() : TEXT("?")));
					}
					UK2Node_BreakStruct* BN = NewObject<UK2Node_BreakStruct>(Graph);
					BN->StructType = S;
					Graph->AddNode(BN, false, false);
					BN->CreateNewGuid();
					BN->PostPlacedNewNode();
					BN->AllocateDefaultPins();
					UEdGraphPin* In = nullptr;
					for (UEdGraphPin* BPin : BN->Pins) { if (BPin && BPin->Direction == EGPD_Input && BPin->PinType.PinCategory != UEdGraphSchema_K2::PC_Exec) { In = BPin; break; } }
					if (!In || !Schema->TryCreateConnection(P, In)) return SvLit(FString::Printf(TEXT("<%s nobreak>"), *S->GetName()));
					UEdGraphPin* Line = SvLit(TEXT("{"));
					int32 Shown = 0;
					TArray<UEdGraphPin*> Outs;
					for (UEdGraphPin* Out : BN->Pins) { if (Out && Out->Direction == EGPD_Output && !Out->bHidden) Outs.Add(Out); }
					for (UEdGraphPin* Out : Outs)
					{
						if (++Shown > 24) { Line = SvCat(Line, SvLit(TEXT(" ..."))); break; }
						Line = SvCat(Line, SvLit(FString::Printf(TEXT("%s%s="), Shown > 1 ? TEXT(" ") : TEXT(""), *Out->PinName.ToString())));
						Line = SvCat(Line, SvStr(Out, Depth + 1));
					}
					return SvCat(Line, SvLit(TEXT("}")));
				}
				return SvLit(FString::Printf(TEXT("?%s"), *C.ToString()));
			};
			auto SvPureCast = [&](UEdGraphPin* Obj, UClass* To) -> UEdGraphPin* {
				UK2Node_DynamicCast* Cst = NewObject<UK2Node_DynamicCast>(Graph);
				Cst->TargetType = To;
				Graph->AddNode(Cst, false, false);
				Cst->CreateNewGuid();
				Cst->PostPlacedNewNode();
				Cst->SetPurity(true);
				Cst->AllocateDefaultPins();
				Schema->TryCreateConnection(Obj, FindPinCI(Cst, UEdGraphSchema_K2::PN_ObjectToCast.ToString(), EGPD_Input));
				for (UEdGraphPin* P : Cst->Pins) { if (P && P->Direction == EGPD_Output && P->PinType.PinCategory == UEdGraphSchema_K2::PC_Object) return P; }
				return nullptr;
			};
			auto SvBranch = [&](UEdGraphPin*& Exec, UEdGraphPin* Cond, TFunctionRef<void(UEdGraphPin*&)> Body) {
				UK2Node_IfThenElse* Br = MakeBranch();
				Schema->TryCreateConnection(Cond, Br->GetConditionPin());
				Exec->MakeLinkTo(Br->GetExecPin());
				UEdGraphPin* Then = Br->GetThenPin();
				Body(Then);
				UK2Node_VariableSet* M = MakeMergeSink();
				UEdGraphPin* MIn = FindPinCI(M, UEdGraphSchema_K2::PN_Execute.ToString(), EGPD_Input);
				Then->MakeLinkTo(MIn);
				Br->GetElsePin()->MakeLinkTo(MIn);
				Exec = FindPinCI(M, UEdGraphSchema_K2::PN_Then.ToString(), EGPD_Output);
			};
			auto SvAnd = [&](UEdGraphPin* A, UEdGraphPin* B) -> UEdGraphPin* {
				UK2Node_CallFunction* N = SvFn(UKismetMathLibrary::StaticClass(), TEXT("BooleanAND"));
				Schema->TryCreateConnection(A, FindPinCI(N, TEXT("A"), EGPD_Input));
				Schema->TryCreateConnection(B, FindPinCI(N, TEXT("B"), EGPD_Input));
				return SvOut(N);
			};
			auto SvNot = [&](UEdGraphPin* A) -> UEdGraphPin* {
				UK2Node_CallFunction* N = SvFn(UKismetMathLibrary::StaticClass(), TEXT("Not_PreBool"));
				Schema->TryCreateConnection(A, FindPinCI(N, TEXT("A"), EGPD_Input));
				return SvOut(N);
			};
			auto SvIntIs = [&](UEdGraphPin* A, const TCHAR* Op, int32 B) -> UEdGraphPin* {
				UK2Node_CallFunction* N = SvFn(UKismetMathLibrary::StaticClass(), Op);
				Schema->TryCreateConnection(A, FindPinCI(N, TEXT("A"), EGPD_Input));
				Schema->TrySetDefaultValue(*FindPinCI(N, TEXT("B"), EGPD_Input), FString::FromInt(B));
				return SvOut(N);
			};
			// Case-insensitive text compare of a name or string pin against a literal.
			auto SvNameIs = [&](UEdGraphPin* NameOrStr, const TCHAR* Value) -> UEdGraphPin* {
				UK2Node_CallFunction* N = SvFn(UKismetStringLibrary::StaticClass(), TEXT("EqualEqual_StriStri"));
				Schema->TryCreateConnection(SvStr(NameOrStr, 0), FindPinCI(N, TEXT("A"), EGPD_Input));
				Schema->TrySetDefaultValue(*FindPinCI(N, TEXT("B"), EGPD_Input), Value);
				return SvOut(N);
			};
			auto SvSetBool = [&](UEdGraphPin*& Exec, const TCHAR* Var, bool bValue) {
				UK2Node_VariableSet* S = MakeVarSet(Var);
				Schema->TrySetDefaultValue(*FindPinCI(S, Var, EGPD_Input), bValue ? TEXT("true") : TEXT("false"));
				LinkExec(Exec, S);
			};
			auto SvLog = [&](UEdGraphPin*& Exec, const FString& Prefix, UEdGraphPin* Line) {
				EmitLogPin(Graph, Schema, ModApiClass, Exec, SApi, SSelf, FString(TEXT("[RoyalClaws] SilverProbe ")) + Prefix, Line);
			};
			auto SvLogText = [&](UEdGraphPin*& Exec, const FString& Msg) {
				EmitLog(Graph, Schema, ModApiClass, Exec, SApi, SSelf, FString(TEXT("[RoyalClaws] SilverProbe ")) + Msg);
			};
			// Sets every input pin of a call that is a name, string or integer: names/strings to "silver", integers to Count.
			FString SvKey = SilverId;  // the resource key SvFillParams writes (the favour probe swaps it for a moment)
			auto SvFillParams = [&](UK2Node_CallFunction* N, int32 Count) {
				for (UEdGraphPin* P : N->Pins)
				{
					if (!P || P->Direction != EGPD_Input || P->LinkedTo.Num() > 0 || P->PinName == UEdGraphSchema_K2::PN_Self) continue;
					const FName PC = P->PinType.PinCategory;
					if (PC == UEdGraphSchema_K2::PC_Name || PC == UEdGraphSchema_K2::PC_String) Schema->TrySetDefaultValue(*P, SvKey);
					else if (PC == UEdGraphSchema_K2::PC_Int || PC == UEdGraphSchema_K2::PC_Int64) Schema->TrySetDefaultValue(*P, FString::FromInt(Count));
					else if (PC == UEdGraphSchema_K2::PC_Object && (P->PinName.ToString().Contains(TEXT("World")) || P->PinName.ToString().Contains(TEXT("Context")))) Schema->TryCreateConnection(SSelf, P);  // GetResourceDefCopy/GetResourceCategory call it "Context": left empty, the game crashed on a null context
				}
			};
			// A function's first output data pin (its return value or first out parameter).
			auto SvFirstOut = [&](UK2Node_CallFunction* N) -> UEdGraphPin* {
				if (UEdGraphPin* R = N->FindPin(UEdGraphSchema_K2::PN_ReturnValue, EGPD_Output)) return R;
				for (UEdGraphPin* P : N->Pins) { if (P && P->Direction == EGPD_Output && P->PinType.PinCategory != UEdGraphSchema_K2::PC_Exec) return P; }
				return nullptr;
			};

			// Pass counter: pass 1 and every 10th log the resource; pass 2 does the one-off actions.
			{
				UK2Node_CallFunction* Add = SvFn(UKismetMathLibrary::StaticClass(), TEXT("Add_IntInt"));
				Schema->TryCreateConnection(MakeVarGet(TEXT("SilverProbePass")), FindPinCI(Add, TEXT("A"), EGPD_Input));
				Schema->TrySetDefaultValue(*FindPinCI(Add, TEXT("B"), EGPD_Input), TEXT("1"));
				UK2Node_VariableSet* S = MakeVarSet(TEXT("SilverProbePass"));
				Schema->TryCreateConnection(SvOut(Add), FindPinCI(S, TEXT("SilverProbePass"), EGPD_Input));
				LinkExec(SExec, S);
			}
			UK2Node_CallFunction* Mod10 = SvFn(UKismetMathLibrary::StaticClass(), TEXT("Percent_IntInt"));
			Schema->TryCreateConnection(MakeVarGet(TEXT("SilverProbePass")), FindPinCI(Mod10, TEXT("A"), EGPD_Input));
			Schema->TrySetDefaultValue(*FindPinCI(Mod10, TEXT("B"), EGPD_Input), TEXT("10"));
			UEdGraphPin* IsLogPass = SvIntIs(SvOut(Mod10), TEXT("EqualEqual_IntInt"), 1);

			// --- 1. The game's view of silver ---
			UClass* GameInstClass = SvFindClass(TEXT("ArcoGameInstance"));
			UFunction* DefFn = GameInstClass ? GameInstClass->FindFunctionByName(TEXT("GetResourceDefCopy")) : nullptr;
			UFunction* CatFn = GameInstClass ? GameInstClass->FindFunctionByName(TEXT("GetResourceCategory")) : nullptr;
			UClass* BankClass = SvFindClass(TEXT("PlayerBank"));
			UFunction* CountFn = BankClass ? BankClass->FindFunctionByName(TEXT("GetResourceCount")) : nullptr;
			UE_LOG(LogRoyalClawsBuild, Display, TEXT("[SilverProbe] ArcoGameInstance=%s GetResourceDefCopy=%s GetResourceCategory=%s PlayerBank=%s GetResourceCount=%s"),
				GameInstClass ? *GameInstClass->GetPathName() : TEXT("missing"), DefFn ? *DescribeFunction(DefFn) : TEXT("missing"),
				CatFn ? *DescribeFunction(CatFn) : TEXT("missing"), BankClass ? *BankClass->GetPathName() : TEXT("missing"),
				CountFn ? *DescribeFunction(CountFn) : TEXT("missing"));
			// How to reach the PlayerBank: any function (static, or on ArcoSystems / the game instance) or ArcoSystems
			// property that returns one. Every candidate is logged; the first usable one is wired.
			UFunction* BankGetter = nullptr;
			FObjectProperty* BankProp = nullptr;
			if (BankClass)
			{
				for (TObjectIterator<UClass> It; It; ++It)
				{
					for (TFieldIterator<UFunction> FIt(*It, EFieldIteratorFlags::ExcludeSuper); FIt; ++FIt)
					{
						FObjectProperty* Ret = CastField<FObjectProperty>(FIt->GetReturnProperty());
						if (!Ret || !Ret->PropertyClass || !Ret->PropertyClass->IsChildOf(BankClass)) continue;
						UE_LOG(LogRoyalClawsBuild, Display, TEXT("[SilverProbe] bank getter candidate %s"), *DescribeFunction(*FIt));
						if (BankGetter) continue;
						const bool bStatic = FIt->HasAnyFunctionFlags(FUNC_Static);
						const bool bOnKnown = (*It == ArcoSystemsClass) || (GameInstClass && *It == GameInstClass);
						int32 NonCtxParams = 0;
						for (TFieldIterator<FProperty> PIt(*FIt); PIt && PIt->HasAnyPropertyFlags(CPF_Parm); ++PIt)
						{
							if (PIt->HasAnyPropertyFlags(CPF_ReturnParm)) continue;
							if (!(CastField<FObjectProperty>(*PIt) && PIt->GetName().Contains(TEXT("World")))) ++NonCtxParams;
						}
						if (NonCtxParams == 0 && (bStatic || bOnKnown) && FIt->HasAnyFunctionFlags(FUNC_BlueprintCallable | FUNC_BlueprintPure)) BankGetter = *FIt;
					}
				}
				for (TFieldIterator<FObjectProperty> PIt(ArcoSystemsClass); PIt; ++PIt)
				{
					if (PIt->PropertyClass && PIt->PropertyClass->IsChildOf(BankClass))
					{
						UE_LOG(LogRoyalClawsBuild, Display, TEXT("[SilverProbe] ArcoSystems bank property %s (%s) visible=%d"), *PIt->GetName(), *static_cast<FProperty*>(*PIt)->GetCPPType(),
							PIt->HasAnyPropertyFlags(CPF_BlueprintVisible) ? 1 : 0);
						if (!BankProp) BankProp = *PIt;
					}
				}
			}
			UE_LOG(LogRoyalClawsBuild, Display, TEXT("[SilverProbe] bank getter=%s property=%s"), BankGetter ? *DescribeFunction(BankGetter) : TEXT("none"),
				BankProp ? *BankProp->GetName() : TEXT("none"));

			// Wires the bank read on Exec and returns the silver count pin, or nullptr.
			auto SvBankCount = [&](UEdGraphPin*& Exec) -> UEdGraphPin* {
				if (!CountFn) return nullptr;
				UEdGraphPin* BankPin = nullptr;
				UEdGraphPin* SysPin = nullptr;
				if ((BankGetter && BankGetter->GetOwnerClass() == ArcoSystemsClass && !BankGetter->HasAnyFunctionFlags(FUNC_Static)) || (!BankGetter && BankProp))
				{
					UK2Node_CallFunction* GetSys = SvFn(UGameplayStatics::StaticClass(), TEXT("GetActorOfClass"));
					Schema->TryCreateConnection(SSelf, FindPinCI(GetSys, TEXT("WorldContextObject"), EGPD_Input));
					FindPinCI(GetSys, TEXT("ActorClass"), EGPD_Input)->DefaultObject = ArcoSystemsClass;
					if (GetSys->FindPin(UEdGraphSchema_K2::PN_Execute)) LinkExec(Exec, GetSys);
					SysPin = SvPureCast(SvOut(GetSys), ArcoSystemsClass);
				}
				if (BankGetter)
				{
					UK2Node_CallFunction* G = MakeCall(Graph, BankGetter);
					if (UEdGraphPin* Self = G->FindPin(UEdGraphSchema_K2::PN_Self, EGPD_Input))
					{
						if (SysPin) Schema->TryCreateConnection(SysPin, Self);
						else if (GameInstClass && BankGetter->GetOwnerClass() == GameInstClass)
						{
							UK2Node_CallFunction* GI = SvFn(UGameplayStatics::StaticClass(), TEXT("GetGameInstance"));
							Schema->TryCreateConnection(SSelf, FindPinCI(GI, TEXT("WorldContextObject"), EGPD_Input));
							Schema->TryCreateConnection(SvPureCast(SvOut(GI), GameInstClass), Self);
						}
					}
					SvFillParams(G, 0);
					if (G->FindPin(UEdGraphSchema_K2::PN_Execute)) LinkExec(Exec, G);
					BankPin = SvOut(G);
				}
				else if (BankProp && SysPin)
				{
					BankProp->SetPropertyFlags(CPF_BlueprintVisible | CPF_BlueprintReadOnly | CPF_NativeAccessSpecifierPublic);
					BankProp->ClearPropertyFlags(CPF_NativeAccessSpecifierPrivate | CPF_NativeAccessSpecifierProtected);
					BankProp->SetMetaData(TEXT("AllowPrivateAccess"), TEXT("true"));
					UK2Node_VariableGet* N = NewObject<UK2Node_VariableGet>(Graph);
					N->VariableReference.SetExternalMember(BankProp->GetFName(), ArcoSystemsClass);
					Graph->AddNode(N, false, false);
					N->CreateNewGuid();
					N->PostPlacedNewNode();
					N->AllocateDefaultPins();
					if (UEdGraphPin* Self = N->FindPin(UEdGraphSchema_K2::PN_Self, EGPD_Input)) Schema->TryCreateConnection(SysPin, Self);
					BankPin = N->FindPin(BankProp->GetFName(), EGPD_Output);
				}
				if (!BankPin) return nullptr;
				UK2Node_CallFunction* Cnt = MakeCall(Graph, CountFn);
				Schema->TryCreateConnection(BankPin, Cnt->FindPin(UEdGraphSchema_K2::PN_Self, EGPD_Input));
				SvFillParams(Cnt, 0);
				if (Cnt->FindPin(UEdGraphSchema_K2::PN_Execute)) LinkExec(Exec, Cnt);
				return SvFirstOut(Cnt);
			};

			SvBranch(SExec, IsLogPass, [&](UEdGraphPin*& LExec) {
				UEdGraphPin* Line = SvCat(SvLit(TEXT("pass=")), SvStr(MakeVarGet(TEXT("SilverProbePass")), 0));
				if (GameInstClass && (DefFn || CatFn))
				{
					UK2Node_CallFunction* GI = SvFn(UGameplayStatics::StaticClass(), TEXT("GetGameInstance"));
					Schema->TryCreateConnection(SSelf, FindPinCI(GI, TEXT("WorldContextObject"), EGPD_Input));
					UEdGraphPin* GIPin = SvPureCast(SvOut(GI), GameInstClass);
					for (UFunction* F : { DefFn, CatFn })
					{
						if (!F) continue;
						UK2Node_CallFunction* N = MakeCall(Graph, F);
						Schema->TryCreateConnection(GIPin, N->FindPin(UEdGraphSchema_K2::PN_Self, EGPD_Input));
						SvFillParams(N, 0);
						if (N->FindPin(UEdGraphSchema_K2::PN_Execute)) LinkExec(LExec, N);
						// Every output (the return value and any out parameters), so an out-param struct is seen too.
						for (UEdGraphPin* P : N->Pins)
						{
							if (P && P->Direction == EGPD_Output && P->PinType.PinCategory != UEdGraphSchema_K2::PC_Exec)
							{
								Line = SvCat(Line, SvCat(SvLit(FString::Printf(TEXT(" %s.%s="), *F->GetName(), *P->PinName.ToString())), SvStr(P, 0)));
							}
						}
					}
				}
				if (UEdGraphPin* Cnt = SvBankCount(LExec)) Line = SvCat(Line, SvCat(SvLit(TEXT(" bank=")), SvStr(Cnt, 0)));
				else Line = SvCat(Line, SvLit(TEXT(" bank=?")));
				SvLog(LExec, TEXT(""), Line);
			});

			UEdGraphPin* IsActPass = SvIntIs(MakeVarGet(TEXT("SilverProbePass")), TEXT("EqualEqual_IntInt"), 2);

			// --- 2. The game's cheat command: Arco_GiveResource on the play controller ---
			UClass* PcPlayClass = SvFindClass(TEXT("PlayerController_Play"));
			UFunction* GiveFn = PcPlayClass ? PcPlayClass->FindFunctionByName(TEXT("Arco_GiveResource")) : nullptr;
			UE_LOG(LogRoyalClawsBuild, Display, TEXT("[SilverProbe] PlayerController_Play=%s Arco_GiveResource=%s exec=%d"),
				PcPlayClass ? *PcPlayClass->GetPathName() : TEXT("missing"), GiveFn ? *DescribeFunction(GiveFn) : TEXT("missing"),
				GiveFn && GiveFn->HasAnyFunctionFlags(FUNC_Exec) ? 1 : 0);
			// Give call dropped after build 3: the cook refuses exec-only functions in a Blueprint ("should not be called from a Blueprint").
			constexpr bool bSilverGive = false;
			if (bSilverGive && GiveFn)
			{
				// Exec (console) functions are not BlueprintCallable; the flag is an editor-time rule on the stand-in only.
				GiveFn->FunctionFlags |= FUNC_BlueprintCallable;
				SvBranch(SExec, IsActPass, [&](UEdGraphPin*& GExec) {
					UK2Node_CallFunction* GetPc = SvFn(UGameplayStatics::StaticClass(), TEXT("GetPlayerController"));
					Schema->TryCreateConnection(SSelf, FindPinCI(GetPc, TEXT("WorldContextObject"), EGPD_Input));
					Schema->TrySetDefaultValue(*FindPinCI(GetPc, TEXT("PlayerIndex"), EGPD_Input), TEXT("0"));
					UEdGraphPin* PcPin = SvPureCast(SvOut(GetPc), PcPlayClass);
					SvBranch(GExec, EmitIsValid(Graph, Schema, PcPin), [&](UEdGraphPin*& VExec) {
						SvLogText(VExec, TEXT("give: calling Arco_GiveResource(silver, 5)"));
						UK2Node_CallFunction* Give = MakeCall(Graph, GiveFn);
						Schema->TryCreateConnection(PcPin, Give->FindPin(UEdGraphSchema_K2::PN_Self, EGPD_Input));
						SvFillParams(Give, 5);
						LinkExec(VExec, Give);
						UEdGraphPin* Line = SvLit(TEXT("give: returned"));
						if (UEdGraphPin* Cnt = SvBankCount(VExec)) Line = SvCat(Line, SvCat(SvLit(TEXT(" bank=")), SvStr(Cnt, 0)));
						SvLog(VExec, TEXT(""), Line);
					});
				});
			}

			// --- 3. Islands: add silver to one island's live offered items ---
			UClass* IslandClass = SvFindClass(TEXT("NauticalIsland"));
			FProperty* IslStateProp = IslandClass ? FindFProperty<FProperty>(IslandClass, TEXT("state")) : nullptr;
			FStructProperty* IslStateStructProp = CastField<FStructProperty>(IslStateProp);
			UScriptStruct* IslStateStruct = IslStateStructProp ? IslStateStructProp->Struct : nullptr;
			UE_LOG(LogRoyalClawsBuild, Display, TEXT("[SilverProbe] NauticalIsland=%s state=%s struct=%s"), IslandClass ? *IslandClass->GetPathName() : TEXT("missing"),
				IslStateProp ? *IslStateProp->GetCPPType() : TEXT("missing"), IslStateStruct ? *IslStateStruct->GetName() : TEXT("missing"));
			// Island write dropped after build 2: the cook rejects writing NauticalIsland.state from a Blueprint ("not blueprint
			// writable", Make node pins missing), whatever the builder-side flags say.
			constexpr bool bSilverIslandWrite = false;
			if (bSilverIslandWrite && IslandClass && IslStateStruct)
			{
				// Open the state for reading and writing (Blueprint visible, not read-only), and each member so a Make
				// node has a pin for every one: a member without a pin would be reset to its default by the write.
				IslStateProp->SetPropertyFlags(CPF_BlueprintVisible | CPF_NativeAccessSpecifierPublic);
				IslStateProp->ClearPropertyFlags(CPF_BlueprintReadOnly | CPF_NativeAccessSpecifierPrivate | CPF_NativeAccessSpecifierProtected);
				IslStateProp->SetMetaData(TEXT("AllowPrivateAccess"), TEXT("true"));
				IslStateStruct->SetMetaData(TEXT("BlueprintType"), TEXT("true"));
				int32 NoPin = 0;
				for (TFieldIterator<FProperty> It(IslStateStruct); It; ++It)
				{
					FEdGraphPinType PT;
					if (!Schema->ConvertPropertyToPinType(*It, PT)) { ++NoPin; UE_LOG(LogRoyalClawsBuild, Warning, TEXT("[SilverProbe] state member %s has no pin type"), *It->GetName()); continue; }
					It->SetPropertyFlags(CPF_BlueprintVisible | CPF_NativeAccessSpecifierPublic);
					It->ClearPropertyFlags(CPF_BlueprintReadOnly | CPF_NativeAccessSpecifierPrivate | CPF_NativeAccessSpecifierProtected);
					It->SetMetaData(TEXT("AllowPrivateAccess"), TEXT("true"));
				}
				UE_LOG(LogRoyalClawsBuild, Display, TEXT("[SilverProbe] state members without a pin type: %d%s"), NoPin, NoPin ? TEXT(" (island write skipped)") : TEXT(""));

				auto GetState = [&](UEdGraphPin* IslObj) -> UEdGraphPin* {
					UK2Node_VariableGet* N = NewObject<UK2Node_VariableGet>(Graph);
					N->VariableReference.SetExternalMember(IslStateProp->GetFName(), IslandClass);
					Graph->AddNode(N, false, false);
					N->CreateNewGuid();
					N->PostPlacedNewNode();
					N->AllocateDefaultPins();
					if (UEdGraphPin* Self = N->FindPin(UEdGraphSchema_K2::PN_Self, EGPD_Input)) Schema->TryCreateConnection(IslObj, Self);
					return N->FindPin(IslStateProp->GetFName(), EGPD_Output);
				};
				auto BreakState = [&](UEdGraphPin* StatePin) -> UK2Node_BreakStruct* {
					UK2Node_BreakStruct* BN = NewObject<UK2Node_BreakStruct>(Graph);
					BN->StructType = IslStateStruct;
					Graph->AddNode(BN, false, false);
					BN->CreateNewGuid();
					BN->PostPlacedNewNode();
					BN->AllocateDefaultPins();
					for (UEdGraphPin* P : BN->Pins) { if (P && P->Direction == EGPD_Input && P->PinType.PinCategory != UEdGraphSchema_K2::PC_Exec) { Schema->TryCreateConnection(StatePin, P); break; } }
					return BN;
				};
				auto Member = [&](UK2Node_BreakStruct* BN, const TCHAR* Name) -> UEdGraphPin* { return FindPinCI(BN, Name, EGPD_Output); };
				auto HasSilver = [&](UEdGraphPin* NameArr) -> UEdGraphPin* {
					UK2Node_CallArrayFunction* Has = MakeArrayFn(TEXT("Array_Contains"));
					Schema->TryCreateConnection(NameArr, FindPinCI(Has, TEXT("TargetArray"), EGPD_Input));
					Schema->TrySetDefaultValue(*FindPinCI(Has, TEXT("ItemToFind"), EGPD_Input), SilverId);
					return SvOut(Has);
				};
				auto IslandLine = [&](UEdGraphPin* IslObj, UK2Node_BreakStruct* BN) -> UEdGraphPin* {
					UK2Node_CallFunction* Loc = SvFn(AActor::StaticClass(), TEXT("K2_GetActorLocation"));
					Schema->TryCreateConnection(IslObj, FindPinCI(Loc, UEdGraphSchema_K2::PN_Self.ToString(), EGPD_Input));
					UEdGraphPin* Line = SvCat(SvLit(TEXT("name=")), SvStr(Member(BN, TEXT("DisplayName")), 0));
					Line = SvCat(Line, SvCat(SvLit(TEXT(" faction=")), SvStr(Member(BN, TEXT("faction")), 0)));
					Line = SvCat(Line, SvCat(SvLit(TEXT(" personality=")), SvStr(Member(BN, TEXT("personalityId")), 0)));
					Line = SvCat(Line, SvCat(SvLit(TEXT(" offered=")), SvStr(Member(BN, TEXT("offeredItems")), 0)));
					Line = SvCat(Line, SvCat(SvLit(TEXT(" desired=")), SvStr(Member(BN, TEXT("desiredItems")), 0)));
					Line = SvCat(Line, SvCat(SvLit(TEXT(" margin=")), SvStr(Member(BN, TEXT("profitMargin")), 0)));
					Line = SvCat(Line, SvCat(SvLit(TEXT(" volume=")), SvStr(Member(BN, TEXT("offerVolume")), 0)));
					return SvCat(Line, SvCat(SvLit(TEXT(" loc=")), SvStr(SvOut(Loc), 0)));
				};

				SvBranch(SExec, IsActPass, [&](UEdGraphPin*& IExec) {
					UK2Node_CallFunction* GetAllIsl = SvFn(UGameplayStatics::StaticClass(), TEXT("GetAllActorsOfClass"));
					Schema->TryCreateConnection(SSelf, FindPinCI(GetAllIsl, TEXT("WorldContextObject"), EGPD_Input));
					FindPinCI(GetAllIsl, TEXT("ActorClass"), EGPD_Input)->DefaultObject = IslandClass;
					LinkExec(IExec, GetAllIsl);
					UK2Node_VariableSet* SetIsl = MakeVarSet(TEXT("SilverIslands"));
					Schema->TryCreateConnection(FindPinCI(GetAllIsl, TEXT("OutActors"), EGPD_Output), FindPinCI(SetIsl, TEXT("SilverIslands"), EGPD_Input));
					LinkExec(IExec, SetIsl);
					SvSetBool(IExec, TEXT("bSilverIslandDone"), false);

					// Loop 1: islands that already offer silver (written in an earlier session and kept by the save).
					EmitForEachVarArray(IExec, TEXT("SilverIslands"), TEXT("SilverIslIdx"), [&](UEdGraphPin*& LExec, UEdGraphPin* IslPin) {
						UEdGraphPin* Isl = SvPureCast(IslPin, IslandClass);
						UK2Node_BreakStruct* BN = BreakState(GetState(Isl));
						SvBranch(LExec, HasSilver(Member(BN, TEXT("offeredItems"))), [&](UEdGraphPin*& HExec) {
							SvSetBool(HExec, TEXT("bSilverIslandDone"), true);
							SvLog(HExec, TEXT("island already offers silver: "), IslandLine(Isl, BN));
						});
					});

					// Loop 2 (none found): add silver to the first known, traded island that is not the player's or the Claws'.
					if (NoPin == 0)
					{
						SvBranch(IExec, SvNot(MakeVarGet(TEXT("bSilverIslandDone"))), [&](UEdGraphPin*& AExec) {
							EmitForEachVarArray(AExec, TEXT("SilverIslands"), TEXT("SilverIslIdx"), [&](UEdGraphPin*& LExec, UEdGraphPin* IslPin) {
								UEdGraphPin* Isl = SvPureCast(IslPin, IslandClass);
								UK2Node_BreakStruct* BN = BreakState(GetState(Isl));
								UEdGraphPin* Ok = SvNot(MakeVarGet(TEXT("bSilverIslandDone")));
								Ok = SvAnd(Ok, Member(BN, TEXT("isKnownIsland")));
								Ok = SvAnd(Ok, SvNot(SvNameIs(Member(BN, TEXT("faction")), TEXT("Player"))));
								Ok = SvAnd(Ok, SvNot(SvNameIs(Member(BN, TEXT("faction")), TEXT("claw"))));
								Ok = SvAnd(Ok, SvNot(SvNameIs(Member(BN, TEXT("personalityId")), TEXT("None"))));
								SvBranch(LExec, Ok, [&](UEdGraphPin*& WExec) {
									SvLog(WExec, TEXT("island before: "), IslandLine(Isl, BN));
									UK2Node_VariableSet* CopyItems = MakeVarSet(TEXT("SilverItems"));
									Schema->TryCreateConnection(Member(BN, TEXT("offeredItems")), FindPinCI(CopyItems, TEXT("SilverItems"), EGPD_Input));
									LinkExec(WExec, CopyItems);
									UK2Node_CallArrayFunction* AddItem = MakeArrayFn(TEXT("Array_Add"));
									Schema->TryCreateConnection(MakeVarGet(TEXT("SilverItems")), FindPinCI(AddItem, TEXT("TargetArray"), EGPD_Input));
									Schema->TrySetDefaultValue(*FindPinCI(AddItem, TEXT("NewItem"), EGPD_Input), SilverId);
									LinkExec(WExec, AddItem);
									// Make a new state from every member of the old one, with the longer offered list.
									UK2Node_MakeStruct* MS = NewObject<UK2Node_MakeStruct>(Graph);
									MS->StructType = IslStateStruct;
									MS->bMadeAfterOverridePinRemoval = true;
									Graph->AddNode(MS, false, false);
									MS->CreateNewGuid();
									MS->PostPlacedNewNode();
									MS->AllocateDefaultPins();
									int32 Wired = 0, Inputs = 0;
									for (UEdGraphPin* In : MS->Pins)
									{
										if (!In || In->Direction != EGPD_Input || In->PinType.PinCategory == UEdGraphSchema_K2::PC_Exec) continue;
										++Inputs;
										UEdGraphPin* Src = In->PinName == FName(TEXT("offeredItems")) ? MakeVarGet(TEXT("SilverItems")) : FindPinCI(BN, In->PinName.ToString(), EGPD_Output);
										if (Src && Schema->TryCreateConnection(Src, In)) ++Wired;
										else UE_LOG(LogRoyalClawsBuild, Warning, TEXT("[SilverProbe] make state: member %s not wired"), *In->PinName.ToString());
									}
									UE_LOG(LogRoyalClawsBuild, Display, TEXT("[SilverProbe] make state: %d of %d members wired"), Wired, Inputs);
									UK2Node_VariableSet* SetState = NewObject<UK2Node_VariableSet>(Graph);
									SetState->VariableReference.SetExternalMember(IslStateProp->GetFName(), IslandClass);
									Graph->AddNode(SetState, false, false);
									SetState->CreateNewGuid();
									SetState->PostPlacedNewNode();
									SetState->AllocateDefaultPins();
									Schema->TryCreateConnection(Isl, SetState->FindPin(UEdGraphSchema_K2::PN_Self, EGPD_Input));
									UEdGraphPin* MSOut = nullptr;
									for (UEdGraphPin* P : MS->Pins) { if (P && P->Direction == EGPD_Output) { MSOut = P; break; } }
									Schema->TryCreateConnection(MSOut, SetState->FindPin(IslStateProp->GetFName(), EGPD_Input));
									LinkExec(WExec, SetState);
									SvSetBool(WExec, TEXT("bSilverIslandDone"), true);
									// Read the state back from the island to confirm the write took.
									UK2Node_BreakStruct* After = BreakState(GetState(Isl));
									UEdGraphPin* Line = SvCat(IslandLine(Isl, After), SvCat(SvLit(TEXT(" hasSilver=")), SvStr(HasSilver(Member(After, TEXT("offeredItems"))), 0)));
									SvLog(WExec, TEXT("island after: "), Line);
								});
							});
							SvBranch(AExec, SvNot(MakeVarGet(TEXT("bSilverIslandDone"))), [&](UEdGraphPin*& NExec) {
								SvLogText(NExec, TEXT("island: no known traded island found to add silver to"));
							});
						});
					}
				});
			}

			// --- 4. Own quest and favour probe (test build only): mod-added letters and quests, started by the mod ---
			// The rows come from startup.txt (scripts/own_quest_probe_data.py and favour_probe_data.py: every column copied
			// from a vanilla row first). Pass 1 and every 10th pass log each Claw's hidden favour and, per quest, whether the
			// game knows it, whether the quest tracker has started it and whether it is active (started but not active =
			// refused or finished). From pass 2 one quest a pass is started with the game's dev_startQuest HUD action, only if
			// the tracker has not started it. Calls are wired only if Blueprint-callable and properties only if
			// Blueprint-visible: the cook rejects anything else.
			{
				struct FOqQuest { const TCHAR* Key; int32 Pass; };
				const FOqQuest OqQuests[] = {
					{ TEXT("quest.rc.probe.v2"), 2 }, { TEXT("quest.rc.persiana.v2"), 3 }, { TEXT("quest.rc.recon.v2"), 4 }, { TEXT("quest.rc.smuggle.v2"), 5 }, { TEXT("quest.rc.recon2.v2"), 6 } };
				const TCHAR* OqFavours[] = { TEXT("rc_favour_persiana"), TEXT("rc_favour_birman"), TEXT("rc_favour_maine"), TEXT("rc_disfavour_persiana"), TEXT("rc_disfavour_maine"), TEXT("rc_recon_token") };
				auto OqLog = [&](UEdGraphPin*& Exec, UEdGraphPin* Line) {
					EmitLogPin(Graph, Schema, ModApiClass, Exec, SApi, SSelf, TEXT("[RoyalClaws] Favour "), Line);
				};
				auto OqLogText = [&](UEdGraphPin*& Exec, const FString& Msg) {
					EmitLog(Graph, Schema, ModApiClass, Exec, SApi, SSelf, FString(TEXT("[RoyalClaws] Favour ")) + Msg);
				};
				auto OqCallable = [](UFunction* F) { return F && F->HasAnyFunctionFlags(FUNC_BlueprintCallable | FUNC_BlueprintPure); };
				auto OqVisible = [](FProperty* P) { return P && P->HasAnyPropertyFlags(CPF_BlueprintVisible); };
				auto OqGetMember = [&](UEdGraphPin* Obj, FProperty* Prop, UClass* Owner) -> UEdGraphPin* {
					UK2Node_VariableGet* N = NewObject<UK2Node_VariableGet>(Graph);
					N->VariableReference.SetExternalMember(Prop->GetFName(), Owner);
					Graph->AddNode(N, false, false);
					N->CreateNewGuid();
					N->PostPlacedNewNode();
					N->AllocateDefaultPins();
					if (UEdGraphPin* Self = N->FindPin(UEdGraphSchema_K2::PN_Self, EGPD_Input)) Schema->TryCreateConnection(Obj, Self);
					return N->FindPin(Prop->GetFName(), EGPD_Output);
				};

				// HasQuestDef, wherever the game declares it (ArcoGameInstance in build 1 of this probe).
				UFunction* HasQuestFn = nullptr;
				for (TObjectIterator<UClass> It; It && !HasQuestFn; ++It)
				{
					if (UFunction* Fn = It->FindFunctionByName(TEXT("HasQuestDef"), EIncludeSuperFlag::ExcludeSuper)) HasQuestFn = Fn;
				}
				UClass* HasQuestOwner = HasQuestFn ? HasQuestFn->GetOwnerClass() : nullptr;
				const bool bHasQuestUsable = OqCallable(HasQuestFn) && (HasQuestFn->HasAnyFunctionFlags(FUNC_Static) || (HasQuestOwner && (HasQuestOwner->IsChildOf(ModApiClass) || (GameInstClass && HasQuestOwner->IsChildOf(GameInstClass)))));
				UE_LOG(LogRoyalClawsBuild, Display, TEXT("[Favour] HasQuestDef=%s usable=%d"), HasQuestFn ? *DescribeFunction(HasQuestFn) : TEXT("missing"), bHasQuestUsable ? 1 : 0);
				auto OqHasQuest = [&](UEdGraphPin*& Exec, const TCHAR* Key) -> UEdGraphPin* {
					if (!bHasQuestUsable) return SvLit(TEXT("?"));
					UK2Node_CallFunction* N = MakeCall(Graph, HasQuestFn);
					if (UEdGraphPin* Self = N->FindPin(UEdGraphSchema_K2::PN_Self, EGPD_Input))
					{
						if (HasQuestOwner->IsChildOf(ModApiClass)) Schema->TryCreateConnection(SApi, Self);
						else
						{
							UK2Node_CallFunction* GI = SvFn(UGameplayStatics::StaticClass(), TEXT("GetGameInstance"));
							Schema->TryCreateConnection(SSelf, FindPinCI(GI, TEXT("WorldContextObject"), EGPD_Input));
							Schema->TryCreateConnection(SvPureCast(SvOut(GI), GameInstClass), Self);
						}
					}
					for (UEdGraphPin* P : N->Pins)
					{
						if (!P || P->Direction != EGPD_Input || P->LinkedTo.Num() > 0 || P->PinName == UEdGraphSchema_K2::PN_Self) continue;
						const FName PC = P->PinType.PinCategory;
						if (PC == UEdGraphSchema_K2::PC_Name || PC == UEdGraphSchema_K2::PC_String) Schema->TrySetDefaultValue(*P, Key);
						else if (PC == UEdGraphSchema_K2::PC_Object) Schema->TryCreateConnection(SSelf, P);
					}
					if (N->FindPin(UEdGraphSchema_K2::PN_Execute)) LinkExec(Exec, N);
					return SvStr(SvFirstOut(N), 0);
				};

				// The quest tracker on ArcoSystems: its started and active quest containers (names in a set or an array).
				UClass* TrackerClass = SvFindClass(TEXT("QuestTracker"));
				FObjectProperty* TrackerProp = nullptr;
				if (TrackerClass)
				{
					for (TFieldIterator<FObjectProperty> P(ArcoSystemsClass); P; ++P)
					{
						if (P->PropertyClass && P->PropertyClass->IsChildOf(TrackerClass)) { TrackerProp = *P; break; }
					}
					FString Props;
					for (TFieldIterator<FProperty> P(TrackerClass); P; ++P) Props += FString::Printf(TEXT(" %s:%s%s"), *P->GetName(), *P->GetCPPType(), OqVisible(*P) ? TEXT("") : TEXT("(hidden)"));
					UE_LOG(LogRoyalClawsBuild, Display, TEXT("[Favour] QuestTracker properties:%s"), *Props);
				}
				// 0 = unusable, 1 = array of names/strings, 2 = set of names/strings.
				auto OqKind = [&](FProperty* P) -> int32 {
					if (!OqVisible(P)) return 0;
					if (FArrayProperty* A = CastField<FArrayProperty>(P)) return (CastField<FNameProperty>(A->Inner) || CastField<FStrProperty>(A->Inner)) ? 1 : 0;
					if (FSetProperty* S = CastField<FSetProperty>(P)) return (CastField<FNameProperty>(S->ElementProp) || CastField<FStrProperty>(S->ElementProp)) ? 2 : 0;
					if (FMapProperty* M = CastField<FMapProperty>(P)) return (CastField<FNameProperty>(M->KeyProp) || CastField<FStrProperty>(M->KeyProp)) ? 3 : 0;
					return 0;
				};
				FProperty* StartedProp = TrackerClass ? FindFProperty<FProperty>(TrackerClass, TEXT("m_startedQuests")) : nullptr;
				FProperty* ActiveProp = TrackerClass ? FindFProperty<FProperty>(TrackerClass, TEXT("m_activeQuests")) : nullptr;
				const bool bTracker = OqVisible(TrackerProp);
				const int32 StartedKind = bTracker ? OqKind(StartedProp) : 0;
				const int32 ActiveKind = bTracker ? OqKind(ActiveProp) : 0;
				UE_LOG(LogRoyalClawsBuild, Display, TEXT("[Favour] tracker on ArcoSystems=%s visible=%d m_startedQuests kind=%d m_activeQuests kind=%d (1 array, 2 set, 3 map keyed by name, 0 unusable)"),
					TrackerProp ? *TrackerProp->GetName() : TEXT("none"), bTracker ? 1 : 0, StartedKind, ActiveKind);
				UFunction* SetContainsFn = UBlueprintSetLibrary::StaticClass()->FindFunctionByName(TEXT("Set_Contains"));
				UFunction* MapContainsFn = UBlueprintMapLibrary::StaticClass()->FindFunctionByName(TEXT("Map_Contains"));
				if (FMapProperty* AM = CastField<FMapProperty>(ActiveProp)) UE_LOG(LogRoyalClawsBuild, Display, TEXT("[Favour] m_activeQuests key=%s value=%s"), *AM->KeyProp->GetCPPType(), *AM->ValueProp->GetCPPType());
				// Whether the tracker's container holds the key, or nullptr if that cannot be wired.
				auto OqHas = [&](UEdGraphPin*& Exec, FProperty* Prop, int32 Kind, const TCHAR* Key) -> UEdGraphPin* {
					if (Kind == 0 || (Kind == 2 && !SetContainsFn) || (Kind == 3 && !MapContainsFn)) return nullptr;
					UK2Node_CallFunction* GetSys = SvFn(UGameplayStatics::StaticClass(), TEXT("GetActorOfClass"));
					Schema->TryCreateConnection(SSelf, FindPinCI(GetSys, TEXT("WorldContextObject"), EGPD_Input));
					FindPinCI(GetSys, TEXT("ActorClass"), EGPD_Input)->DefaultObject = ArcoSystemsClass;
					if (GetSys->FindPin(UEdGraphSchema_K2::PN_Execute)) LinkExec(Exec, GetSys);
					UEdGraphPin* Tracker = OqGetMember(SvPureCast(SvOut(GetSys), ArcoSystemsClass), TrackerProp, ArcoSystemsClass);
					UEdGraphPin* Container = OqGetMember(Tracker, Prop, TrackerClass);
					if (Kind == 1)
					{
						UK2Node_CallArrayFunction* Has = MakeArrayFn(TEXT("Array_Contains"));
						Schema->TryCreateConnection(Container, FindPinCI(Has, TEXT("TargetArray"), EGPD_Input));
						Schema->TrySetDefaultValue(*FindPinCI(Has, TEXT("ItemToFind"), EGPD_Input), Key);
						return SvOut(Has);
					}
					UK2Node_CallFunction* Has = MakeCall(Graph, Kind == 3 ? MapContainsFn : SetContainsFn);
					Schema->TryCreateConnection(Container, FindPinCI(Has, Kind == 3 ? TEXT("TargetMap") : TEXT("TargetSet"), EGPD_Input));
					UEdGraphPin* Item = FindPinCI(Has, Kind == 3 ? TEXT("Key") : TEXT("ItemToFind"), EGPD_Input);
					if (!Item || Item->PinType.PinCategory == UEdGraphSchema_K2::PC_Wildcard)
					{
						UE_LOG(LogRoyalClawsBuild, Warning, TEXT("[Favour] Set/Map_Contains kept a wildcard pin: check skipped (kind %d)"), Kind);
						Has->BreakAllNodeLinks();
						Graph->RemoveNode(Has);
						return nullptr;
					}
					Schema->TrySetDefaultValue(*Item, Key);
					return SvOut(Has);
				};

				// Hidden favour counts, through the silver probe's bank count with the key swapped.
				auto OqFavour = [&](UEdGraphPin*& Exec, const TCHAR* Key) -> UEdGraphPin* {
					SvKey = Key;
					UEdGraphPin* C = SvBankCount(Exec);
					SvKey = SilverId;
					return C ? SvStr(C, 0) : SvLit(TEXT("?"));
				};

				SvBranch(SExec, IsLogPass, [&](UEdGraphPin*& LExec) {
					UEdGraphPin* Line = SvCat(SvLit(TEXT("pass=")), SvStr(MakeVarGet(TEXT("SilverProbePass")), 0));
					Line = SvCat(Line, SvLit(TEXT(" favour")));
					for (const TCHAR* Fav : OqFavours) Line = SvCat(Line, SvCat(SvLit(*FString::Printf(TEXT(" %s="), Fav + 3)), OqFavour(LExec, Fav)));
					for (const FOqQuest& Q : OqQuests)
					{
						Line = SvCat(Line, SvLit(*FString::Printf(TEXT(" | %s def="), Q.Key)));
						Line = SvCat(Line, OqHasQuest(LExec, Q.Key));
						UEdGraphPin* St = OqHas(LExec, StartedProp, StartedKind, Q.Key);
						UEdGraphPin* Ac = OqHas(LExec, ActiveProp, ActiveKind, Q.Key);
						Line = SvCat(Line, SvCat(SvLit(TEXT(" started=")), St ? SvStr(St, 0) : SvLit(TEXT("?"))));
						Line = SvCat(Line, SvCat(SvLit(TEXT(" active=")), Ac ? SvStr(Ac, 0) : SvLit(TEXT("?"))));
						if (St && Ac) Line = SvCat(Line, SvCat(SvLit(TEXT(" refusedOrDone=")), SvStr(SvAnd(St, SvNot(Ac)), 0)));
					}
					OqLog(LExec, Line);
				});

				// --- Regard: each Claw's net favour (favour minus displeasure) in five bands, every pass. The dossier
				//     shows RcRegard_<house>; a change of band (not into Neutral, not on the first pass) queues that Claw's
				//     mood notice on the game's own notification modal. Bands: 0 Cold (<= -3), 1 Cool (-2..-1),
				//     2 Neutral (0..2), 3 Warm (3..5), 4 Devoted (6+). ---
				// Its own event, so the dossier can run it as it opens; the favour pass calls it every 30 s.
				EmitCallSelfEvt(SExec, TEXT("RcComputeRegard"));
				UEdGraphPin* RExec = FindPinCI(RegardEvt, UEdGraphSchema_K2::PN_Then.ToString(), EGPD_Output);
				if (MailStyleNotifStruct && ArcoSystemsClass && ArcoSystemsClass->FindPropertyByName(TEXT("m_pendingMailNotifs")) && GLocApi.CanReadWords())
				{
					FProperty* MoodMailProp = ArcoSystemsClass->FindPropertyByName(TEXT("m_pendingMailNotifs"));
					auto QueueNoticeOld = [&](UEdGraphPin*& Exec, const FString& VarName) {
						UK2Node_CallFunction* GetSys = SvFn(UGameplayStatics::StaticClass(), TEXT("GetActorOfClass"));
						Schema->TryCreateConnection(SSelf, FindPinCI(GetSys, TEXT("WorldContextObject"), EGPD_Input));
						FindPinCI(GetSys, TEXT("ActorClass"), EGPD_Input)->DefaultObject = ArcoSystemsClass;
						if (GetSys->FindPin(UEdGraphSchema_K2::PN_Execute)) LinkExec(Exec, GetSys);
						UEdGraphPin* Sys = SvPureCast(SvOut(GetSys), ArcoSystemsClass);
						UK2Node_VariableGet* GetArr = NewObject<UK2Node_VariableGet>(Graph);
						GetArr->VariableReference.SetFromField<FProperty>(MoodMailProp, false);
						Graph->AddNode(GetArr, false, false);
						GetArr->CreateNewGuid();
						GetArr->PostPlacedNewNode();
						GetArr->AllocateDefaultPins();
						Schema->TryCreateConnection(Sys, FindPinCI(GetArr, UEdGraphSchema_K2::PN_Self.ToString(), EGPD_Input));
						UK2Node_CallArrayFunction* Add = NewObject<UK2Node_CallArrayFunction>(Graph);
						Add->SetFromFunction(UKismetArrayLibrary::StaticClass()->FindFunctionByName(TEXT("Array_Add")));
						Graph->AddNode(Add, false, false);
						Add->CreateNewGuid();
						Add->PostPlacedNewNode();
						Add->AllocateDefaultPins();
						check(Schema->TryCreateConnection(FindPinCI(GetArr, TEXT("m_pendingMailNotifs"), EGPD_Output), FindPinCI(Add, TEXT("TargetArray"), EGPD_Input)));
						check(Schema->TryCreateConnection(MakeVarGet(*VarName), FindPinCI(Add, TEXT("NewItem"), EGPD_Input)));
						LinkExec(Exec, Add);
					};
					// API1 probe: the mood notice goes through ModAPI.QueueMailNotif (title and body loc keys, the Claw's
					// CommonIcons face). The OK-only modal on m_pendingMailNotifs stays as the fallback if the call returns false.
					UFunction* QueueMailFn = ModApiClass->FindFunctionByName(TEXT("QueueMailNotif"));
					UE_LOG(LogRoyalClawsBuild, Display, TEXT("[API1] mood notices via %s"), QueueMailFn ? *DescribeFunction(QueueMailFn) : TEXT("m_pendingMailNotifs only (QueueMailNotif missing)"));
					auto QueueNotice = [&](UEdGraphPin*& Exec, const TCHAR* Code, int32 Band) {
						const FString VarName = FString::Printf(TEXT("RcMood_%s_%d"), Code, Band);
						if (!QueueMailFn) { QueueNoticeOld(Exec, VarName); return; }
						const TCHAR* Icon = FCString::Strcmp(Code, TEXT("p")) == 0 ? TEXT("rc_face_persiana") : FCString::Strcmp(Code, TEXT("b")) == 0 ? TEXT("rc_face_birman") : TEXT("rc_face_maine");
						const FString Base = FString::Printf(TEXT("rc.mood.%s.%d"), Code, Band);
						UK2Node_CallFunction* Q = MakeModApiCall(Graph, ModApiClass, TEXT("QueueMailNotif"), SApi, SSelf);
						Schema->TrySetDefaultValue(*FindPinCI(Q, TEXT("title"), EGPD_Input), Base + TEXT(".title"));
						Schema->TrySetDefaultValue(*FindPinCI(Q, TEXT("text"), EGPD_Input), Base + TEXT(".body"));
						Schema->TrySetDefaultValue(*FindPinCI(Q, TEXT("iconKey"), EGPD_Input), Icon);
						LinkExec(Exec, Q);
						UK2Node_VariableSet* Keep = MakeVarSet(TEXT("bApi1LetterOk"));
						Schema->TryCreateConnection(SvOut(Q), FindPinCI(Keep, TEXT("bApi1LetterOk"), EGPD_Input));
						LinkExec(Exec, Keep);
						EmitLogPin(Graph, Schema, ModApiClass, Exec, SApi, SSelf, FString::Printf(TEXT("[RoyalClaws] API1 mood letter %s (%s) QueueMailNotif="), *Base, Icon),
							SvStr(MakeVarGet(TEXT("bApi1LetterOk")), 0));
						SvBranch(Exec, SvNot(MakeVarGet(TEXT("bApi1LetterOk"))), [&](UEdGraphPin*& FExec) {
							QueueNoticeOld(FExec, VarName);
							EmitLog(Graph, Schema, ModApiClass, FExec, SApi, SSelf, FString::Printf(TEXT("[RoyalClaws] API1 mood letter %s fell back to m_pendingMailNotifs"), *Base));
						});
					};
					auto Word = [&](UEdGraphPin*& Exec, UEdGraphPin* KeyStr) -> UEdGraphPin* {
						UEdGraphPin* Lm = EmitGetLocManager(Graph, Schema, Exec, SSelf);
						UK2Node_CallFunction* W = EmitLocManagerCall(Graph, Schema, GLocApi.GetWordFromKey, Lm, SSelf, Exec);
						if (UEdGraphPin* KeyPin = FindParamPin(W, { UEdGraphSchema_K2::PC_Name, UEdGraphSchema_K2::PC_String }))
							Schema->TryCreateConnection(ConvertStringLike(Graph, Schema, KeyStr, KeyPin->PinType.PinCategory), KeyPin);
						return ConvertStringLike(Graph, Schema, FindFirstOutputDataPin(W), UEdGraphSchema_K2::PC_String);
					};
					struct FRg { const TCHAR* Fav; const TCHAR* Dis; const TCHAR* Code; int32 Idx; };
					const FRg Rgs[] = { { TEXT("rc_favour_persiana"), TEXT("rc_disfavour_persiana"), TEXT("p"), 0 },
						{ TEXT("rc_favour_birman"), nullptr, TEXT("b"), 1 }, { TEXT("rc_favour_maine"), TEXT("rc_disfavour_maine"), TEXT("t"), 2 } };
					for (const FRg& R : Rgs)
					{
						SvKey = R.Fav;
						UEdGraphPin* Fv = SvBankCount(RExec);
						UEdGraphPin* Dv = nullptr;
						if (R.Dis) { SvKey = R.Dis; Dv = SvBankCount(RExec); }
						SvKey = SilverId;
						if (!Fv) continue;
						UEdGraphPin* Net = Fv;
						if (Dv)
						{
							UK2Node_CallFunction* Sub = SvFn(UKismetMathLibrary::StaticClass(), TEXT("Subtract_IntInt"));
							Schema->TryCreateConnection(Fv, FindPinCI(Sub, TEXT("A"), EGPD_Input));
							Schema->TryCreateConnection(Dv, FindPinCI(Sub, TEXT("B"), EGPD_Input));
							Net = SvOut(Sub);
						}
						UEdGraphPin* Band = nullptr;
						for (int32 Th : { -2, 0, 3, 6 })
						{
							UK2Node_CallFunction* B2I = SvFn(UKismetMathLibrary::StaticClass(), TEXT("Conv_BoolToInt"));
							Schema->TryCreateConnection(SvIntIs(Net, TEXT("GreaterEqual_IntInt"), Th), FindPinCI(B2I, TEXT("InBool"), EGPD_Input));
							if (!Band) { Band = SvOut(B2I); continue; }
							UK2Node_CallFunction* AddI = SvFn(UKismetMathLibrary::StaticClass(), TEXT("Add_IntInt"));
							Schema->TryCreateConnection(Band, FindPinCI(AddI, TEXT("A"), EGPD_Input));
							Schema->TryCreateConnection(SvOut(B2I), FindPinCI(AddI, TEXT("B"), EGPD_Input));
							Band = SvOut(AddI);
						}
						const FString BandVar = FString::Printf(TEXT("RcBand_%d"), R.Idx);
						UK2Node_CallFunction* Diff = SvFn(UKismetMathLibrary::StaticClass(), TEXT("NotEqual_IntInt"));
						Schema->TryCreateConnection(Band, FindPinCI(Diff, TEXT("A"), EGPD_Input));
						Schema->TryCreateConnection(MakeVarGet(*BandVar), FindPinCI(Diff, TEXT("B"), EGPD_Input));
						UEdGraphPin* Changed = SvAnd(SvAnd(SvOut(Diff), SvIntIs(MakeVarGet(*BandVar), TEXT("NotEqual_IntInt"), -1)), SvIntIs(Band, TEXT("NotEqual_IntInt"), 2));
						SvBranch(RExec, Changed, [&](UEdGraphPin*& CExec) {
							for (int32 B : { 0, 1, 3, 4 })
							{
								SvBranch(CExec, SvIntIs(Band, TEXT("EqualEqual_IntInt"), B), [&](UEdGraphPin*& QExec) {
									QueueNotice(QExec, R.Code, B);
									OqLog(QExec, SvCat(SvLit(FString::Printf(TEXT("regard: %s moved to band %d, net="), R.Code, B)), SvStr(Net, 0)));
								});
							}
						});
						UK2Node_VariableSet* SetBand = MakeVarSet(*BandVar);
						Schema->TryCreateConnection(Band, FindPinCI(SetBand, *BandVar, EGPD_Input));
						LinkExec(RExec, SetBand);
						UK2Node_CallFunction* BandStr = SvFn(UKismetStringLibrary::StaticClass(), TEXT("Conv_IntToString"));
						Schema->TryCreateConnection(MakeVarGet(*BandVar), FindPinCI(BandStr, TEXT("InInt"), EGPD_Input));
						UEdGraphPin* BandWord = Word(RExec, SvCat(SvLit(TEXT("rc.regard.band.")), SvOut(BandStr)));
						UEdGraphPin* Prefix = Word(RExec, SvLit(TEXT("rc.regard.prefix")));
						const FString RegVar = FString::Printf(TEXT("RcRegard_%d"), R.Idx);
						UK2Node_VariableSet* SetReg = MakeVarSet(*RegVar);
						Schema->TryCreateConnection(SvCat(SvCat(SvCat(Prefix, SvLit(TEXT(" "))), BandWord), SvCat(SvCat(SvLit(TEXT(" (")), SvStr(Net, 0)), SvLit(TEXT(")")))),
							FindPinCI(SetReg, *RegVar, EGPD_Input));
						LinkExec(RExec, SetReg);
					}
				}

				// --- Named-island recon probe (test build only) ---
				// Pass 1: one short line per island (name, owner, known, grid) and per player ship, then Birman's target:
				// the farthest undiscovered pirate island from the colony, else the farthest pirate island. The rule gives
				// the same island after a reload. Its name and square go into the recon letter's body at runtime
				// (AddNewStrings). Every pass after the recon quest has started: the quest is done when the target becomes
				// discovered or a player ship is within one square of it; the mod then writes the quest's goal count to 0.
				{
					UClass* IslandCls = SvFindClass(TEXT("NauticalIsland"));
					FStructProperty* IslStateP = IslandCls ? CastField<FStructProperty>(FindFProperty<FProperty>(IslandCls, TEXT("State"))) : nullptr;
					FStructProperty* ShipStateP = NauticalShipClass ? CastField<FStructProperty>(FindFProperty<FProperty>(NauticalShipClass, TEXT("State"))) : nullptr;
					FObjectProperty* OwningP = NauticalShipClass ? CastField<FObjectProperty>(FindFProperty<FProperty>(NauticalShipClass, TEXT("owningIsland"))) : nullptr;
					UFunction* GridFn = nullptr;
					for (TObjectIterator<UClass> It; It && !GridFn; ++It)
					{
						if (UFunction* Fn = It->FindFunctionByName(TEXT("CalcMapGridFromWorld"), EIncludeSuperFlag::ExcludeSuper)) GridFn = Fn;
					}
					UFunction* LabelFn = nullptr;
					for (TObjectIterator<UClass> It; It && !LabelFn; ++It)
					{
						if (UFunction* Fn = It->FindFunctionByName(TEXT("AssembleMapGridLabel"), EIncludeSuperFlag::ExcludeSuper)) LabelFn = Fn;
					}
					FObjectProperty* OceanP = IslandCls ? CastField<FObjectProperty>(FindFProperty<FProperty>(IslandCls, TEXT("ocean"))) : nullptr;
					UE_LOG(LogRoyalClawsBuild, Display, TEXT("[Recon] label=%s ocean=%s"), LabelFn ? *DescribeFunction(LabelFn) : TEXT("missing"), OceanP ? TEXT("ok") : TEXT("missing"));
					const bool bReady = IslandCls && OqVisible(IslStateP) && ShipStateP && OqVisible(OwningP) && OqCallable(GridFn) && GridFn->HasAnyFunctionFlags(FUNC_Static);
					UE_LOG(LogRoyalClawsBuild, Display, TEXT("[Recon] island=%s state=%s ship state=%s owningIsland=%s grid=%s -> named recon %s"),
						IslandCls ? TEXT("ok") : TEXT("missing"), IslStateP ? *IslStateP->Struct->GetName() : TEXT("missing"), ShipStateP ? TEXT("ok") : TEXT("missing"),
						OwningP ? TEXT("ok") : TEXT("missing"), GridFn ? *DescribeFunction(GridFn) : TEXT("missing"), bReady ? TEXT("on") : TEXT("off"));

					auto OqBreakPin = [&](UEdGraphPin* StructPin, UScriptStruct* S, const TCHAR* Member) -> UEdGraphPin* {
						UK2Node_BreakStruct* BN = NewObject<UK2Node_BreakStruct>(Graph);
						BN->StructType = S;
						Graph->AddNode(BN, false, false);
						BN->CreateNewGuid();
						BN->PostPlacedNewNode();
						BN->AllocateDefaultPins();
						for (UEdGraphPin* In : BN->Pins) { if (In && In->Direction == EGPD_Input) { Schema->TryCreateConnection(StructPin, In); break; } }
						UEdGraphPin* Out = FindPinCI(BN, Member, EGPD_Output);
						if (!Out) UE_LOG(LogRoyalClawsBuild, Warning, TEXT("[Recon] %s has no member %s"), *S->GetName(), Member);
						return Out;
					};
					// Grid cell of an actor: X and Y pins (the call is not pure, so it joins the exec chain).
					UEdGraphPin* OqLastGrid = nullptr;
					auto OqGridXY = [&](UEdGraphPin*& Exec, UEdGraphPin* ActorPin, UEdGraphPin*& OutX, UEdGraphPin*& OutY) {
						UK2Node_CallFunction* Loc = SvFn(AActor::StaticClass(), TEXT("K2_GetActorLocation"));
						Schema->TryCreateConnection(ActorPin, Loc->FindPin(UEdGraphSchema_K2::PN_Self, EGPD_Input));
						UK2Node_CallFunction* N = MakeCall(Graph, GridFn);
						for (UEdGraphPin* P : N->Pins)
						{
							if (P && P->Direction == EGPD_Input && P->PinType.PinCategory == UEdGraphSchema_K2::PC_Struct) Schema->TryCreateConnection(SvOut(Loc), P);
						}
						if (N->FindPin(UEdGraphSchema_K2::PN_Execute)) LinkExec(Exec, N);
						UEdGraphPin* G = SvFirstOut(N);
						OqLastGrid = G;
						UScriptStruct* GS = G ? Cast<UScriptStruct>(G->PinType.PinSubCategoryObject.Get()) : nullptr;
						OutX = GS ? OqBreakPin(G, GS, TEXT("X")) : nullptr;
						OutY = GS ? OqBreakPin(G, GS, TEXT("Y")) : nullptr;
					};
					auto OqStrEq = [&](UEdGraphPin* A, const TCHAR* B) -> UEdGraphPin* {
						UK2Node_CallFunction* N = SvFn(UKismetStringLibrary::StaticClass(), TEXT("EqualEqual_StriStri"));
						Schema->TryCreateConnection(SvStr(A, 0), FindPinCI(N, TEXT("A"), EGPD_Input));
						Schema->TrySetDefaultValue(*FindPinCI(N, TEXT("B"), EGPD_Input), B);
						return SvOut(N);
					};
					auto OqInt = [&](const TCHAR* Fn, UEdGraphPin* A, UEdGraphPin* B) -> UEdGraphPin* {
						UK2Node_CallFunction* N = SvFn(UKismetMathLibrary::StaticClass(), Fn);
						Schema->TryCreateConnection(A, FindPinCI(N, TEXT("A"), EGPD_Input));
						Schema->TryCreateConnection(B, FindPinCI(N, TEXT("B"), EGPD_Input));
						return SvOut(N);
					};
					auto OqAbs = [&](UEdGraphPin* A) -> UEdGraphPin* {
						UK2Node_CallFunction* N = SvFn(UKismetMathLibrary::StaticClass(), TEXT("Abs_Int"));
						Schema->TryCreateConnection(A, FindPinCI(N, TEXT("A"), EGPD_Input));
						return SvOut(N);
					};
					auto OqSet = [&](UEdGraphPin*& Exec, const TCHAR* Var, UEdGraphPin* Value, const TCHAR* Literal) {
						UK2Node_VariableSet* S = MakeVarSet(Var);
						UEdGraphPin* In = FindPinCI(S, Var, EGPD_Input);
						if (Value) Schema->TryCreateConnection(Value, In); else Schema->TrySetDefaultValue(*In, Literal);
						LinkExec(Exec, S);
					};
					auto OqGetAll = [&](UEdGraphPin*& Exec, UClass* Cls) {
						UK2Node_CallFunction* GetAll = SvFn(UGameplayStatics::StaticClass(), TEXT("GetAllActorsOfClass"));
						Schema->TryCreateConnection(SSelf, FindPinCI(GetAll, TEXT("WorldContextObject"), EGPD_Input));
						FindPinCI(GetAll, TEXT("ActorClass"), EGPD_Input)->DefaultObject = Cls;
						LinkExec(Exec, GetAll);
						OqSet(Exec, TEXT("TempActors"), FindPinCI(GetAll, TEXT("OutActors"), EGPD_Output), nullptr);
					};
					UScriptStruct* IslS = bReady ? IslStateP->Struct : nullptr;
					UScriptStruct* ShipS = bReady ? ShipStateP->Struct : nullptr;
					auto IslState = [&](UEdGraphPin* Isl, const TCHAR* Member) { return OqBreakPin(OqGetMember(Isl, IslStateP, IslandCls), IslS, Member); };
					auto SvLitInt = [&](int32 V) -> UEdGraphPin* {
						UK2Node_CallFunction* N = SvFn(UKismetMathLibrary::StaticClass(), TEXT("Abs_Int"));
						Schema->TrySetDefaultValue(*FindPinCI(N, TEXT("A"), EGPD_Input), FString::FromInt(V));
						return SvOut(N);
					};
					// The map's own label for a grid cell (the letter and number the player sees), or "x,y" if unavailable.
					auto OqLabel = [&](UEdGraphPin*& Exec, UEdGraphPin* Grid, UEdGraphPin* Isl, UEdGraphPin* GX, UEdGraphPin* GY) -> UEdGraphPin* {
						if (LabelFn && Grid)
						{
							UK2Node_CallFunction* N = MakeCall(Graph, LabelFn);
							bool bLinked = false;
							for (UEdGraphPin* P : N->Pins)
							{
								if (P && P->Direction == EGPD_Input && P->PinType.PinCategory == UEdGraphSchema_K2::PC_Struct) bLinked = Schema->TryCreateConnection(Grid, P);
							}
							UEdGraphPin* Target = N->FindPin(UEdGraphSchema_K2::PN_Self, EGPD_Input);
							if (Target && OceanP) Schema->TryCreateConnection(OqGetMember(Isl, OceanP, IslandCls), Target);
							UEdGraphPin* Out = SvFirstOut(N);
							if (bLinked && Out)
							{
								if (N->FindPin(UEdGraphSchema_K2::PN_Execute)) LinkExec(Exec, N);
								return SvStr(Out, 0);
							}
							UE_LOG(LogRoyalClawsBuild, Warning, TEXT("[Recon] AssembleMapGridLabel could not be wired, falling back to x,y"));
							N->BreakAllNodeLinks();
							Graph->RemoveNode(N);
						}
						return SvCat(SvCat(SvStr(GX, 0), SvLit(TEXT(","))), SvStr(GY, 0));
					};
					// Birman's target is kept in a mod save slot named after the colony (home island name and seed), through the
					// game's GenericSaveGame (string keys), so a reload watches the same island instead of picking again.
					UClass* GenSaveCls = SvFindClass(TEXT("GenericSaveGame"));
					UFunction* GsGet = GenSaveCls ? GenSaveCls->FindFunctionByName(TEXT("GetString")) : nullptr;
					UFunction* GsSet = GenSaveCls ? GenSaveCls->FindFunctionByName(TEXT("SetString")) : nullptr;
					UFunction* GsHas = GenSaveCls ? GenSaveCls->FindFunctionByName(TEXT("HasString")) : nullptr;
					const bool bStore = GsGet && GsSet && GsHas;
					UE_LOG(LogRoyalClawsBuild, Display, TEXT("[Recon] GenericSaveGame=%s Get=%s Set=%s Has=%s"), GenSaveCls ? *GenSaveCls->GetPathName() : TEXT("missing"),
						GsGet ? *DescribeFunction(GsGet) : TEXT("-"), GsSet ? *DescribeFunction(GsSet) : TEXT("-"), GsHas ? *DescribeFunction(GsHas) : TEXT("-"));
					auto GsCall = [&](UEdGraphPin*& Exec, UFunction* Fn, UEdGraphPin* Obj, const TCHAR* Key, UEdGraphPin* Value) -> UK2Node_CallFunction* {
						UK2Node_CallFunction* N = MakeCall(Graph, Fn);
						Schema->TryCreateConnection(Obj, N->FindPin(UEdGraphSchema_K2::PN_Self, EGPD_Input));
						int32 StrIdx = 0;
						for (UEdGraphPin* P : N->Pins)
						{
							if (!P || P->Direction != EGPD_Input || P->PinType.PinCategory != UEdGraphSchema_K2::PC_String) continue;
							if (StrIdx == 0) Schema->TrySetDefaultValue(*P, Key);
							else if (Value) Schema->TryCreateConnection(Value, P);
							++StrIdx;
						}
						if (N->FindPin(UEdGraphSchema_K2::PN_Execute)) LinkExec(Exec, N);
						return N;
					};
					auto GsStatic = [&](UEdGraphPin*& Exec, const TCHAR* Fn) -> UK2Node_CallFunction* {
						UK2Node_CallFunction* N = SvFn(UGameplayStatics::StaticClass(), Fn);
						if (UEdGraphPin* Slot = FindPinCI(N, TEXT("SlotName"), EGPD_Input)) Schema->TryCreateConnection(MakeVarGet(TEXT("RcSlot")), Slot);
						if (UEdGraphPin* U = FindPinCI(N, TEXT("UserIndex"), EGPD_Input)) Schema->TrySetDefaultValue(*U, TEXT("0"));
						if (N->FindPin(UEdGraphSchema_K2::PN_Execute)) LinkExec(Exec, N);
						return N;
					};

					if (bReady)
					{
						// Pass 1: the summary, home square and the target.
						SvBranch(SExec, SvIntIs(MakeVarGet(TEXT("SilverProbePass")), TEXT("EqualEqual_IntInt"), 1), [&](UEdGraphPin*& PExec) {
							OqSet(PExec, TEXT("RcTgtBest"), nullptr, TEXT("-1"));
							OqSet(PExec, TEXT("RcPirates"), nullptr, TEXT("|"));
							OqGetAll(PExec, IslandCls);
							EmitForEachVarArray(PExec, TEXT("TempActors"), TEXT("LoopIdxA"), [&](UEdGraphPin*& EExec, UEdGraphPin* ElemPin) {
								UEdGraphPin* Isl = SvPureCast(ElemPin, IslandCls);
								UEdGraphPin *GX = nullptr, *GY = nullptr;
								OqGridXY(EExec, ElemPin, GX, GY);
								SvBranch(EExec, OqStrEq(IslState(Isl, TEXT("faction")), TEXT("Player")), [&](UEdGraphPin*& HExec) {
									OqSet(HExec, TEXT("RcHomeX"), GX, nullptr);
									OqSet(HExec, TEXT("RcSlot"), SvCat(SvCat(SvLit(TEXT("RoyalClaws_")), SvStr(IslState(Isl, TEXT("DisplayName")), 0)),
										SvCat(SvLit(TEXT("_")), SvStr(IslState(Isl, TEXT("Seed")), 0))), nullptr);
									OqSet(HExec, TEXT("RcHomeY"), GY, nullptr);
								});
							});
							OqSet(PExec, TEXT("RcSaved"), nullptr, TEXT(""));
							if (bStore)
							{
								UK2Node_CallFunction* Exists = GsStatic(PExec, TEXT("DoesSaveGameExist"));
								SvBranch(PExec, SvOut(Exists), [&](UEdGraphPin*& LExec) {
									UK2Node_CallFunction* Load = GsStatic(LExec, TEXT("LoadGameFromSlot"));
									UEdGraphPin* Obj = SvPureCast(SvOut(Load), GenSaveCls);
									SvBranch(LExec, EmitIsValid(Graph, Schema, Obj), [&](UEdGraphPin*& OExec) {
										UK2Node_CallFunction* Has = GsCall(OExec, GsHas, Obj, TEXT("recon2.target"), nullptr);
										SvBranch(OExec, SvFirstOut(Has), [&](UEdGraphPin*& HExec2) {
											UK2Node_CallFunction* Get = GsCall(HExec2, GsGet, Obj, TEXT("recon2.target"), nullptr);
											OqSet(HExec2, TEXT("RcSaved"), SvStr(SvFirstOut(Get), 0), nullptr);
											OqSet(HExec2, TEXT("bRcTgtStored"), nullptr, TEXT("true"));
										});
									});
								});
								OqLog(PExec, SvCat(SvCat(SvLit(TEXT("recon: save slot ")), MakeVarGet(TEXT("RcSlot"))), SvCat(SvLit(TEXT(" saved target=")), MakeVarGet(TEXT("RcSaved")))));
							}
							// Second pass over the same islands: the target, scored by distance from home, unknown islands first.
							// A target kept in the save wins whatever its owner is now.
							EmitForEachVarArray(PExec, TEXT("TempActors"), TEXT("LoopIdxA"), [&](UEdGraphPin*& EExec, UEdGraphPin* ElemPin) {
								UEdGraphPin* Isl = SvPureCast(ElemPin, IslandCls);
								UEdGraphPin *GX = nullptr, *GY = nullptr;
								OqGridXY(EExec, ElemPin, GX, GY);
								UEdGraphPin* Grid = OqLastGrid;
								UK2Node_CallFunction* IsSaved = SvFn(UKismetStringLibrary::StaticClass(), TEXT("EqualEqual_StrStr"));
								Schema->TryCreateConnection(SvStr(IslState(Isl, TEXT("DisplayName")), 0), FindPinCI(IsSaved, TEXT("A"), EGPD_Input));
								Schema->TryCreateConnection(MakeVarGet(TEXT("RcSaved")), FindPinCI(IsSaved, TEXT("B"), EGPD_Input));
								UK2Node_CallFunction* PickOr = SvFn(UKismetMathLibrary::StaticClass(), TEXT("BooleanOR"));
								Schema->TryCreateConnection(OqStrEq(IslState(Isl, TEXT("faction")), TEXT("pirate")), FindPinCI(PickOr, TEXT("A"), EGPD_Input));
								Schema->TryCreateConnection(SvOut(IsSaved), FindPinCI(PickOr, TEXT("B"), EGPD_Input));
								SvBranch(EExec, SvOut(PickOr), [&](UEdGraphPin*& TExec) {
									OqSet(TExec, TEXT("RcPirates"), SvCat(SvCat(MakeVarGet(TEXT("RcPirates")), SvStr(IslState(Isl, TEXT("DisplayName")), 0)), SvLit(TEXT("|"))), nullptr);
									UEdGraphPin* DX = OqInt(TEXT("Subtract_IntInt"), GX, MakeVarGet(TEXT("RcHomeX")));
									UEdGraphPin* DY = OqInt(TEXT("Subtract_IntInt"), GY, MakeVarGet(TEXT("RcHomeY")));
									UEdGraphPin* D2 = OqInt(TEXT("Add_IntInt"), OqInt(TEXT("Multiply_IntInt"), DX, DX), OqInt(TEXT("Multiply_IntInt"), DY, DY));
									UK2Node_CallFunction* Sel = SvFn(UKismetMathLibrary::StaticClass(), TEXT("SelectInt"));
									Schema->TrySetDefaultValue(*FindPinCI(Sel, TEXT("A"), EGPD_Input), TEXT("0"));
									Schema->TrySetDefaultValue(*FindPinCI(Sel, TEXT("B"), EGPD_Input), TEXT("100000"));
									Schema->TryCreateConnection(IslState(Isl, TEXT("isKnownIsland")), FindPinCI(Sel, TEXT("bPickA"), EGPD_Input));
									UK2Node_CallFunction* SavedBonus = SvFn(UKismetMathLibrary::StaticClass(), TEXT("SelectInt"));
									Schema->TrySetDefaultValue(*FindPinCI(SavedBonus, TEXT("A"), EGPD_Input), TEXT("100000000"));
									Schema->TrySetDefaultValue(*FindPinCI(SavedBonus, TEXT("B"), EGPD_Input), TEXT("0"));
									Schema->TryCreateConnection(SvOut(IsSaved), FindPinCI(SavedBonus, TEXT("bPickA"), EGPD_Input));
									UEdGraphPin* Score = OqInt(TEXT("Add_IntInt"), OqInt(TEXT("Add_IntInt"), D2, SvOut(Sel)), SvOut(SavedBonus));
									SvBranch(TExec, OqInt(TEXT("Greater_IntInt"), Score, MakeVarGet(TEXT("RcTgtBest"))), [&](UEdGraphPin*& BExec) {
										OqSet(BExec, TEXT("RcTgtBest"), Score, nullptr);
										OqSet(BExec, TEXT("RcTgtName"), SvStr(IslState(Isl, TEXT("DisplayName")), 0), nullptr);
										OqSet(BExec, TEXT("RcTgtX"), GX, nullptr);
										OqSet(BExec, TEXT("RcTgtY"), GY, nullptr);
										OqSet(BExec, TEXT("bRcTgtKnown"), IslState(Isl, TEXT("isKnownIsland")), nullptr);
										OqSet(BExec, TEXT("bRcTgtPicked"), nullptr, TEXT("true"));
										OqSet(BExec, TEXT("RcTgtLabel"), OqLabel(BExec, Grid, Isl, GX, GY), nullptr);
									});
								});
							});
							OqGetAll(PExec, NauticalShipClass);
							EmitForEachVarArray(PExec, TEXT("TempActors"), TEXT("LoopIdxA"), [&](UEdGraphPin*& EExec, UEdGraphPin* ElemPin) {
								UEdGraphPin* Ship = SvPureCast(ElemPin, NauticalShipClass);
								UEdGraphPin* Home = OqGetMember(Ship, OwningP, NauticalShipClass);
								SvBranch(EExec, EmitIsValid(Graph, Schema, Home), [&](UEdGraphPin*& VExec) {
									SvBranch(VExec, OqStrEq(IslState(Home, TEXT("faction")), TEXT("Player")), [&](UEdGraphPin*& SExec3) {
										UEdGraphPin *GX = nullptr, *GY = nullptr;
										OqGridXY(SExec3, ElemPin, GX, GY);
									});
								});
							});
							SvBranch(PExec, MakeVarGet(TEXT("bRcTgtPicked")), [&](UEdGraphPin*& KExec) {
								UEdGraphPin* Sq = SvCat(SvCat(MakeVarGet(TEXT("RcTgtLabel")), SvLit(TEXT(" grid="))), SvCat(SvCat(SvStr(MakeVarGet(TEXT("RcTgtX")), 0), SvLit(TEXT(","))), SvStr(MakeVarGet(TEXT("RcTgtY")), 0)));
								OqLog(KExec, SvCat(SvCat(SvCat(SvLit(TEXT("recon: Birman's target ")), MakeVarGet(TEXT("RcTgtName"))), SvCat(SvLit(TEXT(" square=")), Sq)),
									SvCat(SvCat(SvLit(TEXT(" known=")), SvStr(MakeVarGet(TEXT("bRcTgtKnown")), 0)),
										SvCat(SvCat(SvLit(TEXT(" home=")), SvStr(MakeVarGet(TEXT("RcHomeX")), 0)), SvCat(SvLit(TEXT(",")), SvStr(MakeVarGet(TEXT("RcHomeY")), 0))))));
								UEdGraphPin* Body = SvCat(SvLit(TEXT("(Recon probe) Our charts mark a pirate nest at ")), MakeVarGet(TEXT("RcTgtName")));
								Body = SvCat(Body, SvCat(SvCat(SvLit(TEXT(", square ")), MakeVarGet(TEXT("RcTgtLabel"))), SvLit(TEXT(" on your sea map. Bring a ship within one square of it, put it on our charts, or clear the pirates out. 5 Silver for your trouble."))));
								for (const TCHAR* Lang : std::initializer_list<const TCHAR*>{ TEXT("dev"), TEXT("en") })
								{
									UK2Node_CallFunction* AddStr = MakeModApiCall(Graph, ModApiClass, TEXT("AddNewStrings"), SApi, SSelf);
									Schema->TrySetDefaultValue(*FindPinCI(AddStr, TEXT("langId"), EGPD_Input), Lang);
									TArray<UEdGraphPin*> KeyPins, ValPins;
									MakeStringMapInto(Graph, Schema, FindPinCI(AddStr, TEXT("idStringPairs"), EGPD_Input), 1, KeyPins, ValPins);
									Schema->TrySetDefaultValue(*KeyPins[0], TEXT("rc.fav.recon2.body"));
									Schema->TryCreateConnection(Body, ValPins[0]);
									LinkExec(KExec, AddStr);
								}
							});
						});

						// Every pass from 2: track pirate islands changing owner, and watch Birman's target while his quest runs.
						// The quest completes when the target becomes discovered, stops being a pirate island, or a player ship is
						// within one square of it. About once a minute (every 5th pass) the target and nearest ship are logged.
						UEdGraphPin* Started = OqHas(SExec, StartedProp, StartedKind, TEXT("quest.rc.recon2.v2"));
						auto Watching = [&]() -> UEdGraphPin* {
							UEdGraphPin* W = SvNot(MakeVarGet(TEXT("bRcReconDone")));
							if (Started) W = SvAnd(W, Started);
							return W;
						};
						auto MinutePass = [&]() -> UEdGraphPin* {
							return SvIntIs(OqInt(TEXT("Percent_IntInt"), MakeVarGet(TEXT("SilverProbePass")), SvLitInt(5)), TEXT("EqualEqual_IntInt"), 0);
						};
						auto TgtLine = [&]() -> UEdGraphPin* {
							return SvCat(SvCat(MakeVarGet(TEXT("RcTgtName")), SvLit(TEXT(" ("))), SvCat(MakeVarGet(TEXT("RcTgtLabel")), SvLit(TEXT(")"))));
						};
						SvBranch(SExec, SvAnd(MakeVarGet(TEXT("bRcTgtPicked")), SvIntIs(MakeVarGet(TEXT("SilverProbePass")), TEXT("Greater_IntInt"), 1)), [&](UEdGraphPin*& WExec) {
							OqSet(WExec, TEXT("bRcReconHit"), nullptr, TEXT("false"));
							OqGetAll(WExec, IslandCls);
							EmitForEachVarArray(WExec, TEXT("TempActors"), TEXT("LoopIdxA"), [&](UEdGraphPin*& EExec, UEdGraphPin* ElemPin) {
								UEdGraphPin* Isl = SvPureCast(ElemPin, IslandCls);
								auto Name = [&]() { return SvStr(IslState(Isl, TEXT("DisplayName")), 0); };
								auto Bar = [&]() { return SvCat(SvCat(SvLit(TEXT("|")), Name()), SvLit(TEXT("|"))); };
								UEdGraphPin* NotPirate = SvNot(OqStrEq(IslState(Isl, TEXT("faction")), TEXT("pirate")));
								UK2Node_CallFunction* Has = SvFn(UKismetStringLibrary::StaticClass(), TEXT("Contains"));
								Schema->TryCreateConnection(MakeVarGet(TEXT("RcPirates")), FindPinCI(Has, TEXT("SearchIn"), EGPD_Input));
								Schema->TryCreateConnection(Bar(), FindPinCI(Has, TEXT("Substring"), EGPD_Input));
								SvBranch(EExec, SvAnd(SvOut(Has), NotPirate), [&](UEdGraphPin*& CExec2) {
									OqLog(CExec2, SvCat(SvCat(SvLit(TEXT("recon: ")), Name()), SvCat(SvLit(TEXT(" is no longer a pirate island, owner now ")), SvStr(IslState(Isl, TEXT("faction")), 0))));
									UK2Node_CallFunction* Rep = SvFn(UKismetStringLibrary::StaticClass(), TEXT("Replace"));
									Schema->TryCreateConnection(MakeVarGet(TEXT("RcPirates")), FindPinCI(Rep, TEXT("SourceString"), EGPD_Input));
									Schema->TryCreateConnection(Bar(), FindPinCI(Rep, TEXT("From"), EGPD_Input));
									Schema->TrySetDefaultValue(*FindPinCI(Rep, TEXT("To"), EGPD_Input), TEXT("|"));
									OqSet(CExec2, TEXT("RcPirates"), SvOut(Rep), nullptr);
								});
								UK2Node_CallFunction* Eq = SvFn(UKismetStringLibrary::StaticClass(), TEXT("EqualEqual_StrStr"));
								Schema->TryCreateConnection(Name(), FindPinCI(Eq, TEXT("A"), EGPD_Input));
								Schema->TryCreateConnection(MakeVarGet(TEXT("RcTgtName")), FindPinCI(Eq, TEXT("B"), EGPD_Input));
								SvBranch(EExec, SvAnd(SvOut(Eq), Watching()), [&](UEdGraphPin*& TExec) {
									SvBranch(TExec, MinutePass(), [&](UEdGraphPin*& MExec) {
										OqLog(MExec, SvCat(SvCat(SvLit(TEXT("recon: watching ")), TgtLine()),
											SvCat(SvCat(SvLit(TEXT(" owner=")), SvStr(IslState(Isl, TEXT("faction")), 0)), SvCat(SvLit(TEXT(" known=")), SvStr(IslState(Isl, TEXT("isKnownIsland")), 0)))));
									});
									SvBranch(TExec, SvAnd(IslState(Isl, TEXT("isKnownIsland")), SvNot(MakeVarGet(TEXT("bRcTgtKnown")))), [&](UEdGraphPin*& DExec) {
										OqLogText(DExec, TEXT("recon: the target island is now discovered"));
										OqSet(DExec, TEXT("bRcReconHit"), nullptr, TEXT("true"));
									});
									SvBranch(TExec, NotPirate, [&](UEdGraphPin*& DExec) {
										OqLogText(DExec, TEXT("recon: the target island is no longer a pirate island"));
										OqSet(DExec, TEXT("bRcReconHit"), nullptr, TEXT("true"));
									});
								});
							});
							SvBranch(WExec, Watching(), [&](UEdGraphPin*& QExec) {
								if (bStore)
								{
									SvBranch(QExec, SvNot(MakeVarGet(TEXT("bRcTgtStored"))), [&](UEdGraphPin*& StExec) {
										UK2Node_CallFunction* Create = SvFn(UGameplayStatics::StaticClass(), TEXT("CreateSaveGameObject"));
										FindPinCI(Create, TEXT("SaveGameClass"), EGPD_Input)->DefaultObject = GenSaveCls;
										if (Create->FindPin(UEdGraphSchema_K2::PN_Execute)) LinkExec(StExec, Create);
										UEdGraphPin* Obj = SvPureCast(SvOut(Create), GenSaveCls);
										GsCall(StExec, GsSet, Obj, TEXT("recon2.target"), MakeVarGet(TEXT("RcTgtName")));
										UK2Node_CallFunction* Save = GsStatic(StExec, TEXT("SaveGameToSlot"));
										Schema->TryCreateConnection(SvOut(Create), FindPinCI(Save, TEXT("SaveGameObject"), EGPD_Input));
										OqSet(StExec, TEXT("bRcTgtStored"), nullptr, TEXT("true"));
										OqLog(StExec, SvCat(SvCat(SvLit(TEXT("recon: kept target ")), MakeVarGet(TEXT("RcTgtName"))), SvCat(SvLit(TEXT(" in save slot ")), MakeVarGet(TEXT("RcSlot")))));
									});
								}
								OqSet(QExec, TEXT("RcNear"), nullptr, TEXT("999"));
								OqSet(QExec, TEXT("RcNearShip"), nullptr, TEXT("none"));
								OqGetAll(QExec, NauticalShipClass);
								EmitForEachVarArray(QExec, TEXT("TempActors"), TEXT("LoopIdxA"), [&](UEdGraphPin*& EExec, UEdGraphPin* ElemPin) {
									UEdGraphPin* Ship = SvPureCast(ElemPin, NauticalShipClass);
									UEdGraphPin* Home = OqGetMember(Ship, OwningP, NauticalShipClass);
									SvBranch(EExec, EmitIsValid(Graph, Schema, Home), [&](UEdGraphPin*& VExec) {
										SvBranch(VExec, OqStrEq(IslState(Home, TEXT("faction")), TEXT("Player")), [&](UEdGraphPin*& SExec3) {
											UEdGraphPin *GX = nullptr, *GY = nullptr;
											OqGridXY(SExec3, ElemPin, GX, GY);
											UK2Node_CallFunction* Mx = SvFn(UKismetMathLibrary::StaticClass(), TEXT("Max"));
											Schema->TryCreateConnection(OqAbs(OqInt(TEXT("Subtract_IntInt"), GX, MakeVarGet(TEXT("RcTgtX")))), FindPinCI(Mx, TEXT("A"), EGPD_Input));
											Schema->TryCreateConnection(OqAbs(OqInt(TEXT("Subtract_IntInt"), GY, MakeVarGet(TEXT("RcTgtY")))), FindPinCI(Mx, TEXT("B"), EGPD_Input));
											UEdGraphPin* D = SvOut(Mx);
											SvBranch(SExec3, OqInt(TEXT("Less_IntInt"), D, MakeVarGet(TEXT("RcNear"))), [&](UEdGraphPin*& NExec) {
												OqSet(NExec, TEXT("RcNear"), D, nullptr);
												OqSet(NExec, TEXT("RcNearShip"), SvStr(OqBreakPin(OqGetMember(Ship, ShipStateP, NauticalShipClass), ShipS, TEXT("shipName")), 0), nullptr);
											});
										});
									});
								});
								SvBranch(QExec, MinutePass(), [&](UEdGraphPin*& MExec) {
									OqLog(MExec, SvCat(SvCat(SvLit(TEXT("recon: nearest ship ")), MakeVarGet(TEXT("RcNearShip"))),
										SvCat(SvCat(SvLit(TEXT(" is ")), SvStr(MakeVarGet(TEXT("RcNear")), 0)), SvLit(TEXT(" squares from the target")))));
								});
								SvBranch(QExec, SvIntIs(MakeVarGet(TEXT("RcNear")), TEXT("LessEqual_IntInt"), 1), [&](UEdGraphPin*& NExec) {
									OqLog(NExec, SvCat(SvCat(SvLit(TEXT("recon: ")), MakeVarGet(TEXT("RcNearShip"))), SvLit(TEXT(" has reached the target"))));
									OqSet(NExec, TEXT("bRcReconHit"), nullptr, TEXT("true"));
								});
								SvBranch(QExec, MakeVarGet(TEXT("bRcReconHit")), [&](UEdGraphPin*& CExec) {
									OqSet(CExec, TEXT("bRcReconDone"), nullptr, TEXT("true"));
									OqSet(CExec, TEXT("bRcReportDue"), nullptr, TEXT("true"));
									OqLogText(CExec, TEXT("recon: target reached - sending Birman's report notice (quest.rc.recon2.report.v2)"));
								});
							});
						});
						// The pass after the write: does the game still list it? (started stays true; the card should close)
						SvBranch(SExec, SvAnd(MakeVarGet(TEXT("bRcReconDone")), IsLogPass), [&](UEdGraphPin*& LExec) {
							OqLogText(LExec, TEXT("recon: report notice sent this session; the Recon report count above shows whether it paid"));
						});
					}
				}

				// One-off: name the widget classes that draw HUD message rows (pass 12, once quests are listed), so the
				// quest-card painter can be pointed at the Messages list.
				{
					auto WOr = [&](UEdGraphPin* A, UEdGraphPin* B) -> UEdGraphPin* {
						UK2Node_CallFunction* Or = SvFn(UKismetMathLibrary::StaticClass(), TEXT("BooleanOR"));
						Schema->TryCreateConnection(A, FindPinCI(Or, TEXT("A"), EGPD_Input));
						Schema->TryCreateConnection(B, FindPinCI(Or, TEXT("B"), EGPD_Input));
						return SvOut(Or);
					};
					auto WHas = [&](UEdGraphPin* In, UEdGraphPin* Sub, const TCHAR* Lit) -> UEdGraphPin* {
						UK2Node_CallFunction* C = SvFn(UKismetStringLibrary::StaticClass(), TEXT("Contains"));
						Schema->TryCreateConnection(In, FindPinCI(C, TEXT("SearchIn"), EGPD_Input));
						if (Sub) Schema->TryCreateConnection(Sub, FindPinCI(C, TEXT("Substring"), EGPD_Input));
						else Schema->TrySetDefaultValue(*FindPinCI(C, TEXT("Substring"), EGPD_Input), Lit);
						return SvOut(C);
					};
					UEdGraphPin* WPass = WOr(SvIntIs(MakeVarGet(TEXT("SilverProbePass")), TEXT("EqualEqual_IntInt"), 4), SvIntIs(MakeVarGet(TEXT("SilverProbePass")), TEXT("EqualEqual_IntInt"), 8));
					SvBranch(SExec, WPass, [&](UEdGraphPin*& WExec) {
						UK2Node_CallFunction* All = SvFn(UWidgetBlueprintLibrary::StaticClass(), TEXT("GetAllWidgetsOfClass"));
						Schema->TryCreateConnection(SSelf, FindPinCI(All, TEXT("WorldContextObject"), EGPD_Input));
						FindPinCI(All, TEXT("WidgetClass"), EGPD_Input)->DefaultObject = UUserWidget::StaticClass();
						Schema->TrySetDefaultValue(*FindPinCI(All, TEXT("TopLevelOnly"), EGPD_Input), TEXT("false"));
						LinkExec(WExec, All);
						UK2Node_VariableSet* Keep = MakeVarSet(TEXT("RcWidgets"));
						Schema->TryCreateConnection(FindPinCI(All, TEXT("FoundWidgets"), EGPD_Output), FindPinCI(Keep, TEXT("RcWidgets"), EGPD_Input));
						LinkExec(WExec, Keep);
						SvBranch(WExec, SvNot(WHas(MakeVarGet(TEXT("RcSeenClasses")), nullptr, TEXT("|"))), [&](UEdGraphPin*& CExec) {
							UK2Node_VariableSet* Clr = MakeVarSet(TEXT("RcSeenClasses"));
							Schema->TrySetDefaultValue(*FindPinCI(Clr, TEXT("RcSeenClasses"), EGPD_Input), TEXT("|"));
							LinkExec(CExec, Clr);
						});
						EmitForEachVarArray(WExec, TEXT("RcWidgets"), TEXT("LoopIdxA"), [&](UEdGraphPin*& EExec, UEdGraphPin* ElemPin) {
							UK2Node_CallFunction* Cls = SvFn(UGameplayStatics::StaticClass(), TEXT("GetObjectClass"));
							Schema->TryCreateConnection(ElemPin, FindPinCI(Cls, TEXT("Object"), EGPD_Input));
							UK2Node_CallFunction* Nm = SvFn(UKismetSystemLibrary::StaticClass(), TEXT("GetObjectName"));
							Schema->TryCreateConnection(SvOut(Cls), FindPinCI(Nm, TEXT("Object"), EGPD_Input));
							UEdGraphPin* Name = SvOut(Nm);
							auto Has = [&](UEdGraphPin* In, UEdGraphPin* Sub, const TCHAR* Lit) -> UEdGraphPin* {
								UK2Node_CallFunction* C = SvFn(UKismetStringLibrary::StaticClass(), TEXT("Contains"));
								Schema->TryCreateConnection(In, FindPinCI(C, TEXT("SearchIn"), EGPD_Input));
								if (Sub) Schema->TryCreateConnection(Sub, FindPinCI(C, TEXT("Substring"), EGPD_Input));
								else Schema->TrySetDefaultValue(*FindPinCI(C, TEXT("Substring"), EGPD_Input), Lit);
								return SvOut(C);
							};
							UEdGraphPin* Want = nullptr;
							for (const TCHAR* W : std::initializer_list<const TCHAR*>{ TEXT("Notif"), TEXT("Message"), TEXT("Event"), TEXT("Entry"), TEXT("Announce"), TEXT("Row") })
							{
								UEdGraphPin* H = Has(Name, nullptr, W);
								if (!Want) { Want = H; continue; }
								UK2Node_CallFunction* Or = SvFn(UKismetMathLibrary::StaticClass(), TEXT("BooleanOR"));
								Schema->TryCreateConnection(Want, FindPinCI(Or, TEXT("A"), EGPD_Input));
								Schema->TryCreateConnection(H, FindPinCI(Or, TEXT("B"), EGPD_Input));
								Want = SvOut(Or);
							}
							UEdGraphPin* Bar = SvCat(SvCat(SvLit(TEXT("|")), Name), SvLit(TEXT("|")));
							SvBranch(EExec, SvAnd(Want, SvNot(Has(MakeVarGet(TEXT("RcSeenClasses")), Bar, nullptr))), [&](UEdGraphPin*& NExec) {
								UK2Node_VariableSet* Add = MakeVarSet(TEXT("RcSeenClasses"));
								Schema->TryCreateConnection(SvCat(MakeVarGet(TEXT("RcSeenClasses")), SvCat(Name, SvLit(TEXT("|")))), FindPinCI(Add, TEXT("RcSeenClasses"), EGPD_Input));
								LinkExec(NExec, Add);
								OqLog(NExec, SvCat(SvLit(TEXT("widgets: HUD row class ")), Name));
							});
						});
						// Also kept in a small save slot of its own (RoyalClaws_widgets.sav), so a full mod log cannot lose it.
						if (UClass* WSaveCls = SvFindClass(TEXT("GenericSaveGame")))
						{
							if (UFunction* WSet = WSaveCls->FindFunctionByName(TEXT("SetString")))
							{
								UK2Node_CallFunction* Create = SvFn(UGameplayStatics::StaticClass(), TEXT("CreateSaveGameObject"));
								FindPinCI(Create, TEXT("SaveGameClass"), EGPD_Input)->DefaultObject = WSaveCls;
								if (Create->FindPin(UEdGraphSchema_K2::PN_Execute)) LinkExec(WExec, Create);
								UK2Node_CallFunction* SetN = MakeCall(Graph, WSet);
								Schema->TryCreateConnection(SvPureCast(SvOut(Create), WSaveCls), SetN->FindPin(UEdGraphSchema_K2::PN_Self, EGPD_Input));
								int32 StrIdx = 0;
								for (UEdGraphPin* P : SetN->Pins)
								{
									if (!P || P->Direction != EGPD_Input || P->PinType.PinCategory != UEdGraphSchema_K2::PC_String) continue;
									if (StrIdx == 0) Schema->TrySetDefaultValue(*P, TEXT("widgets.classes"));
									else Schema->TryCreateConnection(MakeVarGet(TEXT("RcSeenClasses")), P);
									++StrIdx;
								}
								LinkExec(WExec, SetN);
								UK2Node_CallFunction* Save = SvFn(UGameplayStatics::StaticClass(), TEXT("SaveGameToSlot"));
								Schema->TryCreateConnection(SvOut(Create), FindPinCI(Save, TEXT("SaveGameObject"), EGPD_Input));
								Schema->TrySetDefaultValue(*FindPinCI(Save, TEXT("SlotName"), EGPD_Input), TEXT("RoyalClaws_widgets"));
								Schema->TrySetDefaultValue(*FindPinCI(Save, TEXT("UserIndex"), EGPD_Input), TEXT("0"));
								LinkExec(WExec, Save);
							}
						}
					});
				}

				// The start: PlayerController_Play.HandleHudAction(HudAction{action=dev_startQuest, paramName=quest key}).
				UFunction* HandleFn = PcPlayClass ? PcPlayClass->FindFunctionByName(TEXT("HandleHudAction")) : nullptr;
				UE_LOG(LogRoyalClawsBuild, Display, TEXT("[Favour] HandleHudAction=%s HudAction=%s"), HandleFn ? *DescribeFunction(HandleFn) : TEXT("missing"),
					HudActionStruct ? *HudActionStruct->GetPathName() : TEXT("missing"));
				if (OqCallable(HandleFn) && HudActionStruct)
				{
					auto StartOne = [&](const TCHAR* QKey, UEdGraphPin* IsPass) {
						struct { const TCHAR* Key; } Q{ QKey };
						SvBranch(SExec, IsPass, [&](UEdGraphPin*& AExec) {
							auto DoStart = [&](UEdGraphPin*& DExec) {
								UK2Node_CallFunction* GetPc = SvFn(UGameplayStatics::StaticClass(), TEXT("GetPlayerController"));
								Schema->TryCreateConnection(SSelf, FindPinCI(GetPc, TEXT("WorldContextObject"), EGPD_Input));
								Schema->TrySetDefaultValue(*FindPinCI(GetPc, TEXT("PlayerIndex"), EGPD_Input), TEXT("0"));
								UEdGraphPin* PcPin = SvPureCast(SvOut(GetPc), PcPlayClass);
								SvBranch(DExec, EmitIsValid(Graph, Schema, PcPin), [&](UEdGraphPin*& VExec) {
									UK2Node_MakeStruct* MakeHud = NewObject<UK2Node_MakeStruct>(Graph);
									MakeHud->StructType = HudActionStruct;
									MakeHud->bMadeAfterOverridePinRemoval = true;
									Graph->AddNode(MakeHud, false, false);
									MakeHud->CreateNewGuid();
									MakeHud->PostPlacedNewNode();
									MakeHud->AllocateDefaultPins();
									if (UEdGraphPin* A = FindPinCI(MakeHud, TEXT("action"), EGPD_Input)) Schema->TrySetDefaultValue(*A, TEXT("dev_startQuest"));
									if (UEdGraphPin* PN = FindPinCI(MakeHud, TEXT("paramName"), EGPD_Input)) Schema->TrySetDefaultValue(*PN, Q.Key);
									if (UEdGraphPin* PS = FindPinCI(MakeHud, TEXT("paramString"), EGPD_Input)) Schema->TrySetDefaultValue(*PS, Q.Key);
									UEdGraphPin* HudOut = nullptr;
									for (UEdGraphPin* P : MakeHud->Pins) { if (P && P->Direction == EGPD_Output) { HudOut = P; break; } }
									UK2Node_CallFunction* Call = MakeCall(Graph, HandleFn);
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
									UEdGraphPin* After = OqHas(VExec, StartedProp, StartedKind, Q.Key);
									OqLog(VExec, SvCat(SvLit(*FString::Printf(TEXT("start: sent dev_startQuest %s; started now="), Q.Key)), After ? SvStr(After, 0) : SvLit(TEXT("?"))));
								});
								SvBranch(DExec, SvNot(EmitIsValid(Graph, Schema, PcPin)), [&](UEdGraphPin*& NExec) {
									OqLogText(NExec, FString::Printf(TEXT("start: %s NOT sent - player controller 0 is not a PlayerController_Play"), Q.Key));
								});
							};
							UEdGraphPin* Before = OqHas(AExec, StartedProp, StartedKind, Q.Key);
							if (Before)
							{
								SvBranch(AExec, SvNot(Before), DoStart);
								SvBranch(AExec, Before, [&](UEdGraphPin*& SExec2) { OqLogText(SExec2, FString::Printf(TEXT("start: skipped - %s already started"), Q.Key)); });
							}
							else
							{
								DoStart(AExec);
							}
						});
					};
					for (const FOqQuest& Q : OqQuests)
					{
						UEdGraphPin* Due = SvIntIs(MakeVarGet(TEXT("SilverProbePass")), TEXT("EqualEqual_IntInt"), Q.Pass);
						// Birman's named recon is only offered when the mod found a pirate island to send the player to.
						if (FCString::Strcmp(Q.Key, TEXT("quest.rc.recon2.v2")) == 0) Due = SvAnd(Due, MakeVarGet(TEXT("bRcTgtPicked")));
						StartOne(Q.Key, Due);
					}
					// Birman's report notice, once a ship has reached his target (set by the recon watch above).
					StartOne(TEXT("quest.rc.recon2.report.v2"), MakeVarGet(TEXT("bRcReportDue")));
					{
						UK2Node_VariableSet* Clr = MakeVarSet(TEXT("bRcReportDue"));
						Schema->TrySetDefaultValue(*FindPinCI(Clr, TEXT("bRcReportDue"), EGPD_Input), TEXT("false"));
						LinkExec(SExec, Clr);
					}
				}
				else
				{
					UE_LOG(LogRoyalClawsBuild, Warning, TEXT("[Favour] starts not wired (HandleHudAction or HudAction unusable)"));
				}

				// --- API1 probe (Patch 34 ModAPI, test build only): colony health, a one-off test letter, onTaxPaid, the sixth
				//     radiant Claw quest and two table dumps. Every line starts "[RoyalClaws] API1". Its own optional part: Main
				//     drops these nodes (Api1Nodes) and builds on if BP_MapLoad does not compile with them. ---
				Api1Start = Graph->Nodes.Num();
				{
					UFunction* A1QueueFn = ModApiClass->FindFunctionByName(TEXT("QueueMailNotif"));
					UFunction* DaysFn = ArcoSystemsClass ? ArcoSystemsClass->FindFunctionByName(TEXT("GetDaysUntilTaxDay")) : nullptr;
					UE_LOG(LogRoyalClawsBuild, Display, TEXT("[API1] QueueMailNotif=%s GetDaysUntilTaxDay=%s"), A1QueueFn ? *DescribeFunction(A1QueueFn) : TEXT("missing"), DaysFn ? *DescribeFunction(DaysFn) : TEXT("missing"));
					const FString ModId = TEXT("RoyalClaws");
					const FString LetterKey = TEXT("rc_api1_testletter");
					auto A1Log = [&](UEdGraphPin*& Exec, UEdGraphPin* Line) {
						EmitLogPin(Graph, Schema, ModApiClass, Exec, SApi, SSelf, TEXT("[RoyalClaws] API1 "), Line);
					};
					auto A1LogText = [&](UEdGraphPin*& Exec, const FString& Msg) {
						EmitLog(Graph, Schema, ModApiClass, Exec, SApi, SSelf, FString(TEXT("[RoyalClaws] API1 ")) + Msg);
					};
					auto A1Var = [&](const TCHAR* V) -> UEdGraphPin* { return SvStr(MakeVarGet(V), 0); };
					auto A1Set = [&](UEdGraphPin*& Exec, const TCHAR* Var, UEdGraphPin* Value, const TCHAR* Literal) {
						UK2Node_VariableSet* S = MakeVarSet(Var);
						UEdGraphPin* In = FindPinCI(S, Var, EGPD_Input);
						if (Value) Schema->TryCreateConnection(Value, In); else Schema->TrySetDefaultValue(*In, Literal);
						LinkExec(Exec, S);
					};
					auto A1Pin = [&](UK2Node_CallFunction* N, const TCHAR* Pin, const FString& V) {
						if (UEdGraphPin* P = FindPinCI(N, Pin, EGPD_Input)) Schema->TrySetDefaultValue(*P, V);
						else UE_LOG(LogRoyalClawsBuild, Warning, TEXT("[API1] %s has no pin %s"), *N->GetFunctionName().ToString(), Pin);
					};
					auto A1Api = [&](UEdGraphPin*& Exec, const TCHAR* Fn) -> UK2Node_CallFunction* {
						UK2Node_CallFunction* N = MakeModApiCall(Graph, ModApiClass, Fn, SApi, SSelf);
						if (N->FindPin(TEXT("modId"), EGPD_Input)) A1Pin(N, TEXT("modId"), ModId);  // FindPinCI logs an error when a pin is missing
						if (N->FindPin(UEdGraphSchema_K2::PN_Execute)) LinkExec(Exec, N);
						return N;
					};
					auto A1Or = [&](UEdGraphPin* A, UEdGraphPin* B) -> UEdGraphPin* {
						UK2Node_CallFunction* N = SvFn(UKismetMathLibrary::StaticClass(), TEXT("BooleanOR"));
						Schema->TryCreateConnection(A, FindPinCI(N, TEXT("A"), EGPD_Input));
						Schema->TryCreateConnection(B, FindPinCI(N, TEXT("B"), EGPD_Input));
						return SvOut(N);
					};
					auto A1IntOp = [&](const TCHAR* Op, UEdGraphPin* A, UEdGraphPin* B) -> UEdGraphPin* {
						UK2Node_CallFunction* N = SvFn(UKismetMathLibrary::StaticClass(), Op);
						Schema->TryCreateConnection(A, FindPinCI(N, TEXT("A"), EGPD_Input));
						Schema->TryCreateConnection(B, FindPinCI(N, TEXT("B"), EGPD_Input));
						return SvOut(N);
					};
					auto A1DaysUntilTax = [&](UEdGraphPin*& Exec) -> UEdGraphPin* {
						if (!OqCallable(DaysFn)) return SvLit(TEXT("?"));
						UK2Node_CallFunction* GetSys = SvFn(UGameplayStatics::StaticClass(), TEXT("GetActorOfClass"));
						Schema->TryCreateConnection(SSelf, FindPinCI(GetSys, TEXT("WorldContextObject"), EGPD_Input));
						FindPinCI(GetSys, TEXT("ActorClass"), EGPD_Input)->DefaultObject = ArcoSystemsClass;
						if (GetSys->FindPin(UEdGraphSchema_K2::PN_Execute)) LinkExec(Exec, GetSys);
						UK2Node_CallFunction* D = MakeCall(Graph, DaysFn);
						Schema->TryCreateConnection(SvPureCast(SvOut(GetSys), ArcoSystemsClass), D->FindPin(UEdGraphSchema_K2::PN_Self, EGPD_Input));
						if (D->FindPin(UEdGraphSchema_K2::PN_Execute)) LinkExec(Exec, D);
						return SvStr(SvOut(D), 0);
					};
					// The rotation and favour state the main map-load path keeps.
					auto A1State = [&](UEdGraphPin*& Exec) -> UEdGraphPin* {
						UEdGraphPin* L = SvCat(SvLit(TEXT("day=")), A1Var(TEXT("Api1Day")));
						L = SvCat(L, SvCat(SvLit(TEXT(" daysUntilTax=")), A1DaysUntilTax(Exec)));
						for (const TCHAR* V : std::initializer_list<const TCHAR*>{ TEXT("ActiveHouse"), TEXT("LastPaidHouse"), TEXT("DisplayedHouse"), TEXT("bSaveLoaded"), TEXT("MuralCount"), TEXT("RcBand_0"), TEXT("RcBand_1"), TEXT("RcBand_2"), TEXT("SilverProbePass") })
							L = SvCat(L, SvCat(SvLit(FString::Printf(TEXT(" %s="), V)), A1Var(V)));
						L = SvCat(L, SvCat(SvLit(TEXT(" regard=")), SvCat(SvCat(A1Var(TEXT("RcRegard_0")), SvLit(TEXT(" / "))), SvCat(SvCat(A1Var(TEXT("RcRegard_1")), SvLit(TEXT(" / "))), A1Var(TEXT("RcRegard_2"))))));
						return SvCat(L, SvCat(SvLit(TEXT(" discount=")), A1Var(TEXT("MuralDiscountLog"))));
					};
					auto A1EvtPin = [&](UK2Node_CustomEvent* Evt, const TCHAR* Name) -> UEdGraphPin* {
						UEdGraphPin* P = FindPinCI(Evt, Name, EGPD_Output);
						if (!P) UE_LOG(LogRoyalClawsBuild, Warning, TEXT("[API1] %s has no pin %s"), *Evt->CustomFunctionName.ToString(), Name);
						return P;
					};

					// 1. onLoadingFinished: health line, the sixth quest's definition, save data, and the table dumps once.
					{
						UEdGraphPin* E = FindPinCI(Api1LoadEvt, UEdGraphSchema_K2::PN_Then.ToString(), EGPD_Output);
						A1Log(E, SvCat(SvLit(TEXT("mapload ok ")), A1State(E)));
						UEdGraphPin* L = SvCat(SvLit(TEXT("q6 def=")), OqHasQuest(E, TEXT("quest.radient.claw.6")));
						L = SvCat(L, SvCat(SvLit(TEXT(" q5 def=")), OqHasQuest(E, TEXT("quest.radient.claw.5"))));
						UK2Node_CallFunction* Keys = A1Api(E, TEXT("ListModSaveDataKeys"));
						L = SvCat(L, SvCat(SvLit(TEXT(" saveKeys=")), SvStr(SvOut(Keys), 0)));
						UK2Node_CallFunction* HasLetter = A1Api(E, TEXT("HasModSaveData"));
						A1Pin(HasLetter, TEXT("Key"), LetterKey);
						L = SvCat(L, SvCat(SvLit(TEXT(" testLetterKey=")), SvStr(SvOut(HasLetter), 0)));
						UK2Node_CallFunction* Tables = A1Api(E, TEXT("ListDataTables"));
						L = SvCat(L, SvCat(SvLit(TEXT(" tables=")), SvStr(SvOut(Tables), 0)));
						for (const TCHAR* T : std::initializer_list<const TCHAR*>{ TEXT("SupplyShipOffers"), TEXT("CommonIcons"), TEXT("Quests_Lookup") })
						{
							UK2Node_CallFunction* Has = A1Api(E, TEXT("HasDataTable"));
							A1Pin(Has, TEXT("datatableName"), T);
							L = SvCat(L, SvCat(SvLit(FString::Printf(TEXT(" %s="), T)), SvStr(SvOut(Has), 0)));
						}
						A1Log(E, L);
						SvBranch(E, SvNot(MakeVarGet(TEXT("bApi1Dumped"))), [&](UEdGraphPin*& DExec) {
							A1Set(DExec, TEXT("bApi1Dumped"), nullptr, TEXT("true"));
							UK2Node_CallFunction* D1 = A1Api(DExec, TEXT("DumpDataTableToLogFolder"));
							A1Pin(D1, TEXT("datatableName"), TEXT("CommonIcons"));
							UK2Node_CallFunction* Has = A1Api(DExec, TEXT("HasDataTable"));
							A1Pin(Has, TEXT("datatableName"), TEXT("SupplyShipOffers"));
							SvBranch(DExec, SvOut(Has), [&](UEdGraphPin*& X) {
								UK2Node_CallFunction* D2 = A1Api(X, TEXT("DumpDataTableToLogFolder"));
								A1Pin(D2, TEXT("datatableName"), TEXT("SupplyShipOffers"));
								A1LogText(X, TEXT("dumped CommonIcons.json and SupplyShipOffers.json (SupplyShipOffers was listed)"));
							});
							// Not listed: register the asset under that name (as the mod does for its own four tables), then
							// dump it. Last in this event: a failed load stops the chain here.
							SvBranch(DExec, SvNot(SvOut(Has)), [&](UEdGraphPin*& X) {
								A1LogText(X, TEXT("dumped CommonIcons.json; SupplyShipOffers not listed, registering /Game/Data/SupplyShipOffers"));
								EmitRegisterDataTable(Graph, Schema, ModApiClass, X, SApi, SSelf, TEXT("SupplyShipOffers"), TEXT("/Game/Data/SupplyShipOffers.SupplyShipOffers"));
								UK2Node_CallFunction* D2 = A1Api(X, TEXT("DumpDataTableToLogFolder"));
								A1Pin(D2, TEXT("datatableName"), TEXT("SupplyShipOffers"));
								A1LogText(X, TEXT("registered and dumped SupplyShipOffers.json"));
							});
						});
					}

					// 2. onDayStart: the game day, for the other lines, and one short line a day.
					if (Api1DayEvt)
					{
						UEdGraphPin* E = FindPinCI(Api1DayEvt, UEdGraphSchema_K2::PN_Then.ToString(), EGPD_Output);
						A1Set(E, TEXT("Api1Day"), A1EvtPin(Api1DayEvt, TEXT("day")), nullptr);
						UEdGraphPin* L = SvCat(SvLit(TEXT("day ")), A1Var(TEXT("Api1Day")));
						L = SvCat(L, SvCat(SvLit(TEXT(" daysUntilTax=")), A1DaysUntilTax(E)));
						L = SvCat(L, SvCat(SvLit(TEXT(" ActiveHouse=")), A1Var(TEXT("ActiveHouse"))));
						A1Log(E, SvCat(L, SvCat(SvLit(TEXT(" LastPaidHouse=")), A1Var(TEXT("LastPaidHouse")))));
					}

					// 3. onTaxPaid: every argument, the mod's own houses at that moment, then the watch reports when the rotation follows.
					if (Api1TaxEvt)
					{
						UEdGraphPin* E = FindPinCI(Api1TaxEvt, UEdGraphSchema_K2::PN_Then.ToString(), EGPD_Output);
						A1Set(E, TEXT("Api1GoodsNames"), A1EvtPin(Api1TaxEvt, TEXT("goodsNames")), nullptr);
						A1Set(E, TEXT("Api1GoodsCounts"), A1EvtPin(Api1TaxEvt, TEXT("goodsCounts")), nullptr);
						A1Set(E, TEXT("Api1GoodsStr"), nullptr, TEXT(""));
						EmitForEachVarArray(E, TEXT("Api1GoodsNames"), TEXT("Api1GoodsIdx"), [&](UEdGraphPin*& B, UEdGraphPin* NameElem) {
							UK2Node_CallArrayFunction* Get = MakeArrayFn(TEXT("Array_Get"));
							Schema->TryCreateConnection(MakeVarGet(TEXT("Api1GoodsCounts")), FindPinCI(Get, TEXT("TargetArray"), EGPD_Input));
							Schema->TryCreateConnection(MakeVarGet(TEXT("Api1GoodsIdx")), FindPinCI(Get, TEXT("Index"), EGPD_Input));
							UEdGraphPin* Piece = SvCat(SvCat(SvLit(TEXT(" ")), SvStr(NameElem, 0)), SvCat(SvLit(TEXT("x")), SvStr(FindPinCI(Get, TEXT("Item"), EGPD_Output), 0)));
							A1Set(B, TEXT("Api1GoodsStr"), SvCat(MakeVarGet(TEXT("Api1GoodsStr")), Piece), nullptr);
						});
						UEdGraphPin* L = SvLit(TEXT("onTaxPaid"));
						for (const TCHAR* P : std::initializer_list<const TCHAR*>{ TEXT("ship"), TEXT("dock"), TEXT("faction"), TEXT("thresholdRowName"), TEXT("amountPaid"), TEXT("amountOwed") })
							L = SvCat(L, SvCat(SvLit(FString::Printf(TEXT(" %s="), P)), SvStr(A1EvtPin(Api1TaxEvt, P), 0)));
						L = SvCat(L, SvCat(SvLit(TEXT(" goods=")), SvCat(SvStr(MakeVarGet(TEXT("Api1GoodsNames")), 0), A1Var(TEXT("Api1GoodsStr")))));
						L = SvCat(L, SvLit(TEXT(" |")));
						for (const TCHAR* V : std::initializer_list<const TCHAR*>{ TEXT("ActiveHouse"), TEXT("LastPaidHouse"), TEXT("DisplayedHouse"), TEXT("IsTaxShipPresent"), TEXT("WasShipDocked"), TEXT("Api1Day") })
							L = SvCat(L, SvCat(SvLit(FString::Printf(TEXT(" %s="), V)), A1Var(V)));
						A1Log(E, L);
						A1Set(E, TEXT("Api1TaxHouse"), MakeVarGet(TEXT("ActiveHouse")), nullptr);
						A1Set(E, TEXT("Api1TaxLast"), MakeVarGet(TEXT("LastPaidHouse")), nullptr);
						A1Set(E, TEXT("Api1TaxWait"), nullptr, TEXT("0"));
						A1Set(E, TEXT("bApi1TaxPending"), nullptr, TEXT("true"));
					}

					// 4. The 5 s watch: rotation after a tax payment, the test letter at 60 s, the radiant quests every 2 min.
					{
						UEdGraphPin* E = FindPinCI(Api1WatchEvt, UEdGraphSchema_K2::PN_Then.ToString(), EGPD_Output);
						{
							UK2Node_CallFunction* Add = SvFn(UKismetMathLibrary::StaticClass(), TEXT("Add_IntInt"));
							Schema->TryCreateConnection(MakeVarGet(TEXT("Api1Pass")), FindPinCI(Add, TEXT("A"), EGPD_Input));
							Schema->TrySetDefaultValue(*FindPinCI(Add, TEXT("B"), EGPD_Input), TEXT("1"));
							A1Set(E, TEXT("Api1Pass"), SvOut(Add), nullptr);
						}
						SvBranch(E, MakeVarGet(TEXT("bApi1TaxPending")), [&](UEdGraphPin*& X) {
							UK2Node_CallFunction* Inc = SvFn(UKismetMathLibrary::StaticClass(), TEXT("Add_IntInt"));
							Schema->TryCreateConnection(MakeVarGet(TEXT("Api1TaxWait")), FindPinCI(Inc, TEXT("A"), EGPD_Input));
							Schema->TrySetDefaultValue(*FindPinCI(Inc, TEXT("B"), EGPD_Input), TEXT("1"));
							A1Set(X, TEXT("Api1TaxWait"), SvOut(Inc), nullptr);
							auto Moved = [&]() {
								return A1Or(A1IntOp(TEXT("NotEqual_IntInt"), MakeVarGet(TEXT("ActiveHouse")), MakeVarGet(TEXT("Api1TaxHouse"))),
									A1IntOp(TEXT("NotEqual_IntInt"), MakeVarGet(TEXT("LastPaidHouse")), MakeVarGet(TEXT("Api1TaxLast"))));
							};
							auto Secs = [&]() {
								UK2Node_CallFunction* M = SvFn(UKismetMathLibrary::StaticClass(), TEXT("Multiply_IntInt"));
								Schema->TryCreateConnection(MakeVarGet(TEXT("Api1TaxWait")), FindPinCI(M, TEXT("A"), EGPD_Input));
								Schema->TrySetDefaultValue(*FindPinCI(M, TEXT("B"), EGPD_Input), TEXT("5"));
								return SvStr(SvOut(M), 0);
							};
							SvBranch(X, Moved(), [&](UEdGraphPin*& Y) {
								UEdGraphPin* L = SvCat(SvLit(TEXT("after tax: ActiveHouse ")), SvCat(SvCat(A1Var(TEXT("Api1TaxHouse")), SvLit(TEXT("->"))), A1Var(TEXT("ActiveHouse"))));
								L = SvCat(L, SvCat(SvLit(TEXT(" LastPaidHouse ")), SvCat(SvCat(A1Var(TEXT("Api1TaxLast")), SvLit(TEXT("->"))), A1Var(TEXT("LastPaidHouse")))));
								A1Log(Y, SvCat(L, SvCat(SvCat(SvLit(TEXT(", rotation ran about ")), Secs()), SvLit(TEXT(" s after onTaxPaid")))));
								A1Set(Y, TEXT("bApi1TaxPending"), nullptr, TEXT("false"));
							});
							SvBranch(X, SvAnd(SvNot(Moved()), SvIntIs(MakeVarGet(TEXT("Api1TaxWait")), TEXT("GreaterEqual_IntInt"), 120)), [&](UEdGraphPin*& Y) {
								A1Log(Y, SvCat(SvLit(TEXT("after tax: no rotation within 10 min, ActiveHouse=")), A1Var(TEXT("ActiveHouse"))));
								A1Set(Y, TEXT("bApi1TaxPending"), nullptr, TEXT("false"));
							});
						});

						// About 60 s after the map loaded: the test letter, once per save (save data key rc_api1_testletter).
						SvBranch(E, SvIntIs(MakeVarGet(TEXT("Api1Pass")), TEXT("EqualEqual_IntInt"), 12), [&](UEdGraphPin*& X) {
							A1Log(X, SvCat(SvLit(TEXT("state at 60 s ")), A1State(X)));
							UK2Node_CallFunction* Had = A1Api(X, TEXT("HasModSaveData"));
							A1Pin(Had, TEXT("Key"), LetterKey);
							UK2Node_CallFunction* Before = A1Api(X, TEXT("ReadModSaveData"));
							A1Pin(Before, TEXT("Key"), LetterKey);
							A1Pin(Before, TEXT("fallbackValue"), TEXT("(none)"));
							SvBranch(X, SvNot(SvOut(Had)), [&](UEdGraphPin*& Y) {
								A1Set(Y, TEXT("bApi1LetterOk"), nullptr, TEXT("false"));
								if (A1QueueFn)
								{
									const TCHAR* Codes[3] = { TEXT("p"), TEXT("b"), TEXT("t") };
									const TCHAR* Icons[3] = { TEXT("rc_face_persiana"), TEXT("rc_face_birman"), TEXT("rc_face_maine") };
									for (int32 h = 0; h < 3; ++h)
									{
										SvBranch(Y, SvIntIs(MakeVarGet(TEXT("ActiveHouse")), TEXT("EqualEqual_IntInt"), h), [&](UEdGraphPin*& Z) {
											UK2Node_CallFunction* Q = A1Api(Z, TEXT("QueueMailNotif"));
											A1Pin(Q, TEXT("title"), FString::Printf(TEXT("rc.api1.letter.%s.title"), Codes[h]));
											A1Pin(Q, TEXT("text"), FString::Printf(TEXT("rc.api1.letter.%s.body"), Codes[h]));
											A1Pin(Q, TEXT("iconKey"), Icons[h]);
											A1Set(Z, TEXT("bApi1LetterOk"), SvOut(Q), nullptr);
										});
									}
								}
								else
								{
									A1LogText(Y, TEXT("test letter: QueueMailNotif was not on the builder's stand-in, so it is not in this build"));
								}
								UK2Node_CallFunction* W = A1Api(Y, TEXT("WriteModSaveData"));
								A1Pin(W, TEXT("Key"), LetterKey);
								A1Pin(W, TEXT("Value"), TEXT("sent"));
								UK2Node_CallFunction* R = A1Api(Y, TEXT("ReadModSaveData"));
								A1Pin(R, TEXT("Key"), LetterKey);
								A1Pin(R, TEXT("fallbackValue"), TEXT("(none)"));
								UK2Node_CallFunction* H2 = A1Api(Y, TEXT("HasModSaveData"));
								A1Pin(H2, TEXT("Key"), LetterKey);
								UK2Node_CallFunction* K = A1Api(Y, TEXT("ListModSaveDataKeys"));
								UEdGraphPin* L = SvCat(SvLit(TEXT("test letter: QueueMailNotif=")), A1Var(TEXT("bApi1LetterOk")));
								L = SvCat(L, SvCat(SvLit(TEXT(" from ActiveHouse=")), A1Var(TEXT("ActiveHouse"))));
								L = SvCat(L, SvCat(SvLit(TEXT(" keyBefore=")), SvStr(SvOut(Had), 0)));
								L = SvCat(L, SvCat(SvLit(TEXT(" write=")), SvStr(SvOut(W), 0)));
								L = SvCat(L, SvCat(SvLit(TEXT(" readback=")), SvStr(SvOut(R), 0)));
								L = SvCat(L, SvCat(SvLit(TEXT(" hasNow=")), SvStr(SvOut(H2), 0)));
								A1Log(Y, SvCat(L, SvCat(SvLit(TEXT(" saveKeys=")), SvStr(SvOut(K), 0))));
							});
							SvBranch(X, SvOut(Had), [&](UEdGraphPin*& Y) {
								A1Log(Y, SvCat(SvCat(SvLit(TEXT("test letter: already sent in this save (rc_api1_testletter=")), SvStr(SvOut(Before), 0)), SvLit(TEXT("), not sent again"))));
							});
						});

						// Every 2 min (pass 2, 26, 50, ...): which radiant Claw quests the tracker has started and holds active,
						// one digit per quest.radient.claw.1..6 (1 yes, 0 no, ? unreadable). Logged only when it changes.
						UK2Node_CallFunction* Mod = SvFn(UKismetMathLibrary::StaticClass(), TEXT("Percent_IntInt"));
						Schema->TryCreateConnection(MakeVarGet(TEXT("Api1Pass")), FindPinCI(Mod, TEXT("A"), EGPD_Input));
						Schema->TrySetDefaultValue(*FindPinCI(Mod, TEXT("B"), EGPD_Input), TEXT("24"));
						SvBranch(E, SvIntIs(SvOut(Mod), TEXT("EqualEqual_IntInt"), 2), [&](UEdGraphPin*& X) {
							auto Bit = [&](UEdGraphPin* B) -> UEdGraphPin* {
								if (!B) return SvLit(TEXT("?"));
								UK2Node_CallFunction* B2I = SvFn(UKismetMathLibrary::StaticClass(), TEXT("Conv_BoolToInt"));
								Schema->TryCreateConnection(B, FindPinCI(B2I, TEXT("InBool"), EGPD_Input));
								return SvStr(SvOut(B2I), 0);
							};
							UEdGraphPin* St = SvLit(TEXT(""));
							UEdGraphPin* Ac = SvLit(TEXT(""));
							for (int32 n = 1; n <= 6; ++n)
							{
								const FString Key = FString::Printf(TEXT("quest.radient.claw.%d"), n);
								St = SvCat(St, Bit(OqHas(X, StartedProp, StartedKind, *Key)));
								Ac = SvCat(Ac, Bit(OqHas(X, ActiveProp, ActiveKind, *Key)));
							}
							UEdGraphPin* Line = SvCat(SvCat(SvLit(TEXT("radiant claw.1-6 started=")), St), SvCat(SvLit(TEXT(" active=")), Ac));
							UK2Node_CallFunction* Ne = SvFn(UKismetStringLibrary::StaticClass(), TEXT("NotEqual_StrStr"));
							Schema->TryCreateConnection(Line, FindPinCI(Ne, TEXT("A"), EGPD_Input));
							Schema->TryCreateConnection(MakeVarGet(TEXT("Api1QuestState")), FindPinCI(Ne, TEXT("B"), EGPD_Input));
							SvBranch(X, SvOut(Ne), [&](UEdGraphPin*& Y) {
								A1Set(Y, TEXT("Api1QuestState"), Line, nullptr);
								A1Log(Y, SvCat(SvCat(Line, SvLit(TEXT(" day="))), A1Var(TEXT("Api1Day"))));
							});
						});
					}
				}
				Api1End = Graph->Nodes.Num();
			}

			for (int32 i = SvStart; i < Graph->Nodes.Num(); ++i)
			{
				if (Api1Start >= 0 && i >= Api1Start && i < Api1End) Api1Nodes.Add(Graph->Nodes[i]);
				else SilverNodes.Add(Graph->Nodes[i]);
			}
			UE_LOG(LogRoyalClawsBuild, Display, TEXT("[SilverProbe] wired %d nodes; [API1] %d nodes"), SilverNodes.Num(), Api1Nodes.Num());
		}

		// Safety net for the optional parts: trial compile; if BP_MapLoad has errors, log them and drop that part's nodes.
		for (const TPair<const TCHAR*, TArray<UEdGraphNode*>*>& Part : { TPair<const TCHAR*, TArray<UEdGraphNode*>*>(TEXT("API1 probe"), &Api1Nodes), TPair<const TCHAR*, TArray<UEdGraphNode*>*>(TEXT("silver probe"), &SilverNodes), TPair<const TCHAR*, TArray<UEdGraphNode*>*>(TEXT("Blood Tithe cards"), &TitheNodes),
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
						Api1Nodes.Contains(N) ? TEXT("API1 probe") : SilverNodes.Contains(N) ? TEXT("silver probe") : TitheNodes.Contains(N) ? TEXT("Blood Tithe cards") : (DiscountNodes.Contains(N) ? TEXT("mural discount") : TEXT("main")), *N->ErrorMsg);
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
		if (SilverIconTex) Pal->ExplicitAssets.Add(SilverIconTex);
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

	UE_LOG(LogRoyalClawsBuild, Display, TEXT("=== RoyalClaws v1.3.3 Asset, Widget & Blueprint Generation SUCCEEDED! ==="));
	return 0;
}
