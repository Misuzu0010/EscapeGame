#include "Equipment/EscapeEquipmentTypes.h"
#include "Inventory/ItemDefinition.h"

DEFINE_LOG_CATEGORY(LogEscapeEquipment);

namespace
{
	void AppendBonusLine(TArray<FString>& OutLines, const TCHAR* Label, float Value, bool bIsPercent)
	{
		if (FMath::IsNearlyZero(Value, KINDA_SMALL_NUMBER))
		{
			return;
		}

		const TCHAR* Sign = Value > 0.0f ? TEXT("+") : TEXT("");
		const int32 Rounded = FMath::RoundToInt(Value);
		const bool bNearlyInt = FMath::IsNearlyEqual(Value, static_cast<float>(Rounded), 0.05f);
		if (bNearlyInt)
		{
			OutLines.Add(FString::Printf(TEXT("%s %s%d%s"), Label, Sign, Rounded, bIsPercent ? TEXT("%") : TEXT("")));
		}
		else
		{
			OutLines.Add(FString::Printf(TEXT("%s %s%.1f%s"), Label, Sign, Value, bIsPercent ? TEXT("%") : TEXT("")));
		}
	}
}

bool FEquipmentStatBonus::HasAnyBonus() const
{
	return !FMath::IsNearlyZero(MaxHealthBonus)
		|| !FMath::IsNearlyZero(MaxStaminaBonus)
		|| !FMath::IsNearlyZero(MaxPostureBonus)
		|| !FMath::IsNearlyZero(AttackPowerBonus)
		|| !FMath::IsNearlyZero(DefenseBonus)
		|| !FMath::IsNearlyZero(CriticalChanceBonus)
		|| !FMath::IsNearlyZero(CriticalDamageBonus);
}

FString FEquipmentStatBonus::BuildSummaryString() const
{
	TArray<FString> Lines;
	Lines.Reserve(7);
	AppendBonusLine(Lines, TEXT("攻击力"), AttackPowerBonus, false);
	AppendBonusLine(Lines, TEXT("防御力"), DefenseBonus, false);
	AppendBonusLine(Lines, TEXT("最大生命"), MaxHealthBonus, false);
	AppendBonusLine(Lines, TEXT("最大耐力"), MaxStaminaBonus, false);
	AppendBonusLine(Lines, TEXT("最大架势"), MaxPostureBonus, false);
	AppendBonusLine(Lines, TEXT("暴击率"), CriticalChanceBonus, true);
	AppendBonusLine(Lines, TEXT("暴击伤害"), CriticalDamageBonus, true);
	return FString::Join(Lines, TEXT("\n"));
}

FEquipmentStatBonus FEquipmentStatBonus::operator+(const FEquipmentStatBonus& Other) const
{
	FEquipmentStatBonus Result = *this;
	Result += Other;
	return Result;
}

FEquipmentStatBonus& FEquipmentStatBonus::operator+=(const FEquipmentStatBonus& Other)
{
	MaxHealthBonus += Other.MaxHealthBonus;
	MaxStaminaBonus += Other.MaxStaminaBonus;
	MaxPostureBonus += Other.MaxPostureBonus;
	AttackPowerBonus += Other.AttackPowerBonus;
	DefenseBonus += Other.DefenseBonus;
	CriticalChanceBonus += Other.CriticalChanceBonus;
	CriticalDamageBonus += Other.CriticalDamageBonus;
	return *this;
}

bool FEquippedItemEntry::IsValidEntry() const
{
	return Slot != EEquipmentSlot::None && ItemData.IsValidItem() && IsValid(ItemData.ItemLogic);
}

namespace EscapeEquipmentHelpers
{
	FText GetSlotDisplayName(EEquipmentSlot Slot)
	{
		switch (Slot)
		{
		case EEquipmentSlot::MainWeapon: return FText::FromString(TEXT("主武器"));
		case EEquipmentSlot::Offhand:    return FText::FromString(TEXT("副手"));
		case EEquipmentSlot::Helmet:     return FText::FromString(TEXT("头部防具"));
		case EEquipmentSlot::Chest:      return FText::FromString(TEXT("胸甲"));
		case EEquipmentSlot::Gloves:     return FText::FromString(TEXT("护手"));
		case EEquipmentSlot::Legs:       return FText::FromString(TEXT("腿甲"));
		case EEquipmentSlot::Boots:      return FText::FromString(TEXT("战靴"));
		case EEquipmentSlot::Amulet:     return FText::FromString(TEXT("护符"));
		case EEquipmentSlot::RelicBelt:  return FText::FromString(TEXT("腰带圣物"));
		case EEquipmentSlot::RingLeft:   return FText::FromString(TEXT("左戒"));
		case EEquipmentSlot::RingRight:  return FText::FromString(TEXT("右戒"));
		default:                         return FText::FromString(TEXT("未指定槽位"));
		}
	}

	FName GetSlotWidgetName(EEquipmentSlot Slot)
	{
		switch (Slot)
		{
		case EEquipmentSlot::MainWeapon: return TEXT("Slot_MainWeapon");
		case EEquipmentSlot::Offhand:    return TEXT("Slot_Offhand");
		case EEquipmentSlot::Helmet:     return TEXT("Slot_Helmet");
		case EEquipmentSlot::Chest:      return TEXT("Slot_Chest");
		case EEquipmentSlot::Gloves:     return TEXT("Slot_Gloves");
		case EEquipmentSlot::Legs:       return TEXT("Slot_Legs");
		case EEquipmentSlot::Boots:      return TEXT("Slot_Boots");
		case EEquipmentSlot::Amulet:     return TEXT("Slot_Amulet");
		case EEquipmentSlot::RelicBelt:  return TEXT("Slot_RelicBelt");
		case EEquipmentSlot::RingLeft:   return TEXT("Slot_RingLeft");
		case EEquipmentSlot::RingRight:  return TEXT("Slot_RingRight");
		default:                         return NAME_None;
		}
	}

	FText GetRarityDisplayName(EEquipmentRarity Rarity)
	{
		switch (Rarity)
		{
		case EEquipmentRarity::Common:    return FText::FromString(TEXT("普通"));
		case EEquipmentRarity::Uncommon:  return FText::FromString(TEXT("优秀"));
		case EEquipmentRarity::Rare:      return FText::FromString(TEXT("精良"));
		case EEquipmentRarity::Epic:      return FText::FromString(TEXT("史诗"));
		case EEquipmentRarity::Legendary: return FText::FromString(TEXT("传说"));
		default:                          return FText::FromString(TEXT("普通"));
		}
	}

	FLinearColor GetRarityTintColor(EEquipmentRarity Rarity)
	{
		switch (Rarity)
		{
		case EEquipmentRarity::Common:    return FLinearColor::FromSRGBColor(FColor::FromHex(TEXT("6A675D")));
		case EEquipmentRarity::Uncommon:  return FLinearColor::FromSRGBColor(FColor::FromHex(TEXT("4E8862")));
		case EEquipmentRarity::Rare:      return FLinearColor::FromSRGBColor(FColor::FromHex(TEXT("4A7E9C")));
		case EEquipmentRarity::Epic:      return FLinearColor::FromSRGBColor(FColor::FromHex(TEXT("876891")));
		case EEquipmentRarity::Legendary: return FLinearColor::FromSRGBColor(FColor::FromHex(TEXT("B29659")));
		default:                          return FLinearColor::White;
		}
	}

	const TArray<EEquipmentSlot>& GetAllEquipableSlots()
	{
		static const TArray<EEquipmentSlot> AllSlots = {
			EEquipmentSlot::MainWeapon,
			EEquipmentSlot::Offhand,
			EEquipmentSlot::Helmet,
			EEquipmentSlot::Chest,
			EEquipmentSlot::Gloves,
			EEquipmentSlot::Legs,
			EEquipmentSlot::Boots,
			EEquipmentSlot::Amulet,
			EEquipmentSlot::RelicBelt,
			EEquipmentSlot::RingLeft,
			EEquipmentSlot::RingRight
		};
		return AllSlots;
	}

	bool IsRingSlot(EEquipmentSlot Slot)
	{
		return Slot == EEquipmentSlot::RingLeft || Slot == EEquipmentSlot::RingRight;
	}
}
