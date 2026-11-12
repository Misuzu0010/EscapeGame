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
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|Mesh")
	TObjectPtr<UStaticMesh> WeaponMesh = nullptr;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|Attach")
	FName AttachSocketName = TEXT("WeaponSocket");

	/** 可选剑鞘网格；未配置时该武器不显示剑鞘。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|Mesh", meta = (DisplayName = "剑鞘网格"))
	TObjectPtr<UStaticMesh> SheathMesh = nullptr;

	/** 剑鞘挂载到角色骨骼网格的插槽，独立跟随剑鞘骨骼动画。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|Attach", meta = (DisplayName = "剑鞘挂载插槽"))
	FName SheathAttachSocketName = TEXT("SheathSocket");

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|Trace")
	FName TraceStartSocketName = TEXT("TraceStart");

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|Trace")
	FName TraceEndSocketName = TEXT("TraceEnd");

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|Trace")
	float TraceRadius = 12.f;

	/** 相邻轨迹采样点最大间距；默认不超过碰撞半径，供采样密度配置。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|Trace", meta = (ClampMin = "0.1", UIMin = "0.1"))
	float TraceMaxSampleSpacing = 12.f;

	/** 每帧近战 Sweep 建议预算；超出时完整采样并按窗口记录一次告警。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|Trace", meta = (ClampMin = "1", UIMin = "1"))
	int32 TraceSoftQueryBudget = 256;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|Damage")
	float BaseDamage = 20.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|Damage")
	FGameplayTag DamageTypeTag;
};
