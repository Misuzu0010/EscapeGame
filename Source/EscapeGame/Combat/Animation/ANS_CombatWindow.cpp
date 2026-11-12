#include "Combat/Animation/ANS_CombatWindow.h"

#include "Combat/GAS/EscapeAbilitySystemComponent.h"
#include "Core/EscapeGameplayTags.h"
#include "Components/SkeletalMeshComponent.h"

namespace
{
	/** 从播放动画的 Mesh Owner 上查找项目 ASC；任一环节无效时返回空。 */
	UEscapeAbilitySystemComponent* FindAbilitySystemComponent(USkeletalMeshComponent* MeshComp)
	{
		return MeshComp && MeshComp->GetOwner()
			? MeshComp->GetOwner()->FindComponentByClass<UEscapeAbilitySystemComponent>()
			: nullptr;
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

	// WindowTag 配置在动画资产中的 NotifyState 实例上，这里只把窗口开始转发给 ASC。
	if (UEscapeAbilitySystemComponent* ASC = FindAbilitySystemComponent(MeshComp))
	{
		ASC->BeginCombatWindow(WindowTag);
	}
}

void UANS_CombatWindow::NotifyEnd(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation, const FAnimNotifyEventReference& EventReference)
{
	if (!WindowTag.IsValid())
	{
		UE_LOG(LogTemp, Warning, TEXT("Combat Window Notify 结束被忽略：WindowTag 无效。"));
		return;
	}

	// 即使 Ability 已接近结束，也应发送窗口关闭，避免 Loose Tag 或本地布尔状态残留。
	if (UEscapeAbilitySystemComponent* ASC = FindAbilitySystemComponent(MeshComp))
	{
		ASC->EndCombatWindow(WindowTag);
	}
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
