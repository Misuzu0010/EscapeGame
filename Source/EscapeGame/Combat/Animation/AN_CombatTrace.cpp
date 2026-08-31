#include "Combat/Animation/AN_CombatTrace.h"

#include "Combat/GAS/EscapeAbilitySystemComponent.h"
#include "Components/SkeletalMeshComponent.h"

void UAN_CombatTrace::Notify(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation, const FAnimNotifyEventReference& EventReference)
{
	if (!MeshComp || !MeshComp->GetOwner())
	{
		UE_LOG(LogTemp, Warning, TEXT("Combat Trace Notify 被忽略：Mesh 或 Owner 为空。"));
		return;
	}

	if (UEscapeAbilitySystemComponent* ASC = MeshComp->GetOwner()->FindComponentByClass<UEscapeAbilitySystemComponent>())
	{
		ASC->NotifyAttackTrace(DamageSourceBone);
	}
}

FString UAN_CombatTrace::GetNotifyName_Implementation() const
{
	return DamageSourceBone.IsNone()
		? TEXT("CombatTrace_Default")
		: FString::Printf(TEXT("CombatTrace_%s"), *DamageSourceBone.ToString());
}
