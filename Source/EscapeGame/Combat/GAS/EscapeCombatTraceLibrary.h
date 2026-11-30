#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "EscapeCombatTraceLibrary.generated.h"

/**
 * GAS 战斗 Trace 几何工具。
 * 只负责 Sweep 查询和查询参数，不负责伤害、Parry、Posture 或 Ability 状态。
 */
UCLASS()
class ESCAPEGAME_API UEscapeCombatTraceLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	/**
	 * 执行一次球形 Sweep，返回 Pawn 碰撞体命中结果。
	 * Radius 为 0 时仍使用最小数值，避免无效 CollisionShape。
	 */
	UFUNCTION(BlueprintCallable, Category = "Combat|Trace")
	static bool SweepCombatTargets(
		UWorld* World,
		AActor* IgnoredActor,
		const FVector& Start,
		const FVector& End,
		float Radius,
		TArray<FHitResult>& OutHits);
};
