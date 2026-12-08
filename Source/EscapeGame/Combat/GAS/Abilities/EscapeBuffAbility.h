#pragma once

#include "CoreMinimal.h"
#include "Combat/GAS/EscapeGameplayAbility.h"
#include "EscapeBuffAbility.generated.h"

class UAbilityTask_PlayMontageAndWait;
class UAbilityTask_WaitMovementModeChange;
class UAnimMontage;
class UInventoryComponent;
class UItemAction_Boosting;

/** 负责播放 Buff 动作，并只在匹配 Notify 帧提交一次效果。 */
UCLASS()
class ESCAPEGAME_API UEscapeBuffAbility : public UEscapeGameplayAbility
{
	GENERATED_BODY()

public:
	UEscapeBuffAbility();

	/** 激活前校验是否存在待执行的 Buff 定义，防止 Arbiter 预检误通过后打断玩家当前动作。 */
	virtual bool CanActivateAbility(
		const FGameplayAbilitySpecHandle Handle,
		const FGameplayAbilityActorInfo* ActorInfo,
		const FGameplayTagContainer* SourceTags = nullptr,
		const FGameplayTagContainer* TargetTags = nullptr,
		FGameplayTagContainer* OptionalRelevantTags = nullptr) const override;

	/** 校验 Notify 来源、当前动作身份和起始地空状态后提交 Buff。 */
	bool NotifyBuffCommit(USkeletalMeshComponent* SourceMesh, UAnimSequenceBase* Animation, int32 ActionId, int32 MontageInstanceId);

protected:
	/** 消费 ASC 保存的动作数据并开始对应地面或空中动画。 */
	virtual void ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
		const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData) override;

	/** 基类统一收尾钩子：清理任务与 ASC 上的当前动作注册。 */
	virtual void OnEscapeAbilityEnd(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
		const FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateEndAbility, bool bWasCancelled) override;

private:
	/** 动作开始时捕获的 Buff 类型与效果数据。 */
	UPROPERTY(Transient)
	TObjectPtr<UItemAction_Boosting> ActiveBuffDefinition;

	/** 当前 Buff 动作关联的背包组件（由背包物品发起时有效，用于提交与打断回滚）。 */
	UPROPERTY(Transient)
	TObjectPtr<UInventoryComponent> ActiveInventory;

	/** 当前 Buff 动作持有的背包预留编号（由背包物品发起时有效）。 */
	FGuid ActiveReservationId;

	/** 当前动作选中的地面或空中 Montage。 */
	UPROPERTY(Transient)
	TObjectPtr<UAnimMontage> ActiveBuffMontage;

	/** 当前 Buff 动作的唯一运行时编号。 */
	int32 ActiveBuffActionId = INDEX_NONE;

	/** 播放该 Buff Montage 时创建的唯一动画实例编号。 */
	int32 ActiveMontageInstanceId = INDEX_NONE;

	/** 动作开始时是否处于可行走地面。 */
	bool bStartedGrounded = false;

	/** 本动作是否已经尝试过 Notify 提交。 */
	bool bCommitAttempted = false;

	/** 当前 Buff 动画播放任务。 */
	UPROPERTY(Transient)
	TObjectPtr<UAbilityTask_PlayMontageAndWait> MontageTask;

	/** 监听任意 MovementMode 变化并判断地空分类是否改变。 */
	UPROPERTY(Transient)
	TObjectPtr<UAbilityTask_WaitMovementModeChange> MovementModeTask;

	/** 安装一次 MovementMode 变化监听。 */
	void StartMovementModeWatcher();
	/** 地空分类变化时取消动作，其他模式变化时继续监听。 */
	UFUNCTION()
	void HandleMovementModeChanged(EMovementMode NewMovementMode);
	/** Montage 自然结束后结束 Ability。 */
	UFUNCTION()
	void HandleMontageCompleted();
	/** Montage 被打断或取消后结束 Ability。 */
	UFUNCTION()
	void HandleMontageInterrupted();
};
