#include "Combat/GAS/Abilities/EscapeRollAbility.h"

#include "Animation/AnimMontage.h"
#include "Core/EscapeGameplayTags.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"

UEscapeRollAbility::UEscapeRollAbility()
{
	FGameplayTagContainer Tags;
	Tags.AddTag(EscapeGameplayTags::Ability_Combat_Roll);
	SetAssetTags(Tags);
	AbilityTag = EscapeGameplayTags::Ability_Combat_Roll;
	// 锁定跟随能力生命周期，正常结束、受击中断和激活失败均由 GAS 对称清理。
	ActivationOwnedTags.AddTag(EscapeGameplayTags::Action_State_Rolling);
	bAllowSprintAfterDodge = false;
	bAllowEarlyRunHandoff = false;
	bReplaceActiveDodge = true;
	// 每个引用均可由角色专用 Ability 子类覆盖，不复制闪避的控制流程。
	const TCHAR* Directions[] = {TEXT("F_0"), TEXT("F_R_45"), TEXT("R_90"), TEXT("B_R_45"),
		TEXT("B_180"), TEXT("B_L_45"), TEXT("L_90"), TEXT("F_L_45")};
	TSoftObjectPtr<UAnimMontage>* Montages[] = {&DodgeForwardMontage, &DodgeForwardRightMontage,
		&DodgeRightMontage, &DodgeBackRightMontage, &DodgeBackwardMontage,
		&DodgeBackLeftMontage, &DodgeLeftMontage, &DodgeForwardLeftMontage};
	for (int32 Index = 0; Index < UE_ARRAY_COUNT(Directions); ++Index)
	{
		const FString Name = FString::Printf(TEXT("AS_Roll_%s_Seq_Montage"), Directions[Index]);
		*Montages[Index] = TSoftObjectPtr<UAnimMontage>(FSoftObjectPath(
			FString::Printf(TEXT("/Game/ThirdPerson/AnimationAsset/Montages/Roll/%s.%s"), *Name, *Name)));
	}
	DodgeMontage = DodgeForwardMontage;
}

bool UEscapeRollAbility::CanActivateAbility(const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo, const FGameplayTagContainer* SourceTags,
	const FGameplayTagContainer* TargetTags, FGameplayTagContainer* OptionalRelevantTags) const
{
	const ACharacter* Character = ActorInfo ? Cast<ACharacter>(ActorInfo->AvatarActor.Get()) : nullptr;
	return Character && Character->GetCharacterMovement() &&
		Character->GetCharacterMovement()->IsMovingOnGround() &&
		Super::CanActivateAbility(Handle, ActorInfo, SourceTags, TargetTags, OptionalRelevantTags);
}
