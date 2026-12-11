#pragma once

#include "CoreMinimal.h"
#include "Abilities/GameplayAbility.h"
#include "TimerManager.h"
#include "EscapeKnockDownAbility.generated.h"

class UAnimMontage;
class UCombatReactionProfileDataAsset;

/**
 * GAS 被动倒地能力。
 * 独占授予 State.Debuff.Knockdown，支持：
 * 1. 统一三段整合蒙太奇（Start -> Loop -> Loop，条件满足后切 End -> None，杜绝切段闪回 Idle）；
 * 2. 旧三段独立蒙太奇回退（经 BlendingOut 交叉融合）；
 * 3. 倒地期间按命名原因暂停架势回复以保护处决窗口，起身正常结束时自动回满架势并重臂下一轮破势/倒地。
 */
UCLASS()
class ESCAPEGAME_API UEscapeKnockDownAbility : public UGameplayAbility
{
	GENERATED_BODY()

public:
	UEscapeKnockDownAbility();

protected:
	virtual void ActivateAbility(
		const FGameplayAbilitySpecHandle Handle,
		const FGameplayAbilityActorInfo* ActorInfo,
		const FGameplayAbilityActivationInfo ActivationInfo,
		const FGameplayEventData* TriggerEventData) override;

	virtual void EndAbility(
		const FGameplayAbilitySpecHandle Handle,
		const FGameplayAbilityActorInfo* ActorInfo,
		const FGameplayAbilityActivationInfo ActivationInfo,
		bool bReplicateEndAbility,
		bool bWasCancelled) override;

private:
	enum class EKnockDownStage : uint8
	{
		Inactive,
		Start,
		Loop,
		Ending
	};

	/** 旧三段回退路径进入循环阶段并启动最短循环时长计时器。 */
	void StartLegacyKnockDownLoop();
	/** 播放旧三段回退的 Loop 蒙太奇。 */
	void PlayLegacyKnockDownLoopMontage();
	/** 倒地最短循环时长到期回调。 */
	void OnKnockDownLoopMinimumElapsed();
	/** 轮询检查落地与 Start->Loop 过渡（替代旧组件 Tick）。 */
	void PollReadyToEndKnockDown();
	/** 尝试在满足最短时长且已着地时切入起身 End 阶段。 */
	void TryFinishKnockDownLoop();
	/** 旧独立蒙太奇开始淡出时交叉融合切入下一段。 */
	void OnKnockDownMontageBlendingOut(UAnimMontage* Montage, bool bInterrupted);
	/** 倒地蒙太奇播放结束回调。 */
	void OnKnockDownMontageEnded(UAnimMontage* Montage, bool bInterrupted);
	/** 正常完成倒地起身并结束能力。 */
	void FinishKnockDownNormally();
	/** 按命名原因暂停/恢复架势自动回复。 */
	void SetKnockDownPostureRecoveryPaused(bool bPaused);
	/** 倒地正常起身时按配置恢复架势，清除 State.Status.Executable 并重臂下一轮破势/倒地。 */
	void RestorePostureAfterKnockDown(const UCombatReactionProfileDataAsset* Profile);

	/** 当前倒地阶段（防止 Start/Loop/End 回调重入）。 */
	EKnockDownStage ActiveStage = EKnockDownStage::Inactive;
	/** 当前正在播放的倒地蒙太奇。 */
	UPROPERTY(Transient)
	TObjectPtr<UAnimMontage> ActiveKnockDownMontage = nullptr;

	/** 当前是否走单 Montage 三段 Section 模式。 */
	bool bUsingUnifiedMontage = false;
	/** 是否已满倒地最短循环时长。 */
	bool bLoopMinimumElapsed = false;
	/** 标记正常起身完成（区别于被处决/死亡取消）。 */
	bool bFinishedNormally = false;
	/** 防 EndAbility 重入守卫。 */
	bool bIsEnding = false;
	/** 在满足最短倒地时长后等待离开 Start Section 的累计轮询秒数（防止异常资产导致死循环）。 */
	float PollStartSectionElapsedSeconds = 0.f;

	/** 倒地最短循环计时器（不少于 2 秒）。 */
	FTimerHandle TimerHandle_LoopMinimum;
	/** 等待着地或 Start Section 结束的低频轮询计时器。 */
	FTimerHandle TimerHandle_PollReadyToEnd;
};
