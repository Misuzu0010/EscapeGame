// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Equipment/EscapeEquipmentTypes.h"
#include "Inventory/ItemDefinition.h"
#include "GameplayTagContainer.h"
#include "WeaponDefinition.generated.h"

class UStaticMesh;
class UTexture2D;

/**
 * 武器数据定义资产；负责网格挂点、近战轨迹参数以及可选的主武器展示与常驻 GAS 属性加成。
 */
UCLASS(BlueprintType)
class ESCAPEGAME_API UWeaponDefinition : public UItemDefinition
{
	GENERATED_BODY()

public:
	UWeaponDefinition();

	/** 武器稀有度，供角色属性主武器槽边框与悬浮说明展示。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|Presentation", meta = (DisplayName = "武器稀有度"))
	EEquipmentRarity Rarity = EEquipmentRarity::Common;

	/** 武器显示名称；留空时回退至背包物品名称或资产名。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|Presentation", meta = (DisplayName = "武器显示名称"))
	FText DisplayName;

	/** 武器简介文本。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|Presentation", meta = (MultiLine = "true", DisplayName = "武器说明"))
	FText Description;

	/** 武器 2D 图标，供主武器装备槽和背包详情展示。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|Presentation", meta = (DisplayName = "武器图标"))
	TObjectPtr<UTexture2D> Icon = nullptr;

	/** 主武器穿戴期间通过常驻 GAS GameplayEffect 生效的属性加成（默认全零以兼容既有武器配置）。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|Stats", meta = (DisplayName = "常驻属性加成"))
	FEquipmentStatBonus StatBonus;

	/** 解析面向 UI 展示的武器名称。 */
	FText ResolveDisplayName(const FItemData* FallbackItemData = nullptr) const;

	/** 解析面向 UI 展示的武器图标。 */
	UTexture2D* ResolveIcon(const FItemData* FallbackItemData = nullptr) const;

	/** 组装主武器槽悬浮说明（含名称、稀有度与属性加成）。 */
	FText BuildTooltipText(const FItemData* FallbackItemData = nullptr, bool bIncludeUnequipHint = false) const;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|Mesh", meta = (DisplayName = "武器网格"))
	TObjectPtr<UStaticMesh> WeaponMesh = nullptr;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|Attach", meta = (DisplayName = "武器挂载插槽"))
	FName AttachSocketName = TEXT("WeaponSocket");

	/** 可选剑鞘网格；未配置时该武器不显示剑鞘。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|Mesh", meta = (DisplayName = "剑鞘网格"))
	TObjectPtr<UStaticMesh> SheathMesh = nullptr;

	/** 剑鞘挂载到角色骨骼网格的插槽，独立跟随剑鞘骨骼动画。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|Attach", meta = (DisplayName = "剑鞘挂载插槽"))
	FName SheathAttachSocketName = TEXT("SheathSocket");

	/** 探索脱战时武器本体收刀挂载的插槽（找不到该插槽时保持在手部武器插槽）。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|Attach", meta = (DisplayName = "脱战收刀武器插槽"))
	FName SheathedWeaponSocketName = TEXT("SheathSocket");

	/** 是否在探索脱战态自动将武器收到剑鞘插槽并在交战时拔刀。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|Attach", meta = (DisplayName = "脱战时武器收回剑鞘插槽"))
	bool bSheatheWeaponOutOfCombat = true;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|Trace", meta = (DisplayName = "检测起点插槽"))
	FName TraceStartSocketName = TEXT("TraceStart");

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|Trace", meta = (DisplayName = "检测终点插槽"))
	FName TraceEndSocketName = TEXT("TraceEnd");

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|Trace", meta = (DisplayName = "检测半径"))
	float TraceRadius = 12.f;

	/** 相邻轨迹采样点最大间距；默认不超过碰撞半径，供采样密度配置。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|Trace", meta = (ClampMin = "0.1", UIMin = "0.1", DisplayName = "轨迹采样最大间距"))
	float TraceMaxSampleSpacing = 12.f;

	/** 每帧近战 Sweep 建议预算；超出时完整采样并按窗口记录一次告警。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|Trace", meta = (ClampMin = "1", UIMin = "1", DisplayName = "每帧检测建议预算"))
	int32 TraceSoftQueryBudget = 256;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|Damage", meta = (DisplayName = "伤害类型标签"))
	FGameplayTag DamageTypeTag;
};
