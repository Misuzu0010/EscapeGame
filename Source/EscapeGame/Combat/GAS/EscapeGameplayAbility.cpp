#include "Combat/GAS/EscapeGameplayAbility.h"

#include "AbilitySystemGlobals.h"
#include "Character/Components/StateMachineComponent.h"
#include "Combat/FSM/ActionRequestComponent.h"
#include "Combat/FSM/CombatActionArbiterComponent.h"
#include "Combat/FSM/CombatWindowComponent.h"
#include "Combat/GAS/EscapeAbilitySystemComponent.h"
#include "Core/EscapeGameplayTags.h"

UEscapeGameplayAbility::UEscapeGameplayAbility()
{
	// 每个 Avatar 保留独立 Ability 实例，允许安全保存连招段、窗口和 Montage Task 状态。
	InstancingPolicy = EGameplayAbilityInstancingPolicy::InstancedPerActor;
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

	const UStateMachineComponent* StateMachine = AvatarActor
		? AvatarActor->FindComponentByClass<UStateMachineComponent>()
		: nullptr;
	if (!StateMachine)
	{
		return true;
	}

	const ECharacterState State = StateMachine->GetCurrentState();
	return State != ECharacterState::Dead && State != ECharacterState::Stunned &&
		State != ECharacterState::HitReact && State != ECharacterState::KnockDown && State != ECharacterState::Block;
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
