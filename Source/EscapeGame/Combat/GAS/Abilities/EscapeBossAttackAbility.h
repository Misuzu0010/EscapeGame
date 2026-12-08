#pragma once

#include "CoreMinimal.h"
#include "AI/Boss/BossCombatTypes.h"
#include "Combat/Attack/EscapeAttackTypes.h"
#include "Combat/EscapeCombatType.h"
#include "Combat/GAS/EscapeGameplayAbility.h"
#include "EscapeBossAttackAbility.generated.h"

class UAbilityTask_PlayMontageAndWait;
class UAnimMontage;
class UAnimSequenceBase;
class UBossTacticalBrainComponent;
class UEscapeAttackRuntimeComponent;
class USkeletalMeshComponent;

/**
 * Boss 通用数据驱动攻击 Ability。
 * - 当宿主挂载 UBossTacticalBrainComponent + UBossCombatProfile 时，自动读取大脑选中的 FBossMoveDefinition，
 *   统一支持：武器骨骼轨迹检测（WeaponSockets）、球形范围 AOE（AreaSphere）、TAE 前摇跟踪转向曲线、
 *   局部/整招霸体（Window.Combat.SuperArmor）以及招中动态派生无缝切招（Window.AI.ComboBranch）；
 * - 当宿主未挂载战术大脑时，完全回退至默认字段与 AN_CombatTrace 路径，保证旧资产与自动化测试 100% 兼容。
 */
UCLASS()
class ESCAPEGAME_API UEscapeBossAttackAbility : public UEscapeGameplayAbility
{
	GENERATED_BODY()

public:
	UEscapeBossAttackAbility();

	/** 兼容无大脑模式时复用的默认攻击 Montage。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|Boss", meta = (DisplayName = "攻击蒙太奇"))
	TSoftObjectPtr<UAnimMontage> AttackMontage;

	/** Boss 动作倍率；基础攻击力统一来自 Boss 属性集。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|Boss", meta = (DisplayName = "伤害倍率"))
	float DamageMultiplier = 1.f;

	/** Boss 当前攻击架势伤害。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|Boss", meta = (DisplayName = "架势伤害"))
	float PostureDamage = 15.f;

	/** Boss 攻击显式提供的受击分档。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|Boss", meta = (DisplayName = "受击分档"))
	ECombatHitSize HitSize = ECombatHitSize::Normal;

	/** 攻击动画播放速率。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|Boss", meta = (ClampMin = "0.1", DisplayName = "播放速率"))
	float PlayRate = 1.f;

	/** Boss 攻击判定的最大目标距离；为 0 时沿用当前 Blackboard 目标位置，不额外限制距离。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|Boss", meta = (ClampMin = "0.0", DisplayName = "检测距离"))
	float TraceDistance = 0.f;

	/** Boss 攻击 Sweep 的半径，单位为 Unreal Units。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|Boss", meta = (ClampMin = "0.0", DisplayName = "检测半径"))
	float TraceRadius = 70.f;

	/** Boss 允许攻击目标处于前方的最大夹角；180 度表示不额外限制角度。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|Boss", meta = (ClampMin = "0.0", ClampMax = "180.0", DisplayName = "最大目标夹角"))
	float MaxTargetAngle = 180.f;

	/** 招式未配置 TurnSpeedSegments 时，首次命中窗口开启前使用的兜底前摇追踪角速度（度/秒）。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|Boss", meta = (ClampMin = "0.0", DisplayName = "默认前摇转向速率(度/秒)"))
	float DefaultWindupTurnRateDegPerSec = 220.f;

	/** 招中动态派生无缝切招时，首次命中窗口前保底的转向追踪角速度（度/秒），防止玩家滚背后派生砍空。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|Boss", meta = (ClampMin = "0.0", DisplayName = "连招派生保底转向速率(度/秒)"))
	float ComboBranchMinTurnRateDegPerSec = 260.f;

	/** 数据驱动 Boss 招式激活期间默认授予常驻霸体，防止玩家普通轻击打断大体型 Boss 长前摇（弹反/破势/倒地/处决仍正常打断）。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|Boss", meta = (DisplayName = "大脑招式默认霸体"))
	bool bGrantDefaultSuperArmorDuringBrainMoves = true;

	/** 校验目标是否落入 Boss 贴身内圈近战判定扇区（水平距离、正面/绕背半角与垂直高度带三重门禁）。 */
	static bool IsTargetWithinCloseRangeSector(
		const FBossMoveDefinition& MoveDef,
		const FVector& BossLocation,
		const FVector& BossForward2D,
		float BossCapsuleRadius,
		float BossCapsuleHalfHeight,
		const FVector& TargetLocation,
		float TargetCapsuleRadius,
		float TargetCapsuleHalfHeight);

	/** 根据蒙太奇 ANS 指定的部位标识与段内窗口序号，解析本次窗口需要同时激活的 Boss 部位检测通道列表。 */
	static void ResolveHitboxChannelsForWindow(
		const FBossMoveDefinition& MoveDef,
		FName RequestedChannelName,
		int32 WindowOrdinalInSegment,
		TArray<FBossHitboxChannel>& OutResolvedChannels);

	/** 预检 Boss 攻击前置条件（要求大脑已选有效招式或默认 AttackMontage 非空），避免空配置抖动。 */
	virtual bool CanActivateAbility(
		const FGameplayAbilitySpecHandle Handle,
		const FGameplayAbilityActorInfo* ActorInfo,
		const FGameplayTagContainer* SourceTags = nullptr,
		const FGameplayTagContainer* TargetTags = nullptr,
		OUT FGameplayTagContainer* OptionalRelevantTags = nullptr) const override;

protected:
	/** 收集默认攻击 Montage 与战术档案全部软引用 Montage 供授予时异步预加载。 */
	virtual void GatherPreloadMontagePaths(TArray<FSoftObjectPath>& OutPaths) const override;

	/** 绑定动画判定事件、同步仲裁器并播放行为树/大脑选中的 Boss 攻击动作。 */
	virtual void ActivateAbility(
		const FGameplayAbilitySpecHandle Handle,
		const FGameplayAbilityActorInfo* ActorInfo,
		const FGameplayAbilityActivationInfo ActivationInfo,
		const FGameplayEventData* TriggerEventData) override;

	/** 基类统一收尾钩子：解绑委托、停转向计时、回收霸体、关闭攻击实例并停播 Montage。 */
	virtual void OnEscapeAbilityEnd(
		const FGameplayAbilitySpecHandle Handle,
		const FGameplayAbilityActorInfo* ActorInfo,
		const FGameplayAbilityActivationInfo ActivationInfo,
		bool bReplicateEndAbility,
		bool bWasCancelled) override;

private:
	/** 解除当前 Ability 对 ASC 战斗窗口、近战检测与 Trace 事件的绑定。 */
	void UnbindCombatDelegates();

	/** 当前是否至少存在一个活跃的 Boss 近战多部位检测窗口。 */
	bool HasActiveMeleeDetectionWindow() const { return !ActiveMeleeWindows.IsEmpty(); }

	/** 结束当前窗口持有的 AttackRuntime 攻击实例（含 AreaSphere/Legacy 与所有活跃近战部位窗口）。 */
	void EndActiveWindowAttack();

	/** 启动一段具体招式（支持首次起手与招中 Window.AI.ComboBranch 无缝派生切换）。 */
	bool StartMoveSegment(const FBossMoveDefinition& MoveDef, bool bIsComboBranch);

	/** 构建当前活跃招式的统一攻击上下文。 */
	FEscapeAttackContext BuildActiveAttackContext(AActor* RestrictedTarget) const;

	/** 执行 AreaSphere 模式的球形范围判定，通过 AttackRuntime 提交敌对目标候选。 */
	void ExecuteAreaSphereHitCheck();

	/** WeaponSockets 窗口期执行贴身前方内圈协同扫掠，与武器轨迹共享同一 ActiveWindowAttackHandle 去重。 */
	void ExecuteCloseRangeInnerHitCheck();

	/** 启停攻击窗口期的 60Hz 持续协同判定计时器（服务 WeaponSockets 贴身内圈与 AreaSphere 持续窗口）。 */
	void StartHitWindowAssistTimer();
	void StopHitWindowAssistTimer();
	void TickHitWindowAssist();

	/** 对称增删本能力施加的 SuperArmor 标签，防止打断/退出泄漏。 */
	void SetMoveSuperArmorActive(bool bActive);
	void SetWindowSuperArmorActive(bool bActive);

	/** 启停 TAE Type 224 跟踪转向高频更新计时器。 */
	void StartTurnTrackingTimer();
	void StopTurnTrackingTimer();
	void TickTurnTracking();

	/** 获取宿主挂载的战术大脑组件（若存在）。 */
	UBossTacticalBrainComponent* GetBossTacticalBrain(const FGameplayAbilityActorInfo* ActorInfoOverride = nullptr) const;

	/** 获取 Boss 持有的攻击运行时组件（若存在）。 */
	UEscapeAttackRuntimeComponent* GetBossAttackRuntime() const;

	/** 读取黑板中的当前锁定目标 Actor。 */
	AActor* ResolveBlackboardTargetActor() const;

	/** Montage 正常播放完成时结束 Ability。 */
	UFUNCTION()
	void HandleMontageCompleted();

	/** Montage 开始淡出时通知仲裁器提前解锁后摇。 */
	UFUNCTION()
	void HandleMontageBlendOut();

	/** Montage 被其他动作打断时按取消状态结束 Ability。 */
	UFUNCTION()
	void HandleMontageInterrupted();

	/** Montage Task 被取消时按取消状态结束 Ability。 */
	UFUNCTION()
	void HandleMontageCancelled();

	/** 响应现存 Boss 蒙太奇的 AN_CombatTrace，将命中候选喂入统一攻击运行时/HitResolver 结算管线。 */
	UFUNCTION()
	void HandleCombatTraceRequested(FName DamageSourceBone);

	/** 响应 WeaponSockets 模式的 ANS_MeleeWeaponDetection 窗口开启，按部位通道并行启动胶囊/球形轨迹检测。 */
	UFUNCTION()
	void HandleMeleeDetectionBegin(
		USkeletalMeshComponent* SourceMesh,
		UAnimSequenceBase* Animation,
		int32 MontageInstanceId,
		FName HitboxChannelName);

	/** 响应 WeaponSockets 模式的 ANS_MeleeWeaponDetection 窗口关闭，精确关闭匹配部位的攻击实例。 */
	UFUNCTION()
	void HandleMeleeDetectionEnd(
		USkeletalMeshComponent* SourceMesh,
		UAnimSequenceBase* Animation,
		int32 MontageInstanceId,
		FName HitboxChannelName);

	/** 统一响应 AttackTrace、SuperArmor、AI.ComboBranch 与 MoveCancel 窗口开启。 */
	UFUNCTION()
	void HandleCombatWindowBegin(FGameplayTag WindowTag);

	/** 统一响应 AttackTrace 与 SuperArmor 窗口关闭。 */
	UFUNCTION()
	void HandleCombatWindowEnd(FGameplayTag WindowTag);

	/** 当前负责播放 Boss 攻击 Montage 的异步 Ability Task。 */
	UPROPERTY(Transient)
	TObjectPtr<UAbilityTask_PlayMontageAndWait> MontageTask;

	/** 当前正在播放的攻击 Montage 指针，用于校验窗口归属与读取当前播放时间。 */
	UPROPERTY(Transient)
	TObjectPtr<UAnimMontage> ActiveMontage;

	/** 当前正在执行的招式定义快照（数据驱动模式或旧 CDO 转换后的统一快照）。 */
	FBossMoveDefinition ActiveMoveDef;

	/** 当前攻击是否由战术大脑驱动（用于结束时对称回调 Brain->NotifyMoveFinished）。 */
	bool bDrivenByBrain = false;

	/** 单个处于激活中的 Boss 近战分部位检测窗口（支持同段动画多部位错峰或重叠并发）。 */
	struct FActiveBossMeleeWindow
	{
		int32 MontageInstanceId = INDEX_NONE;
		FName ChannelName = NAME_None;
		FEscapeAttackHandle AttackHandle;
	};

	/** 当前 AreaSphere/Legacy 判定窗口对应的攻击运行时实例句柄（每个判定窗口独立去重）。 */
	FEscapeAttackHandle ActiveWindowAttackHandle;

	/** 当前处于激活中的多部位近战检测窗口列表（每条对应一个独立 ANS_MeleeWeaponDetection 窗口）。 */
	TArray<FActiveBossMeleeWindow> ActiveMeleeWindows;

	/** 当前已开启的判定窗口序号，作为 CreateAttack 的段号标记。 */
	int32 AttackWindowSegmentIndex = 0;

	/** 当前招式段已开启的近战检测窗口顺序号（0 起算，供匿名 ANS 按 ActiveWindowIndex 匹配多部位）。 */
	int32 MeleeWindowOrdinalInSegment = 0;

	/** 当前动画是否处于允许响应攻击 Trace Notify 的窗口。 */
	bool bAttackTraceWindowActive = false;

	/** 当前招式是否已触发过本段 AI.ComboBranch 派生检查（防同一窗口重复触发）。 */
	bool bComboBranchEvaluatedThisSegment = false;

	/** 本招是否由 bGrantSuperArmorDuringMove 添加了霸体标签。 */
	bool bMoveSuperArmorApplied = false;

	/** 本招是否由 Window.Combat.SuperArmor 添加了局部霸体标签。 */
	bool bWindowSuperArmorApplied = false;

	/** 当前招式段是否由 Window.AI.ComboBranch 派生切换而来。 */
	bool bCurrentSegmentIsComboBranch = false;

	/** 当前招式段是否已进入过首次命中判定窗口（用于限制兜底前摇追踪绝不越界到挥砍后）。 */
	bool bHasEnteredHitWindowThisSegment = false;

	/** 跟踪转向高频更新计时器句柄。 */
	FTimerHandle TurnTrackingTimerHandle;

	/** 攻击判定窗口持续协同扫掠计时器句柄（WeaponSockets 贴身内圈 / AreaSphere 持续窗口）。 */
	FTimerHandle HitWindowAssistTimerHandle;

	/** 上次转向追踪步进时间，用于精确计算 DeltaSeconds。 */
	double LastTurnTrackingWorldTime = 0.0;
};
