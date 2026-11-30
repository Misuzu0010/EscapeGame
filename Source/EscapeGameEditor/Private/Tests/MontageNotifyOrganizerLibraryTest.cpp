#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "Animation/AnimMontage.h"
#include "Combat/Animation/ANS_CombatWindow.h"
#include "Combat/Animation/ANS_ComboWindow.h"
#include "Combat/Animation/ANS_MeleeWeaponDetection.h"
#include "Core/EscapeGameplayTags.h"
#include "MontageNotifyOrganizerLibrary.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FMontageNotifyOrganizerLibraryTest,
	"EscapeGame.Editor.MontageNotifyOrganizer.TracksAndChineseNames",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter
)

bool FMontageNotifyOrganizerLibraryTest::RunTest(const FString& Parameters)
{
	UAnimMontage* Montage = NewObject<UAnimMontage>(GetTransientPackage());
	if (!TestNotNull(TEXT("应成功创建瞬态 AnimMontage。"), Montage))
	{
		return false;
	}

	auto AddStateNotify = [Montage](UAnimNotifyState* StateObj, const TCHAR* LegacyName, float StartTime, float Duration, int32 TrackIdx)
	{
		FAnimNotifyEvent& Event = Montage->Notifies.AddDefaulted_GetRef();
		Event.NotifyStateClass = StateObj;
		Event.NotifyName = FName(LegacyName);
		Event.TrackIndex = TrackIdx;
		Event.Link(Montage, StartTime);
		Event.SetTime(StartTime);
		Event.SetDuration(Duration);
	};

	// 故意打乱顺序、放在同一轨道 0 并使用旧英文名称，外加两个重叠的判定检测用于验证自动拆子轨。
	UANS_CombatWindow* MoveCancel = NewObject<UANS_CombatWindow>(Montage);
	MoveCancel->WindowTag = EscapeGameplayTags::Window_Combat_MoveCancel;
	AddStateNotify(MoveCancel, TEXT("MoveCancel"), 0.85f, 1.0f, 0);

	UANS_CombatWindow* DodgeCancel = NewObject<UANS_CombatWindow>(Montage);
	DodgeCancel->WindowTag = EscapeGameplayTags::Window_Combat_DodgeCancel;
	AddStateNotify(DodgeCancel, TEXT("DodgeCancel"), 0.30f, 1.5f, 0);

	UANS_ComboWindow* Combo = NewObject<UANS_ComboWindow>(Montage);
	AddStateNotify(Combo, TEXT("ANS_ComboWindow"), 0.36f, 0.46f, 0);

	UANS_MeleeWeaponDetection* Hit1 = NewObject<UANS_MeleeWeaponDetection>(Montage);
	AddStateNotify(Hit1, TEXT("ANS_MeleeWeaponDetection"), 0.15f, 0.20f, 0);

	UANS_MeleeWeaponDetection* Hit2 = NewObject<UANS_MeleeWeaponDetection>(Montage);
	AddStateNotify(Hit2, TEXT("AirAttack_Landing_Melee"), 0.20f, 0.20f, 0);

	TestTrue(TEXT("首次整理应返回已修改。"),
		UMontageNotifyOrganizerLibrary::OrganizeMontageNotifyTracks(Montage, false));

	// 期望轨道顺序：判定检测、判定检测 2（因重叠自动拆轨）、连段窗口、闪避取消、移动取消。
	if (!TestEqual(TEXT("应按语义并拆分重叠生成 5 条中文轨道。"), Montage->AnimNotifyTracks.Num(), 5))
	{
		return false;
	}
	TestEqual(TEXT("轨道 0 应为判定检测。"), Montage->AnimNotifyTracks[0].TrackName, FName(TEXT("判定检测")));
	TestEqual(TEXT("轨道 1 应为重叠拆分后的判定检测 2。"), Montage->AnimNotifyTracks[1].TrackName, FName(TEXT("判定检测 2")));
	TestEqual(TEXT("轨道 2 应为连段窗口。"), Montage->AnimNotifyTracks[2].TrackName, FName(TEXT("连段窗口")));
	TestEqual(TEXT("轨道 3 应为闪避取消。"), Montage->AnimNotifyTracks[3].TrackName, FName(TEXT("闪避取消")));
	TestEqual(TEXT("轨道 4 应为移动取消。"), Montage->AnimNotifyTracks[4].TrackName, FName(TEXT("移动取消")));

	// RefreshCacheData() 会按触发时间重排 Notifies，因此按对象指针查找验证各自的中文名与目标轨道。
	auto FindEventByState = [Montage](const UAnimNotifyState* StateObj) -> const FAnimNotifyEvent*
	{
		return Montage->Notifies.FindByPredicate([StateObj](const FAnimNotifyEvent& Event)
		{
			return Event.NotifyStateClass == StateObj;
		});
	};

	const FAnimNotifyEvent* MoveCancelEvent = FindEventByState(MoveCancel);
	const FAnimNotifyEvent* DodgeCancelEvent = FindEventByState(DodgeCancel);
	const FAnimNotifyEvent* ComboEvent = FindEventByState(Combo);
	const FAnimNotifyEvent* Hit1Event = FindEventByState(Hit1);
	const FAnimNotifyEvent* Hit2Event = FindEventByState(Hit2);
	if (!TestNotNull(TEXT("MoveCancel 事件应保留"), MoveCancelEvent) ||
		!TestNotNull(TEXT("DodgeCancel 事件应保留"), DodgeCancelEvent) ||
		!TestNotNull(TEXT("Combo 事件应保留"), ComboEvent) ||
		!TestNotNull(TEXT("Hit1 事件应保留"), Hit1Event) ||
		!TestNotNull(TEXT("Hit2 事件应保留"), Hit2Event))
	{
		return false;
	}

	TestEqual(TEXT("MoveCancel NotifyName 应转为中文。"), MoveCancelEvent->NotifyName, FName(TEXT("移动取消窗口")));
	TestEqual(TEXT("MoveCancel 应位于轨道 4。"), MoveCancelEvent->TrackIndex, 4);
	TestEqual(TEXT("DodgeCancel NotifyName 应转为中文。"), DodgeCancelEvent->NotifyName, FName(TEXT("闪避取消窗口")));
	TestEqual(TEXT("DodgeCancel 应位于轨道 3。"), DodgeCancelEvent->TrackIndex, 3);
	TestEqual(TEXT("Combo NotifyName 应转为中文。"), ComboEvent->NotifyName, FName(TEXT("连段输入窗口（即时）")));
	TestEqual(TEXT("Combo 应位于轨道 2。"), ComboEvent->TrackIndex, 2);
	TestEqual(TEXT("Hit1 NotifyName 应转为中文。"), Hit1Event->NotifyName, FName(TEXT("近战武器检测")));
	TestEqual(TEXT("Hit1 应位于轨道 0。"), Hit1Event->TrackIndex, 0);
	TestEqual(TEXT("Hit2 NotifyName 应转为中文。"), Hit2Event->NotifyName, FName(TEXT("近战武器检测")));
	TestEqual(TEXT("Hit2 重叠判定应拆至轨道 1。"), Hit2Event->TrackIndex, 1);

	TestFalse(TEXT("二次调用应幂等返回 false，不重复脏改。"),
		UMontageNotifyOrganizerLibrary::OrganizeMontageNotifyTracks(Montage, false));

	return true;
}

#endif
