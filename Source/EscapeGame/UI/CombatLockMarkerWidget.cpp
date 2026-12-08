#include "UI/CombatLockMarkerWidget.h"

#include "AbilitySystemComponent.h"
#include "AbilitySystemInterface.h"
#include "Blueprint/SlateBlueprintLibrary.h"
#include "Camera/CombatLockView.h"
#include "Character/EscapeGameCharacter.h"
#include "Character/EscapeGamePlayerController.h"
#include "Combat/Targeting/CombatTargetingComponent.h"
#include "Core/EscapeGameplayTags.h"
#include "Engine/World.h"
#include "Rendering/DrawElements.h"
#include "UI/EscapeUIStyleTokens.h"

void UCombatLockMarkerWidget::NativeConstruct()
{
	Super::NativeConstruct();
	// 标记在真正绘制时读取当前镜头，避免使用上一帧的投影，也不缓存为静态 Slate 内容。
	ForceVolatile(true);
	SetClipping(EWidgetClipping::ClipToBounds);

	if (UTexture2D* StdTex = EscapeUIv2::LoadTexture(EscapeUIv2::Textures::ReticleStandard))
	{
		StandardReticleBrush = EscapeUIv2::MakeImageBrush2x(StdTex);
		bHasStandardTexture = true;
	}
	if (UTexture2D* ExecTex = EscapeUIv2::LoadTexture(EscapeUIv2::Textures::ReticleExecutable))
	{
		ExecutableReticleBrush = EscapeUIv2::MakeImageBrush2x(ExecTex);
		bHasExecutableTexture = true;
	}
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

	bool bIsExecutable = false;
	if (const AActor* LockedTarget = Targeting->GetCurrentTarget())
	{
		if (const IAbilitySystemInterface* ASCInterface = Cast<IAbilitySystemInterface>(LockedTarget))
		{
			if (const UAbilitySystemComponent* TargetASC = ASCInterface->GetAbilitySystemComponent())
			{
				bIsExecutable = TargetASC->HasMatchingGameplayTag(EscapeGameplayTags::State_Status_Executable);
			}
		}
	}

	if (bIsExecutable && bHasExecutableTexture)
	{
		const double TimeSec = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0;
		const float Pulse = 1.0f + 0.06f * FMath::Sin(static_cast<float>(TimeSec) * 6.0f);
		const FVector2D ReticleSize(48.0f * Pulse, 48.0f * Pulse);
		const FPaintGeometry PaintGeo = AllottedGeometry.ToPaintGeometry(
			ReticleSize,
			FSlateLayoutTransform(Center - ReticleSize * 0.5f));
		FSlateDrawElement::MakeBox(
			OutDrawElements,
			LayerId + 1,
			PaintGeo,
			&ExecutableReticleBrush,
			ESlateDrawEffect::None,
			FLinearColor::White);
		return LayerId + 1;
	}

	if (bHasStandardTexture)
	{
		const FVector2D ReticleSize(32.0f, 32.0f);
		const FPaintGeometry PaintGeo = AllottedGeometry.ToPaintGeometry(
			ReticleSize,
			FSlateLayoutTransform(Center - ReticleSize * 0.5f));
		FSlateDrawElement::MakeBox(
			OutDrawElements,
			LayerId + 1,
			PaintGeo,
			&StandardReticleBrush,
			ESlateDrawEffect::None,
			FLinearColor::White);
		return LayerId + 1;
	}

	// 纹理未加载时的矢量菱形兜底。
	constexpr double Radius = 7.0;
	const TArray<FVector2D> Outline = {
		Center + FVector2D(0.0, -Radius), Center + FVector2D(Radius, 0.0),
		Center + FVector2D(0.0, Radius), Center + FVector2D(-Radius, 0.0),
		Center + FVector2D(0.0, -Radius)};

	const FPaintGeometry PaintGeometry = AllottedGeometry.ToPaintGeometry();
	FSlateDrawElement::MakeLines(OutDrawElements, LayerId + 1, PaintGeometry, Outline,
		ESlateDrawEffect::None, FLinearColor(0.015f, 0.012f, 0.009f, 0.95f), true, 4.f);
	FSlateDrawElement::MakeLines(OutDrawElements, LayerId + 2, PaintGeometry, Outline,
		ESlateDrawEffect::None, FLinearColor(1.f, 0.92f, 0.74f), true, 2.f);
	return LayerId + 2;
}
