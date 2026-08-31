#include "Combat/Animation/ANS_CombatWindow.h"

#include "Combat/GAS/EscapeAbilitySystemComponent.h"
#include "Components/SkeletalMeshComponent.h"

namespace
{
	UEscapeAbilitySystemComponent* FindAbilitySystemComponent(USkeletalMeshComponent* MeshComp)
	{
		return MeshComp && MeshComp->GetOwner()
			? MeshComp->GetOwner()->FindComponentByClass<UEscapeAbilitySystemComponent>()
			: nullptr;
	}
}

UANS_CombatWindow::UANS_CombatWindow()
{
	bIsNativeBranchingPoint = true;
}

void UANS_CombatWindow::NotifyBegin(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation, float TotalDuration, const FAnimNotifyEventReference& EventReference)
{
	if (UEscapeAbilitySystemComponent* ASC = FindAbilitySystemComponent(MeshComp))
	{
		ASC->BeginCombatWindow(WindowTag);
	}
}

void UANS_CombatWindow::NotifyEnd(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation, const FAnimNotifyEventReference& EventReference)
{
	if (UEscapeAbilitySystemComponent* ASC = FindAbilitySystemComponent(MeshComp))
	{
		ASC->EndCombatWindow(WindowTag);
	}
}

FString UANS_CombatWindow::GetNotifyName_Implementation() const
{
	return WindowTag.IsValid() ? FString::Printf(TEXT("CombatWindow_%s"), *WindowTag.ToString()) : TEXT("CombatWindow_Invalid");
}
