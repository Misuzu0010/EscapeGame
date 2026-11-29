// Fill out your copyright notice in the Description page of Project Settings.

#include "Interaction/InteractComponent.h"

#include "Character/EscapeGamePlayerController.h"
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
#include "TimerManager.h"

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
	StartFocusScanTimer();
}

void UInteractComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	ClearFocusScanTimer();
	CachedFocusedActor.Reset();
	CachedFocusedPrompt = FText::GetEmpty();
	Super::EndPlay(EndPlayReason);
}

void UInteractComponent::StartFocusScanTimer()
{
	ClearFocusScanTimer();
	APawn* PawnOwner = Cast<APawn>(GetOwner());
	UWorld* World = GetWorld();
	if (!IsValid(PawnOwner) || !PawnOwner->IsLocallyControlled() || !World)
	{
		return;
	}

	const float Interval = FMath::Max(0.02f, FocusScanInterval);
	World->GetTimerManager().SetTimer(
		FocusScanTimerHandle,
		this,
		&UInteractComponent::RefreshFocusedInteractableNow,
		Interval,
		true);
}

void UInteractComponent::ClearFocusScanTimer()
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(FocusScanTimerHandle);
	}
	FocusScanTimerHandle.Invalidate();
}

FText UInteractComponent::GetCandidateInteractPrompt(AActor* Candidate, AActor* Interactor)
{
	if (!IsValid(Candidate))
	{
		return FText::GetEmpty();
	}

	if (Candidate->Implements<UInteractableInterface>())
	{
		const FText InteractText = IInteractableInterface::Execute_GetInteractText(Candidate, Interactor);
		if (!InteractText.IsEmpty())
		{
			return InteractText;
		}
	}

	if (Candidate->Implements<UPickupInterface>())
	{
		const FText PickupText = IPickupInterface::Execute_GetPickUpText(Candidate, Interactor);
		if (!PickupText.IsEmpty())
		{
			return PickupText;
		}
		return FText::FromString(TEXT("拾取"));
	}

	return FText::FromString(TEXT("交互"));
}

void UInteractComponent::RefreshFocusedInteractableNow()
{
	AActor* NewTarget = nullptr;
	FText NewPrompt = FText::GetEmpty();

	AActor* MyOwner = GetOwner();
	if (IsValid(MyOwner))
	{
		bool bCanShowPrompt = true;
		if (const UCombatActionArbiterComponent* Arbiter = MyOwner->FindComponentByClass<UCombatActionArbiterComponent>();
			Arbiter && !Arbiter->CanInteract())
		{
			bCanShowPrompt = false;
		}

		if (bCanShowPrompt)
		{
			if (const APawn* PawnOwner = Cast<APawn>(MyOwner))
			{
				if (const AEscapeGamePlayerController* PC = Cast<AEscapeGamePlayerController>(PawnOwner->GetController());
					PC && (PC->HasModalGameplayInput() || PC->IsDialogueBlockingCombat()))
				{
					bCanShowPrompt = false;
				}
			}
		}

		if (bCanShowPrompt)
		{
			NewTarget = FindBestInteractableActor();
			if (IsValid(NewTarget))
			{
				NewPrompt = GetCandidateInteractPrompt(NewTarget, MyOwner);
			}
		}
	}

	if (CachedFocusedActor.Get() != NewTarget || !CachedFocusedPrompt.EqualTo(NewPrompt))
	{
		CachedFocusedActor = NewTarget;
		CachedFocusedPrompt = NewPrompt;
		OnFocusedInteractableChanged.Broadcast(NewTarget, NewPrompt);
	}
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
			RefreshFocusedInteractableNow();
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
