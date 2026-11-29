#include "UI/CombatLockMarkerWidget.h"

#include "Blueprint/SlateBlueprintLibrary.h"
#include "Camera/CombatLockView.h"
#include "Character/EscapeGameCharacter.h"
#include "Character/EscapeGamePlayerController.h"
#include "Combat/Targeting/CombatTargetingComponent.h"
#include "Rendering/DrawElements.h"

void UCombatLockMarkerWidget::NativeConstruct()
{
	Super::NativeConstruct();
	// 标记在真正绘制时读取当前镜头，避免使用上一帧的投影，也不缓存为静态 Slate 内容。
	ForceVolatile(true);
	SetClipping(EWidgetClipping::ClipToBounds);
}

int32 UCombatLockMarkerWidget::NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry,
	const FSlateRect& MyCullingRect, FSlateWindowElementList& OutDrawElements,
	int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	const AEscapeGamePlayerController* Player = Cast<AEscapeGamePlayerController>(GetOwningPlayer());
	const AEscapeGameCharacter* Character = Player ? Cast<AEscapeGameCharacter>(Player->GetPawn()) : nullptr;
	if (!Character || Player->GetViewTarget() != Character || Player->HasModalGameplayInput())
	{
		return LayerId;
	}

	const UCombatTargetingComponent* Targeting = Character->GetCombatTargetingComponent();
	FVector LockPoint;
	FCombatLockView View;
	FVector2D ScreenPixel;
	if (!Targeting || !Targeting->IsCurrentTargetVisible() || !Targeting->GetCurrentLockPoint(LockPoint) ||
		!View.Capture(*Player) || !View.ProjectVisiblePoint(LockPoint, ScreenPixel))
	{
		return LayerId;
	}

	FVector2D Center;
	USlateBlueprintLibrary::ScreenToWidgetLocal(this, AllottedGeometry, ScreenPixel, Center);
	constexpr double Radius = 7.0;
	const TArray<FVector2D> Outline = {
		Center + FVector2D(0.0, -Radius), Center + FVector2D(Radius, 0.0),
		Center + FVector2D(0.0, Radius), Center + FVector2D(-Radius, 0.0),
		Center + FVector2D(0.0, -Radius)};

	// 深色描边在高亮背景下也能辨认，原生绘制不依赖任何 HUD 蓝图或贴图。
	const FPaintGeometry PaintGeometry = AllottedGeometry.ToPaintGeometry();
	FSlateDrawElement::MakeLines(OutDrawElements, LayerId + 1, PaintGeometry, Outline,
		ESlateDrawEffect::None, FLinearColor(0.015f, 0.012f, 0.009f, 0.95f), true, 4.f);
	FSlateDrawElement::MakeLines(OutDrawElements, LayerId + 2, PaintGeometry, Outline,
		ESlateDrawEffect::None, FLinearColor(1.f, 0.92f, 0.74f), true, 2.f);
	return LayerId + 2;
}
