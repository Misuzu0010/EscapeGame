#include "EscapeWidgetBlueprintBuilderUtils.h"

#include "AssetToolsModule.h"
#include "Blueprint/WidgetTree.h"
#include "Brushes/SlateColorBrush.h"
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
#include "Components/ScaleBox.h"
#include "Components/ScrollBox.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Components/Widget.h"
#include "Engine/Texture2D.h"
#include "FileHelpers.h"
#include "IAssetTools.h"
#include "Inventory/UI/InventoryWidgetStyle.h"
#include "Kismet2/BlueprintEditorUtils.h"
#include "Kismet2/KismetEditorUtilities.h"
#include "Misc/PackageName.h"
#include "UI/EscapeUIStyleTokens.h"
#include "UObject/Package.h"
#include "UObject/UnrealType.h"
#include "WidgetBlueprint.h"
#include "WidgetBlueprintFactory.h"

namespace EscapeWidgetBuilderUtils
{
	bool ValidateGameAssetDirectory(
		const FString& AssetDirectory,
		const TCHAR* ContextLabel,
		FString& OutError)
	{
		if (!FPackageName::IsValidLongPackageName(AssetDirectory)
			|| !AssetDirectory.StartsWith(TEXT("/Game/")))
		{
			OutError = FString::Printf(
				TEXT("Invalid %s asset directory: %s"),
				ContextLabel ? ContextLabel : TEXT("UI"),
				*AssetDirectory);
			return false;
		}

		return true;
	}

	UTexture2D* LoadRequiredTexture(
		const TCHAR* ObjectPath,
		FString& OutError,
		const TCHAR* ContextLabel)
	{
		UTexture2D* Texture = LoadObject<UTexture2D>(nullptr, ObjectPath);
		if (!Texture)
		{
			OutError = FString::Printf(
				TEXT("Required %s texture is missing: %s"),
				ContextLabel ? ContextLabel : TEXT("UI"),
				ObjectPath);
		}
		return Texture;
	}

	bool ValidateWidgetBlueprintTarget(
		const FString& AssetDirectory,
		const FString& AssetName,
		UClass* ParentClass,
		FString& OutError,
		const TCHAR* ContextLabel)
	{
		if (!ParentClass)
		{
			OutError = FString::Printf(TEXT("Native parent class is missing for %s."), *AssetName);
			return false;
		}

		const FString ObjectPath = FString::Printf(
			TEXT("%s/%s.%s"),
			*AssetDirectory,
			*AssetName,
			*AssetName);
		UObject* ExistingObject = LoadObject<UObject>(nullptr, *ObjectPath);
		if (ExistingObject && !ExistingObject->IsA<UWidgetBlueprint>())
		{
			OutError = FString::Printf(
				TEXT("%s widget target exists with an incompatible type: %s (%s)."),
				ContextLabel ? ContextLabel : TEXT("UI"),
				*ObjectPath,
				*GetNameSafe(ExistingObject->GetClass()));
			return false;
		}

		return true;
	}

	bool NormalizeWidgetBlueprintParent(
		UWidgetBlueprint* Blueprint,
		UClass* ExpectedParentClass,
		FString& OutError)
	{
		if (!Blueprint || !ExpectedParentClass)
		{
			OutError = TEXT("Widget Blueprint parent normalization received an invalid Blueprint or native parent class.");
			return false;
		}

		if (Blueprint->ParentClass != ExpectedParentClass)
		{
			Blueprint->Modify();
			Blueprint->ParentClass = ExpectedParentClass;
			FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(Blueprint);
		}

		return true;
	}

	UWidgetBlueprint* LoadOrCreateWidgetBlueprint(
		const FString& AssetDirectory,
		const FString& AssetName,
		UClass* ParentClass,
		FString& OutError,
		const EParentMismatchPolicy MismatchPolicy,
		const TCHAR* ContextLabel)
	{
		if (!ParentClass)
		{
			OutError = FString::Printf(TEXT("Native parent class is missing for %s."), *AssetName);
			return nullptr;
		}

		const FString ObjectPath = FString::Printf(
			TEXT("%s/%s.%s"),
			*AssetDirectory,
			*AssetName,
			*AssetName);
		UWidgetBlueprint* Blueprint = LoadObject<UWidgetBlueprint>(nullptr, *ObjectPath);
		if (!Blueprint)
		{
			UWidgetBlueprintFactory* Factory = NewObject<UWidgetBlueprintFactory>();
			Factory->ParentClass = ParentClass;

			IAssetTools& AssetTools = FAssetToolsModule::GetModule().Get();
			Blueprint = Cast<UWidgetBlueprint>(AssetTools.CreateAsset(
				AssetName,
				AssetDirectory,
				UWidgetBlueprint::StaticClass(),
				Factory));
		}

		if (!Blueprint)
		{
			OutError = FString::Printf(
				TEXT("Could not create %s: %s"),
				ContextLabel ? ContextLabel : TEXT("Widget Blueprint"),
				*ObjectPath);
			return nullptr;
		}

		if (Blueprint->ParentClass != ParentClass)
		{
			if (MismatchPolicy == EParentMismatchPolicy::Reparent)
			{
				if (!NormalizeWidgetBlueprintParent(Blueprint, ParentClass, OutError))
				{
					return nullptr;
				}
			}
			else if (MismatchPolicy == EParentMismatchPolicy::Reject)
			{
				const FString ActualParentName = Blueprint->ParentClass
					? Blueprint->ParentClass->GetPathName()
					: TEXT("None");
				OutError = FString::Printf(
					TEXT("%s has an incompatible parent class: %s (expected: %s, actual: %s)"),
					ContextLabel ? ContextLabel : TEXT("Widget Blueprint"),
					*ObjectPath,
					*ParentClass->GetPathName(),
					*ActualParentName);
				return nullptr;
			}
		}

		return Blueprint;
	}

	UWidgetTree* ResetWidgetTree(UWidgetBlueprint* Blueprint)
	{
		if (!Blueprint)
		{
			return nullptr;
		}

		Blueprint->Modify();
		Blueprint->WidgetVariableNameToGuidMap.Reset();
		UWidgetTree* WidgetTree = NewObject<UWidgetTree>(Blueprint, NAME_None, RF_Transactional);
		Blueprint->WidgetTree = WidgetTree;
		return WidgetTree;
	}

	FSlateBrush MakeTextureBrush(
		UTexture2D* Texture,
		const ESlateBrushDrawType::Type DrawAs,
		const FMargin& Margin,
		const FLinearColor& Tint)
	{
		FSlateBrush Brush;
		Brush.DrawAs = DrawAs;
		Brush.Margin = Margin;
		Brush.TintColor = FSlateColor(Tint);
		Brush.SetResourceObject(Texture);
		if (Texture)
		{
			const FIntPoint ImportedSize = Texture->GetImportedSize();
			int32 SizeX = ImportedSize.X;
			int32 SizeY = ImportedSize.Y;
			if (SizeX <= 0 || SizeY <= 0)
			{
				SizeX = Texture->GetSizeX();
				SizeY = Texture->GetSizeY();
			}
			if (SizeX > 0 && SizeY > 0)
			{
				Brush.SetImageSize(FVector2D(static_cast<float>(SizeX), static_cast<float>(SizeY)));
			}
		}
		return Brush;
	}

	FSlateBrush MakeTextureBrushWithSize(
		UTexture2D* Texture,
		const FVector2D& ImageSize,
		const ESlateBrushDrawType::Type DrawAs,
		const FMargin& Margin,
		const FLinearColor& Tint)
	{
		FSlateBrush Brush = MakeTextureBrush(Texture, DrawAs, Margin, Tint);
		Brush.SetImageSize(ImageSize);
		return Brush;
	}

	FButtonStyle MakeTransparentButtonStyle(const bool bZeroPadding)
	{
		FSlateBrush NoDrawBrush;
		NoDrawBrush.DrawAs = ESlateBrushDrawType::NoDrawType;

		FButtonStyle Style;
		Style.SetNormal(NoDrawBrush);
		Style.SetHovered(NoDrawBrush);
		Style.SetPressed(NoDrawBrush);
		Style.SetDisabled(NoDrawBrush);
		if (bZeroPadding)
		{
			Style.SetNormalPadding(FMargin(0.0f));
			Style.SetPressedPadding(FMargin(0.0f));
		}
		return Style;
	}

	FSlateBrush MakeNineSliceBrush2x(
		UTexture2D* Texture,
		const float LeftPx,
		const float TopPx,
		const float RightPx,
		const float BottomPx,
		const FLinearColor& Tint)
	{
		return EscapeUIv2::MakeNineSliceBrush2x(Texture, LeftPx, TopPx, RightPx, BottomPx, Tint);
	}

	FSlateBrush MakeImageBrush2x(
		UTexture2D* Texture,
		const FLinearColor& Tint)
	{
		return EscapeUIv2::MakeImageBrush2x(Texture, Tint);
	}

	UTextBlock* MakeStyledText(
		UWidgetTree* WidgetTree,
		const FName Name,
		const FText& Text,
		const int32 FontSize,
		const FLinearColor& Color,
		const ETextJustify::Type Justify,
		const bool bAutoWrap,
		const bool bIsVariable,
		const int32 LetterSpacing)
	{
		UTextBlock* Label = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), Name);
		Label->bIsVariable = bIsVariable;
		Label->SetText(Text);
		Label->SetJustification(Justify);
		Label->SetAutoWrapText(bAutoWrap);
		FSlateFontInfo FontInfo = Label->GetFont();
		FontInfo.Size = FontSize;
		FontInfo.LetterSpacing = LetterSpacing;
		Label->SetFont(FontInfo);
		Label->SetColorAndOpacity(FSlateColor(Color));
		Label->SetShadowOffset(FVector2D(0.0f, 1.5f));
		Label->SetShadowColorAndOpacity(EscapeUIv2::TextShadow(0.88f));
		Label->SetVisibility(ESlateVisibility::HitTestInvisible);
		return Label;
	}

	UImage* MakeDecorImage(
		UWidgetTree* WidgetTree,
		const FName Name,
		const FSlateBrush& Brush,
		const bool bIsVariable)
	{
		UImage* Image = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass(), Name);
		Image->bIsVariable = bIsVariable;
		Image->SetBrush(Brush);
		Image->SetVisibility(ESlateVisibility::HitTestInvisible);
		return Image;
	}

	UScaleBox* MakeNineSlice2xBox(
		UWidgetTree* WidgetTree,
		const FName ImageName,
		const FSlateBrush& Brush,
		const FVector2D& LogicalSize,
		const bool bIsVariable)
	{
		UScaleBox* ScaleBox = WidgetTree->ConstructWidget<UScaleBox>(
			UScaleBox::StaticClass(),
			*FString::Printf(TEXT("ScaleBox_%s"), *ImageName.ToString()));
		ScaleBox->SetStretch(EStretch::UserSpecified);
		ScaleBox->SetUserSpecifiedScale(0.5f);
		ScaleBox->SetVisibility(ESlateVisibility::HitTestInvisible);

		USizeBox* SizeBox = WidgetTree->ConstructWidget<USizeBox>(
			USizeBox::StaticClass(),
			*FString::Printf(TEXT("SizeBox_%s"), *ImageName.ToString()));
		SizeBox->SetWidthOverride(FMath::Max(2.0f, LogicalSize.X * 2.0f));
		SizeBox->SetHeightOverride(FMath::Max(2.0f, LogicalSize.Y * 2.0f));
		SizeBox->SetVisibility(ESlateVisibility::HitTestInvisible);
		ScaleBox->SetContent(SizeBox);

		UImage* Image = MakeDecorImage(WidgetTree, ImageName, Brush, bIsVariable);
		SizeBox->SetContent(Image);
		return ScaleBox;
	}

	UScaleBox* AddNineSlice2xToCanvas(
		UWidgetTree* WidgetTree,
		UCanvasPanel* Canvas,
		const FName ImageName,
		const FSlateBrush& Brush,
		const FVector2D& Position,
		const FVector2D& Size,
		const int32 ZOrder,
		const bool bIsVariable)
	{
		UScaleBox* Box = MakeNineSlice2xBox(WidgetTree, ImageName, Brush, Size, bIsVariable);
		AddToCanvas(Canvas, Box, Position, Size, ZOrder);
		return Box;
	}

	void ApplyUIv2ScrollStyle(UScrollBox* ScrollBox)
	{
		InventoryWidgetStyle::ApplyScrollStyle(ScrollBox);
	}

	bool BuildUnifiedMenuHeader(
		UWidgetTree* WidgetTree,
		UCanvasPanel* TargetCanvas,
		const FVector2D& PanelOrigin,
		const FText& PageTitle,
		const int32 ActiveTabIndex,
		const FName AttributesButtonName,
		const FName InventoryButtonName,
		const FName QuestButtonName,
		const FName CloseButtonName,
		UButton*& OutAttributesBtn,
		UButton*& OutInventoryBtn,
		UButton*& OutQuestBtn,
		UButton*& OutCloseBtn,
		FString& OutError)
	{
		UTexture2D* HeaderRibbonTex = LoadRequiredTexture(EscapeUIv2::Textures::HeaderRibbon, OutError, TEXT("menu header"));
		UTexture2D* CharIconTex = LoadRequiredTexture(TEXT("/Game/UI/UI_v2/Menus/Icons/T_Menu_Icon_Character.T_Menu_Icon_Character"), OutError, TEXT("menu header"));
		UTexture2D* BagIconTex = LoadRequiredTexture(TEXT("/Game/UI/UI_v2/Menus/Icons/T_Cat_Icon_Misc.T_Cat_Icon_Misc"), OutError, TEXT("menu header"));
		UTexture2D* QuestIconTex = LoadRequiredTexture(TEXT("/Game/UI/UI_v2/Menus/Icons/T_Cat_Icon_Quest.T_Cat_Icon_Quest"), OutError, TEXT("menu header"));
		if (!HeaderRibbonTex || !CharIconTex || !BagIconTex || !QuestIconTex)
		{
			return false;
		}

		// 顶部羽化标题底带（1024×96 原图按 0.5x = 512×48 精确超采样绘制，完全避让 1× 护角）
		UImage* HeaderRibbon = MakeDecorImage(
			WidgetTree,
			TEXT("Image_MenuHeaderRibbon"),
			MakeImageBrush2x(HeaderRibbonTex));
		AddToCanvas(TargetCanvas, HeaderRibbon, PanelOrigin + FVector2D(40.0f, 26.0f), FVector2D(512.0f, 48.0f), 2);

		UTextBlock* TitleText = MakeStyledText(
			WidgetTree,
			TEXT("Text_MenuPageTitle"),
			PageTitle,
			26,
			EscapeUIv2::TitleGold(),
			ETextJustify::Left,
			false,
			false,
			80);
		AddToCanvas(TargetCanvas, TitleText, PanelOrigin + FVector2D(104.0f, 32.0f), FVector2D(280.0f, 38.0f), 3);

		struct FNavTabSpec
		{
			FName ButtonName;
			const TCHAR* Label;
			UTexture2D* IconTex;
			bool bActive;
		};
		const FNavTabSpec Tabs[3] = {
			{ AttributesButtonName, TEXT("角色属性 (O)"), CharIconTex, ActiveTabIndex == 0 },
			{ InventoryButtonName,  TEXT("背包 (I)"),     BagIconTex,  ActiveTabIndex == 1 },
			{ QuestButtonName,      TEXT("任务日志 (J)"), QuestIconTex, ActiveTabIndex == 2 }
		};

		UButton* CreatedTabs[3] = { nullptr, nullptr, nullptr };
		for (int32 Index = 0; Index < 3; ++Index)
		{
			const FNavTabSpec& Spec = Tabs[Index];
			UButton* TabBtn = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass(), Spec.ButtonName);
			TabBtn->bIsVariable = true;
			TabBtn->SetStyle(EscapeUIv2::MakeTabButtonStyle(Spec.bActive));
			TabBtn->SetIsEnabled(true);
			if (Spec.bActive)
			{
				TabBtn->SetVisibility(ESlateVisibility::HitTestInvisible);
			}

			UHorizontalBox* ContentRow = WidgetTree->ConstructWidget<UHorizontalBox>(
				UHorizontalBox::StaticClass(),
				*FString::Printf(TEXT("HBox_NavTab_%d"), Index));
			ContentRow->SetVisibility(ESlateVisibility::HitTestInvisible);

			USizeBox* IconBox = WidgetTree->ConstructWidget<USizeBox>(
				USizeBox::StaticClass(),
				*FString::Printf(TEXT("SizeBox_NavIcon_%d"), Index));
			IconBox->SetWidthOverride(22.0f);
			IconBox->SetHeightOverride(22.0f);
			UImage* IconImg = MakeDecorImage(
				WidgetTree,
				*FString::Printf(TEXT("Image_NavIcon_%d"), Index),
				MakeImageBrush2x(Spec.IconTex, Spec.bActive ? EscapeUIv2::TitleGold() : EscapeUIv2::SubheadStone()));
			IconBox->SetContent(IconImg);
			if (UHorizontalBoxSlot* IconSlot = ContentRow->AddChildToHorizontalBox(IconBox))
			{
				IconSlot->SetVerticalAlignment(VAlign_Center);
				IconSlot->SetPadding(FMargin(0.0f, 0.0f, 8.0f, 0.0f));
			}

			UTextBlock* TabLabel = MakeStyledText(
				WidgetTree,
				*FString::Printf(TEXT("Text_NavLabel_%d"), Index),
				FText::FromString(Spec.Label),
				16,
				Spec.bActive ? EscapeUIv2::TitleGold() : EscapeUIv2::BodyIvory(0.85f),
				ETextJustify::Center);
			if (UHorizontalBoxSlot* LabelSlot = ContentRow->AddChildToHorizontalBox(TabLabel))
			{
				LabelSlot->SetVerticalAlignment(VAlign_Center);
			}

			TabBtn->SetContent(ContentRow);
			if (UButtonSlot* BtnSlot = Cast<UButtonSlot>(ContentRow->Slot))
			{
				BtnSlot->SetHorizontalAlignment(HAlign_Center);
				BtnSlot->SetVerticalAlignment(VAlign_Center);
				BtnSlot->SetPadding(FMargin(8.0f, 4.0f));
			}

			AddToCanvas(
				TargetCanvas,
				TabBtn,
				PanelOrigin + FVector2D(528.0f + Index * 200.0f, 30.0f),
				FVector2D(184.0f, 44.0f),
				4);
			CreatedTabs[Index] = TabBtn;
		}

		OutAttributesBtn = CreatedTabs[0];
		OutInventoryBtn = CreatedTabs[1];
		OutQuestBtn = CreatedTabs[2];

		OutCloseBtn = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass(), CloseButtonName);
		OutCloseBtn->bIsVariable = true;
		OutCloseBtn->SetStyle(EscapeUIv2::MakeCloseButtonStyle());
		OutCloseBtn->SetToolTipText(FText::FromString(TEXT("关闭 (Esc)")));
		AddToCanvas(TargetCanvas, OutCloseBtn, PanelOrigin + FVector2D(1558.0f, 31.0f), FVector2D(42.0f, 42.0f), 5);

		// 顶部页眉全宽氧化古铜细分隔轨，明确区隔页眉与主体三栏/双栏内容区
		UBorder* HeaderRule = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("Border_HeaderRule"));
		HeaderRule->SetBrush(FSlateColorBrush(EscapeUIv2::BorderStandard(0.45f)));
		HeaderRule->SetVisibility(ESlateVisibility::HitTestInvisible);
		AddToCanvas(TargetCanvas, HeaderRule, PanelOrigin + FVector2D(44.0f, 92.0f), FVector2D(1552.0f, 1.0f), 2);

		return true;
	}

	bool CompileAndVerifyWidgetBlueprint(
		UWidgetBlueprint* Blueprint,
		const FString& DisplayName,
		FString& OutError,
		UClass* ExpectedParentClass)
	{
		if (!Blueprint)
		{
			OutError = FString::Printf(TEXT("Widget Blueprint is null before compile: %s"), *DisplayName);
			return false;
		}

		FKismetEditorUtilities::CompileBlueprint(Blueprint);
		if (!Blueprint->GeneratedClass || Blueprint->Status == BS_Error)
		{
			OutError = FString::Printf(TEXT("Widget Blueprint failed to compile: %s"), *DisplayName);
			return false;
		}

		if (ExpectedParentClass && !Blueprint->GeneratedClass->IsChildOf(ExpectedParentClass))
		{
			OutError = FString::Printf(
				TEXT("%s generated class does not inherit the expected native parent %s."),
				*DisplayName,
				*GetNameSafe(ExpectedParentClass));
			return false;
		}

		return true;
	}

	UCanvasPanelSlot* AddToCanvas(
		UCanvasPanel* Canvas,
		UWidget* Widget,
		const FVector2D& Position,
		const FVector2D& Size,
		const int32 ZOrder)
	{
		UCanvasPanelSlot* Slot = Canvas->AddChildToCanvas(Widget);
		Slot->SetAnchors(FAnchors(0.0f));
		Slot->SetAlignment(FVector2D::ZeroVector);
		Slot->SetPosition(Position);
		Slot->SetSize(Size);
		Slot->SetZOrder(ZOrder);
		return Slot;
	}

	UCanvasPanelSlot* AddFillToCanvas(
		UCanvasPanel* Canvas,
		UWidget* Widget,
		const int32 ZOrder)
	{
		UCanvasPanelSlot* Slot = Canvas->AddChildToCanvas(Widget);
		Slot->SetAnchors(FAnchors(0.0f, 0.0f, 1.0f, 1.0f));
		Slot->SetAlignment(FVector2D::ZeroVector);
		Slot->SetOffsets(FMargin(0.0f));
		Slot->SetZOrder(ZOrder);
		return Slot;
	}

	void FillOverlaySlot(UOverlaySlot* Slot, const FMargin& Padding)
	{
		if (!Slot)
		{
			return;
		}

		Slot->SetHorizontalAlignment(HAlign_Fill);
		Slot->SetVerticalAlignment(VAlign_Fill);
		Slot->SetPadding(Padding);
	}

	FClassProperty* FindRequiredClassProperty(
		UClass* NativeOwnerClass,
		const TCHAR* PropertyName,
		FString& OutError)
	{
		FClassProperty* ClassProperty = NativeOwnerClass
			? FindFProperty<FClassProperty>(NativeOwnerClass, PropertyName)
			: nullptr;
		if (!ClassProperty)
		{
			OutError = FString::Printf(
				TEXT("%s.%s property was not found."),
				*GetNameSafe(NativeOwnerClass),
				PropertyName);
		}
		return ClassProperty;
	}

	bool SetWidgetClassProperty(
		UWidgetBlueprint* TargetBlueprint,
		FClassProperty* ClassProperty,
		UClass* ConfiguredClass,
		const TCHAR* PropertyName,
		FString& OutError)
	{
		if (!TargetBlueprint || !TargetBlueprint->GeneratedClass || !ConfiguredClass)
		{
			OutError = FString::Printf(
				TEXT("Cannot configure %s because a generated class is missing."),
				PropertyName);
			return false;
		}

		if (!ClassProperty)
		{
			OutError = FString::Printf(
				TEXT("Validated %s property is missing during widget configuration."),
				PropertyName);
			return false;
		}

		UObject* DefaultObject = TargetBlueprint->GeneratedClass->GetDefaultObject();
		if (!DefaultObject)
		{
			OutError = FString::Printf(
				TEXT("Generated default object is missing for %s."),
				*GetNameSafe(TargetBlueprint));
			return false;
		}

		DefaultObject->Modify();
		ClassProperty->SetObjectPropertyValue_InContainer(DefaultObject, ConfiguredClass);
		TargetBlueprint->MarkPackageDirty();
		return true;
	}

	bool ConfigureWidgetClassProperty(
		UWidgetBlueprint* TargetBlueprint,
		UClass* NativeOwnerClass,
		const TCHAR* PropertyName,
		UClass* ConfiguredClass,
		FString& OutError)
	{
		FClassProperty* ClassProperty = FindRequiredClassProperty(NativeOwnerClass, PropertyName, OutError);
		if (!ClassProperty)
		{
			return false;
		}

		return SetWidgetClassProperty(TargetBlueprint, ClassProperty, ConfiguredClass, PropertyName, OutError);
	}

	bool SaveAssetPackages(
		const TArray<UObject*>& Assets,
		const FString& AssetDirectory,
		const TCHAR* ContextLabel,
		FString& OutError)
	{
		TArray<UPackage*> PackagesToSave;
		PackagesToSave.Reserve(Assets.Num());
		for (UObject* Asset : Assets)
		{
			if (Asset)
			{
				if (UPackage* Package = Asset->GetOutermost())
				{
					PackagesToSave.AddUnique(Package);
				}
			}
		}

		if (PackagesToSave.IsEmpty())
		{
			return true;
		}

		if (!UEditorLoadingAndSavingUtils::SavePackages(PackagesToSave, false))
		{
			OutError = FString::Printf(
				TEXT("Could not save %s Widget Blueprints under: %s"),
				ContextLabel ? ContextLabel : TEXT("UI"),
				*AssetDirectory);
			return false;
		}

		return true;
	}

	bool SaveAssetPackage(
		UObject* Asset,
		const FString& AssetDirectory,
		const TCHAR* ContextLabel,
		FString& OutError)
	{
		return SaveAssetPackages({ Asset }, AssetDirectory, ContextLabel, OutError);
	}
}
