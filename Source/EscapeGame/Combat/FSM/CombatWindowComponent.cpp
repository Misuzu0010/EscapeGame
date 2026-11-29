#include "Combat/FSM/CombatWindowComponent.h"

#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Combat/Attack/EscapeAttackRuntimeComponent.h"
#include "Combat/GAS/EscapeAbilitySystemComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Core/EscapeGameplayTags.h"

namespace
{
	/** 检查条目的 WindowTag 是否仍有至少一条其它活跃记录（用于引用计数去重）。 */
	bool HasOtherEntryWithTag(const TArray<FActiveCombatWindowEntry>& Entries, const FGameplayTag& WindowTag, int32 ExcludedIndex)
	{
		for (int32 Index = 0; Index < Entries.Num(); ++Index)
		{
			if (Index != ExcludedIndex && Entries[Index].WindowTag == WindowTag)
			{
				return true;
			}
		}
		return false;
	}
}

UCombatWindowComponent::UCombatWindowComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.TickGroup = TG_PrePhysics;
}

void UCombatWindowComponent::SetManagedByArbiter(bool bInManaged)
{
	bManagedByArbiter = bInManaged;
	SetComponentTickEnabled(!bManagedByArbiter);
}

void UCombatWindowComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	if (!bManagedByArbiter)
	{
		RefreshAndPruneWindows(DeltaTime);
	}
}

void UCombatWindowComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	ForceCloseAllWindows(true);
	Super::EndPlay(EndPlayReason);
}

void UCombatWindowComponent::PulseWindow(
	const FGameplayTag& WindowTag,
	int32 MontageInstanceId,
	USkeletalMeshComponent* SourceMesh,
	UAnimSequenceBase* Animation,
	bool bAllowSyntheticHeartbeat)
{
	if (!WindowTag.IsValid())
	{
		return;
	}

	float CurrentPosition = -1.f;
	if (MontageInstanceId != INDEX_NONE && IsValid(SourceMesh))
	{
		if (UAnimInstance* AnimInstance = SourceMesh->GetAnimInstance())
		{
			if (FAnimMontageInstance* Instance = AnimInstance->GetMontageInstanceForID(MontageInstanceId))
			{
				if (!Instance->IsActive())
				{
					return;
				}
				CurrentPosition = Instance->GetPosition();
			}
			else
			{
				// 来源 Montage 实例已不存在时拒绝打开或续脉，防止跨动作残留。
				return;
			}
		}
	}

	// 若已存在同 WindowTag + 同 MontageInstanceId 的条目，则原地刷新心跳并重置漏脉计数。
	for (FActiveCombatWindowEntry& Entry : ActiveWindows)
	{
		if (Entry.WindowTag == WindowTag && Entry.MontageInstanceId == MontageInstanceId)
		{
			Entry.SourceMesh = SourceMesh;
			Entry.SourceAnimation = Animation;
			Entry.PulsedEpoch = CurrentHeartbeatEpoch;
			Entry.SecondsSinceLastPulse = 0.f;
			Entry.LastKnownMontagePosition = CurrentPosition;
			Entry.MissedPulseAdvanceCount = 0;
			Entry.bAllowSyntheticHeartbeat = Entry.bAllowSyntheticHeartbeat || bAllowSyntheticHeartbeat;
			return;
		}
	}

	const bool bAlreadyOpen = IsWindowOpen(WindowTag);

	FActiveCombatWindowEntry NewEntry;
	NewEntry.WindowTag = WindowTag;
	NewEntry.MontageInstanceId = MontageInstanceId;
	NewEntry.SourceMesh = SourceMesh;
	NewEntry.SourceAnimation = Animation;
	NewEntry.PulsedEpoch = CurrentHeartbeatEpoch;
	NewEntry.SecondsSinceLastPulse = 0.f;
	NewEntry.LastKnownMontagePosition = CurrentPosition;
	NewEntry.MissedPulseAdvanceCount = 0;
	NewEntry.bAllowSyntheticHeartbeat = bAllowSyntheticHeartbeat;
	ActiveWindows.Add(NewEntry);

	if (!bAlreadyOpen)
	{
		DispatchWindowOpened(NewEntry);
	}
}

void UCombatWindowComponent::EndWindowExplicit(const FGameplayTag& WindowTag, int32 MontageInstanceId)
{
	if (!WindowTag.IsValid())
	{
		return;
	}

	for (int32 Index = ActiveWindows.Num() - 1; Index >= 0; --Index)
	{
		const FActiveCombatWindowEntry& Entry = ActiveWindows[Index];
		if (Entry.WindowTag != WindowTag)
		{
			continue;
		}

		// 若指定了真实 MontageInstanceId，严格禁止非同源实例或旧动画误关新窗口。
		if (MontageInstanceId != INDEX_NONE && Entry.MontageInstanceId != MontageInstanceId)
		{
			continue;
		}

		const FActiveCombatWindowEntry RemovedEntry = Entry;
		const bool bWasLastForTag = !HasOtherEntryWithTag(ActiveWindows, RemovedEntry.WindowTag, Index);
		ActiveWindows.RemoveAtSwap(Index);
		if (bWasLastForTag)
		{
			DispatchWindowClosed(RemovedEntry);
		}
	}
}

void UCombatWindowComponent::ForceCloseAllWindows(bool bEndAttackRuntime)
{
	if (ActiveWindows.Num() > 0)
	{
		TArray<FActiveCombatWindowEntry> RemovedEntries = MoveTemp(ActiveWindows);
		ActiveWindows.Reset();

		TSet<FGameplayTag> ClosedTags;
		for (const FActiveCombatWindowEntry& Entry : RemovedEntries)
		{
			if (!ClosedTags.Contains(Entry.WindowTag))
			{
				ClosedTags.Add(Entry.WindowTag);
				DispatchWindowClosed(Entry);
			}
		}
	}

	if (bEndAttackRuntime)
	{
		if (AActor* Owner = GetOwner())
		{
			if (UEscapeAttackRuntimeComponent* AttackRuntime = Owner->FindComponentByClass<UEscapeAttackRuntimeComponent>())
			{
				AttackRuntime->EndAllAttacks();
			}
		}
	}
}

void UCombatWindowComponent::ForceCloseWindowsForMontage(int32 MontageInstanceId)
{
	if (MontageInstanceId == INDEX_NONE)
	{
		return;
	}

	for (int32 Index = ActiveWindows.Num() - 1; Index >= 0; --Index)
	{
		if (ActiveWindows[Index].MontageInstanceId == MontageInstanceId)
		{
			const FActiveCombatWindowEntry RemovedEntry = ActiveWindows[Index];
			const bool bWasLastForTag = !HasOtherEntryWithTag(ActiveWindows, RemovedEntry.WindowTag, Index);
			ActiveWindows.RemoveAtSwap(Index);
			if (bWasLastForTag)
			{
				DispatchWindowClosed(RemovedEntry);
			}
		}
	}
}

void UCombatWindowComponent::RefreshAndPruneWindows(float DeltaTime)
{
	const float SafeDelta = FMath::Max(0.f, DeltaTime);

	for (int32 Index = ActiveWindows.Num() - 1; Index >= 0; --Index)
	{
		FActiveCombatWindowEntry& Entry = ActiveWindows[Index];
		Entry.SecondsSinceLastPulse += SafeDelta;

		bool bShouldRemove = false;
		if (Entry.bAllowSyntheticHeartbeat)
		{
			if (Entry.PulsedEpoch < CurrentHeartbeatEpoch)
			{
				// 合成测试心跳未在本纪元续脉，立即回收。
				bShouldRemove = true;
			}
		}
		else if (Entry.MontageInstanceId != INDEX_NONE)
		{
			bool bIsValidInstance = true;
			const bool bMontageAdvanced = EvaluateEntryValidity(Entry, bIsValidInstance);
			if (!bIsValidInstance)
			{
				// 来源 Montage 已停播、被打断或被切换，窗口立即消亡。
				bShouldRemove = true;
			}
			else if (bMontageAdvanced && Entry.PulsedEpoch < CurrentHeartbeatEpoch)
			{
				// 动画播放位置在前进但 NotifyTick 连续缺脉，说明已越过通知区间或被跳切。
				++Entry.MissedPulseAdvanceCount;
				if (Entry.MissedPulseAdvanceCount >= 2)
				{
					bShouldRemove = true;
				}
			}
		}

		if (bShouldRemove)
		{
			const FActiveCombatWindowEntry RemovedEntry = Entry;
			const bool bWasLastForTag = !HasOtherEntryWithTag(ActiveWindows, RemovedEntry.WindowTag, Index);
			ActiveWindows.RemoveAtSwap(Index);
			if (bWasLastForTag)
			{
				DispatchWindowClosed(RemovedEntry);
			}
		}
	}

	++CurrentHeartbeatEpoch;
}

bool UCombatWindowComponent::IsWindowOpen(const FGameplayTag& WindowTag) const
{
	if (!WindowTag.IsValid())
	{
		return false;
	}

	for (const FActiveCombatWindowEntry& Entry : ActiveWindows)
	{
		if (Entry.WindowTag == WindowTag)
		{
			return true;
		}
	}
	return false;
}

bool UCombatWindowComponent::IsWindowOpenForMontage(const FGameplayTag& WindowTag, int32 MontageInstanceId) const
{
	if (!WindowTag.IsValid())
	{
		return false;
	}

	for (const FActiveCombatWindowEntry& Entry : ActiveWindows)
	{
		if (Entry.WindowTag == WindowTag && Entry.MontageInstanceId == MontageInstanceId)
		{
			return true;
		}
	}
	return false;
}

FGameplayTagContainer UCombatWindowComponent::GetOpenWindowTags() const
{
	FGameplayTagContainer Result;
	for (const FActiveCombatWindowEntry& Entry : ActiveWindows)
	{
		Result.AddTag(Entry.WindowTag);
	}
	return Result;
}

bool UCombatWindowComponent::EvaluateEntryValidity(FActiveCombatWindowEntry& Entry, bool& bOutIsValid) const
{
	bOutIsValid = true;
	USkeletalMeshComponent* MeshComp = Entry.SourceMesh.Get();
	if (!IsValid(MeshComp))
	{
		bOutIsValid = false;
		return false;
	}

	UAnimInstance* AnimInstance = MeshComp->GetAnimInstance();
	if (!IsValid(AnimInstance))
	{
		bOutIsValid = false;
		return false;
	}

	FAnimMontageInstance* Instance = AnimInstance->GetMontageInstanceForID(Entry.MontageInstanceId);
	if (!Instance || !Instance->IsActive())
	{
		bOutIsValid = false;
		return false;
	}

	const float CurrentPosition = Instance->GetPosition();
	const bool bAdvanced = (Entry.LastKnownMontagePosition >= 0.f) &&
		!FMath::IsNearlyEqual(CurrentPosition, Entry.LastKnownMontagePosition, KINDA_SMALL_NUMBER);
	Entry.LastKnownMontagePosition = CurrentPosition;
	return bAdvanced;
}

void UCombatWindowComponent::DispatchWindowOpened(const FActiveCombatWindowEntry& Entry)
{
	OnCombatWindowOpened.Broadcast(Entry.WindowTag);

	AActor* Owner = GetOwner();
	if (!IsValid(Owner))
	{
		return;
	}

	if (UEscapeAbilitySystemComponent* ASC = Owner->FindComponentByClass<UEscapeAbilitySystemComponent>())
	{
		ASC->BeginCombatWindow(Entry.WindowTag);

		if (Entry.WindowTag == EscapeGameplayTags::Window_Combat_Combo)
		{
			if (IsValid(Entry.SourceMesh.Get()) && Entry.SourceAnimation.IsValid() && Entry.MontageInstanceId != INDEX_NONE)
			{
				ASC->NotifyComboWindowBegin(
					Entry.SourceMesh.Get(), Entry.SourceAnimation.Get(), Entry.MontageInstanceId);
			}
		}
		else if (Entry.WindowTag == EscapeGameplayTags::Window_Combat_MeleeDetection)
		{
			if (IsValid(Entry.SourceMesh.Get()) && Entry.SourceAnimation.IsValid() && Entry.MontageInstanceId != INDEX_NONE)
			{
				ASC->NotifyMeleeDetectionBegin(
					Entry.SourceMesh.Get(), Entry.SourceAnimation.Get(), Entry.MontageInstanceId);
			}
		}
	}
}

void UCombatWindowComponent::DispatchWindowClosed(const FActiveCombatWindowEntry& Entry)
{
	OnCombatWindowClosed.Broadcast(Entry.WindowTag);

	AActor* Owner = GetOwner();
	if (!IsValid(Owner))
	{
		return;
	}

	if (UEscapeAbilitySystemComponent* ASC = Owner->FindComponentByClass<UEscapeAbilitySystemComponent>())
	{
		if (Entry.WindowTag == EscapeGameplayTags::Window_Combat_Combo)
		{
			if (IsValid(Entry.SourceMesh.Get()) && Entry.SourceAnimation.IsValid() && Entry.MontageInstanceId != INDEX_NONE)
			{
				ASC->NotifyComboWindowEnd(
					Entry.SourceMesh.Get(), Entry.SourceAnimation.Get(), Entry.MontageInstanceId);
			}
		}
		else if (Entry.WindowTag == EscapeGameplayTags::Window_Combat_MeleeDetection)
		{
			if (IsValid(Entry.SourceMesh.Get()) && Entry.SourceAnimation.IsValid() && Entry.MontageInstanceId != INDEX_NONE)
			{
				ASC->NotifyMeleeDetectionEnd(
					Entry.SourceMesh.Get(), Entry.SourceAnimation.Get(), Entry.MontageInstanceId);
			}
			else if (UEscapeAttackRuntimeComponent* AttackRuntime = Owner->FindComponentByClass<UEscapeAttackRuntimeComponent>())
			{
				// 非具名 Montage 或强制清空时兜底终止残余攻击轨。
				AttackRuntime->EndAllAttacks();
			}
		}

		ASC->EndCombatWindow(Entry.WindowTag);
	}
}
