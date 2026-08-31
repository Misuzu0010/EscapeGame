#include "Combat/GAS/Abilities/EscapePowerAttackAbility.h"

#include "Abilities/Tasks/AbilityTask_PlayMontageAndWait.h"
#include "Combat/GAS/EscapeAbilitySystemComponent.h"
#include "Combat/GAS/EscapeAttributeSet.h"
#include "Combat/GAS/EscapeCombatTraceLibrary.h"
#include "Character/EscapeGameCharacter.h"
#include "Combat/Targeting/CombatTargetingComponent.h"
#include "Interfaces/EscapeCombatDamageable.h"
#include "AbilitySystemInterface.h"
#include "Components/SkeletalMeshComponent.h"
#include "Core/EscapeGameplayTags.h"

UEscapePowerAttackAbility::UEscapePowerAttackAbility()
{
	AbilityTags.AddTag(EscapeGameplayTags::Ability_Combat_PowerAttack);
	ActivationOwnedTags.AddTag(EscapeGameplayTags::Action_State_Attacking);
	ActivationBlockedTags.AddTag(EscapeGameplayTags::Action_State_Dead);
	ActivationBlockedTags.AddTag(EscapeGameplayTags::State_Debuff_Stun);
	ActivationBlockedTags.AddTag(EscapeGameplayTags::State_Status_Executable);
}

bool UEscapePowerAttackAbility::CanActivateAbility(
	const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayTagContainer* SourceTags,
	const FGameplayTagContainer* TargetTags,
	OUT FGameplayTagContainer* OptionalRelevantTags) const
{
	if (!Super::CanActivateAbility(Handle, ActorInfo, SourceTags, TargetTags, OptionalRelevantTags))
	{
		return false;
	}

	const UEscapeAbilitySystemComponent* ASC = GetEscapeAbilitySystemComponent();
	if (!ASC || !ASC->HasMatchingGameplayTag(EscapeGameplayTags::Combat_PowerAttackReady))
	{
		return false;
	}

	const AEscapeGameCharacter* Character = Cast<AEscapeGameCharacter>(GetEscapeAvatarActor());
	const UCombatTargetingComponent* Targeting = Character ? Character->GetCombatTargetingComponent() : nullptr;
	AActor* TargetActor = Targeting ? Targeting->GetCurrentTarget() : nullptr;
	if (!Targeting || !IsValid(TargetActor) || !TargetActor->Implements<UEscapeCombatDamageable>())
	{
		return false;
	}

	const FVector ToTarget = TargetActor->GetActorLocation() - Character->GetActorLocation();
	if (ToTarget.SizeSquared() > FMath::Square(TraceDistance))
	{
		return false;
	}
	const float CosineLimit = FMath::Cos(FMath::DegreesToRadians(70.f));
	return FVector::DotProduct(Character->GetActorForwardVector(), ToTarget.GetSafeNormal()) >= CosineLimit;
}

void UEscapePowerAttackAbility::ActivateAbility(
	const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo,
	const FGameplayEventData* TriggerEventData)
{
	UEscapeAbilitySystemComponent* ASC = GetEscapeAbilitySystemComponent();
	if (!ActorInfo || !ASC || PowerAttackMontage.IsNull())
	{
		UE_LOG(LogTemp, Warning, TEXT("PowerAttack 激活失败：ActorInfo、ASC 或 Montage 无效。"));
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}

	if (!ASC->HasMatchingGameplayTag(EscapeGameplayTags::Combat_PowerAttackReady))
	{
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}

	UAnimMontage* Montage = PowerAttackMontage.LoadSynchronous();
	if (!Montage)
	{
		UE_LOG(LogTemp, Warning, TEXT("PowerAttack 激活失败：Montage 加载失败。"));
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}

	ASC->ClearPowerAttackReady();
	ASC->OnCombatWindowBegin.AddDynamic(this, &UEscapePowerAttackAbility::HandleCombatWindowBegin);
	ASC->OnCombatWindowEnd.AddDynamic(this, &UEscapePowerAttackAbility::HandleCombatWindowEnd);
	ASC->OnCombatTraceRequested.AddDynamic(this, &UEscapePowerAttackAbility::HandleCombatTraceRequested);

	MontageTask = UAbilityTask_PlayMontageAndWait::CreatePlayMontageAndWaitProxy(
		this, NAME_None, Montage, 1.f);
	if (!MontageTask)
	{
		UnbindCombatDelegates();
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}

	MontageTask->OnCompleted.AddDynamic(this, &UEscapePowerAttackAbility::HandleMontageCompleted);
	MontageTask->OnBlendOut.AddDynamic(this, &UEscapePowerAttackAbility::HandleMontageBlendOut);
	MontageTask->OnInterrupted.AddDynamic(this, &UEscapePowerAttackAbility::HandleMontageInterrupted);
	MontageTask->OnCancelled.AddDynamic(this, &UEscapePowerAttackAbility::HandleMontageCancelled);
	MontageTask->ReadyForActivation();
}

void UEscapePowerAttackAbility::EndAbility(
	const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo,
	bool bReplicateEndAbility,
	bool bWasCancelled)
{
	UnbindCombatDelegates();
	if (MontageTask)
	{
		MontageTask->EndTask();
		MontageTask = nullptr;
	}
	bAttackTraceWindowActive = false;
	Super::EndAbility(Handle, ActorInfo, ActivationInfo, bReplicateEndAbility, bWasCancelled);
}

void UEscapePowerAttackAbility::UnbindCombatDelegates()
{
	if (UEscapeAbilitySystemComponent* ASC = GetEscapeAbilitySystemComponent())
	{
		ASC->OnCombatWindowBegin.RemoveDynamic(this, &UEscapePowerAttackAbility::HandleCombatWindowBegin);
		ASC->OnCombatWindowEnd.RemoveDynamic(this, &UEscapePowerAttackAbility::HandleCombatWindowEnd);
		ASC->OnCombatTraceRequested.RemoveDynamic(this, &UEscapePowerAttackAbility::HandleCombatTraceRequested);
	}
}

void UEscapePowerAttackAbility::HandleMontageCompleted()
{
	if (CurrentActorInfo)
	{
		EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, false);
	}
}

void UEscapePowerAttackAbility::HandleMontageBlendOut()
{
}

void UEscapePowerAttackAbility::HandleMontageInterrupted()
{
	if (CurrentActorInfo)
	{
		EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, true);
	}
}

void UEscapePowerAttackAbility::HandleMontageCancelled()
{
	if (CurrentActorInfo)
	{
		EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, true);
	}
}

void UEscapePowerAttackAbility::HandleCombatWindowBegin(FGameplayTag WindowTag)
{
	bAttackTraceWindowActive = WindowTag == EscapeGameplayTags::Window_Combat_AttackTrace;
}

void UEscapePowerAttackAbility::HandleCombatWindowEnd(FGameplayTag WindowTag)
{
	if (WindowTag == EscapeGameplayTags::Window_Combat_AttackTrace)
	{
		bAttackTraceWindowActive = false;
	}
}

void UEscapePowerAttackAbility::HandleCombatTraceRequested(FName DamageSourceBone)
{
	if (!bAttackTraceWindowActive)
	{
		return;
	}

	AEscapeGameCharacter* Character = Cast<AEscapeGameCharacter>(GetEscapeAvatarActor());
	UEscapeAbilitySystemComponent* OwnerASC = GetEscapeAbilitySystemComponent();
	if (!Character || !OwnerASC)
	{
		return;
	}

	AActor* TargetActor = Character->GetCombatTargetingComponent()
		? Character->GetCombatTargetingComponent()->GetCurrentTarget()
		: nullptr;
	if (!IsValid(TargetActor) || !TargetActor->Implements<UEscapeCombatDamageable>())
	{
		return;
	}

	IAbilitySystemInterface* TargetInterface = Cast<IAbilitySystemInterface>(TargetActor);
	UEscapeAbilitySystemComponent* TargetASC = TargetInterface
		? Cast<UEscapeAbilitySystemComponent>(TargetInterface->GetAbilitySystemComponent())
		: nullptr;
	if (!TargetASC || TargetASC->TryHandleIncomingAttack(Character))
	{
		return;
	}

	USkeletalMeshComponent* Mesh = Character->GetMesh();
	const FVector Start = Mesh && Mesh->DoesSocketExist(DamageSourceBone)
		? Mesh->GetSocketLocation(DamageSourceBone)
		: Character->GetActorLocation();
	const FVector End = Start + Character->GetActorForwardVector() * FMath::Max(0.f, TraceDistance);
	TArray<FHitResult> Hits;
	if (!UEscapeCombatTraceLibrary::SweepCombatTargets(GetWorld(), Character, Start, End, TraceRadius, Hits))
	{
		return;
	}

	for (const FHitResult& Hit : Hits)
	{
		if (Hit.GetActor() != TargetActor)
		{
			continue;
		}

		const UEscapeAttributeSet* Before = TargetASC->GetSet<UEscapeAttributeSet>();
		const float OldHealth = Before ? Before->GetHealth() : 0.f;
		if (!OwnerASC->ApplyCombatEffectToTarget(TargetASC, Damage, PostureDamage, 0.f))
		{
			return;
		}
		const UEscapeAttributeSet* After = TargetASC->GetSet<UEscapeAttributeSet>();
		if (!After)
		{
			return;
		}

		FEscapeCombatHitResolvedData HitData;
		HitData.TargetActor = TargetActor;
		HitData.ActionTag = AbilityTag;
		HitData.DamageResult.ActualDamage = FMath::Max(0.f, OldHealth - After->GetHealth());
		HitData.DamageResult.bApplied = HitData.DamageResult.ActualDamage > 0.f;
		HitData.DamageResult.bKilled = After->GetHealth() <= 0.f && OldHealth > 0.f;
		if (HitData.DamageResult.bApplied)
		{
			OwnerASC->NotifyCombatHitResolved(HitData);
		}
		return;
	}
}
