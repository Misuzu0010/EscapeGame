#pragma once

#include "CoreMinimal.h"
#include "Combat/EscapeCombatType.h"
#include "CombatReactionTypes.generated.h"

class UAnimMontage;

/** 受击反应类型（由被动反应路由器/GAS 被动能力与仲裁器共享）。 */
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

/** 相对角色朝向的四向受击方位。 */
UENUM(BlueprintType)
enum class EDamageReactionDirection : uint8
{
	Front UMETA(DisplayName = "正面"),
	Back UMETA(DisplayName = "背面"),
	Left UMETA(DisplayName = "左侧"),
	Right UMETA(DisplayName = "右侧")
};

/** 倒地状态致死时选择的死亡动画朝向变体。 */
UENUM(BlueprintType)
enum class EKnockDownDeathVariant : uint8
{
	Unspecified UMETA(DisplayName = "未指定"),
	DeathB UMETA(DisplayName = "仰面死亡"),
	DeathF UMETA(DisplayName = "俯面死亡")
};

/** 按致死受击方向选择倒地死亡变体的配置表。 */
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

/** 四向受击反应蒙太奇集合。 */
USTRUCT(BlueprintType)
struct ESCAPEGAME_API FHitReactionMontageSet
{
	GENERATED_BODY()

	/** 正面受击 Montage。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|Hit Reaction", meta = (DisplayName = "正面"))
	TObjectPtr<UAnimMontage> Front = nullptr;

	/** 背面受击 Montage。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|Hit Reaction", meta = (DisplayName = "背面"))
	TObjectPtr<UAnimMontage> Back = nullptr;

	/** 左侧受击 Montage。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|Hit Reaction", meta = (DisplayName = "左侧"))
	TObjectPtr<UAnimMontage> Left = nullptr;

	/** 右侧受击 Montage。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|Hit Reaction", meta = (DisplayName = "右侧"))
	TObjectPtr<UAnimMontage> Right = nullptr;
};

/** 受击结算后的反应裁决结果载荷（供调试 HUD、Boss 大脑及被动能力消费）。 */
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

	/** 根据攻击来源相对角色朝向选择的方向。 */
	UPROPERTY(BlueprintReadOnly, Category = "Combat|Hit Reaction", meta = (DisplayName = "受击方向"))
	EDamageReactionDirection Direction = EDamageReactionDirection::Front;

	/** 本次反应应播放的 Montage。 */
	UPROPERTY(BlueprintReadOnly, Category = "Combat|Hit Reaction", meta = (DisplayName = "受击反应蒙太奇"))
	TObjectPtr<UAnimMontage> ReactionMontage = nullptr;

	/** 为 false 时保留当前反应，不重新启动动画或刷新对应生命周期。 */
	UPROPERTY(BlueprintReadOnly, Category = "Combat|Hit Reaction", meta = (DisplayName = "需要启动受击反应"))
	bool bShouldStartReaction = true;

	/** 本次是已配置动画链的空中 Large Hit，使用 To_Air/Loop/End 流程。 */
	UPROPERTY(BlueprintReadOnly, Category = "Combat|Hit Reaction", meta = (DisplayName = "空中大型受击"))
	bool bAirborneLargeHit = false;
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnDamageReactionRequested, FCombatDamageContext, DamageContext, FCombatDamageResult, DamageResult);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FOnDamageReactionSelected, FCombatDamageContext, DamageContext, FCombatDamageResult, DamageResult, FDamageReactionSelection, Selection);

/** 通过 GAS GameplayEvent (FGameplayEventData::OptionalObject) 传给被动反应 Ability 的瞬态受击载荷。 */
UCLASS(Transient)
class ESCAPEGAME_API UCombatDamageReactionEventPayload : public UObject
{
	GENERATED_BODY()

public:
	/** 原始受击上下文。 */
	UPROPERTY(Transient)
	FCombatDamageContext DamageContext;

	/** 伤害与架势结算结果。 */
	UPROPERTY(Transient)
	FCombatDamageResult DamageResult;

	/** 路由器产出的反应裁决结果（反应类型、方向、蒙太奇、空中大型受击标记）。 */
	UPROPERTY(Transient)
	FDamageReactionSelection Selection;

	/** 独立眩晕时长（仅 Event.Combat.Reaction.Stun 使用，单位秒）。 */
	UPROPERTY(Transient)
	float StunDuration = 0.f;

	/** 破势打断空中大型受击链后，结束时若仍在空中是否恢复 FloorLoop。 */
	UPROPERTY(Transient)
	bool bResumeAirLargeHitAfterHitBreak = false;

	/** 若为 true，则跳过从头播放 ToAir，直接从空中 FloorLoop/FloorEnd 续播。 */
	UPROPERTY(Transient)
	bool bResumeAirLargeHitAtFloorLoop = false;

	/** 死亡触发时目标是否处于倒地上下文（用于区分站立死亡与倒地死亡蒙太奇）。 */
	UPROPERTY(Transient)
	bool bWasKnockedDownAtDeath = false;
};
