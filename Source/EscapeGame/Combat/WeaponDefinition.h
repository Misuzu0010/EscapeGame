// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Inventory/ItemDefinition.h"
#include"GameplayTagContainer.h"
#include "WeaponDefinition.generated.h"

class UStaticMesh;

/**
 * 
 */
UCLASS(BlueprintType)
class ESCAPEGAME_API UWeaponDefinition : public UItemDefinition
{
	GENERATED_BODY()

public:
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
