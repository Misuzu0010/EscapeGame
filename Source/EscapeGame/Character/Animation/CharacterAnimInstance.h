// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimInstance.h"
#include "CharacterAnimInstance.generated.h"

/**
 * 
 */
class ACharacter;
class UCharacterMovementComponent;
class UWindSimulationComponent;
class UClothLODControllerComponent;
class USprintComponent;
class UEscapeAbilitySystemComponent;
class UCombatActionArbiterComponent;
struct FAnimNode_StateMachine;

/** 动作播放期间对基础移动状态机转换的约束策略。 */
UENUM(BlueprintType)
enum class ECharacterLocomotionTransitionPolicy : uint8
{
	/** Idle、Run 与 Jump 状态均按原有条件正常转换。 */
	AllowAll UMETA(DisplayName = "允许全部转换"),
	/** 暂停 Idle 与 Run 转换，但允许 Jump 状态链继续推进。 */
	BlockGroundTransitions UMETA(DisplayName = "禁止地面状态转换"),
	/** 暂停 Idle、Run 与 Jump 的全部状态转换。 */
	BlockAllTransitions UMETA(DisplayName = "禁止全部状态转换")
};

UCLASS()
class ESCAPEGAME_API UCharacterAnimInstance : public UAnimInstance
{
	GENERATED_BODY()
public:
	virtual void NativeInitializeAnimation() override;
	virtual void NativeThreadSafeUpdateAnimation(float DeltaTime) override; // 极致优化：使用线程安全更新
	// 游戏线程更新：用于安全地跨组件获取数据
	virtual void NativeUpdateAnimation(float DeltaSeconds) override;

	/** 设置当前动作对 Idle、Run、Jump 状态转换的约束。 */
	UFUNCTION(BlueprintCallable, Category = "Movement|Transition")
	void SetLocomotionTransitionPolicy(ECharacterLocomotionTransitionPolicy NewPolicy);

	/** 查询地面状态转换是否允许，供 AnimBP 的 Idle/Run 转换条件使用。 */
	UFUNCTION(BlueprintPure, Category = "Movement|Transition")
	bool CanTransitionGroundLocomotion() const;

	/** 查询跳跃状态转换是否允许，供 AnimBP 的 Jump 转换条件使用。 */
	UFUNCTION(BlueprintPure, Category = "Movement|Transition")
	bool CanTransitionJumpLocomotion() const;

	/** 只缓存一次脚步交接请求；实际节点修改在动画自身更新阶段执行。 */
	bool QueueDodgeRunHandoff(float NormalizedPhase);
protected:
	/** 闪避接跑使用的基础移动状态机名称。 */
	UPROPERTY(EditDefaultsOnly, Category = "Movement|Dodge Handoff", meta = (DisplayName = "接跑状态机"))
	FName DodgeRunStateMachineName = TEXT("MainLocomotion");

	/** 闪避结束后直接接入的循环跑状态，避免重播起跑动作。 */
	UPROPERTY(EditDefaultsOnly, Category = "Movement|Dodge Handoff", meta = (DisplayName = "接跑循环状态"))
	FName DodgeRunLoopStateName = TEXT("Run_Loop");

	/** 待消费的归一化相位，负值表示本帧没有闪避接跑请求。 */
	float PendingDodgeRunPhase = -1.f;

	/** 请求时解析的状态机节点索引，避免逐帧扫描动画图。 */
	int32 DodgeRunMachineNodeIndex = INDEX_NONE;

	/** 请求时解析的目标状态索引。 */
	int32 DodgeRunStateIndex = INDEX_NONE;

	/** 请求时解析的 RunLoop BlendSpace 播放器节点索引。 */
	int32 DodgeRunPlayerNodeIndex = INDEX_NONE;

	/** 停步状态的 BlendSpace 播放器索引，初始化时解析一次。 */
	int32 RunStopPlayerNodeIndex = INDEX_NONE;

	/** 循环跑状态的索引，用来排除起跑取消和落地进入停步的情况。 */
	int32 RunStopSourceStateIndex = INDEX_NONE;

	/** 上一帧脚步曲线给出的停步起播位置，负值表示没有有效采样。 */
	float RunStopEntryPhase = -1.f;

	/** 在停步状态初始化后、首次更新前设定一次起播位置。 */
	void OnRunStopEntered(const FAnimNode_StateMachine& Machine, int32 PreviousState, int32 NextState);

	UPROPERTY(Transient)
	TObjectPtr<ACharacter> OwnerCharacter;

	UPROPERTY(Transient)
	TObjectPtr<UCharacterMovementComponent>MovementComponent;
	// --- 输出给 Kawaii Physics 的变量 ---

	// --- 线程安全数据中转站 (GameThread 写入, WorkerThread 读取) ---
	// 【修改点】：缓存完整的速度向量，而不仅仅是标量
	// 极致优化：既不存盘（Transient），又允许蓝图读取（BlueprintReadOnly），还保证了 C++ 的封装性（AllowPrivateAccess）
	
	UPROPERTY(BlueprintReadOnly, Transient, Category = "Movement", meta = (AllowPrivateAccess = "true", DisplayName = "缓存速度"))
	FVector CachedVelocity = FVector::ZeroVector;

	UPROPERTY(BlueprintReadOnly, Transient, Category = "Movement", meta = (AllowPrivateAccess = "true", DisplayName = "垂直速度"))
	float VerticalVelocity = 0.0f;


	UPROPERTY(BlueprintReadOnly, Transient, Category = "Movement", meta = (AllowPrivateAccess = "true", DisplayName = "地面速度"))
	float GroundSpeed = 0.0f;

	/** 最后一个有效地面移动帧的速度，停步期间保持，用于选择同一份停步动作。 */
	UPROPERTY(BlueprintReadOnly, Transient, Category = "Movement|Stop", meta = (AllowPrivateAccess = "true", DisplayName = "停步起始速度"))
	float StopGroundSpeed = 0.0f;

	/** 最后一个有效地面移动帧的局部速度方向，避免减速时切换停步方向。 */
	UPROPERTY(BlueprintReadOnly, Transient, Category = "Movement|Stop", meta = (AllowPrivateAccess = "true", DisplayName = "停步起始方向"))
	float StopLocomotionAngle = 0.0f;

	UPROPERTY(Transient)
	float CachedClothLODFactor = 0.0f; // 缓存LOD因子

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Kawaii Physics|Output", meta = (DisplayName = "物理模拟混合权重"))
	float PhysicsAlpha = 1.0f;

	// 这里的 FakeWindForce 变成了真实的 KawaiiWind
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Kawaii Physics|Output", meta = (DisplayName = "物理模拟风力"))
	FVector KawaiiWind = FVector::ZeroVector;

	// 运行时头发阻尼：由移动速度插值驱动，输出给 Kawaii Physics。
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Kawaii Physics|Output", meta = (DisplayName = "运行时头发阻尼"))
	float RuntimeHairDamping = 1.35f;

	// 低速头发阻尼：待机或慢速移动时使用，保留更轻的摆动。
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Kawaii Physics|Output", meta = (DisplayName = "低速头发阻尼"))
	float HairDampingLowSpeed = 1.05f;

	// 高速头发阻尼：跑动时提高阻尼，防止发束乱甩。
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Kawaii Physics|Output", meta = (DisplayName = "高速头发阻尼"))
	float HairDampingHighSpeed = 1.35f;

	// --- 线程安全数据中转站 (GameThread 写入, WorkerThread 读取) ---
	/** 游戏线程缓存的当前世界时间（秒），供并行动画线程安全计算跑步头发弹跳相位，避免工作线程调用 GetWorld()。 */
	float CachedWorldTimeSeconds = 0.0f;

	UPROPERTY(BlueprintReadOnly, Category = "Movement", meta = (AllowPrivateAccess = "true", DisplayName = "应当移动"))
	bool bShouldMove= false;

	// 是否在空中
	UPROPERTY(BlueprintReadOnly, Category = "Movement", meta = (AllowPrivateAccess = "true", DisplayName = "正在下落"))
	bool bIsFalling = false;

	UPROPERTY(BlueprintReadOnly, Category = "Movement", meta = (AllowPrivateAccess = "true", DisplayName = "正在奔跑"))
	bool bIsRunning = false;

	/** 状态机当前是否处于 Stunned，供 AnimBP 的 Stunned 状态转换读取。 */
	UPROPERTY(BlueprintReadOnly, Transient, Category = "Combat|Hit Reaction", meta = (AllowPrivateAccess = "true", DisplayName = "处于眩晕状态"))
	bool bIsStunned = false;

	/** 角色当前是否处于潜行下蹲状态。 */
	UPROPERTY(BlueprintReadOnly, Transient, Category = "Movement", meta = (AllowPrivateAccess = "true", DisplayName = "处于下蹲状态"))
	bool bIsCrouching = false;

	/** 角色上层是否处于交战警戒模式（区分脱战/交战拔刀动作层）。 */
	UPROPERTY(BlueprintReadOnly, Transient, Category = "Combat|FSM", meta = (AllowPrivateAccess = "true", DisplayName = "处于交战模式"))
	bool bIsInCombat = false;

	// 当前动作对基础移动状态机转换施加的临时约束，默认保持原有转换行为。
	UPROPERTY(BlueprintReadOnly, Transient, Category = "Movement|Transition", meta = (AllowPrivateAccess = "true", DisplayName = "移动状态转换策略"))
	ECharacterLocomotionTransitionPolicy LocomotionTransitionPolicy = ECharacterLocomotionTransitionPolicy::AllowAll;

	// 起跳前是否处于有移动意图的地面跑动中，供 Jump_End 选择落地后的状态。
	UPROPERTY(BlueprintReadOnly, Transient, Category = "Movement", meta = (AllowPrivateAccess = "true", DisplayName = "从跑步循环起跳"))
	bool bJumpedFromRunLoop = false;

	// 缓存上一帧的地面移动意图，用于在刚进入空中时记录起跳来源。
	bool bWasMovingOnGround = false;
	
	

	// --- 动画匹配专用缓存 ---
	UPROPERTY(BlueprintReadOnly, Transient, Category = "Movement", meta = (AllowPrivateAccess = "true", DisplayName = "缓存旋转"))
	FRotator CachedRotation = FRotator::ZeroRotator;

	// 当前移动角度 (-180 到 180)
	UPROPERTY(BlueprintReadOnly, Transient, Category = "Movement", meta = (AllowPrivateAccess = "true", DisplayName = "移动角度"))
	float LocomotionAngle = 0.0f;

	// 动态播放速率 (用于对齐脚步)
	UPROPERTY(BlueprintReadOnly, Transient, Category = "Movement", meta = (AllowPrivateAccess = "true", DisplayName = "移动动画播放速率"))
	float LocomotionPlayRate = 1.0f;

	// 动画资产的标准奔跑速度 (TA 需要根据具体的跑步动画位移速度来设定此值)
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Movement|Config", meta = (DisplayName = "动画标准奔跑速度"))
	float AuthoredRunSpeed = 300.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Kawaii Physics|Run Bounce", meta = (DisplayName = "跑步头发弹跳力"))
	FVector HairRunBounceForce = FVector::ZeroVector;
	
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Kawaii Physics|Run Bounce", meta = (DisplayName = "跑步头发弹跳强度"))
	float HairRunBounceStrength = 120.f;
	
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Kawaii Physics|Run Bounce", meta = (DisplayName = "跑步头发弹跳频率"))
	float HairRunBounceFrequency = 2.6f;
	
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Kawaii Physics|Run Bounce", meta = (DisplayName = "头发弹跳最小速度"))
	float HairRunBounceMinSpeed=120.f;
	
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Kawaii Physics|Run Bounce", meta = (DisplayName = "头发弹跳最大速度"))
	float HairRunBounceMaxSpeed=600.f;
	

	// --- 内部缓存的组件指针 ---
	TWeakObjectPtr<UWindSimulationComponent>WindComponent;
	TWeakObjectPtr<UClothLODControllerComponent> ClothLODComponent; // 【新增】缓存LOD组件
	TWeakObjectPtr<USprintComponent>SprintComp;
	/** 缓存角色 GAS ASC，直接以 State.Debuff.Stun 驱动 AnimBP::bIsStunned。 */
	TWeakObjectPtr<UEscapeAbilitySystemComponent> CachedASC;
	TWeakObjectPtr<UCombatActionArbiterComponent> CombatArbiterComp;

private:
	/** 动画更新线程内消费请求，不跨线程直接修改运行节点。 */
	void ApplyDodgeRunHandoff();
};
