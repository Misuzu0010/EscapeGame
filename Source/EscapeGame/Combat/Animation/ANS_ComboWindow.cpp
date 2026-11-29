#include "Combat/Animation/ANS_ComboWindow.h"

#include "Animation/ActiveMontageInstanceScope.h"
#include "Animation/AnimMontage.h"
#include "Combat/FSM/CombatWindowComponent.h"
#include "Combat/GAS/EscapeAbilitySystemComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Core/EscapeGameplayTags.h"

namespace
{
	/** 普通通知保留队列中的 Montage 实例上下文，优先走 CombatWindowComponent 心跳托管。 */
	void DispatchComboWindow(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation,
		const FAnimNotifyEventReference& EventReference, bool bBeginOrPulse, bool bIsBegin)
	{
		const UE::Anim::FAnimNotifyMontageInstanceContext* Context =
			EventReference.GetContextData<UE::Anim::FAnimNotifyMontageInstanceContext>();
		if (!IsValid(MeshComp) || !IsValid(MeshComp->GetOwner()) || !Cast<UAnimMontage>(Animation) ||
			!Context || Context->MontageInstanceID == INDEX_NONE)
		{
			return;
		}

		AActor* Owner = MeshComp->GetOwner();
		if (UCombatWindowComponent* WindowComp = Owner->FindComponentByClass<UCombatWindowComponent>())
		{
			if (bBeginOrPulse)
			{
				WindowComp->PulseWindow(
					EscapeGameplayTags::Window_Combat_Combo,
					Context->MontageInstanceID,
					MeshComp,
					Animation);
			}
			else
			{
				WindowComp->EndWindowExplicit(
					EscapeGameplayTags::Window_Combat_Combo,
					Context->MontageInstanceID);
			}
			return;
		}

		if (UEscapeAbilitySystemComponent* ASC =
			Owner->FindComponentByClass<UEscapeAbilitySystemComponent>())
		{
			if (bIsBegin)
			{
				ASC->NotifyComboWindowBegin(MeshComp, Animation, Context->MontageInstanceID);
			}
			else if (!bBeginOrPulse)
			{
				ASC->NotifyComboWindowEnd(MeshComp, Animation, Context->MontageInstanceID);
			}
		}
	}
}

UANS_ComboWindow::UANS_ComboWindow()
{
	// 不继承通用 CombatWindow 的原生 Branching Point 标记。
	bIsNativeBranchingPoint = false;
}

void UANS_ComboWindow::NotifyBegin(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation,
	float TotalDuration, const FAnimNotifyEventReference& EventReference)
{
	DispatchComboWindow(MeshComp, Animation, EventReference, true, true);
}

void UANS_ComboWindow::NotifyTick(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation,
	float FrameDeltaTime, const FAnimNotifyEventReference& EventReference)
{
	DispatchComboWindow(MeshComp, Animation, EventReference, true, false);
}

void UANS_ComboWindow::NotifyEnd(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation,
	const FAnimNotifyEventReference& EventReference)
{
	DispatchComboWindow(MeshComp, Animation, EventReference, false, false);
}

FString UANS_ComboWindow::GetNotifyName_Implementation() const
{
	return TEXT("连段输入（即时）");
}

#if WITH_EDITOR
void UANS_ComboWindow::OnAnimNotifyCreatedInEditor(FAnimNotifyEvent& ContainingAnimNotifyEvent)
{
	ContainingAnimNotifyEvent.MontageTickType = EMontageNotifyTickType::Queued;
}
#endif
