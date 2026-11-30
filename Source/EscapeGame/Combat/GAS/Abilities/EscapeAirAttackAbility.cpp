#include "Combat/GAS/Abilities/EscapeAirAttackAbility.h"

#include "Abilities/Tasks/AbilityTask_PlayMontageAndWait.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Character/EscapeGameCharacter.h"
#include "Combat/Attack/EscapeAttackRuntimeComponent.h"
#include "Combat/GAS/EscapeAbilitySystemComponent.h"
#include "Combat/GAS/EscapeAttributeSet.h"
#include "Combat/WeaponDefinition.h"
#include "Components/MeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Core/EscapeGameplayTags.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/Controller.h"
#include "Interfaces/EscapeCombatWeaponProvider.h"
#include "TimerManager.h"

UEscapeAirAttackAbility::UEscapeAirAttackAbility()
{
	InitializeEscapeAbilityTags(EscapeGameplayTags::Ability_Combat_AirAttack);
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

void UEscapeAirAttackAbility::GatherPreloadMontagePaths(TArray<FSoftObjectPath>& OutPaths) const
{
	AddPreloadMontagePath(OutPaths, AirAttackMontage);
}

bool UEscapeAirAttackAbility::CanActivateAbility(const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo, const FGameplayTagContainer* SourceTags,
	const FGameplayTagContainer* TargetTags, FGameplayTagContainer* OptionalRelevantTags) const
{
	if (!Super::CanActivateAbility(Handle, ActorInfo, SourceTags, TargetTags, OptionalRelevantTags))
	{
		return false;
	}
	const ACharacter* Character = ActorInfo ? Cast<ACharacter>(ActorInfo->AvatarActor.Get()) : nullptr;
	const IEscapeCombatWeaponProvider* WeaponProvider = GetEscapeWeaponProvider(ActorInfo);
	const UEscapeAbilitySystemComponent* ASC = ActorInfo
		? Cast<UEscapeAbilitySystemComponent>(ActorInfo->AbilitySystemComponent.Get())
		: nullptr;
	const UEscapeAttributeSet* Attributes = ASC ? ASC->GetSet<UEscapeAttributeSet>() : nullptr;
	return Character && WeaponProvider && Character->GetCharacterMovement() && Character->GetCharacterMovement()->IsFalling() &&
		(!Character->GetController() || !Character->GetController()->IsMoveInputIgnored()) &&
		ASC && !ASC->IsExecutionLocked() && Attributes && FMath::IsFinite(StaminaCost) && StaminaCost >= 0.f &&
		Attributes->GetStamina() >= StaminaCost;
}

void UEscapeAirAttackAbility::ActivateAbility(const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo,
	const FGameplayEventData* TriggerEventData)
{
	bLandingCommitted = false;
	ACharacter* Character = Cast<ACharacter>(GetEscapeAvatarActor());
	const IEscapeCombatWeaponProvider* WeaponProvider = GetEscapeWeaponProvider();
	UEscapeAbilitySystemComponent* ASC = GetEscapeAbilitySystemComponent();
	ActiveMontage = ResolvePreloadedMontage(AirAttackMontage);
	if (!Character || !WeaponProvider || !ASC || !GetWorld() ||
		!WeaponProvider->GetCombatAttackRuntimeComponent() || !WeaponProvider->GetCombatWeaponDefinition() ||
		!WeaponProvider->GetCombatWeaponMesh() || !Character->GetCharacterMovement() ||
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
	MontageTask = CreateAbilityMontageTask(ActiveMontage, 1.f, TEXT("Start"), true, 1.f, 0.f, true);
	const UEscapeAttributeSet* Attributes = ASC->GetSet<UEscapeAttributeSet>();
	if (!MontageTask || !Attributes || !FMath::IsFinite(StaminaCost) || StaminaCost < 0.f ||
		Attributes->GetStamina() < StaminaCost ||
		(StaminaCost > 0.f && !ASC->ConsumeStamina(StaminaCost)))
	{
		UE_LOG(LogTemp, Warning, TEXT("跳劈未启动：播放任务创建失败或耐力支付失败。"));
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}
	if (!IsActive() || IsEndingEscapeAbility() || !MontageTask)
	{
		return;
	}
	// 相对当前角色朝向量化八向；无输入沿原朝向，三段身体动作共用一套资产。
	const AEscapeGameCharacter* PlayerCharacter = Cast<AEscapeGameCharacter>(Character);
	const FVector Input = PlayerCharacter
		? PlayerCharacter->GetLastCameraRelativeMoveDirection()
		: Character->GetLastMovementInputVector();
	if (!Input.IsNearlyZero())
	{
		const FVector Local = Character->GetActorTransform().InverseTransformVectorNoScale(Input);
		const float Direction = FMath::RoundToFloat(FMath::RadiansToDegrees(FMath::Atan2(Local.Y, Local.X)) / 45.f) * 45.f;
		Character->SetActorRotation(FRotator(0.f, Character->GetActorRotation().Yaw + Direction, 0.f));
	}
	bSavedOrientToMovement = Character->GetCharacterMovement()->bOrientRotationToMovement;
	Character->GetCharacterMovement()->bOrientRotationToMovement = false;
	bHasRotationOverride = true;
	BoundStateMachine = Character->FindComponentByClass<UStateMachineComponent>();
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
	if (!IsActive() || IsEndingEscapeAbility())
	{
		return;
	}
	UAnimInstance* Anim = Character->GetMesh() ? Character->GetMesh()->GetAnimInstance() : nullptr;
	const FAnimMontageInstance* Instance = Anim ? Anim->GetActiveInstanceForMontage(ActiveMontage) : nullptr;
	if (!Instance)
	{
		FinishAttack(true);
		return;
	}
	ActiveInstanceId = Instance->GetInstanceID();
	NotifyArbiterAbilityActivated(EMasterCombatState::Attacking);
	AirDeadline = GetWorld()->GetTimeSeconds() + MaximumAirSeconds;
	GetWorld()->GetTimerManager().SetTimer(LandingTimer, this, &UEscapeAirAttackAbility::UpdateLanding, 1.f / 60.f, true);
}

void UEscapeAirAttackAbility::UpdateLanding()
{
	ACharacter* Character = Cast<ACharacter>(GetEscapeAvatarActor());
	UEscapeAbilitySystemComponent* ASC = GetEscapeAbilitySystemComponent();
	UAnimInstance* Anim = Character && Character->GetMesh() ? Character->GetMesh()->GetAnimInstance() : nullptr;
	const FAnimMontageInstance* Instance = Anim ? Anim->GetMontageInstanceForID(ActiveInstanceId) : nullptr;
	if (!IsActive() || IsEndingEscapeAbility() || !Character || !ASC || !Instance || Instance->GetInstanceID() != ActiveInstanceId ||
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
	ACharacter* Character = Cast<ACharacter>(GetEscapeAvatarActor());
	UEscapeAbilitySystemComponent* ASC = GetEscapeAbilitySystemComponent();
	const IEscapeCombatWeaponProvider* WeaponProvider = GetEscapeWeaponProvider();
	UEscapeAttackRuntimeComponent* Runtime = WeaponProvider ? WeaponProvider->GetCombatAttackRuntimeComponent() : nullptr;
	if (!bLandingCommitted || !Character || !ASC || !Runtime ||
		MontageInstanceId != ActiveInstanceId ||
		!ValidateActiveMontageDetectionWindow(SourceMesh, Animation, ActiveMontage.Get(), MontageInstanceId) ||
		!Character->GetCharacterMovement() || !Character->GetCharacterMovement()->IsMovingOnGround())
	{
		return;
	}
	UAnimInstance* Anim = SourceMesh->GetAnimInstance();
	if (!Anim || Anim->Montage_GetCurrentSection(ActiveMontage) != TEXT("End"))
	{
		return;
	}
	const UWeaponDefinition* Weapon = WeaponProvider->GetCombatWeaponDefinition();
	UMeshComponent* Mesh = WeaponProvider->GetCombatWeaponMesh();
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
		AttackHandle = Runtime->CreateAttack(Context, 0);
	}
	if (AttackHandle.IsValid())
	{
		BeginWeaponMeleeDetection(AttackHandle);
	}
}

void UEscapeAirAttackAbility::HandleDetectionEnd(USkeletalMeshComponent* SourceMesh,
	UAnimSequenceBase* Animation, int32 MontageInstanceId)
{
	const ACharacter* Character = Cast<ACharacter>(GetEscapeAvatarActor());
	if (Character && SourceMesh == Character->GetMesh() &&
		Animation == ActiveMontage && MontageInstanceId == ActiveInstanceId && AttackHandle.IsValid())
	{
		EndWeaponMeleeDetection(AttackHandle);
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
	if (IsActive() && !IsEndingEscapeAbility() && CurrentActorInfo)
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
	NotifyArbiterBlendOut();
}

void UEscapeAirAttackAbility::OnEscapeAbilityEnd(const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo,
	bool bReplicateEndAbility, bool bWasCancelled)
{
	if (GetWorld())
	{
		GetWorld()->GetTimerManager().ClearTimer(LandingTimer);
	}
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
	EndWeaponAttack(AttackHandle);
	if (ACharacter* Character = Cast<ACharacter>(GetEscapeAvatarActor()))
	{
		if (bHasRotationOverride && Character->GetCharacterMovement())
		{
			Character->GetCharacterMovement()->bOrientRotationToMovement = bSavedOrientToMovement;
		}
	}
	bHasRotationOverride = false;
	StopAbilityMontageTask(MontageTask);
	ActiveMontage = nullptr;
	ActiveInstanceId = INDEX_NONE;
}
