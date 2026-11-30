#pragma once

#include "CoreMinimal.h"
#include "Combat/GAS/EscapeGameplayAbility.h"
#include "Combat/Attack/EscapeAttackTypes.h"
#include "Character/Components/StateMachineComponent.h"
#include "EscapeAirAttackAbility.generated.h"

class UAbilityTask_PlayMontageAndWait;
class UAnimMontage;
class UAnimSequenceBase;
class USkeletalMeshComponent;

/** 三段跳劈：空中起手→循环等待真实着地→落地劈砍，检测复用武器轨迹设施。 */
UCLASS()
class ESCAPEGAME_API UEscapeAirAttackAbility : public UEscapeGameplayAbility
{
	GENERATED_BODY()
public:
	UEscapeAirAttackAbility();
	/** 同一 Montage 内须包含 Start、Loop、End 三个 Section，Loop 自循环。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|Air Attack", meta = (DisplayName = "空中攻击蒙太奇"))
	TSoftObjectPtr<UAnimMontage> AirAttackMontage;
	/** 落地劈砍动作倍率；基础攻击力统一来自攻击者属性集。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|Air Attack", meta = (ClampMin = "0", DisplayName = "伤害倍率"))
	float DamageMultiplier = 1.f;
	/** 落地劈砍的架势伤害。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|Air Attack", meta = (ClampMin = "0", DisplayName = "架势伤害"))
	float PostureDamage = 25.f;
	/** 起手一次性扣除的耐力；配置或装备缺失不扣除。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|Air Attack", meta = (ClampMin = "0", DisplayName = "耐力消耗"))
	float StaminaCost = 15.f;
	/** 离地后最长等待着地的时间，防止持续坠落时 Ability 永久持有攻击状态。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|Air Attack", meta = (ClampMin = "1", DisplayName = "最大滞空等待时长（秒）"))
	float MaximumAirSeconds = 12.f;
	virtual bool CanActivateAbility(const FGameplayAbilitySpecHandle Handle,
		const FGameplayAbilityActorInfo* ActorInfo, const FGameplayTagContainer* SourceTags = nullptr,
		const FGameplayTagContainer* TargetTags = nullptr,
		FGameplayTagContainer* OptionalRelevantTags = nullptr) const override;
protected:
	virtual void GatherPreloadMontagePaths(TArray<FSoftObjectPath>& OutPaths) const override;
	virtual void ActivateAbility(const FGameplayAbilitySpecHandle Handle,
		const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo,
		const FGameplayEventData* TriggerEventData) override;
	virtual void OnEscapeAbilityEnd(const FGameplayAbilitySpecHandle Handle,
		const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo,
		bool bReplicateEndAbility, bool bWasCancelled) override;
private:
	/** 只在本次动作期间核对真实移动模式与 Montage 所有权，不采样姿势。 */
	void UpdateLanding();
	/** 中断与正常结束共用一次收尾入口。 */
	void FinishAttack(bool bCancelled);
	UFUNCTION()
	void HandleCompleted();
	UFUNCTION()
	void HandleInterrupted();
	UFUNCTION()
	void HandleBlendOut();
	UFUNCTION()
	void HandleStateChanged(ECharacterState NewState, ECharacterState OldState);
	UFUNCTION()
	void HandleDetectionBegin(USkeletalMeshComponent* SourceMesh, UAnimSequenceBase* Animation, int32 MontageInstanceId);
	UFUNCTION()
	void HandleDetectionEnd(USkeletalMeshComponent* SourceMesh, UAnimSequenceBase* Animation, int32 MontageInstanceId);
	/** 当前播放任务，结束前先解绑再停播。 */
	UPROPERTY(Transient)
	TObjectPtr<UAbilityTask_PlayMontageAndWait> MontageTask;
	/** 当前加载的跳劈动作，拒绝其他 Montage 的通知。 */
	UPROPERTY(Transient)
	TObjectPtr<UAnimMontage> ActiveMontage;
	/** 当前监听的状态组件，结束时从同一对象解绑。 */
	TWeakObjectPtr<UStateMachineComponent> BoundStateMachine;
	/** 整次落地劈砍共用的攻击身份，多个检测窗口也不会重复伤害。 */
	FEscapeAttackHandle AttackHandle;
	/** 当前 Montage 实例编号，旧通知不能启停新一轮检测。 */
	int32 ActiveInstanceId = INDEX_NONE;
	/** 本次等待落地的游戏时间上限。 */
	double AirDeadline = 0.0;
	/** 已切换到 End，防止重复跳 Section。 */
	bool bLandingCommitted = false;
	/** 仅覆盖朝向运动方向的转身开关，结束后归还。 */
	bool bSavedOrientToMovement = false;
	/** 是否已取得转身设置，校验失败时不覆盖移动配置。 */
	bool bHasRotationOverride = false;
	/** 等待地面及所有权的短期计时器。 */
	FTimerHandle LandingTimer;
};
