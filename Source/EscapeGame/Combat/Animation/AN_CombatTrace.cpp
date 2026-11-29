#include "Combat/Animation/AN_CombatTrace.h"

#include "Combat/Animation/CombatAnimNotifyHelpers.h"

void UAN_CombatTrace::Notify(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation, const FAnimNotifyEventReference& EventReference)
{
	AActor* Owner = EscapeCombatAnimNotifyHelpers::ResolveGameWorldNotifyOwner(MeshComp);
	if (!Owner)
	{
		return;
	}

	// Notify 不直接做碰撞和伤害，只把动画中的判定时刻及 Socket 名转发给当前 Ability。
	if (UEscapeAbilitySystemComponent* ASC = Owner->FindComponentByClass<UEscapeAbilitySystemComponent>())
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
