#include "KnockDownMontageBuilderLibrary.h"

#include "Animation/AnimMontage.h"
#include "Animation/AnimSequence.h"
#include "Animation/AnimSequenceBase.h"
#include "Animation/Skeleton.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "AssetToolsModule.h"
#include "Character/EscapeGameCharacter.h"
#include "Combat/CombatReactionProfileDataAsset.h"
#include "EditorAssetLibrary.h"
#include "Engine/Blueprint.h"
#include "Engine/SkeletalMesh.h"
#include "Factories/AnimMontageFactory.h"
#include "IAssetTools.h"
#include "Kismet2/KismetEditorUtilities.h"
#include "Modules/ModuleManager.h"
#include "UObject/Package.h"

namespace
{
	const FName KnockDownStartSection(TEXT("Start"));
	const FName KnockDownLoopSection(TEXT("Loop"));
	const FName KnockDownEndSection(TEXT("End"));

	FAnimSegment MakeFullSequenceSegment(UAnimSequenceBase* Sequence, float StartPos)
	{
		FAnimSegment Segment;
		Segment.SetAnimReference(Sequence, true);
		Segment.StartPos = StartPos;
		Segment.AnimStartTime = 0.f;
		Segment.AnimEndTime = Sequence ? FMath::Max(0.f, Sequence->GetPlayLength()) : 0.f;
		Segment.AnimPlayRate = 1.f;
		Segment.LoopingCount = 1;
		return Segment;
	}

	FCompositeSection MakeLinkedSection(
		UAnimMontage* Montage,
		FName SectionName,
		FName NextSectionName,
		float StartPos,
		int32 SegmentIndex)
	{
		FCompositeSection Section;
		Section.SectionName = SectionName;
		Section.NextSectionName = NextSectionName;
		Section.SetTime(StartPos);
		Section.Link(Montage, StartPos, 0);
		Section.SetSegmentIndex(SegmentIndex);
		Section.Update();
		return Section;
	}
}

bool UKnockDownMontageBuilderLibrary::ConfigureUnifiedKnockDownMontage(
	UAnimMontage* Montage,
	UAnimSequenceBase* StartSequence,
	UAnimSequenceBase* LoopSequence,
	UAnimSequenceBase* EndSequence,
	FName SlotName,
	float BlendInTime,
	float BlendOutTime,
	bool bMarkDirty)
{
	if (!Montage || !StartSequence || !LoopSequence || !EndSequence)
	{
		UE_LOG(LogTemp, Error, TEXT("[KnockDownMontageBuilder] Montage 或 Start/Loop/End 动画序列为空。"));
		return false;
	}

	USkeleton* TargetSkeleton = StartSequence->GetSkeleton();
	if (!TargetSkeleton)
	{
		UE_LOG(LogTemp, Error, TEXT("[KnockDownMontageBuilder] StartSequence 缺少 Skeleton：%s"), *GetNameSafe(StartSequence));
		return false;
	}
	if ((LoopSequence->GetSkeleton() && LoopSequence->GetSkeleton() != TargetSkeleton) ||
		(EndSequence->GetSkeleton() && EndSequence->GetSkeleton() != TargetSkeleton))
	{
		UE_LOG(LogTemp, Error, TEXT("[KnockDownMontageBuilder] Start/Loop/End 动画骨架不一致。"));
		return false;
	}

	Montage->Modify();
	if (Montage->GetSkeleton() != TargetSkeleton)
	{
		Montage->SetSkeleton(TargetSkeleton);
	}

	const FName ResolvedSlotName = SlotName.IsNone() ? FName(TEXT("DefaultSlot")) : SlotName;
	Montage->SlotAnimTracks.Reset();
	FSlotAnimationTrack& SlotTrack = Montage->SlotAnimTracks.AddDefaulted_GetRef();
	SlotTrack.SlotName = ResolvedSlotName;

	float Cursor = 0.f;
	const FAnimSegment StartSegment = MakeFullSequenceSegment(StartSequence, Cursor);
	const float StartPos = Cursor;
	Cursor += StartSegment.GetLength();

	const FAnimSegment LoopSegment = MakeFullSequenceSegment(LoopSequence, Cursor);
	const float LoopPos = Cursor;
	Cursor += LoopSegment.GetLength();

	const FAnimSegment EndSegment = MakeFullSequenceSegment(EndSequence, Cursor);
	const float EndPos = Cursor;
	Cursor += EndSegment.GetLength();

	SlotTrack.AnimTrack.AnimSegments.Add(StartSegment);
	SlotTrack.AnimTrack.AnimSegments.Add(LoopSegment);
	SlotTrack.AnimTrack.AnimSegments.Add(EndSegment);

	// 先重算总时长，再将 Section 精准链接到对应段索引，避免被旧长度截断。
	const float TotalLength = Montage->CalculateSequenceLength();
	Montage->SetCompositeLength(TotalLength);

	Montage->CompositeSections.Reset();
	Montage->CompositeSections.Add(MakeLinkedSection(Montage, KnockDownStartSection, KnockDownLoopSection, StartPos, 0));
	Montage->CompositeSections.Add(MakeLinkedSection(Montage, KnockDownLoopSection, KnockDownLoopSection, LoopPos, 1));
	Montage->CompositeSections.Add(MakeLinkedSection(Montage, KnockDownEndSection, NAME_None, EndPos, 2));

	Montage->CompositeSections.Sort([](const FCompositeSection& A, const FCompositeSection& B)
	{
		return A.GetTime() < B.GetTime();
	});
	UAnimMontageFactory::EnsureStartingSection(Montage);

	Montage->BlendIn.SetBlendTime(FMath::Max(0.f, BlendInTime));
	Montage->BlendOut.SetBlendTime(FMath::Max(0.f, BlendOutTime));
	Montage->BlendOutTriggerTime = -1.f;
	Montage->bEnableAutoBlendOut = true;

	Montage->UpdateLinkableElements();
	Montage->RefreshCacheData();
	Montage->PostEditChange();

	if (bMarkDirty)
	{
		Montage->MarkPackageDirty();
	}

	return Montage->GetSectionIndex(KnockDownStartSection) != INDEX_NONE &&
		Montage->GetSectionIndex(KnockDownLoopSection) != INDEX_NONE &&
		Montage->GetSectionIndex(KnockDownEndSection) != INDEX_NONE;
}

UAnimMontage* UKnockDownMontageBuilderLibrary::CreateOrUpdateUnifiedKnockDownMontage(
	const FString& PackagePath,
	const FString& AssetName,
	const FString& StartSequencePath,
	const FString& LoopSequencePath,
	const FString& EndSequencePath,
	const FString& PreviewMeshPath,
	float BlendInTime,
	float BlendOutTime,
	bool bSaveAsset)
{
	if (PackagePath.IsEmpty() || AssetName.IsEmpty())
	{
		UE_LOG(LogTemp, Error, TEXT("[KnockDownMontageBuilder] PackagePath 或 AssetName 为空。"));
		return nullptr;
	}

	UAnimSequence* StartSeq = LoadObject<UAnimSequence>(nullptr, *StartSequencePath);
	UAnimSequence* LoopSeq = LoadObject<UAnimSequence>(nullptr, *LoopSequencePath);
	UAnimSequence* EndSeq = LoadObject<UAnimSequence>(nullptr, *EndSequencePath);
	if (!StartSeq || !LoopSeq || !EndSeq)
	{
		UE_LOG(LogTemp, Error, TEXT("[KnockDownMontageBuilder] 加载倒地源动画序列失败：Start=%s Loop=%s End=%s"),
			*StartSequencePath, *LoopSequencePath, *EndSequencePath);
		return nullptr;
	}

	const FString FullAssetPath = FString::Printf(TEXT("%s/%s.%s"), *PackagePath, *AssetName, *AssetName);
	UAnimMontage* Montage = LoadObject<UAnimMontage>(nullptr, *FullAssetPath);
	if (!Montage)
	{
		UAnimMontageFactory* Factory = NewObject<UAnimMontageFactory>();
		Factory->TargetSkeleton = StartSeq->GetSkeleton();
		Factory->SourceAnimation = StartSeq;

		IAssetTools& AssetTools = FModuleManager::LoadModuleChecked<FAssetToolsModule>(TEXT("AssetTools")).Get();
		Montage = Cast<UAnimMontage>(AssetTools.CreateAsset(AssetName, PackagePath, UAnimMontage::StaticClass(), Factory));
		if (!Montage)
		{
			UE_LOG(LogTemp, Error, TEXT("[KnockDownMontageBuilder] 创建 AnimMontage 失败：%s"), *FullAssetPath);
			return nullptr;
		}
		FAssetRegistryModule::AssetCreated(Montage);
	}

	if (!ConfigureUnifiedKnockDownMontage(
		Montage,
		StartSeq,
		LoopSeq,
		EndSeq,
		FName(TEXT("DefaultSlot")),
		BlendInTime,
		BlendOutTime,
		true))
	{
		return nullptr;
	}

	if (!PreviewMeshPath.IsEmpty())
	{
		if (USkeletalMesh* PreviewMesh = LoadObject<USkeletalMesh>(nullptr, *PreviewMeshPath))
		{
			Montage->SetPreviewMesh(PreviewMesh, true);
		}
	}

	if (bSaveAsset)
	{
		if (!UEditorAssetLibrary::SaveLoadedAsset(Montage, false))
		{
			UE_LOG(LogTemp, Error, TEXT("[KnockDownMontageBuilder] 保存 AnimMontage 失败：%s"), *Montage->GetPathName());
			return nullptr;
		}
	}

	UE_LOG(LogTemp, Display, TEXT("[KnockDownMontageBuilder] 已生成/更新整合倒地蒙太奇：%s（总长=%.3fs，Sections=%d）"),
		*Montage->GetPathName(), Montage->GetPlayLength(), Montage->CompositeSections.Num());
	return Montage;
}

bool UKnockDownMontageBuilderLibrary::BuildAndWireYunoKnockDownMontage(bool bSaveAssets)
{
	UAnimMontage* KnockDownMontage = CreateOrUpdateUnifiedKnockDownMontage(
		TEXT("/Game/ThirdPerson/AnimationAsset/Montages/Knock_Down"),
		TEXT("AM_KnockDown"),
		TEXT("/Game/ThirdPerson/AnimationAsset/Sequences/AS_Knock_Down_Start_Seq.AS_Knock_Down_Start_Seq"),
		TEXT("/Game/ThirdPerson/AnimationAsset/Sequences/AS_Knock_Down_Loop_Seq.AS_Knock_Down_Loop_Seq"),
		TEXT("/Game/ThirdPerson/AnimationAsset/Sequences/AS_Knock_Down_End_Seq.AS_Knock_Down_End_Seq"),
		TEXT("/Game/ThirdPerson/PersonalCharacter/Yuno/SK_尤诺.SK_尤诺"),
		0.20f,
		0.25f,
		bSaveAssets);
	if (!KnockDownMontage)
	{
		return false;
	}

	UBlueprint* YunoBP = LoadObject<UBlueprint>(nullptr, TEXT("/Game/ThirdPerson/Blueprints/BP_Yuno.BP_Yuno"));
	if (!YunoBP || !YunoBP->GeneratedClass)
	{
		UE_LOG(LogTemp, Error, TEXT("[KnockDownMontageBuilder] 无法加载 BP_Yuno 或其 GeneratedClass。"));
		return false;
	}

	AEscapeGameCharacter* YunoCDO = Cast<AEscapeGameCharacter>(YunoBP->GeneratedClass->GetDefaultObject());
	if (!YunoCDO || !YunoCDO->ReactionProfile)
	{
		UE_LOG(LogTemp, Error, TEXT("[KnockDownMontageBuilder] BP_Yuno CDO 缺少 ReactionProfile (DA_Reaction_Yuno)。"));
		return false;
	}

	UCombatReactionProfileDataAsset* Profile = YunoCDO->ReactionProfile.Get();
	Profile->Modify();
	Profile->KnockDownMontage = KnockDownMontage;
	Profile->KnockDownStartSectionName = KnockDownStartSection;
	Profile->KnockDownLoopSectionName = KnockDownLoopSection;
	Profile->KnockDownEndSectionName = KnockDownEndSection;
	Profile->bWaitLoopCycleBeforeKnockDownEnd = true;
	Profile->MarkPackageDirty();

	if (Profile->KnockDownMontage != KnockDownMontage || !Profile->HasValidUnifiedKnockDownMontage())
	{
		UE_LOG(LogTemp, Error, TEXT("[KnockDownMontageBuilder] DA_Reaction_Yuno KnockDownMontage 回读校验失败。"));
		return false;
	}

	if (bSaveAssets && !UEditorAssetLibrary::SaveLoadedAsset(Profile, false))
	{
		UE_LOG(LogTemp, Error, TEXT("[KnockDownMontageBuilder] 保存 DA_Reaction_Yuno 失败。"));
		return false;
	}

	UE_LOG(LogTemp, Display, TEXT("[KnockDownMontageBuilder] 已完成 DA_Reaction_Yuno 装配与保存：KnockDownMontage=%s"),
		*KnockDownMontage->GetPathName());
	return true;
}

bool UKnockDownMontageBuilderLibrary::SortMontageSectionsAndSave(UAnimMontage* Montage, bool bSaveAsset)
{
	if (!Montage)
	{
		UE_LOG(LogTemp, Error, TEXT("[KnockDownMontageBuilder] SortMontageSectionsAndSave 失败：Montage 为空。"));
		return false;
	}

	Montage->Modify();
	Montage->CompositeSections.Sort([](const FCompositeSection& A, const FCompositeSection& B)
	{
		return A.GetTime() < B.GetTime();
	});
	Montage->UpdateLinkableElements();
	Montage->RefreshCacheData();
	Montage->PostEditChange();
	Montage->MarkPackageDirty();

	if (bSaveAsset && !UEditorAssetLibrary::SaveLoadedAsset(Montage, false))
	{
		UE_LOG(LogTemp, Error, TEXT("[KnockDownMontageBuilder] 保存排序后的 Montage 失败：%s"), *Montage->GetPathName());
		return false;
	}

	UE_LOG(LogTemp, Display, TEXT("[KnockDownMontageBuilder] 已按时间升序重排 Montage Sections：%s（Sections=%d）"),
		*Montage->GetPathName(), Montage->CompositeSections.Num());
	return true;
}

bool UKnockDownMontageBuilderLibrary::SetMontageAutoBlendOutAndSave(UAnimMontage* Montage, bool bAutoBlendOut, bool bSaveAsset)
{
	if (!Montage)
	{
		UE_LOG(LogTemp, Error, TEXT("[KnockDownMontageBuilder] SetMontageAutoBlendOutAndSave 失败：Montage 为空。"));
		return false;
	}

	Montage->Modify();
	Montage->bEnableAutoBlendOut = bAutoBlendOut;
	Montage->PostEditChange();
	Montage->MarkPackageDirty();

	if (bSaveAsset && !UEditorAssetLibrary::SaveLoadedAsset(Montage, false))
	{
		UE_LOG(LogTemp, Error, TEXT("[KnockDownMontageBuilder] 保存 Montage AutoBlendOut 失败：%s"), *Montage->GetPathName());
		return false;
	}

	UE_LOG(LogTemp, Display, TEXT("[KnockDownMontageBuilder] 已更新 Montage bEnableAutoBlendOut=%s：%s"),
		bAutoBlendOut ? TEXT("true") : TEXT("false"), *Montage->GetPathName());
	return true;
}
