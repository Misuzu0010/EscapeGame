#pragma once

#include "CoreMinimal.h"
#include "Combat/EscapeCombatType.h"
#include "GameplayTagContainer.h"
#include "BossCombatTypes.generated.h"

class UAnimMontage;

/** Boss 攻击命中检测模式：支持武器骨骼真实轨迹、震地/旋风范围球体与旧单目标 Sweep 兼容。 */
UENUM(BlueprintType)
enum class EBossHitDetectionMode : uint8
{
	/** 沿 Boss 骨架武器插槽（StartSocket -> EndSocket）执行连续胶囊体轨迹扫掠。 */
	WeaponSockets UMETA(DisplayName = "武器骨骼轨迹检测"),
	/** 在攻击窗口开启时以 Boss（含前方偏移）为中心执行球形范围判定，适合震地/旋风/吼叫震波。 */
	AreaSphere UMETA(DisplayName = "球形范围AOE判定"),
	/** 保留兼容旧 Boss 蒙太奇的 AN_CombatTrace 黑板目标 Sweep。 */
	LegacyTargetSweep UMETA(DisplayName = "旧黑板目标Sweep")
};

/** Boss 读指令观察触发器：严格读取目标公开战斗状态/标签与相对空间，不直接窥探玩家键盘输入。 */
UENUM(BlueprintType)
enum class EBossPlayerObservationTrigger : uint8
{
	None UMETA(DisplayName = "无"),
	/** 目标处于喝药/使用道具态（State.Master.UsingItem / Action.State.UsingItem）。 */
	PlayerUsingItem UMETA(DisplayName = "玩家喝药/使用道具"),
	/** 目标处于闪避或翻滚态（State.Master.Dodging / Action.State.Rolling）。 */
	PlayerDodgingOrRolling UMETA(DisplayName = "玩家闪避/翻滚"),
	/** 目标处于战技架势态（State.Master.Stance / Action.State.Stance）。 */
	PlayerStance UMETA(DisplayName = "玩家蓄力架势"),
	/** 目标处于主动出招态（State.Master.Attacking / Action.State.Attacking）。 */
	PlayerAttacking UMETA(DisplayName = "玩家主动出招"),
	/** 目标绕至 Boss 身后区域（相对正面半角超过 110 度）。 */
	PlayerBehindBoss UMETA(DisplayName = "玩家绕背")
};

/** Boss 上层战术意图状态（归属 AI 战术大脑，不写入下层动作主态 EMasterCombatState）。 */
UENUM(BlueprintType)
enum class EBossTacticalIntent : uint8
{
	Idle UMETA(DisplayName = "待命"),
	Approach UMETA(DisplayName = "逼近对齐"),
	CommitAttack UMETA(DisplayName = "执行招式"),
	ReactiveCounter UMETA(DisplayName = "读指令惩罚"),
	StrafeLeft UMETA(DisplayName = "左绕行对峙"),
	StrafeRight UMETA(DisplayName = "右绕行对峙"),
	Retreat UMETA(DisplayName = "拉距后撤"),
	PhaseTransition UMETA(DisplayName = "转阶段演出")
};

/** 招式前摇跟踪转向分段（对标法环 TAE Type 224 SetTurnSpeed：蓄力期追踪，落斧前锁死朝向）。 */
USTRUCT(BlueprintType)
struct ESCAPEGAME_API FBossTurnSpeedSegment
{
	GENERATED_BODY()

	/** 跟踪窗口起始时间（秒，相对蒙太奇起播点）。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat|Boss", meta = (ClampMin = "0.0", DisplayName = "起始时间(秒)"))
	float StartTime = 0.f;

	/** 跟踪窗口结束时间（秒，相对蒙太奇起播点）。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat|Boss", meta = (ClampMin = "0.0", DisplayName = "结束时间(秒)"))
	float EndTime = 0.f;

	/** 该时间段内允许的最大水平转向角速度（度/秒；0 表示锁死朝向）。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat|Boss", meta = (ClampMin = "0.0", DisplayName = "转向角速度(度/秒)"))
	float TurnSpeedDegPerSec = 0.f;
};

/** 招中动态派生分支规则（在 Window.AI.ComboBranch 开启时根据玩家实时位置与状态决定变招或收手）。 */
USTRUCT(BlueprintType)
struct ESCAPEGAME_API FBossComboBranchRule
{
	GENERATED_BODY()

	/** 命中条件后无缝交叉融合切换到的下一段招式 ID。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat|Boss", meta = (DisplayName = "派生目标招式ID"))
	FName NextMoveId = NAME_None;

	/** 生效最低阶段（2=基础阶段，3=狂暴阶段）。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat|Boss", meta = (ClampMin = "1", ClampMax = "5", DisplayName = "最低生效阶段"))
	int32 MinPhase = 2;

	/** 允许触发派生的最小目标距离（厘米）。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat|Boss", meta = (ClampMin = "0.0", DisplayName = "最小触发距离"))
	float MinRange = 0.f;

	/** 允许触发派生的最大目标距离（厘米）。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat|Boss", meta = (ClampMin = "0.0", DisplayName = "最大触发距离"))
	float MaxRange = 650.f;

	/** 允许触发派生的目标相对正面最大半角（度）。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat|Boss", meta = (ClampMin = "0.0", ClampMax = "180.0", DisplayName = "最大相对半角"))
	float MaxHalfAngle = 120.f;

	/** 可选的玩家状态过滤；为 None 时仅看距离与角度。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat|Boss", meta = (DisplayName = "限定玩家状态"))
	EBossPlayerObservationTrigger RequiredPlayerState = EBossPlayerObservationTrigger::None;

	/** 该派生分支在符合条件的候选池中的相对权重。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat|Boss", meta = (ClampMin = "0.0", DisplayName = "派生权重"))
	float BranchWeight = 50.f;

	/** 整体触发概率（0~1），允许保留一部分“到此收招”的喘息空档。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat|Boss", meta = (ClampMin = "0.0", ClampMax = "1.0", DisplayName = "触发概率"))
	float TriggerChance = 0.65f;
};

/** Boss 单个身体部位或武器的近战伤害检测通道（支持双骨骼/插槽胶囊体与单骨骼球形扫掠）。 */
USTRUCT(BlueprintType)
struct ESCAPEGAME_API FBossHitboxChannel
{
	GENERATED_BODY()

	/** 部位标识名（如 Axe、LeftHand、Tail、DragonHead）；与蒙太奇 ANS_MeleeWeaponDetection.HitboxChannelName 对应。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Detection", meta = (DisplayName = "部位标识名"))
	FName ChannelName = NAME_None;

	/** 检测起点骨骼或插槽名（位于 Boss SkeletalMesh，可直接填写骨骼名如 L_Hand、R_Ax1、DragonHead）。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Detection", meta = (DisplayName = "起点骨骼/插槽"))
	FName StartSocket = NAME_None;

	/** 检测终点骨骼或插槽名；留空时自动退化为以起点为中心的单点球形扫掠（适配拳、肘、脚、龙头等部位）。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Detection", meta = (DisplayName = "终点骨骼/插槽(可留空)"))
	FName EndSocket = NAME_None;

	/** 该部位胶囊体或球体扫掠半径（厘米；<=0 时回退使用招式默认 DetectionRadius）。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Detection", meta = (ClampMin = "0.0", DisplayName = "部位检测半径(厘米)"))
	float Radius = 0.f;

	/** 当蒙太奇 ANS 未填部位标识时的生效窗口序号（-1=所有匿名窗口均启用；>=0=仅第 N 个窗口启用，0 为首段）。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Detection", meta = (ClampMin = "-1", DisplayName = "匿名窗口生效序号(-1全部)"))
	int32 ActiveWindowIndex = -1;
};

/** 单条 Boss 招式的数据驱动完整定义，由 UBossCombatProfile 统一承载。 */
USTRUCT(BlueprintType)
struct ESCAPEGAME_API FBossMoveDefinition
{
	GENERATED_BODY()

	/** 招式唯一标识（供冷却表、派生表、读指令表与日志引用）。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Identity", meta = (DisplayName = "招式ID"))
	FName MoveId = NAME_None;

	/** 招式可读中文名（用于调试 HUD 与日志排查）。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Identity", meta = (DisplayName = "招式显示名"))
	FText DisplayName;

	/** 该招式对应的攻击蒙太奇（软引用，支持异步预加载）。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Animation", meta = (DisplayName = "攻击蒙太奇"))
	TSoftObjectPtr<UAnimMontage> AttackMontage;

	/** 动作播放速率。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Animation", meta = (ClampMin = "0.1", DisplayName = "播放速率"))
	float PlayRate = 1.f;

	/** 生效阶段下限（2=Phase2基础阶段，3=Phase3狂暴阶段）。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Selection", meta = (ClampMin = "1", ClampMax = "5", DisplayName = "最低生效阶段"))
	int32 MinPhase = 2;

	/** 生效阶段上限。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Selection", meta = (ClampMin = "1", ClampMax = "5", DisplayName = "最高生效阶段"))
	int32 MaxPhase = 3;

	/** 起手期望最小距离（厘米）。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Selection", meta = (ClampMin = "0.0", DisplayName = "最小有效距离"))
	float MinRange = 0.f;

	/** 起手期望最大距离（厘米）。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Selection", meta = (ClampMin = "0.0", DisplayName = "最大有效距离"))
	float MaxRange = 480.f;

	/** 允许起手的最小相对半角（度；常规正面招式为 0，绕背反击可设为 100）。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Selection", meta = (ClampMin = "0.0", ClampMax = "180.0", DisplayName = "最小相对半角"))
	float MinHalfAngle = 0.f;

	/** 允许起手的最大相对半角（度）。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Selection", meta = (ClampMin = "0.0", ClampMax = "180.0", DisplayName = "最大相对半角"))
	float MaxHalfAngle = 80.f;

	/** 非冷却期的基础抽选权重。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Selection", meta = (ClampMin = "0.0", DisplayName = "基础权重"))
	float BaseWeight = 30.f;

	/** 法环 SetCoolTime 冷却时长（秒）。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Selection", meta = (ClampMin = "0.0", DisplayName = "冷却时长(秒)"))
	float CooldownSeconds = 4.0f;

	/** 处于冷却期内的降权值（0=冷却期禁用；>0=降频兜底防发呆）。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Selection", meta = (ClampMin = "0.0", DisplayName = "冷却期降权"))
	float CooldownWeight = 0.f;

	/** 允许连续释放本招的最大次数（1 表示不可连续复读两次）。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Selection", meta = (ClampMin = "1", DisplayName = "最大连续使用次数"))
	int32 MaxConsecutiveUses = 1;

	/** 仅作为招中派生或读指令专属招，不参与常规随机起手选招。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Selection", meta = (DisplayName = "仅限派生/读指令触发"))
	bool bOnlyFollowUpOrCounter = false;

	/** 招式动作伤害倍率（乘以 Boss 属性集 AttackPower）。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat", meta = (ClampMin = "0.0", DisplayName = "伤害倍率"))
	float DamageMultiplier = 1.0f;

	/** 招式造成的架势伤害。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat", meta = (ClampMin = "0.0", DisplayName = "架势伤害"))
	float PostureDamage = 18.f;

	/** 受击分档（控制玩家受击硬直/击飞表现）。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat", meta = (DisplayName = "受击分档"))
	ECombatHitSize HitSize = ECombatHitSize::Normal;

	/** 招式全周期是否默认授予霸体；关闭时可仅依赖蒙太奇局部 Window.Combat.SuperArmor。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat", meta = (DisplayName = "全招常驻霸体"))
	bool bGrantSuperArmorDuringMove = false;

	/** 本招命中检测方式（武器骨骼轨迹 / 球形AOE / 旧Sweep）。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Detection", meta = (DisplayName = "命中检测模式"))
	EBossHitDetectionMode HitDetectionMode = EBossHitDetectionMode::WeaponSockets;

	/** WeaponSockets 模式下武器轨迹起点插槽（位于 Boss SkeletalMesh）。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Detection", meta = (DisplayName = "武器起点插槽"))
	FName WeaponStartSocket = TEXT("BossAxe_Start");

	/** WeaponSockets 模式下武器轨迹终点插槽（位于 Boss SkeletalMesh）。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Detection", meta = (DisplayName = "武器终点插槽"))
	FName WeaponEndSocket = TEXT("BossAxe_End");

	/** 多部位/多槽位近战检测通道列表（如斧头+左手+尾部并发或分段激活）；留空时自动回退至 WeaponStartSocket/WeaponEndSocket。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Detection", meta = (DisplayName = "多部位检测通道列表"))
	TArray<FBossHitboxChannel> HitboxChannels;

	/** 武器胶囊体半径或 AOE 球体判定半径（厘米）。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Detection", meta = (ClampMin = "1.0", DisplayName = "判定半径(厘米)"))
	float DetectionRadius = 60.f;

	/** AreaSphere 模式下判定圆心沿 Boss 前方的偏移距离（厘米）。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Detection", meta = (DisplayName = "AOE前方偏移(厘米)"))
	float AoeForwardOffset = 140.f;

	/** WeaponSockets 模式下是否启用贴身前方内圈协同扫掠，填补大体型 Boss 长柄武器内圈与高弧线导致的贴脸盲区。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Detection", meta = (DisplayName = "启用贴身内圈协同判定"))
	bool bEnableCloseRangeInnerSweep = true;

	/** 贴身内圈扫掠覆盖距离（厘米；0 表示自动按 Boss胶囊体半径 + Max(DetectionRadius*2.2, 150) 计算）。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Detection", meta = (ClampMin = "0.0", DisplayName = "贴身内圈覆盖距离(厘米)"))
	float CloseRangeReach = 0.f;

	/** 贴身内圈扫掠允许的最大相对正面半角（度；0 表示自动从招式 MaxHalfAngle 推导并保留绕背安全区）。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Detection", meta = (ClampMin = "0.0", ClampMax = "180.0", DisplayName = "贴身内圈判定半角(度)"))
	float CloseRangeHalfAngle = 0.f;

	/** 招式收尾后进入对峙绕行喘息期的概率（对标法环 afterActOdds）。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Pacing", meta = (ClampMin = "0.0", ClampMax = "1.0", DisplayName = "招后对峙概率"))
	float AfterActSpacingOdds = 0.45f;

	/** 进入对峙喘息时的建议持续时长（秒）。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Pacing", meta = (ClampMin = "0.0", DisplayName = "招后对峙时长(秒)"))
	float PostMoveSpacingDuration = 1.4f;

	/** 前摇跟踪转向速率分段表（来自 TAE Type 224）。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tracking", meta = (DisplayName = "跟踪转向分段"))
	TArray<FBossTurnSpeedSegment> TurnSpeedSegments;

	/** 招中 Window.AI.ComboBranch 动态派生分支列表。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combo", meta = (DisplayName = "招中动态派生列表"))
	TArray<FBossComboBranchRule> ComboBranches;
};

/** Boss 读指令响应规则（对标法环表式 InterruptTable，附带拟人反应延迟与独立冷却）。 */
USTRUCT(BlueprintType)
struct ESCAPEGAME_API FBossReactionRule
{
	GENERATED_BODY()

	/** 规则标识名（用于冷却跟踪与日志输出）。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Reaction", meta = (DisplayName = "规则名称"))
	FName RuleName = NAME_None;

	/** 监听的玩家公开状态触发器。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Reaction", meta = (DisplayName = "触发状态"))
	EBossPlayerObservationTrigger Trigger = EBossPlayerObservationTrigger::PlayerUsingItem;

	/** 生效阶段下限。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Reaction", meta = (ClampMin = "1", ClampMax = "5", DisplayName = "最低生效阶段"))
	int32 MinPhase = 2;

	/** 生效阶段上限。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Reaction", meta = (ClampMin = "1", ClampMax = "5", DisplayName = "最高生效阶段"))
	int32 MaxPhase = 3;

	/** 触发距离下限（厘米）。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Reaction", meta = (ClampMin = "0.0", DisplayName = "最小触发距离"))
	float MinRange = 0.f;

	/** 触发距离上限（厘米）。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Reaction", meta = (ClampMin = "0.0", DisplayName = "最大触发距离"))
	float MaxRange = 1200.f;

	/** 触发时目标允许的最大相对半角（度）。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Reaction", meta = (ClampMin = "0.0", ClampMax = "180.0", DisplayName = "最大相对半角"))
	float MaxHalfAngle = 180.f;

	/** 拟人反应延迟（秒）：玩家该动作持续达到此时长后 Boss 才会察觉并响应，杜绝 0 帧读键作弊感。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Reaction", meta = (ClampMin = "0.0", DisplayName = "拟人反应延迟(秒)"))
	float ReactionDelaySeconds = 0.20f;

	/** 满足延迟后的触发概率（0~1）。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Reaction", meta = (ClampMin = "0.0", ClampMax = "1.0", DisplayName = "触发概率"))
	float TriggerProbability = 0.80f;

	/** 本规则触发后的独立冷却时长（秒），防止 Boss 机械无限读指令。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Reaction", meta = (ClampMin = "0.0", DisplayName = "规则冷却时长(秒)"))
	float RuleCooldownSeconds = 6.0f;

	/** 触发后立即锁定的反制惩罚招式 ID。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Reaction", meta = (DisplayName = "反制招式ID"))
	FName CounterMoveId = NAME_None;

	/** 是否允许立即打断正在进行的对峙绕行状态以抢占反击。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Reaction", meta = (DisplayName = "打断对峙立即反击"))
	bool bInterruptStrafe = true;
};

/** Boss 原地 RootMotion 转向蒙太奇集合（防止大体型 Boss 原地滑步转体）。 */
USTRUCT(BlueprintType)
struct ESCAPEGAME_API FBossTurnMontageSet
{
	GENERATED_BODY()

	/** 原地左转 90 度蒙太奇。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Turn", meta = (DisplayName = "左转90度蒙太奇"))
	TSoftObjectPtr<UAnimMontage> TurnLeft90;

	/** 原地右转 90 度蒙太奇。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Turn", meta = (DisplayName = "右转90度蒙太奇"))
	TSoftObjectPtr<UAnimMontage> TurnRight90;

	/** 原地左转 180 度蒙太奇。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Turn", meta = (DisplayName = "左转180度蒙太奇"))
	TSoftObjectPtr<UAnimMontage> TurnLeft180;

	/** 原地右转 180 度蒙太奇。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Turn", meta = (DisplayName = "右转180度蒙太奇"))
	TSoftObjectPtr<UAnimMontage> TurnRight180;
};
