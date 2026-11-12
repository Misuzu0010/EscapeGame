#include "Combat/Animation/AN_ApplyBuff.h"

#include "Combat/GAS/EscapeAbilitySystemComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Animation/ActiveMontageInstanceScope.h"

UAN_ApplyBuff::UAN_ApplyBuff()
{
	bIsNativeBranchingPoint = true;
}

void UAN_ApplyBuff::Notify(
	USkeletalMeshComponent* MeshComp,
	UAnimSequenceBase* Animation,
	const FAnimNotifyEventReference& EventReference)
{
	const UE::Anim::FAnimNotifyMontageInstanceContext* MontageContext =
		EventReference.GetContextData<UE::Anim::FAnimNotifyMontageInstanceContext>();
	if (MontageContext)
	{
		DispatchBuffCommit(MeshComp, Animation, MontageContext->MontageInstanceID);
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
	if (!MeshComp || !MeshComp->GetOwner())
	{
		return;
	}

	if (UEscapeAbilitySystemComponent* ASC = MeshComp->GetOwner()->FindComponentByClass<UEscapeAbilitySystemComponent>())
	{
		ASC->NotifyBuffCommit(MeshComp, Animation, MontageInstanceId);
	}
}

FString UAN_ApplyBuff::GetNotifyName_Implementation() const
{
	return TEXT("ApplyBuff");
}
