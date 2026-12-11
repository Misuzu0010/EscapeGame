#include "Combat/GAS/EscapeGameplayAbility.h"

#include "Abilities/Tasks/AbilityTask_PlayMontageAndWait.h"
#include "AbilitySystemGlobals.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Character/EscapeGameCharacter.h"
#include "Combat/Attack/EscapeAttackRuntimeComponent.h"
#include "Combat/FSM/ActionRequestComponent.h"
#include "Combat/FSM/CombatActionArbiterComponent.h"
#include "Combat/FSM/CombatWindowComponent.h"
#include "Combat/GAS/EscapeAbilitySystemComponent.h"
#include "Combat/Targeting/CombatTargetingComponent.h"
#include "Combat/WeaponDefinition.h"
#include "Components/MeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Core/EscapeGameplayTags.h"
#include "Engine/AssetManager.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Interfaces/EscapeCombatWeaponProvider.h"

UEscapeGameplayAbility::UEscapeGameplayAbility()
{
	// 每个 Avatar 保留独立 Ability 实例，允许安全保存连招段、窗口和 Montage Task 状态。
	InstancingPolicy = EGameplayAbilityInstancingPolicy::InstancedPerActor;

	// 在基类统一收敛所有主动战斗能力的硬控与死亡阻断标签，消除各子类漏配差异。
	ActivationBlockedTags.AddTag(EscapeGameplayTags::Action_State_Dead);
	ActivationBlockedTags.AddTag(EscapeGameplayTags::State_Debuff_Stun);
	ActivationBlockedTags.AddTag(EscapeGameplayTags::State_Debuff_Knockdown);
	ActivationBlockedTags.AddTag(EscapeGameplayTags::State_Debuff_HitBreak);
	ActivationBlockedTags.AddTag(EscapeGameplayTags::State_Debuff_Parried);
	ActivationBlockedTags.AddTag(EscapeGameplayTags::State_Status_Blocking);
}

void UEscapeGameplayAbility::InitializeEscapeAbilityTags(const FGameplayTag& InAbilityTag)
{
	AbilityTag = InAbilityTag;
	FGameplayTagContainer AssetTags;
	if (InAbilityTag.IsValid())
	{
		AssetTags.AddTag(InAbilityTag);
	}
	SetAssetTags(AssetTags);
}

void UEscapeGameplayAbility::OnGiveAbility(
	const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilitySpec& Spec)
{
	Super::OnGiveAbility(ActorInfo, Spec);

	ReleasePreloadedMontages();

	if (!UAssetManager::IsInitialized())
	{
		return;
	}

	TArray<FSoftObjectPath> PreloadPaths;
	GatherPreloadMontagePaths(PreloadPaths);
	if (PreloadPaths.IsEmpty())
	{
		return;
	}

	// 使用资产管理器共享 StreamableManager 异步预加载全部声明的软引用 Montage，减少首次激活卡顿。
	PreloadMontageHandle = UAssetManager::GetStreamableManager().RequestAsyncLoad(MoveTemp(PreloadPaths));
}

void UEscapeGameplayAbility::OnRemoveAbility(
	const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilitySpec& Spec)
{
	ReleasePreloadedMontages();
	Super::OnRemoveAbility(ActorInfo, Spec);
}

void UEscapeGameplayAbility::BeginDestroy()
{
	ReleasePreloadedMontages();
	Super::BeginDestroy();
}

void UEscapeGameplayAbility::AddPreloadMontagePath(
	TArray<FSoftObjectPath>& OutPaths,
	const TSoftObjectPtr<UAnimMontage>& SoftMontage)
{
	if (!SoftMontage.IsNull())
	{
		const FSoftObjectPath Path = SoftMontage.ToSoftObjectPath();
		if (Path.IsValid())
		{
			OutPaths.AddUnique(Path);
		}
	}
}

UAnimMontage* UEscapeGameplayAbility::ResolvePreloadedMontage(const TSoftObjectPtr<UAnimMontage>& SoftMontage)
{
	if (SoftMontage.IsNull())
	{
		return nullptr;
	}
	if (UAnimMontage* LoadedMontage = SoftMontage.Get())
	{
		return LoadedMontage;
	}
	return SoftMontage.LoadSynchronous();
}

void UEscapeGameplayAbility::ReleasePreloadedMontages()
{
	if (PreloadMontageHandle.IsValid())
	{
		PreloadMontageHandle->ReleaseHandle();
		PreloadMontageHandle.Reset();
	}
}

void UEscapeGameplayAbility::EndAbility(
	const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo,
	bool bReplicateEndAbility,
	bool bWasCancelled)
{
	if (!IsEndAbilityValid(Handle, ActorInfo))
	{
		return;
	}

	// ScopeLockCount > 0 时必须直接交由 UGameplayAbility 压入 WaitingToExecute 延迟队列，
	// 严禁在此之前置位 bEndingEscapeAbility 或执行子类收尾，彻底消除重入短路造成的永久激活死锁。
	if (ScopeLockCount > 0)
	{
		Super::EndAbility(Handle, ActorInfo, ActivationInfo, bReplicateEndAbility, bWasCancelled);
		return;
	}

	if (bEndingEscapeAbility)
	{
		return;
	}

	if (ShouldDeferEscapeAbilityEnd(bWasCancelled))
	{
		return;
	}

	TGuardValue<bool> EndingGuard(bEndingEscapeAbility, true);
	OnEscapeAbilityEnd(Handle, ActorInfo, ActivationInfo, bReplicateEndAbility, bWasCancelled);
	Super::EndAbility(Handle, ActorInfo, ActivationInfo, bReplicateEndAbility, bWasCancelled);
	OnEscapeAbilityPostEnd(Handle, ActorInfo, ActivationInfo, bReplicateEndAbility, bWasCancelled);
}

bool UEscapeGameplayAbility::DoesAbilitySatisfyTagRequirements(
	const UAbilitySystemComponent& AbilitySystemComponent,
	const FGameplayTagContainer* SourceTags,
	const FGameplayTagContainer* TargetTags,
	OUT FGameplayTagContainer* OptionalRelevantTags) const
{
	const AActor* AvatarActor = AbilitySystemComponent.GetAvatarActor();
	const UCombatActionArbiterComponent* Arbiter = AvatarActor
		? AvatarActor->FindComponentByClass<UCombatActionArbiterComponent>()
		: nullptr;
	if (!Arbiter || !Arbiter->IsEvaluatingTransitionPrecheck())
	{
		return Super::DoesAbilitySatisfyTagRequirements(
			AbilitySystemComponent, SourceTags, TargetTags, OptionalRelevantTags);
	}

	// 两阶段原子切招预检：仅临时忽略即将被仲裁器取消的同层主动能力标签，硬控/处决/死亡等绝不放行。
	if (const UEscapeAbilitySystemComponent* EscapeASC = Cast<UEscapeAbilitySystemComponent>(&AbilitySystemComponent);
		EscapeASC && EscapeASC->IsExecutionLocked())
	{
		return false;
	}

	FGameplayTagContainer IgnoredOwnedTags;
	FGameplayTagContainer IgnoredBlockedAbilityTags;
	Arbiter->GetPrecheckIgnoredTags(IgnoredOwnedTags, IgnoredBlockedAbilityTags);

	FGameplayTagContainer EffectiveOwnedTags = AbilitySystemComponent.GetOwnedGameplayTags();
	EffectiveOwnedTags.RemoveTags(IgnoredOwnedTags);

	FGameplayTagContainer EffectiveBlockedAbilityTags = AbilitySystemComponent.GetBlockedAbilityTags();
	EffectiveBlockedAbilityTags.RemoveTags(IgnoredBlockedAbilityTags);

	bool bBlocked = false;
	auto CheckBlocked = [&](const FGameplayTagContainer& ContainerA, const FGameplayTagContainer& ContainerB)
	{
		if (ContainerA.IsEmpty() || ContainerB.IsEmpty() || !ContainerA.HasAny(ContainerB))
		{
			return;
		}
		if (OptionalRelevantTags)
		{
			if (!bBlocked)
			{
				OptionalRelevantTags->AddTag(UAbilitySystemGlobals::Get().ActivateFailTagsBlockedTag);
			}
			OptionalRelevantTags->AppendMatchingTags(ContainerA, ContainerB);
		}
		bBlocked = true;
	};

	bool bMissing = false;
	auto CheckRequired = [&](const FGameplayTagContainer& TagsToCheck, const FGameplayTagContainer& RequiredTags)
	{
		if (RequiredTags.IsEmpty() || TagsToCheck.HasAll(RequiredTags))
		{
			return;
		}
		if (OptionalRelevantTags)
		{
			if (!bMissing)
			{
				OptionalRelevantTags->AddTag(UAbilitySystemGlobals::Get().ActivateFailTagsMissingTag);
			}
			FGameplayTagContainer MissingTags = RequiredTags;
			MissingTags.RemoveTags(TagsToCheck.GetGameplayTagParents());
			OptionalRelevantTags->AppendTags(MissingTags);
		}
		bMissing = true;
	};

	CheckBlocked(GetAssetTags(), EffectiveBlockedAbilityTags);
	CheckBlocked(EffectiveOwnedTags, ActivationBlockedTags);
	if (SourceTags)
	{
		CheckBlocked(*SourceTags, SourceBlockedTags);
	}
	if (TargetTags)
	{
		CheckBlocked(*TargetTags, TargetBlockedTags);
	}

	CheckRequired(EffectiveOwnedTags, ActivationRequiredTags);
	if (SourceTags)
	{
		CheckRequired(*SourceTags, SourceRequiredTags);
	}
	if (TargetTags)
	{
		CheckRequired(*TargetTags, TargetRequiredTags);
	}

	return !bBlocked && !bMissing;
}

bool UEscapeGameplayAbility::CanActivateAbility(
	const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayTagContainer* GameplayTags,
	const FGameplayTagContainer* TargetTags,
	FGameplayTagContainer* OptionalRelevantTags) const
{
	if (!Super::CanActivateAbility(Handle, ActorInfo, GameplayTags, TargetTags, OptionalRelevantTags))
	{
		return false;
	}

	const AActor* AvatarActor = ActorInfo ? ActorInfo->AvatarActor.Get() : nullptr;
	if (const UCombatActionArbiterComponent* Arbiter = AvatarActor
		? AvatarActor->FindComponentByClass<UCombatActionArbiterComponent>()
		: nullptr)
	{
		// 存在仲裁器时以仲裁器为唯一状态权威，不再落入旧 StateMachine 二次拦截。
		if (!Arbiter->IsHardControlledOrDead())
		{
			return true;
		}

		const EMasterCombatState MasterState = Arbiter->GetMasterState();
		const bool bIsDodgeOrRoll = GetAssetTags().HasTag(EscapeGameplayTags::Ability_Combat_Dodge) ||
			GetAssetTags().HasTag(EscapeGameplayTags::Ability_Combat_Roll);
		const UActionRequestComponent* ActionReq = AvatarActor->FindComponentByClass<UActionRequestComponent>();
		const UCombatWindowComponent* WindowComp = AvatarActor->FindComponentByClass<UCombatWindowComponent>();
		const bool bHitEscapeReady = MasterState == EMasterCombatState::HitReact && bIsDodgeOrRoll &&
			((ActionReq && (ActionReq->HasActiveRequest(ECombatActionRequest::Dodge) ||
							ActionReq->HasActiveRequest(ECombatActionRequest::Roll))) ||
			 (WindowComp && (WindowComp->IsWindowOpen(EscapeGameplayTags::Window_Combat_DodgeCancel) ||
							 WindowComp->IsWindowOpen(EscapeGameplayTags::Window_Combat_MoveCancel))) ||
			 Arbiter->GetComboContext().ConsecutiveHitCount >= Arbiter->ChainHitEscapeThreshold);
		return bHitEscapeReady;
	}

	if (const UAbilitySystemComponent* ASC = ActorInfo ? ActorInfo->AbilitySystemComponent.Get() : nullptr)
	{
		if (ASC->HasMatchingGameplayTag(EscapeGameplayTags::Action_State_Dead) ||
			ASC->HasMatchingGameplayTag(EscapeGameplayTags::State_Debuff_Stun) ||
			ASC->HasMatchingGameplayTag(EscapeGameplayTags::State_Debuff_Knockdown) ||
			ASC->HasMatchingGameplayTag(EscapeGameplayTags::State_Debuff_HitBreak) ||
			ASC->HasMatchingGameplayTag(EscapeGameplayTags::State_Debuff_Parried) ||
			ASC->HasMatchingGameplayTag(EscapeGameplayTags::State_Control_HitReact) ||
			ASC->HasMatchingGameplayTag(EscapeGameplayTags::State_Status_Blocking))
		{
			return false;
		}
	}
	return true;
}

UEscapeAbilitySystemComponent* UEscapeGameplayAbility::GetEscapeAbilitySystemComponent() const
{
	if (!CurrentActorInfo)
	{
		return nullptr;
	}

	return Cast<UEscapeAbilitySystemComponent>(CurrentActorInfo->AbilitySystemComponent.Get());
}

AActor* UEscapeGameplayAbility::GetEscapeAvatarActor() const
{
	return CurrentActorInfo ? CurrentActorInfo->AvatarActor.Get() : nullptr;
}

bool UEscapeGameplayAbility::HasEscapeGameplayTag(const FGameplayTag& TagToCheck) const
{
	if (!TagToCheck.IsValid())
	{
		return false;
	}

	const UEscapeAbilitySystemComponent* ASC = GetEscapeAbilitySystemComponent();
	return ASC && ASC->HasMatchingGameplayTag(TagToCheck);
}

UAbilityTask_PlayMontageAndWait* UEscapeGameplayAbility::CreateAbilityMontageTask(
	UAnimMontage* Montage,
	float PlayRate,
	FName StartSection,
	bool bStopWhenAbilityEnds,
	float AnimRootMotionTranslationScale,
	float StartTimeSeconds,
	bool bAllowInterruptAfterBlendOut)
{
	if (!Montage)
	{
		return nullptr;
	}

	return UAbilityTask_PlayMontageAndWait::CreatePlayMontageAndWaitProxy(
		this,
		NAME_None,
		Montage,
		FMath::Max(0.01f, PlayRate),
		StartSection,
		bStopWhenAbilityEnds,
		AnimRootMotionTranslationScale,
		StartTimeSeconds,
		bAllowInterruptAfterBlendOut);
}

void UEscapeGameplayAbility::StopAbilityMontageTask(
	TObjectPtr<UAbilityTask_PlayMontageAndWait>& TaskSlot,
	bool bCallTaskOwnerEnded)
{
	if (!TaskSlot)
	{
		return;
	}

	UAbilityTask_PlayMontageAndWait* Task = TaskSlot;
	TaskSlot = nullptr;
	Task->OnCompleted.Clear();
	Task->OnBlendOut.Clear();
	Task->OnInterrupted.Clear();
	Task->OnCancelled.Clear();
	if (bCallTaskOwnerEnded)
	{
		Task->TaskOwnerEnded();
	}
	else
	{
		Task->EndTask();
	}
}

UCombatActionArbiterComponent* UEscapeGameplayAbility::GetEscapeCombatArbiter() const
{
	AActor* AvatarActor = GetEscapeAvatarActor();
	return AvatarActor ? AvatarActor->FindComponentByClass<UCombatActionArbiterComponent>() : nullptr;
}

void UEscapeGameplayAbility::NotifyArbiterAbilityActivated(EMasterCombatState TargetState, int32 LightComboStep)
{
	if (UCombatActionArbiterComponent* Arbiter = GetEscapeCombatArbiter())
	{
		Arbiter->NotifyCombatAbilityActivated(this, TargetState, AbilityTag, LightComboStep);
	}
}

void UEscapeGameplayAbility::NotifyArbiterBlendOut()
{
	if (UCombatActionArbiterComponent* Arbiter = GetEscapeCombatArbiter())
	{
		Arbiter->NotifyActiveActionBlendOut(this);
	}
}

void UEscapeGameplayAbility::AlignAvatarFacingForAttack() const
{
	ACharacter* Character = Cast<ACharacter>(GetEscapeAvatarActor());
	const UCharacterMovementComponent* Movement = Character ? Character->GetCharacterMovement() : nullptr;
	if (!Character || !Movement || Movement->IsFalling())
	{
		return;
	}

	FVector DesiredDirection = FVector::ZeroVector;
	if (const UCombatTargetingComponent* Targeting = Character->FindComponentByClass<UCombatTargetingComponent>())
	{
		if (Targeting->IsLocked() && IsValid(Targeting->GetCurrentTarget()))
		{
			DesiredDirection = (Targeting->GetCurrentTarget()->GetActorLocation() - Character->GetActorLocation()).GetSafeNormal2D();
		}
	}

	if (DesiredDirection.IsNearlyZero())
	{
		if (const AEscapeGameCharacter* EscapeChar = Cast<AEscapeGameCharacter>(Character))
		{
			DesiredDirection = EscapeChar->GetLastCameraRelativeMoveDirection().GetSafeNormal2D();
		}
	}

	if (!DesiredDirection.IsNearlyZero())
	{
		Character->SetActorRotation(FRotator(0.f, DesiredDirection.Rotation().Yaw, 0.f));
	}
}

IEscapeCombatWeaponProvider* UEscapeGameplayAbility::GetEscapeWeaponProvider() const
{
	return Cast<IEscapeCombatWeaponProvider>(GetEscapeAvatarActor());
}

const IEscapeCombatWeaponProvider* UEscapeGameplayAbility::GetEscapeWeaponProvider(
	const FGameplayAbilityActorInfo* ActorInfo)
{
	return ActorInfo ? Cast<const IEscapeCombatWeaponProvider>(ActorInfo->AvatarActor.Get()) : nullptr;
}

bool UEscapeGameplayAbility::ValidateActiveMontageDetectionWindow(
	USkeletalMeshComponent* SourceMesh,
	UAnimSequenceBase* Animation,
	const UAnimMontage* ExpectedMontage,
	int32 MontageInstanceId) const
{
	const ACharacter* Character = Cast<ACharacter>(GetEscapeAvatarActor());
	const UEscapeAbilitySystemComponent* ASC = GetEscapeAbilitySystemComponent();
	if (!IsActive() || IsEndingEscapeAbility() || !Character || !ASC || !ExpectedMontage ||
		!IsValid(SourceMesh) || SourceMesh != Character->GetMesh() || !Animation ||
		Animation != ExpectedMontage || MontageInstanceId == INDEX_NONE ||
		ASC->GetAnimatingAbility() != this || ASC->GetCurrentMontage() != ExpectedMontage)
	{
		return false;
	}

	const UAnimInstance* AnimInstance = SourceMesh->GetAnimInstance();
	const FAnimMontageInstance* MontageInstance = AnimInstance
		? AnimInstance->GetActiveInstanceForMontage(ExpectedMontage)
		: nullptr;
	return MontageInstance && MontageInstance->GetInstanceID() == MontageInstanceId;
}

bool UEscapeGameplayAbility::BeginWeaponMeleeDetection(const FEscapeAttackHandle& AttackHandle) const
{
	const IEscapeCombatWeaponProvider* WeaponProvider = GetEscapeWeaponProvider();
	if (!WeaponProvider || !AttackHandle.IsValid())
	{
		return false;
	}

	UEscapeAttackRuntimeComponent* Runtime = WeaponProvider->GetCombatAttackRuntimeComponent();
	const UWeaponDefinition* WeaponDef = WeaponProvider->GetCombatWeaponDefinition();
	UMeshComponent* WeaponMesh = WeaponProvider->GetCombatWeaponMesh();
	if (!Runtime || !WeaponDef || !IsValid(WeaponMesh))
	{
		return false;
	}

	return Runtime->BeginMeleeWeaponDetection(
		AttackHandle,
		WeaponMesh,
		WeaponDef->TraceStartSocketName,
		WeaponDef->TraceEndSocketName,
		WeaponDef->TraceRadius,
		WeaponDef->TraceMaxSampleSpacing,
		WeaponDef->TraceSoftQueryBudget);
}

void UEscapeGameplayAbility::EndWeaponMeleeDetection(const FEscapeAttackHandle& AttackHandle) const
{
	const IEscapeCombatWeaponProvider* WeaponProvider = GetEscapeWeaponProvider();
	UEscapeAttackRuntimeComponent* Runtime = WeaponProvider ? WeaponProvider->GetCombatAttackRuntimeComponent() : nullptr;
	if (Runtime && AttackHandle.IsValid())
	{
		Runtime->EndDetection(AttackHandle);
	}
}

void UEscapeGameplayAbility::EndWeaponAttack(FEscapeAttackHandle& AttackHandle) const
{
	if (AttackHandle.IsValid())
	{
		const IEscapeCombatWeaponProvider* WeaponProvider = GetEscapeWeaponProvider();
		UEscapeAttackRuntimeComponent* Runtime = WeaponProvider ? WeaponProvider->GetCombatAttackRuntimeComponent() : nullptr;
		if (Runtime)
		{
			Runtime->EndAttack(AttackHandle);
		}
		AttackHandle = FEscapeAttackHandle();
	}
}
