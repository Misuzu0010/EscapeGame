#include "AI/Tasks/BTTask_BossCombatStrafe.h"

#include "AI/Boss/BossCombatProfile.h"
#include "AI/Boss/BossTacticalBrainComponent.h"
#include "AIController.h"
#include "BehaviorTree/BehaviorTreeComponent.h"
#include "BehaviorTree/BlackboardComponent.h"
#include "Combat/FSM/CombatActionArbiterComponent.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"

UBTTask_BossCombatStrafe::UBTTask_BossCombatStrafe()
{
	NodeName = TEXT("Boss Combat Strafe");
	bNotifyTick = true;
	bNotifyTaskFinished = true;
	bCreateNodeInstance = true;
}

EBTNodeResult::Type UBTTask_BossCombatStrafe::ExecuteTask(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory)
{
	bSavedMoveConfig = false;

	AAIController* AIController = OwnerComp.GetAIOwner();
	ACharacter* BossChar = AIController ? Cast<ACharacter>(AIController->GetPawn()) : nullptr;
	UBlackboardComponent* Blackboard = OwnerComp.GetBlackboardComponent();
	if (!BossChar || !Blackboard)
	{
		return EBTNodeResult::Failed;
	}

	UBossTacticalBrainComponent* Brain = BossChar->FindComponentByClass<UBossTacticalBrainComponent>();
	if (!Brain || !Brain->ShouldStrafe())
	{
		return EBTNodeResult::Failed;
	}

	const FName TargetKeyName = TargetActorKey.SelectedKeyName.IsNone() ? FName(TEXT("TargetActor")) : TargetActorKey.SelectedKeyName;
	AActor* TargetActor = Cast<AActor>(Blackboard->GetValueAsObject(TargetKeyName));
	if (!IsValid(TargetActor))
	{
		Brain->ClearStrafeState();
		return EBTNodeResult::Failed;
	}

	StrafeDirectionSign = (Brain->GetTacticalIntent() == EBossTacticalIntent::StrafeLeft) ? -1.f : 1.f;
	AIController->StopMovement();
	AIController->SetFocus(TargetActor);

	if (UCharacterMovementComponent* MoveComp = BossChar->GetCharacterMovement())
	{
		bSavedOrientRotationToMovement = MoveComp->bOrientRotationToMovement;
		bSavedUseControllerDesiredRotation = MoveComp->bUseControllerDesiredRotation;
		SavedMaxWalkSpeed = MoveComp->MaxWalkSpeed;
		bSavedMoveConfig = true;

		// 对峙期锁定面朝玩家，由角色 2D Locomotion BlendSpace 播放左右横移与前后垫步。
		MoveComp->bOrientRotationToMovement = false;
		MoveComp->bUseControllerDesiredRotation = false;
		MoveComp->MaxWalkSpeed = Brain->CombatProfile ? Brain->CombatProfile->StrafeWalkSpeed : 190.f;
	}

	return EBTNodeResult::InProgress;
}

void UBTTask_BossCombatStrafe::TickTask(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory, float DeltaSeconds)
{
	AAIController* AIController = OwnerComp.GetAIOwner();
	ACharacter* BossChar = AIController ? Cast<ACharacter>(AIController->GetPawn()) : nullptr;
	UBlackboardComponent* Blackboard = OwnerComp.GetBlackboardComponent();
	if (!BossChar || !Blackboard)
	{
		FinishLatentTask(OwnerComp, EBTNodeResult::Failed);
		return;
	}

	const UCombatActionArbiterComponent* Arbiter = BossChar->FindComponentByClass<UCombatActionArbiterComponent>();
	if (Arbiter && Arbiter->IsHardControlledOrDead())
	{
		FinishLatentTask(OwnerComp, EBTNodeResult::Failed);
		return;
	}

	UBossTacticalBrainComponent* Brain = BossChar->FindComponentByClass<UBossTacticalBrainComponent>();
	if (!Brain || Brain->HasReactiveCounter() || !Brain->ShouldStrafe())
	{
		// 读指令惩罚触发或对峙期结束，立刻交还控制权进入出招分支。
		FinishLatentTask(OwnerComp, EBTNodeResult::Succeeded);
		return;
	}

	const FName TargetKeyName = TargetActorKey.SelectedKeyName.IsNone() ? FName(TEXT("TargetActor")) : TargetActorKey.SelectedKeyName;
	AActor* TargetActor = Cast<AActor>(Blackboard->GetValueAsObject(TargetKeyName));
	if (!IsValid(TargetActor))
	{
		Brain->ClearStrafeState();
		FinishLatentTask(OwnerComp, EBTNodeResult::Failed);
		return;
	}

	const FVector ToTargetVec = TargetActor->GetActorLocation() - BossChar->GetActorLocation();
	const float Distance = ToTargetVec.Size2D();
	const FVector ForwardToTarget = ToTargetVec.GetSafeNormal2D();
	if (!ForwardToTarget.IsNearlyZero())
	{
		// 保持平稳面朝玩家。
		const FRotator CurRot = BossChar->GetActorRotation();
		const FRotator DesiredRot(0.f, ForwardToTarget.Rotation().Yaw, 0.f);
		const FRotator NewRot = FMath::RInterpConstantTo(CurRot, DesiredRot, DeltaSeconds, StrafeFaceRateDegPerSec);
		BossChar->SetActorRotation(FRotator(CurRot.Pitch, NewRot.Yaw, CurRot.Roll));

		// 切线绕行 + 按理想中距微调径向拉扯。
		const FVector RightDir = FVector::CrossProduct(FVector::UpVector, ForwardToTarget).GetSafeNormal2D();
		const float PreferredDist = Brain->CombatProfile ? Brain->CombatProfile->PreferredStrafeDistance : 520.f;
		float RadialWeight = 0.f;
		if (Distance < PreferredDist - 120.f)
		{
			RadialWeight = -0.45f;
		}
		else if (Distance > PreferredDist + 160.f)
		{
			RadialWeight = 0.55f;
		}

		const FVector MoveDir = (RightDir * StrafeDirectionSign + ForwardToTarget * RadialWeight).GetSafeNormal2D();
		BossChar->AddMovementInput(MoveDir, 1.f);
	}
}

EBTNodeResult::Type UBTTask_BossCombatStrafe::AbortTask(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory)
{
	CleanupStrafe(OwnerComp);
	return EBTNodeResult::Aborted;
}

void UBTTask_BossCombatStrafe::OnTaskFinished(
	UBehaviorTreeComponent& OwnerComp,
	uint8* NodeMemory,
	EBTNodeResult::Type TaskResult)
{
	CleanupStrafe(OwnerComp);
	Super::OnTaskFinished(OwnerComp, NodeMemory, TaskResult);
}

void UBTTask_BossCombatStrafe::CleanupStrafe(UBehaviorTreeComponent& OwnerComp)
{
	AAIController* AIController = OwnerComp.GetAIOwner();
	ACharacter* BossChar = AIController ? Cast<ACharacter>(AIController->GetPawn()) : nullptr;
	if (AIController)
	{
		AIController->ClearFocus(EAIFocusPriority::Gameplay);
		AIController->StopMovement();
	}
	if (BossChar && bSavedMoveConfig)
	{
		if (UCharacterMovementComponent* MoveComp = BossChar->GetCharacterMovement())
		{
			MoveComp->bOrientRotationToMovement = bSavedOrientRotationToMovement;
			MoveComp->bUseControllerDesiredRotation = bSavedUseControllerDesiredRotation;
			MoveComp->MaxWalkSpeed = SavedMaxWalkSpeed;
		}
		bSavedMoveConfig = false;
	}
}
