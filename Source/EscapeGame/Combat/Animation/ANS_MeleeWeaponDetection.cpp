#include "Combat/Animation/ANS_MeleeWeaponDetection.h"

#include "Animation/ActiveMontageInstanceScope.h"
#include "Animation/AnimNotifies/AnimNotify.h"
#include "Combat/GAS/EscapeAbilitySystemComponent.h"
#include "Components/SkeletalMeshComponent.h"

namespace
{
	/** 从动画事件读取 Montage 实例编号；非 Montage 动画不启动检测。 */
	int32 GetMontageInstanceId(const FAnimNotifyEventReference& EventReference)
	{
		const UE::Anim::FAnimNotifyMontageInstanceContext* Context =
			EventReference.GetContextData<UE::Anim::FAnimNotifyMontageInstanceContext>();
		return Context ? Context->MontageInstanceID : INDEX_NONE;
	}

	/** 仅在有效 Montage 上向角色 ASC 转发窗口事件。 */
	void DispatchWindow(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation,
		int32 MontageInstanceId, bool bBegin)
	{
		if (!IsValid(MeshComp) || !IsValid(MeshComp->GetOwner()) || !Animation || MontageInstanceId == INDEX_NONE)
		{
			return;
		}
		if (UEscapeAbilitySystemComponent* ASC =
			MeshComp->GetOwner()->FindComponentByClass<UEscapeAbilitySystemComponent>())
		{
			if (bBegin)
			{
				ASC->NotifyMeleeDetectionBegin(MeshComp, Animation, MontageInstanceId);
			}
			else
			{
				ASC->NotifyMeleeDetectionEnd(MeshComp, Animation, MontageInstanceId);
			}
		}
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
	DispatchWindow(MeshComp, Animation, GetMontageInstanceId(EventReference), true);
}

void UANS_MeleeWeaponDetection::NotifyEnd(USkeletalMeshComponent* MeshComp,
	UAnimSequenceBase* Animation, const FAnimNotifyEventReference& EventReference)
{
	DispatchWindow(MeshComp, Animation, GetMontageInstanceId(EventReference), false);
}

void UANS_MeleeWeaponDetection::BranchingPointNotifyBegin(FBranchingPointNotifyPayload& BranchingPointPayload)
{
	// UE 默认实现转发给 NotifyBegin 时不会携带 Montage 实例上下文。
	DispatchWindow(BranchingPointPayload.SkelMeshComponent, BranchingPointPayload.SequenceAsset,
		BranchingPointPayload.MontageInstanceID, true);
}

void UANS_MeleeWeaponDetection::BranchingPointNotifyEnd(FBranchingPointNotifyPayload& BranchingPointPayload)
{
	DispatchWindow(BranchingPointPayload.SkelMeshComponent, BranchingPointPayload.SequenceAsset,
		BranchingPointPayload.MontageInstanceID, false);
}

FString UANS_MeleeWeaponDetection::GetNotifyName_Implementation() const
{
	return TEXT("挥刀检测");
}
