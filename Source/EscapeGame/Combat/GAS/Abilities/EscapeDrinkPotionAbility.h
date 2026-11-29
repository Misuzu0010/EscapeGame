#pragma once

#include "CoreMinimal.h"
#include "Combat/GAS/EscapeGameplayAbility.h"
#include "EscapeDrinkPotionAbility.generated.h"

class UAbilityTask_PlayMontageAndWait;
class UAnimMontage;
class UInventoryComponent;
class USkeletalMeshComponent;
class UAnimSequenceBase;

/** 播放当前移动状态对应的喝药 Montage，并在 AN_UsePotion 帧提交预留物品。 */
UCLASS()
class ESCAPEGAME_API UEscapeDrinkPotionAbility : public UEscapeGameplayAbility
{
	GENERATED_BODY()

public:
	UEscapeDrinkPotionAbility();

	/** 校验本次活动动作的 Mesh、Montage 实例与移动状态后提交一次消耗品。 */
	bool HandlePotionCommit(USkeletalMeshComponent* SourceMesh, UAnimSequenceBase* Animation, int32 MontageInstanceId);

	/** 开启后允许在喝药过程中自由切换站立/走/跑且不中断动画（匹配 HalfBlend / 魂系喝药手感）。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|Consumables", meta = (DisplayName = "允许移动中持续喝药"))
	bool bAllowMovementStateChangeDuringDrink = true;

	/** 结束 Ability 时取消未提交预留并清理 Montage、计时器和 ASC 动作占用。 */
	virtual void EndAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
		const FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateEndAbility, bool bWasCancelled) override;

protected:
	/** 消费 ASC 保存的 ItemID 预留并按角色当前移动状态播放 Montage。 */
	virtual void ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
		const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData) override;

private:
	/** 当前动作占用的背包组件。 */
	UPROPERTY(Transient)
	TObjectPtr<UInventoryComponent> ActiveInventory;

	/** 当前动作持有的稳定消耗品预留编号。 */
	FGuid ActiveReservationId;

	/** 当前动作播放的状态匹配 Montage。 */
	UPROPERTY(Transient)
	TObjectPtr<UAnimMontage> ActivePotionMontage;

	/** 当前喝药 Montage 的实例编号，用于拒绝旧动画通知。 */
	int32 ActiveMontageInstanceId = INDEX_NONE;

	/** 动作开始时角色是否正在移动。 */
	bool bStartedMoving = false;

	/** 动作开始时角色是否正在奔跑。 */
	bool bStartedRunning = false;

	/** 本动作是否已经处理过匹配的提交通知。 */
	bool bCommitAttempted = false;

	/** 当前是否正在收尾，防止停播回调重入或旧通知再次提交。 */
	bool bEndingAction = false;

	/** 当前动作的 Montage 播放任务。 */
	UPROPERTY(Transient)
	TObjectPtr<UAbilityTask_PlayMontageAndWait> MontageTask;

	/** 低频检查移动状态；Notify 到达时还会再次同步校验。 */
	FTimerHandle MovementStatePollHandle;

	/** 读取当前地面移动/奔跑类别；空中状态返回 false。 */
	bool ReadCurrentMovementState(bool& bOutMoving, bool& bOutRunning) const;
	/** 移动类别变化后取消当前动作并释放未提交预留。 */
	void PollMovementState();
	/** Montage 自然结束后结束 Ability。 */
	UFUNCTION()
	void HandleMontageCompleted();
	/** Montage 被打断或取消后结束 Ability。 */
	UFUNCTION()
	void HandleMontageInterrupted();

	/** Montage 淡出通知：向 Arbiter 提前释放移动取消与后续派生权限。 */
	UFUNCTION()
	void HandleMontageBlendOut();
};
