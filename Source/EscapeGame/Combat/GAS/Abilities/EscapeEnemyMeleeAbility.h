#pragma once

#include "CoreMinimal.h"
#include "Combat/GAS/EscapeGameplayAbility.h"
#include "Combat/Attack/EscapeAttackTypes.h"
#include "EscapeEnemyMeleeAbility.generated.h"

class UAbilityTask_PlayMontageAndWait;
class UAnimMontage;
class UAnimSequenceBase;
class USkeletalMeshComponent;

/** 普通敌人单次斩击：只编排动作与检测生命周期，沿用现有命中结算。 */
UCLASS(meta = (DisplayName = "敌人单次近战能力"))
class ESCAPEGAME_API UEscapeEnemyMeleeAbility : public UEscapeGameplayAbility
{
	GENERATED_BODY()

public:
	UEscapeEnemyMeleeAbility();

	/** 当前敌人骨架兼容的单次攻击动画，完整播放前摇和后摇。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|Enemy", meta = (DisplayName = "攻击蒙太奇"))
	TSoftObjectPtr<UAnimMontage> AttackMontage;

	/** 读取行为树选定目标的黑板键，不自行搜索或改变仇恨。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|Enemy", meta = (DisplayName = "目标黑板键"))
	FName TargetActorKey = TEXT("TargetActor");

	/** 起手最大中心距离，单位厘米；200 仅为装配初值，命中仍由武器轨迹决定。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|Enemy", meta = (DisplayName = "攻击起手距离（厘米）", ClampMin = "0.0"))
	float AttackRange = 200.f;

	/** 起手允许的前方半角；前摇蓄力阶段会按 WindupTurnRateDegPerSec 追踪目标并在进入命中窗口时锁死朝向。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|Enemy", meta = (DisplayName = "攻击起手最大半角（度）", ClampMin = "0.0", ClampMax = "180.0"))
	float MaxAttackAngle = 70.f;

	/** 起手前摇阶段（命中检测窗口开启前）平滑转向锁定目标的最大角速度（度/秒；0 表示关闭起手追踪）。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|Enemy", meta = (DisplayName = "起手前摇转向速率（度/秒）", ClampMin = "0.0"))
	float WindupTurnRateDegPerSec = 240.f;

	/** 单次斩击的动作倍率，生命伤害读取敌人属性集中的攻击力。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|Enemy", meta = (DisplayName = "伤害倍率", ClampMin = "0.0"))
	float DamageMultiplier = 1.f;

	/** 本动作请求的架势伤害，不受普通生命减伤与暴击影响。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|Enemy", meta = (DisplayName = "架势伤害", ClampMin = "0.0"))
	float PostureDamage = 10.f;

	/** 动画速率初值为原速，不以提前结束 Ability 缩短后摇。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|Enemy", meta = (DisplayName = "攻击动画播放倍率", ClampMin = "0.1"))
	float PlayRate = 1.f;

	virtual bool CanActivateAbility(const FGameplayAbilitySpecHandle Handle,
		const FGameplayAbilityActorInfo* ActorInfo, const FGameplayTagContainer* SourceTags = nullptr,
		const FGameplayTagContainer* TargetTags = nullptr, FGameplayTagContainer* OptionalRelevantTags = nullptr) const override;

protected:
	virtual void GatherPreloadMontagePaths(TArray<FSoftObjectPath>& OutPaths) const override;
	virtual void ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
		const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData) override;
	virtual void OnEscapeAbilityEnd(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
		const FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateEndAbility, bool bWasCancelled) override;

private:
	/** 读取目标并复用现有接口/生命门禁；不负责寻路或感知。 */
	AActor* GetValidAttackTarget(AActor* Avatar) const;

	/** 启停起手前摇追踪转向计时器；命中窗口一旦开启即刻锁死朝向，保证挥刀公平可躲。 */
	void StartWindupTurnTracking(AActor* TargetActor);
	void StopWindupTurnTracking();
	void TickWindupTurnTracking();

	UFUNCTION()
	void HandleDetectionBegin(USkeletalMeshComponent* SourceMesh, UAnimSequenceBase* Animation, int32 MontageInstanceId);
	UFUNCTION()
	void HandleDetectionEnd(USkeletalMeshComponent* SourceMesh, UAnimSequenceBase* Animation, int32 MontageInstanceId);
	UFUNCTION()
	void HandleMontageCompleted();
	UFUNCTION()
	void HandleMontageInterrupted();

	/** 本次单次斩击的动画任务，取消时主动归还 Montage 所有权。 */
	UPROPERTY(Transient)
	TObjectPtr<UAbilityTask_PlayMontageAndWait> MontageTask;
	/** 当前加载的动作；不从别的角色或资产名称推断通知归属。 */
	UPROPERTY(Transient)
	TObjectPtr<UAnimMontage> ActiveMontage;
	/** 当前攻击句柄，同动作多次窗口共用去重集合。 */
	FEscapeAttackHandle AttackHandle;
	/** 已开启检测的动画实例编号，过期 End 不会关闭新实例。 */
	int32 DetectionMontageInstanceId = INDEX_NONE;
	/** 本次挥刀起手锁定的目标弱引用，仅在前摇阶段微调朝向。 */
	TWeakObjectPtr<AActor> LockedAttackTarget;
	/** 起手前摇追踪转向计时器句柄。 */
	FTimerHandle WindupTurnTimerHandle;
	/** 上次前摇转向步进时间。 */
	double LastWindupTurnWorldTime = 0.0;
};
