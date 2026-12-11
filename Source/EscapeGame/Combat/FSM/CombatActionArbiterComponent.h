#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "GameplayAbilitySpecHandle.h"
#include "GameplayTagContainer.h"
#include "Combat/CombatReactionTypes.h"
#include "Combat/FSM/CombatFSMTypes.h"
#include "CombatActionArbiterComponent.generated.h"

class ACharacter;
class UActionRequestComponent;
class UCombatTargetingComponent;
class UCombatWindowComponent;
class UEscapeAbilitySystemComponent;
class UEscapeAttackRuntimeComponent;
class UEscapeAttributeSet;
class UGameplayAbility;
class UInventoryComponent;
class USprintComponent;
struct FAbilityEndedData;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnMasterCombatStateChanged, EMasterCombatState, NewState, EMasterCombatState, OldState);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnExplorationCombatModeChanged, EExplorationCombatMode, NewMode, EExplorationCombatMode, OldMode);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnCombatPassivePreempted, EDamageReactionType, ReactionType, const FGameplayTag&, IncomingAttackTag);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FOnAdditiveHitReactionRequested, FGameplayTag, AttackTag, AActor*, InstigatorActor, float, PostureDamageRatio);

/**
 * Layer 2B：战斗动作仲裁中枢与唯一状态事实源（对标《艾尔登法环》HKS 集中仲裁）。
 * 职责边界：
 * 1. 全项目唯一有权写入 MasterState 与 State.Master.* / 硬控 Debuff Tag 的中枢；
 * 2. 两级优先级短路仲裁栈：Level 1 被动抢占（处决锁 > 死亡 > 倒地 > 眩晕 > 受击）永远压倒 Level 2 主动请求；
 * 3. 每帧从 CombatWindowComponent 读取脉冲窗口并向 ActionRequestComponent 下发 AllowLatch/AllowEmit 双门控；
 * 4. 统一管理主动取消、BlendOut 提前收招与 AI/玩家同构的招式激活入口。
 */
UCLASS(ClassGroup = (Combat), meta = (BlueprintSpawnableComponent))
class ESCAPEGAME_API UCombatActionArbiterComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UCombatActionArbiterComponent();

	virtual void OnRegister() override;
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	/** 返回唯一主战斗态（Single Source of Truth）。 */
	UFUNCTION(BlueprintPure, Category = "Combat|FSM")
	EMasterCombatState GetMasterState() const { return CurrentMasterState; }

	/** 查询当前战斗连段与连击脱出上下文。 */
	UFUNCTION(BlueprintPure, Category = "Combat|FSM")
	const FCombatComboRuntimeContext& GetComboContext() const { return ComboContext; }

	/** 返回当前轻击连段次数（取代废弃的 UEscapeCombatComponent::GetCurrentComboCount）。 */
	UFUNCTION(BlueprintPure, Category = "Combat|FSM")
	int32 GetCurrentComboCount() const { return ComboContext.LightComboIndex; }

	/** 返回已分流至叠加层（Additive）的霸体受击次数，便于表现与自动化校验。 */
	int32 GetAdditiveReactionCount() const { return AdditiveReactionCount; }

	/** 判断当前主态是否允许 SprintComponent 进入或维持冲刺态。 */
	UFUNCTION(BlueprintPure, Category = "Combat|FSM")
	bool CanSprint() const;

	/** 允许动态挂载的 SprintComponent 在 BeginPlay 时主动注册给仲裁器。 */
	void RegisterSprintComponent(USprintComponent* InSprintComp);

	/** 判断当前主态是否允许基础地面行走或待机切换。 */
	UFUNCTION(BlueprintPure, Category = "Combat|FSM")
	bool IsNeutralLocomotionState() const;

	/** 判断角色是否处于任何主动动作执行态（Attack/Dodge/Parry/UsingItem/Stance/Execution）。 */
	UFUNCTION(BlueprintPure, Category = "Combat|FSM")
	bool IsInCombatActionState() const;

	/** 判断当前是否处于硬控或死亡不可操作态（HitReact/Stunned/KnockDown/Dead/Execution）。 */
	UFUNCTION(BlueprintPure, Category = "Combat|FSM")
	bool IsHardControlledOrDead() const;

	/** 返回当前上层探索/交战模式。 */
	UFUNCTION(BlueprintPure, Category = "Combat|FSM")
	EExplorationCombatMode GetCombatMode() const { return CurrentCombatMode; }

	/** 判断角色当前是否处于交战警戒态。 */
	UFUNCTION(BlueprintPure, Category = "Combat|FSM")
	bool IsInCombat() const { return CurrentCombatMode == EExplorationCombatMode::InCombat; }

	/** 进入交战警戒态（重置自动脱战计时并更新 State.CombatMode.* 标签）。 */
	UFUNCTION(BlueprintCallable, Category = "Combat|FSM")
	void EnterCombatMode();

	/** 若无锁定目标且无外部遭遇威胁，退回探索脱战态。 */
	UFUNCTION(BlueprintCallable, Category = "Combat|FSM")
	void ExitCombatMode();

	/** 由 EncounterDirector 等外部遭遇系统声明当前是否处于敌意交战威胁期。 */
	void SetExternalCombatThreatActive(bool bActive);

	/** 查询当前是否存在遭遇战等外部强制敌意交战威胁。 */
	UFUNCTION(BlueprintPure, Category = "Combat|FSM")
	bool HasExternalCombatThreat() const { return bExternalCombatThreatActive; }

	/** 检查当前主态与物理条件是否允许切换潜行下蹲。 */
	UFUNCTION(BlueprintPure, Category = "Combat|FSM")
	bool CanCrouch() const;

	/** 检查当前主态是否允许发起世界交互（拾取/开门/对话）。 */
	UFUNCTION(BlueprintPure, Category = "Combat|FSM")
	bool CanInteract() const;

	/** 占用短时世界交互主态，防止与攻防切招并发撕裂。 */
	bool BeginInteractionState(float Duration = 0.25f);

	/** 结束世界交互占用态并收敛回中立运动态。 */
	void EndInteractionState();

	/** 原地复活/关卡重置时清理 Dead 终态锁并恢复中立探索待机。 */
	UFUNCTION(BlueprintCallable, Category = "Combat|FSM")
	void ResetForRespawn();

	/** 由各主动 GAS 能力在激活或段数推进时同步其当前主态与连段进度。 */
	void NotifyCombatAbilityActivated(
		UGameplayAbility* Ability,
		EMasterCombatState TargetState,
		const FGameplayTag& ActionTag,
		int32 LightComboIndex = 0);

	/** 由轻击/翻滚/喝药等能力在 Montage 进入 BlendOut 时通知，提前开放 MoveCancel 与后续衍生窗口。 */
	void NotifyActiveActionBlendOut(UGameplayAbility* Ability);

	/** 记录最近一次弹反成功，解锁立即处决/闪避派生权限。 */
	void NotifyParrySucceeded();

	/** 查询当前发起攻击是否源自 L2 架势派生。 */
	bool IsDerivedFromStance() const { return ComboContext.bDerivedFromStance; }

	/** 清空架势派生标记（重击/轻击消耗完毕后调用）。 */
	void ClearDerivedFromStance() { ComboContext.bDerivedFromStance = false; }

	/**
	 * 由 GAS 被动受击路由或脚本/测试入口转入的被动受击/倒地/眩晕/被弹反协调入口。
	 * 返回 true 表示已被 Arbiter 接受并原子取消冲突主动能力；返回 false 表示被霸体分流至叠加反应或处决锁定拦截。
	 * @param bTriggerPassiveAbility 若为 true（外部直接调用场景），同步通过 GAS 激活对应被动反应 Ability；
	 *        若为 false（已由 UEscapeAbilitySystemComponent::DispatchDamageReaction 触发），仅同步主态与抢占事件。
	 */
	bool EnterPassiveReactionState(
		EDamageReactionType ReactionType,
		const FGameplayTag& IncomingAttackTag,
		AActor* InstigatorActor,
		float PostureDamageRatio = 0.f,
		bool bTriggerPassiveAbility = true);

	/** 由 GAS 被动反应能力在受击/眩晕/倒地起身完毕后通知归还中立控制权。 */
	void ExitPassiveReactionState(EMasterCombatState ExpectedLeavingState);

	/** 使目标角色在挂起处决双人锁前进入高优先级受控执行态（Execution 优先级 3，覆盖倒地/眩晕/普通受击）。 */
	bool EnterExecutionVictimState(AActor* InstigatorActor);

	/** 立即执行一次被动栈评估（用于处决释锁等场景立刻兑现 State.Lock.DeathDeferred）。 */
	void EvaluatePendingPassiveTransitions();

	/** 预检目标 Tag 对应的战斗能力是否已授予且满足自身资源/目标/非同层可取消动作硬前置（不提前打断当前动作）。 */
	UFUNCTION(BlueprintPure, Category = "Combat|FSM")
	bool CanActivateCombatAbilityByTag(const FGameplayTag& AbilityTag) const;

	/** 查询仲裁器当前是否正处于两阶段原子切招的预检作用域。 */
	bool IsEvaluatingTransitionPrecheck() const { return bEvaluatingTransitionPrecheck; }

	/** 导出两阶段预检期间允许临时忽略的同层可取消主动动作标签与阻止标签。 */
	void GetPrecheckIgnoredTags(FGameplayTagContainer& OutIgnoredOwnedTags, FGameplayTagContainer& OutIgnoredBlockedAbilityTags) const;

	/** 请求显式通过 Tag 触发一次 AI/Boss 或玩家能力（统一经由仲裁检查并同步主态）。 */
	bool RequestCombatAbilityByTag(const FGameplayTag& AbilityTag, EMasterCombatState DesiredMasterState = EMasterCombatState::Attacking);

	/** 标记死亡意图；若当前挂有 State.Lock.DeathDeferred，则延后至锁解除帧统一结算死亡。 */
	UFUNCTION()
	void RequestDeferredDeath();

	/** 在单步调试或自动化测试中手动推进一次完整 FSM 步进（窗口裁剪 -> 采样 -> 被动栈 -> 主动栈）。 */
	void StepFSMFrame(float DeltaTime);

	/** 连续受击多少次后提前开放受击闪避脱出窗口（对标法环防无限连击脱出）。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "Combat|FSM", meta = (DisplayName = "连击脱出受击阈值", ClampMin = "1"))
	int32 ChainHitEscapeThreshold = 3;

	/** 连段中的闪避窗口再按闪避是否直接派生为翻滚（无需 0.28 秒双击延迟）。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "Combat|FSM", meta = (DisplayName = "连闪衍生翻滚"))
	bool bUpgradeChainedDodgeToRoll = true;

	/** 独立恢复 Idle 多少秒后自动清空连续受击脱出计数器。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "Combat|FSM", meta = (DisplayName = "连击计数重置时长", ClampMin = "0.1"))
	float HitChainResetDelaySeconds = 0.8f;

	/** 交战行为、锁定与外部威胁全部解除后，自动退回探索脱战态的延迟秒数。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat|FSM", meta = (DisplayName = "自动脱战延迟秒数", ClampMin = "0.5"))
	float OutOfCombatDelaySeconds = 6.0f;

	/** 常驻基础韧性（主要面向 Boss）：普通 Hit 仅分流至叠加晃动反馈而不打断寻路/选招/出招；破势/弹反/倒地/眩晕/处决/死亡仍正常硬控打断。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "Combat|FSM", meta = (DisplayName = "普通受击分流至叠加晃动"))
	bool bRouteNormalHitToAdditiveReaction = false;

	/** 玩家/AI 主态变化时广播，供 AnimBP 与调试 HUD 消费。 */
	UPROPERTY(BlueprintAssignable, Category = "Combat|FSM")
	FOnMasterCombatStateChanged OnMasterStateChanged;

	/** 探索脱战态与交战警戒态切换时广播，供武器纳拔刀、冲刺与 UI/对话互斥消费。 */
	UPROPERTY(BlueprintAssignable, Category = "Combat|FSM")
	FOnExplorationCombatModeChanged OnCombatModeChanged;

	/** 被动受击/破防打断当前主动动作时广播，用于驱动 AI Replan。 */
	UPROPERTY(BlueprintAssignable, Category = "Combat|FSM")
	FOnCombatPassivePreempted OnPassivePreempted;

	/** 持霸体/SuperArmor 承受轻击未打断主态时广播，用于触发 Additive 叠加晃动表现。 */
	UPROPERTY(BlueprintAssignable, Category = "Combat|FSM")
	FOnAdditiveHitReactionRequested OnAdditiveHitReactionRequested;

	/** 查询当前锁定的或前方近身范围内满足条件的可处决目标（供仲裁执行与 HUD 提示复用）。 */
	UFUNCTION(BlueprintPure, Category = "Combat|FSM")
	AActor* FindCurrentExecutableTarget() const;

private:
	/** 缓存同宿主身上的核心组件并建立 Tick 依赖顺序。 */
	void CacheOwnerComponents();

	/** 若尚未初始化或指针失效，确保在任何外部调用与仲裁前完成组件缓存与初始主态同步。 */
	void EnsureComponentsCached();

	/** 根据当前主态、CombatWindow 开放状况与连击脱出阈值，生成本帧双门控位图。 */
	void ComputeFrameWindowMasks(uint32& OutLatchMask, uint32& OutEmitMask) const;

	/** Level 1 被动抢占仲裁栈：处理处决锁、延迟死亡、倒地、眩晕、破防与受击。 */
	bool EvaluatePassiveTransitions(float DeltaTime);

	/** Level 2 主动/取消仲裁栈：按固定优先级短路处理各活跃动作意图。 */
	void EvaluateActiveTransitions(float DeltaTime);

	/** 中立状态下根据移动/冲刺/跳跃实时同步 Idle/Moving/Sprinting/Jumping 主态。 */
	void SyncNeutralLocomotionState();

	/** 权威切换唯一主态并对称维护 State.Master.*（Debuff/死亡核心标签唯一归属 GAS 被动能力与 GE）。 */
	void SetMasterState(EMasterCombatState NewState);

	/** 强制取消全部可中断的主动 GAS 能力并扫尾窗口、攻击轨与预输入缓冲。 */
	void CancelActiveCombatActionsForPreemption(bool bClearBuffers);

	/** 尝试通过 Tag 激活 GAS 能力并记录活跃能力句柄。 */
	bool TryActivateTaggedAbility(const FGameplayTag& AbilityTag, EMasterCombatState ExpectedState, bool bCancelCurrentAction);

	/** 尝试激活对应行动请求的具体分支逻辑。 */
	bool TryExecuteExecutionRequest();
	bool TryExecuteDodgeOrRollRequest(bool bForceRoll);
	bool TryExecuteParryRequest();
	bool TryExecuteUseItemRequest();
	bool TryExecuteBuffRequest();
	bool TryExecuteHeavyAttackRequest();
	bool TryExecuteLightAttackRequest();
	bool TryExecuteStanceEnterRequest();
	bool TryExecuteJumpRequest();
	bool TryExecuteMoveCancelRequest();

	/** 判断指定 GAS 能力的当前激活状态是否仍存活。 */
	bool HasActiveMasterAbility() const;

	/** GAS 能力结束回调：清理活跃句柄并在动作完结时归还中立主态。 */
	void HandleASCAbilityEnded(const FAbilityEndedData& EndedData);

	/** 获取角色当前选中的快捷道具槽索引。 */
	int32 GetOwnerSelectedSlotIndex() const;

	/** 每帧刷新上层探索/交战状态及自动脱战计时。 */
	void UpdateExplorationCombatMode(float DeltaTime);

	/** 出招、闪避、跳跃或受击前若仍处于下蹲状态，自动起身还原胶囊体高度。 */
	void EnsureStandingFromCrouch();

	/** 当前权威主战斗态。 */
	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Category = "Combat|FSM", meta = (AllowPrivateAccess = "true", DisplayName = "当前主战斗态"))
	EMasterCombatState CurrentMasterState = EMasterCombatState::Idle;

	/** 上层探索脱战/交战警戒态。 */
	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Category = "Combat|FSM", meta = (AllowPrivateAccess = "true", DisplayName = "探索交战模式"))
	EExplorationCombatMode CurrentCombatMode = EExplorationCombatMode::OutOfCombat;

	/** 是否已向 ASC 添加 State.CombatMode.* 初始标签。 */
	bool bCombatModeTagInitialized = false;

	/** 最近一次脱离主动交战状态后的累计安全时长。 */
	float TimeSinceLastCombatActivity = 0.f;

	/** 是否由遭遇导演等外部系统声明仍处于交战威胁中。 */
	bool bExternalCombatThreatActive = false;

	/** 世界交互占用的剩余保护时长。 */
	float InteractionRemainingSeconds = 0.f;

	/** 连段与连击脱出运行时上下文。 */
	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Category = "Combat|FSM", meta = (AllowPrivateAccess = "true", DisplayName = "战斗上下文"))
	FCombatComboRuntimeContext ComboContext;

	/** 当前正在占用主干流的主动能力 Spec 句柄。 */
	FGameplayAbilitySpecHandle ActiveMasterAbilityHandle;

	/** 当前活跃主干能力的实例弱引用。 */
	TWeakObjectPtr<UGameplayAbility> ActiveMasterAbilityPtr;

	/** 标记当前主动动作已进入 BlendOut（提前释放收招取消权限）。 */
	bool bActiveActionInBlendOut = false;

	/** 标记本次弹反已经成功命中，解锁无缝处决与闪避派生。 */
	bool bParrySucceededThisAction = false;

	/** 标记已收到死亡触发信号，等待解除 DeathDeferred 锁后立刻结算死亡。 */
	bool bDeathPending = false;

	/** 是否已向 ASC 添加 State.Master.* 初始标签。 */
	bool bMasterTagInitialized = false;

	/** 是否已完成宿主组件缓存；避免缺失可选组件时每帧重复扫描宿主组件列表。 */
	bool bOwnerComponentsCached = false;

	/** 是否正处于两阶段原子切招的预检作用域，用于让能力标签检查忽略待取消的同层动作标签。 */
	mutable bool bEvaluatingTransitionPrecheck = false;

	/** 是否正处于取消旧能力并激活新能力的原子切招过渡期，期间屏蔽旧能力结束回调触发伪 Idle 与清连段上下文。 */
	bool bInAtomicAbilityTransition = false;

	/** 原子切招期间正在尝试激活的目标能力标签，用于识别新能力在 ActivateAbility 内同步自取消。 */
	FGameplayTag TransitionTargetAbilityTag;

	/** 标记原子切招期间新激活的能力是否在其 ActivateAbility 内部即刻以取消状态结束。 */
	bool bTransitionNewAbilityCancelled = false;

	/** 中立状态下累计的未再次受击时长（用于自动归零连击脱出计数）。 */
	float IdleSinceLastHitSeconds = 0.f;

	/** 累计分流至叠加反应而未打断主态的霸体受击次数。 */
	int32 AdditiveReactionCount = 0;

	/** 缓存宿主组件指针，避免每帧重复查找。 */
	TWeakObjectPtr<ACharacter> CachedCharacter;
	TWeakObjectPtr<UEscapeAbilitySystemComponent> CachedASC;
	/** 缓存宿主战斗属性集弱引用，用于自洽订阅 OnDeathRequested 并在 EndPlay 解绑。 */
	TWeakObjectPtr<UEscapeAttributeSet> CachedAttributeSet;
	TWeakObjectPtr<UActionRequestComponent> CachedActionRequestComp;
	TWeakObjectPtr<UCombatWindowComponent> CachedWindowComp;
	TWeakObjectPtr<USprintComponent> CachedSprintComp;
	TWeakObjectPtr<UEscapeAttackRuntimeComponent> CachedAttackRuntimeComp;
	TWeakObjectPtr<UCombatTargetingComponent> CachedTargetingComp;
	TWeakObjectPtr<UInventoryComponent> CachedInventoryComp;

	/** ASC 能力结束委托绑定句柄。 */
	FDelegateHandle AbilityEndedDelegateHandle;
};
