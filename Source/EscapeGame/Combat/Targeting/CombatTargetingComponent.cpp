#include "Combat/Targeting/CombatTargetingComponent.h"
#include "Combat/Targeting/CombatTargetingMath.h"

#include "AbilitySystemInterface.h"
#include "Combat/GAS/EscapeAbilitySystemComponent.h"
#include "Core/EscapeGameplayTags.h"
#include "Interfaces/EscapeCombatDamageable.h"
#include "Combat/Debug/CombatDebugSubsystem.h"
#include "DrawDebugHelpers.h"
#include "EngineUtils.h"
#include "GameFramework/Actor.h"
#include "GameFramework/PlayerController.h"

UCombatTargetingComponent::UCombatTargetingComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

void UCombatTargetingComponent::BeginPlay()
{
	Super::BeginPlay();

	if (UWorld* World = GetWorld())
	{
		// 锁定有效性无需逐帧检查，10 Hz 足以处理死亡、离距和遮挡。
		World->GetTimerManager().SetTimer(
			ValidationTimerHandle,
			this,
			&UCombatTargetingComponent::ValidateCurrentTarget,
			0.1f,
			true);
	}
}

void UCombatTargetingComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(ValidationTimerHandle);
	}

	CurrentTarget = nullptr;
	Super::EndPlay(EndPlayReason);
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
	if (!GetOwner() || !IsLocked() || !IsValid(CurrentTarget))
	{
		ToggleLock();
		return;
	}

	// 以“角色到当前目标”为前方建立局部平面，Direction 决定只搜索左侧或右侧。
	const FVector OwnerLocation = GetOwner()->GetActorLocation();
	const FVector Forward = (CurrentTarget->GetActorLocation() - OwnerLocation).GetSafeNormal2D();
	const FVector Right = FVector::CrossProduct(FVector::UpVector, Forward).GetSafeNormal();
	const float SignedDirection = Direction >= 0.f ? 1.f : -1.f;

	AActor* BestTarget = nullptr;
	float BestScore = TNumericLimits<float>::Max();
	for (AActor* Candidate : GatherValidTargets())
	{
		if (Candidate == CurrentTarget)
		{
			continue;
		}

		const FVector ToCandidate = (Candidate->GetActorLocation() - OwnerLocation).GetSafeNormal2D();
		const float Side = FVector::DotProduct(Right, ToCandidate) * SignedDirection;
		if (Side <= 0.f)
		{
			continue;
		}

		// 点积越大代表与当前目标方向越接近，因此 1-Dot 越小越优先。
		const float Score = EscapeCombatTargetingMath::CalculateSideTargetScore(
			FVector::DotProduct(Forward, ToCandidate));
		if (Score < BestScore)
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
	if (!GetOwner() || !IsLocked() || !IsValid(CurrentTarget))
	{
		return WorldDirection.GetSafeNormal2D();
	}

	// 返回值 X/Y 分别表示朝向目标的前后分量和绕目标的左右分量。
	const FVector ToTarget = (CurrentTarget->GetActorLocation() - GetOwner()->GetActorLocation()).GetSafeNormal2D();
	const FVector Right = FVector::CrossProduct(FVector::UpVector, ToTarget).GetSafeNormal();
	const FVector Direction = WorldDirection.GetSafeNormal2D();
	return FVector(FVector::DotProduct(Direction, ToTarget), FVector::DotProduct(Direction, Right), 0.f);
}

AActor* UCombatTargetingComponent::FindBestInitialTarget() const
{
	const AActor* OwnerActor = GetOwner();
	if (!OwnerActor)
	{
		return nullptr;
	}

	FVector ViewLocation = OwnerActor->GetActorLocation();
	FRotator ViewRotation = OwnerActor->GetActorRotation();
	if (const APawn* Pawn = Cast<APawn>(OwnerActor))
	{
		if (const APlayerController* PC = Cast<APlayerController>(Pawn->GetController()))
		{
			PC->GetPlayerViewPoint(ViewLocation, ViewRotation);
		}
	}

	// 镜头夹角权重大于距离，使准星附近目标优先于更近但偏离视线的目标。
	const FVector ViewForward = ViewRotation.Vector();
	AActor* BestTarget = nullptr;
	float BestScore = TNumericLimits<float>::Max();
	for (AActor* Candidate : GatherValidTargets())
	{
		const FVector ToCandidate = Candidate->GetActorLocation() - ViewLocation;
		const float Distance = ToCandidate.Size();
		const float Angle = FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(FVector::DotProduct(ViewForward, ToCandidate.GetSafeNormal()), -1.f, 1.f)));
		if (Distance > MaxLockDistance || Angle > MaxLockAngle || IsTargetOccluded(Candidate))
		{
			continue;
		}

		const float Score = EscapeCombatTargetingMath::CalculateInitialTargetScore(Angle, Distance);
		if (Score < BestScore)
		{
			BestScore = Score;
			BestTarget = Candidate;
		}
	}
	return BestTarget;
}

TArray<AActor*> UCombatTargetingComponent::GatherValidTargets() const
{
	TArray<AActor*> Targets;
	if (UWorld* World = GetWorld())
	{
		for (TActorIterator<AActor> It(World); It; ++It)
		{
			if (IsValidTarget(*It))
			{
				Targets.Add(*It);
			}
		}
	}
	return Targets;
}

bool UCombatTargetingComponent::IsValidTarget(AActor* Candidate) const
{
	if (!IsValid(Candidate) || Candidate == GetOwner() || !Candidate->Implements<UEscapeCombatDamageable>())
	{
		return false;
	}

	// 可受击接口只说明能接收战斗结果；GAS 接口和 Dead Tag 进一步保证目标仍可战斗。
	const IAbilitySystemInterface* AbilityInterface = Cast<IAbilitySystemInterface>(Candidate);
	const UEscapeAbilitySystemComponent* ASC = AbilityInterface
		? Cast<UEscapeAbilitySystemComponent>(AbilityInterface->GetAbilitySystemComponent())
		: nullptr;
	if (!ASC || ASC->HasMatchingGameplayTag(EscapeGameplayTags::Action_State_Dead))
	{
		return false;
	}

	return EscapeCombatTargetingMath::IsWithinMaxDistanceSquared(
		FVector::DistSquared(Candidate->GetActorLocation(), GetOwner()->GetActorLocation()),
		MaxLockDistance);
}

bool UCombatTargetingComponent::IsTargetOccluded(AActor* Candidate) const
{
	if (!Candidate || !GetWorld())
	{
		return true;
	}

	FCollisionQueryParams Params(SCENE_QUERY_STAT(CombatTargeting), false, GetOwner());
	FHitResult Hit;
	return GetWorld()->LineTraceSingleByChannel(
		Hit,
		GetOwner()->GetActorLocation(),
		Candidate->GetActorLocation(),
		ECC_Visibility,
		Params) && Hit.GetActor() != Candidate;
}

void UCombatTargetingComponent::ValidateCurrentTarget()
{
	if (!IsLocked())
	{
		return;
	}

	if (!IsValidTarget(CurrentTarget))
	{
		ClearLock();
		return;
	}

	// 短暂遮挡只更新时间差，不立即解锁，避免经过柱子等场景物体时锁定抖动。
	const float Now = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.f;
	if (!IsTargetOccluded(CurrentTarget))
	{
		LastVisibleTime = Now;
	}
	else if (EscapeCombatTargetingMath::IsOcclusionGraceExpired(
		Now, LastVisibleTime, OcclusionGraceDuration))
	{
		ClearLock();
	}
}

void UCombatTargetingComponent::SetCurrentTarget(AActor* NewTarget)
{
	if (CurrentTarget == NewTarget)
	{
		return;
	}

	CurrentTarget = NewTarget;
	LastVisibleTime = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.f;
	if (UWorld* World = GetWorld())
	{
		if (UCombatDebugSubsystem* DebugSubsystem = World->GetSubsystem<UCombatDebugSubsystem>())
		{
			DebugSubsystem->RecordCombatEvent(TEXT("TargetChanged"), GetOwner(), CurrentTarget);
			if (DebugSubsystem->bDrawTargeting && CurrentTarget)
			{
				DrawDebugLine(World, GetOwner()->GetActorLocation(), CurrentTarget->GetActorLocation(), FColor::Green, false, 0.2f, 0, 2.f);
			}
		}
	}
	OnTargetChanged.Broadcast(CurrentTarget);
}
