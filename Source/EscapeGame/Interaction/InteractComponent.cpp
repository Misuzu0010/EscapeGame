// Fill out your copyright notice in the Description page of Project Settings.

#include "Interaction/InteractComponent.h"

#include "CollisionQueryParams.h"
#include "CollisionShape.h"
#include "Combat/FSM/CombatActionArbiterComponent.h"
#include "Engine/EngineTypes.h"
#include "Engine/HitResult.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "GameFramework/Pawn.h"
#include "Interfaces/InteractableInterface.h"
#include "Interfaces/PickupInterface.h"

DEFINE_LOG_CATEGORY(LogEscapeInteraction);

namespace
{
	struct FInteractCandidateScore
	{
		AActor* Actor = nullptr;
		/** 量化到 1 cm² 粒度的距离平方，保证比较器严格满足弱序同时吸收微小浮点抖动。 */
		int64 QuantizedDistanceSq = 0;
		/** 交互者正前方与目标方向的点积，用于近乎等距时的朝向决胜。 */
		float ForwardDot = -1.0f;
	};
}

UInteractComponent::UInteractComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

void UInteractComponent::BeginPlay()
{
	Super::BeginPlay();
}

void UInteractComponent::OnInteract(const FInputActionValue& Value)
{
	TryInteract();
}

bool UInteractComponent::IsCandidateInteractable(AActor* Candidate, AActor* Interactor)
{
	if (!IsValid(Candidate))
	{
		return false;
	}

	if (Candidate->Implements<UInteractableInterface>())
	{
		return IInteractableInterface::Execute_CanInteract(Candidate, Interactor);
	}

	if (Candidate->Implements<UPickupInterface>())
	{
		return IPickupInterface::Execute_CanPickUp(Candidate, Interactor);
	}

	return false;
}

void UInteractComponent::SortInteractableCandidates(
	const FVector& OriginLocation,
	const FVector& ForwardDirection,
	TArray<AActor*>& InOutCandidates)
{
	if (InOutCandidates.Num() <= 1)
	{
		return;
	}

	const FVector SafeForward = ForwardDirection.GetSafeNormal();
	TArray<FInteractCandidateScore> ScoredCandidates;
	ScoredCandidates.Reserve(InOutCandidates.Num());

	for (AActor* Candidate : InOutCandidates)
	{
		if (!IsValid(Candidate))
		{
			continue;
		}

		const FVector Delta = Candidate->GetActorLocation() - OriginLocation;
		const double DistanceSq = Delta.SizeSquared();
		const FVector Direction = Delta.GetSafeNormal();

		FInteractCandidateScore Entry;
		Entry.Actor = Candidate;
		Entry.QuantizedDistanceSq = FMath::RoundToInt64(DistanceSq);
		Entry.ForwardDot = SafeForward.IsNearlyZero() || Direction.IsNearlyZero()
			? 0.0f
			: static_cast<float>(FVector::DotProduct(SafeForward, Direction));
		ScoredCandidates.Add(Entry);
	}

	ScoredCandidates.StableSort([](const FInteractCandidateScore& Left, const FInteractCandidateScore& Right)
	{
		if (Left.QuantizedDistanceSq != Right.QuantizedDistanceSq)
		{
			return Left.QuantizedDistanceSq < Right.QuantizedDistanceSq;
		}
		return Left.ForwardDot > Right.ForwardDot;
	});

	InOutCandidates.Reset(ScoredCandidates.Num());
	for (const FInteractCandidateScore& Entry : ScoredCandidates)
	{
		InOutCandidates.Add(Entry.Actor);
	}
}

void UInteractComponent::GatherSortedInteractableCandidates(TArray<AActor*>& OutCandidates) const
{
	OutCandidates.Reset();

	AActor* MyOwner = GetOwner();
	UWorld* World = GetWorld();
	if (!IsValid(MyOwner) || !World)
	{
		return;
	}

	const FVector OriginLocation = MyOwner->GetActorLocation();
	const FCollisionShape SweepShape = FCollisionShape::MakeSphere(FMath::Max(10.0f, InteractRadius));
	FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(EscapeInteractSphereSweep), false, MyOwner);
	TArray<FHitResult> OutHits;

	World->SweepMultiByChannel(
		OutHits,
		OriginLocation,
		OriginLocation,
		FQuat::Identity,
		ECC_WorldDynamic,
		SweepShape,
		QueryParams);

	if (OutHits.IsEmpty())
	{
		return;
	}

	TSet<AActor*> SeenActors;
	SeenActors.Reserve(OutHits.Num());

	for (const FHitResult& Hit : OutHits)
	{
		AActor* Candidate = Hit.GetActor();
		if (!IsValid(Candidate) || Candidate == MyOwner || SeenActors.Contains(Candidate))
		{
			continue;
		}

		SeenActors.Add(Candidate);
		if (IsCandidateInteractable(Candidate, MyOwner))
		{
			OutCandidates.Add(Candidate);
		}
	}

	SortInteractableCandidates(OriginLocation, MyOwner->GetActorForwardVector(), OutCandidates);
}

AActor* UInteractComponent::FindBestInteractableActor() const
{
	TArray<AActor*> Candidates;
	GatherSortedInteractableCandidates(Candidates);
	return Candidates.Num() > 0 ? Candidates[0] : nullptr;
}

bool UInteractComponent::TryInteract()
{
	AActor* MyOwner = GetOwner();
	if (!IsValid(MyOwner))
	{
		UE_LOG(LogEscapeInteraction, Warning, TEXT("交互失败：InteractComponent 缺少有效 Owner。"));
		return false;
	}

	if (const UCombatActionArbiterComponent* Arbiter = MyOwner->FindComponentByClass<UCombatActionArbiterComponent>();
		Arbiter && !Arbiter->CanInteract())
	{
		UE_LOG(LogEscapeInteraction, Verbose, TEXT("交互被动作仲裁器拦截：Owner=%s。"), *GetNameSafe(MyOwner));
		return false;
	}

	APawn* PawnOwner = Cast<APawn>(MyOwner);
	if (!PawnOwner)
	{
		UE_LOG(LogEscapeInteraction, Warning, TEXT("交互失败：Owner=%s 不是 APawn，无法发起世界交互。"), *GetNameSafe(MyOwner));
		return false;
	}

	TArray<AActor*> Candidates;
	GatherSortedInteractableCandidates(Candidates);
	if (Candidates.IsEmpty())
	{
		UE_LOG(LogEscapeInteraction, Verbose, TEXT("交互扫描未发现可用目标：Owner=%s, Radius=%.1f。"),
			*GetNameSafe(MyOwner), InteractRadius);
		return false;
	}

	for (AActor* Candidate : Candidates)
	{
		if (!IsValid(Candidate))
		{
			continue;
		}

		bool bSucceeded = false;
		if (Candidate->Implements<UInteractableInterface>())
		{
			bSucceeded = IInteractableInterface::Execute_Interact(Candidate, PawnOwner);
		}
		else if (Candidate->Implements<UPickupInterface>())
		{
			bSucceeded = IPickupInterface::Execute_AttemptPickUp(Candidate, PawnOwner);
		}

		if (bSucceeded)
		{
			UE_LOG(LogEscapeInteraction, Log, TEXT("世界交互成功：Owner=%s, Target=%s。"),
				*GetNameSafe(MyOwner), *GetNameSafe(Candidate));
			return true;
		}

		UE_LOG(LogEscapeInteraction, Verbose, TEXT("交互目标未消费交互请求，继续尝试下一候选：Owner=%s, Target=%s。"),
			*GetNameSafe(MyOwner), *GetNameSafe(Candidate));
	}

	return false;
}

void UInteractComponent::RequestToggleInventory()
{
	if (OnRequestToggleInventory.IsBound())
	{
		OnRequestToggleInventory.Broadcast();
	}
}
