#include "Combat/GAS/Abilities/EscapeAirAttackAbility.h"

#include "Abilities/Tasks/AbilityTask_PlayMontageAndWait.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Character/EscapeGameCharacter.h"
#include "Combat/Attack/EscapeAttackRuntimeComponent.h"
#include "Combat/FSM/CombatActionArbiterComponent.h"
#include "Combat/GAS/EscapeAbilitySystemComponent.h"
#include "Combat/GAS/EscapeAttributeSet.h"
#include "Combat/WeaponDefinition.h"
#include "Components/SkeletalMeshComponent.h"
#include "Core/EscapeGameplayTags.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/Controller.h"
#include "TimerManager.h"

UEscapeAirAttackAbility::UEscapeAirAttackAbility()
{
	FGameplayTagContainer Tags;
	Tags.AddTag(EscapeGameplayTags::Ability_Combat_AirAttack);
	SetAssetTags(Tags);
	AbilityTag = EscapeGameplayTags::Ability_Combat_AirAttack;
	ActivationOwnedTags.AddTag(EscapeGameplayTags::Action_State_Attacking);
	ActivationOwnedTags.AddTag(EscapeGameplayTags::Action_Combat_AirAttack);
	ActivationBlockedTags.AddTag(EscapeGameplayTags::Action_State_Attacking);
	ActivationBlockedTags.AddTag(EscapeGameplayTags::Action_State_Dodging);
	ActivationBlockedTags.AddTag(EscapeGameplayTags::Action_State_Rolling);
	ActivationBlockedTags.AddTag(EscapeGameplayTags::Action_State_Parrying);
	ActivationBlockedTags.AddTag(EscapeGameplayTags::Action_State_UsingItem);
	ActivationBlockedTags.AddTag(EscapeGameplayTags::Action_State_Dead);
	ActivationBlockedTags.AddTag(EscapeGameplayTags::State_Debuff_Stun);
	ActivationBlockedTags.AddTag(EscapeGameplayTags::State_Debuff_Knockdown);
	ActivationBlockedTags.AddTag(EscapeGameplayTags::State_Status_Executable);
	AirAttackMontage = TSoftObjectPtr<UAnimMontage>(FSoftObjectPath(
		TEXT("/Game/ThirdPerson/AnimationAsset/Montages/AirAttack/AM_Yuno_AirAttack_02.AM_Yuno_AirAttack_02")));
}

bool UEscapeAirAttackAbility::CanActivateAbility(const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo, const FGameplayTagContainer* SourceTags,
	const FGameplayTagContainer* TargetTags, FGameplayTagContainer* OptionalRelevantTags) const
{
	if (!Super::CanActivateAbility(Handle, ActorInfo, SourceTags, TargetTags, OptionalRelevantTags))
	{
		return false;
	}
	const AEscapeGameCharacter* Character = ActorInfo ? Cast<AEscapeGameCharacter>(ActorInfo->AvatarActor.Get()) : nullptr;
	const UEscapeAbilitySystemComponent* ASC = ActorInfo ? Cast<UEscapeAbilitySystemComponent>(ActorInfo->AbilitySystemComponent.Get()) : nullptr;
	const UEscapeAttributeSet* Attributes = ASC ? ASC->GetSet<UEscapeAttributeSet>() : nullptr;
	return Character && Character->GetCharacterMovement() && Character->GetCharacterMovement()->IsFalling() &&
		(!Character->GetController() || !Character->GetController()->IsMoveInputIgnored()) &&
		ASC && !ASC->IsExecutionLocked() && Attributes && FMath::IsFinite(StaminaCost) && StaminaCost >= 0.f &&
		Attributes->GetStamina() >= StaminaCost;
}

void UEscapeAirAttackAbility::ActivateAbility(const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo,
	const FGameplayEventData* TriggerEventData)
{
	bEnding = false;
	bLandingCommitted = false;
	AEscapeGameCharacter* Character = Cast<AEscapeGameCharacter>(GetEscapeAvatarActor());
	UEscapeAbilitySystemComponent* ASC = GetEscapeAbilitySystemComponent();
	ActiveMontage = AirAttackMontage.LoadSynchronous();
	if (!Character || !ASC || !GetWorld() || !Character->AttackRuntimeComp || !Character->GetEquippedWeaponDef() ||
		!Character->GetEquippedWeaponMesh() || !Character->GetCharacterMovement() ||
		!Character->GetCharacterMovement()->IsFalling() || !ActiveMontage ||
		ActiveMontage->GetSectionIndex(TEXT("Start")) == INDEX_NONE ||
		ActiveMontage->GetSectionIndex(TEXT("Loop")) == INDEX_NONE ||
		ActiveMontage->GetSectionIndex(TEXT("End")) == INDEX_NONE ||
		!FMath::IsFinite(DamageMultiplier) || DamageMultiplier < 0.f || !FMath::IsFinite(PostureDamage) || PostureDamage < 0.f ||
		!FMath::IsFinite(MaximumAirSeconds) || MaximumAirSeconds < 1.f)
	{
		UE_LOG(LogTemp, Warning, TEXT("跳劈未启动：角色、装备、三段 Montage 或动作参数不完整。"));
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}
	MontageTask = UAbilityTask_PlayMontageAndWait::CreatePlayMontageAndWaitProxy(
		this, NAME_None, ActiveMontage, 1.f, TEXT("Start"), true, 1.f, 0.f, true);
	const UEscapeAttributeSet* Attributes = ASC->GetSet<UEscapeAttributeSet>();
	if (!MontageTask || !Attributes || !FMath::IsFinite(StaminaCost) || StaminaCost < 0.f ||
		Attributes->GetStamina() < StaminaCost ||
		(StaminaCost > 0.f && !ASC->ApplyAttackEffectToTarget(ASC, 0.f, 0.f, StaminaCost)))
	{
		UE_LOG(LogTemp, Warning, TEXT("跳劈未启动：播放任务创建失败或耐力支付失败。"));
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}
	if (!IsActive() || bEnding || !MontageTask)
	{
		return;
	}
	// 相对当前角色朝向量化八向；无输入沿原朝向，三段身体动作共用一套资产。
	const FVector Input = Character->GetLastCameraRelativeMoveDirection();
	if (!Input.IsNearlyZero())
	{
		const FVector Local = Character->GetActorTransform().InverseTransformVectorNoScale(Input);
		const float Direction = FMath::RoundToFloat(FMath::RadiansToDegrees(FMath::Atan2(Local.Y, Local.X)) / 45.f) * 45.f;
		Character->SetActorRotation(FRotator(0.f, Character->GetActorRotation().Yaw + Direction, 0.f));
	}
	bSavedOrientToMovement = Character->GetCharacterMovement()->bOrientRotationToMovement;
	Character->GetCharacterMovement()->bOrientRotationToMovement = false;
	bHasRotationOverride = true;
	BoundStateMachine = Character->StateMachineComp;
	if (BoundStateMachine.IsValid())
	{
		BoundStateMachine->OnStateChanged.AddDynamic(this, &UEscapeAirAttackAbility::HandleStateChanged);
	}
	ASC->OnMeleeDetectionWindowBegin.AddDynamic(this, &UEscapeAirAttackAbility::HandleDetectionBegin);
	ASC->OnMeleeDetectionWindowEnd.AddDynamic(this, &UEscapeAirAttackAbility::HandleDetectionEnd);
	MontageTask->OnCompleted.AddDynamic(this, &UEscapeAirAttackAbility::HandleCompleted);
	MontageTask->OnBlendOut.AddDynamic(this, &UEscapeAirAttackAbility::HandleBlendOut);
	MontageTask->OnInterrupted.AddDynamic(this, &UEscapeAirAttackAbility::HandleInterrupted);
	MontageTask->OnCancelled.AddDynamic(this, &UEscapeAirAttackAbility::HandleInterrupted);
	MontageTask->ReadyForActivation();
	if (!IsActive() || bEnding)
	{
		return;
	}
	UAnimInstance* Anim = Character->GetMesh()->GetAnimInstance();
	const FAnimMontageInstance* Instance = Anim ? Anim->GetActiveInstanceForMontage(ActiveMontage) : nullptr;
	if (!Instance)
	{
		FinishAttack(true);
		return;
	}
	ActiveInstanceId = Instance->GetInstanceID();
	if (UCombatActionArbiterComponent* Arbiter = Character->FindComponentByClass<UCombatActionArbiterComponent>())
	{
		Arbiter->NotifyCombatAbilityActivated(
			this, EMasterCombatState::Attacking, EscapeGameplayTags::Ability_Combat_AirAttack);
	}
	AirDeadline = GetWorld()->GetTimeSeconds() + MaximumAirSeconds;
	GetWorld()->GetTimerManager().SetTimer(LandingTimer, this, &UEscapeAirAttackAbility::UpdateLanding, 1.f / 60.f, true);
}

void UEscapeAirAttackAbility::UpdateLanding()
{
	AEscapeGameCharacter* Character = Cast<AEscapeGameCharacter>(GetEscapeAvatarActor());
	UEscapeAbilitySystemComponent* ASC = GetEscapeAbilitySystemComponent();
	UAnimInstance* Anim = Character && Character->GetMesh() ? Character->GetMesh()->GetAnimInstance() : nullptr;
	const FAnimMontageInstance* Instance = Anim ? Anim->GetMontageInstanceForID(ActiveInstanceId) : nullptr;
	if (!IsActive() || bEnding || !Character || !ASC || !Instance || Instance->GetInstanceID() != ActiveInstanceId ||
		Instance->Montage != ActiveMontage ||
		ASC->GetAnimatingAbility() != this || ASC->GetCurrentMontage() != ActiveMontage || !GetWorld())
	{
		FinishAttack(true);
		return;
	}
	UCharacterMovementComponent* Movement = Character->GetCharacterMovement();
	if (!Movement || (!bLandingCommitted && GetWorld()->GetTimeSeconds() > AirDeadline))
	{
		UE_LOG(LogTemp, Warning, TEXT("跳劈结束：移动组件无效或等待落地超时。"));
		FinishAttack(true);
		return;
	}
	if (!bLandingCommitted && Movement->IsMovingOnGround())
	{
		bLandingCommitted = true;
		// 以真实着地切换，不用动画长度猜测落地时刻；重力及跳跃高度沿用移动组件。
		ASC->CurrentMontageJumpToSection(TEXT("End"));
	}
	else if (bLandingCommitted && !Movement->IsMovingOnGround())
	{
		// 落地段再次离开地面时停止攻击，不能在悬空状态提交落地伤害。
		FinishAttack(true);
	}
}

void UEscapeAirAttackAbility::HandleDetectionBegin(USkeletalMeshComponent* SourceMesh,
	UAnimSequenceBase* Animation, int32 MontageInstanceId)
{
	AEscapeGameCharacter* Character = Cast<AEscapeGameCharacter>(GetEscapeAvatarActor());
	UEscapeAbilitySystemComponent* ASC = GetEscapeAbilitySystemComponent();
	if (!IsActive() || bEnding || !bLandingCommitted || !Character || !ASC || !Character->AttackRuntimeComp ||
		SourceMesh != Character->GetMesh() || Animation != ActiveMontage || MontageInstanceId != ActiveInstanceId ||
		ASC->GetAnimatingAbility() != this || ASC->GetCurrentMontage() != ActiveMontage ||
		!Character->GetCharacterMovement()->IsMovingOnGround())
	{
		return;
	}
	UAnimInstance* Anim = SourceMesh->GetAnimInstance();
	const FAnimMontageInstance* Instance = Anim ? Anim->GetActiveInstanceForMontage(ActiveMontage) : nullptr;
	if (!Instance || Instance->GetInstanceID() != ActiveInstanceId || Anim->Montage_GetCurrentSection(ActiveMontage) != TEXT("End"))
	{
		return;
	}
	const UWeaponDefinition* Weapon = Character->GetEquippedWeaponDef();
	UMeshComponent* Mesh = Character->GetEquippedWeaponMesh();
	if (!Weapon || !IsValid(Mesh))
	{
		UE_LOG(LogTemp, Warning, TEXT("跳劈检测未启动：落地时已无有效装备。"));
		return;
	}
	if (!AttackHandle.IsValid())
	{
		FEscapeAttackContext Context;
		Context.Attacker = Character;
		Context.DamageCauser = Mesh->GetOwner();
		Context.SourceASC = ASC;
		Context.ActionTag = EscapeGameplayTags::Action_Combat_AirAttack;
		Context.IncomingAttackTag = EscapeGameplayTags::Ability_Combat_AirAttack;
		Context.DamageTypeTag = Weapon->DamageTypeTag;
		Context.DamageMultiplier = DamageMultiplier;
		Context.PostureDamage = PostureDamage;
		AttackHandle = Character->AttackRuntimeComp->CreateAttack(Context, 0);
	}
	if (AttackHandle.IsValid())
	{
		Character->AttackRuntimeComp->BeginMeleeWeaponDetection(AttackHandle, Mesh,
			Weapon->TraceStartSocketName, Weapon->TraceEndSocketName, Weapon->TraceRadius,
			Weapon->TraceMaxSampleSpacing, Weapon->TraceSoftQueryBudget);
	}
}

void UEscapeAirAttackAbility::HandleDetectionEnd(USkeletalMeshComponent* SourceMesh,
	UAnimSequenceBase* Animation, int32 MontageInstanceId)
{
	AEscapeGameCharacter* Character = Cast<AEscapeGameCharacter>(GetEscapeAvatarActor());
	if (Character && Character->AttackRuntimeComp && SourceMesh == Character->GetMesh() &&
		Animation == ActiveMontage && MontageInstanceId == ActiveInstanceId && AttackHandle.IsValid())
	{
		Character->AttackRuntimeComp->EndDetection(AttackHandle);
	}
}

void UEscapeAirAttackAbility::HandleStateChanged(ECharacterState NewState, ECharacterState)
{
	if (NewState == ECharacterState::HitReact || NewState == ECharacterState::Stunned ||
		NewState == ECharacterState::KnockDown || NewState == ECharacterState::Dead)
	{
		FinishAttack(true);
	}
}

void UEscapeAirAttackAbility::FinishAttack(bool bCancelled)
{
	if (IsActive() && !bEnding && CurrentActorInfo)
	{
		EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, bCancelled);
	}
}

void UEscapeAirAttackAbility::HandleCompleted() { FinishAttack(!bLandingCommitted); }
void UEscapeAirAttackAbility::HandleInterrupted() { FinishAttack(true); }

void UEscapeAirAttackAbility::HandleBlendOut()
{
	// 正常淡出时 Montage 已不再 Active；由 Task 等待完成，不能将淡出误判为外部取消。
	if (bLandingCommitted && GetWorld())
	{
		GetWorld()->GetTimerManager().ClearTimer(LandingTimer);
	}
	if (AActor* AvatarActor = GetEscapeAvatarActor())
	{
		if (UCombatActionArbiterComponent* Arbiter = AvatarActor->FindComponentByClass<UCombatActionArbiterComponent>())
		{
			Arbiter->NotifyActiveActionBlendOut(this);
		}
	}
}

void UEscapeAirAttackAbility::EndAbility(const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo,
	bool bReplicateEndAbility, bool bWasCancelled)
{
	if (ScopeLockCount > 0)
	{
		Super::EndAbility(Handle, ActorInfo, ActivationInfo, bReplicateEndAbility, bWasCancelled);
		return;
	}
	if (bEnding) { return; }
	bEnding = true;
	if (GetWorld()) { GetWorld()->GetTimerManager().ClearTimer(LandingTimer); }
	if (BoundStateMachine.IsValid())
	{
		BoundStateMachine->OnStateChanged.RemoveDynamic(this, &UEscapeAirAttackAbility::HandleStateChanged);
	}
	BoundStateMachine.Reset();
	if (UEscapeAbilitySystemComponent* ASC = GetEscapeAbilitySystemComponent())
	{
		ASC->OnMeleeDetectionWindowBegin.RemoveDynamic(this, &UEscapeAirAttackAbility::HandleDetectionBegin);
		ASC->OnMeleeDetectionWindowEnd.RemoveDynamic(this, &UEscapeAirAttackAbility::HandleDetectionEnd);
	}
	if (AEscapeGameCharacter* Character = Cast<AEscapeGameCharacter>(GetEscapeAvatarActor()))
	{
		if (Character->AttackRuntimeComp && AttackHandle.IsValid()) { Character->AttackRuntimeComp->EndAttack(AttackHandle); }
		if (bHasRotationOverride && Character->GetCharacterMovement())
		{
			Character->GetCharacterMovement()->bOrientRotationToMovement = bSavedOrientToMovement;
		}
	}
	bHasRotationOverride = false;
	AttackHandle = FEscapeAttackHandle();
	if (MontageTask)
	{
		MontageTask->OnCompleted.RemoveDynamic(this, &UEscapeAirAttackAbility::HandleCompleted);
		MontageTask->OnBlendOut.RemoveDynamic(this, &UEscapeAirAttackAbility::HandleBlendOut);
		MontageTask->OnInterrupted.RemoveDynamic(this, &UEscapeAirAttackAbility::HandleInterrupted);
		MontageTask->OnCancelled.RemoveDynamic(this, &UEscapeAirAttackAbility::HandleInterrupted);
		MontageTask->TaskOwnerEnded();
		MontageTask = nullptr;
	}
	ActiveMontage = nullptr;
	ActiveInstanceId = INDEX_NONE;
	Super::EndAbility(Handle, ActorInfo, ActivationInfo, bReplicateEndAbility, bWasCancelled);
}
