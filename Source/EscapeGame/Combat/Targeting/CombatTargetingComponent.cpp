#include "Combat/Targeting/CombatTargetingComponent.h"

#include "AI/AICharacter_1.h"
#include "Camera/CombatLockView.h"
#include "Character/EscapeGameCharacter.h"
#include "Combat/Debug/CombatDebugSubsystem.h"
#include "Combat/GAS/EscapeAbilitySystemComponent.h"
#include "Combat/GAS/EscapeAttributeSet.h"
#include "Combat/Targeting/CombatTargetingMath.h"
#include "Core/EscapeGameplayTags.h"
#include "DrawDebugHelpers.h"
#include "Engine/OverlapResult.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "TimerManager.h"

UCombatTargetingComponent::UCombatTargetingComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

void UCombatTargetingComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	ClearLock();
	Super::EndPlay(EndPlayReason);
}

AActor* UCombatTargetingComponent::GetCurrentTarget() const
{
	return CurrentTarget.Get();
}

bool UCombatTargetingComponent::GetCurrentLockPoint(FVector& OutWorldPoint) const
{
	if (const AAICharacter_1* Target = CurrentTarget.Get())
	{
		OutWorldPoint = Target->GetCombatLockPoint();
		return true;
	}
	return false;
}

void UCombatTargetingComponent::ToggleLock()
{
	if (IsLocked())
	{
		ClearLock();
		return;
	}

	SetCurrentTarget(FindBestInitialTarget());
}

void UCombatTargetingComponent::ClearLock()
{
	SetCurrentTarget(nullptr);
}

void UCombatTargetingComponent::CycleTarget(float Direction)
{
	if (!IsLocked())
	{
		ToggleLock();
		return;
	}

	const APlayerController* Player = GetViewingPlayer();
	FCombatLockView View;
	if (!Player || !View.Capture(*Player) || FMath::IsNearlyZero(Direction))
	{
		return;
	}

	// 保留原有的角色相对左右方向与夹角优先级；第一版不绑定鼠标切换输入。
	const FVector OwnerLocation = GetOwner()->GetActorLocation();
	const FVector Forward = (CurrentTarget->GetActorLocation() - OwnerLocation).GetSafeNormal2D();
	const FVector Right = FVector::CrossProduct(FVector::UpVector, Forward);
	const float Sign = FMath::Sign(Direction);
	AAICharacter_1* BestTarget = nullptr;
	double BestScore = TNumericLimits<double>::Max();
	for (AAICharacter_1* Candidate : GatherValidTargets())
	{
		if (Candidate == CurrentTarget.Get())
		{
			continue;
		}

		const FVector ToCandidate = (Candidate->GetActorLocation() - OwnerLocation).GetSafeNormal2D();
		const double Score = 1.0 - FVector::DotProduct(Forward, ToCandidate);
		if (Score >= BestScore || FVector::DotProduct(Right, ToCandidate) * Sign <= 0.0)
		{
			continue;
		}

		const FVector LockPoint = Candidate->GetCombatLockPoint();
		FVector2D Pixel;
		if (View.ProjectVisiblePoint(LockPoint, Pixel) && !IsTargetOccluded(Candidate, View.Origin, LockPoint))
		{
			BestScore = Score;
			BestTarget = Candidate;
		}
	}

	if (BestTarget)
	{
		SetCurrentTarget(BestTarget);
	}
}

FVector UCombatTargetingComponent::GetTargetRelativeDirection(const FVector& WorldDirection) const
{
	const AActor* Target = GetCurrentTarget();
	if (!GetOwner() || !Target)
	{
		return WorldDirection.GetSafeNormal2D();
	}

	// 返回值 X/Y 分别表示朝向目标的前后分量和绕目标的左右分量。
	const FVector ToTarget = (Target->GetActorLocation() - GetOwner()->GetActorLocation()).GetSafeNormal2D();
	const FVector Right = FVector::CrossProduct(FVector::UpVector, ToTarget).GetSafeNormal();
	const FVector Direction = WorldDirection.GetSafeNormal2D();
	return FVector(FVector::DotProduct(Direction, ToTarget), FVector::DotProduct(Direction, Right), 0.f);
}

AAICharacter_1* UCombatTargetingComponent::FindBestInitialTarget() const
{
	const APlayerController* Player = GetViewingPlayer();
	FCombatLockView View;
	if (!Player || !View.Capture(*Player))
	{
		return nullptr;
	}

	const FVector OwnerLocation = GetOwner()->GetActorLocation();
	const FVector2D ScreenCenter = (FVector2D(View.ViewRect.Min) + FVector2D(View.ViewRect.Max)) * 0.5;
	const double BandWidth = View.ViewRect.Height() * FMath::Clamp(ScreenCenterBandFraction, 0.001f, 0.25f);
	AAICharacter_1* BestTarget = nullptr;
	int32 BestBand = TNumericLimits<int32>::Max();
	double BestPlayerDistanceSq = TNumericLimits<double>::Max();
	for (AAICharacter_1* Candidate : GatherValidTargets())
	{
		const FVector LockPoint = Candidate->GetCombatLockPoint();
		FVector2D Pixel;
		if (!View.ProjectVisiblePoint(LockPoint, Pixel))
		{
			continue;
		}

		const int32 Band = EscapeCombatTargetingMath::CalculateScreenCenterBand(
			FVector2D::DistSquared(Pixel, ScreenCenter), BandWidth);
		const double DistanceSq = FVector::DistSquared(Candidate->GetActorLocation(), OwnerLocation);
		if (Band > BestBand || (Band == BestBand && DistanceSq >= BestPlayerDistanceSq))
		{
			continue;
		}

		// 只有能胜过当前最优候选的敌人才需要射线，不给所有候选排序。
		if (!IsTargetOccluded(Candidate, View.Origin, LockPoint))
		{
			BestTarget = Candidate;
			BestBand = Band;
			BestPlayerDistanceSq = DistanceSq;
		}
	}
	return BestTarget;
}

TSet<AAICharacter_1*> UCombatTargetingComponent::GatherValidTargets() const
{
	TSet<AAICharacter_1*> Targets;
	const UWorld* World = GetWorld();
	const AActor* OwnerActor = GetOwner();
	if (!World || !OwnerActor || MaxLockDistance <= 0.f)
	{
		return Targets;
	}

	FCollisionQueryParams Params(SCENE_QUERY_STAT(CombatLockCandidates), false, OwnerActor);
	TArray<FOverlapResult> Overlaps;
	World->OverlapMultiByObjectType(Overlaps, OwnerActor->GetActorLocation(), FQuat::Identity,
		FCollisionObjectQueryParams(ECC_Pawn), FCollisionShape::MakeSphere(MaxLockDistance), Params);
	for (const FOverlapResult& Overlap : Overlaps)
	{
		AAICharacter_1* Enemy = Cast<AAICharacter_1>(Overlap.GetActor());
		if (!Targets.Contains(Enemy) && IsValidTarget(Enemy))
		{
			Targets.Add(Enemy);
		}
	}
	return Targets;
}

const APlayerController* UCombatTargetingComponent::GetViewingPlayer() const
{
	const AEscapeGameCharacter* Character = Cast<AEscapeGameCharacter>(GetOwner());
	const APlayerController* Player = Character ? Cast<APlayerController>(Character->GetController()) : nullptr;
	return Player && Player->IsLocalPlayerController() && Player->GetPawn() == Character &&
		Player->GetViewTarget() == Character ? Player : nullptr;
}

bool UCombatTargetingComponent::IsValidTarget(const AAICharacter_1* Candidate) const
{
	const AActor* OwnerActor = GetOwner();
	if (!OwnerActor || !IsValid(Candidate) || !Candidate->bCanBeCombatLocked)
	{
		return false;
	}

	const UEscapeAbilitySystemComponent* ASC = Candidate->GetEscapeAbilitySystemComponent();
	const UEscapeAttributeSet* Attributes = Candidate->GetAbilityAttributeSet();
	return ASC && Attributes && Attributes->GetHealth() > 0.f &&
		!ASC->HasMatchingGameplayTag(EscapeGameplayTags::Action_State_Dead) &&
		EscapeCombatTargetingMath::IsWithinMaxDistanceSquared(
			FVector::DistSquared(Candidate->GetActorLocation(), OwnerActor->GetActorLocation()), MaxLockDistance);
}

bool UCombatTargetingComponent::IsTargetOccluded(const AAICharacter_1* Candidate,
	const FVector& ViewLocation, const FVector& LockPoint) const
{
	const UWorld* World = GetWorld();
	if (!World)
	{
		return true;
	}

	FCollisionQueryParams Params(SCENE_QUERY_STAT(CombatLockVisibility), false, GetOwner());
	Params.AddIgnoredActor(Candidate);
	return World->LineTraceTestByChannel(ViewLocation, LockPoint, ECC_Visibility, Params);
}

void UCombatTargetingComponent::ValidateCurrentTarget()
{
	const AAICharacter_1* Target = CurrentTarget.Get();
	const APlayerController* Player = GetViewingPlayer();
	const UWorld* World = GetWorld();
	if (!Player || !World || !IsValidTarget(Target))
	{
		ClearLock();
		return;
	}

	FVector ViewLocation;
	FRotator ViewRotation;
	Player->GetPlayerViewPoint(ViewLocation, ViewRotation);
	const double Now = World->GetTimeSeconds();
	bCurrentTargetVisible = !IsTargetOccluded(Target, ViewLocation, Target->GetCombatLockPoint());
	if (bCurrentTargetVisible)
	{
		LastVisibleTime = Now;
	}
	else if (EscapeCombatTargetingMath::IsOcclusionGraceExpired(Now, LastVisibleTime, OcclusionGraceDuration))
	{
		ClearLock();
	}
}

void UCombatTargetingComponent::SetCurrentTarget(AAICharacter_1* NewTarget)
{
	// 敌人被销毁后 Get() 会变为 nullptr，但仍要清理计时器并通知 HUD 解锁。
	if (NewTarget ? CurrentTarget.Get() == NewTarget : CurrentTarget.IsExplicitlyNull())
	{
		return;
	}

	CurrentTarget = NewTarget;
	bCurrentTargetVisible = NewTarget != nullptr;
	if (UWorld* World = GetWorld())
	{
		LastVisibleTime = World->GetTimeSeconds();
		FTimerManager& Timers = World->GetTimerManager();
		if (NewTarget)
		{
			// 只在持有锁定时运行，10 Hz 检查距离、死亡和遮挡。
			Timers.SetTimer(ValidationTimerHandle, this, &UCombatTargetingComponent::ValidateCurrentTarget, 0.1f, true);
		}
		else
		{
			Timers.ClearTimer(ValidationTimerHandle);
		}

		if (UCombatDebugSubsystem* DebugSubsystem = World->GetSubsystem<UCombatDebugSubsystem>())
		{
			DebugSubsystem->RecordCombatEvent(TEXT("TargetChanged"), GetOwner(), NewTarget);
			if (DebugSubsystem->bDrawTargeting && NewTarget)
			{
				DrawDebugLine(World, GetOwner()->GetActorLocation(), NewTarget->GetCombatLockPoint(), FColor::Green, false, 0.2f, 0, 2.f);
			}
		}
	}
	OnTargetChanged.Broadcast(NewTarget);
}
