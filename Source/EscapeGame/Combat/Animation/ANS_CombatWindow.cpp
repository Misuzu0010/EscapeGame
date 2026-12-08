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
	// 统一在动画编辑器轨道上显示可读中文名称，窗口运行时身份仍使用原 GameplayTag。
	if (WindowTag == EscapeGameplayTags::Window_Combat_InputLatch)
	{
		return TEXT("预输入采集窗口");
	}
	if (WindowTag == EscapeGameplayTags::Window_Combat_Combo)
	{
		return TEXT("连段输入窗口");
	}
	if (WindowTag == EscapeGameplayTags::Window_Combat_DodgeCancel)
	{
		return TEXT("闪避取消窗口");
	}
	if (WindowTag == EscapeGameplayTags::Window_Combat_MoveCancel)
	{
		return TEXT("移动取消窗口");
	}
	if (WindowTag == EscapeGameplayTags::Window_Combat_DodgeIFrame)
	{
		return TEXT("闪避无敌帧");
	}
	if (WindowTag == EscapeGameplayTags::Window_Combat_Parry)
	{
		return TEXT("弹反判定窗口");
	}
	if (WindowTag == EscapeGameplayTags::Window_Combat_AttackTrace)
	{
		return TEXT("攻击判定窗口");
	}
	if (WindowTag == EscapeGameplayTags::Window_Combat_MeleeDetection)
	{
		return TEXT("近战武器检测");
	}
	if (WindowTag == EscapeGameplayTags::Window_Combat_Execution)
	{
		return TEXT("处决判定窗口");
	}
	if (WindowTag == EscapeGameplayTags::Window_Combat_SuperArmor)
	{
		return TEXT("霸体窗口");
	}
	if (WindowTag == EscapeGameplayTags::Window_AI_ComboBranch)
	{
		return TEXT("AI连招派生窗口");
	}
	return WindowTag.IsValid()
		? FString::Printf(TEXT("战斗窗口（%s）"), *WindowTag.ToString())
		: TEXT("战斗窗口（未配置）");
}
