#include "RoyalClawsBuildCommandlet.h"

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

	bool ParseTsvFile(const FString& FilePath, TArray<FTsvCommand>& OutCmds)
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
				OutCmds.Add({ Parts[0], Parts[1], Parts[2], Parts[3] });
			}
			else if (Parts.Num() == 2)
			{
				OutCmds.Add({ TEXT("STRING"), TEXT("en"), Parts[0], Parts[1] });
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

	void EmitAddStringsBatch(
		UEdGraph* Graph,
		const UEdGraphSchema_K2* Schema,
		UClass* ModApiClass,
		UEdGraphPin*& TailExec,
		UEdGraphPin* ModApiPin,
		UEdGraphPin* SelfPin,
		const TArray<TPair<FString, FString>>& StringPairs)
	{
		if (StringPairs.Num() == 0) return;

		for (const FString& Lang : { FString(TEXT("dev")), FString(TEXT("en")) })
		{
			UK2Node_CallFunction* AddStr = MakeModApiCall(Graph, ModApiClass, TEXT("AddNewStrings"), ModApiPin, SelfPin);
			Schema->TrySetDefaultValue(*FindPinCI(AddStr, TEXT("langId"), EGPD_Input), Lang);
			UEdGraphPin* MapInPin = FindPinCI(AddStr, TEXT("idStringPairs"), EGPD_Input);

			UK2Node_MakeMap* MakeMap = NewObject<UK2Node_MakeMap>(Graph);
			MakeMap->NumInputs = 1;
			Graph->AddNode(MakeMap, false, false);
			MakeMap->CreateNewGuid();
			MakeMap->PostPlacedNewNode();
			MakeMap->AllocateDefaultPins();

			UEdGraphPin* MapOutPin = MakeMap->GetOutputPin();
			const bool bConnected = Schema->TryCreateConnection(MapOutPin, MapInPin);
			check(bConnected);

			for (int32 i = 1; i < StringPairs.Num(); ++i)
			{
				MakeMap->AddInputPin();
			}

			TArray<UEdGraphPin*> KeyPins, ValPins;
			MakeMap->GetKeyAndValuePins(KeyPins, ValPins);
			check(KeyPins.Num() == StringPairs.Num() && ValPins.Num() == StringPairs.Num());

			for (int32 i = 0; i < StringPairs.Num(); ++i)
			{
				Schema->TrySetDefaultValue(*KeyPins[i], StringPairs[i].Key);
				Schema->TrySetDefaultValue(*ValPins[i], StringPairs[i].Value);
			}

			LinkExec(TailExec, AddStr);
		}
	}

	void EmitTsvCommands(
		UEdGraph* Graph,
		const UEdGraphSchema_K2* Schema,
		UClass* ModApiClass,
		UEdGraphPin*& TailExec,
		UEdGraphPin* ModApiPin,
		UEdGraphPin* SelfPin,
		const TArray<FTsvCommand>& Cmds)
	{
		TArray<TPair<FString, FString>> StringsBatch;
		for (const FTsvCommand& Cmd : Cmds)
		{
			if (Cmd.Op == TEXT("ADD_ROW"))
			{
				UK2Node_CallFunction* AddRow = MakeModApiCall(Graph, ModApiClass, TEXT("AddDataTableRow"), ModApiPin, SelfPin);
				Schema->TrySetDefaultValue(*FindPinCI(AddRow, TEXT("datatableName"), EGPD_Input), Cmd.TableOrLang);
				Schema->TrySetDefaultValue(*FindPinCI(AddRow, TEXT("rowId"), EGPD_Input), Cmd.Target);
				LinkExec(TailExec, AddRow);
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
				StringsBatch.Add({ Cmd.Target, Cmd.Value });
			}
		}
		EmitAddStringsBatch(Graph, Schema, ModApiClass, TailExec, ModApiPin, SelfPin, StringsBatch);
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

	UWidgetBlueprint* CreateEnvoyCardWidget(
		const FString& PkgPath,
		const FString& AssetName,
		UTexture2D* PortraitTex,
		const FLinearColor& AccentColor,
		const FString& HeaderStr,
		const FString& NameStr,
		const FString& DescStr)
	{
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
		CSlot->SetAnchors(FAnchors(1.0f, 0.0f, 1.0f, 0.0f));
		CSlot->SetAlignment(FVector2D(1.0f, 0.0f));
		CSlot->SetPosition(FVector2D(-24.f, 88.f));
		CSlot->SetAutoSize(true);

		UBorder* InnerBg = Tree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("InnerBg"));
		InnerBg->SetBrushColor(FLinearColor(0.035f, 0.035f, 0.045f, 0.94f));
		InnerBg->SetPadding(FMargin(12.f));
		InnerBg->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
		OuterFrame->SetContent(InnerBg);

		UHorizontalBox* Row = Tree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), TEXT("MainRow"));
		Row->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
		InnerBg->SetContent(Row);

		USizeBox* PBox = Tree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("PortraitBox"));
		PBox->SetWidthOverride(112.f);
		PBox->SetHeightOverride(112.f);
		PBox->SetVisibility(ESlateVisibility::SelfHitTestInvisible);

		UImage* PImg = Tree->ConstructWidget<UImage>(UImage::StaticClass(), TEXT("PortraitImg"));
		FSlateBrush Brush;
		Brush.SetResourceObject(PortraitTex);
		Brush.ImageSize = FVector2D(112.f, 112.f);
		Brush.DrawAs = ESlateBrushDrawType::Image;
		PImg->SetBrush(Brush);
		PImg->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
		PBox->SetContent(PImg);

		UHorizontalBoxSlot* ImgSlot = Row->AddChildToHorizontalBox(PBox);
		ImgSlot->SetPadding(FMargin(0.f, 0.f, 14.f, 0.f));
		ImgSlot->SetVerticalAlignment(VAlign_Center);

		UVerticalBox* Col = Tree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("TextCol"));
		Col->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
		UHorizontalBoxSlot* ColSlot = Row->AddChildToHorizontalBox(Col);
		ColSlot->SetVerticalAlignment(VAlign_Center);

		auto AddTxt = [&](const FName& WName, const FString& Str, int32 FontSize, const FLinearColor& ColTint, float BottomPad) {
			UTextBlock* T = Tree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), WName);
			T->SetText(FText::FromString(Str));
			FSlateFontInfo F = T->GetFont();
			F.Size = FontSize;
			T->SetFont(F);
			T->SetColorAndOpacity(FSlateColor(ColTint));
			T->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
			UVerticalBoxSlot* VSlot = Col->AddChildToVerticalBox(T);
			VSlot->SetPadding(FMargin(0.f, 0.f, 0.f, BottomPad));
			return T;
		};

		AddTxt(TEXT("HeaderTxt"), HeaderStr, 9, AccentColor, 3.f);
		AddTxt(TEXT("NameTxt"), NameStr, 14, FLinearColor(0.98f, 0.96f, 0.90f, 1.0f), 5.f);
		AddTxt(TEXT("DescTxt"), DescStr, 10, FLinearColor(0.85f, 0.83f, 0.78f, 1.0f), 0.f);

		// --- Close (X) button, top-right of the card ---
		USizeBox* CloseBox = Tree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("CloseBox"));
		CloseBox->SetWidthOverride(22.f);
		CloseBox->SetHeightOverride(22.f);
		UButton* CloseBtn = Tree->ConstructWidget<UButton>(UButton::StaticClass(), TEXT("CloseBtn"));
		CloseBtn->bIsVariable = true;
		CloseBtn->SetBackgroundColor(FLinearColor(AccentColor.R * 0.5f, AccentColor.G * 0.5f, AccentColor.B * 0.5f, 0.9f));
		CloseBtn->SetToolTipText(FText::FromString(TEXT("Dismiss")));
		CloseBtn->SetVisibility(ESlateVisibility::Visible);
		UTextBlock* CloseTxt = Tree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("CloseTxt"));
		CloseTxt->SetText(FText::FromString(TEXT("X")));
		{
			FSlateFontInfo F = CloseTxt->GetFont();
			F.Size = 10;
			CloseTxt->SetFont(F);
		}
		CloseTxt->SetColorAndOpacity(FSlateColor(FLinearColor(0.98f, 0.96f, 0.90f, 1.0f)));
		CloseTxt->SetVisibility(ESlateVisibility::HitTestInvisible);
		if (UButtonSlot* BSlot = Cast<UButtonSlot>(CloseBtn->AddChild(CloseTxt)))
		{
			BSlot->SetPadding(FMargin(0.f));
			BSlot->SetHorizontalAlignment(HAlign_Center);
			BSlot->SetVerticalAlignment(VAlign_Center);
		}
		CloseBox->SetContent(CloseBtn);
		UHorizontalBoxSlot* CloseSlot = Row->AddChildToHorizontalBox(CloseBox);
		CloseSlot->SetPadding(FMargin(10.f, 0.f, 0.f, 0.f));
		CloseSlot->SetVerticalAlignment(VAlign_Top);

		FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(WBP);
		FKismetEditorUtilities::CompileBlueprint(WBP, EBlueprintCompileOptions::SkipGarbageCollection);

		// --- Wire CloseBtn.OnClicked -> RemoveFromParent (self) ---
		{
			UEdGraph* EvGraph = FBlueprintEditorUtils::FindEventGraph(WBP);
			UClass* Skel = WBP->SkeletonGeneratedClass ? WBP->SkeletonGeneratedClass.Get() : WBP->GeneratedClass.Get();
			FObjectProperty* BtnProp = Skel ? FindFProperty<FObjectProperty>(Skel, TEXT("CloseBtn")) : nullptr;
			FMulticastDelegateProperty* ClickProp = FindFProperty<FMulticastDelegateProperty>(UButton::StaticClass(), TEXT("OnClicked"));
			if (EvGraph && BtnProp && ClickProp)
			{
				UK2Node_ComponentBoundEvent* ClickEvt = NewObject<UK2Node_ComponentBoundEvent>(EvGraph);
				ClickEvt->InitializeComponentBoundEventParams(BtnProp, ClickProp);
				EvGraph->AddNode(ClickEvt, false, false);
				ClickEvt->CreateNewGuid();
				ClickEvt->PostPlacedNewNode();
				ClickEvt->AllocateDefaultPins();

				UK2Node_CallFunction* RemoveNode = NewObject<UK2Node_CallFunction>(EvGraph);
				RemoveNode->SetFromFunction(UWidget::StaticClass()->FindFunctionByName(TEXT("RemoveFromParent")));
				EvGraph->AddNode(RemoveNode, false, false);
				RemoveNode->CreateNewGuid();
				RemoveNode->PostPlacedNewNode();
				RemoveNode->AllocateDefaultPins();

				const UEdGraphSchema_K2* K2 = GetDefault<UEdGraphSchema_K2>();
				K2->TryCreateConnection(
					FindPinCI(ClickEvt, UEdGraphSchema_K2::PN_Then.ToString(), EGPD_Output),
					FindPinCI(RemoveNode, UEdGraphSchema_K2::PN_Execute.ToString(), EGPD_Input));
				UE_LOG(LogRoyalClawsBuild, Display, TEXT("%s: wired CloseBtn.OnClicked -> RemoveFromParent"), *AssetName);

				FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(WBP);
				FKismetEditorUtilities::CompileBlueprint(WBP, EBlueprintCompileOptions::SkipGarbageCollection);
			}
			else
			{
				UE_LOG(LogRoyalClawsBuild, Error, TEXT("%s: could not wire close button (graph=%d prop=%d delegate=%d)"), *AssetName, EvGraph != nullptr, BtnProp != nullptr, ClickProp != nullptr);
				return nullptr;
			}
		}
		if (WBP->Status == BS_Error)
		{
			UE_LOG(LogRoyalClawsBuild, Error, TEXT("WidgetBlueprint %s compiled with errors!"), *AssetName);
			return nullptr;
		}
		if (!SaveAssetPackage(Pkg, WBP)) return nullptr;
		return WBP;
	}

	UWidgetBlueprint* CreateTaxDossierWidget(
		const FString& PkgPath,
		const FString& AssetName,
		UTexture2D* PortraitTex,
		const FLinearColor& AccentColor,
		const FString& HeaderStr,
		const FString& NameStr,
		const FString& MottoStr,
		const FString& ThresholdsStr,
		const FString& RewardsStr,
		const FString& SpecialStr)
	{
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

		auto AddTxt = [&](UVerticalBox* Parent, const FName& WName, const FString& Str, int32 FontSize, const FLinearColor& ColTint, float BottomPad) {
			UTextBlock* T = Tree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), WName);
			T->SetText(FText::FromString(Str));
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

		AddTxt(TitleCol, TEXT("HeaderTxt"), HeaderStr, 11, AccentColor, 4.f);
		AddTxt(TitleCol, TEXT("NameTxt"), NameStr, 20, FLinearColor(0.98f, 0.96f, 0.90f, 1.0f), 8.f);
		AddTxt(TitleCol, TEXT("MottoTxt"), MottoStr, 12, FLinearColor(0.84f, 0.82f, 0.76f, 1.0f), 0.f);

		// Body Sections
		const FLinearColor GoldCol(0.88f, 0.74f, 0.42f, 1.0f);
		const FLinearColor BodyCol(0.90f, 0.89f, 0.85f, 1.0f);
		AddTxt(MainCol, TEXT("ThreshHdr"), TEXT("TAX & STANDING THRESHOLDS"), 12, GoldCol, 4.f);
		AddTxt(MainCol, TEXT("ThreshTxt"), ThresholdsStr, 11, BodyCol, 12.f);
		AddTxt(MainCol, TEXT("RewardsHdr"), TEXT("GIFT SUPPLIES & PATRONAGE POOLS"), 12, GoldCol, 4.f);
		AddTxt(MainCol, TEXT("RewardsTxt"), RewardsStr, 11, BodyCol, 12.f);
		AddTxt(MainCol, TEXT("SpecialHdr"), TEXT("HOUSE DECREE & MODIFIERS"), 12, AccentColor, 4.f);
		AddTxt(MainCol, TEXT("SpecialTxt"), SpecialStr, 11, BodyCol, 0.f);

		FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(WBP);
		FKismetEditorUtilities::CompileBlueprint(WBP, EBlueprintCompileOptions::SkipGarbageCollection);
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
		const FString& ShortNameStr)
	{
		UPackage* Pkg = CreatePackage(*PkgPath);
		UWidgetBlueprintFactory* Factory = NewObject<UWidgetBlueprintFactory>();
		Factory->ParentClass = SpatialDockNotifClass;
		UWidgetBlueprint* WBP = CastChecked<UWidgetBlueprint>(
			Factory->FactoryCreateNew(UWidgetBlueprint::StaticClass(), Pkg, FName(*AssetName), RF_Public | RF_Standalone, nullptr, GWarn));

		FEdGraphPinType ArcoWidgetObjType(UEdGraphSchema_K2::PC_Object, NAME_None, ArcoWidgetBaseClass, EPinContainerType::None, false, FEdGraphTerminalType());
		FBlueprintEditorUtils::AddMemberVariable(WBP, TEXT("ForwardTargetWidget"), ArcoWidgetObjType);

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
				const TCHAR* LetterKeys[3] = {
					TEXT("letter.royalclaws.arrive.persiana"),
					TEXT("letter.royalclaws.arrive.birman"),
					TEXT("letter.royalclaws.arrive.tama"),
				};
				const TCHAR* LetterTitles[3] = {
					TEXT("rc.letter.arrive.persiana.title"),
					TEXT("rc.letter.arrive.birman.title"),
					TEXT("rc.letter.arrive.tama.title"),
				};
				const TCHAR* LetterBodies[3] = {
					TEXT("rc.letter.arrive.persiana.p2"),
					TEXT("rc.letter.arrive.birman.p2"),
					TEXT("rc.letter.arrive.tama.p2"),
				};
				for (int32 i = 0; i < 3; ++i)
				{
					const FName NotifVar(*FString::Printf(TEXT("PreArrivalNotif_%d"), i));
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
							PKey->ImportText_Direct(LetterKeys[i], PKey->ContainerPtrToValuePtr<void>(StructPtr), CDO, PPF_None);
						if (FProperty* PTitle = SP->Struct->FindPropertyByName(TEXT("customTitle")))
							PTitle->ImportText_Direct(LetterTitles[i], PTitle->ContainerPtrToValuePtr<void>(StructPtr), CDO, PPF_None);
						if (FProperty* PText = SP->Struct->FindPropertyByName(TEXT("customText")))
							PText->ImportText_Direct(LetterBodies[i], PText->ContainerPtrToValuePtr<void>(StructPtr), CDO, PPF_None);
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
	UClass* NauticalIslandClass = nullptr; // optional: only the IslandProbe test uses it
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
		else if (CName == TEXT("NauticalIsland") && It->GetPathName().Contains(TEXT("NauticalKit"))) NauticalIslandClass = *It;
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
	const TArray<FString> AudioNames = {
		TEXT("VO_Persiana_Mission"),
		TEXT("VO_Birman_Mission"),
		TEXT("VO_Tama_Mission"),
		TEXT("VO_Persiana_Q1"), TEXT("VO_Persiana_Q2"), TEXT("VO_Persiana_Q3"), TEXT("VO_Persiana_Q4"), TEXT("VO_Persiana_Q5"),
		TEXT("VO_Birman_Q1"),   TEXT("VO_Birman_Q2"),   TEXT("VO_Birman_Q3"),   TEXT("VO_Birman_Q4"),   TEXT("VO_Birman_Q5"),
		TEXT("VO_Tama_Q1"),     TEXT("VO_Tama_Q2"),     TEXT("VO_Tama_Q3"),     TEXT("VO_Tama_Q4"),     TEXT("VO_Tama_Q5"),
		// One line per live fixed quest slot (FIXED_QUEST_SLOTS in generate_mod_data.py), speaking that slot's letter body.
		TEXT("VO_Persiana_Slot1"), TEXT("VO_Persiana_Slot2"), TEXT("VO_Birman_Slot3"), TEXT("VO_Birman_Slot4"), TEXT("VO_Tama_Slot5"),
	};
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

	// 3. Create the 3 Royal Envoy HUD Portrait Card WidgetBlueprints (WBP_Envoy_0, WBP_Envoy_1, WBP_Envoy_2)
	UWidgetBlueprint* EnvoyCards[3] = { nullptr, nullptr, nullptr };
	EnvoyCards[0] = CreateEnvoyCardWidget(
		TEXT("/Game/Mods/RoyalClaws/WBP_Envoy_Persiana"), TEXT("WBP_Envoy_Persiana"),
		CastChecked<UTexture2D>(ImportedTextures[0]),
		FLinearColor(0.76f, 0.65f, 0.92f, 1.0f),
		TEXT("ROYAL HOUSE OF THE CLAW • ACTIVE ENVOY"),
		TEXT("Lady Persiana (Benevolent Patroness)"),
		TEXT("100% Full • 115%+ Bonus (2 Gifts) • Forgiving on Shortfalls\nRewards: Master Craftsman, Fine Tea, Pastries & Good Weather"));
	EnvoyCards[1] = CreateEnvoyCardWidget(
		TEXT("/Game/Mods/RoyalClaws/WBP_Envoy_Birman"), TEXT("WBP_Envoy_Birman"),
		CastChecked<UTexture2D>(ImportedTextures[1]),
		FLinearColor(0.35f, 0.72f, 0.88f, 1.0f),
		TEXT("ROYAL HOUSE OF THE CLAW • ACTIVE ENVOY"),
		TEXT("Admiral Birman (Royal Navy Inspector)"),
		TEXT("100% Quota • 125%+ Surplus (2 Gifts) • Strict Penalties\nRewards: Trained Sailors, Steel, Ordnance & Fair Winds"));
	EnvoyCards[2] = CreateEnvoyCardWidget(
		TEXT("/Game/Mods/RoyalClaws/WBP_Envoy_Tama"), TEXT("WBP_Envoy_Tama"),
		CastChecked<UTexture2D>(ImportedTextures[2]),
		FLinearColor(0.92f, 0.22f, 0.18f, 1.0f),
		TEXT("ROYAL HOUSE OF THE CLAW • BLOOD TITHE WARNING"),
		TEXT("Baron Maine (Cruel Industrial Tyrant)"),
		TEXT("DEMANDS 110% TRIBUTE! Paying <100% triggers BLOOD TITHE\n(Forces Colony Whisker Sacrifice!) • 140%+ Bonus: Heavy Foundry"));
	if (!EnvoyCards[0] || !EnvoyCards[1] || !EnvoyCards[2]) return 1;

	// 3a. Create the 3 Upcoming Taxes Dossier WidgetBlueprints (WBP_TaxDossier_Persiana / Birman / Tama)
	UWidgetBlueprint* TaxDossiers[3] = { nullptr, nullptr, nullptr };
	TaxDossiers[0] = CreateTaxDossierWidget(
		TEXT("/Game/Mods/RoyalClaws/WBP_TaxDossier_Persiana"), TEXT("WBP_TaxDossier_Persiana"),
		CastChecked<UTexture2D>(ImportedTextures[0]),
		FLinearColor(0.76f, 0.65f, 0.92f, 1.0f),
		TEXT("ROYAL HOUSE OF THE CLAW • UPCOMING ENVOY"),
		TEXT("Lady Persiana"),
		TEXT("Benevolent Patroness of the Silk Fleet — rewards flourishing workshops and cultured colonies."),
		TEXT("• 100% Full Payment: Basic Gift Pool + Standing Gain\n• 115%+ Bonus Payment: Medium Gift Pool (2 Choices!)\n• 150%+ Grand Surplus: Advanced Gift Pool\n• Forgiving on Shortfalls: Mild standing penalties"),
		TEXT("• Fine Tea, Jam Pastries, Tailored Cloaks & Soap\n• Sponsored Master Craftsman (Educated Master Whisker)\n• Guild & Workshop Patronage + Good Weather Blessings"),
		TEXT("• Champagne-Gold Silk Sails & Alabaster Hulls\n• Gentle tax inspections — ideal for expanding artisan districts."));
	TaxDossiers[1] = CreateTaxDossierWidget(
		TEXT("/Game/Mods/RoyalClaws/WBP_TaxDossier_Birman"), TEXT("WBP_TaxDossier_Birman"),
		CastChecked<UTexture2D>(ImportedTextures[1]),
		FLinearColor(0.35f, 0.72f, 0.88f, 1.0f),
		TEXT("ROYAL HOUSE OF THE CLAW • UPCOMING ENVOY"),
		TEXT("Admiral Birman"),
		TEXT("Royal Navy Inspector — demands punctual quotas and rewards maritime industry."),
		TEXT("• 100% Full Payment: Basic Naval Supply Pool\n• 125%+ Surplus: Medium Naval Pool (2 Choices!)\n• 165%+ Fleet Excess: Advanced Admiralty Pool\n• Strict Penalties on late or partial tax deliveries"),
		TEXT("• Planks, Rope, Canned Food, Steel & Naval Ordnance\n• Trained Sailors & Shipwright Apprentices\n• Fair Winds & Admiralty Fleet Buffs"),
		TEXT("• Royal Admiralty Sapphire Sails & Slate-Navy Hulls\n• Expects full exports — stock surplus bullion or ore before arrival."));
	TaxDossiers[2] = CreateTaxDossierWidget(
		TEXT("/Game/Mods/RoyalClaws/WBP_TaxDossier_Tama"), TEXT("WBP_TaxDossier_Tama"),
		CastChecked<UTexture2D>(ImportedTextures[2]),
		FLinearColor(0.92f, 0.22f, 0.18f, 1.0f),
		TEXT("ROYAL HOUSE OF THE CLAW • BLOOD TITHE WARNING"),
		TEXT("Baron Maine"),
		TEXT("Cruel Industrial Tyrant — extracts heavy tribute from his iron foundries and demands flesh for shortfalls."),
		TEXT("• 110% Standard Tribute: Required to avoid punishment!\n• 140%+ Foundry Bonus: Medium Pool (2 Choices!)\n• 185%+ Overdrive: Advanced Heavy Foundry Pool\n• <100% Shortfall / Late: TRIGGERS BLOOD TITHE!"),
		TEXT("• Coal, Iron Ore, Steel Ingots, Steam Parts & Tools\n• Heavy Foundry Blueprints & Industrial Workforce\n• High-yield industrial shipments when quotas are exceeded"),
		TEXT("• BLOOD TITHE: Paying <100% forces a Colony Whisker Sacrifice!\n• Soot-Black Obsidian Sails & Scorched Blood-Crimson Hulls."));
	if (!TaxDossiers[0] || !TaxDossiers[1] || !TaxDossiers[2]) return 1;

	// 3b. Create the 3 Spatial Dock Medallion WidgetBlueprints (WBP_DockMedallion_Persiana / Birman / Tama)
	UWidgetBlueprint* DockMedallions[3] = { nullptr, nullptr, nullptr };
	DockMedallions[0] = CreateDockMedallionWidget(
		TEXT("/Game/Mods/RoyalClaws/WBP_DockMedallion_Persiana"), TEXT("WBP_DockMedallion_Persiana"),
		SpatialDockNotifClass, ArcoWidgetBaseClass, HudActionStruct,
		CastChecked<UTexture2D>(ImportedTextures[0]),
		FLinearColor(0.95f, 0.80f, 0.42f, 1.0f),
		TEXT("Lady Persiana"));
	DockMedallions[1] = CreateDockMedallionWidget(
		TEXT("/Game/Mods/RoyalClaws/WBP_DockMedallion_Birman"), TEXT("WBP_DockMedallion_Birman"),
		SpatialDockNotifClass, ArcoWidgetBaseClass, HudActionStruct,
		CastChecked<UTexture2D>(ImportedTextures[1]),
		FLinearColor(0.28f, 0.68f, 0.95f, 1.0f),
		TEXT("Admiral Birman"));
	DockMedallions[2] = CreateDockMedallionWidget(
		TEXT("/Game/Mods/RoyalClaws/WBP_DockMedallion_Tama"), TEXT("WBP_DockMedallion_Tama"),
		SpatialDockNotifClass, ArcoWidgetBaseClass, HudActionStruct,
		CastChecked<UTexture2D>(ImportedTextures[2]),
		FLinearColor(0.92f, 0.24f, 0.16f, 1.0f),
		TEXT("Baron Maine"));
	if (!DockMedallions[0] || !DockMedallions[1] || !DockMedallions[2]) return 1;

	TArray<FTsvCommand> StartupCmds, StringCmds, HouseCmds[3], QuestSlotCmds;
	if (!ParseTsvFile(DistDir / TEXT("startup.txt"), StartupCmds)) return 1;
	if (!ParseTsvFile(DistDir / TEXT("strings.txt"), StringCmds)) return 1;
	if (!ParseTsvFile(DistDir / TEXT("house0.txt"), HouseCmds[0])) return 1;
	if (!ParseTsvFile(DistDir / TEXT("house1.txt"), HouseCmds[1])) return 1;
	if (!ParseTsvFile(DistDir / TEXT("house2.txt"), HouseCmds[2])) return 1;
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
		PinPortraitsToCDO(BP, ImportedTextures);

		UEdGraphPin* SelfPin = nullptr;
		UEdGraphPin* ApiPin = nullptr;
		EmitGetModApi(Graph, ModApiClass, TailExec, SelfPin, ApiPin);

		EmitRegisterAllFourTables(Graph, Schema, ModApiClass, TailExec, ApiPin, SelfPin);
		EmitTsvCommands(Graph, Schema, ModApiClass, TailExec, ApiPin, SelfPin, StartupCmds);
		EmitTsvCommands(Graph, Schema, ModApiClass, TailExec, ApiPin, SelfPin, StringCmds);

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
		EmitLog(Graph, Schema, ModApiClass, TT, ApiPin, SelfPin, TEXT("[RoyalClaws] BP_Startup pre-seeded House 2 (Baron Maine)"));

		UEdGraphPin* TP = BrT->GetElsePin();
		EmitTsvCommands(Graph, Schema, ModApiClass, TP, ApiPin, SelfPin, HouseCmds[0]);
		EmitTsvCommands(Graph, Schema, ModApiClass, TP, ApiPin, SelfPin, QuestSlotCmds);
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

		// Test-only toggle for the island faction probe in BP_MapLoad::OnSaveLoaded.
		{
			UK2Node_CallFunction* RegProbe = MakeModApiCall(Graph, ModApiClass, TEXT("RegisterModOptions"), ApiPin, SelfPin);
			Schema->TrySetDefaultValue(*FindPinCI(RegProbe, TEXT("optionId"), EGPD_Input), TEXT("RoyalClaws-IslandProbe"));
			Schema->TrySetDefaultValue(*FindPinCI(RegProbe, TEXT("optionDisplayName"), EGPD_Input), TEXT("Royal Claws: Island Probe (test)"));
			Schema->TrySetDefaultValue(*FindPinCI(RegProbe, TEXT("DefaultValue"), EGPD_Input), TEXT("Off"));
			Schema->TrySetDefaultValue(*FindPinCI(RegProbe, TEXT("optionDescription"), EGPD_Input),
				TEXT("Test only: turns one whisker island into a claw island when a save loads. Use a throwaway save."));
			UK2Node_MakeArray* ProbeArr = NewObject<UK2Node_MakeArray>(Graph);
			ProbeArr->NumInputs = 1;
			Graph->AddNode(ProbeArr, false, false);
			ProbeArr->CreateNewGuid();
			ProbeArr->PostPlacedNewNode();
			ProbeArr->AllocateDefaultPins();
			check(Schema->TryCreateConnection(ProbeArr->GetOutputPin(), FindPinCI(RegProbe, TEXT("Values"), EGPD_Input)));
			ProbeArr->AddInputPin();
			const TCHAR* ProbeVals[2] = { TEXT("Off"), TEXT("On") };
			int32 PIdx = 0;
			for (UEdGraphPin* P : ProbeArr->Pins)
			{
				if (P && P->Direction == EGPD_Input && PIdx < 2) Schema->TrySetDefaultValue(*P, ProbeVals[PIdx++]);
			}
			LinkExec(TailExec, RegProbe);
		}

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

		if (!CompileAndSaveBP(BP)) return 1;
	}

	// 6. Build BP_MapLoad:
	//    - Immediate BeginPlay setup (0s delay!) + 10s preview of active Envoy HUD Card on load
	//    - Instant live response when changing RoyalClaws-Mode in Settings (LastModeOption check every 1.0s)
	//    - Exact harbor Tax Ship detection via AArcoSystems::GetCurrentlyDockedShipInfo() (shipType == TAX_SHIP && shipState == AT_DOCK)
	//    - Keeps WBP_Envoy_X HUD Portrait Card visible whenever Tax Ship is AT_DOCK or PreviewTicks > 0!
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
		FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("LiveryLockTicks"), IntType, TEXT("0"));
		FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("bSaveLoaded"), BoolType, TEXT("false"));
		FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("SentPreArrivalForVisit"), BoolType, TEXT("false"));
		if (MailStyleNotifStruct)
		{
			FEdGraphPinType MailNotifType(UEdGraphSchema_K2::PC_Struct, NAME_None, MailStyleNotifStruct, EPinContainerType::None, false, FEdGraphTerminalType());
			FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("PreArrivalNotif_0"), MailNotifType);
			FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("PreArrivalNotif_1"), MailNotifType);
			FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("PreArrivalNotif_2"), MailNotifType);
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
		FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("bIslandProbeFound"), BoolType, TEXT("false"));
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
		// Diagnostic (v1.2.0 test build): DiagDumpTargets logs each visible target widget once, at most DiagMaxWidgets.
		FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("DiagLoggedNames"), StrSetType);
		FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("DiagWidgetCount"), IntType, TEXT("0"));
		FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("DiagIdxA"), IntType, TEXT("0"));
		FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("DiagIdxB"), IntType, TEXT("0"));
		FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("DiagIdxC"), IntType, TEXT("0"));
		FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("DiagTexts"), ChildWidgetArrType);
		FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("DiagImgs"), ChildWidgetArrType);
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
		FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("bEQClawIcon"), BoolType, TEXT("false"));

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
		UK2Node_CustomEvent* DiagDumpEvt = MakeCustomEvt(TEXT("DiagDumpTargets"));
		UK2Node_CustomEvent* EventQueueEvt = MakeCustomEvt(TEXT("PatchEventQueuePortraits"));
		UK2Node_CustomEvent* DispatchEvt = MakeCustomEvt(TEXT("DispatchActiveHouse"));
		UK2Node_CustomEvent* SaveLoadedEvt = MakeCustomEvt(TEXT("OnSaveLoaded"));
		UK2Node_CustomEvent* TimerEvt = MakeCustomEvt(TEXT("OnTimerTick"));

		UK2Node_Event* TickEvt = NewObject<UK2Node_Event>(Graph);
		TickEvt->EventReference.SetExternalMember(FName("ReceiveTick"), AActor::StaticClass());
		TickEvt->bOverrideFunction = true;
		Graph->AddNode(TickEvt, false, false);
		TickEvt->CreateNewGuid();
		TickEvt->PostPlacedNewNode();
		TickEvt->AllocateDefaultPins();

		FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(BP);
		FKismetEditorUtilities::CompileBlueprint(BP, EBlueprintCompileOptions::RegenerateSkeletonOnly | EBlueprintCompileOptions::SkipGarbageCollection);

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

		// --- Wire ShowEnvoyCard: HideEnvoyCard -> spawn WBP_Envoy_[DisplayedHouse] -> AddToViewport(50) ---
		{
			UEdGraphPin* SExec = FindPinCI(ShowCardEvt, UEdGraphSchema_K2::PN_Then.ToString(), EGPD_Output);
			EmitCallSelfEvt(SExec, TEXT("HideEnvoyCard"));
			UEdGraphPin* SelfPin = FindPinCI(MakeSelf(Graph), UEdGraphSchema_K2::PN_Self.ToString(), EGPD_Output);

			UK2Node_CallFunction* GetPC = MakeCall(Graph, UGameplayStatics::StaticClass()->FindFunctionByName(TEXT("GetPlayerController")));
			Schema->TryCreateConnection(SelfPin, FindPinCI(GetPC, TEXT("WorldContextObject"), EGPD_Input));
			Schema->TrySetDefaultValue(*FindPinCI(GetPC, TEXT("PlayerIndex"), EGPD_Input), TEXT("0"));

			auto EmitSpawnCard = [&](UEdGraphPin*& BranchExec, UWidgetBlueprint* CardWbp) {
				UK2Node_CallFunction* CreateW = MakeCall(Graph, UWidgetBlueprintLibrary::StaticClass()->FindFunctionByName(TEXT("Create")));
				Schema->TryCreateConnection(SelfPin, FindPinCI(CreateW, TEXT("WorldContextObject"), EGPD_Input));
				Schema->TryCreateConnection(FindPinCI(GetPC, TEXT("ReturnValue"), EGPD_Output), FindPinCI(CreateW, TEXT("OwningPlayer"), EGPD_Input));
				UEdGraphPin* ClassPin = FindPinCI(CreateW, TEXT("WidgetType"), EGPD_Input);
				ClassPin->DefaultObject = CardWbp->GeneratedClass;
				LinkExec(BranchExec, CreateW);

				UK2Node_VariableSet* SetW = MakeVarSet(TEXT("ActiveCardWidget"));
				Schema->TryCreateConnection(FindPinCI(CreateW, TEXT("ReturnValue"), EGPD_Output), FindPinCI(SetW, TEXT("ActiveCardWidget"), EGPD_Input));
				LinkExec(BranchExec, SetW);

				UK2Node_CallFunction* AddVP = MakeCall(Graph, UUserWidget::StaticClass()->FindFunctionByName(TEXT("AddToViewport")));
				Schema->TryCreateConnection(MakeVarGet(TEXT("ActiveCardWidget")), FindPinCI(AddVP, UEdGraphSchema_K2::PN_Self.ToString(), EGPD_Input));
				Schema->TrySetDefaultValue(*FindPinCI(AddVP, TEXT("ZOrder"), EGPD_Input), TEXT("50"));
				LinkExec(BranchExec, AddVP);
			};

			UK2Node_CallFunction* Eq0 = MakeCall(Graph, UKismetMathLibrary::StaticClass()->FindFunctionByName(TEXT("EqualEqual_IntInt")));
			Schema->TryCreateConnection(MakeVarGet(TEXT("DisplayedHouse")), FindPinCI(Eq0, TEXT("A"), EGPD_Input));
			Schema->TrySetDefaultValue(*FindPinCI(Eq0, TEXT("B"), EGPD_Input), TEXT("0"));
			UK2Node_IfThenElse* Br0 = MakeBranch();
			Schema->TryCreateConnection(FindPinCI(Eq0, TEXT("ReturnValue"), EGPD_Output), Br0->GetConditionPin());
			SExec->MakeLinkTo(Br0->GetExecPin());
			UEdGraphPin* T0 = Br0->GetThenPin();
			EmitSpawnCard(T0, EnvoyCards[0]);

			UK2Node_CallFunction* Eq1 = MakeCall(Graph, UKismetMathLibrary::StaticClass()->FindFunctionByName(TEXT("EqualEqual_IntInt")));
			Schema->TryCreateConnection(MakeVarGet(TEXT("DisplayedHouse")), FindPinCI(Eq1, TEXT("A"), EGPD_Input));
			Schema->TrySetDefaultValue(*FindPinCI(Eq1, TEXT("B"), EGPD_Input), TEXT("1"));
			UK2Node_IfThenElse* Br1 = MakeBranch();
			Schema->TryCreateConnection(FindPinCI(Eq1, TEXT("ReturnValue"), EGPD_Output), Br1->GetConditionPin());
			Br0->GetElsePin()->MakeLinkTo(Br1->GetExecPin());
			UEdGraphPin* T1 = Br1->GetThenPin();
			EmitSpawnCard(T1, EnvoyCards[1]);
			UEdGraphPin* T2 = Br1->GetElsePin();
			EmitSpawnCard(T2, EnvoyCards[2]);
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
			Want = OrPins(Want, HasSub(TEXT("Details_FactionDock_New")));
			Want = OrPins(Want, HasSub(TEXT("NavalCalendar")));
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
				UK2Node_IfThenElse* WantWBr = MakeBranch();
				Schema->TryCreateConnection(FindPinCI(WantNotEv, TEXT("ReturnValue"), EGPD_Output), WantWBr->GetConditionPin());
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
					UEdGraphPin* HasP = MakeHasSub(TEXT("Persiana"));
					UEdGraphPin* HasB = MakeOrW(MakeHasSub(TEXT("Birman")), MakeHasSub(TEXT("Admiralty")));
					UEdGraphPin* HasT = MakeHasSub(TEXT("Maine"));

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
			// Diagnostic test build: also dump from here, because OnTimerTick freezes while a letter pauses the game.
			EmitCallSelfEvt(PExec, TEXT("DiagDumpTargets"));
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

		// --- Wire LogPortraitStats (every 30 s from OnTimerTick): one modlog.txt line for FPS / leak checks ---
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

		// --- Wire DiagDumpTargets (diagnostic test build, called once per OnTimerTick) ---
		// For each visible TargetWidgets entry not logged before (by object name), and at most DiagMaxWidgets in a
		// session, logs to modlog.txt:
		//   [RoyalClaws] Diag: widget=<name> class=<class name> owner=<owning widget> parent=<parent panel>
		//   [RoyalClaws] Diag:   text=<every descendant UTextBlock, hidden included>
		//   [RoyalClaws] Diag:   img=<image name> res=<brush resource path> resClass=<resource class>
		// Purpose: find what identifies the quest behind a Messages-list entry, and what draws the large header
		// portrait on the quest letter. Remove once the real fix lands.
		{
			const int32 DiagMaxWidgets = 60;
			UEdGraphPin* GExec = FindPinCI(DiagDumpEvt, UEdGraphSchema_K2::PN_Then.ToString(), EGPD_Output);
			UEdGraphPin* SelfPin = nullptr;
			UEdGraphPin* ApiPin = nullptr;
			EmitGetModApi(Graph, ModApiClass, GExec, SelfPin, ApiPin);
			UFunction* DiagFindDesc = NaviUiClass->FindFunctionByName(TEXT("FindDecendentsOfClasses"));
			check(DiagFindDesc);
			FProperty* DiagBrushProp = UImage::StaticClass()->FindPropertyByName(TEXT("Brush"));
			check(DiagBrushProp);

			auto SysFn = [&](const TCHAR* Fn, UEdGraphPin* ObjPin) -> UEdGraphPin* {
				UK2Node_CallFunction* C = MakeCall(Graph, UKismetSystemLibrary::StaticClass()->FindFunctionByName(Fn));
				check(C);
				check(Schema->TryCreateConnection(ObjPin, FindPinCI(C, TEXT("Object"), EGPD_Input)));
				return FindPinCI(C, TEXT("ReturnValue"), EGPD_Output);
			};
			// A UClass pin does not connect to a UObject input, so class names go through GetClassDisplayName.
			auto ClsName = [&](UEdGraphPin* ClassPin) -> UEdGraphPin* {
				UK2Node_CallFunction* C = MakeCall(Graph, UKismetSystemLibrary::StaticClass()->FindFunctionByName(TEXT("GetClassDisplayName")));
				check(C);
				check(Schema->TryCreateConnection(ClassPin, FindPinCI(C, TEXT("Class"), EGPD_Input)));
				return FindPinCI(C, TEXT("ReturnValue"), EGPD_Output);
			};
			auto Cat = [&](UEdGraphPin* A, const TCHAR* Lit, UEdGraphPin* B) -> UEdGraphPin* {
				UK2Node_CallFunction* C1 = MakeCall(Graph, UKismetStringLibrary::StaticClass()->FindFunctionByName(TEXT("Concat_StrStr")));
				if (A) Schema->TryCreateConnection(A, FindPinCI(C1, TEXT("A"), EGPD_Input));
				Schema->TrySetDefaultValue(*FindPinCI(C1, TEXT("B"), EGPD_Input), Lit);
				UK2Node_CallFunction* C2 = MakeCall(Graph, UKismetStringLibrary::StaticClass()->FindFunctionByName(TEXT("Concat_StrStr")));
				Schema->TryCreateConnection(FindPinCI(C1, TEXT("ReturnValue"), EGPD_Output), FindPinCI(C2, TEXT("A"), EGPD_Input));
				Schema->TryCreateConnection(B, FindPinCI(C2, TEXT("B"), EGPD_Input));
				return FindPinCI(C2, TEXT("ReturnValue"), EGPD_Output);
			};
			// Impure cast: Exec continues on success, OutFail gets the failure exec. Returns the typed pin.
			auto EmitCast = [&](UEdGraphPin*& Exec, UEdGraphPin* ObjPin, UClass* Cls, UEdGraphPin*& OutFail) -> UEdGraphPin* {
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
			// Joins Exec and an extra exec pin into one continuation.
			auto JoinExec = [&](UEdGraphPin*& Exec, UEdGraphPin* Other) {
				UK2Node_VariableSet* M = MakeMergeSink();
				UEdGraphPin* MIn = FindPinCI(M, UEdGraphSchema_K2::PN_Execute.ToString(), EGPD_Input);
				Exec->MakeLinkTo(MIn);
				if (Other) Other->MakeLinkTo(MIn);
				Exec = FindPinCI(M, UEdGraphSchema_K2::PN_Then.ToString(), EGPD_Output);
			};

			UK2Node_CallFunction* UnderCap = MakeCall(Graph, UKismetMathLibrary::StaticClass()->FindFunctionByName(TEXT("Less_IntInt")));
			Schema->TryCreateConnection(MakeVarGet(TEXT("DiagWidgetCount")), FindPinCI(UnderCap, TEXT("A"), EGPD_Input));
			Schema->TrySetDefaultValue(*FindPinCI(UnderCap, TEXT("B"), EGPD_Input), FString::FromInt(DiagMaxWidgets));
			UK2Node_IfThenElse* CapBr = MakeBranch();
			Schema->TryCreateConnection(FindPinCI(UnderCap, TEXT("ReturnValue"), EGPD_Output), CapBr->GetConditionPin());
			GExec->MakeLinkTo(CapBr->GetExecPin());
			UEdGraphPin* DExec = CapBr->GetThenPin();

			EmitForEachVarArray(DExec, TEXT("TargetWidgets"), TEXT("DiagIdxA"), [&](UEdGraphPin*& WExec, UEdGraphPin* SoftPin) {
				UEdGraphPin* WGone = nullptr;
				UEdGraphPin* WPin = EmitResolveSoft(WExec, SoftPin, UUserWidget::StaticClass(), WGone);

				UK2Node_CallFunction* WName = MakeCall(Graph, UKismetSystemLibrary::StaticClass()->FindFunctionByName(TEXT("GetObjectName")));
				Schema->TryCreateConnection(WPin, FindPinCI(WName, TEXT("Object"), EGPD_Input));
				UEdGraphPin* WNamePin = FindPinCI(WName, TEXT("ReturnValue"), EGPD_Output);

				// Log only visible widgets (so the letter / entry has its content), once per name, while under the cap.
				UK2Node_CallFunction* Seen = MakeCall(Graph, UBlueprintSetLibrary::StaticClass()->FindFunctionByName(TEXT("Set_Contains")));
				check(Schema->TryCreateConnection(MakeVarGet(TEXT("DiagLoggedNames")), FindPinCI(Seen, TEXT("TargetSet"), EGPD_Input)));
				check(Schema->TryCreateConnection(WNamePin, FindPinCI(Seen, TEXT("ItemToFind"), EGPD_Input)));
				UK2Node_CallFunction* NotSeen = MakeCall(Graph, UKismetMathLibrary::StaticClass()->FindFunctionByName(TEXT("Not_PreBool")));
				Schema->TryCreateConnection(FindPinCI(Seen, TEXT("ReturnValue"), EGPD_Output), FindPinCI(NotSeen, TEXT("A"), EGPD_Input));
				UK2Node_CallFunction* Vis = MakeCall(Graph, UWidget::StaticClass()->FindFunctionByName(TEXT("IsVisible")));
				Schema->TryCreateConnection(WPin, FindPinCI(Vis, UEdGraphSchema_K2::PN_Self.ToString(), EGPD_Input));
				UK2Node_CallFunction* Cap2 = MakeCall(Graph, UKismetMathLibrary::StaticClass()->FindFunctionByName(TEXT("Less_IntInt")));
				Schema->TryCreateConnection(MakeVarGet(TEXT("DiagWidgetCount")), FindPinCI(Cap2, TEXT("A"), EGPD_Input));
				Schema->TrySetDefaultValue(*FindPinCI(Cap2, TEXT("B"), EGPD_Input), FString::FromInt(DiagMaxWidgets));
				UK2Node_CallFunction* And1 = MakeCall(Graph, UKismetMathLibrary::StaticClass()->FindFunctionByName(TEXT("BooleanAND")));
				Schema->TryCreateConnection(FindPinCI(NotSeen, TEXT("ReturnValue"), EGPD_Output), FindPinCI(And1, TEXT("A"), EGPD_Input));
				Schema->TryCreateConnection(FindPinCI(Vis, TEXT("ReturnValue"), EGPD_Output), FindPinCI(And1, TEXT("B"), EGPD_Input));
				UK2Node_CallFunction* And2 = MakeCall(Graph, UKismetMathLibrary::StaticClass()->FindFunctionByName(TEXT("BooleanAND")));
				Schema->TryCreateConnection(FindPinCI(And1, TEXT("ReturnValue"), EGPD_Output), FindPinCI(And2, TEXT("A"), EGPD_Input));
				Schema->TryCreateConnection(FindPinCI(Cap2, TEXT("ReturnValue"), EGPD_Output), FindPinCI(And2, TEXT("B"), EGPD_Input));
				UK2Node_IfThenElse* LogBr = MakeBranch();
				Schema->TryCreateConnection(FindPinCI(And2, TEXT("ReturnValue"), EGPD_Output), LogBr->GetConditionPin());
				WExec->MakeLinkTo(LogBr->GetExecPin());
				UEdGraphPin* LExec = LogBr->GetThenPin();
				UEdGraphPin* SkipExec = LogBr->GetElsePin();

				UK2Node_CallFunction* AddSeen = MakeCall(Graph, UBlueprintSetLibrary::StaticClass()->FindFunctionByName(TEXT("Set_Add")));
				check(Schema->TryCreateConnection(MakeVarGet(TEXT("DiagLoggedNames")), FindPinCI(AddSeen, TEXT("TargetSet"), EGPD_Input)));
				check(Schema->TryCreateConnection(WNamePin, FindPinCI(AddSeen, TEXT("NewItem"), EGPD_Input)));
				LinkExec(LExec, AddSeen);
				UK2Node_CallFunction* IncCnt = MakeCall(Graph, UKismetMathLibrary::StaticClass()->FindFunctionByName(TEXT("Add_IntInt")));
				Schema->TryCreateConnection(MakeVarGet(TEXT("DiagWidgetCount")), FindPinCI(IncCnt, TEXT("A"), EGPD_Input));
				Schema->TrySetDefaultValue(*FindPinCI(IncCnt, TEXT("B"), EGPD_Input), TEXT("1"));
				UK2Node_VariableSet* SaveCnt = MakeVarSet(TEXT("DiagWidgetCount"));
				Schema->TryCreateConnection(FindPinCI(IncCnt, TEXT("ReturnValue"), EGPD_Output), FindPinCI(SaveCnt, TEXT("DiagWidgetCount"), EGPD_Input));
				LinkExec(LExec, SaveCnt);

				// Header line: name, class path, owning widget (outer of the WidgetTree), parent panel.
				UK2Node_CallFunction* GetCls = MakeCall(Graph, UGameplayStatics::StaticClass()->FindFunctionByName(TEXT("GetObjectClass")));
				check(GetCls);
				check(Schema->TryCreateConnection(WPin, FindPinCI(GetCls, TEXT("Object"), EGPD_Input)));
				UEdGraphPin* ClsPath = ClsName(FindPinCI(GetCls, TEXT("ReturnValue"), EGPD_Output));
				UEdGraphPin* Outer1 = SysFn(TEXT("GetOuterObject"), WPin);
				UEdGraphPin* Owner = SysFn(TEXT("GetObjectName"), SysFn(TEXT("GetOuterObject"), Outer1));
				UK2Node_CallFunction* GetPar = MakeCall(Graph, UWidget::StaticClass()->FindFunctionByName(TEXT("GetParent")));
				check(GetPar);
				Schema->TryCreateConnection(WPin, FindPinCI(GetPar, UEdGraphSchema_K2::PN_Self.ToString(), EGPD_Input));
				UEdGraphPin* ParName = SysFn(TEXT("GetObjectName"), FindPinCI(GetPar, TEXT("ReturnValue"), EGPD_Output));
				UEdGraphPin* HLine = Cat(nullptr, TEXT("widget="), WNamePin);
				HLine = Cat(HLine, TEXT(" class="), ClsPath);
				HLine = Cat(HLine, TEXT(" owner="), Owner);
				HLine = Cat(HLine, TEXT(" parent="), ParName);
				EmitLogPin(Graph, Schema, ModApiClass, LExec, ApiPin, SelfPin, TEXT("[RoyalClaws] Diag: "), HLine);

				// Every descendant text block, hidden ones included.
				UK2Node_CallFunction* FindT = MakeCall(Graph, DiagFindDesc);
				Schema->TryCreateConnection(WPin, FindPinCI(FindT, TEXT("searchRoot"), EGPD_Input));
				Schema->TryCreateConnection(MakeVarGet(TEXT("TextBlockClassArr")), FindPinCI(FindT, TEXT("candidateClasses"), EGPD_Input));
				Schema->TrySetDefaultValue(*FindPinCI(FindT, TEXT("ignoreHidden"), EGPD_Input), TEXT("false"));
				if (FindT->FindPin(UEdGraphSchema_K2::PN_Execute)) LinkExec(LExec, FindT);
				UK2Node_VariableSet* SaveT = MakeVarSet(TEXT("DiagTexts"));
				Schema->TryCreateConnection(FindPinCI(FindT, TEXT("ReturnValue"), EGPD_Output), FindPinCI(SaveT, TEXT("DiagTexts"), EGPD_Input));
				LinkExec(LExec, SaveT);
				EmitForEachVarArray(LExec, TEXT("DiagTexts"), TEXT("DiagIdxB"), [&](UEdGraphPin*& TExec2, UEdGraphPin* TPin) {
					UEdGraphPin* TFail = nullptr;
					UEdGraphPin* TB = EmitCast(TExec2, TPin, UTextBlock::StaticClass(), TFail);
					UK2Node_CallFunction* GetT = MakeCall(Graph, UTextBlock::StaticClass()->FindFunctionByName(TEXT("GetText")));
					Schema->TryCreateConnection(TB, FindPinCI(GetT, UEdGraphSchema_K2::PN_Self.ToString(), EGPD_Input));
					if (GetT->FindPin(UEdGraphSchema_K2::PN_Execute)) LinkExec(TExec2, GetT);
					UK2Node_CallFunction* T2S = MakeCall(Graph, UKismetTextLibrary::StaticClass()->FindFunctionByName(TEXT("Conv_TextToString")));
					Schema->TryCreateConnection(FindPinCI(GetT, TEXT("ReturnValue"), EGPD_Output), FindPinCI(T2S, TEXT("InText"), EGPD_Input));
					UEdGraphPin* TL = Cat(nullptr, TEXT(""), SysFn(TEXT("GetObjectName"), TB));
					TL = Cat(TL, TEXT(" = "), FindPinCI(T2S, TEXT("ReturnValue"), EGPD_Output));
					EmitLogPin(Graph, Schema, ModApiClass, TExec2, ApiPin, SelfPin, TEXT("[RoyalClaws] Diag:   text "), TL);
					JoinExec(TExec2, TFail);
				});

				// Every descendant image: brush resource (texture or material) and its class.
				UK2Node_CallFunction* FindI = MakeCall(Graph, DiagFindDesc);
				Schema->TryCreateConnection(WPin, FindPinCI(FindI, TEXT("searchRoot"), EGPD_Input));
				Schema->TryCreateConnection(MakeVarGet(TEXT("ImageClassArr")), FindPinCI(FindI, TEXT("candidateClasses"), EGPD_Input));
				Schema->TrySetDefaultValue(*FindPinCI(FindI, TEXT("ignoreHidden"), EGPD_Input), TEXT("false"));
				if (FindI->FindPin(UEdGraphSchema_K2::PN_Execute)) LinkExec(LExec, FindI);
				UK2Node_VariableSet* SaveI = MakeVarSet(TEXT("DiagImgs"));
				Schema->TryCreateConnection(FindPinCI(FindI, TEXT("ReturnValue"), EGPD_Output), FindPinCI(SaveI, TEXT("DiagImgs"), EGPD_Input));
				LinkExec(LExec, SaveI);
				EmitForEachVarArray(LExec, TEXT("DiagImgs"), TEXT("DiagIdxC"), [&](UEdGraphPin*& IExec2, UEdGraphPin* IPin) {
					UEdGraphPin* IFail = nullptr;
					UEdGraphPin* Img = EmitCast(IExec2, IPin, UImage::StaticClass(), IFail);
					UK2Node_VariableGet* GB = NewObject<UK2Node_VariableGet>(Graph);
					GB->VariableReference.SetFromField<FProperty>(DiagBrushProp, false);
					Graph->AddNode(GB, false, false);
					GB->CreateNewGuid();
					GB->PostPlacedNewNode();
					GB->AllocateDefaultPins();
					Schema->TryCreateConnection(Img, FindPinCI(GB, UEdGraphSchema_K2::PN_Self.ToString(), EGPD_Input));
					UK2Node_CallFunction* Res = MakeCall(Graph, UWidgetBlueprintLibrary::StaticClass()->FindFunctionByName(TEXT("GetBrushResource")));
					check(Res);
					Schema->TryCreateConnection(FindPinCI(GB, TEXT("Brush"), EGPD_Output), FindPinCI(Res, TEXT("Brush"), EGPD_Input));
					UEdGraphPin* ResPin = FindPinCI(Res, TEXT("ReturnValue"), EGPD_Output);
					UK2Node_CallFunction* ResCls = MakeCall(Graph, UGameplayStatics::StaticClass()->FindFunctionByName(TEXT("GetObjectClass")));
					check(Schema->TryCreateConnection(ResPin, FindPinCI(ResCls, TEXT("Object"), EGPD_Input)));
					UK2Node_CallFunction* Vis2 = MakeCall(Graph, UWidget::StaticClass()->FindFunctionByName(TEXT("IsVisible")));
					Schema->TryCreateConnection(Img, FindPinCI(Vis2, UEdGraphSchema_K2::PN_Self.ToString(), EGPD_Input));
					UK2Node_CallFunction* VisStr = MakeCall(Graph, UKismetStringLibrary::StaticClass()->FindFunctionByName(TEXT("Conv_BoolToString")));
					Schema->TryCreateConnection(FindPinCI(Vis2, TEXT("ReturnValue"), EGPD_Output), FindPinCI(VisStr, TEXT("InBool"), EGPD_Input));
					UEdGraphPin* IL = Cat(nullptr, TEXT(""), SysFn(TEXT("GetObjectName"), Img));
					IL = Cat(IL, TEXT(" visible="), FindPinCI(VisStr, TEXT("ReturnValue"), EGPD_Output));
					IL = Cat(IL, TEXT(" res="), SysFn(TEXT("GetPathName"), ResPin));
					IL = Cat(IL, TEXT(" resClass="), ClsName(FindPinCI(ResCls, TEXT("ReturnValue"), EGPD_Output)));
					EmitLogPin(Graph, Schema, ModApiClass, IExec2, ApiPin, SelfPin, TEXT("[RoyalClaws] Diag:   img "), IL);
					JoinExec(IExec2, IFail);
				});

				// Drop the strong child arrays so they do not keep a closed letter alive.
				UK2Node_CallArrayFunction* ClrT = MakeArrayFn(TEXT("Array_Clear"));
				check(Schema->TryCreateConnection(MakeVarGet(TEXT("DiagTexts")), FindPinCI(ClrT, TEXT("TargetArray"), EGPD_Input)));
				LinkExec(LExec, ClrT);
				UK2Node_CallArrayFunction* ClrI = MakeArrayFn(TEXT("Array_Clear"));
				check(Schema->TryCreateConnection(MakeVarGet(TEXT("DiagImgs")), FindPinCI(ClrI, TEXT("TargetArray"), EGPD_Input)));
				LinkExec(LExec, ClrI);

				JoinExec(LExec, SkipExec);
				JoinExec(LExec, WGone);
				WExec = LExec;
			});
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
						EmitIf(E, HasSubPin(Str, TEXT("Persiana")), [&](UEdGraphPin*& E2) { SetVarPin(E2, TEXT("EQRowTex"), MakeVarGet(TEXT("PinnedPortrait_0")), nullptr); });
						EmitIf(E, OrB(HasSubPin(Str, TEXT("Birman")), HasSubPin(Str, TEXT("Admiralty"))), [&](UEdGraphPin*& E2) { SetVarPin(E2, TEXT("EQRowTex"), MakeVarGet(TEXT("PinnedPortrait_1")), nullptr); });
						EmitIf(E, HasSubPin(Str, TEXT("Maine")), [&](UEdGraphPin*& E2) { SetVarPin(E2, TEXT("EQRowTex"), MakeVarGet(TEXT("PinnedPortrait_2")), nullptr); });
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
					EmitIf(TExec, AndB(NameEq(TB, TEXT("EventType")), HasSubPin(Str, TEXT("Quest Complete"))), [&](UEdGraphPin*& E) {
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

			EmitTsvCommands(Graph, Schema, ModApiClass, HExec, ApiPin, SelfPin, HouseCmds[h]);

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

			UK2Node_VariableSet* InitLP = MakeVarSet(TEXT("LastPaidHouse"));
			Schema->TryCreateConnection(MakeVarGet(TEXT("ActiveHouse")), FindPinCI(InitLP, TEXT("LastPaidHouse"), EGPD_Input));
			LinkExec(LExec, InitLP);

			EmitCallSelfEvt(LExec, TEXT("DispatchActiveHouse"));

			// --- IslandProbe (test only, gated by mod option RoyalClaws-IslandProbe == "On") ---
			// NauticalIsland::State (faction, offeredItems, ...) is not Blueprint-visible, so the island's
			// current faction can't be read here: the probe logs every island and changes only the first
			// one whose object name contains "Island_NPC" (never PlayerHidden or ClawHomeland).
			{
				UFunction* ApplyFactionFn = NauticalIslandClass ? NauticalIslandClass->FindFunctionByName(TEXT("ApplyFaction")) : nullptr;
				if (!NauticalIslandClass || !ApplyFactionFn || !FindFProperty<FProperty>(ApplyFactionFn, TEXT("faction")))
				{
					UE_LOG(LogRoyalClawsBuild, Warning, TEXT("[IslandProbe] NauticalIsland=%p ApplyFaction=%p; skipping probe"), NauticalIslandClass, ApplyFactionFn);
				}
				else
				{
					UE_LOG(LogRoyalClawsBuild, Display, TEXT("[IslandProbe] Wiring probe: %s::ApplyFaction(faction=claw)"), *NauticalIslandClass->GetPathName());
					UK2Node_VariableSet* ProbeMerge = MakeMergeSink();
					UEdGraphPin* ProbeMergeIn = FindPinCI(ProbeMerge, UEdGraphSchema_K2::PN_Execute.ToString(), EGPD_Input);

					UK2Node_CallFunction* ReadProbe = MakeModApiCall(Graph, ModApiClass, TEXT("ReadModOptionValue"), ApiPin, SelfPin);
					Schema->TrySetDefaultValue(*FindPinCI(ReadProbe, TEXT("optionId"), EGPD_Input), TEXT("RoyalClaws-IslandProbe"));
					Schema->TrySetDefaultValue(*FindPinCI(ReadProbe, TEXT("fallbackValue"), EGPD_Input), TEXT("Off"));
					LinkExec(LExec, ReadProbe);
					UK2Node_CallFunction* IsOn = MakeCall(Graph, UKismetStringLibrary::StaticClass()->FindFunctionByName(TEXT("EqualEqual_StrStr")));
					Schema->TryCreateConnection(FindPinCI(ReadProbe, TEXT("ReturnValue"), EGPD_Output), FindPinCI(IsOn, TEXT("A"), EGPD_Input));
					Schema->TrySetDefaultValue(*FindPinCI(IsOn, TEXT("B"), EGPD_Input), TEXT("On"));
					UK2Node_IfThenElse* OnBr = MakeBranch();
					Schema->TryCreateConnection(FindPinCI(IsOn, TEXT("ReturnValue"), EGPD_Output), OnBr->GetConditionPin());
					LExec->MakeLinkTo(OnBr->GetExecPin());
					OnBr->GetElsePin()->MakeLinkTo(ProbeMergeIn);
					UEdGraphPin* PExec = OnBr->GetThenPin();

					UK2Node_CallFunction* GetIslands = MakeCall(Graph, UGameplayStatics::StaticClass()->FindFunctionByName(TEXT("GetAllActorsOfClass")));
					Schema->TryCreateConnection(SelfPin, FindPinCI(GetIslands, TEXT("WorldContextObject"), EGPD_Input));
					FindPinCI(GetIslands, TEXT("ActorClass"), EGPD_Input)->DefaultObject = NauticalIslandClass;
					LinkExec(PExec, GetIslands);
					UK2Node_VariableSet* SaveIslands = MakeVarSet(TEXT("TempActors"));
					Schema->TryCreateConnection(FindPinCI(GetIslands, TEXT("OutActors"), EGPD_Output), FindPinCI(SaveIslands, TEXT("TempActors"), EGPD_Input));
					LinkExec(PExec, SaveIslands);

					UK2Node_CallArrayFunction* IslLen = MakeArrayFn(TEXT("Array_Length"));
					check(Schema->TryCreateConnection(MakeVarGet(TEXT("TempActors")), FindPinCI(IslLen, TEXT("TargetArray"), EGPD_Input)));
					UK2Node_CallFunction* LenStr = MakeCall(Graph, UKismetStringLibrary::StaticClass()->FindFunctionByName(TEXT("Conv_IntToString")));
					Schema->TryCreateConnection(FindPinCI(IslLen, TEXT("ReturnValue"), EGPD_Output), FindPinCI(LenStr, TEXT("InInt"), EGPD_Input));
					EmitLogPin(Graph, Schema, ModApiClass, PExec, ApiPin, SelfPin, TEXT("[RoyalClaws] IslandProbe: islands found = "),
						FindPinCI(LenStr, TEXT("ReturnValue"), EGPD_Output));

					// Reset the "found" flag, then walk every island: log each name, and apply the faction only to
					// the FIRST island whose object name contains "Island_NPC". PlayerHidden and ClawHomeland never match.
					UK2Node_VariableSet* ResetFound = MakeVarSet(TEXT("bIslandProbeFound"));
					Schema->TrySetDefaultValue(*FindPinCI(ResetFound, TEXT("bIslandProbeFound"), EGPD_Input), TEXT("false"));
					LinkExec(PExec, ResetFound);

					EmitForEachVarArray(PExec, TEXT("TempActors"), TEXT("LoopIdxA"), [&](UEdGraphPin*& IExec, UEdGraphPin* IslandPin) {
						UK2Node_CallFunction* IName = MakeCall(Graph, UKismetSystemLibrary::StaticClass()->FindFunctionByName(TEXT("GetObjectName")));
						Schema->TryCreateConnection(IslandPin, FindPinCI(IName, TEXT("Object"), EGPD_Input));
						UEdGraphPin* INamePin = FindPinCI(IName, TEXT("ReturnValue"), EGPD_Output);
						EmitLogPin(Graph, Schema, ModApiClass, IExec, ApiPin, SelfPin, TEXT("[RoyalClaws] IslandProbe: island "), INamePin);

						UK2Node_VariableSet* BodyMerge = MakeMergeSink();
						UEdGraphPin* BodyMergeIn = FindPinCI(BodyMerge, UEdGraphSchema_K2::PN_Execute.ToString(), EGPD_Input);

						UK2Node_CallFunction* IsNpc = MakeCall(Graph, UKismetStringLibrary::StaticClass()->FindFunctionByName(TEXT("Contains")));
						Schema->TryCreateConnection(INamePin, FindPinCI(IsNpc, TEXT("SearchIn"), EGPD_Input));
						Schema->TrySetDefaultValue(*FindPinCI(IsNpc, TEXT("Substring"), EGPD_Input), TEXT("Island_NPC"));
						UK2Node_CallFunction* NotFound = MakeCall(Graph, UKismetMathLibrary::StaticClass()->FindFunctionByName(TEXT("Not_PreBool")));
						Schema->TryCreateConnection(MakeVarGet(TEXT("bIslandProbeFound")), FindPinCI(NotFound, TEXT("A"), EGPD_Input));
						UK2Node_CallFunction* Pick = MakeCall(Graph, UKismetMathLibrary::StaticClass()->FindFunctionByName(TEXT("BooleanAND")));
						Schema->TryCreateConnection(FindPinCI(NotFound, TEXT("ReturnValue"), EGPD_Output), FindPinCI(Pick, TEXT("A"), EGPD_Input));
						Schema->TryCreateConnection(FindPinCI(IsNpc, TEXT("ReturnValue"), EGPD_Output), FindPinCI(Pick, TEXT("B"), EGPD_Input));
						UK2Node_IfThenElse* PickBr = MakeBranch();
						Schema->TryCreateConnection(FindPinCI(Pick, TEXT("ReturnValue"), EGPD_Output), PickBr->GetConditionPin());
						IExec->MakeLinkTo(PickBr->GetExecPin());
						PickBr->GetElsePin()->MakeLinkTo(BodyMergeIn);
						UEdGraphPin* CExec = PickBr->GetThenPin();

						UK2Node_DynamicCast* CastIsl = NewObject<UK2Node_DynamicCast>(Graph);
						CastIsl->TargetType = NauticalIslandClass;
						Graph->AddNode(CastIsl, false, false);
						CastIsl->CreateNewGuid();
						CastIsl->PostPlacedNewNode();
						CastIsl->SetPurity(false);
						CastIsl->AllocateDefaultPins();
						Schema->TryCreateConnection(IslandPin, FindPinCI(CastIsl, UEdGraphSchema_K2::PN_ObjectToCast.ToString(), EGPD_Input));
						CExec->MakeLinkTo(FindPinCI(CastIsl, UEdGraphSchema_K2::PN_Execute.ToString(), EGPD_Input));
						FindPinCI(CastIsl, UEdGraphSchema_K2::PN_CastFailed.ToString(), EGPD_Output)->MakeLinkTo(BodyMergeIn);
						CExec = FindPinCI(CastIsl, UEdGraphSchema_K2::PN_CastSucceeded.ToString(), EGPD_Output);
						UEdGraphPin* IslObjPin = nullptr;
						for (UEdGraphPin* P : CastIsl->Pins)
						{
							if (P && P->Direction == EGPD_Output && P->PinType.PinCategory == UEdGraphSchema_K2::PC_Object) { IslObjPin = P; break; }
						}
						check(IslObjPin);

						UK2Node_VariableSet* SetFound = MakeVarSet(TEXT("bIslandProbeFound"));
						Schema->TrySetDefaultValue(*FindPinCI(SetFound, TEXT("bIslandProbeFound"), EGPD_Input), TEXT("true"));
						LinkExec(CExec, SetFound);

						UK2Node_CallFunction* ChosenName = MakeCall(Graph, UKismetSystemLibrary::StaticClass()->FindFunctionByName(TEXT("GetObjectName")));
						Schema->TryCreateConnection(IslObjPin, FindPinCI(ChosenName, TEXT("Object"), EGPD_Input));
						EmitLogPin(Graph, Schema, ModApiClass, CExec, ApiPin, SelfPin, TEXT("[RoyalClaws] IslandProbe: chosen NPC island, before ApplyFaction(claw): "),
							FindPinCI(ChosenName, TEXT("ReturnValue"), EGPD_Output));

						UK2Node_CallFunction* ApplyFac = MakeCall(Graph, ApplyFactionFn);
						Schema->TryCreateConnection(IslObjPin, FindPinCI(ApplyFac, UEdGraphSchema_K2::PN_Self.ToString(), EGPD_Input));
						Schema->TrySetDefaultValue(*FindPinCI(ApplyFac, TEXT("faction"), EGPD_Input), TEXT("claw"));
						LinkExec(CExec, ApplyFac);

						EmitLogPin(Graph, Schema, ModApiClass, CExec, ApiPin, SelfPin, TEXT("[RoyalClaws] IslandProbe: after ApplyFaction(claw) on "),
							FindPinCI(ChosenName, TEXT("ReturnValue"), EGPD_Output));
						CExec->MakeLinkTo(BodyMergeIn);
						IExec = FindPinCI(BodyMerge, UEdGraphSchema_K2::PN_Then.ToString(), EGPD_Output);
					});

					UK2Node_IfThenElse* FoundBr = MakeBranch();
					Schema->TryCreateConnection(MakeVarGet(TEXT("bIslandProbeFound")), FoundBr->GetConditionPin());
					PExec->MakeLinkTo(FoundBr->GetExecPin());
					FoundBr->GetThenPin()->MakeLinkTo(ProbeMergeIn);
					UEdGraphPin* NoneExec = FoundBr->GetElsePin();
					EmitLog(Graph, Schema, ModApiClass, NoneExec, ApiPin, SelfPin, TEXT("[RoyalClaws] IslandProbe: no NPC island found, skipping"));
					NoneExec->MakeLinkTo(ProbeMergeIn);
					LExec = FindPinCI(ProbeMerge, UEdGraphSchema_K2::PN_Then.ToString(), EGPD_Output);
				}
			}

			UK2Node_VariableSet* SetPrev = MakeVarSet(TEXT("PreviewTicks"));
			Schema->TrySetDefaultValue(*FindPinCI(SetPrev, TEXT("PreviewTicks"), EGPD_Input), TEXT("10"));
			LinkExec(LExec, SetPrev);

			EmitCallSelfEvt(LExec, TEXT("ShowEnvoyCard"));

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

			// Step 0: pick up the Portrait Patching option, and write the perf line to modlog.txt every 30 s.
			EmitCallSelfEvt(TExec, TEXT("RefreshPortraitOption"));
			{
				UK2Node_CallFunction* AddLog = MakeCall(Graph, UKismetMathLibrary::StaticClass()->FindFunctionByName(TEXT("Add_IntInt")));
				Schema->TryCreateConnection(MakeVarGet(TEXT("WidgetLogTicks")), FindPinCI(AddLog, TEXT("A"), EGPD_Input));
				Schema->TrySetDefaultValue(*FindPinCI(AddLog, TEXT("B"), EGPD_Input), TEXT("1"));
				UK2Node_CallFunction* ModLog = MakeCall(Graph, UKismetMathLibrary::StaticClass()->FindFunctionByName(TEXT("Percent_IntInt")));
				Schema->TryCreateConnection(FindPinCI(AddLog, TEXT("ReturnValue"), EGPD_Output), FindPinCI(ModLog, TEXT("A"), EGPD_Input));
				Schema->TrySetDefaultValue(*FindPinCI(ModLog, TEXT("B"), EGPD_Input), TEXT("30"));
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
			// Diagnostic test build: dump newly visible target widgets (capped; see DiagDumpTargets).
			{
				UK2Node_IfThenElse* DiagBr = MakeBranch();
				Schema->TryCreateConnection(MakeVarGet(TEXT("bPortraitsEnabled")), DiagBr->GetConditionPin());
				TExec->MakeLinkTo(DiagBr->GetExecPin());
				UEdGraphPin* DoDiag = DiagBr->GetThenPin();
				EmitCallSelfEvt(DoDiag, TEXT("DiagDumpTargets"));
				UK2Node_VariableSet* MergeDiag = MakeMergeSink();
				UEdGraphPin* MergeDiagIn = FindPinCI(MergeDiag, UEdGraphSchema_K2::PN_Execute.ToString(), EGPD_Input);
				DoDiag->MakeLinkTo(MergeDiagIn);
				DiagBr->GetElsePin()->MakeLinkTo(MergeDiagIn);
				TExec = FindPinCI(MergeDiag, UEdGraphSchema_K2::PN_Then.ToString(), EGPD_Output);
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
			EmitCallSelfEvt(DoRotExec, TEXT("DispatchActiveHouse"));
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

			// Phase 2: Pre-arrival royal letter 1 day before Tax Day (AArcoSystems::GetDaysUntilTaxDay() == 1)
			FProperty* MailArrProp = ArcoSystemsClass->FindPropertyByName(TEXT("m_pendingMailNotifs"));
			UFunction* GetDaysFn = ArcoSystemsClass->FindFunctionByName(TEXT("GetDaysUntilTaxDay"));
			// Array_Add needs a writable reference: a BlueprintReadOnly array would fail the Blueprint compile on the builder,
			// so skip the feature (with a warning) rather than lose the whole cook.
			const bool bMailArrWritable = MailArrProp && MailArrProp->HasAnyPropertyFlags(CPF_BlueprintVisible) && !MailArrProp->HasAnyPropertyFlags(CPF_BlueprintReadOnly);
			if (MailStyleNotifStruct && bMailArrWritable && GetDaysFn)
			{
				UK2Node_CallFunction* GetDays = MakeCall(Graph, GetDaysFn);
				Schema->TryCreateConnection(SysObjPin, FindPinCI(GetDays, UEdGraphSchema_K2::PN_Self.ToString(), EGPD_Input));
				UEdGraphPin* DaysPin = FindPinCI(GetDays, TEXT("ReturnValue"), EGPD_Output);

				UK2Node_CallFunction* IsDay1 = MakeCall(Graph, UKismetMathLibrary::StaticClass()->FindFunctionByName(TEXT("EqualEqual_IntInt")));
				Schema->TryCreateConnection(DaysPin, FindPinCI(IsDay1, TEXT("A"), EGPD_Input));
				Schema->TrySetDefaultValue(*FindPinCI(IsDay1, TEXT("B"), EGPD_Input), TEXT("1"));

				UK2Node_IfThenElse* Day1Br = MakeBranch();
				Schema->TryCreateConnection(FindPinCI(IsDay1, TEXT("ReturnValue"), EGPD_Output), Day1Br->GetConditionPin());
				Step3Exec->MakeLinkTo(Day1Br->GetExecPin());

				// Day == 1: if (!SentPreArrivalForVisit) -> push FMailStyleNotif onto m_pendingMailNotifs
				UEdGraphPin* D1Exec = Day1Br->GetThenPin();
				UK2Node_CallFunction* NotSent = MakeCall(Graph, UKismetMathLibrary::StaticClass()->FindFunctionByName(TEXT("Not_PreBool")));
				Schema->TryCreateConnection(MakeVarGet(TEXT("SentPreArrivalForVisit")), FindPinCI(NotSent, TEXT("A"), EGPD_Input));
				UK2Node_IfThenElse* SendMailBr = MakeBranch();
				Schema->TryCreateConnection(FindPinCI(NotSent, TEXT("ReturnValue"), EGPD_Output), SendMailBr->GetConditionPin());
				D1Exec->MakeLinkTo(SendMailBr->GetExecPin());

				UEdGraphPin* DoSendExec = SendMailBr->GetThenPin();
				UK2Node_VariableSet* MarkSent = MakeVarSet(TEXT("SentPreArrivalForVisit"));
				Schema->TrySetDefaultValue(*FindPinCI(MarkSent, TEXT("SentPreArrivalForVisit"), EGPD_Input), TEXT("true"));
				LinkExec(DoSendExec, MarkSent);

				// Pick PreArrivalNotif_0/1/2 based on DisplayedHouse (0=persiana, 1=birman, 2=tama) and Array_Add to m_pendingMailNotifs
				UK2Node_VariableGet* GetMailArr = NewObject<UK2Node_VariableGet>(Graph);
				GetMailArr->VariableReference.SetFromField<FProperty>(MailArrProp, false);
				Graph->AddNode(GetMailArr, false, false);
				GetMailArr->CreateNewGuid();
				GetMailArr->PostPlacedNewNode();
				GetMailArr->AllocateDefaultPins();
				Schema->TryCreateConnection(SysObjPin, FindPinCI(GetMailArr, UEdGraphSchema_K2::PN_Self.ToString(), EGPD_Input));
				UEdGraphPin* MailArrOut = FindPinCI(GetMailArr, TEXT("m_pendingMailNotifs"), EGPD_Output);

				auto EmitAddPreArrival = [&](UEdGraphPin*& BranchExec, const FName& NotifVarName) {
					UK2Node_CallArrayFunction* AddMail = NewObject<UK2Node_CallArrayFunction>(Graph);
					AddMail->SetFromFunction(UKismetArrayLibrary::StaticClass()->FindFunctionByName(TEXT("Array_Add")));
					Graph->AddNode(AddMail, false, false);
					AddMail->CreateNewGuid();
					AddMail->PostPlacedNewNode();
					AddMail->AllocateDefaultPins();
					check(Schema->TryCreateConnection(MailArrOut, FindPinCI(AddMail, TEXT("TargetArray"), EGPD_Input)));
					check(Schema->TryCreateConnection(MakeVarGet(NotifVarName), FindPinCI(AddMail, TEXT("NewItem"), EGPD_Input)));
					LinkExec(BranchExec, AddMail);
				};

				UK2Node_CallFunction* IsH0 = MakeCall(Graph, UKismetMathLibrary::StaticClass()->FindFunctionByName(TEXT("EqualEqual_IntInt")));
				Schema->TryCreateConnection(MakeVarGet(TEXT("DisplayedHouse")), FindPinCI(IsH0, TEXT("A"), EGPD_Input));
				Schema->TrySetDefaultValue(*FindPinCI(IsH0, TEXT("B"), EGPD_Input), TEXT("0"));
				UK2Node_IfThenElse* BrH0 = MakeBranch();
				Schema->TryCreateConnection(FindPinCI(IsH0, TEXT("ReturnValue"), EGPD_Output), BrH0->GetConditionPin());
				DoSendExec->MakeLinkTo(BrH0->GetExecPin());
				UEdGraphPin* ExecH0 = BrH0->GetThenPin();
				EmitAddPreArrival(ExecH0, TEXT("PreArrivalNotif_0"));

				UK2Node_CallFunction* IsH1 = MakeCall(Graph, UKismetMathLibrary::StaticClass()->FindFunctionByName(TEXT("EqualEqual_IntInt")));
				Schema->TryCreateConnection(MakeVarGet(TEXT("DisplayedHouse")), FindPinCI(IsH1, TEXT("A"), EGPD_Input));
				Schema->TrySetDefaultValue(*FindPinCI(IsH1, TEXT("B"), EGPD_Input), TEXT("1"));
				UK2Node_IfThenElse* BrH1 = MakeBranch();
				Schema->TryCreateConnection(FindPinCI(IsH1, TEXT("ReturnValue"), EGPD_Output), BrH1->GetConditionPin());
				BrH0->GetElsePin()->MakeLinkTo(BrH1->GetExecPin());
				UEdGraphPin* ExecH1 = BrH1->GetThenPin();
				EmitAddPreArrival(ExecH1, TEXT("PreArrivalNotif_1"));

				UEdGraphPin* ExecH2 = BrH1->GetElsePin();
				EmitAddPreArrival(ExecH2, TEXT("PreArrivalNotif_2"));

				UK2Node_VariableSet* MergeSent = MakeVarSet(TEXT("LoopIdxC"));
				Schema->TrySetDefaultValue(*FindPinCI(MergeSent, TEXT("LoopIdxC"), EGPD_Input), TEXT("0"));
				UEdGraphPin* MergeSentIn = FindPinCI(MergeSent, UEdGraphSchema_K2::PN_Execute.ToString(), EGPD_Input);
				ExecH0->MakeLinkTo(MergeSentIn);
				ExecH1->MakeLinkTo(MergeSentIn);
				ExecH2->MakeLinkTo(MergeSentIn);
				DoSendExec = FindPinCI(MergeSent, UEdGraphSchema_K2::PN_Then.ToString(), EGPD_Output);
				EmitLog(Graph, Schema, ModApiClass, DoSendExec, ApiPin, SelfPin, TEXT("[RoyalClaws] Dispatched pre-arrival royal letter!"));

				// Day != 1: if Days > 1 -> reset SentPreArrivalForVisit = false
				UEdGraphPin* NotD1Exec = Day1Br->GetElsePin();
				UK2Node_CallFunction* DaysGt1 = MakeCall(Graph, UKismetMathLibrary::StaticClass()->FindFunctionByName(TEXT("Greater_IntInt")));
				Schema->TryCreateConnection(DaysPin, FindPinCI(DaysGt1, TEXT("A"), EGPD_Input));
				Schema->TrySetDefaultValue(*FindPinCI(DaysGt1, TEXT("B"), EGPD_Input), TEXT("1"));
				UK2Node_IfThenElse* RstMailBr = MakeBranch();
				Schema->TryCreateConnection(FindPinCI(DaysGt1, TEXT("ReturnValue"), EGPD_Output), RstMailBr->GetConditionPin());
				NotD1Exec->MakeLinkTo(RstMailBr->GetExecPin());
				UEdGraphPin* DoRstExec = RstMailBr->GetThenPin();
				UK2Node_VariableSet* ClearSent = MakeVarSet(TEXT("SentPreArrivalForVisit"));
				Schema->TrySetDefaultValue(*FindPinCI(ClearSent, TEXT("SentPreArrivalForVisit"), EGPD_Input), TEXT("false"));
				LinkExec(DoRstExec, ClearSent);

				UK2Node_VariableSet* MergeMail = MakeVarSet(TEXT("LoopIdxC"));
				Schema->TrySetDefaultValue(*FindPinCI(MergeMail, TEXT("LoopIdxC"), EGPD_Input), TEXT("0"));
				UEdGraphPin* MergeMailIn = FindPinCI(MergeMail, UEdGraphSchema_K2::PN_Execute.ToString(), EGPD_Input);
				SendMailBr->GetElsePin()->MakeLinkTo(MergeMailIn);
				DoSendExec->MakeLinkTo(MergeMailIn);
				RstMailBr->GetElsePin()->MakeLinkTo(MergeMailIn);
				DoRstExec->MakeLinkTo(MergeMailIn);
				Step3Exec = FindPinCI(MergeMail, UEdGraphSchema_K2::PN_Then.ToString(), EGPD_Output);
				UE_LOG(LogRoyalClawsBuild, Display, TEXT("Wired Pre-Arrival Royal Letters onto AArcoSystems::m_pendingMailNotifs!"));
			}
			else
			{
				UE_LOG(LogRoyalClawsBuild, Warning, TEXT("Skipping m_pendingMailNotifs pre-arrival wiring (MailStruct=%p Prop=%p BlueprintVisible=%d ReadOnly=%d GetDaysFn=%p)"),
					MailStyleNotifStruct, MailArrProp, MailArrProp ? MailArrProp->HasAnyPropertyFlags(CPF_BlueprintVisible) : 0,
					MailArrProp ? MailArrProp->HasAnyPropertyFlags(CPF_BlueprintReadOnly) : 0, GetDaysFn);
			}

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
			EmitCallSelfEvt(ArrExec, TEXT("ShowEnvoyCard"));
			EmitLog(Graph, Schema, ModApiClass, ArrExec, ApiPin, SelfPin, TEXT("[RoyalClaws] TAX_SHIP docked at harbor — Royal Envoy Card, Ship Livery & Dock Medallion active!"));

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
		for (int32 i = 0; i < 3; ++i) Pal->ExplicitAssets.Add(EnvoyCards[i]);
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

	UE_LOG(LogRoyalClawsBuild, Display, TEXT("=== RoyalClaws v1.2.0 Asset, Widget & Blueprint Generation SUCCEEDED! ==="));
	return 0;
}
