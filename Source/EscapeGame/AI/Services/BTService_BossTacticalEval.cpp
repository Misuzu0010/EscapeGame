#include "AI/Services/BTService_BossTacticalEval.h"

#include "AI/Boss/BossTacticalBrainComponent.h"
#include "AIController.h"
#include "BehaviorTree/BehaviorTreeComponent.h"
#include "BehaviorTree/BlackboardComponent.h"
#include "Combat/FSM/CombatActionArbiterComponent.h"
#include "Combat/GAS/EscapeAbilitySystemComponent.h"
#include "Core/EscapeGameplayTags.h"
#include "GameFramework/Pawn.h"

UBTService_BossTacticalEval::UBTService_BossTacticalEval()
{
	NodeName = TEXT("Boss Tactical Eval");
	// 10Hz 战术采样，既保证 0.15~0.25s 读指令延迟精度，又远低于每帧开销。
	Interval = 0.10f;
	RandomDeviation = 0.02f;
	bCreateNodeInstance = true;
}

void UBTService_BossTacticalEval::TickNode(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory, float DeltaSeconds)
{
	Super::TickNode(OwnerComp, NodeMemory, DeltaSeconds);

	AAIController* AIController = OwnerComp.GetAIOwner();
	APawn* ControlledPawn = AIController ? AIController->GetPawn() : nullptr;
	UBlackboardComponent* Blackboard = OwnerComp.GetBlackboardComponent();
	if (!ControlledPawn || !Blackboard)
	{
		return;
	}

	const FName TargetKeyName = TargetActorKey.SelectedKeyName.IsNone() ? FName(TEXT("TargetActor")) : TargetActorKey.SelectedKeyName;
	AActor* TargetActor = Cast<AActor>(Blackboard->GetValueAsObject(TargetKeyName));

	UBossTacticalBrainComponent* Brain = ControlledPawn->FindComponentByClass<UBossTacticalBrainComponent>();
	if (Brain)
	{
		Brain->TickTacticalPerception(DeltaSeconds, TargetActor);
	}

	const UCombatActionArbiterComponent* Arbiter = ControlledPawn->FindComponentByClass<UCombatActionArbiterComponent>();
	const UEscapeAbilitySystemComponent* ASC = ControlledPawn->FindComponentByClass<UEscapeAbilitySystemComponent>();

	const bool bHardControlled =
		(Arbiter && Arbiter->IsHardControlledOrDead()) ||
		(Brain && Brain->IsInPhaseTransition()) ||
		(ASC && (ASC->HasMatchingGameplayTag(EscapeGameplayTags::Action_State_Dead) ||
			ASC->HasMatchingGameplayTag(EscapeGameplayTags::State_Lock_PhaseTransition) ||
			ASC->HasMatchingGameplayTag(EscapeGameplayTags::State_Status_Executable)));

	const float Distance = IsValid(TargetActor)
		? FVector::Dist2D(ControlledPawn->GetActorLocation(), TargetActor->GetActorLocation())
		: TNumericLimits<float>::Max();
	const float AbsAngle = IsValid(TargetActor)
		? FMath::Abs(UBossTacticalBrainComponent::ComputeSignedHorizontalAngleDeg(ControlledPawn, TargetActor))
		: 0.f;

	auto WriteFloatIfBound = [Blackboard](const FBlackboardKeySelector& Key, const TCHAR* FallbackName, float Value)
	{
		const FName KeyName = Key.SelectedKeyName.IsNone() ? FName(FallbackName) : Key.SelectedKeyName;
		if (Blackboard->GetKeyID(KeyName) != FBlackboard::InvalidKey)
		{
			Blackboard->SetValueAsFloat(KeyName, Value);
		}
	};

	auto WriteBoolIfBound = [Blackboard](const FBlackboardKeySelector& Key, const TCHAR* FallbackName, bool Value)
	{
		const FName KeyName = Key.SelectedKeyName.IsNone() ? FName(FallbackName) : Key.SelectedKeyName;
		if (Blackboard->GetKeyID(KeyName) != FBlackboard::InvalidKey)
		{
			Blackboard->SetValueAsBool(KeyName, Value);
		}
	};

	WriteFloatIfBound(TargetDistanceKey, TEXT("TargetDistance"), Distance);
	WriteFloatIfBound(TargetAngleAbsKey, TEXT("TargetAngleAbs"), AbsAngle);
	WriteBoolIfBound(IsHardControlledKey, TEXT("bIsHardControlled"), bHardControlled);
	WriteBoolIfBound(HasPlannedMoveKey, TEXT("bHasPlannedMove"), Brain ? Brain->HasPlannedMove() : false);
	WriteBoolIfBound(HasReactiveCounterKey, TEXT("bHasReactiveCounter"), Brain ? Brain->HasReactiveCounter() : false);
	WriteBoolIfBound(ShouldStrafeKey, TEXT("bShouldStrafe"), Brain ? Brain->ShouldStrafe() : false);
	WriteBoolIfBound(BossPhase3Key, TEXT("bBossPhase3"), Brain ? (Brain->CurrentPhase >= 3) : false);
}
