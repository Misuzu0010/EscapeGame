#include "AI/Tasks/BTTask_BossSelectMove.h"

#include "AI/Boss/BossTacticalBrainComponent.h"
#include "AIController.h"
#include "BehaviorTree/BehaviorTreeComponent.h"
#include "BehaviorTree/BlackboardComponent.h"
#include "Combat/FSM/CombatActionArbiterComponent.h"
#include "GameFramework/Pawn.h"

UBTTask_BossSelectMove::UBTTask_BossSelectMove()
{
	NodeName = TEXT("Boss Select Move");
}

EBTNodeResult::Type UBTTask_BossSelectMove::ExecuteTask(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory)
{
	AAIController* AIController = OwnerComp.GetAIOwner();
	APawn* ControlledPawn = AIController ? AIController->GetPawn() : nullptr;
	UBlackboardComponent* Blackboard = OwnerComp.GetBlackboardComponent();
	if (!ControlledPawn || !Blackboard)
	{
		return EBTNodeResult::Failed;
	}

	const UCombatActionArbiterComponent* Arbiter = ControlledPawn->FindComponentByClass<UCombatActionArbiterComponent>();
	if (Arbiter && Arbiter->IsHardControlledOrDead())
	{
		return EBTNodeResult::Failed;
	}

	UBossTacticalBrainComponent* Brain = ControlledPawn->FindComponentByClass<UBossTacticalBrainComponent>();
	if (!Brain)
	{
		return EBTNodeResult::Failed;
	}

	const FName TargetKeyName = TargetActorKey.SelectedKeyName.IsNone() ? FName(TEXT("TargetActor")) : TargetActorKey.SelectedKeyName;
	AActor* TargetActor = Cast<AActor>(Blackboard->GetValueAsObject(TargetKeyName));
	if (!IsValid(TargetActor))
	{
		Brain->ClearPlannedMove(true);
		return EBTNodeResult::Failed;
	}

	const float Distance = FVector::Dist2D(ControlledPawn->GetActorLocation(), TargetActor->GetActorLocation());
	const float SignedAngle = UBossTacticalBrainComponent::ComputeSignedHorizontalAngleDeg(ControlledPawn, TargetActor);

	FName SelectedMoveId = NAME_None;
	if (!Brain->SelectNextMove(TargetActor, Distance, SignedAngle, SelectedMoveId))
	{
		return EBTNodeResult::Failed;
	}

	const FName PlannedKeyName = HasPlannedMoveKey.SelectedKeyName.IsNone() ? FName(TEXT("bHasPlannedMove")) : HasPlannedMoveKey.SelectedKeyName;
	if (Blackboard->GetKeyID(PlannedKeyName) != FBlackboard::InvalidKey)
	{
		Blackboard->SetValueAsBool(PlannedKeyName, true);
	}
	return EBTNodeResult::Succeeded;
}
