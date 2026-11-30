#include "Combat/Animation/ANS_ComboWindow.h"

#include "Animation/AnimMontage.h"
#include "Combat/Animation/CombatAnimNotifyHelpers.h"
#include "Core/EscapeGameplayTags.h"

namespace
{
	void DispatchComboWindow(
		USkeletalMeshComponent* MeshComp,
		UAnimSequenceBase* Animation,
		int32 MontageInstanceId,
		bool bBeginOrPulse,
		bool bIsBegin)
	{
		if (!Cast<UAnimMontage>(Animation) || MontageInstanceId == INDEX_NONE)
		{
			return;
		}

		EscapeCombatAnimNotifyHelpers::DispatchCombatWindowPulse(
			MeshComp,
			Animation,
			MontageInstanceId,
			EscapeGameplayTags::Window_Combat_Combo,
			bBeginOrPulse,
			bIsBegin,
			[MeshComp, Animation, MontageInstanceId](UEscapeAbilitySystemComponent& ASC)
			{
				ASC.NotifyComboWindowBegin(MeshComp, Animation, MontageInstanceId);
			},
			[MeshComp, Animation, MontageInstanceId](UEscapeAbilitySystemComponent& ASC)
			{
				ASC.NotifyComboWindowEnd(MeshComp, Animation, MontageInstanceId);
			});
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
	DispatchComboWindow(
		MeshComp, Animation, EscapeCombatAnimNotifyHelpers::ExtractMontageInstanceId(EventReference), true, true);
}

void UANS_ComboWindow::NotifyTick(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation,
	float FrameDeltaTime, const FAnimNotifyEventReference& EventReference)
{
	DispatchComboWindow(
		MeshComp, Animation, EscapeCombatAnimNotifyHelpers::ExtractMontageInstanceId(EventReference), true, false);
}

void UANS_ComboWindow::NotifyEnd(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation,
	const FAnimNotifyEventReference& EventReference)
{
	DispatchComboWindow(
		MeshComp, Animation, EscapeCombatAnimNotifyHelpers::ExtractMontageInstanceId(EventReference), false, false);
}

void UANS_ComboWindow::BranchingPointNotifyBegin(FBranchingPointNotifyPayload& BranchingPointPayload)
{
	DispatchComboWindow(
		BranchingPointPayload.SkelMeshComponent,
		BranchingPointPayload.SequenceAsset,
		BranchingPointPayload.MontageInstanceID,
		true,
		true);
}

void UANS_ComboWindow::BranchingPointNotifyTick(FBranchingPointNotifyPayload& BranchingPointPayload, float FrameDeltaTime)
{
	DispatchComboWindow(
		BranchingPointPayload.SkelMeshComponent,
		BranchingPointPayload.SequenceAsset,
		BranchingPointPayload.MontageInstanceID,
		true,
		false);
}

void UANS_ComboWindow::BranchingPointNotifyEnd(FBranchingPointNotifyPayload& BranchingPointPayload)
{
	DispatchComboWindow(
		BranchingPointPayload.SkelMeshComponent,
		BranchingPointPayload.SequenceAsset,
		BranchingPointPayload.MontageInstanceID,
		false,
		false);
}

FString UANS_ComboWindow::GetNotifyName_Implementation() const
{
	return TEXT("连段输入窗口（即时）");
}

#if WITH_EDITOR
void UANS_ComboWindow::OnAnimNotifyCreatedInEditor(FAnimNotifyEvent& ContainingAnimNotifyEvent)
{
	ContainingAnimNotifyEvent.MontageTickType = EMontageNotifyTickType::Queued;
}
#endif
