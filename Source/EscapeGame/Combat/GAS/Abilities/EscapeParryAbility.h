#pragma once

#include "CoreMinimal.h"
#include "Combat/GAS/EscapeGameplayAbility.h"
#include "EscapeParryAbility.generated.h"

class UAbilityTask_PlayMontageAndWait;
class UEscapeAbilitySystemComponent;

/**
 * 主动弹反 Ability。
 * 只有 Parry NotifyState 打开的窗口才接受弹反；成功后由目标受击流程传入攻击者并施加架势伤害。
 */
UCLASS()
class ESCAPEGAME_API UEscapeParryAbility : public UEscapeGameplayAbility
{
	GENERATED_BODY()

public:
	UEscapeParryAbility();

	/** 按键即播放的弹反尝试 Montage；有效帧配置 Window.Combat.Parry，未成功也保留尝试动作。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|Parry", meta = (DisplayName = "弹反蒙太奇"))
	TSoftObjectPtr<UAnimMontage> ParryMontage;

	/** 弹反成功对攻击者造成的架势伤害。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|Parry", meta = (DisplayName = "弹反架势伤害"))
	float ParryPostureDamage = 40.f;

	/** 弹反动作消耗的耐力值。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|Parry", meta = (DisplayName = "耐力消耗"))
	float StaminaCost = 20.f;

	/** 校验基础 GAS 条件、弹反 Montage 和当前耐力是否满足激活前置。 */
	virtual bool CanActivateAbility(
		const FGameplayAbilitySpecHandle Handle,
		const FGameplayAbilityActorInfo* ActorInfo,
		const FGameplayTagContainer* SourceTags = nullptr,
		const FGameplayTagContainer* TargetTags = nullptr,
		OUT FGameplayTagContainer* OptionalRelevantTags = nullptr) const override;

	/** 实际命中后、结算伤害前调用；所有怪物攻击均可在当前 Parry 窗口内触发成功。 */
	bool NotifyParrySuccess(AActor* AttackerActor, const FGameplayTag& IncomingAttackTag);

	/** 攻击标签兼容查询；当前不限制攻击类型，未配置标签的旧攻击同样允许弹反。 */
	bool CanParryIncomingAttack(const FGameplayTag& IncomingAttackTag) const;

	/** 查询本次弹反是否已成功。 */
	bool WasParrySuccessful() const { return bParrySucceeded; }

protected:
	/** 收集弹反软引用 Montage 供授予时异步预加载。 */
	virtual void GatherPreloadMontagePaths(TArray<FSoftObjectPath>& OutPaths) const override;

	/** 播放弹反动作，初始化和扣费成功后注册受击拦截入口。 */
	virtual void ActivateAbility(
		const FGameplayAbilitySpecHandle Handle,
		const FGameplayAbilityActorInfo* ActorInfo,
		const FGameplayAbilityActivationInfo ActivationInfo,
		const FGameplayEventData* TriggerEventData) override;

	/** 基类统一收尾钩子：注销活动弹反、移除状态标签并结束 Montage Task。 */
	virtual void OnEscapeAbilityEnd(
		const FGameplayAbilitySpecHandle Handle,
		const FGameplayAbilityActorInfo* ActorInfo,
		const FGameplayAbilityActivationInfo ActivationInfo,
		bool bReplicateEndAbility,
		bool bWasCancelled) override;

private:
	/** 检查当前耐力是否足够支付弹反成本；只读，不产生属性修改。 */
	bool HasSufficientStamina(const UEscapeAbilitySystemComponent* ASC) const;

	/** 解除窗口委托、注销活动弹反，并恢复本地窗口状态。 */
	void UnbindCombatDelegates();

	/** Montage 正常完成时成功结束 Ability。 */
	UFUNCTION()
	void HandleMontageCompleted();

	/** Montage 淡出回调；不重复触发 Ability 收尾。 */
	UFUNCTION()
	void HandleMontageBlendOut();

	/** Montage 被打断时取消 Ability。 */
	UFUNCTION()
	void HandleMontageInterrupted();

	/** Montage Task 被取消时取消 Ability。 */
	UFUNCTION()
	void HandleMontageCancelled();

	/** 记录 Parry 窗口开始；已完成扣费时才添加 Parrying 标签。 */
	UFUNCTION()
	void HandleCombatWindowBegin(FGameplayTag WindowTag);

	/** Parry 窗口结束时关闭判定并移除 Parrying 标签。 */
	UFUNCTION()
	void HandleCombatWindowEnd(FGameplayTag WindowTag);

	/** 当前负责播放弹反动作的 Montage Task。 */
	UPROPERTY()
	TObjectPtr<UAbilityTask_PlayMontageAndWait> MontageTask;

	/** 当前是否处于动画定义的弹反窗口。 */
	bool bParryWindowActive = false;

	/** 播放初始化和资源提交均已成功，允许接收有效弹反。 */
	bool bParryReady = false;

	/** 当前这次弹反是否已成功命中攻击者。 */
	bool bParrySucceeded = false;
};
