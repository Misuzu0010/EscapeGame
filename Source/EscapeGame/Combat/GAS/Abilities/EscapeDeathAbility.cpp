#include "Combat/GAS/Abilities/EscapeDeathAbility.h"

#include "Animation/AnimMontage.h"
#include "Combat/CombatReactionProfileDataAsset.h"
#include "Combat/CombatReactionTypes.h"
#include "Combat/GAS/EscapeAbilitySystemComponent.h"
#include "Combat/GAS/EscapeGameplayEffectTypes.h"
#include "Core/EscapeGameplayTags.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"

namespace
{
	const FName DeathMoveLockReason(TEXT("Death"));
}

UEscapeDeathAbility::UEscapeDeathAbility()
{
	InstancingPolicy = EGameplayAbilityInstancingPolicy::InstancedPerActor;
	NetExecutionPolicy = EGameplayAbilityNetExecutionPolicy::LocalPredicted;

	FGameplayTagContainer AssetTags;
	AssetTags.AddTag(EscapeGameplayTags::Ability_Reaction_Death);
	SetAssetTags(AssetTags);

	// 死亡具有最高单调优先级，原子取消全部主动战斗能力与非死亡被动控制能力。
	CancelAbilitiesWithTag.AddTag(EscapeGameplayTags::Ability_Combat);
	CancelAbilitiesWithTag.AddTag(EscapeGameplayTags::Ability_Reaction_HitReact);
	CancelAbilitiesWithTag.AddTag(EscapeGameplayTags::Ability_Reaction_Stun);
	CancelAbilitiesWithTag.AddTag(EscapeGameplayTags::Ability_Reaction_KnockDown);

	ActivationBlockedTags.AddTag(EscapeGameplayTags::Action_State_Dead);

	FAbilityTriggerData& Trigger = AbilityTriggers.AddDefaulted_GetRef();
	Trigger.TriggerTag = EscapeGameplayTags::Event_Combat_Reaction_Death;
	Trigger.TriggerSource = EGameplayAbilityTriggerSource::GameplayEvent;
}

void UEscapeDeathAbility::ActivateAbility(
	const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo,
	const FGameplayEventData* TriggerEventData)
{
	Super::ActivateAbility(Handle, ActorInfo, ActivationInfo, TriggerEventData);

	UEscapeAbilitySystemComponent* ASC = ActorInfo
		? Cast<UEscapeAbilitySystemComponent>(ActorInfo->AbilitySystemComponent.Get())
		: nullptr;
	ACharacter* OwnerCharacter = ActorInfo ? Cast<ACharacter>(ActorInfo->AvatarActor.Get()) : nullptr;
	if (!ASC)
	{
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}

	// 1. 施加 Infinite UEscapeDeadEffect，成为 Action.State.Dead 的唯一规范写入源。
	if (!ASC->HasActiveDeathEffect())
	{
		FGameplayEffectContextHandle EffectContext = ASC->MakeEffectContext();
		EffectContext.AddSourceObject(OwnerCharacter ? static_cast<UObject*>(OwnerCharacter) : static_cast<UObject*>(ASC->GetOwnerActor()));
		FGameplayEffectSpecHandle SpecHandle = ASC->MakeOutgoingSpec(UEscapeDeadEffect::StaticClass(), 1.f, EffectContext);
		if (SpecHandle.IsValid() && SpecHandle.Data.IsValid())
		{
			const FActiveGameplayEffectHandle AppliedHandle = ASC->ApplyGameplayEffectSpecToSelf(*SpecHandle.Data.Get());
			ASC->SetActiveDeathEffectHandle(AppliedHandle);
		}
	}

	// 2. 执行幂等物理停机与硬控移动输入锁定（绝不被外部镜像状态短路）。
	if (!ASC->IsDeathApplied())
	{
		ASC->MarkDeathApplied(true);
		ASC->AcquireHardControlMoveLock(DeathMoveLockReason);
		if (OwnerCharacter)
		{
			if (UCharacterMovementComponent* MoveComp = OwnerCharacter->GetCharacterMovement())
			{
				MoveComp->DisableMovement();
				MoveComp->StopMovementImmediately();
			}
		}
	}

	// 3. 若载荷中携带死亡蒙太奇，立刻播放（否则等待同帧随后的 RequestDamageReaction 补播一次）。
	if (OwnerCharacter && TriggerEventData)
	{
		if (const UCombatDamageReactionEventPayload* Payload = Cast<UCombatDamageReactionEventPayload>(TriggerEventData->OptionalObject.Get()))
		{
			if (Payload->Selection.ReactionMontage && !ASC->HasDeathMontagePlayed())
			{
				ASC->MarkDeathMontagePlayed(true);
				OwnerCharacter->PlayAnimMontage(Payload->Selection.ReactionMontage);
			}
		}
	}

	// 持续死亡状态由 Infinite UEscapeDeadEffect 托管至复活，死亡瞬发能力体完成收尾后即可结束。
	EndAbility(Handle, ActorInfo, ActivationInfo, true, false);
}
