#include "AI/Services/BTService_UpdateCombatTarget.h"

#include "AbilitySystemInterface.h"
#include "AIController.h"
#include "BehaviorTree/BehaviorTreeComponent.h"
#include "BehaviorTree/BlackboardComponent.h"
#include "Combat/Debug/CombatDebugSubsystem.h"
#include "Combat/GAS/EscapeAbilitySystemComponent.h"
#include "Core/EscapeGameplayTags.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Interfaces/EscapeCombatDamageable.h"

UBTService_UpdateCombatTarget::UBTService_UpdateCombatTarget()
{
	NodeName = TEXT("Update Combat Target");
	// 错峰随机抖动避免群体 AI 同帧扎堆刷新黑板。
	Interval = 0.25f;
	RandomDeviation = 0.05f;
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

	// 使用平方距离比较，仅遍历玩家控制器而非全场景 Actor，消除 O(N_actors) 遍历开销。
	AActor* BestTarget = nullptr;
	float BestDistanceSquared = FMath::Square(FMath::Max(0.f, MaxTargetDistance));
	if (UWorld* World = ControlledPawn->GetWorld())
	{
		for (FConstPlayerControllerIterator It = World->GetPlayerControllerIterator(); It; ++It)
		{
			const APlayerController* PlayerController = It->Get();
			APawn* CandidatePawn = PlayerController ? PlayerController->GetPawn() : nullptr;
			if (!IsValid(CandidatePawn) || CandidatePawn == ControlledPawn ||
				!CandidatePawn->IsPlayerControlled() || !CandidatePawn->Implements<UEscapeCombatDamageable>())
			{
				continue;
			}

			const IAbilitySystemInterface* AbilityInterface = Cast<IAbilitySystemInterface>(CandidatePawn);
			const UEscapeAbilitySystemComponent* ASC = AbilityInterface
				? Cast<UEscapeAbilitySystemComponent>(AbilityInterface->GetAbilitySystemComponent())
				: nullptr;
			if (!ASC || ASC->HasMatchingGameplayTag(EscapeGameplayTags::Action_State_Dead))
			{
				continue;
			}

			const float DistanceSquared = FVector::DistSquared(
				ControlledPawn->GetActorLocation(), CandidatePawn->GetActorLocation());
			if (DistanceSquared < BestDistanceSquared)
			{
				BestDistanceSquared = DistanceSquared;
				BestTarget = CandidatePawn;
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

#if !UE_BUILD_SHIPPING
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
#endif
}
