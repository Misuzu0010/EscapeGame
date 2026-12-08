// Copyright Epic Games, Inc. All Rights Reserved.

#include "Camera/EscapeSpringArmComponent.h"

#include "Components/PrimitiveComponent.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"

UEscapeSpringArmComponent::UEscapeSpringArmComponent(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	bOnlyCollideWithWorldStatic = true;
	bIgnorePawnsInCameraCollision = true;
	bSmoothCollisionRecovery = true;
	CollisionPullInSpeed = 30.f;
	CollisionRecoverySpeed = 8.f;
}

bool UEscapeSpringArmComponent::IsPawnOrAttachedToPawn(const AActor* Actor)
{
	const AActor* Current = Actor;
	int32 Depth = 0;
	while (Current && Depth < 8)
	{
		if (Current->IsA<APawn>())
		{
			return true;
		}
		Current = Current->GetAttachParentActor();
		++Depth;
	}
	return false;
}

bool UEscapeSpringArmComponent::PerformEnvironmentCameraSweep(
	const FVector& ArmOrigin,
	const FVector& DesiredLoc,
	FHitResult& OutHit) const
{
	const UWorld* World = GetWorld();
	if (!World)
	{
		return false;
	}

	FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(EscapeSpringArm), false, GetOwner());
	const FCollisionShape Sphere = FCollisionShape::MakeSphere(FMath::Max(ProbeSize, 1.f));

	// 始终按 ProbeChannel（默认 ECC_Camera）扫掠，确保触发盒/植被/显式设置 Camera=Ignore 的物体不会被误判为实体墙；
	// 再对阻挡命中逐次剔除 Pawn、角色附着物及（开启仅静态墙体时的）非 WorldStatic 物体。
	constexpr int32 MaxRetries = 8;
	for (int32 Attempt = 0; Attempt < MaxRetries; ++Attempt)
	{
		FHitResult CandidateHit;
		if (!World->SweepSingleByChannel(CandidateHit, ArmOrigin, DesiredLoc, FQuat::Identity, ProbeChannel, Sphere, QueryParams))
		{
			return false;
		}

		const AActor* HitActor = CandidateHit.GetActor();
		const UPrimitiveComponent* HitComp = CandidateHit.GetComponent();
		const bool bIsPawnHit =
			(HitActor && IsPawnOrAttachedToPawn(HitActor)) ||
			(HitComp && HitComp->GetCollisionObjectType() == ECC_Pawn);
		const bool bRejectPawn = (bOnlyCollideWithWorldStatic || bIgnorePawnsInCameraCollision) && bIsPawnHit;
		const bool bRejectNonStatic = bOnlyCollideWithWorldStatic && HitComp && HitComp->GetCollisionObjectType() != ECC_WorldStatic;

		if (bRejectPawn || bRejectNonStatic)
		{
			if (bIsPawnHit && HitActor)
			{
				QueryParams.AddIgnoredActor(HitActor);
			}
			else if (HitComp)
			{
				QueryParams.AddIgnoredComponent(HitComp);
			}
			else if (HitActor)
			{
				QueryParams.AddIgnoredActor(HitActor);
			}
			else
			{
				return false;
			}
			continue;
		}

		OutHit = CandidateHit;
		return true;
	}

	return false;
}

double UEscapeSpringArmComponent::ComputeBlendedArmDistance(
	double DesiredDistance,
	double HitDistance,
	bool bHitSomething,
	float DeltaTime)
{
	const double SafeDesired = FMath::Max(0.0, DesiredDistance);
	const double TargetDistance = bHitSomething
		? FMath::Clamp(HitDistance, 0.0, SafeDesired)
		: SafeDesired;

	if (!bHasCachedArmDistance || DeltaTime <= KINDA_SMALL_NUMBER)
	{
		CachedArmDistance = TargetDistance;
		bHasCachedArmDistance = true;
		return CachedArmDistance;
	}

	if (TargetDistance < CachedArmDistance)
	{
		// 撞墙拉近：速度 <= 0 时瞬间贴墙防穿模；正值时高速平滑拉近
		CachedArmDistance = (CollisionPullInSpeed <= 0.f)
			? TargetDistance
			: FMath::FInterpTo(CachedArmDistance, TargetDistance, static_cast<double>(DeltaTime), static_cast<double>(CollisionPullInSpeed));
	}
	else if (TargetDistance > CachedArmDistance)
	{
		// 离开障碍恢复：柔和回弹，避免镜头瞬间跳远
		CachedArmDistance = (!bSmoothCollisionRecovery || CollisionRecoverySpeed <= 0.f)
			? TargetDistance
			: FMath::FInterpTo(CachedArmDistance, TargetDistance, static_cast<double>(DeltaTime), static_cast<double>(CollisionRecoverySpeed));
	}

	CachedArmDistance = FMath::Clamp(CachedArmDistance, 0.0, SafeDesired);
	return CachedArmDistance;
}

FVector UEscapeSpringArmComponent::BlendLocations(
	const FVector& DesiredArmLocation,
	const FVector& TraceHitLocation,
	bool bHitSomething,
	float DeltaTime)
{
	const FVector ArmOrigin = PreviousArmOrigin;
	const FVector ArmVector = DesiredArmLocation - ArmOrigin;
	const double DesiredDistance = ArmVector.Size();
	if (DesiredDistance <= KINDA_SMALL_NUMBER)
	{
		bHasCachedArmDistance = false;
		return DesiredArmLocation;
	}

	const FVector ArmDir = ArmVector / DesiredDistance;
	const double HitDistance = bHitSomething
		? FMath::Clamp(FVector::DotProduct(TraceHitLocation - ArmOrigin, ArmDir), 0.0, DesiredDistance)
		: DesiredDistance;
	const double BlendedDistance = ComputeBlendedArmDistance(DesiredDistance, HitDistance, bHitSomething, DeltaTime);
	return ArmOrigin + ArmDir * BlendedDistance;
}

void UEscapeSpringArmComponent::UpdateDesiredArmLocation(
	bool bDoTrace,
	bool bDoLocationLag,
	bool bDoRotationLag,
	float DeltaTime)
{
	// 复用父类完整的旋转/位置延迟、子步进与偏移计算，仅替换防穿墙扫掠与平滑混合段。
	Super::UpdateDesiredArmLocation(false, bDoLocationLag, bDoRotationLag, DeltaTime);

	if (!bDoTrace || TargetArmLength <= KINDA_SMALL_NUMBER || !GetWorld())
	{
		bHasCachedArmDistance = false;
		return;
	}

	const FVector ArmOrigin = PreviousArmOrigin;
	const FVector DesiredLoc = UnfixedCameraPosition;

	FHitResult HitResult;
	const bool bHit = PerformEnvironmentCameraSweep(ArmOrigin, DesiredLoc, HitResult) && HitResult.bBlockingHit;
	const FVector EffectiveHitLoc = (bHit && HitResult.bStartPenetrating) ? ArmOrigin : HitResult.Location;
	const FVector ResultLoc = BlendLocations(DesiredLoc, EffectiveHitLoc, bHit, DeltaTime);
	bIsCameraFixed = !ResultLoc.Equals(DesiredLoc, 0.1);

	const FTransform WorldCamTM(PreviousDesiredRot, ResultLoc);
	const FTransform RelCamTM = WorldCamTM.GetRelativeTransform(GetComponentTransform());
	RelativeSocketLocation = RelCamTM.GetLocation();
	RelativeSocketRotation = RelCamTM.GetRotation();
	UpdateChildTransforms();
}
