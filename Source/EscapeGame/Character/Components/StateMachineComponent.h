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
	Idle        UMETA(DisplayName = "Idle"),
	Moving      UMETA(DisplayName = "Moving"),
	Attacking   UMETA(DisplayName = "Attacking"),
	Sprinting   UMETA(DisplayName = "Sprinting"), // 记得和 SprintComponent 同步
	Stunned     UMETA(DisplayName = "Stunned"),
	Dead        UMETA(DisplayName = "Dead"),
	KnockDown   UMETA(DisplayName = "Knock Down"),
	HitReact    UMETA(DisplayName = "Hit React")
};

UENUM(BlueprintType)
enum class EDamageReactionType : uint8
{
	Hit UMETA(DisplayName = "Hit"),
	HitBreak UMETA(DisplayName = "Hit Break"),
	KnockDown UMETA(DisplayName = "Knock Down"),
	Stun UMETA(DisplayName = "Stun"),
	Death UMETA(DisplayName = "Death")
};

UENUM(BlueprintType)
enum class EDamageReactionDirection : uint8
{
	Front UMETA(DisplayName = "Front"),
	Back UMETA(DisplayName = "Back"),
	Left UMETA(DisplayName = "Left"),
	Right UMETA(DisplayName = "Right")
};

UENUM(BlueprintType)
enum class EKnockDownDeathVariant : uint8
{
	Unspecified UMETA(DisplayName = "Unspecified"),
	DeathB UMETA(DisplayName = "Death B"),
	DeathF UMETA(DisplayName = "Death F")
};

USTRUCT(BlueprintType)
struct ESCAPEGAME_API FKnockDownDeathDirectionMapping
{
	GENERATED_BODY()

	/** 正面致死攻击对应的倒地 Death 变体。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|Knock Down|Death")
	EKnockDownDeathVariant Front = EKnockDownDeathVariant::DeathB;

	/** 背面致死攻击对应的倒地 Death 变体。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|Knock Down|Death")
	EKnockDownDeathVariant Back = EKnockDownDeathVariant::DeathF;

	/** 左侧致死攻击对应的倒地 Death 变体；角色需配置。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|Knock Down|Death")
	EKnockDownDeathVariant Left = EKnockDownDeathVariant::Unspecified;

	/** 右侧致死攻击对应的倒地 Death 变体；角色需配置。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|Knock Down|Death")
	EKnockDownDeathVariant Right = EKnockDownDeathVariant::Unspecified;
};

USTRUCT(BlueprintType)
struct ESCAPEGAME_API FHitReactionMontageSet
{
	GENERATED_BODY()

	/** 正面普通 Hit Montage。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|Hit Reaction")
	TObjectPtr<UAnimMontage> Front = nullptr;

	/** 背面普通 Hit Montage。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|Hit Reaction")
	TObjectPtr<UAnimMontage> Back = nullptr;

	/** 左侧普通 Hit Montage。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|Hit Reaction")
	TObjectPtr<UAnimMontage> Left = nullptr;

	/** 右侧普通 Hit Montage。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|Hit Reaction")
	TObjectPtr<UAnimMontage> Right = nullptr;
};

USTRUCT(BlueprintType)
struct ESCAPEGAME_API FDamageReactionSelection
{
	GENERATED_BODY()

	/** 本次受击优先级判断选出的反应类型。 */
	UPROPERTY(BlueprintReadOnly, Category = "Combat|Hit Reaction")
	EDamageReactionType ReactionType = EDamageReactionType::Hit;

	/** 普通 Hit 使用的攻击数据分档。 */
	UPROPERTY(BlueprintReadOnly, Category = "Combat|Hit Reaction")
	ECombatHitSize HitSize = ECombatHitSize::Normal;

	/** 普通 Hit 根据攻击来源相对角色朝向选择的方向。 */
	UPROPERTY(BlueprintReadOnly, Category = "Combat|Hit Reaction")
	EDamageReactionDirection Direction = EDamageReactionDirection::Front;

	/** Hit Break 反应配置的 Montage；其他结果由后续状态流程选择表现。 */
	UPROPERTY(BlueprintReadOnly, Category = "Combat|Hit Reaction")
	TObjectPtr<UAnimMontage> ReactionMontage = nullptr;

	/** 为 false 时保留当前反应，不重新启动动画或刷新对应生命周期。 */
	UPROPERTY(BlueprintReadOnly, Category = "Combat|Hit Reaction")
	bool bShouldStartReaction = true;

	/** 本次是已配置动画链的空中 Large Hit，使用 To_Air/Loop/End 流程。 */
	UPROPERTY(BlueprintReadOnly, Category = "Combat|Hit Reaction")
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
    UPROPERTY(BlueprintAssignable, Category = "State Machine")
    FOnStateChanged OnStateChanged;

	/** 兼容旧监听者的受击结算通知；新表现流程应使用已完成选择的 OnDamageReactionSelected。 */
	UPROPERTY(BlueprintAssignable, Category = "Combat|Hit Reaction")
	FOnDamageReactionRequested OnDamageReactionRequested;

	/** 受击结算后的统一状态/动画选择结果，供后续表现流程接管。 */
	UPROPERTY(BlueprintAssignable, Category = "Combat|Hit Reaction")
	FOnDamageReactionSelected OnDamageReactionSelected;

	/** 是否对该角色启用架势阈值与 Hit Break 规则；启用时必须配置正数阈值。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|Hit Reaction")
	bool bPostureReactionEnabled = false;

	/** 该角色首次跌破此架势值时触发 Hit Break；仅在启用架势规则时读取。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|Hit Reaction", meta = (ClampMin = "0.01"))
	float HitBreakThreshold = 0.f;

	/** 该角色 Hit Break 反应使用的 Montage。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|Hit Reaction")
	TObjectPtr<UAnimMontage> HitBreakMontage = nullptr;

	/** 该角色普通 Hit 的方向 Montage 配置。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|Hit Reaction")
	FHitReactionMontageSet NormalHitMontages;

	/** 该角色 Large Hit 的方向 Montage 配置。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|Hit Reaction")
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
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|Hit Reaction", meta = (ClampMin = "0.01"))
	float HitReactionDuration = 0.2f;

	/** Hit Break 的控制时长，可按角色覆盖。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|Hit Reaction", meta = (ClampMin = "0.01"))
	float HitBreakDuration = 0.5f;

	/** Knock Down Start 阶段使用的 Montage。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|Knock Down")
	TObjectPtr<UAnimMontage> KnockDownStartMontage = nullptr;

	/** Knock Down Loop 阶段使用的 Montage。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|Knock Down")
	TObjectPtr<UAnimMontage> KnockDownLoopMontage = nullptr;

	/** Knock Down Loop 的最短持续时间，实际值不会低于 2 秒。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|Knock Down", meta = (ClampMin = "2.0"))
	float KnockDownLoopMinimumDuration = 2.f;

	/** Knock Down End 阶段使用的 Montage。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|Knock Down")
	TObjectPtr<UAnimMontage> KnockDownEndMontage = nullptr;

	/** Knock Down Death_B 变体 Montage。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|Knock Down|Death")
	TObjectPtr<UAnimMontage> KnockDownDeathBMontage = nullptr;

	/** Knock Down Death_F 变体 Montage。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|Knock Down|Death")
	TObjectPtr<UAnimMontage> KnockDownDeathFMontage = nullptr;

	/** 按致死受击方向选择 Death_B/F 的映射；左右方向应按角色资产设置。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|Knock Down|Death")
	FKnockDownDeathDirectionMapping KnockDownDeathDirectionMapping;

	/** 根据已结算的受击上下文、属性和角色配置选择统一反应，并广播结果供表现流程接管。 */
	UFUNCTION(BlueprintCallable, Category = "Combat|Hit Reaction")
	void RequestDamageReaction(const FCombatDamageContext& DamageContext, const FCombatDamageResult& DamageResult);

	//状态机核心函数
	UFUNCTION(BlueprintCallable, Category = "State Machine")
	void SetState(ECharacterState NewState);

	// 申请进入眩晕（外部调用，比如被怪打了）
	UFUNCTION(BlueprintCallable, Category = "Combat")
	void ApplyStun(float Duration);

	// 申请死亡
	UFUNCTION(BlueprintCallable, Category = "Combat")
	void ApplyDeath();

    // === 缓存的引用 (关键！以后就靠它指挥角色) ===
protected:
	
	void OnStunFinished();
	/** 普通 Hit 或 Hit Break 到期后解除限时状态。 */
	void OnHitReactionFinished();
	/** 中断当前 Hit/Hit Break Montage 并清理其计时器。 */
	void ClearHitReaction();
	/** 启动已选出的 Hit/Hit Break 状态、Montage 和硬直计时。 */
	void StartHitReaction(const FDamageReactionSelection& Selection);
	/** 按受击方向和普通/Large 分档读取本角色配置的 Montage。 */
	UAnimMontage* GetHitReactionMontage(ECombatHitSize HitSize, EDamageReactionDirection Direction) const;
	/** 为本组件持有一份控制器移动输入锁，不修改物理移动状态。 */
	void LockMoveInputForHardControl();
	/** 成对释放本组件的输入锁，保留其他系统持有的忽略计数。 */
	void RestoreMoveInputAfterHardControl();
	/** 开始 Knock Down Start→Loop→End 生命周期。 */
	void StartKnockDown();
	/** 播放 Knock Down Loop 并启动最短持续时间计时。 */
	void StartKnockDownLoop();
	/** 播放或重播 Knock Down Loop，不重置最短持续时间。 */
	void PlayKnockDownLoopMontage();
	/** Loop 计时到期后允许进入 End。 */
	void OnKnockDownLoopMinimumElapsed();
	/** 当前阶段 Montage 结束时推进倒地生命周期。 */
	void OnKnockDownMontageEnded(UAnimMontage* Montage, bool bInterrupted);
	/** Loop 满足最短时间且角色着地后播放 End。 */
	void TryFinishKnockDownLoop();
	/** 清理倒地计时、Montage 和阶段状态。 */
	void ClearKnockDown(bool bRestoreMoveInput);
	/** 按致死攻击方向获取倒地 Death Montage。 */
	UAnimMontage* GetKnockDownDeathMontage(EDamageReactionDirection Direction) const;
	/** 启动空中 Large Hit 链；恢复路径从 Loop 开始，落地时直接播放 End。 */
	void StartAirLargeHitChain(bool bResumeAtFloorLoop);
	/** 播放指定空中受击阶段并注册阶段完成回调。 */
	void PlayAirLargeHitStage(UAnimMontage* Montage, uint8 Stage);
	/** 空中受击阶段结束后推进 To_Air、Loop、End 生命周期。 */
	void OnAirLargeHitMontageEnded(UAnimMontage* Montage, bool bInterrupted);
	/** 角色着地后将 Loop 转为 End。 */
	void TryProgressAirLargeHitChain();
	/** 清理空中 Large Hit 动画链与后续恢复标记。 */
	void ClearAirLargeHitChain(bool bClearResumeState);
	/** 监听架势属性变化，只有真实恢复到阈值上方才重置 Hit Break 资格。 */
	void BindPostureChangeDelegate();
	/** 架势变化回调；低于或等于阈值时保留本轮 Hit Break 标记。 */
	void HandlePostureChanged(const FOnAttributeChangeData& ChangeData);

private:
	UPROPERTY(VisibleAnywhere, Category = "State Machine", meta = (AllowPrivateAccess = "true"))
	ECharacterState CurrentState;

	/** 当前架势触发轮次中是否已使用 Hit Break；阈值上方恢复后重置。 */
	bool bHitBreakTriggered = false;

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

