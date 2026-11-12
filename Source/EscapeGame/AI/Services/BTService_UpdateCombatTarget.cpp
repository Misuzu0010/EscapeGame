#include "AI/Services/BTService_UpdateCombatTarget.h"

#include "AbilitySystemInterface.h"
#include "AIController.h"
#include "BehaviorTree/BehaviorTreeComponent.h"
#include "BehaviorTree/BlackboardComponent.h"
#include "Combat/Debug/CombatDebugSubsystem.h"
#include "Combat/GAS/EscapeAbilitySystemComponent.h"
#include "Core/EscapeGameplayTags.h"
#include "EngineUtils.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Interfaces/EscapeCombatDamageable.h"

UBTService_UpdateCombatTarget::UBTService_UpdateCombatTarget()
{
	NodeName = TEXT("Update Combat Target");
	// 目标搜索无需逐帧执行；固定低频更新可控制大量 AI 同时存在时的遍历开销。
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

	// 使用平方距离比较，遍历过程中避免为每个候选目标计算平方根。
	AActor* BestTarget = nullptr;
	float BestDistanceSquared = FMath::Square(FMath::Max(0.f, MaxTargetDistance));
	if (UWorld* World = ControlledPawn->GetWorld())
	{
		// 当前 Demo 只选择有效、存活且由玩家控制的可受击 Pawn。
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

	// 统一在搜索结束后写黑板，避免行为树在遍历中观察到中间候选结果。
	AActor* PreviousTarget = Cast<AActor>(Blackboard->GetValueAsObject(TargetActorKey.SelectedKeyName));
	Blackboard->SetValueAsObject(TargetActorKey.SelectedKeyName, BestTarget);
	if (TargetDistanceKey.SelectedKeyName.IsValid())
	{
		Blackboard->SetValueAsFloat(
			TargetDistanceKey.SelectedKeyName,
			BestTarget ? FMath::Sqrt(BestDistanceSquared) : TNumericLimits<float>::Max());
	}

	// 仅在目标实际变化时记录事件，避免 Service 的低频轮询污染调试缓存。
	if (PreviousTarget != BestTarget)
	{
		if (UWorld* World = ControlledPawn->GetWorld())
		{
			if (UCombatDebugSubsystem* DebugSubsystem = World->GetSubsystem<UCombatDebugSubsystem>())
			{
				DebugSubsystem->RecordCombatEvent(
					BestTarget ? TEXT("AITargetUpdated") : TEXT("AITargetCleared"),
					ControlledPawn,
					BestTarget);
			}
		}
	}
}
