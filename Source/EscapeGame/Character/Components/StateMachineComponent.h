#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Components/BoxComponent.h"
#include "NiagaraComponent.h"
#include "TimerManager.h"
#include "Animation/AnimMontage.h"
#include "Combat/EscapeCombatType.h"
#include "StateMachineComponent.generated.h"

// 前置声明，防止循环引用
class ACharacter; 
class AController;
class UBoxComponent;
class UNiagaraComponent;
class UAnimMontage;
class UEscapeAbilitySystemComponent;
struct FOnAttributeChangeData;

UENUM(BlueprintType)
enum class ECharacterState : uint8
{
	Idle        UMETA(DisplayName = "待机"),
	Moving      UMETA(DisplayName = "移动"),
	Attacking   UMETA(DisplayName = "攻击"),
	Sprinting   UMETA(DisplayName = "冲刺"), // 记得和 SprintComponent 同步
	Stunned     UMETA(DisplayName = "眩晕"),
	Dead        UMETA(DisplayName = "死亡"),
	KnockDown   UMETA(DisplayName = "倒地"),
	HitReact    UMETA(DisplayName = "受击反应"),
	Block       UMETA(DisplayName = "被弹反后摇")
};

UENUM(BlueprintType)
enum class EDamageReactionType : uint8
{
	Hit UMETA(DisplayName = "普通受击"),
	HitBreak UMETA(DisplayName = "破势受击"),
	KnockDown UMETA(DisplayName = "倒地"),
	Stun UMETA(DisplayName = "眩晕"),
	Death UMETA(DisplayName = "死亡"),
	Block UMETA(DisplayName = "被弹反后摇")
};

UENUM(BlueprintType)
enum class EDamageReactionDirection : uint8
{
	Front UMETA(DisplayName = "正面"),
	Back UMETA(DisplayName = "背面"),
	Left UMETA(DisplayName = "左侧"),
	Right UMETA(DisplayName = "右侧")
};

UENUM(BlueprintType)
enum class EKnockDownDeathVariant : uint8
{
	Unspecified UMETA(DisplayName = "未指定"),
	DeathB UMETA(DisplayName = "仰面死亡"),
	DeathF UMETA(DisplayName = "俯面死亡")
};

USTRUCT(BlueprintType)
struct ESCAPEGAME_API FKnockDownDeathDirectionMapping
{
	GENERATED_BODY()

	/** 正面致死攻击对应的倒地 Death 变体。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|Knock Down|Death", meta = (DisplayName = "正面"))
	EKnockDownDeathVariant Front = EKnockDownDeathVariant::DeathB;

	/** 背面致死攻击对应的倒地 Death 变体。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|Knock Down|Death", meta = (DisplayName = "背面"))
	EKnockDownDeathVariant Back = EKnockDownDeathVariant::DeathF;

	/** 左侧致死攻击对应的倒地 Death 变体；角色需配置。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|Knock Down|Death", meta = (DisplayName = "左侧"))
	EKnockDownDeathVariant Left = EKnockDownDeathVariant::Unspecified;

	/** 右侧致死攻击对应的倒地 Death 变体；角色需配置。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|Knock Down|Death", meta = (DisplayName = "右侧"))
	EKnockDownDeathVariant Right = EKnockDownDeathVariant::Unspecified;
};

USTRUCT(BlueprintType)
struct ESCAPEGAME_API FHitReactionMontageSet
{
	GENERATED_BODY()

	/** 正面普通 Hit Montage。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|Hit Reaction", meta = (DisplayName = "正面"))
	TObjectPtr<UAnimMontage> Front = nullptr;

	/** 背面普通 Hit Montage。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|Hit Reaction", meta = (DisplayName = "背面"))
	TObjectPtr<UAnimMontage> Back = nullptr;

	/** 左侧普通 Hit Montage。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|Hit Reaction", meta = (DisplayName = "左侧"))
	TObjectPtr<UAnimMontage> Left = nullptr;

	/** 右侧普通 Hit Montage。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|Hit Reaction", meta = (DisplayName = "右侧"))
	TObjectPtr<UAnimMontage> Right = nullptr;
};

USTRUCT(BlueprintType)
struct ESCAPEGAME_API FDamageReactionSelection
{
	GENERATED_BODY()

	/** 本次受击优先级判断选出的反应类型。 */
	UPROPERTY(BlueprintReadOnly, Category = "Combat|Hit Reaction", meta = (DisplayName = "受击反应类型"))
	EDamageReactionType ReactionType = EDamageReactionType::Hit;

	/** 普通 Hit 使用的攻击数据分档。 */
	UPROPERTY(BlueprintReadOnly, Category = "Combat|Hit Reaction", meta = (DisplayName = "受击分档"))
	ECombatHitSize HitSize = ECombatHitSize::Normal;

	/** 普通 Hit 根据攻击来源相对角色朝向选择的方向。 */
	UPROPERTY(BlueprintReadOnly, Category = "Combat|Hit Reaction", meta = (DisplayName = "受击方向"))
	EDamageReactionDirection Direction = EDamageReactionDirection::Front;

	/** Hit Break 反应配置的 Montage；其他结果由后续状态流程选择表现。 */
	UPROPERTY(BlueprintReadOnly, Category = "Combat|Hit Reaction", meta = (DisplayName = "受击反应蒙太奇"))
	TObjectPtr<UAnimMontage> ReactionMontage = nullptr;

	/** 为 false 时保留当前反应，不重新启动动画或刷新对应生命周期。 */
	UPROPERTY(BlueprintReadOnly, Category = "Combat|Hit Reaction", meta = (DisplayName = "需要启动受击反应"))
	bool bShouldStartReaction = true;

	/** 本次是已配置动画链的空中 Large Hit，使用 To_Air/Loop/End 流程。 */
	UPROPERTY(BlueprintReadOnly, Category = "Combat|Hit Reaction", meta = (DisplayName = "空中大型受击"))
	bool bAirborneLargeHit = false;
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnStateChanged, ECharacterState, NewState, ECharacterState, OldState);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnDamageReactionRequested, FCombatDamageContext, DamageContext, FCombatDamageResult, DamageResult);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FOnDamageReactionSelected, FCombatDamageContext, DamageContext, FCombatDamageResult, DamageResult, FDamageReactionSelection, Selection);

UCLASS( ClassGroup=(Custom), meta=(BlueprintSpawnableComponent) )
class ESCAPEGAME_API UStateMachineComponent : public UActorComponent
{
	GENERATED_BODY()

public:	
	UStateMachineComponent();

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

public:	
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

    // === 核心状态逻辑 ===
    
	// 获取当前状态
	UFUNCTION(BlueprintPure, Category = "State Machine")
	ECharacterState GetCurrentState() const { return CurrentState; }

	// 检查是否处于某种状态
	UFUNCTION(BlueprintPure, Category = "State Machine")
	bool IsState(ECharacterState StateToCheck) const { return CurrentState == StateToCheck; }

    // 这是一个代理，蓝图可以绑定它来更新UI
    UPROPERTY(BlueprintAssignable, Category = "State Machine", meta = (DisplayName = "状态变化事件"))
    FOnStateChanged OnStateChanged;

	/** 兼容旧监听者的受击结算通知；新表现流程应使用已完成选择的 OnDamageReactionSelected。 */
	UPROPERTY(BlueprintAssignable, Category = "Combat|Hit Reaction", meta = (DisplayName = "受击反应请求事件"))
	FOnDamageReactionRequested OnDamageReactionRequested;

	/** 受击结算后的统一状态/动画选择结果，供后续表现流程接管。 */
	UPROPERTY(BlueprintAssignable, Category = "Combat|Hit Reaction", meta = (DisplayName = "受击反应选择完成事件"))
	FOnDamageReactionSelected OnDamageReactionSelected;

	/** 是否对该角色启用架势阈值与 Hit Break 规则；启用时必须配置正数阈值。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|Hit Reaction", meta = (DisplayName = "启用架势受击反应"))
	bool bPostureReactionEnabled = false;

	/** 该角色首次跌破此架势值时触发 Hit Break；仅在启用架势规则时读取。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|Hit Reaction", meta = (ClampMin = "0.01", DisplayName = "破势触发阈值"))
	float HitBreakThreshold = 0.f;

	/** KnockDown 触发后，架势必须严格高于此值才会重新获得倒地资格。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|Knock Down", meta = (ClampMin = "0.0", DisplayName = "倒地资格恢复阈值"))
	float KnockDownRearmThreshold = 30.f;


	/** 该角色 Hit Break 反应使用的 Montage。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|Hit Reaction", meta = (DisplayName = "破势反应蒙太奇"))
	TObjectPtr<UAnimMontage> HitBreakMontage = nullptr;

	/** 被弹反时播放的单段后摇蒙太奇；未配置的角色沿用普通架势受击规则。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|Block", meta = (DisplayName = "被弹反后摇蒙太奇"))
	TObjectPtr<UAnimMontage> BlockHitBreakMontage = nullptr;

	/** 被弹反后禁止行动的秒数。0 表示跟随蒙太奇实际时长；正数覆盖控制时长，不改变播放速度。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|Block", meta = (ClampMin = "0.0", Units = "s", DisplayName = "被弹反后摇时长"))
	float BlockRecoveryDuration = 0.f;

	/** 该角色普通 Hit 的方向 Montage 配置。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|Hit Reaction", meta = (DisplayName = "普通受击方向蒙太奇"))
	FHitReactionMontageSet NormalHitMontages;

	/** 该角色 Large Hit 的方向 Montage 配置。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|Hit Reaction", meta = (DisplayName = "大型受击方向蒙太奇"))
	FHitReactionMontageSet LargeHitMontages;

	/** 角色站立时被普通攻击致死播放的死亡 Montage。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|Hit Reaction|Death", meta = (DisplayName = "普通攻击致死动画"))
	TObjectPtr<UAnimMontage> NormalHitDeathMontage = nullptr;

	/** 角色站立时被 Large 攻击致死播放的死亡 Montage。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|Hit Reaction|Death", meta = (DisplayName = "大型攻击致死动画"))
	TObjectPtr<UAnimMontage> LargeHitDeathMontage = nullptr;

	/** 空中 Large Hit 开始阶段的 Montage。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|Hit Reaction|Air", meta = (DisplayName = "空中大型受击起始动画"))
	TObjectPtr<UAnimMontage> AirLargeHitToAirMontage = nullptr;

	/** 空中 Large Hit 落地前循环播放的 Montage。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|Hit Reaction|Air", meta = (DisplayName = "空中大型受击循环动画"))
	TObjectPtr<UAnimMontage> AirLargeHitFloorLoopMontage = nullptr;

	/** 空中 Large Hit 接触可行走地面后的 Montage。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|Hit Reaction|Air", meta = (DisplayName = "空中大型受击落地动画"))
	TObjectPtr<UAnimMontage> AirLargeHitFloorEndMontage = nullptr;

	/** 普通 Hit 的控制时长，可按角色覆盖。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|Hit Reaction", meta = (ClampMin = "0.01", DisplayName = "普通受击硬直时长"))
	float HitReactionDuration = 0.2f;

	/** Hit Break 的控制时长，可按角色覆盖；0 表示自动跟随破势蒙太奇完整时长（含起身恢复段）。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|Hit Reaction", meta = (ClampMin = "0.0", Units = "s", DisplayName = "破势硬直时长"))
	float HitBreakDuration = 0.5f;

	/** 倒地整合蒙太奇（推荐）：同一 Montage 内包含 Start / Loop / End 三个 Section（Start→Loop 自动衔接、Loop 自循环），可消除切段闪回 Idle。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|Knock Down", meta = (DisplayName = "倒地整合蒙太奇（Start/Loop/End）"))
	TObjectPtr<UAnimMontage> KnockDownMontage = nullptr;

	/** 倒地整合蒙太奇的 Start Section 名称。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|Knock Down", meta = (DisplayName = "倒地起始 Section 名"))
	FName KnockDownStartSectionName = FName(TEXT("Start"));

	/** 倒地整合蒙太奇的 Loop Section 名称。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|Knock Down", meta = (DisplayName = "倒地循环 Section 名"))
	FName KnockDownLoopSectionName = FName(TEXT("Loop"));

	/** 倒地整合蒙太奇的 End Section 名称。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|Knock Down", meta = (DisplayName = "倒地结束 Section 名"))
	FName KnockDownEndSectionName = FName(TEXT("End"));

	/** 整合蒙太奇由 Loop 转 End 时，true 使用 Montage_SetNextSection 等当前循环周期播完无缝衔接 End；false 使用 Montage_JumpToSection 立即跳转。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|Knock Down", meta = (DisplayName = "倒地播完当前循环周期再起身"))
	bool bWaitLoopCycleBeforeKnockDownEnd = true;

	/** Knock Down Start 阶段使用的旧独立 Montage（未配置整合蒙太奇 KnockDownMontage 时作为回退）。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|Knock Down", meta = (DisplayName = "倒地起始蒙太奇（旧回退）"))
	TObjectPtr<UAnimMontage> KnockDownStartMontage = nullptr;

	/** Knock Down Loop 阶段使用的旧独立 Montage（未配置整合蒙太奇 KnockDownMontage 时作为回退）。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|Knock Down", meta = (DisplayName = "倒地循环蒙太奇（旧回退）"))
	TObjectPtr<UAnimMontage> KnockDownLoopMontage = nullptr;

	/** Knock Down Loop 的最短持续时间，实际值不会低于 2 秒。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|Knock Down", meta = (ClampMin = "2.0", DisplayName = "倒地循环最短时长"))
	float KnockDownLoopMinimumDuration = 2.f;

	/** 倒地起身恢复正常状态时是否自动回复架势（立即清除 State.Status.Executable 并重臂下一轮破势/倒地）。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|Knock Down", meta = (DisplayName = "倒地起身恢复架势"))
	bool bRestorePostureOnKnockDownRecover = true;

	/** 倒地起身自动恢复到的最大架势比例（1.0 表示回满架势）。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|Knock Down", meta = (ClampMin = "0.0", ClampMax = "1.0", DisplayName = "倒地起身恢复架势比例"))
	float KnockDownRecoverPostureRatio = 1.0f;

	/** Knock Down End 阶段使用的旧独立 Montage（未配置整合蒙太奇 KnockDownMontage 时作为回退）。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|Knock Down", meta = (DisplayName = "倒地结束蒙太奇（旧回退）"))
	TObjectPtr<UAnimMontage> KnockDownEndMontage = nullptr;

	/** Knock Down Death_B 变体 Montage。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|Knock Down|Death", meta = (DisplayName = "倒地仰面死亡蒙太奇"))
	TObjectPtr<UAnimMontage> KnockDownDeathBMontage = nullptr;

	/** Knock Down Death_F 变体 Montage。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|Knock Down|Death", meta = (DisplayName = "倒地俯面死亡蒙太奇"))
	TObjectPtr<UAnimMontage> KnockDownDeathFMontage = nullptr;

	/** 按致死受击方向选择 Death_B/F 的映射；左右方向应按角色资产设置。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|Knock Down|Death", meta = (DisplayName = "倒地死亡方向映射"))
	FKnockDownDeathDirectionMapping KnockDownDeathDirectionMapping;

	/** 根据已结算的受击上下文、属性和角色配置选择统一反应，并广播结果供表现流程接管。 */
	UFUNCTION(BlueprintCallable, Category = "Combat|Hit Reaction")
	void RequestDamageReaction(const FCombatDamageContext& DamageContext, const FCombatDamageResult& DamageResult);

	//状态机核心函数
	UFUNCTION(BlueprintCallable, Category = "State Machine")
	void SetState(ECharacterState NewState);

	/** 由 CombatActionArbiterComponent 同步唯一的权威主态镜像（只更新值与事件广播）。 */
	void SyncMirrorStateFromArbiter(ECharacterState NewMirrorState);

	/** 中断当前 Hit/Hit Break Montage 并清理其计时器（开放给仲裁器躲避脱出调用）。 */
	void ClearHitReaction();

	/** 中止当前所有非死亡被动反应计时器与受击蒙太奇（供处决等高优接管清理残留硬控）。 */
	void CancelActivePassiveReactions();

	/** 查询是否已经完成物理停机与输入锁定的真实死亡收尾（与只读 AnimBP 镜像解耦）。 */
	bool IsDeathApplied() const { return bDeathApplied; }

	/** 查询是否已配置有效的单 Montage 三段式倒地资产（含 Start / Loop / End 三个 Section）。 */
	UFUNCTION(BlueprintPure, Category = "Combat|Knock Down")
	bool HasValidUnifiedKnockDownMontage() const;

	// 申请进入眩晕（外部调用，比如被怪打了）
	UFUNCTION(BlueprintCallable, Category = "Combat")
	void ApplyStun(float Duration);

	// 申请死亡
	UFUNCTION(BlueprintCallable, Category = "Combat")
	void ApplyDeath();

	/** 复活/遭遇重置时从 Dead 等终态恢复至 Idle 并清理遗留受击锁与计时器。 */
	UFUNCTION(BlueprintCallable, Category = "Combat|State")
	void ResetForRespawn();

    // === 缓存的引用 (关键！以后就靠它指挥角色) ===
protected:
	
	void OnStunFinished();
	/** 普通受击、破势或被弹反后摇到期后解除限时状态。 */
	void OnHitReactionFinished();
	/** 启动已选出的 Hit/Hit Break 状态、Montage 和硬直计时。 */
	void StartHitReaction(const FDamageReactionSelection& Selection);
	/** 按受击方向和普通/Large 分档读取本角色配置的 Montage。 */
	UAnimMontage* GetHitReactionMontage(ECombatHitSize HitSize, EDamageReactionDirection Direction) const;
	/** 为本组件持有一份控制器移动输入锁，不修改物理移动状态。 */
	void LockMoveInputForHardControl();
	/** 成对释放本组件的输入锁，保留其他系统持有的忽略计数。 */
	void RestoreMoveInputAfterHardControl();
	/** 开始 Knock Down Start→Loop→End 生命周期（优先使用单 Montage 三段 Section）。 */
	void StartKnockDown();
	/** 旧三段独立 Montage 回退：播放 Knock Down Loop 并启动最短持续时间计时。 */
	void StartKnockDownLoop();
	/** 旧三段独立 Montage 回退：播放或重播 Knock Down Loop，不重置最短持续时间。 */
	void PlayKnockDownLoopMontage();
	/** Loop 计时到期后允许进入 End。 */
	void OnKnockDownLoopMinimumElapsed();
	/** 旧三段独立 Montage 的 Start/Loop 混出开始回调：立即交叉融合切入下一段，避免暴露底层 Idle。 */
	void OnKnockDownMontageBlendingOut(UAnimMontage* Montage, bool bInterrupted);
	/** 当前阶段 Montage 结束时推进倒地生命周期。 */
	void OnKnockDownMontageEnded(UAnimMontage* Montage, bool bInterrupted);
	/** Loop 满足最短时间且角色着地后切入 End（整合 Montage 切 Section；旧回退播 End Montage）。 */
	void TryFinishKnockDownLoop();
	/** 倒地完整结束后统一退出至 Idle 并归还 Arbiter 中立态。 */
	void FinishKnockDownToIdle();
	/** 清理倒地计时、Montage 和阶段状态。 */
	void ClearKnockDown(bool bRestoreMoveInput);
	/** 倒地期间按命名原因暂停/恢复架势自动回复，保证处决窗口稳定且不与处决暂停互相覆盖。 */
	void SetKnockDownPostureRecoveryPaused(bool bPaused);
	/** 倒地起身完成时按配置恢复架势，清除 State.Status.Executable 并重新授权下一轮破势与倒地。 */
	void RestorePostureAfterKnockDown();
	/** 按当前是否仍有异步落地/Section 观察需求统一刷新组件 Tick 开关。 */
	void RefreshComponentTickEnabled();
	/** 按致死攻击方向获取倒地 Death Montage。 */
	UAnimMontage* GetKnockDownDeathMontage(EDamageReactionDirection Direction) const;
	/** 启动空中 Large Hit 链；恢复路径从 Loop 开始，落地时直接播放 End。 */
	void StartAirLargeHitChain(bool bResumeAtFloorLoop);
	/** 播放指定空中受击阶段并注册阶段完成回调。 */
	void PlayAirLargeHitStage(UAnimMontage* Montage, uint8 Stage);
	/** 空中受击 ToAir/FloorLoop 混出开始回调：无缝切入下一阶段。 */
	void OnAirLargeHitMontageBlendingOut(UAnimMontage* Montage, bool bInterrupted);
	/** 空中受击阶段结束后推进 To_Air、Loop、End 生命周期。 */
	void OnAirLargeHitMontageEnded(UAnimMontage* Montage, bool bInterrupted);
	/** 角色着地后将 Loop 转为 End。 */
	void TryProgressAirLargeHitChain();
	/** 清理空中 Large Hit 动画链与后续恢复标记。 */
	void ClearAirLargeHitChain(bool bClearResumeState);
	/** 监听架势属性变化，只有真实恢复到阈值上方才重置 Hit Break 资格；惰性绑定时可传入受击前架势避免用扣减后值误初始化。 */
	void BindPostureChangeDelegate(float InitialPostureOverride = -1.f);
	/** 架势变化回调；低于或等于阈值时保留本轮 Hit Break 标记。 */
	void HandlePostureChanged(const FOnAttributeChangeData& ChangeData);

private:
	/** 后摇只能由本组件到期解除；死亡、倒地和眩晕不受此限制。 */
	void SetStateInternal(ECharacterState NewState, bool bFinishedBlockRecovery);

	/** 执行死亡时的移动停机与输入锁定收尾（内部由 ApplyDeath/SetStateInternal 幂等调用）。 */
	void ExecuteDeathShutdown();

	/** 面向 AnimBP 的只读状态镜像；被动反应执行生命周期改由下方独立标志位维护。 */
	UPROPERTY(VisibleAnywhere, Category = "State Machine", meta = (AllowPrivateAccess = "true", DisplayName = "当前状态"))
	ECharacterState CurrentState;

	/** 是否已执行完整死亡物理停机与计时清理；与只读镜像 CurrentState 解耦，仅在 ResetForRespawn 中复位。 */
	bool bDeathApplied = false;

	/** 当前是否处于由本组件驱动的普通受击、破势或被弹反后摇生命周期。 */
	bool bHitReactionActive = false;

	/** 当前是否处于由本组件计时驱动的独立眩晕生命周期。 */
	bool bStunActive = false;

	/** 当前是否处于由本组件驱动的倒地 Start/Loop/End 生命周期。 */
	bool bKnockDownActive = false;

	/** 当前架势触发轮次中是否已使用 Hit Break；阈值上方恢复后重置。 */
	bool bHitBreakTriggered = false;

	/** 当前架势轮次是否仍有资格触发一次 KnockDown。 */
	bool bKnockDownArmed = false;


	/** 已绑定架势变化回调的 ASC，EndPlay 时解除委托。 */
	TWeakObjectPtr<UEscapeAbilitySystemComponent> BoundPostureASC;

	/** 架势变化委托句柄，用于组件结束时精确移除自身回调。 */
	FDelegateHandle PostureChangedDelegateHandle;

	/** 当前 Hit/Hit Break 的控制计时器。 */
	FTimerHandle TimerHandle_HitReaction;

	/** 当前正在表现的受击反应类型，用于重复受击时保留原反应。 */
	EDamageReactionType ActiveDamageReactionType = EDamageReactionType::Hit;

	/** 当前由状态机启动并负责停止的 Hit/Hit Break Montage。 */
	TObjectPtr<UAnimMontage> ActiveReactionMontage = nullptr;

	enum class EKnockDownStage : uint8
	{
		Inactive,
		Start,
		Loop,
		Ending
	};

	/** 当前倒地流程所处阶段（防止 Tick 或回调重入重复切段）。 */
	EKnockDownStage ActiveKnockDownStage = EKnockDownStage::Inactive;

	/** 本轮倒地是否正在使用单 Montage 三段 Section 流程。 */
	bool bUsingUnifiedKnockDownMontage = false;

	/** 当前由状态机启动并负责推进阶段的 Knock Down Montage。 */
	TObjectPtr<UAnimMontage> ActiveKnockDownMontage = nullptr;

	enum class EAirLargeHitStage : uint8
	{
		Inactive,
		ToAir,
		FloorLoop,
		FloorEnd
	};

	/** 当前空中 Large Hit 动画链所处阶段。 */
	EAirLargeHitStage ActiveAirLargeHitStage = EAirLargeHitStage::Inactive;

	/** 当前由状态机负责推进的空中 Large Hit Montage。 */
	TObjectPtr<UAnimMontage> ActiveAirLargeHitMontage = nullptr;

	/** Hit Break 结束后是否应恢复当前空中 Large Hit 链。 */
	bool bResumeAirLargeHitAfterHitBreak = false;

	/** Knock Down Loop 最短持续时间是否已经结束。 */
	bool bKnockDownLoopMinimumElapsed = false;

	/** 进入 Dead 前是否处于 KnockDown；由下一次致死反应请求消费一次。 */
	bool bPendingKnockDownDeathContext = false;

	/** Knock Down Loop 最短持续时间计时器。 */
	FTimerHandle TimerHandle_KnockDownLoopMinimum;

	/** 本组件加锁时的 Controller，解锁时向同一控制器归还计数。 */
	TWeakObjectPtr<AController> MoveInputLockController;

	/** 当前是否持有一份移动输入忽略计数，防止重复加锁或释放。 */
	bool bHasMoveInputLock = false;

	FTimerHandle TimerHandle_Stun;


};

