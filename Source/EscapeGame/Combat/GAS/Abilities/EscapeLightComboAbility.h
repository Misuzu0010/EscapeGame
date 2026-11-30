#pragma once

#include "CoreMinimal.h"
#include "Combat/Attack/EscapeAttackTypes.h"
#include "Combat/GAS/EscapeGameplayAbility.h"
#include "EscapeLightComboAbility.generated.h"

class UAbilityTask_PlayMontageAndWait;
class UCharacterAnimData;
class UAnimSequenceBase;
class UAnimMontage;
class USkeletalMeshComponent;

/**
 * 玩家四段轻攻击 Ability。
 * 管理动作段、窗口输入和每轮四段命中资格；检测与伤害仍由攻击运行时结算。
 */
UCLASS()
class ESCAPEGAME_API UEscapeLightComboAbility : public UEscapeGameplayAbility
{
	GENERATED_BODY()

public:
	UEscapeLightComboAbility();

	/** 轻攻击动作数据，四段动作通过 CharacterAnimData 的 GameplayTag 查表。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|Combo", meta = (DisplayName = "战斗动作数据"))
	TObjectPtr<UCharacterAnimData> CombatData;

	/** 开启时要求本轮四段各造成一次生命伤害；关闭后只需到达第四段的资格窗口。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|Combo", meta = (DisplayName = "重击需要四段全部命中"))
	bool bRequireAllLightSegmentsHit = true;

	/** 开启时可在第四段输入窗口内用轻击立即接回第一段；默认关闭以保护第四段重击终结窗口与收招站起衔接。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|Combo", meta = (DisplayName = "允许第四段循环轻击"))
	bool bLoopLightCombo = false;

	/** 向当前连招 Ability 提交一次轻击；窗口开放且允许换段时推进下一段并返回 true，否则返回 false。 */
	bool HandleLightAttackInput();
	/** 当前是否已到达第四段的重击出口，供长按重击接管。 */
	bool CanTransitionToPowerAttack() const;

	/** 仅接受本 Ability 当前 Montage 播放实例打开的队列式连段窗口。 */
	void NotifyComboWindowBegin(USkeletalMeshComponent* SourceMesh, UAnimSequenceBase* Animation, int32 MontageInstanceId);
	/** 关闭匹配的窗口，换段只由输入触发。 */
	void NotifyComboWindowEnd(USkeletalMeshComponent* SourceMesh, UAnimSequenceBase* Animation, int32 MontageInstanceId);

	/** PowerAttackReady 资格持续时间，单位为秒。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|Combo", meta = (ClampMin = "0.0", DisplayName = "重击资格持续时长"))
	float PowerAttackReadyDuration = 5.f;
protected:
	/** 收集四段轻攻击软引用 Montage 供授予时异步预加载。 */
	virtual void GatherPreloadMontagePaths(TArray<FSoftObjectPath>& OutPaths) const override;

	/** 重置连招状态、绑定 ASC 委托并开始第一段动作。 */
	virtual void ActivateAbility(
		const FGameplayAbilitySpecHandle Handle,
		const FGameplayAbilityActorInfo* ActorInfo,
		const FGameplayAbilityActivationInfo ActivationInfo,
		const FGameplayEventData* TriggerEventData) override;

	/** 基类统一收尾钩子：解绑 ASC 委托、停止 Montage Task 并清空本次连招状态。 */
	virtual void OnEscapeAbilityEnd(
		const FGameplayAbilitySpecHandle Handle,
		const FGameplayAbilityActorInfo* ActorInfo,
		const FGameplayAbilityActivationInfo ActivationInfo,
		bool bReplicateEndAbility,
		bool bWasCancelled) override;

private:
	/** 播放指定连击段并绑定 Montage 生命周期回调。 */
	bool StartComboSegment(int32 SegmentIndex);

	/** 校验开放窗口仍属于当前 Ability 正在播放的 Montage 实例。 */
	bool IsComboWindowOpenForCurrentMontage() const;

	/** 清理 ASC 窗口与攻击窗口委托，避免 Ability 结束后残留回调。 */
	void UnbindCombatDelegates();
	/** 停止并移除当前 Ability 创建的所有攻击实例。 */
	void EndActiveAttacks();
	/** 先清除本地身份再归还本窗口的标签，供结束、取消和换段对称清理。 */
	void CloseComboWindow();
	/** 解绑并结束旧段任务（段间无缝切招传 false 以交由新 Montage 原生按 BlendIn 等权交叉淡化；收尾传 true 停播）。 */
	void StopCurrentMontageTask(bool bStopMontage = true);
	/** 第四段窗口打开且满足配置的命中要求时，仅授予本轮一次资格。 */
	void TryGrantPowerAttackReady();

	/** 当前段的 Montage 正常完成后结束连招。 */
	UFUNCTION()
	void HandleMontageCompleted();

	/** Montage 淡出回调，保留 Ability 到播放完成或被打断。 */
	UFUNCTION()
	void HandleMontageBlendOut();

	/** Montage 被打断时取消整套连招。 */
	UFUNCTION()
	void HandleMontageInterrupted();

	/** Montage Task 被取消时取消整套连招。 */
	UFUNCTION()
	void HandleMontageCancelled();

	/** 响应指定 Montage 实例的武器检测窗口开始。 */
	UFUNCTION()
	void HandleMeleeDetectionWindowBegin(USkeletalMeshComponent* SourceMesh, UAnimSequenceBase* Animation, int32 MontageInstanceId);
	/** 仅结束与 Mesh、动画及 Montage 实例完全匹配的攻击窗口。 */
	UFUNCTION()
	void HandleMeleeDetectionWindowEnd(USkeletalMeshComponent* SourceMesh, UAnimSequenceBase* Animation, int32 MontageInstanceId);
	/** 接收当前段攻击实例的实际伤害结果，用位掩码记录本轮各段命中。 */
	void HandleAttackResolved(const FEscapeAttackResult& Result);

	/** 当前连击段，范围为 0 到 3。 */
	int32 CurrentSegmentIndex = 0;
	/** 本轮四段命中位，每段只占一位；打中多个目标不会补足其他段。 */
	uint8 SuccessfulSegmentMask = 0;
	/** 本轮已发放过重击资格，避免同段多目标刷新资格时长。 */
	bool bPowerAttackGrantedThisCycle = false;

	/** 当前段是否处于 Combo Window。 */
	bool bComboWindowActive = false;
	/** 当前段是否已到达第四段的重击出口，到换段或 Ability 结束时清除。 */
	bool bReachedPowerAttackExit = false;
	/** 实际打开输入窗口的 Montage 实例编号，防止旧队列 End 关闭新窗口。 */
	int32 ActiveComboWindowMontageInstanceId = INDEX_NONE;
	/** 打开输入窗口的角色 Mesh，窗口状态不保存在共享通知资产上。 */
	TWeakObjectPtr<USkeletalMeshComponent> ActiveComboWindowMesh;

	/** 当前段实际播放的 Montage Task。 */
	UPROPERTY()
	TObjectPtr<UAbilityTask_PlayMontageAndWait> MontageTask;
	/** 当前段实际播放的 Montage，用于拒绝角色上其他 Montage 发出的检测窗口。 */
	UPROPERTY()
	TObjectPtr<UAnimMontage> ActiveComboMontage;


	/** 单个 Montage 实例对应的攻击句柄和窗口来源。 */
	struct FActiveMeleeDetection
	{
		/** 本次连招段的独立攻击身份。 */
		FEscapeAttackHandle Handle;
		/** 打开窗口的角色 Mesh。 */
		TWeakObjectPtr<USkeletalMeshComponent> SourceMesh;
		/** 打开窗口的 Montage 资产。 */
		TWeakObjectPtr<UAnimSequenceBase> Animation;
	};
	/** 当前 Ability 打开的检测窗口，按 Montage 实例 ID 定位，避免旧 End 关闭新动作。 */
	TMap<int32, FActiveMeleeDetection> ActiveMeleeDetections;
};
