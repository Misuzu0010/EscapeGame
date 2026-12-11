#include "AI/Services/BTService_UpdateCombatTarget.h"

#include "AI/AICharacter_1.h"
#include "AI/Spawning/EscapeWorldZoneSubsystem.h"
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
	UpdateCombatTarget(OwnerComp.GetAIOwner(), OwnerComp.GetBlackboardComponent());
}

void UBTService_UpdateCombatTarget::UpdateCombatTarget(AAIController* AIController, UBlackboardComponent* Blackboard)
{
	APawn* ControlledPawn = AIController ? AIController->GetPawn() : nullptr;
	if (!ControlledPawn || !Blackboard || TargetActorKey.SelectedKeyName.IsNone() ||
		Blackboard->GetKeyID(TargetActorKey.SelectedKeyName) == FBlackboard::InvalidKey)
	{
		return;
	}

	const bool bHasTargetDistanceKey =
		!TargetDistanceKey.SelectedKeyName.IsNone() &&
		Blackboard->GetKeyID(TargetDistanceKey.SelectedKeyName) != FBlackboard::InvalidKey;
	const bool bHasReturnHomeKey =
		!IsReturningHomeKey.SelectedKeyName.IsNone() &&
		Blackboard->GetKeyID(IsReturningHomeKey.SelectedKeyName) != FBlackboard::InvalidKey;
	const bool bHasHomeLocationKey =
		!HomeLocationKey.SelectedKeyName.IsNone() &&
		Blackboard->GetKeyID(HomeLocationKey.SelectedKeyName) != FBlackboard::InvalidKey;

	const AAICharacter_1* AIChar = Cast<AAICharacter_1>(ControlledPawn);
	if (AIChar && bHasHomeLocationKey)
	{
		Blackboard->SetValueAsVector(HomeLocationKey.SelectedKeyName, AIChar->GetHomeLocation());
	}

	auto WriteTargetToBlackboard = [&](AActor* NewTarget, float NewDistance)
	{
		AActor* PreviousTarget = Cast<AActor>(Blackboard->GetValueAsObject(TargetActorKey.SelectedKeyName));
		Blackboard->SetValueAsObject(TargetActorKey.SelectedKeyName, NewTarget);
		if (bHasTargetDistanceKey)
		{
			Blackboard->SetValueAsFloat(TargetDistanceKey.SelectedKeyName, NewDistance);
		}

#if !UE_BUILD_SHIPPING
		if (PreviousTarget != NewTarget)
		{
			if (UWorld* World = ControlledPawn->GetWorld())
			{
				if (UCombatDebugSubsystem* DebugSubsystem = World->GetSubsystem<UCombatDebugSubsystem>())
				{
					DebugSubsystem->RecordCombatEvent(
						NewTarget ? TEXT("AITargetUpdated") : TEXT("AITargetCleared"),
						ControlledPawn,
						NewTarget);
				}
			}
		}
#endif
	};

	// 软脱战牵引：仅维护 bIsReturningHome 与 TargetActor 黑板状态，归位移动完全交由 BT ReturnHome 分支独占执行。
	if (AIChar && AIChar->SoftLeashRadius > 0.0f)
	{
		const float DistToHome2D = FVector::Dist2D(ControlledPawn->GetActorLocation(), AIChar->GetHomeLocation());
		bool bReturningHome = bHasReturnHomeKey ? Blackboard->GetValueAsBool(IsReturningHomeKey.SelectedKeyName) : false;

		if (bReturningHome)
		{
			if (DistToHome2D <= FMath::Max(50.0f, ReturnHomeArrivalRadius))
			{
				bReturningHome = false;
				Blackboard->SetValueAsBool(IsReturningHomeKey.SelectedKeyName, false);
			}
			else
			{
				WriteTargetToBlackboard(nullptr, TNumericLimits<float>::Max());
				return;
			}
		}
		else if (DistToHome2D > AIChar->SoftLeashRadius)
		{
			if (bHasReturnHomeKey)
			{
				Blackboard->SetValueAsBool(IsReturningHomeKey.SelectedKeyName, true);
			}
			WriteTargetToBlackboard(nullptr, TNumericLimits<float>::Max());
			return;
		}
	}

	const float EffectiveMaxDistance =
		(AIChar && AIChar->AggroRadiusOverride > 0.0f) ? AIChar->AggroRadiusOverride : MaxTargetDistance;

	// 使用平方距离比较，仅遍历玩家控制器而非全场景 Actor，消除 O(N_actors) 遍历开销。
	AActor* BestTarget = nullptr;
	float BestDistanceSquared = FMath::Square(FMath::Max(0.f, EffectiveMaxDistance));
	if (UWorld* World = ControlledPawn->GetWorld())
	{
		const UEscapeWorldZoneSubsystem* ZoneSubsystem = World->GetSubsystem<UEscapeWorldZoneSubsystem>();
		for (FConstPlayerControllerIterator It = World->GetPlayerControllerIterator(); It; ++It)
		{
			const APlayerController* PlayerController = It->Get();
			APawn* CandidatePawn = PlayerController ? PlayerController->GetPawn() : nullptr;
			if (!IsValid(CandidatePawn) || CandidatePawn == ControlledPawn ||
				!CandidatePawn->IsPlayerControlled() || !CandidatePawn->Implements<UEscapeCombatDamageable>())
			{
				continue;
			}

			// 安全区内玩家禁止成为敌人索敌目标。
			if (ZoneSubsystem && ZoneSubsystem->IsActorInSafeZone(CandidatePawn))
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

	WriteTargetToBlackboard(BestTarget, BestTarget ? FMath::Sqrt(BestDistanceSquared) : TNumericLimits<float>::Max());
}
