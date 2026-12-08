#include "MontageNotifyOrganizerLibrary.h"

#include "Animation/AnimMontage.h"
#include "Animation/AnimNotifies/AnimNotify.h"
#include "Animation/AnimNotifies/AnimNotifyState.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "Combat/Animation/ANS_CombatWindow.h"
#include "Combat/Animation/ANS_ComboWindow.h"
#include "Combat/Animation/ANS_MeleeWeaponDetection.h"
#include "Combat/Animation/AN_ApplyBuff.h"
#include "Combat/Animation/AN_CombatTrace.h"
#include "Combat/Animation/AN_ExecutionHit.h"
#include "Combat/Animation/AN_UsePotion.h"
#include "Core/EscapeGameplayTags.h"
#include "EditorAssetLibrary.h"
#include "UObject/Package.h"

namespace
{
	enum class EMontageNotifyTrackGroup : uint8
	{
		HitDetection = 0,
		InvincibleAndParry = 1,
		ComboWindow = 2,
		DodgeCancel = 3,
		MoveCancel = 4,
		ConsumableAndBuff = 5,
		Other = 6,
		Count
	};

	struct FNotifyGroupStyle
	{
		const TCHAR* TrackBaseName;
		FColor Color;
	};

	const FNotifyGroupStyle& GetGroupStyle(EMontageNotifyTrackGroup Group)
	{
		static const FNotifyGroupStyle Styles[] = {
			{ TEXT("判定检测"), FColor(235, 85, 85, 255) },
			{ TEXT("无敌与弹反"), FColor(85, 175, 245, 255) },
			{ TEXT("连段窗口"), FColor(245, 195, 75, 255) },
			{ TEXT("闪避取消"), FColor(95, 210, 125, 255) },
			{ TEXT("移动取消"), FColor(85, 215, 215, 255) },
			{ TEXT("道具与增益"), FColor(185, 125, 245, 255) },
			{ TEXT("其他通知"), FColor(190, 190, 190, 255) }
		};
		const int32 Index = FMath::Clamp(static_cast<int32>(Group), 0, UE_ARRAY_COUNT(Styles) - 1);
		return Styles[Index];
	}

	EMontageNotifyTrackGroup ClassifyNotifyEvent(const FAnimNotifyEvent& Event)
	{
		if (const UANS_MeleeWeaponDetection* MeleeWindow = Cast<UANS_MeleeWeaponDetection>(Event.NotifyStateClass))
		{
			(void)MeleeWindow;
			return EMontageNotifyTrackGroup::HitDetection;
		}
		if (const UANS_ComboWindow* ComboWindow = Cast<UANS_ComboWindow>(Event.NotifyStateClass))
		{
			(void)ComboWindow;
			return EMontageNotifyTrackGroup::ComboWindow;
		}
		if (const UANS_CombatWindow* CombatWindow = Cast<UANS_CombatWindow>(Event.NotifyStateClass))
		{
			const FGameplayTag& Tag = CombatWindow->WindowTag;
			if (Tag == EscapeGameplayTags::Window_Combat_AttackTrace ||
				Tag == EscapeGameplayTags::Window_Combat_MeleeDetection ||
				Tag == EscapeGameplayTags::Window_Combat_Execution)
			{
				return EMontageNotifyTrackGroup::HitDetection;
			}
			if (Tag == EscapeGameplayTags::Window_Combat_DodgeIFrame ||
				Tag == EscapeGameplayTags::Window_Combat_Parry ||
				Tag == EscapeGameplayTags::Window_Combat_SuperArmor)
			{
				return EMontageNotifyTrackGroup::InvincibleAndParry;
			}
			if (Tag == EscapeGameplayTags::Window_Combat_Combo ||
				Tag == EscapeGameplayTags::Window_Combat_InputLatch ||
				Tag == EscapeGameplayTags::Window_AI_ComboBranch)
			{
				return EMontageNotifyTrackGroup::ComboWindow;
			}
			if (Tag == EscapeGameplayTags::Window_Combat_DodgeCancel)
			{
				return EMontageNotifyTrackGroup::DodgeCancel;
			}
			if (Tag == EscapeGameplayTags::Window_Combat_MoveCancel)
			{
				return EMontageNotifyTrackGroup::MoveCancel;
			}
			return EMontageNotifyTrackGroup::Other;
		}
		if (Cast<UAN_CombatTrace>(Event.Notify) || Cast<UAN_ExecutionHit>(Event.Notify))
		{
			return EMontageNotifyTrackGroup::HitDetection;
		}
		if (Cast<UAN_UsePotion>(Event.Notify) || Cast<UAN_ApplyBuff>(Event.Notify))
		{
			return EMontageNotifyTrackGroup::ConsumableAndBuff;
		}
		return EMontageNotifyTrackGroup::Other;
	}

	FName ResolveLocalizedNotifyName(const FAnimNotifyEvent& Event)
	{
		if (Event.NotifyStateClass)
		{
			const FString DisplayName = Event.NotifyStateClass->GetNotifyName();
			if (!DisplayName.IsEmpty())
			{
				return FName(*DisplayName);
			}
		}
		if (Event.Notify)
		{
			const FString DisplayName = Event.Notify->GetNotifyName();
			if (!DisplayName.IsEmpty())
			{
				return FName(*DisplayName);
			}
		}
		return Event.NotifyName;
	}

	struct FAssignedInterval
	{
		float Start = 0.f;
		float End = 0.f;
	};

	bool OverlapsAny(const TArray<FAssignedInterval>& Intervals, float Start, float End)
	{
		constexpr float OverlapTolerance = 0.005f;
		for (const FAssignedInterval& Existing : Intervals)
		{
			if (Start < Existing.End - OverlapTolerance && End > Existing.Start + OverlapTolerance)
			{
				return true;
			}
		}
		return false;
	}
}

bool UMontageNotifyOrganizerLibrary::OrganizeMontageNotifyTracks(UAnimMontage* Montage, bool bMarkDirty)
{
	if (!Montage)
	{
		return false;
	}

	// 无任何通知且仅保留单条默认轨道的蒙太奇（如纯受击/倒地蒙太奇）无需触碰，避免无意义脏资产。
	if (Montage->Notifies.IsEmpty())
	{
		if (Montage->AnimNotifyTracks.Num() <= 1)
		{
			return false;
		}
		Montage->Modify();
		Montage->AnimNotifyTracks.SetNum(1);
		Montage->AnimNotifyTracks[0].TrackName = FName(TEXT("通知轨道"));
		Montage->AnimNotifyTracks[0].Notifies.Reset();
		Montage->AnimNotifyTracks[0].SyncMarkers.Reset();
		Montage->RefreshCacheData();
		if (bMarkDirty)
		{
			Montage->MarkPackageDirty();
		}
		return true;
	}

	struct FNotifyPlan
	{
		int32 OriginalIndex = INDEX_NONE;
		EMontageNotifyTrackGroup Group = EMontageNotifyTrackGroup::Other;
		float StartTime = 0.f;
		float EndTime = 0.f;
		FName TargetNotifyName = NAME_None;
		FColor TargetColor = FColor::White;
		int32 AssignedTrackIndex = 0;
	};

	TArray<FNotifyPlan> Plans;
	Plans.Reserve(Montage->Notifies.Num());
	for (int32 Index = 0; Index < Montage->Notifies.Num(); ++Index)
	{
		const FAnimNotifyEvent& Event = Montage->Notifies[Index];
		FNotifyPlan Plan;
		Plan.OriginalIndex = Index;
		Plan.Group = ClassifyNotifyEvent(Event);
		Plan.StartTime = Event.GetTriggerTime();
		const float Duration = Event.NotifyStateClass ? FMath::Max(0.f, Event.GetDuration()) : 0.05f;
		Plan.EndTime = Plan.StartTime + Duration;
		Plan.TargetNotifyName = ResolveLocalizedNotifyName(Event);
		Plan.TargetColor = GetGroupStyle(Plan.Group).Color;
		Plans.Add(Plan);
	}

	// 先按语义分组固定顺序，再按起播时间排序，保证不同蒙太奇的轨道从上到下布局完全一致。
	Plans.Sort([](const FNotifyPlan& A, const FNotifyPlan& B)
	{
		if (A.Group != B.Group)
		{
			return static_cast<uint8>(A.Group) < static_cast<uint8>(B.Group);
		}
		if (!FMath::IsNearlyEqual(A.StartTime, B.StartTime))
		{
			return A.StartTime < B.StartTime;
		}
		return A.OriginalIndex < B.OriginalIndex;
	});

	struct FPlannedTrack
	{
		EMontageNotifyTrackGroup Group = EMontageNotifyTrackGroup::Other;
		int32 SubIndex = 0;
		FName TrackName = NAME_None;
		FLinearColor TrackColor = FLinearColor::White;
		TArray<FAssignedInterval> Intervals;
	};

	TArray<FPlannedTrack> PlannedTracks;
	for (FNotifyPlan& Plan : Plans)
	{
		int32 TargetTrackIndex = INDEX_NONE;
		int32 ExistingGroupTrackCount = 0;
		for (int32 TrackIdx = 0; TrackIdx < PlannedTracks.Num(); ++TrackIdx)
		{
			if (PlannedTracks[TrackIdx].Group != Plan.Group)
			{
				continue;
			}
			++ExistingGroupTrackCount;
			if (!OverlapsAny(PlannedTracks[TrackIdx].Intervals, Plan.StartTime, Plan.EndTime))
			{
				TargetTrackIndex = TrackIdx;
				break;
			}
		}

		if (TargetTrackIndex == INDEX_NONE)
		{
			const FNotifyGroupStyle& Style = GetGroupStyle(Plan.Group);
			FPlannedTrack NewTrack;
			NewTrack.Group = Plan.Group;
			NewTrack.SubIndex = ExistingGroupTrackCount;
			NewTrack.TrackName = ExistingGroupTrackCount == 0
				? FName(Style.TrackBaseName)
				: FName(*FString::Printf(TEXT("%s %d"), Style.TrackBaseName, ExistingGroupTrackCount + 1));
			NewTrack.TrackColor = FLinearColor(Style.Color);
			TargetTrackIndex = PlannedTracks.Add(MoveTemp(NewTrack));
		}

		Plan.AssignedTrackIndex = TargetTrackIndex;
		PlannedTracks[TargetTrackIndex].Intervals.Add(FAssignedInterval{ Plan.StartTime, Plan.EndTime });
	}

	// 检查是否确实存在轨道数量、名称、索引、NotifyName 或配色差异，避免幂等重复整理产生多余脏包。
	bool bChanged = (Montage->AnimNotifyTracks.Num() != PlannedTracks.Num());
	if (!bChanged)
	{
		for (int32 TrackIdx = 0; TrackIdx < PlannedTracks.Num(); ++TrackIdx)
		{
			if (Montage->AnimNotifyTracks[TrackIdx].TrackName != PlannedTracks[TrackIdx].TrackName)
			{
				bChanged = true;
				break;
			}
		}
	}
	if (!bChanged)
	{
		for (const FNotifyPlan& Plan : Plans)
		{
			const FAnimNotifyEvent& Event = Montage->Notifies[Plan.OriginalIndex];
			if (Event.TrackIndex != Plan.AssignedTrackIndex ||
				Event.NotifyName != Plan.TargetNotifyName ||
				Event.NotifyColor != Plan.TargetColor)
			{
				bChanged = true;
				break;
			}
		}
	}

	if (!bChanged)
	{
		return false;
	}

	Montage->Modify();

	// 同步重建 AnimNotifyTracks 并按语义与时间重排 Notifies 槽位引用。
	Montage->AnimNotifyTracks.Reset(PlannedTracks.Num());
	for (const FPlannedTrack& Planned : PlannedTracks)
	{
		FAnimNotifyTrack& NewTrack = Montage->AnimNotifyTracks.AddDefaulted_GetRef();
		NewTrack.TrackName = Planned.TrackName;
		NewTrack.TrackColor = Planned.TrackColor;
	}

	for (const FNotifyPlan& Plan : Plans)
	{
		FAnimNotifyEvent& Event = Montage->Notifies[Plan.OriginalIndex];
		Event.TrackIndex = Plan.AssignedTrackIndex;
		Event.NotifyName = Plan.TargetNotifyName;
		Event.NotifyColor = Plan.TargetColor;
		if (Event.NotifyStateClass)
		{
			Event.NotifyStateClass->NotifyColor = Plan.TargetColor;
		}
		if (Event.Notify)
		{
			Event.Notify->NotifyColor = Plan.TargetColor;
		}
		Montage->AnimNotifyTracks[Plan.AssignedTrackIndex].Notifies.Add(&Event);
	}

	Montage->RefreshCacheData();
	if (bMarkDirty)
	{
		Montage->MarkPackageDirty();
	}
	return true;
}

FString UMontageNotifyOrganizerLibrary::OrganizeMontagesInDirectory(
	const FString& DirectoryPath,
	bool bRecursive,
	bool bSaveModified)
{
	FAssetRegistryModule& AssetRegistryModule = FModuleManager::LoadModuleChecked<FAssetRegistryModule>(TEXT("AssetRegistry"));
	FARFilter Filter;
	Filter.PackagePaths.Add(FName(*DirectoryPath));
	Filter.bRecursivePaths = bRecursive;
	Filter.ClassPaths.Add(UAnimMontage::StaticClass()->GetClassPathName());

	TArray<FAssetData> Assets;
	AssetRegistryModule.Get().GetAssets(Filter, Assets);
	Assets.Sort([](const FAssetData& A, const FAssetData& B)
	{
		return A.PackageName.LexicalLess(B.PackageName);
	});

	int32 ScannedCount = 0;
	int32 ModifiedCount = 0;
	int32 SavedCount = 0;
	TArray<FString> ModifiedNames;

	for (const FAssetData& AssetData : Assets)
	{
		UAnimMontage* Montage = Cast<UAnimMontage>(AssetData.GetAsset());
		if (!Montage)
		{
			continue;
		}
		++ScannedCount;
		if (OrganizeMontageNotifyTracks(Montage, true))
		{
			++ModifiedCount;
			const FString AssetPath = AssetData.PackageName.ToString();
			ModifiedNames.Add(AssetData.AssetName.ToString());
			if (bSaveModified && UEditorAssetLibrary::SaveAsset(AssetPath, false))
			{
				++SavedCount;
			}
		}
	}

	return FString::Printf(
		TEXT("目录=%s 扫描=%d 整理修改=%d 保存=%d 修改列表=[%s]"),
		*DirectoryPath,
		ScannedCount,
		ModifiedCount,
		SavedCount,
		*FString::Join(ModifiedNames, TEXT(", ")));
}
