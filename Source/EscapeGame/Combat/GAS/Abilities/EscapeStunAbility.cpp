#include "Combat/GAS/Abilities/EscapeStunAbility.h"

#include "Combat/CombatReactionTypes.h"
#include "Combat/FSM/CombatActionArbiterComponent.h"
#include "Combat/GAS/EscapeAbilitySystemComponent.h"
#include "Combat/GAS/EscapeGameplayEffectTypes.h"
#include "Core/EscapeGameplayTags.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"

namespace
{
	const FName StunMoveLockReason(TEXT("Stun"));
}

UEscapeStunAbility::UEscapeStunAbility()
{
	InstancingPolicy = EGameplayAbilityInstancingPolicy::InstancedPerActor;
	NetExecutionPolicy = EGameplayAbilityNetExecutionPolicy::LocalPredicted;

	FGameplayTagContainer AssetTags;
	AssetTags.AddTag(EscapeGameplayTags::Ability_Reaction_Stun);
	SetAssetTags(AssetTags);

	// 独立眩晕单调优先级高于主动能力与受击硬直。
	CancelAbilitiesWithTag.AddTag(EscapeGameplayTags::Ability_Combat);
	CancelAbilitiesWithTag.AddTag(EscapeGameplayTags::Ability_Reaction_HitReact);

	ActivationBlockedTags.AddTag(EscapeGameplayTags::Action_State_Dead);
	ActivationBlockedTags.AddTag(EscapeGameplayTags::State_Debuff_Knockdown);
	ActivationBlockedTags.AddTag(EscapeGameplayTags::State_Debuff_Stun);
	ActivationBlockedTags.AddTag(EscapeGameplayTags::State_Lock_PhaseTransition);

	FAbilityTriggerData& Trigger = AbilityTriggers.AddDefaulted_GetRef();
	Trigger.TriggerTag = EscapeGameplayTags::Event_Combat_Reaction_Stun;
	Trigger.TriggerSource = EGameplayAbilityTriggerSource::GameplayEvent;
}

void UEscapeStunAbility::ActivateAbility(
	const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo,
	const FGameplayEventData* TriggerEventData)
{
	Super::ActivateAbility(Handle, ActorInfo, ActivationInfo, TriggerEventData);

	bIsEnding = false;
	bFinishedNormally = false;
	ActiveStunEffectHandle.Invalidate();

	ACharacter* OwnerCharacter = ActorInfo ? Cast<ACharacter>(ActorInfo->AvatarActor.Get()) : nullptr;
	UEscapeAbilitySystemComponent* ASC = ActorInfo
		? Cast<UEscapeAbilitySystemComponent>(ActorInfo->AbilitySystemComponent.Get())
		: nullptr;

	float Duration = 0.f;
	if (TriggerEventData)
	{
		if (const UCombatDamageReactionEventPayload* Payload = Cast<UCombatDamageReactionEventPayload>(TriggerEventData->OptionalObject.Get()))
		{
			Duration = Payload->StunDuration;
		}
		if (Duration <= 0.f)
		{
			Duration = TriggerEventData->EventMagnitude;
		}
	}

	// 严格校验有限正数时长，防止非法输入造成永久眩晕锁死（code_review_bugs #6）。
	if (!OwnerCharacter || !ASC || !FMath::IsFinite(Duration) || Duration <= 0.f)
	{
		UE_LOG(LogTemp, Warning, TEXT("GAS 眩晕启动被拒绝：Owner=%s, Duration=%.2f 必须为有限正数。"),
			*GetNameSafe(OwnerCharacter), Duration);
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}

	OwnerCharacter->StopAnimMontage();
	ASC->AcquireHardControlMoveLock(StunMoveLockReason);

	// 通过 UEscapeStunEffect 授予 State.Debuff.Stun，保证生命周期完全由 GAS 托管。
	FGameplayEffectContextHandle EffectContext = ASC->MakeEffectContext();
	EffectContext.AddSourceObject(OwnerCharacter);
	FGameplayEffectSpecHandle SpecHandle = ASC->MakeOutgoingSpec(UEscapeStunEffect::StaticClass(), 1.f, EffectContext);
	if (SpecHandle.IsValid() && SpecHandle.Data.IsValid())
	{
		SpecHandle.Data->SetSetByCallerMagnitude(EscapeGameplayTags::Data_SetByCaller_StunDuration, Duration);
		ActiveStunEffectHandle = ASC->ApplyGameplayEffectSpecToSelf(*SpecHandle.Data.Get());
	}

	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().SetTimer(
			TimerHandle_Stun,
			this,
			&UEscapeStunAbility::OnStunDurationElapsed,
			Duration,
			false);
	}
	else
	{
		OnStunDurationElapsed();
	}
}

void UEscapeStunAbility::OnStunDurationElapsed()
{
	if (!IsActive() || bIsEnding || !CurrentActorInfo)
	{
		return;
	}
	bFinishedNormally = true;
	EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, false);
}

void UEscapeStunAbility::EndAbility(
	const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo,
	bool bReplicateEndAbility,
	bool bWasCancelled)
{
	if (bIsEnding)
	{
		return;
	}
	bIsEnding = true;

	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(TimerHandle_Stun);
	}

	UEscapeAbilitySystemComponent* ASC = ActorInfo
		? Cast<UEscapeAbilitySystemComponent>(ActorInfo->AbilitySystemComponent.Get())
		: nullptr;
	if (ASC)
	{
		if (ActiveStunEffectHandle.IsValid())
		{
			ASC->RemoveActiveGameplayEffect(ActiveStunEffectHandle);
			ActiveStunEffectHandle.Invalidate();
		}
		ASC->ReleaseHardControlMoveLock(StunMoveLockReason);
	}

	Super::EndAbility(Handle, ActorInfo, ActivationInfo, bReplicateEndAbility, bWasCancelled);

	if (!bWasCancelled && bFinishedNormally)
	{
		if (AActor* AvatarActor = ActorInfo ? ActorInfo->AvatarActor.Get() : nullptr)
		{
			if (UCombatActionArbiterComponent* Arbiter = AvatarActor->FindComponentByClass<UCombatActionArbiterComponent>())
			{
				Arbiter->ExitPassiveReactionState(EMasterCombatState::Stunned);
			}
		}
	}
}
