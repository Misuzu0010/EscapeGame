#include "Combat/FSM/ActionRequestComponent.h"

namespace
{
	constexpr uint32 InteractSuppressedActionMask =
		CombatFSMHelpers::ToActionMask(ECombatActionRequest::LightAttack) |
		CombatFSMHelpers::ToActionMask(ECombatActionRequest::HeavyAttack) |
		CombatFSMHelpers::ToActionMask(ECombatActionRequest::Stance) |
		CombatFSMHelpers::ToActionMask(ECombatActionRequest::Parry);
}

UActionRequestComponent::UActionRequestComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.TickGroup = TG_PrePhysics;
	for (int32 Index = 0; Index < HoldDurations.Num(); ++Index)
	{
		HoldDurations[Index] = 0.f;
		BufferAges[Index] = 0.f;
	}
}

void UActionRequestComponent::SetManagedByArbiter(bool bInManaged)
{
	bManagedByArbiter = bInManaged;
	SetComponentTickEnabled(!bManagedByArbiter);
}

void UActionRequestComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	if (bManagedByArbiter)
	{
		return;
	}

	AdvanceFrame(DeltaTime, StandaloneAllowLatchMask, StandaloneAllowEmitMask);
	// 独立模式仅在单元测试或显式测试驱动时使用，门控脉冲同样每帧归零。
	StandaloneAllowLatchMask = 0u;
	StandaloneAllowEmitMask = 0u;
	FinalizeFrame();
}

void UActionRequestComponent::AdvanceFrame(float DeltaTime, uint32 AllowLatchMask, uint32 AllowEmitMask)
{
	// 1. 先更新连续长按时长：严格早于延迟清栈，确保消费动作不会清空架势/交互长按计时；无输入与计时时跳过 12 槽循环。
	const float SafeDelta = FMath::Max(0.f, DeltaTime);
	const uint32 HoldScanMask = RawInputMask | ActiveHoldDurationMask;
	if (HoldScanMask != 0u)
	{
		for (uint32 Index = 1; Index < MaxRequestSlots && Index < static_cast<uint32>(HoldDurations.Num()); ++Index)
		{
			const uint32 Bit = (1u << Index);
			if ((HoldScanMask & Bit) == 0u)
			{
				continue;
			}
			if ((RawInputMask & Bit) != 0u)
			{
				HoldDurations[Index] += SafeDelta;
				ActiveHoldDurationMask |= Bit;
			}
			else
			{
				HoldDurations[Index] = 0.f;
				ActiveHoldDurationMask &= ~Bit;
			}
		}
	}

	// 2. 延迟清栈：上一帧消费置位 bPendingReset 后，在本帧清除剩余过期预输入与驻留计时。
	if (bPendingReset)
	{
		BufferedMask = 0u;
		if (ActiveBufferAgeMask != 0u)
		{
			for (uint32 Index = 1; Index < MaxRequestSlots && Index < static_cast<uint32>(BufferAges.Num()); ++Index)
			{
				BufferAges[Index] = 0.f;
			}
			ActiveBufferAgeMask = 0u;
		}
		bPendingReset = false;
	}

	// 3. 边沿提取与屏蔽过滤：按住不连发，帧内极短点击也通过 SampledOneShotMask 保留并在帧末精确清除。
	SampledOneShotMask = OneShotRequestMask;
	PressedEdgeMask = (((RawInputMask & ~PrevRawInputMask) | SampledOneShotMask) & ~SuppressMask);
	ReleasedEdgeMask = (PrevRawInputMask & ~RawInputMask);

	// 4. 交互键按住防误触：持有 Interact 期间抑制攻防及架势起手，松开交互键即自然解除。
	if (IsActionHeld(ECombatActionRequest::Interact))
	{
		PressedEdgeMask &= ~InteractSuppressedActionMask;
	}

	// 5. 移动意图持续对齐 MoveCancel 缓冲槽，避免非边沿的持续按住摇杆无法取消后摇。
	const uint32 MoveCancelBit = CombatFSMHelpers::ToActionMask(ECombatActionRequest::MoveCancel);
	if (HasMovementIntent())
	{
		if ((AllowLatchMask & MoveCancelBit) != 0u)
		{
			BufferedMask |= MoveCancelBit;
		}
	}
	else
	{
		BufferedMask &= ~MoveCancelBit;
	}

	// 5.5. 离散预输入 TTL 过期裁剪：避免陈旧按键在长时间滞空或长蒙太奇后意外触发（MoveCancel 持续摇杆不受此限）。
	const uint32 DiscreteBufferedMask = BufferedMask & ~MoveCancelBit;
	const uint32 AgeScanMask = DiscreteBufferedMask | ActiveBufferAgeMask;
	if (AgeScanMask != 0u)
	{
		for (uint32 Index = 1; Index < MaxRequestSlots && Index < static_cast<uint32>(BufferAges.Num()); ++Index)
		{
			const uint32 Bit = (1u << Index);
			if ((AgeScanMask & Bit) == 0u)
			{
				continue;
			}
			if ((DiscreteBufferedMask & Bit) != 0u)
			{
				BufferAges[Index] += SafeDelta;
				if (MaxBufferHoldSeconds > 0.f && BufferAges[Index] > MaxBufferHoldSeconds)
				{
					BufferedMask &= ~Bit;
					BufferAges[Index] = 0.f;
					ActiveBufferAgeMask &= ~Bit;
				}
				else
				{
					ActiveBufferAgeMask |= Bit;
				}
			}
			else
			{
				BufferAges[Index] = 0.f;
				ActiveBufferAgeMask &= ~Bit;
			}
		}
	}

	// 6. 第一道门控：仅在 AllowLatch 开放的位允许将上升沿锁存入 BufferedMask（重新按键刷新驻留计时）。
	const uint32 NewlyLatchedMask = (PressedEdgeMask & AllowLatchMask);
	if (NewlyLatchedMask != 0u)
	{
		BufferedMask |= NewlyLatchedMask;
		const uint32 NewlyLatchedDiscreteMask = NewlyLatchedMask & ~MoveCancelBit;
		if (NewlyLatchedDiscreteMask != 0u)
		{
			for (uint32 Index = 1; Index < MaxRequestSlots && Index < static_cast<uint32>(BufferAges.Num()); ++Index)
			{
				const uint32 Bit = (1u << Index);
				if ((NewlyLatchedDiscreteMask & Bit) != 0u)
				{
					BufferAges[Index] = 0.f;
					ActiveBufferAgeMask |= Bit;
				}
			}
		}
	}

	// 7. 第二道门控：仅当 AllowEmit 同步放行时，将锁存缓冲转化为本帧活跃仲裁请求。
	ActiveRequestMask = (BufferedMask & AllowEmitMask);
}

void UActionRequestComponent::FinalizeFrame()
{
	PrevRawInputMask = RawInputMask;
	OneShotRequestMask &= ~SampledOneShotMask;
	SampledOneShotMask = 0u;
	// 只要实体按键已经松开，防连发屏蔽自动清除。
	SuppressMask &= RawInputMask;
}

void UActionRequestComponent::NotifyActionPressed(ECombatActionRequest Request)
{
	const uint32 Bit = CombatFSMHelpers::ToActionMask(Request);
	if (Bit == 0u)
	{
		return;
	}

	const bool bWasHeld = (RawInputMask & Bit) != 0u;
	RawInputMask |= Bit;
	if (!bWasHeld && (SuppressMask & Bit) == 0u)
	{
		OneShotRequestMask |= Bit;
	}
}

void UActionRequestComponent::NotifyActionReleased(ECombatActionRequest Request)
{
	const uint32 Bit = CombatFSMHelpers::ToActionMask(Request);
	if (Bit == 0u)
	{
		return;
	}

	RawInputMask &= ~Bit;
}

void UActionRequestComponent::SetActionHeld(ECombatActionRequest Request, bool bHeld)
{
	if (bHeld)
	{
		NotifyActionPressed(Request);
	}
	else
	{
		NotifyActionReleased(Request);
	}
}

void UActionRequestComponent::SubmitAIActionRequest(ECombatActionRequest Request)
{
	const uint32 Bit = CombatFSMHelpers::ToActionMask(Request);
	if (Bit == 0u)
	{
		return;
	}

	OneShotRequestMask |= Bit;
}

void UActionRequestComponent::SetMovementInputVector(const FVector2D& InMovementVector)
{
	CachedMovementInput = InMovementVector;
}

void UActionRequestComponent::ConsumeRequest(ECombatActionRequest Request)
{
	const uint32 Bit = CombatFSMHelpers::ToActionMask(Request);
	if (Bit == 0u)
	{
		return;
	}

	ActiveRequestMask &= ~Bit;
	BufferedMask &= ~Bit;
	ActiveBufferAgeMask &= ~Bit;
	const uint32 SlotIndex = static_cast<uint32>(Request);
	if (SlotIndex < static_cast<uint32>(BufferAges.Num()))
	{
		BufferAges[SlotIndex] = 0.f;
	}
	// 仅在仍按住该键时施加防连发屏蔽（帧末将与 RawInputMask 求交）。
	SuppressMask |= (RawInputMask & Bit);
	RequestReset();
}

void UActionRequestComponent::RejectRequest(ECombatActionRequest Request, EActionRejectReason Reason)
{
	const uint32 Bit = CombatFSMHelpers::ToActionMask(Request);
	if (Bit == 0u)
	{
		return;
	}

	ActiveRequestMask &= ~Bit;
	if (Reason == EActionRejectReason::ResourceOrStateBlocked)
	{
		// 耐力耗尽/被控制等硬拒绝必须销毁缓冲，避免回精瞬间角色自行出招。
		BufferedMask &= ~Bit;
		ActiveBufferAgeMask &= ~Bit;
		const uint32 SlotIndex = static_cast<uint32>(Request);
		if (SlotIndex < static_cast<uint32>(BufferAges.Num()))
		{
			BufferAges[SlotIndex] = 0.f;
		}
	}
}

void UActionRequestComponent::ClearAllBuffers(bool bSuppressHeldInputs)
{
	BufferedMask = 0u;
	ActiveRequestMask = 0u;
	OneShotRequestMask = 0u;
	SampledOneShotMask = 0u;
	ActiveBufferAgeMask = 0u;
	for (int32 Index = 0; Index < BufferAges.Num(); ++Index)
	{
		BufferAges[Index] = 0.f;
	}
	bPendingReset = false;
	if (bSuppressHeldInputs)
	{
		// 被打断时屏蔽当前仍然按住的攻防动作，防止松手前误触发补招；架势(L2)或移动不在此限。
		SuppressMask |= (RawInputMask & ~CombatFSMHelpers::ToActionMask(ECombatActionRequest::Stance));
	}
}

float UActionRequestComponent::GetActionHoldDuration(ECombatActionRequest Request) const
{
	const uint32 Index = static_cast<uint32>(Request);
	return (Index > 0u && Index < static_cast<uint32>(HoldDurations.Num()))
		? HoldDurations[Index]
		: 0.f;
}
