#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "AI/Boss/BossCombatTypes.h"
#include "Combat/CombatReactionTypes.h"
#include "GameplayTagContainer.h"
#include "BossTacticalBrainComponent.generated.h"

class AAIController;
class ACharacter;
class UBossCombatProfile;
class UCombatActionArbiterComponent;
class UEscapeAbilitySystemComponent;
class UEscapeAttributeSet;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnBossTacticalMoveSelected, FName, MoveId);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnBossReactiveCounterTriggered, FName, RuleName, FName, CounterMoveId);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnBossBrainPhaseChanged, int32, NewPhase);

/**
 * Boss 战术决策大脑组件（对标《艾尔登法环》Layer 2 + Layer 3 AI 运行时与加权选招管线）。
 * 职责边界：
 * 1. 管理招式冷却降权表（SetCoolTime）、连续使用防复读、玩家公开状态读指令（含拟人延迟与独立冷却）；
 * 2. 负责加权选招、招中动态派生裁决（Window.AI.ComboBranch）与招后对峙节奏（afterActOdds）；
 * 3. 与下层 4 层 FSM（CombatActionArbiterComponent）严格解耦：不直接写入 EMasterCombatState，
 *    通过订阅 OnPassivePreempted 实现受击/弹反/处决后的自动 Replan；
 * 4. 既兼容 CombatEncounterDirector 外部驱动转阶段，也支持独立摆放 Boss 时按血量阈值自触发 Phase 3。
 */
UCLASS(ClassGroup = (Combat), meta = (BlueprintSpawnableComponent))
class ESCAPEGAME_API UBossTacticalBrainComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UBossTacticalBrainComponent();

	virtual void OnRegister() override;
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void OnUnregister() override;

	/** Boss 招式、读指令与节奏的数据驱动配置档案。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Boss|Brain", meta = (DisplayName = "Boss战斗配置档案"))
	TObjectPtr<UBossCombatProfile> CombatProfile;

	/** 当前所处 Boss 战斗阶段（2=基础阶段，3=狂暴阶段）。 */
	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Category = "Boss|Brain", meta = (DisplayName = "当前战斗阶段"))
	int32 CurrentPhase = 2;

	/** 无外部遭遇导演接管时，允许大脑按 CombatProfile 血量阈值自动触发三阶段。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Boss|Brain", meta = (DisplayName = "允许独立自触发三阶段"))
	bool bAllowAutonomousPhase3 = true;

	/** 调试用：强制下一次选招使用指定招式 ID（对标法环 DbgSetForceActIdx）。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Boss|Debug", meta = (DisplayName = "调试强制下一招式ID"))
	FName DebugForcedMoveId = NAME_None;

	/** 当大脑选定下一招时广播。 */
	UPROPERTY(BlueprintAssignable, Category = "Boss|Events")
	FOnBossTacticalMoveSelected OnMoveSelected;

	/** 当读指令规则命中并锁定惩罚招时广播。 */
	UPROPERTY(BlueprintAssignable, Category = "Boss|Events")
	FOnBossReactiveCounterTriggered OnReactiveCounterTriggered;

	/** 当 Boss 战斗阶段切换时广播。 */
	UPROPERTY(BlueprintAssignable, Category = "Boss|Events")
	FOnBossBrainPhaseChanged OnPhaseChanged;

	/** 注入确定性随机种子（用于单元测试与复现特定抽招序列）。 */
	UFUNCTION(BlueprintCallable, Category = "Boss|Brain")
	void SetRandomSeed(int32 Seed);

	/**
	 * 推进一次战术感知步进：更新冷却计时、读指令状态持续时长与独立规则冷却、对峙倒计时及自主转阶段检查。
	 * 由 BTService_BossTacticalEval 低频调用，也可在无头自动化测试中单步驱动。
	 */
	UFUNCTION(BlueprintCallable, Category = "Boss|Brain")
	void TickTacticalPerception(float DeltaSeconds, AActor* TargetActor);

	/**
	 * 按“读指令惩罚优先 → 阶段/距离/夹角过滤 → SetCoolTime 降权与防连放 → 累计权重抽签”选出下一招。
	 * 选中后写入 PlannedMoveId 并返回是否成功选出有效招式。
	 */
	UFUNCTION(BlueprintCallable, Category = "Boss|Brain")
	bool SelectNextMove(AActor* TargetActor, float TargetDistance, float SignedAngleDeg, FName& OutSelectedMoveId);

	/**
	 * 招中 Window.AI.ComboBranch 开启时调用：根据实时距离、夹角与目标公开状态决定无缝派生哪一招。
	 * 返回 NAME_None 表示本次收招不派生。
	 */
	UFUNCTION(BlueprintCallable, Category = "Boss|Brain")
	FName EvaluateComboBranch(FName CurrentMoveId, AActor* TargetActor);

	/** 在 Ability 实际启动招式时记录冷却复位与连续释放计数。 */
	UFUNCTION(BlueprintCallable, Category = "Boss|Brain")
	void NotifyMoveStarted(FName MoveId);

	/** 在 Ability 结束或取消时清空活跃执行态，并按 afterActOdds 裁决是否进入对峙喘息期。 */
	UFUNCTION(BlueprintCallable, Category = "Boss|Brain")
	void NotifyMoveFinished(FName MoveId, bool bWasCancelled);

	/** 清空当前预选与反制计划（用于被动受击/弹反/处决打断或目标丢失后的 Replan）。 */
	UFUNCTION(BlueprintCallable, Category = "Boss|Brain")
	void ClearPlannedMove(bool bAlsoClearReactiveCounter = false);

	/** 结束当前对峙绕行倒计时（用于对峙任务正常结束或被读指令抢占）。 */
	UFUNCTION(BlueprintCallable, Category = "Boss|Brain")
	void ClearStrafeState();

	/** 由 CombatEncounterDirector 外部通知进入指定阶段，同步大脑阶段与转阶段吼叫演出。 */
	UFUNCTION(BlueprintCallable, Category = "Boss|Brain")
	void NotifyExternalPhaseTransition(int32 NewPhase, bool bPlayTransitionMontage = true);

	/** 由 CombatEncounterDirector 外部通知转阶段演出结束，复位战术意图并平滑淡出残留转场蒙太奇。 */
	UFUNCTION(BlueprintCallable, Category = "Boss|Brain")
	void FinishExternalPhaseTransition(bool bStopTransitionMontage = true);

	/** 返回当前计划执行的招式定义；无计划时返回 nullptr。 */
	const FBossMoveDefinition* GetPlannedMoveDefinition() const;

	/** 按 ID 从当前配置档案查找招式定义。 */
	const FBossMoveDefinition* FindMoveDefinition(FName MoveId) const;

	/** 查询当前计划招式 ID（优先返回已锁定的读指令反制招）。 */
	UFUNCTION(BlueprintPure, Category = "Boss|Brain")
	FName GetPlannedMoveId() const { return !PendingCounterMoveId.IsNone() ? PendingCounterMoveId : PlannedMoveId; }

	/** 当前是否存在已选定的待执行招式（含读指令反制招）。 */
	UFUNCTION(BlueprintPure, Category = "Boss|Brain")
	bool HasPlannedMove() const { return !GetPlannedMoveId().IsNone(); }

	/** 当前是否存在尚未消费的读指令紧急惩罚招。 */
	UFUNCTION(BlueprintPure, Category = "Boss|Brain")
	bool HasReactiveCounter() const { return !PendingCounterMoveId.IsNone(); }

	/** 当前是否处于招后对峙绕行喘息期。 */
	UFUNCTION(BlueprintPure, Category = "Boss|Brain")
	bool ShouldStrafe() const { return StrafeRemainingSeconds > 0.f && PendingCounterMoveId.IsNone(); }

	/** 查询当前对峙剩余秒数。 */
	UFUNCTION(BlueprintPure, Category = "Boss|Brain")
	float GetStrafeRemainingSeconds() const { return StrafeRemainingSeconds; }

	/** 查询当前上层战术意图。 */
	UFUNCTION(BlueprintPure, Category = "Boss|Brain")
	EBossTacticalIntent GetTacticalIntent() const { return CurrentIntent; }

	/** 设置当前上层战术意图（供 BT 节点同步调试观察）。 */
	void SetTacticalIntent(EBossTacticalIntent NewIntent) { CurrentIntent = NewIntent; }

	/** 查询当前 Boss 是否正在执行自主转阶段过渡演出。 */
	UFUNCTION(BlueprintPure, Category = "Boss|Brain")
	bool IsInPhaseTransition() const { return bInAutonomousPhaseTransition; }

	/** 查询指定招式距离上次释放已经经过的秒数；从未释放过返回极大值。 */
	UFUNCTION(BlueprintPure, Category = "Boss|Brain")
	float GetMoveElapsedSinceUse(FName MoveId) const;

	/** 查询指定招式当前实际生效的冷却时长（三阶段自动乘以冷却倍率）。 */
	UFUNCTION(BlueprintPure, Category = "Boss|Brain")
	float GetEffectiveMoveCooldown(const FBossMoveDefinition& Move) const;

	/** 评估目标当前是否满足某项公开状态观察触发器（纯只读查询，不访问任何输入组件）。 */
	static bool DoesTargetMatchObservationTrigger(
		const AActor* BossActor,
		const AActor* TargetActor,
		EBossPlayerObservationTrigger Trigger,
		float AbsAngleDeg);

	/** 计算目标相对 Boss 水平正面的有符号夹角（度，左负右正，范围 -180..180）。 */
	static float ComputeSignedHorizontalAngleDeg(const AActor* BossActor, const AActor* TargetActor);

private:
	/** 缓存宿主核心组件并对称绑定 Arbiter 与 AttributeSet 事件。 */
	void BindOwnerDelegates();
	void UnbindOwnerDelegates();

	/** 被动受击/弹反/破防打断主动动作时触发 Replan。 */
	UFUNCTION()
	void HandleArbiterPassivePreempted(EDamageReactionType ReactionType, const FGameplayTag& IncomingAttackTag);

	/** 霸体承受轻击未打断主态时触发叠加受击晃动表现。 */
	UFUNCTION()
	void HandleAdditiveHitReactionRequested(FGameplayTag AttackTag, AActor* InstigatorActor, float PostureDamageRatio);

	/** 监听生命值变化以支持无外部 Director 时的自主 Phase 3 转阶段。 */
	UFUNCTION()
	void HandleOwnerHealthChanged(float CurrentHealth, float MaxHealth);

	/** 尝试触发自主三阶段过渡（严格避让处决锁与转阶段锁）。 */
	void TryTriggerAutonomousPhase3();

	/** 结束自主三阶段过渡并解除无敌/霸体标签。 */
	void FinishAutonomousPhase3Transition();

	/** 评估所有读指令规则的持续时长、拟人反应延迟、概率与冷却。 */
	void UpdateReactionRules(float DeltaSeconds, AActor* TargetActor, float TargetDistance, float AbsAngleDeg);

	/** 从配置计算当前招式列表的总权重并抽签（bRelaxedApproach=true 时允许超近距/超远距通过逼近选中）。 */
	FName RollWeightedMove(float TargetDistance, float AbsAngleDeg, bool bRelaxedApproach);

	/** 生成 [0, 1) 均匀分布随机数（走确定性随机流或默认全局随机）。 */
	float NextRandomFraction();

	/** 同步当前大脑关键布尔位至 Boss 黑板（若已受 AIController 控制）。 */
	void SyncPhaseToBlackboard(bool bPhase3Active) const;

	/** 播放转阶段吼叫蒙太奇（若配置有效）。 */
	void PlayPhaseTransitionMontageIfConfigured();

	/** 若转阶段吼叫蒙太奇仍在播放，平滑淡出停播避免恢复 AI 移动后滑步吼叫。 */
	void StopPhaseTransitionMontageIfPlaying(float BlendOutTime = 0.25f);

	/** 确定性随机流与开关。 */
	FRandomStream RandomStream;
	bool bUseDeterministicStream = false;

	/** 各招式自上次释放起累计的冷却时间（秒，上限 3600）。 */
	TMap<FName, float> MoveElapsedSinceUse;

	/** 各读指令规则当前的剩余独立冷却时间（秒）。 */
	TMap<FName, float> RuleCooldownRemaining;

	/** 各类玩家状态触发器当前连续观测到的持续时间（秒），用于实现拟人反应延迟。 */
	TMap<EBossPlayerObservationTrigger, float> TriggerObservedDuration;

	/** 记录在当前持续观测窗口内已判定过的规则名，避免同一动作每 0.1s 反复掷骰导致 100% 触发。 */
	TSet<FName> EvaluatedRulesDuringCurrentTrigger;

	/** 常规加权选出的待执行招式 ID。 */
	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Category = "Boss|Runtime", meta = (AllowPrivateAccess = "true", DisplayName = "已选常规招式"))
	FName PlannedMoveId = NAME_None;

	/** 读指令命中后锁定的高优先惩罚招式 ID。 */
	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Category = "Boss|Runtime", meta = (AllowPrivateAccess = "true", DisplayName = "已锁定反制招式"))
	FName PendingCounterMoveId = NAME_None;

	/** 上一次实际执行过的招式 ID（用于防连续复读）。 */
	FName LastExecutedMoveId = NAME_None;

	/** 上一次招式的连续释放次数。 */
	int32 ConsecutiveUseCount = 0;

	/** 当前招后对峙绕行剩余时长（秒）。 */
	float StrafeRemainingSeconds = 0.f;

	/** 上层战术意图状态。 */
	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Category = "Boss|Runtime", meta = (AllowPrivateAccess = "true", DisplayName = "当前战术意图"))
	EBossTacticalIntent CurrentIntent = EBossTacticalIntent::Idle;

	/** 是否已经触发过三阶段（防止重复触发）。 */
	bool bPhase3Triggered = false;

	/** 当前是否处于大脑自主托管的三阶段过渡演出期。 */
	bool bInAutonomousPhaseTransition = false;

	/** 是否因存在待触发自主转阶段而被处决锁暂缓，待下次感知步进补发。 */
	bool bPendingAutonomousPhase3 = false;

	/** 自主三阶段过渡无敌计时器句柄。 */
	FTimerHandle AutonomousPhase3TimerHandle;

	/** 宿主核心组件弱引用。 */
	TWeakObjectPtr<ACharacter> CachedCharacter;
	TWeakObjectPtr<UCombatActionArbiterComponent> CachedArbiter;
	TWeakObjectPtr<UEscapeAbilitySystemComponent> CachedASC;
	TWeakObjectPtr<UEscapeAttributeSet> CachedAttributes;
};
