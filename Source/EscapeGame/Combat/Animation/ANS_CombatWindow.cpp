#include "Combat/Animation/ANS_CombatWindow.h"

#include "Combat/Animation/CombatAnimNotifyHelpers.h"
#include "Core/EscapeGameplayTags.h"

namespace
{
	void DispatchGenericCombatWindow(
		USkeletalMeshComponent* MeshComp,
		UAnimSequenceBase* Animation,
		int32 MontageInstanceId,
		const FGameplayTag& WindowTag,
		bool bBeginOrPulse,
		bool bIsBegin)
	{
		EscapeCombatAnimNotifyHelpers::DispatchCombatWindowPulse(
			MeshComp,
			Animation,
			MontageInstanceId,
			WindowTag,
			bBeginOrPulse,
			bIsBegin,
			[&WindowTag](UEscapeAbilitySystemComponent& ASC) { ASC.BeginCombatWindow(WindowTag); },
			[&WindowTag](UEscapeAbilitySystemComponent& ASC) { ASC.EndCombatWindow(WindowTag); });
	}
}

UANS_CombatWindow::UANS_CombatWindow()
{
	// 使用原生 Branching Point，使窗口边界跟随 Montage 播放位置而非普通队列 Tick。
	bIsNativeBranchingPoint = true;
}

void UANS_CombatWindow::NotifyBegin(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation, float TotalDuration, const FAnimNotifyEventReference& EventReference)
{
	if (!WindowTag.IsValid())
	{
		UE_LOG(LogTemp, Warning, TEXT("Combat Window Notify 开始被忽略：WindowTag 无效。"));
		return;
	}

	DispatchGenericCombatWindow(
		MeshComp, Animation, EscapeCombatAnimNotifyHelpers::ExtractMontageInstanceId(EventReference), WindowTag, true, true);
}

void UANS_CombatWindow::NotifyTick(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation, float FrameDeltaTime, const FAnimNotifyEventReference& EventReference)
{
	if (!WindowTag.IsValid())
	{
		return;
	}

	DispatchGenericCombatWindow(
		MeshComp, Animation, EscapeCombatAnimNotifyHelpers::ExtractMontageInstanceId(EventReference), WindowTag, true, false);
}

void UANS_CombatWindow::NotifyEnd(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation, const FAnimNotifyEventReference& EventReference)
{
	if (!WindowTag.IsValid())
	{
		UE_LOG(LogTemp, Warning, TEXT("Combat Window Notify 结束被忽略：WindowTag 无效。"));
		return;
	}

	DispatchGenericCombatWindow(
		MeshComp, Animation, EscapeCombatAnimNotifyHelpers::ExtractMontageInstanceId(EventReference), WindowTag, false, false);
}

void UANS_CombatWindow::BranchingPointNotifyBegin(FBranchingPointNotifyPayload& BranchingPointPayload)
{
	if (!WindowTag.IsValid())
	{
		return;
	}

	DispatchGenericCombatWindow(
		BranchingPointPayload.SkelMeshComponent,
		BranchingPointPayload.SequenceAsset,
		BranchingPointPayload.MontageInstanceID,
		WindowTag,
		true,
		true);
}

void UANS_CombatWindow::BranchingPointNotifyTick(FBranchingPointNotifyPayload& BranchingPointPayload, float FrameDeltaTime)
{
	if (!WindowTag.IsValid())
	{
		return;
	}

	DispatchGenericCombatWindow(
		BranchingPointPayload.SkelMeshComponent,
		BranchingPointPayload.SequenceAsset,
		BranchingPointPayload.MontageInstanceID,
		WindowTag,
		true,
		false);
}

void UANS_CombatWindow::BranchingPointNotifyEnd(FBranchingPointNotifyPayload& BranchingPointPayload)
{
	if (!WindowTag.IsValid())
	{
		return;
	}

	DispatchGenericCombatWindow(
		BranchingPointPayload.SkelMeshComponent,
		BranchingPointPayload.SequenceAsset,
		BranchingPointPayload.MontageInstanceID,
		WindowTag,
		false,
		false);
}

FString UANS_CombatWindow::GetNotifyName_Implementation() const
{
	// 只简化轨道上的显示文字，窗口身份仍使用原有 GameplayTag。
	if (WindowTag == EscapeGameplayTags::Window_Combat_DodgeCancel)
	{
		return TEXT("闪避取消窗口");
	}
	return WindowTag.IsValid() ? FString::Printf(TEXT("CombatWindow_%s"), *WindowTag.ToString()) : TEXT("CombatWindow_Invalid");
}
