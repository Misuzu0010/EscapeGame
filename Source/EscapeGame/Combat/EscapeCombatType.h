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

	UPROPERTY(BlueprintReadWrite, Category = "Combat|Damage")
	float DamageValue = 0.f;

	/** 本次攻击请求施加的架势伤害。 */
	UPROPERTY(BlueprintReadWrite, Category = "Combat|Damage")
	float PostureDamageValue = 0.f;
	
	UPROPERTY(BlueprintReadWrite)
	TObjectPtr<AActor> InstigatorActor = nullptr;

	UPROPERTY(BlueprintReadWrite)
	TObjectPtr<AActor> TargetActor = nullptr;

	UPROPERTY(BlueprintReadWrite)
	FVector HitLocation = FVector::ZeroVector;

	UPROPERTY(BlueprintReadWrite)
	FVector HitImpulse = FVector::ZeroVector;

	UPROPERTY(BlueprintReadWrite)
	FGameplayTag ActionTag;

	UPROPERTY(BlueprintReadWrite)
	FGameplayTag DamageTypeTag;

	/** 攻击数据提供的受击分档；未配置时按普通 Hit 处理。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat|Damage")
	ECombatHitSize HitSize = ECombatHitSize::Normal;

	UPROPERTY(BlueprintReadWrite)
	FHitResult HitResult;
};

USTRUCT(BlueprintType)
struct ESCAPEGAME_API FCombatDamageResult
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadWrite, Category = "Combat|Damage")
	bool bApplied = false;
	
	UPROPERTY(BlueprintReadWrite, Category = "Combat|Damage")
	float ActualDamage=0.f;

	/** 本次结算实际扣除的架势；尚未经过架势结算的入口保持为零。 */
	UPROPERTY(BlueprintReadWrite, Category = "Combat|Damage")
	float ActualPostureDamage = 0.f;

	/** 本次结算是否实际扣除了架势。 */
	UPROPERTY(BlueprintReadWrite, Category = "Combat|Damage")
	bool bPostureDamageApplied = false;
	
	UPROPERTY(BlueprintReadWrite, Category = "Combat|Damage")
	bool bKilled=false;
};
