#pragma once

#include "CoreMinimal.h"
#include "Combat/GAS/EscapeGameplayAbility.h"
#include "EscapeDodgeAbility.generated.h"

class UAbilityTask_PlayMontageAndWait;
class ACharacter;
class USprintComponent;

/** 一种闪避起手方向的提前接跑配置；数组方向均从前向开始顺时针排列。 */
USTRUCT(BlueprintType)
struct FDodgeRunHandoffSettings
{
	GENERATED_BODY()

	/** 希望开始交接的 Montage 秒数；运行时不得早于该动作最后一个无敌窗口结束。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta = (DisplayName = "接跑开始时间（秒）", ClampMin = "0"))
	float HandoffTime = 34.f / 60.f;

	/** 接入八向 RunLoop 时的归一化脚步相位，顺序为前、前右、右、后右、后、后左、左、前左。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta = (DisplayName = "八向跑步起始相位", ClampMin = "0", ClampMax = "1"))
	TArray<float> RunStartPhases;
};

/**
 * 玩家闪避 Ability。
 * 起手按方向输入选择普通闪避或 Dodge_To_Run；无敌帧由所选动作的 DodgeIFrame 窗口控制。
 */
UCLASS()
class ESCAPEGAME_API UEscapeDodgeAbility : public UEscapeGameplayAbility
{
	GENERATED_BODY()

public:
	UEscapeDodgeAbility();

	/** 闪避动作 Montage，窗口 Notify 应配置 DodgeIFrame。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|Dodge", meta = (DisplayName = "默认闪避蒙太奇"))
	TSoftObjectPtr<UAnimMontage> DodgeMontage;

	/** 前向闪避翻滚 Montage。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|Dodge|Directional Montages", meta = (DisplayName = "前向闪避蒙太奇"))
	TSoftObjectPtr<UAnimMontage> DodgeForwardMontage;

	/** 前右向闪避翻滚 Montage。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|Dodge|Directional Montages", meta = (DisplayName = "前右向闪避蒙太奇"))
	TSoftObjectPtr<UAnimMontage> DodgeForwardRightMontage;

	/** 右向闪避翻滚 Montage。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|Dodge|Directional Montages", meta = (DisplayName = "右向闪避蒙太奇"))
	TSoftObjectPtr<UAnimMontage> DodgeRightMontage;

	/** 后右向闪避翻滚 Montage。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|Dodge|Directional Montages", meta = (DisplayName = "后右向闪避蒙太奇"))
	TSoftObjectPtr<UAnimMontage> DodgeBackRightMontage;

	/** 后向闪避翻滚 Montage。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|Dodge|Directional Montages", meta = (DisplayName = "后向闪避蒙太奇"))
	TSoftObjectPtr<UAnimMontage> DodgeBackwardMontage;

	/** 后左向闪避翻滚 Montage。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|Dodge|Directional Montages", meta = (DisplayName = "后左向闪避蒙太奇"))
	TSoftObjectPtr<UAnimMontage> DodgeBackLeftMontage;

	/** 左向闪避翻滚 Montage。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|Dodge|Directional Montages", meta = (DisplayName = "左向闪避蒙太奇"))
	TSoftObjectPtr<UAnimMontage> DodgeLeftMontage;

	/** 前左向闪避翻滚 Montage。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|Dodge|Directional Montages", meta = (DisplayName = "前左向闪避蒙太奇"))
	TSoftObjectPtr<UAnimMontage> DodgeForwardLeftMontage;

	/** 开启后，有方向输入时直接播放 Dodge_To_Run，正常完成且保持方向时接冲刺跑。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|Dodge|Run Transition", meta = (DisplayName = "允许闪避后接冲刺跑"))
	bool bAllowSprintAfterDodge = true;

	/** 保持移动时允许无敌结束后提前交给 RunLoop；关闭则沿用完整播放。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|Dodge|Run Transition", meta = (DisplayName = "允许提前接跑"))
	bool bAllowEarlyRunHandoff = true;

	/** 提前交接的表现混合时长，不改变动画资产的混合参数。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|Dodge|Run Transition", meta = (DisplayName = "提前接跑混合时长", ClampMin = "0.01"))
	float RunHandoffBlendTime = 0.08f;

	/** 八种起手方向的交接时间和脚步相位，方向顺序同八向 Montage。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|Dodge|Run Transition", meta = (DisplayName = "八向提前接跑配置"))
	TArray<FDodgeRunHandoffSettings> RunHandoffSettings;

	/** 前向闪避接跑动作；有方向起手直接播放，不先播放普通 Dodge。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|Dodge|Run Transition", meta = (DisplayName = "前向接跑过渡"))
	TSoftObjectPtr<UAnimMontage> DodgeToRunForwardMontage;

	/** 前右向闪避接跑过渡。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|Dodge|Run Transition", meta = (DisplayName = "前右向接跑过渡"))
	TSoftObjectPtr<UAnimMontage> DodgeToRunForwardRightMontage;

	/** 右向闪避接跑过渡。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|Dodge|Run Transition", meta = (DisplayName = "右向接跑过渡"))
	TSoftObjectPtr<UAnimMontage> DodgeToRunRightMontage;

	/** 后右向闪避接跑过渡。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|Dodge|Run Transition", meta = (DisplayName = "后右向接跑过渡"))
	TSoftObjectPtr<UAnimMontage> DodgeToRunBackRightMontage;

	/** 后向闪避接跑过渡。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|Dodge|Run Transition", meta = (DisplayName = "后向接跑过渡"))
	TSoftObjectPtr<UAnimMontage> DodgeToRunBackwardMontage;

	/** 后左向闪避接跑过渡。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|Dodge|Run Transition", meta = (DisplayName = "后左向接跑过渡"))
	TSoftObjectPtr<UAnimMontage> DodgeToRunBackLeftMontage;

	/** 左向闪避接跑过渡。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|Dodge|Run Transition", meta = (DisplayName = "左向接跑过渡"))
	TSoftObjectPtr<UAnimMontage> DodgeToRunLeftMontage;

	/** 前左向闪避接跑过渡。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|Dodge|Run Transition", meta = (DisplayName = "前左向接跑过渡"))
	TSoftObjectPtr<UAnimMontage> DodgeToRunForwardLeftMontage;

	/** 交接前松开方向只取消后续接跑，所选闪避仍完整播放。 */
	void NotifyMovementInputReleased();

	/** 闪避消耗的耐力值。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|Dodge", meta = (DisplayName = "闪避耐力消耗"))
	float StaminaCost = 15.f;

	/** 校验基础 GAS 条件，以及攻击中是否处于 DodgeCancel 窗口。 */
	virtual bool CanActivateAbility(
		const FGameplayAbilitySpecHandle Handle,
		const FGameplayAbilityActorInfo* ActorInfo,
		const FGameplayTagContainer* SourceTags = nullptr,
		const FGameplayTagContainer* TargetTags = nullptr,
		OUT FGameplayTagContainer* OptionalRelevantTags = nullptr) const override;

protected:
	/** 翻滚子类在支付自身成本后替换首击闪避；普通闪避保持原行为。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|Dodge", meta = (DisplayName = "允许替换进行中的闪避"))
	bool bReplaceActiveDodge = false;

	/** 收集八向闪避与接跑软引用 Montage 供授予时异步预加载。 */
	virtual void GatherPreloadMontagePaths(TArray<FSoftObjectPath>& OutPaths) const override;

	/** 校验资产、应用位移与耐力消耗，并启动闪避 Montage Task。 */
	virtual void ActivateAbility(
		const FGameplayAbilitySpecHandle Handle,
		const FGameplayAbilityActorInfo* ActorInfo,
		const FGameplayAbilityActivationInfo ActivationInfo,
		const FGameplayEventData* TriggerEventData) override;

	/** 基类统一收尾前置钩子：解除窗口监听、移除无敌标签并结束 Montage Task。 */
	virtual void OnEscapeAbilityEnd(
		const FGameplayAbilitySpecHandle Handle,
		const FGameplayAbilityActorInfo* ActorInfo,
		const FGameplayAbilityActivationInfo ActivationInfo,
		bool bReplicateEndAbility,
		bool bWasCancelled) override;

	/** 基类统一收尾后置钩子：归还闪避/翻滚标签后衔接冲刺跑。 */
	virtual void OnEscapeAbilityPostEnd(
		const FGameplayAbilitySpecHandle Handle,
		const FGameplayAbilityActorInfo* ActorInfo,
		const FGameplayAbilityActivationInfo ActivationInfo,
		bool bReplicateEndAbility,
		bool bWasCancelled) override;

private:
	/** 仅在本次 Montage 实例上推迟自动淡出，并按真实播放位置等待安全交接点。 */
	void InitializeRunHandoff(UAnimMontage* Montage);

	/** 核对 Ability、播放实例、无敌和移动条件，满足时将表现及生命周期交给跑步。 */
	void UpdateRunHandoff();

	/** 恢复本实例原有自动淡出配置，停止位置检查。 */
	void ClearRunHandoff();

	/** 检查当前耐力是否足够支付闪避成本；只读，不产生属性修改。 */
	bool HasSufficientStamina(const UEscapeAbilitySystemComponent* ASC) const;

	/** 按最后一帧世界移动输入相对角色朝向选择最近的八向 Montage。 */
	TSoftObjectPtr<UAnimMontage> SelectDirectionalDodgeMontage(const ACharacter* Character) const;

	/** 与普通闪避共用八向计算，选择完整的 Dodge_To_Run 动作。 */
	TSoftObjectPtr<UAnimMontage> SelectDirectionalRunTransition(const ACharacter* Character) const;

	/** 输入转角色局部方向，返回从前向开始顺时针排列的八向索引。 */
	int32 GetDodgeDirectionIndex(const ACharacter* Character) const;

	/** 获取实际世界方向输入，用于起手动作选择，不把 Root Motion 速度当作输入。 */
	FVector GetDodgeWorldInput(const ACharacter* Character) const;

	/** 先解绑回调，再结束当前 Montage Task 并停播自身持有的动作。 */
	void ClearMontageTask();

	/** 清理 ASC 委托和无敌标签，保证 Ability 中断时也能恢复状态。 */
	void UnbindCombatDelegates();

	/** 动作正常完成后结束 Ability；只有起手选中 Dodge_To_Run 才能请求冲刺跑。 */
	UFUNCTION()
	void HandleMontageCompleted();

	/** Montage 淡出回调；实际收尾交给完成或中断回调。 */
	UFUNCTION()
	void HandleMontageBlendOut();

	/** Montage 被打断时按取消状态结束 Ability。 */
	UFUNCTION()
	void HandleMontageInterrupted();

	/** Montage Task 被取消时按取消状态结束 Ability。 */
	UFUNCTION()
	void HandleMontageCancelled();

	/** DodgeIFrame 窗口开始时添加无敌状态。 */
	UFUNCTION()
	void HandleCombatWindowBegin(FGameplayTag WindowTag);

	/** DodgeIFrame 窗口结束时移除本 Ability 添加的无敌状态。 */
	UFUNCTION()
	void HandleCombatWindowEnd(FGameplayTag WindowTag);

	/** 当前闪避 Montage Task。 */
	UPROPERTY()
	TObjectPtr<UAbilityTask_PlayMontageAndWait> MontageTask;

	/** 是否由当前 Ability 添加了无敌标签，避免误删其他系统的同名标签。 */
	bool bAddedInvincibleTag = false;

	/** 本次收尾后置阶段是否应尝试接续冲刺跑。 */
	bool bPendingSprintAfterDodge = false;

	/** 收尾前捕获的冲刺组件弱引用，供归还标签后衔接冲刺使用。 */
	TWeakObjectPtr<USprintComponent> PendingSprintComp;

	/** 本次起手是否选择了完整 Dodge_To_Run，普通 Dodge 完成后不再追加其他 Montage。 */
	bool bUsingDodgeToRunMontage = false;

	/** 仅由正常完成或已通过校验的提前交接设置，中断或外部结束不得启动冲刺跑。 */
	bool bDodgeMontageCompleted = false;

	/** 本次 Dodge_To_Run 期间是否松开过方向；重新按方向不会恢复这次接跑请求。 */
	bool bDodgeRunInputReleased = false;

	/** 当前受监视的 Montage，防止其他 Montage 的回调触发提前交接。 */
	UPROPERTY(Transient)
	TObjectPtr<UAnimMontage> HandoffMontage;

	/** 起手时记录的播放实例 ID，重复播放同一个 Montage 也不能串用。 */
	int32 HandoffMontageInstanceId = INDEX_NONE;

	/** 本次起手八向索引，用于读取该动作对应的相位配置。 */
	int32 HandoffDirectionIndex = INDEX_NONE;

	/** 与最后一个无敌窗口结束取最大值后的实际交接时间。 */
	float EffectiveRunHandoffTime = 0.f;

	/** 本实例原有的自动淡出开关，结束或取消时恢复。 */
	bool bOriginalAutoBlendOut = true;

	/** 交接已主动停播，Task 清理不能再次用默认淡出覆盖本次混合时长。 */
	bool bRunHandoffCommitted = false;

	/** 仅本次闪避期间存在的位置检查计时器，结束和取消时清理。 */
	FTimerHandle RunHandoffTimer;
};
