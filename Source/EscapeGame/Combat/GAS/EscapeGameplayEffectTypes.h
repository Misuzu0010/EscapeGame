#pragma once

#include "CoreMinimal.h"
#include "GameplayEffect.h"
#include "GameplayEffectExecutionCalculation.h"
#include "EscapeGameplayEffectTypes.generated.h"

class UEscapeAbilitySystemComponent;

/**
 * 战斗瞬时数值执行器。
 * 普通伤害捕获属性集中的攻防与暴击属性；动作只提供倍率、架势伤害和耐力消耗。
 */
UCLASS()
class ESCAPEGAME_API UEscapeCombatExecutionCalculation : public UGameplayEffectExecutionCalculation
{
	GENERATED_BODY()

public:
	UEscapeCombatExecutionCalculation();
	/** 根据属性集和动作倍率输出对 Health、Posture、Stamina 的瞬时修改。 */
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

/**
 * 独立耐力消耗瞬时 GameplayEffect。
 * 仅对自身 Stamina 施加负向 Additive 修改，不经过攻击 ExecutionCalculation，因此不受 State.Status.Invincible 拦截。
 */
UCLASS()
class ESCAPEGAME_API UEscapeStaminaCostEffect : public UGameplayEffect
{
	GENERATED_BODY()

public:
	UEscapeStaminaCostEffect();
};

/**
 * 装备常驻属性加成 Infinite GameplayEffect。
 * 每个装备槽独立施加并持有各自的 ActiveGameplayEffectHandle，通过 7 个 SetByCaller 键聚合修改战斗属性集。
 */
UCLASS()
class ESCAPEGAME_API UEscapeEquipmentBonusEffect : public UGameplayEffect
{
	GENERATED_BODY()

public:
	UEscapeEquipmentBonusEffect();
};

/**
 * 独立眩晕 Duration GameplayEffect。
 * 通过 Data.SetByCaller.StunDuration 控制时长并唯一授予 State.Debuff.Stun 标签（直接驱动 AnimBP::bIsStunned）。
 */
UCLASS()
class ESCAPEGAME_API UEscapeStunEffect : public UGameplayEffect
{
	GENERATED_BODY()

public:
	UEscapeStunEffect();
};

/**
 * 死亡状态 Infinite GameplayEffect。
 * 唯一授予 Action.State.Dead 标签，持续至 ResetPassiveReactionsForRespawn 移除句柄。
 */
UCLASS()
class ESCAPEGAME_API UEscapeDeadEffect : public UGameplayEffect
{
	GENERATED_BODY()

public:
	UEscapeDeadEffect();
};

/**
 * 敌人动态数值倍率 Infinite GameplayEffect。
 * 通过 SetByCaller 乘数分别缩放敌人 MaxHealth 与 AttackPower，单实例至多驻留一个有效句柄。
 */
UCLASS()
class ESCAPEGAME_API UEscapeEnemyStatScaleEffect : public UGameplayEffect
{
	GENERATED_BODY()

public:
	UEscapeEnemyStatScaleEffect();
};

/**
 * 任务永久属性奖励 Infinite GameplayEffect。
 * 以 Additive 方式叠加玩家 MaxHealth，与装备槽位修饰器相互独立，避免穿卸装备重算时丢失任务加成。
 */
UCLASS()
class ESCAPEGAME_API UEscapeQuestAttributeRewardEffect : public UGameplayEffect
{
	GENERATED_BODY()

public:
	UEscapeQuestAttributeRewardEffect();
};
