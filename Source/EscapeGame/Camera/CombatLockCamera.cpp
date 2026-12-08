#include "Character/EscapeGamePlayerController.h"

#include "AI/Boss/EscapeBossCharacter.h"
#include "Combat/Targeting/CombatTargetingComponent.h"
#include "Core/EscapeGame.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/SpringArmComponent.h"
#include "UI/CombatLockMarkerWidget.h"
#include "UI/GameHUDWidget.h"

namespace
{
	/** 直接通过组件查找获取锁定组件，使镜头锁定解耦具体玩家角色类。 */
	UCombatTargetingComponent* GetPawnCombatTargeting(const APawn* Pawn)
	{
		return Pawn ? Pawn->FindComponentByClass<UCombatTargetingComponent>() : nullptr;
	}
}

FRotator AEscapeGamePlayerController::ComputeCombatLockDesiredRotation(
	const FRotator& CurrentRotation,
	const FVector& AimVector,
	float PitchOffsetDegrees,
	float MinPitchDegrees,
	float MaxPitchDegrees,
	float PitchHorizontalFloor,
	float YawDeadzoneDistance)
{
	if (AimVector.IsNearlyZero())
	{
		return CurrentRotation;
	}

	FRotator DesiredRotation = CurrentRotation;
	const double HorizontalDist = AimVector.Size2D();
	const double SafeDeadzone = FMath::Max(1.0, static_cast<double>(YawDeadzoneDistance));
	// 贴身水平距离小于死区时保持当前 Yaw，避免穿过敌人正上/正下方时触发 180° 猛甩。
	if (HorizontalDist >= SafeDeadzone)
	{
		DesiredRotation.Yaw = FMath::RadiansToDegrees(FMath::Atan2(AimVector.Y, AimVector.X));
	}

	// 近身时用最小水平基准距离抑制俯仰角陡增，并钳制在舒适俯仰区间内，
	// 防止玩家贴近敌人时为了死盯锁定点导致相机异常上抬或把弹簧臂压入地面。
	const double SafeHorizontalFloor = FMath::Max(1.0, static_cast<double>(PitchHorizontalFloor));
	const double PitchBaseDist = FMath::Max(HorizontalDist, SafeHorizontalFloor);
	const double RawPitch = FMath::RadiansToDegrees(FMath::Atan2(AimVector.Z, PitchBaseDist));
	const double LowPitch = FMath::Min(static_cast<double>(MinPitchDegrees), static_cast<double>(MaxPitchDegrees));
	const double HighPitch = FMath::Max(static_cast<double>(MinPitchDegrees), static_cast<double>(MaxPitchDegrees));
	DesiredRotation.Pitch = FMath::Clamp(RawPitch + static_cast<double>(PitchOffsetDegrees), LowPitch, HighPitch);
	DesiredRotation.Roll = CurrentRotation.Roll;
	return DesiredRotation;
}

void AEscapeGamePlayerController::UpdateRotation(float DeltaTime)
{
	if (IsLocalPlayerController() && !HasModalGameplayInput() && !IsLookInputIgnored())
	{
		const APawn* ControlledPawn = GetPawn();
		if (ControlledPawn && GetViewTarget() == ControlledPawn)
		{
			const USpringArmComponent* Boom = CachedLockSpringArm.Get();
			if (!Boom || Boom->GetOwner() != ControlledPawn)
			{
				Boom = ControlledPawn->FindComponentByClass<USpringArmComponent>();
				CachedLockSpringArm = const_cast<USpringArmComponent*>(Boom);
			}
			const UCombatTargetingComponent* Targeting = CachedLockTargeting.Get();
			if (!Targeting || Targeting->GetOwner() != ControlledPawn)
			{
				Targeting = GetPawnCombatTargeting(ControlledPawn);
				CachedLockTargeting = const_cast<UCombatTargetingComponent*>(Targeting);
			}
			FVector LockPoint;
			if (Boom && Targeting && Targeting->GetCurrentLockPoint(LockPoint))
			{
				// 弹簧臂自身会随 ControlRotation 转动；从臂根计算方向，不用上一帧镜头位置追自己。
				const FVector Aim = LockPoint - (Boom->GetComponentLocation() + Boom->TargetOffset);
				RotationInput = FRotator::ZeroRotator;
				if (!Aim.IsNearlyZero())
				{
					const FRotator CurrentRotation = GetControlRotation();
					const FRotator DesiredRotation = ComputeCombatLockDesiredRotation(
						CurrentRotation,
						Aim,
						CombatLockPitchOffsetDegrees,
						CombatLockMinPitchDegrees,
						CombatLockMaxPitchDegrees,
						CombatLockPitchHorizontalFloor,
						CombatLockYawDeadzoneDistance);
					const FRotator NextRotation = FMath::RInterpTo(CurrentRotation, DesiredRotation,
						DeltaTime, FMath::Max(CombatLockRotationSpeed, 0.1f));
					RotationInput = (NextRotation - CurrentRotation).GetNormalized();
				}
			}
		}
	}

	// 镜头限位和 Pawn 自身的转向策略仍由原生链路处理；解锁不写回旧视角。
	Super::UpdateRotation(DeltaTime);
}

void AEscapeGamePlayerController::BindCombatLockForPawn(APawn* PreviousPawn, APawn* NewPawn)
{
	if (UCombatTargetingComponent* OldTargeting = GetPawnCombatTargeting(PreviousPawn))
	{
		OldTargeting->OnTargetChanged.RemoveDynamic(this, &ThisClass::HandleCombatLockTargetChanged);
		OldTargeting->ClearLock();
	}

	CachedLockSpringArm = NewPawn ? NewPawn->FindComponentByClass<USpringArmComponent>() : nullptr;
	UCombatTargetingComponent* NewTargeting = GetPawnCombatTargeting(NewPawn);
	CachedLockTargeting = NewTargeting;
	if (NewTargeting)
	{
		NewTargeting->OnTargetChanged.AddUniqueDynamic(this, &ThisClass::HandleCombatLockTargetChanged);
	}
	HandleCombatLockTargetChanged(NewTargeting ? NewTargeting->GetCurrentTarget() : nullptr);
}

void AEscapeGamePlayerController::HandleCombatLockTargetChanged(AActor* NewTarget)
{
	if (IsValid(NewTarget) && !CombatLockMarker && IsLocalPlayerController())
	{
		CombatLockMarker = CreateWidget<UCombatLockMarkerWidget>(this, UCombatLockMarkerWidget::StaticClass());
		if (!CombatLockMarker || !CombatLockMarker->AddToPlayerScreen(5))
		{
			CombatLockMarker = nullptr;
			UE_LOG(LogEscapeGame, Warning, TEXT("无法添加锁定标记：本地玩家视口未就绪。"));
		}
	}

	if (CombatLockMarker)
	{
		CombatLockMarker->SetVisibility(IsValid(NewTarget) ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
	}

	if (HUDWidgetInstance)
	{
		if (AEscapeBossCharacter* BossTarget = Cast<AEscapeBossCharacter>(NewTarget))
		{
			HUDWidgetInstance->BindBossCharacter(BossTarget);
		}
	}
}

void AEscapeGamePlayerController::RemoveCombatLockMarker()
{
	if (CombatLockMarker)
	{
		CombatLockMarker->RemoveFromParent();
		CombatLockMarker = nullptr;
	}
}
