#include "RoyalClawsBuildCommandlet.h"

// Main is one very large function; MSVC warns (C4883) that it skips optimising it, and the build treats that as an
// error. Optimising this editor-only commandlet does not matter.
#ifdef _MSC_VER
#pragma warning(disable : 4883)
#endif

#include "AssetRegistry/AssetRegistryModule.h"
#include "AssetToolsModule.h"
#include "AutomatedAssetImportData.h"
#include "Blueprint/UserWidget.h"
#include "Blueprint/WidgetBlueprintLibrary.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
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
#include "Engine/CollisionProfile.h"
#include "Components/BoxComponent.h"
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
#include "Kismet/BlueprintSetLibrary.h"
#include "Components/PanelWidget.h"
#include "Kismet/GameplayStatics.h"
#include "Kismet/KismetArrayLibrary.h"
#include "Kismet/KismetMathLibrary.h"
#include "Kismet/KismetStringLibrary.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Kismet/KismetTextLibrary.h"
#include "Kismet/KismetNodeHelperLibrary.h"
#include "Camera/PlayerCameraManager.h"
#include "Engine/SCS_Node.h"
#include "Engine/SimpleConstructionScript.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Materials/Material.h"
#include "Materials/MaterialExpressionTextureSample.h"
#include "Materials/MaterialExpressionConstant.h"
#include "Materials/MaterialInstanceConstant.h"
#include "Kismet2/BlueprintEditorUtils.h"
#include "Kismet2/KismetEditorUtilities.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "Sound/SoundWave.h"
#include "Sound/SoundBase.h"
#include "Particles/ParticleSystem.h"
#include "Particles/ParticleSystemComponent.h"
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
				// Mural probe 8: log whether each added row took.
				UK2Node_CallFunction* OkStr = MakeCall(Graph, UKismetStringLibrary::StaticClass()->FindFunctionByName(TEXT("Conv_BoolToString")));
				Schema->TryCreateConnection(FindPinCI(AddRow, TEXT("ReturnValue"), EGPD_Output), FindPinCI(OkStr, TEXT("InBool"), EGPD_Input));
				EmitLogPin(Graph, Schema, ModApiClass, TailExec, ModApiPin, SelfPin,
					FString::Printf(TEXT("[RoyalClaws] Mural8 ADD_ROW %s %s ok="), *Cmd.TableOrLang, *Cmd.Target),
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
				const FNoticeDef Notices[] = {
					{ TEXT("EnvoyNotif_0"), TEXT("letter.royalclaws.envoy.persiana"), TEXT("rc.envoy.persiana.title"), TEXT("rc.envoy.persiana.body") },
					{ TEXT("EnvoyNotif_1"), TEXT("letter.royalclaws.envoy.birman"), TEXT("rc.envoy.birman.title"), TEXT("rc.envoy.birman.body") },
					{ TEXT("EnvoyNotif_2"), TEXT("letter.royalclaws.envoy.tama"), TEXT("rc.envoy.tama.title"), TEXT("rc.envoy.tama.body") },
				};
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
							PIcon->ImportText_Direct(TEXT("portrait_claws"), PIcon->ContainerPtrToValuePtr<void>(StructPtr), CDO, PPF_None);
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

	// ---- Mural probe 8 (test build only) ------------------------------------------------------------------------------
	// One wall mural per Claw: a frame (engine cube, default material) and a portrait panel (engine plane) with a
	// material of our own that samples the Claw's portrait. Probe 8 also learns the native GridActor.Footprint type:
	// it logs the property and tries to fill it for a 2 wide x 1 deep x 2 high footprint (X wide, Y deep, Z up).
	FString MuralDescribeProp(const FProperty* P)
	{
		return FString::Printf(TEXT("%s:%s(%s)"), *P->GetName(), *P->GetCPPType(), *P->GetClass()->GetName());
	}

	void MuralLogStruct(const UScriptStruct* S, int32 Depth)
	{
		if (!S || Depth > 3) return;
		FString Members;
		for (TFieldIterator<FProperty> It(S); It; ++It)
		{
			Members += MuralDescribeProp(*It) + TEXT(" ");
		}
		UE_LOG(LogRoyalClawsBuild, Display, TEXT("[Mural8] struct %s: %s"), *S->GetName(), *Members);
		for (TFieldIterator<FProperty> It(S); It; ++It)
		{
			if (const FStructProperty* SP = CastField<FStructProperty>(*It)) MuralLogStruct(SP->Struct, Depth + 1);
			else if (const FArrayProperty* AP = CastField<FArrayProperty>(*It))
			{
				if (const FStructProperty* ISP = CastField<FStructProperty>(AP->Inner)) MuralLogStruct(ISP->Struct, Depth + 1);
			}
			else if (const FSetProperty* SetP = CastField<FSetProperty>(*It))
			{
				if (const FStructProperty* ISP = CastField<FStructProperty>(SetP->ElementProp)) MuralLogStruct(ISP->Struct, Depth + 1);
			}
		}
	}

	void MuralLogProp(const FProperty* P)
	{
		UE_LOG(LogRoyalClawsBuild, Display, TEXT("[Mural8] Footprint property %s owner=%s"), *MuralDescribeProp(P), *P->GetOwnerVariant().GetName());
		if (const FStructProperty* SP = CastField<FStructProperty>(P)) MuralLogStruct(SP->Struct, 0);
		else if (const FArrayProperty* AP = CastField<FArrayProperty>(P))
		{
			UE_LOG(LogRoyalClawsBuild, Display, TEXT("[Mural8] Footprint array inner %s"), *MuralDescribeProp(AP->Inner));
			if (const FStructProperty* ISP = CastField<FStructProperty>(AP->Inner)) MuralLogStruct(ISP->Struct, 0);
		}
		else if (const FSetProperty* SetP = CastField<FSetProperty>(P))
		{
			UE_LOG(LogRoyalClawsBuild, Display, TEXT("[Mural8] Footprint set element %s"), *MuralDescribeProp(SetP->ElementProp));
			if (const FStructProperty* ISP = CastField<FStructProperty>(SetP->ElementProp)) MuralLogStruct(ISP->Struct, 0);
		}
		else if (const FObjectPropertyBase* OP = CastField<FObjectPropertyBase>(P))
		{
			UE_LOG(LogRoyalClawsBuild, Display, TEXT("[Mural8] Footprint object class %s"), OP->PropertyClass ? *OP->PropertyClass->GetPathName() : TEXT("?"));
		}
	}

	// Cells of a 2 x 1 x 2 footprint: X 0..1, Y 0, Z 0..1.
	const FIntVector MuralCells[4] = { FIntVector(0, 0, 0), FIntVector(1, 0, 0), FIntVector(0, 0, 1), FIntVector(1, 0, 1) };

	FString MuralExport(FProperty* P, const void* Ptr);

	// Tries to fill a footprint value. Returns how many leaf values it set.
	int32 MuralFill(FProperty* P, void* Ptr, int32 Depth)
	{
		if (!P || !Ptr || Depth > 3) return 0;
		UScriptStruct* IntVecStruct = TBaseStructure<FIntVector>::Get();
		UScriptStruct* IntPointStruct = TBaseStructure<FIntPoint>::Get();
		if (FStructProperty* SP = CastField<FStructProperty>(P))
		{
			if (SP->Struct == IntVecStruct) { *static_cast<FIntVector*>(Ptr) = FIntVector(2, 1, 2); return 1; }
			if (SP->Struct == IntPointStruct) { *static_cast<FIntPoint*>(Ptr) = FIntPoint(2, 1); return 1; }
			int32 N = 0;
			for (TFieldIterator<FProperty> It(SP->Struct); It; ++It)
			{
				N += MuralFill(*It, It->ContainerPtrToValuePtr<void>(Ptr), Depth + 1);
			}
			return N;
		}
		if (FArrayProperty* AP = CastField<FArrayProperty>(P))
		{
			FStructProperty* ISP = CastField<FStructProperty>(AP->Inner);
			if (!ISP || (ISP->Struct != IntVecStruct && ISP->Struct != IntPointStruct)) return 0;
			FScriptArrayHelper Arr(AP, Ptr);
			Arr.EmptyValues();
			const int32 Count = ISP->Struct == IntVecStruct ? 4 : 2;
			for (int32 i = 0; i < Count; ++i)
			{
				const int32 Idx = Arr.AddValue();
				if (ISP->Struct == IntVecStruct) *reinterpret_cast<FIntVector*>(Arr.GetRawPtr(Idx)) = MuralCells[i];
				else *reinterpret_cast<FIntPoint*>(Arr.GetRawPtr(Idx)) = FIntPoint(MuralCells[i].X, MuralCells[i].Y);
			}
			return Count;
		}
		if (FSetProperty* SetP = CastField<FSetProperty>(P))
		{
			FStructProperty* ISP = CastField<FStructProperty>(SetP->ElementProp);
			if (!ISP || ISP->Struct != IntVecStruct) return 0;
			FScriptSetHelper Set(SetP, Ptr);
			Set.EmptyElements();
			for (int32 i = 0; i < 4; ++i)
			{
				FIntVector Cell = MuralCells[i];
				Set.AddElement(&Cell);
			}
			return 4;
		}
		if (FIntProperty* IP = CastField<FIntProperty>(P))
		{
			const FString L = P->GetName().ToLower();
			int32 V = -1;
			if (L == TEXT("x") || L.Contains(TEXT("width")) || L == TEXT("sizex")) V = 2;
			else if (L == TEXT("y") || L.Contains(TEXT("depth")) || L.Contains(TEXT("length")) || L == TEXT("sizey")) V = 1;
			else if (L == TEXT("z") || L.Contains(TEXT("height")) || L == TEXT("sizez")) V = 2;
			if (V < 0) return 0;
			IP->SetPropertyValue(Ptr, V);
			return 1;
		}
		return 0;
	}

	// Probe 10: one side (key or value) of a map property, with struct or enum details.
	FString MuralDescribeMapSide(const FProperty* P)
	{
		if (!P) return TEXT("null");
		FString Out = FString::Printf(TEXT("%s cpp=%s"), *P->GetClass()->GetName(), *P->GetCPPType());
		const UEnum* Enum = nullptr;
		if (const FStructProperty* SP = CastField<FStructProperty>(P)) Out += FString::Printf(TEXT(" struct=%s"), *SP->Struct->GetName());
		else if (const FEnumProperty* EP = CastField<FEnumProperty>(P)) Enum = EP->GetEnum();
		else if (const FByteProperty* BP = CastField<FByteProperty>(P)) Enum = BP->Enum;
		if (Enum)
		{
			Out += FString::Printf(TEXT(" enum=%s values="), *Enum->GetName());
			for (int32 i = 0; i < Enum->NumEnums(); ++i)
			{
				Out += FString::Printf(TEXT("%s=%lld "), *Enum->GetNameStringByIndex(i), Enum->GetValueByIndex(i));
			}
		}
		return Out;
	}

	void MuralLogMap(const TCHAR* Label, const FMapProperty* MP)
	{
		if (!MP)
		{
			UE_LOG(LogRoyalClawsBuild, Warning, TEXT("[Mural10] %s is not a map property"), Label);
			return;
		}
		UE_LOG(LogRoyalClawsBuild, Display, TEXT("[Mural10] %s key: %s"), Label, *MuralDescribeMapSide(MP->KeyProp));
		UE_LOG(LogRoyalClawsBuild, Display, TEXT("[Mural10] %s value: %s"), Label, *MuralDescribeMapSide(MP->ValueProp));
	}

	// Probe 10: PrefabInfo.footprint.Cells on a GridActor (or its CDO), when the key is FIntVector.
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

	bool MuralCellsKeyIsIntVector(const FMapProperty* CellsP)
	{
		const FStructProperty* KP = CellsP ? CastField<FStructProperty>(CellsP->KeyProp) : nullptr;
		return KP && KP->Struct == TBaseStructure<FIntVector>::Get();
	}

	// Probe 21: collision copied from the game's own decorations (Custom profile, QueryOnly, WorldDynamic, Block on
	// NonAgent / StandardAllCast / Visibility, Ignore on PathDecoratives).
	void ApplyVanillaDecorCollision(UPrimitiveComponent* P)
	{
		P->SetCollisionProfileName(UCollisionProfile::CustomCollisionProfileName);
		P->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
		P->SetCollisionObjectType(ECC_WorldDynamic);
		P->SetCollisionResponseToAllChannels(ECR_Block);
		P->SetCollisionResponseToChannel(static_cast<ECollisionChannel>(17), ECR_Ignore); // PathDecoratives
		P->SetGenerateOverlapEvents(false);
	}

	void MuralFillCells(const FString& AssetName, UObject* CDO)
	{
		void* CellsPtr = nullptr;
		FMapProperty* CellsP = MuralCellsProp(CDO->GetClass(), CellsPtr, CDO);
		if (!CellsP || !CellsPtr || !MuralCellsKeyIsIntVector(CellsP))
		{
			UE_LOG(LogRoyalClawsBuild, Warning, TEXT("[Mural10] %s footprint Cells not filled (no FIntVector-keyed map)"), *AssetName);
			return;
		}
		CDO->Modify();
		FScriptMapHelper Map(CellsP, CellsPtr);
		Map.EmptyValues();
		// Probe 14: the bulldoze tool works from the grid cell under the cursor, so each cell must be marked occupied.
		// Pick the EGridOccupancy value that reads as occupied; leave actorRef empty for the game to fill on placement.
		const FStructProperty* CellSP = CastField<FStructProperty>(CellsP->ValueProp);
		const FEnumProperty* OccP = CellSP ? CastField<FEnumProperty>(CellSP->Struct->FindPropertyByName(TEXT("occupancy"))) : nullptr;
		int64 OccValue = 0;
		if (OccP)
		{
			const UEnum* E = OccP->GetEnum();
			FString All;
			int32 Best = -1, BestScore = 0;
			for (int32 i = 0; i < E->NumEnums(); ++i)
			{
				const FString N = E->GetNameStringByIndex(i);
				All += FString::Printf(TEXT("%s=%lld "), *N, E->GetValueByIndex(i));
				const FString L = N.ToLower();
				int32 Score = 0;
				if (L.Contains(TEXT("max")) || L.Contains(TEXT("none")) || L.Contains(TEXT("empty")) || L.Contains(TEXT("free"))) Score = 0;
				else if (L.Contains(TEXT("full"))) Score = 5;
				else if (L.Contains(TEXT("occupied")) || L.Contains(TEXT("solid"))) Score = 4;
				else if (L.Contains(TEXT("block")) || L.Contains(TEXT("building")) || L.Contains(TEXT("structure"))) Score = 3;
				else if (E->GetValueByIndex(i) > 0) Score = 1;
				if (Score > BestScore) { BestScore = Score; Best = i; }
			}
			if (Best >= 0) OccValue = E->GetValueByIndex(Best);
			UE_LOG(LogRoyalClawsBuild, Display, TEXT("[Mural14] EGridOccupancy values: %s chosen=%s"), *All,
				Best >= 0 ? *E->GetNameStringByIndex(Best) : TEXT("none"));
			if (const FEnumProperty* TbP = CastField<FEnumProperty>(CellSP->Struct->FindPropertyByName(TEXT("terrainBlockage"))))
			{
				FString TbAll;
				for (int32 i = 0; i < TbP->GetEnum()->NumEnums(); ++i) TbAll += TbP->GetEnum()->GetNameStringByIndex(i) + TEXT(" ");
				UE_LOG(LogRoyalClawsBuild, Display, TEXT("[Mural14] ETerrainBlockage values: %s"), *TbAll);
			}
		}
		for (int32 i = 0; i < 4; ++i)
		{
			const int32 Idx = Map.AddDefaultValue_Invalid_NeedsRehash();
			*reinterpret_cast<FIntVector*>(Map.GetKeyPtr(Idx)) = MuralCells[i];
			if (OccP && OccValue != 0)
			{
				void* OccPtr = OccP->ContainerPtrToValuePtr<void>(Map.GetValuePtr(Idx));
				OccP->GetUnderlyingProperty()->SetIntPropertyValue(OccPtr, OccValue);
			}
		}
		Map.Rehash();
		FString ValueText;
		if (Map.Num() > 0)
		{
			for (int32 i = 0; i < Map.GetMaxIndex(); ++i)
			{
				if (!Map.IsValidIndex(i)) continue;
				CellsP->ValueProp->ExportTextItem_Direct(ValueText, Map.GetValuePtr(i), nullptr, nullptr, PPF_None);
				break;
			}
		}
		UE_LOG(LogRoyalClawsBuild, Display, TEXT("[Mural10] %s filled %d cells, value used=%s"), *AssetName, Map.Num(), *ValueText);
		if (FStructProperty* PrefabP = CastField<FStructProperty>(CDO->GetClass()->FindPropertyByName(TEXT("PrefabInfo"))))
		{
			UE_LOG(LogRoyalClawsBuild, Display, TEXT("[Mural10] %s CDO PrefabInfo=%s"), *AssetName,
				*MuralExport(PrefabP, PrefabP->ContainerPtrToValuePtr<void>(CDO)));
		}
	}

	FString MuralExport(FProperty* P, const void* Ptr)
	{
		FString Out;
		if (P && Ptr) P->ExportTextItem_Direct(Out, Ptr, nullptr, nullptr, PPF_None);
		return Out.Len() > 600 ? Out.Left(600) + TEXT("...") : Out;
	}

	// Probe 9: a material instance of a material the game already ships, so the Mac uses the game's own shaders.
	UMaterialInterface* CreateMuralMIC(const FString& AssetName, const TCHAR* ParentPath, const TCHAR* TexParam, UTexture2D* Tex,
		const TCHAR* VecParam, const FLinearColor& Color)
	{
		UMaterialInterface* Parent = LoadObject<UMaterialInterface>(nullptr, ParentPath);
		if (!Parent)
		{
			UE_LOG(LogRoyalClawsBuild, Error, TEXT("[Mural10] parent material %s not found"), ParentPath);
			return nullptr;
		}
		{
			TArray<FMaterialParameterInfo> Infos;
			TArray<FGuid> Ids;
			FString TexNames, VecNames;
			Parent->GetAllTextureParameterInfo(Infos, Ids);
			for (const FMaterialParameterInfo& I : Infos) TexNames += I.Name.ToString() + TEXT(" ");
			Infos.Reset(); Ids.Reset();
			Parent->GetAllVectorParameterInfo(Infos, Ids);
			for (const FMaterialParameterInfo& I : Infos) VecNames += I.Name.ToString() + TEXT(" ");
			UE_LOG(LogRoyalClawsBuild, Display, TEXT("[Mural10] parent %s textures: %s vectors: %s"), ParentPath, *TexNames, *VecNames);
		}
		const FString PkgPath = TEXT("/Game/Mods/RoyalClaws/Murals/") + AssetName;
		UPackage* Pkg = CreatePackage(*PkgPath);
		UMaterialInstanceConstant* MIC = NewObject<UMaterialInstanceConstant>(Pkg, FName(*AssetName), RF_Public | RF_Standalone);
		MIC->SetParentEditorOnly(Parent);
		if (TexParam && Tex) MIC->SetTextureParameterValueEditorOnly(FMaterialParameterInfo(FName(TexParam)), Tex);
		if (VecParam) MIC->SetVectorParameterValueEditorOnly(FMaterialParameterInfo(FName(VecParam)), Color);
		MIC->PostEditChange();
		if (!SaveAssetPackage(Pkg, MIC)) return nullptr;
		UE_LOG(LogRoyalClawsBuild, Display, TEXT("[Mural10] MIC %s parent=%s tex=%s vec=%s"), *PkgPath, ParentPath,
			TexParam ? TexParam : TEXT("-"), VecParam ? VecParam : TEXT("-"));
		return MIC;
	}

	// Probe 9: a plain widget with the portrait filling 512 x 512, for a world-space WidgetComponent.
	UWidgetBlueprint* CreateMuralWidget(const FString& AssetName, UTexture2D* Tex, float Tint)
	{
		const FString PkgPath = TEXT("/Game/Mods/RoyalClaws/Murals/") + AssetName;
		UPackage* Pkg = CreatePackage(*PkgPath);
		UWidgetBlueprintFactory* Factory = NewObject<UWidgetBlueprintFactory>();
		Factory->ParentClass = UUserWidget::StaticClass();
		UWidgetBlueprint* WBP = CastChecked<UWidgetBlueprint>(
			Factory->FactoryCreateNew(UWidgetBlueprint::StaticClass(), Pkg, FName(*AssetName), RF_Public | RF_Standalone, nullptr, GWarn));
		UWidgetTree* Tree = WBP->WidgetTree;
		check(Tree);
		USizeBox* Box = Tree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("MuralBox"));
		Box->SetWidthOverride(512.f);
		Box->SetHeightOverride(512.f);
		Tree->RootWidget = Box;
		UImage* Img = Tree->ConstructWidget<UImage>(UImage::StaticClass(), TEXT("MuralImg"));
		FSlateBrush Brush;
		Brush.SetResourceObject(Tex);
		Brush.ImageSize = FVector2D(512.f, 512.f);
		Img->SetBrush(Brush);
		// The widget is unlit, so dim it to sit better against the lit scene.
		Img->SetColorAndOpacity(FLinearColor(Tint, Tint, Tint, 1.0f));
		UE_LOG(LogRoyalClawsBuild, Display, TEXT("[Mural12] %s tint=%.2f"), *AssetName, Tint);
		Box->SetContent(Img);
		FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(WBP);
		FKismetEditorUtilities::CompileBlueprint(WBP, EBlueprintCompileOptions::SkipGarbageCollection);
		if (WBP->Status == BS_Error || !WBP->GeneratedClass)
		{
			UE_LOG(LogRoyalClawsBuild, Error, TEXT("[Mural9] widget %s compiled with errors"), *AssetName);
			return nullptr;
		}
		if (!SaveAssetPackage(Pkg, WBP)) return nullptr;
		UE_LOG(LogRoyalClawsBuild, Display, TEXT("[Mural9] widget %s"), *PkgPath);
		return WBP;
	}

	// Probe 13: collision setup of one primitive component, to compare with what the game's delete tool may trace.
	void MuralLogCollision(const FString& Owner, const UActorComponent* C)
	{
		const UPrimitiveComponent* P = Cast<UPrimitiveComponent>(C);
		if (!P)
		{
			UE_LOG(LogRoyalClawsBuild, Display, TEXT("[Mural13] %s comp %s (%s) not primitive"), *Owner, *C->GetName(), *C->GetClass()->GetName());
			return;
		}
		const UCollisionProfile* CP = UCollisionProfile::Get();
		const ECollisionChannel Obj = P->GetCollisionObjectType();
		FString Blocks, Overlaps;
		for (int32 Ch = 0; Ch < ECC_MAX; ++Ch)
		{
			const ECollisionResponse R = P->GetCollisionResponseToChannel(static_cast<ECollisionChannel>(Ch));
			const FString Name = CP->ReturnChannelNameFromContainerIndex(Ch).ToString();
			if (Name.IsEmpty() || Name == TEXT("None")) continue;
			if (R == ECR_Block) Blocks += Name + TEXT(" ");
			else if (R == ECR_Overlap) Overlaps += Name + TEXT(" ");
			else Overlaps += Name + TEXT("(ignore) ");
		}
		UE_LOG(LogRoyalClawsBuild, Display, TEXT("[Mural14] %s comp %s (%s) profile=%s objtype=%s enabled=%d overlapEvents=%d block=[%s] overlap/ignore=[%s]"),
			*Owner, *C->GetName(), *C->GetClass()->GetName(), *P->GetCollisionProfileName().ToString(),
			*CP->ReturnChannelNameFromContainerIndex(Obj).ToString(), static_cast<int32>(P->GetCollisionEnabled()), P->GetGenerateOverlapEvents() ? 1 : 0, *Blocks, *Overlaps);
	}

	// Parent: a vanilla decoration class when bParentStatue and the builder has it, else the native GridActor.
	// Probe 15: a vanilla lit material, loaded by path at run time (the builder has no game assets, so it cannot be a cooked parent).
	struct FMuralLit { FString Path; TArray<FString> Params; TArray<TPair<FString, UTexture2D*>> Extra; };

	UBlueprint* CreateMuralBP(const FString& AssetName, UClass* ParentClass, UMaterialInterface* FrameMat, UClass* PanelWidgetClass, bool bFillCells, const TCHAR* RowKey,
		UClass* ModApiClass = nullptr, UTexture2D* LitTex = nullptr, const FMuralLit* Lit = nullptr, const TCHAR* Claw = TEXT(""))
	{
		if (!FKismetEditorUtilities::CanCreateBlueprintOfClass(ParentClass))
		{
			UE_LOG(LogRoyalClawsBuild, Error, TEXT("[Mural8] cannot make a Blueprint of %s"), *ParentClass->GetPathName());
			return nullptr;
		}
		const FString PkgPath = TEXT("/Game/Mods/RoyalClaws/Murals/") + AssetName;
		UPackage* Pkg = CreatePackage(*PkgPath);
		UBlueprint* BP = FKismetEditorUtilities::CreateBlueprint(ParentClass, Pkg, FName(*AssetName), BPTYPE_Normal,
			UBlueprint::StaticClass(), UBlueprintGeneratedClass::StaticClass(), FName("RoyalClawsCommandlet"));
		if (!BP)
		{
			UE_LOG(LogRoyalClawsBuild, Error, TEXT("[Mural8] could not create %s from %s"), *AssetName, *ParentClass->GetPathName());
			return nullptr;
		}
		UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
		USimpleConstructionScript* SCS = BP->SimpleConstructionScript;
		if (!Cube || !SCS)
		{
			UE_LOG(LogRoyalClawsBuild, Error, TEXT("[Mural8] cube=%d scs=%d"), Cube != nullptr, SCS != nullptr);
			return nullptr;
		}
		// Assumes 50 cm cells with the actor origin at the floor centre of cell (0,0,0): the face spans X -25..75 and
		// Z 0..100, and sits at the back of the cell (Y +), facing -Y. Probe 8 checks this in game.
		auto AddMesh = [&](const TCHAR* Name, UStaticMesh* Mesh, const FVector& Loc, const FRotator& Rot, const FVector& Scale, UMaterialInterface* Mat)
		{
			USCS_Node* Node = SCS->CreateNode(UStaticMeshComponent::StaticClass(), Name);
			UStaticMeshComponent* T = CastChecked<UStaticMeshComponent>(Node->ComponentTemplate);
			T->SetStaticMesh(Mesh);
			T->SetRelativeLocation(Loc);
			T->SetRelativeRotation(Rot);
			T->SetRelativeScale3D(Scale);
			if (Mat) T->SetMaterial(0, Mat);
			// Probe 21: the vanilla decorations' collision (statue, stone wall, tombstone, read with the real game loaded in
			// the modkit): QueryOnly, WorldDynamic, blocking the cursor channels and ignoring PathDecoratives. No manual
			// TracedByTerrainProxy tag: the game adds it itself when the building is hooked in.
			ApplyVanillaDecorCollision(T);
			T->ComponentTags.Add(TEXT("RCMural"));
			if (USCS_Node* RootNode = SCS->GetDefaultSceneRootNode()) RootNode->AddChildNode(Node);
			else SCS->AddNode(Node);
		};
		// Probe 10: the frame carries a tinted material instance of the engine's BasicShapeMaterial (probe 9 showed these render).
		AddMesh(TEXT("MuralFrame"), Cube, FVector(25.0, 19.0, 50.0), FRotator::ZeroRotator, FVector(1.0, 0.08, 1.0), FrameMat);
		// Probe 12: a world-space widget on each face (the only route that showed the portrait on the Mac).
		// MuralWidgetBack is placed exactly as probe 10's working widget; the front one is the same turned 180 degrees.
		auto AddWidget = [&](const TCHAR* Name, const FVector& Loc, double Yaw)
		{
			USCS_Node* Node = SCS->CreateNode(UWidgetComponent::StaticClass(), Name);
			UWidgetComponent* W = CastChecked<UWidgetComponent>(Node->ComponentTemplate);
			W->SetWidgetSpace(EWidgetSpace::World);
			W->SetWidgetClass(PanelWidgetClass);
			W->SetDrawSize(FVector2D(512.0, 512.0));
			W->SetTwoSided(false);
			W->SetRelativeLocation(Loc);
			W->SetRelativeRotation(FRotator(0.0, Yaw, 0.0));
			W->SetRelativeScale3D(FVector(0.172, 0.172, 0.172));
			W->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			// Probe 14: a world widget only paints its picture when it ticks, so keep it ticking while the game is
			// paused or the widget is off screen (probe 13 murals placed while paused showed bare frames).
			W->PrimaryComponentTick.bTickEvenWhenPaused = true;
			W->SetTickWhenOffscreen(true);
			W->SetTickMode(ETickMode::Enabled);
			W->ComponentTags.Add(TEXT("RCMural"));
			if (USCS_Node* RootNode = SCS->GetDefaultSceneRootNode()) RootNode->AddChildNode(Node);
			else SCS->AddNode(Node);
		};
		// Probe 16: the cursor trace marches through grid cells and tests the actor's static mesh and box components in
		// each cell. The frame is a thin slab, so most rays through the mural's cells missed it. An invisible box filling
		// all four cells (cells are 50 cm, actor origin at the floor centre of cell (0,0,0)) gives the trace a hit anywhere.
		{
			USCS_Node* Node = SCS->CreateNode(UBoxComponent::StaticClass(), TEXT("MuralPickBox"));
			UBoxComponent* Bx = CastChecked<UBoxComponent>(Node->ComponentTemplate);
			// Probe 17: the game's cursor trace (ATiledTerrainActorProxy::Load) only copies static mesh, instanced mesh and
			// box components that carry the tag ATiledTerrainActorProxy::TracedByProxyTag = "TracedByTerrainProxy". Our
			// shapes had no tag, so the trace never saw the mural, and probe 16's untagged box only blocked the physics ray
			// that used to reach the ground cell below. The box now carries the tag, sits 1 cm inside the cells, and
			// ignores physics, so only the game's own proxy trace uses it.
			Bx->SetBoxExtent(FVector(49.0, 24.0, 49.0));
			Bx->SetRelativeLocation(FVector(25.0, 0.0, 50.0));
			// Probe 21: set up like the tombstone's hidden Box (vanilla collision), not Ignore-all as in probe 17.
			ApplyVanillaDecorCollision(Bx);
			Bx->SetHiddenInGame(true);
			Bx->ComponentTags.Add(TEXT("RCMural"));
			if (USCS_Node* RootNode = SCS->GetDefaultSceneRootNode()) RootNode->AddChildNode(Node);
			else SCS->AddNode(Node);
		}
		AddWidget(TEXT("MuralWidgetBack"), FVector(25.0, 24.0, 50.0), 90.0);
		AddWidget(TEXT("MuralWidgetFront"), FVector(25.0, 14.0, 50.0), 90.0 + 180.0);

		// Probe 15: lit test on the back face. A thin panel sits just behind the back widget. At BeginPlay the mural loads
		// a vanilla lit material by path, makes a dynamic instance of it on the panel with the portrait as its texture
		// parameter, then hides the back widget. If the material does not load, the widget stays and nothing changes.
		if (Lit && !Lit->Path.IsEmpty() && ModApiClass && LitTex)
		{
			// Probe 16: one panel through the frame, slightly thicker than it, so its front and back faces both carry the
			// lit portrait (a cube maps the texture upright on each face). The widgets stay in front as a hidden fallback.
			AddMesh(TEXT("MuralLit"), Cube, FVector(25.0, 19.0, 50.0), FRotator::ZeroRotator, FVector(0.88, 0.09, 0.88), FrameMat);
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
			UEdGraphPin* SelfPin = nullptr;
			UEdGraphPin* ApiPin = nullptr;
			EmitGetModApi(G, ModApiClass, E, SelfPin, ApiPin);

			UK2Node_CallFunction* MakePath = MakeCall(G, UKismetSystemLibrary::StaticClass()->FindFunctionByName(TEXT("MakeSoftObjectPath")));
			K2->TrySetDefaultValue(*FindPinCI(MakePath, TEXT("PathString"), EGPD_Input), Lit->Path);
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

			auto GetVar = [&](const TCHAR* Name) -> UEdGraphPin*
			{
				UK2Node_VariableGet* V = NewObject<UK2Node_VariableGet>(G);
				V->VariableReference.SetSelfMember(FName(Name));
				G->AddNode(V, false, false);
				V->CreateNewGuid();
				V->PostPlacedNewNode();
				V->AllocateDefaultPins();
				return FindPinCI(V, Name, EGPD_Output);
			};
			auto Conn = [&](UEdGraphPin* A, UEdGraphPin* B) -> bool { return A && B && K2->TryCreateConnection(A, B); };
			UK2Node_CallFunction* MakeDmi = MakeCall(G, UPrimitiveComponent::StaticClass()->FindFunctionByName(TEXT("CreateDynamicMaterialInstance")));
			const bool bDmiOk = Conn(GetVar(TEXT("MuralLit")), FindPinCI(MakeDmi, UEdGraphSchema_K2::PN_Self.ToString(), EGPD_Input))
				&& Conn(CastOut, FindPinCI(MakeDmi, TEXT("SourceMaterial"), EGPD_Input));
			K2->TrySetDefaultValue(*FindPinCI(MakeDmi, TEXT("ElementIndex"), EGPD_Input), TEXT("0"));
			LinkExec(E, MakeDmi);
			for (const FString& Param : Lit->Params)
			{
				UK2Node_CallFunction* SetTex = MakeCall(G, UMaterialInstanceDynamic::StaticClass()->FindFunctionByName(TEXT("SetTextureParameterValue")));
				K2->TryCreateConnection(FindPinCI(MakeDmi, TEXT("ReturnValue"), EGPD_Output), FindPinCI(SetTex, UEdGraphSchema_K2::PN_Self.ToString(), EGPD_Input));
				K2->TrySetDefaultValue(*FindPinCI(SetTex, TEXT("ParameterName"), EGPD_Input), Param);
				K2->TrySetDefaultObject(*FindPinCI(SetTex, TEXT("Value"), EGPD_Input), LitTex);
				LinkExec(E, SetTex);
			}
			// Probe 18: the game's developer advised replacing the shader's own normal and material maps too, so the banner
			// texture's detail no longer shows through the portrait.
			FString ExtraList;
			for (const TPair<FString, UTexture2D*>& X : Lit->Extra)
			{
				if (!X.Value) continue;
				UK2Node_CallFunction* SetX = MakeCall(G, UMaterialInstanceDynamic::StaticClass()->FindFunctionByName(TEXT("SetTextureParameterValue")));
				K2->TryCreateConnection(FindPinCI(MakeDmi, TEXT("ReturnValue"), EGPD_Output), FindPinCI(SetX, UEdGraphSchema_K2::PN_Self.ToString(), EGPD_Input));
				K2->TrySetDefaultValue(*FindPinCI(SetX, TEXT("ParameterName"), EGPD_Input), X.Key);
				K2->TrySetDefaultObject(*FindPinCI(SetX, TEXT("Value"), EGPD_Input), X.Value);
				LinkExec(E, SetX);
				ExtraList += FString::Printf(TEXT(" %s=%s"), *X.Key, *X.Value->GetName());
				UE_LOG(LogRoyalClawsBuild, Display, TEXT("[Mural18] %s sets %s=%s"), *AssetName, *X.Key, *X.Value->GetPathName());
			}
			UK2Node_CallFunction* Hide = MakeCall(G, USceneComponent::StaticClass()->FindFunctionByName(TEXT("SetVisibility")));
			Conn(GetVar(TEXT("MuralWidgetBack")), FindPinCI(Hide, UEdGraphSchema_K2::PN_Self.ToString(), EGPD_Input));
			K2->TrySetDefaultValue(*FindPinCI(Hide, TEXT("bNewVisibility"), EGPD_Input), TEXT("false"));
			LinkExec(E, Hide);
			UK2Node_CallFunction* HideF = MakeCall(G, USceneComponent::StaticClass()->FindFunctionByName(TEXT("SetVisibility")));
			Conn(GetVar(TEXT("MuralWidgetFront")), FindPinCI(HideF, UEdGraphSchema_K2::PN_Self.ToString(), EGPD_Input));
			K2->TrySetDefaultValue(*FindPinCI(HideF, TEXT("bNewVisibility"), EGPD_Input), TEXT("false"));
			LinkExec(E, HideF);
			const FString ParamList = FString::Join(Lit->Params, TEXT(","));
			EmitLog(G, K2, ModApiClass, E, ApiPin, SelfPin, FString::Printf(TEXT("[Mural18] lit %s parent=%s loaded=true param=%s extra:%s"), Claw, *Lit->Path, *ParamList, *ExtraList));
			// Probe 18 diagnostic: confirm at run time that the shapes carry the trace tag and are registered.
			for (const TCHAR* CompName : { TEXT("MuralFrame"), TEXT("MuralLit"), TEXT("MuralPickBox") })
			{
				UK2Node_CallFunction* HasTag = MakeCall(G, UActorComponent::StaticClass()->FindFunctionByName(TEXT("ComponentHasTag")));
				Conn(GetVar(CompName), FindPinCI(HasTag, UEdGraphSchema_K2::PN_Self.ToString(), EGPD_Input));
				K2->TrySetDefaultValue(*FindPinCI(HasTag, TEXT("Tag"), EGPD_Input), TEXT("TracedByTerrainProxy"));
				UK2Node_CallFunction* B2S = MakeCall(G, UKismetStringLibrary::StaticClass()->FindFunctionByName(TEXT("Conv_BoolToString")));
				Conn(FindPinCI(HasTag, TEXT("ReturnValue"), EGPD_Output), FindPinCI(B2S, TEXT("InBool"), EGPD_Input));
				EmitLogPin(G, K2, ModApiClass, E, ApiPin, SelfPin, FString::Printf(TEXT("[Mural21] %s %s hasTraceTag(added by game)="), Claw, CompName), FindPinCI(B2S, TEXT("ReturnValue"), EGPD_Output));
			}
			EmitLog(G, K2, ModApiClass, FailE, ApiPin, SelfPin, FString::Printf(TEXT("[Mural18] lit %s parent=%s loaded=false param=%s (widgets kept)"), Claw, *Lit->Path, *ParamList));
			UE_LOG(LogRoyalClawsBuild, Display, TEXT("[Mural15] %s lit back: parent=%s params=%s dmiWired=%d"), *AssetName, *Lit->Path, *ParamList, bDmiOk ? 1 : 0);
		}

		FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(BP);
		FKismetEditorUtilities::CompileBlueprint(BP, EBlueprintCompileOptions::SkipGarbageCollection);
		if (BP->Status == BS_Error)
		{
			UE_LOG(LogRoyalClawsBuild, Error, TEXT("[Mural8] %s compiled with errors"), *AssetName);
			return nullptr;
		}
		UObject* CDO = BP->GeneratedClass ? BP->GeneratedClass->GetDefaultObject() : nullptr;
		if (bFillCells && CDO) MuralFillCells(AssetName, CDO);
		// Probe 15: ABulldozeTool::CanBulldozePosition only allows a grid actor whose isPlayerOwned is true, and our
		// murals kept the native default (false). Also point PrefabInfo.prefabKey at the GridActors row.
		if (CDO)
		{
			UClass* GC = BP->GeneratedClass;
			if (FBoolProperty* OwnedP = CastField<FBoolProperty>(GC->FindPropertyByName(TEXT("isPlayerOwned"))))
			{
				OwnedP->SetPropertyValue_InContainer(CDO, true);
				UE_LOG(LogRoyalClawsBuild, Display, TEXT("[Mural15] %s isPlayerOwned=%d"), *AssetName, OwnedP->GetPropertyValue_InContainer(CDO) ? 1 : 0);
			}
			else UE_LOG(LogRoyalClawsBuild, Warning, TEXT("[Mural15] %s has no isPlayerOwned property"), *AssetName);
			FStructProperty* PrefabP = CastField<FStructProperty>(GC->FindPropertyByName(TEXT("PrefabInfo")));
			FNameProperty* KeyP = PrefabP ? CastField<FNameProperty>(PrefabP->Struct->FindPropertyByName(TEXT("prefabKey"))) : nullptr;
			if (KeyP)
			{
				void* PrefabPtr = PrefabP->ContainerPtrToValuePtr<void>(CDO);
				KeyP->SetPropertyValue_InContainer(PrefabPtr, FName(RowKey));
				UE_LOG(LogRoyalClawsBuild, Display, TEXT("[Mural15] %s prefabKey=%s"), *AssetName, *KeyP->GetPropertyValue_InContainer(PrefabPtr).ToString());
			}
			else UE_LOG(LogRoyalClawsBuild, Warning, TEXT("[Mural15] %s has no PrefabInfo.prefabKey"), *AssetName);
			// Probe 20: in the Mac game AGridActor::liveFootprint is FGridFootprint at 0x380, so the byte at 0x3e1 that makes
			// _hookupExistingGridActor skip marking the terrain cells blocked is liveFootprint.isAbstract (IsRelative is
			// 0x3e0). The cursor only tests a building's shapes in blocked cells. Force our footprint's isAbstract false.
			if (PrefabP)
			{
				FStructProperty* FootP = CastField<FStructProperty>(PrefabP->Struct->FindPropertyByName(TEXT("footprint")));
				void* FootPtr = FootP ? FootP->ContainerPtrToValuePtr<void>(PrefabP->ContainerPtrToValuePtr<void>(CDO)) : nullptr;
				FBoolProperty* AbsP = FootP ? CastField<FBoolProperty>(FootP->Struct->FindPropertyByName(TEXT("isAbstract"))) : nullptr;
				FBoolProperty* RelP = FootP ? CastField<FBoolProperty>(FootP->Struct->FindPropertyByName(TEXT("IsRelative"))) : nullptr;
				if (AbsP && FootPtr)
				{
					const bool Before = AbsP->GetPropertyValue_InContainer(FootPtr);
					AbsP->SetPropertyValue_InContainer(FootPtr, false);
					UE_LOG(LogRoyalClawsBuild, Display, TEXT("[Mural20] %s footprint isAbstract %d -> %d, IsRelative=%d"), *AssetName, Before ? 1 : 0,
						AbsP->GetPropertyValue_InContainer(FootPtr) ? 1 : 0, (RelP && RelP->GetPropertyValue_InContainer(FootPtr)) ? 1 : 0);
				}
				else UE_LOG(LogRoyalClawsBuild, Warning, TEXT("[Mural20] %s has no PrefabInfo.footprint.isAbstract"), *AssetName);
				FStructProperty* LiveP = CastField<FStructProperty>(GC->FindPropertyByName(TEXT("liveFootprint")));
				FBoolProperty* LiveAbsP = LiveP ? CastField<FBoolProperty>(LiveP->Struct->FindPropertyByName(TEXT("isAbstract"))) : nullptr;
				if (LiveAbsP)
				{
					void* LivePtr = LiveP->ContainerPtrToValuePtr<void>(CDO);
					LiveAbsP->SetPropertyValue_InContainer(LivePtr, false);
					UE_LOG(LogRoyalClawsBuild, Display, TEXT("[Mural20] %s liveFootprint isAbstract=0"), *AssetName);
				}
			}
			// Probe 19 diagnostic: AArcoSystems::_hookupExistingGridActor skips marking a building's cells blocked when the
			// byte at GridActor+0x3e1 is set, and skips a cell whose footprint altFlags has bit 1. The cursor trace only
			// tests shapes in blocked cells. List every native property near those offsets with its value on our CDO.
			for (UClass* K = GC; K; K = K->GetSuperClass())
			{
				if (!K->HasAnyClassFlags(CLASS_Native)) continue;
				for (TFieldIterator<FProperty> It(K, EFieldIteratorFlags::ExcludeSuper); It; ++It)
				{
					const int32 Off = It->GetOffset_ForInternal();
					if (Off < 0x370 || Off > 0x410) continue;
					FString Val;
					It->ExportTextItem_Direct(Val, It->ContainerPtrToValuePtr<void>(CDO), nullptr, nullptr, PPF_None);
					FString Mask;
					if (const FBoolProperty* BP2 = CastField<FBoolProperty>(*It)) Mask = FString::Printf(TEXT(" mask=0x%02x"), static_cast<int32>(BP2->GetFieldMask()));
					UE_LOG(LogRoyalClawsBuild, Display, TEXT("[Mural19] %s %s::%s @0x%x size=%d %s%s = %s"), *AssetName, *K->GetName(), *It->GetName(),
						Off, It->GetSize(), *It->GetCPPType(), *Mask, *Val.Left(200));
				}
			}
			{
				const uint8* Raw = reinterpret_cast<const uint8*>(CDO);
				UE_LOG(LogRoyalClawsBuild, Display, TEXT("[Mural19] %s raw 0x3d0..0x3ff: %s"), *AssetName,
					*BytesToHex(Raw + 0x3d0, 0x30));
				UE_LOG(LogRoyalClawsBuild, Display, TEXT("[Mural19] %s class size=0x%x"), *AssetName, GC->GetPropertiesSize());
			}
			void* CellsPtr19 = nullptr;
			if (FMapProperty* CellsMap = MuralCellsProp(GC, CellsPtr19, CDO))
			{
				UE_LOG(LogRoyalClawsBuild, Display, TEXT("[Mural19] PrefabInfo.footprint.Cells @0x%x within footprint"), CellsMap->GetOffset_ForInternal());
				if (const FStructProperty* CS = CastField<FStructProperty>(CellsMap->ValueProp))
				{
					for (TFieldIterator<FProperty> It(CS->Struct); It; ++It)
					{
						UE_LOG(LogRoyalClawsBuild, Display, TEXT("[Mural19] FFootprintCell::%s @0x%x size=%d %s"), *It->GetName(), It->GetOffset_ForInternal(), It->GetSize(), *It->GetCPPType());
					}
				}
			}
			for (const TCHAR* EnumName : { TEXT("ETowerGridFlag"), TEXT("ETowerGridFlag_Alt"), TEXT("EGridActorInit") })
			{
				if (const UEnum* En = FindFirstObject<UEnum>(EnumName, EFindFirstObjectOptions::None))
				{
					FString All;
					for (int32 i = 0; i < En->NumEnums(); ++i) All += FString::Printf(TEXT("%s=%lld "), *En->GetNameStringByIndex(i), En->GetValueByIndex(i));
					UE_LOG(LogRoyalClawsBuild, Display, TEXT("[Mural19] %s: %s"), EnumName, *All);
				}
				else UE_LOG(LogRoyalClawsBuild, Display, TEXT("[Mural19] enum %s not found"), EnumName);
			}
			CDO->MarkPackageDirty();
		}
		for (USCS_Node* Node : SCS->GetAllNodes())
		{
			if (Node && Node->ComponentTemplate) MuralLogCollision(AssetName, Node->ComponentTemplate);
		}
		UE_LOG(LogRoyalClawsBuild, Display, TEXT("[Mural8] %s compiled (parent %s)"), *AssetName, *ParentClass->GetPathName());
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

	// Statue probe (build-only, no assets written): with GameInstallDirectory pointing at a Windows install, check that
	// the editor loads real game Blueprints and log how a vanilla decoration is set up for the bulldozer's cursor.
	if (FParse::Param(*Params, TEXT("StatueProbe")))
	{
		auto Resp = [](const UPrimitiveComponent* P, int32 Ch) { return static_cast<int32>(P->GetCollisionResponseToChannel(static_cast<ECollisionChannel>(Ch))); };
		auto LogPrim = [&](const FString& Owner, const FString& Src, const UActorComponent* C)
		{
			FString Tags;
			for (const FName& T : C->ComponentTags) Tags += T.ToString() + TEXT(",");
			FString Extra;
			if (const UPrimitiveComponent* P = Cast<UPrimitiveComponent>(C))
			{
				Extra = FString::Printf(TEXT(" profile=%s enabled=%d objType=%d resp[NonAgent18]=%d resp[AllCast14]=%d resp[PathDeco17]=%d resp[Vis3]=%d hiddenInGame=%d visible=%d"),
					*P->GetCollisionProfileName().ToString(), static_cast<int32>(P->GetCollisionEnabled()), static_cast<int32>(P->GetCollisionObjectType()),
					Resp(P, 18), Resp(P, 14), Resp(P, 17), Resp(P, 3), P->bHiddenInGame ? 1 : 0, P->GetVisibleFlag() ? 1 : 0);
				if (const UBoxComponent* Bx = Cast<UBoxComponent>(P)) Extra += FString::Printf(TEXT(" extent=%s"), *Bx->GetUnscaledBoxExtent().ToString());
				if (const UStaticMeshComponent* Sm = Cast<UStaticMeshComponent>(P)) Extra += FString::Printf(TEXT(" mesh=%s"), Sm->GetStaticMesh() ? *Sm->GetStaticMesh()->GetPathName() : TEXT("none"));
			}
			if (const USceneComponent* Sc = Cast<USceneComponent>(C)) Extra += FString::Printf(TEXT(" rel=%s scale=%s"), *Sc->GetRelativeLocation().ToString(), *Sc->GetRelativeScale3D().ToString());
			UE_LOG(LogRoyalClawsBuild, Display, TEXT("[Statue] %s %s %s (%s) tags=[%s]%s"), *Owner, *Src, *C->GetName(), *C->GetClass()->GetName(), *Tags, *Extra);
		};
		const TCHAR* const Paths[] = {
			TEXT("/Game/GridActors/decor/statue.statue_C"),
			TEXT("/Game/GridActors/decor/smallstatue.smallstatue_C"),
			TEXT("/Game/GridActors/decor/stone/wall.wall_C"),
			TEXT("/Game/GridActors/decor/Tombstone.Tombstone_C"),
		};
		for (const TCHAR* Path : Paths)
		{
			UClass* Cls = LoadObject<UClass>(nullptr, Path);
			if (!Cls) { UE_LOG(LogRoyalClawsBuild, Display, TEXT("[Statue] %s not loaded"), Path); continue; }
			FString Chain;
			for (UClass* K = Cls; K; K = K->GetSuperClass()) Chain += K->GetName() + (K->HasAnyClassFlags(CLASS_Native) ? TEXT("(native) ") : TEXT(" "));
			UE_LOG(LogRoyalClawsBuild, Display, TEXT("[Statue] %s chain: %s package=%s"), Path, *Chain, *Cls->GetOutermost()->GetName());
			AActor* CDO = Cls->GetDefaultObject<AActor>();
			TArray<UActorComponent*> NativeComps;
			CDO->GetComponents(NativeComps);
			for (UActorComponent* C : NativeComps) LogPrim(Path, TEXT("native"), C);
			for (UClass* K = Cls; K; K = K->GetSuperClass())
			{
				UBlueprintGeneratedClass* BPGC = Cast<UBlueprintGeneratedClass>(K);
				if (!BPGC || !BPGC->SimpleConstructionScript) continue;
				for (USCS_Node* N : BPGC->SimpleConstructionScript->GetAllNodes())
				{
					if (N && N->ComponentTemplate) LogPrim(Path, FString::Printf(TEXT("scs(%s)"), *K->GetName()), N->ComponentTemplate);
				}
			}
			for (const TCHAR* PropName : { TEXT("prefabInfo"), TEXT("isPlayerOwned"), TEXT("allowOverwrite"), TEXT("Tags") })
			{
				for (UClass* K = Cls; K; K = K->GetSuperClass())
				{
					if (FProperty* Pr = K->FindPropertyByName(PropName))
					{
						FString V;
						Pr->ExportTextItem_Direct(V, Pr->ContainerPtrToValuePtr<void>(CDO), nullptr, nullptr, PPF_None);
						UE_LOG(LogRoyalClawsBuild, Display, TEXT("[Statue] %s %s=%s"), Path, PropName, *V.Left(1500));
						break;
					}
				}
			}
		}
		UObject* Mat = LoadObject<UObject>(nullptr, TEXT("/Game/ThirdParty/MedievalKingdom/Materials/Master_Materials/M_BaseShader.M_BaseShader"));
		UE_LOG(LogRoyalClawsBuild, Display, TEXT("[Statue] M_BaseShader loaded=%d class=%s"), Mat ? 1 : 0, Mat ? *Mat->GetClass()->GetName() : TEXT("-"));
		UE_LOG(LogRoyalClawsBuild, Display, TEXT("[Statue] probe done"));
		return 0;
	}

	// 1. Locate Suzie-generated UModAPI, AArcoSystems, Boat, NauticalShip, FactionDock, UI_SpatialDockNotification, FDockableShipData & FHudAction
	UClass* ModApiClass = nullptr;
	UClass* ArcoSystemsClass = nullptr;
	UClass* BoatClass = nullptr;
	UClass* NauticalShipClass = nullptr;
	UClass* NauticalOceanClass = nullptr; // optional: sea map probe
	UClass* NauticalPoiClass = nullptr;   // optional: sea map probe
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
		else if (CName == TEXT("NauticalOcean")) NauticalOceanClass = *It;
		else if (CName == TEXT("NauticalPoi")) NauticalPoiClass = *It;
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


	// 2c. Mural probe 8 (test build only): three test murals in the Decor menu, and the GridActor.Footprint type.
	//     Persiana: vanilla statue parent, footprint filled. Birman: native GridActor parent, footprint filled.
	//     Tama (Maine): vanilla statue parent, footprint left as the statue's (control).
	TArray<UObject*> MuralAssets;
	{
		UClass* GridActorCls = FindObject<UClass>(nullptr, TEXT("/Script/ProjectArco.GridActor"));
		FProperty* FootprintProp = GridActorCls ? GridActorCls->FindPropertyByName(TEXT("Footprint")) : nullptr;
		if (!GridActorCls)
		{
			UE_LOG(LogRoyalClawsBuild, Error, TEXT("[Mural8] /Script/ProjectArco.GridActor not found"));
			return 1;
		}
		{
			FString Props;
			for (TFieldIterator<FProperty> It(GridActorCls, EFieldIteratorFlags::ExcludeSuper); It; ++It)
			{
				Props += MuralDescribeProp(*It) + TEXT(" ");
			}
			UE_LOG(LogRoyalClawsBuild, Display, TEXT("[Mural8] GridActor props: %s"), *Props);
		}
		if (FootprintProp)
		{
			MuralLogProp(FootprintProp);
			UE_LOG(LogRoyalClawsBuild, Display, TEXT("[Mural8] GridActor CDO footprint=%s"),
				*MuralExport(FootprintProp, FootprintProp->ContainerPtrToValuePtr<void>(GridActorCls->GetDefaultObject())));
		}
		else
		{
			UE_LOG(LogRoyalClawsBuild, Warning, TEXT("[Mural8] GridActor has no Footprint property on the builder"));
		}
		UClass* StatueCls = FindObject<UClass>(nullptr, TEXT("/Game/GridActors/decor/statue.statue_C"));
		if (!StatueCls) StatueCls = LoadObject<UClass>(nullptr, TEXT("/Game/GridActors/decor/statue.statue_C"));
		UE_LOG(LogRoyalClawsBuild, Display, TEXT("[Mural8] statue_C=%s childOfGridActor=%d"),
			StatueCls ? *StatueCls->GetPathName() : TEXT("missing"), StatueCls && StatueCls->IsChildOf(GridActorCls) ? 1 : 0);
		if (StatueCls && FootprintProp && StatueCls->IsChildOf(GridActorCls))
		{
			UE_LOG(LogRoyalClawsBuild, Display, TEXT("[Mural8] statue CDO footprint=%s"),
				*MuralExport(FootprintProp, FootprintProp->ContainerPtrToValuePtr<void>(StatueCls->GetDefaultObject())));
		}
		const bool bStatueOk = StatueCls && StatueCls->IsChildOf(GridActorCls) && FKismetEditorUtilities::CanCreateBlueprintOfClass(StatueCls);
		UE_LOG(LogRoyalClawsBuild, Display, TEXT("[Mural8] statue parent usable=%d, GridActor blueprintable=%d"),
			bStatueOk ? 1 : 0, FKismetEditorUtilities::CanCreateBlueprintOfClass(GridActorCls) ? 1 : 0);

		// Probe 9: GridActor's footprint-like structs, and their values on the GridActor CDO.
		const TCHAR* const FootNames[] = { TEXT("PrefabInfo"), TEXT("liveFootprint") };
		for (const TCHAR* PName : FootNames)
		{
			if (FStructProperty* SP = CastField<FStructProperty>(GridActorCls->FindPropertyByName(PName)))
			{
				MuralLogStruct(SP->Struct, 0);
				UE_LOG(LogRoyalClawsBuild, Display, TEXT("[Mural9] GridActor CDO %s=%s"), PName,
					*MuralExport(SP, SP->ContainerPtrToValuePtr<void>(GridActorCls->GetDefaultObject())));
			}
			else
			{
				UE_LOG(LogRoyalClawsBuild, Warning, TEXT("[Mural9] GridActor.%s not a struct property"), PName);
			}
		}

		// Probe 10: key and value types of the footprint and pathability maps.
		bool bFillCells = false;
		{
			void* Unused = nullptr;
			FMapProperty* CellsP = MuralCellsProp(GridActorCls, Unused, nullptr);
			MuralLogMap(TEXT("GridFootprint.Cells"), CellsP);
			FStructProperty* PrefabP = CastField<FStructProperty>(GridActorCls->FindPropertyByName(TEXT("PrefabInfo")));
			FStructProperty* PathP = PrefabP ? CastField<FStructProperty>(PrefabP->Struct->FindPropertyByName(TEXT("pathability"))) : nullptr;
			MuralLogMap(TEXT("GridPathability.pathability"), PathP ? CastField<FMapProperty>(PathP->Struct->FindPropertyByName(TEXT("pathability"))) : nullptr);
			// Probe 13: no cell fill (a default FFootprintCell may be what stops the murals being deleted). Log what a
			// cell and a pathable node hold instead.
			// Probe 14: fill again, now with occupied cells (see MuralFillCells).
			bFillCells = MuralCellsKeyIsIntVector(CellsP);
			UE_LOG(LogRoyalClawsBuild, Display, TEXT("[Mural14] Cells key is FIntVector=%d, filling occupied mural cells=%d"), bFillCells ? 1 : 0, bFillCells ? 1 : 0);
			UE_LOG(LogRoyalClawsBuild, Display, TEXT("[Mural14] parent stays GridActor: no native decor or statue subclass of GridActor is known on the builder"));
			if (CellsP) if (const FStructProperty* VP = CastField<FStructProperty>(CellsP->ValueProp))
			{
				UE_LOG(LogRoyalClawsBuild, Display, TEXT("[Mural13] FFootprintCell members follow"));
				MuralLogStruct(VP->Struct, 0);
			}
			if (PathP) if (const FMapProperty* PM = CastField<FMapProperty>(PathP->Struct->FindPropertyByName(TEXT("pathability"))))
			{
				if (const FStructProperty* VP = CastField<FStructProperty>(PM->ValueProp))
				{
					UE_LOG(LogRoyalClawsBuild, Display, TEXT("[Mural13] FPathableNode members follow"));
					MuralLogStruct(VP->Struct, 0);
				}
			}
			// GridActor's own components and its contextual view and hover widget.
			{
				const UCollisionProfile* CPr = UCollisionProfile::Get();
				FString Chans;
				for (int32 Ch = 0; Ch < ECC_MAX; ++Ch)
				{
					const FString Name = CPr->ReturnChannelNameFromContainerIndex(Ch).ToString();
					if (!Name.IsEmpty() && Name != TEXT("None")) Chans += FString::Printf(TEXT("%d=%s "), Ch, *Name);
				}
				UE_LOG(LogRoyalClawsBuild, Display, TEXT("[Mural13] collision channels: %s"), *Chans);
				AActor* GridCDO = Cast<AActor>(GridActorCls->GetDefaultObject());
				if (GridCDO)
				{
					TInlineComponentArray<UActorComponent*> Comps;
					GridCDO->GetComponents(Comps);
					UE_LOG(LogRoyalClawsBuild, Display, TEXT("[Mural13] GridActor CDO has %d components"), Comps.Num());
					for (UActorComponent* C : Comps) MuralLogCollision(TEXT("GridActorCDO"), C);
				}
				const TCHAR* const CtxNames[] = { TEXT("contextualArcoView"), TEXT("contextualHoverWidget"), TEXT("isPlayerOwned"), TEXT("allowOverwrite"), TEXT("Health"), TEXT("maxHealth") };
				for (const TCHAR* N : CtxNames)
				{
					if (FProperty* CtxP = GridActorCls->FindPropertyByName(N))
					{
						UE_LOG(LogRoyalClawsBuild, Display, TEXT("[Mural13] GridActor CDO %s=%s"), N,
							*MuralExport(CtxP, CtxP->ContainerPtrToValuePtr<void>(GridActorCls->GetDefaultObject())));
					}
				}
			}
		}

		// Probe 12: static switch parameters of the glTF material, to judge whether a lit route is still possible.
		{
			UMaterialInterface* Gltf = LoadObject<UMaterialInterface>(nullptr,
				TEXT("/Interchange/gltf/MaterialInstances/MI_Default_Opaque_DS.MI_Default_Opaque_DS"), nullptr, LOAD_NoWarn | LOAD_Quiet);
			TArray<UMaterialInterface*> Chain;
			if (Gltf) Chain.Add(Gltf);
			if (UMaterialInstance* MI = Cast<UMaterialInstance>(Gltf)) { if (MI->Parent) Chain.Add(MI->Parent); }
			if (Gltf && Gltf->GetMaterial() && !Chain.Contains(Gltf->GetMaterial())) Chain.Add(Gltf->GetMaterial());
			if (Chain.Num() == 0) UE_LOG(LogRoyalClawsBuild, Warning, TEXT("[Mural12] glTF MI_Default_Opaque_DS not found"));
			for (UMaterialInterface* M : Chain)
			{
				TArray<FMaterialParameterInfo> Infos;
				TArray<FGuid> Ids;
				M->GetAllStaticSwitchParameterInfo(Infos, Ids);
				FString Names;
				for (const FMaterialParameterInfo& I : Infos)
				{
					bool bValue = false;
					FGuid Guid;
					M->GetStaticSwitchParameterValue(I, bValue, Guid);
					Names += FString::Printf(TEXT("%s=%d "), *I.Name.ToString(), bValue ? 1 : 0);
				}
				UE_LOG(LogRoyalClawsBuild, Display, TEXT("[Mural12] static switches of %s (%d): %s"), *M->GetPathName(), Infos.Num(), *Names);
			}
		}

		// Probe 11: Persiana's mural uses its own darker painting (T_Portrait_Persiana_Mural), so the dossier and
		// medallion portraits stay unchanged. UI texture group, like the portraits the probe 10 widgets showed.
		UTexture2D* PersianaMuralTex = nullptr;
		{
			const FString MName = TEXT("T_Portrait_Persiana_Mural");
			UAutomatedAssetImportData* ImportData = NewObject<UAutomatedAssetImportData>();
			ImportData->bReplaceExisting = true;
			ImportData->DestinationPath = TEXT("/Game/Mods/RoyalClaws/Murals");
			ImportData->Filenames = { PortraitsDir / (MName + TEXT(".png")) };
			for (UObject* Obj : AssetToolsModule.Get().ImportAssetsAutomated(ImportData))
			{
				UTexture2D* Tex = Cast<UTexture2D>(Obj);
				if (Tex && Tex->GetName() == MName) { PersianaMuralTex = Tex; break; }
			}
			if (!PersianaMuralTex)
			{
				UE_LOG(LogRoyalClawsBuild, Error, TEXT("[Mural11] failed to import %s"), *MName);
				return 1;
			}
			PersianaMuralTex->LODGroup = TEXTUREGROUP_UI;
			PersianaMuralTex->SRGB = true;
			PersianaMuralTex->PostEditChange();
			if (!SaveAssetPackage(PersianaMuralTex->GetOutermost(), PersianaMuralTex)) return 1;
			MuralAssets.Add(PersianaMuralTex);
			UE_LOG(LogRoyalClawsBuild, Display, TEXT("[Mural11] imported %s"), *PersianaMuralTex->GetPathName());
		}

		// Probe 18: neutral maps for M_BaseShader's Normal, Ambient_Occlusion and MetallicSmoothness slots (linear, not
		// sRGB): a flat normal (128,128,255), white AO, and metallic 0 with smoothness 0.2 in alpha (matte paint).
		auto ImportMap = [&](const TCHAR* Name, TextureCompressionSettings Comp) -> UTexture2D*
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
				UE_LOG(LogRoyalClawsBuild, Warning, TEXT("[Mural18] failed to import %s; that slot keeps the banner map"), Name);
				return nullptr;
			}
			T->CompressionSettings = Comp;
			T->SRGB = false;
			T->LODGroup = TEXTUREGROUP_World;
			T->NeverStream = true;
			T->PostEditChange();
			if (!SaveAssetPackage(T->GetOutermost(), T)) return nullptr;
			MuralAssets.Add(T);
			UE_LOG(LogRoyalClawsBuild, Display, TEXT("[Mural18] imported %s comp=%d srgb=0"), *T->GetPathName(), static_cast<int32>(Comp));
			return T;
		};
		// Probe 18 diagnostic: ATiledTerrainActorProxy::Load skips a component unless bit 0 of its byte at offset 0x94
		// is set. List every bool property stored in bytes 0x90..0x97 of the component classes we use.
		for (UClass* CC : { UActorComponent::StaticClass(), UPrimitiveComponent::StaticClass(), UStaticMeshComponent::StaticClass(), UBoxComponent::StaticClass() })
		{
			FString Found;
			for (TFieldIterator<FBoolProperty> It(CC); It; ++It)
			{
				const int32 Off = It->GetOffset_ForInternal();
				if (Off >= 0x90 && Off <= 0x97)
				{
					Found += FString::Printf(TEXT("%s@0x%x/mask0x%02x "), *It->GetName(), Off, static_cast<int32>(It->GetFieldMask()));
				}
			}
			UE_LOG(LogRoyalClawsBuild, Display, TEXT("[Mural18] %s bools in 0x90..0x97: %s"), *CC->GetName(), *Found);
		}
		{
			const uint8* SmcCdo = reinterpret_cast<const uint8*>(UStaticMeshComponent::StaticClass()->GetDefaultObject());
			const uint8* BoxCdo = reinterpret_cast<const uint8*>(UBoxComponent::StaticClass()->GetDefaultObject());
			UE_LOG(LogRoyalClawsBuild, Display, TEXT("[Mural18] byte 0x94 on CDOs: StaticMeshComponent=0x%02x BoxComponent=0x%02x"), SmcCdo[0x94], BoxCdo[0x94]);
		}
		UTexture2D* FlatNormalTex = ImportMap(TEXT("T_Mural_FlatNormal"), TC_Normalmap);
		UTexture2D* WhiteAOTex = ImportMap(TEXT("T_Mural_WhiteAO"), TC_Default);
		UTexture2D* MatteMSTex = ImportMap(TEXT("T_Mural_MatteMS"), TC_Default);
		const TArray<TPair<FString, UTexture2D*>> NeutralMaps = {
			{ TEXT("Normal"), FlatNormalTex },
			{ TEXT("Ambient_Occlusion"), WhiteAOTex },
			{ TEXT("MetallicSmoothness"), MatteMSTex },
		};

		// Probe 12 murals (all on GridActor): each Claw's portrait on world widgets on both faces, dimmed by Tint, in a
		// frame tinted with a MIC of the engine's BasicShapeMaterial. Tex -1 means Persiana's mural-only painting.
		struct FMuralDef { const TCHAR* Claw; int32 Tex; FLinearColor Frame; float Tint; const TCHAR* RowKey; };
		// Probe 16: every mural uses the MedievalKingdom banner shader (the best of the probe 15 three in game).
		const FMuralLit LitDefs[] = {
			{ TEXT("/Game/ThirdParty/MedievalKingdom/Materials/Master_Materials/M_BaseShader.M_BaseShader"), { TEXT("Diffuse/Alpha") }, NeutralMaps },
			{ TEXT("/Game/ThirdParty/MedievalKingdom/Materials/Master_Materials/M_BaseShader.M_BaseShader"), { TEXT("Diffuse/Alpha") }, NeutralMaps },
			{ TEXT("/Game/ThirdParty/MedievalKingdom/Materials/Master_Materials/M_BaseShader.M_BaseShader"), { TEXT("Diffuse/Alpha") }, NeutralMaps },
		};
		const FMuralDef Defs[] = {
			{ TEXT("Persiana"), -1, FLinearColor(0.83f, 0.62f, 0.21f, 1.0f), 0.75f, TEXT("rc_mural_persiana") },
			{ TEXT("Birman"), 1, FLinearColor(0.08f, 0.15f, 0.35f, 1.0f), 0.72f, TEXT("rc_mural_birman") },
			{ TEXT("Tama"), 2, FLinearColor(0.18f, 0.16f, 0.15f, 1.0f), 0.72f, TEXT("rc_mural_maine") },
		};
		for (const FMuralDef& D : Defs)
		{
			UMaterialInterface* FrameMic = CreateMuralMIC(FString::Printf(TEXT("MI_RCMuralFrame_%s"), D.Claw),
				TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"), nullptr, nullptr, TEXT("Color"), D.Frame);
			UTexture2D* Portrait = D.Tex < 0 ? PersianaMuralTex : CastChecked<UTexture2D>(ImportedTextures[D.Tex]);
			UWidgetBlueprint* WidgetBP = CreateMuralWidget(FString::Printf(TEXT("WBP_RCMural_%s"), D.Claw), Portrait, D.Tint);
			if (!FrameMic || !WidgetBP) return 1;
			UBlueprint* MBP = CreateMuralBP(FString::Printf(TEXT("BP_RCMural_%s"), D.Claw), GridActorCls, FrameMic, WidgetBP->GeneratedClass, bFillCells, D.RowKey, ModApiClass, Portrait, &LitDefs[&D - Defs], D.Claw);
			if (!MBP) return 1;
			MuralAssets.Add(FrameMic);
			MuralAssets.Add(WidgetBP);
			MuralAssets.Add(MBP);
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

		// Sea map probe (test build only): "On" asks the game for a pirate ship every day, to see if the schedule tunes apply live.
		{
			UK2Node_CallFunction* RegPir = MakeModApiCall(Graph, ModApiClass, TEXT("RegisterModOptions"), ApiPin, SelfPin);
			Schema->TrySetDefaultValue(*FindPinCI(RegPir, TEXT("optionId"), EGPD_Input), TEXT("RoyalClaws-SeaProbePirates"));
			Schema->TrySetDefaultValue(*FindPinCI(RegPir, TEXT("optionDisplayName"), EGPD_Input), TEXT("Royal Claws (test): Pirates Daily"));
			Schema->TrySetDefaultValue(*FindPinCI(RegPir, TEXT("DefaultValue"), EGPD_Input), TEXT("Off"));
			Schema->TrySetDefaultValue(*FindPinCI(RegPir, TEXT("optionDescription"), EGPD_Input),
				TEXT("Test build only. On sets the pirate ship schedule to every day, to check that the mod can bring pirates early."));
			UK2Node_MakeArray* PirArr = NewObject<UK2Node_MakeArray>(Graph);
			PirArr->NumInputs = 1;
			Graph->AddNode(PirArr, false, false);
			PirArr->CreateNewGuid();
			PirArr->PostPlacedNewNode();
			PirArr->AllocateDefaultPins();
			check(Schema->TryCreateConnection(PirArr->GetOutputPin(), FindPinCI(RegPir, TEXT("Values"), EGPD_Input)));
			PirArr->AddInputPin();
			const TCHAR* PirVals[2] = { TEXT("Off"), TEXT("On") };
			int32 PIdx = 0;
			for (UEdGraphPin* P : PirArr->Pins)
			{
				if (P && P->Direction == EGPD_Input && PIdx < 2) Schema->TrySetDefaultValue(*P, PirVals[PIdx++]);
			}
			LinkExec(TailExec, RegPir);
		}

		// Sea map probe (test build only): "On" tries one IssueLogisticsDelivery of 10 planks per session.
		{
			UK2Node_CallFunction* RegGift = MakeModApiCall(Graph, ModApiClass, TEXT("RegisterModOptions"), ApiPin, SelfPin);
			Schema->TrySetDefaultValue(*FindPinCI(RegGift, TEXT("optionId"), EGPD_Input), TEXT("RoyalClaws-SeaProbeGift"));
			Schema->TrySetDefaultValue(*FindPinCI(RegGift, TEXT("optionDisplayName"), EGPD_Input), TEXT("Royal Claws (test): Gift Delivery"));
			Schema->TrySetDefaultValue(*FindPinCI(RegGift, TEXT("DefaultValue"), EGPD_Input), TEXT("Off"));
			Schema->TrySetDefaultValue(*FindPinCI(RegGift, TEXT("optionDescription"), EGPD_Input),
				TEXT("Test build only. On asks the game once per session to deliver 10 planks to the main dock, to check whether the mod can hand out rewards. Save first."));
			UK2Node_MakeArray* GiftArr = NewObject<UK2Node_MakeArray>(Graph);
			GiftArr->NumInputs = 1;
			Graph->AddNode(GiftArr, false, false);
			GiftArr->CreateNewGuid();
			GiftArr->PostPlacedNewNode();
			GiftArr->AllocateDefaultPins();
			check(Schema->TryCreateConnection(GiftArr->GetOutputPin(), FindPinCI(RegGift, TEXT("Values"), EGPD_Input)));
			GiftArr->AddInputPin();
			const TCHAR* GiftVals[2] = { TEXT("Off"), TEXT("On") };
			int32 GIdx = 0;
			for (UEdGraphPin* P : GiftArr->Pins)
			{
				if (P && P->Direction == EGPD_Input && GIdx < 2) Schema->TrySetDefaultValue(*P, GiftVals[GIdx++]);
			}
			LinkExec(TailExec, RegGift);
		}

		// Sea probe 5 (test build only): fireworks over the dock, and the mural discount on the tax thresholds.
		{
			struct FP5Opt { const TCHAR* Id; const TCHAR* Name; const TCHAR* Desc; };
			const FP5Opt P5Opts[2] = {
				{ TEXT("RoyalClaws-SeaProbeFireworks"), TEXT("Royal Claws (test): Fireworks"),
					TEXT("Test build only. On fires a show of the game's own effects over the main dock every 60 seconds (cycling through 8 effect sets) and when a tax ship docks.") },
				{ TEXT("RoyalClaws-SeaProbeDiscount"), TEXT("Royal Claws (test): Mural Discount"),
					TEXT("Test build only. On lowers the current Claw's Full and bonus payment thresholds by 10% each time a Claw is applied, to test a mural discount.") },
			};
			for (const FP5Opt& O : P5Opts)
			{
				UK2Node_CallFunction* RegP5 = MakeModApiCall(Graph, ModApiClass, TEXT("RegisterModOptions"), ApiPin, SelfPin);
				Schema->TrySetDefaultValue(*FindPinCI(RegP5, TEXT("optionId"), EGPD_Input), O.Id);
				Schema->TrySetDefaultValue(*FindPinCI(RegP5, TEXT("optionDisplayName"), EGPD_Input), O.Name);
				Schema->TrySetDefaultValue(*FindPinCI(RegP5, TEXT("DefaultValue"), EGPD_Input), TEXT("Off"));
				Schema->TrySetDefaultValue(*FindPinCI(RegP5, TEXT("optionDescription"), EGPD_Input), O.Desc);
				UK2Node_MakeArray* P5Arr = NewObject<UK2Node_MakeArray>(Graph);
				P5Arr->NumInputs = 1;
				Graph->AddNode(P5Arr, false, false);
				P5Arr->CreateNewGuid();
				P5Arr->PostPlacedNewNode();
				P5Arr->AllocateDefaultPins();
				check(Schema->TryCreateConnection(P5Arr->GetOutputPin(), FindPinCI(RegP5, TEXT("Values"), EGPD_Input)));
				P5Arr->AddInputPin();
				const TCHAR* P5Vals[2] = { TEXT("Off"), TEXT("On") };
				int32 P5Idx = 0;
				for (UEdGraphPin* P : P5Arr->Pins)
				{
					if (P && P->Direction == EGPD_Input && P5Idx < 2) Schema->TrySetDefaultValue(*P, P5Vals[P5Idx++]);
				}
				LinkExec(TailExec, RegP5);
			}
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

		// Sea map probe (probe build only): a tall engine cylinder, hidden until SeaProbe moves it onto a ship's cell.
		bool bSeaProbeMarker = false;
		{
			UStaticMesh* Cyl = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
			USimpleConstructionScript* SCS = BP->SimpleConstructionScript;
			if (Cyl && SCS)
			{
				USCS_Node* MarkerNode = SCS->CreateNode(UStaticMeshComponent::StaticClass(), TEXT("SeaProbeMarker"));
				UStaticMeshComponent* T = CastChecked<UStaticMeshComponent>(MarkerNode->ComponentTemplate);
				T->SetStaticMesh(Cyl);
				T->SetMobility(EComponentMobility::Movable);
				T->SetUsingAbsoluteLocation(true);
				T->SetUsingAbsoluteScale(true);
				T->SetRelativeScale3D(FVector(40.0, 40.0, 200.0));
				T->SetCollisionEnabled(ECollisionEnabled::NoCollision);
				T->SetCastShadow(false);
				T->SetHiddenInGame(true);
				if (USCS_Node* RootNode = SCS->GetDefaultSceneRootNode()) RootNode->AddChildNode(MarkerNode);
				else SCS->AddNode(MarkerNode);
				bSeaProbeMarker = true;
			}
			UE_LOG(LogRoyalClawsBuild, Display, TEXT("[SeaProbe] marker cylinder=%s scs=%s"), Cyl ? TEXT("found") : TEXT("missing"), SCS ? TEXT("yes") : TEXT("no"));
		}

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
		// Sea map probe state (probe build only), see SeaProbe.
		FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("bSeaProbeScaleLogged"), BoolType, TEXT("false"));
		FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("SeaProbeTicks"), IntType, TEXT("0"));
		FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("SeaProbeIdx"), IntType, TEXT("0"));
		FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("SeaProbePoiIdx"), IntType, TEXT("0"));
		FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("bSeaProbeMarkerSet"), BoolType, TEXT("false"));
		FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("bSeaProbeGiftDone"), BoolType, TEXT("false"));
		FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("SeaProbeMarkerName"), StrType, TEXT(""));
		{
			FEdGraphPinType ProbeActorArrType(UEdGraphSchema_K2::PC_Object, NAME_None, AActor::StaticClass(), EPinContainerType::Array, false, FEdGraphTerminalType());
			FEdGraphPinType ProbeVecType(UEdGraphSchema_K2::PC_Struct, NAME_None, TBaseStructure<FVector>::Get(), EPinContainerType::None, false, FEdGraphTerminalType());
			FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("SeaProbeShips"), ProbeActorArrType);
			FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("SeaProbePois"), ProbeActorArrType);
			FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("SeaProbeMarkerLoc"), ProbeVecType);
			// Probe 4 state, see SeaProbe4.
			FEdGraphPinType ProbeStrArrType(UEdGraphSchema_K2::PC_String, NAME_None, nullptr, EPinContainerType::Array, false, FEdGraphTerminalType());
			FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("SeaProbe4Pass"), IntType, TEXT("0"));
			FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("SeaProbeIdleCount"), IntType, TEXT("0"));
			FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("bSeaProbe4Bound"), BoolType, TEXT("false"));
			FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("bSeaProbe4GiftDone"), BoolType, TEXT("false"));
			FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("SeaProbe4Ships"), ProbeActorArrType);
			FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("SeaProbe4ShipIdx"), IntType, TEXT("0"));
			FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("SeaProbeIslands"), ProbeActorArrType);
			FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("SeaProbeIslIdx"), IntType, TEXT("0"));
			FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("SeaProbeBuildings"), ProbeActorArrType);
			FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("SeaProbeBldIdx"), IntType, TEXT("0"));
			FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("SeaProbeHouses"), IntType, TEXT("0"));
			FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("SeaProbeBldClasses"), ProbeStrArrType);
		}
		if (MailStyleNotifStruct)
		{
			FEdGraphPinType MailNotifType(UEdGraphSchema_K2::PC_Struct, NAME_None, MailStyleNotifStruct, EPinContainerType::None, false, FEdGraphTerminalType());
			FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("EnvoyNotif_0"), MailNotifType);
			FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("EnvoyNotif_1"), MailNotifType);
			FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("EnvoyNotif_2"), MailNotifType);
		}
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
		// Probe 6 (test build only): where the current firework burst goes, so its explosion, embers, flash and sound share one spot.
		{
			FEdGraphPinType VecType(UEdGraphSchema_K2::PC_Struct, NAME_None, TBaseStructure<FVector>::Get(), EPinContainerType::None, false, FEdGraphTerminalType());
			FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("P6BurstLoc"), VecType);
			FEdGraphPinType FxArrType(UEdGraphSchema_K2::PC_Object, NAME_None, UFXSystemComponent::StaticClass(), EPinContainerType::Array, false, FEdGraphTerminalType());
			FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("P7Comps"), FxArrType);
			FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("P7CompIdx"), IntType, TEXT("0"));
			FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("P7Cycle"), IntType, TEXT("0"));
			FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("P7CurSet"), IntType, TEXT("1"));
			FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("P7BurstNo"), IntType, TEXT("0"));
			// Blood Tithe card patch
			FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("P7WIdx"), IntType, TEXT("0"));
			FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("P7TIdx"), IntType, TEXT("0"));
			FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("P7IIdx"), IntType, TEXT("0"));
			FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("P7Texts"), ChildWidgetArrType);
			FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("P7Imgs"), ChildWidgetArrType);
			FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("P7CurKey"), StrType, TEXT(""));
			FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("P7Str"), StrType, TEXT(""));
			FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("P7Logged"), BoolType, TEXT("false"));
			FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("P7SawTithe"), BoolType, TEXT("false"));
			FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("P7LogCount"), IntType, TEXT("0"));
		}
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
		UK2Node_CustomEvent* SeaProbeEvt = MakeCustomEvt(TEXT("SeaProbe"));
		// Probe 4 events: SeaProbe4 (30 s timer from BeginPlay) and the onLogisticsWorkerIdle handler, whose pins
		// copy the delegate's signature. Both go into Probe4Nodes, removable if BP_MapLoad will not compile with them.
		TArray<UEdGraphNode*> Probe4Nodes;
		UK2Node_CustomEvent* SeaProbe4Evt = MakeCustomEvt(TEXT("SeaProbe4"));
		Probe4Nodes.Add(SeaProbe4Evt);
		UK2Node_CustomEvent* SeaProbeIdleEvt = nullptr;
		if (FMulticastDelegateProperty* IdleSigProp = FindFProperty<FMulticastDelegateProperty>(ModApiClass, TEXT("onLogisticsWorkerIdle")))
		{
			if (UFunction* IdleSig = IdleSigProp->SignatureFunction)
			{
				SeaProbeIdleEvt = MakeCustomEvt(TEXT("SeaProbeWorkerIdle"));
				for (TFieldIterator<FProperty> It(IdleSig); It && It->HasAnyPropertyFlags(CPF_Parm); ++It)
				{
					if (It->HasAnyPropertyFlags(CPF_ReturnParm)) continue;
					FEdGraphPinType IdlePinType;
					if (Schema->ConvertPropertyToPinType(*It, IdlePinType)) SeaProbeIdleEvt->CreateUserDefinedPin(It->GetFName(), IdlePinType, EGPD_Output);
					UE_LOG(LogRoyalClawsBuild, Display, TEXT("[SeaProbe4] idle signature param %s:%s"), *It->GetName(), *It->GetCPPType());
				}
				Probe4Nodes.Add(SeaProbeIdleEvt);
			}
		}
		// Probe 5 events (test build only): all called by name (timers), so removing them never breaks the main graph.
		TArray<UEdGraphNode*> Probe5Nodes;
		UK2Node_CustomEvent* SeaProbe5BurstEvt = MakeCustomEvt(TEXT("SeaProbe5Burst"));
		UK2Node_CustomEvent* SeaProbe5DockEvt = MakeCustomEvt(TEXT("SeaProbe5DockBurst"));
		UK2Node_CustomEvent* SeaProbe5DiscEvt = MakeCustomEvt(TEXT("SeaProbe5Discount"));
		Probe5Nodes.Add(SeaProbe5BurstEvt);
		Probe5Nodes.Add(SeaProbe5DockEvt);
		Probe5Nodes.Add(SeaProbe5DiscEvt);
		// Probe 7 events (test build only): the firework show parts live with probe 5's nodes; the Blood Tithe card patch
		// is called by name from a looping timer, so removing it never breaks the main graph.
		UK2Node_CustomEvent* SeaProbe7ShowEvt = MakeCustomEvt(TEXT("SeaProbe7Show"));
		UK2Node_CustomEvent* SeaProbe7BurstEvt = MakeCustomEvt(TEXT("SeaProbe7Burst"));
		UK2Node_CustomEvent* SeaProbe7CleanupEvt = MakeCustomEvt(TEXT("SeaProbe7Cleanup"));
		Probe5Nodes.Add(SeaProbe7ShowEvt);
		Probe5Nodes.Add(SeaProbe7BurstEvt);
		Probe5Nodes.Add(SeaProbe7CleanupEvt);
		TArray<UEdGraphNode*> Probe7Nodes;
		UK2Node_CustomEvent* SeaProbe7TitheEvt = MakeCustomEvt(TEXT("SeaProbe7Tithe"));
		Probe7Nodes.Add(SeaProbe7TitheEvt);
		UK2Node_CustomEvent* EventQueueEvt = MakeCustomEvt(TEXT("PatchEventQueuePortraits"));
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

			auto EmitSpawnDossier = [&](UEdGraphPin*& BranchExec, UWidgetBlueprint* DossierWbp) {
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
			};

			UK2Node_CallFunction* Eq0 = MakeCall(Graph, UKismetMathLibrary::StaticClass()->FindFunctionByName(TEXT("EqualEqual_IntInt")));
			Schema->TryCreateConnection(MakeVarGet(TEXT("DisplayedHouse")), FindPinCI(Eq0, TEXT("A"), EGPD_Input));
			Schema->TrySetDefaultValue(*FindPinCI(Eq0, TEXT("B"), EGPD_Input), TEXT("0"));
			UK2Node_IfThenElse* Br0 = MakeBranch();
			Schema->TryCreateConnection(FindPinCI(Eq0, TEXT("ReturnValue"), EGPD_Output), Br0->GetConditionPin());
			DoReb->MakeLinkTo(Br0->GetExecPin());
			UEdGraphPin* T0 = Br0->GetThenPin();
			EmitSpawnDossier(T0, TaxDossiers[0]);

			UK2Node_CallFunction* Eq1 = MakeCall(Graph, UKismetMathLibrary::StaticClass()->FindFunctionByName(TEXT("EqualEqual_IntInt")));
			Schema->TryCreateConnection(MakeVarGet(TEXT("DisplayedHouse")), FindPinCI(Eq1, TEXT("A"), EGPD_Input));
			Schema->TrySetDefaultValue(*FindPinCI(Eq1, TEXT("B"), EGPD_Input), TEXT("1"));
			UK2Node_IfThenElse* Br1 = MakeBranch();
			Schema->TryCreateConnection(FindPinCI(Eq1, TEXT("ReturnValue"), EGPD_Output), Br1->GetConditionPin());
			Br0->GetElsePin()->MakeLinkTo(Br1->GetExecPin());
			UEdGraphPin* T1 = Br1->GetThenPin();
			EmitSpawnDossier(T1, TaxDossiers[1]);

			UEdGraphPin* T2 = Br1->GetElsePin();
			EmitSpawnDossier(T2, TaxDossiers[2]);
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
			SetBool(Exec, TEXT("bIsQuestCardWidget"), QC);

			UEdGraphPin* Want = OrPins(MakeVarGet(TEXT("bTaxFamilyWidget")), MakeVarGet(TEXT("bIsQuestCardWidget")));
			Want = OrPins(Want, HasSub(TEXT("RewardSelectionScreen")));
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

		// --- Wire SeaProbe (sea map probe build only, every 10 OnTimerTick ticks) ---
		// modlog.txt lines "[RoyalClaws] SeaProbe ...": the ocean grid's scale (once per session), then for every
		// NauticalShip its actor location, grid label and snapped cell centre. SeaProbeMarker (a tall cylinder) is moved
		// onto ship 0's cell so the marker can be checked on the naval map. Read-only: nothing in the game is changed.
		{
			UEdGraphPin* PExec = FindPinCI(SeaProbeEvt, UEdGraphSchema_K2::PN_Then.ToString(), EGPD_Output);
			UEdGraphPin* SelfPin = nullptr;
			UEdGraphPin* ApiPin = nullptr;
			EmitGetModApi(Graph, ModApiClass, PExec, SelfPin, ApiPin);

			UFunction* FnGridFromWorld = NauticalOceanClass ? NauticalOceanClass->FindFunctionByName(TEXT("CalcMapGridFromWorld")) : nullptr;
			UFunction* FnCellCentre = NauticalOceanClass ? NauticalOceanClass->FindFunctionByName(TEXT("CalcWorldCellCenterFromMapGrid")) : nullptr;
			UFunction* FnLabel = NauticalOceanClass ? NauticalOceanClass->FindFunctionByName(TEXT("AssembleMapGridLabel")) : nullptr;
			UFunction* FnSnap = NauticalOceanClass ? NauticalOceanClass->FindFunctionByName(TEXT("SnapWorldLocationToGridCenter")) : nullptr;
			UE_LOG(LogRoyalClawsBuild, Display, TEXT("[SeaProbe] NauticalOcean=%s GridFromWorld=%d CellCentre=%d Label=%d Snap=%d Marker=%d"),
				NauticalOceanClass ? *NauticalOceanClass->GetPathName() : TEXT("missing"),
				FnGridFromWorld != nullptr, FnCellCentre != nullptr, FnLabel != nullptr, FnSnap != nullptr, bSeaProbeMarker ? 1 : 0);

			if (!NauticalOceanClass || !FnGridFromWorld || !FnCellCentre || !FnLabel || !FnSnap)
			{
				UE_LOG(LogRoyalClawsBuild, Warning, TEXT("[SeaProbe] ocean grid functions missing on the stand-in; the probe only logs that"));
				EmitLog(Graph, Schema, ModApiClass, PExec, ApiPin, SelfPin, TEXT("[RoyalClaws] SeaProbe: ocean grid functions missing in this build"));
			}
			else
			{
				// Any value pin as a string for the log line.
				auto ToStr = [&](UEdGraphPin* P) -> UEdGraphPin* {
					const FName Cat = P->PinType.PinCategory;
					const TCHAR* Fn = nullptr;
					const TCHAR* ArgName = nullptr;
					UClass* Lib = UKismetStringLibrary::StaticClass();
					if (Cat == UEdGraphSchema_K2::PC_String) return P;
					if (Cat == UEdGraphSchema_K2::PC_Text) { Lib = UKismetTextLibrary::StaticClass(); Fn = TEXT("Conv_TextToString"); ArgName = TEXT("InText"); }
					else if (Cat == UEdGraphSchema_K2::PC_Name) { Fn = TEXT("Conv_NameToString"); ArgName = TEXT("InName"); }
					else if (Cat == UEdGraphSchema_K2::PC_Struct && P->PinType.PinSubCategoryObject == TBaseStructure<FVector>::Get()) { Fn = TEXT("Conv_VectorToString"); ArgName = TEXT("InVec"); }
					else if (Cat == UEdGraphSchema_K2::PC_Int) { Fn = TEXT("Conv_IntToString"); ArgName = TEXT("InInt"); }
					else if (Cat == UEdGraphSchema_K2::PC_Int64) { Fn = TEXT("Conv_Int64ToString"); ArgName = TEXT("InInt"); }
					else if (Cat == UEdGraphSchema_K2::PC_Real) { Fn = TEXT("Conv_DoubleToString"); ArgName = TEXT("InDouble"); }
					else if (Cat == UEdGraphSchema_K2::PC_Boolean) { Fn = TEXT("Conv_BoolToString"); ArgName = TEXT("InBool"); }
					else if (Cat == UEdGraphSchema_K2::PC_Byte && !P->PinType.PinSubCategoryObject.IsValid()) { Fn = TEXT("Conv_ByteToString"); ArgName = TEXT("InByte"); }
					if (!Fn)
					{
						UE_LOG(LogRoyalClawsBuild, Warning, TEXT("[SeaProbe] no string conversion for pin %s (%s)"), *P->PinName.ToString(), *Cat.ToString());
						UK2Node_CallFunction* C = MakeCall(Graph, UKismetStringLibrary::StaticClass()->FindFunctionByName(TEXT("Concat_StrStr")));
						Schema->TrySetDefaultValue(*FindPinCI(C, TEXT("A"), EGPD_Input), TEXT("?"));
						return FindPinCI(C, TEXT("ReturnValue"), EGPD_Output);
					}
					UK2Node_CallFunction* C = MakeCall(Graph, Lib->FindFunctionByName(Fn));
					Schema->TryCreateConnection(P, FindPinCI(C, ArgName, EGPD_Input));
					return FindPinCI(C, TEXT("ReturnValue"), EGPD_Output);
				};
				// Left-to-right string builder: Line = Line + Literal + Value.
				struct FProbePart { const TCHAR* Key; UEdGraphPin* Value; };
				auto MakeLine = [&](std::initializer_list<FProbePart> Parts) -> UEdGraphPin* {
					UEdGraphPin* Line = nullptr;
					for (const FProbePart& Part : Parts)
					{
						UK2Node_CallFunction* C1 = MakeCall(Graph, UKismetStringLibrary::StaticClass()->FindFunctionByName(TEXT("Concat_StrStr")));
						if (Line) Schema->TryCreateConnection(Line, FindPinCI(C1, TEXT("A"), EGPD_Input));
						Schema->TrySetDefaultValue(*FindPinCI(C1, TEXT("B"), EGPD_Input), Part.Key);
						Line = FindPinCI(C1, TEXT("ReturnValue"), EGPD_Output);
						if (Part.Value)
						{
							UK2Node_CallFunction* C2 = MakeCall(Graph, UKismetStringLibrary::StaticClass()->FindFunctionByName(TEXT("Concat_StrStr")));
							Schema->TryCreateConnection(Line, FindPinCI(C2, TEXT("A"), EGPD_Input));
							Schema->TryCreateConnection(ToStr(Part.Value), FindPinCI(C2, TEXT("B"), EGPD_Input));
							Line = FindPinCI(C2, TEXT("ReturnValue"), EGPD_Output);
						}
					}
					return Line;
				};

				// Ocean = Cast<NauticalOcean>(GetActorOfClass(NauticalOcean))
				UK2Node_CallFunction* GetOcean = MakeCall(Graph, UGameplayStatics::StaticClass()->FindFunctionByName(TEXT("GetActorOfClass")));
				Schema->TryCreateConnection(SelfPin, FindPinCI(GetOcean, TEXT("WorldContextObject"), EGPD_Input));
				FindPinCI(GetOcean, TEXT("ActorClass"), EGPD_Input)->DefaultObject = NauticalOceanClass;
				if (GetOcean->FindPin(UEdGraphSchema_K2::PN_Execute)) LinkExec(PExec, GetOcean);
				UK2Node_DynamicCast* CastOcean = NewObject<UK2Node_DynamicCast>(Graph);
				CastOcean->TargetType = NauticalOceanClass;
				Graph->AddNode(CastOcean, false, false);
				CastOcean->CreateNewGuid();
				CastOcean->PostPlacedNewNode();
				CastOcean->SetPurity(false);
				CastOcean->AllocateDefaultPins();
				Schema->TryCreateConnection(FindPinCI(GetOcean, TEXT("ReturnValue"), EGPD_Output), FindPinCI(CastOcean, UEdGraphSchema_K2::PN_ObjectToCast.ToString(), EGPD_Input));
				PExec->MakeLinkTo(FindPinCI(CastOcean, UEdGraphSchema_K2::PN_Execute.ToString(), EGPD_Input));
				UEdGraphPin* OceanPin = nullptr;
				for (UEdGraphPin* P : CastOcean->Pins)
				{
					if (P && P->Direction == EGPD_Output && P->PinType.PinCategory == UEdGraphSchema_K2::PC_Object) { OceanPin = P; break; }
				}
				check(OceanPin);
				UEdGraphPin* NoOceanExec = FindPinCI(CastOcean, UEdGraphSchema_K2::PN_CastFailed.ToString(), EGPD_Output);
				EmitLog(Graph, Schema, ModApiClass, NoOceanExec, ApiPin, SelfPin, TEXT("[RoyalClaws] SeaProbe: no NauticalOcean actor yet"));
				UEdGraphPin* OExec = FindPinCI(CastOcean, UEdGraphSchema_K2::PN_CastSucceeded.ToString(), EGPD_Output);

				// Ocean UFUNCTION call: pure ones need no exec, impure ones are chained on Exec.
				auto OceanCall = [&](UFunction* Fn, UEdGraphPin*& Exec, const TCHAR* ArgName, UEdGraphPin* ArgPin) -> UEdGraphPin* {
					UK2Node_CallFunction* C = MakeCall(Graph, Fn);
					Schema->TryCreateConnection(OceanPin, FindPinCI(C, UEdGraphSchema_K2::PN_Self.ToString(), EGPD_Input));
					if (!Schema->TryCreateConnection(ArgPin, FindPinCI(C, ArgName, EGPD_Input)))
					{
						UE_LOG(LogRoyalClawsBuild, Warning, TEXT("[SeaProbe] could not wire %s.%s"), *Fn->GetName(), ArgName);
					}
					if (C->FindPin(UEdGraphSchema_K2::PN_Execute)) LinkExec(Exec, C);
					return FindPinCI(C, TEXT("ReturnValue"), EGPD_Output);
				};
				auto ActorLoc = [&](UEdGraphPin* ActorPin) -> UEdGraphPin* {
					UK2Node_CallFunction* C = MakeCall(Graph, AActor::StaticClass()->FindFunctionByName(TEXT("K2_GetActorLocation")));
					Schema->TryCreateConnection(ActorPin, FindPinCI(C, UEdGraphSchema_K2::PN_Self.ToString(), EGPD_Input));
					return FindPinCI(C, TEXT("ReturnValue"), EGPD_Output);
				};
				auto MakeVec = [&](double X, double Y, double Z) -> UEdGraphPin* {
					UK2Node_CallFunction* C = MakeCall(Graph, UKismetMathLibrary::StaticClass()->FindFunctionByName(TEXT("MakeVector")));
					Schema->TrySetDefaultValue(*FindPinCI(C, TEXT("X"), EGPD_Input), FString::SanitizeFloat(X));
					Schema->TrySetDefaultValue(*FindPinCI(C, TEXT("Y"), EGPD_Input), FString::SanitizeFloat(Y));
					Schema->TrySetDefaultValue(*FindPinCI(C, TEXT("Z"), EGPD_Input), FString::SanitizeFloat(Z));
					return FindPinCI(C, TEXT("ReturnValue"), EGPD_Output);
				};

				// Scale lines, once per session: what label and cell centre a set of world points fall in.
				{
					UK2Node_IfThenElse* OnceBr = MakeBranch();
					Schema->TryCreateConnection(MakeVarGet(TEXT("bSeaProbeScaleLogged")), OnceBr->GetConditionPin());
					OExec->MakeLinkTo(OnceBr->GetExecPin());
					UEdGraphPin* SExec = OnceBr->GetElsePin();
					UK2Node_VariableSet* SetOnce = MakeVarSet(TEXT("bSeaProbeScaleLogged"));
					Schema->TrySetDefaultValue(*FindPinCI(SetOnce, TEXT("bSeaProbeScaleLogged"), EGPD_Input), TEXT("true"));
					LinkExec(SExec, SetOnce);
					{
						UEdGraphPin* OLoc = ActorLoc(OceanPin);
						UEdGraphPin* Grid = OceanCall(FnGridFromWorld, SExec, TEXT("worldLoc"), OLoc);
						UEdGraphPin* Lbl = OceanCall(FnLabel, SExec, TEXT("gridLoc"), Grid);
						EmitLogPin(Graph, Schema, ModApiClass, SExec, ApiPin, SelfPin, TEXT("[RoyalClaws] SeaProbe ocean actor: "),
							MakeLine({ { TEXT("loc="), OLoc }, { TEXT(" grid="), Lbl } }));
					}
					const double Pts[][3] = {
						{ 0, 0, 0 }, { 500, 0, 0 }, { 1000, 0, 0 }, { 2500, 0, 0 }, { 5000, 0, 0 }, { 10000, 0, 0 },
						{ 25000, 0, 0 }, { 50000, 0, 0 }, { 100000, 0, 0 }, { 0, 10000, 0 }, { 0, 50000, 0 },
						{ -10000, 0, 0 }, { -50000, 0, 0 }, { 0, -50000, 0 } };
					for (const auto& Pt : Pts)
					{
						UEdGraphPin* V = MakeVec(Pt[0], Pt[1], Pt[2]);
						UEdGraphPin* Grid = OceanCall(FnGridFromWorld, SExec, TEXT("worldLoc"), V);
						UEdGraphPin* Lbl = OceanCall(FnLabel, SExec, TEXT("gridLoc"), Grid);
						UEdGraphPin* Centre = OceanCall(FnCellCentre, SExec, TEXT("gridLoc"), Grid);
						EmitLogPin(Graph, Schema, ModApiClass, SExec, ApiPin, SelfPin, TEXT("[RoyalClaws] SeaProbe scale: "),
							MakeLine({ { TEXT("world="), V }, { TEXT(" grid="), Lbl }, { TEXT(" cellCentre="), Centre } }));
					}
					UK2Node_VariableSet* MergeOnce = MakeMergeSink();
					UEdGraphPin* MergeOnceIn = FindPinCI(MergeOnce, UEdGraphSchema_K2::PN_Execute.ToString(), EGPD_Input);
					SExec->MakeLinkTo(MergeOnceIn);
					OnceBr->GetThenPin()->MakeLinkTo(MergeOnceIn);
					OExec = FindPinCI(MergeOnce, UEdGraphSchema_K2::PN_Then.ToString(), EGPD_Output);
				}

				// Every ship: name, class, actor location, grid label, snapped cell centre.
				UK2Node_CallFunction* GetShips = MakeCall(Graph, UGameplayStatics::StaticClass()->FindFunctionByName(TEXT("GetAllActorsOfClass")));
				Schema->TryCreateConnection(SelfPin, FindPinCI(GetShips, TEXT("WorldContextObject"), EGPD_Input));
				FindPinCI(GetShips, TEXT("ActorClass"), EGPD_Input)->DefaultObject = NauticalShipClass;
				LinkExec(OExec, GetShips);
				UK2Node_VariableSet* SaveShips = MakeVarSet(TEXT("SeaProbeShips"));
				Schema->TryCreateConnection(FindPinCI(GetShips, TEXT("OutActors"), EGPD_Output), FindPinCI(SaveShips, TEXT("SeaProbeShips"), EGPD_Input));
				LinkExec(OExec, SaveShips);
				{
					UK2Node_CallArrayFunction* Len = MakeArrayFn(TEXT("Array_Length"));
					check(Schema->TryCreateConnection(MakeVarGet(TEXT("SeaProbeShips")), FindPinCI(Len, TEXT("TargetArray"), EGPD_Input)));
					EmitLogPin(Graph, Schema, ModApiClass, OExec, ApiPin, SelfPin, TEXT("[RoyalClaws] SeaProbe ships="),
						ToStr(FindPinCI(Len, TEXT("ReturnValue"), EGPD_Output)));
				}
				{
					UK2Node_VariableSet* ClrSet = MakeVarSet(TEXT("bSeaProbeMarkerSet"));
					Schema->TrySetDefaultValue(*FindPinCI(ClrSet, TEXT("bSeaProbeMarkerSet"), EGPD_Input), TEXT("false"));
					LinkExec(OExec, ClrSet);
				}
				EmitForEachVarArray(OExec, TEXT("SeaProbeShips"), TEXT("SeaProbeIdx"), [&](UEdGraphPin*& ShipExec, UEdGraphPin* ShipPin) {
					UK2Node_CallFunction* SName = MakeCall(Graph, UKismetSystemLibrary::StaticClass()->FindFunctionByName(TEXT("GetObjectName")));
					Schema->TryCreateConnection(ShipPin, FindPinCI(SName, TEXT("Object"), EGPD_Input));
					UK2Node_CallFunction* SDisp = MakeCall(Graph, UKismetSystemLibrary::StaticClass()->FindFunctionByName(TEXT("GetDisplayName")));
					Schema->TryCreateConnection(ShipPin, FindPinCI(SDisp, TEXT("Object"), EGPD_Input));
					UK2Node_CallFunction* SCls = MakeCall(Graph, UGameplayStatics::StaticClass()->FindFunctionByName(TEXT("GetObjectClass")));
					Schema->TryCreateConnection(ShipPin, FindPinCI(SCls, TEXT("Object"), EGPD_Input));
					UK2Node_CallFunction* SClsName = MakeCall(Graph, UKismetSystemLibrary::StaticClass()->FindFunctionByName(TEXT("GetClassDisplayName")));
					Schema->TryCreateConnection(FindPinCI(SCls, TEXT("ReturnValue"), EGPD_Output), FindPinCI(SClsName, TEXT("Class"), EGPD_Input));
					UEdGraphPin* Loc = ActorLoc(ShipPin);
					UEdGraphPin* Grid = OceanCall(FnGridFromWorld, ShipExec, TEXT("worldLoc"), Loc);
					UEdGraphPin* Lbl = OceanCall(FnLabel, ShipExec, TEXT("gridLoc"), Grid);
					UEdGraphPin* Snap = OceanCall(FnSnap, ShipExec, TEXT("worldLoc"), Loc);
					EmitLogPin(Graph, Schema, ModApiClass, ShipExec, ApiPin, SelfPin, TEXT("[RoyalClaws] SeaProbe ship "),
						MakeLine({ { TEXT("#"), MakeVarGet(TEXT("SeaProbeIdx")) },
							{ TEXT(" name="), FindPinCI(SName, TEXT("ReturnValue"), EGPD_Output) },
							{ TEXT(" display="), FindPinCI(SDisp, TEXT("ReturnValue"), EGPD_Output) },
							{ TEXT(" class="), FindPinCI(SClsName, TEXT("ReturnValue"), EGPD_Output) },
							{ TEXT(" loc="), Loc }, { TEXT(" grid="), Lbl }, { TEXT(" snapped="), Snap } }));

					// Marker target: a player ship (class PlayerShip_*), preferring one out at sea (not in the home cell A13).
					UK2Node_CallFunction* IsPlayer = MakeCall(Graph, UKismetStringLibrary::StaticClass()->FindFunctionByName(TEXT("StartsWith")));
					Schema->TryCreateConnection(FindPinCI(SClsName, TEXT("ReturnValue"), EGPD_Output), FindPinCI(IsPlayer, TEXT("SourceString"), EGPD_Input));
					Schema->TrySetDefaultValue(*FindPinCI(IsPlayer, TEXT("InPrefix"), EGPD_Input), TEXT("PlayerShip_"));
					UK2Node_CallFunction* AtSea = MakeCall(Graph, UKismetStringLibrary::StaticClass()->FindFunctionByName(TEXT("NotEqual_StrStr")));
					Schema->TryCreateConnection(ToStr(Lbl), FindPinCI(AtSea, TEXT("A"), EGPD_Input));
					Schema->TrySetDefaultValue(*FindPinCI(AtSea, TEXT("B"), EGPD_Input), TEXT("A13"));
					UK2Node_CallFunction* NotSet = MakeCall(Graph, UKismetMathLibrary::StaticClass()->FindFunctionByName(TEXT("Not_PreBool")));
					Schema->TryCreateConnection(MakeVarGet(TEXT("bSeaProbeMarkerSet")), FindPinCI(NotSet, TEXT("A"), EGPD_Input));
					UK2Node_CallFunction* Either = MakeCall(Graph, UKismetMathLibrary::StaticClass()->FindFunctionByName(TEXT("BooleanOR")));
					Schema->TryCreateConnection(FindPinCI(NotSet, TEXT("ReturnValue"), EGPD_Output), FindPinCI(Either, TEXT("A"), EGPD_Input));
					Schema->TryCreateConnection(FindPinCI(AtSea, TEXT("ReturnValue"), EGPD_Output), FindPinCI(Either, TEXT("B"), EGPD_Input));
					UK2Node_CallFunction* Pick = MakeCall(Graph, UKismetMathLibrary::StaticClass()->FindFunctionByName(TEXT("BooleanAND")));
					Schema->TryCreateConnection(FindPinCI(IsPlayer, TEXT("ReturnValue"), EGPD_Output), FindPinCI(Pick, TEXT("A"), EGPD_Input));
					Schema->TryCreateConnection(FindPinCI(Either, TEXT("ReturnValue"), EGPD_Output), FindPinCI(Pick, TEXT("B"), EGPD_Input));
					UK2Node_IfThenElse* PickBr = MakeBranch();
					Schema->TryCreateConnection(FindPinCI(Pick, TEXT("ReturnValue"), EGPD_Output), PickBr->GetConditionPin());
					ShipExec->MakeLinkTo(PickBr->GetExecPin());
					UEdGraphPin* PickExec = PickBr->GetThenPin();
					UK2Node_VariableSet* SetMLoc = MakeVarSet(TEXT("SeaProbeMarkerLoc"));
					Schema->TryCreateConnection(Snap, FindPinCI(SetMLoc, TEXT("SeaProbeMarkerLoc"), EGPD_Input));
					LinkExec(PickExec, SetMLoc);
					UK2Node_VariableSet* SetMName = MakeVarSet(TEXT("SeaProbeMarkerName"));
					Schema->TryCreateConnection(FindPinCI(SName, TEXT("ReturnValue"), EGPD_Output), FindPinCI(SetMName, TEXT("SeaProbeMarkerName"), EGPD_Input));
					LinkExec(PickExec, SetMName);
					UK2Node_VariableSet* SetMFlag = MakeVarSet(TEXT("bSeaProbeMarkerSet"));
					Schema->TrySetDefaultValue(*FindPinCI(SetMFlag, TEXT("bSeaProbeMarkerSet"), EGPD_Input), TEXT("true"));
					LinkExec(PickExec, SetMFlag);
					UK2Node_VariableSet* PickMerge = MakeMergeSink();
					UEdGraphPin* PickMergeIn = FindPinCI(PickMerge, UEdGraphSchema_K2::PN_Execute.ToString(), EGPD_Input);
					PickExec->MakeLinkTo(PickMergeIn);
					PickBr->GetElsePin()->MakeLinkTo(PickMergeIn);
					ShipExec = FindPinCI(PickMerge, UEdGraphSchema_K2::PN_Then.ToString(), EGPD_Output);
				});

				// Sea points of interest (salvage spots, fishing spots, guano rocks, leviathans, lifeboats).
				if (NauticalPoiClass)
				{
					UK2Node_CallFunction* GetPois = MakeCall(Graph, UGameplayStatics::StaticClass()->FindFunctionByName(TEXT("GetAllActorsOfClass")));
					Schema->TryCreateConnection(SelfPin, FindPinCI(GetPois, TEXT("WorldContextObject"), EGPD_Input));
					FindPinCI(GetPois, TEXT("ActorClass"), EGPD_Input)->DefaultObject = NauticalPoiClass;
					LinkExec(OExec, GetPois);
					UK2Node_VariableSet* SavePois = MakeVarSet(TEXT("SeaProbePois"));
					Schema->TryCreateConnection(FindPinCI(GetPois, TEXT("OutActors"), EGPD_Output), FindPinCI(SavePois, TEXT("SeaProbePois"), EGPD_Input));
					LinkExec(OExec, SavePois);
					{
						UK2Node_CallArrayFunction* Len = MakeArrayFn(TEXT("Array_Length"));
						check(Schema->TryCreateConnection(MakeVarGet(TEXT("SeaProbePois")), FindPinCI(Len, TEXT("TargetArray"), EGPD_Input)));
						EmitLogPin(Graph, Schema, ModApiClass, OExec, ApiPin, SelfPin, TEXT("[RoyalClaws] SeaProbe pois="),
							ToStr(FindPinCI(Len, TEXT("ReturnValue"), EGPD_Output)));
					}
					EmitForEachVarArray(OExec, TEXT("SeaProbePois"), TEXT("SeaProbePoiIdx"), [&](UEdGraphPin*& PoiExec, UEdGraphPin* PoiPin) {
						UK2Node_CallFunction* PName = MakeCall(Graph, UKismetSystemLibrary::StaticClass()->FindFunctionByName(TEXT("GetObjectName")));
						Schema->TryCreateConnection(PoiPin, FindPinCI(PName, TEXT("Object"), EGPD_Input));
						UFunction* IsHiddenFn = AActor::StaticClass()->FindFunctionByName(TEXT("IsHidden"));
						UEdGraphPin* HiddenStr = nullptr;
						if (IsHiddenFn)
						{
							UK2Node_CallFunction* PHidden = MakeCall(Graph, IsHiddenFn);
							Schema->TryCreateConnection(PoiPin, FindPinCI(PHidden, UEdGraphSchema_K2::PN_Self.ToString(), EGPD_Input));
							UK2Node_CallFunction* B2S = MakeCall(Graph, UKismetStringLibrary::StaticClass()->FindFunctionByName(TEXT("Conv_BoolToString")));
							Schema->TryCreateConnection(FindPinCI(PHidden, TEXT("ReturnValue"), EGPD_Output), FindPinCI(B2S, TEXT("InBool"), EGPD_Input));
							HiddenStr = FindPinCI(B2S, TEXT("ReturnValue"), EGPD_Output);
						}
						UEdGraphPin* PLoc = ActorLoc(PoiPin);
						UEdGraphPin* PGrid = OceanCall(FnGridFromWorld, PoiExec, TEXT("worldLoc"), PLoc);
						UEdGraphPin* PLbl = OceanCall(FnLabel, PoiExec, TEXT("gridLoc"), PGrid);
						EmitLogPin(Graph, Schema, ModApiClass, PoiExec, ApiPin, SelfPin, TEXT("[RoyalClaws] SeaProbe poi "),
							MakeLine({ { TEXT("#"), MakeVarGet(TEXT("SeaProbePoiIdx")) },
								{ TEXT(" name="), FindPinCI(PName, TEXT("ReturnValue"), EGPD_Output) },
								{ TEXT(" hidden="), HiddenStr },
								{ TEXT(" loc="), PLoc }, { TEXT(" grid="), PLbl } }));
					});
				}
				else
				{
					UE_LOG(LogRoyalClawsBuild, Warning, TEXT("[SeaProbe] NauticalPoi class not found; sea points are not logged"));
				}

				// Pirate schedule test: log the shipPirates_* tunes; with the test option on, ask for a pirate ship every day.
				{
					UK2Node_CallFunction* ReadOpt = MakeModApiCall(Graph, ModApiClass, TEXT("ReadModOptionValue"), ApiPin, SelfPin);
					Schema->TrySetDefaultValue(*FindPinCI(ReadOpt, TEXT("optionId"), EGPD_Input), TEXT("RoyalClaws-SeaProbePirates"));
					Schema->TrySetDefaultValue(*FindPinCI(ReadOpt, TEXT("fallbackValue"), EGPD_Input), TEXT("Off"));
					LinkExec(OExec, ReadOpt);
					UK2Node_CallFunction* IsOn = MakeCall(Graph, UKismetStringLibrary::StaticClass()->FindFunctionByName(TEXT("EqualEqual_StrStr")));
					Schema->TryCreateConnection(FindPinCI(ReadOpt, TEXT("ReturnValue"), EGPD_Output), FindPinCI(IsOn, TEXT("A"), EGPD_Input));
					Schema->TrySetDefaultValue(*FindPinCI(IsOn, TEXT("B"), EGPD_Input), TEXT("On"));
					UK2Node_IfThenElse* OnBr = MakeBranch();
					Schema->TryCreateConnection(FindPinCI(IsOn, TEXT("ReturnValue"), EGPD_Output), OnBr->GetConditionPin());
					OExec->MakeLinkTo(OnBr->GetExecPin());
					UEdGraphPin* WExec = OnBr->GetThenPin();
					const TCHAR* Writes[2][2] = { { TEXT("shipPirates_interval"), TEXT("1") }, { TEXT("shipPirates_varianceRange"), TEXT("0") } };
					for (const auto& W : Writes)
					{
						UK2Node_CallFunction* WriteVal = MakeModApiCall(Graph, ModApiClass, TEXT("WriteDataTableValue"), ApiPin, SelfPin);
						Schema->TrySetDefaultValue(*FindPinCI(WriteVal, TEXT("datatableName"), EGPD_Input), TEXT("SystemTunes"));
						Schema->TrySetDefaultValue(*FindPinCI(WriteVal, TEXT("rowId"), EGPD_Input), W[0]);
						Schema->TrySetDefaultValue(*FindPinCI(WriteVal, TEXT("ColumnName"), EGPD_Input), TEXT("FloatValue"));
						Schema->TrySetDefaultValue(*FindPinCI(WriteVal, TEXT("valueStringified"), EGPD_Input), W[1]);
						LinkExec(WExec, WriteVal);
					}
					UK2Node_VariableSet* OnMerge = MakeMergeSink();
					UEdGraphPin* OnMergeIn = FindPinCI(OnMerge, UEdGraphSchema_K2::PN_Execute.ToString(), EGPD_Input);
					WExec->MakeLinkTo(OnMergeIn);
					OnBr->GetElsePin()->MakeLinkTo(OnMergeIn);
					OExec = FindPinCI(OnMerge, UEdGraphSchema_K2::PN_Then.ToString(), EGPD_Output);

					auto ReadTune = [&](const TCHAR* Row) -> UEdGraphPin* {
						UK2Node_CallFunction* R = MakeModApiCall(Graph, ModApiClass, TEXT("ReadDataTableValue"), ApiPin, SelfPin);
						Schema->TrySetDefaultValue(*FindPinCI(R, TEXT("datatableName"), EGPD_Input), TEXT("SystemTunes"));
						Schema->TrySetDefaultValue(*FindPinCI(R, TEXT("rowId"), EGPD_Input), Row);
						Schema->TrySetDefaultValue(*FindPinCI(R, TEXT("ColumnName"), EGPD_Input), TEXT("FloatValue"));
						LinkExec(OExec, R);
						return FindPinCI(R, TEXT("ReturnValue"), EGPD_Output);
					};
					UEdGraphPin* TFirst = ReadTune(TEXT("shipPirates_firstDay"));
					UEdGraphPin* TInt = ReadTune(TEXT("shipPirates_interval"));
					UEdGraphPin* TVar = ReadTune(TEXT("shipPirates_varianceRange"));
					UEdGraphPin* TTime = ReadTune(TEXT("shipPirates_timeOfDay"));
					EmitLogPin(Graph, Schema, ModApiClass, OExec, ApiPin, SelfPin, TEXT("[RoyalClaws] SeaProbe pirates: "),
						MakeLine({ { TEXT("option="), FindPinCI(ReadOpt, TEXT("ReturnValue"), EGPD_Output) },
							{ TEXT(" firstDay="), TFirst }, { TEXT(" interval="), TInt }, { TEXT(" variance="), TVar }, { TEXT(" timeOfDay="), TTime } }));
				}


				// --- Probe 3: colony clock and stats, naval map rendering, test gift delivery ---
				{
					// AArcoSystems, cast for member calls.
					UK2Node_CallFunction* GetSys3 = MakeCall(Graph, UGameplayStatics::StaticClass()->FindFunctionByName(TEXT("GetActorOfClass")));
					Schema->TryCreateConnection(SelfPin, FindPinCI(GetSys3, TEXT("WorldContextObject"), EGPD_Input));
					FindPinCI(GetSys3, TEXT("ActorClass"), EGPD_Input)->DefaultObject = ArcoSystemsClass;
					if (GetSys3->FindPin(UEdGraphSchema_K2::PN_Execute)) LinkExec(OExec, GetSys3);
					UK2Node_DynamicCast* CastSys3 = NewObject<UK2Node_DynamicCast>(Graph);
					CastSys3->TargetType = ArcoSystemsClass;
					Graph->AddNode(CastSys3, false, false);
					CastSys3->CreateNewGuid();
					CastSys3->PostPlacedNewNode();
					CastSys3->SetPurity(false);
					CastSys3->AllocateDefaultPins();
					Schema->TryCreateConnection(FindPinCI(GetSys3, TEXT("ReturnValue"), EGPD_Output), FindPinCI(CastSys3, UEdGraphSchema_K2::PN_ObjectToCast.ToString(), EGPD_Input));
					OExec->MakeLinkTo(FindPinCI(CastSys3, UEdGraphSchema_K2::PN_Execute.ToString(), EGPD_Input));
					UEdGraphPin* NoSysExec = FindPinCI(CastSys3, UEdGraphSchema_K2::PN_CastFailed.ToString(), EGPD_Output);
					EmitLog(Graph, Schema, ModApiClass, NoSysExec, ApiPin, SelfPin, TEXT("[RoyalClaws] SeaProbe colony: no ArcoSystems actor"));
					UEdGraphPin* CExec = FindPinCI(CastSys3, UEdGraphSchema_K2::PN_CastSucceeded.ToString(), EGPD_Output);
					UEdGraphPin* SysPin3 = nullptr;
					for (UEdGraphPin* P : CastSys3->Pins)
					{
						if (P && P->Direction == EGPD_Output && P->PinType.PinCategory == UEdGraphSchema_K2::PC_Object) { SysPin3 = P; break; }
					}
					check(SysPin3);

					// Call an AArcoSystems UFUNCTION by name: self or world-context pins get wired, a name/string
					// parameter gets Arg. The build log lists each function's parameters so later probes know them.
					auto ArcoCall = [&](const TCHAR* FnName, const TCHAR* Arg) -> UEdGraphPin* {
						UFunction* Fn = ArcoSystemsClass->FindFunctionByName(FnName);
						if (!Fn)
						{
							UE_LOG(LogRoyalClawsBuild, Warning, TEXT("[SeaProbe] AArcoSystems::%s not found"), FnName);
							return nullptr;
						}
						FString Sig;
						for (TFieldIterator<FProperty> It(Fn); It; ++It)
						{
							Sig += FString::Printf(TEXT("%s%s:%s "), It->HasAnyPropertyFlags(CPF_ReturnParm) ? TEXT("->") : TEXT(""), *It->GetName(), *It->GetCPPType());
						}
						UE_LOG(LogRoyalClawsBuild, Display, TEXT("[SeaProbe] AArcoSystems::%s static=%d %s"), FnName, Fn->HasAnyFunctionFlags(FUNC_Static) ? 1 : 0, *Sig);
						UK2Node_CallFunction* C = MakeCall(Graph, Fn);
						for (UEdGraphPin* P : C->Pins)
						{
							if (!P || P->Direction != EGPD_Input || P->PinType.PinCategory == UEdGraphSchema_K2::PC_Exec) continue;
							if (P->PinName == UEdGraphSchema_K2::PN_Self) { Schema->TryCreateConnection(SysPin3, P); continue; }
							const FString PN = P->PinName.ToString();
							if (P->PinType.PinCategory == UEdGraphSchema_K2::PC_Object && (PN.Contains(TEXT("World")) || PN.Contains(TEXT("Context")) || PN.Contains(TEXT("wc"))))
							{
								Schema->TryCreateConnection(SelfPin, P);
								continue;
							}
							if (Arg && (P->PinType.PinCategory == UEdGraphSchema_K2::PC_Name || P->PinType.PinCategory == UEdGraphSchema_K2::PC_String))
							{
								Schema->TrySetDefaultValue(*P, Arg);
							}
						}
						if (C->FindPin(UEdGraphSchema_K2::PN_Execute)) LinkExec(CExec, C);
						UEdGraphPin* Ret = C->FindPin(UEdGraphSchema_K2::PN_ReturnValue, EGPD_Output);
						if (!Ret)
						{
							for (UEdGraphPin* P : C->Pins)
							{
								if (P && P->Direction == EGPD_Output && P->PinType.PinCategory != UEdGraphSchema_K2::PC_Exec) { Ret = P; break; }
							}
						}
						return Ret;
					};
					UEdGraphPin* PDays = ArcoCall(TEXT("GetDaysUntilTaxDay"), nullptr);
					UEdGraphPin* PPhase = ArcoCall(TEXT("CurrentPhase"), nullptr);
					UEdGraphPin* PPlay = ArcoCall(TEXT("GetTotalPlaySeconds"), nullptr);
					UEdGraphPin* PPop = ArcoCall(TEXT("GetPopulationTotal"), nullptr);
					UEdGraphPin* PDebt = ArcoCall(TEXT("GetTotalDebt"), nullptr);
					UEdGraphPin* PPlanks = ArcoCall(TEXT("GetResourceValue"), TEXT("planks"));
					UEdGraphPin* PGold = ArcoCall(TEXT("GetResourceValue"), TEXT("goldbar"));
					UEdGraphPin* PAlert = ArcoCall(TEXT("IsColonyOnHighAlert"), nullptr);
					EmitLogPin(Graph, Schema, ModApiClass, CExec, ApiPin, SelfPin, TEXT("[RoyalClaws] SeaProbe colony: "),
						MakeLine({ { TEXT("daysToTax="), PDays }, { TEXT(" phase="), PPhase }, { TEXT(" playSecs="), PPlay },
							{ TEXT(" pop="), PPop }, { TEXT(" debt="), PDebt }, { TEXT(" planks="), PPlanks }, { TEXT(" goldbar="), PGold },
							{ TEXT(" highAlert="), PAlert } }));

					// Naval map: is its actor (and our marker) being drawn? Logged every pass; compare map open vs closed.
					UClass* NauticalMapClass = nullptr;
					for (TObjectIterator<UClass> It; It; ++It) { if (It->GetName() == TEXT("NauticalMap")) { NauticalMapClass = *It; break; } }
					UFunction* RecentFn = AActor::StaticClass()->FindFunctionByName(TEXT("WasRecentlyRendered"));
					if (NauticalMapClass && RecentFn)
					{
						UK2Node_CallFunction* GetMap = MakeCall(Graph, UGameplayStatics::StaticClass()->FindFunctionByName(TEXT("GetActorOfClass")));
						Schema->TryCreateConnection(SelfPin, FindPinCI(GetMap, TEXT("WorldContextObject"), EGPD_Input));
						FindPinCI(GetMap, TEXT("ActorClass"), EGPD_Input)->DefaultObject = NauticalMapClass;
						if (GetMap->FindPin(UEdGraphSchema_K2::PN_Execute)) LinkExec(CExec, GetMap);
						UEdGraphPin* MapPin = FindPinCI(GetMap, TEXT("ReturnValue"), EGPD_Output);
						auto Recent = [&](UEdGraphPin* ActorPin) -> UEdGraphPin* {
							UK2Node_CallFunction* R = MakeCall(Graph, RecentFn);
							Schema->TryCreateConnection(ActorPin, FindPinCI(R, UEdGraphSchema_K2::PN_Self.ToString(), EGPD_Input));
							Schema->TrySetDefaultValue(*FindPinCI(R, TEXT("Tolerance"), EGPD_Input), TEXT("0.5"));
							UK2Node_CallFunction* B = MakeCall(Graph, UKismetStringLibrary::StaticClass()->FindFunctionByName(TEXT("Conv_BoolToString")));
							Schema->TryCreateConnection(FindPinCI(R, TEXT("ReturnValue"), EGPD_Output), FindPinCI(B, TEXT("InBool"), EGPD_Input));
							return FindPinCI(B, TEXT("ReturnValue"), EGPD_Output);
						};
						UK2Node_CallFunction* MapComps = MakeCall(Graph, AActor::StaticClass()->FindFunctionByName(TEXT("K2_GetComponentsByClass")));
						Schema->TryCreateConnection(MapPin, FindPinCI(MapComps, UEdGraphSchema_K2::PN_Self.ToString(), EGPD_Input));
						FindPinCI(MapComps, TEXT("ComponentClass"), EGPD_Input)->DefaultObject = UPrimitiveComponent::StaticClass();
						if (MapComps->FindPin(UEdGraphSchema_K2::PN_Execute)) LinkExec(CExec, MapComps);
						UK2Node_CallArrayFunction* CompLen = MakeArrayFn(TEXT("Array_Length"));
						Schema->TryCreateConnection(FindPinCI(MapComps, TEXT("ReturnValue"), EGPD_Output), FindPinCI(CompLen, TEXT("TargetArray"), EGPD_Input));
						UK2Node_CallFunction* MapName = MakeCall(Graph, UKismetSystemLibrary::StaticClass()->FindFunctionByName(TEXT("GetObjectName")));
						Schema->TryCreateConnection(MapPin, FindPinCI(MapName, TEXT("Object"), EGPD_Input));
						EmitLogPin(Graph, Schema, ModApiClass, CExec, ApiPin, SelfPin, TEXT("[RoyalClaws] SeaProbe map: "),
							MakeLine({ { TEXT("actor="), FindPinCI(MapName, TEXT("ReturnValue"), EGPD_Output) },
								{ TEXT(" primComps="), FindPinCI(CompLen, TEXT("ReturnValue"), EGPD_Output) },
								{ TEXT(" mapRendered="), Recent(MapPin) },
								{ TEXT(" markerRendered="), Recent(SelfPin) } }));
					}
					else
					{
						UE_LOG(LogRoyalClawsBuild, Warning, TEXT("[SeaProbe] NauticalMap class or WasRecentlyRendered missing (map=%p fn=%p)"), NauticalMapClass, RecentFn);
					}

					// Test gift: with option RoyalClaws-SeaProbeGift On, call IssueLogisticsDelivery once per session
					// (10 planks, main dock to main dock) and log its result.
					UFunction* DockFn = ArcoSystemsClass->FindFunctionByName(TEXT("GetPrimaryDockActor"));
					UFunction* DeliverFn = ModApiClass->FindFunctionByName(TEXT("IssueLogisticsDelivery"));
					if (DockFn && DeliverFn)
					{
						UK2Node_CallFunction* ReadGift = MakeModApiCall(Graph, ModApiClass, TEXT("ReadModOptionValue"), ApiPin, SelfPin);
						Schema->TrySetDefaultValue(*FindPinCI(ReadGift, TEXT("optionId"), EGPD_Input), TEXT("RoyalClaws-SeaProbeGift"));
						Schema->TrySetDefaultValue(*FindPinCI(ReadGift, TEXT("fallbackValue"), EGPD_Input), TEXT("Off"));
						LinkExec(CExec, ReadGift);
						UK2Node_CallFunction* GiftOn = MakeCall(Graph, UKismetStringLibrary::StaticClass()->FindFunctionByName(TEXT("EqualEqual_StrStr")));
						Schema->TryCreateConnection(FindPinCI(ReadGift, TEXT("ReturnValue"), EGPD_Output), FindPinCI(GiftOn, TEXT("A"), EGPD_Input));
						Schema->TrySetDefaultValue(*FindPinCI(GiftOn, TEXT("B"), EGPD_Input), TEXT("On"));
						UK2Node_CallFunction* NotDone = MakeCall(Graph, UKismetMathLibrary::StaticClass()->FindFunctionByName(TEXT("Not_PreBool")));
						Schema->TryCreateConnection(MakeVarGet(TEXT("bSeaProbeGiftDone")), FindPinCI(NotDone, TEXT("A"), EGPD_Input));
						UK2Node_CallFunction* DoGift = MakeCall(Graph, UKismetMathLibrary::StaticClass()->FindFunctionByName(TEXT("BooleanAND")));
						Schema->TryCreateConnection(FindPinCI(GiftOn, TEXT("ReturnValue"), EGPD_Output), FindPinCI(DoGift, TEXT("A"), EGPD_Input));
						Schema->TryCreateConnection(FindPinCI(NotDone, TEXT("ReturnValue"), EGPD_Output), FindPinCI(DoGift, TEXT("B"), EGPD_Input));
						UK2Node_IfThenElse* GiftBr = MakeBranch();
						Schema->TryCreateConnection(FindPinCI(DoGift, TEXT("ReturnValue"), EGPD_Output), GiftBr->GetConditionPin());
						CExec->MakeLinkTo(GiftBr->GetExecPin());
						UEdGraphPin* GExec = GiftBr->GetThenPin();
						UK2Node_VariableSet* SetDone = MakeVarSet(TEXT("bSeaProbeGiftDone"));
						Schema->TrySetDefaultValue(*FindPinCI(SetDone, TEXT("bSeaProbeGiftDone"), EGPD_Input), TEXT("true"));
						LinkExec(GExec, SetDone);
						UEdGraphPin* SavedC = CExec;
						CExec = GExec;
						UEdGraphPin* DockPin = ArcoCall(TEXT("GetPrimaryDockActor"), nullptr);
						GExec = CExec;
						CExec = SavedC;
						if (!DockPin || DockPin->PinType.PinCategory != UEdGraphSchema_K2::PC_Object)
						{
							UE_LOG(LogRoyalClawsBuild, Warning, TEXT("[SeaProbe] GetPrimaryDockActor gives no object; gift test only logs"));
							EmitLog(Graph, Schema, ModApiClass, GExec, ApiPin, SelfPin, TEXT("[RoyalClaws] SeaProbe gift: skipped, no dock object"));
						}
						else
						{
						UK2Node_CallFunction* Deliver = MakeModApiCall(Graph, ModApiClass, TEXT("IssueLogisticsDelivery"), ApiPin, SelfPin);
						FString DSig;
						for (TFieldIterator<FProperty> It(DeliverFn); It; ++It) DSig += FString::Printf(TEXT("%s:%s "), *It->GetName(), *It->GetCPPType());
						UE_LOG(LogRoyalClawsBuild, Display, TEXT("[SeaProbe] UModAPI::IssueLogisticsDelivery %s"), *DSig);
						if (DockPin)
						{
							Schema->TryCreateConnection(DockPin, FindPinCI(Deliver, TEXT("source"), EGPD_Input));
							Schema->TryCreateConnection(DockPin, FindPinCI(Deliver, TEXT("destination"), EGPD_Input));
						}
						Schema->TrySetDefaultValue(*FindPinCI(Deliver, TEXT("resource"), EGPD_Input), TEXT("planks"));
						Schema->TrySetDefaultValue(*FindPinCI(Deliver, TEXT("amount"), EGPD_Input), TEXT("10"));
						LinkExec(GExec, Deliver);
						UEdGraphPin* DRet = Deliver->FindPin(UEdGraphSchema_K2::PN_ReturnValue, EGPD_Output);
						UK2Node_CallFunction* DockName = MakeCall(Graph, UKismetSystemLibrary::StaticClass()->FindFunctionByName(TEXT("GetObjectName")));
						if (DockPin) Schema->TryCreateConnection(DockPin, FindPinCI(DockName, TEXT("Object"), EGPD_Input));
						EmitLogPin(Graph, Schema, ModApiClass, GExec, ApiPin, SelfPin, TEXT("[RoyalClaws] SeaProbe gift: "),
							MakeLine({ { TEXT("dock="), FindPinCI(DockName, TEXT("ReturnValue"), EGPD_Output) }, { TEXT(" issued="), DRet } }));
						}
						UK2Node_VariableSet* GiftMerge = MakeMergeSink();
						UEdGraphPin* GiftMergeIn = FindPinCI(GiftMerge, UEdGraphSchema_K2::PN_Execute.ToString(), EGPD_Input);
						GExec->MakeLinkTo(GiftMergeIn);
						GiftBr->GetElsePin()->MakeLinkTo(GiftMergeIn);
						CExec = FindPinCI(GiftMerge, UEdGraphSchema_K2::PN_Then.ToString(), EGPD_Output);
					}
					else
					{
						UE_LOG(LogRoyalClawsBuild, Warning, TEXT("[SeaProbe] GetPrimaryDockActor or IssueLogisticsDelivery missing (dock=%p deliver=%p)"), DockFn, DeliverFn);
					}
					UK2Node_VariableSet* SysMerge = MakeMergeSink();
					UEdGraphPin* SysMergeIn = FindPinCI(SysMerge, UEdGraphSchema_K2::PN_Execute.ToString(), EGPD_Input);
					CExec->MakeLinkTo(SysMergeIn);
					NoSysExec->MakeLinkTo(SysMergeIn);
					OExec = FindPinCI(SysMerge, UEdGraphSchema_K2::PN_Then.ToString(), EGPD_Output);
				}

				// Marker onto the chosen player ship's cell.
				if (bSeaProbeMarker)
				{
					UK2Node_IfThenElse* SetBr = MakeBranch();
					Schema->TryCreateConnection(MakeVarGet(TEXT("bSeaProbeMarkerSet")), SetBr->GetConditionPin());
					OExec->MakeLinkTo(SetBr->GetExecPin());
					UEdGraphPin* MExec = SetBr->GetThenPin();
					UK2Node_CallFunction* SetLoc = MakeCall(Graph, USceneComponent::StaticClass()->FindFunctionByName(TEXT("K2_SetWorldLocation")));
					Schema->TryCreateConnection(MakeVarGet(TEXT("SeaProbeMarker")), FindPinCI(SetLoc, UEdGraphSchema_K2::PN_Self.ToString(), EGPD_Input));
					Schema->TryCreateConnection(MakeVarGet(TEXT("SeaProbeMarkerLoc")), FindPinCI(SetLoc, TEXT("NewLocation"), EGPD_Input));
					Schema->TrySetDefaultValue(*FindPinCI(SetLoc, TEXT("bTeleport"), EGPD_Input), TEXT("true"));
					LinkExec(MExec, SetLoc);
					UK2Node_CallFunction* Show = MakeCall(Graph, USceneComponent::StaticClass()->FindFunctionByName(TEXT("SetHiddenInGame")));
					Schema->TryCreateConnection(MakeVarGet(TEXT("SeaProbeMarker")), FindPinCI(Show, UEdGraphSchema_K2::PN_Self.ToString(), EGPD_Input));
					Schema->TrySetDefaultValue(*FindPinCI(Show, TEXT("NewHidden"), EGPD_Input), TEXT("false"));
					LinkExec(MExec, Show);
					UK2Node_CallFunction* GetVis = MakeCall(Graph, USceneComponent::StaticClass()->FindFunctionByName(TEXT("IsVisible")));
					Schema->TryCreateConnection(MakeVarGet(TEXT("SeaProbeMarker")), FindPinCI(GetVis, UEdGraphSchema_K2::PN_Self.ToString(), EGPD_Input));
					UK2Node_CallFunction* VisStr = MakeCall(Graph, UKismetStringLibrary::StaticClass()->FindFunctionByName(TEXT("Conv_BoolToString")));
					Schema->TryCreateConnection(FindPinCI(GetVis, TEXT("ReturnValue"), EGPD_Output), FindPinCI(VisStr, TEXT("InBool"), EGPD_Input));
					UK2Node_CallFunction* GetWLoc = MakeCall(Graph, USceneComponent::StaticClass()->FindFunctionByName(TEXT("K2_GetComponentLocation")));
					Schema->TryCreateConnection(MakeVarGet(TEXT("SeaProbeMarker")), FindPinCI(GetWLoc, UEdGraphSchema_K2::PN_Self.ToString(), EGPD_Input));
					EmitLogPin(Graph, Schema, ModApiClass, MExec, ApiPin, SelfPin, TEXT("[RoyalClaws] SeaProbe marker "),
						MakeLine({ { TEXT("on="), MakeVarGet(TEXT("SeaProbeMarkerName")) }, { TEXT(" target="), MakeVarGet(TEXT("SeaProbeMarkerLoc")) },
							{ TEXT(" actual="), FindPinCI(GetWLoc, TEXT("ReturnValue"), EGPD_Output) },
							{ TEXT(" visible="), FindPinCI(VisStr, TEXT("ReturnValue"), EGPD_Output) } }));
					UEdGraphPin* NoExec = SetBr->GetElsePin();
					EmitLog(Graph, Schema, ModApiClass, NoExec, ApiPin, SelfPin, TEXT("[RoyalClaws] SeaProbe marker: no player ship found"));
				}
			}
		}

		// --- Wire SeaProbe4 (probe 4, test build only; own 30 s timer started in BeginPlay) ---
		// modlog lines "[RoyalClaws] SeaProbe4 ...": day phase as text, GetResourceValue for every value context,
		// AArcoSystems info structs, the naval tool actor and camera (map open?), islands with their hidden state
		// (known/undiscovered, faction, trade wants), player ship state, building kinds and house count, and the
		// onLogisticsWorkerIdle event (with the Gift Delivery option On, one test delivery from inside it).
		// Optional: if BP_MapLoad does not compile with these nodes, Main removes them (Probe4Nodes) and builds on.
		{
			const int32 P4Start = Graph->Nodes.Num();
			UEdGraphPin* QExec = FindPinCI(SeaProbe4Evt, UEdGraphSchema_K2::PN_Then.ToString(), EGPD_Output);
			UEdGraphPin* SelfPin = nullptr;
			UEdGraphPin* ApiPin = nullptr;
			EmitGetModApi(Graph, ModApiClass, QExec, SelfPin, ApiPin);

			auto FindClassByName = [](const TCHAR* Name, UClass* MustBeA) -> UClass* {
				for (TObjectIterator<UClass> It; It; ++It)
				{
					if (It->GetName() == Name && (!MustBeA || It->IsChildOf(MustBeA))) return *It;
				}
				return nullptr;
			};
			auto Lit = [&](const FString& S) -> UEdGraphPin* {
				UK2Node_CallFunction* C = MakeCall(Graph, UKismetStringLibrary::StaticClass()->FindFunctionByName(TEXT("Concat_StrStr")));
				Schema->TrySetDefaultValue(*FindPinCI(C, TEXT("A"), EGPD_Input), S);
				return FindPinCI(C, TEXT("ReturnValue"), EGPD_Output);
			};
			auto Cat = [&](UEdGraphPin* A, UEdGraphPin* B) -> UEdGraphPin* {
				UK2Node_CallFunction* C = MakeCall(Graph, UKismetStringLibrary::StaticClass()->FindFunctionByName(TEXT("Concat_StrStr")));
				Schema->TryCreateConnection(A, FindPinCI(C, TEXT("A"), EGPD_Input));
				Schema->TryCreateConnection(B, FindPinCI(C, TEXT("B"), EGPD_Input));
				return FindPinCI(C, TEXT("ReturnValue"), EGPD_Output);
			};
			// Any pin as text: scalars, enums (by name), objects (by name), arrays (length), structs (broken into
			// their Blueprint-visible members, two levels deep).
			TFunction<UEdGraphPin*(UEdGraphPin*, int32)> ToStr4;
			ToStr4 = [&](UEdGraphPin* P, int32 Depth) -> UEdGraphPin* {
				if (!P) return Lit(TEXT("null"));
				const FEdGraphPinType T = P->PinType;
				if (T.IsArray())
				{
					UK2Node_CallArrayFunction* Len = MakeArrayFn(TEXT("Array_Length"));
					if (!Schema->TryCreateConnection(P, FindPinCI(Len, TEXT("TargetArray"), EGPD_Input))) return Lit(TEXT("[?]"));
					UK2Node_CallFunction* I2S = MakeCall(Graph, UKismetStringLibrary::StaticClass()->FindFunctionByName(TEXT("Conv_IntToString")));
					Schema->TryCreateConnection(FindPinCI(Len, TEXT("ReturnValue"), EGPD_Output), FindPinCI(I2S, TEXT("InInt"), EGPD_Input));
					return Cat(Cat(Lit(TEXT("[")), FindPinCI(I2S, TEXT("ReturnValue"), EGPD_Output)), Lit(TEXT("]")));
				}
				if (T.IsSet() || T.IsMap()) return Lit(TEXT("{set/map}"));
				const FName C = T.PinCategory;
				auto Conv = [&](UClass* Lib, const TCHAR* Fn, const TCHAR* Arg) -> UEdGraphPin* {
					UFunction* F = Lib->FindFunctionByName(Fn);
					if (!F) return Lit(TEXT("?"));
					UK2Node_CallFunction* N = MakeCall(Graph, F);
					if (!Schema->TryCreateConnection(P, FindPinCI(N, Arg, EGPD_Input))) return Lit(TEXT("?"));
					return FindPinCI(N, TEXT("ReturnValue"), EGPD_Output);
				};
				UEnum* AsEnum = Cast<UEnum>(T.PinSubCategoryObject.Get());
				if (C == UEdGraphSchema_K2::PC_String) return P;
				if (C == UEdGraphSchema_K2::PC_Text) return Conv(UKismetTextLibrary::StaticClass(), TEXT("Conv_TextToString"), TEXT("InText"));
				if (C == UEdGraphSchema_K2::PC_Name) return Conv(UKismetStringLibrary::StaticClass(), TEXT("Conv_NameToString"), TEXT("InName"));
				if (C == UEdGraphSchema_K2::PC_Int) return Conv(UKismetStringLibrary::StaticClass(), TEXT("Conv_IntToString"), TEXT("InInt"));
				if (C == UEdGraphSchema_K2::PC_Int64) return Conv(UKismetStringLibrary::StaticClass(), TEXT("Conv_Int64ToString"), TEXT("InInt"));
				if (C == UEdGraphSchema_K2::PC_Real) return Conv(UKismetStringLibrary::StaticClass(), TEXT("Conv_DoubleToString"), TEXT("InDouble"));
				if (C == UEdGraphSchema_K2::PC_Boolean) return Conv(UKismetStringLibrary::StaticClass(), TEXT("Conv_BoolToString"), TEXT("InBool"));
				if ((C == UEdGraphSchema_K2::PC_Byte || C == UEdGraphSchema_K2::PC_Enum) && AsEnum)
				{
					UFunction* F = UKismetNodeHelperLibrary::StaticClass()->FindFunctionByName(TEXT("GetEnumeratorNameAsString"));
					if (!F) return Lit(TEXT("?enum"));
					UK2Node_CallFunction* N = MakeCall(Graph, F);
					if (UEdGraphPin* EP = FindPinCI(N, TEXT("Enum"), EGPD_Input)) EP->DefaultObject = AsEnum;
					if (!Schema->TryCreateConnection(P, FindPinCI(N, TEXT("EnumeratorValue"), EGPD_Input)))
					{
						UE_LOG(LogRoyalClawsBuild, Warning, TEXT("[SeaProbe4] enum %s pin %s would not convert"), *AsEnum->GetName(), *P->PinName.ToString());
						return Lit(TEXT("?enum"));
					}
					return FindPinCI(N, TEXT("ReturnValue"), EGPD_Output);
				}
				if (C == UEdGraphSchema_K2::PC_Byte) return Conv(UKismetStringLibrary::StaticClass(), TEXT("Conv_ByteToString"), TEXT("InByte"));
				if (C == UEdGraphSchema_K2::PC_Object) return Conv(UKismetSystemLibrary::StaticClass(), TEXT("GetObjectName"), TEXT("Object"));
				if (C == UEdGraphSchema_K2::PC_Class) return Conv(UKismetSystemLibrary::StaticClass(), TEXT("GetClassDisplayName"), TEXT("Class"));
				if (C == UEdGraphSchema_K2::PC_Struct)
				{
					UScriptStruct* S = Cast<UScriptStruct>(T.PinSubCategoryObject.Get());
					if (S == TBaseStructure<FVector>::Get()) return Conv(UKismetStringLibrary::StaticClass(), TEXT("Conv_VectorToString"), TEXT("InVec"));
					if (!S || Depth > 1 || S->HasMetaData(TEXT("HasNativeBreak")) || !UEdGraphSchema_K2::IsAllowableBlueprintVariableType(S, false))
					{
						return Lit(FString::Printf(TEXT("<%s>"), S ? *S->GetName() : TEXT("?")));
					}
					UK2Node_BreakStruct* BN = NewObject<UK2Node_BreakStruct>(Graph);
					BN->StructType = S;
					Graph->AddNode(BN, false, false);
					BN->CreateNewGuid();
					BN->PostPlacedNewNode();
					BN->AllocateDefaultPins();
					UEdGraphPin* In = nullptr;
					for (UEdGraphPin* BPin : BN->Pins) { if (BPin && BPin->Direction == EGPD_Input && BPin->PinType.PinCategory != UEdGraphSchema_K2::PC_Exec) { In = BPin; break; } }
					if (!In || !Schema->TryCreateConnection(P, In)) return Lit(FString::Printf(TEXT("<%s nobreak>"), *S->GetName()));
					UEdGraphPin* Line = Lit(TEXT("{"));
					int32 Shown = 0;
					TArray<UEdGraphPin*> Outs;
					for (UEdGraphPin* Out : BN->Pins) { if (Out && Out->Direction == EGPD_Output && !Out->bHidden) Outs.Add(Out); }
					for (UEdGraphPin* Out : Outs)
					{
						if (++Shown > 24) { Line = Cat(Line, Lit(TEXT(" ..."))); break; }
						Line = Cat(Line, Lit(FString::Printf(TEXT("%s%s="), Shown > 1 ? TEXT(" ") : TEXT(""), *Out->PinName.ToString())));
						Line = Cat(Line, ToStr4(Out, Depth + 1));
					}
					return Cat(Line, Lit(TEXT("}")));
				}
				return Lit(FString::Printf(TEXT("?%s"), *C.ToString()));
			};
			auto Fn = [&](UClass* Lib, const TCHAR* Name) -> UK2Node_CallFunction* {
				UFunction* F = Lib->FindFunctionByName(Name);
				check(F);
				return MakeCall(Graph, F);
			};
			auto PureCast = [&](UEdGraphPin* Obj, UClass* To) -> UEdGraphPin* {
				UK2Node_DynamicCast* C = NewObject<UK2Node_DynamicCast>(Graph);
				C->TargetType = To;
				Graph->AddNode(C, false, false);
				C->CreateNewGuid();
				C->PostPlacedNewNode();
				C->SetPurity(true);
				C->AllocateDefaultPins();
				Schema->TryCreateConnection(Obj, FindPinCI(C, UEdGraphSchema_K2::PN_ObjectToCast.ToString(), EGPD_Input));
				for (UEdGraphPin* P : C->Pins) { if (P && P->Direction == EGPD_Output && P->PinType.PinCategory == UEdGraphSchema_K2::PC_Object) return P; }
				return nullptr;
			};
			// Open a hidden native property (and its struct's members) to Blueprint reads: the same flag trick as
			// m_pendingMailNotifs. Only members Blueprint has a pin type for are opened.
			TSet<UScriptStruct*> OpenedStructs;
			TFunction<void(UScriptStruct*, int32)> OpenStruct;
			OpenStruct = [&](UScriptStruct* S, int32 Depth) {
				if (!S || OpenedStructs.Contains(S) || Depth > 2) return;
				OpenedStructs.Add(S);
				S->SetMetaData(TEXT("BlueprintType"), TEXT("true"));
				FString Members;
				for (TFieldIterator<FProperty> It(S); It; ++It)
				{
					FEdGraphPinType PT;
					const bool bOk = Schema->ConvertPropertyToPinType(*It, PT);
					Members += FString::Printf(TEXT("%s:%s%s "), *It->GetName(), *It->GetCPPType(), bOk ? TEXT("") : TEXT("(no pin)"));
					if (!bOk) continue;
					It->SetPropertyFlags(CPF_BlueprintVisible | CPF_BlueprintReadOnly | CPF_NativeAccessSpecifierPublic);
					It->ClearPropertyFlags(CPF_NativeAccessSpecifierPrivate | CPF_NativeAccessSpecifierProtected);
					It->SetMetaData(TEXT("AllowPrivateAccess"), TEXT("true"));
					if (FStructProperty* SP = CastField<FStructProperty>(*It)) OpenStruct(SP->Struct, Depth + 1);
					if (FArrayProperty* AP = CastField<FArrayProperty>(*It)) { if (FStructProperty* ISP = CastField<FStructProperty>(AP->Inner)) OpenStruct(ISP->Struct, Depth + 1); }
				}
				UE_LOG(LogRoyalClawsBuild, Display, TEXT("[SeaProbe4] struct %s: %s"), *S->GetName(), *Members);
			};
			auto OpenProp = [&](UClass* Owner, const TCHAR* Name) -> FProperty* {
				FProperty* P = Owner ? FindFProperty<FProperty>(Owner, Name) : nullptr;
				if (!P)
				{
					UE_LOG(LogRoyalClawsBuild, Warning, TEXT("[SeaProbe4] %s.%s not found"), Owner ? *Owner->GetName() : TEXT("?"), Name);
					return nullptr;
				}
				FEdGraphPinType PT;
				if (!Schema->ConvertPropertyToPinType(P, PT))
				{
					UE_LOG(LogRoyalClawsBuild, Warning, TEXT("[SeaProbe4] %s.%s (%s) has no Blueprint pin type"), *Owner->GetName(), Name, *P->GetCPPType());
					return nullptr;
				}
				UE_LOG(LogRoyalClawsBuild, Display, TEXT("[SeaProbe4] open %s.%s (%s) visible=%d ro=%d"), *Owner->GetName(), Name, *P->GetCPPType(),
					P->HasAnyPropertyFlags(CPF_BlueprintVisible) ? 1 : 0, P->HasAnyPropertyFlags(CPF_BlueprintReadOnly) ? 1 : 0);
				P->SetPropertyFlags(CPF_BlueprintVisible | CPF_BlueprintReadOnly | CPF_NativeAccessSpecifierPublic);
				P->ClearPropertyFlags(CPF_NativeAccessSpecifierPrivate | CPF_NativeAccessSpecifierProtected);
				P->SetMetaData(TEXT("AllowPrivateAccess"), TEXT("true"));
				if (FStructProperty* SP = CastField<FStructProperty>(P)) OpenStruct(SP->Struct, 0);
				return P;
			};
			auto GetMember = [&](UClass* Owner, FProperty* Prop, UEdGraphPin* TargetObj) -> UEdGraphPin* {
				UK2Node_VariableGet* N = NewObject<UK2Node_VariableGet>(Graph);
				N->VariableReference.SetExternalMember(Prop->GetFName(), Owner);
				Graph->AddNode(N, false, false);
				N->CreateNewGuid();
				N->PostPlacedNewNode();
				N->AllocateDefaultPins();
				if (UEdGraphPin* Self = N->FindPin(UEdGraphSchema_K2::PN_Self, EGPD_Input)) Schema->TryCreateConnection(TargetObj, Self);
				return N->FindPin(Prop->GetFName(), EGPD_Output);
			};
			auto BranchMerge = [&](UEdGraphPin*& Exec, UEdGraphPin* Cond, TFunctionRef<void(UEdGraphPin*&)> Body) {
				UK2Node_IfThenElse* Br = MakeBranch();
				Schema->TryCreateConnection(Cond, Br->GetConditionPin());
				Exec->MakeLinkTo(Br->GetExecPin());
				UEdGraphPin* T = Br->GetThenPin();
				Body(T);
				UK2Node_VariableSet* M = MakeMergeSink();
				UEdGraphPin* MIn = FindPinCI(M, UEdGraphSchema_K2::PN_Execute.ToString(), EGPD_Input);
				T->MakeLinkTo(MIn);
				Br->GetElsePin()->MakeLinkTo(MIn);
				Exec = FindPinCI(M, UEdGraphSchema_K2::PN_Then.ToString(), EGPD_Output);
			};
			auto IncVar = [&](UEdGraphPin*& Exec, const TCHAR* Var) {
				UK2Node_CallFunction* Add = Fn(UKismetMathLibrary::StaticClass(), TEXT("Add_IntInt"));
				Schema->TryCreateConnection(MakeVarGet(Var), FindPinCI(Add, TEXT("A"), EGPD_Input));
				Schema->TrySetDefaultValue(*FindPinCI(Add, TEXT("B"), EGPD_Input), TEXT("1"));
				UK2Node_VariableSet* S = MakeVarSet(Var);
				Schema->TryCreateConnection(FindPinCI(Add, TEXT("ReturnValue"), EGPD_Output), FindPinCI(S, Var, EGPD_Input));
				LinkExec(Exec, S);
			};
			auto SetBool = [&](UEdGraphPin*& Exec, const TCHAR* Var, bool bValue) {
				UK2Node_VariableSet* S = MakeVarSet(Var);
				Schema->TrySetDefaultValue(*FindPinCI(S, Var, EGPD_Input), bValue ? TEXT("true") : TEXT("false"));
				LinkExec(Exec, S);
			};
			auto NotVar = [&](const TCHAR* Var) -> UEdGraphPin* {
				UK2Node_CallFunction* N = Fn(UKismetMathLibrary::StaticClass(), TEXT("Not_PreBool"));
				Schema->TryCreateConnection(MakeVarGet(Var), FindPinCI(N, TEXT("A"), EGPD_Input));
				return FindPinCI(N, TEXT("ReturnValue"), EGPD_Output);
			};
			auto Log4 = [&](UEdGraphPin*& Exec, const FString& Prefix, UEdGraphPin* Line) {
				EmitLogPin(Graph, Schema, ModApiClass, Exec, ApiPin, SelfPin, FString(TEXT("[RoyalClaws] SeaProbe4 ")) + Prefix, Line);
			};
			auto GetAll = [&](UEdGraphPin*& Exec, UClass* Cls, const TCHAR* ArrVar) {
				UK2Node_CallFunction* G = Fn(UGameplayStatics::StaticClass(), TEXT("GetAllActorsOfClass"));
				Schema->TryCreateConnection(SelfPin, FindPinCI(G, TEXT("WorldContextObject"), EGPD_Input));
				FindPinCI(G, TEXT("ActorClass"), EGPD_Input)->DefaultObject = Cls;
				LinkExec(Exec, G);
				UK2Node_VariableSet* S = MakeVarSet(ArrVar);
				Schema->TryCreateConnection(FindPinCI(G, TEXT("OutActors"), EGPD_Output), FindPinCI(S, ArrVar, EGPD_Input));
				LinkExec(Exec, S);
			};
			auto ClassName = [&](UEdGraphPin* Obj) -> UEdGraphPin* {
				UK2Node_CallFunction* GC = Fn(UGameplayStatics::StaticClass(), TEXT("GetObjectClass"));
				Schema->TryCreateConnection(Obj, FindPinCI(GC, TEXT("Object"), EGPD_Input));
				UK2Node_CallFunction* CN = Fn(UKismetSystemLibrary::StaticClass(), TEXT("GetClassDisplayName"));
				Schema->TryCreateConnection(FindPinCI(GC, TEXT("ReturnValue"), EGPD_Output), FindPinCI(CN, TEXT("Class"), EGPD_Input));
				return FindPinCI(CN, TEXT("ReturnValue"), EGPD_Output);
			};
			auto ObjName = [&](UEdGraphPin* Obj) -> UEdGraphPin* {
				UK2Node_CallFunction* N = Fn(UKismetSystemLibrary::StaticClass(), TEXT("GetObjectName"));
				Schema->TryCreateConnection(Obj, FindPinCI(N, TEXT("Object"), EGPD_Input));
				return FindPinCI(N, TEXT("ReturnValue"), EGPD_Output);
			};

			IncVar(QExec, TEXT("SeaProbe4Pass"));
			UEdGraphPin* PassStr = ToStr4(MakeVarGet(TEXT("SeaProbe4Pass")), 0);

			// Bind onLogisticsWorkerIdle once per session.
			FMulticastDelegateProperty* IdleProp = FindFProperty<FMulticastDelegateProperty>(ModApiClass, TEXT("onLogisticsWorkerIdle"));
			UE_LOG(LogRoyalClawsBuild, Display, TEXT("[SeaProbe4] onLogisticsWorkerIdle=%s handler=%s"), IdleProp ? TEXT("found") : TEXT("missing"), SeaProbeIdleEvt ? TEXT("yes") : TEXT("no"));
			if (IdleProp && SeaProbeIdleEvt)
			{
				BranchMerge(QExec, NotVar(TEXT("bSeaProbe4Bound")), [&](UEdGraphPin*& BExec) {
					UK2Node_AddDelegate* AddDel = NewObject<UK2Node_AddDelegate>(Graph);
					AddDel->SetFromProperty(IdleProp, false, ModApiClass);
					Graph->AddNode(AddDel, false, false);
					AddDel->CreateNewGuid();
					AddDel->PostPlacedNewNode();
					AddDel->AllocateDefaultPins();
					Schema->TryCreateConnection(ApiPin, FindPinCI(AddDel, UEdGraphSchema_K2::PN_Self.ToString(), EGPD_Input));
					LinkExec(BExec, AddDel);
					UK2Node_CreateDelegate* CreateDel = NewObject<UK2Node_CreateDelegate>(Graph);
					Graph->AddNode(CreateDel, false, false);
					CreateDel->CreateNewGuid();
					CreateDel->PostPlacedNewNode();
					CreateDel->AllocateDefaultPins();
					Schema->TryCreateConnection(SelfPin, CreateDel->GetObjectInPin());
					Schema->TryCreateConnection(CreateDel->GetDelegateOutPin(), AddDel->GetDelegatePin());
					CreateDel->SetFunction(TEXT("SeaProbeWorkerIdle"));
					CreateDel->HandleAnyChange(true);
					SetBool(BExec, TEXT("bSeaProbe4Bound"), true);
					EmitLog(Graph, Schema, ModApiClass, BExec, ApiPin, SelfPin, TEXT("[RoyalClaws] SeaProbe4: bound onLogisticsWorkerIdle"));
				});
			}

			// AArcoSystems: day phase, resource values per context, info structs.
			if (ArcoSystemsClass)
			{
				UK2Node_CallFunction* GetSys = Fn(UGameplayStatics::StaticClass(), TEXT("GetActorOfClass"));
				Schema->TryCreateConnection(SelfPin, FindPinCI(GetSys, TEXT("WorldContextObject"), EGPD_Input));
				FindPinCI(GetSys, TEXT("ActorClass"), EGPD_Input)->DefaultObject = ArcoSystemsClass;
				if (GetSys->FindPin(UEdGraphSchema_K2::PN_Execute)) LinkExec(QExec, GetSys);
				UEdGraphPin* SysPin = PureCast(FindPinCI(GetSys, TEXT("ReturnValue"), EGPD_Output), ArcoSystemsClass);

				auto WireArco = [&](UK2Node_CallFunction* C) {
					for (UEdGraphPin* P : C->Pins)
					{
						if (!P || P->Direction != EGPD_Input || P->PinType.PinCategory == UEdGraphSchema_K2::PC_Exec) continue;
						if (P->PinName == UEdGraphSchema_K2::PN_Self) { Schema->TryCreateConnection(SysPin, P); continue; }
						const FString PN = P->PinName.ToString();
						if (P->PinType.PinCategory == UEdGraphSchema_K2::PC_Object && (PN.Contains(TEXT("World")) || PN.Contains(TEXT("Context")) || PN.Equals(TEXT("wc"), ESearchCase::IgnoreCase)))
						{
							Schema->TryCreateConnection(SelfPin, P);
						}
					}
					if (C->FindPin(UEdGraphSchema_K2::PN_Execute)) LinkExec(QExec, C);
				};

				// Phase as text, idle events seen so far.
				if (UFunction* PhaseFn = ArcoSystemsClass->FindFunctionByName(TEXT("CurrentPhase")))
				{
					UK2Node_CallFunction* C = MakeCall(Graph, PhaseFn);
					WireArco(C);
					Log4(QExec, TEXT("pass "), Cat(Cat(PassStr, Lit(TEXT(" phase="))), Cat(ToStr4(C->FindPin(UEdGraphSchema_K2::PN_ReturnValue, EGPD_Output), 0),
						Cat(Lit(TEXT(" idleEvents=")), ToStr4(MakeVarGet(TEXT("SeaProbeIdleCount")), 0)))));
				}

				// GetResourceValue for every value context (stock count may be one of them).
				if (UFunction* ResFn = ArcoSystemsClass->FindFunctionByName(TEXT("GetResourceValue")))
				{
					UEnum* CtxEnum = nullptr;
					FString CtxPinName, ResPinName;
					for (TFieldIterator<FProperty> It(ResFn); It && It->HasAnyPropertyFlags(CPF_Parm); ++It)
					{
						if (FEnumProperty* EP = CastField<FEnumProperty>(*It)) { CtxEnum = EP->GetEnum(); CtxPinName = It->GetName(); }
						else if (FByteProperty* BPr = CastField<FByteProperty>(*It)) { if (BPr->Enum) { CtxEnum = BPr->Enum; CtxPinName = It->GetName(); } }
						else if (CastField<FNameProperty>(*It)) ResPinName = It->GetName();
					}
					UE_LOG(LogRoyalClawsBuild, Display, TEXT("[SeaProbe4] GetResourceValue ctx enum=%s values=%d"), CtxEnum ? *CtxEnum->GetName() : TEXT("none"), CtxEnum ? CtxEnum->NumEnums() : 0);
					const TCHAR* Resources[] = { TEXT("planks"), TEXT("goldbar") };
					for (const TCHAR* Res : Resources)
					{
						UEdGraphPin* Line = Lit(FString(Res) + TEXT(":"));
						const int32 NumCtx = CtxEnum ? FMath::Min(CtxEnum->NumEnums(), 16) : 1;
						for (int32 i = 0; i < NumCtx; ++i)
						{
							FString CtxName = CtxEnum ? CtxEnum->GetNameStringByIndex(i) : TEXT("default");
							if (CtxEnum && (CtxName.EndsWith(TEXT("_MAX")) || CtxName.EndsWith(TEXT("MAX")))) continue;
							UK2Node_CallFunction* C = MakeCall(Graph, ResFn);
							WireArco(C);
							if (!ResPinName.IsEmpty()) Schema->TrySetDefaultValue(*FindPinCI(C, ResPinName, EGPD_Input), Res);
							if (CtxEnum) Schema->TrySetDefaultValue(*FindPinCI(C, CtxPinName, EGPD_Input), CtxName);
							Line = Cat(Line, Cat(Lit(FString::Printf(TEXT(" %s="), *CtxName)), ToStr4(C->FindPin(UEdGraphSchema_K2::PN_ReturnValue, EGPD_Output), 0)));
						}
						Log4(QExec, TEXT("resvalue "), Line);
					}
				}

				// Info getters that take nothing but self or a world context (nothing is guessed for other inputs).
				const TCHAR* InfoFns[] = {
					TEXT("GetColonyName"), TEXT("GetPopulationSummaryInfo"), TEXT("GetStandingInfo"), TEXT("GetTaxBillEstimate"),
					TEXT("GetDebtMultiplier"), TEXT("GetResearchInfo"), TEXT("GetResearchProgress"), TEXT("GetResearchPercentage"),
					TEXT("HasResearchLabs"), TEXT("GetCurrentWeatherData"), TEXT("GetCurrentlyDockedShipInfo"), TEXT("GetDockedShipAutoSendInfo"),
					TEXT("GetGlobalRepairsData"), TEXT("GetEventLiveData"), TEXT("GetApprovalDifficultyIndex"), TEXT("GetSessionPlaySeconds"),
					TEXT("GetColonyConfigParamKeys"), TEXT("IsSaveGame") };
				for (const TCHAR* Name : InfoFns)
				{
					UFunction* F = ArcoSystemsClass->FindFunctionByName(Name);
					if (!F) { UE_LOG(LogRoyalClawsBuild, Warning, TEXT("[SeaProbe4] AArcoSystems::%s not found"), Name); continue; }
					bool bSafe = true;
					for (TFieldIterator<FProperty> It(F); It && It->HasAnyPropertyFlags(CPF_Parm); ++It)
					{
						if (It->HasAnyPropertyFlags(CPF_ReturnParm)) continue;
						if (It->HasAnyPropertyFlags(CPF_OutParm) && !It->HasAnyPropertyFlags(CPF_ReferenceParm)) continue;
						const FString PN = It->GetName();
						if (CastField<FObjectPropertyBase>(*It) && (PN.Contains(TEXT("World")) || PN.Contains(TEXT("Context")) || PN.Equals(TEXT("wc"), ESearchCase::IgnoreCase))) continue;
						bSafe = false;
					}
					UE_LOG(LogRoyalClawsBuild, Display, TEXT("[SeaProbe4] %s safe=%d"), *DescribeFunction(F), bSafe ? 1 : 0);
					if (!bSafe) continue;
					for (TFieldIterator<FProperty> It(F); It && It->HasAnyPropertyFlags(CPF_Parm); ++It)
					{
						if (!It->HasAnyPropertyFlags(CPF_ReturnParm | CPF_OutParm)) continue;
						if (FStructProperty* RSP = CastField<FStructProperty>(*It)) OpenStruct(RSP->Struct, 0);
					}
					UK2Node_CallFunction* C = MakeCall(Graph, F);
					WireArco(C);
					UEdGraphPin* Line = Lit(FString(Name) + TEXT(":"));
					for (UEdGraphPin* P : C->Pins)
					{
						if (!P || P->Direction != EGPD_Output || P->PinType.PinCategory == UEdGraphSchema_K2::PC_Exec) continue;
						Line = Cat(Line, Cat(Lit(FString::Printf(TEXT(" %s="), *P->PinName.ToString())), ToStr4(P, 0)));
					}
					Log4(QExec, TEXT("info "), Line);
				}
			}

			// Naval tool actor (map open?) and camera position, every pass.
			{
				UClass* NavyToolClass = FindClassByName(TEXT("NavyTool"), AActor::StaticClass());
				UE_LOG(LogRoyalClawsBuild, Display, TEXT("[SeaProbe4] NavyTool=%s"), NavyToolClass ? *NavyToolClass->GetPathName() : TEXT("missing"));
				UEdGraphPin* Line = Lit(TEXT("tool="));
				if (NavyToolClass)
				{
					UK2Node_CallFunction* GetNav = Fn(UGameplayStatics::StaticClass(), TEXT("GetActorOfClass"));
					Schema->TryCreateConnection(SelfPin, FindPinCI(GetNav, TEXT("WorldContextObject"), EGPD_Input));
					FindPinCI(GetNav, TEXT("ActorClass"), EGPD_Input)->DefaultObject = NavyToolClass;
					if (GetNav->FindPin(UEdGraphSchema_K2::PN_Execute)) LinkExec(QExec, GetNav);
					UEdGraphPin* NavPin = FindPinCI(GetNav, TEXT("ReturnValue"), EGPD_Output);
					Line = Cat(Line, ObjName(NavPin));
					if (UFunction* TickFn = AActor::StaticClass()->FindFunctionByName(TEXT("IsActorTickEnabled")))
					{
						UK2Node_CallFunction* T = MakeCall(Graph, TickFn);
						Schema->TryCreateConnection(NavPin, FindPinCI(T, UEdGraphSchema_K2::PN_Self.ToString(), EGPD_Input));
						Line = Cat(Line, Cat(Lit(TEXT(" tick=")), ToStr4(T->FindPin(UEdGraphSchema_K2::PN_ReturnValue, EGPD_Output), 0)));
					}
					if (UFunction* HidFn = AActor::StaticClass()->FindFunctionByName(TEXT("IsHidden")))
					{
						UK2Node_CallFunction* H = MakeCall(Graph, HidFn);
						Schema->TryCreateConnection(NavPin, FindPinCI(H, UEdGraphSchema_K2::PN_Self.ToString(), EGPD_Input));
						Line = Cat(Line, Cat(Lit(TEXT(" hidden=")), ToStr4(H->FindPin(UEdGraphSchema_K2::PN_ReturnValue, EGPD_Output), 0)));
					}
					if (FProperty* NavState = OpenProp(NavyToolClass, TEXT("state")))
					{
						Line = Cat(Line, Cat(Lit(TEXT(" state=")), ToStr4(GetMember(NavyToolClass, NavState, PureCast(NavPin, NavyToolClass)), 0)));
					}
				}
				UK2Node_CallFunction* GetCam = Fn(UGameplayStatics::StaticClass(), TEXT("GetPlayerCameraManager"));
				Schema->TryCreateConnection(SelfPin, FindPinCI(GetCam, TEXT("WorldContextObject"), EGPD_Input));
				if (UFunction* CamLocFn = APlayerCameraManager::StaticClass()->FindFunctionByName(TEXT("GetCameraLocation")))
				{
					UK2Node_CallFunction* CL = MakeCall(Graph, CamLocFn);
					Schema->TryCreateConnection(FindPinCI(GetCam, TEXT("ReturnValue"), EGPD_Output), FindPinCI(CL, UEdGraphSchema_K2::PN_Self.ToString(), EGPD_Input));
					Line = Cat(Line, Cat(Lit(TEXT(" cam=")), ToStr4(CL->FindPin(UEdGraphSchema_K2::PN_ReturnValue, EGPD_Output), 0)));
				}
				Log4(QExec, TEXT("navy: "), Line);
			}

			// Player ships: hidden state (orders, cargo, prototype) and assigned dock, every pass.
			if (NauticalShipClass)
			{
				FProperty* ShipState = OpenProp(NauticalShipClass, TEXT("state"));
				FProperty* ShipDock = OpenProp(NauticalShipClass, TEXT("assignedDock"));
				GetAll(QExec, NauticalShipClass, TEXT("SeaProbe4Ships"));
				EmitForEachVarArray(QExec, TEXT("SeaProbe4Ships"), TEXT("SeaProbe4ShipIdx"), [&](UEdGraphPin*& SExec, UEdGraphPin* ShipPin) {
					UEdGraphPin* Cls = ClassName(ShipPin);
					UK2Node_CallFunction* IsPlayer = Fn(UKismetStringLibrary::StaticClass(), TEXT("StartsWith"));
					Schema->TryCreateConnection(Cls, FindPinCI(IsPlayer, TEXT("SourceString"), EGPD_Input));
					Schema->TrySetDefaultValue(*FindPinCI(IsPlayer, TEXT("InPrefix"), EGPD_Input), TEXT("PlayerShip_"));
					BranchMerge(SExec, FindPinCI(IsPlayer, TEXT("ReturnValue"), EGPD_Output), [&](UEdGraphPin*& PExec2) {
						UEdGraphPin* Ship = PureCast(ShipPin, NauticalShipClass);
						UEdGraphPin* Line = Cat(Lit(TEXT("name=")), ObjName(ShipPin));
						if (ShipDock) Line = Cat(Line, Cat(Lit(TEXT(" dock=")), ToStr4(GetMember(NauticalShipClass, ShipDock, Ship), 0)));
						if (ShipState) Line = Cat(Line, Cat(Lit(TEXT(" state=")), ToStr4(GetMember(NauticalShipClass, ShipState, Ship), 0)));
						Log4(PExec2, TEXT("ship "), Line);
					});
				});
			}

			// Every 4th pass (first pass included): islands and buildings.
			UK2Node_CallFunction* Mod4 = Fn(UKismetMathLibrary::StaticClass(), TEXT("Percent_IntInt"));
			Schema->TryCreateConnection(MakeVarGet(TEXT("SeaProbe4Pass")), FindPinCI(Mod4, TEXT("A"), EGPD_Input));
			Schema->TrySetDefaultValue(*FindPinCI(Mod4, TEXT("B"), EGPD_Input), TEXT("4"));
			UK2Node_CallFunction* IsDue = Fn(UKismetMathLibrary::StaticClass(), TEXT("EqualEqual_IntInt"));
			Schema->TryCreateConnection(FindPinCI(Mod4, TEXT("ReturnValue"), EGPD_Output), FindPinCI(IsDue, TEXT("A"), EGPD_Input));
			Schema->TrySetDefaultValue(*FindPinCI(IsDue, TEXT("B"), EGPD_Input), TEXT("1"));
			BranchMerge(QExec, FindPinCI(IsDue, TEXT("ReturnValue"), EGPD_Output), [&](UEdGraphPin*& DExec) {
				UClass* IslandClass = FindClassByName(TEXT("NauticalIsland"), AActor::StaticClass());
				UE_LOG(LogRoyalClawsBuild, Display, TEXT("[SeaProbe4] NauticalIsland=%s"), IslandClass ? *IslandClass->GetPathName() : TEXT("missing"));
				if (IslandClass)
				{
					FProperty* IslState = OpenProp(IslandClass, TEXT("state"));
					GetAll(DExec, IslandClass, TEXT("SeaProbeIslands"));
					UK2Node_CallArrayFunction* Len = MakeArrayFn(TEXT("Array_Length"));
					Schema->TryCreateConnection(MakeVarGet(TEXT("SeaProbeIslands")), FindPinCI(Len, TEXT("TargetArray"), EGPD_Input));
					Log4(DExec, TEXT("islands="), ToStr4(FindPinCI(Len, TEXT("ReturnValue"), EGPD_Output), 0));
					EmitForEachVarArray(DExec, TEXT("SeaProbeIslands"), TEXT("SeaProbeIslIdx"), [&](UEdGraphPin*& IExec, UEdGraphPin* IslPin) {
						UK2Node_CallFunction* Loc = Fn(AActor::StaticClass(), TEXT("K2_GetActorLocation"));
						Schema->TryCreateConnection(IslPin, FindPinCI(Loc, UEdGraphSchema_K2::PN_Self.ToString(), EGPD_Input));
						UEdGraphPin* Line = Cat(Cat(Lit(TEXT("#")), ToStr4(MakeVarGet(TEXT("SeaProbeIslIdx")), 0)), Cat(Lit(TEXT(" name=")), ObjName(IslPin)));
						Line = Cat(Line, Cat(Lit(TEXT(" loc=")), ToStr4(FindPinCI(Loc, TEXT("ReturnValue"), EGPD_Output), 0)));
						if (IslState) Line = Cat(Line, Cat(Lit(TEXT(" state=")), ToStr4(GetMember(IslandClass, IslState, PureCast(IslPin, IslandClass)), 0)));
						Log4(IExec, TEXT("island "), Line);
					});
				}

				UClass* GridActorClass = FindClassByName(TEXT("GridActor"), AActor::StaticClass());
				UClass* HouseClass = FindClassByName(TEXT("House"), UActorComponent::StaticClass());
				UE_LOG(LogRoyalClawsBuild, Display, TEXT("[SeaProbe4] GridActor=%s House=%s"), GridActorClass ? *GridActorClass->GetPathName() : TEXT("missing"), HouseClass ? *HouseClass->GetPathName() : TEXT("missing"));
				if (GridActorClass)
				{
					GetAll(DExec, GridActorClass, TEXT("SeaProbeBuildings"));
					UK2Node_CallArrayFunction* ClrKinds = MakeArrayFn(TEXT("Array_Clear"));
					Schema->TryCreateConnection(MakeVarGet(TEXT("SeaProbeBldClasses")), FindPinCI(ClrKinds, TEXT("TargetArray"), EGPD_Input));
					LinkExec(DExec, ClrKinds);
					UK2Node_VariableSet* ClrHouses = MakeVarSet(TEXT("SeaProbeHouses"));
					Schema->TrySetDefaultValue(*FindPinCI(ClrHouses, TEXT("SeaProbeHouses"), EGPD_Input), TEXT("0"));
					LinkExec(DExec, ClrHouses);
					EmitForEachVarArray(DExec, TEXT("SeaProbeBuildings"), TEXT("SeaProbeBldIdx"), [&](UEdGraphPin*& BExec, UEdGraphPin* BldPin) {
						UK2Node_CallArrayFunction* AddU = MakeArrayFn(TEXT("Array_AddUnique"));
						Schema->TryCreateConnection(MakeVarGet(TEXT("SeaProbeBldClasses")), FindPinCI(AddU, TEXT("TargetArray"), EGPD_Input));
						Schema->TryCreateConnection(ClassName(BldPin), FindPinCI(AddU, TEXT("NewItem"), EGPD_Input));
						LinkExec(BExec, AddU);
						if (HouseClass)
						{
							UK2Node_CallFunction* GetComp = Fn(AActor::StaticClass(), TEXT("GetComponentByClass"));
							Schema->TryCreateConnection(BldPin, FindPinCI(GetComp, UEdGraphSchema_K2::PN_Self.ToString(), EGPD_Input));
							FindPinCI(GetComp, TEXT("ComponentClass"), EGPD_Input)->DefaultObject = HouseClass;
							if (GetComp->FindPin(UEdGraphSchema_K2::PN_Execute)) LinkExec(BExec, GetComp);
							UEdGraphPin* Valid = EmitIsValid(Graph, Schema, FindPinCI(GetComp, TEXT("ReturnValue"), EGPD_Output));
							BranchMerge(BExec, Valid, [&](UEdGraphPin*& HExec) { IncVar(HExec, TEXT("SeaProbeHouses")); });
						}
					});
					UK2Node_CallArrayFunction* BLen = MakeArrayFn(TEXT("Array_Length"));
					Schema->TryCreateConnection(MakeVarGet(TEXT("SeaProbeBuildings")), FindPinCI(BLen, TEXT("TargetArray"), EGPD_Input));
					UK2Node_CallFunction* Join = Fn(UKismetStringLibrary::StaticClass(), TEXT("JoinStringArray"));
					Schema->TryCreateConnection(MakeVarGet(TEXT("SeaProbeBldClasses")), FindPinCI(Join, TEXT("SourceArray"), EGPD_Input));
					Schema->TrySetDefaultValue(*FindPinCI(Join, TEXT("Separator"), EGPD_Input), TEXT(","));
					UEdGraphPin* Line = Cat(Lit(TEXT("total=")), ToStr4(FindPinCI(BLen, TEXT("ReturnValue"), EGPD_Output), 0));
					Line = Cat(Line, Cat(Lit(TEXT(" houses=")), ToStr4(MakeVarGet(TEXT("SeaProbeHouses")), 0)));
					Line = Cat(Line, Cat(Lit(TEXT(" kinds=")), ToStr4(MakeVarGet(TEXT("SeaProbeBldClasses")), 0)));
					Line = Cat(Line, Cat(Lit(TEXT(" list=")), FindPinCI(Join, TEXT("ReturnValue"), EGPD_Output)));
					Log4(DExec, TEXT("buildings "), Line);
				}
			});

			// onLogisticsWorkerIdle handler: count, log the first few, and with Gift Delivery On try one delivery
			// from inside the event (hub to main dock, else main dock to hub), logging what the game answers.
			if (SeaProbeIdleEvt)
			{
				UEdGraphPin* IExec = FindPinCI(SeaProbeIdleEvt, UEdGraphSchema_K2::PN_Then.ToString(), EGPD_Output);
				UEdGraphPin* ISelf = nullptr;
				UEdGraphPin* IApi = nullptr;
				EmitGetModApi(Graph, ModApiClass, IExec, ISelf, IApi);
				UEdGraphPin* WorkerPin = nullptr;
				UEdGraphPin* HubPin = nullptr;
				for (UEdGraphPin* P : SeaProbeIdleEvt->Pins)
				{
					if (!P || P->Direction != EGPD_Output || P->PinType.PinCategory != UEdGraphSchema_K2::PC_Object) continue;
					if (P->PinName.ToString().Equals(TEXT("worker"), ESearchCase::IgnoreCase)) WorkerPin = P;
					else if (P->PinName.ToString().Equals(TEXT("hub"), ESearchCase::IgnoreCase)) HubPin = P;
				}
				UE_LOG(LogRoyalClawsBuild, Display, TEXT("[SeaProbe4] idle handler worker=%d hub=%d"), WorkerPin ? 1 : 0, HubPin ? 1 : 0);
				IncVar(IExec, TEXT("SeaProbeIdleCount"));
				UK2Node_CallFunction* Few = Fn(UKismetMathLibrary::StaticClass(), TEXT("LessEqual_IntInt"));
				Schema->TryCreateConnection(MakeVarGet(TEXT("SeaProbeIdleCount")), FindPinCI(Few, TEXT("A"), EGPD_Input));
				Schema->TrySetDefaultValue(*FindPinCI(Few, TEXT("B"), EGPD_Input), TEXT("5"));
				BranchMerge(IExec, FindPinCI(Few, TEXT("ReturnValue"), EGPD_Output), [&](UEdGraphPin*& LExec) {
					UEdGraphPin* Line = Cat(Lit(TEXT("#")), ToStr4(MakeVarGet(TEXT("SeaProbeIdleCount")), 0));
					if (WorkerPin) Line = Cat(Line, Cat(Cat(Lit(TEXT(" worker=")), ObjName(WorkerPin)), Cat(Lit(TEXT(" workerClass=")), ClassName(WorkerPin))));
					if (HubPin) Line = Cat(Line, Cat(Cat(Lit(TEXT(" hub=")), ObjName(HubPin)), Cat(Lit(TEXT(" hubClass=")), ClassName(HubPin))));
					EmitLogPin(Graph, Schema, ModApiClass, LExec, IApi, ISelf, TEXT("[RoyalClaws] SeaProbe4 idle "), Line);
				});
				UFunction* DeliverFn = ModApiClass->FindFunctionByName(TEXT("IssueLogisticsDelivery"));
				UFunction* DockFn = ArcoSystemsClass ? ArcoSystemsClass->FindFunctionByName(TEXT("GetPrimaryDockActor")) : nullptr;
				if (DeliverFn && DockFn && WorkerPin && HubPin)
				{
					UK2Node_CallFunction* ReadGift = MakeModApiCall(Graph, ModApiClass, TEXT("ReadModOptionValue"), IApi, ISelf);
					Schema->TrySetDefaultValue(*FindPinCI(ReadGift, TEXT("optionId"), EGPD_Input), TEXT("RoyalClaws-SeaProbeGift"));
					Schema->TrySetDefaultValue(*FindPinCI(ReadGift, TEXT("fallbackValue"), EGPD_Input), TEXT("Off"));
					LinkExec(IExec, ReadGift);
					UK2Node_CallFunction* GiftOn = Fn(UKismetStringLibrary::StaticClass(), TEXT("EqualEqual_StrStr"));
					Schema->TryCreateConnection(FindPinCI(ReadGift, TEXT("ReturnValue"), EGPD_Output), FindPinCI(GiftOn, TEXT("A"), EGPD_Input));
					Schema->TrySetDefaultValue(*FindPinCI(GiftOn, TEXT("B"), EGPD_Input), TEXT("On"));
					UK2Node_CallFunction* DoGift = Fn(UKismetMathLibrary::StaticClass(), TEXT("BooleanAND"));
					Schema->TryCreateConnection(FindPinCI(GiftOn, TEXT("ReturnValue"), EGPD_Output), FindPinCI(DoGift, TEXT("A"), EGPD_Input));
					Schema->TryCreateConnection(NotVar(TEXT("bSeaProbe4GiftDone")), FindPinCI(DoGift, TEXT("B"), EGPD_Input));
					BranchMerge(IExec, FindPinCI(DoGift, TEXT("ReturnValue"), EGPD_Output), [&](UEdGraphPin*& GExec) {
						SetBool(GExec, TEXT("bSeaProbe4GiftDone"), true);
						UK2Node_CallFunction* GetSys = Fn(UGameplayStatics::StaticClass(), TEXT("GetActorOfClass"));
						Schema->TryCreateConnection(ISelf, FindPinCI(GetSys, TEXT("WorldContextObject"), EGPD_Input));
						FindPinCI(GetSys, TEXT("ActorClass"), EGPD_Input)->DefaultObject = ArcoSystemsClass;
						if (GetSys->FindPin(UEdGraphSchema_K2::PN_Execute)) LinkExec(GExec, GetSys);
						UK2Node_CallFunction* Dock = MakeCall(Graph, DockFn);
						Schema->TryCreateConnection(PureCast(FindPinCI(GetSys, TEXT("ReturnValue"), EGPD_Output), ArcoSystemsClass), FindPinCI(Dock, UEdGraphSchema_K2::PN_Self.ToString(), EGPD_Input));
						for (UEdGraphPin* P : Dock->Pins)
						{
							if (P && P->Direction == EGPD_Input && P->PinType.PinCategory == UEdGraphSchema_K2::PC_Object && P->PinName != UEdGraphSchema_K2::PN_Self) Schema->TryCreateConnection(ISelf, P);
						}
						if (Dock->FindPin(UEdGraphSchema_K2::PN_Execute)) LinkExec(GExec, Dock);
						UEdGraphPin* DockPin = Dock->FindPin(UEdGraphSchema_K2::PN_ReturnValue, EGPD_Output);
						auto Deliver = [&](UEdGraphPin*& DExec2, UEdGraphPin* Src, UEdGraphPin* Dst, const TCHAR* What) -> UEdGraphPin* {
							UK2Node_CallFunction* D = MakeModApiCall(Graph, ModApiClass, TEXT("IssueLogisticsDelivery"), IApi, ISelf);
							Schema->TryCreateConnection(WorkerPin, FindPinCI(D, TEXT("worker"), EGPD_Input));
							Schema->TryCreateConnection(Src, FindPinCI(D, TEXT("source"), EGPD_Input));
							Schema->TryCreateConnection(Dst, FindPinCI(D, TEXT("destination"), EGPD_Input));
							Schema->TrySetDefaultValue(*FindPinCI(D, TEXT("resource"), EGPD_Input), TEXT("planks"));
							Schema->TrySetDefaultValue(*FindPinCI(D, TEXT("amount"), EGPD_Input), TEXT("5"));
							LinkExec(DExec2, D);
							UEdGraphPin* Ret = D->FindPin(UEdGraphSchema_K2::PN_ReturnValue, EGPD_Output);
							EmitLogPin(Graph, Schema, ModApiClass, DExec2, IApi, ISelf, FString(TEXT("[RoyalClaws] SeaProbe4 gift ")) + What,
								Cat(Cat(Lit(TEXT(" dock=")), ObjName(DockPin)), Cat(Lit(TEXT(" issued=")), ToStr4(Ret, 0))));
							return Ret;
						};
						UEdGraphPin* R1 = Deliver(GExec, HubPin, DockPin, TEXT("hub->dock"));
						UK2Node_CallFunction* Failed = Fn(UKismetMathLibrary::StaticClass(), TEXT("Not_PreBool"));
						if (R1 && R1->PinType.PinCategory == UEdGraphSchema_K2::PC_Boolean)
						{
							Schema->TryCreateConnection(R1, FindPinCI(Failed, TEXT("A"), EGPD_Input));
						}
						else
						{
							UK2Node_CallFunction* B2B = Fn(UKismetMathLibrary::StaticClass(), TEXT("EqualEqual_ByteByte"));
							Schema->TryCreateConnection(R1, FindPinCI(B2B, TEXT("A"), EGPD_Input));
							Schema->TrySetDefaultValue(*FindPinCI(B2B, TEXT("B"), EGPD_Input), TEXT("0"));
							Schema->TryCreateConnection(FindPinCI(B2B, TEXT("ReturnValue"), EGPD_Output), FindPinCI(Failed, TEXT("A"), EGPD_Input));
							UK2Node_CallFunction* Again = Fn(UKismetMathLibrary::StaticClass(), TEXT("Not_PreBool"));
							Schema->TryCreateConnection(FindPinCI(Failed, TEXT("ReturnValue"), EGPD_Output), FindPinCI(Again, TEXT("A"), EGPD_Input));
							Failed = Again;
						}
						BranchMerge(GExec, FindPinCI(Failed, TEXT("ReturnValue"), EGPD_Output), [&](UEdGraphPin*& FExec) {
							Deliver(FExec, DockPin, HubPin, TEXT("dock->hub"));
						});
					});
				}
				else
				{
					UE_LOG(LogRoyalClawsBuild, Warning, TEXT("[SeaProbe4] gift-in-idle test skipped (deliver=%p dock=%p worker=%p hub=%p)"), DeliverFn, DockFn, WorkerPin, HubPin);
				}
			}

			for (int32 i = P4Start; i < Graph->Nodes.Num(); ++i) Probe4Nodes.Add(Graph->Nodes[i]);
			UE_LOG(LogRoyalClawsBuild, Display, TEXT("[SeaProbe4] wired %d nodes"), Probe4Nodes.Num());
		}

		// --- Wire probe 5 (test build only): SeaProbe5Burst, SeaProbe5DockBurst, SeaProbe5Discount ---
		// Fireworks: with option RoyalClaws-SeaProbeFireworks On, load the game's own particle effects and cannon sound by
		// soft path at runtime (they are not on the builder), and spawn them 3000 units above the main dock.
		// Discount: with option RoyalClaws-SeaProbeDiscount On, scale TaxPaymentThresholds Full/bonus1/bonus3
		// percentForReward by 0.9 right after ApplyHouseN wrote them, and log before/after.
		// Optional: if BP_MapLoad does not compile with these nodes, Main removes them (Probe5Nodes) and builds on.
		{
			const int32 P5Start = Graph->Nodes.Num();
			const TCHAR* P5Sound = TEXT("/Game/Code/Nautical/CannonBalls/SFX_Cannon_shot.SFX_Cannon_shot");

			auto P5Cat = [&](UEdGraphPin* A, UEdGraphPin* B) -> UEdGraphPin* {
				UK2Node_CallFunction* C = MakeCall(Graph, UKismetStringLibrary::StaticClass()->FindFunctionByName(TEXT("Concat_StrStr")));
				Schema->TryCreateConnection(A, FindPinCI(C, TEXT("A"), EGPD_Input));
				Schema->TryCreateConnection(B, FindPinCI(C, TEXT("B"), EGPD_Input));
				return FindPinCI(C, TEXT("ReturnValue"), EGPD_Output);
			};
			auto P5Lit = [&](const FString& Str) -> UEdGraphPin* {
				UK2Node_CallFunction* C = MakeCall(Graph, UKismetStringLibrary::StaticClass()->FindFunctionByName(TEXT("Concat_StrStr")));
				Schema->TrySetDefaultValue(*FindPinCI(C, TEXT("A"), EGPD_Input), Str);
				return FindPinCI(C, TEXT("ReturnValue"), EGPD_Output);
			};
			auto P5Name = [&](UEdGraphPin* Obj) -> UEdGraphPin* {
				UK2Node_CallFunction* N = MakeCall(Graph, UKismetSystemLibrary::StaticClass()->FindFunctionByName(TEXT("GetObjectName")));
				Schema->TryCreateConnection(Obj, FindPinCI(N, TEXT("Object"), EGPD_Input));
				return FindPinCI(N, TEXT("ReturnValue"), EGPD_Output);
			};
			auto P5OptionOn = [&](UEdGraphPin*& Exec, UEdGraphPin* Api, UEdGraphPin* Self, const TCHAR* OptId) -> UEdGraphPin* {
				UK2Node_CallFunction* Rd = MakeModApiCall(Graph, ModApiClass, TEXT("ReadModOptionValue"), Api, Self);
				Schema->TrySetDefaultValue(*FindPinCI(Rd, TEXT("optionId"), EGPD_Input), OptId);
				Schema->TrySetDefaultValue(*FindPinCI(Rd, TEXT("fallbackValue"), EGPD_Input), TEXT("Off"));
				LinkExec(Exec, Rd);
				UK2Node_CallFunction* Eq = MakeCall(Graph, UKismetStringLibrary::StaticClass()->FindFunctionByName(TEXT("EqualEqual_StrStr")));
				Schema->TryCreateConnection(FindPinCI(Rd, TEXT("ReturnValue"), EGPD_Output), FindPinCI(Eq, TEXT("A"), EGPD_Input));
				Schema->TrySetDefaultValue(*FindPinCI(Eq, TEXT("B"), EGPD_Input), TEXT("On"));
				UK2Node_IfThenElse* Br = MakeBranch();
				Schema->TryCreateConnection(FindPinCI(Eq, TEXT("ReturnValue"), EGPD_Output), Br->GetConditionPin());
				Exec->MakeLinkTo(Br->GetExecPin());
				return Br->GetThenPin();
			};
			auto P5PureCast = [&](UEdGraphPin* Obj, UClass* To) -> UEdGraphPin* {
				UK2Node_DynamicCast* C = NewObject<UK2Node_DynamicCast>(Graph);
				C->TargetType = To;
				Graph->AddNode(C, false, false);
				C->CreateNewGuid();
				C->PostPlacedNewNode();
				C->SetPurity(true);
				C->AllocateDefaultPins();
				Schema->TryCreateConnection(Obj, FindPinCI(C, UEdGraphSchema_K2::PN_ObjectToCast.ToString(), EGPD_Input));
				for (UEdGraphPin* P : C->Pins)
				{
					if (P && P->Direction == EGPD_Output && P->PinType.PinCategory == UEdGraphSchema_K2::PC_Object) return P;
				}
				return nullptr;
			};

			// 1. Fireworks (probe 7): the 60 s timer cycles through 8 effect sets so Aden can compare them; a tax ship
			// docking always shows set 1. Each show is 6 bursts 0.3 s apart at random spots within 2500 units of the main
			// dock, 1500 up, with the cannon on every other burst. Every spawned component goes into P7Comps and
			// SeaProbe7Cleanup destroys them 1.5 s after the last burst (3 s after the first), so looping
			// effects (embers, fire) never linger.
			{
				UFunction* MakePathFn = UKismetSystemLibrary::StaticClass()->FindFunctionByName(TEXT("MakeSoftObjectPath"));
				UFunction* PathToRefFn = UKismetSystemLibrary::StaticClass()->FindFunctionByName(TEXT("Conv_SoftObjPathToSoftObjRef"));
				UFunction* LoadFn = UKismetSystemLibrary::StaticClass()->FindFunctionByName(TEXT("LoadAsset_Blocking"));
				UFunction* EmitterFn = UGameplayStatics::StaticClass()->FindFunctionByName(TEXT("SpawnEmitterAtLocation"));
				UFunction* SoundFn = UGameplayStatics::StaticClass()->FindFunctionByName(TEXT("PlaySoundAtLocation"));
				UFunction* DockFn = ArcoSystemsClass ? ArcoSystemsClass->FindFunctionByName(TEXT("GetPrimaryDockActor")) : nullptr;
				UClass* NiagaraLibClass = FindObject<UClass>(nullptr, TEXT("/Script/Niagara.NiagaraFunctionLibrary"));
				UClass* NiagaraSystemClass = FindObject<UClass>(nullptr, TEXT("/Script/Niagara.NiagaraSystem"));
				UFunction* NiagaraSpawnFn = NiagaraLibClass ? NiagaraLibClass->FindFunctionByName(TEXT("SpawnSystemAtLocation")) : nullptr;
				UFunction* RandFn = UKismetMathLibrary::StaticClass()->FindFunctionByName(TEXT("RandomFloatInRange"));
				UFunction* MakeVecFn = UKismetMathLibrary::StaticClass()->FindFunctionByName(TEXT("MakeVector"));
				UFunction* DelayFn = UKismetSystemLibrary::StaticClass()->FindFunctionByName(TEXT("Delay"));
				UFunction* DestroyCompFn = UActorComponent::StaticClass()->FindFunctionByName(TEXT("K2_DestroyComponent"));
				UE_LOG(LogRoyalClawsBuild, Display, TEXT("[SeaProbe7] fireworks: Load=%d Emitter=%d Sound=%d Dock=%d Niagara=%d Rand=%d MakeVector=%d Delay=%d DestroyComponent=%d"),
					MakePathFn && PathToRefFn && LoadFn, EmitterFn != nullptr, SoundFn != nullptr, DockFn != nullptr,
					NiagaraSpawnFn && NiagaraSystemClass, RandFn != nullptr, MakeVecFn != nullptr, DelayFn != nullptr, DestroyCompFn != nullptr);
				const bool bFwOk = MakePathFn && PathToRefFn && LoadFn && EmitterFn && SoundFn && DockFn && RandFn && MakeVecFn && DelayFn && DestroyCompFn;

				auto FirstIn = [](UEdGraphNode* N) -> UEdGraphPin* {
					for (UEdGraphPin* P : N->Pins)
					{
						if (P && P->Direction == EGPD_Input && P->PinType.PinCategory != UEdGraphSchema_K2::PC_Exec && P->PinName != UEdGraphSchema_K2::PN_Self) return P;
					}
					return nullptr;
				};
				auto LoadByPath = [&](UEdGraphPin*& Exec, const FString& Path) -> UEdGraphPin* {
					UK2Node_CallFunction* MP = MakeCall(Graph, MakePathFn);
					Schema->TrySetDefaultValue(*FirstIn(MP), Path);
					UK2Node_CallFunction* PR = MakeCall(Graph, PathToRefFn);
					Schema->TryCreateConnection(MP->FindPin(UEdGraphSchema_K2::PN_ReturnValue, EGPD_Output), FirstIn(PR));
					UK2Node_CallFunction* LD = MakeCall(Graph, LoadFn);
					if (!Schema->TryCreateConnection(PR->FindPin(UEdGraphSchema_K2::PN_ReturnValue, EGPD_Output), FirstIn(LD)))
					{
						UE_LOG(LogRoyalClawsBuild, Warning, TEXT("[SeaProbe7] soft ref -> LoadAsset_Blocking would not connect for %s"), *Path);
					}
					if (LD->FindPin(UEdGraphSchema_K2::PN_Execute)) LinkExec(Exec, LD);
					return FindPinCI(LD, TEXT("ReturnValue"), EGPD_Output);
				};
				auto AddComp = [&](UEdGraphPin*& Exec, UEdGraphPin* CompPin) {
					UK2Node_CallArrayFunction* Add = MakeArrayFn(TEXT("Array_Add"));
					check(Schema->TryCreateConnection(MakeVarGet(TEXT("P7Comps")), FindPinCI(Add, TEXT("TargetArray"), EGPD_Input)));
					Schema->TryCreateConnection(CompPin, FindPinCI(Add, TEXT("NewItem"), EGPD_Input));
					LinkExec(Exec, Add);
				};

				// --- SeaProbe5Burst (60 s timer): next set in the cycle, then the show ---
				{
					UEdGraphPin* BExec = FindPinCI(SeaProbe5BurstEvt, UEdGraphSchema_K2::PN_Then.ToString(), EGPD_Output);
					UK2Node_CallFunction* Mod = MakeCall(Graph, UKismetMathLibrary::StaticClass()->FindFunctionByName(TEXT("Percent_IntInt")));
					Schema->TryCreateConnection(MakeVarGet(TEXT("P7Cycle")), FindPinCI(Mod, TEXT("A"), EGPD_Input));
					Schema->TrySetDefaultValue(*FindPinCI(Mod, TEXT("B"), EGPD_Input), TEXT("8"));
					UK2Node_CallFunction* Inc = MakeCall(Graph, UKismetMathLibrary::StaticClass()->FindFunctionByName(TEXT("Add_IntInt")));
					Schema->TryCreateConnection(FindPinCI(Mod, TEXT("ReturnValue"), EGPD_Output), FindPinCI(Inc, TEXT("A"), EGPD_Input));
					Schema->TrySetDefaultValue(*FindPinCI(Inc, TEXT("B"), EGPD_Input), TEXT("1"));
					UK2Node_VariableSet* SetCycle = MakeVarSet(TEXT("P7Cycle"));
					Schema->TryCreateConnection(FindPinCI(Inc, TEXT("ReturnValue"), EGPD_Output), FindPinCI(SetCycle, TEXT("P7Cycle"), EGPD_Input));
					LinkExec(BExec, SetCycle);
					UK2Node_VariableSet* SetCur = MakeVarSet(TEXT("P7CurSet"));
					Schema->TryCreateConnection(MakeVarGet(TEXT("P7Cycle")), FindPinCI(SetCur, TEXT("P7CurSet"), EGPD_Input));
					LinkExec(BExec, SetCur);
					EmitCallSelfEvt(BExec, TEXT("SeaProbe7Show"));
				}
				// --- SeaProbe5DockBurst (2 s after a tax ship docks): always set 1 ---
				{
					UEdGraphPin* DExec = FindPinCI(SeaProbe5DockEvt, UEdGraphSchema_K2::PN_Then.ToString(), EGPD_Output);
					UEdGraphPin* DSelf = nullptr;
					UEdGraphPin* DApi = nullptr;
					EmitGetModApi(Graph, ModApiClass, DExec, DSelf, DApi);
					EmitLog(Graph, Schema, ModApiClass, DExec, DApi, DSelf, TEXT("[RoyalClaws] SeaProbe7 dock show (set 1)"));
					UK2Node_VariableSet* SetCur = MakeVarSet(TEXT("P7CurSet"));
					Schema->TrySetDefaultValue(*FindPinCI(SetCur, TEXT("P7CurSet"), EGPD_Input), TEXT("1"));
					LinkExec(DExec, SetCur);
					EmitCallSelfEvt(DExec, TEXT("SeaProbe7Show"));
				}

				UEdGraphPin* SExec = FindPinCI(SeaProbe7ShowEvt, UEdGraphSchema_K2::PN_Then.ToString(), EGPD_Output);
				UEdGraphPin* SSelf = nullptr;
				UEdGraphPin* SApi = nullptr;
				EmitGetModApi(Graph, ModApiClass, SExec, SSelf, SApi);
				if (bFwOk)
				{
					UEdGraphPin* OnExec = P5OptionOn(SExec, SApi, SSelf, TEXT("RoyalClaws-SeaProbeFireworks"));
					UEdGraphPin* SndObj = LoadByPath(OnExec, P5Sound);
					// Dock location
					UK2Node_CallFunction* GetSys = MakeCall(Graph, UGameplayStatics::StaticClass()->FindFunctionByName(TEXT("GetActorOfClass")));
					Schema->TryCreateConnection(SSelf, FindPinCI(GetSys, TEXT("WorldContextObject"), EGPD_Input));
					FindPinCI(GetSys, TEXT("ActorClass"), EGPD_Input)->DefaultObject = ArcoSystemsClass;
					if (GetSys->FindPin(UEdGraphSchema_K2::PN_Execute)) LinkExec(OnExec, GetSys);
					UEdGraphPin* SysPin = P5PureCast(FindPinCI(GetSys, TEXT("ReturnValue"), EGPD_Output), ArcoSystemsClass);
					UK2Node_CallFunction* DockCall = MakeCall(Graph, DockFn);
					for (UEdGraphPin* P : DockCall->Pins)
					{
						if (P && P->Direction == EGPD_Input && P->PinName == UEdGraphSchema_K2::PN_Self) Schema->TryCreateConnection(SysPin, P);
					}
					if (DockCall->FindPin(UEdGraphSchema_K2::PN_Execute)) LinkExec(OnExec, DockCall);
					UEdGraphPin* DockPin = DockCall->FindPin(UEdGraphSchema_K2::PN_ReturnValue, EGPD_Output);
					UK2Node_CallFunction* DockValid = MakeCall(Graph, UKismetSystemLibrary::StaticClass()->FindFunctionByName(TEXT("IsValid")));
					Schema->TryCreateConnection(DockPin, FindPinCI(DockValid, TEXT("Object"), EGPD_Input));
					UK2Node_IfThenElse* DockBr = MakeBranch();
					Schema->TryCreateConnection(FindPinCI(DockValid, TEXT("ReturnValue"), EGPD_Output), DockBr->GetConditionPin());
					OnExec->MakeLinkTo(DockBr->GetExecPin());
					UEdGraphPin* NoDockExec = DockBr->GetElsePin();
					EmitLog(Graph, Schema, ModApiClass, NoDockExec, SApi, SSelf, TEXT("[RoyalClaws] SeaProbe7 fireworks: no primary dock actor"));
					UEdGraphPin* FExec = DockBr->GetThenPin();
					UK2Node_CallFunction* DockLoc = MakeCall(Graph, AActor::StaticClass()->FindFunctionByName(TEXT("K2_GetActorLocation")));
					Schema->TryCreateConnection(DockPin, FindPinCI(DockLoc, UEdGraphSchema_K2::PN_Self.ToString(), EGPD_Input));
					UEdGraphPin* DockLocPin = FindPinCI(DockLoc, TEXT("ReturnValue"), EGPD_Output);
					for (int32 Bi = 0; Bi < 6; ++Bi)
					{
						UK2Node_CallFunction* MV = MakeCall(Graph, MakeVecFn);
						for (const TCHAR* Axis : { TEXT("X"), TEXT("Y") })
						{
							UK2Node_CallFunction* R = MakeCall(Graph, RandFn);
							Schema->TrySetDefaultValue(*FindPinCI(R, TEXT("Min"), EGPD_Input), TEXT("-2500.0"));
							Schema->TrySetDefaultValue(*FindPinCI(R, TEXT("Max"), EGPD_Input), TEXT("2500.0"));
							Schema->TryCreateConnection(FindPinCI(R, TEXT("ReturnValue"), EGPD_Output), FindPinCI(MV, Axis, EGPD_Input));
						}
						Schema->TrySetDefaultValue(*FindPinCI(MV, TEXT("Z"), EGPD_Input), TEXT("1500.0"));
						UK2Node_CallFunction* Add = MakeCall(Graph, UKismetMathLibrary::StaticClass()->FindFunctionByName(TEXT("Add_VectorVector")));
						Schema->TryCreateConnection(DockLocPin, FindPinCI(Add, TEXT("A"), EGPD_Input));
						Schema->TryCreateConnection(FindPinCI(MV, TEXT("ReturnValue"), EGPD_Output), FindPinCI(Add, TEXT("B"), EGPD_Input));
						UK2Node_VariableSet* SetLoc = MakeVarSet(TEXT("P6BurstLoc"));
						Schema->TryCreateConnection(FindPinCI(Add, TEXT("ReturnValue"), EGPD_Output), FindPinCI(SetLoc, TEXT("P6BurstLoc"), EGPD_Input));
						LinkExec(FExec, SetLoc);
						UK2Node_VariableSet* SetNo = MakeVarSet(TEXT("P7BurstNo"));
						Schema->TrySetDefaultValue(*FindPinCI(SetNo, TEXT("P7BurstNo"), EGPD_Input), FString::FromInt(Bi));
						LinkExec(FExec, SetNo);
						EmitCallSelfEvt(FExec, TEXT("SeaProbe7Burst"));
						if (Bi % 2 == 0)
						{
							UK2Node_CallFunction* PS = MakeCall(Graph, SoundFn);
							Schema->TryCreateConnection(SSelf, FindPinCI(PS, TEXT("WorldContextObject"), EGPD_Input));
							Schema->TryCreateConnection(P5PureCast(SndObj, USoundBase::StaticClass()), FindPinCI(PS, TEXT("Sound"), EGPD_Input));
							Schema->TryCreateConnection(MakeVarGet(TEXT("P6BurstLoc")), FindPinCI(PS, TEXT("Location"), EGPD_Input));
							LinkExec(FExec, PS);
						}
						if (Bi < 5)
						{
							UK2Node_CallFunction* Dl = MakeCall(Graph, DelayFn);
							Schema->TryCreateConnection(SSelf, FindPinCI(Dl, TEXT("WorldContextObject"), EGPD_Input));
							Schema->TrySetDefaultValue(*FindPinCI(Dl, TEXT("Duration"), EGPD_Input), TEXT("0.3"));
							LinkExec(FExec, Dl);
						}
					}
					UK2Node_CallFunction* CleanTimer = MakeCall(Graph, UKismetSystemLibrary::StaticClass()->FindFunctionByName(TEXT("K2_SetTimer")));
					Schema->TryCreateConnection(SSelf, FindPinCI(CleanTimer, TEXT("Object"), EGPD_Input));
					Schema->TrySetDefaultValue(*FindPinCI(CleanTimer, TEXT("FunctionName"), EGPD_Input), TEXT("SeaProbe7Cleanup"));
					Schema->TrySetDefaultValue(*FindPinCI(CleanTimer, TEXT("Time"), EGPD_Input), TEXT("1.5"));
					Schema->TrySetDefaultValue(*FindPinCI(CleanTimer, TEXT("bLooping"), EGPD_Input), TEXT("false"));
					LinkExec(FExec, CleanTimer);
				}
				else
				{
					UE_LOG(LogRoyalClawsBuild, Warning, TEXT("[SeaProbe7] fireworks not wired: a function is missing (see the line above)"));
					EmitLog(Graph, Schema, ModApiClass, SExec, SApi, SSelf, TEXT("[RoyalClaws] SeaProbe7 fireworks: not wired in this build"));
				}

				// --- SeaProbe7Burst: one burst of set P7CurSet at P6BurstLoc ---
				{
					struct FFx { const TCHAR* Name; const TCHAR* Scale; bool bNiagara; };
					struct FSet { int32 Id; TArray<FFx> Fx; };
					const FString Dir = TEXT("/Game/ThirdParty/StarterContent/Particles/");
					const TArray<FSet> Sets = {
						{ 1, { { TEXT("P_Explosion"), TEXT("10"), false }, { TEXT("P_PressureWave"), TEXT("10"), false } } },
						{ 2, { { TEXT("P_Explosion_NoFire"), TEXT("12"), false } } },
						{ 3, { { TEXT("steamExplosion"), TEXT("10"), false } } },
						{ 4, { { TEXT("P_railSparks"), TEXT("15"), false } } },
						{ 5, { { TEXT("P_PressureWave_Large"), TEXT("10"), false } } },
						{ 6, { { TEXT("P_Smoke"), TEXT("8"), false } } },
						{ 7, { { TEXT("NS_Sleepy"), TEXT("20"), true } } },
						{ 8, { { TEXT("P_Explosion"), TEXT("10"), false }, { TEXT("P_railSparks"), TEXT("15"), false } } },
					};
					UEdGraphPin* KExec = FindPinCI(SeaProbe7BurstEvt, UEdGraphSchema_K2::PN_Then.ToString(), EGPD_Output);
					UEdGraphPin* KSelf = nullptr;
					UEdGraphPin* KApi = nullptr;
					EmitGetModApi(Graph, ModApiClass, KExec, KSelf, KApi);
					if (bFwOk)
					{
						for (const FSet& S : Sets)
						{
							UK2Node_CallFunction* Eq = MakeCall(Graph, UKismetMathLibrary::StaticClass()->FindFunctionByName(TEXT("EqualEqual_IntInt")));
							Schema->TryCreateConnection(MakeVarGet(TEXT("P7CurSet")), FindPinCI(Eq, TEXT("A"), EGPD_Input));
							Schema->TrySetDefaultValue(*FindPinCI(Eq, TEXT("B"), EGPD_Input), FString::FromInt(S.Id));
							UK2Node_IfThenElse* Br = MakeBranch();
							Schema->TryCreateConnection(FindPinCI(Eq, TEXT("ReturnValue"), EGPD_Output), Br->GetConditionPin());
							KExec->MakeLinkTo(Br->GetExecPin());
							UEdGraphPin* YExec = Br->GetThenPin();
							UEdGraphPin* Names = P5Lit(FString::Printf(TEXT("set=%d"), S.Id));
							for (const FFx& Fx : S.Fx)
							{
								const FString Path = Fx.bNiagara ? FString(TEXT("/Game/VFX/NS_Sleepy.NS_Sleepy")) : (Dir + Fx.Name + TEXT(".") + Fx.Name);
								UEdGraphPin* Obj = LoadByPath(YExec, Path);
								const FString Scale = FString::Printf(TEXT("%s.000000,%s.000000,%s.000000"), Fx.Scale, Fx.Scale, Fx.Scale);
								UK2Node_CallFunction* SE = nullptr;
								if (Fx.bNiagara)
								{
									if (!(NiagaraSpawnFn && NiagaraSystemClass)) continue;
									SE = MakeCall(Graph, NiagaraSpawnFn);
									Schema->TryCreateConnection(P5PureCast(Obj, NiagaraSystemClass), FindPinCI(SE, TEXT("SystemTemplate"), EGPD_Input));
								}
								else
								{
									SE = MakeCall(Graph, EmitterFn);
									Schema->TryCreateConnection(P5PureCast(Obj, UParticleSystem::StaticClass()), FindPinCI(SE, TEXT("EmitterTemplate"), EGPD_Input));
								}
								Schema->TryCreateConnection(KSelf, FindPinCI(SE, TEXT("WorldContextObject"), EGPD_Input));
								Schema->TryCreateConnection(MakeVarGet(TEXT("P6BurstLoc")), FindPinCI(SE, TEXT("Location"), EGPD_Input));
								if (UEdGraphPin* ScP = FindPinCI(SE, TEXT("Scale"), EGPD_Input)) Schema->TrySetDefaultValue(*ScP, Scale);
								LinkExec(YExec, SE);
								AddComp(YExec, FindPinCI(SE, TEXT("ReturnValue"), EGPD_Output));
								Names = P5Cat(Names, P5Cat(P5Lit(FString::Printf(TEXT(" %s(x%s)="), Fx.Name, Fx.Scale)), P5Name(Obj)));
							}
							// Log the set once per show (first burst); a failed load shows as None.
							UK2Node_CallFunction* First = MakeCall(Graph, UKismetMathLibrary::StaticClass()->FindFunctionByName(TEXT("EqualEqual_IntInt")));
							Schema->TryCreateConnection(MakeVarGet(TEXT("P7BurstNo")), FindPinCI(First, TEXT("A"), EGPD_Input));
							Schema->TrySetDefaultValue(*FindPinCI(First, TEXT("B"), EGPD_Input), TEXT("0"));
							UK2Node_IfThenElse* FirstBr = MakeBranch();
							Schema->TryCreateConnection(FindPinCI(First, TEXT("ReturnValue"), EGPD_Output), FirstBr->GetConditionPin());
							YExec->MakeLinkTo(FirstBr->GetExecPin());
							UEdGraphPin* SetLogExec = FirstBr->GetThenPin();
							EmitLogPin(Graph, Schema, ModApiClass, SetLogExec, KApi, KSelf, TEXT("[RoyalClaws] SeaProbe7 fireworks "), Names);
							KExec = Br->GetElsePin();
						}
						UE_LOG(LogRoyalClawsBuild, Display, TEXT("[SeaProbe7] fireworks sets: 1 P_Explosion+P_PressureWave, 2 P_Explosion_NoFire, 3 steamExplosion, 4 P_railSparks, 5 P_PressureWave_Large, 6 P_Smoke, 7 NS_Sleepy, 8 P_Explosion+P_railSparks; folder %s"), *Dir);
					}
				}

				// --- SeaProbe7Cleanup: destroy every spawned effect component ---
				{
					UEdGraphPin* CExec = FindPinCI(SeaProbe7CleanupEvt, UEdGraphSchema_K2::PN_Then.ToString(), EGPD_Output);
					if (bFwOk)
					{
						EmitForEachVarArray(CExec, TEXT("P7Comps"), TEXT("P7CompIdx"), [&](UEdGraphPin*& LExec, UEdGraphPin* CompPin) {
							UK2Node_CallFunction* Valid = MakeCall(Graph, UKismetSystemLibrary::StaticClass()->FindFunctionByName(TEXT("IsValid")));
							Schema->TryCreateConnection(CompPin, FindPinCI(Valid, TEXT("Object"), EGPD_Input));
							UK2Node_IfThenElse* VBr = MakeBranch();
							Schema->TryCreateConnection(FindPinCI(Valid, TEXT("ReturnValue"), EGPD_Output), VBr->GetConditionPin());
							LExec->MakeLinkTo(VBr->GetExecPin());
							UEdGraphPin* DoExec = VBr->GetThenPin();
							UK2Node_CallFunction* Kill = MakeCall(Graph, DestroyCompFn);
							Schema->TryCreateConnection(CompPin, FindPinCI(Kill, UEdGraphSchema_K2::PN_Self.ToString(), EGPD_Input));
							if (UEdGraphPin* ObjP = FindPinCI(Kill, TEXT("Object"), EGPD_Input)) Schema->TryCreateConnection(CompPin, ObjP);
							LinkExec(DoExec, Kill);
							UK2Node_VariableSet* M = MakeMergeSink();
							UEdGraphPin* MIn = FindPinCI(M, UEdGraphSchema_K2::PN_Execute.ToString(), EGPD_Input);
							DoExec->MakeLinkTo(MIn);
							VBr->GetElsePin()->MakeLinkTo(MIn);
							LExec = FindPinCI(M, UEdGraphSchema_K2::PN_Then.ToString(), EGPD_Output);
						});
						UK2Node_CallArrayFunction* Clr = MakeArrayFn(TEXT("Array_Clear"));
						check(Schema->TryCreateConnection(MakeVarGet(TEXT("P7Comps")), FindPinCI(Clr, TEXT("TargetArray"), EGPD_Input)));
						LinkExec(CExec, Clr);
					}
				}
			}

			// 2. Mural discount
			{
				UEdGraphPin* QExec = FindPinCI(SeaProbe5DiscEvt, UEdGraphSchema_K2::PN_Then.ToString(), EGPD_Output);
				UEdGraphPin* QSelf = nullptr;
				UEdGraphPin* QApi = nullptr;
				EmitGetModApi(Graph, ModApiClass, QExec, QSelf, QApi);
				UFunction* StrToDbl = UKismetStringLibrary::StaticClass()->FindFunctionByName(TEXT("Conv_StringToDouble"));
				UFunction* MulDbl = UKismetMathLibrary::StaticClass()->FindFunctionByName(TEXT("Multiply_DoubleDouble"));
				UFunction* DblToStr = UKismetStringLibrary::StaticClass()->FindFunctionByName(TEXT("Conv_DoubleToString"));
				UE_LOG(LogRoyalClawsBuild, Display, TEXT("[SeaProbe5] discount: Conv_StringToDouble=%d Multiply_DoubleDouble=%d Conv_DoubleToString=%d rows=Full,bonus1,bonus3 factor=0.9"),
					StrToDbl != nullptr, MulDbl != nullptr, DblToStr != nullptr);
				if (StrToDbl && MulDbl && DblToStr)
				{
					UEdGraphPin* OnExec = P5OptionOn(QExec, QApi, QSelf, TEXT("RoyalClaws-SeaProbeDiscount"));
					UK2Node_CallFunction* HouseStr = MakeCall(Graph, UKismetStringLibrary::StaticClass()->FindFunctionByName(TEXT("Conv_IntToString")));
					Schema->TryCreateConnection(MakeVarGet(TEXT("DisplayedHouse")), FindPinCI(HouseStr, TEXT("InInt"), EGPD_Input));
					EmitLogPin(Graph, Schema, ModApiClass, OnExec, QApi, QSelf, TEXT("[RoyalClaws] SeaProbe5 discount: scaling thresholds by 0.9 for house "),
						FindPinCI(HouseStr, TEXT("ReturnValue"), EGPD_Output));
					const TCHAR* Rows[3] = { TEXT("Full"), TEXT("bonus1"), TEXT("bonus3") };
					for (const TCHAR* Row : Rows)
					{
						auto ReadVal = [&]() -> UEdGraphPin* {
							UK2Node_CallFunction* R = MakeModApiCall(Graph, ModApiClass, TEXT("ReadDataTableValue"), QApi, QSelf);
							Schema->TrySetDefaultValue(*FindPinCI(R, TEXT("datatableName"), EGPD_Input), TEXT("TaxPaymentThresholds"));
							Schema->TrySetDefaultValue(*FindPinCI(R, TEXT("rowId"), EGPD_Input), Row);
							Schema->TrySetDefaultValue(*FindPinCI(R, TEXT("ColumnName"), EGPD_Input), TEXT("percentForReward"));
							LinkExec(OnExec, R);
							return FindPinCI(R, TEXT("ReturnValue"), EGPD_Output);
						};
						UEdGraphPin* Before = ReadVal();
						UK2Node_CallFunction* ToD = MakeCall(Graph, StrToDbl);
						Schema->TryCreateConnection(Before, FindPinCI(ToD, TEXT("InString"), EGPD_Input));
						UK2Node_CallFunction* Mul = MakeCall(Graph, MulDbl);
						Schema->TryCreateConnection(FindPinCI(ToD, TEXT("ReturnValue"), EGPD_Output), FindPinCI(Mul, TEXT("A"), EGPD_Input));
						Schema->TrySetDefaultValue(*FindPinCI(Mul, TEXT("B"), EGPD_Input), TEXT("0.9"));
						UK2Node_CallFunction* ToS = MakeCall(Graph, DblToStr);
						Schema->TryCreateConnection(FindPinCI(Mul, TEXT("ReturnValue"), EGPD_Output), FindPinCI(ToS, TEXT("InDouble"), EGPD_Input));
						UK2Node_CallFunction* W = MakeModApiCall(Graph, ModApiClass, TEXT("WriteDataTableValue"), QApi, QSelf);
						Schema->TrySetDefaultValue(*FindPinCI(W, TEXT("datatableName"), EGPD_Input), TEXT("TaxPaymentThresholds"));
						Schema->TrySetDefaultValue(*FindPinCI(W, TEXT("rowId"), EGPD_Input), Row);
						Schema->TrySetDefaultValue(*FindPinCI(W, TEXT("ColumnName"), EGPD_Input), TEXT("percentForReward"));
						Schema->TryCreateConnection(FindPinCI(ToS, TEXT("ReturnValue"), EGPD_Output), FindPinCI(W, TEXT("valueStringified"), EGPD_Input));
						LinkExec(OnExec, W);
						UEdGraphPin* After = ReadVal();
						UEdGraphPin* Line = P5Cat(P5Lit(FString::Printf(TEXT("%s before="), Row)), Before);
						Line = P5Cat(Line, P5Cat(P5Lit(TEXT(" wrote=")), FindPinCI(ToS, TEXT("ReturnValue"), EGPD_Output)));
						Line = P5Cat(Line, P5Cat(P5Lit(TEXT(" after=")), After));
						EmitLogPin(Graph, Schema, ModApiClass, OnExec, QApi, QSelf, TEXT("[RoyalClaws] SeaProbe5 discount: "), Line);
					}
				}
				else
				{
					EmitLog(Graph, Schema, ModApiClass, QExec, QApi, QSelf, TEXT("[RoyalClaws] SeaProbe5 discount: not wired in this build"));
				}
			}

			for (int32 i = P5Start; i < Graph->Nodes.Num(); ++i) Probe5Nodes.Add(Graph->Nodes[i]);
			UE_LOG(LogRoyalClawsBuild, Display, TEXT("[SeaProbe5] wired %d nodes"), Probe5Nodes.Num());
		}

		// --- Wire probe 7 (test build only): SeaProbe7Tithe ---
		// The gift screen cannot draw AgentLoss cards: each shows the raw title key, the placeholder texts "Title" and
		// "AgentLoss", and a missing-image icon. Every 0.25 s while the reward screen is open, find its text blocks and
		// rewrite them by their current text: a "sacrifice." key becomes its translated title, "Title" the Blood Tithe
		// heading and "AgentLoss" that card's cost line (rc.tithe.<card>.cost). On a screen with tithe cards, an image whose
		// texture name contains "error" or "warning" gets Baron Maine's portrait. Once per open it also logs the screen's
		// text and image widgets (up to 80 lines) so a miss can be fixed. Optional: Main removes these nodes if they fail.
		{
			const int32 P7Start = Graph->Nodes.Num();
			UEdGraphPin* TExec = FindPinCI(SeaProbe7TitheEvt, UEdGraphSchema_K2::PN_Then.ToString(), EGPD_Output);
			UEdGraphPin* TSelf = nullptr;
			UEdGraphPin* TApi = nullptr;
			EmitGetModApi(Graph, ModApiClass, TExec, TSelf, TApi);
			UFunction* FindDescFn = NaviUiClass ? NaviUiClass->FindFunctionByName(TEXT("FindDecendentsOfClasses")) : nullptr;
			UE_LOG(LogRoyalClawsBuild, Display, TEXT("[SeaProbe7] tithe: FindDecendentsOfClasses=%d LocWords=%d keys=sacrifice.tama.{craftsman,miner,sailor,laborers} heading=rc.tithe.heading cost=rc.tithe.<card>.cost icon=PinnedPortrait_2 match=\"sacrifice.\"/\"Title\"/\"AgentLoss\" image=error|warning"),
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

				UK2Node_IfThenElse* OpenBr = MakeBranch();
				Schema->TryCreateConnection(MakeVarGet(TEXT("bRewardScreenOpen")), OpenBr->GetConditionPin());
				TExec->MakeLinkTo(OpenBr->GetExecPin());
				UEdGraphPin* ClosedExec = OpenBr->GetElsePin();
				SetVar(ClosedExec, TEXT("P7Logged"), nullptr, TEXT("false"));
				SetVar(ClosedExec, TEXT("P7LogCount"), nullptr, TEXT("0"));
				UEdGraphPin* OExec = OpenBr->GetThenPin();

				UEdGraphPin* LmPin = EmitGetLocManager(Graph, Schema, OExec, TSelf);
				auto Word = [&](UEdGraphPin*& Exec, UEdGraphPin* KeyStr) -> UEdGraphPin* {
					UK2Node_CallFunction* N = EmitLocManagerCall(Graph, Schema, GLocApi.GetWordFromKey, LmPin, TSelf, Exec);
					if (UEdGraphPin* KP = FindParamPin(N, { UEdGraphSchema_K2::PC_Name, UEdGraphSchema_K2::PC_String }))
					{
						Schema->TryCreateConnection(ConvertStringLike(Graph, Schema, KeyStr, KP->PinType.PinCategory), KP);
					}
					return ConvertStringLike(Graph, Schema, FindFirstOutputDataPin(N), UEdGraphSchema_K2::PC_String);
				};
				// Sets the text block to Word(key) when that is a real word (not empty, not the key itself), and logs it.
				auto SetFromKey = [&](UEdGraphPin*& Exec, UEdGraphPin* TB, UEdGraphPin* KeyStr, const TCHAR* What) {
					UEdGraphPin* W = Word(Exec, KeyStr);
					If(Exec, And(Ne(W, nullptr, TEXT("")), Ne(W, KeyStr, nullptr)), [&](UEdGraphPin*& E) {
						UK2Node_CallFunction* SetT = MakeCall(Graph, UTextBlock::StaticClass()->FindFunctionByName(TEXT("SetText")));
						Schema->TryCreateConnection(TB, FindPinCI(SetT, UEdGraphSchema_K2::PN_Self.ToString(), EGPD_Input));
						Schema->TryCreateConnection(ConvertStringLike(Graph, Schema, W, UEdGraphSchema_K2::PC_Text), FindPinCI(SetT, TEXT("InText"), EGPD_Input));
						LinkExec(E, SetT);
						Log(E, TEXT("[RoyalClaws] SeaProbe7 tithe: patched "), Cat(MakeVarGet(TEXT("P7CurKey")), Cat(Lit(FString(TEXT(" ")) + What + TEXT(" -> ")), W)));
					});
				};
				const TCHAR* Cards[4] = { TEXT("craftsman"), TEXT("miner"), TEXT("sailor"), TEXT("laborers") };

				SetVar(OExec, TEXT("P7SawTithe"), nullptr, TEXT("false"));
				EmitForEachVarArray(OExec, TEXT("TargetWidgets"), TEXT("P7WIdx"), [&](UEdGraphPin*& WExec, UEdGraphPin* WSoft) {
					UEdGraphPin* WFail = nullptr;
					UEdGraphPin* WPin = EmitResolveSoft(WExec, WSoft, UUserWidget::StaticClass(), WFail);
					UK2Node_CallFunction* Vis = MakeCall(Graph, UWidget::StaticClass()->FindFunctionByName(TEXT("IsVisible")));
					Schema->TryCreateConnection(WPin, FindPinCI(Vis, UEdGraphSchema_K2::PN_Self.ToString(), EGPD_Input));
					If(WExec, And(Has(ObjName(WPin), TEXT("RewardSelectionScreen")), FindPinCI(Vis, TEXT("ReturnValue"), EGPD_Output)), [&](UEdGraphPin*& RExec) {
						// Text blocks
						UK2Node_CallFunction* FindTxts = MakeCall(Graph, FindDescFn);
						Schema->TryCreateConnection(WPin, FindPinCI(FindTxts, TEXT("searchRoot"), EGPD_Input));
						Schema->TryCreateConnection(MakeVarGet(TEXT("TextBlockClassArr")), FindPinCI(FindTxts, TEXT("candidateClasses"), EGPD_Input));
						Schema->TrySetDefaultValue(*FindPinCI(FindTxts, TEXT("ignoreHidden"), EGPD_Input), TEXT("false"));
						if (FindTxts->FindPin(UEdGraphSchema_K2::PN_Execute)) LinkExec(RExec, FindTxts);
						SetVar(RExec, TEXT("P7Texts"), FindPinCI(FindTxts, TEXT("ReturnValue"), EGPD_Output), nullptr);
						SetVar(RExec, TEXT("P7CurKey"), nullptr, TEXT(""));
						EmitForEachVarArray(RExec, TEXT("P7Texts"), TEXT("P7TIdx"), [&](UEdGraphPin*& LExec, UEdGraphPin* Child) {
							UK2Node_DynamicCast* CastTB = NewObject<UK2Node_DynamicCast>(Graph);
							CastTB->TargetType = UTextBlock::StaticClass();
							Graph->AddNode(CastTB, false, false);
							CastTB->CreateNewGuid();
							CastTB->PostPlacedNewNode();
							CastTB->SetPurity(true);
							CastTB->AllocateDefaultPins();
							Schema->TryCreateConnection(Child, FindPinCI(CastTB, UEdGraphSchema_K2::PN_ObjectToCast.ToString(), EGPD_Input));
							UEdGraphPin* TB = nullptr;
							for (UEdGraphPin* P : CastTB->Pins) { if (P && P->Direction == EGPD_Output && P->PinType.PinCategory == UEdGraphSchema_K2::PC_Object) { TB = P; break; } }
							check(TB);
							UK2Node_CallFunction* TBValid = MakeCall(Graph, UKismetSystemLibrary::StaticClass()->FindFunctionByName(TEXT("IsValid")));
							Schema->TryCreateConnection(TB, FindPinCI(TBValid, TEXT("Object"), EGPD_Input));
							If(LExec, FindPinCI(TBValid, TEXT("ReturnValue"), EGPD_Output), [&](UEdGraphPin*& E) {
								UK2Node_CallFunction* GetT = MakeCall(Graph, UTextBlock::StaticClass()->FindFunctionByName(TEXT("GetText")));
								Schema->TryCreateConnection(TB, FindPinCI(GetT, UEdGraphSchema_K2::PN_Self.ToString(), EGPD_Input));
								if (GetT->FindPin(UEdGraphSchema_K2::PN_Execute)) LinkExec(E, GetT);
								UK2Node_CallFunction* ToStr = MakeCall(Graph, UKismetTextLibrary::StaticClass()->FindFunctionByName(TEXT("Conv_TextToString")));
								Schema->TryCreateConnection(FindPinCI(GetT, TEXT("ReturnValue"), EGPD_Output), FindPinCI(ToStr, TEXT("InText"), EGPD_Input));
								SetVar(E, TEXT("P7Str"), FindPinCI(ToStr, TEXT("ReturnValue"), EGPD_Output), nullptr);
								UEdGraphPin* S = MakeVarGet(TEXT("P7Str"));

								// Widget tree log, once per open
								UK2Node_CallFunction* Lt = MakeCall(Graph, UKismetMathLibrary::StaticClass()->FindFunctionByName(TEXT("Less_IntInt")));
								Schema->TryCreateConnection(MakeVarGet(TEXT("P7LogCount")), FindPinCI(Lt, TEXT("A"), EGPD_Input));
								Schema->TrySetDefaultValue(*FindPinCI(Lt, TEXT("B"), EGPD_Input), TEXT("80"));
								UK2Node_CallFunction* NotLogged = MakeCall(Graph, UKismetMathLibrary::StaticClass()->FindFunctionByName(TEXT("Not_PreBool")));
								Schema->TryCreateConnection(MakeVarGet(TEXT("P7Logged")), FindPinCI(NotLogged, TEXT("A"), EGPD_Input));
								If(E, And(FindPinCI(NotLogged, TEXT("ReturnValue"), EGPD_Output), FindPinCI(Lt, TEXT("ReturnValue"), EGPD_Output)), [&](UEdGraphPin*& E2) {
									UK2Node_CallFunction* Par = MakeCall(Graph, UWidget::StaticClass()->FindFunctionByName(TEXT("GetParent")));
									Schema->TryCreateConnection(TB, FindPinCI(Par, UEdGraphSchema_K2::PN_Self.ToString(), EGPD_Input));
									UEdGraphPin* Line = Cat(Lit(TEXT("TextBlock ")), ObjName(TB));
									Line = Cat(Line, Cat(Lit(TEXT(" parent=")), ObjName(FindPinCI(Par, TEXT("ReturnValue"), EGPD_Output))));
									Line = Cat(Line, Cat(Lit(TEXT(" text=")), MakeVarGet(TEXT("P7Str"))));
									Log(E2, TEXT("[RoyalClaws] SeaProbe7 giftui: "), Line);
									UK2Node_CallFunction* Inc = MakeCall(Graph, UKismetMathLibrary::StaticClass()->FindFunctionByName(TEXT("Add_IntInt")));
									Schema->TryCreateConnection(MakeVarGet(TEXT("P7LogCount")), FindPinCI(Inc, TEXT("A"), EGPD_Input));
									Schema->TrySetDefaultValue(*FindPinCI(Inc, TEXT("B"), EGPD_Input), TEXT("1"));
									SetVar(E2, TEXT("P7LogCount"), FindPinCI(Inc, TEXT("ReturnValue"), EGPD_Output), nullptr);
								});

								// A raw "sacrifice." key: this card's title
								UK2Node_CallFunction* Starts = MakeCall(Graph, UKismetStringLibrary::StaticClass()->FindFunctionByName(TEXT("StartsWith")));
								Schema->TryCreateConnection(S, FindPinCI(Starts, TEXT("SourceString"), EGPD_Input));
								Schema->TrySetDefaultValue(*FindPinCI(Starts, TEXT("InPrefix"), EGPD_Input), TEXT("sacrifice."));
								If(E, FindPinCI(Starts, TEXT("ReturnValue"), EGPD_Output), [&](UEdGraphPin*& E2) {
									SetVar(E2, TEXT("P7CurKey"), MakeVarGet(TEXT("P7Str")), nullptr);
									SetVar(E2, TEXT("P7SawTithe"), nullptr, TEXT("true"));
									SetFromKey(E2, TB, MakeVarGet(TEXT("P7Str")), TEXT("title"));
								});
								// An already-patched title (after a reroll or an earlier pass) still marks its card
								for (const TCHAR* C : Cards)
								{
									const FString Key = FString(TEXT("sacrifice.tama.")) + C;
									UEdGraphPin* W = Word(E, Lit(Key));
									If(E, And(Eq(MakeVarGet(TEXT("P7Str")), W, nullptr), Ne(W, nullptr, TEXT(""))), [&](UEdGraphPin*& E2) {
										SetVar(E2, TEXT("P7CurKey"), nullptr, *Key);
										SetVar(E2, TEXT("P7SawTithe"), nullptr, TEXT("true"));
									});
								}
								UEdGraphPin* HaveCard = Ne(MakeVarGet(TEXT("P7CurKey")), nullptr, TEXT(""));
								If(E, And(HaveCard, Eq(MakeVarGet(TEXT("P7Str")), nullptr, TEXT("Title"))), [&](UEdGraphPin*& E2) {
									SetFromKey(E2, TB, Lit(TEXT("rc.tithe.heading")), TEXT("heading"));
								});
								UEdGraphPin* HaveCard2 = Ne(MakeVarGet(TEXT("P7CurKey")), nullptr, TEXT(""));
								If(E, And(HaveCard2, Eq(MakeVarGet(TEXT("P7Str")), nullptr, TEXT("AgentLoss"))), [&](UEdGraphPin*& E2) {
									UK2Node_CallFunction* Rep = MakeCall(Graph, UKismetStringLibrary::StaticClass()->FindFunctionByName(TEXT("Replace")));
									Schema->TryCreateConnection(MakeVarGet(TEXT("P7CurKey")), FindPinCI(Rep, TEXT("SourceString"), EGPD_Input));
									Schema->TrySetDefaultValue(*FindPinCI(Rep, TEXT("From"), EGPD_Input), TEXT("sacrifice.tama."));
									Schema->TrySetDefaultValue(*FindPinCI(Rep, TEXT("To"), EGPD_Input), TEXT("rc.tithe."));
									UEdGraphPin* CostKey = Cat(FindPinCI(Rep, TEXT("ReturnValue"), EGPD_Output), Lit(TEXT(".cost")));
									SetFromKey(E2, TB, CostKey, TEXT("cost"));
								});
							});
						});

						// Images: logged once per open; on a tithe screen, an error/warning icon becomes Baron Maine's portrait
						UK2Node_CallFunction* NotLoggedI = MakeCall(Graph, UKismetMathLibrary::StaticClass()->FindFunctionByName(TEXT("Not_PreBool")));
						Schema->TryCreateConnection(MakeVarGet(TEXT("P7Logged")), FindPinCI(NotLoggedI, TEXT("A"), EGPD_Input));
						If(RExec, Or(MakeVarGet(TEXT("P7SawTithe")), FindPinCI(NotLoggedI, TEXT("ReturnValue"), EGPD_Output)), [&](UEdGraphPin*& IExec) {
							UK2Node_CallFunction* FindImgs = MakeCall(Graph, FindDescFn);
							Schema->TryCreateConnection(WPin, FindPinCI(FindImgs, TEXT("searchRoot"), EGPD_Input));
							Schema->TryCreateConnection(MakeVarGet(TEXT("ImageClassArr")), FindPinCI(FindImgs, TEXT("candidateClasses"), EGPD_Input));
							Schema->TrySetDefaultValue(*FindPinCI(FindImgs, TEXT("ignoreHidden"), EGPD_Input), TEXT("false"));
							if (FindImgs->FindPin(UEdGraphSchema_K2::PN_Execute)) LinkExec(IExec, FindImgs);
							SetVar(IExec, TEXT("P7Imgs"), FindPinCI(FindImgs, TEXT("ReturnValue"), EGPD_Output), nullptr);
							FProperty* BrushProp = UImage::StaticClass()->FindPropertyByName(TEXT("Brush"));
							check(BrushProp);
							EmitForEachVarArray(IExec, TEXT("P7Imgs"), TEXT("P7IIdx"), [&](UEdGraphPin*& LExec, UEdGraphPin* Child) {
								UK2Node_DynamicCast* CastI = NewObject<UK2Node_DynamicCast>(Graph);
								CastI->TargetType = UImage::StaticClass();
								Graph->AddNode(CastI, false, false);
								CastI->CreateNewGuid();
								CastI->PostPlacedNewNode();
								CastI->SetPurity(true);
								CastI->AllocateDefaultPins();
								Schema->TryCreateConnection(Child, FindPinCI(CastI, UEdGraphSchema_K2::PN_ObjectToCast.ToString(), EGPD_Input));
								UEdGraphPin* Img = nullptr;
								for (UEdGraphPin* P : CastI->Pins) { if (P && P->Direction == EGPD_Output && P->PinType.PinCategory == UEdGraphSchema_K2::PC_Object) { Img = P; break; } }
								check(Img);
								UK2Node_CallFunction* IValid = MakeCall(Graph, UKismetSystemLibrary::StaticClass()->FindFunctionByName(TEXT("IsValid")));
								Schema->TryCreateConnection(Img, FindPinCI(IValid, TEXT("Object"), EGPD_Input));
								If(LExec, FindPinCI(IValid, TEXT("ReturnValue"), EGPD_Output), [&](UEdGraphPin*& E) {
									UK2Node_VariableGet* GetBrush = NewObject<UK2Node_VariableGet>(Graph);
									GetBrush->VariableReference.SetFromField<FProperty>(BrushProp, false);
									Graph->AddNode(GetBrush, false, false);
									GetBrush->CreateNewGuid();
									GetBrush->PostPlacedNewNode();
									GetBrush->AllocateDefaultPins();
									Schema->TryCreateConnection(Img, FindPinCI(GetBrush, UEdGraphSchema_K2::PN_Self.ToString(), EGPD_Input));
									UK2Node_CallFunction* GetRes = MakeCall(Graph, UWidgetBlueprintLibrary::StaticClass()->FindFunctionByName(TEXT("GetBrushResource")));
									Schema->TryCreateConnection(FindPinCI(GetBrush, TEXT("Brush"), EGPD_Output), FindPinCI(GetRes, TEXT("Brush"), EGPD_Input));
									SetVar(E, TEXT("P7Str"), ObjName(FindPinCI(GetRes, TEXT("ReturnValue"), EGPD_Output)), nullptr);
									UK2Node_CallFunction* Lt = MakeCall(Graph, UKismetMathLibrary::StaticClass()->FindFunctionByName(TEXT("Less_IntInt")));
									Schema->TryCreateConnection(MakeVarGet(TEXT("P7LogCount")), FindPinCI(Lt, TEXT("A"), EGPD_Input));
									Schema->TrySetDefaultValue(*FindPinCI(Lt, TEXT("B"), EGPD_Input), TEXT("80"));
									UK2Node_CallFunction* NotLogged = MakeCall(Graph, UKismetMathLibrary::StaticClass()->FindFunctionByName(TEXT("Not_PreBool")));
									Schema->TryCreateConnection(MakeVarGet(TEXT("P7Logged")), FindPinCI(NotLogged, TEXT("A"), EGPD_Input));
									If(E, And(FindPinCI(NotLogged, TEXT("ReturnValue"), EGPD_Output), FindPinCI(Lt, TEXT("ReturnValue"), EGPD_Output)), [&](UEdGraphPin*& E2) {
										UK2Node_CallFunction* Par = MakeCall(Graph, UWidget::StaticClass()->FindFunctionByName(TEXT("GetParent")));
										Schema->TryCreateConnection(Img, FindPinCI(Par, UEdGraphSchema_K2::PN_Self.ToString(), EGPD_Input));
										UEdGraphPin* Line = Cat(Lit(TEXT("Image ")), ObjName(Img));
										Line = Cat(Line, Cat(Lit(TEXT(" parent=")), ObjName(FindPinCI(Par, TEXT("ReturnValue"), EGPD_Output))));
										Line = Cat(Line, Cat(Lit(TEXT(" brush=")), MakeVarGet(TEXT("P7Str"))));
										Log(E2, TEXT("[RoyalClaws] SeaProbe7 giftui: "), Line);
										UK2Node_CallFunction* Inc = MakeCall(Graph, UKismetMathLibrary::StaticClass()->FindFunctionByName(TEXT("Add_IntInt")));
										Schema->TryCreateConnection(MakeVarGet(TEXT("P7LogCount")), FindPinCI(Inc, TEXT("A"), EGPD_Input));
										Schema->TrySetDefaultValue(*FindPinCI(Inc, TEXT("B"), EGPD_Input), TEXT("1"));
										SetVar(E2, TEXT("P7LogCount"), FindPinCI(Inc, TEXT("ReturnValue"), EGPD_Output), nullptr);
									});
									UEdGraphPin* Broken = Or(Has(MakeVarGet(TEXT("P7Str")), TEXT("error")), Has(MakeVarGet(TEXT("P7Str")), TEXT("warning")));
									If(E, And(MakeVarGet(TEXT("P7SawTithe")), Broken), [&](UEdGraphPin*& E2) {
										UK2Node_CallFunction* SetTex = MakeCall(Graph, UImage::StaticClass()->FindFunctionByName(TEXT("SetBrushFromTexture")));
										Schema->TryCreateConnection(Img, FindPinCI(SetTex, UEdGraphSchema_K2::PN_Self.ToString(), EGPD_Input));
										Schema->TryCreateConnection(MakeVarGet(TEXT("PinnedPortrait_2")), FindPinCI(SetTex, TEXT("Texture"), EGPD_Input));
										Schema->TrySetDefaultValue(*FindPinCI(SetTex, TEXT("bMatchSize"), EGPD_Input), TEXT("false"));
										LinkExec(E2, SetTex);
										UK2Node_CallFunction* White = MakeCall(Graph, UImage::StaticClass()->FindFunctionByName(TEXT("SetColorAndOpacity")));
										Schema->TryCreateConnection(Img, FindPinCI(White, UEdGraphSchema_K2::PN_Self.ToString(), EGPD_Input));
										Schema->TrySetDefaultValue(*FindPinCI(White, TEXT("InColorAndOpacity"), EGPD_Input), TEXT("(R=1.000000,G=1.000000,B=1.000000,A=1.000000)"));
										LinkExec(E2, White);
										Log(E2, TEXT("[RoyalClaws] SeaProbe7 tithe: patched icon "), Cat(ObjName(Img), Cat(Lit(TEXT(" was ")), MakeVarGet(TEXT("P7Str")))));
									});
								});
							});
							UK2Node_CallArrayFunction* ClrI = MakeArrayFn(TEXT("Array_Clear"));
							check(Schema->TryCreateConnection(MakeVarGet(TEXT("P7Imgs")), FindPinCI(ClrI, TEXT("TargetArray"), EGPD_Input)));
							LinkExec(IExec, ClrI);
						});
						UK2Node_CallArrayFunction* ClrT = MakeArrayFn(TEXT("Array_Clear"));
						check(Schema->TryCreateConnection(MakeVarGet(TEXT("P7Texts")), FindPinCI(ClrT, TEXT("TargetArray"), EGPD_Input)));
						LinkExec(RExec, ClrT);
						SetVar(RExec, TEXT("P7Logged"), nullptr, TEXT("true"));
					});
					UK2Node_VariableSet* M = MakeMergeSink();
					UEdGraphPin* MIn = FindPinCI(M, UEdGraphSchema_K2::PN_Execute.ToString(), EGPD_Input);
					WExec->MakeLinkTo(MIn);
					WFail->MakeLinkTo(MIn);
					WExec = FindPinCI(M, UEdGraphSchema_K2::PN_Then.ToString(), EGPD_Output);
				});
			}
			else
			{
				UE_LOG(LogRoyalClawsBuild, Warning, TEXT("[SeaProbe7] tithe not wired: FindDecendentsOfClasses or the loc word functions are missing"));
			}
			for (int32 i = P7Start; i < Graph->Nodes.Num(); ++i) Probe7Nodes.Add(Graph->Nodes[i]);
			UE_LOG(LogRoyalClawsBuild, Display, TEXT("[SeaProbe7] tithe wired %d nodes"), Probe7Nodes.Num());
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

			// Probe 5 (test build only): 0.2 s after the thresholds are written, SeaProbe5Discount (by name) may scale them.
			{
				UK2Node_CallFunction* DiscTimer = MakeCall(Graph, UKismetSystemLibrary::StaticClass()->FindFunctionByName(TEXT("K2_SetTimer")));
				Schema->TryCreateConnection(SelfPin, FindPinCI(DiscTimer, TEXT("Object"), EGPD_Input));
				Schema->TrySetDefaultValue(*FindPinCI(DiscTimer, TEXT("FunctionName"), EGPD_Input), TEXT("SeaProbe5Discount"));
				Schema->TrySetDefaultValue(*FindPinCI(DiscTimer, TEXT("Time"), EGPD_Input), TEXT("0.2"));
				Schema->TrySetDefaultValue(*FindPinCI(DiscTimer, TEXT("bLooping"), EGPD_Input), TEXT("false"));
				LinkExec(HExec, DiscTimer);
			}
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

			// Probe 4 (test build only): SeaProbe4 every 30 s, called by name so it can be removed without breaking this.
			UK2Node_CallFunction* Probe4Timer = MakeCall(Graph, UKismetSystemLibrary::StaticClass()->FindFunctionByName(TEXT("K2_SetTimer")));
			Schema->TryCreateConnection(SelfPin, FindPinCI(Probe4Timer, TEXT("Object"), EGPD_Input));
			Schema->TrySetDefaultValue(*FindPinCI(Probe4Timer, TEXT("FunctionName"), EGPD_Input), TEXT("SeaProbe4"));
			Schema->TrySetDefaultValue(*FindPinCI(Probe4Timer, TEXT("Time"), EGPD_Input), TEXT("30.0"));
			Schema->TrySetDefaultValue(*FindPinCI(Probe4Timer, TEXT("bLooping"), EGPD_Input), TEXT("true"));
			LinkExec(BeginThen, Probe4Timer);

			// Probe 5 (test build only): SeaProbe5Burst every 60 s, by name. It checks the Fireworks option itself.
			UK2Node_CallFunction* Probe5Timer = MakeCall(Graph, UKismetSystemLibrary::StaticClass()->FindFunctionByName(TEXT("K2_SetTimer")));
			Schema->TryCreateConnection(SelfPin, FindPinCI(Probe5Timer, TEXT("Object"), EGPD_Input));
			Schema->TrySetDefaultValue(*FindPinCI(Probe5Timer, TEXT("FunctionName"), EGPD_Input), TEXT("SeaProbe5Burst"));
			Schema->TrySetDefaultValue(*FindPinCI(Probe5Timer, TEXT("Time"), EGPD_Input), TEXT("60.0"));
			Schema->TrySetDefaultValue(*FindPinCI(Probe5Timer, TEXT("bLooping"), EGPD_Input), TEXT("true"));
			LinkExec(BeginThen, Probe5Timer);

			// Probe 7 (test build only): SeaProbe7Tithe every 0.25 s, by name. It does nothing unless the reward screen is open.
			UK2Node_CallFunction* Probe7Timer = MakeCall(Graph, UKismetSystemLibrary::StaticClass()->FindFunctionByName(TEXT("K2_SetTimer")));
			Schema->TryCreateConnection(SelfPin, FindPinCI(Probe7Timer, TEXT("Object"), EGPD_Input));
			Schema->TrySetDefaultValue(*FindPinCI(Probe7Timer, TEXT("FunctionName"), EGPD_Input), TEXT("SeaProbe7Tithe"));
			Schema->TrySetDefaultValue(*FindPinCI(Probe7Timer, TEXT("Time"), EGPD_Input), TEXT("0.25"));
			Schema->TrySetDefaultValue(*FindPinCI(Probe7Timer, TEXT("bLooping"), EGPD_Input), TEXT("true"));
			LinkExec(BeginThen, Probe7Timer);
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
			// Sea map probe (probe build only): SeaProbe every 60 timer ticks (probe 4: was 10, cut to keep modlog short).
			{
				UK2Node_CallFunction* AddP = MakeCall(Graph, UKismetMathLibrary::StaticClass()->FindFunctionByName(TEXT("Add_IntInt")));
				Schema->TryCreateConnection(MakeVarGet(TEXT("SeaProbeTicks")), FindPinCI(AddP, TEXT("A"), EGPD_Input));
				Schema->TrySetDefaultValue(*FindPinCI(AddP, TEXT("B"), EGPD_Input), TEXT("1"));
				UK2Node_CallFunction* ModP = MakeCall(Graph, UKismetMathLibrary::StaticClass()->FindFunctionByName(TEXT("Percent_IntInt")));
				Schema->TryCreateConnection(FindPinCI(AddP, TEXT("ReturnValue"), EGPD_Output), FindPinCI(ModP, TEXT("A"), EGPD_Input));
				Schema->TrySetDefaultValue(*FindPinCI(ModP, TEXT("B"), EGPD_Input), TEXT("60"));
				UK2Node_VariableSet* SaveP = MakeVarSet(TEXT("SeaProbeTicks"));
				Schema->TryCreateConnection(FindPinCI(ModP, TEXT("ReturnValue"), EGPD_Output), FindPinCI(SaveP, TEXT("SeaProbeTicks"), EGPD_Input));
				LinkExec(TExec, SaveP);
				UK2Node_CallFunction* ProbeDue = MakeCall(Graph, UKismetMathLibrary::StaticClass()->FindFunctionByName(TEXT("EqualEqual_IntInt")));
				Schema->TryCreateConnection(MakeVarGet(TEXT("SeaProbeTicks")), FindPinCI(ProbeDue, TEXT("A"), EGPD_Input));
				Schema->TrySetDefaultValue(*FindPinCI(ProbeDue, TEXT("B"), EGPD_Input), TEXT("0"));
				UK2Node_IfThenElse* ProbeBr = MakeBranch();
				Schema->TryCreateConnection(FindPinCI(ProbeDue, TEXT("ReturnValue"), EGPD_Output), ProbeBr->GetConditionPin());
				TExec->MakeLinkTo(ProbeBr->GetExecPin());
				UEdGraphPin* DoProbeExec = ProbeBr->GetThenPin();
				EmitCallSelfEvt(DoProbeExec, TEXT("SeaProbe"));
				UK2Node_VariableSet* MergeP = MakeMergeSink();
				UEdGraphPin* MergePIn = FindPinCI(MergeP, UEdGraphSchema_K2::PN_Execute.ToString(), EGPD_Input);
				DoProbeExec->MakeLinkTo(MergePIn);
				ProbeBr->GetElsePin()->MakeLinkTo(MergePIn);
				TExec = FindPinCI(MergeP, UEdGraphSchema_K2::PN_Then.ToString(), EGPD_Output);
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
			// Probe 5 (test build only): one firework burst 2 s after docking, by name (its own event, so the 60 s loop keeps running).
			{
				UK2Node_CallFunction* DockBurstTimer = MakeCall(Graph, UKismetSystemLibrary::StaticClass()->FindFunctionByName(TEXT("K2_SetTimer")));
				Schema->TryCreateConnection(SelfPin, FindPinCI(DockBurstTimer, TEXT("Object"), EGPD_Input));
				Schema->TrySetDefaultValue(*FindPinCI(DockBurstTimer, TEXT("FunctionName"), EGPD_Input), TEXT("SeaProbe5DockBurst"));
				Schema->TrySetDefaultValue(*FindPinCI(DockBurstTimer, TEXT("Time"), EGPD_Input), TEXT("2.0"));
				Schema->TrySetDefaultValue(*FindPinCI(DockBurstTimer, TEXT("bLooping"), EGPD_Input), TEXT("false"));
				LinkExec(ArrExec, DockBurstTimer);
			}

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

		// Probe 7 safety net: trial compile; if BP_MapLoad has errors, log them and drop the probe 7 (Blood Tithe card) nodes first.
		{
			FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(BP);
			FKismetEditorUtilities::CompileBlueprint(BP, EBlueprintCompileOptions::SkipGarbageCollection);
			if (BP->Status == BS_Error)
			{
				for (UEdGraphNode* N : Graph->Nodes)
				{
					if (N && N->bHasCompilerMessage && N->ErrorType <= 1 /* EMessageSeverity::Error */)
					{
						UE_LOG(LogRoyalClawsBuild, Warning, TEXT("[SeaProbe7] compile error on %s (%s): %s"), *N->GetName(),
							Probe7Nodes.Contains(N) ? TEXT("probe 7") : (Probe5Nodes.Contains(N) ? TEXT("probe 5") : (Probe4Nodes.Contains(N) ? TEXT("probe 4") : TEXT("main"))), *N->ErrorMsg);
					}
				}
				int32 Removed7 = 0;
				for (UEdGraphNode* N : Probe7Nodes)
				{
					if (N && Graph->Nodes.Contains(N)) { FBlueprintEditorUtils::RemoveNode(BP, N, true); ++Removed7; }
				}
				UE_LOG(LogRoyalClawsBuild, Warning, TEXT("[SeaProbe7] BP_MapLoad did not compile with probe 7: removed %d nodes, building without it"), Removed7);
			}
			else
			{
				UE_LOG(LogRoyalClawsBuild, Display, TEXT("[SeaProbe7] BP_MapLoad compiled with probe 7 (%d nodes)"), Probe7Nodes.Num());
			}
		}

		// Probe 5 safety net: trial compile; if BP_MapLoad has errors, log them and drop the probe 5 nodes first.
		{
			FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(BP);
			FKismetEditorUtilities::CompileBlueprint(BP, EBlueprintCompileOptions::SkipGarbageCollection);
			if (BP->Status == BS_Error)
			{
				for (UEdGraphNode* N : Graph->Nodes)
				{
					if (N && N->bHasCompilerMessage && N->ErrorType <= 1 /* EMessageSeverity::Error */)
					{
						UE_LOG(LogRoyalClawsBuild, Warning, TEXT("[SeaProbe5] compile error on %s (%s): %s"), *N->GetName(),
							Probe5Nodes.Contains(N) ? TEXT("probe 5") : (Probe4Nodes.Contains(N) ? TEXT("probe 4") : TEXT("main")), *N->ErrorMsg);
					}
				}
				int32 Removed5 = 0;
				for (UEdGraphNode* N : Probe5Nodes)
				{
					if (N && Graph->Nodes.Contains(N)) { FBlueprintEditorUtils::RemoveNode(BP, N, true); ++Removed5; }
				}
				UE_LOG(LogRoyalClawsBuild, Warning, TEXT("[SeaProbe5] BP_MapLoad did not compile with probe 5: removed %d nodes, building without it"), Removed5);
			}
			else
			{
				UE_LOG(LogRoyalClawsBuild, Display, TEXT("[SeaProbe5] BP_MapLoad compiled with probe 5 (%d nodes)"), Probe5Nodes.Num());
			}
		}

		// Probe 4 safety net: trial compile; if BP_MapLoad has errors, log them, drop the probe 4 nodes and build on.
		{
			FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(BP);
			FKismetEditorUtilities::CompileBlueprint(BP, EBlueprintCompileOptions::SkipGarbageCollection);
			if (BP->Status == BS_Error)
			{
				for (UEdGraphNode* N : Graph->Nodes)
				{
					if (N && N->bHasCompilerMessage && N->ErrorType <= 1 /* EMessageSeverity::Error */)
					{
						UE_LOG(LogRoyalClawsBuild, Warning, TEXT("[SeaProbe4] compile error on %s (%s): %s"), *N->GetName(),
							Probe4Nodes.Contains(N) ? TEXT("probe 4") : TEXT("main"), *N->ErrorMsg);
					}
				}
				int32 Removed = 0;
				for (UEdGraphNode* N : Probe4Nodes)
				{
					if (N && Graph->Nodes.Contains(N)) { FBlueprintEditorUtils::RemoveNode(BP, N, true); ++Removed; }
				}
				UE_LOG(LogRoyalClawsBuild, Warning, TEXT("[SeaProbe4] BP_MapLoad did not compile with probe 4: removed %d nodes, building without it"), Removed);
			}
			else
			{
				UE_LOG(LogRoyalClawsBuild, Display, TEXT("[SeaProbe4] BP_MapLoad compiled with probe 4 (%d nodes)"), Probe4Nodes.Num());
			}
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
		for (int32 i = 0; i < 3; ++i) Pal->ExplicitAssets.Add(TaxDossiers[i]);
		for (int32 i = 0; i < 3; ++i) Pal->ExplicitAssets.Add(DockMedallions[i]);
		for (UObject* Obj : MuralAssets) Pal->ExplicitAssets.Add(Obj);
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
