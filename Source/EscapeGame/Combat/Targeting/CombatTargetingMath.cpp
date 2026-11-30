#include "Combat/Targeting/CombatTargetingMath.h"

namespace EscapeCombatTargetingMath
{
	int32 CalculateScreenCenterBand(const double CenterDistanceSquared, const double BandWidthPixels)
	{
		return FMath::FloorToInt32(FMath::Sqrt(CenterDistanceSquared) / FMath::Max(1.0, BandWidthPixels));
	}

	bool IsWithinMaxDistanceSquared(const double DistanceSquared, const float MaxDistance)
	{
		return DistanceSquared <= FMath::Square(FMath::Max(0.0, static_cast<double>(MaxDistance)));
	}

	bool IsOcclusionGraceExpired(
		const double CurrentTime,
		const double LastVisibleTime,
		const float GraceDuration)
	{
		return CurrentTime - LastVisibleTime > FMath::Max(0.f, GraceDuration);
	}
}
