#include "UI/CharacterAttributesMenuWidget.h"

#include "Character/EscapeGameCharacter.h"
#include "Character/EscapeGamePlayerController.h"
#include "Combat/GAS/EscapeAttributeSet.h"
#include "Combat/WeaponDefinition.h"
#include "Components/Image.h"
#include "Engine/LocalPlayer.h"
#include "EnhancedInputSubsystems.h"
#include "InputCoreTypes.h"
#include "UI/CharacterEquipmentSlotWidget.h"

void UCharacterAttributesMenuWidget::NativeConstruct()
{
	Super::NativeConstruct();
	SetIsFocusable(true);

	if (Button_Close)
	{
		Button_Close->OnClicked.AddUniqueDynamic(this, &UCharacterAttributesMenuWidget::HandleCloseClicked);
	}
	RefreshEquipmentAndPortrait();
}

void UCharacterAttributesMenuWidget::NativeDestruct()
{
	if (Button_Close)
	{
		Button_Close->OnClicked.RemoveDynamic(this, &UCharacterAttributesMenuWidget::HandleCloseClicked);
	}
	UnbindAttributeChanges();
	Super::NativeDestruct();
}

void UCharacterAttributesMenuWidget::InitializeForCharacter(AEscapeGameCharacter* InCharacter)
{
	BoundCharacter = InCharacter;
	InitializeAttributes(InCharacter ? InCharacter->GetAbilityAttributeSet() : nullptr);
	RefreshEquipmentAndPortrait();
}

int32 UCharacterAttributesMenuWidget::ComputeCombatPower(const UEscapeAttributeSet* Attributes)
{
	if (!Attributes)
	{
		return 0;
	}

	const float Attack = FMath::Max(0.0f, Attributes->GetAttackPower());
	const float CritChance = FMath::Clamp(Attributes->GetCriticalChance(), 0.0f, 100.0f) / 100.0f;
	const float CritBonusMultiplier = FMath::Max(0.0f, Attributes->GetCriticalDamage() - 100.0f) / 100.0f;
	const float EffectiveAttack = Attack * (1.0f + CritChance * CritBonusMultiplier);
	const float MaxHealth = FMath::Max(0.0f, Attributes->GetMaxHealth());
	const float Defense = FMath::Max(0.0f, Attributes->GetDefense());
	const float MaxStamina = FMath::Max(0.0f, Attributes->GetMaxStamina());
	const float MaxPosture = FMath::Max(0.0f, Attributes->GetMaxPosture());

	const float RawScore = EffectiveAttack * 10.0f + MaxHealth * 1.5f + Defense * 8.0f + MaxStamina * 0.5f + MaxPosture * 0.5f;
	return FMath::Max(0, FMath::RoundToInt(RawScore));
}

void UCharacterAttributesMenuWidget::InitializeAttributes(UEscapeAttributeSet* InAttributeSet)
{
	UnbindAttributeChanges();
	AttributeSet = InAttributeSet;
	UAbilitySystemComponent* AbilitySystem = InAttributeSet
		? InAttributeSet->GetOwningAbilitySystemComponent()
		: nullptr;
	BoundAbilitySystem = AbilitySystem;

	if (AbilitySystem)
	{
		const FGameplayAttribute Attributes[] = {
			UEscapeAttributeSet::GetHealthAttribute(),
			UEscapeAttributeSet::GetMaxHealthAttribute(),
			UEscapeAttributeSet::GetMaxStaminaAttribute(),
			UEscapeAttributeSet::GetMaxPostureAttribute(),
			UEscapeAttributeSet::GetAttackPowerAttribute(),
			UEscapeAttributeSet::GetDefenseAttribute(),
			UEscapeAttributeSet::GetCriticalChanceAttribute(),
			UEscapeAttributeSet::GetCriticalDamageAttribute()};

		AttributeChangeHandles.Reserve(UE_ARRAY_COUNT(Attributes));
		for (const FGameplayAttribute& Attribute : Attributes)
		{
			FDelegateHandle Handle = AbilitySystem
				->GetGameplayAttributeValueChangeDelegate(Attribute)
				.AddUObject(this, &UCharacterAttributesMenuWidget::HandleAttributeChanged);
			AttributeChangeHandles.Emplace(Attribute, Handle);
		}
	}

	RefreshAttributeTexts();
}

void UCharacterAttributesMenuWidget::HandleCloseClicked()
{
	OnCloseRequested.Broadcast();
}

void UCharacterAttributesMenuWidget::HandleAttributeChanged(const FOnAttributeChangeData& ChangeData)
{
	RefreshAttributeTexts();
}

void UCharacterAttributesMenuWidget::RefreshAttributeTexts()
{
	const UEscapeAttributeSet* Attributes = AttributeSet.Get();
	if (!Attributes)
	{
		if (AttackPowerNum) AttackPowerNum->SetText(FText::FromString(TEXT("—")));
		if (LifeNum) LifeNum->SetText(FText::FromString(TEXT("—")));
		if (AttackNum) AttackNum->SetText(FText::FromString(TEXT("—")));
		if (DefenseNum) DefenseNum->SetText(FText::FromString(TEXT("—")));
		if (CirtNum) CirtNum->SetText(FText::FromString(TEXT("—")));
		if (CritDamageNum) CritDamageNum->SetText(FText::FromString(TEXT("—")));
		return;
	}

	if (AttackPowerNum)
	{
		AttackPowerNum->SetText(FText::AsNumber(ComputeCombatPower(Attributes)));
	}
	if (AttackNum)
	{
		AttackNum->SetText(FText::AsNumber(FMath::RoundToInt(Attributes->GetAttackPower())));
	}
	if (LifeNum)
	{
		LifeNum->SetText(FText::Format(
			FText::FromString(TEXT("{0} / {1}")),
			FText::AsNumber(FMath::RoundToInt(Attributes->GetHealth())),
			FText::AsNumber(FMath::RoundToInt(Attributes->GetMaxHealth()))));
	}
	if (DefenseNum) DefenseNum->SetText(FText::AsNumber(FMath::RoundToInt(Attributes->GetDefense())));
	if (CirtNum)
	{
		CirtNum->SetText(FText::Format(
			FText::FromString(TEXT("{0}%")),
			FText::AsNumber(FMath::RoundToInt(Attributes->GetCriticalChance()))));
	}
	if (CritDamageNum)
	{
		CritDamageNum->SetText(FText::Format(
			FText::FromString(TEXT("{0}%")),
			FText::AsNumber(FMath::RoundToInt(Attributes->GetCriticalDamage()))));
	}
}

void UCharacterAttributesMenuWidget::RefreshEquipmentAndPortrait()
{
	// 空白立绘资源时自动折叠，防止在装备区中央渲染默认 32x32 白色占位方块。
	if (Image_CharacterPortrait)
	{
		const bool bHasPortraitResource = Image_CharacterPortrait->GetBrush().GetResourceObject() != nullptr;
		Image_CharacterPortrait->SetVisibility(bHasPortraitResource
			? ESlateVisibility::HitTestInvisible
			: ESlateVisibility::Collapsed);
	}

	if (Slot_MainWeapon)
	{
		const AEscapeGameCharacter* Character = BoundCharacter.Get();
		const UWeaponDefinition* EquippedWeapon = Character ? Character->GetEquippedWeaponDef() : nullptr;
		if (IsValid(EquippedWeapon))
		{
			const FText WeaponTooltip = FText::Format(
				FText::FromString(TEXT("主武器（已装备）：{0}")),
				FText::FromString(EquippedWeapon->GetName()));
			Slot_MainWeapon->SetEquippedVisual(nullptr, WeaponTooltip, true, false);
		}
		else
		{
			Slot_MainWeapon->SetEquippedVisual(nullptr, FText::FromString(TEXT("主武器：未装备")), false, false);
		}
	}

	// 其余 10 个防具/饰品槽位当前尚未接入装备后端，统一标示为清晰的未开放占位态并提供悬浮说明。
	const TPair<FName, const TCHAR*> PlaceholderSlots[] = {
		{TEXT("Slot_Helmet"), TEXT("头部防具（暂未开放）")},
		{TEXT("Slot_Chest"), TEXT("胸甲（暂未开放）")},
		{TEXT("Slot_Gloves"), TEXT("护手（暂未开放）")},
		{TEXT("Slot_Legs"), TEXT("腿甲（暂未开放）")},
		{TEXT("Slot_Offhand"), TEXT("副手（暂未开放）")},
		{TEXT("Slot_Amulet"), TEXT("护符（暂未开放）")},
		{TEXT("Slot_RelicBelt"), TEXT("腰带圣物（暂未开放）")},
		{TEXT("Slot_Boots"), TEXT("战靴（暂未开放）")},
		{TEXT("Slot_RingLeft"), TEXT("左戒（暂未开放）")},
		{TEXT("Slot_RingRight"), TEXT("右戒（暂未开放）")}
	};
	for (const auto& Entry : PlaceholderSlots)
	{
		if (UCharacterEquipmentSlotWidget* SlotWidget = Cast<UCharacterEquipmentSlotWidget>(GetWidgetFromName(Entry.Key)))
		{
			SlotWidget->SetEquippedVisual(nullptr, FText::FromString(Entry.Value), false, true);
		}
	}
}

FReply UCharacterAttributesMenuWidget::NativeOnPreviewKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent)
{
	const FKey PressedKey = InKeyEvent.GetKey();
	if (PressedKey == EKeys::Escape)
	{
		HandleCloseClicked();
		return FReply::Handled();
	}

	AEscapeGamePlayerController* Controller = Cast<AEscapeGamePlayerController>(GetOwningPlayer());
	const AEscapeGameCharacter* Character = Controller ? Cast<AEscapeGameCharacter>(Controller->GetPawn()) : nullptr;
	const UEnhancedInputLocalPlayerSubsystem* Input = Controller && Controller->GetLocalPlayer()
		? Controller->GetLocalPlayer()->GetSubsystem<UEnhancedInputLocalPlayerSubsystem>()
		: nullptr;
	if (Input && Character)
	{
		if (Character->GetAttributesInputAction()
			&& Input->QueryKeysMappedToAction(Character->GetAttributesInputAction()).Contains(PressedKey))
		{
			HandleCloseClicked();
			return FReply::Handled();
		}
		if (Character->GetInventoryInputAction()
			&& Input->QueryKeysMappedToAction(Character->GetInventoryInputAction()).Contains(PressedKey))
		{
			Controller->ToggleInventoryUI();
			return FReply::Handled();
		}
		if (Character->GetQuestInputAction()
			&& Input->QueryKeysMappedToAction(Character->GetQuestInputAction()).Contains(PressedKey))
		{
			Controller->ToggleQuestJournalUI();
			return FReply::Handled();
		}
	}

	return Super::NativeOnPreviewKeyDown(InGeometry, InKeyEvent);
}

FReply UCharacterAttributesMenuWidget::NativeOnKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent)
{
	return FReply::Handled();
}

FReply UCharacterAttributesMenuWidget::NativeOnMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent)
{
	SetKeyboardFocus();
	return FReply::Handled();
}

FReply UCharacterAttributesMenuWidget::NativeOnMouseButtonUp(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent)
{
	return FReply::Handled();
}

void UCharacterAttributesMenuWidget::UnbindAttributeChanges()
{
	if (UAbilitySystemComponent* AbilitySystem = BoundAbilitySystem.Get())
	{
		for (const TPair<FGameplayAttribute, FDelegateHandle>& Binding : AttributeChangeHandles)
		{
			AbilitySystem->GetGameplayAttributeValueChangeDelegate(Binding.Key).Remove(Binding.Value);
		}
	}
	AttributeChangeHandles.Reset();
	BoundAbilitySystem.Reset();
	AttributeSet.Reset();
}
