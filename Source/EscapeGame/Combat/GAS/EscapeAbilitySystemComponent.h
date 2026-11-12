#pragma once

#include "CoreMinimal.h"
#include "AbilitySystemComponent.h"
#include "GameplayTagContainer.h"
#include "Combat/EscapeCombatType.h"
#include "EscapeAbilitySystemComponent.generated.h"

class USkeletalMeshComponent;
class UAnimSequenceBase;
class UInventoryComponent;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnEscapeCombatWindowChanged, FGameplayTag, WindowTag);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnEscapeCombatTraceRequested, FName, DamageSourceBone);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FOnEscapeMeleeDetectionWindow, USkeletalMeshComponent*, SourceMesh, UAnimSequenceBase*, Animation, int32, MontageInstanceId);

/** 单一喝药流程的提交接收接口；返回是否成功提交，接收者负责动作校验与去重。 */
DECLARE_DELEGATE_RetVal_ThreeParams(bool, FOnEscapePotionCommitRequested, USkeletalMeshComponent*, UAnimSequenceBase*, int32);

/** 旧 Trace 或 GAS Ability 完成一次命中后的统一结果载荷。 */
USTRUCT(BlueprintType)
struct ESCAPEGAME_API FEscapeCombatHitResolvedData
{
	GENERATED_BODY()

	/** 实际被命中的目标。 */
	UPROPERTY(BlueprintReadOnly, Category = "Combat|Hit")
	TObjectPtr<AActor> TargetActor = nullptr;

	/** 本次命中的动作标签。 */
	UPROPERTY(BlueprintReadOnly, Category = "Combat|Hit")
	FGameplayTag ActionTag;

	/** 伤害系统返回的实际结果。 */
	UPROPERTY(BlueprintReadOnly, Category = "Combat|Hit")
	FCombatDamageResult DamageResult;
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnEscapeCombatHitResolved, FEscapeCombatHitResolvedData, HitData);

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
	 * 对指定目标应用一次战斗数值 Effect。
	 * Damage、PostureDamage 和 StaminaCost 均为非负输入，0 表示不输出该属性。
	 * InstigatorActor 和 EffectCauserActor 可覆盖默认 Owner/Avatar，用于旧受击入口传递真实攻击来源。
	 * HitResult 可选保存真实接触到 Effect Context；为空时兼容既有调用。
	 */
	bool ApplyCombatEffectToTarget(
		UAbilitySystemComponent* TargetASC,
		float Damage,
		float PostureDamage,
		float StaminaCost,
		AActor* InstigatorActor = nullptr,
		AActor* EffectCauserActor = nullptr,
		const FHitResult* HitResult = nullptr);

	/** 对自身应用一次架势恢复 Effect，确保恢复经过 AttributeSet 的完整状态更新链。 */
	bool ApplyPostureRecoveryEffect(float RecoveryAmount);
	/** 对自身应用一次生命恢复 Effect，并通过 GAS 广播生命变化。 */
	bool ApplyHealthRecoveryEffect(float RecoveryAmount);

	/** 战斗窗口开始事件，Ability 可据此打开连招、闪避或弹反规则。 */
	UPROPERTY(BlueprintAssignable, Category = "Combat|Animation")
	FOnEscapeCombatWindowChanged OnCombatWindowBegin;

	/** 战斗窗口结束事件，Ability 可据此关闭对应的时间窗口。 */
	UPROPERTY(BlueprintAssignable, Category = "Combat|Animation")
	FOnEscapeCombatWindowChanged OnCombatWindowEnd;

	/** 攻击 Trace 请求事件，具体命中和伤害规则由 Ability 处理。 */
	UPROPERTY(BlueprintAssignable, Category = "Combat|Animation")
	FOnEscapeCombatTraceRequested OnCombatTraceRequested;

	/** 近战检测窗口开始；来源 Mesh、Montage 与实例号用于 Ability 校验及句柄映射。 */
	UPROPERTY(BlueprintAssignable, Category = "Combat|Animation")
	FOnEscapeMeleeDetectionWindow OnMeleeDetectionWindowBegin;

	/** 近战检测窗口结束；接收端只应关闭匹配 Montage 实例创建的攻击句柄。 */
	UPROPERTY(BlueprintAssignable, Category = "Combat|Animation")
	FOnEscapeMeleeDetectionWindow OnMeleeDetectionWindowEnd;

	/** 统一命中结果事件，玩家 Ability 可据此更新连招资格和反馈。 */
	UPROPERTY(BlueprintAssignable, Category = "Combat|Animation")
	FOnEscapeCombatHitResolved OnCombatHitResolved;

	/** 由 AnimNotifyState 报告战斗窗口开始。 */
	void BeginCombatWindow(const FGameplayTag& WindowTag);

	/** 由 AnimNotifyState 报告战斗窗口结束。 */
	void EndCombatWindow(const FGameplayTag& WindowTag);

	/** 由 AnimNotify 报告一次攻击判定请求。 */
	void NotifyAttackTrace(FName DamageSourceBone);

	/** 由近战窗口 Notify 转发带 Montage 实例身份的开始事件。 */
	void NotifyMeleeDetectionBegin(USkeletalMeshComponent* SourceMesh, UAnimSequenceBase* Animation, int32 MontageInstanceId);

	/** 由近战窗口 Notify 转发带 Montage 实例身份的结束事件。 */
	void NotifyMeleeDetectionEnd(USkeletalMeshComponent* SourceMesh, UAnimSequenceBase* Animation, int32 MontageInstanceId);

	/** 由战斗 Trace 或 Ability 报告一次已经完成的命中结果。 */
	void NotifyCombatHitResolved(const FEscapeCombatHitResolvedData& HitData);

	/** 注册当前激活的 Parry Ability，目标受击入口通过它尝试拦截攻击。 */
	void RegisterActiveParryAbility(class UEscapeParryAbility* ParryAbility);

	/** 注销指定 Parry Ability，防止 Ability 结束后残留引用。 */
	void UnregisterActiveParryAbility(class UEscapeParryAbility* ParryAbility);

	/** 尝试处理一次进入自身的攻击，返回 true 表示已成功弹反并应跳过原始伤害。 */
	bool TryHandleIncomingAttack(AActor* AttackerActor, const FGameplayTag& IncomingAttackTag);

	/** 注册当前激活的轻攻击 Ability，用于连招中的后续输入缓存。 */
	void RegisterActiveLightComboAbility(class UEscapeLightComboAbility* LightComboAbility);

	/** 注销指定轻攻击 Ability。 */
	void UnregisterActiveLightComboAbility(class UEscapeLightComboAbility* LightComboAbility);

	/** 将一次轻攻击输入转发给当前连招 Ability。 */
	void QueueLightComboInput();
	/** 无活动轻击，或第四段已到循环窗口时，才允许重击接管动画。 */
	bool CanStartPowerAttack() const;

	/** 将队列式连段窗口开始转给当前登记的轻击 Ability，由它校验播放实例。 */
	void NotifyComboWindowBegin(USkeletalMeshComponent* SourceMesh, UAnimSequenceBase* Animation, int32 MontageInstanceId);
	/** 将原窗口身份及自然到尾标记交给轻击 Ability，避免中断通知触发换段。 */
	void NotifyComboWindowEnd(USkeletalMeshComponent* SourceMesh, UAnimSequenceBase* Animation, int32 MontageInstanceId, bool bReachedEnd);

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

	/** 请求启动一项 Buff 动作；Buff Ability 从待执行上下文读取配置。 */
	bool StartBuffAction(class UItemAction_Boosting* BuffDefinition);
	/** 供 Buff Ability 在激活前校验是否存在待执行动作。 */
	bool HasPendingBuffAction() const;
	/** 消费待执行 Buff 配置并注册当前 Ability 与动作编号。 */
	bool ConsumePendingBuffAction(class UEscapeBuffAbility* Ability, class UItemAction_Boosting*& OutDefinition, int32& OutActionId);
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

private:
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
};
