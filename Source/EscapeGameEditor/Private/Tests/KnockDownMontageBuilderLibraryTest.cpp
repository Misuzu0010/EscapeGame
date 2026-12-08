#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"

#include "Animation/AnimMontage.h"
#include "Animation/AnimSequence.h"
#include "Combat/CombatReactionProfileDataAsset.h"
#include "KnockDownMontageBuilderLibrary.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FKnockDownMontageBuilderLibraryTest,
	"EscapeGame.Editor.KnockDownMontageBuilder.SectionsAndLinks",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FKnockDownMontageBuilderLibraryTest::RunTest(const FString& Parameters)
{
	UAnimSequence* StartSeq = LoadObject<UAnimSequence>(
		nullptr, TEXT("/Game/ThirdPerson/AnimationAsset/Sequences/AS_Knock_Down_Start_Seq.AS_Knock_Down_Start_Seq"));
	UAnimSequence* LoopSeq = LoadObject<UAnimSequence>(
		nullptr, TEXT("/Game/ThirdPerson/AnimationAsset/Sequences/AS_Knock_Down_Loop_Seq.AS_Knock_Down_Loop_Seq"));
	UAnimSequence* EndSeq = LoadObject<UAnimSequence>(
		nullptr, TEXT("/Game/ThirdPerson/AnimationAsset/Sequences/AS_Knock_Down_End_Seq.AS_Knock_Down_End_Seq"));
	if (!TestNotNull(TEXT("应加载 AS_Knock_Down_Start_Seq"), StartSeq) ||
		!TestNotNull(TEXT("应加载 AS_Knock_Down_Loop_Seq"), LoopSeq) ||
		!TestNotNull(TEXT("应加载 AS_Knock_Down_End_Seq"), EndSeq))
	{
		return false;
	}

	UAnimMontage* TransientMontage = NewObject<UAnimMontage>(GetTransientPackage(), NAME_None, RF_Transient);
	if (!TestNotNull(TEXT("应成功创建瞬态 AnimMontage"), TransientMontage))
	{
		return false;
	}

	TestTrue(TEXT("首次配置整合倒地蒙太奇应返回 true。"),
		UKnockDownMontageBuilderLibrary::ConfigureUnifiedKnockDownMontage(
			TransientMontage, StartSeq, LoopSeq, EndSeq, FName(TEXT("DefaultSlot")), 0.20f, 0.25f, false));

	if (!TestEqual(TEXT("应包含 1 条 DefaultSlot 轨道。"), TransientMontage->SlotAnimTracks.Num(), 1))
	{
		return false;
	}
	const FSlotAnimationTrack& Track = TransientMontage->SlotAnimTracks[0];
	TestEqual(TEXT("SlotName 应为 DefaultSlot。"), Track.SlotName, FName(TEXT("DefaultSlot")));
	if (!TestEqual(TEXT("应按顺序装配 Start / Loop / End 3 个片段。"), Track.AnimTrack.AnimSegments.Num(), 3))
	{
		return false;
	}

	TestEqual(TEXT("应包含 3 个 Section。"), TransientMontage->CompositeSections.Num(), 3);
	const int32 StartIdx = TransientMontage->GetSectionIndex(TEXT("Start"));
	const int32 LoopIdx = TransientMontage->GetSectionIndex(TEXT("Loop"));
	const int32 EndIdx = TransientMontage->GetSectionIndex(TEXT("End"));
	if (!TestTrue(TEXT("Start Section 索引有效"), StartIdx != INDEX_NONE) ||
		!TestTrue(TEXT("Loop Section 索引有效"), LoopIdx != INDEX_NONE) ||
		!TestTrue(TEXT("End Section 索引有效"), EndIdx != INDEX_NONE))
	{
		return false;
	}

	TestEqual(TEXT("Start Section 的 NextSectionName 应指向 Loop。"),
		TransientMontage->CompositeSections[StartIdx].NextSectionName, FName(TEXT("Loop")));
	TestEqual(TEXT("Loop Section 的 NextSectionName 应自循环指向 Loop。"),
		TransientMontage->CompositeSections[LoopIdx].NextSectionName, FName(TEXT("Loop")));
	TestEqual(TEXT("End Section 的 NextSectionName 应为 None（播完自然混出）。"),
		TransientMontage->CompositeSections[EndIdx].NextSectionName, FName(NAME_None));

	TestTrue(TEXT("BlendIn 应设为 0.20s。"), FMath::IsNearlyEqual(TransientMontage->BlendIn.GetBlendTime(), 0.20f, 1e-3f));
	TestTrue(TEXT("BlendOut 应设为 0.25s。"), FMath::IsNearlyEqual(TransientMontage->BlendOut.GetBlendTime(), 0.25f, 1e-3f));
	TestTrue(TEXT("bEnableAutoBlendOut 应保持开启，仅在 End 播完时平滑混出。"), TransientMontage->bEnableAutoBlendOut);

	const float ExpectedTotalLength = StartSeq->GetPlayLength() + LoopSeq->GetPlayLength() + EndSeq->GetPlayLength();
	TestTrue(TEXT("整合蒙太奇总时长应等于三段序列之和（允许帧量化误差）。"),
		FMath::IsNearlyEqual(TransientMontage->GetPlayLength(), ExpectedTotalLength, 0.05f));

	UCombatReactionProfileDataAsset* ReactionProfile = NewObject<UCombatReactionProfileDataAsset>(GetTransientPackage(), NAME_None, RF_Transient);
	ReactionProfile->KnockDownMontage = TransientMontage;
	TestTrue(TEXT("生成的整合蒙太奇必须通过 UCombatReactionProfileDataAsset::HasValidUnifiedKnockDownMontage() 校验。"),
		ReactionProfile->HasValidUnifiedKnockDownMontage());

	// 幂等二次调用不得重复堆叠片段或 Section。
	TestTrue(TEXT("重复配置应幂等成功。"),
		UKnockDownMontageBuilderLibrary::ConfigureUnifiedKnockDownMontage(
			TransientMontage, StartSeq, LoopSeq, EndSeq, FName(TEXT("DefaultSlot")), 0.20f, 0.25f, false));
	TestEqual(TEXT("幂等重复调用后仍只有 3 个片段。"), TransientMontage->SlotAnimTracks[0].AnimTrack.AnimSegments.Num(), 3);
	TestEqual(TEXT("幂等重复调用后仍只有 3 个 Section。"), TransientMontage->CompositeSections.Num(), 3);

	return true;
}

#endif
