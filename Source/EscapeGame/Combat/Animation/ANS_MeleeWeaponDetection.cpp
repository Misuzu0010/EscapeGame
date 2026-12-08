#include "Combat/Animation/ANS_MeleeWeaponDetection.h"

#include "Combat/Animation/CombatAnimNotifyHelpers.h"
#include "Core/EscapeGameplayTags.h"

namespace
{
	void DispatchMeleeDetectionWindow(
		USkeletalMeshComponent* MeshComp,
		UAnimSequenceBase* Animation,
		int32 MontageInstanceId,
		FName HitboxChannelName,
		bool bBeginOrPulse,
		bool bIsBegin)
	{
		if (!Animation || MontageInstanceId == INDEX_NONE)
		{
			return;
		}

		EscapeCombatAnimNotifyHelpers::DispatchCombatWindowPulse(
			MeshComp,
			Animation,
			MontageInstanceId,
			EscapeGameplayTags::Window_Combat_MeleeDetection,
			bBeginOrPulse,
			bIsBegin,
			[MeshComp, Animation, MontageInstanceId, HitboxChannelName](UEscapeAbilitySystemComponent& ASC)
			{
				ASC.NotifyMeleeDetectionBegin(MeshComp, Animation, MontageInstanceId, HitboxChannelName);
			},
			[MeshComp, Animation, MontageInstanceId, HitboxChannelName](UEscapeAbilitySystemComponent& ASC)
			{
				ASC.NotifyMeleeDetectionEnd(MeshComp, Animation, MontageInstanceId, HitboxChannelName);
			},
			HitboxChannelName);
	}
}

UANS_MeleeWeaponDetection::UANS_MeleeWeaponDetection()
{
	// 让窗口边界按 Montage 播放位置触发，和普通 NotifyState 一致地精确控制检测时段。
	bIsNativeBranchingPoint = true;
}

void UANS_MeleeWeaponDetection::NotifyBegin(USkeletalMeshComponent* MeshComp,
	UAnimSequenceBase* Animation, float TotalDuration, const FAnimNotifyEventReference& EventReference)
{
	DispatchMeleeDetectionWindow(
		MeshComp, Animation, EscapeCombatAnimNotifyHelpers::ExtractMontageInstanceId(EventReference), HitboxChannelName, true, true);
}

void UANS_MeleeWeaponDetection::NotifyTick(USkeletalMeshComponent* MeshComp,
	UAnimSequenceBase* Animation, float FrameDeltaTime, const FAnimNotifyEventReference& EventReference)
{
	DispatchMeleeDetectionWindow(
		MeshComp, Animation, EscapeCombatAnimNotifyHelpers::ExtractMontageInstanceId(EventReference), HitboxChannelName, true, false);
}

void UANS_MeleeWeaponDetection::NotifyEnd(USkeletalMeshComponent* MeshComp,
	UAnimSequenceBase* Animation, const FAnimNotifyEventReference& EventReference)
{
	DispatchMeleeDetectionWindow(
		MeshComp, Animation, EscapeCombatAnimNotifyHelpers::ExtractMontageInstanceId(EventReference), HitboxChannelName, false, false);
}

void UANS_MeleeWeaponDetection::BranchingPointNotifyBegin(FBranchingPointNotifyPayload& BranchingPointPayload)
{
	// UE 默认实现转发给 NotifyBegin 时不会携带 Montage 实例上下文。
	DispatchMeleeDetectionWindow(
		BranchingPointPayload.SkelMeshComponent,
		BranchingPointPayload.SequenceAsset,
		BranchingPointPayload.MontageInstanceID,
		HitboxChannelName,
		true,
		true);
}

void UANS_MeleeWeaponDetection::BranchingPointNotifyTick(FBranchingPointNotifyPayload& BranchingPointPayload, float FrameDeltaTime)
{
	DispatchMeleeDetectionWindow(
		BranchingPointPayload.SkelMeshComponent,
		BranchingPointPayload.SequenceAsset,
		BranchingPointPayload.MontageInstanceID,
		HitboxChannelName,
		true,
		false);
}

void UANS_MeleeWeaponDetection::BranchingPointNotifyEnd(FBranchingPointNotifyPayload& BranchingPointPayload)
{
	DispatchMeleeDetectionWindow(
		BranchingPointPayload.SkelMeshComponent,
		BranchingPointPayload.SequenceAsset,
		BranchingPointPayload.MontageInstanceID,
		HitboxChannelName,
		false,
		false);
}

FString UANS_MeleeWeaponDetection::GetNotifyName_Implementation() const
{
	if (!HitboxChannelName.IsNone())
	{
		return FString::Printf(TEXT("近战武器检测 [%s]"), *HitboxChannelName.ToString());
	}
	return TEXT("近战武器检测");
}
