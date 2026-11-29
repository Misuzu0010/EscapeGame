#pragma once

#include "CoreMinimal.h"
#include "GameplayTagContainer.h"
#include "Engine/HitResult.h"
#include "EscapeCombatType.generated.h"

UENUM(BlueprintType)
enum class ECombatHitSize : uint8
{
	Normal UMETA(DisplayName = "普通"),
	Large UMETA(DisplayName = "大型")
};

USTRUCT(BlueprintType)
struct ESCAPEGAME_API FCombatDamageContext
{
	GENERATED_BODY()

	/** 动作倍率；生命伤害只能由攻击者属性集参与计算，不能在上下文覆盖。 */
	UPROPERTY(BlueprintReadWrite, Category = "Combat|Damage", meta = (DisplayName = "伤害倍率"))
	float DamageMultiplier = 0.f;

	/** 本次攻击请求施加的架势伤害。 */
	UPROPERTY(BlueprintReadWrite, Category = "Combat|Damage", meta = (DisplayName = "架势伤害值"))
	float PostureDamageValue = 0.f;
	
	UPROPERTY(BlueprintReadWrite, meta = (DisplayName = "攻击发起者"))
	TObjectPtr<AActor> InstigatorActor = nullptr;

	UPROPERTY(BlueprintReadWrite, meta = (DisplayName = "目标对象"))
	TObjectPtr<AActor> TargetActor = nullptr;

	UPROPERTY(BlueprintReadWrite, meta = (DisplayName = "命中位置"))
	FVector HitLocation = FVector::ZeroVector;

	UPROPERTY(BlueprintReadWrite, meta = (DisplayName = "命中冲量"))
	FVector HitImpulse = FVector::ZeroVector;

	UPROPERTY(BlueprintReadWrite, meta = (DisplayName = "动作标签"))
	FGameplayTag ActionTag;

	UPROPERTY(BlueprintReadWrite, meta = (DisplayName = "伤害类型标签"))
	FGameplayTag DamageTypeTag;

	/** 攻击数据提供的受击分档；未配置时按普通 Hit 处理。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat|Damage", meta = (DisplayName = "受击分档"))
	ECombatHitSize HitSize = ECombatHitSize::Normal;

	UPROPERTY(BlueprintReadWrite, meta = (DisplayName = "命中结果"))
	FHitResult HitResult;
};

USTRUCT(BlueprintType)
struct ESCAPEGAME_API FCombatDamageResult
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadWrite, Category = "Combat|Damage", meta = (DisplayName = "已施加伤害"))
	bool bApplied = false;
	
	UPROPERTY(BlueprintReadWrite, Category = "Combat|Damage", meta = (DisplayName = "实际生命伤害"))
	float ActualDamage=0.f;

	/** 本次结算实际扣除的架势；尚未经过架势结算的入口保持为零。 */
	UPROPERTY(BlueprintReadWrite, Category = "Combat|Damage", meta = (DisplayName = "实际架势伤害"))
	float ActualPostureDamage = 0.f;

	/** 本次结算是否实际扣除了架势。 */
	UPROPERTY(BlueprintReadWrite, Category = "Combat|Damage", meta = (DisplayName = "已施加架势伤害"))
	bool bPostureDamageApplied = false;
	
	UPROPERTY(BlueprintReadWrite, Category = "Combat|Damage", meta = (DisplayName = "已造成死亡"))
	bool bKilled=false;
};
