#include "Combat/GAS/Abilities/EscapeExecutionAbility.h"

#include "Abilities/Tasks/AbilityTask_PlayMontageAndWait.h"
#include "AbilitySystemInterface.h"
#include "AIController.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Animation/Skeleton.h"
#include "BrainComponent.h"
#include "Combat/CombatReactionProfileDataAsset.h"
#include "Combat/FSM/CombatActionArbiterComponent.h"
#include "Combat/GAS/CombatPostureRecoveryComponent.h"
#include "Combat/GAS/EscapeAbilitySystemComponent.h"
#include "Combat/GAS/EscapeAttributeSet.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Core/EscapeGameplayTags.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"

namespace
{
	UEscapeAbilitySystemComponent* GetExecutionASC(AActor* Actor)
	{
		const IAbilitySystemInterface* Interface = Cast<IAbilitySystemInterface>(Actor);
		return Interface ? Cast<UEscapeAbilitySystemComponent>(Interface->GetAbilitySystemComponent()) : nullptr;
	}

	bool IsExecutionParticipantAlive(const UEscapeAbilitySystemComponent* ASC)
	{
		const UEscapeAttributeSet* Attributes = ASC ? ASC->GetSet<UEscapeAttributeSet>() : nullptr;
		return Attributes && Attributes->GetHealth() > 0.f &&
			!ASC->HasMatchingGameplayTag(EscapeGameplayTags::Action_State_Dead);
	}
}

UEscapeExecutionAbility::UEscapeExecutionAbility()
{
	InitializeEscapeAbilityTags(EscapeGameplayTags::Ability_Combat_Execution);
	ActivationOwnedTags.AddTag(EscapeGameplayTags::Action_State_Attacking);
	ActivationBlockedTags.AddTag(EscapeGameplayTags::Action_State_Dead);
	ActivationBlockedTags.AddTag(EscapeGameplayTags::State_Debuff_Stun);
	ActivationBlockedTags.AddTag(EscapeGameplayTags::State_Status_Invincible);
}

void UEscapeExecutionAbility::GatherPreloadMontagePaths(TArray<FSoftObjectPath>& OutPaths) const
{
	AddPreloadMontagePath(OutPaths, ExecutionMontage);
	AddPreloadMontagePath(OutPaths, TargetExecutionMontage);
}

void UEscapeExecutionAbility::ActivateAbility(const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo,
	const FGameplayEventData* TriggerEventData)
{
	bResolvingHit = bCancelAfterHit = false;
	bPlaybackReady = bPendingHit = bHitProcessed = bDamageCommitted = false;
	bPlayerCompleted = bTargetCompleted = false;
	TargetMontageInstanceId = INDEX_NONE;
	ExecutionTarget = ResolveExecutionTarget(TriggerEventData);
	ACharacter* Player = Cast<ACharacter>(GetEscapeAvatarActor());
	ACharacter* Target = Cast<ACharacter>(ExecutionTarget);
	UEscapeAbilitySystemComponent* SelfASC = GetEscapeAbilitySystemComponent();
	UEscapeAbilitySystemComponent* TargetASC = GetExecutionASC(Target);
	if (!ActorInfo || !Player || !Target || !IsExecutionParticipantAlive(SelfASC) ||
		!IsExecutionTargetValid(Player, Target, true) || SelfASC->IsExecutionLocked() || TargetASC->IsExecutionLocked())
	{
		UE_LOG(LogTemp, Warning,
			TEXT("Execution 失败：基础条件或空间门禁未通过（Player=%s, Target=%s, SelfLocked=%d, TargetLocked=%d）。"),
			*GetNameSafe(Player),
			*GetNameSafe(Target),
			SelfASC ? static_cast<int32>(SelfASC->IsExecutionLocked()) : -1,
			TargetASC ? static_cast<int32>(TargetASC->IsExecutionLocked()) : -1);
		CancelExecution();
		return;
	}

	PlayerMontage = ResolvePreloadedMontage(ExecutionMontage);
	TargetMontage = ResolveTargetExecutionMontage(Target);
	UAnimInstance* PlayerAnim = Player->GetMesh() ? Player->GetMesh()->GetAnimInstance() : nullptr;
	UAnimInstance* TargetAnim = Target->GetMesh() ? Target->GetMesh()->GetAnimInstance() : nullptr;
	const USkeleton* PlayerSkeleton = (Player->GetMesh() && Player->GetMesh()->GetSkeletalMeshAsset())
		? Player->GetMesh()->GetSkeletalMeshAsset()->GetSkeleton()
		: nullptr;
	const USkeleton* TargetSkeleton = (Target->GetMesh() && Target->GetMesh()->GetSkeletalMeshAsset())
		? Target->GetMesh()->GetSkeletalMeshAsset()->GetSkeleton()
		: nullptr;
	const bool bPlayerSkeletonCompatible = !PlayerMontage || !PlayerMontage->GetSkeleton() || !PlayerSkeleton ||
		PlayerMontage->GetSkeleton() == PlayerSkeleton;
	const bool bTargetSkeletonCompatible = !TargetMontage || !TargetMontage->GetSkeleton() || !TargetSkeleton ||
		TargetMontage->GetSkeleton() == TargetSkeleton;
	if (!PlayerMontage || !TargetMontage || PlayerMontage->GetPlayLength() <= 0.f ||
		TargetMontage->GetPlayLength() <= 0.f || !PlayerAnim || !TargetAnim || ActorInfo->GetAnimInstance() != PlayerAnim ||
		!bPlayerSkeletonCompatible || !bTargetSkeletonCompatible ||
		!IsExecutionTargetValid(Player, Target, true) || !CanAlignParticipants(Player, Target))
	{
		UE_LOG(LogTemp, Warning,
			TEXT("Execution 失败：PlayerMontage=%s(SkelOk=%d), TargetMontage=%s(SkelOk=%d), CanAlign=%d, Target=%s。"),
			*GetNameSafe(PlayerMontage),
			static_cast<int32>(bPlayerSkeletonCompatible),
			*GetNameSafe(TargetMontage),
			static_cast<int32>(bTargetSkeletonCompatible),
			static_cast<int32>(CanAlignParticipants(Player, Target)),
			*GetNameSafe(Target));
		CancelExecution();
		return;
	}

	// 先让目标经 TargetArbiter 进入受控 Execution 态，再加挂双方 TryReserveExecution 锁，
	// 避免先上锁导致 TargetArbiter 拒绝进入受控态；若进入失败则不占用任何锁。
	PlayerState.Arbiter = Player->FindComponentByClass<UCombatActionArbiterComponent>();
	TargetState.Arbiter = Target->FindComponentByClass<UCombatActionArbiterComponent>();
	if (UCombatActionArbiterComponent* TargetArbiter = TargetState.Arbiter.Get())
	{
		if (!TargetArbiter->EnterExecutionVictimState(Player))
		{
			CancelExecution();
			return;
		}
		TargetState.bEnteredArbiterExecutionState = true;
	}

	// 再占用两端并取消其他战斗能力，避免取消回调重入开启新的攻击或处决。
	if (!SelfASC->TryReserveExecution(this))
	{
		CancelExecution();
		return;
	}
	PlayerState.ASC = SelfASC;
	if (!TargetASC->TryReserveExecution(this))
	{
		CancelExecution();
		return;
	}
	TargetState.ASC = TargetASC;
	LockParticipant(PlayerState, Player);
	LockParticipant(TargetState, Target);
	FGameplayTagContainer CombatTags;
	CombatTags.AddTag(EscapeGameplayTags::Ability_Combat);
	SelfASC->CancelAbilities(&CombatTags, nullptr, this);
	TargetASC->CancelAbilities(&CombatTags, nullptr, this);
	if (!IsActive() || IsEndingEscapeAbility())
	{
		return;
	}
	for (UEscapeAbilitySystemComponent* ParticipantASC : {SelfASC, TargetASC})
	{
		for (const FGameplayAbilitySpec& Spec : ParticipantASC->GetActivatableAbilities())
		{
			if (Spec.IsActive() && Spec.GetPrimaryInstance() != this && Spec.Ability &&
				Spec.Ability->GetAssetTags().HasAny(CombatTags))
			{
				// 不强制打破其他 Ability 的不可取消规则；无法独占双方时处决本身失败。
				CancelExecution();
				return;
			}
		}
	}
	if (!IsExecutionTargetValid(Player, Target, true) || !AlignParticipants(Player, Target))
	{
		CancelExecution();
		return;
	}

	// 先初始化目标动作，再播放玩家动作。双方就绪前收到的伤害 Notify 只缓存。
	UAnimMontage* MontageToStart = TargetMontage;
	if (TargetAnim->Montage_Play(MontageToStart, 1.f) <= 0.f)
	{
		CancelExecution();
		return;
	}
	// Montage_Play 可同步触发旧动画回调；若本次处决在其中取消，停止刚开始的目标动画。
	if (!IsActive() || IsEndingEscapeAbility())
	{
		TargetAnim->Montage_Stop(0.1f, MontageToStart);
		return;
	}
	FAnimMontageInstance* TargetInstance = TargetAnim->GetActiveInstanceForMontage(TargetMontage);
	if (!TargetInstance)
	{
		CancelExecution();
		return;
	}
	TargetMontageInstanceId = TargetInstance->GetInstanceID();
	FOnMontageEnded TargetEndDelegate;
	TargetEndDelegate.BindUObject(this, &UEscapeExecutionAbility::HandleTargetMontageEnded);
	TargetAnim->Montage_SetEndDelegate(TargetEndDelegate, TargetMontage);
	FOnMontageBlendingOutStarted TargetBlendDelegate;
	TargetBlendDelegate.BindUObject(this, &UEscapeExecutionAbility::HandleTargetMontageBlendOut);
	TargetAnim->Montage_SetBlendingOutDelegate(TargetBlendDelegate, TargetMontage);

	MontageTask = CreateAbilityMontageTask(PlayerMontage, 1.f, NAME_None, true, 1.f, 0.f, true);
	if (!MontageTask)
	{
		CancelExecution();
		return;
	}
	MontageTask->OnCompleted.AddDynamic(this, &UEscapeExecutionAbility::HandleMontageCompleted);
	MontageTask->OnInterrupted.AddDynamic(this, &UEscapeExecutionAbility::HandleMontageInterrupted);
	MontageTask->OnCancelled.AddDynamic(this, &UEscapeExecutionAbility::HandleMontageInterrupted);
	MontageTask->ReadyForActivation();
	if (!IsActive() || !MontageTask || IsEndingEscapeAbility())
	{
		return;
	}
	bPlaybackReady = true;
	if (PlayerState.Arbiter.IsValid())
	{
		NotifyArbiterAbilityActivated(EMasterCombatState::Execution);
		PlayerState.bEnteredArbiterExecutionState = true;
	}
	if (bPendingHit)
	{
		HandleExecutionHit(Player->GetMesh(), PlayerMontage);
	}
}

void UEscapeExecutionAbility::HandleExecutionHit(USkeletalMeshComponent* SourceMesh, UAnimSequenceBase* Animation)
{
	ACharacter* Player = PlayerState.Character.Get();
	if (!IsActive() || IsEndingEscapeAbility() || bHitProcessed || !Player ||
		SourceMesh != Player->GetMesh() || Animation != PlayerMontage)
	{
		return;
	}
	if (!bPlaybackReady)
	{
		bPendingHit = true;
		return;
	}
	bPendingHit = false;
	bHitProcessed = true;
	UEscapeAbilitySystemComponent* SelfASC = PlayerState.ASC.Get();
	UEscapeAbilitySystemComponent* TargetASC = TargetState.ASC.Get();
	UAnimInstance* TargetAnim = TargetState.AnimInstance.Get();
	if (!IsExecutionParticipantAlive(SelfASC) || !IsExecutionTargetValid(Player, ExecutionTarget, false) ||
		!TargetAnim || !TargetAnim->Montage_IsPlaying(TargetMontage))
	{
		CancelExecution();
		return;
	}
	const UEscapeAttributeSet* Attributes = TargetASC->GetSet<UEscapeAttributeSet>();
	const bool bBoss = TargetASC->HasMatchingGameplayTag(EscapeGameplayTags::Boss_Phase_2) ||
		TargetASC->HasMatchingGameplayTag(EscapeGameplayTags::Boss_Phase_3) ||
		TargetASC->HasMatchingGameplayTag(EscapeGameplayTags::Enemy_Boss_Gatekeeper) ||
		TargetASC->HasMatchingGameplayTag(EscapeGameplayTags::Enemy_Boss_AltusGodefroy);
	const float Damage = bBoss ? Attributes->GetMaxHealth() * BossExecutionHealthFraction : ExecutionDamage;
	if (!FMath::IsFinite(Damage) || Damage <= 0.f ||
		(bBoss && (BossExecutionHealthFraction <= 0.f || BossExecutionHealthFraction > 1.f)))
	{
		CancelExecution();
		return;
	}
	const float HealthBefore = Attributes->GetHealth();
	bResolvingHit = true;
	bDamageCommitted = SelfASC->ApplyExecutionDamageToTarget(TargetASC, Damage) &&
		Attributes->GetHealth() < HealthBefore;
	// 生命伤害已生效后，即使同步委托中断演出，也完成本次结算，不回滚伤害。
	if (bDamageCommitted && IsExecutionParticipantAlive(TargetASC))
	{
		const float Recovery = Attributes->GetMaxPosture() - Attributes->GetPosture();
		if (Recovery > 0.f && !TargetASC->ApplyPostureRecoveryEffect(Recovery))
		{
			UE_LOG(LogTemp, Error, TEXT("Execution 已造成伤害，但回满架势失败，Target=%s。"), *GetNameSafe(ExecutionTarget));
			bCancelAfterHit = true;
		}
	}
	if (bDamageCommitted && TargetASC->HasMatchingGameplayTag(EscapeGameplayTags::State_Status_Executable))
	{
		TargetASC->RemoveLooseGameplayTag(EscapeGameplayTags::State_Status_Executable);
	}
	bResolvingHit = false;
	if (!bDamageCommitted || bCancelAfterHit)
	{
		CancelExecution();
	}
}

bool UEscapeExecutionAbility::CanExecuteTarget(AActor* TargetActor) const
{
	return IsExecutionTargetValid(GetEscapeAvatarActor(), TargetActor, true);
}

bool UEscapeExecutionAbility::CanExecuteTargetFromActor(const AActor* AvatarActor, AActor* TargetActor) const
{
	return IsExecutionTargetValid(AvatarActor, TargetActor, true);
}

UAnimMontage* UEscapeExecutionAbility::ResolveTargetExecutionMontage(const AActor* TargetActor) const
{
	if (const UEscapeAbilitySystemComponent* TargetASC = GetExecutionASC(const_cast<AActor*>(TargetActor)))
	{
		if (const UCombatReactionProfileDataAsset* TargetProfile = TargetASC->GetReactionProfile())
		{
			if (IsValid(TargetProfile->ExecutionVictimMontage))
			{
				return TargetProfile->ExecutionVictimMontage;
			}
		}
	}
	return ResolvePreloadedMontage(TargetExecutionMontage);
}

float UEscapeExecutionAbility::ResolveEffectiveAlignmentDistance(const ACharacter* Player, const ACharacter* Target) const
{
	if (const UEscapeAbilitySystemComponent* TargetASC = GetExecutionASC(const_cast<ACharacter*>(Target)))
	{
		if (const UCombatReactionProfileDataAsset* TargetProfile = TargetASC->GetReactionProfile())
		{
			if (TargetProfile->ExecutionAlignmentDistanceOverride > 0.f &&
				FMath::IsFinite(TargetProfile->ExecutionAlignmentDistanceOverride))
			{
				return TargetProfile->ExecutionAlignmentDistanceOverride;
			}
		}
	}

	const float PlayerRadius = (Player && Player->GetCapsuleComponent())
		? Player->GetCapsuleComponent()->GetScaledCapsuleRadius()
		: 0.f;
	const float TargetRadius = (Target && Target->GetCapsuleComponent())
		? Target->GetCapsuleComponent()->GetScaledCapsuleRadius()
		: 0.f;
	const float MinNonOverlapDistance = (PlayerRadius > 0.f && TargetRadius > 0.f)
		? (PlayerRadius + TargetRadius + 15.f)
		: 0.f;
	return FMath::Max(AlignmentDistance, MinNonOverlapDistance);
}

bool UEscapeExecutionAbility::IsExecutionTargetValid(const AActor* Avatar, AActor* TargetActor, bool bCheckGeometry) const
{
	UEscapeAbilitySystemComponent* ASC = GetExecutionASC(TargetActor);
	if (!IsValid(Avatar) || !IsValid(TargetActor) || TargetActor == Avatar || !IsExecutionParticipantAlive(ASC) ||
		!ASC->HasMatchingGameplayTag(EscapeGameplayTags::State_Status_Executable) ||
		ASC->HasMatchingGameplayTag(EscapeGameplayTags::State_Status_Invincible))
	{
		return false;
	}
	if (!bCheckGeometry)
	{
		return true;
	}

	const ACharacter* AvatarChar = Cast<ACharacter>(Avatar);
	const ACharacter* TargetChar = Cast<ACharacter>(TargetActor);
	const float AvatarRadius = (AvatarChar && AvatarChar->GetCapsuleComponent())
		? AvatarChar->GetCapsuleComponent()->GetScaledCapsuleRadius()
		: 0.f;
	const float TargetRadius = (TargetChar && TargetChar->GetCapsuleComponent())
		? TargetChar->GetCapsuleComponent()->GetScaledCapsuleRadius()
		: 0.f;
	const float AvatarHalfHeight = (AvatarChar && AvatarChar->GetCapsuleComponent())
		? AvatarChar->GetCapsuleComponent()->GetScaledCapsuleHalfHeight()
		: 88.f;
	const float TargetHalfHeight = (TargetChar && TargetChar->GetCapsuleComponent())
		? TargetChar->GetCapsuleComponent()->GetScaledCapsuleHalfHeight()
		: 88.f;

	// 采用 2D 表面净距 + 独立竖直容差 + 2D 水平前方夹角，兼顾普通小怪与大体型/高大 Boss 及坡地场景。
	const FVector ToTarget = TargetActor->GetActorLocation() - Avatar->GetActorLocation();
	const float MaxVerticalDelta = FMath::Max(160.f, AvatarHalfHeight + TargetHalfHeight);
	if (FMath::Abs(ToTarget.Z) > MaxVerticalDelta)
	{
		return false;
	}

	const FVector ToTarget2D(ToTarget.X, ToTarget.Y, 0.f);
	const float CenterDistance2D = ToTarget2D.Size();
	const float SurfaceDistance = FMath::Max(0.f, CenterDistance2D - AvatarRadius - TargetRadius);
	if (SurfaceDistance > FMath::Max(0.f, MaxExecutionDistance))
	{
		return false;
	}

	if (CenterDistance2D <= KINDA_SMALL_NUMBER)
	{
		return true;
	}

	const FVector Forward2D = Avatar->GetActorForwardVector().GetSafeNormal2D();
	if (Forward2D.IsNearlyZero())
	{
		return true;
	}

	return FVector::DotProduct(Forward2D, ToTarget2D / CenterDistance2D) >=
		FMath::Cos(FMath::DegreesToRadians(FMath::Clamp(MaxExecutionAngle, 0.f, 180.f)));
}

AActor* UEscapeExecutionAbility::ResolveExecutionTarget(const FGameplayEventData* TriggerEventData)
{
	AActor* PendingTarget = GetEscapeAbilitySystemComponent()
		? GetEscapeAbilitySystemComponent()->ConsumePendingExecutionTarget() : nullptr;
	return TriggerEventData && IsValid(TriggerEventData->Target.Get())
		? const_cast<AActor*>(TriggerEventData->Target.Get()) : PendingTarget;
}

void UEscapeExecutionAbility::LockParticipant(FEscapeExecutionParticipantState& State, ACharacter* Character)
{
	State.Character = Character;
	State.HealthChangedHandle = State.ASC->GetGameplayAttributeValueChangeDelegate(UEscapeAttributeSet::GetHealthAttribute())
		.AddUObject(this, &UEscapeExecutionAbility::HandleParticipantHealthChanged);
	State.bInputWasEnabled = Character->InputEnabled();
	State.bUseControllerYaw = Character->bUseControllerRotationYaw;
	State.bUseControllerPitch = Character->bUseControllerRotationPitch;
	State.bUseControllerRoll = Character->bUseControllerRotationRoll;
	Character->DisableInput(nullptr);
	Character->StopJumping();
	Character->ConsumeMovementInputVector();
	Character->bUseControllerRotationYaw = false;
	Character->bUseControllerRotationPitch = false;
	Character->bUseControllerRotationRoll = false;
	UCharacterMovementComponent* Movement = Character->GetCharacterMovement();
	State.MovementMode = Movement->MovementMode;
	State.CustomMovementMode = Movement->CustomMovementMode;
	Movement->StopMovementImmediately();
	Movement->DisableMovement();
	State.AnimInstance = Character->GetMesh()->GetAnimInstance();
	if (UAnimInstance* Anim = State.AnimInstance.Get())
	{
		State.RootMotionMode = Anim->RootMotionMode;
		Anim->SetRootMotionMode(ERootMotionMode::IgnoreRootMotion);
	}
	if (AAIController* AI = Cast<AAIController>(Character->GetController()))
	{
		AI->StopMovement();
		if (UBrainComponent* Brain = AI->GetBrainComponent(); Brain && Brain->IsRunning() && !Brain->IsPaused())
		{
			State.PausedBrain = Brain;
			Brain->PauseLogic(TEXT("Execution"));
		}
	}
	if (UCombatPostureRecoveryComponent* Recovery = Character->FindComponentByClass<UCombatPostureRecoveryComponent>();
		Recovery && !Recovery->IsRecoveryPaused())
	{
		State.PausedRecovery = Recovery;
		Recovery->SetRecoveryPaused(true);
	}
	Character->OnEndPlay.AddDynamic(this, &UEscapeExecutionAbility::HandleParticipantEndPlay);
}

void UEscapeExecutionAbility::ReleaseParticipant(FEscapeExecutionParticipantState& State)
{
	UEscapeAbilitySystemComponent* ASC = State.ASC.Get();
	if (ASC)
	{
		ASC->GetGameplayAttributeValueChangeDelegate(UEscapeAttributeSet::GetHealthAttribute()).Remove(State.HealthChangedHandle);
	}
	const bool bAlive = IsExecutionParticipantAlive(ASC);
	if (UAnimInstance* Anim = State.AnimInstance.Get())
	{
		Anim->SetRootMotionMode(static_cast<ERootMotionMode::Type>(State.RootMotionMode));
	}
	if (ACharacter* Character = State.Character.Get())
	{
		Character->OnEndPlay.RemoveDynamic(this, &UEscapeExecutionAbility::HandleParticipantEndPlay);
		Character->bUseControllerRotationYaw = State.bUseControllerYaw;
		Character->bUseControllerRotationPitch = State.bUseControllerPitch;
		Character->bUseControllerRotationRoll = State.bUseControllerRoll;
		if (bAlive)
		{
			if (State.bInputWasEnabled)
			{
				Character->EnableInput(nullptr);
			}
			UCharacterMovementComponent* Movement = Character->GetCharacterMovement();
			if (Movement->MovementMode == MOVE_None)
			{
				Movement->SetMovementMode(static_cast<EMovementMode>(State.MovementMode), State.CustomMovementMode);
			}
		}
	}
	if (UCombatPostureRecoveryComponent* Recovery = State.PausedRecovery.Get(); Recovery && bAlive)
	{
		Recovery->SetRecoveryPaused(false);
	}
	if (ASC)
	{
		ASC->ReleaseExecution(this);
	}
	if (UBrainComponent* Brain = State.PausedBrain.Get(); Brain && bAlive && Brain->IsPaused())
	{
		Brain->ResumeLogic(TEXT("Execution ended"));
	}
	State = FEscapeExecutionParticipantState{};
}

bool UEscapeExecutionAbility::TryComputeClearAlignmentForDirection(
	const ACharacter* Player,
	const ACharacter* Target,
	const FVector& CandidateFacing,
	const float EffectiveDistance,
	FVector& OutDestination) const
{
	if (!Player || !Target || CandidateFacing.IsNearlyZero() || !FMath::IsFinite(EffectiveDistance) || EffectiveDistance <= 0.f)
	{
		return false;
	}

	OutDestination = Target->GetActorLocation() + CandidateFacing * EffectiveDistance;
	OutDestination.Z = Player->GetActorLocation().Z;

	const UWorld* World = Player->GetWorld();
	const UCapsuleComponent* PlayerCapsule = Player->GetCapsuleComponent();
	if (!World || !PlayerCapsule)
	{
		return true;
	}

	// 在斜坡/高低差地形（如亚坛竞技场）上沿竖直方向贴地微调高度，避免斜坡误判阻挡。
	const float HalfHeight = PlayerCapsule->GetScaledCapsuleHalfHeight();
	const FVector TraceStart(OutDestination.X, OutDestination.Y, FMath::Max(Player->GetActorLocation().Z, Target->GetActorLocation().Z) + 120.f);
	const FVector TraceEnd(OutDestination.X, OutDestination.Y, FMath::Min(Player->GetActorLocation().Z, Target->GetActorLocation().Z) - 160.f);
	FCollisionQueryParams GroundParams(SCENE_QUERY_STAT(ExecutionAlignGround), false);
	GroundParams.AddIgnoredActor(Player);
	GroundParams.AddIgnoredActor(Target);
	FHitResult GroundHit;
	if (World->LineTraceSingleByChannel(GroundHit, TraceStart, TraceEnd, ECC_WorldStatic, GroundParams) && GroundHit.bBlockingHit)
	{
		const float GroundAlignedZ = GroundHit.ImpactPoint.Z + HalfHeight + 2.f;
		if (FMath::Abs(GroundAlignedZ - Player->GetActorLocation().Z) <= 140.f)
		{
			OutDestination.Z = GroundAlignedZ;
		}
	}

	// 1. 终点胶囊体静态环境重叠预检（忽略双方角色，避免大体型目标自身胶囊阻挡）。
	const FCollisionShape ProbeShape = FCollisionShape::MakeCapsule(
		FMath::Max(1.f, PlayerCapsule->GetScaledCapsuleRadius() * 0.9f),
		FMath::Max(1.f, HalfHeight * 0.9f));
	FCollisionQueryParams StaticParams(SCENE_QUERY_STAT(ExecutionAlignPrecheck), false);
	StaticParams.AddIgnoredActor(Player);
	StaticParams.AddIgnoredActor(Target);
	if (World->OverlapBlockingTestByChannel(OutDestination, FQuat::Identity, ECC_WorldStatic, ProbeShape, StaticParams))
	{
		return false;
	}

	// 2. 目标到终点之间做静态环境视线检测，防止穿墙对位到柱子/墙体另一侧。
	const FVector TargetCheckPoint(Target->GetActorLocation().X, Target->GetActorLocation().Y, OutDestination.Z);
	FHitResult WallHit;
	if (World->LineTraceSingleByChannel(WallHit, TargetCheckPoint, OutDestination, ECC_WorldStatic, StaticParams) && WallHit.bBlockingHit)
	{
		return false;
	}

	return true;
}

bool UEscapeExecutionAbility::ComputeAlignmentTransform(
	const ACharacter* Player,
	const ACharacter* Target,
	FVector& OutDestination,
	FVector& OutFacing) const
{
	if (!Player || !Target)
	{
		return false;
	}

	const float EffectiveDistance = ResolveEffectiveAlignmentDistance(Player, Target);
	if (!FMath::IsFinite(EffectiveDistance) || EffectiveDistance <= 0.f)
	{
		return false;
	}

	// 优先对位到目标当前正前方；若目标贴墙/贴柱面朝墙体，则回退到玩家当前接近方向并旋转目标朝向玩家。
	const FVector TargetForward = Target->GetActorForwardVector().GetSafeNormal2D();
	if (!TargetForward.IsNearlyZero() &&
		TryComputeClearAlignmentForDirection(Player, Target, TargetForward, EffectiveDistance, OutDestination))
	{
		OutFacing = TargetForward;
		return true;
	}

	const FVector ApproachDir = (Player->GetActorLocation() - Target->GetActorLocation()).GetSafeNormal2D();
	if (!ApproachDir.IsNearlyZero() &&
		!ApproachDir.Equals(TargetForward, 0.05f) &&
		TryComputeClearAlignmentForDirection(Player, Target, ApproachDir, EffectiveDistance, OutDestination))
	{
		OutFacing = ApproachDir;
		return true;
	}

	return false;
}

bool UEscapeExecutionAbility::CanAlignParticipants(const ACharacter* Player, const ACharacter* Target) const
{
	FVector Destination = FVector::ZeroVector;
	FVector Facing = FVector::ZeroVector;
	return ComputeAlignmentTransform(Player, Target, Destination, Facing);
}

bool UEscapeExecutionAbility::AlignParticipants(ACharacter* Player, ACharacter* Target)
{
	FVector Destination = FVector::ZeroVector;
	FVector Facing = FVector::ZeroVector;
	if (!ComputeAlignmentTransform(Player, Target, Destination, Facing))
	{
		return false;
	}

	const FVector OriginalLocation = Player->GetActorLocation();
	// 静态环境已在 ComputeAlignmentTransform 内完成胶囊重叠与穿墙预检，此处用无扫掠瞬移避免从侧/背面触发时撞上目标自身胶囊体。
	Player->SetActorLocation(Destination, false, nullptr, ETeleportType::TeleportPhysics);
	if (!IsActive() || IsEndingEscapeAbility() || !IsValid(Target))
	{
		return false;
	}
	if (!Player->GetActorLocation().Equals(Destination, 5.f))
	{
		Player->SetActorLocation(OriginalLocation, false, nullptr, ETeleportType::TeleportPhysics);
		return false;
	}
	Player->SetActorRotation((-Facing).Rotation());
	Target->SetActorRotation(Facing.Rotation());
	return true;
}

bool UEscapeExecutionAbility::ShouldDeferEscapeAbilityEnd(bool bWasCancelled)
{
	if (bResolvingHit)
	{
		bCancelAfterHit = true;
		return true;
	}
	return false;
}

void UEscapeExecutionAbility::OnEscapeAbilityEnd(const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo,
	bool bReplicateEndAbility, bool bWasCancelled)
{
	bPlaybackReady = bPendingHit = false;
	StopAbilityMontageTask(MontageTask);
	if (UAnimInstance* Anim = TargetState.AnimInstance.Get())
	{
		if (FAnimMontageInstance* Instance = Anim->GetMontageInstanceForID(TargetMontageInstanceId))
		{
			Instance->OnMontageEnded.Unbind();
			Instance->OnMontageBlendingOutStarted.Unbind();
			if (Anim->GetActiveInstanceForMontage(TargetMontage) == Instance)
			{
				Anim->Montage_Stop(0.1f, TargetMontage);
			}
		}
	}
}

void UEscapeExecutionAbility::OnEscapeAbilityPostEnd(const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo,
	bool bReplicateEndAbility, bool bWasCancelled)
{
	// 引擎结束玩家 Task 并停播后，再解除双方处决锁，随后立即退出仲裁受控态并兑现 DeathDeferred。
	UCombatActionArbiterComponent* TargetArbiter = TargetState.Arbiter.Get();
	const bool bTargetEnteredExecution = TargetState.bEnteredArbiterExecutionState;
	UCombatActionArbiterComponent* PlayerArbiter = PlayerState.Arbiter.Get();
	const bool bPlayerEnteredExecution = PlayerState.bEnteredArbiterExecutionState;
	ReleaseParticipant(TargetState);
	ReleaseParticipant(PlayerState);
	if (IsValid(TargetArbiter))
	{
		if (bTargetEnteredExecution)
		{
			// ExitPassiveReactionState 内部会对称清理 Execution 主态并立即调用 EvaluatePassiveTransitions(0.f) 兑现延迟死亡。
			TargetArbiter->ExitPassiveReactionState(EMasterCombatState::Execution);
		}
		else
		{
			TargetArbiter->EvaluatePendingPassiveTransitions();
		}
	}
	if (IsValid(PlayerArbiter))
	{
		if (bPlayerEnteredExecution)
		{
			PlayerArbiter->ExitPassiveReactionState(EMasterCombatState::Execution);
		}
		else
		{
			PlayerArbiter->EvaluatePendingPassiveTransitions();
		}
	}
	ExecutionTarget = nullptr;
	PlayerMontage = TargetMontage = nullptr;
	TargetMontageInstanceId = INDEX_NONE;
}

void UEscapeExecutionAbility::CancelExecution()
{
	if (CurrentActorInfo && !IsEndingEscapeAbility())
	{
		EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, true);
	}
}

void UEscapeExecutionAbility::TryFinishExecution()
{
	if (!bDamageCommitted)
	{
		CancelExecution();
	}
	else if (bPlayerCompleted && bTargetCompleted && CurrentActorInfo)
	{
		EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, false);
	}
}

void UEscapeExecutionAbility::HandleMontageCompleted()
{
	bPlayerCompleted = true;
	TryFinishExecution();
}

void UEscapeExecutionAbility::HandleMontageInterrupted()
{
	CancelExecution();
}

void UEscapeExecutionAbility::HandleTargetMontageEnded(UAnimMontage* Montage, bool bInterrupted)
{
	if (IsEndingEscapeAbility() || Montage != TargetMontage)
	{
		return;
	}
	if (bInterrupted)
	{
		CancelExecution();
		return;
	}
	bTargetCompleted = true;
	TryFinishExecution();
}

void UEscapeExecutionAbility::HandleTargetMontageBlendOut(UAnimMontage* Montage, bool bInterrupted)
{
	if (Montage == TargetMontage && bInterrupted)
	{
		CancelExecution();
	}
}

void UEscapeExecutionAbility::HandleParticipantEndPlay(AActor* Actor, EEndPlayReason::Type EndPlayReason)
{
	CancelExecution();
}

void UEscapeExecutionAbility::HandleParticipantHealthChanged(const FOnAttributeChangeData& Data)
{
	if (Data.NewValue <= 0.f && !bResolvingHit)
	{
		CancelExecution();
	}
}
