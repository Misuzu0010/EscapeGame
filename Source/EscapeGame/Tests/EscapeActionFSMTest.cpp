#include "Misc/AutomationTest.h"

#include "Abilities/GameplayAbilityTypes.h"
#include "AI/AICharacter_1.h"
#include "Animation/AnimMontage.h"
#include "Character/Animation/CharacterAnimData.h"
#include "Character/EscapeGameCharacter.h"
#include "Character/Components/SprintComponent.h"
#include "Combat/CombatReactionProfileDataAsset.h"
#include "Combat/FSM/ActionRequestComponent.h"
#include "Combat/FSM/CombatActionArbiterComponent.h"
#include "Combat/FSM/CombatFSMTypes.h"
#include "Combat/FSM/CombatWindowComponent.h"
#include "Combat/GAS/Abilities/EscapeBossAttackAbility.h"
#include "Combat/GAS/Abilities/EscapeBuffAbility.h"
#include "Combat/GAS/Abilities/EscapeDodgeAbility.h"
#include "Combat/GAS/Abilities/EscapeLightComboAbility.h"
#include "Combat/GAS/Abilities/EscapePowerAttackAbility.h"
#include "Combat/GAS/Abilities/EscapeStanceAbility.h"
#include "Combat/GAS/CombatPostureRecoveryComponent.h"
#include "Combat/GAS/EscapeAbilitySystemComponent.h"
#include "Combat/GAS/EscapeAttributeSet.h"
#include "Core/EscapeGameplayTags.h"
#include "Dialogue/DialogueDefinition.h"
#include "Dialogue/DialogueParticipantComponent.h"
#include "Dialogue/DialogueQuestSubsystem.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Misc/ScopeExit.h"

namespace
{
	struct FFSMTestWorldFixture
	{
		UWorld* World = nullptr;
		bool bBegunPlay = false;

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
			bBegunPlay = true;
			return true;
		}

		~FFSMTestWorldFixture()
		{
			if (World)
			{
				if (bBegunPlay)
				{
					World->EndPlay(EEndPlayReason::Quit);
				}
				if (GEngine)
				{
					GEngine->DestroyWorldContext(World);
				}
				World->DestroyWorld(false);
				World = nullptr;
			}
		}
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FEscapeCombatFSMDualWindowTest,
	"EscapeGame.Combat.FSM.DualWindowLatchAndEmit",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FEscapeCombatFSMDualWindowTest::RunTest(const FString& Parameters)
{
	UActionRequestComponent* Req = NewObject<UActionRequestComponent>(GetTransientPackage(), NAME_None, RF_Transient);
	if (!TestNotNull(TEXT("应成功创建 ActionRequestComponent。"), Req))
	{
		return false;
	}

	const uint32 LightBit = CombatFSMHelpers::ToActionMask(ECombatActionRequest::LightAttack);
	const uint32 DodgeBit = CombatFSMHelpers::ToActionMask(ECombatActionRequest::Dodge);
	const uint32 StanceBit = CombatFSMHelpers::ToActionMask(ECombatActionRequest::Stance);

	// 1. 第一门控(AllowLatch)开放、第二门控(AllowEmit)关闭时：应写入 BufferedMask 但不得立刻进入 ActiveRequestMask。
	Req->NotifyLightAttackPressed();
	Req->AdvanceFrame(0.016f, LightBit, 0u);
	TestTrue(TEXT("Latch 窗内按下轻击必须写入 BufferedMask。"), Req->HasBufferedRequest(ECombatActionRequest::LightAttack));
	TestFalse(TEXT("Emit 窗未开时不得提前发射 ActiveRequestMask。"), Req->HasActiveRequest(ECombatActionRequest::LightAttack));
	Req->FinalizeFrame();

	// 2. 即使按键已经松开，进入 AllowEmit 帧后仍应放行消费；且长按 Stance 的计时不受 bPendingReset 破坏。
	Req->NotifyLightAttackReleased();
	Req->NotifyStancePressed();
	Req->AdvanceFrame(0.05f, LightBit | StanceBit, LightBit);
	TestTrue(TEXT("Emit 窗开启时之前锁存的轻击必须进入 ActiveRequestMask。"), Req->HasActiveRequest(ECombatActionRequest::LightAttack));
	Req->ConsumeRequest(ECombatActionRequest::LightAttack);
	TestTrue(TEXT("消费请求后应置位延迟清栈标记 bPendingReset。"), Req->IsPendingReset());
	Req->FinalizeFrame();

	// 下一帧推入另一项预输入前触发延迟清栈，同时验证 Stance 长按计时持续累加。
	Req->AdvanceFrame(0.10f, DodgeBit | StanceBit, 0u);
	TestTrue(TEXT("bPendingReset 清栈严格晚于 HoldDuration 累加，Stance 时长必须保持累计 (>0.14s)。"),
		Req->GetActionHoldDuration(ECombatActionRequest::Stance) >= 0.14f);
	TestFalse(TEXT("延迟清栈执行后标记应复位。"), Req->IsPendingReset());
	Req->FinalizeFrame();

	// 3. 验证 SuppressMask 松手自解封与“硬件资源不足销毁缓冲 vs 时机未到保留缓冲”。
	Req->NotifyDodgePressed();
	Req->AdvanceFrame(0.016f, DodgeBit, DodgeBit);
	TestTrue(TEXT("按住 Dodge 首次采样应发射请求。"), Req->HasActiveRequest(ECombatActionRequest::Dodge));
	Req->RejectRequest(ECombatActionRequest::Dodge, EActionRejectReason::TimingNotReady);
	TestTrue(TEXT("时机未到被拒(TimingNotReady)时必须保留缓冲，等待落地或窗口开放再发射。"),
		Req->HasBufferedRequest(ECombatActionRequest::Dodge));
	Req->FinalizeFrame();

	Req->AdvanceFrame(0.016f, DodgeBit, DodgeBit);
	Req->RejectRequest(ECombatActionRequest::Dodge, EActionRejectReason::ResourceOrStateBlocked);
	TestFalse(TEXT("体力不足/硬控被拒(ResourceOrStateBlocked)时必须销毁缓冲，防止回精瞬间乱滚。"),
		Req->HasBufferedRequest(ECombatActionRequest::Dodge));
	Req->FinalizeFrame();

	// 长按不松手再次消费 -> Suppress 生效；松开手再按 -> Suppress 自动清除。
	Req->ConsumeRequest(ECombatActionRequest::Dodge);
	Req->FinalizeFrame();
	TestTrue(TEXT("仍按住 Dodge 时消费请求应锁定 SuppressMask 防止连发。"),
		(Req->GetSuppressMask() & DodgeBit) != 0u);
	Req->NotifyDodgeReleased();
	Req->AdvanceFrame(0.016f, DodgeBit, DodgeBit);
	Req->FinalizeFrame();
	TestEqual(TEXT("松开按键并完成帧末 FinalizeFrame 后 SuppressMask 必须自动解封。"), Req->GetSuppressMask(), 0u);

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FEscapeCombatFSMSoulsInputTest,
	"EscapeGame.Combat.FSM.SoulsInputAndInteractSuppression",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FEscapeCombatFSMSoulsInputTest::RunTest(const FString& Parameters)
{
	UActionRequestComponent* Req = NewObject<UActionRequestComponent>(GetTransientPackage(), NAME_None, RF_Transient);
	if (!TestNotNull(TEXT("应成功创建 ActionRequestComponent。"), Req))
	{
		return false;
	}

	const uint32 AllAttackAndDefend =
		CombatFSMHelpers::ToActionMask(ECombatActionRequest::LightAttack) |
		CombatFSMHelpers::ToActionMask(ECombatActionRequest::HeavyAttack) |
		CombatFSMHelpers::ToActionMask(ECombatActionRequest::Stance) |
		CombatFSMHelpers::ToActionMask(ECombatActionRequest::Parry);

	// 按住 Interact 期间禁止触发 R1/R2/L2/L1 起手，防止对话或拾取时误挥刀。
	Req->NotifyInteractPressed();
	Req->NotifyLightAttackPressed();
	Req->NotifyHeavyAttackPressed();
	Req->NotifyStancePressed();
	Req->NotifyParryPressed();
	Req->AdvanceFrame(0.016f, AllAttackAndDefend, AllAttackAndDefend);

	TestEqual(TEXT("按住交互键期间所有攻击/重击/架势/弹反上升沿均应被屏蔽。"), Req->GetPressedEdgeMask() & AllAttackAndDefend, 0u);
	TestEqual(TEXT("被交互屏蔽后不得写入任何攻击/防卫请求队列。"), Req->GetActiveRequestMask(), 0u);
	Req->FinalizeFrame();

	// 松开全部键位后再独立按 R2（HeavyAttack），无需 0.3s 长按延迟即刻发射。
	Req->NotifyInteractReleased();
	Req->NotifyLightAttackReleased();
	Req->NotifyHeavyAttackReleased();
	Req->NotifyStanceReleased();
	Req->NotifyParryReleased();
	Req->AdvanceFrame(0.016f, AllAttackAndDefend, AllAttackAndDefend);
	Req->FinalizeFrame();

	Req->NotifyHeavyAttackPressed();
	Req->AdvanceFrame(0.016f, AllAttackAndDefend, AllAttackAndDefend);
	TestTrue(TEXT("独立 R2 按下当帧即应进入 ActiveRequestMask，零 0.3s 延迟。"),
		Req->HasActiveRequest(ECombatActionRequest::HeavyAttack));
	Req->FinalizeFrame();

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FEscapeCombatFSMWindowHeartbeatTest,
	"EscapeGame.Combat.FSM.WindowHeartbeatAndInstanceIsolation",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FEscapeCombatFSMWindowHeartbeatTest::RunTest(const FString& Parameters)
{
	FFSMTestWorldFixture Fixture;
	if (!TestTrue(TEXT("应成功初始化测试 World。"), Fixture.Init()))
	{
		return false;
	}

	FActorSpawnParameters SpawnParams;
	SpawnParams.ObjectFlags = RF_Transient;
	AActor* TestActor = Fixture.World->SpawnActor<AActor>(AActor::StaticClass(), FTransform::Identity, SpawnParams);
	if (!TestNotNull(TEXT("应生成窗口测试 Actor。"), TestActor))
	{
		return false;
	}
	ON_SCOPE_EXIT
	{
		if (IsValid(TestActor))
		{
			TestActor->Destroy();
		}
	};

	UEscapeAbilitySystemComponent* ASC = NewObject<UEscapeAbilitySystemComponent>(TestActor, NAME_None, RF_Transient);
	UCombatWindowComponent* WindowComp = NewObject<UCombatWindowComponent>(TestActor, NAME_None, RF_Transient);
	TestActor->AddOwnedComponent(ASC);
	TestActor->AddOwnedComponent(WindowComp);
	ASC->RegisterComponent();
	WindowComp->RegisterComponent();
	ASC->InitializeAbilityActorInfo(TestActor, TestActor);

	// 1. MontageInstanceId 隔离测试：编号 101 开启窗口，旧实例 99 发送 EndWindowExplicit 不得关闭 101。
	WindowComp->PulseWindow(EscapeGameplayTags::Window_Combat_DodgeIFrame, 101, nullptr, nullptr, true);
	TestTrue(TEXT("PulseWindow 开启后 WindowComp 与 ASC 都应持有 DodgeIFrame。"),
		WindowComp->IsWindowOpen(EscapeGameplayTags::Window_Combat_DodgeIFrame) &&
		ASC->HasMatchingGameplayTag(EscapeGameplayTags::Window_Combat_DodgeIFrame));

	WindowComp->EndWindowExplicit(EscapeGameplayTags::Window_Combat_DodgeIFrame, 99);
	TestTrue(TEXT("旧 Montage 实例(99) 的 NotifyEnd 严禁关闭新实例(101) 的活跃窗口。"),
		WindowComp->IsWindowOpenForMontage(EscapeGameplayTags::Window_Combat_DodgeIFrame, 101));

	// 2. 第 1 帧刷新仍有心跳，第 2 帧停脉后必须由心跳检查自动关闭并对称清理 ASC LooseTag。
	WindowComp->RefreshAndPruneWindows(0.016f);
	TestTrue(TEXT("当前纪元已续脉的窗口应维持开放。"),
		WindowComp->IsWindowOpen(EscapeGameplayTags::Window_Combat_DodgeIFrame));

	WindowComp->RefreshAndPruneWindows(0.016f);
	TestFalse(TEXT("连续两帧停脉未收到心跳的合成窗口必须自动过期清除。"),
		WindowComp->IsWindowOpen(EscapeGameplayTags::Window_Combat_DodgeIFrame));
	TestFalse(TEXT("窗口过期关闭后 ASC 上的 LooseTag 必须对称移除，严禁残留无敌。"),
		ASC->HasMatchingGameplayTag(EscapeGameplayTags::Window_Combat_DodgeIFrame));

	// 3. 被动抢占强制全清验证
	WindowComp->PulseWindow(EscapeGameplayTags::Window_Combat_Combo, 202, nullptr, nullptr, true);
	WindowComp->PulseWindow(EscapeGameplayTags::Window_Combat_Parry, 202, nullptr, nullptr, true);
	WindowComp->ForceCloseAllWindows(false);
	TestEqual(TEXT("ForceCloseAllWindows 后所有活跃窗口条目必须归零。"), WindowComp->GetActiveWindowEntryCount(), 0);
	TestFalse(TEXT("ForceCloseAllWindows 后 Combo 标签必须清空。"), ASC->HasMatchingGameplayTag(EscapeGameplayTags::Window_Combat_Combo));
	TestFalse(TEXT("ForceCloseAllWindows 后 Parry 标签必须清空。"), ASC->HasMatchingGameplayTag(EscapeGameplayTags::Window_Combat_Parry));

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FEscapeCombatFSMArbiterPreemptionTest,
	"EscapeGame.Combat.FSM.ArbiterPassivePreemptionAndLocks",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FEscapeCombatFSMArbiterPreemptionTest::RunTest(const FString& Parameters)
{
	FFSMTestWorldFixture Fixture;
	if (!TestTrue(TEXT("应成功初始化 Arbiter 测试 World。"), Fixture.Init()))
	{
		return false;
	}

	FActorSpawnParameters SpawnParams;
	SpawnParams.ObjectFlags = RF_Transient;
	AAICharacter_1* TestChar = Fixture.World->SpawnActor<AAICharacter_1>(AAICharacter_1::StaticClass(), FTransform::Identity, SpawnParams);
	if (!TestNotNull(TEXT("应成功生成搭载完整 4 层 FSM 组件的测试角色。"), TestChar))
	{
		return false;
	}
	ON_SCOPE_EXIT
	{
		if (IsValid(TestChar))
		{
			TestChar->Destroy();
		}
	};

	UEscapeAbilitySystemComponent* ASC = TestChar->GetEscapeAbilitySystemComponent();
	UEscapeAttributeSet* Attributes = TestChar->GetAbilityAttributeSet();
	UCombatActionArbiterComponent* Arbiter = TestChar->CombatArbiterComp;
	UCombatWindowComponent* WindowComp = TestChar->CombatWindowComp;
	UActionRequestComponent* ActionReq = TestChar->ActionRequestComp;
	if (!TestNotNull(TEXT("ASC 有效"), ASC) ||
		!TestNotNull(TEXT("Attributes 有效"), Attributes) ||
		!TestNotNull(TEXT("Arbiter 有效"), Arbiter) ||
		!TestNotNull(TEXT("WindowComp 有效"), WindowComp) ||
		!TestNotNull(TEXT("ActionReq 有效"), ActionReq))
	{
		return false;
	}

	// 空测试世界无地形碰撞体，将角色移动模式明确设为步行以模拟地面站立测试。
	if (UCharacterMovementComponent* Movement = TestChar->GetCharacterMovement())
	{
		Movement->SetMovementMode(MOVE_Walking);
	}

	TestEqual(TEXT("初始权威主态必须为 Idle。"), Arbiter->GetMasterState(), EMasterCombatState::Idle);
	TestTrue(TEXT("Idle 时 ASC 应拥有 State.Master.Idle。"), ASC->HasMatchingGameplayTag(EscapeGameplayTags::State_Master_Idle));
	TestTrue(TEXT("Idle 时允许 Sprint。"), Arbiter->CanSprint());

	// 1. 模拟处于 Attacking 态时禁用 Sprint 并在持 SuperArmor 承受常规 Hit 时不打断主动动作。
	Arbiter->NotifyCombatAbilityActivated(nullptr, EMasterCombatState::Attacking, EscapeGameplayTags::Ability_Combat_LightCombo, 2);
	TestFalse(TEXT("Attacking 主态期间 CanSprint() 必须返回 false（根治挥刀加移速 Bug）。"), Arbiter->CanSprint());
	TestEqual(TEXT("ComboCount 应与 Arbiter 上下文同步为 2。"), Arbiter->GetCurrentComboCount(), 2);

	ASC->AddLooseGameplayTag(EscapeGameplayTags::State_Status_SuperArmor);
	const bool bInterruptedWithSuperArmor = Arbiter->EnterPassiveReactionState(
		EDamageReactionType::Hit, EscapeGameplayTags::Ability_Combat_EnemyMelee, nullptr, 0.2f);
	TestFalse(TEXT("持 SuperArmor 承受常规受击不得打断当前攻击主态。"), bInterruptedWithSuperArmor);
	TestEqual(TEXT("Additive 霸体分流计数必须递增为 1。"), Arbiter->GetAdditiveReactionCount(), 1);
	TestEqual(TEXT("霸体承受常规受击后主态仍应保持 Attacking。"), Arbiter->GetMasterState(), EMasterCombatState::Attacking);
	ASC->RemoveLooseGameplayTag(EscapeGameplayTags::State_Status_SuperArmor);

	// 2. Stun 抢占：强制结束攻击，清空残留窗口并由 Arbiter 原子写入 State.Debuff.Stun。
	WindowComp->PulseWindow(EscapeGameplayTags::Window_Combat_DodgeIFrame, 303, nullptr, nullptr, true);
	const bool bInterruptedByStun = Arbiter->EnterPassiveReactionState(
		EDamageReactionType::Stun, EscapeGameplayTags::Ability_Combat_BossAttack, nullptr, 0.5f);
	TestTrue(TEXT("硬控 Stun 必须抢占主动攻击态。"), bInterruptedByStun);
	TestEqual(TEXT("Stun 抢占后主态应切至 Stunned。"), Arbiter->GetMasterState(), EMasterCombatState::Stunned);
	TestTrue(TEXT("Stun 态应同步写入 State.Debuff.Stun 标签。"), ASC->HasMatchingGameplayTag(EscapeGameplayTags::State_Debuff_Stun));
	TestFalse(TEXT("Stun 抢占后此前挂起的窗口标签必须清空。"), ASC->HasMatchingGameplayTag(EscapeGameplayTags::Window_Combat_DodgeIFrame));
	TestEqual(TEXT("被抢占后连段计数应清零。"), Arbiter->GetCurrentComboCount(), 0);

	Arbiter->ExitPassiveReactionState(EMasterCombatState::Stunned);
	TestFalse(TEXT("退出 Stunned 后 State.Debuff.Stun 必须对称移除。"), ASC->HasMatchingGameplayTag(EscapeGameplayTags::State_Debuff_Stun));
	TestEqual(TEXT("退出 Stunned 后应回归中立 Idle。"), Arbiter->GetMasterState(), EMasterCombatState::Idle);

	// 3. State.Lock.DeathDeferred 跨层延迟死亡锁契约（对标处决收尾期不提前死亡）。
	ASC->AddLooseGameplayTag(EscapeGameplayTags::State_Lock_DeathDeferred);
	Attributes->SetHealth(0.f);
	Arbiter->RequestDeferredDeath();
	Arbiter->StepFSMFrame(0.016f);
	TestNotEqual(TEXT("持 State.Lock.DeathDeferred 期间不得提前进入 Dead 终态。"), Arbiter->GetMasterState(), EMasterCombatState::Dead);

	ASC->RemoveLooseGameplayTag(EscapeGameplayTags::State_Lock_DeathDeferred);
	Arbiter->StepFSMFrame(0.016f);
	TestEqual(TEXT("解除 DeathDeferred 锁后下一帧被动栈必须立即结算为 Dead。"), Arbiter->GetMasterState(), EMasterCombatState::Dead);
	TestTrue(TEXT("Dead 终态必须确保 Action.State.Dead 标签存在。"), ASC->HasMatchingGameplayTag(EscapeGameplayTags::Action_State_Dead));

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FEscapeCombatFSMNonCombatClosureTest,
	"EscapeGame.Combat.FSM.NonCombatClosureAndRespawn",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FEscapeCombatFSMNonCombatClosureTest::RunTest(const FString& Parameters)
{
	// 1. 校验 AEscapeGameCharacter 抽象 CDO 上第一人称视角已彻底退役（不加载含第三方 VRM 节点的美术 BP）。
	if (const AEscapeGameCharacter* DefaultCharacter = GetDefault<AEscapeGameCharacter>())
	{
		TestNull(TEXT("第一人称组件必须退役为 nullptr。"), DefaultCharacter->FirstPersonCameraComponent.Get());
		TestFalse(TEXT("IsUsingFirstPersonCamera() 必须恒为 false。"), DefaultCharacter->IsUsingFirstPersonCamera());
	}

	FFSMTestWorldFixture Fixture;
	if (!TestTrue(TEXT("应成功初始化 NonCombatClosure 测试 World。"), Fixture.Init()))
	{
		return false;
	}

	FActorSpawnParameters SpawnParams;
	SpawnParams.ObjectFlags = RF_Transient;
	AAICharacter_1* TestChar = Fixture.World->SpawnActor<AAICharacter_1>(AAICharacter_1::StaticClass(), FTransform::Identity, SpawnParams);
	if (!TestNotNull(TEXT("测试角色有效"), TestChar))
	{
		return false;
	}
	ON_SCOPE_EXIT
	{
		if (IsValid(TestChar))
		{
			TestChar->Destroy();
		}
	};

	UCharacterMovementComponent* Movement = TestChar->GetCharacterMovement();
	UEscapeAbilitySystemComponent* ASC = TestChar->GetEscapeAbilitySystemComponent();
	UCombatActionArbiterComponent* Arbiter = TestChar->CombatArbiterComp;
	if (!TestNotNull(TEXT("Movement 有效"), Movement) ||
		!TestNotNull(TEXT("ASC 有效"), ASC) ||
		!TestNotNull(TEXT("Arbiter 有效"), Arbiter))
	{
		return false;
	}

	Movement->SetMovementMode(MOVE_Walking);
	Movement->GetNavAgentPropertiesRef().bCanCrouch = true;

	// 2. 下蹲 <-> 战斗联动：地面可蹲，步进写入 State.Master.Crouching；出招自动起身 UnCrouch。
	TestTrue(TEXT("Idle 接地态应允许 CanCrouch()。"), Arbiter->CanCrouch());
	TestChar->Crouch();
	Movement->bWantsToCrouch = true;
	Movement->Crouch(false);
	TestTrue(TEXT("Character 应进入蹲伏标记 bIsCrouched。"), TestChar->bIsCrouched);
	Arbiter->StepFSMFrame(0.016f);
	TestEqual(TEXT("蹲伏中 Neutral 同步主态应为 Crouching。"), Arbiter->GetMasterState(), EMasterCombatState::Crouching);
	TestTrue(TEXT("应挂起 State.Master.Crouching 标签。"), ASC->HasMatchingGameplayTag(EscapeGameplayTags::State_Master_Crouching));

	Arbiter->NotifyCombatAbilityActivated(nullptr, EMasterCombatState::Attacking, EscapeGameplayTags::Ability_Combat_LightCombo, 1);
	TestFalse(TEXT("进入 Attacking 态时必须自动起身（bIsCrouched = false）。"), TestChar->bIsCrouched);
	TestFalse(TEXT("Attacking 态下不得允许 CanCrouch()。"), Arbiter->CanCrouch());
	TestFalse(TEXT("Attacking 态下不得允许 CanInteract()。"), Arbiter->CanInteract());
	TestFalse(TEXT("Attacking 态下不得开启交互保护态。"), Arbiter->BeginInteractionState(0.2f));

	// 退回中立后再测世界交互占有态
	Arbiter->ResetForRespawn();
	TestTrue(TEXT("重置回 Idle 后应允许 CanInteract()。"), Arbiter->CanInteract());
	TestTrue(TEXT("Idle 态应允许进入 Interacting 保护态。"), Arbiter->BeginInteractionState(0.2f));
	TestEqual(TEXT("主态应为 Interacting。"), Arbiter->GetMasterState(), EMasterCombatState::Interacting);
	TestTrue(TEXT("应拥有 State.Master.Interacting 标签。"), ASC->HasMatchingGameplayTag(EscapeGameplayTags::State_Master_Interacting));
	Arbiter->StepFSMFrame(0.25f);
	TestEqual(TEXT("交互时长结束后主态应自动回归 Idle。"), Arbiter->GetMasterState(), EMasterCombatState::Idle);

	// 3. 对话开启门禁：探索脱战允许普通对话；交战警戒或出招硬控拦截普通对话（仅强制对白放行非出招中）。
	UGameInstance* GameInstance = NewObject<UGameInstance>(GetTransientPackage());
	UDialogueQuestSubsystem* DialogueSubsystem = NewObject<UDialogueQuestSubsystem>(GameInstance);
	UDialogueDefinition* Dialogue = NewObject<UDialogueDefinition>(GetTransientPackage());
	UDialogueParticipantComponent* Participant = NewObject<UDialogueParticipantComponent>(TestChar);
	Participant->RegisterComponent();
	Dialogue->DialogueID = EscapeGameplayTags::Dialogue_Gatekeeper_Intro;
	Dialogue->StartNodeID = EscapeGameplayTags::Dialogue_Node_Gatekeeper_Root;
	FDialogueNode RootNode;
	RootNode.NodeID = EscapeGameplayTags::Dialogue_Node_Gatekeeper_Root;
	RootNode.NodeType = EDialogueNodeType::Line;
	RootNode.SpeakerText = FText::FromString(TEXT("止步。"));
	Dialogue->Nodes.Add(RootNode);
	Participant->bCanTalk = true;
	Participant->DialogueDefinition = Dialogue;

	TestTrue(TEXT("探索脱战 Idle 下应允许开启普通对话。"), DialogueSubsystem->StartConversation(TestChar, Participant));
	TestTrue(TEXT("关闭对话应成功。"), DialogueSubsystem->EndConversation(EInterruptReason::NormalEnd));

	Arbiter->EnterCombatMode();
	TestFalse(TEXT("交战警戒态下必须拒绝开启普通非强制对话。"), DialogueSubsystem->StartConversation(TestChar, Participant));

	Participant->bForceDialogueBeforeCombat = true;
	Participant->TriggerMode = EDialogueTriggerMode::ForcedBeforeCombat;
	TestTrue(TEXT("战前强制对话（ForcedBeforeCombat）在非出招/非硬控中仍允许触发。"), DialogueSubsystem->StartConversation(TestChar, Participant));
	DialogueSubsystem->EndConversation(EInterruptReason::NormalEnd);

	Arbiter->EnterPassiveReactionState(EDamageReactionType::Hit, EscapeGameplayTags::Ability_Combat_EnemyMelee, nullptr, 0.2f);
	TestFalse(TEXT("HitReact 硬直态连强制对话也必须被拦截。"), DialogueSubsystem->StartConversation(TestChar, Participant));

	// 4. Dead -> ResetForRespawn 复活重置闭环验证
	Arbiter->EnterPassiveReactionState(EDamageReactionType::Death, EscapeGameplayTags::Ability_Combat_BossAttack, nullptr, 1.0f);
	TestEqual(TEXT("进入死亡终态后主态应为 Dead。"), Arbiter->GetMasterState(), EMasterCombatState::Dead);
	Arbiter->ResetForRespawn();
	TestEqual(TEXT("ResetForRespawn 后主态必须回归 Idle。"), Arbiter->GetMasterState(), EMasterCombatState::Idle);
	TestFalse(TEXT("ResetForRespawn 后 GAS ASC 必须清除 IsDeathApplied()。"), ASC->IsDeathApplied());
	TestFalse(TEXT("ResetForRespawn 后必须移除 Action.State.Dead。"), ASC->HasMatchingGameplayTag(EscapeGameplayTags::Action_State_Dead));
	TestFalse(TEXT("ResetForRespawn 后应脱离交战态。"), Arbiter->IsInCombat());

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FEscapeCombatFSMExplorationCombatModeTest,
	"EscapeGame.Combat.FSM.ExplorationCombatModeAndFreeSprint",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FEscapeCombatFSMExplorationCombatModeTest::RunTest(const FString& Parameters)
{
	FFSMTestWorldFixture Fixture;
	if (!TestTrue(TEXT("应成功初始化 ExplorationCombatMode 测试 World。"), Fixture.Init()))
	{
		return false;
	}

	FActorSpawnParameters SpawnParams;
	SpawnParams.ObjectFlags = RF_Transient;
	AAICharacter_1* TestChar = Fixture.World->SpawnActor<AAICharacter_1>(AAICharacter_1::StaticClass(), FTransform::Identity, SpawnParams);
	if (!TestNotNull(TEXT("测试角色有效"), TestChar))
	{
		return false;
	}
	ON_SCOPE_EXIT
	{
		if (IsValid(TestChar))
		{
			TestChar->Destroy();
		}
	};

	USprintComponent* Sprint = NewObject<USprintComponent>(TestChar, TEXT("TestSprintComp"));
	Sprint->RegisterComponent();
	Sprint->AbilitySystemComponent = TestChar->GetEscapeAbilitySystemComponent();
	Sprint->AbilityAttributeSet = TestChar->GetAbilityAttributeSet();
	Sprint->CombatArbiterComp = TestChar->CombatArbiterComp;
	Sprint->OwnerCharacter = TestChar;
	Sprint->MovementComp = TestChar->GetCharacterMovement();

	UCharacterMovementComponent* Movement = TestChar->GetCharacterMovement();
	UEscapeAbilitySystemComponent* ASC = TestChar->GetEscapeAbilitySystemComponent();
	UEscapeAttributeSet* Attributes = TestChar->GetAbilityAttributeSet();
	UCombatActionArbiterComponent* Arbiter = TestChar->CombatArbiterComp;
	if (!TestNotNull(TEXT("Movement 有效"), Movement) ||
		!TestNotNull(TEXT("ASC 有效"), ASC) ||
		!TestNotNull(TEXT("Attributes 有效"), Attributes) ||
		!TestNotNull(TEXT("Arbiter 有效"), Arbiter))
	{
		return false;
	}

	Movement->SetMovementMode(MOVE_Walking);
	Movement->Velocity = FVector(450.f, 0.f, 0.f);
	Arbiter->OutOfCombatDelaySeconds = 1.0f;

	// 1. 初始必为 OutOfCombat；冲刺不消耗耐力（即使残血低耐力也可跑图）。
	Arbiter->StepFSMFrame(0.016f);
	TestEqual(TEXT("初始探索模式必须为 OutOfCombat。"), Arbiter->GetCombatMode(), EExplorationCombatMode::OutOfCombat);
	TestTrue(TEXT("应拥有 State.CombatMode.OutOfCombat 标签。"), ASC->HasMatchingGameplayTag(EscapeGameplayTags::State_CombatMode_OutOfCombat));

	Attributes->SetStamina(5.f);
	Sprint->SetMovementInputActive(true);
	Sprint->StartSprinting();
	Sprint->TickComponent(0.1f, LEVELTICK_All, nullptr);
	Arbiter->StepFSMFrame(0.1f);
	TestTrue(TEXT("探索脱战态下冲刺应生效。"), Sprint->ReturnSprintState());
	TestTrue(TEXT("探索脱战冲刺不得消耗耐力，应维持不低于 5.0。"), Attributes->GetStamina() >= 5.f);
	TestEqual(TEXT("脱战冲刺主态应同步为 Sprinting。"), Arbiter->GetMasterState(), EMasterCombatState::Sprinting);

	// 2. 进入交战警戒态：标签切换至 InCombat，且冲刺正常消耗耐力。
	Arbiter->EnterCombatMode();
	TestTrue(TEXT("EnterCombatMode 后 IsInCombat 必须为 true。"), Arbiter->IsInCombat());
	TestTrue(TEXT("应拥有 State.CombatMode.InCombat 标签。"), ASC->HasMatchingGameplayTag(EscapeGameplayTags::State_CombatMode_InCombat));

	Attributes->SetStamina(50.f);
	Sprint->TickComponent(0.25f, LEVELTICK_All, nullptr);
	TestTrue(TEXT("交战警戒态下冲刺必须正常扣减耐力（< 50.0）。"), Attributes->GetStamina() < 50.f);

	// 3. 脱战超时自动回落 + 外部遭遇威胁持续保持交战。
	Sprint->StopSprinting();
	Arbiter->StepFSMFrame(1.1f);
	TestEqual(TEXT("超过 OutOfCombatDelaySeconds 且无锁/无威胁后应自动退回 OutOfCombat。"),
		Arbiter->GetCombatMode(), EExplorationCombatMode::OutOfCombat);

	Arbiter->SetExternalCombatThreatActive(true);
	TestTrue(TEXT("外部遭遇威胁激活时应立刻进入 InCombat。"), Arbiter->IsInCombat());
	Arbiter->StepFSMFrame(2.0f);
	TestTrue(TEXT("外部遭遇威胁持续期间即使空闲也不得提前脱战。"), Arbiter->IsInCombat());

	Arbiter->SetExternalCombatThreatActive(false);
	Arbiter->StepFSMFrame(1.1f);
	TestFalse(TEXT("外部遭遇威胁解除且过脱战期后应恢复 OutOfCombat。"), Arbiter->IsInCombat());

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FEscapeCombatFSMStanceAtomicTransitionTest,
	"EscapeGame.Combat.FSM.StanceAtomicTransition",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FEscapeCombatFSMStanceAtomicTransitionTest::RunTest(const FString& Parameters)
{
	FFSMTestWorldFixture Fixture;
	if (!TestTrue(TEXT("应成功初始化 StanceAtomicTransition 测试 World。"), Fixture.Init()))
	{
		return false;
	}

	FActorSpawnParameters SpawnParams;
	SpawnParams.ObjectFlags = RF_Transient;
	AAICharacter_1* TestChar = Fixture.World->SpawnActor<AAICharacter_1>(
		AAICharacter_1::StaticClass(), FTransform::Identity, SpawnParams);
	if (!TestNotNull(TEXT("原生测试角色有效"), TestChar))
	{
		return false;
	}
	ON_SCOPE_EXIT
	{
		if (IsValid(TestChar))
		{
			TestChar->Destroy();
		}
	};

	UEscapeAbilitySystemComponent* ASC = TestChar->GetEscapeAbilitySystemComponent();
	UEscapeAttributeSet* Attributes = TestChar->GetAbilityAttributeSet();
	UCombatActionArbiterComponent* Arbiter = TestChar->CombatArbiterComp;
	UActionRequestComponent* ActionReq = TestChar->ActionRequestComp;
	UCharacterMovementComponent* Movement = TestChar->GetCharacterMovement();
	if (!TestNotNull(TEXT("ASC 有效"), ASC) ||
		!TestNotNull(TEXT("Attributes 有效"), Attributes) ||
		!TestNotNull(TEXT("Arbiter 有效"), Arbiter) ||
		!TestNotNull(TEXT("ActionReq 有效"), ActionReq) ||
		!TestNotNull(TEXT("Movement 有效"), Movement))
	{
		return false;
	}

	Movement->SetMovementMode(MOVE_Walking);
	Attributes->InitMaxStamina(100.f);
	Attributes->SetStamina(5.f);

	const FGameplayAbilitySpecHandle StanceHandle = ASC->GiveAbility(
		FGameplayAbilitySpec(UEscapeStanceAbility::StaticClass(), 1, INDEX_NONE, TestChar));
	ASC->GiveAbility(FGameplayAbilitySpec(UEscapeDodgeAbility::StaticClass(), 1, INDEX_NONE, TestChar));
	ASC->GiveAbility(FGameplayAbilitySpec(UEscapePowerAttackAbility::StaticClass(), 1, INDEX_NONE, TestChar));
	const FGameplayAbilitySpecHandle LightHandle = ASC->GiveAbility(
		FGameplayAbilitySpec(UEscapeLightComboAbility::StaticClass(), 1, INDEX_NONE, TestChar));

	// 1. 按住 L2 进入架势主态（UEscapeStanceAbility 无 Montage 也可完整激活并持有 Action.State.Stance）。
	ActionReq->NotifyStancePressed();
	Arbiter->StepFSMFrame(0.016f);
	const FGameplayAbilitySpec* StanceSpec = ASC->FindAbilitySpecFromHandle(StanceHandle);
	TestEqual(TEXT("按住架势后主态必须进入 Stance。"), Arbiter->GetMasterState(), EMasterCombatState::Stance);
	TestTrue(TEXT("架势能力必须处于活跃状态。"), StanceSpec && StanceSpec->IsActive());
	TestTrue(TEXT("ASC 必须持有 Action.State.Stance 标签。"),
		ASC->HasMatchingGameplayTag(EscapeGameplayTags::Action_State_Stance));

	// 2. 缺精状态下请求闪避/重击：两阶段原子预检拒绝，绝不误断当前架势。
	TestFalse(TEXT("耐力不足（5 < 15）时闪避预检必须返回 false。"),
		Arbiter->CanActivateCombatAbilityByTag(EscapeGameplayTags::Ability_Combat_Dodge));
	TestFalse(TEXT("缺精/缺条件时重击预检必须返回 false。"),
		Arbiter->CanActivateCombatAbilityByTag(EscapeGameplayTags::Ability_Combat_PowerAttack));

	ActionReq->NotifyDodgePressed();
	ActionReq->NotifyHeavyAttackPressed();
	Arbiter->StepFSMFrame(0.016f);
	StanceSpec = ASC->FindAbilitySpecFromHandle(StanceHandle);
	TestEqual(TEXT("缺精请求切招失败后必须保持在 Stance 主态，不得误断架势。"),
		Arbiter->GetMasterState(), EMasterCombatState::Stance);
	TestTrue(TEXT("缺精切招失败后架势能力仍必须保持 Active。"), StanceSpec && StanceSpec->IsActive());
	TestTrue(TEXT("缺精切招失败后 Action.State.Stance 标签不得丢失。"),
		ASC->HasMatchingGameplayTag(EscapeGameplayTags::Action_State_Stance));
	TestFalse(TEXT("未成功派生的架势切招不得残留脏 bDerivedFromStance 标记。"), Arbiter->IsDerivedFromStance());
	ActionReq->NotifyDodgeReleased();
	ActionReq->NotifyHeavyAttackReleased();
	ActionReq->ClearAllBuffers(false);

	// 3. 合法架势切招原子过渡：旧架势结束回调不得触发伪 Idle 或抹除 bDerivedFromStance。
	FGameplayAbilitySpec* LightSpec = ASC->FindAbilitySpecFromHandle(LightHandle);
	UEscapeLightComboAbility* LightAbilityInstance = LightSpec
		? Cast<UEscapeLightComboAbility>(LightSpec->GetPrimaryInstance())
		: nullptr;
	if (!TestNotNull(TEXT("轻击连招实例有效"), LightAbilityInstance))
	{
		return false;
	}
	UCharacterAnimData* TransientAnimData = NewObject<UCharacterAnimData>(GetTransientPackage());
	UAnimMontage* TransientMontage = NewObject<UAnimMontage>(GetTransientPackage());
	FCombatActionDefinition Light1Def;
	Light1Def.Montage = TransientMontage;
	TransientAnimData->CombatActionMap.Add(EscapeGameplayTags::Action_Combat_Light_1, Light1Def);
	LightAbilityInstance->CombatData = TransientAnimData;

	bool bStanceEndedObserved = false;
	bool bDerivedPreservedAtStanceEnd = false;
	bool bPseudoIdleDuringTransition = false;
	const FDelegateHandle EndedHandle = ASC->OnAbilityEnded.AddLambda(
		[&](const FAbilityEndedData& EndedData)
		{
			if (EndedData.AbilitySpecHandle == StanceHandle)
			{
				bStanceEndedObserved = true;
				bDerivedPreservedAtStanceEnd = Arbiter->IsDerivedFromStance();
				bPseudoIdleDuringTransition = (Arbiter->GetMasterState() == EMasterCombatState::Idle);
			}
		});

	bool bLightActivatedObserved = false;
	bool bStanceAlreadyEndedBeforeLight = false;
	bool bDerivedPreservedAtTargetActivation = false;
	const FDelegateHandle ActivatedHandle = ASC->AbilityActivatedCallbacks.AddLambda(
		[&](UGameplayAbility* ActivatedAbility)
		{
			if (ActivatedAbility && ActivatedAbility->GetAssetTags().HasTag(EscapeGameplayTags::Ability_Combat_LightCombo))
			{
				bLightActivatedObserved = true;
				const FGameplayAbilitySpec* CurStanceSpec = ASC->FindAbilitySpecFromHandle(StanceHandle);
				bStanceAlreadyEndedBeforeLight = !CurStanceSpec || !CurStanceSpec->IsActive();
				bDerivedPreservedAtTargetActivation = Arbiter->IsDerivedFromStance();
			}
		});
	ON_SCOPE_EXIT
	{
		if (IsValid(ASC))
		{
			ASC->OnAbilityEnded.Remove(EndedHandle);
			ASC->AbilityActivatedCallbacks.Remove(ActivatedHandle);
		}
	};

	ActionReq->NotifyLightAttackPressed();
	Arbiter->StepFSMFrame(0.016f);

	TestTrue(TEXT("架势派生切招时旧架势能力应被原子取消结束。"), bStanceEndedObserved);
	TestFalse(TEXT("原子过渡期旧架势结束不得触发伪 Idle 状态跳变。"), bPseudoIdleDuringTransition);
	TestTrue(TEXT("原子过渡期旧架势结束不得经 ResetAttackCombo 抹除 bDerivedFromStance。"), bDerivedPreservedAtStanceEnd);
	TestTrue(TEXT("目标派生能力应成功触发激活回调。"), bLightActivatedObserved);
	TestTrue(TEXT("目标能力激活前旧架势应已对称结束。"), bStanceAlreadyEndedBeforeLight);
	TestTrue(TEXT("目标能力激活瞬间必须完整观测到 bDerivedFromStance == true。"), bDerivedPreservedAtTargetActivation);

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FEscapeCombatFSMPassivePriorityAndDeathTest,
	"EscapeGame.Combat.FSM.PassivePriorityAndDeathSettlement",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FEscapeCombatFSMPassivePriorityAndDeathTest::RunTest(const FString& Parameters)
{
	// 1. 静态单调优先级表契约：Dead(4) > Execution(3) > KnockDown(2) > Stunned(1) > HitReact(0)。
	TestTrue(TEXT("Dead 优先级必须严格高于 Execution。"),
		CombatFSMHelpers::GetPassiveReactionPriority(EMasterCombatState::Dead) >
		CombatFSMHelpers::GetPassiveReactionPriority(EMasterCombatState::Execution));
	TestTrue(TEXT("Execution 优先级必须严格高于 KnockDown。"),
		CombatFSMHelpers::GetPassiveReactionPriority(EMasterCombatState::Execution) >
		CombatFSMHelpers::GetPassiveReactionPriority(EMasterCombatState::KnockDown));
	TestTrue(TEXT("KnockDown 优先级必须严格高于 Stunned。"),
		CombatFSMHelpers::GetPassiveReactionPriority(EMasterCombatState::KnockDown) >
		CombatFSMHelpers::GetPassiveReactionPriority(EMasterCombatState::Stunned));
	TestTrue(TEXT("Stunned 优先级必须严格高于 HitReact。"),
		CombatFSMHelpers::GetPassiveReactionPriority(EMasterCombatState::Stunned) >
		CombatFSMHelpers::GetPassiveReactionPriority(EMasterCombatState::HitReact));
	TestTrue(TEXT("HitReact 必须具有非负被动优先级。"),
		CombatFSMHelpers::GetPassiveReactionPriority(EMasterCombatState::HitReact) >= 0);
	TestTrue(TEXT("中立 Idle 不属于被动受控态（优先级 < 0）。"),
		CombatFSMHelpers::GetPassiveReactionPriority(EMasterCombatState::Idle) < 0);

	FFSMTestWorldFixture Fixture;
	if (!TestTrue(TEXT("应成功初始化 PassivePriority 测试 World。"), Fixture.Init()))
	{
		return false;
	}

	FActorSpawnParameters SpawnParams;
	SpawnParams.ObjectFlags = RF_Transient;
	AAICharacter_1* TestChar = Fixture.World->SpawnActor<AAICharacter_1>(
		AAICharacter_1::StaticClass(), FTransform::Identity, SpawnParams);
	if (!TestNotNull(TEXT("原生测试角色有效"), TestChar))
	{
		return false;
	}
	ON_SCOPE_EXIT
	{
		if (IsValid(TestChar))
		{
			TestChar->Destroy();
		}
	};

	UEscapeAbilitySystemComponent* ASC = TestChar->GetEscapeAbilitySystemComponent();
	UCombatActionArbiterComponent* Arbiter = TestChar->CombatArbiterComp;
	UCharacterMovementComponent* Movement = TestChar->GetCharacterMovement();
	if (!TestNotNull(TEXT("ASC 有效"), ASC) ||
		!TestNotNull(TEXT("Arbiter 有效"), Arbiter) ||
		!TestNotNull(TEXT("Movement 有效"), Movement))
	{
		return false;
	}

	Movement->SetMovementMode(MOVE_Walking);

	// 2. Stunned 态绝不被普通 Hit 降级剥离硬控标签，且可单调升级至 KnockDown。
	TestTrue(TEXT("应成功进入 Stunned 硬控态。"),
		Arbiter->EnterPassiveReactionState(EDamageReactionType::Stun, EscapeGameplayTags::Ability_Combat_BossAttack, nullptr, 0.5f));
	TestEqual(TEXT("主态应为 Stunned。"), Arbiter->GetMasterState(), EMasterCombatState::Stunned);
	TestTrue(TEXT("应持有 State.Debuff.Stun 标签（由 GAS UEscapeStunEffect 授予）。"), ASC->HasMatchingGameplayTag(EscapeGameplayTags::State_Debuff_Stun));

	TestFalse(TEXT("Stunned 期间普通 Hit 必须被单调优先级表拒绝，不得降级。"),
		Arbiter->EnterPassiveReactionState(EDamageReactionType::Hit, EscapeGameplayTags::Ability_Combat_EnemyMelee, nullptr, 0.2f));
	TestEqual(TEXT("拒绝降级后主态仍必须保持 Stunned。"), Arbiter->GetMasterState(), EMasterCombatState::Stunned);
	TestTrue(TEXT("拒绝降级后 State.Debuff.Stun 标签必须完整保留。"),
		ASC->HasMatchingGameplayTag(EscapeGameplayTags::State_Debuff_Stun));

	// 3. 升级至 KnockDown 后，普通 Hit 与 Stun 均不得降级覆盖 KnockDown。
	TestTrue(TEXT("KnockDown 优先级高于 Stunned，应允许单调升级。"),
		Arbiter->EnterPassiveReactionState(EDamageReactionType::KnockDown, EscapeGameplayTags::Ability_Combat_BossAttack, nullptr, 0.8f));
	TestEqual(TEXT("升级后主态应为 KnockDown。"), Arbiter->GetMasterState(), EMasterCombatState::KnockDown);
	TestTrue(TEXT("应持有 State.Debuff.Knockdown 标签（由 GAS UEscapeKnockDownAbility 授予）。"),
		ASC->HasMatchingGameplayTag(EscapeGameplayTags::State_Debuff_Knockdown));
	TestFalse(TEXT("升级至 KnockDown 后应由 GAS 自动取消 Stun 并移除 State.Debuff.Stun。"),
		ASC->HasMatchingGameplayTag(EscapeGameplayTags::State_Debuff_Stun));

	TestFalse(TEXT("KnockDown 期间普通 Hit 不得降级。"),
		Arbiter->EnterPassiveReactionState(EDamageReactionType::Hit, EscapeGameplayTags::Ability_Combat_EnemyMelee, nullptr, 0.2f));
	TestFalse(TEXT("KnockDown 期间低等级 Stun 不得降级。"),
		Arbiter->EnterPassiveReactionState(EDamageReactionType::Stun, EscapeGameplayTags::Ability_Combat_BossAttack, nullptr, 0.5f));
	TestEqual(TEXT("主态仍必须保持 KnockDown。"), Arbiter->GetMasterState(), EMasterCombatState::KnockDown);
	TestTrue(TEXT("State.Debuff.Knockdown 标签必须完整保留。"),
		ASC->HasMatchingGameplayTag(EscapeGameplayTags::State_Debuff_Knockdown));

	// 4. 死亡结算经 GAS UEscapeDeathAbility 施加 Infinite UEscapeDeadEffect 并真实停用移动、置位 IsDeathApplied()。
	TestFalse(TEXT("进入死亡前 ASC 不应标记 IsDeathApplied。"), ASC->IsDeathApplied());
	TestTrue(TEXT("死亡必须抢占 KnockDown 进入 Dead 终态。"),
		Arbiter->EnterPassiveReactionState(EDamageReactionType::Death, EscapeGameplayTags::Ability_Combat_BossAttack, nullptr, 1.0f));
	TestEqual(TEXT("主态必须切换至 Dead。"), Arbiter->GetMasterState(), EMasterCombatState::Dead);
	TestTrue(TEXT("进入死亡后 GAS 必须授予 Action.State.Dead 标签。"),
		ASC->HasMatchingGameplayTag(EscapeGameplayTags::Action_State_Dead));
	TestTrue(TEXT("UEscapeDeathAbility 必须置位 IsDeathApplied()。"),
		ASC->IsDeathApplied());
	TestEqual(TEXT("UEscapeDeathAbility 必须实际禁用角色移动组件（MOVE_None）。"),
		Movement->MovementMode.GetValue(), MOVE_None);
	TestFalse(TEXT("进入 Dead 终态后 Arbiter 应关闭无意义 Tick。"), Arbiter->IsComponentTickEnabled());

	Arbiter->ResetForRespawn();
	TestFalse(TEXT("ResetForRespawn 后必须复位 IsDeathApplied()。"), ASC->IsDeathApplied());
	TestFalse(TEXT("ResetForRespawn 后必须移除 Action.State.Dead。"),
		ASC->HasMatchingGameplayTag(EscapeGameplayTags::Action_State_Dead));
	TestEqual(TEXT("ResetForRespawn 后必须恢复 MOVE_Walking。"),
		Movement->MovementMode.GetValue(), MOVE_Walking);
	TestTrue(TEXT("ResetForRespawn 后应重新恢复 Arbiter Tick。"), Arbiter->IsComponentTickEnabled());

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FEscapeCombatFSMBufferTTLAndAirborneJumpTest,
	"EscapeGame.Combat.FSM.BufferTTLAndAirborneJumpGate",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FEscapeCombatFSMBufferTTLAndAirborneJumpTest::RunTest(const FString& Parameters)
{
	// 1. 离散预输入 TTL 过期与刷新：超过 MaxBufferHoldSeconds 自动清理，MoveCancel 持续摇杆不因 TTL 过期。
	UActionRequestComponent* Req = NewObject<UActionRequestComponent>(GetTransientPackage(), NAME_None, RF_Transient);
	if (!TestNotNull(TEXT("应成功创建 ActionRequestComponent。"), Req))
	{
		return false;
	}

	const uint32 LightBit = CombatFSMHelpers::ToActionMask(ECombatActionRequest::LightAttack);
	const uint32 MoveCancelBit = CombatFSMHelpers::ToActionMask(ECombatActionRequest::MoveCancel);
	Req->MaxBufferHoldSeconds = 0.30f;

	Req->NotifyLightAttackPressed();
	Req->AdvanceFrame(0.016f, LightBit, 0u);
	TestTrue(TEXT("首帧应锁存轻击缓冲。"), Req->HasBufferedRequest(ECombatActionRequest::LightAttack));
	Req->FinalizeFrame();

	Req->NotifyLightAttackReleased();
	Req->AdvanceFrame(0.15f, LightBit, 0u);
	TestTrue(TEXT("未超过 0.30s TTL 时应保留轻击缓冲。"), Req->HasBufferedRequest(ECombatActionRequest::LightAttack));
	Req->FinalizeFrame();

	Req->AdvanceFrame(0.20f, LightBit, 0u);
	TestFalse(TEXT("超过 0.30s TTL 后离散预输入必须自动过期清理。"), Req->HasBufferedRequest(ECombatActionRequest::LightAttack));
	Req->FinalizeFrame();

	// 重新按键应重置驻留计时，持续按住移动摇杆的 MoveCancel 不得被 TTL 误清。
	Req->SetMovementInputVector(FVector2D(0.f, -1.f));
	Req->NotifyLightAttackPressed();
	Req->AdvanceFrame(0.016f, LightBit | MoveCancelBit, 0u);
	Req->FinalizeFrame();

	Req->NotifyLightAttackReleased();
	Req->AdvanceFrame(0.20f, LightBit | MoveCancelBit, 0u);
	TestTrue(TEXT("0.20s 内轻击缓冲应仍有效。"), Req->HasBufferedRequest(ECombatActionRequest::LightAttack));
	Req->FinalizeFrame();

	Req->NotifyLightAttackPressed();
	Req->AdvanceFrame(0.016f, LightBit | MoveCancelBit, 0u);
	Req->FinalizeFrame();
	Req->NotifyLightAttackReleased();
	Req->AdvanceFrame(0.20f, LightBit | MoveCancelBit, 0u);
	TestTrue(TEXT("重新按键刷新 TTL 后应继续保留轻击缓冲。"), Req->HasBufferedRequest(ECombatActionRequest::LightAttack));
	Req->FinalizeFrame();

	Req->AdvanceFrame(0.40f, LightBit | MoveCancelBit, 0u);
	TestFalse(TEXT("再次超时后离散轻击应过期。"), Req->HasBufferedRequest(ECombatActionRequest::LightAttack));
	TestTrue(TEXT("持续移动摇杆对应的 MoveCancel 不得因离散 TTL 过期。"), Req->HasBufferedRequest(ECombatActionRequest::MoveCancel));
	Req->FinalizeFrame();

	// 2. 单一权威起跳与滞空向后走再点跳跃防落地二连跳验证。
	FFSMTestWorldFixture Fixture;
	if (!TestTrue(TEXT("应成功初始化跳跃回归测试 World。"), Fixture.Init()))
	{
		return false;
	}

	FActorSpawnParameters SpawnParams;
	SpawnParams.ObjectFlags = RF_Transient;
	AAICharacter_1* TestChar = Fixture.World->SpawnActor<AAICharacter_1>(
		AAICharacter_1::StaticClass(), FTransform::Identity, SpawnParams);
	if (!TestNotNull(TEXT("应成功生成测试角色。"), TestChar))
	{
		return false;
	}
	ON_SCOPE_EXIT
	{
		if (IsValid(TestChar))
		{
			TestChar->Destroy();
		}
	};

	UCharacterMovementComponent* Movement = TestChar->GetCharacterMovement();
	UCombatActionArbiterComponent* Arbiter = TestChar->CombatArbiterComp;
	UActionRequestComponent* ActionReq = TestChar->ActionRequestComp;
	if (!TestNotNull(TEXT("Movement 有效"), Movement) ||
		!TestNotNull(TEXT("Arbiter 有效"), Arbiter) ||
		!TestNotNull(TEXT("ActionReq 有效"), ActionReq))
	{
		return false;
	}

	Movement->SetMovementMode(MOVE_Walking);
	ActionReq->SetMovementInputVector(FVector2D(0.f, -1.f));
	ActionReq->NotifyJumpPressed();
	Arbiter->StepFSMFrame(0.016f);
	TestTrue(TEXT("地面按跳跃必须经由仲裁器触发起跳（bPressedJump == true）。"), TestChar->bPressedJump);
	TestEqual(TEXT("地面起跳后主态必须同步为 Jumping。"), Arbiter->GetMasterState(), EMasterCombatState::Jumping);
	TestFalse(TEXT("地面起跳消费后不得在 BufferedMask 残留 Jump。"), ActionReq->HasBufferedRequest(ECombatActionRequest::Jump));

	// 模拟已离地滞空，保持向后走并再次点按跳跃：滞空期严禁锁存 Jump，落地后不得触发第二次跳跃。
	ActionReq->NotifyJumpReleased();
	TestChar->StopJumping();
	Movement->SetMovementMode(MOVE_Falling);
	Arbiter->StepFSMFrame(0.016f);

	ActionReq->NotifyJumpPressed();
	Arbiter->StepFSMFrame(0.016f);
	TestFalse(TEXT("滞空期间点按跳跃不得写入 BufferedMask。"), ActionReq->HasBufferedRequest(ECombatActionRequest::Jump));
	ActionReq->NotifyJumpReleased();
	Arbiter->StepFSMFrame(0.016f);

	Movement->SetMovementMode(MOVE_Walking);
	Arbiter->StepFSMFrame(0.016f);
	TestFalse(TEXT("滞空按过跳跃后落地严禁触发第二次跳跃。"), TestChar->bPressedJump);
	TestFalse(TEXT("落地后 Jump 缓冲必须为空。"), ActionReq->HasBufferedRequest(ECombatActionRequest::Jump));

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FEscapeCombatFSMPowerAttackProtectionAndComboTest,
	"EscapeGame.Combat.FSM.PowerAttackPreemptionProtectionAndComboInputBool",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FEscapeCombatFSMPowerAttackProtectionAndComboTest::RunTest(const FString& Parameters)
{
	FFSMTestWorldFixture Fixture;
	if (!TestTrue(TEXT("应成功初始化重击保护测试 World。"), Fixture.Init()))
	{
		return false;
	}

	FActorSpawnParameters SpawnParams;
	SpawnParams.ObjectFlags = RF_Transient;
	AAICharacter_1* TestChar = Fixture.World->SpawnActor<AAICharacter_1>(
		AAICharacter_1::StaticClass(), FTransform::Identity, SpawnParams);
	if (!TestNotNull(TEXT("应成功生成测试角色。"), TestChar))
	{
		return false;
	}
	ON_SCOPE_EXIT
	{
		if (IsValid(TestChar))
		{
			TestChar->Destroy();
		}
	};

	UEscapeAbilitySystemComponent* ASC = TestChar->GetEscapeAbilitySystemComponent();
	UCombatActionArbiterComponent* Arbiter = TestChar->CombatArbiterComp;
	UCombatWindowComponent* WindowComp = TestChar->CombatWindowComp;
	UActionRequestComponent* ActionReq = TestChar->ActionRequestComp;
	UCharacterMovementComponent* Movement = TestChar->GetCharacterMovement();
	if (!TestNotNull(TEXT("ASC 有效"), ASC) ||
		!TestNotNull(TEXT("Arbiter 有效"), Arbiter) ||
		!TestNotNull(TEXT("WindowComp 有效"), WindowComp) ||
		!TestNotNull(TEXT("ActionReq 有效"), ActionReq) ||
		!TestNotNull(TEXT("Movement 有效"), Movement))
	{
		return false;
	}

	Movement->SetMovementMode(MOVE_Walking);
	const FGameplayAbilitySpecHandle PowerHandle = ASC->GiveAbility(
		FGameplayAbilitySpec(UEscapePowerAttackAbility::StaticClass(), 1, INDEX_NONE, TestChar));
	const FGameplayAbilitySpecHandle LightHandle = ASC->GiveAbility(
		FGameplayAbilitySpec(UEscapeLightComboAbility::StaticClass(), 1, INDEX_NONE, TestChar));
	const FGameplayAbilitySpecHandle StanceHandle = ASC->GiveAbility(
		FGameplayAbilitySpec(UEscapeStanceAbility::StaticClass(), 1, INDEX_NONE, TestChar));

	FGameplayAbilitySpec* PowerSpec = ASC->FindAbilitySpecFromHandle(PowerHandle);
	FGameplayAbilitySpec* LightSpec = ASC->FindAbilitySpecFromHandle(LightHandle);
	UEscapePowerAttackAbility* PowerAbility = PowerSpec
		? Cast<UEscapePowerAttackAbility>(PowerSpec->GetPrimaryInstance())
		: nullptr;
	UEscapeLightComboAbility* LightAbility = LightSpec
		? Cast<UEscapeLightComboAbility>(LightSpec->GetPrimaryInstance())
		: nullptr;
	if (!TestNotNull(TEXT("PowerAttack 实例有效"), PowerAbility) ||
		!TestNotNull(TEXT("LightCombo 实例有效"), LightAbility))
	{
		return false;
	}

	// 1. 轻击默认关闭第四段循环以保护重击终结窗口，且未开窗时 HandleLightComboInput 必须返回 false（不吞键）。
	TestFalse(TEXT("LightCombo 默认应关闭 bLoopLightCombo，避免第四段重击窗口被轻击循环抢占。"), LightAbility->bLoopLightCombo);
	ASC->RegisterActiveLightComboAbility(LightAbility);
	TestFalse(TEXT("未开放 ComboWindow 时 HandleLightComboInput 必须返回 false，不得静默吞键。"), ASC->HandleLightComboInput());
	ASC->UnregisterActiveLightComboAbility(LightAbility);

	// 2. 重击活跃期间（未到 BlendOut/MoveCancel）必须保留其 BlockAbilitiesWithTag(Ability.Combat.LightCombo) 阻止轻击抢占。
	UCharacterAnimData* TransientAnimData = NewObject<UCharacterAnimData>(GetTransientPackage());
	UAnimMontage* TransientMontage = NewObject<UAnimMontage>(GetTransientPackage());
	FCombatActionDefinition Light1Def;
	Light1Def.Montage = TransientMontage;
	TransientAnimData->CombatActionMap.Add(EscapeGameplayTags::Action_Combat_Light_1, Light1Def);
	LightAbility->CombatData = TransientAnimData;

	ASC->BlockAbilitiesWithTags(PowerAbility->GetBlockAbilitiesWithTagForArbiter());
	Arbiter->NotifyCombatAbilityActivated(PowerAbility, EMasterCombatState::Attacking, EscapeGameplayTags::Ability_Combat_PowerAttack, 0);

	FGameplayTagContainer IgnoredOwned;
	FGameplayTagContainer IgnoredBlocked;
	Arbiter->GetPrecheckIgnoredTags(IgnoredOwned, IgnoredBlocked);
	TestTrue(TEXT("预检应忽略同层 Action.State.Attacking。"), IgnoredOwned.HasTag(EscapeGameplayTags::Action_State_Attacking));
	TestFalse(TEXT("重击活跃期不得剥离其 BlockAbilitiesWithTag(Ability.Combat.LightCombo)。"),
		IgnoredBlocked.HasTag(EscapeGameplayTags::Ability_Combat_LightCombo));
	TestFalse(TEXT("重击活跃期轻击预检必须被 BlockAbilitiesWithTag 拒绝。"),
		Arbiter->CanActivateCombatAbilityByTag(EscapeGameplayTags::Ability_Combat_LightCombo));

	// 进入 MoveCancel 或 BlendOut 收招阶段后，允许解除阻止并衔接轻击。
	WindowComp->PulseWindow(EscapeGameplayTags::Window_Combat_MoveCancel, 501, nullptr, nullptr, true);
	IgnoredOwned.Reset();
	IgnoredBlocked.Reset();
	Arbiter->GetPrecheckIgnoredTags(IgnoredOwned, IgnoredBlocked);
	TestTrue(TEXT("进入 MoveCancel 收招窗后允许解除重击对轻击的阻止标签。"),
		IgnoredBlocked.HasTag(EscapeGameplayTags::Ability_Combat_LightCombo));
	TestTrue(TEXT("进入 MoveCancel 收招窗后轻击预检应放行。"),
		Arbiter->CanActivateCombatAbilityByTag(EscapeGameplayTags::Ability_Combat_LightCombo));
	WindowComp->ForceCloseAllWindows(false);

	// 3. 活跃期即使 Combo 窗口意外开启并按下轻击，仲裁器也绝不取消进行中的 PowerAttack。
	ActionReq->NotifyStancePressed();
	Arbiter->StepFSMFrame(0.016f);
	FGameplayAbilitySpec* StanceSpec = ASC->FindAbilitySpecFromHandle(StanceHandle);
	UGameplayAbility* LiveActiveAbility = StanceSpec ? StanceSpec->GetPrimaryInstance() : nullptr;
	if (!TestNotNull(TEXT("用于模拟活跃主干能力的 Stance 实例有效"), LiveActiveAbility) ||
		!TestTrue(TEXT("模拟活跃主干能力处于 IsActive"), LiveActiveAbility->IsActive()))
	{
		return false;
	}
	Arbiter->NotifyCombatAbilityActivated(LiveActiveAbility, EMasterCombatState::Attacking, EscapeGameplayTags::Ability_Combat_PowerAttack, 0);
	WindowComp->PulseWindow(EscapeGameplayTags::Window_Combat_Combo, 502, nullptr, nullptr, true);
	ActionReq->NotifyLightAttackPressed();
	Arbiter->StepFSMFrame(0.016f);
	TestEqual(TEXT("重击活跃期收到轻击输入不得切走当前 PowerAttack 动作标签。"),
		Arbiter->GetComboContext().CurrentActionTag, EscapeGameplayTags::Ability_Combat_PowerAttack.GetTag());
	TestTrue(TEXT("重击活跃期收到轻击后原活跃能力不得被取消。"), LiveActiveAbility->IsActive());

	ASC->UnBlockAbilitiesWithTags(PowerAbility->GetBlockAbilitiesWithTagForArbiter());

	// 4. 未配置 AttackMontage 的 BossAttack 必须在 Phase 1 预检直接拒绝，不进入激活态也不污染主状态。
	Arbiter->ResetForRespawn();
	const FGameplayAbilitySpecHandle BossAttackHandle = ASC->GiveAbility(
		FGameplayAbilitySpec(UEscapeBossAttackAbility::StaticClass(), 1, INDEX_NONE, TestChar));
	TestTrue(TEXT("BossAttack 授予句柄有效。"), BossAttackHandle.IsValid());
	TestFalse(TEXT("AttackMontage 为空时 BossAttack 预检必须拒绝。"),
		Arbiter->CanActivateCombatAbilityByTag(EscapeGameplayTags::Ability_Combat_BossAttack));
	TestFalse(TEXT("AttackMontage 为空时 RequestCombatAbilityByTag 不得激活成功。"),
		Arbiter->RequestCombatAbilityByTag(EscapeGameplayTags::Ability_Combat_BossAttack, EMasterCombatState::Attacking));
	TestNotEqual(TEXT("BossAttack 预检失败后主状态不得残留 Attacking。"),
		Arbiter->GetMasterState(), EMasterCombatState::Attacking);

	// 5. MoveCancel 后摇窗必须同时放行 Dodge/Roll/Parry/LightAttack/MoveCancel；单次闪避期间允许升格翻滚，但翻滚本体不得在开窗前自刷。
	Arbiter->ResetForRespawn();
	ActionReq->NotifyStancePressed();
	Arbiter->StepFSMFrame(0.016f);
	FGameplayAbilitySpec* StanceSpec2 = ASC->FindAbilitySpecFromHandle(StanceHandle);
	UGameplayAbility* DummyActive = StanceSpec2 ? StanceSpec2->GetPrimaryInstance() : nullptr;
	if (!TestNotNull(TEXT("用于验证 MoveCancel/Dodging 掩码的模拟活跃能力有效"), DummyActive))
	{
		return false;
	}
	Arbiter->NotifyCombatAbilityActivated(DummyActive, EMasterCombatState::Attacking, EscapeGameplayTags::Ability_Combat_AirAttack, 0);
	WindowComp->PulseWindow(EscapeGameplayTags::Window_Combat_MoveCancel, 601, nullptr, nullptr, true);
	ActionReq->NotifyRollPressed();
	ActionReq->AdvanceFrame(0.016f,
		CombatFSMHelpers::ToActionMask(ECombatActionRequest::Roll),
		CombatFSMHelpers::ToActionMask(ECombatActionRequest::Roll));
	ActionReq->NotifyRollReleased();
	ActionReq->FinalizeFrame();
	// 验证 MoveCancel 开启时，仅需 MoveCancel 即可通过 Arbiter 消费移动取消退出 AirAttack 收招。
	ActionReq->SetMovementInputVector(FVector2D(0.f, 1.f));
	Arbiter->StepFSMFrame(0.016f);
	TestNotEqual(TEXT("AirAttack 落地段开启 MoveCancel 后推动摇杆必须成功退出 Attacking 态。"),
		Arbiter->GetMasterState(), EMasterCombatState::Attacking);
	ActionReq->SetMovementInputVector(FVector2D::ZeroVector);

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FEscapeCombatFSMUnifiedKnockDownAndHitBreakTest,
	"EscapeGame.Combat.FSM.UnifiedKnockDownAndHitBreakBoundary",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FEscapeCombatFSMUnifiedKnockDownAndHitBreakTest::RunTest(const FString& Parameters)
{
	FFSMTestWorldFixture Fixture;
	if (!TestTrue(TEXT("应成功初始化倒地与破势边界测试 World。"), Fixture.Init()))
	{
		return false;
	}

	FActorSpawnParameters SpawnParams;
	SpawnParams.ObjectFlags = RF_Transient;
	AAICharacter_1* TestChar = Fixture.World->SpawnActor<AAICharacter_1>(
		AAICharacter_1::StaticClass(), FTransform::Identity, SpawnParams);
	if (!TestNotNull(TEXT("测试角色有效"), TestChar))
	{
		return false;
	}
	ON_SCOPE_EXIT
	{
		if (IsValid(TestChar))
		{
			TestChar->Destroy();
		}
	};

	UEscapeAbilitySystemComponent* ASC = TestChar->GetEscapeAbilitySystemComponent();
	UEscapeAttributeSet* Attributes = TestChar->GetAbilityAttributeSet();
	UCombatActionArbiterComponent* Arbiter = TestChar->CombatArbiterComp;
	UCharacterMovementComponent* Movement = TestChar->GetCharacterMovement();
	if (!TestNotNull(TEXT("ASC 有效"), ASC) ||
		!TestNotNull(TEXT("Attributes 有效"), Attributes) ||
		!TestNotNull(TEXT("Arbiter 有效"), Arbiter) ||
		!TestNotNull(TEXT("Movement 有效"), Movement))
	{
		return false;
	}

	UCombatReactionProfileDataAsset* Profile = NewObject<UCombatReactionProfileDataAsset>(GetTransientPackage(), NAME_None, RF_Transient);
	TestChar->ReactionProfile = Profile;
	ASC->SetReactionProfile(Profile);
	Movement->SetMovementMode(MOVE_Walking);

	// 1. 整合倒地蒙太奇三段 Section 校验：缺 Section 返回 false，补齐 Start/Loop/End 后返回 true。
	UAnimMontage* UnifiedMontage = NewObject<UAnimMontage>(GetTransientPackage(), NAME_None, RF_Transient);
	auto AddSection = [UnifiedMontage](FName Name, FName NextName, float Time)
	{
		FCompositeSection Sec;
		Sec.SectionName = Name;
		Sec.NextSectionName = NextName;
		Sec.SetTime(Time);
		UnifiedMontage->CompositeSections.Add(Sec);
	};
	Profile->KnockDownMontage = UnifiedMontage;
	TestFalse(TEXT("空 Section 蒙太奇不得通过整合倒地校验。"), Profile->HasValidUnifiedKnockDownMontage());

	AddSection(TEXT("Start"), TEXT("Loop"), 0.f);
	AddSection(TEXT("Loop"), TEXT("Loop"), 1.f);
	TestFalse(TEXT("缺少 End Section 时不得通过整合倒地校验。"), Profile->HasValidUnifiedKnockDownMontage());

	AddSection(TEXT("End"), NAME_None, 2.26f);
	TestTrue(TEXT("含 Start/Loop/End 三个 Section 的整合蒙太奇必须通过校验。"), Profile->HasValidUnifiedKnockDownMontage());

	// 2. HitBreak 破势边界：架势从 100 恰好打到阈值 30 不触发破势；再从 30 打到 10 必须触发破势（不能因 PreviousPosture==Threshold 漏触发）。
	Profile->bPostureReactionEnabled = true;
	Profile->HitBreakThreshold = 30.f;
	Profile->KnockDownRearmThreshold = 30.f;
	Attributes->SetMaxPosture(100.f);
	Attributes->SetPosture(100.f);
	Attributes->SetMaxHealth(200.f);
	Attributes->SetHealth(200.f);

	auto SendPostureHit = [ASC, Attributes](float NewPosture, float PostureDelta)
	{
		Attributes->SetPosture(NewPosture);
		FCombatDamageContext Ctx;
		Ctx.ActionTag = EscapeGameplayTags::Ability_Combat_EnemyMelee;
		Ctx.PostureDamageValue = PostureDelta;
		FCombatDamageResult Res;
		Res.bApplied = true;
		Res.ActualDamage = 5.f;
		Res.bPostureDamageApplied = PostureDelta > 0.f;
		Res.ActualPostureDamage = PostureDelta;
		ASC->DispatchDamageReaction(Ctx, Res);
	};

	// 第 1 击：100 -> 30（恰好等于阈值，不触发 HitBreak，进入普通 HitReact）
	SendPostureHit(30.f, 70.f);
	TestEqual(TEXT("架势恰好打到阈值 30 时 Arbiter 不应升级为 Stunned(HitBreak)，应停在 HitReact。"),
		Arbiter->GetMasterState(), EMasterCombatState::HitReact);
	TestTrue(TEXT("普通受击应持有 State.Control.HitReact。"),
		ASC->HasMatchingGameplayTag(EscapeGameplayTags::State_Control_HitReact));
	TestFalse(TEXT("普通受击绝不得授予 State.Debuff.Stun（避免触发 ABP MainLocomotion::Stunned）。"),
		ASC->HasMatchingGameplayTag(EscapeGameplayTags::State_Debuff_Stun));

	// 清理普通受击，回到 Idle
	Arbiter->ExitPassiveReactionState(EMasterCombatState::HitReact);

	// 第 2 击：30 -> 10（从等于阈值跌破至严格小于阈值，必须触发 HitBreak）
	SendPostureHit(10.f, 20.f);
	TestEqual(TEXT("从阈值 30 跌破至 10 时必须触发 HitBreak（Arbiter 切入 Stunned）。"),
		Arbiter->GetMasterState(), EMasterCombatState::Stunned);
	TestTrue(TEXT("HitBreak 期间应持有规范标签 State.Debuff.HitBreak。"),
		ASC->HasMatchingGameplayTag(EscapeGameplayTags::State_Debuff_HitBreak));
	TestFalse(TEXT("HitBreak 期间不得授予 State.Debuff.Stun，确保不误触发 ABP MainLocomotion::Stunned。"),
		ASC->HasMatchingGameplayTag(EscapeGameplayTags::State_Debuff_Stun));

	// 清理 HitBreak，仅恢复至 30（未严格超过阈值），再次从 30 -> 10 不得重复触发 HitBreak
	Arbiter->ExitPassiveReactionState(EMasterCombatState::Stunned);
	Attributes->SetPosture(30.f);
	SendPostureHit(10.f, 20.f);
	TestEqual(TEXT("未恢复至严格高于阈值 30 时，再次跌破不得重复触发 HitBreak。"),
		Arbiter->GetMasterState(), EMasterCombatState::HitReact);

	// 3. 架势清零（10 -> 0）必须触发 KnockDown，且倒地期间不因普通受击降级、架势恢复应被暂停以保护处决窗口
	SendPostureHit(0.f, 10.f);
	TestEqual(TEXT("架势归零后 Arbiter 主态必须切换为 KnockDown。"),
		Arbiter->GetMasterState(), EMasterCombatState::KnockDown);
	TestTrue(TEXT("倒地期间必须持有 State.Debuff.Knockdown 标签。"),
		ASC->HasMatchingGameplayTag(EscapeGameplayTags::State_Debuff_Knockdown));
	TestTrue(TEXT("架势归零期间必须持有 State.Status.Executable 标签。"),
		ASC->HasMatchingGameplayTag(EscapeGameplayTags::State_Status_Executable));
	TestTrue(TEXT("倒地期间必须暂停架势自动恢复以保障处决窗口。"),
		TestChar->PostureRecoveryComp && TestChar->PostureRecoveryComp->IsRecoveryPaused());

	auto AdvanceWorldTimers = [&Fixture](float DeltaSeconds)
	{
		// FTimerManager 首次 Tick 将 PendingTimerSet 迁入活跃堆，且同帧受 GFrameCounter 防重入保护；
		// 通过推进 GFrameCounter 模拟多帧计时器步进，真实触发延迟与周期回调。
		++GFrameCounter;
		Fixture.World->GetTimerManager().Tick(0.016f);
		++GFrameCounter;
		Fixture.World->GetTimerManager().Tick(DeltaSeconds);
	};

	// 4. 倒地流程正常结束起身回待机后：必须自动解冻恢复、回满架势、清除 Executable 并重臂下一轮 HitBreak/KnockDown。
	AdvanceWorldTimers(2.1f);
	TestFalse(TEXT("倒地起身结束后 GAS 必须移除 State.Debuff.Knockdown。"),
		ASC->HasMatchingGameplayTag(EscapeGameplayTags::State_Debuff_Knockdown));
	TestEqual(TEXT("倒地起身结束后 Arbiter 应回归 Idle。"),
		Arbiter->GetMasterState(), EMasterCombatState::Idle);
	TestEqual(TEXT("倒地起身结束后应自动恢复满架势，避免卡死在 0 架势罚站。"),
		Attributes->GetPosture(), 100.f);
	TestFalse(TEXT("倒地起身恢复架势后必须立即清除 State.Status.Executable。"),
		ASC->HasMatchingGameplayTag(EscapeGameplayTags::State_Status_Executable));
	TestFalse(TEXT("倒地结束后必须解除 KnockDown 架势恢复暂停锁。"),
		TestChar->PostureRecoveryComp && TestChar->PostureRecoveryComp->IsRecoveryPaused());

	// 验证第二轮破势与倒地已被完整重臂
	SendPostureHit(10.f, 90.f);
	TestEqual(TEXT("起身回满架势后再次跌破阈值应重新触发 HitBreak。"),
		Arbiter->GetMasterState(), EMasterCombatState::Stunned);
	SendPostureHit(0.f, 10.f);
	TestEqual(TEXT("第二轮架势再次归零应重新触发 KnockDown。"),
		Arbiter->GetMasterState(), EMasterCombatState::KnockDown);

	// 5. 未启用架势反应的普通敌人架势打空后，持续受击不得无限重置恢复延迟导致永久卡死在 Executable。
	Arbiter->ResetForRespawn();
	Profile->bPostureReactionEnabled = false;
	Attributes->SetMaxPosture(100.f);
	Attributes->SetPosture(100.f);
	TestChar->PostureRecoveryComp->RecoveryDelay = 1.0f;
	TestChar->PostureRecoveryComp->RecoveryRate = 50.f;

	TestTrue(TEXT("首次打空架势 Effect 应成功应用。"), ASC->ApplyAttackEffectToTarget(ASC, 0.f, 100.f, 0.f));
	TestEqual(TEXT("首次打空后架势应为 0。"), Attributes->GetPosture(), 0.f);
	TestTrue(TEXT("架势归零应挂起 Executable。"), ASC->HasMatchingGameplayTag(EscapeGameplayTags::State_Status_Executable));

	AdvanceWorldTimers(0.6f);
	TestTrue(TEXT("0 架势下继续受击 Effect 应正常执行但不重置恢复延迟。"), ASC->ApplyAttackEffectToTarget(ASC, 0.f, 20.f, 0.f));
	AdvanceWorldTimers(0.6f);
	AdvanceWorldTimers(0.15f);
	TestTrue(TEXT("超过原定 1.0s 恢复延迟后即使持续挨打也应开始回复架势，不再永久卡死在 0。"),
		Attributes->GetPosture() > 0.f);
	TestFalse(TEXT("架势开始回复后必须立即清除 State.Status.Executable。"),
		ASC->HasMatchingGameplayTag(EscapeGameplayTags::State_Status_Executable));

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FEscapeCombatFSMGASPassiveReactionsAndBugFixesTest,
	"EscapeGame.Combat.FSM.GASPassiveReactionsAndBugFixes",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FEscapeCombatFSMGASPassiveReactionsAndBugFixesTest::RunTest(const FString& Parameters)
{
	FFSMTestWorldFixture Fixture;
	if (!TestTrue(TEXT("应成功初始化 GAS 被动反应回归测试 World。"), Fixture.Init()))
	{
		return false;
	}

	FActorSpawnParameters SpawnParams;
	SpawnParams.ObjectFlags = RF_Transient;
	AAICharacter_1* TestChar = Fixture.World->SpawnActor<AAICharacter_1>(
		AAICharacter_1::StaticClass(), FTransform::Identity, SpawnParams);
	if (!TestNotNull(TEXT("测试角色有效"), TestChar))
	{
		return false;
	}
	ON_SCOPE_EXIT
	{
		if (IsValid(TestChar))
		{
			TestChar->Destroy();
		}
	};

	UEscapeAbilitySystemComponent* ASC = TestChar->GetEscapeAbilitySystemComponent();
	UCombatActionArbiterComponent* Arbiter = TestChar->CombatArbiterComp;
	UCombatWindowComponent* WindowComp = TestChar->CombatWindowComp;
	UCharacterMovementComponent* Movement = TestChar->GetCharacterMovement();
	if (!TestNotNull(TEXT("ASC 有效"), ASC) ||
		!TestNotNull(TEXT("Arbiter 有效"), Arbiter) ||
		!TestNotNull(TEXT("WindowComp 有效"), WindowComp) ||
		!TestNotNull(TEXT("Movement 有效"), Movement))
	{
		return false;
	}
	Movement->SetMovementMode(MOVE_Walking);

	auto AdvanceWorldTimers = [&Fixture](float DeltaSeconds)
	{
		++GFrameCounter;
		Fixture.World->GetTimerManager().Tick(0.016f);
		++GFrameCounter;
		Fixture.World->GetTimerManager().Tick(DeltaSeconds);
	};

	// 1. 非法 Duration <= 0 眩晕申请必须被拒绝且不得残留 State.Debuff.Stun 或锁定主态。
	TestFalse(TEXT("Duration=0 的眩晕申请必须被拒绝。"), ASC->ApplyStunReaction(0.f));
	TestFalse(TEXT("Duration<0 的眩晕申请必须被拒绝。"), ASC->ApplyStunReaction(-0.5f));
	TestFalse(TEXT("拒绝非法眩晕后不得持有 State.Debuff.Stun。"),
		ASC->HasMatchingGameplayTag(EscapeGameplayTags::State_Debuff_Stun));
	TestEqual(TEXT("拒绝非法眩晕后 Arbiter 必须保持 Idle。"), Arbiter->GetMasterState(), EMasterCombatState::Idle);

	// 2. HitBreak 与独立 Stun 语义分离：HitBreak 授予 State.Debuff.HitBreak 且绝不污染 State.Debuff.Stun（保护 ABP_Final_Samurai::bIsStunned）。
	TestTrue(TEXT("进入 HitBreak 破势应成功。"),
		Arbiter->EnterPassiveReactionState(EDamageReactionType::HitBreak, EscapeGameplayTags::Ability_Combat_BossAttack, nullptr, 0.5f));
	TestTrue(TEXT("HitBreak 期间应持有 State.Debuff.HitBreak。"),
		ASC->HasMatchingGameplayTag(EscapeGameplayTags::State_Debuff_HitBreak));
	TestFalse(TEXT("HitBreak 期间绝不能授予 State.Debuff.Stun（避免误触 AnimBP 眩晕态）。"),
		ASC->HasMatchingGameplayTag(EscapeGameplayTags::State_Debuff_Stun));
	Arbiter->ExitPassiveReactionState(EMasterCombatState::Stunned);
	TestFalse(TEXT("退出 HitBreak 后 State.Debuff.HitBreak 必须对称清理。"),
		ASC->HasMatchingGameplayTag(EscapeGameplayTags::State_Debuff_HitBreak));
	TestEqual(TEXT("退出 HitBreak 后 Arbiter 必须回归 Idle。"), Arbiter->GetMasterState(), EMasterCombatState::Idle);

	// 3. 合法独立眩晕必须授予 State.Debuff.Stun 并在到期后自动对称释放。
	TestTrue(TEXT("合法正数眩晕应成功激活 UEscapeStunAbility。"), ASC->ApplyStunReaction(0.5f));
	TestTrue(TEXT("独立眩晕期间必须持有 State.Debuff.Stun。"),
		ASC->HasMatchingGameplayTag(EscapeGameplayTags::State_Debuff_Stun));
	TestEqual(TEXT("独立眩晕期间 Arbiter 主态应为 Stunned。"), Arbiter->GetMasterState(), EMasterCombatState::Stunned);
	AdvanceWorldTimers(0.6f);
	TestFalse(TEXT("独立眩晕到期后必须自动移除 State.Debuff.Stun。"),
		ASC->HasMatchingGameplayTag(EscapeGameplayTags::State_Debuff_Stun));
	TestEqual(TEXT("独立眩晕到期后 Arbiter 必须自动回归 Idle。"), Arbiter->GetMasterState(), EMasterCombatState::Idle);

	// 4. UEscapeBuffAbility 在无待执行载荷时 CanActivateAbility 必须返回 false（避免误打断当前动作）。
	const FGameplayAbilitySpecHandle BuffHandle = ASC->GiveAbility(FGameplayAbilitySpec(UEscapeBuffAbility::StaticClass(), 1, INDEX_NONE, TestChar));
	TestTrue(TEXT("Buff Ability 句柄应有效。"), BuffHandle.IsValid());
	TestFalse(TEXT("无 PendingBuffDefinition 时 Arbiter 预检必须拒绝 Buff 能力。"),
		Arbiter->CanActivateCombatAbilityByTag(EscapeGameplayTags::Ability_Combat_Buff));

	// 5. Dodge -> Roll 跨蒙太奇重叠 DodgeIFrame 窗口：关闭旧实例 101 时，新实例 102 必须保持窗口打开。
	WindowComp->PulseWindow(EscapeGameplayTags::Window_Combat_DodgeIFrame, 101, nullptr, nullptr, true, NAME_None);
	TestTrue(TEXT("实例 101 应打开 DodgeIFrame 窗口。"), WindowComp->IsWindowOpen(EscapeGameplayTags::Window_Combat_DodgeIFrame));
	WindowComp->PulseWindow(EscapeGameplayTags::Window_Combat_DodgeIFrame, 102, nullptr, nullptr, true, NAME_None);
	WindowComp->EndWindowExplicit(EscapeGameplayTags::Window_Combat_DodgeIFrame, 101);
	TestTrue(TEXT("关闭旧实例 101 后，新实例 102 的 DodgeIFrame 窗口必须继续保持开启。"),
		WindowComp->IsWindowOpen(EscapeGameplayTags::Window_Combat_DodgeIFrame));
	WindowComp->EndWindowExplicit(EscapeGameplayTags::Window_Combat_DodgeIFrame, 102);
	TestFalse(TEXT("关闭实例 102 后 DodgeIFrame 窗口应彻底关闭。"),
		WindowComp->IsWindowOpen(EscapeGameplayTags::Window_Combat_DodgeIFrame));

	return true;
}
