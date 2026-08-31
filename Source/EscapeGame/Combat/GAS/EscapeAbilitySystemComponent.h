#pragma once

#include "CoreMinimal.h"
#include "AbilitySystemComponent.h"
#include "GameplayTagContainer.h"
#include "Combat/EscapeCombatType.h"
#include "EscapeAbilitySystemComponent.generated.h"

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnEscapeCombatWindowChanged, FGameplayTag, WindowTag);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnEscapeCombatTraceRequested, FName, DamageSourceBone);

/** 旧 Trace 或 GAS Ability 完成一次命中后的统一结果载荷。 */
USTRUCT(BlueprintType)
struct ESCAPEGAME_API FEscapeCombatHitResolvedData
{
	GENERATED_BODY()

	/** 实际被命中的目标。 */
	UPROPERTY(BlueprintReadOnly, Category = "Combat|Hit")
	TObjectPtr<AActor> TargetActor = nullptr;

	/** 本次命中的动作标签。 */
	UPROPERTY(BlueprintReadOnly, Category = "Combat|Hit")
	FGameplayTag ActionTag;

	/** 伤害系统返回的实际结果。 */
	UPROPERTY(BlueprintReadOnly, Category = "Combat|Hit")
	FCombatDamageResult DamageResult;
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnEscapeCombatHitResolved, FEscapeCombatHitResolvedData, HitData);

/**
 * 项目统一使用的 AbilitySystemComponent。
 * 该类只提供项目级初始化入口，不承载具体技能或伤害业务规则。
 */
UCLASS(ClassGroup = (Combat), meta = (BlueprintSpawnableComponent))
class ESCAPEGAME_API UEscapeAbilitySystemComponent : public UAbilitySystemComponent
{
	GENERATED_BODY()

public:
	UEscapeAbilitySystemComponent();

protected:
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

public:

	/** 初始化 GAS 所需的 OwnerActor 与 AvatarActor 信息。 */
	void InitializeAbilityActorInfo(AActor* OwnerActor, AActor* AvatarActor);

	/**
	 * 对指定目标应用一次战斗数值 Effect。
	 * Damage、PostureDamage 和 StaminaCost 均为非负输入，0 表示不输出该属性。
	 */
	bool ApplyCombatEffectToTarget(
		UAbilitySystemComponent* TargetASC,
		float Damage,
		float PostureDamage,
		float StaminaCost);

	/** 战斗窗口开始事件，Ability 可据此打开连招、闪避或弹反规则。 */
	UPROPERTY(BlueprintAssignable, Category = "Combat|Animation")
	FOnEscapeCombatWindowChanged OnCombatWindowBegin;

	/** 战斗窗口结束事件，Ability 可据此关闭对应的时间窗口。 */
	UPROPERTY(BlueprintAssignable, Category = "Combat|Animation")
	FOnEscapeCombatWindowChanged OnCombatWindowEnd;

	/** 攻击 Trace 请求事件，具体命中和伤害规则由 Ability 处理。 */
	UPROPERTY(BlueprintAssignable, Category = "Combat|Animation")
	FOnEscapeCombatTraceRequested OnCombatTraceRequested;

	/** 统一命中结果事件，玩家 Ability 可据此更新连招资格和反馈。 */
	UPROPERTY(BlueprintAssignable, Category = "Combat|Animation")
	FOnEscapeCombatHitResolved OnCombatHitResolved;

	/** 由 AnimNotifyState 报告战斗窗口开始。 */
	void BeginCombatWindow(const FGameplayTag& WindowTag);

	/** 由 AnimNotifyState 报告战斗窗口结束。 */
	void EndCombatWindow(const FGameplayTag& WindowTag);

	/** 由 AnimNotify 报告一次攻击判定请求。 */
	void NotifyAttackTrace(FName DamageSourceBone);

	/** 由战斗 Trace 或 Ability 报告一次已经完成的命中结果。 */
	void NotifyCombatHitResolved(const FEscapeCombatHitResolvedData& HitData);

	/** 注册当前激活的 Parry Ability，目标受击入口通过它尝试拦截攻击。 */
	void RegisterActiveParryAbility(class UEscapeParryAbility* ParryAbility);

	/** 注销指定 Parry Ability，防止 Ability 结束后残留引用。 */
	void UnregisterActiveParryAbility(class UEscapeParryAbility* ParryAbility);

	/** 尝试处理一次进入自身的攻击，返回 true 表示已成功弹反并应跳过原始伤害。 */
	bool TryHandleIncomingAttack(AActor* AttackerActor);

	/** 注册当前激活的轻攻击 Ability，用于连招中的后续输入缓存。 */
	void RegisterActiveLightComboAbility(class UEscapeLightComboAbility* LightComboAbility);

	/** 注销指定轻攻击 Ability。 */
	void UnregisterActiveLightComboAbility(class UEscapeLightComboAbility* LightComboAbility);

	/** 将一次轻攻击输入转发给当前连招 Ability。 */
	void QueueLightComboInput();

	/** 授予一次性 PowerAttackReady，并在 DurationSeconds 后自动失效。 */
	void GrantPowerAttackReady(float DurationSeconds);

	/** 清理当前 PowerAttackReady 资格及其过期计时器。 */
	void ClearPowerAttackReady();

	/** 设置待激活处决 Ability 使用的锁定目标。 */
	void SetPendingExecutionTarget(AActor* TargetActor);

	/** 读取并消费待激活处决目标，避免目标引用跨输入残留。 */
	AActor* ConsumePendingExecutionTarget();

private:
	/** 当前激活的 Parry Ability；同一时间只允许一个弹反窗口。 */
	UPROPERTY(Transient)
	TObjectPtr<class UEscapeParryAbility> ActiveParryAbility;

	/** 当前激活的轻攻击 Ability；用于处理连招段之间的输入缓存。 */
	UPROPERTY(Transient)
	TObjectPtr<class UEscapeLightComboAbility> ActiveLightComboAbility;

	/** 等待 ExecutionAbility 消费的锁定目标。 */
	UPROPERTY(Transient)
	TObjectPtr<AActor> PendingExecutionTarget;

	/** PowerAttackReady 自动失效计时器。 */
	FTimerHandle PowerAttackReadyTimerHandle;
};
