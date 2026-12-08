// Fill out your copyright notice in the Description page of Project Settings.

#include "Combat/WeaponDefinition.h"

#include "Engine/Texture2D.h"

UWeaponDefinition::UWeaponDefinition()
{
	bConsumeOnUse = false;
	bStackable = false;
	MaxStackCount = 1;
}

FText UWeaponDefinition::ResolveDisplayName(const FItemData* FallbackItemData) const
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

UTexture2D* UWeaponDefinition::ResolveIcon(const FItemData* FallbackItemData) const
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

FText UWeaponDefinition::BuildTooltipText(const FItemData* FallbackItemData, bool bIncludeUnequipHint) const
{
	TArray<FString> Sections;
	const FString NameStr = ResolveDisplayName(FallbackItemData).ToString();
	const FString RarityStr = EscapeEquipmentHelpers::GetRarityDisplayName(Rarity).ToString();
	Sections.Add(FString::Printf(TEXT("%s（%s · 主武器）"), *NameStr, *RarityStr));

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
