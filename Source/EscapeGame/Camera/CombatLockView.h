#pragma once

#include "CoreMinimal.h"

class APlayerController;

/** 捕获本地玩家实际使用的投影；用于初次选敌和绘制锁定标记。 */
struct FCombatLockView
{
	/** 实际视点的位置，用于遮挡检测。 */
	FVector Origin = FVector::ZeroVector;

	/** 去掉黑边后的玩家有效画面，坐标为整个游戏视口中的像素。 */
	FIntRect ViewRect = FIntRect(0, 0, 0, 0);

	/** 当前画面的世界到裁剪空间矩阵；一次选敌中复用于全部候选。 */
	FMatrix ViewProjection = FMatrix::Identity;

	bool Capture(const APlayerController& PlayerController);
	bool ProjectVisiblePoint(const FVector& WorldPoint, FVector2D& OutPixel) const;
};
