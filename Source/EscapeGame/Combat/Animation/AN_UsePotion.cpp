#include "Combat/Animation/AN_UsePotion.h"

#include "Animation/ActiveMontageInstanceScope.h"
#include "Combat/GAS/EscapeAbilitySystemComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"

UAN_UsePotion::UAN_UsePotion()
{
	bIsNativeBranchingPoint = true;
}

void UAN_UsePotion::Notify(
	USkeletalMeshComponent* MeshComp,
	UAnimSequenceBase* Animation,
	const FAnimNotifyEventReference& EventReference)
{
	const UE::Anim::FAnimNotifyMontageInstanceContext* MontageContext =
		EventReference.GetContextData<UE::Anim::FAnimNotifyMontageInstanceContext>();
	if (MontageContext)
	{
		DispatchPotionCommit(MeshComp, Animation, MontageContext->MontageInstanceID);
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
	if (!IsValid(MeshComp) || !IsValid(MeshComp->GetOwner()) ||
		!MeshComp->GetWorld() || !MeshComp->GetWorld()->IsGameWorld())
	{
		return;
	}

	if (UEscapeAbilitySystemComponent* ASC = MeshComp->GetOwner()->FindComponentByClass<UEscapeAbilitySystemComponent>())
	{
		ASC->NotifyPotionCommit(MeshComp, Animation, MontageInstanceId);
	}
}

FString UAN_UsePotion::GetNotifyName_Implementation() const
{
	return TEXT("UsePotion");
}
