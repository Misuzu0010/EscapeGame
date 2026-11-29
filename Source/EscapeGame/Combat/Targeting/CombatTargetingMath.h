#pragma once

#include "CoreMinimal.h"

/**
 * 锁定系统使用的无 World 依赖纯计算辅助函数。
 * 计算屏幕中心排序、距离和宽限阈值，不负责筛选 Actor 或修改锁定状态。
 */
namespace EscapeCombatTargetingMath
{
	/** 用固定档宽比较距屏幕中心的距离，同档再按玩家到敌人的距离决定。 */
	int32 CalculateScreenCenterBand(double CenterDistanceSquared, double BandWidthPixels);

	/** 判断平方距离是否仍在最大锁定距离内。 */
	bool IsWithinMaxDistanceSquared(double DistanceSquared, float MaxDistance);

	/** 判断遮挡持续时间是否已经超过宽限时间。 */
	bool IsOcclusionGraceExpired(double CurrentTime, double LastVisibleTime, float GraceDuration);
}
