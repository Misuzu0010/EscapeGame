#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "CombatPostureRecoveryComponent.generated.h"

class UCombatReactionProfileDataAsset;
class UEscapeAbilitySystemComponent;
struct FOnAttributeChangeData;

/**
 * GAS Posture 延迟恢复组件。
 * 组件缓存宿主 ASC，使用 ApplyModToAttribute 无分配写回架势并在死亡/满值时立即停表。
 */
UCLASS(ClassGroup = (Combat), meta = (BlueprintSpawnableComponent))
class ESCAPEGAME_API UCombatPostureRecoveryComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UCombatPostureRecoveryComponent();

	/** 最近一次受到架势伤害后等待恢复的时间，单位为秒。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat|Posture", meta = (ClampMin = "0.0", DisplayName = "架势恢复延迟"))
	float RecoveryDelay = 2.0f;

	/** 恢复速度，单位为每秒架势点。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat|Posture", meta = (ClampMin = "0.0", DisplayName = "每秒架势恢复"))
	float RecoveryRate = 25.0f;

	/** 通知组件目标刚受到架势伤害，刷新恢复延迟；目标死亡时立即停止全部恢复计时器。 */
	void NotifyPostureDamaged();

	/** 处决期间暂停计时器，恢复时继续剩余等待时间。 */
	void SetRecoveryPaused(bool bPaused);
	/** 按来源名称追加恢复暂停锁（与处决等其他来源互不覆盖，幂等安全）。 */
	void AddRecoveryPauseReason(FName Reason);
	/** 移除指定来源的恢复暂停锁；仅当全部暂停来源清空时恢复计时器。 */
	void RemoveRecoveryPauseReason(FName Reason);
	/** 主动清空全部架势恢复计时器（用于倒地起身回满架势等场景）。 */
	void ResetRecoveryTimers();
	/** 查询已有暂停状态，避免处决结束时解除其他来源的暂停。 */
	bool IsRecoveryPaused() const { return bRecoveryPaused || PauseReasons.Num() > 0; }

	// ==========================================
	// 破势与倒地架势滞回状态机（取代旧 StateMachineComponent 滞回追踪）
	// ==========================================

	/** 确保已订阅 ASC 的 Posture 属性变更委托；首次绑定支持传入受击前架势覆盖值，避免懒绑定误初始化。 */
	void EnsurePostureThresholdDelegateBound(const UCombatReactionProfileDataAsset* Profile, float InitialPostureOverride = -1.f);
	/** 查询当前轮次 HitBreak 是否已触发过（须严格高于 HitBreakThreshold 后才重臂）。 */
	bool IsHitBreakTriggered() const { return bHitBreakTriggered; }
	/** 标记当前轮次 HitBreak 已触发。 */
	void MarkHitBreakTriggered() { bHitBreakTriggered = true; }
	/** 清除 HitBreak 触发标记（用于架势严格高于阈值时的显式同步）。 */
	void ClearHitBreakTriggered() { bHitBreakTriggered = false; }
	/** 查询当前是否拥有倒地资格（须严格高于 KnockDownRearmThreshold 后才重臂）。 */
	bool IsKnockDownArmed() const { return bKnockDownArmed; }
	/** 消耗当前轮次倒地资格。 */
	void DisarmKnockDown() { bKnockDownArmed = false; }
	/** 复活/重置时恢复默认滞回状态并清除暂停原因。 */
	void ResetReactionThresholds();

protected:
	virtual void BeginPlay() override;
	/** 组件退出世界时清理恢复延迟、周期恢复计时器及架势属性委托。 */
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	/** 延迟缓存并解析宿主项目 ASC，避免周期恢复重复遍历组件数组。 */
	UEscapeAbilitySystemComponent* ResolveOwnerASC();
	/** 清理全部架势恢复计时器。 */
	void ClearRecoveryTimers();
	/** 按当前聚合暂停状态同步暂停或恢复活跃计时器。 */
	void RefreshTimerPauseState();
	/** 延迟结束后启动固定频率的架势恢复。 */
	void BeginRecovery();
	/** 执行一次架势恢复步进，并在死亡、回满或不可恢复时立即停表。 */
	void RecoverPosture();

	/** 监听 GAS Posture 变更，严格按 > Threshold 规则重臂 HitBreak 与 KnockDown。 */
	void HandlePostureAttributeChanged(const FOnAttributeChangeData& ChangeData);
	/** 安全解绑 Posture 属性变更委托。 */
	void UnbindPostureThresholdDelegate();

	/** 缓存的宿主项目 ASC 弱引用。 */
	TWeakObjectPtr<UEscapeAbilitySystemComponent> CachedASC;

	/** 当前轮次 HitBreak 是否已触发（架势严格高于 HitBreakThreshold 后重置为 false）。 */
	bool bHitBreakTriggered = false;
	/** 当前是否已装备倒地资格（架势归零消耗后，须严格高于 KnockDownRearmThreshold 才重置为 true）。 */
	bool bKnockDownArmed = true;
	/** 已绑定架势属性委托的 ASC 弱引用与句柄。 */
	TWeakObjectPtr<UEscapeAbilitySystemComponent> BoundThresholdASC;
	FDelegateHandle PostureThresholdDelegateHandle;

	/** 是否暂停架势恢复；新受击创建的计时器也遵守该状态。 */
	bool bRecoveryPaused = false;
	/** 命名暂停原因集合（如 KnockDown），避免与外部 SetRecoveryPaused 互相误解封。 */
	TSet<FName> PauseReasons;

	/** 从最近一次架势受击到允许恢复之间的延迟计时器。 */
	FTimerHandle RecoveryDelayTimerHandle;
	/** 架势恢复阶段的周期性更新计时器。 */
	FTimerHandle RecoveryTimerHandle;
};
