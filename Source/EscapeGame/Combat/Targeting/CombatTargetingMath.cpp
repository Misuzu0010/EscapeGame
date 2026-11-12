#include "Combat/Targeting/CombatTargetingMath.h"

namespace EscapeCombatTargetingMath
{
	float CalculateInitialTargetScore(const float AngleDegrees, const float Distance)
	{
		// 保持原有角度优先、距离次优先的权重，不在纯函数层引入新策略。
		return AngleDegrees * 10.f + Distance * 0.01f;
	}

	float CalculateSideTargetScore(const float ForwardDot)
	{
		return 1.f - ForwardDot;
	}

	bool IsWithinMaxDistanceSquared(const float DistanceSquared, const float MaxDistance)
	{
		return DistanceSquared <= FMath::Square(FMath::Max(0.f, MaxDistance));
	}

	bool IsOcclusionGraceExpired(
		const float CurrentTime,
		const float LastVisibleTime,
		const float GraceDuration)
	{
		return CurrentTime - LastVisibleTime > FMath::Max(0.f, GraceDuration);
	}
}
