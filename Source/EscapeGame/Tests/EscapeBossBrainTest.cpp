#include "Misc/AutomationTest.h"

#include "AI/Boss/BossCombatProfile.h"
#include "AI/Boss/BossCombatTypes.h"
#include "AI/Boss/BossTacticalBrainComponent.h"
#include "AI/Boss/EscapeBossCharacter.h"
#include "AI/Tasks/BTTask_BossApproachAndFace.h"
#include "Combat/FSM/CombatActionArbiterComponent.h"
#include "Combat/GAS/EscapeAbilitySystemComponent.h"
#include "Combat/GAS/EscapeAttributeSet.h"
#include "Core/EscapeGameplayTags.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"

namespace
{
	struct FBossBrainTestWorld
	{
		UWorld* World = nullptr;

		bool Init()
		{
			if (!GEngine)
			{
				return false;
			}
			World = UWorld::CreateWorld(EWorldType::Game, false);
			if (!World)
			{
				return false;
			}
			FWorldContext& WorldContext = GEngine->CreateNewWorldContext(EWorldType::Game);
			WorldContext.SetCurrentWorld(World);
			const FURL Url;
			World->InitializeActorsForPlay(Url);
			World->BeginPlay();
			return true;
		}

		~FBossBrainTestWorld()
		{
			if (World)
			{
				World->EndPlay(EEndPlayReason::Quit);
				if (GEngine)
				{
					GEngine->DestroyWorldContext(World);
				}
				World->DestroyWorld(false);
				World = nullptr;
			}
		}
	};

	UBossCombatProfile* CreateSampleBossProfile(UObject* Outer)
	{
		UBossCombatProfile* Profile = NewObject<UBossCombatProfile>(Outer);

		FBossMoveDefinition CloseSlash;
		CloseSlash.MoveId = TEXT("CloseSlash");
		CloseSlash.MinPhase = 2;
		CloseSlash.MaxPhase = 3;
		CloseSlash.MinRange = 0.f;
		CloseSlash.MaxRange = 400.f;
		CloseSlash.MaxHalfAngle = 80.f;
		CloseSlash.BaseWeight = 50.f;
		CloseSlash.CooldownSeconds = 4.0f;
		CloseSlash.CooldownWeight = 0.f;
		CloseSlash.MaxConsecutiveUses = 1;
		CloseSlash.AfterActSpacingOdds = 1.0f;
		CloseSlash.PostMoveSpacingDuration = 1.5f;
		{
			FBossComboBranchRule Branch;
			Branch.NextMoveId = TEXT("FollowUpFast");
			Branch.MinPhase = 2;
			Branch.MinRange = 0.f;
			Branch.MaxRange = 500.f;
			Branch.MaxHalfAngle = 120.f;
			Branch.BranchWeight = 100.f;
			Branch.TriggerChance = 1.0f;
			CloseSlash.ComboBranches.Add(Branch);
		}
		Profile->Moves.Add(CloseSlash);

		FBossMoveDefinition HeavySlam;
		HeavySlam.MoveId = TEXT("HeavySlam");
		HeavySlam.MinPhase = 2;
		HeavySlam.MaxPhase = 3;
		HeavySlam.MinRange = 0.f;
		HeavySlam.MaxRange = 450.f;
		HeavySlam.MaxHalfAngle = 90.f;
		HeavySlam.BaseWeight = 40.f;
		HeavySlam.CooldownSeconds = 5.0f;
		HeavySlam.CooldownWeight = 5.f;
		HeavySlam.MaxConsecutiveUses = 2;
		Profile->Moves.Add(HeavySlam);

		FBossMoveDefinition FollowUpFast;
		FollowUpFast.MoveId = TEXT("FollowUpFast");
		FollowUpFast.MinPhase = 2;
		FollowUpFast.MaxPhase = 3;
		FollowUpFast.bOnlyFollowUpOrCounter = true;
		Profile->Moves.Add(FollowUpFast);

		FBossMoveDefinition HealPunishLunge;
		HealPunishLunge.MoveId = TEXT("HealPunishLunge");
		HealPunishLunge.MinPhase = 2;
		HealPunishLunge.MaxPhase = 3;
		HealPunishLunge.MinRange = 300.f;
		HealPunishLunge.MaxRange = 1100.f;
		HealPunishLunge.BaseWeight = 25.f;
		HealPunishLunge.bOnlyFollowUpOrCounter = true;
		Profile->Moves.Add(HealPunishLunge);

		FBossMoveDefinition Phase3Storm;
		Phase3Storm.MoveId = TEXT("Phase3Storm");
		Phase3Storm.MinPhase = 3;
		Phase3Storm.MaxPhase = 3;
		Phase3Storm.MinRange = 0.f;
		Phase3Storm.MaxRange = 500.f;
		Phase3Storm.BaseWeight = 1000.f;
		Profile->Moves.Add(Phase3Storm);

		FBossReactionRule DrinkPunish;
		DrinkPunish.RuleName = TEXT("PunishDrinkPotion");
		DrinkPunish.Trigger = EBossPlayerObservationTrigger::PlayerUsingItem;
		DrinkPunish.MinPhase = 2;
		DrinkPunish.MaxPhase = 3;
		DrinkPunish.MinRange = 150.f;
		DrinkPunish.MaxRange = 1200.f;
		DrinkPunish.MaxHalfAngle = 180.f;
		DrinkPunish.ReactionDelaySeconds = 0.20f;
		DrinkPunish.TriggerProbability = 1.0f;
		DrinkPunish.RuleCooldownSeconds = 5.0f;
		DrinkPunish.CounterMoveId = TEXT("HealPunishLunge");
		DrinkPunish.bInterruptStrafe = true;
		Profile->ReactionRules.Add(DrinkPunish);

		return Profile;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FEscapeBossBrainWeightedPhaseTest,
	"EscapeGame.BossBrain.WeightedSelectionAndPhaseFilter",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FEscapeBossBrainWeightedPhaseTest::RunTest(const FString& Parameters)
{
	FBossBrainTestWorld Fixture;
	TestTrue(TEXT("测试世界初始化成功"), Fixture.Init());

	AEscapeBossCharacter* Boss = Fixture.World->SpawnActor<AEscapeBossCharacter>(FVector::ZeroVector, FRotator::ZeroRotator);
	AAICharacter_1* Target = Fixture.World->SpawnActor<AAICharacter_1>(FVector(300.f, 0.f, 0.f), FRotator::ZeroRotator);
	TestNotNull(TEXT("Boss 生成成功"), Boss);
	TestNotNull(TEXT("Target 生成成功"), Target);
	if (!Boss || !Target)
	{
		return false;
	}

	UBossTacticalBrainComponent* Brain = Boss->GetTacticalBrainComponent();
	TestNotNull(TEXT("Boss 挂载战术大脑"), Brain);
	Brain->CombatProfile = CreateSampleBossProfile(Boss);
	Brain->SetRandomSeed(42);
	Brain->CurrentPhase = 2;

	// Phase 2 不应抽中仅限 Phase 3 的 Phase3Storm 或仅限派生/反制的招式。
	for (int32 Idx = 0; Idx < 20; ++Idx)
	{
		FName Selected = NAME_None;
		TestTrue(TEXT("Phase 2 选招应成功"), Brain->SelectNextMove(Target, 300.f, 0.f, Selected));
		TestNotEqual(TEXT("Phase 2 绝不可选中三阶段专属招"), Selected, FName(TEXT("Phase3Storm")));
		TestNotEqual(TEXT("常规选招不可选中仅限派生招"), Selected, FName(TEXT("FollowUpFast")));
		TestNotEqual(TEXT("常规选招不可选中仅限反制招"), Selected, FName(TEXT("HealPunishLunge")));
	}

	// 切换 Phase 3 后，超高权重 Phase3Storm 应稳定出现。
	Brain->NotifyExternalPhaseTransition(3, false);
	bool bPickedPhase3Storm = false;
	for (int32 Idx = 0; Idx < 10; ++Idx)
	{
		FName Selected = NAME_None;
		if (Brain->SelectNextMove(Target, 300.f, 0.f, Selected) && Selected == TEXT("Phase3Storm"))
		{
			bPickedPhase3Storm = true;
			break;
		}
	}
	TestTrue(TEXT("进入 Phase 3 后应能选中三阶段专属招"), bPickedPhase3Storm);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FEscapeBossBrainCoolTimeAndAntiRepeatTest,
	"EscapeGame.BossBrain.SetCoolTimeDecayAndAntiRepeat",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FEscapeBossBrainCoolTimeAndAntiRepeatTest::RunTest(const FString& Parameters)
{
	FBossBrainTestWorld Fixture;
	TestTrue(TEXT("测试世界初始化成功"), Fixture.Init());

	AEscapeBossCharacter* Boss = Fixture.World->SpawnActor<AEscapeBossCharacter>(FVector::ZeroVector, FRotator::ZeroRotator);
	AAICharacter_1* Target = Fixture.World->SpawnActor<AAICharacter_1>(FVector(300.f, 0.f, 0.f), FRotator::ZeroRotator);
	if (!Boss || !Target)
	{
		return false;
	}

	UBossTacticalBrainComponent* Brain = Boss->GetTacticalBrainComponent();
	Brain->CombatProfile = CreateSampleBossProfile(Boss);
	Brain->SetRandomSeed(7);

	// 执行 CloseSlash 后：CooldownWeight=0 且 MaxConsecutiveUses=1，立即选招必转到 HeavySlam。
	Brain->NotifyMoveStarted(TEXT("CloseSlash"));
	Brain->NotifyMoveFinished(TEXT("CloseSlash"), false);
	TestTrue(TEXT("AfterActSpacingOdds=1.0 时招后应进入对峙期"), Brain->ShouldStrafe());

	FName Selected = NAME_None;
	TestTrue(TEXT("CloseSlash 冷却期内仍可选出 HeavySlam"), Brain->SelectNextMove(Target, 300.f, 0.f, Selected));
	TestEqual(TEXT("应避开冷却中且禁连放的 CloseSlash 选出 HeavySlam"), Selected, FName(TEXT("HeavySlam")));

	// 推进 4.5s 后 CloseSlash 冷却期结束（> 4.0s），应恢复可被抽中资格。
	Brain->NotifyMoveStarted(TEXT("HeavySlam"));
	Brain->NotifyMoveFinished(TEXT("HeavySlam"), false);
	Brain->TickTacticalPerception(4.5f, Target);
	TestTrue(TEXT("CloseSlash 已冷却时间应超过 4 秒"), Brain->GetMoveElapsedSinceUse(TEXT("CloseSlash")) > 4.0f);

	bool bPickedCloseAgain = false;
	for (int32 Idx = 0; Idx < 15; ++Idx)
	{
		FName Pick = NAME_None;
		if (Brain->SelectNextMove(Target, 300.f, 0.f, Pick) && Pick == TEXT("CloseSlash"))
		{
			bPickedCloseAgain = true;
			break;
		}
	}
	TestTrue(TEXT("冷却结束后 CloseSlash 应恢复正常权重被选中"), bPickedCloseAgain);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FEscapeBossBrainInputReadingTest,
	"EscapeGame.BossBrain.InputReadingDelayAndCooldown",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FEscapeBossBrainInputReadingTest::RunTest(const FString& Parameters)
{
	FBossBrainTestWorld Fixture;
	TestTrue(TEXT("测试世界初始化成功"), Fixture.Init());

	AEscapeBossCharacter* Boss = Fixture.World->SpawnActor<AEscapeBossCharacter>(FVector::ZeroVector, FRotator::ZeroRotator);
	AAICharacter_1* Target = Fixture.World->SpawnActor<AAICharacter_1>(FVector(550.f, 0.f, 0.f), FRotator::ZeroRotator);
	if (!Boss || !Target)
	{
		return false;
	}

	UBossTacticalBrainComponent* Brain = Boss->GetTacticalBrainComponent();
	Brain->CombatProfile = CreateSampleBossProfile(Boss);
	Brain->SetRandomSeed(123);

	// 令目标挂上 Action.State.UsingItem（模拟玩家公开喝药动作，不耦合任何输入组件）。
	Target->GetEscapeAbilitySystemComponent()->AddLooseGameplayTag(EscapeGameplayTags::Action_State_UsingItem);

	// 仅经过 0.10s（< 0.20s 拟人反应延迟）时，绝对不能 0 帧触发读指令。
	Brain->TickTacticalPerception(0.10f, Target);
	TestFalse(TEXT("未达到拟人反应延迟前不应触发读指令"), Brain->HasReactiveCounter());

	// 再推进 0.12s（累计 0.22s >= 0.20s），应精准锁定 HealPunishLunge 并打断对峙。
	Brain->TickTacticalPerception(0.12f, Target);
	TestTrue(TEXT("达到拟人反应延迟后应触发读指令惩罚"), Brain->HasReactiveCounter());
	TestEqual(TEXT("应锁定抓喝药惩罚招 HealPunishLunge"), Brain->GetPlannedMoveId(), FName(TEXT("HealPunishLunge")));

	// 消费后，规则进入 5s 独立冷却：玩家再次喝药超过延迟也不应立刻重复触发。
	Brain->NotifyMoveStarted(TEXT("HealPunishLunge"));
	Brain->NotifyMoveFinished(TEXT("HealPunishLunge"), false);
	Target->GetEscapeAbilitySystemComponent()->RemoveLooseGameplayTag(EscapeGameplayTags::Action_State_UsingItem);
	Brain->TickTacticalPerception(0.1f, Target);
	Target->GetEscapeAbilitySystemComponent()->AddLooseGameplayTag(EscapeGameplayTags::Action_State_UsingItem);
	Brain->TickTacticalPerception(0.3f, Target);
	TestFalse(TEXT("规则冷却期内不应重复触发读指令"), Brain->HasReactiveCounter());

	// 经过 5.2s 冷却期并重新观测喝药后，应重新具备触发能力。
	Target->GetEscapeAbilitySystemComponent()->RemoveLooseGameplayTag(EscapeGameplayTags::Action_State_UsingItem);
	Brain->TickTacticalPerception(5.2f, Target);
	Target->GetEscapeAbilitySystemComponent()->AddLooseGameplayTag(EscapeGameplayTags::Action_State_UsingItem);
	Brain->TickTacticalPerception(0.25f, Target);
	TestTrue(TEXT("独立冷却结束后应可再次响应读指令"), Brain->HasReactiveCounter());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FEscapeBossBrainComboBranchAndReplanTest,
	"EscapeGame.BossBrain.ComboBranchAndPassiveReplan",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FEscapeBossBrainComboBranchAndReplanTest::RunTest(const FString& Parameters)
{
	FBossBrainTestWorld Fixture;
	TestTrue(TEXT("测试世界初始化成功"), Fixture.Init());

	AEscapeBossCharacter* Boss = Fixture.World->SpawnActor<AEscapeBossCharacter>(FVector::ZeroVector, FRotator::ZeroRotator);
	AAICharacter_1* Target = Fixture.World->SpawnActor<AAICharacter_1>(FVector(320.f, 0.f, 0.f), FRotator::ZeroRotator);
	if (!Boss || !Target)
	{
		return false;
	}

	UBossTacticalBrainComponent* Brain = Boss->GetTacticalBrainComponent();
	Brain->CombatProfile = CreateSampleBossProfile(Boss);
	Brain->SetRandomSeed(9);

	// 1. 玩家在近距 320 UU 时，CloseSlash 招中动态派生窗应无缝派生 FollowUpFast。
	TestEqual(TEXT("近距应命中招中动态派生 FollowUpFast"),
		Brain->EvaluateComboBranch(TEXT("CloseSlash"), Target),
		FName(TEXT("FollowUpFast")));

	// 2. 玩家拉远到 900 UU（超出 MaxRange 500）时，招中派生应主动收招返回 NAME_None。
	Target->SetActorLocation(FVector(900.f, 0.f, 0.f));
	TestEqual(TEXT("玩家拉开后招中派生应收招"),
		Brain->EvaluateComboBranch(TEXT("CloseSlash"), Target),
		FName(NAME_None));

	// 3. 当 Arbiter 广播被动抢占（如被玩家弹反/破势）时，大脑必须清空当前计划触发 Replan。
	FName Selected = NAME_None;
	TestTrue(TEXT("先选定一个待发招式"), Brain->SelectNextMove(Target, 300.f, 0.f, Selected));
	TestTrue(TEXT("选招后应持有待发计划"), Brain->HasPlannedMove());

	Boss->CombatArbiterComp->OnPassivePreempted.Broadcast(EDamageReactionType::Block, EscapeGameplayTags::Ability_Combat_Parry);
	TestFalse(TEXT("被动抢占后应立即清空待发计划以触发 Replan"), Brain->HasPlannedMove());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FEscapeBossApproachFaceToleranceTest,
	"EscapeGame.BossBrain.ApproachFaceToleranceDecoupling",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FEscapeBossApproachFaceToleranceTest::RunTest(const FString& Parameters)
{
	// 1. 常规正面武器招即使选招宽扇区为 135°（如 QuickElbowCheck），起手前也必须对准至 22° 内。
	FBossMoveDefinition ElbowMove;
	ElbowMove.MinHalfAngle = 0.f;
	ElbowMove.MaxHalfAngle = 135.f;
	ElbowMove.HitDetectionMode = EBossHitDetectionMode::WeaponSockets;
	TestEqual(TEXT("正面武器招应采用起手容差 22° 而非宽扇区 135°"),
		UBTTask_BossApproachAndFace::ResolveRequiredFaceHalfAngle(ElbowMove, 22.f), 22.f);

	// 2. 窄正面突进招若自身 MaxHalfAngle 小于容差，则保留更严格值。
	FBossMoveDefinition NarrowThrust;
	NarrowThrust.MinHalfAngle = 0.f;
	NarrowThrust.MaxHalfAngle = 15.f;
	NarrowThrust.HitDetectionMode = EBossHitDetectionMode::WeaponSockets;
	TestEqual(TEXT("更窄扇区应保持自身 MaxHalfAngle"),
		UBTTask_BossApproachAndFace::ResolveRequiredFaceHalfAngle(NarrowThrust, 22.f), 15.f);

	// 3. 近似自身圆心的全周 AOE（如 StormWhirlwind：偏移 40 <= 380*0.2）无需先转身即可直接出手。
	FBossMoveDefinition CenteredAoe;
	CenteredAoe.MinHalfAngle = 0.f;
	CenteredAoe.MaxHalfAngle = 180.f;
	CenteredAoe.HitDetectionMode = EBossHitDetectionMode::AreaSphere;
	CenteredAoe.DetectionRadius = 380.f;
	CenteredAoe.AoeForwardOffset = 40.f;
	TestEqual(TEXT("自身圆心 360° AOE 允许任意角度直接释放"),
		UBTTask_BossApproachAndFace::ResolveRequiredFaceHalfAngle(CenteredAoe, 22.f), 180.f);

	// 4. 明显向前偏移的重砸 AOE（如 EarthquakeTripleSlam：偏移 120 > 480*0.2）应先对准玩家。
	FBossMoveDefinition ForwardOffsetAoe;
	ForwardOffsetAoe.MinHalfAngle = 0.f;
	ForwardOffsetAoe.MaxHalfAngle = 180.f;
	ForwardOffsetAoe.HitDetectionMode = EBossHitDetectionMode::AreaSphere;
	ForwardOffsetAoe.DetectionRadius = 480.f;
	ForwardOffsetAoe.AoeForwardOffset = 120.f;
	TestEqual(TEXT("前偏 AOE 仍须先对准玩家"),
		UBTTask_BossApproachAndFace::ResolveRequiredFaceHalfAngle(ForwardOffsetAoe, 22.f), 22.f);

	// 5. 显式身后反击招（MinHalfAngle > 0）保留其原始侧后方扇区。
	FBossMoveDefinition BackKick;
	BackKick.MinHalfAngle = 110.f;
	BackKick.MaxHalfAngle = 180.f;
	BackKick.HitDetectionMode = EBossHitDetectionMode::WeaponSockets;
	TestEqual(TEXT("显式绕背反击招应保留原始扇区上限"),
		UBTTask_BossApproachAndFace::ResolveRequiredFaceHalfAngle(BackKick, 22.f), 180.f);

	return true;
}
