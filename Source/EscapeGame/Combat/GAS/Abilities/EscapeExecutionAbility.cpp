#include "Combat/GAS/Abilities/EscapeExecutionAbility.h"

#include "Abilities/Tasks/AbilityTask_PlayMontageAndWait.h"
#include "AbilitySystemInterface.h"
#include "Combat/GAS/EscapeAbilitySystemComponent.h"
#include "Core/EscapeGameplayTags.h"
#include "GameFramework/Actor.h"

UEscapeExecutionAbility::UEscapeExecutionAbility()
{
	AbilityTags.AddTag(EscapeGameplayTags::Ability_Combat_Execution);
	ActivationOwnedTags.AddTag(EscapeGameplayTags::Action_State_Attacking);
	ActivationBlockedTags.AddTag(EscapeGameplayTags::Action_State_Dead);
	ActivationBlockedTags.AddTag(EscapeGameplayTags::State_Debuff_Stun);
	ActivationBlockedTags.AddTag(EscapeGameplayTags::State_Status_Invincible);
}

void UEscapeExecutionAbility::ActivateAbility(
	const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo,
	const FGameplayEventData* TriggerEventData)
{
	UEscapeAbilitySystemComponent* SelfASC = GetEscapeAbilitySystemComponent();
	ExecutionTarget = ResolveExecutionTarget(TriggerEventData);
	if (!ActorInfo || !SelfASC || !ExecutionTarget || ExecutionMontage.IsNull() ||
		!IsExecutionTargetValid(ExecutionTarget))
	{
		UE_LOG(LogTemp, Warning, TEXT("Execution 激活失败：自身/目标/ Montage 或空间条件无效。Target=%s。"),
			*GetNameSafe(ExecutionTarget));
		ExecutionTarget = nullptr;
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}

	UAnimMontage* Montage = ExecutionMontage.LoadSynchronous();
	if (!Montage)
	{
		UE_LOG(LogTemp, Warning, TEXT("Execution 激活失败：Montage 加载失败。"));
		ExecutionTarget = nullptr;
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}

	MontageTask = UAbilityTask_PlayMontageAndWait::CreatePlayMontageAndWaitProxy(
		this, NAME_None, Montage, 1.f);
	if (!MontageTask)
	{
		ExecutionTarget = nullptr;
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}

	IAbilitySystemInterface* TargetInterface = Cast<IAbilitySystemInterface>(ExecutionTarget);
	UEscapeAbilitySystemComponent* TargetASC = TargetInterface
		? Cast<UEscapeAbilitySystemComponent>(TargetInterface->GetAbilitySystemComponent())
		: nullptr;
	if (!TargetASC || !SelfASC->ApplyCombatEffectToTarget(TargetASC, ExecutionDamage, 0.f, 0.f))
	{
		UE_LOG(LogTemp, Warning, TEXT("Execution 应用失败：目标 %s 没有有效 ASC 或伤害 Effect 未应用。"),
			*GetNameSafe(ExecutionTarget));
		ExecutionTarget = nullptr;
		MontageTask->EndTask();
		MontageTask = nullptr;
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}

	TargetASC->RemoveLooseGameplayTag(EscapeGameplayTags::State_Status_Executable);

	MontageTask->OnCompleted.AddDynamic(this, &UEscapeExecutionAbility::HandleMontageCompleted);
	MontageTask->OnBlendOut.AddDynamic(this, &UEscapeExecutionAbility::HandleMontageBlendOut);
	MontageTask->OnInterrupted.AddDynamic(this, &UEscapeExecutionAbility::HandleMontageInterrupted);
	MontageTask->OnCancelled.AddDynamic(this, &UEscapeExecutionAbility::HandleMontageCancelled);
	MontageTask->ReadyForActivation();
}

void UEscapeExecutionAbility::EndAbility(
	const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo,
	bool bReplicateEndAbility,
	bool bWasCancelled)
{
	if (MontageTask)
	{
		MontageTask->EndTask();
		MontageTask = nullptr;
	}

	UnbindExecutionState();
	Super::EndAbility(Handle, ActorInfo, ActivationInfo, bReplicateEndAbility, bWasCancelled);
}

bool UEscapeExecutionAbility::IsExecutionTargetValid(AActor* TargetActor) const
{
	AActor* Avatar = GetEscapeAvatarActor();
	if (!Avatar || !IsValid(TargetActor) || TargetActor == Avatar)
	{
		return false;
	}

	IAbilitySystemInterface* TargetInterface = Cast<IAbilitySystemInterface>(TargetActor);
	const UEscapeAbilitySystemComponent* TargetASC = TargetInterface
		? Cast<UEscapeAbilitySystemComponent>(TargetInterface->GetAbilitySystemComponent())
		: nullptr;
	if (!TargetASC || !TargetASC->HasMatchingGameplayTag(EscapeGameplayTags::State_Status_Executable))
	{
		return false;
	}

	const FVector ToTarget = TargetActor->GetActorLocation() - Avatar->GetActorLocation();
	if (ToTarget.SizeSquared() > FMath::Square(FMath::Max(0.f, MaxExecutionDistance)))
	{
		return false;
	}

	const FVector Direction = ToTarget.GetSafeNormal();
	const float Dot = FVector::DotProduct(Avatar->GetActorForwardVector(), Direction);
	const float CosineLimit = FMath::Cos(FMath::DegreesToRadians(FMath::Max(0.f, MaxExecutionAngle)));
	return Dot >= CosineLimit;
}

AActor* UEscapeExecutionAbility::ResolveExecutionTarget(const FGameplayEventData* TriggerEventData)
{
	if (TriggerEventData && TriggerEventData->Target.IsValid())
	{
		return TriggerEventData->Target.Get();
	}

	if (UEscapeAbilitySystemComponent* ASC = GetEscapeAbilitySystemComponent())
	{
		return ASC->ConsumePendingExecutionTarget();
	}

	return nullptr;
}

void UEscapeExecutionAbility::UnbindExecutionState()
{
	ExecutionTarget = nullptr;
}

void UEscapeExecutionAbility::HandleMontageCompleted()
{
	if (CurrentActorInfo)
	{
		EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, false);
	}
}

void UEscapeExecutionAbility::HandleMontageBlendOut()
{
}

void UEscapeExecutionAbility::HandleMontageInterrupted()
{
	if (CurrentActorInfo)
	{
		EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, true);
	}
}

void UEscapeExecutionAbility::HandleMontageCancelled()
{
	if (CurrentActorInfo)
	{
		EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, true);
	}
}
