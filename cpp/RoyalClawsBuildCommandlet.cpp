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
#include "GameFramework/SaveGame.h"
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
#include "Kismet/BlueprintMapLibrary.h"
#include "Kismet/GameplayStatics.h"
#include "Kismet/KismetArrayLibrary.h"
#include "Kismet/KismetGuidLibrary.h"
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
				if (AActor* ActCDO = Cast<AActor>(CDO))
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
	UClass* QuestTrackerClass = nullptr;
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
		else if (CName == TEXT("QuestTracker")) QuestTrackerClass = *It;
	}
	UScriptStruct* DockedShipStruct = nullptr;
	UScriptStruct* HudActionStruct = nullptr;
	UScriptStruct* MailStyleNotifStruct = nullptr;
	UScriptStruct* QuestBatchStateStruct = nullptr;
	for (TObjectIterator<UScriptStruct> It; It; ++It)
	{
		if (It->GetName() == TEXT("DockableShipData")) DockedShipStruct = *It;
		else if (It->GetName() == TEXT("HudAction")) HudActionStruct = *It;
		else if (It->GetName() == TEXT("MailStyleNotif")) MailStyleNotifStruct = *It;
		else if (It->GetName() == TEXT("QuestBatchState")) QuestBatchStateStruct = *It;
	}
	if (!ModApiClass || !ArcoSystemsClass || !BoatClass || !NauticalShipClass || !FactionDockClass || !SpatialDockNotifClass || !ArcoWidgetBaseClass || !NaviUiClass || !QuestTrackerClass || !DockedShipStruct || !HudActionStruct || !QuestBatchStateStruct)
	{
		UE_LOG(LogRoyalClawsBuild, Error,
			TEXT("Missing Suzie types: ModAPI=%p ArcoSystems=%p Boat=%p NauticalShip=%p FactionDock=%p SpatialNotif=%p NaviUi=%p QuestTracker=%p DockShip=%p HudAction=%p QuestBatchState=%p"),
			ModApiClass, ArcoSystemsClass, BoatClass, NauticalShipClass, FactionDockClass, SpatialDockNotifClass, NaviUiClass, QuestTrackerClass, DockedShipStruct, HudActionStruct, QuestBatchStateStruct);
		return 1;
	}
	UE_LOG(LogRoyalClawsBuild, Display, TEXT("Found ModAPI=%s, Boat=%s, NauticalShip=%s, FactionDock=%s, SpatialNotif=%s"),
		*ModApiClass->GetPathName(), *BoatClass->GetPathName(), *NauticalShipClass->GetPathName(),
		*FactionDockClass->GetPathName(), *SpatialDockNotifClass->GetPathName());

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

	TArray<FTsvCommand> StartupCmds, StringCmds, HouseCmds[3], QuestSlotCmds[3][5];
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
		for (const FString& RawLine : QLines)
		{
			FString Line = RawLine;
			Line.TrimStartAndEndInline();
			if (Line.IsEmpty() || Line.StartsWith(TEXT("#"))) continue;
			TArray<FString> Parts;
			Line.ParseIntoArray(Parts, TEXT("\t"), false);
			if (Parts.Num() >= 4)
			{
				const int32 HIdx = FCString::Atoi(*Parts[0]);
				const int32 SIdx = FCString::Atoi(*Parts[1]); // 1..5
				if (HIdx >= 0 && HIdx < 3 && SIdx >= 1 && SIdx <= 5)
				{
					FTsvCommand Cmd;
					Cmd.Op = TEXT("WRITE");
					Cmd.TableOrLang = TEXT("Quests_Lookup");
					Cmd.Target = FString::Printf(TEXT("quest.radient.claw.%d|%s"), SIdx, *Parts[2]);
					Cmd.Value = Parts[3];
					QuestSlotCmds[HIdx][SIdx - 1].Add(Cmd);
				}
			}
		}
	}

	// 3c. Create BP_RoyalClawsSaveGame (USaveGame cache so BP_MapLoad::ReceiveBeginPlay restores pinned quest slots BEFORE UQuestTracker::RecordLoad!)
	UBlueprint* SaveGameBP = nullptr;
	{
		UPackage* SavePkg = CreatePackage(TEXT("/Game/Mods/RoyalClaws/BP_RoyalClawsSaveGame"));
		SaveGameBP = FKismetEditorUtilities::CreateBlueprint(
			USaveGame::StaticClass(),
			SavePkg,
			TEXT("BP_RoyalClawsSaveGame"),
			BPTYPE_Normal,
			UBlueprint::StaticClass(),
			UBlueprintGeneratedClass::StaticClass(),
			FName("RoyalClawsCommandlet"));
		check(SaveGameBP);
		FEdGraphPinType SGIntType(UEdGraphSchema_K2::PC_Int, NAME_None, nullptr, EPinContainerType::None, false, FEdGraphTerminalType());
		for (int32 s = 1; s <= 5; ++s)
		{
			FBlueprintEditorUtils::AddMemberVariable(SaveGameBP, *FString::Printf(TEXT("CachedSlotOwner_%d"), s), SGIntType, TEXT("-1"));
		}
		FBlueprintEditorUtils::AddMemberVariable(SaveGameBP, TEXT("CachedDefaultHouse"), SGIntType, TEXT("0"));
		// Identifies which save these pins came from, so OnSaveLoaded can tell when the cross-save cache guessed wrong.
		FEdGraphPinType SGStrType(UEdGraphSchema_K2::PC_String, NAME_None, nullptr, EPinContainerType::None, false, FEdGraphTerminalType());
		FBlueprintEditorUtils::AddMemberVariable(SaveGameBP, TEXT("CachedPinToken"), SGStrType, TEXT(""));
		if (!CompileAndSaveBP(SaveGameBP)) return 1;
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
		for (int32 s = 0; s < 5; ++s) EmitTsvCommands(Graph, Schema, ModApiClass, TB, ApiPin, SelfPin, QuestSlotCmds[1][s]);
		EmitLog(Graph, Schema, ModApiClass, TB, ApiPin, SelfPin, TEXT("[RoyalClaws] BP_Startup pre-seeded House 1 (Admiral Birman)"));

		UK2Node_CallFunction* IsT = MakeCall(Graph, UKismetStringLibrary::StaticClass()->FindFunctionByName(TEXT("EqualEqual_StrStr")));
		Schema->TryCreateConnection(OptPin, FindPinCI(IsT, TEXT("A"), EGPD_Input));
		Schema->TrySetDefaultValue(*FindPinCI(IsT, TEXT("B"), EGPD_Input), TEXT("Always Baron Maine"));
		UK2Node_IfThenElse* BrT = MakeBr();
		Schema->TryCreateConnection(FindPinCI(IsT, TEXT("ReturnValue"), EGPD_Output), BrT->GetConditionPin());
		BrB->GetElsePin()->MakeLinkTo(BrT->GetExecPin());
		UEdGraphPin* TT = BrT->GetThenPin();
		EmitTsvCommands(Graph, Schema, ModApiClass, TT, ApiPin, SelfPin, HouseCmds[2]);
		for (int32 s = 0; s < 5; ++s) EmitTsvCommands(Graph, Schema, ModApiClass, TT, ApiPin, SelfPin, QuestSlotCmds[2][s]);
		EmitLog(Graph, Schema, ModApiClass, TT, ApiPin, SelfPin, TEXT("[RoyalClaws] BP_Startup pre-seeded House 2 (Baron Maine)"));

		UEdGraphPin* TP = BrT->GetElsePin();
		EmitTsvCommands(Graph, Schema, ModApiClass, TP, ApiPin, SelfPin, HouseCmds[0]);
		for (int32 s = 0; s < 5; ++s) EmitTsvCommands(Graph, Schema, ModApiClass, TP, ApiPin, SelfPin, QuestSlotCmds[0][s]);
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
		FEdGraphPinType QuestStateArrType(UEdGraphSchema_K2::PC_Struct, NAME_None, QuestBatchStateStruct, EPinContainerType::Array, false, FEdGraphTerminalType());

		for (int32 s = 1; s <= 5; ++s)
		{
			FBlueprintEditorUtils::AddMemberVariable(BP, *FString::Printf(TEXT("QuestSlotOwner_%d"), s), IntType, TEXT("-1"));
			FBlueprintEditorUtils::AddMemberVariable(BP, *FString::Printf(TEXT("SlotActive_%d"), s), BoolType, TEXT("false"));
		}
		FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("bQuestSlotsDirty"), BoolType, TEXT("false"));
		FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("TempEffHouse"), IntType, TEXT("0"));
		FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("TempQuestStates"), QuestStateArrType);
		FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("TempQuestLoopIdx"), IntType, TEXT("0"));
		FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("TextBlockClassArr"), ClassArrType);
		FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("TempTextWidgets"), ChildWidgetArrType);
		FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("TempTextLoopIdx"), IntType, TEXT("0"));
		FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("bIsQuestCardWidget"), BoolType, TEXT("false"));
		FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("bMatchedQuestOwner"), BoolType, TEXT("false"));
		// Images the last full portrait scan patched (or found already patched), re-asserted every frame by ReassertClawPortraits.
		FEdGraphPinType ImageArrType(UEdGraphSchema_K2::PC_Object, NAME_None, UImage::StaticClass(), EPinContainerType::Array, false, FEdGraphTerminalType());
		FEdGraphPinType TexArrType(UEdGraphSchema_K2::PC_Object, NAME_None, UTexture2D::StaticClass(), EPinContainerType::Array, false, FEdGraphTerminalType());
		FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("PatchedImages"), ImageArrType);
		FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("PatchedImageTex"), TexArrType);
		FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("ReassertIdx"), IntType, TEXT("0"));
		FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("PortraitMergeSink"), IntType, TEXT("0"));
		FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("PinToken"), StrType, TEXT(""));
		FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("RestoredPinToken"), StrType, TEXT(""));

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
		UK2Node_CustomEvent* SyncQuestSlotsEvt = MakeCustomEvt(TEXT("SyncQuestSlots"));
		UK2Node_CustomEvent* SaveQuestPinsEvt = MakeCustomEvt(TEXT("SaveQuestPins"));
		UK2Node_CustomEvent* TrackActiveQuestsEvt = MakeCustomEvt(TEXT("TrackActiveQuests"));
		UK2Node_CustomEvent* ReassertPortraitsEvt = MakeCustomEvt(TEXT("ReassertClawPortraits"));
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

		// --- Wire PatchClawPortraits: replaces any Whiskerwood_Cats_* (or stale T_Portrait_*) UImage in live UI (Dock Medallion, Payment Screen, Gift Supplies, etc.) ---
		{
			UEdGraphPin* PExec = FindPinCI(PatchPortraitsEvt, UEdGraphSchema_K2::PN_Then.ToString(), EGPD_Output);
			UEdGraphPin* SelfPin = FindPinCI(MakeSelf(Graph), UEdGraphSchema_K2::PN_Self.ToString(), EGPD_Output);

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

			// 3. GetAllWidgetsOfClass(UUserWidget, TopLevelOnly=false)
			UK2Node_CallFunction* GetAllW = MakeCall(Graph, UWidgetBlueprintLibrary::StaticClass()->FindFunctionByName(TEXT("GetAllWidgetsOfClass")));
			Schema->TryCreateConnection(SelfPin, FindPinCI(GetAllW, TEXT("WorldContextObject"), EGPD_Input));
			FindPinCI(GetAllW, TEXT("WidgetClass"), EGPD_Input)->DefaultObject = UUserWidget::StaticClass();
			Schema->TrySetDefaultValue(*FindPinCI(GetAllW, TEXT("TopLevelOnly"), EGPD_Input), TEXT("false"));
			LinkExec(PExec, GetAllW);

			UK2Node_VariableSet* SaveWArr = MakeVarSet(TEXT("TempWidgets"));
			Schema->TryCreateConnection(FindPinCI(GetAllW, TEXT("FoundWidgets"), EGPD_Output), FindPinCI(SaveWArr, TEXT("TempWidgets"), EGPD_Input));
			LinkExec(PExec, SaveWArr);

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

			EmitForEachVarArray(PExec, TEXT("TempWidgets"), TEXT("TempPortraitIdxA"), [&](UEdGraphPin*& WExec, UEdGraphPin* WPin) {
				UK2Node_CallFunction* WObjName = MakeCall(Graph, UKismetSystemLibrary::StaticClass()->FindFunctionByName(TEXT("GetObjectName")));
				Schema->TryCreateConnection(WPin, FindPinCI(WObjName, TEXT("Object"), EGPD_Input));
				UK2Node_CallFunction* IsRew = MakeCall(Graph, UKismetStringLibrary::StaticClass()->FindFunctionByName(TEXT("Contains")));
				Schema->TryCreateConnection(FindPinCI(WObjName, TEXT("ReturnValue"), EGPD_Output), FindPinCI(IsRew, TEXT("SearchIn"), EGPD_Input));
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

				// Filter WPin by name BEFORE FindDecendentsOfClasses so we skip 15,000+ unrelated widgets!
				auto MakeContainsW = [&](const FString& Sub) -> UEdGraphPin* {
					UK2Node_CallFunction* C = MakeCall(Graph, UKismetStringLibrary::StaticClass()->FindFunctionByName(TEXT("Contains")));
					Schema->TryCreateConnection(FindPinCI(WObjName, TEXT("ReturnValue"), EGPD_Output), FindPinCI(C, TEXT("SearchIn"), EGPD_Input));
					Schema->TrySetDefaultValue(*FindPinCI(C, TEXT("Substring"), EGPD_Input), Sub);
					return FindPinCI(C, TEXT("ReturnValue"), EGPD_Output);
				};
				auto MakeOrW = [&](UEdGraphPin* A, UEdGraphPin* B) -> UEdGraphPin* {
					UK2Node_CallFunction* O = MakeCall(Graph, UKismetMathLibrary::StaticClass()->FindFunctionByName(TEXT("BooleanOR")));
					Schema->TryCreateConnection(A, FindPinCI(O, TEXT("A"), EGPD_Input));
					Schema->TryCreateConnection(B, FindPinCI(O, TEXT("B"), EGPD_Input));
					return FindPinCI(O, TEXT("ReturnValue"), EGPD_Output);
				};
				UEdGraphPin* WantW = MakeContainsW(TEXT("RewardSelectionScreen"));
				UEdGraphPin* IsTaxOffW = MakeContainsW(TEXT("Arcoview_TaxOffice"));
				UEdGraphPin* IsTaxRepW = MakeContainsW(TEXT("Arcoview_TaxReport"));
				UEdGraphPin* IsAnyTaxW = MakeOrW(IsTaxOffW, IsTaxRepW);
				UEdGraphPin* IsQuestCardW = MakeOrW(MakeContainsW(TEXT("HudQuestEntry")), MakeContainsW(TEXT("MessageQuestMissionCard")));
				IsQuestCardW = MakeOrW(IsQuestCardW, MakeContainsW(TEXT("QuestCondensed")));
				IsQuestCardW = MakeOrW(IsQuestCardW, MakeContainsW(TEXT("MailLetter")));
				IsQuestCardW = MakeOrW(IsQuestCardW, MakeContainsW(TEXT("EmergencyQuest")));

				WantW = MakeOrW(WantW, MakeContainsW(TEXT("DockedShipSpatialNotif")));
				WantW = MakeOrW(WantW, IsAnyTaxW);
				WantW = MakeOrW(WantW, MakeContainsW(TEXT("TaxBreakdown")));
				WantW = MakeOrW(WantW, MakeContainsW(TEXT("BP_DockedBoatUI_TaxShip")));
				WantW = MakeOrW(WantW, IsQuestCardW);
				WantW = MakeOrW(WantW, MakeContainsW(TEXT("Notif")));
				WantW = MakeOrW(WantW, MakeContainsW(TEXT("Details_FactionDock_New")));
				WantW = MakeOrW(WantW, MakeContainsW(TEXT("NavalCalendar")));

				// If WPin is a visible Arcoview_TaxOffice/TaxReport, mark bTaxViewOpen = true
				UK2Node_CallFunction* IsWVis = MakeCall(Graph, UWidget::StaticClass()->FindFunctionByName(TEXT("IsVisible")));
				Schema->TryCreateConnection(WPin, FindPinCI(IsWVis, UEdGraphSchema_K2::PN_Self.ToString(), EGPD_Input));
				UK2Node_CallFunction* IsTaxOpenNow = MakeCall(Graph, UKismetMathLibrary::StaticClass()->FindFunctionByName(TEXT("BooleanAND")));
				Schema->TryCreateConnection(IsAnyTaxW, FindPinCI(IsTaxOpenNow, TEXT("A"), EGPD_Input));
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

				UK2Node_IfThenElse* WantWBr = MakeBranch();
				Schema->TryCreateConnection(WantW, WantWBr->GetConditionPin());
				WExec->MakeLinkTo(WantWBr->GetExecPin());
				UEdGraphPin* ScanWExec = WantWBr->GetThenPin();

				UK2Node_VariableSet* SaveIsQC = MakeVarSet(TEXT("bIsQuestCardWidget"));
				Schema->TryCreateConnection(IsQuestCardW, FindPinCI(SaveIsQC, TEXT("bIsQuestCardWidget"), EGPD_Input));
				LinkExec(ScanWExec, SaveIsQC);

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
					check(Schema->TryCreateConnection(ImgPin, FindPinCI(AddPatchedImg, TEXT("NewItem"), EGPD_Input)));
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
				WExec = FindPinCI(MergeWantW, UEdGraphSchema_K2::PN_Then.ToString(), EGPD_Output);
			});

			EmitCallSelfEvt(PExec, TEXT("UpdateTaxDossier"));
		}

		// --- Wire ReceiveTick (TG_PostUpdateWork, also while paused) ---
		// The full PatchClawPortraits scan walks every UUserWidget (15,000+) in Blueprint, so it only runs every
		// PortraitFullScanFrames frames. Every other frame, ReassertClawPortraits re-applies the textures the last
		// scan set on the handful of images it found, which keeps vanilla per-frame overwrites from showing.
		// Newly opened widgets get their portrait within PortraitFullScanFrames frames.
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
			UK2Node_CallFunction* IsZeroTC = MakeCall(Graph, UKismetMathLibrary::StaticClass()->FindFunctionByName(TEXT("EqualEqual_IntInt")));
			Schema->TryCreateConnection(MakeVarGet(TEXT("PortraitTickCount")), FindPinCI(IsZeroTC, TEXT("A"), EGPD_Input));
			Schema->TrySetDefaultValue(*FindPinCI(IsZeroTC, TEXT("B"), EGPD_Input), TEXT("0"));
			UK2Node_IfThenElse* TickPatchBr = MakeBranch();
			Schema->TryCreateConnection(FindPinCI(IsZeroTC, TEXT("ReturnValue"), EGPD_Output), TickPatchBr->GetConditionPin());
			RTExec->MakeLinkTo(TickPatchBr->GetExecPin());
			UEdGraphPin* FullScanExec = TickPatchBr->GetThenPin();
			EmitCallSelfEvt(FullScanExec, TEXT("PatchClawPortraits"));
			UEdGraphPin* ReassertExec = TickPatchBr->GetElsePin();
			EmitCallSelfEvt(ReassertExec, TEXT("ReassertClawPortraits"));
		}

		// --- Wire ReassertClawPortraits: cheap per-frame pass over PatchedImages only ---
		{
			UEdGraphPin* RAExec = FindPinCI(ReassertPortraitsEvt, UEdGraphSchema_K2::PN_Then.ToString(), EGPD_Output);
			FProperty* BrushPropRA = UImage::StaticClass()->FindPropertyByName(TEXT("Brush"));
			check(BrushPropRA);
			EmitForEachVarArray(RAExec, TEXT("PatchedImages"), TEXT("ReassertIdx"), [&](UEdGraphPin*& RBodyExec, UEdGraphPin* RImgPin) {
				UK2Node_CallFunction* IsImgVal = MakeCall(Graph, UKismetSystemLibrary::StaticClass()->FindFunctionByName(TEXT("IsValid")));
				Schema->TryCreateConnection(RImgPin, FindPinCI(IsImgVal, TEXT("Object"), EGPD_Input));
				UK2Node_IfThenElse* ValidBr = MakeBranch();
				Schema->TryCreateConnection(FindPinCI(IsImgVal, TEXT("ReturnValue"), EGPD_Output), ValidBr->GetConditionPin());
				RBodyExec->MakeLinkTo(ValidBr->GetExecPin());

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
				ValidBr->GetThenPin()->MakeLinkTo(DiffBr->GetExecPin());

				UEdGraphPin* DoSetExec = DiffBr->GetThenPin();
				UK2Node_CallFunction* SetImgTexRA = MakeCall(Graph, UImage::StaticClass()->FindFunctionByName(TEXT("SetBrushFromTexture")));
				Schema->TryCreateConnection(RImgPin, FindPinCI(SetImgTexRA, UEdGraphSchema_K2::PN_Self.ToString(), EGPD_Input));
				Schema->TryCreateConnection(WantTexPin, FindPinCI(SetImgTexRA, TEXT("Texture"), EGPD_Input));
				Schema->TrySetDefaultValue(*FindPinCI(SetImgTexRA, TEXT("bMatchSize"), EGPD_Input), TEXT("false"));
				LinkExec(DoSetExec, SetImgTexRA);

				UK2Node_VariableSet* MergeRA = MakeMergeSink();
				UEdGraphPin* MergeRAIn = FindPinCI(MergeRA, UEdGraphSchema_K2::PN_Execute.ToString(), EGPD_Input);
				ValidBr->GetElsePin()->MakeLinkTo(MergeRAIn);
				DiffBr->GetElsePin()->MakeLinkTo(MergeRAIn);
				DoSetExec->MakeLinkTo(MergeRAIn);
				RBodyExec = FindPinCI(MergeRA, UEdGraphSchema_K2::PN_Then.ToString(), EGPD_Output);
			});
		}

		// --- Wire SyncQuestSlots: updates Quests_Lookup[quest.radient.claw.1..5] per slot (pinned owner if >=0, else DisplayedHouse) ---
		{
			UEdGraphPin* SQExec = FindPinCI(SyncQuestSlotsEvt, UEdGraphSchema_K2::PN_Then.ToString(), EGPD_Output);
			UEdGraphPin* SelfPin = nullptr;
			UEdGraphPin* ApiPin = nullptr;
			EmitGetModApi(Graph, ModApiClass, SQExec, SelfPin, ApiPin);

			for (int32 s = 1; s <= 5; ++s)
			{
				const FName OwnerVar(*FString::Printf(TEXT("QuestSlotOwner_%d"), s));
				UK2Node_CallFunction* Ge0 = MakeCall(Graph, UKismetMathLibrary::StaticClass()->FindFunctionByName(TEXT("GreaterEqual_IntInt")));
				Schema->TryCreateConnection(MakeVarGet(OwnerVar), FindPinCI(Ge0, TEXT("A"), EGPD_Input));
				Schema->TrySetDefaultValue(*FindPinCI(Ge0, TEXT("B"), EGPD_Input), TEXT("0"));

				UK2Node_CallFunction* SelH = MakeCall(Graph, UKismetMathLibrary::StaticClass()->FindFunctionByName(TEXT("SelectInt")));
				Schema->TryCreateConnection(MakeVarGet(OwnerVar), FindPinCI(SelH, TEXT("A"), EGPD_Input));
				Schema->TryCreateConnection(MakeVarGet(TEXT("DisplayedHouse")), FindPinCI(SelH, TEXT("B"), EGPD_Input));
				Schema->TryCreateConnection(FindPinCI(Ge0, TEXT("ReturnValue"), EGPD_Output), FindPinCI(SelH, TEXT("bPickA"), EGPD_Input));

				UK2Node_VariableSet* SaveEff = MakeVarSet(TEXT("TempEffHouse"));
				Schema->TryCreateConnection(FindPinCI(SelH, TEXT("ReturnValue"), EGPD_Output), FindPinCI(SaveEff, TEXT("TempEffHouse"), EGPD_Input));
				LinkExec(SQExec, SaveEff);

				UK2Node_CallFunction* Eq0 = MakeCall(Graph, UKismetMathLibrary::StaticClass()->FindFunctionByName(TEXT("EqualEqual_IntInt")));
				Schema->TryCreateConnection(MakeVarGet(TEXT("TempEffHouse")), FindPinCI(Eq0, TEXT("A"), EGPD_Input));
				Schema->TrySetDefaultValue(*FindPinCI(Eq0, TEXT("B"), EGPD_Input), TEXT("0"));
				UK2Node_IfThenElse* Br0 = MakeBranch();
				Schema->TryCreateConnection(FindPinCI(Eq0, TEXT("ReturnValue"), EGPD_Output), Br0->GetConditionPin());
				SQExec->MakeLinkTo(Br0->GetExecPin());
				UEdGraphPin* S0 = Br0->GetThenPin();
				EmitTsvCommands(Graph, Schema, ModApiClass, S0, ApiPin, SelfPin, QuestSlotCmds[0][s - 1]);

				UK2Node_CallFunction* Eq1 = MakeCall(Graph, UKismetMathLibrary::StaticClass()->FindFunctionByName(TEXT("EqualEqual_IntInt")));
				Schema->TryCreateConnection(MakeVarGet(TEXT("TempEffHouse")), FindPinCI(Eq1, TEXT("A"), EGPD_Input));
				Schema->TrySetDefaultValue(*FindPinCI(Eq1, TEXT("B"), EGPD_Input), TEXT("1"));
				UK2Node_IfThenElse* Br1 = MakeBranch();
				Schema->TryCreateConnection(FindPinCI(Eq1, TEXT("ReturnValue"), EGPD_Output), Br1->GetConditionPin());
				Br0->GetElsePin()->MakeLinkTo(Br1->GetExecPin());
				UEdGraphPin* S1 = Br1->GetThenPin();
				EmitTsvCommands(Graph, Schema, ModApiClass, S1, ApiPin, SelfPin, QuestSlotCmds[1][s - 1]);

				UEdGraphPin* S2 = Br1->GetElsePin();
				EmitTsvCommands(Graph, Schema, ModApiClass, S2, ApiPin, SelfPin, QuestSlotCmds[2][s - 1]);

				UK2Node_VariableSet* MergeS = MakeVarSet(TEXT("LoopIdxC"));
				Schema->TrySetDefaultValue(*FindPinCI(MergeS, TEXT("LoopIdxC"), EGPD_Input), TEXT("0"));
				UEdGraphPin* MergeSIn = FindPinCI(MergeS, UEdGraphSchema_K2::PN_Execute.ToString(), EGPD_Input);
				S0->MakeLinkTo(MergeSIn);
				S1->MakeLinkTo(MergeSIn);
				S2->MakeLinkTo(MergeSIn);
				SQExec = FindPinCI(MergeS, UEdGraphSchema_K2::PN_Then.ToString(), EGPD_Output);
			}
		}

		// --- Wire SaveQuestPins: persists QuestSlotOwner_1..5 to BOTH ModSaveData (.sav) and BP_RoyalClawsSaveGame (for pre-RecordLoad restore!) ---
		{
			UEdGraphPin* SPExec = FindPinCI(SaveQuestPinsEvt, UEdGraphSchema_K2::PN_Then.ToString(), EGPD_Output);
			UEdGraphPin* SelfPin = nullptr;
			UEdGraphPin* ApiPin = nullptr;
			EmitGetModApi(Graph, ModApiClass, SPExec, SelfPin, ApiPin);

			// Persist nothing until this save's own mod data has loaded: before OnSaveLoaded the pins are only the
			// cross-save cache's guess, and writing them would stamp that guess with a fresh token.
			UK2Node_IfThenElse* LoadedGuardBr = MakeBranch();
			Schema->TryCreateConnection(MakeVarGet(TEXT("bSaveLoaded")), LoadedGuardBr->GetConditionPin());
			SPExec->MakeLinkTo(LoadedGuardBr->GetExecPin());
			SPExec = LoadedGuardBr->GetThenPin();

			// Give this save a pin token the first time we persist pins for it (new game or pre-1.2 save).
			UK2Node_CallFunction* TokEmpty = MakeCall(Graph, UKismetStringLibrary::StaticClass()->FindFunctionByName(TEXT("IsEmpty")));
			Schema->TryCreateConnection(MakeVarGet(TEXT("PinToken")), FindPinCI(TokEmpty, TEXT("InString"), EGPD_Input));
			UK2Node_IfThenElse* TokEmptyBr = MakeBranch();
			Schema->TryCreateConnection(FindPinCI(TokEmpty, TEXT("ReturnValue"), EGPD_Output), TokEmptyBr->GetConditionPin());
			SPExec->MakeLinkTo(TokEmptyBr->GetExecPin());
			UEdGraphPin* NewTokExec = TokEmptyBr->GetThenPin();
			UK2Node_CallFunction* NewGuidN = MakeCall(Graph, UKismetGuidLibrary::StaticClass()->FindFunctionByName(TEXT("NewGuid")));
			if (NewGuidN->FindPin(UEdGraphSchema_K2::PN_Execute)) LinkExec(NewTokExec, NewGuidN);
			UK2Node_CallFunction* GuidStr = MakeCall(Graph, UKismetGuidLibrary::StaticClass()->FindFunctionByName(TEXT("Conv_GuidToString")));
			check(Schema->TryCreateConnection(FindPinCI(NewGuidN, TEXT("ReturnValue"), EGPD_Output), FindPinCI(GuidStr, TEXT("InGuid"), EGPD_Input)));
			UK2Node_VariableSet* SetNewTok = MakeVarSet(TEXT("PinToken"));
			check(Schema->TryCreateConnection(FindPinCI(GuidStr, TEXT("ReturnValue"), EGPD_Output), FindPinCI(SetNewTok, TEXT("PinToken"), EGPD_Input)));
			LinkExec(NewTokExec, SetNewTok);
			UK2Node_VariableSet* MergeTok = MakeMergeSink();
			UEdGraphPin* MergeTokIn = FindPinCI(MergeTok, UEdGraphSchema_K2::PN_Execute.ToString(), EGPD_Input);
			TokEmptyBr->GetElsePin()->MakeLinkTo(MergeTokIn);
			NewTokExec->MakeLinkTo(MergeTokIn);
			SPExec = FindPinCI(MergeTok, UEdGraphSchema_K2::PN_Then.ToString(), EGPD_Output);

			UK2Node_CallFunction* WriteTok = MakeModApiCall(Graph, ModApiClass, TEXT("WriteModSaveData"), ApiPin, SelfPin);
			Schema->TrySetDefaultValue(*FindPinCI(WriteTok, TEXT("modId"), EGPD_Input), TEXT("RoyalClaws"));
			Schema->TrySetDefaultValue(*FindPinCI(WriteTok, TEXT("Key"), EGPD_Input), TEXT("QuestPinToken"));
			Schema->TryCreateConnection(MakeVarGet(TEXT("PinToken")), FindPinCI(WriteTok, TEXT("Value"), EGPD_Input));
			LinkExec(SPExec, WriteTok);

			for (int32 s = 1; s <= 5; ++s)
			{
				const FName OwnerVar(*FString::Printf(TEXT("QuestSlotOwner_%d"), s));
				UK2Node_CallFunction* IntStr = MakeCall(Graph, UKismetStringLibrary::StaticClass()->FindFunctionByName(TEXT("Conv_IntToString")));
				Schema->TryCreateConnection(MakeVarGet(OwnerVar), FindPinCI(IntStr, TEXT("InInt"), EGPD_Input));

				UK2Node_CallFunction* WritePin = MakeModApiCall(Graph, ModApiClass, TEXT("WriteModSaveData"), ApiPin, SelfPin);
				Schema->TrySetDefaultValue(*FindPinCI(WritePin, TEXT("modId"), EGPD_Input), TEXT("RoyalClaws"));
				Schema->TrySetDefaultValue(*FindPinCI(WritePin, TEXT("Key"), EGPD_Input), FString::Printf(TEXT("QuestSlotOwner_%d"), s));
				Schema->TryCreateConnection(FindPinCI(IntStr, TEXT("ReturnValue"), EGPD_Output), FindPinCI(WritePin, TEXT("Value"), EGPD_Input));
				LinkExec(SPExec, WritePin);
			}

			UK2Node_CallFunction* CreateSG = MakeCall(Graph, UGameplayStatics::StaticClass()->FindFunctionByName(TEXT("CreateSaveGameObject")));
			FindPinCI(CreateSG, TEXT("SaveGameClass"), EGPD_Input)->DefaultObject = SaveGameBP->GeneratedClass;
			LinkExec(SPExec, CreateSG);
			UEdGraphPin* SGObjPin = FindPinCI(CreateSG, TEXT("ReturnValue"), EGPD_Output);

			UK2Node_DynamicCast* CastSG = NewObject<UK2Node_DynamicCast>(Graph);
			CastSG->TargetType = SaveGameBP->GeneratedClass;
			Graph->AddNode(CastSG, false, false);
			CastSG->CreateNewGuid();
			CastSG->PostPlacedNewNode();
			CastSG->SetPurity(false);
			CastSG->AllocateDefaultPins();
			Schema->TryCreateConnection(SGObjPin, FindPinCI(CastSG, UEdGraphSchema_K2::PN_ObjectToCast.ToString(), EGPD_Input));
			SPExec->MakeLinkTo(FindPinCI(CastSG, UEdGraphSchema_K2::PN_Execute.ToString(), EGPD_Input));
			UEdGraphPin* SGOk = FindPinCI(CastSG, UEdGraphSchema_K2::PN_CastSucceeded.ToString(), EGPD_Output);
			UEdGraphPin* SGTypedPin = nullptr;
			for (UEdGraphPin* P : CastSG->Pins)
			{
				if (P && P->Direction == EGPD_Output && P->PinType.PinCategory == UEdGraphSchema_K2::PC_Object) { SGTypedPin = P; break; }
			}
			check(SGTypedPin);

			for (int32 s = 1; s <= 5; ++s)
			{
				const FName CacheVar(*FString::Printf(TEXT("CachedSlotOwner_%d"), s));
				const FName OwnerVar(*FString::Printf(TEXT("QuestSlotOwner_%d"), s));
				FProperty* CProp = SaveGameBP->GeneratedClass->FindPropertyByName(CacheVar);
				check(CProp);
				UK2Node_VariableSet* SetSGVar = NewObject<UK2Node_VariableSet>(Graph);
				SetSGVar->VariableReference.SetFromField<FProperty>(CProp, false);
				Graph->AddNode(SetSGVar, false, false);
				SetSGVar->CreateNewGuid();
				SetSGVar->PostPlacedNewNode();
				SetSGVar->AllocateDefaultPins();
				Schema->TryCreateConnection(SGTypedPin, FindPinCI(SetSGVar, UEdGraphSchema_K2::PN_Self.ToString(), EGPD_Input));
				Schema->TryCreateConnection(MakeVarGet(OwnerVar), FindPinCI(SetSGVar, CacheVar.ToString(), EGPD_Input));
				LinkExec(SGOk, SetSGVar);
			}
			{
				FProperty* DefHProp = SaveGameBP->GeneratedClass->FindPropertyByName(TEXT("CachedDefaultHouse"));
				check(DefHProp);
				UK2Node_VariableSet* SetSGDef = NewObject<UK2Node_VariableSet>(Graph);
				SetSGDef->VariableReference.SetFromField<FProperty>(DefHProp, false);
				Graph->AddNode(SetSGDef, false, false);
				SetSGDef->CreateNewGuid();
				SetSGDef->PostPlacedNewNode();
				SetSGDef->AllocateDefaultPins();
				Schema->TryCreateConnection(SGTypedPin, FindPinCI(SetSGDef, UEdGraphSchema_K2::PN_Self.ToString(), EGPD_Input));
				Schema->TryCreateConnection(MakeVarGet(TEXT("DisplayedHouse")), FindPinCI(SetSGDef, TEXT("CachedDefaultHouse"), EGPD_Input));
				LinkExec(SGOk, SetSGDef);
			}
			{
				FProperty* TokProp = SaveGameBP->GeneratedClass->FindPropertyByName(TEXT("CachedPinToken"));
				check(TokProp);
				UK2Node_VariableSet* SetSGTok = NewObject<UK2Node_VariableSet>(Graph);
				SetSGTok->VariableReference.SetFromField<FProperty>(TokProp, false);
				Graph->AddNode(SetSGTok, false, false);
				SetSGTok->CreateNewGuid();
				SetSGTok->PostPlacedNewNode();
				SetSGTok->AllocateDefaultPins();
				Schema->TryCreateConnection(SGTypedPin, FindPinCI(SetSGTok, UEdGraphSchema_K2::PN_Self.ToString(), EGPD_Input));
				Schema->TryCreateConnection(MakeVarGet(TEXT("PinToken")), FindPinCI(SetSGTok, TEXT("CachedPinToken"), EGPD_Input));
				LinkExec(SGOk, SetSGTok);
			}

			UK2Node_CallFunction* SaveToSlot = MakeCall(Graph, UGameplayStatics::StaticClass()->FindFunctionByName(TEXT("SaveGameToSlot")));
			Schema->TryCreateConnection(SGObjPin, FindPinCI(SaveToSlot, TEXT("SaveGameObject"), EGPD_Input));
			Schema->TrySetDefaultValue(*FindPinCI(SaveToSlot, TEXT("SlotName"), EGPD_Input), TEXT("RoyalClaws_QuestPinCache"));
			Schema->TrySetDefaultValue(*FindPinCI(SaveToSlot, TEXT("UserIndex"), EGPD_Input), TEXT("0"));
			LinkExec(SGOk, SaveToSlot);
		}

		// --- Wire TrackActiveQuests: inspects UQuestTracker::m_activeQuests to pin newly spawned Claw quests & free completed ones ---
		{
			UEdGraphPin* TQExec = FindPinCI(TrackActiveQuestsEvt, UEdGraphSchema_K2::PN_Then.ToString(), EGPD_Output);
			UEdGraphPin* SelfPin = FindPinCI(MakeSelf(Graph), UEdGraphSchema_K2::PN_Self.ToString(), EGPD_Output);

			for (int32 s = 1; s <= 5; ++s)
			{
				const FName ActVar(*FString::Printf(TEXT("SlotActive_%d"), s));
				UK2Node_VariableSet* ClrAct = MakeVarSet(ActVar);
				Schema->TrySetDefaultValue(*FindPinCI(ClrAct, ActVar.ToString(), EGPD_Input), TEXT("false"));
				LinkExec(TQExec, ClrAct);
			}
			UK2Node_VariableSet* ClrDirty = MakeVarSet(TEXT("bQuestSlotsDirty"));
			Schema->TrySetDefaultValue(*FindPinCI(ClrDirty, TEXT("bQuestSlotsDirty"), EGPD_Input), TEXT("false"));
			LinkExec(TQExec, ClrDirty);

			UK2Node_CallFunction* GetSys = MakeCall(Graph, UGameplayStatics::StaticClass()->FindFunctionByName(TEXT("GetActorOfClass")));
			Schema->TryCreateConnection(SelfPin, FindPinCI(GetSys, TEXT("WorldContextObject"), EGPD_Input));
			FindPinCI(GetSys, TEXT("ActorClass"), EGPD_Input)->DefaultObject = ArcoSystemsClass;
			if (GetSys->FindPin(UEdGraphSchema_K2::PN_Execute)) LinkExec(TQExec, GetSys);

			UK2Node_DynamicCast* CastSys = NewObject<UK2Node_DynamicCast>(Graph);
			CastSys->TargetType = ArcoSystemsClass;
			Graph->AddNode(CastSys, false, false);
			CastSys->CreateNewGuid();
			CastSys->PostPlacedNewNode();
			CastSys->SetPurity(false);
			CastSys->AllocateDefaultPins();
			Schema->TryCreateConnection(FindPinCI(GetSys, TEXT("ReturnValue"), EGPD_Output), FindPinCI(CastSys, UEdGraphSchema_K2::PN_ObjectToCast.ToString(), EGPD_Input));
			TQExec->MakeLinkTo(FindPinCI(CastSys, UEdGraphSchema_K2::PN_Execute.ToString(), EGPD_Input));
			UEdGraphPin* SysOk = FindPinCI(CastSys, UEdGraphSchema_K2::PN_CastSucceeded.ToString(), EGPD_Output);
			UEdGraphPin* SysPin = nullptr;
			for (UEdGraphPin* P : CastSys->Pins)
			{
				if (P && P->Direction == EGPD_Output && P->PinType.PinCategory == UEdGraphSchema_K2::PC_Object) { SysPin = P; break; }
			}
			check(SysPin);

			FProperty* QTProp = ArcoSystemsClass->FindPropertyByName(TEXT("m_questTracker"));
			FProperty* ActMapProp = QuestTrackerClass->FindPropertyByName(TEXT("m_activeQuests"));
			check(QTProp && ActMapProp);

			UK2Node_VariableGet* GetQT = NewObject<UK2Node_VariableGet>(Graph);
			GetQT->VariableReference.SetFromField<FProperty>(QTProp, false);
			Graph->AddNode(GetQT, false, false);
			GetQT->CreateNewGuid();
			GetQT->PostPlacedNewNode();
			GetQT->AllocateDefaultPins();
			Schema->TryCreateConnection(SysPin, FindPinCI(GetQT, UEdGraphSchema_K2::PN_Self.ToString(), EGPD_Input));
			UEdGraphPin* QTPin = FindPinCI(GetQT, TEXT("m_questTracker"), EGPD_Output);

			UK2Node_CallFunction* IsQTVal = MakeCall(Graph, UKismetSystemLibrary::StaticClass()->FindFunctionByName(TEXT("IsValid")));
			Schema->TryCreateConnection(QTPin, FindPinCI(IsQTVal, TEXT("Object"), EGPD_Input));
			UK2Node_IfThenElse* QTBr = MakeBranch();
			Schema->TryCreateConnection(FindPinCI(IsQTVal, TEXT("ReturnValue"), EGPD_Output), QTBr->GetConditionPin());
			SysOk->MakeLinkTo(QTBr->GetExecPin());
			UEdGraphPin* QTOkExec = QTBr->GetThenPin();

			UK2Node_VariableGet* GetActMap = NewObject<UK2Node_VariableGet>(Graph);
			GetActMap->VariableReference.SetFromField<FProperty>(ActMapProp, false);
			Graph->AddNode(GetActMap, false, false);
			GetActMap->CreateNewGuid();
			GetActMap->PostPlacedNewNode();
			GetActMap->AllocateDefaultPins();
			Schema->TryCreateConnection(QTPin, FindPinCI(GetActMap, UEdGraphSchema_K2::PN_Self.ToString(), EGPD_Input));

			UK2Node_CallFunction* MapVals = MakeCall(Graph, UBlueprintMapLibrary::StaticClass()->FindFunctionByName(TEXT("Map_Values")));
			check(Schema->TryCreateConnection(FindPinCI(GetActMap, TEXT("m_activeQuests"), EGPD_Output), FindPinCI(MapVals, TEXT("TargetMap"), EGPD_Input)));
			LinkExec(QTOkExec, MapVals);

			UK2Node_VariableSet* SaveQStates = MakeVarSet(TEXT("TempQuestStates"));
			check(Schema->TryCreateConnection(FindPinCI(MapVals, TEXT("Values"), EGPD_Output), FindPinCI(SaveQStates, TEXT("TempQuestStates"), EGPD_Input)));
			LinkExec(QTOkExec, SaveQStates);

			EmitForEachVarArray(QTOkExec, TEXT("TempQuestStates"), TEXT("TempQuestLoopIdx"), [&](UEdGraphPin*& QLoopExec, UEdGraphPin* QStatePin) {
				UK2Node_BreakStruct* BrkQ = NewObject<UK2Node_BreakStruct>(Graph);
				BrkQ->StructType = QuestBatchStateStruct;
				BrkQ->bMadeAfterOverridePinRemoval = true;
				Graph->AddNode(BrkQ, false, false);
				BrkQ->CreateNewGuid();
				BrkQ->PostPlacedNewNode();
				BrkQ->AllocateDefaultPins();
				for (FOptionalPinFromProperty& OptPin : BrkQ->ShowPinForProperties)
				{
					if (OptPin.PropertyName == TEXT("questDefKey")) OptPin.bShowPin = true;
				}
				BrkQ->ReconstructNode();
				UEdGraphPin* StructIn = nullptr;
				for (UEdGraphPin* P : BrkQ->Pins)
				{
					if (P && P->Direction == EGPD_Input) { StructIn = P; break; }
				}
				check(StructIn);
				check(Schema->TryCreateConnection(QStatePin, StructIn));
				UEdGraphPin* DefKeyPin = FindPinCI(BrkQ, TEXT("questDefKey"), EGPD_Output);
				check(DefKeyPin);

				UK2Node_CallFunction* KeyToStr = MakeCall(Graph, UKismetStringLibrary::StaticClass()->FindFunctionByName(TEXT("Conv_NameToString")));
				Schema->TryCreateConnection(DefKeyPin, FindPinCI(KeyToStr, TEXT("InName"), EGPD_Input));
				UEdGraphPin* KeyStrPin = FindPinCI(KeyToStr, TEXT("ReturnValue"), EGPD_Output);

				for (int32 s = 1; s <= 5; ++s)
				{
					const FName ActVar(*FString::Printf(TEXT("SlotActive_%d"), s));
					const FName OwnerVar(*FString::Printf(TEXT("QuestSlotOwner_%d"), s));

					UK2Node_CallFunction* IsSlot = MakeCall(Graph, UKismetStringLibrary::StaticClass()->FindFunctionByName(TEXT("EqualEqual_StrStr")));
					Schema->TryCreateConnection(KeyStrPin, FindPinCI(IsSlot, TEXT("A"), EGPD_Input));
					Schema->TrySetDefaultValue(*FindPinCI(IsSlot, TEXT("B"), EGPD_Input), FString::Printf(TEXT("quest.radient.claw.%d"), s));

					UK2Node_IfThenElse* SlotBr = MakeBranch();
					Schema->TryCreateConnection(FindPinCI(IsSlot, TEXT("ReturnValue"), EGPD_Output), SlotBr->GetConditionPin());
					QLoopExec->MakeLinkTo(SlotBr->GetExecPin());
					UEdGraphPin* HitExec = SlotBr->GetThenPin();

					UK2Node_VariableSet* MarkAct = MakeVarSet(ActVar);
					Schema->TrySetDefaultValue(*FindPinCI(MarkAct, ActVar.ToString(), EGPD_Input), TEXT("true"));
					LinkExec(HitExec, MarkAct);

					UK2Node_CallFunction* Unowned = MakeCall(Graph, UKismetMathLibrary::StaticClass()->FindFunctionByName(TEXT("Less_IntInt")));
					Schema->TryCreateConnection(MakeVarGet(OwnerVar), FindPinCI(Unowned, TEXT("A"), EGPD_Input));
					Schema->TrySetDefaultValue(*FindPinCI(Unowned, TEXT("B"), EGPD_Input), TEXT("0"));
					UK2Node_IfThenElse* UnownedBr = MakeBranch();
					Schema->TryCreateConnection(FindPinCI(Unowned, TEXT("ReturnValue"), EGPD_Output), UnownedBr->GetConditionPin());
					HitExec->MakeLinkTo(UnownedBr->GetExecPin());
					UEdGraphPin* PinItExec = UnownedBr->GetThenPin();

					UK2Node_VariableSet* SetOwner = MakeVarSet(OwnerVar);
					Schema->TryCreateConnection(MakeVarGet(TEXT("DisplayedHouse")), FindPinCI(SetOwner, OwnerVar.ToString(), EGPD_Input));
					LinkExec(PinItExec, SetOwner);

					UK2Node_VariableSet* MarkDirty = MakeVarSet(TEXT("bQuestSlotsDirty"));
					Schema->TrySetDefaultValue(*FindPinCI(MarkDirty, TEXT("bQuestSlotsDirty"), EGPD_Input), TEXT("true"));
					LinkExec(PinItExec, MarkDirty);

					UK2Node_VariableSet* MergeSlot = MakeVarSet(TEXT("LoopIdxC"));
					Schema->TrySetDefaultValue(*FindPinCI(MergeSlot, TEXT("LoopIdxC"), EGPD_Input), TEXT("0"));
					UEdGraphPin* MergeSlotIn = FindPinCI(MergeSlot, UEdGraphSchema_K2::PN_Execute.ToString(), EGPD_Input);
					SlotBr->GetElsePin()->MakeLinkTo(MergeSlotIn);
					UnownedBr->GetElsePin()->MakeLinkTo(MergeSlotIn);
					PinItExec->MakeLinkTo(MergeSlotIn);
					QLoopExec = FindPinCI(MergeSlot, UEdGraphSchema_K2::PN_Then.ToString(), EGPD_Output);
				}
			});

			// Free any slot whose quest is no longer in m_activeQuests (completed / declined / expired)
			for (int32 s = 1; s <= 5; ++s)
			{
				const FName ActVar(*FString::Printf(TEXT("SlotActive_%d"), s));
				const FName OwnerVar(*FString::Printf(TEXT("QuestSlotOwner_%d"), s));

				UK2Node_CallFunction* NotAct = MakeCall(Graph, UKismetMathLibrary::StaticClass()->FindFunctionByName(TEXT("Not_PreBool")));
				Schema->TryCreateConnection(MakeVarGet(ActVar), FindPinCI(NotAct, TEXT("A"), EGPD_Input));
				UK2Node_CallFunction* WasOwned = MakeCall(Graph, UKismetMathLibrary::StaticClass()->FindFunctionByName(TEXT("GreaterEqual_IntInt")));
				Schema->TryCreateConnection(MakeVarGet(OwnerVar), FindPinCI(WasOwned, TEXT("A"), EGPD_Input));
				Schema->TrySetDefaultValue(*FindPinCI(WasOwned, TEXT("B"), EGPD_Input), TEXT("0"));
				UK2Node_CallFunction* ShouldFree = MakeCall(Graph, UKismetMathLibrary::StaticClass()->FindFunctionByName(TEXT("BooleanAND")));
				Schema->TryCreateConnection(FindPinCI(NotAct, TEXT("ReturnValue"), EGPD_Output), FindPinCI(ShouldFree, TEXT("A"), EGPD_Input));
				Schema->TryCreateConnection(FindPinCI(WasOwned, TEXT("ReturnValue"), EGPD_Output), FindPinCI(ShouldFree, TEXT("B"), EGPD_Input));

				UK2Node_IfThenElse* FreeBr = MakeBranch();
				Schema->TryCreateConnection(FindPinCI(ShouldFree, TEXT("ReturnValue"), EGPD_Output), FreeBr->GetConditionPin());
				QTOkExec->MakeLinkTo(FreeBr->GetExecPin());
				UEdGraphPin* DoFreeExec = FreeBr->GetThenPin();

				UK2Node_VariableSet* FreeOwner = MakeVarSet(OwnerVar);
				Schema->TrySetDefaultValue(*FindPinCI(FreeOwner, OwnerVar.ToString(), EGPD_Input), TEXT("-1"));
				LinkExec(DoFreeExec, FreeOwner);

				UK2Node_VariableSet* MarkDirty2 = MakeVarSet(TEXT("bQuestSlotsDirty"));
				Schema->TrySetDefaultValue(*FindPinCI(MarkDirty2, TEXT("bQuestSlotsDirty"), EGPD_Input), TEXT("true"));
				LinkExec(DoFreeExec, MarkDirty2);

				UK2Node_VariableSet* MergeFree = MakeVarSet(TEXT("LoopIdxC"));
				Schema->TrySetDefaultValue(*FindPinCI(MergeFree, TEXT("LoopIdxC"), EGPD_Input), TEXT("0"));
				UEdGraphPin* MergeFreeIn = FindPinCI(MergeFree, UEdGraphSchema_K2::PN_Execute.ToString(), EGPD_Input);
				FreeBr->GetElsePin()->MakeLinkTo(MergeFreeIn);
				DoFreeExec->MakeLinkTo(MergeFreeIn);
				QTOkExec = FindPinCI(MergeFree, UEdGraphSchema_K2::PN_Then.ToString(), EGPD_Output);
			}

			UK2Node_IfThenElse* DirtyBr = MakeBranch();
			Schema->TryCreateConnection(MakeVarGet(TEXT("bQuestSlotsDirty")), DirtyBr->GetConditionPin());
			QTOkExec->MakeLinkTo(DirtyBr->GetExecPin());
			UEdGraphPin* DoSyncExec = DirtyBr->GetThenPin();
			EmitCallSelfEvt(DoSyncExec, TEXT("SyncQuestSlots"));
			EmitCallSelfEvt(DoSyncExec, TEXT("SaveQuestPins"));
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
			EmitCallSelfEvt(HExec, TEXT("SyncQuestSlots"));
			EmitCallSelfEvt(HExec, TEXT("SaveQuestPins"));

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

			// Restore pinned quest slots from BP_RoyalClawsSaveGame BEFORE UQuestTracker::RecordLoad runs!
			UK2Node_CallFunction* HasSG = MakeCall(Graph, UGameplayStatics::StaticClass()->FindFunctionByName(TEXT("DoesSaveGameExist")));
			Schema->TrySetDefaultValue(*FindPinCI(HasSG, TEXT("SlotName"), EGPD_Input), TEXT("RoyalClaws_QuestPinCache"));
			Schema->TrySetDefaultValue(*FindPinCI(HasSG, TEXT("UserIndex"), EGPD_Input), TEXT("0"));
			if (HasSG->FindPin(UEdGraphSchema_K2::PN_Execute)) LinkExec(BeginThen, HasSG);
			UK2Node_IfThenElse* HasSGBr = MakeBranch();
			Schema->TryCreateConnection(FindPinCI(HasSG, TEXT("ReturnValue"), EGPD_Output), HasSGBr->GetConditionPin());
			BeginThen->MakeLinkTo(HasSGBr->GetExecPin());
			UEdGraphPin* LoadSGExec = HasSGBr->GetThenPin();

			UK2Node_CallFunction* LoadSG = MakeCall(Graph, UGameplayStatics::StaticClass()->FindFunctionByName(TEXT("LoadGameFromSlot")));
			Schema->TrySetDefaultValue(*FindPinCI(LoadSG, TEXT("SlotName"), EGPD_Input), TEXT("RoyalClaws_QuestPinCache"));
			Schema->TrySetDefaultValue(*FindPinCI(LoadSG, TEXT("UserIndex"), EGPD_Input), TEXT("0"));
			LinkExec(LoadSGExec, LoadSG);

			UK2Node_DynamicCast* CastLoadedSG = NewObject<UK2Node_DynamicCast>(Graph);
			CastLoadedSG->TargetType = SaveGameBP->GeneratedClass;
			Graph->AddNode(CastLoadedSG, false, false);
			CastLoadedSG->CreateNewGuid();
			CastLoadedSG->PostPlacedNewNode();
			CastLoadedSG->SetPurity(false);
			CastLoadedSG->AllocateDefaultPins();
			Schema->TryCreateConnection(FindPinCI(LoadSG, TEXT("ReturnValue"), EGPD_Output), FindPinCI(CastLoadedSG, UEdGraphSchema_K2::PN_ObjectToCast.ToString(), EGPD_Input));
			LoadSGExec->MakeLinkTo(FindPinCI(CastLoadedSG, UEdGraphSchema_K2::PN_Execute.ToString(), EGPD_Input));
			UEdGraphPin* LoadedSGOk = FindPinCI(CastLoadedSG, UEdGraphSchema_K2::PN_CastSucceeded.ToString(), EGPD_Output);
			UEdGraphPin* LoadedSGPin = nullptr;
			for (UEdGraphPin* P : CastLoadedSG->Pins)
			{
				if (P && P->Direction == EGPD_Output && P->PinType.PinCategory == UEdGraphSchema_K2::PC_Object) { LoadedSGPin = P; break; }
			}
			check(LoadedSGPin);

			for (int32 s = 1; s <= 5; ++s)
			{
				const FName CacheVar(*FString::Printf(TEXT("CachedSlotOwner_%d"), s));
				const FName OwnerVar(*FString::Printf(TEXT("QuestSlotOwner_%d"), s));
				FProperty* CProp = SaveGameBP->GeneratedClass->FindPropertyByName(CacheVar);
				check(CProp);
				UK2Node_VariableGet* GetSGVar = NewObject<UK2Node_VariableGet>(Graph);
				GetSGVar->VariableReference.SetFromField<FProperty>(CProp, false);
				Graph->AddNode(GetSGVar, false, false);
				GetSGVar->CreateNewGuid();
				GetSGVar->PostPlacedNewNode();
				GetSGVar->AllocateDefaultPins();
				Schema->TryCreateConnection(LoadedSGPin, FindPinCI(GetSGVar, UEdGraphSchema_K2::PN_Self.ToString(), EGPD_Input));

				UK2Node_VariableSet* SetFromSG = MakeVarSet(OwnerVar);
				Schema->TryCreateConnection(FindPinCI(GetSGVar, CacheVar.ToString(), EGPD_Output), FindPinCI(SetFromSG, OwnerVar.ToString(), EGPD_Input));
				LinkExec(LoadedSGOk, SetFromSG);
			}
			{
				FProperty* DefHProp = SaveGameBP->GeneratedClass->FindPropertyByName(TEXT("CachedDefaultHouse"));
				check(DefHProp);
				UK2Node_VariableGet* GetSGDef = NewObject<UK2Node_VariableGet>(Graph);
				GetSGDef->VariableReference.SetFromField<FProperty>(DefHProp, false);
				Graph->AddNode(GetSGDef, false, false);
				GetSGDef->CreateNewGuid();
				GetSGDef->PostPlacedNewNode();
				GetSGDef->AllocateDefaultPins();
				Schema->TryCreateConnection(LoadedSGPin, FindPinCI(GetSGDef, UEdGraphSchema_K2::PN_Self.ToString(), EGPD_Input));

				UK2Node_VariableSet* SetDefDisp = MakeVarSet(TEXT("DisplayedHouse"));
				Schema->TryCreateConnection(FindPinCI(GetSGDef, TEXT("CachedDefaultHouse"), EGPD_Output), FindPinCI(SetDefDisp, TEXT("DisplayedHouse"), EGPD_Input));
				LinkExec(LoadedSGOk, SetDefDisp);
			}
			{
				FProperty* TokProp = SaveGameBP->GeneratedClass->FindPropertyByName(TEXT("CachedPinToken"));
				check(TokProp);
				UK2Node_VariableGet* GetSGTok = NewObject<UK2Node_VariableGet>(Graph);
				GetSGTok->VariableReference.SetFromField<FProperty>(TokProp, false);
				Graph->AddNode(GetSGTok, false, false);
				GetSGTok->CreateNewGuid();
				GetSGTok->PostPlacedNewNode();
				GetSGTok->AllocateDefaultPins();
				Schema->TryCreateConnection(LoadedSGPin, FindPinCI(GetSGTok, UEdGraphSchema_K2::PN_Self.ToString(), EGPD_Input));
				UK2Node_VariableSet* SetRestoredTok = MakeVarSet(TEXT("RestoredPinToken"));
				Schema->TryCreateConnection(FindPinCI(GetSGTok, TEXT("CachedPinToken"), EGPD_Output), FindPinCI(SetRestoredTok, TEXT("RestoredPinToken"), EGPD_Input));
				LinkExec(LoadedSGOk, SetRestoredTok);
			}
			EmitCallSelfEvt(LoadedSGOk, TEXT("SyncQuestSlots"));

			UK2Node_VariableSet* MergeLoadSG = MakeVarSet(TEXT("LoopIdxC"));
			Schema->TrySetDefaultValue(*FindPinCI(MergeLoadSG, TEXT("LoopIdxC"), EGPD_Input), TEXT("0"));
			UEdGraphPin* MergeLoadSGIn = FindPinCI(MergeLoadSG, UEdGraphSchema_K2::PN_Execute.ToString(), EGPD_Input);
			HasSGBr->GetElsePin()->MakeLinkTo(MergeLoadSGIn);
			FindPinCI(CastLoadedSG, UEdGraphSchema_K2::PN_CastFailed.ToString(), EGPD_Output)->MakeLinkTo(MergeLoadSGIn);
			LoadedSGOk->MakeLinkTo(MergeLoadSGIn);
			BeginThen = FindPinCI(MergeLoadSG, UEdGraphSchema_K2::PN_Then.ToString(), EGPD_Output);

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

			// Restore per-save-slot QuestSlotOwner_1..5 from ModSaveData
			for (int32 s = 1; s <= 5; ++s)
			{
				const FName OwnerVar(*FString::Printf(TEXT("QuestSlotOwner_%d"), s));
				UK2Node_CallFunction* ReadSlotS = MakeModApiCall(Graph, ModApiClass, TEXT("ReadModSaveData"), ApiPin, SelfPin);
				Schema->TrySetDefaultValue(*FindPinCI(ReadSlotS, TEXT("modId"), EGPD_Input), TEXT("RoyalClaws"));
				Schema->TrySetDefaultValue(*FindPinCI(ReadSlotS, TEXT("Key"), EGPD_Input), FString::Printf(TEXT("QuestSlotOwner_%d"), s));
				Schema->TrySetDefaultValue(*FindPinCI(ReadSlotS, TEXT("fallbackValue"), EGPD_Input), TEXT("-1"));
				LinkExec(LExec, ReadSlotS);

				UK2Node_CallFunction* SlotToInt = MakeCall(Graph, UKismetStringLibrary::StaticClass()->FindFunctionByName(TEXT("Conv_StringToInt")));
				Schema->TryCreateConnection(FindPinCI(ReadSlotS, TEXT("ReturnValue"), EGPD_Output), FindPinCI(SlotToInt, TEXT("InString"), EGPD_Input));

				UK2Node_VariableSet* SetSlotLoaded = MakeVarSet(OwnerVar);
				Schema->TryCreateConnection(FindPinCI(SlotToInt, TEXT("ReturnValue"), EGPD_Output), FindPinCI(SetSlotLoaded, OwnerVar.ToString(), EGPD_Input));
				LinkExec(LExec, SetSlotLoaded);
			}

			// Which save do these pins belong to? If the BeginPlay cache came from another save (or there was no
			// cache), the game has already rebuilt this save's pinned Claw quests from the wrong Quests_Lookup rows.
			// That cannot be undone from here; log it so it is visible in testing. The ApplyHouse -> SaveQuestPins call
			// that DispatchActiveHouse makes below rewrites the cache for this save, so its next load is correct.
			UK2Node_CallFunction* ReadTok = MakeModApiCall(Graph, ModApiClass, TEXT("ReadModSaveData"), ApiPin, SelfPin);
			Schema->TrySetDefaultValue(*FindPinCI(ReadTok, TEXT("modId"), EGPD_Input), TEXT("RoyalClaws"));
			Schema->TrySetDefaultValue(*FindPinCI(ReadTok, TEXT("Key"), EGPD_Input), TEXT("QuestPinToken"));
			Schema->TrySetDefaultValue(*FindPinCI(ReadTok, TEXT("fallbackValue"), EGPD_Input), TEXT(""));
			LinkExec(LExec, ReadTok);
			UK2Node_VariableSet* SetTok = MakeVarSet(TEXT("PinToken"));
			Schema->TryCreateConnection(FindPinCI(ReadTok, TEXT("ReturnValue"), EGPD_Output), FindPinCI(SetTok, TEXT("PinToken"), EGPD_Input));
			LinkExec(LExec, SetTok);
			{
				UK2Node_CallFunction* TokIsEmpty = MakeCall(Graph, UKismetStringLibrary::StaticClass()->FindFunctionByName(TEXT("IsEmpty")));
				Schema->TryCreateConnection(MakeVarGet(TEXT("PinToken")), FindPinCI(TokIsEmpty, TEXT("InString"), EGPD_Input));
				UK2Node_CallFunction* TokHas = MakeCall(Graph, UKismetMathLibrary::StaticClass()->FindFunctionByName(TEXT("Not_PreBool")));
				Schema->TryCreateConnection(FindPinCI(TokIsEmpty, TEXT("ReturnValue"), EGPD_Output), FindPinCI(TokHas, TEXT("A"), EGPD_Input));
				UK2Node_CallFunction* TokDiff = MakeCall(Graph, UKismetStringLibrary::StaticClass()->FindFunctionByName(TEXT("NotEqual_StrStr")));
				Schema->TryCreateConnection(MakeVarGet(TEXT("PinToken")), FindPinCI(TokDiff, TEXT("A"), EGPD_Input));
				Schema->TryCreateConnection(MakeVarGet(TEXT("RestoredPinToken")), FindPinCI(TokDiff, TEXT("B"), EGPD_Input));
				UK2Node_CallFunction* TokMismatch = MakeCall(Graph, UKismetMathLibrary::StaticClass()->FindFunctionByName(TEXT("BooleanAND")));
				Schema->TryCreateConnection(FindPinCI(TokHas, TEXT("ReturnValue"), EGPD_Output), FindPinCI(TokMismatch, TEXT("A"), EGPD_Input));
				Schema->TryCreateConnection(FindPinCI(TokDiff, TEXT("ReturnValue"), EGPD_Output), FindPinCI(TokMismatch, TEXT("B"), EGPD_Input));
				UK2Node_IfThenElse* MismatchBr = MakeBranch();
				Schema->TryCreateConnection(FindPinCI(TokMismatch, TEXT("ReturnValue"), EGPD_Output), MismatchBr->GetConditionPin());
				LExec->MakeLinkTo(MismatchBr->GetExecPin());
				UEdGraphPin* WarnExec = MismatchBr->GetThenPin();
				EmitLog(Graph, Schema, ModApiClass, WarnExec, ApiPin, SelfPin,
					TEXT("[RoyalClaws] WARNING: quest pin cache was from a different save; pinned Claw missions loaded in this session may show the wrong Claw until they finish. Cache now updated for this save."));
				UK2Node_VariableSet* MergeMis = MakeMergeSink();
				UEdGraphPin* MergeMisIn = FindPinCI(MergeMis, UEdGraphSchema_K2::PN_Execute.ToString(), EGPD_Input);
				MismatchBr->GetElsePin()->MakeLinkTo(MergeMisIn);
				WarnExec->MakeLinkTo(MergeMisIn);
				LExec = FindPinCI(MergeMis, UEdGraphSchema_K2::PN_Then.ToString(), EGPD_Output);
			}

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
			EmitCallSelfEvt(LExec, TEXT("TrackActiveQuests"));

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

			// Step 0: Pin any newly spawned Claw missions & free completed ones BEFORE any rotation!
			EmitCallSelfEvt(TExec, TEXT("TrackActiveQuests"));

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
			UK2Node_CallFunction* GetSys = MakeCall(Graph, UGameplayStatics::StaticClass()->FindFunctionByName(TEXT("GetActorOfClass")));
			Schema->TryCreateConnection(SelfPin, FindPinCI(GetSys, TEXT("WorldContextObject"), EGPD_Input));
			FindPinCI(GetSys, TEXT("ActorClass"), EGPD_Input)->DefaultObject = ArcoSystemsClass;
			if (GetSys->FindPin(UEdGraphSchema_K2::PN_Execute))
			{
				LinkExec(Step3Exec, GetSys);
			}

			UK2Node_DynamicCast* CastSys = NewObject<UK2Node_DynamicCast>(Graph);
			CastSys->TargetType = ArcoSystemsClass;
			Graph->AddNode(CastSys, false, false);
			CastSys->CreateNewGuid();
			CastSys->PostPlacedNewNode();
			CastSys->SetPurity(false);
			CastSys->AllocateDefaultPins();
			Schema->TryCreateConnection(FindPinCI(GetSys, TEXT("ReturnValue"), EGPD_Output), FindPinCI(CastSys, UEdGraphSchema_K2::PN_ObjectToCast.ToString(), EGPD_Input));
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
			if (MailStyleNotifStruct && MailArrProp && MailArrProp->HasAnyPropertyFlags(CPF_BlueprintVisible) && GetDaysFn)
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
				UE_LOG(LogRoyalClawsBuild, Warning, TEXT("Skipping m_pendingMailNotifs pre-arrival wiring (MailStruct=%p Prop=%p BlueprintVisible=%d GetDaysFn=%p)"),
					MailStyleNotifStruct, MailArrProp, MailArrProp ? MailArrProp->HasAnyPropertyFlags(CPF_BlueprintVisible) : 0, GetDaysFn);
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

			EmitCallSelfEvt(Step3Exec, TEXT("UpdateDockMedallion"));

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
		Pal->ExplicitAssets.Add(SaveGameBP);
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
