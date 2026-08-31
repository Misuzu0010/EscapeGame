#pragma once

#include "CoreMinimal.h"
#include "GameplayEffect.h"
#include "GameplayEffectExecutionCalculation.h"
#include "EscapeGameplayEffectTypes.generated.h"

class UEscapeAbilitySystemComponent;

/**
 * 战斗瞬时数值执行器。
 * 伤害、架势伤害和耐力消耗均通过 SetByCaller 传入，避免把数值硬编码在 Effect 类中。
 */
UCLASS()
class ESCAPEGAME_API UEscapeCombatExecutionCalculation : public UGameplayEffectExecutionCalculation
{
	GENERATED_BODY()

public:
	virtual void Execute_Implementation(
		const FGameplayEffectCustomExecutionParameters& ExecutionParams,
		FGameplayEffectCustomExecutionOutput& OutExecutionOutput) const override;
};

/**
 * 战斗统一瞬时 GameplayEffect。
 * 具体输出由 UEscapeCombatExecutionCalculation 根据 SetByCaller 数据决定。
 */
UCLASS()
class ESCAPEGAME_API UEscapeCombatInstantEffect : public UGameplayEffect
{
	GENERATED_BODY()

public:
	UEscapeCombatInstantEffect();
};
