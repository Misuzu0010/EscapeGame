#include "Combat/Animation/AN_UsePotion.h"

#include "Combat/Animation/CombatAnimNotifyHelpers.h"

UAN_UsePotion::UAN_UsePotion()
{
	bIsNativeBranchingPoint = true;
}

void UAN_UsePotion::Notify(
	USkeletalMeshComponent* MeshComp,
	UAnimSequenceBase* Animation,
	const FAnimNotifyEventReference& EventReference)
{
	const int32 MontageInstanceId = EscapeCombatAnimNotifyHelpers::ExtractMontageInstanceId(EventReference);
	if (MontageInstanceId != INDEX_NONE)
	{
		DispatchPotionCommit(MeshComp, Animation, MontageInstanceId);
	}
}

void UAN_UsePotion::BranchingPointNotify(FBranchingPointNotifyPayload& BranchingPointPayload)
{
	DispatchPotionCommit(
		BranchingPointPayload.SkelMeshComponent,
		BranchingPointPayload.SequenceAsset,
		BranchingPointPayload.MontageInstanceID);
}

void UAN_UsePotion::DispatchPotionCommit(
	USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation, int32 MontageInstanceId)
{
	AActor* Owner = EscapeCombatAnimNotifyHelpers::ResolveGameWorldNotifyOwner(MeshComp);
	if (!Owner)
	{
		return;
	}

	if (UEscapeAbilitySystemComponent* ASC = Owner->FindComponentByClass<UEscapeAbilitySystemComponent>())
	{
		ASC->NotifyPotionCommit(MeshComp, Animation, MontageInstanceId);
	}
}

FString UAN_UsePotion::GetNotifyName_Implementation() const
{
	return TEXT("UsePotion");
}
