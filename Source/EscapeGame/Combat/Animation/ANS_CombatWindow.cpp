#include "Combat/Animation/ANS_CombatWindow.h"

#include "Animation/ActiveMontageInstanceScope.h"
#include "Combat/FSM/CombatWindowComponent.h"
#include "Combat/GAS/EscapeAbilitySystemComponent.h"
#include "Core/EscapeGameplayTags.h"
#include "Components/SkeletalMeshComponent.h"

namespace
{
	/** 从播放动画的 Mesh Owner 上查找窗口托管组件与 ASC。 */
	void DispatchCombatWindowPulse(
		USkeletalMeshComponent* MeshComp,
		UAnimSequenceBase* Animation,
		int32 MontageInstanceId,
		const FGameplayTag& WindowTag,
		bool bBeginOrPulse,
		bool bIsBegin)
	{
		if (!WindowTag.IsValid() || !IsValid(MeshComp) || !IsValid(MeshComp->GetOwner()))
		{
			return;
		}

		AActor* Owner = MeshComp->GetOwner();
		if (UCombatWindowComponent* WindowComp = Owner->FindComponentByClass<UCombatWindowComponent>())
		{
			if (bBeginOrPulse)
			{
				WindowComp->PulseWindow(WindowTag, MontageInstanceId, MeshComp, Animation);
			}
			else
			{
				WindowComp->EndWindowExplicit(WindowTag, MontageInstanceId);
			}
			return;
		}

		// 兼容仅有 ASC 的极简测试 Actor（无心跳但保持起止对称）。
		if (UEscapeAbilitySystemComponent* ASC = Owner->FindComponentByClass<UEscapeAbilitySystemComponent>())
		{
			if (bIsBegin)
			{
				ASC->BeginCombatWindow(WindowTag);
			}
			else if (!bBeginOrPulse)
			{
				ASC->EndCombatWindow(WindowTag);
			}
		}
	}

	int32 GetCombatWindowMontageInstanceId(const FAnimNotifyEventReference& EventReference)
	{
		const UE::Anim::FAnimNotifyMontageInstanceContext* Context =
			EventReference.GetContextData<UE::Anim::FAnimNotifyMontageInstanceContext>();
		return Context ? Context->MontageInstanceID : INDEX_NONE;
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

	DispatchCombatWindowPulse(
		MeshComp, Animation, GetCombatWindowMontageInstanceId(EventReference), WindowTag, true, true);
}

void UANS_CombatWindow::NotifyTick(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation, float FrameDeltaTime, const FAnimNotifyEventReference& EventReference)
{
	if (!WindowTag.IsValid())
	{
		return;
	}

	DispatchCombatWindowPulse(
		MeshComp, Animation, GetCombatWindowMontageInstanceId(EventReference), WindowTag, true, false);
}

void UANS_CombatWindow::NotifyEnd(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation, const FAnimNotifyEventReference& EventReference)
{
	if (!WindowTag.IsValid())
	{
		UE_LOG(LogTemp, Warning, TEXT("Combat Window Notify 结束被忽略：WindowTag 无效。"));
		return;
	}

	DispatchCombatWindowPulse(
		MeshComp, Animation, GetCombatWindowMontageInstanceId(EventReference), WindowTag, false, false);
}

void UANS_CombatWindow::BranchingPointNotifyBegin(FBranchingPointNotifyPayload& BranchingPointPayload)
{
	if (!WindowTag.IsValid())
	{
		return;
	}

	DispatchCombatWindowPulse(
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

	DispatchCombatWindowPulse(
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

	DispatchCombatWindowPulse(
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
