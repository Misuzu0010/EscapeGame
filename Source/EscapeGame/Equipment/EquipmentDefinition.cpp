#include "Equipment/EquipmentDefinition.h"

#include "Equipment/EquipmentComponent.h"
#include "GameFramework/Actor.h"
#include "GameplayEffect.h"

UEquipmentDefinition::UEquipmentDefinition()
{
	// 装备类物品穿戴后进入装备栏而非消耗，且单件不可堆叠。
	bConsumeOnUse = false;
	bStackable = false;
	MaxStackCount = 1;
}

bool UEquipmentDefinition::CanEquipIntoSlot(EEquipmentSlot TargetSlot) const
{
	if (TargetSlot == EEquipmentSlot::None || EquipmentSlot == EEquipmentSlot::None || TargetSlot == EEquipmentSlot::MainWeapon)
	{
		return false;
	}

	if (TargetSlot == EquipmentSlot)
	{
		return true;
	}

	return bAllowEitherRingSlot
		&& EscapeEquipmentHelpers::IsRingSlot(EquipmentSlot)
		&& EscapeEquipmentHelpers::IsRingSlot(TargetSlot);
}

FText UEquipmentDefinition::ResolveDisplayName(const FItemData* FallbackItemData) const
{
	if (!DisplayName.IsEmpty())
	{
		return DisplayName;
	}
	if (FallbackItemData && !FallbackItemData->ItemText.Name.IsEmpty())
	{
		return FallbackItemData->ItemText.Name;
	}
	return FText::FromString(GetName());
}

UTexture2D* UEquipmentDefinition::ResolveIcon(const FItemData* FallbackItemData) const
{
	if (IsValid(Icon))
	{
		return Icon;
	}
	if (FallbackItemData && IsValid(FallbackItemData->Icon))
	{
		return FallbackItemData->Icon;
	}
	return nullptr;
}

FText UEquipmentDefinition::BuildTooltipText(const FItemData* FallbackItemData, bool bIncludeUnequipHint) const
{
	TArray<FString> Sections;
	const FString NameStr = ResolveDisplayName(FallbackItemData).ToString();
	const FString RarityStr = EscapeEquipmentHelpers::GetRarityDisplayName(Rarity).ToString();
	const FString SlotStr = EscapeEquipmentHelpers::GetSlotDisplayName(EquipmentSlot).ToString();
	Sections.Add(FString::Printf(TEXT("%s（%s · %s）"), *NameStr, *RarityStr, *SlotStr));

	const FString BonusSummary = StatBonus.BuildSummaryString();
	if (!BonusSummary.IsEmpty())
	{
		Sections.Add(BonusSummary);
	}

	const FText EffectiveDesc = !Description.IsEmpty()
		? Description
		: (FallbackItemData ? FallbackItemData->ItemText.Description : FText::GetEmpty());
	if (!EffectiveDesc.IsEmpty())
	{
		Sections.Add(EffectiveDesc.ToString());
	}

	if (bIncludeUnequipHint)
	{
		Sections.Add(TEXT("点击或右键卸下并放回背包"));
	}

	return FText::FromString(FString::Join(Sections, TEXT("\n\n")));
}

bool UEquipmentDefinition::CanUse_Implementation(AActor* TargetActor) const
{
	if (!TargetActor || EquipmentSlot == EEquipmentSlot::None || EquipmentSlot == EEquipmentSlot::MainWeapon)
	{
		return false;
	}

	const UEquipmentComponent* EquipmentComp = TargetActor->FindComponentByClass<UEquipmentComponent>();
	return EquipmentComp && EquipmentComp->CanModifyEquipment();
}

bool UEquipmentDefinition::OnUse_Implementation(AActor* TargetActor)
{
	if (!TargetActor)
	{
		return false;
	}

	UEquipmentComponent* EquipmentComp = TargetActor->FindComponentByClass<UEquipmentComponent>();
	if (!EquipmentComp)
	{
		return false;
	}

	FItemData DirectData;
	DirectData.ID = GetFName();
	DirectData.ItemType = (EquipmentSlot == EEquipmentSlot::Amulet
		|| EquipmentSlot == EEquipmentSlot::RelicBelt
		|| EscapeEquipmentHelpers::IsRingSlot(EquipmentSlot))
		? EItemType::Accessory
		: EItemType::Armor;
	DirectData.ItemText.Name = ResolveDisplayName();
	DirectData.ItemText.Description = Description;
	DirectData.Icon = Icon;
	DirectData.DefaultCount = 1;
	DirectData.ItemLogic = this;

	return EquipmentComp->EquipItemDirect(DirectData, EEquipmentSlot::None);
}
