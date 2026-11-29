#include "Combat/Animation/AN_ApplyBuff.h"

#include "Combat/Animation/CombatAnimNotifyHelpers.h"

UAN_ApplyBuff::UAN_ApplyBuff()
{
	bIsNativeBranchingPoint = true;
}

void UAN_ApplyBuff::Notify(
	USkeletalMeshComponent* MeshComp,
	UAnimSequenceBase* Animation,
	const FAnimNotifyEventReference& EventReference)
{
	const int32 MontageInstanceId = EscapeCombatAnimNotifyHelpers::ExtractMontageInstanceId(EventReference);
	if (MontageInstanceId != INDEX_NONE)
	{
		DispatchBuffCommit(MeshComp, Animation, MontageInstanceId);
	}
}

void UAN_ApplyBuff::BranchingPointNotify(FBranchingPointNotifyPayload& BranchingPointPayload)
{
	DispatchBuffCommit(
		BranchingPointPayload.SkelMeshComponent,
		BranchingPointPayload.SequenceAsset,
		BranchingPointPayload.MontageInstanceID);
}

void UAN_ApplyBuff::DispatchBuffCommit(
	USkeletalMeshComponent* MeshComp,
	UAnimSequenceBase* Animation,
	int32 MontageInstanceId)
{
	AActor* Owner = EscapeCombatAnimNotifyHelpers::ResolveGameWorldNotifyOwner(MeshComp);
	if (!Owner)
	{
		return;
	}

	if (UEscapeAbilitySystemComponent* ASC = Owner->FindComponentByClass<UEscapeAbilitySystemComponent>())
	{
		ASC->NotifyBuffCommit(MeshComp, Animation, MontageInstanceId);
	}
}

FString UAN_ApplyBuff::GetNotifyName_Implementation() const
{
	return TEXT("ApplyBuff");
}
