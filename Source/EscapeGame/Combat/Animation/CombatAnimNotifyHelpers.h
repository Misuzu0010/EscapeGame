#pragma once

#include "CoreMinimal.h"
#include "Animation/ActiveMontageInstanceScope.h"
#include "Animation/AnimNotifies/AnimNotify.h"
#include "Combat/FSM/CombatWindowComponent.h"
#include "Combat/GAS/EscapeAbilitySystemComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "GameplayTagContainer.h"

namespace EscapeCombatAnimNotifyHelpers
{
	/** 仅放行真实游戏世界（含 PIE 与 Game 自动化测试世界）的战斗通知，阻止编辑器动画预览视口误触发。 */
	inline AActor* ResolveGameWorldNotifyOwner(USkeletalMeshComponent* MeshComp)
	{
		if (!IsValid(MeshComp))
		{
			return nullptr;
		}
		AActor* Owner = MeshComp->GetOwner();
		const UWorld* World = MeshComp->GetWorld();
		if (!IsValid(Owner) || !World || !World->IsGameWorld())
		{
			return nullptr;
		}
		return Owner;
	}

	/** 从 AnimNotify 事件引用提取 Montage 实例编号；非 Montage 上下文返回 INDEX_NONE。 */
	inline int32 ExtractMontageInstanceId(const FAnimNotifyEventReference& EventReference)
	{
		const UE::Anim::FAnimNotifyMontageInstanceContext* Context =
			EventReference.GetContextData<UE::Anim::FAnimNotifyMontageInstanceContext>();
		return Context ? Context->MontageInstanceID : INDEX_NONE;
	}

	/**
	 * 共享战斗窗口心跳派发辅助。
	 * 优先转发至 UCombatWindowComponent（含 MontageInstanceId 隔离与断脉超时兜底）；
	 * 若目标未挂载窗口组件，则通过调用方提供的回调安全降级到 ASC。
	 */
	template <typename FallbackBeginFunc, typename FallbackEndFunc>
	inline void DispatchCombatWindowPulse(
		USkeletalMeshComponent* MeshComp,
		UAnimSequenceBase* Animation,
		int32 MontageInstanceId,
		const FGameplayTag& WindowTag,
		bool bBeginOrPulse,
		bool bIsBegin,
		FallbackBeginFunc&& OnFallbackBegin,
		FallbackEndFunc&& OnFallbackEnd,
		FName ChannelName = NAME_None)
	{
		if (!WindowTag.IsValid())
		{
			return;
		}

		AActor* Owner = ResolveGameWorldNotifyOwner(MeshComp);
		if (!Owner)
		{
			return;
		}

		if (UCombatWindowComponent* WindowComp = Owner->FindComponentByClass<UCombatWindowComponent>())
		{
			if (bBeginOrPulse)
			{
				WindowComp->PulseWindow(WindowTag, MontageInstanceId, MeshComp, Animation, false, ChannelName);
			}
			else
			{
				WindowComp->EndWindowExplicit(WindowTag, MontageInstanceId, ChannelName);
			}
			return;
		}

		if (UEscapeAbilitySystemComponent* ASC = Owner->FindComponentByClass<UEscapeAbilitySystemComponent>())
		{
			if (bIsBegin)
			{
				OnFallbackBegin(*ASC);
			}
			else if (!bBeginOrPulse)
			{
				OnFallbackEnd(*ASC);
			}
		}
	}
}
