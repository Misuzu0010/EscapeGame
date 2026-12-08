#pragma once

#include "CoreMinimal.h"
#include "BehaviorTree/BTTaskNode.h"
#include "BehaviorTree/BehaviorTreeTypes.h"
#include "BTTask_BossApproachAndFace.generated.h"

class UAnimMontage;
struct FBossMoveDefinition;

/**
 * Boss 逼近射程与原地转向对齐任务：
 * 1. 按当前预选招式的 [MinRange, MaxRange] 自动选择步行/疾跑追击目标（绕开胶囊体叠加死区，绝不原地罚站）；
 * 2. 进入射程后按起手对准容差校验相对夹角，偏角过大时优先播放 RootMotion ±90°/±180° 原地转向蒙太奇（反制或微调回退平滑旋转）；
 * 3. 对齐完成即返回 Succeeded 交由后续 BTTask_ActivateCombatAbility 出招；超时或硬控则清理计划返回 Failed。
 */
UCLASS()
class ESCAPEGAME_API UBTTask_BossApproachAndFace : public UBTTaskNode
{
	GENERATED_BODY()

public:
	UBTTask_BossApproachAndFace();

	/** 目标对象黑板键。 */
	UPROPERTY(EditAnywhere, Category = "Boss|Blackboard", meta = (DisplayName = "目标对象键"))
	FBlackboardKeySelector TargetActorKey;

	/** 单次逼近对齐的最大允许耗时（秒），超时后放弃当前招式触发重选，防止卡地形死追。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Boss|Movement", meta = (ClampMin = "0.5", DisplayName = "逼近超时(秒)"))
	float MaxApproachSeconds = 4.0f;

	/** 常规正面招式起手前要求对准目标的最大允许偏角（度），与选招宽扇区 MaxHalfAngle 解耦。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Boss|Movement", meta = (ClampMin = "5.0", ClampMax = "90.0", DisplayName = "起手对准容差(度)"))
	float ApproachFaceToleranceDeg = 22.f;

	/** 无转向蒙太奇或微调对齐时的旋转速率（度/秒）。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Boss|Movement", meta = (ClampMin = "30.0", DisplayName = "平滑转向角速度(度/秒)"))
	float FallbackTurnRateDegPerSec = 320.f;

	/** 启用原地转向蒙太奇的最小偏角阈值（度）。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Boss|Movement", meta = (ClampMin = "15.0", ClampMax = "170.0", DisplayName = "原地转向触发阈值(度)"))
	float TurnMontageAngleThreshold = 65.f;

	/** 根据招式类型解析起手前允许的最大正面偏角（解耦选招宽扇区与起手对准容差）。 */
	static float ResolveRequiredFaceHalfAngle(const FBossMoveDefinition& Move, float FaceToleranceDeg);

	virtual EBTNodeResult::Type ExecuteTask(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory) override;
	virtual void TickTask(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory, float DeltaSeconds) override;
	virtual EBTNodeResult::Type AbortTask(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory) override;

protected:
	virtual void OnTaskFinished(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory, EBTNodeResult::Type TaskResult) override;

private:
	/** 清理当前任务占用的移动与转向蒙太奇状态。 */
	void CleanupApproach(UBehaviorTreeComponent& OwnerComp, bool bStopTurnMontage);

	/** 已累计逼近耗时（秒）。 */
	float ElapsedSeconds = 0.f;

	/** 当前正在播放的原地转向蒙太奇弱引用。 */
	TWeakObjectPtr<UAnimMontage> ActiveTurnMontage;

	/** 缓存进入任务前的移动参数，退出时对称恢复。 */
	float SavedMaxWalkSpeed = 0.f;
	bool bSavedOrientRotationToMovement = true;
	bool bSavedMoveConfig = false;
};
