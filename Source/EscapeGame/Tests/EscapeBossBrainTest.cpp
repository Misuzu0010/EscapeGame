#include "Misc/AutomationTest.h"

#include "AI/Boss/BossCombatProfile.h"
#include "AI/Boss/BossCombatTypes.h"
#include "AI/Boss/BossTacticalBrainComponent.h"
#include "AI/Boss/EscapeBossCharacter.h"
#include "AI/Tasks/BTTask_BossApproachAndFace.h"
#include "Character/Animation/CharacterAnimData.h"
#include "Combat/Animation/ANS_MeleeWeaponDetection.h"
#include "Combat/Attack/EscapeAttackRuntimeComponent.h"
#include "Combat/CombatReactionProfileDataAsset.h"
#include "Combat/FSM/CombatActionArbiterComponent.h"
#include "Combat/FSM/CombatWindowComponent.h"
#include "Combat/GAS/Abilities/EscapeBossAttackAbility.h"
#include "Combat/GAS/CombatPostureRecoveryComponent.h"
#include "Combat/GAS/EscapeAbilitySystemComponent.h"
#include "Combat/GAS/EscapeAttributeSet.h"
#include "Components/StaticMeshComponent.h"
#include "Core/EscapeGameplayTags.h"
#include "Engine/Engine.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshSocket.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Interfaces/EscapeCombatDamageable.h"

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

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FEscapeBossCloseRangeAndNoImpulseTest,
	"EscapeGame.BossBrain.CloseRangeDetectionAndNoLaunchImpulse",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FEscapeBossCloseRangeAndNoImpulseTest::RunTest(const FString& Parameters)
{
	const FVector BossLoc(0.f, 0.f, 155.f);
	const FVector BossForward(1.f, 0.f, 0.f);
	constexpr float BossRadius = 72.f;
	constexpr float BossHalfH = 155.f;
	constexpr float PlayerRadius = 42.f;
	constexpr float PlayerHalfH = 96.f;

	// 1. 常规正面武器招（如 HorizontalSlash）：贴身正面应命中，绕背与中远距/高空应拒绝。
	FBossMoveDefinition SlashMove;
	SlashMove.HitDetectionMode = EBossHitDetectionMode::WeaponSockets;
	SlashMove.DetectionRadius = 65.f;
	SlashMove.MinHalfAngle = 0.f;
	SlashMove.MaxHalfAngle = 85.f;

	TestTrue(TEXT("贴身正前方 120cm 应落入内圈命中扇区"),
		UEscapeBossAttackAbility::IsTargetWithinCloseRangeSector(
			SlashMove, BossLoc, BossForward, BossRadius, BossHalfH,
			FVector(120.f, 0.f, 96.f), PlayerRadius, PlayerHalfH));

	TestTrue(TEXT("贴身前侧 170cm / 60度 应落入内圈命中扇区"),
		UEscapeBossAttackAbility::IsTargetWithinCloseRangeSector(
			SlashMove, BossLoc, BossForward, BossRadius, BossHalfH,
			FVector(85.f, 147.f, 96.f), PlayerRadius, PlayerHalfH));

	TestFalse(TEXT("绕至 Boss 背后 150cm / 150度 应保持安全不被正面内圈误伤"),
		UEscapeBossAttackAbility::IsTargetWithinCloseRangeSector(
			SlashMove, BossLoc, BossForward, BossRadius, BossHalfH,
			FVector(-130.f, 75.f, 96.f), PlayerRadius, PlayerHalfH));

	TestFalse(TEXT("中远距离 340cm 超出内圈覆盖范围，应留给外圈武器轨迹检测"),
		UEscapeBossAttackAbility::IsTargetWithinCloseRangeSector(
			SlashMove, BossLoc, BossForward, BossRadius, BossHalfH,
			FVector(340.f, 0.f, 96.f), PlayerRadius, PlayerHalfH));

	TestFalse(TEXT("高空错层目标（足底高出 Boss 地面 260cm）不得被近身地面扇区命中"),
		UEscapeBossAttackAbility::IsTargetWithinCloseRangeSector(
			SlashMove, BossLoc, BossForward, BossRadius, BossHalfH,
			FVector(130.f, 0.f, 356.f), PlayerRadius, PlayerHalfH));

	// 2. 显式绕背反击招（MinHalfAngle = 110）仅命中侧后方，不误伤正面。
	FBossMoveDefinition BackCounter;
	BackCounter.HitDetectionMode = EBossHitDetectionMode::WeaponSockets;
	BackCounter.DetectionRadius = 65.f;
	BackCounter.MinHalfAngle = 110.f;
	BackCounter.MaxHalfAngle = 180.f;

	TestTrue(TEXT("绕背反击招应命中身后 150cm / 150度目标"),
		UEscapeBossAttackAbility::IsTargetWithinCloseRangeSector(
			BackCounter, BossLoc, BossForward, BossRadius, BossHalfH,
			FVector(-130.f, 75.f, 96.f), PlayerRadius, PlayerHalfH));

	TestFalse(TEXT("绕背反击招不得命中正前方 150cm 目标"),
		UEscapeBossAttackAbility::IsTargetWithinCloseRangeSector(
			BackCounter, BossLoc, BossForward, BossRadius, BossHalfH,
			FVector(150.f, 0.f, 96.f), PlayerRadius, PlayerHalfH));

	// 3. 默认配置契约：轻击动作默认无击退/击飞冲量，Boss 攻击默认开启大脑招式霸体。
	const FCombatActionDefinition DefaultAction;
	TestEqual(TEXT("FCombatActionDefinition 默认 KnockbackImpulse 应为 0"), DefaultAction.KnockbackImpulse, 0.f);
	TestEqual(TEXT("FCombatActionDefinition 默认 LaunchImpulse 应为 0"), DefaultAction.LaunchImpulse, 0.f);

	const UEscapeBossAttackAbility* BossAbilityCDO = GetDefault<UEscapeBossAttackAbility>();
	TestNotNull(TEXT("UEscapeBossAttackAbility CDO 应有效"), BossAbilityCDO);
	if (BossAbilityCDO)
	{
		TestTrue(TEXT("Boss 大脑招式应默认开启常驻霸体防止轻击打断"), BossAbilityCDO->bGrantDefaultSuperArmorDuringBrainMoves);
	}

	// 4. 运行时 AI 受击不得被物理冲量挑飞。
	FBossBrainTestWorld TestWorld;
	if (!TestWorld.Init())
	{
		return false;
	}

	FActorSpawnParameters SpawnParams;
	SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AEscapeBossCharacter* Boss = TestWorld.World->SpawnActor<AEscapeBossCharacter>(
		AEscapeBossCharacter::StaticClass(), FTransform::Identity, SpawnParams);
	if (!TestNotNull(TEXT("应成功生成测试 Boss 角色"), Boss))
	{
		return false;
	}

	FCombatDamageContext DamageCtx;
	DamageCtx.DamageMultiplier = 1.f;
	DamageCtx.HitImpulse = FVector(600.f, 0.f, 300.f);
	FCombatDamageResult DamageRes;
	DamageRes.bApplied = true;
	DamageRes.ActualDamage = 10.f;

	IEscapeCombatDamageable::Execute_RequestDamageReaction(Boss, DamageCtx, DamageRes);
	if (const UCharacterMovementComponent* MoveComp = Boss->GetCharacterMovement())
	{
		TestTrue(TEXT("AI 受击后不得因 HitImpulse 产生击飞速度"), MoveComp->Velocity.IsNearlyZero());
	}

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FEscapeBossMultiLimbHitboxTest,
	"EscapeGame.BossBrain.MultiLimbHitboxChannels",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FEscapeBossMultiLimbHitboxTest::RunTest(const FString& Parameters)
{
	// 1. ResolveHitboxChannelsForWindow 路由验证：命名多段尾部、单骨骼手部、直填骨骼兜底、匿名序号路由与旧单武器回退。
	FBossMoveDefinition MultiLimbMove;
	MultiLimbMove.MoveId = TEXT("BossMultiLimbCombo");
	MultiLimbMove.WeaponStartSocket = TEXT("BossAxe_Start");
	MultiLimbMove.WeaponEndSocket = TEXT("BossAxe_End");
	MultiLimbMove.DetectionRadius = 60.f;

	FBossHitboxChannel LeftHandChannel;
	LeftHandChannel.ChannelName = TEXT("LeftHand");
	LeftHandChannel.StartSocket = TEXT("L_Hand");
	LeftHandChannel.EndSocket = NAME_None;
	LeftHandChannel.Radius = 48.f;
	LeftHandChannel.ActiveWindowIndex = 0;
	MultiLimbMove.HitboxChannels.Add(LeftHandChannel);

	FBossHitboxChannel AxeChannel;
	AxeChannel.ChannelName = TEXT("Axe");
	AxeChannel.StartSocket = TEXT("R_Ax1");
	AxeChannel.EndSocket = TEXT("R_Ax2");
	AxeChannel.Radius = 0.f; // 应自动回退至 DetectionRadius = 60
	AxeChannel.ActiveWindowIndex = 1;
	MultiLimbMove.HitboxChannels.Add(AxeChannel);

	FBossHitboxChannel TailSeg1;
	TailSeg1.ChannelName = TEXT("Tail");
	TailSeg1.StartSocket = TEXT("Tail_01");
	TailSeg1.EndSocket = TEXT("Tail_02");
	TailSeg1.Radius = 52.f;
	TailSeg1.ActiveWindowIndex = -1;
	MultiLimbMove.HitboxChannels.Add(TailSeg1);

	FBossHitboxChannel TailSeg2;
	TailSeg2.ChannelName = TEXT("Tail");
	TailSeg2.StartSocket = TEXT("Tail_02");
	TailSeg2.EndSocket = TEXT("Tail_03");
	TailSeg2.Radius = 0.f;
	TailSeg2.ActiveWindowIndex = -1;
	MultiLimbMove.HitboxChannels.Add(TailSeg2);

	TArray<FBossHitboxChannel> Resolved;
	UEscapeBossAttackAbility::ResolveHitboxChannelsForWindow(MultiLimbMove, TEXT("Tail"), 0, Resolved);
	TestEqual(TEXT("按部位名 Tail 应同时解析出 2 段尾部通道共享去重"), Resolved.Num(), 2);
	if (Resolved.Num() == 2)
	{
		TestEqual(TEXT("Tail 第一段半径保持配置值 52"), Resolved[0].Radius, 52.f);
		TestEqual(TEXT("Tail 第二段半径 0 应回退为招式默认 60"), Resolved[1].Radius, 60.f);
	}

	UEscapeBossAttackAbility::ResolveHitboxChannelsForWindow(MultiLimbMove, TEXT("LeftHand"), 0, Resolved);
	TestEqual(TEXT("按部位名 LeftHand 应解析出 1 个单骨骼球形通道"), Resolved.Num(), 1);
	if (Resolved.Num() == 1)
	{
		TestEqual(TEXT("LeftHand 起点应为 L_Hand"), Resolved[0].StartSocket, FName(TEXT("L_Hand")));
		TestTrue(TEXT("LeftHand 终点留空表示单点球形扫掠"), Resolved[0].EndSocket.IsNone());
		TestEqual(TEXT("LeftHand 半径保持 48"), Resolved[0].Radius, 48.f);
	}

	UEscapeBossAttackAbility::ResolveHitboxChannelsForWindow(MultiLimbMove, TEXT("DragonHead"), 0, Resolved);
	TestEqual(TEXT("未在表中配置的部位名应降级为直填单骨骼球形通道"), Resolved.Num(), 1);
	if (Resolved.Num() == 1)
	{
		TestEqual(TEXT("直填通道 StartSocket 应等于部位名"), Resolved[0].StartSocket, FName(TEXT("DragonHead")));
		TestTrue(TEXT("直填通道 EndSocket 应留空"), Resolved[0].EndSocket.IsNone());
		TestEqual(TEXT("直填通道半径应回退为 60"), Resolved[0].Radius, 60.f);
	}

	UEscapeBossAttackAbility::ResolveHitboxChannelsForWindow(MultiLimbMove, NAME_None, 0, Resolved);
	TestEqual(TEXT("匿名窗口序号 0 应激活 LeftHand(0) + 两段 Tail(-1) 共 3 条通道"), Resolved.Num(), 3);

	UEscapeBossAttackAbility::ResolveHitboxChannelsForWindow(MultiLimbMove, NAME_None, 1, Resolved);
	TestEqual(TEXT("匿名窗口序号 1 应激活 Axe(1) + 两段 Tail(-1) 共 3 条通道"), Resolved.Num(), 3);

	FBossMoveDefinition LegacyMove;
	LegacyMove.WeaponStartSocket = TEXT("BossAxe_Start");
	LegacyMove.WeaponEndSocket = TEXT("BossAxe_End");
	LegacyMove.DetectionRadius = 65.f;
	UEscapeBossAttackAbility::ResolveHitboxChannelsForWindow(LegacyMove, NAME_None, 0, Resolved);
	TestEqual(TEXT("空 HitboxChannels + 匿名窗口应回退为旧单武器配置"), Resolved.Num(), 1);
	if (Resolved.Num() == 1)
	{
		TestEqual(TEXT("旧配置 StartSocket 保留"), Resolved[0].StartSocket, FName(TEXT("BossAxe_Start")));
		TestEqual(TEXT("旧配置 EndSocket 保留"), Resolved[0].EndSocket, FName(TEXT("BossAxe_End")));
	}

	// 2. UANS_MeleeWeaponDetection 编辑器显示名验证。
	UANS_MeleeWeaponDetection* NotifyDefault = NewObject<UANS_MeleeWeaponDetection>();
	TestEqual(TEXT("未填部位名时 Notify 显示默认名称"), NotifyDefault->GetNotifyName(), FString(TEXT("近战武器检测")));
	NotifyDefault->HitboxChannelName = TEXT("Tail");
	TestEqual(TEXT("填写部位名后 Notify 应展示部位后缀"), NotifyDefault->GetNotifyName(), FString(TEXT("近战武器检测 [Tail]")));

	// 3. 运行时世界验证：CombatWindowComponent 同 Montage 多部位重叠隔离 + AttackRuntimeComponent 多部位并行挂载与单点球形扫掠。
	FBossBrainTestWorld TestWorld;
	if (!TestWorld.Init())
	{
		return false;
	}

	FActorSpawnParameters SpawnParams;
	SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AEscapeBossCharacter* Boss = TestWorld.World->SpawnActor<AEscapeBossCharacter>(
		AEscapeBossCharacter::StaticClass(), FTransform::Identity, SpawnParams);
	if (!TestNotNull(TEXT("应成功生成测试 Boss 角色"), Boss))
	{
		return false;
	}

	UCombatWindowComponent* WindowComp = Boss->FindComponentByClass<UCombatWindowComponent>();
	if (TestNotNull(TEXT("Boss 应持有 CombatWindowComponent"), WindowComp))
	{
		WindowComp->PulseWindow(EscapeGameplayTags::Window_Combat_MeleeDetection, 77, nullptr, nullptr, true, TEXT("Axe"));
		WindowComp->PulseWindow(EscapeGameplayTags::Window_Combat_MeleeDetection, 77, nullptr, nullptr, true, TEXT("Tail"));
		TestEqual(TEXT("同 Montage 不同部位重叠窗口应独立保留 2 条记录"), WindowComp->GetActiveWindowEntryCount(), 2);
		TestTrue(TEXT("Axe 通道应处于开启状态"),
			WindowComp->IsWindowOpenForMontageChannel(EscapeGameplayTags::Window_Combat_MeleeDetection, 77, TEXT("Axe")));
		TestTrue(TEXT("Tail 通道应处于开启状态"),
			WindowComp->IsWindowOpenForMontageChannel(EscapeGameplayTags::Window_Combat_MeleeDetection, 77, TEXT("Tail")));

		WindowComp->EndWindowExplicit(EscapeGameplayTags::Window_Combat_MeleeDetection, 77, TEXT("Axe"));
		TestFalse(TEXT("关闭 Axe 后 Axe 通道应关闭"),
			WindowComp->IsWindowOpenForMontageChannel(EscapeGameplayTags::Window_Combat_MeleeDetection, 77, TEXT("Axe")));
		TestTrue(TEXT("关闭 Axe 不得影响重叠的 Tail 通道"),
			WindowComp->IsWindowOpenForMontageChannel(EscapeGameplayTags::Window_Combat_MeleeDetection, 77, TEXT("Tail")));
		TestTrue(TEXT("仍有 Tail 活跃时聚合 WindowTag 应保持开启"),
			WindowComp->IsWindowOpen(EscapeGameplayTags::Window_Combat_MeleeDetection));

		WindowComp->EndWindowExplicit(EscapeGameplayTags::Window_Combat_MeleeDetection, 77, TEXT("Tail"));
		TestFalse(TEXT("Tail 也关闭后聚合 WindowTag 应归零关闭"),
			WindowComp->IsWindowOpen(EscapeGameplayTags::Window_Combat_MeleeDetection));
		TestEqual(TEXT("全部通道关闭后窗口表应为空"), WindowComp->GetActiveWindowEntryCount(), 0);
	}

	UEscapeAttackRuntimeComponent* Runtime = Boss->FindComponentByClass<UEscapeAttackRuntimeComponent>();
	UEscapeAbilitySystemComponent* ASC = Boss->FindComponentByClass<UEscapeAbilitySystemComponent>();
	if (TestNotNull(TEXT("Boss 应持有 AttackRuntimeComponent"), Runtime) &&
		TestNotNull(TEXT("Boss 应持有 EscapeAbilitySystemComponent"), ASC))
	{
		UStaticMesh* DummyMeshAsset = NewObject<UStaticMesh>(Boss);
		auto AddDummySocket = [DummyMeshAsset](FName Name, const FVector& Loc)
		{
			UStaticMeshSocket* Socket = NewObject<UStaticMeshSocket>(DummyMeshAsset);
			Socket->SocketName = Name;
			Socket->RelativeLocation = Loc;
			DummyMeshAsset->AddSocket(Socket);
		};
		AddDummySocket(TEXT("AxeStart"), FVector(60.f, 0.f, 100.f));
		AddDummySocket(TEXT("AxeEnd"), FVector(220.f, 0.f, 100.f));
		AddDummySocket(TEXT("LeftHand"), FVector(80.f, -70.f, 110.f));
		AddDummySocket(TEXT("TailTip"), FVector(-140.f, 0.f, 80.f));

		UStaticMeshComponent* TestMeshComp = NewObject<UStaticMeshComponent>(Boss);
		TestMeshComp->SetStaticMesh(DummyMeshAsset);
		TestMeshComp->RegisterComponent();

		FEscapeAttackContext Context;
		Context.Attacker = Boss;
		Context.DamageCauser = Boss;
		Context.SourceASC = ASC;
		Context.ActionTag = EscapeGameplayTags::Ability_Combat_BossAttack;
		Context.IncomingAttackTag = EscapeGameplayTags::Ability_Combat_BossAttack;
		Context.DamageMultiplier = 1.f;

		const FEscapeAttackHandle Handle = Runtime->CreateAttack(Context, 1);
		TestTrue(TEXT("应成功创建 Boss 攻击实例句柄"), Handle.IsValid());

		TestTrue(TEXT("应成功挂载斧头双插槽检测器"),
			Runtime->AddMeleeWeaponDetection(Handle, TestMeshComp, TEXT("AxeStart"), TEXT("AxeEnd"), 55.f, 14.f, 128));
		TestTrue(TEXT("应成功并行挂载左手单骨骼球形检测器（EndSocket 留空）"),
			Runtime->AddMeleeWeaponDetection(Handle, TestMeshComp, TEXT("LeftHand"), NAME_None, 45.f, 14.f, 128));
		TestTrue(TEXT("应成功并行挂载尾部单骨骼球形检测器（EndSocket 留空）"),
			Runtime->AddMeleeWeaponDetection(Handle, TestMeshComp, TEXT("TailTip"), NAME_None, 50.f, 14.f, 128));
		TestEqual(TEXT("同一攻击实例应并行持有 3 个活跃部位检测器"), Runtime->GetActiveDetectorCount(Handle), 3);
		TestTrue(TEXT("存在活跃检测器时 RuntimeComponent Tick 应自动开启"), Runtime->IsComponentTickEnabled());

		Runtime->EndDetection(Handle);
		TestEqual(TEXT("EndDetection 后应一次性回收全部 3 个检测器"), Runtime->GetActiveDetectorCount(Handle), 0);
		TestFalse(TEXT("无活跃检测器时 RuntimeComponent Tick 应自动关闭"), Runtime->IsComponentTickEnabled());
		Runtime->EndAttack(Handle);
	}

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FEscapeBossPoiseAndPostureRecoveryTest,
	"EscapeGame.BossBrain.PoiseNoStunlockAndKnockDownRecovery",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FEscapeBossPoiseAndPostureRecoveryTest::RunTest(const FString& Parameters)
{
	FBossBrainTestWorld Fixture;
	if (!TestTrue(TEXT("测试世界初始化成功"), Fixture.Init()))
	{
		return false;
	}

	AEscapeBossCharacter* Boss = Fixture.World->SpawnActor<AEscapeBossCharacter>(FVector::ZeroVector, FRotator::ZeroRotator);
	AAICharacter_1* Target = Fixture.World->SpawnActor<AAICharacter_1>(FVector(300.f, 0.f, 0.f), FRotator::ZeroRotator);
	if (!TestNotNull(TEXT("Boss 生成成功"), Boss) || !TestNotNull(TEXT("Target 生成成功"), Target))
	{
		return false;
	}

	if (UCharacterMovementComponent* MoveComp = Boss->GetCharacterMovement())
	{
		MoveComp->SetMovementMode(MOVE_Walking);
	}

	UBossTacticalBrainComponent* Brain = Boss->GetTacticalBrainComponent();
	UCombatActionArbiterComponent* Arbiter = Boss->CombatArbiterComp;
	UEscapeAbilitySystemComponent* ASC = Boss->GetEscapeAbilitySystemComponent();
	UEscapeAttributeSet* Attributes = Boss->GetAbilityAttributeSet();
	if (!TestNotNull(TEXT("Brain 有效"), Brain) ||
		!TestNotNull(TEXT("Arbiter 有效"), Arbiter) ||
		!TestNotNull(TEXT("ASC 有效"), ASC) ||
		!TestNotNull(TEXT("Attributes 有效"), Attributes))
	{
		return false;
	}

	TestTrue(TEXT("Boss 应默认开启常驻基础韧性（普通受击分流至叠加晃动）"), Arbiter->bRouteNormalHitToAdditiveReaction);

	UCombatReactionProfileDataAsset* BossReactionProfile = NewObject<UCombatReactionProfileDataAsset>(GetTransientPackage(), NAME_None, RF_Transient);
	BossReactionProfile->bPostureReactionEnabled = true;
	BossReactionProfile->HitBreakThreshold = 35.f;
	BossReactionProfile->KnockDownRearmThreshold = 40.f;
	Boss->ReactionProfile = BossReactionProfile;
	ASC->SetReactionProfile(BossReactionProfile);

	Brain->CombatProfile = CreateSampleBossProfile(Boss);
	Brain->SetRandomSeed(19);
	Attributes->InitMaxHealth(500.f);
	Attributes->InitHealth(500.f);
	Attributes->InitMaxPosture(100.f);
	Attributes->InitPosture(100.f);

	auto ApplyBossReactionHit = [ASC, Attributes, Target](float NewPosture, float PostureDelta)
	{
		Attributes->SetPosture(NewPosture);
		FCombatDamageContext Ctx;
		Ctx.InstigatorActor = Target;
		Ctx.ActionTag = EscapeGameplayTags::Ability_Combat_LightCombo;
		Ctx.PostureDamageValue = PostureDelta;
		FCombatDamageResult Res;
		Res.bApplied = true;
		Res.ActualDamage = 12.f;
		Res.bPostureDamageApplied = PostureDelta > 0.f;
		Res.ActualPostureDamage = PostureDelta;
		ASC->DispatchDamageReaction(Ctx, Res);
	};

	// 1. 待机/计划出招期间承受普通轻击：仅分流叠加晃动，不进入 HitReact 硬直也不清空已选招式。
	FName Planned = NAME_None;
	TestTrue(TEXT("Boss 应正常选出待发招式"), Brain->SelectNextMove(Target, 300.f, 0.f, Planned));
	ApplyBossReactionHit(80.f, 20.f);
	TestEqual(TEXT("普通受击不得将 Boss 打入 HitReact 僵直"), Arbiter->GetMasterState(), EMasterCombatState::Idle);
	TestEqual(TEXT("普通受击应累计一次叠加受击反馈"), Arbiter->GetAdditiveReactionCount(), 1);
	TestTrue(TEXT("普通受击不得打断并清空 Boss 的待发战术计划"), Brain->HasPlannedMove());

	// 2. 跌破破势阈值：必须硬控打断进入 Stunned(HitBreak) 并触发 Replan。
	ApplyBossReactionHit(25.f, 55.f);
	TestEqual(TEXT("跌破破势阈值应打断 Boss 进入 Stunned"), Arbiter->GetMasterState(), EMasterCombatState::Stunned);
	TestFalse(TEXT("破势打断必须清空待发战术计划触发 Replan"), Brain->HasPlannedMove());

	// 3. 架势清零进入 KnockDown -> 起身回满架势 -> 解除硬控并可立即选出下一招（即使玩家继续轻击）。
	ApplyBossReactionHit(0.f, 25.f);
	TestEqual(TEXT("架势归零应升级进入 KnockDown"), Arbiter->GetMasterState(), EMasterCombatState::KnockDown);
	TestTrue(TEXT("倒地期应持有 Executable 标签"), ASC->HasMatchingGameplayTag(EscapeGameplayTags::State_Status_Executable));
	TestTrue(TEXT("倒地期应暂停架势自动回复"), Boss->PostureRecoveryComp && Boss->PostureRecoveryComp->IsRecoveryPaused());

	++GFrameCounter;
	Fixture.World->GetTimerManager().Tick(0.016f);
	++GFrameCounter;
	Fixture.World->GetTimerManager().Tick(2.1f);
	TestEqual(TEXT("倒地起身完成后 Boss 应恢复 Idle"), Arbiter->GetMasterState(), EMasterCombatState::Idle);
	TestFalse(TEXT("倒地起身完成后不应再被硬控锁死"), Arbiter->IsHardControlledOrDead());
	TestFalse(TEXT("倒地起身完成后必须清除 Executable 标签"), ASC->HasMatchingGameplayTag(EscapeGameplayTags::State_Status_Executable));
	TestEqual(TEXT("倒地起身完成后架势应回满至 100"), Attributes->GetPosture(), 100.f);

	// 刚起身时玩家立刻继续轻击，Boss 仍应无视轻击打断并立即选出下一招反击。
	ApplyBossReactionHit(85.f, 15.f);
	FName NextMove = NAME_None;
	TestTrue(TEXT("起身后即使立刻挨打，Boss 仍必须能立刻选出下一招执行"), Brain->SelectNextMove(Target, 300.f, 0.f, NextMove));
	TestFalse(TEXT("选出的下一招必须有效"), NextMove.IsNone());

	return true;
}
