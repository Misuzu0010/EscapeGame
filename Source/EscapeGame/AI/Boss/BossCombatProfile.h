#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "AI/Boss/BossCombatTypes.h"
#include "BossCombatProfile.generated.h"

/**
 * Boss 战斗行为与招式池数据资产（Data-Driven 单一事实源）。
 * 集中配置所有招式权重、冷却降权、读指令反制规则、招中动态派生、转阶段参数与对峙节奏，
 * 使不同 Boss 或多阶段调参完全脱离硬编码与庞大蓝图行为树。
 */
UCLASS(BlueprintType)
class ESCAPEGAME_API UBossCombatProfile : public UDataAsset
{
	GENERATED_BODY()

public:
	/** Boss 招式全集（含 Phase 2 基础招、Phase 3 追加招及派生/反制专属招）。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Boss|Moves", meta = (TitleProperty = "MoveId", DisplayName = "招式池列表"))
	TArray<FBossMoveDefinition> Moves;

	/** 读指令惩罚规则表（按配置顺序评估优先命中项）。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Boss|Reactions", meta = (TitleProperty = "RuleName", DisplayName = "读指令规则列表"))
	TArray<FBossReactionRule> ReactionRules;

	/** 原地 RootMotion 转向蒙太奇集合。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Boss|Animation", meta = (DisplayName = "原地转向蒙太奇集"))
	FBossTurnMontageSet TurnMontages;

	/** 进入三阶段时播放的吼叫/爆气转阶段蒙太奇。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Boss|Phase3", meta = (DisplayName = "三阶段转场蒙太奇"))
	TSoftObjectPtr<UAnimMontage> Phase3TransitionMontage;

	/** 开战/入场演出蒙太奇（可选）。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Boss|Animation", meta = (DisplayName = "入场蒙太奇"))
	TSoftObjectPtr<UAnimMontage> IntroMontage;

	/** 霸体吸收轻击时叠加播放的受击晃动蒙太奇（可选）。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Boss|Animation", meta = (DisplayName = "霸体叠加受击蒙太奇"))
	TSoftObjectPtr<UAnimMontage> AdditiveHitReactMontage;

	/** 无外部遭遇导演接管时，Boss 自触发三阶段的生命比例阈值。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Boss|Phase3", meta = (ClampMin = "0.0", ClampMax = "1.0", DisplayName = "三阶段血量阈值"))
	float Phase3HealthThreshold = 0.60f;

	/** Boss 自触发三阶段过渡期的无敌与霸体时长（秒）。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Boss|Phase3", meta = (ClampMin = "0.0", DisplayName = "三阶段过渡无敌时长"))
	float Phase3TransitionDuration = 2.5f;

	/** 三阶段招式冷却缩放系数（< 1.0 表示进攻节奏更快）。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Boss|Phase3", meta = (ClampMin = "0.1", ClampMax = "2.0", DisplayName = "三阶段冷却倍率"))
	float Phase3CooldownScale = 0.75f;

	/** 三阶段招后对峙概率缩放系数（< 1.0 表示减少喘息、提高压迫感）。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Boss|Phase3", meta = (ClampMin = "0.0", ClampMax = "2.0", DisplayName = "三阶段对峙概率倍率"))
	float Phase3SpacingOddsScale = 0.60f;

	/** 选招时若当前距离在任何招式射程之外，允许提前选出并走位逼近的射程宽容余量（厘米）。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Boss|Pacing", meta = (ClampMin = "0.0", DisplayName = "逼近选招距离宽容(厘米)"))
	float ApproachSelectionBuffer = 450.f;

	/** 对峙绕行期的理想中距（厘米；偏近会略后撤，偏远会前压）。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Boss|Pacing", meta = (ClampMin = "100.0", DisplayName = "理想对峙距离(厘米)"))
	float PreferredStrafeDistance = 520.f;

	/** 对峙绕行期的最小持续时长（秒）。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Boss|Pacing", meta = (ClampMin = "0.1", DisplayName = "最小对峙时长(秒)"))
	float StrafeMinDuration = 0.9f;

	/** 对峙绕行期的最大持续时长（秒）。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Boss|Pacing", meta = (ClampMin = "0.1", DisplayName = "最大对峙时长(秒)"))
	float StrafeMaxDuration = 2.2f;

	/** 近距逼近行走速度（厘米/秒）。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Boss|Movement", meta = (ClampMin = "50.0", DisplayName = "逼近步行速度"))
	float ApproachWalkSpeed = 280.f;

	/** 远距追击疾跑速度（厘米/秒）。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Boss|Movement", meta = (ClampMin = "100.0", DisplayName = "逼近疾跑速度"))
	float ApproachRunSpeed = 520.f;

	/** 超过目标射程此距离时自动切入疾跑追击（厘米）。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Boss|Movement", meta = (ClampMin = "50.0", DisplayName = "切换疾跑距离阈值"))
	float ApproachRunThreshold = 320.f;

	/** 对峙绕行时的步行速度（厘米/秒）。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Boss|Movement", meta = (ClampMin = "50.0", DisplayName = "对峙绕行速度"))
	float StrafeWalkSpeed = 190.f;

	/** 按招式 ID 查找定义；未命中返回 nullptr。 */
	const FBossMoveDefinition* FindMoveById(FName MoveId) const;

	/** 收集本配置引用的全部软引用蒙太奇路径，供 Ability 授予时异步预加载。 */
	void GatherAllPreloadMontagePaths(TArray<FSoftObjectPath>& OutPaths) const;
};
