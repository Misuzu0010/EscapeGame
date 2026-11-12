#include "Combat/Animation/AN_ExecutionHit.h"

#include "Combat/GAS/EscapeAbilitySystemComponent.h"
#include "Components/SkeletalMeshComponent.h"

UAN_ExecutionHit::UAN_ExecutionHit()
{
	bIsNativeBranchingPoint = true;
}

void UAN_ExecutionHit::Notify(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation, const FAnimNotifyEventReference& EventReference)
{
	if (MeshComp && MeshComp->GetOwner())
	{
		if (UEscapeAbilitySystemComponent* ASC = MeshComp->GetOwner()->FindComponentByClass<UEscapeAbilitySystemComponent>())
		{
			ASC->NotifyExecutionHit(MeshComp, Animation);
		}
	}
}

FString UAN_ExecutionHit::GetNotifyName_Implementation() const
{
	return TEXT("ExecutionHit");
}
