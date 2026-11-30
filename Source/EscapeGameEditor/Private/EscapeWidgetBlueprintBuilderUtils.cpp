#include "EscapeWidgetBlueprintBuilderUtils.h"

#include "AssetToolsModule.h"
#include "Blueprint/WidgetTree.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/OverlaySlot.h"
#include "Components/Widget.h"
#include "Engine/Texture2D.h"
#include "FileHelpers.h"
#include "IAssetTools.h"
#include "Kismet2/BlueprintEditorUtils.h"
#include "Kismet2/KismetEditorUtilities.h"
#include "Misc/PackageName.h"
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
			int32 SizeX = Texture->GetSizeX();
			int32 SizeY = Texture->GetSizeY();
			if (SizeX <= 0 || SizeY <= 0)
			{
				const FIntPoint ImportedSize = Texture->GetImportedSize();
				SizeX = ImportedSize.X;
				SizeY = ImportedSize.Y;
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
