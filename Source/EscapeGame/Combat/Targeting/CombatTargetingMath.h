#pragma once

#include "CoreMinimal.h"

/**
 * 锁定系统使用的无 World 依赖纯计算辅助函数。
 * 这些函数只复用既有评分和时间阈值，不负责筛选 Actor 或修改锁定状态。
 */
namespace EscapeCombatTargetingMath
{
	/** 计算初次锁定候选的角度/距离综合分数，分数越低越优先。 */
	float CalculateInitialTargetScore(float AngleDegrees, float Distance);

	/** 计算左右切换候选与当前目标方向的分数，分数越低越优先。 */
	float CalculateSideTargetScore(float ForwardDot);

	/** 判断平方距离是否仍在最大锁定距离内。 */
	bool IsWithinMaxDistanceSquared(float DistanceSquared, float MaxDistance);

	/** 判断遮挡持续时间是否已经超过宽限时间。 */
	bool IsOcclusionGraceExpired(float CurrentTime, float LastVisibleTime, float GraceDuration);
}
