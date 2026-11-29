#include "Character/EscapeGamePlayerController.h"

#include "Character/EscapeGameCharacter.h"
#include "Combat/FSM/CombatActionArbiterComponent.h"
#include "Combat/Targeting/CombatTargetingComponent.h"
#include "Core/EscapeGame.h"
#include "GameFramework/SpringArmComponent.h"
#include "UI/CombatLockMarkerWidget.h"

namespace
{
	UCombatTargetingComponent* GetCombatTargeting(const APawn* Pawn)
	{
		const AEscapeGameCharacter* Character = Cast<AEscapeGameCharacter>(Pawn);
		return Character ? Character->GetCombatTargetingComponent() : nullptr;
	}
}

void AEscapeGamePlayerController::UpdateRotation(float DeltaTime)
{
	if (IsLocalPlayerController() && !HasModalGameplayInput() && !IsLookInputIgnored())
	{
		const AEscapeGameCharacter* ControlledCharacter = Cast<AEscapeGameCharacter>(GetPawn());
		if (ControlledCharacter && GetViewTarget() == ControlledCharacter)
		{
			const USpringArmComponent* Boom = ControlledCharacter->GetCameraBoom();
			const UCombatTargetingComponent* Targeting = ControlledCharacter->GetCombatTargetingComponent();
			FVector LockPoint;
			if (Boom && Targeting && Targeting->GetCurrentLockPoint(LockPoint))
			{
				// 弹簧臂自身会随 ControlRotation 转动；从臂根计算方向，不用上一帧镜头位置追自己。
				const FVector Aim = LockPoint - (Boom->GetComponentLocation() + Boom->TargetOffset);
				RotationInput = FRotator::ZeroRotator;
				if (!Aim.IsNearlyZero())
				{
					const FRotator CurrentRotation = GetControlRotation();
					FRotator DesiredRotation = Aim.Rotation();
					// 只偏移镜头构图，标记和战斗选敌仍使用同一个原始锁定点。
					DesiredRotation.Pitch = FMath::Clamp(DesiredRotation.Pitch + CombatLockPitchOffsetDegrees, -90.0, 90.0);
					DesiredRotation.Roll = CurrentRotation.Roll;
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

void AEscapeGamePlayerController::HandleCombatLockPawnChanged(APawn* PreviousPawn, APawn* NewPawn)
{
	if (UCombatTargetingComponent* OldTargeting = GetCombatTargeting(PreviousPawn))
	{
		OldTargeting->OnTargetChanged.RemoveDynamic(this, &ThisClass::HandleCombatLockTargetChanged);
		OldTargeting->ClearLock();
	}
	if (UCombatActionArbiterComponent* OldArbiter = BoundCombatArbiter.Get())
	{
		OldArbiter->OnPassivePreempted.RemoveDynamic(this, &ThisClass::HandlePawnPassivePreempted);
		OldArbiter->OnCombatModeChanged.RemoveDynamic(this, &ThisClass::HandlePawnCombatModeChanged);
	}
	BoundCombatArbiter.Reset();

	UCombatTargetingComponent* NewTargeting = GetCombatTargeting(NewPawn);
	if (NewTargeting)
	{
		NewTargeting->OnTargetChanged.AddUniqueDynamic(this, &ThisClass::HandleCombatLockTargetChanged);
	}
	if (NewPawn)
	{
		if (UCombatActionArbiterComponent* NewArbiter = NewPawn->FindComponentByClass<UCombatActionArbiterComponent>())
		{
			NewArbiter->OnPassivePreempted.AddUniqueDynamic(this, &ThisClass::HandlePawnPassivePreempted);
			NewArbiter->OnCombatModeChanged.AddUniqueDynamic(this, &ThisClass::HandlePawnCombatModeChanged);
			BoundCombatArbiter = NewArbiter;
		}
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
}

void AEscapeGamePlayerController::RemoveCombatLockMarker()
{
	if (CombatLockMarker)
	{
		CombatLockMarker->RemoveFromParent();
		CombatLockMarker = nullptr;
	}
}
