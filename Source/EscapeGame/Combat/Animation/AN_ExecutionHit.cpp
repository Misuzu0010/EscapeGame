#include "Combat/Animation/AN_ExecutionHit.h"

#include "Combat/Animation/CombatAnimNotifyHelpers.h"

UAN_ExecutionHit::UAN_ExecutionHit()
{
	bIsNativeBranchingPoint = true;
}

void UAN_ExecutionHit::Notify(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation, const FAnimNotifyEventReference& EventReference)
{
	AActor* Owner = EscapeCombatAnimNotifyHelpers::ResolveGameWorldNotifyOwner(MeshComp);
	if (!Owner)
	{
		return;
	}

	if (UEscapeAbilitySystemComponent* ASC = Owner->FindComponentByClass<UEscapeAbilitySystemComponent>())
	{
		ASC->NotifyExecutionHit(MeshComp, Animation);
	}
}

FString UAN_ExecutionHit::GetNotifyName_Implementation() const
{
	return TEXT("ExecutionHit");
}
