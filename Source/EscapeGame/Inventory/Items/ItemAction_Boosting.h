// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Inventory/ItemDefinition.h"
#include "ItemAction_Boosting.generated.h"

class USprintComponent;
class UAnimMontage;

/**
 * 
 */
UCLASS()
class ESCAPEGAME_API UItemAction_Boosting : public UItemDefinition
{
	GENERATED_BODY()
public:
	/** Buff 动作的稳定类型身份；由该 DataAsset 的类类型区分不同 Buff。 */
	UFUNCTION(BlueprintCallable, Category = "Buff")
	bool StartBuffAction(AActor* TargetActor);

	/** 在 Buff Notify 帧提交本类型效果。 */
	bool ApplyBuff(AActor* TargetActor) const;

	/** 地面使用时播放的 Buff Montage。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Buff|Animation")
	TObjectPtr<UAnimMontage> GroundBuffMontage = nullptr;

	/** 空中使用时播放的 Buff Air Montage。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Buff|Animation")
	TObjectPtr<UAnimMontage> AirBuffMontage = nullptr;

	/** 该 Buff 对基础移动速度的倍率。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "SprintBuff")
	float SpeedMultiplier = 1.5f;

	/** 该 Buff 持续秒数；同类型重复应用时刷新该计时。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "SpringBuff")
	float Duration = 15.0f;

	/** 背包和日志显示的物品名称。 */
	UPROPERTY(EditAnyWhere, BlueprintReadWrite,Category ="SprintBuff")
	FItemText ItemName;

	// --- 重写函数 (Override) ---
	virtual bool OnUse_Implementation(AActor* TargetActor) override;


	
};
