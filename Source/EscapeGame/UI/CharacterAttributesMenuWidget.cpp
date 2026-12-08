#include "UI/CharacterAttributesMenuWidget.h"

#include "Character/EscapeGameCharacter.h"
#include "Character/EscapeGamePlayerController.h"
#include "Combat/GAS/EscapeAttributeSet.h"
#include "Combat/WeaponDefinition.h"
#include "Components/Image.h"
#include "Engine/LocalPlayer.h"
#include "EnhancedInputSubsystems.h"
#include "Equipment/EquipmentComponent.h"
#include "Equipment/EquipmentDefinition.h"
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
	if (Button_NavInventory)
	{
		Button_NavInventory->OnClicked.AddUniqueDynamic(this, &UCharacterAttributesMenuWidget::HandleNavInventoryClicked);
	}
	if (Button_NavQuest)
	{
		Button_NavQuest->OnClicked.AddUniqueDynamic(this, &UCharacterAttributesMenuWidget::HandleNavQuestClicked);
	}
	BindAllEquipmentSlotWidgets();
	RefreshEquipmentAndPortrait();
}

void UCharacterAttributesMenuWidget::NativeDestruct()
{
	if (Button_Close)
	{
		Button_Close->OnClicked.RemoveDynamic(this, &UCharacterAttributesMenuWidget::HandleCloseClicked);
	}
	if (Button_NavInventory)
	{
		Button_NavInventory->OnClicked.RemoveDynamic(this, &UCharacterAttributesMenuWidget::HandleNavInventoryClicked);
	}
	if (Button_NavQuest)
	{
		Button_NavQuest->OnClicked.RemoveDynamic(this, &UCharacterAttributesMenuWidget::HandleNavQuestClicked);
	}
	UnbindAllEquipmentSlotWidgets();
	UnbindEquipmentChanges();
	UnbindAttributeChanges();
	Super::NativeDestruct();
}

void UCharacterAttributesMenuWidget::InitializeForCharacter(AEscapeGameCharacter* InCharacter)
{
	UnbindEquipmentChanges();
	BoundCharacter = InCharacter;

	if (InCharacter)
	{
		if (UEquipmentComponent* EquipmentComp = InCharacter->GetEquipmentComponent())
		{
			BoundEquipmentComponent = EquipmentComp;
			EquipmentComp->OnEquipmentChanged.AddUniqueDynamic(this, &UCharacterAttributesMenuWidget::HandleEquipmentChanged);
		}
	}

	InitializeAttributes(InCharacter ? InCharacter->GetAbilityAttributeSet() : nullptr);
	BindAllEquipmentSlotWidgets();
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

void UCharacterAttributesMenuWidget::HandleNavInventoryClicked()
{
	if (AEscapeGamePlayerController* Controller = Cast<AEscapeGamePlayerController>(GetOwningPlayer()))
	{
		Controller->ToggleInventoryUI();
	}
}

void UCharacterAttributesMenuWidget::HandleNavQuestClicked()
{
	if (AEscapeGamePlayerController* Controller = Cast<AEscapeGamePlayerController>(GetOwningPlayer()))
	{
		Controller->ToggleQuestJournalUI();
	}
}

void UCharacterAttributesMenuWidget::HandleEquipmentChanged(EEquipmentSlot ChangedSlot)
{
	RefreshEquipmentAndPortrait();
	RefreshAttributeTexts();
}

void UCharacterAttributesMenuWidget::HandleEquipmentSlotActivated(EEquipmentSlot ClickedSlot)
{
	UEquipmentComponent* EquipmentComp = BoundEquipmentComponent.Get();
	if (!EquipmentComp || !EquipmentComp->IsSlotOccupied(ClickedSlot))
	{
		return;
	}

	if (!EquipmentComp->UnequipSlotToInventory(ClickedSlot))
	{
		// 背包已满或战斗门禁拦截时在对应槽位提示具体原因，避免静默无反馈。
		if (TWeakObjectPtr<UCharacterEquipmentSlotWidget>* WidgetPtr = SlotWidgetMap.Find(ClickedSlot))
		{
			if (UCharacterEquipmentSlotWidget* SlotWidget = WidgetPtr->Get())
			{
				const FText Reason = !EquipmentComp->CanModifyEquipment()
					? FText::FromString(TEXT("当前战斗或受控状态无法卸下装备"))
					: FText::FromString(TEXT("背包已满，无法卸下该装备"));
				SlotWidget->SetToolTipText(Reason);
			}
		}
	}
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

void UCharacterAttributesMenuWidget::BindAllEquipmentSlotWidgets()
{
	for (EEquipmentSlot SlotType : EscapeEquipmentHelpers::GetAllEquipableSlots())
	{
		UCharacterEquipmentSlotWidget* SlotWidget = nullptr;
		if (SlotType == EEquipmentSlot::MainWeapon && Slot_MainWeapon)
		{
			SlotWidget = Slot_MainWeapon;
		}
		else
		{
			const FName WidgetName = EscapeEquipmentHelpers::GetSlotWidgetName(SlotType);
			if (!WidgetName.IsNone())
			{
				SlotWidget = Cast<UCharacterEquipmentSlotWidget>(GetWidgetFromName(WidgetName));
			}
		}

		if (SlotWidget)
		{
			SlotWidget->BindEquipmentSlot(SlotType);
			SlotWidget->OnSlotClicked.AddUniqueDynamic(this, &UCharacterAttributesMenuWidget::HandleEquipmentSlotActivated);
			SlotWidget->OnSlotRightClicked.AddUniqueDynamic(this, &UCharacterAttributesMenuWidget::HandleEquipmentSlotActivated);
			SlotWidgetMap.Add(SlotType, SlotWidget);
		}
	}
}

void UCharacterAttributesMenuWidget::UnbindAllEquipmentSlotWidgets()
{
	for (const TPair<EEquipmentSlot, TWeakObjectPtr<UCharacterEquipmentSlotWidget>>& Pair : SlotWidgetMap)
	{
		if (UCharacterEquipmentSlotWidget* SlotWidget = Pair.Value.Get())
		{
			SlotWidget->OnSlotClicked.RemoveDynamic(this, &UCharacterAttributesMenuWidget::HandleEquipmentSlotActivated);
			SlotWidget->OnSlotRightClicked.RemoveDynamic(this, &UCharacterAttributesMenuWidget::HandleEquipmentSlotActivated);
		}
	}
	SlotWidgetMap.Reset();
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

	const AEscapeGameCharacter* Character = BoundCharacter.Get();
	const UEquipmentComponent* EquipmentComp = BoundEquipmentComponent.Get();

	for (EEquipmentSlot SlotType : EscapeEquipmentHelpers::GetAllEquipableSlots())
	{
		UCharacterEquipmentSlotWidget* SlotWidget = nullptr;
		if (TWeakObjectPtr<UCharacterEquipmentSlotWidget>* CachedPtr = SlotWidgetMap.Find(SlotType))
		{
			SlotWidget = CachedPtr->Get();
		}
		if (!SlotWidget)
		{
			SlotWidget = (SlotType == EEquipmentSlot::MainWeapon && Slot_MainWeapon)
				? Slot_MainWeapon.Get()
				: Cast<UCharacterEquipmentSlotWidget>(GetWidgetFromName(EscapeEquipmentHelpers::GetSlotWidgetName(SlotType)));
		}
		if (!SlotWidget)
		{
			continue;
		}

		FEquippedItemEntry Entry;
		if (EquipmentComp && EquipmentComp->GetEquippedEntry(SlotType, Entry))
		{
			UTexture2D* ResolvedIcon = Entry.ItemData.Icon;
			FText Tooltip;
			FLinearColor RarityTint = FLinearColor::White;

			if (const UEquipmentDefinition* EquipDef = Cast<UEquipmentDefinition>(Entry.ItemData.ItemLogic))
			{
				ResolvedIcon = EquipDef->ResolveIcon(&Entry.ItemData);
				Tooltip = EquipDef->BuildTooltipText(&Entry.ItemData, true);
				RarityTint = EscapeEquipmentHelpers::GetRarityTintColor(EquipDef->Rarity);
			}
			else if (const UWeaponDefinition* WeaponDef = Cast<UWeaponDefinition>(Entry.ItemData.ItemLogic))
			{
				ResolvedIcon = WeaponDef->ResolveIcon(&Entry.ItemData);
				Tooltip = WeaponDef->BuildTooltipText(&Entry.ItemData, true);
				RarityTint = EscapeEquipmentHelpers::GetRarityTintColor(WeaponDef->Rarity);
			}
			else
			{
				Tooltip = FText::Format(
					FText::FromString(TEXT("{0}（已装备）：{1}\n\n点击或右键卸下并放回背包")),
					EscapeEquipmentHelpers::GetSlotDisplayName(SlotType),
					!Entry.ItemData.ItemText.Name.IsEmpty()
						? Entry.ItemData.ItemText.Name
						: FText::FromName(Entry.ItemData.ID));
			}

			SlotWidget->SetEquippedVisual(ResolvedIcon, Tooltip, false, false, RarityTint);
			continue;
		}

		// 兼容主武器未同步时的只读回退。
		if (SlotType == EEquipmentSlot::MainWeapon && Character)
		{
			if (const UWeaponDefinition* EquippedWeapon = Character->GetEquippedWeaponDef())
			{
				SlotWidget->SetEquippedVisual(
					EquippedWeapon->ResolveIcon(),
					EquippedWeapon->BuildTooltipText(nullptr, false),
					false,
					false,
					EscapeEquipmentHelpers::GetRarityTintColor(EquippedWeapon->Rarity));
				continue;
			}
		}

		const FText EmptyTooltip = FText::Format(
			FText::FromString(TEXT("{0}：未装备\n在背包中选择对应装备后点击「装备物品」穿戴")),
			EscapeEquipmentHelpers::GetSlotDisplayName(SlotType));
		SlotWidget->SetEquippedVisual(nullptr, EmptyTooltip, false, false, FLinearColor::White);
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

void UCharacterAttributesMenuWidget::UnbindEquipmentChanges()
{
	if (UEquipmentComponent* EquipmentComp = BoundEquipmentComponent.Get())
	{
		EquipmentComp->OnEquipmentChanged.RemoveDynamic(this, &UCharacterAttributesMenuWidget::HandleEquipmentChanged);
	}
	BoundEquipmentComponent.Reset();
}
