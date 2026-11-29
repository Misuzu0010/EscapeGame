#include "Misc/AutomationTest.h"

#include "AI/AICharacter_1.h"
#include "Animation/AnimMontage.h"
#include "Character/EscapeGameCharacter.h"
#include "Character/Components/SprintComponent.h"
#include "Character/Components/StateMachineComponent.h"
#include "Combat/FSM/ActionRequestComponent.h"
#include "Combat/FSM/CombatActionArbiterComponent.h"
#include "Combat/FSM/CombatFSMTypes.h"
#include "Combat/FSM/CombatWindowComponent.h"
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
	TestEqual(TEXT("ResetForRespawn 后 StateMachineComp 必须回归 Idle。"), TestChar->StateMachineComp->GetCurrentState(), ECharacterState::Idle);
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
	Sprint->StateMachine = TestChar->StateMachineComp;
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
