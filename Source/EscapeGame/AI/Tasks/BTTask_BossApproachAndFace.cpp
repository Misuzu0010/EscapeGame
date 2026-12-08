#include "AI/Tasks/BTTask_BossApproachAndFace.h"

#include "AI/Boss/BossCombatProfile.h"
#include "AI/Boss/BossTacticalBrainComponent.h"
#include "AIController.h"
#include "AITypes.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "BehaviorTree/BehaviorTreeComponent.h"
#include "BehaviorTree/BlackboardComponent.h"
#include "Combat/FSM/CombatActionArbiterComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Navigation/PathFollowingComponent.h"

UBTTask_BossApproachAndFace::UBTTask_BossApproachAndFace()
{
	NodeName = TEXT("Boss Approach And Face");
	bNotifyTick = true;
	bNotifyTaskFinished = true;
	bCreateNodeInstance = true;
}

float UBTTask_BossApproachAndFace::ResolveRequiredFaceHalfAngle(const FBossMoveDefinition& Move, float FaceToleranceDeg)
{
	// 显式侧后方专属反击招（MinHalfAngle > 0）沿用自身扇区配置。
	if (Move.MinHalfAngle > 0.f)
	{
		return FMath::Clamp(Move.MaxHalfAngle, Move.MinHalfAngle, 180.f);
	}

	// 近似以自身为圆心的全周 AOE（如风暴旋风）无需起手先转正即可直接释放。
	if (Move.HitDetectionMode == EBossHitDetectionMode::AreaSphere &&
		Move.MaxHalfAngle >= 175.f &&
		FMath::Abs(Move.AoeForwardOffset) <= FMath::Max(10.f, Move.DetectionRadius * 0.2f))
	{
		return 180.f;
	}

	// 常规正面挥砍与前偏重砸：将“起手对准容差”与“选招宽扇区 MaxHalfAngle”解耦，防止偏角 60~135° 直接砍空气。
	const float ClampedTolerance = FMath::Clamp(FaceToleranceDeg, 5.f, 90.f);
	return FMath::Min(ClampedTolerance, FMath::Max(5.f, Move.MaxHalfAngle));
}

EBTNodeResult::Type UBTTask_BossApproachAndFace::ExecuteTask(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory)
{
	ElapsedSeconds = 0.f;
	ActiveTurnMontage.Reset();
	bSavedMoveConfig = false;

	AAIController* AIController = OwnerComp.GetAIOwner();
	ACharacter* BossChar = AIController ? Cast<ACharacter>(AIController->GetPawn()) : nullptr;
	UBlackboardComponent* Blackboard = OwnerComp.GetBlackboardComponent();
	if (!BossChar || !Blackboard)
	{
		return EBTNodeResult::Failed;
	}

	const UCombatActionArbiterComponent* Arbiter = BossChar->FindComponentByClass<UCombatActionArbiterComponent>();
	if (Arbiter && Arbiter->IsHardControlledOrDead())
	{
		return EBTNodeResult::Failed;
	}

	UBossTacticalBrainComponent* Brain = BossChar->FindComponentByClass<UBossTacticalBrainComponent>();
	if (!Brain || !Brain->GetPlannedMoveDefinition())
	{
		return EBTNodeResult::Failed;
	}

	if (UCharacterMovementComponent* MoveComp = BossChar->GetCharacterMovement())
	{
		SavedMaxWalkSpeed = MoveComp->MaxWalkSpeed;
		bSavedOrientRotationToMovement = MoveComp->bOrientRotationToMovement;
		bSavedMoveConfig = true;
	}

	Brain->SetTacticalIntent(Brain->HasReactiveCounter() ? EBossTacticalIntent::ReactiveCounter : EBossTacticalIntent::Approach);
	return EBTNodeResult::InProgress;
}

void UBTTask_BossApproachAndFace::TickTask(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory, float DeltaSeconds)
{
	ElapsedSeconds += DeltaSeconds;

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
	const FBossMoveDefinition* PlannedMove = Brain ? Brain->GetPlannedMoveDefinition() : nullptr;
	if (!Brain || !PlannedMove)
	{
		FinishLatentTask(OwnerComp, EBTNodeResult::Failed);
		return;
	}

	const FName TargetKeyName = TargetActorKey.SelectedKeyName.IsNone() ? FName(TEXT("TargetActor")) : TargetActorKey.SelectedKeyName;
	AActor* TargetActor = Cast<AActor>(Blackboard->GetValueAsObject(TargetKeyName));
	if (!IsValid(TargetActor))
	{
		Brain->ClearPlannedMove(true);
		FinishLatentTask(OwnerComp, EBTNodeResult::Failed);
		return;
	}

	if (ElapsedSeconds >= MaxApproachSeconds)
	{
		Brain->ClearPlannedMove(false);
		FinishLatentTask(OwnerComp, EBTNodeResult::Failed);
		return;
	}

	// 若正在播放原地 RootMotion 转向蒙太奇，先等转向动作播放完毕再检查朝向。
	USkeletalMeshComponent* Mesh = BossChar->GetMesh();
	UAnimInstance* AnimInstance = Mesh ? Mesh->GetAnimInstance() : nullptr;
	if (ActiveTurnMontage.IsValid())
	{
		if (AnimInstance && AnimInstance->Montage_IsPlaying(ActiveTurnMontage.Get()))
		{
			return;
		}
		ActiveTurnMontage.Reset();
	}

	const FVector ToTargetVec = TargetActor->GetActorLocation() - BossChar->GetActorLocation();
	const float Distance = ToTargetVec.Size2D();
	const FVector ToTargetDir = ToTargetVec.GetSafeNormal2D();
	const float SignedAngle = UBossTacticalBrainComponent::ComputeSignedHorizontalAngleDeg(BossChar, TargetActor);
	const float AbsAngle = FMath::Abs(SignedAngle);

	const float DesiredMaxRange = FMath::Max(120.f, PlannedMove->MaxRange * 0.92f);
	const float DesiredMinRange = FMath::Max(0.f, PlannedMove->MinRange);
	const UBossCombatProfile* Profile = Brain->CombatProfile;
	UCharacterMovementComponent* MoveComp = BossChar->GetCharacterMovement();

	// 1. 距离过远：使用不含胶囊体半径叠加的导航请求逼近目标，避免中心距大于射程却触发 AlreadyAtGoal 原地罚站。
	if (Distance > DesiredMaxRange)
	{
		if (MoveComp)
		{
			MoveComp->bOrientRotationToMovement = bSavedMoveConfig ? bSavedOrientRotationToMovement : true;
			const float WalkSpeed = Profile ? Profile->ApproachWalkSpeed : 280.f;
			const float RunSpeed = Profile ? Profile->ApproachRunSpeed : 520.f;
			const float RunThreshold = Profile ? Profile->ApproachRunThreshold : 320.f;
			MoveComp->MaxWalkSpeed = (Distance - DesiredMaxRange > RunThreshold) ? RunSpeed : WalkSpeed;
		}

		FAIMoveRequest MoveReq(TargetActor);
		MoveReq.SetAcceptanceRadius(FMath::Max(30.f, DesiredMaxRange * 0.78f));
		MoveReq.SetUsePathfinding(true);
		MoveReq.SetAllowPartialPath(true);
		MoveReq.SetReachTestIncludesAgentRadius(false);
		MoveReq.SetReachTestIncludesGoalRadius(false);
		const FPathFollowingRequestResult MoveResult = AIController->MoveTo(MoveReq);

		if (MoveResult.Code != EPathFollowingRequestResult::RequestSuccessful && !ToTargetDir.IsNearlyZero())
		{
			// 导航网格局部不可达或贴边提前返回时退回平滑直走输入，保证 Boss 不会卡死原地。
			BossChar->AddMovementInput(ToTargetDir, 1.f);
		}
		return;
	}

	// 2. 距离过近（针对中远距突进招式）：保持面朝目标小幅后退拉出起手间距，不转身露背。
	if (DesiredMinRange > 0.f && Distance < DesiredMinRange * 0.85f)
	{
		AIController->StopMovement();
		if (MoveComp)
		{
			MoveComp->bOrientRotationToMovement = false;
			MoveComp->MaxWalkSpeed = Profile ? Profile->StrafeWalkSpeed : 200.f;
		}
		if (!ToTargetDir.IsNearlyZero())
		{
			const FRotator CurRot = BossChar->GetActorRotation();
			const FRotator DesiredRot(0.f, ToTargetDir.Rotation().Yaw, 0.f);
			const FRotator NewRot = FMath::RInterpConstantTo(CurRot, DesiredRot, DeltaSeconds, FallbackTurnRateDegPerSec);
			BossChar->SetActorRotation(FRotator(CurRot.Pitch, NewRot.Yaw, CurRot.Roll));
			BossChar->AddMovementInput(-ToTargetDir, 1.f);
		}
		return;
	}

	// 3. 已进入招式射程，停步并按起手对准容差校验朝向。
	AIController->StopMovement();

	const float RequiredMaxAngle = ResolveRequiredFaceHalfAngle(*PlannedMove, ApproachFaceToleranceDeg);
	const bool bAngleReady = (AbsAngle >= PlannedMove->MinHalfAngle && AbsAngle <= RequiredMaxAngle);
	if (bAngleReady)
	{
		FinishLatentTask(OwnerComp, EBTNodeResult::Succeeded);
		return;
	}

	// 原地转向对齐期间暂时关闭速度朝向旋转，避免停步残余刹车速度与原地转向角速度打架。
	if (MoveComp)
	{
		MoveComp->bOrientRotationToMovement = false;
	}

	// 4. 非紧急反制且偏角超过阈值时优先播原地 RootMotion ±90°/±180° 转向蒙太奇；读指令反制或小偏角直接快速平滑转正。
	const bool bIsReactiveCounter = Brain->HasReactiveCounter();
	if (!bIsReactiveCounter && Profile && AnimInstance && AbsAngle >= TurnMontageAngleThreshold && PlannedMove->MinHalfAngle <= 0.f)
	{
		TSoftObjectPtr<UAnimMontage> ChosenTurnSoft;
		if (AbsAngle >= 135.f)
		{
			ChosenTurnSoft = SignedAngle >= 0.f ? Profile->TurnMontages.TurnRight180 : Profile->TurnMontages.TurnLeft180;
		}
		else
		{
			ChosenTurnSoft = SignedAngle >= 0.f ? Profile->TurnMontages.TurnRight90 : Profile->TurnMontages.TurnLeft90;
		}

		if (UAnimMontage* TurnMontage = ChosenTurnSoft.LoadSynchronous())
		{
			if (AnimInstance->Montage_Play(TurnMontage, 1.25f) > 0.f)
			{
				ActiveTurnMontage = TurnMontage;
				return;
			}
		}
	}

	if (!ToTargetDir.IsNearlyZero())
	{
		const float TurnRate = bIsReactiveCounter ? (FallbackTurnRateDegPerSec * 1.4f) : FallbackTurnRateDegPerSec;
		const FRotator CurRot = BossChar->GetActorRotation();
		const FRotator DesiredRot(0.f, ToTargetDir.Rotation().Yaw, 0.f);
		const FRotator NewRot = FMath::RInterpConstantTo(CurRot, DesiredRot, DeltaSeconds, TurnRate);
		BossChar->SetActorRotation(FRotator(CurRot.Pitch, NewRot.Yaw, CurRot.Roll));
	}
}

EBTNodeResult::Type UBTTask_BossApproachAndFace::AbortTask(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory)
{
	CleanupApproach(OwnerComp, true);
	return EBTNodeResult::Aborted;
}

void UBTTask_BossApproachAndFace::OnTaskFinished(
	UBehaviorTreeComponent& OwnerComp,
	uint8* NodeMemory,
	EBTNodeResult::Type TaskResult)
{
	CleanupApproach(OwnerComp, TaskResult != EBTNodeResult::Succeeded);
	Super::OnTaskFinished(OwnerComp, NodeMemory, TaskResult);
}

void UBTTask_BossApproachAndFace::CleanupApproach(UBehaviorTreeComponent& OwnerComp, bool bStopTurnMontage)
{
	AAIController* AIController = OwnerComp.GetAIOwner();
	ACharacter* BossChar = AIController ? Cast<ACharacter>(AIController->GetPawn()) : nullptr;
	if (AIController)
	{
		AIController->StopMovement();
	}
	if (BossChar)
	{
		if (bSavedMoveConfig)
		{
			if (UCharacterMovementComponent* MoveComp = BossChar->GetCharacterMovement())
			{
				MoveComp->MaxWalkSpeed = SavedMaxWalkSpeed;
				MoveComp->bOrientRotationToMovement = bSavedOrientRotationToMovement;
			}
			bSavedMoveConfig = false;
		}
		if (bStopTurnMontage && ActiveTurnMontage.IsValid())
		{
			if (USkeletalMeshComponent* Mesh = BossChar->GetMesh())
			{
				if (UAnimInstance* AnimInstance = Mesh->GetAnimInstance())
				{
					if (AnimInstance->Montage_IsPlaying(ActiveTurnMontage.Get()))
					{
						AnimInstance->Montage_Stop(0.15f, ActiveTurnMontage.Get());
					}
				}
			}
		}
	}
	ActiveTurnMontage.Reset();
}
