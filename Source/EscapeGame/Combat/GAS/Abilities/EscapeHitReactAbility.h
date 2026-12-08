#pragma once

#include "CoreMinimal.h"
#include "Abilities/GameplayAbility.h"
#include "Combat/CombatReactionTypes.h"
#include "TimerManager.h"
#include "EscapeHitReactAbility.generated.h"

class UAnimMontage;
class UCombatReactionProfileDataAsset;

/**
 * GAS 被动受击与硬直能力。
 * 统一承接普通受击（State.Control.HitReact）、韧性破势（State.Debuff.HitBreak）、
 * 被弹反硬直（State.Debuff.Parried）以及空中三段大型受击链（ToAir -> FloorLoop -> FloorEnd）。
 * 不授予 State.Debuff.Stun，从根源避免 HitBreak / Parried 误触发 ABP MainLocomotion::Stunned。
 */
UCLASS()
class ESCAPEGAME_API UEscapeHitReactAbility : public UGameplayAbility
{
	GENERATED_BODY()

public:
	UEscapeHitReactAbility();

	/** 查询当前正在执行的受击反应子类型（Hit / HitBreak / Block）。 */
	EDamageReactionType GetActiveReactionType() const { return ActiveReactionType; }

	/** 查询当前是否正在执行空中三段大型受击链。 */
	bool IsAirLargeHitActive() const { return AirLargeHitStage != EAirLargeHitStage::Inactive; }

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
	enum class EAirLargeHitStage : uint8
	{
		Inactive,
		ToAir,
		FloorLoop,
		FloorEnd
	};

	/** 硬直倒计时结束回调（仅常规 Hit / HitBreak / Parried 使用）。 */
	void OnHitReactionTimerElapsed();

	/** 启动空中大型受击三段链（ToAir -> FloorLoop -> FloorEnd）。 */
	void StartAirLargeHitChain(const UCombatReactionProfileDataAsset* Profile, bool bResumeAtFloorLoop);
	/** 播放指定阶段的空中大型受击蒙太奇，并绑定 BlendingOut 交叉淡入委托避免露出 Idle。 */
	void PlayAirLargeHitStage(UAnimMontage* Montage, EAirLargeHitStage Stage);
	/** 轮询检测角色落地状态（替代旧组件 Tick）。 */
	void PollAirLargeHitLanding();
	/** 空中大型受击蒙太奇开始淡出时提前切入下一段以保持连续融合。 */
	void OnAirLargeHitMontageBlendingOut(UAnimMontage* Montage, bool bInterrupted);
	/** 空中大型受击蒙太奇结束回调。 */
	void OnAirLargeHitMontageEnded(UAnimMontage* Montage, bool bInterrupted);
	/** 清理空中大型受击状态与轮询计时器。 */
	void ClearAirLargeHitChain(bool bStopMontage);

	/** 当前正在执行的受击子类型。 */
	EDamageReactionType ActiveReactionType = EDamageReactionType::Hit;
	/** 本次激活为 ASC 添加的动态状态标签（HitReact / HitBreak / Parried）。 */
	FGameplayTag OwnedReactionStateTag;
	/** 兼容期同步添加的次级标签（目前仅 Parried 时可选，结束时对称移除）。 */
	FGameplayTag SecondaryReactionTag;

	/** 当前正在播放的受击/破势/弹反后摇蒙太奇。 */
	UPROPERTY(Transient)
	TObjectPtr<UAnimMontage> ActiveReactionMontage = nullptr;

	/** 空中大型受击当前阶段与蒙太奇。 */
	EAirLargeHitStage AirLargeHitStage = EAirLargeHitStage::Inactive;
	UPROPERTY(Transient)
	TObjectPtr<UAnimMontage> ActiveAirLargeHitMontage = nullptr;

	/** 破势打断空中大型受击后，自然结束时若仍在空中则无缝续播 FloorLoop。 */
	bool bResumeAirLargeHitOnNormalEnd = false;
	/** 标记本次结束为自然完成（避免将自然完成误判为外部打断）。 */
	bool bFinishedNormally = false;
	/** 防 EndAbility 重入守卫。 */
	bool bIsEnding = false;

	/** 受击/破势/弹反硬直时长计时器。 */
	FTimerHandle TimerHandle_HitReaction;
	/** 空中大型受击 FloorLoop 阶段落地检测轮询计时器。 */
	FTimerHandle TimerHandle_AirLandingPoll;
};
