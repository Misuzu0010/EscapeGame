#pragma once

#include "CoreMinimal.h"
#include "AbilitySystemComponent.h"
#include "GameplayTagContainer.h"
#include "Combat/CombatReactionTypes.h"
#include "Combat/EscapeCombatType.h"
#include "EscapeAbilitySystemComponent.generated.h"

class AController;
class USkeletalMeshComponent;
class UAnimSequenceBase;
class UCombatReactionProfileDataAsset;
class UInventoryComponent;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnEscapeCombatWindowChanged, FGameplayTag, WindowTag);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnEscapeCombatTraceRequested, FName, DamageSourceBone);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FOnEscapeMeleeDetectionWindow, USkeletalMeshComponent*, SourceMesh, UAnimSequenceBase*, Animation, int32, MontageInstanceId);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_FourParams(FOnEscapeMeleeDetectionChannelWindow, USkeletalMeshComponent*, SourceMesh, UAnimSequenceBase*, Animation, int32, MontageInstanceId, FName, HitboxChannelName);

/** 单一喝药流程的提交接收接口；返回是否成功提交，接收者负责动作校验与去重。 */
DECLARE_DELEGATE_RetVal_ThreeParams(bool, FOnEscapePotionCommitRequested, USkeletalMeshComponent*, UAnimSequenceBase*, int32);

/** 旧 Trace 或 GAS Ability 完成一次命中后的统一结果载荷。 */
USTRUCT(BlueprintType)
struct ESCAPEGAME_API FEscapeCombatHitResolvedData
{
	GENERATED_BODY()

	/** 实际被命中的目标。 */
	UPROPERTY(BlueprintReadOnly, Category = "Combat|Hit", meta = (DisplayName = "目标对象"))
	TObjectPtr<AActor> TargetActor = nullptr;

	/** 本次命中的动作标签。 */
	UPROPERTY(BlueprintReadOnly, Category = "Combat|Hit", meta = (DisplayName = "动作标签"))
	FGameplayTag ActionTag;

	/** 伤害系统返回的实际结果。 */
	UPROPERTY(BlueprintReadOnly, Category = "Combat|Hit", meta = (DisplayName = "伤害结算结果"))
	FCombatDamageResult DamageResult;
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnEscapeCombatHitResolved, FEscapeCombatHitResolvedData, HitData);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnEscapeParrySucceeded, AActor*, AttackerActor);

/**
 * 项目统一使用的 AbilitySystemComponent。
 * 该类只提供项目级初始化入口，不承载具体技能或伤害业务规则。
 */
UCLASS(ClassGroup = (Combat), meta = (BlueprintSpawnableComponent))
class ESCAPEGAME_API UEscapeAbilitySystemComponent : public UAbilitySystemComponent
{
	GENERATED_BODY()

public:
	UEscapeAbilitySystemComponent();

protected:
	/** ASC 退出世界时清理 PowerAttackReady 的过期计时器。 */
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

public:

	/** 初始化 GAS 所需的 OwnerActor 与 AvatarActor 信息。 */
	void InitializeAbilityActorInfo(AActor* InOwnerActor, AActor* InAvatarActor);

	/**
	 * 从攻击者 ASC 向目标提交动作倍率，由 ExecutionCalculation 读取双方属性集。
	 * 三项输入均非负；倍率为 0 时只修改架势或耐力。
	 * 不接受基础伤害或攻击力覆盖值，装备与 Buff 必须修改属性集。
	 */
	bool ApplyAttackEffectToTarget(
		UAbilitySystemComponent* TargetASC,
		float DamageMultiplier,
		float PostureDamage,
		float StaminaCost,
		AActor* EffectCauserActor = nullptr,
		const FHitResult* HitResult = nullptr);

	/** 处决暂时保留现有专用伤害规则，禁止普通攻击使用此入口。 */
	bool ApplyExecutionDamageToTarget(UAbilitySystemComponent* TargetASC, float ExecutionDamage);

	/** 对自身应用一次架势恢复 Effect，确保恢复经过 AttributeSet 的完整状态更新链。 */
	bool ApplyPostureRecoveryEffect(float RecoveryAmount);
	/** 对自身应用一次生命恢复 Effect，并通过 GAS 广播生命变化。 */
	bool ApplyHealthRecoveryEffect(float RecoveryAmount);
	/** 通过独立 UEscapeStaminaCostEffect 扣除自身耐力（正数输入），不受 State.Status.Invincible 无敌门禁拦截。 */
	bool ConsumeStamina(float StaminaCost);
	/** 通过 GAS 修改耐力，属性集统一处理范围约束及界面通知。 */
	bool ApplyStaminaChange(float Delta);
	/** 通过 GAS 修改最大耐力，属性集负责同步收缩当前值。 */
	bool ApplyMaxStaminaChange(float Delta);

	/** 战斗窗口开始事件，Ability 可据此打开连招、闪避或弹反规则。 */
	UPROPERTY(BlueprintAssignable, Category = "Combat|Animation", meta = (DisplayName = "战斗窗口开始事件"))
	FOnEscapeCombatWindowChanged OnCombatWindowBegin;

	/** 战斗窗口结束事件，Ability 可据此关闭对应的时间窗口。 */
	UPROPERTY(BlueprintAssignable, Category = "Combat|Animation", meta = (DisplayName = "战斗窗口结束事件"))
	FOnEscapeCombatWindowChanged OnCombatWindowEnd;

	/** 攻击 Trace 请求事件，具体命中和伤害规则由 Ability 处理。 */
	UPROPERTY(BlueprintAssignable, Category = "Combat|Animation", meta = (DisplayName = "攻击检测请求事件"))
	FOnEscapeCombatTraceRequested OnCombatTraceRequested;

	/** 近战检测窗口开始；来源 Mesh、Montage 与实例号用于 Ability 校验及句柄映射。 */
	UPROPERTY(BlueprintAssignable, Category = "Combat|Animation", meta = (DisplayName = "近战检测窗口开始事件"))
	FOnEscapeMeleeDetectionWindow OnMeleeDetectionWindowBegin;

	/** 近战检测窗口结束；接收端只应关闭匹配 Montage 实例创建的攻击句柄。 */
	UPROPERTY(BlueprintAssignable, Category = "Combat|Animation", meta = (DisplayName = "近战检测窗口结束事件"))
	FOnEscapeMeleeDetectionWindow OnMeleeDetectionWindowEnd;

	/** 近战分部位检测窗口开始；额外携带 ANS_MeleeWeaponDetection.HitboxChannelName，供多部位 Boss/能力按部位激活。 */
	UPROPERTY(BlueprintAssignable, Category = "Combat|Animation", meta = (DisplayName = "近战分部位检测窗口开始事件"))
	FOnEscapeMeleeDetectionChannelWindow OnMeleeDetectionChannelWindowBegin;

	/** 近战分部位检测窗口结束；接收端按 (MontageInstanceId, HitboxChannelName) 精确关闭对应部位窗口。 */
	UPROPERTY(BlueprintAssignable, Category = "Combat|Animation", meta = (DisplayName = "近战分部位检测窗口结束事件"))
	FOnEscapeMeleeDetectionChannelWindow OnMeleeDetectionChannelWindowEnd;

	/** 统一命中结果事件，玩家 Ability 可据此更新连招资格和反馈。 */
	UPROPERTY(BlueprintAssignable, Category = "Combat|Animation", meta = (DisplayName = "战斗命中结算事件"))
	FOnEscapeCombatHitResolved OnCombatHitResolved;

	/** 已成功拦截来袭攻击；与弹反按键和判定窗口事件区分。 */
	UPROPERTY(BlueprintAssignable, Category = "Combat|Feedback", meta = (DisplayName = "弹反成功事件"))
	FOnEscapeParrySucceeded OnParrySucceeded;

	/** 由 AnimNotifyState 报告战斗窗口开始。 */
	void BeginCombatWindow(const FGameplayTag& WindowTag);

	/** 由 AnimNotifyState 报告战斗窗口结束。 */
	void EndCombatWindow(const FGameplayTag& WindowTag);

	/** 由 AnimNotify 报告一次攻击判定请求。 */
	void NotifyAttackTrace(FName DamageSourceBone);

	/** 由近战窗口 Notify 转发带 Montage 实例身份与可选部位标识的开始事件。 */
	void NotifyMeleeDetectionBegin(USkeletalMeshComponent* SourceMesh, UAnimSequenceBase* Animation, int32 MontageInstanceId, FName HitboxChannelName = NAME_None);

	/** 由近战窗口 Notify 转发带 Montage 实例身份与可选部位标识的结束事件。 */
	void NotifyMeleeDetectionEnd(USkeletalMeshComponent* SourceMesh, UAnimSequenceBase* Animation, int32 MontageInstanceId, FName HitboxChannelName = NAME_None);

	/** 由战斗 Trace 或 Ability 报告一次已经完成的命中结果。 */
	void NotifyCombatHitResolved(const FEscapeCombatHitResolvedData& HitData);

	/** 注册当前激活的 Parry Ability，目标受击入口通过它尝试拦截攻击。 */
	void RegisterActiveParryAbility(class UEscapeParryAbility* ParryAbility);

	/** 注销指定 Parry Ability，防止 Ability 结束后残留引用。 */
	void UnregisterActiveParryAbility(class UEscapeParryAbility* ParryAbility);

	/** 尝试处理一次进入自身的攻击，返回 true 表示已成功弹反并应跳过原始伤害。 */
	bool TryHandleIncomingAttack(AActor* AttackerActor, const FGameplayTag& IncomingAttackTag);

	/** 注册当前激活的轻攻击 Ability，用于转发连招中的后续输入。 */
	void RegisterActiveLightComboAbility(class UEscapeLightComboAbility* LightComboAbility);

	/** 注销指定轻攻击 Ability。 */
	void UnregisterActiveLightComboAbility(class UEscapeLightComboAbility* LightComboAbility);

	/** 将一次轻攻击输入转发给当前连招 Ability，返回 true 表示成功推进至下一连招段。 */
	bool HandleLightComboInput();
	/** 无活动轻击，或第四段已到重击出口时，允许重击接管动画。 */
	bool CanStartPowerAttack() const;

	/** 将队列式连段窗口开始转给当前登记的轻击 Ability，由它校验播放实例。 */
	void NotifyComboWindowBegin(USkeletalMeshComponent* SourceMesh, UAnimSequenceBase* Animation, int32 MontageInstanceId);
	/** 转发原窗口身份，由轻击 Ability 关闭匹配窗口。 */
	void NotifyComboWindowEnd(USkeletalMeshComponent* SourceMesh, UAnimSequenceBase* Animation, int32 MontageInstanceId);

	/** 授予一次性 PowerAttackReady，并在 DurationSeconds 后自动失效。 */
	void GrantPowerAttackReady(float DurationSeconds);

	/** 清理当前 PowerAttackReady 资格及其过期计时器。 */
	void ClearPowerAttackReady();

	/** 设置待激活处决 Ability 使用的锁定目标。 */
	void SetPendingExecutionTarget(AActor* TargetActor);

	/** 读取并消费待激活处决目标，避免目标引用跨输入残留。 */
	AActor* ConsumePendingExecutionTarget();

	/** 为处决双方占用战斗入口；已被其他处决占用时拒绝。 */
	bool TryReserveExecution(class UEscapeExecutionAbility* ExecutionAbility);
	/** 仅由当前处决释放占用及其战斗 Ability 阻止计数。 */
	void ReleaseExecution(class UEscapeExecutionAbility* ExecutionAbility);
	/** 查询自身是否参与处决，供旧战斗入口和阶段流程避让。 */
	bool IsExecutionLocked() const;
	/** 专用动画 Notify 转发；由处决 Ability 校验来源并单次结算。 */
	void NotifyExecutionHit(class USkeletalMeshComponent* SourceMesh, class UAnimSequenceBase* Animation);

	/** 请求启动一项 Buff 动作；若来自背包物品则一并透传背包与预留编号参与原子提交/取消事务。 */
	bool StartBuffAction(
		class UItemAction_Boosting* BuffDefinition,
		UInventoryComponent* Inventory = nullptr,
		const FGuid& ReservationId = FGuid());
	/** 供 Buff Ability 在激活前校验是否存在待执行动作。 */
	bool HasPendingBuffAction() const;
	/** 消费待执行 Buff 配置（及可选背包预留）并注册当前 Ability 与动作编号。 */
	bool ConsumePendingBuffAction(
		class UEscapeBuffAbility* Ability,
		class UItemAction_Boosting*& OutDefinition,
		int32& OutActionId,
		UInventoryComponent*& OutInventory,
		FGuid& OutReservationId);
	/** 将单次 Buff Notify 转发给当前动作 Ability。 */
	bool NotifyBuffCommit(class USkeletalMeshComponent* SourceMesh, class UAnimSequenceBase* Animation, int32 MontageInstanceId);
	/** 仅允许当前动作 Ability 清除对应的活动 Buff 上下文。 */
	void FinishBuffAction(class UEscapeBuffAbility* Ability, int32 ActionId);

	/** 当前喝药流程用 BindUObject 绑定，取消或结束时解除；不使用多播避免重复消费。 */
	FOnEscapePotionCommitRequested OnPotionCommitRequested;
	/** 转发带来源和实例编号的喝药 Notify；尚未绑定流程时拒绝，不应用药效。 */
	bool NotifyPotionCommit(class USkeletalMeshComponent* SourceMesh, class UAnimSequenceBase* Animation, int32 MontageInstanceId);
	/** 保存单个预留动作并尝试激活喝药 Ability。 */
	bool StartPotionAction(UInventoryComponent* Inventory, const FGuid& ReservationId);
	/** 喝药 Ability 消费待执行预留并获得唯一活动所有权。 */
	bool ConsumePendingPotionAction(class UEscapeDrinkPotionAbility* Ability, UInventoryComponent*& OutInventory, FGuid& OutReservationId);
	/** 仅由拥有该预留的 Ability 清除喝药动作上下文。 */
	void FinishPotionAction(class UEscapeDrinkPotionAbility* Ability, const FGuid& ReservationId);

	/** 绑定/替换该角色使用的受击与控制反应数据资产（玩家、敌人与 Boss 共用同一套 GAS 被动能力）。 */
	void SetReactionProfile(UCombatReactionProfileDataAsset* InProfile) { ReactionProfile = InProfile; }
	/** 读取当前绑定的受击与控制反应数据资产。 */
	UCombatReactionProfileDataAsset* GetReactionProfile() const { return ReactionProfile.Get(); }

	// ==========================================
	// 被动受击 / 破势 / 眩晕 / 倒地 / 死亡 GAS 统一运行时
	// ==========================================

	/** 兼容旧监听者的受击结算通知。 */
	UPROPERTY(BlueprintAssignable, Category = "Combat|Hit Reaction", meta = (DisplayName = "受击反应请求事件"))
	FOnDamageReactionRequested OnDamageReactionRequested;

	/** 受击结算后的统一状态/动画选择结果（供调试 HUD 与外围反馈监听）。 */
	UPROPERTY(BlueprintAssignable, Category = "Combat|Hit Reaction", meta = (DisplayName = "受击反应选择完成事件"))
	FOnDamageReactionSelected OnDamageReactionSelected;

	/** 幂等授予 4 个内置 C++ 被动反应能力（HitReact / Stun / KnockDown / Death）并绑定延迟死亡锁监听。 */
	void EnsurePassiveReactionAbilitiesGranted();

	/** 统一受击反应路由器：评估单调优先级与架势滞回，经 GAS GameplayEvent 激活对应被动反应 Ability。 */
	UFUNCTION(BlueprintCallable, Category = "Combat|Hit Reaction")
	void DispatchDamageReaction(const FCombatDamageContext& DamageContext, const FCombatDamageResult& DamageResult);

	/** 申请独立眩晕（仅当 Duration 为有限正数时生效，唯一授予 State.Debuff.Stun）。 */
	UFUNCTION(BlueprintCallable, Category = "Combat|Hit Reaction")
	bool ApplyStunReaction(float Duration, bool bNotifyArbiter = true);

	/** 申请死亡结算；若持有 State.Lock.DeathDeferred 则自动挂起，待解锁瞬间立刻触发 UEscapeDeathAbility。 */
	UFUNCTION(BlueprintCallable, Category = "Combat|Hit Reaction")
	void RequestDeathReaction(bool bNotifyArbiter = true);

	/** 供 Arbiter 在直接进入被动态（如脚本或单元测试入口）时激活对应 GAS 被动能力（不回环调用 Arbiter）。 */
	bool TriggerPassiveReactionAbilityFromArbiter(EDamageReactionType ReactionType, float OptionalStunDuration = 1.0f);

	/** 取消当前受击硬直能力（供闪避/翻滚从 HitReact 脱出时调用，自动清理标签/计时器/移动锁）。 */
	void CancelPassiveHitReactAbility();

	/** 取消当前所有非死亡被动反应能力（供处决受害者接管时清理 HitReact/Stun/KnockDown）。 */
	void CancelPassiveReactionAbilities();

	/** 复活/遭遇重置时移除 GE_Dead、取消全部被动反应、恢复 MOVE_Walking 并重臂架势阈值。 */
	UFUNCTION(BlueprintCallable, Category = "Combat|State")
	void ResetPassiveReactionsForRespawn();

	/** 查询是否已完成真实死亡物理停机与输入锁定。 */
	bool IsDeathApplied() const { return bDeathApplied; }
	/** 由 UEscapeDeathAbility 内部写入死亡停机幂等标志。 */
	void MarkDeathApplied(bool bApplied) { bDeathApplied = bApplied; }
	/** 查询当前死亡周期是否已播放过死亡蒙太奇（防止重复受击重播）。 */
	bool HasDeathMontagePlayed() const { return bDeathMontagePlayed; }
	/** 标记当前死亡周期已播放死亡蒙太奇。 */
	void MarkDeathMontagePlayed(bool bPlayed) { bDeathMontagePlayed = bPlayed; }
	/** 查询并管理 Infinite UEscapeDeadEffect 句柄（保证 Action.State.Dead 唯一归属 GAS）。 */
	bool HasActiveDeathEffect() const { return ActiveDeathEffectHandle.IsValid(); }
	void SetActiveDeathEffectHandle(FActiveGameplayEffectHandle Handle) { ActiveDeathEffectHandle = Handle; }

	/** 按来源名称引用计数锁定角色移动输入（0->1 加锁，不覆写对话/处决锁）。 */
	void AcquireHardControlMoveLock(FName Reason);
	/** 按来源名称释放角色移动输入锁（1->0 解锁，严格归还至加锁时的同一个 Controller）。 */
	void ReleaseHardControlMoveLock(FName Reason);
	/** 释放本 ASC 持有的全部硬控移动输入锁。 */
	void ClearAllHardControlMoveLocks();

private:
	/** 统一创建瞬时 Effect；普通攻击只传倍率，处决单独传暂存的专用伤害。 */
	bool SubmitCombatAttributeEffect(UAbilitySystemComponent* TargetASC, float DamageMultiplier,
		float PostureDamage, float StaminaCost, float ExecutionDamage,
		AActor* EffectCauserActor = nullptr, const FHitResult* HitResult = nullptr);

	/** 当前占用自身的处决 Ability；双方 ASC 均指向同一实例。 */
	UPROPERTY(Transient)
	TObjectPtr<class UEscapeExecutionAbility> ActiveExecutionAbility;

	/** 当前激活的 Parry Ability；同一时间只允许一个弹反窗口。 */
	UPROPERTY(Transient)
	TObjectPtr<class UEscapeParryAbility> ActiveParryAbility;

	/** 当前激活的轻攻击 Ability；用于处理连招段之间的输入缓存。 */
	UPROPERTY(Transient)
	TObjectPtr<class UEscapeLightComboAbility> ActiveLightComboAbility;

	/** 等待 ExecutionAbility 消费的锁定目标。 */
	UPROPERTY(Transient)
	TObjectPtr<AActor> PendingExecutionTarget;

	/** PowerAttackReady 自动失效计时器。 */
	FTimerHandle PowerAttackReadyTimerHandle;

	/** 等待 Buff Ability 消费的 Buff 配置。 */
	UPROPERTY(Transient)
	TObjectPtr<class UItemAction_Boosting> PendingBuffDefinition;

	/** 等待 Buff Ability 消费的背包组件弱引用（非背包直接触发时为空）。 */
	TWeakObjectPtr<UInventoryComponent> PendingBuffInventory;

	/** 等待 Buff Ability 消费的背包预留编号（非背包直接触发时无效）。 */
	FGuid PendingBuffReservationId;

	/** 当前占用 Buff 动作入口的 Ability。 */
	UPROPERTY(Transient)
	TObjectPtr<class UEscapeBuffAbility> ActiveBuffAbility;

	/** 待执行 Buff 动作的唯一运行时编号。 */
	int32 PendingBuffActionId = INDEX_NONE;

	/** 当前活动 Buff 动作的唯一运行时编号。 */
	int32 ActiveBuffActionId = INDEX_NONE;

	/** 分配给下一次 Buff 动作的运行时编号计数。 */
	int32 NextBuffActionId = 0;

	/** 等待喝药 Ability 消费的背包与稳定预留编号。 */
	TWeakObjectPtr<UInventoryComponent> PendingPotionInventory;
	FGuid PendingPotionReservationId;

	/** 当前占用喝药入口的 Ability 与预留编号。 */
	UPROPERTY(Transient)
	TObjectPtr<class UEscapeDrinkPotionAbility> ActivePotionAbility;
	FGuid ActivePotionReservationId;

	/** 监听 State.Lock.DeathDeferred 标签移除，解锁瞬间结算被延迟的死亡。 */
	void HandleDeathDeferredTagChanged(const FGameplayTag Tag, int32 NewCount);

	/** 当前角色绑定的被动受击/破势/倒地/死亡配置数据资产。 */
	UPROPERTY(Transient)
	TObjectPtr<UCombatReactionProfileDataAsset> ReactionProfile;

	/** 是否已授予 4 个内置被动反应能力。 */
	bool bPassiveReactionAbilitiesGranted = false;
	/** 是否已完成真实物理死亡停机与输入锁。 */
	bool bDeathApplied = false;
	/** 当前死亡周期是否已播放过死亡蒙太奇。 */
	bool bDeathMontagePlayed = false;
	/** 是否存在被 State.Lock.DeathDeferred 暂缓的死亡请求。 */
	bool bDeathPending = false;
	/** 死亡发生时目标是否正处于倒地上下文（用于同帧后续 RequestDamageReaction 选择倒地死亡蒙太奇）。 */
	bool bPendingKnockDownDeathContext = false;
	/** Infinite UEscapeDeadEffect 活跃句柄。 */
	FActiveGameplayEffectHandle ActiveDeathEffectHandle;
	/** 延迟死亡锁标签事件监听句柄。 */
	FDelegateHandle DeathDeferredTagDelegateHandle;

	/** 硬控移动输入锁原因集合与对应 Controller 弱引用。 */
	TSet<FName> HardControlMoveLockReasons;
	TWeakObjectPtr<AController> HardControlMoveLockController;
};
