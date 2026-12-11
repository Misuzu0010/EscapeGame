#pragma once

#include "CoreMinimal.h"
#include "Combat/GAS/EscapeGameplayAbility.h"
#include "EscapeExecutionAbility.generated.h"

class UAbilityTask_PlayMontageAndWait;
class ACharacter;
class UAnimInstance;
class UBrainComponent;
class UCombatActionArbiterComponent;
class UCombatPostureRecoveryComponent;
class USkeletalMeshComponent;
class UAnimSequenceBase;
struct FOnAttributeChangeData;

/** 本次处决临时接管的状态，只恢复本次改动，不复活死亡角色。 */
struct FEscapeExecutionParticipantState
{
	/** 被接管的角色。 */
	TWeakObjectPtr<ACharacter> Character;
	/** 已占用的 ASC。 */
	TWeakObjectPtr<UEscapeAbilitySystemComponent> ASC;
	/** 参与者的动作仲裁器弱引用，用于结束释锁后对称退出处决受控态并兑现延迟死亡。 */
	TWeakObjectPtr<UCombatActionArbiterComponent> Arbiter;
	/** 标记本次处决是否已通过 Arbiter 将该参与者切入 Execution 主态。 */
	bool bEnteredArbiterExecutionState = false;
	/** 接管时的动画实例。 */
	TWeakObjectPtr<UAnimInstance> AnimInstance;
	/** 本次暂停的 AI Brain。 */
	TWeakObjectPtr<UBrainComponent> PausedBrain;
	/** 本次暂停的架势恢复组件。 */
	TWeakObjectPtr<UCombatPostureRecoveryComponent> PausedRecovery;
	/** 接管前是否允许角色输入。 */
	bool bInputWasEnabled = false;
	/** 接管前是否使用控制器偏航。 */
	bool bUseControllerYaw = false;
	/** 接管前是否使用控制器俯仰。 */
	bool bUseControllerPitch = false;
	/** 接管前是否使用控制器翻滚。 */
	bool bUseControllerRoll = false;
	/** 接管前的移动模式。 */
	uint8 MovementMode = 0;
	/** 接管前的自定义移动模式。 */
	uint8 CustomMovementMode = 0;
	/** 接管前的根运动提取模式。 */
	uint8 RootMotionMode = 0;
	/** 生命变化监听句柄，用于外部伤害致死时及时释放双方。 */
	FDelegateHandle HealthChangedHandle;
};

/** 双方对位和动画，由玩家 Montage 的专用 Notify 单次提交处决伤害。 */
UCLASS()
class ESCAPEGAME_API UEscapeExecutionAbility : public UEscapeGameplayAbility
{
	GENERATED_BODY()

public:
	UEscapeExecutionAbility();

	/** 玩家处决 Montage；在 Montage 本体放置 Execution Hit Notify。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|Execution", meta = (DisplayName = "处决蒙太奇"))
	TSoftObjectPtr<UAnimMontage> ExecutionMontage;
	/** 目标受处决 Montage，必须与目标骨架兼容。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|Execution", meta = (DisplayName = "目标受处决蒙太奇"))
	TSoftObjectPtr<UAnimMontage> TargetExecutionMontage;
	/** 普通目标处决伤害，沿用既有默认值。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|Execution", meta = (ClampMin = "0.0", DisplayName = "处决伤害"))
	float ExecutionDamage = 10000.f;
	/** Boss 处决伤害占最大生命值的比例，默认 15%。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|Execution", meta = (ClampMin = "0.0", ClampMax = "1.0", DisplayName = "首领处决生命伤害比例"))
	float BossExecutionHealthFraction = 0.15f;
	/** 激活处决允许的最大距离，单位为 Unreal Units。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|Execution", meta = (DisplayName = "最大处决距离"))
	float MaxExecutionDistance = 180.f;
	/** 激活处决允许的最大前方夹角。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|Execution", meta = (ClampMin = "0.0", ClampMax = "180.0", DisplayName = "最大处决夹角"))
	float MaxExecutionAngle = 70.f;
	/** 对位后双方胶囊中心的水平间距，应按动画与碰撞体调整。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|Execution", meta = (ClampMin = "1.0", DisplayName = "处决对位间距"))
	float AlignmentDistance = 120.f;

	/** 仅接受本次玩家处决 Montage 的 Notify，重复通知不重复扣血。 */
	void HandleExecutionHit(USkeletalMeshComponent* SourceMesh, UAnimSequenceBase* Animation);

	/** 供输入/锁定层和无资产契约查询当前目标是否满足处决资格与空间门禁。 */
	bool CanExecuteTarget(AActor* TargetActor) const;

	/** 允许在能力尚未激活前由 Arbiter 传入施法者 Actor 执行处决资格与空间门禁预检。 */
	bool CanExecuteTargetFromActor(const AActor* AvatarActor, AActor* TargetActor) const;

	/** 按目标 ReactionProfile 解析受处决蒙太奇（未配置时回退本能力默认 TargetExecutionMontage）。 */
	UAnimMontage* ResolveTargetExecutionMontage(const AActor* TargetActor) const;

	/** 计算结合目标 ReactionProfile 覆盖与双方胶囊半径后的生效对位水平间距。 */
	float ResolveEffectiveAlignmentDistance(const ACharacter* Player, const ACharacter* Target) const;

protected:
	/** 收集双人处决软引用 Montage 供授予时异步预加载。 */
	virtual void GatherPreloadMontagePaths(TArray<FSoftObjectPath>& OutPaths) const override;
	virtual void ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
		const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData) override;
	/** 伤害结算临界区内延迟 EndAbility，防止同步委托提前释锁。 */
	virtual bool ShouldDeferEscapeAbilityEnd(bool bWasCancelled) override;
	/** 基类统一收尾前置钩子：停止双方 Montage 播放。 */
	virtual void OnEscapeAbilityEnd(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
		const FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateEndAbility, bool bWasCancelled) override;
	/** 基类统一收尾后置钩子：释放双方处决锁、退出仲裁受控态并兑现延迟死亡。 */
	virtual void OnEscapeAbilityPostEnd(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
		const FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateEndAbility, bool bWasCancelled) override;

private:
	/** 校验活体、资格与激活时空间条件（支持传入显式施法者以供激活前仲裁检索）。 */
	bool IsExecutionTargetValid(const AActor* Avatar, AActor* TargetActor, bool bCheckGeometry) const;
	/** 读取事件目标或消费 ASC 暂存目标。 */
	AActor* ResolveExecutionTarget(const FGameplayEventData* TriggerEventData);
	/** 保存并接管输入、移动、根运动、AI 和恢复；调用前先占用双方 ASC。 */
	void LockParticipant(FEscapeExecutionParticipantState& State, ACharacter* Character);
	/** 释放本次占用并恢复存活角色。 */
	void ReleaseParticipant(FEscapeExecutionParticipantState& State);
	/** 沿指定水平朝向计算斜坡贴地后的对位终点坐标并校验静态环境无阻挡。 */
	bool TryComputeClearAlignmentForDirection(
		const ACharacter* Player,
		const ACharacter* Target,
		const FVector& CandidateFacing,
		float EffectiveDistance,
		FVector& OutDestination) const;
	/** 预计算斜坡贴地且无静态阻挡的处决对位终点与朝向（优先目标正前方，被墙阻挡时回退玩家接近方向）。 */
	bool ComputeAlignmentTransform(
		const ACharacter* Player,
		const ACharacter* Target,
		FVector& OutDestination,
		FVector& OutFacing) const;
	/** 在抢占目标倒地态前校验对位终点与静态环境是否无阻挡，避免地形/墙体阻挡导致倒地被提前取消。 */
	bool CanAlignParticipants(const ACharacter* Player, const ACharacter* Target) const;
	/** 安全对位双方位置与朝向（静态环境预检通过后避开目标自身胶囊体挡路）。 */
	bool AlignParticipants(ACharacter* Player, ACharacter* Target);
	/** 统一取消收尾。 */
	void CancelExecution();
	/** 双方完成才结束；缺少伤害 Notify 时按失败收尾。 */
	void TryFinishExecution();
	/** 目标动画结束回调。 */
	void HandleTargetMontageEnded(UAnimMontage* Montage, bool bInterrupted);
	/** 目标动画开始被打断时立即取消。 */
	void HandleTargetMontageBlendOut(UAnimMontage* Montage, bool bInterrupted);
	/** 外部伤害致死时取消；处决自身结算致死仍允许演出结束。 */
	void HandleParticipantHealthChanged(const FOnAttributeChangeData& Data);
	/** 参与者销毁或退出关卡时释放另一方。 */
	UFUNCTION()
	void HandleParticipantEndPlay(AActor* Actor, EEndPlayReason::Type EndPlayReason);
	/** 玩家动画自然结束。 */
	UFUNCTION()
	void HandleMontageCompleted();
	/** 玩家动画中断或播放失败。 */
	UFUNCTION()
	void HandleMontageInterrupted();

	/** 玩家动画 Task，由 Ability 基类结束时停播。 */
	UPROPERTY(Transient)
	TObjectPtr<UAbilityTask_PlayMontageAndWait> MontageTask;
	/** 本次锁定目标，输入换目标不影响本次处决。 */
	UPROPERTY(Transient)
	TObjectPtr<AActor> ExecutionTarget;
	/** 已加载的玩家 Montage，也是 Notify 来源校验依据。 */
	UPROPERTY(Transient)
	TObjectPtr<UAnimMontage> PlayerMontage;
	/** 已加载的目标 Montage。 */
	UPROPERTY(Transient)
	TObjectPtr<UAnimMontage> TargetMontage;
	/** 玩家被接管的状态。 */
	FEscapeExecutionParticipantState PlayerState;
	/** 目标被接管的状态。 */
	FEscapeExecutionParticipantState TargetState;
	/** 目标动画实例编号，避免误停后来播放的同一资源。 */
	int32 TargetMontageInstanceId = INDEX_NONE;
	/** 双方播放初始化成功后才允许结算。 */
	bool bPlaybackReady = false;
	/** 初始化期间收到的首帧 Notify，等双方就绪再处理。 */
	bool bPendingHit = false;
	/** 伤害请求已处理，防重复 Notify 和同步重入。 */
	bool bHitProcessed = false;
	/** 生命伤害已实际生效，中断不回滚。 */
	bool bDamageCommitted = false;
	/** 玩家动画已自然结束。 */
	bool bPlayerCompleted = false;
	/** 目标动画已自然结束。 */
	bool bTargetCompleted = false;
	/** 数值结算期间延后中断收尾，防止同步委托开放下一次处决。 */
	bool bResolvingHit = false;
	/** 数值结算中的取消请求，提交本次结果后立即执行。 */
	bool bCancelAfterHit = false;
};
