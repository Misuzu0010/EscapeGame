#include "Camera/CombatLockView.h"

#include "Engine/GameViewportClient.h"
#include "Engine/LocalPlayer.h"
#include "GameFramework/PlayerController.h"
#include "SceneView.h"

bool FCombatLockView::Capture(const APlayerController& PlayerController)
{
	const ULocalPlayer* Player = PlayerController.GetLocalPlayer();
	const UGameViewportClient* Viewport = Player ? Player->ViewportClient : nullptr;
	FSceneViewProjectionData Projection;
	if (!Viewport || !Player->GetProjectionData(Viewport->Viewport, Projection) || !Projection.IsValidViewRectangle())
	{
		return false;
	}

	Origin = Projection.ViewOrigin;
	ViewRect = Projection.GetConstrainedViewRect();
	ViewProjection = Projection.ComputeViewProjectionMatrix();
	return true;
}

bool FCombatLockView::ProjectVisiblePoint(const FVector& WorldPoint, FVector2D& OutPixel) const
{
	return FSceneView::ProjectWorldToScreen(WorldPoint, ViewRect, ViewProjection, OutPixel) &&
		OutPixel.X >= ViewRect.Min.X && OutPixel.X < ViewRect.Max.X &&
		OutPixel.Y >= ViewRect.Min.Y && OutPixel.Y < ViewRect.Max.Y;
}
