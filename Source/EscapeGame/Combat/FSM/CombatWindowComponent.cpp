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

void UCombatWindowComponent::OnRegister()
{
	Super::OnRegister();
	CacheOwnerComponents();
}

void UCombatWindowComponent::BeginPlay()
{
	Super::BeginPlay();
	CacheOwnerComponents();
}

void UCombatWindowComponent::CacheOwnerComponents()
{
	AActor* Owner = GetOwner();
	if (!IsValid(Owner))
	{
		return;
	}

	CachedASC = Owner->FindComponentByClass<UEscapeAbilitySystemComponent>();
	CachedAttackRuntimeComp = Owner->FindComponentByClass<UEscapeAttackRuntimeComponent>();
	bOwnerComponentsCached = true;
}

UEscapeAbilitySystemComponent* UCombatWindowComponent::ResolveOwnerASC()
{
	if (!bOwnerComponentsCached)
	{
		CacheOwnerComponents();
	}
	else if (!CachedASC.IsValid())
	{
		if (AActor* Owner = GetOwner(); IsValid(Owner))
		{
			CachedASC = Owner->FindComponentByClass<UEscapeAbilitySystemComponent>();
		}
	}
	return CachedASC.Get();
}

UEscapeAttackRuntimeComponent* UCombatWindowComponent::ResolveOwnerAttackRuntime()
{
	if (!bOwnerComponentsCached)
	{
		CacheOwnerComponents();
	}
	return CachedAttackRuntimeComp.Get();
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
	bool bAllowSyntheticHeartbeat,
	FName ChannelName)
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

	// 若已存在同 WindowTag + 同 MontageInstanceId + 同 ChannelName 的条目，则原地刷新心跳并重置漏脉计数。
	for (FActiveCombatWindowEntry& Entry : ActiveWindows)
	{
		if (Entry.WindowTag == WindowTag && Entry.MontageInstanceId == MontageInstanceId && Entry.ChannelName == ChannelName)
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
	NewEntry.ChannelName = ChannelName;
	NewEntry.SourceMesh = SourceMesh;
	NewEntry.SourceAnimation = Animation;
	NewEntry.PulsedEpoch = CurrentHeartbeatEpoch;
	NewEntry.SecondsSinceLastPulse = 0.f;
	NewEntry.LastKnownMontagePosition = CurrentPosition;
	NewEntry.MissedPulseAdvanceCount = 0;
	NewEntry.bAllowSyntheticHeartbeat = bAllowSyntheticHeartbeat;
	ActiveWindows.Add(NewEntry);

	// 聚合层：仅在 0 -> 1 首次打开该 WindowTag 时广播并同步 ASC Tag。
	if (!bAlreadyOpen)
	{
		DispatchTagWindowOpened(NewEntry.WindowTag);
	}
	else if (NewEntry.WindowTag == EscapeGameplayTags::Window_Combat_DodgeIFrame ||
			 NewEntry.WindowTag == EscapeGameplayTags::Window_Combat_Parry)
	{
		// Dodge->Roll 升级等跨蒙太奇重叠窗口场景下，新激活的能力仍需收到窗口开启通知，防止漏授无敌帧/弹反窗。
		if (UEscapeAbilitySystemComponent* ASC = ResolveOwnerASC())
		{
			ASC->BeginCombatWindow(NewEntry.WindowTag);
		}
	}
	// 实例层：每个独立 (MontageInstanceId, ChannelName) 新增条目均须派发，确保跨动画或同动画多部位重叠时不漏发 Begin。
	DispatchInstanceWindowOpened(NewEntry);
}

void UCombatWindowComponent::EndWindowExplicit(
	const FGameplayTag& WindowTag,
	int32 MontageInstanceId,
	FName ChannelName)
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

		// 若指定了真实 MontageInstanceId，按 (MontageInstanceId, ChannelName) 精确匹配，避免旧动画或其他部位误关。
		if (MontageInstanceId != INDEX_NONE)
		{
			if (Entry.MontageInstanceId != MontageInstanceId || Entry.ChannelName != ChannelName)
			{
				continue;
			}
		}
		else if (!ChannelName.IsNone() && Entry.ChannelName != ChannelName)
		{
			continue;
		}

		const FActiveCombatWindowEntry RemovedEntry = Entry;
		const bool bWasLastForTag = !HasOtherEntryWithTag(ActiveWindows, RemovedEntry.WindowTag, Index);
		ActiveWindows.RemoveAtSwap(Index);

		DispatchInstanceWindowClosed(RemovedEntry, bWasLastForTag);
		if (bWasLastForTag)
		{
			DispatchTagWindowClosed(RemovedEntry.WindowTag);
		}
	}
}

void UCombatWindowComponent::ForceCloseAllWindows(bool bEndAttackRuntime)
{
	bool bNeedsAttackRuntimeFallback = bEndAttackRuntime;
	if (ActiveWindows.Num() > 0)
	{
		TArray<FActiveCombatWindowEntry> RemovedEntries = MoveTemp(ActiveWindows);
		ActiveWindows.Reset();

		TSet<FGameplayTag> ClosedTags;
		for (const FActiveCombatWindowEntry& Entry : RemovedEntries)
		{
			if (Entry.WindowTag == EscapeGameplayTags::Window_Combat_MeleeDetection &&
				(!IsValid(Entry.SourceMesh.Get()) || !Entry.SourceAnimation.IsValid() || Entry.MontageInstanceId == INDEX_NONE))
			{
				bNeedsAttackRuntimeFallback = true;
			}
			// 统一交由函数尾部单次调用 EndAllAttacks()，避免逐条目重复关闭。
			DispatchInstanceWindowClosed(Entry, false);
			ClosedTags.Add(Entry.WindowTag);
		}
		for (const FGameplayTag& ClosedTag : ClosedTags)
		{
			DispatchTagWindowClosed(ClosedTag);
		}
	}

	if (bNeedsAttackRuntimeFallback)
	{
		if (UEscapeAttackRuntimeComponent* AttackRuntime = ResolveOwnerAttackRuntime())
		{
			AttackRuntime->EndAllAttacks();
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

			DispatchInstanceWindowClosed(RemovedEntry, bWasLastForTag);
			if (bWasLastForTag)
			{
				DispatchTagWindowClosed(RemovedEntry.WindowTag);
			}
		}
	}
}

void UCombatWindowComponent::RefreshAndPruneWindows(float DeltaTime)
{
	const float SafeDelta = FMath::Max(0.f, DeltaTime);
	const float SafeTimeout = FMath::Max(0.05f, StaleWindowTimeoutSeconds);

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
			else if (Entry.PulsedEpoch < CurrentHeartbeatEpoch)
			{
				if (bMontageAdvanced)
				{
					// 动画播放位置在前进但 NotifyTick 连续缺脉，说明已越过通知区间或被跳切。
					++Entry.MissedPulseAdvanceCount;
					if (Entry.MissedPulseAdvanceCount >= 2)
					{
						bShouldRemove = true;
					}
				}
				// 断脉超时兜底：即使 Montage 暂停或未推进，超过超时阈值无续脉仍自动回收防残留。
				if (!bShouldRemove && Entry.SecondsSinceLastPulse >= SafeTimeout)
				{
					bShouldRemove = true;
				}
			}
		}
		else if (Entry.PulsedEpoch < CurrentHeartbeatEpoch && Entry.SecondsSinceLastPulse >= SafeTimeout)
		{
			// 非 Montage 来源且未显式关闭的脉冲窗口，超过断脉超时阈值自动回收。
			bShouldRemove = true;
		}

		if (bShouldRemove)
		{
			const FActiveCombatWindowEntry RemovedEntry = Entry;
			const bool bWasLastForTag = !HasOtherEntryWithTag(ActiveWindows, RemovedEntry.WindowTag, Index);
			ActiveWindows.RemoveAtSwap(Index);

			DispatchInstanceWindowClosed(RemovedEntry, bWasLastForTag);
			if (bWasLastForTag)
			{
				DispatchTagWindowClosed(RemovedEntry.WindowTag);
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

bool UCombatWindowComponent::IsWindowOpenForMontageChannel(
	const FGameplayTag& WindowTag,
	int32 MontageInstanceId,
	FName ChannelName) const
{
	if (!WindowTag.IsValid())
	{
		return false;
	}

	for (const FActiveCombatWindowEntry& Entry : ActiveWindows)
	{
		if (Entry.WindowTag == WindowTag &&
			Entry.MontageInstanceId == MontageInstanceId &&
			Entry.ChannelName == ChannelName)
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

void UCombatWindowComponent::DispatchTagWindowOpened(const FGameplayTag& WindowTag)
{
	OnCombatWindowOpened.Broadcast(WindowTag);

	if (UEscapeAbilitySystemComponent* ASC = ResolveOwnerASC())
	{
		ASC->BeginCombatWindow(WindowTag);
	}
}

void UCombatWindowComponent::DispatchTagWindowClosed(const FGameplayTag& WindowTag)
{
	OnCombatWindowClosed.Broadcast(WindowTag);

	if (UEscapeAbilitySystemComponent* ASC = ResolveOwnerASC())
	{
		ASC->EndCombatWindow(WindowTag);
	}
}

void UCombatWindowComponent::DispatchInstanceWindowOpened(const FActiveCombatWindowEntry& Entry)
{
	UEscapeAbilitySystemComponent* ASC = ResolveOwnerASC();
	if (!ASC)
	{
		return;
	}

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
				Entry.SourceMesh.Get(), Entry.SourceAnimation.Get(), Entry.MontageInstanceId, Entry.ChannelName);
		}
	}
}

void UCombatWindowComponent::DispatchInstanceWindowClosed(
	const FActiveCombatWindowEntry& Entry, bool bAllowAttackRuntimeFallback)
{
	UEscapeAbilitySystemComponent* ASC = ResolveOwnerASC();
	if (Entry.WindowTag == EscapeGameplayTags::Window_Combat_Combo)
	{
		if (ASC && IsValid(Entry.SourceMesh.Get()) && Entry.SourceAnimation.IsValid() && Entry.MontageInstanceId != INDEX_NONE)
		{
			ASC->NotifyComboWindowEnd(
				Entry.SourceMesh.Get(), Entry.SourceAnimation.Get(), Entry.MontageInstanceId);
		}
	}
	else if (Entry.WindowTag == EscapeGameplayTags::Window_Combat_MeleeDetection)
	{
		if (ASC && IsValid(Entry.SourceMesh.Get()) && Entry.SourceAnimation.IsValid() && Entry.MontageInstanceId != INDEX_NONE)
		{
			ASC->NotifyMeleeDetectionEnd(
				Entry.SourceMesh.Get(), Entry.SourceAnimation.Get(), Entry.MontageInstanceId, Entry.ChannelName);
		}
		else if (bAllowAttackRuntimeFallback)
		{
			if (UEscapeAttackRuntimeComponent* AttackRuntime = ResolveOwnerAttackRuntime())
			{
				// 非具名 Montage 关闭时兜底终止残余攻击轨。
				AttackRuntime->EndAllAttacks();
			}
		}
	}
}
