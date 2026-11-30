#pragma once

#include "CoreMinimal.h"
#include "GameplayTagContainer.h"
#include "Core/EscapeGameplayTags.h"
#include "CombatFSMTypes.generated.h"

/**
 * 动作意图枚举：统一抽象玩家输入边沿与 AI 行为树提交的战斗请求。
 * 对应《艾尔登法环》CSChrActionRequestModule 的位图请求槽位。
 */
UENUM(BlueprintType)
enum class ECombatActionRequest : uint8
{
	None = 0         UMETA(DisplayName = "无请求"),
	LightAttack = 1  UMETA(DisplayName = "轻击(R1)"),
	HeavyAttack = 2  UMETA(DisplayName = "重击(R2)"),
	Stance = 3       UMETA(DisplayName = "架势(L2)"),
	Dodge = 4        UMETA(DisplayName = "闪避"),
	Roll = 5         UMETA(DisplayName = "翻滚"),
	Parry = 6        UMETA(DisplayName = "弹反(L1)"),
	Jump = 7         UMETA(DisplayName = "跳跃"),
	UseItem = 8      UMETA(DisplayName = "使用道具"),
	Buff = 9         UMETA(DisplayName = "增益技能"),
	Execution = 10   UMETA(DisplayName = "处决"),
	Interact = 11    UMETA(DisplayName = "交互"),
	MoveCancel = 12  UMETA(DisplayName = "移动取消后摇"),
	Max UMETA(Hidden)
};

/** 上层探索与交战警戒模式：决定纳刀表现与跑图冲刺是否消耗耐力。 */
UENUM(BlueprintType)
enum class EExplorationCombatMode : uint8
{
	OutOfCombat = 0  UMETA(DisplayName = "探索脱战态"),
	InCombat = 1     UMETA(DisplayName = "交战警戒态")
};

/** 角色战斗唯一主态（Single Source of Truth），仅允许 UCombatActionArbiterComponent 修改。 */
UENUM(BlueprintType)
enum class EMasterCombatState : uint8
{
	Idle = 0       UMETA(DisplayName = "待机"),
	Moving         UMETA(DisplayName = "移动"),
	Crouching      UMETA(DisplayName = "潜行下蹲"),
	Sprinting      UMETA(DisplayName = "冲刺"),
	Jumping        UMETA(DisplayName = "空中跳跃"),
	Interacting    UMETA(DisplayName = "世界交互中"),
	Stance         UMETA(DisplayName = "架势准备"),
	Attacking      UMETA(DisplayName = "攻击中"),
	Dodging        UMETA(DisplayName = "闪避中"),
	Parrying       UMETA(DisplayName = "弹反中"),
	UsingItem      UMETA(DisplayName = "使用道具中"),
	HitReact       UMETA(DisplayName = "常规受击"),
	KnockDown      UMETA(DisplayName = "倒地"),
	Stunned        UMETA(DisplayName = "眩晕破防"),
	Execution      UMETA(DisplayName = "处决演出"),
	Dead           UMETA(DisplayName = "死亡")
};

/** 仲裁器拒绝请求的原因分类，用于决定保留或销毁预输入缓冲。 */
UENUM(BlueprintType)
enum class EActionRejectReason : uint8
{
	TimingNotReady UMETA(DisplayName = "时机未到保留缓冲"),
	ResourceOrStateBlocked UMETA(DisplayName = "资源不足或硬控销毁缓冲")
};

namespace CombatFSMHelpers
{
	/** 将动作请求枚举转换为 32 位位图掩码。 */
	FORCEINLINE constexpr uint32 ToActionMask(ECombatActionRequest Request)
	{
		return (Request == ECombatActionRequest::None || Request >= ECombatActionRequest::Max)
			? 0u
			: (1u << static_cast<uint32>(Request));
	}

	/** 判断 32 位位图中是否包含指定动作请求位。 */
	FORCEINLINE constexpr bool HasActionMaskBit(uint32 Mask, ECombatActionRequest Request)
	{
		const uint32 Bit = ToActionMask(Request);
		return Bit != 0u && (Mask & Bit) != 0u;
	}

	/** 将主态枚举映射为唯一对应的 State.Master.* GameplayTag。 */
	FORCEINLINE FGameplayTag MasterCombatStateToTag(EMasterCombatState State)
	{
		switch (State)
		{
		case EMasterCombatState::Idle: return EscapeGameplayTags::State_Master_Idle;
		case EMasterCombatState::Moving: return EscapeGameplayTags::State_Master_Moving;
		case EMasterCombatState::Crouching: return EscapeGameplayTags::State_Master_Crouching;
		case EMasterCombatState::Sprinting: return EscapeGameplayTags::State_Master_Sprinting;
		case EMasterCombatState::Jumping: return EscapeGameplayTags::State_Master_Jumping;
		case EMasterCombatState::Interacting: return EscapeGameplayTags::State_Master_Interacting;
		case EMasterCombatState::Stance: return EscapeGameplayTags::State_Master_Stance;
		case EMasterCombatState::Attacking: return EscapeGameplayTags::State_Master_Attacking;
		case EMasterCombatState::Dodging: return EscapeGameplayTags::State_Master_Dodging;
		case EMasterCombatState::Parrying: return EscapeGameplayTags::State_Master_Parrying;
		case EMasterCombatState::UsingItem: return EscapeGameplayTags::State_Master_UsingItem;
		case EMasterCombatState::HitReact: return EscapeGameplayTags::State_Master_HitReact;
		case EMasterCombatState::KnockDown: return EscapeGameplayTags::State_Master_KnockDown;
		case EMasterCombatState::Stunned: return EscapeGameplayTags::State_Master_Stunned;
		case EMasterCombatState::Execution: return EscapeGameplayTags::State_Master_Execution;
		case EMasterCombatState::Dead: return EscapeGameplayTags::State_Master_Dead;
		default: return EscapeGameplayTags::State_Master_Idle;
		}
	}

	/** 返回被动受控/终态的严格单调优先级表（Dead(4) > Execution(3) > KnockDown(2) > Stunned(1) > HitReact(0)），非被动主态返回 -1。 */
	FORCEINLINE constexpr int32 GetPassiveReactionPriority(EMasterCombatState State)
	{
		switch (State)
		{
		case EMasterCombatState::Dead: return 4;
		case EMasterCombatState::Execution: return 3;
		case EMasterCombatState::KnockDown: return 2;
		case EMasterCombatState::Stunned: return 1;
		case EMasterCombatState::HitReact: return 0;
		default: return -1;
		}
	}
}

/**
 * 仲裁器托管的连段与受击脱出运行时上下文，取代散落于全局/组件各处的临时变量。
 */
USTRUCT(BlueprintType)
struct ESCAPEGAME_API FCombatComboRuntimeContext
{
	GENERATED_BODY()

	/** 当前轻击连段进度（1~4；非轻击态默认清零，跨态保留除外）。 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Combat|FSM", meta = (DisplayName = "当前轻击连段计数"))
	int32 LightComboIndex = 0;

	/** 是否跨短状态切换保留连段进度（如衔接架势或特殊取消后保持连段）。 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Combat|FSM", meta = (DisplayName = "跨状态保留连段"))
	bool bKeepComboAcrossState = false;

	/** 当前攻势是否由 L2 架势派生而来（供 R1/R2 战技强化判定读取）。 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Combat|FSM", meta = (DisplayName = "是否由架势派生"))
	bool bDerivedFromStance = false;

	/** 连续硬直受击计数（累计达到阈值后提前开放闪避脱出窗口，防止无限连）。 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Combat|FSM", meta = (DisplayName = "连续受击次数"))
	int32 ConsecutiveHitCount = 0;

	/** 当前正在执行的主动动作能力标签。 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Combat|FSM", meta = (DisplayName = "当前动作标签"))
	FGameplayTag CurrentActionTag;

	/** 最近一次承接伤害的攻击动作标签，供被弹反或重受击分类使用。 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Combat|FSM", meta = (DisplayName = "最近来袭攻击标签"))
	FGameplayTag LastIncomingAttackTag;

	/** 仅重置攻击连段与架势派生标记，保留连续受击链信息。 */
	void ResetAttackCombo()
	{
		LightComboIndex = 0;
		bKeepComboAcrossState = false;
		bDerivedFromStance = false;
		CurrentActionTag = FGameplayTag::EmptyTag;
	}

	/** 清空连续受击脱出计数器。 */
	void ResetHitChain()
	{
		ConsecutiveHitCount = 0;
		LastIncomingAttackTag = FGameplayTag::EmptyTag;
	}

	/** 彻底重置全部战斗上下文（通常用于死亡或战斗彻底脱离）。 */
	void ResetAll()
	{
		ResetAttackCombo();
		ResetHitChain();
	}
};
