#pragma once

#include "CoreMinimal.h"
#include "GameplayTagContainer.h"
#include "Equipment/EscapeEquipmentTypes.h"
#include "Inventory/ItemDefinition.h"
#include "EquipmentDefinition.generated.h"

class UGameplayEffect;
class UTexture2D;

/**
 * 防具与饰品（头/胸/手/腿/靴/副手/护符/腰带圣物/左戒/右戒）的统一数据资产基类。
 * 继承自 UItemDefinition，作为背包物品与装备栏共用的单一配置真源。
 */
UCLASS(BlueprintType)
class ESCAPEGAME_API UEquipmentDefinition : public UItemDefinition
{
	GENERATED_BODY()

public:
	UEquipmentDefinition();

	/** 默认对应的目标装备槽位（不得配置为 None 或 MainWeapon；主武器仍由 UWeaponDefinition 负责）。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Equipment|Slot", meta = (DisplayName = "目标装备槽位"))
	EEquipmentSlot EquipmentSlot = EEquipmentSlot::Helmet;

	/** 当目标槽位为左戒或右戒时，是否允许在左/右戒指槽之间自由穿戴（优先自动填入空戒指槽）。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Equipment|Slot", meta = (DisplayName = "允许双戒槽通用"))
	bool bAllowEitherRingSlot = true;

	/** 装备稀有度，决定属性面板边框高亮风格与提示文案。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Equipment|Presentation", meta = (DisplayName = "装备稀有度"))
	EEquipmentRarity Rarity = EEquipmentRarity::Common;

	/** 装备显示名称；留空时回退至背包 FItemData 名称或资产名。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Equipment|Presentation", meta = (DisplayName = "装备显示名称"))
	FText DisplayName;

	/** 装备背景或特性说明；留空时回退至背包 FItemData 说明。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Equipment|Presentation", meta = (MultiLine = "true", DisplayName = "装备说明"))
	FText Description;

	/** 装备图标纹理；留空时回退至背包 FItemData 图标。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Equipment|Presentation", meta = (DisplayName = "装备图标"))
	TObjectPtr<UTexture2D> Icon = nullptr;

	/** 穿戴期间通过常驻 GAS GameplayEffect 生效的基础战斗属性加成。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Equipment|Stats", meta = (DisplayName = "常驻属性加成"))
	FEquipmentStatBonus StatBonus;

	/** 穿戴期间授予 ASC 的可选状态/套装标签，卸下时自动对称回收。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Equipment|GAS", meta = (DisplayName = "附带状态标签"))
	FGameplayTagContainer GrantedTags;

	/** 穿戴期间额外施加的常驻被动 GameplayEffect（例如特殊抗性或套装效果），卸下时自动移除。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Equipment|GAS", meta = (DisplayName = "附加被动效果"))
	TArray<TSubclassOf<UGameplayEffect>> AdditionalGrantedEffects;

	/** 校验该装备能否穿戴到指定目标槽位。 */
	UFUNCTION(BlueprintPure, Category = "Equipment")
	bool CanEquipIntoSlot(EEquipmentSlot TargetSlot) const;

	/** 解析面向 UI 展示的装备名称。 */
	FText ResolveDisplayName(const FItemData* FallbackItemData = nullptr) const;

	/** 解析面向 UI 展示的装备图标。 */
	UTexture2D* ResolveIcon(const FItemData* FallbackItemData = nullptr) const;

	/** 组装包含名称、稀有度、槽位、属性加成与操作提示的悬浮说明文本。 */
	FText BuildTooltipText(const FItemData* FallbackItemData = nullptr, bool bIncludeUnequipHint = false) const;

	virtual bool CanUse_Implementation(AActor* TargetActor) const override;
	virtual bool OnUse_Implementation(AActor* TargetActor) override;
};
