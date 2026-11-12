#include "Combat/Animation/ANS_ComboWindow.h"

#include "Animation/ActiveMontageInstanceScope.h"
#include "Animation/AnimMontage.h"
#include "Animation/AnimNotifyLibrary.h"
#include "Combat/GAS/EscapeAbilitySystemComponent.h"
#include "Components/SkeletalMeshComponent.h"

namespace
{
	/** 普通通知保留队列中的 Montage 实例上下文，不从当前播放状态反推旧事件。 */
	void DispatchComboWindow(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation,
		const FAnimNotifyEventReference& EventReference, bool bBegin)
	{
		const UE::Anim::FAnimNotifyMontageInstanceContext* Context =
			EventReference.GetContextData<UE::Anim::FAnimNotifyMontageInstanceContext>();
		if (!IsValid(MeshComp) || !IsValid(MeshComp->GetOwner()) || !Cast<UAnimMontage>(Animation) ||
			!Context || Context->MontageInstanceID == INDEX_NONE)
		{
			return;
		}
		if (UEscapeAbilitySystemComponent* ASC =
			MeshComp->GetOwner()->FindComponentByClass<UEscapeAbilitySystemComponent>())
		{
			if (bBegin)
			{
				ASC->NotifyComboWindowBegin(MeshComp, Animation, Context->MontageInstanceID);
			}
			else
			{
				ASC->NotifyComboWindowEnd(MeshComp, Animation, Context->MontageInstanceID,
					UAnimNotifyLibrary::NotifyStateReachedEnd(EventReference));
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
	DispatchComboWindow(MeshComp, Animation, EventReference, true);
}

void UANS_ComboWindow::NotifyEnd(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation,
	const FAnimNotifyEventReference& EventReference)
{
	DispatchComboWindow(MeshComp, Animation, EventReference, false);
}

FString UANS_ComboWindow::GetNotifyName_Implementation() const
{
	return TEXT("连段输入（队列）");
}

#if WITH_EDITOR
void UANS_ComboWindow::OnAnimNotifyCreatedInEditor(FAnimNotifyEvent& ContainingAnimNotifyEvent)
{
	ContainingAnimNotifyEvent.MontageTickType = EMontageNotifyTickType::Queued;
}
#endif
