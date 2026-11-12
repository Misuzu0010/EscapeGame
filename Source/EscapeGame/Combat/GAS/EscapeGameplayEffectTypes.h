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
	/** 读取 SetByCaller 数值并输出对 Health、Posture、Stamina 的瞬时修改。 */
	virtual void Execute_Implementation(
		const FGameplayEffectCustomExecutionParameters& ExecutionParams,
		FGameplayEffectCustomExecutionOutput& OutExecutionOutput) const override;
};
/**
 *
 *注意到
 */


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

/**
 * 架势恢复瞬时 GameplayEffect。
 * 恢复量通过 Data.SetByCaller.PostureRecovery 传入，使其进入 AttributeSet 的完整 Effect 回调链。
 */
UCLASS()
class ESCAPEGAME_API UEscapePostureRecoveryEffect : public UGameplayEffect
{
	GENERATED_BODY()

public:
	UEscapePostureRecoveryEffect();
};

/**
 * 生命恢复瞬时 GameplayEffect。
 * 恢复量通过 SetByCaller 传入，并由 AttributeSet 负责上限钳制与生命变化通知。
 */
UCLASS()
class ESCAPEGAME_API UEscapeHealthRecoveryEffect : public UGameplayEffect
{
	GENERATED_BODY()

public:
	UEscapeHealthRecoveryEffect();
};
