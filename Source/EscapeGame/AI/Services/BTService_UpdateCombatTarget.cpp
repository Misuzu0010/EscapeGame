#include "AI/Services/BTService_UpdateCombatTarget.h"

#include "AbilitySystemInterface.h"
#include "AIController.h"
#include "BehaviorTree/BehaviorTreeComponent.h"
#include "BehaviorTree/BlackboardComponent.h"
#include "Combat/GAS/EscapeAbilitySystemComponent.h"
#include "Core/EscapeGameplayTags.h"
#include "EngineUtils.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Interfaces/EscapeCombatDamageable.h"

UBTService_UpdateCombatTarget::UBTService_UpdateCombatTarget()
{
	NodeName = TEXT("Update Combat Target");
	Interval = 0.25f;
	RandomDeviation = 0.f;
	bCreateNodeInstance = true;
}

void UBTService_UpdateCombatTarget::TickNode(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory, float DeltaSeconds)
{
	AAIController* AIController = OwnerComp.GetAIOwner();
	APawn* ControlledPawn = AIController ? AIController->GetPawn() : nullptr;
	UBlackboardComponent* Blackboard = OwnerComp.GetBlackboardComponent();
	if (!ControlledPawn || !Blackboard || !TargetActorKey.SelectedKeyName.IsValid())
	{
		return;
	}

	AActor* BestTarget = nullptr;
	float BestDistanceSquared = FMath::Square(FMath::Max(0.f, MaxTargetDistance));
	if (UWorld* World = ControlledPawn->GetWorld())
	{
		for (TActorIterator<AActor> It(World); It; ++It)
		{
			AActor* Candidate = *It;
			if (!IsValid(Candidate) || Candidate == ControlledPawn)
			{
				continue;
			}

			const APawn* CandidatePawn = Cast<APawn>(Candidate);
			if (!CandidatePawn || !CandidatePawn->IsPlayerControlled() || !Candidate->Implements<UEscapeCombatDamageable>())
			{
				continue;
			}

			const IAbilitySystemInterface* AbilityInterface = Cast<IAbilitySystemInterface>(Candidate);
			const UEscapeAbilitySystemComponent* ASC = AbilityInterface
				? Cast<UEscapeAbilitySystemComponent>(AbilityInterface->GetAbilitySystemComponent())
				: nullptr;
			if (!ASC || ASC->HasMatchingGameplayTag(EscapeGameplayTags::Action_State_Dead))
			{
				continue;
			}

			const float DistanceSquared = FVector::DistSquared(
				ControlledPawn->GetActorLocation(), Candidate->GetActorLocation());
			if (DistanceSquared < BestDistanceSquared)
			{
				BestDistanceSquared = DistanceSquared;
				BestTarget = Candidate;
			}
		}
	}

	Blackboard->SetValueAsObject(TargetActorKey.SelectedKeyName, BestTarget);
	if (TargetDistanceKey.SelectedKeyName.IsValid())
	{
		Blackboard->SetValueAsFloat(
			TargetDistanceKey.SelectedKeyName,
			BestTarget ? FMath::Sqrt(BestDistanceSquared) : TNumericLimits<float>::Max());
	}
}
