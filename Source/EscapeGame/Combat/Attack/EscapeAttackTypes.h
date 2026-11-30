#pragma once

#include "CoreMinimal.h"
#include "Combat/EscapeCombatType.h"
#include "EscapeAttackTypes.generated.h"

class UEscapeAbilitySystemComponent;

/** 一次动作段的身份；同 Tag 的后续动作不会复用旧句柄。 */
USTRUCT()
struct ESCAPEGAME_API FEscapeAttackHandle
{
	GENERATED_BODY()

	/** 每次创建分配的唯一实例编号。 */
	UPROPERTY()
	FGuid InstanceId;
	/** 编排方提供的动作段编号，不承担连招规则。 */
	UPROPERTY()
	int32 SegmentId = INDEX_NONE;
	/** 持有组件分配的代次，用于拒绝旧回调。 */
	UPROPERTY()
	int32 Generation = 0;

	bool IsValid() const { return InstanceId.IsValid() && Generation > 0; }
	bool operator==(const FEscapeAttackHandle& Other) const
	{
		return InstanceId == Other.InstanceId && SegmentId == Other.SegmentId && Generation == Other.Generation;
	}
	bool operator!=(const FEscapeAttackHandle& Other) const { return !(*this == Other); }
};

/** 当前已确认的单段命中策略；未来多段攻击另行扩展，不默认每帧伤害。 */
enum class EEscapeAttackHitPolicy : uint8
{
	OncePerTarget
};

/** 不依赖动画与具体 Ability 的攻击快照。 */
struct ESCAPEGAME_API FEscapeAttackContext
{
	/** 由持有组件创建后写入的本次攻击身份。 */
	FEscapeAttackHandle Handle;
	/** 发起攻击的角色，与实际伤害来源分开保存。 */
	TWeakObjectPtr<AActor> Attacker;
	/** 武器或未来投射物；当前生命周期策略不推断施法者死亡后的存续。 */
	TWeakObjectPtr<AActor> DamageCauser;
	/** 创建上下文时提供的数值后端，不逐候选搜索组件。 */
	TWeakObjectPtr<UEscapeAbilitySystemComponent> SourceASC;
	/** 受击结果中的具体动作标签。 */
	FGameplayTag ActionTag;
	/** 防御入口使用的攻击能力标签，与动作标签分开。 */
	FGameplayTag IncomingAttackTag;
	/** 伤害类型元数据，不在检测器解释。 */
	FGameplayTag DamageTypeTag;
	/** 普通生命伤害的动作倍率；攻击力、防御及暴击在 GAS 命中结算时读取。 */
	float DamageMultiplier = 0.f;
	/** 请求架势伤害，允许纯架势攻击。 */
	float PostureDamage = 0.f;
	/** 显式的普通或 Large 受击分档。 */
	ECombatHitSize HitSize = ECombatHitSize::Normal;
	/** 沿接触法线反向计算的击退元数据，保持现有轻击上下文语义。 */
	float KnockbackImpulse = 0.f;
	/** 向上冲量元数据；不在结算器新增移动副作用。 */
	float LaunchImpulse = 0.f;
	/** 是否只允许指定目标；目标失效时不自动变为范围攻击。 */
	bool bRestrictToTarget = false;
	/** 重击或 Boss 提供的唯一允许目标。 */
	TWeakObjectPtr<AActor> RestrictedTarget;
	/** 单个动作内的目标去重策略。 */
	EEscapeAttackHitPolicy HitPolicy = EEscapeAttackHitPolicy::OncePerTarget;
};

/** 几何层提交的真实接触，不携带已结算伤害。 */
struct ESCAPEGAME_API FEscapeAttackCandidate
{
	/** 所属攻击句柄，禁止仅凭 Tag 提交。 */
	FEscapeAttackHandle Handle;
	/** 注册到本次攻击的检测器身份。 */
	TWeakObjectPtr<UObject> DetectionSource;
	/** 几何检测或物理碰撞产生的接触结果。 */
	FHitResult Hit;
};

enum class EEscapeAttackResolution : uint8
{
	Rejected,
	Duplicate,
	Cancelled,
	Parried,
	Invincible,
	EffectFailed,
	EffectAppliedTargetInvalidated,
	NoAttributeChange,
	Applied
};

/** 单次提交结果；是否命中、是否防御与实际属性变化分别表达。 */
struct ESCAPEGAME_API FEscapeAttackResult
{
	/** 业务接收者必须匹配此身份，避免第四段消费其他动作结果。 */
	FEscapeAttackHandle Handle;
	/** 目标弱引用，不延长已销毁目标的生命周期。 */
	TWeakObjectPtr<AActor> Target;
	/** 本次动作标签，供反馈读取。 */
	FGameplayTag ActionTag;
	/** 准入、被防御与结算状态。 */
	EEscapeAttackResolution Resolution = EEscapeAttackResolution::Rejected;
	/** GAS 完整执行后的实际生命与架势变化。 */
	FCombatDamageResult DamageResult;
};

/** 只通知本攻击的编排方；不是全局候选或命中业务总线。 */
DECLARE_DELEGATE_OneParam(FOnEscapeAttackResolved, const FEscapeAttackResult&);
/** 编排方可附加现有距离、角度等门禁；不在通用实例里猜测技能规则。 */
DECLARE_DELEGATE_RetVal_OneParam(bool, FEscapeAttackTargetGate, AActor*);
