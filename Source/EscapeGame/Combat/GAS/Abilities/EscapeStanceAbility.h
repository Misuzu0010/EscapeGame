#pragma once

#include "CoreMinimal.h"
#include "Combat/GAS/EscapeGameplayAbility.h"
#include "EscapeStanceAbility.generated.h"

class UAbilitySystemComponent;
class UAbilityTask_PlayMontageAndWait;
class UAnimMontage;

/**
 * 魂系独立战技架势（L2 长按）Ability。
 * 按住 L2 期间维持 Action.State.Stance 与主态 Stance；派生 R1/R2 招式时由 Arbiter 原子切换并赋予战技强化，
 * 松开 L2 或被回避/受击取消时立即平顺退出架势。
 */
UCLASS()
class ESCAPEGAME_API UEscapeStanceAbility : public UEscapeGameplayAbility
{
	GENERATED_BODY()

public:
	UEscapeStanceAbility();

	/** 可选架势保持 Montage（例如居合纳刀蓄势循环动画）；为空时依然可提供逻辑架势与移动减速。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|Stance", meta = (DisplayName = "架势保持蒙太奇"))
	TSoftObjectPtr<UAnimMontage> StanceLoopMontage;

	/** 架势期间允许的地面移动速度缩放比例。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|Stance", meta = (ClampMin = "0.1", ClampMax = "1.0", DisplayName = "架势移速倍率"))
	float StanceWalkSpeedScale = 0.65f;

	/** 由 L2 架势派生 R2 重击时追加的动作伤害倍率加成。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|Stance", meta = (ClampMin = "0.0", DisplayName = "架势重击倍率加成"))
	float HeavyFollowupDamageBonus = 0.35f;

	/** 由 L2 架势派生 R2 重击时追加的架势削减加成（唯一架势强化配置源）。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|Stance", meta = (ClampMin = "0.0", DisplayName = "架势重击架势加成"))
	float HeavyFollowupPostureBonus = 15.f;

	/** 从指定 ASC 已授予的架势能力读取唯一重击强化加成；未授予架势能力时回退至调用方默认值。 */
	static void ResolveStanceHeavyBonuses(
		const UAbilitySystemComponent* ASC,
		float FallbackDamageBonus,
		float FallbackPostureBonus,
		float& OutDamageBonus,
		float& OutPostureBonus);

	virtual bool CanActivateAbility(
		const FGameplayAbilitySpecHandle Handle,
		const FGameplayAbilityActorInfo* ActorInfo,
		const FGameplayTagContainer* SourceTags = nullptr,
		const FGameplayTagContainer* TargetTags = nullptr,
		OUT FGameplayTagContainer* OptionalRelevantTags = nullptr) const override;

protected:
	virtual void GatherPreloadMontagePaths(TArray<FSoftObjectPath>& OutPaths) const override;

	virtual void ActivateAbility(
		const FGameplayAbilitySpecHandle Handle,
		const FGameplayAbilityActorInfo* ActorInfo,
		const FGameplayAbilityActivationInfo ActivationInfo,
		const FGameplayEventData* TriggerEventData) override;

	virtual void OnEscapeAbilityEnd(
		const FGameplayAbilitySpecHandle Handle,
		const FGameplayAbilityActorInfo* ActorInfo,
		const FGameplayAbilityActivationInfo ActivationInfo,
		bool bReplicateEndAbility,
		bool bWasCancelled) override;

private:
	/** 播放结束或被打断时安全收尾架势能力。 */
	UFUNCTION()
	void HandleMontageCompleted();

	UFUNCTION()
	void HandleMontageInterrupted();

	UFUNCTION()
	void HandleMontageCancelled();

	/** 可选循环架势动画任务实例。 */
	UPROPERTY()
	TObjectPtr<UAbilityTask_PlayMontageAndWait> MontageTask;
};
