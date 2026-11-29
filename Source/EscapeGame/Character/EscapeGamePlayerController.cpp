// Copyright Epic Games, Inc. All Rights Reserved.


#include "Character/EscapeGamePlayerController.h"
#include "EnhancedInputSubsystems.h"
#include "Engine/LocalPlayer.h"
#include "InputMappingContext.h"
#include "Blueprint/UserWidget.h"
#include "Dialogue/DialogueQuestSubsystem.h"
#include "Inventory/InventoryComponent.h"
#include "Core/EscapeGame.h"
#include "Widgets/Input/SVirtualJoystick.h"
#include "Inventory/UI/InventoryMenuWidget.h"
#include "UI/DialogueWidget.h"
#include "UI/QuestJournalWidget.h"
#include "UI/CharacterAttributesMenuWidget.h"
#include "Character/EscapeGameCharacter.h"
#include "Combat/Debug/CombatPlayerDebugWidget.h"
#include "Combat/FSM/CombatActionArbiterComponent.h"
#include "Dialogue/DialogueParticipantComponent.h"

void AEscapeGamePlayerController::BeginPlay()
{
	Super::BeginPlay();

	if (IsLocalPlayerController())
	{
		OnPossessedPawnChanged.AddUniqueDynamic(this, &ThisClass::HandleCombatLockPawnChanged);
		HandleCombatLockPawnChanged(nullptr, GetPawn());
	}

#if !UE_BUILD_SHIPPING
	if (bShowCombatDebugHUD && IsLocalPlayerController())
	{
		ToggleCombatDebugHUD();
	}
#endif

	if (UGameInstance* GameInstance = GetGameInstance())
	{
		DialogueSubsystem = GameInstance->GetSubsystem<UDialogueQuestSubsystem>();
		if (DialogueSubsystem)
		{
			DialogueSubsystem->OnConversationStarted.AddDynamic(this, &AEscapeGamePlayerController::HandleDialogueConversationStarted);
			DialogueSubsystem->OnConversationEnded.AddDynamic(this, &AEscapeGamePlayerController::HandleDialogueConversationEnded);
		}
		else
		{
			UE_LOG(LogTemp, Error, TEXT("对话 UI 绑定失败：找不到 UDialogueQuestSubsystem。"));
		}
	}
	else
	{
		UE_LOG(LogTemp, Error, TEXT("对话 UI 绑定失败：GameInstance 为空。"));
	}

	// only spawn touch controls on local player controllers
	if (SVirtualJoystick::ShouldDisplayTouchInterface() && IsLocalPlayerController())
	{
		// spawn the mobile controls widget
		MobileControlsWidget = CreateWidget<UUserWidget>(this, MobileControlsWidgetClass);

		if (MobileControlsWidget)
		{
			// add the controls to the player screen
			MobileControlsWidget->AddToPlayerScreen(0);

		} else {

			UE_LOG(LogEscapeGame, Error, TEXT("Could not spawn mobile controls widget."));

		}

	}
}

void AEscapeGamePlayerController::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	OnPossessedPawnChanged.RemoveDynamic(this, &ThisClass::HandleCombatLockPawnChanged);
	HandleCombatLockPawnChanged(GetPawn(), nullptr);
	RemoveCombatLockMarker();

	// 控制器销毁前对称解绑对话子系统委托，避免切图或重建控制器残留悬空回调。
	if (DialogueSubsystem)
	{
		DialogueSubsystem->OnConversationStarted.RemoveDynamic(this, &AEscapeGamePlayerController::HandleDialogueConversationStarted);
		DialogueSubsystem->OnConversationEnded.RemoveDynamic(this, &AEscapeGamePlayerController::HandleDialogueConversationEnded);
		DialogueSubsystem = nullptr;
	}

	if (CombatDebugHUDInstance)
	{
		CombatDebugHUDInstance->RemoveFromParent();
		CombatDebugHUDInstance = nullptr;
	}
	if (InventoryMenuInstance)
	{
		if (UInventoryMenuWidget* MenuWidget = Cast<UInventoryMenuWidget>(InventoryMenuInstance))
		{
			MenuWidget->OnRequestCloseMenu.RemoveAll(this);
			MenuWidget->OnRequestToggleAttributesMenu.RemoveAll(this);
			MenuWidget->OnRequestToggleQuestJournal.RemoveAll(this);
		}
		InventoryMenuInstance->RemoveFromParent();
		InventoryMenuInstance = nullptr;
	}
	if (DialogueWidgetInstance)
	{
		DialogueWidgetInstance->RemoveFromParent();
		DialogueWidgetInstance = nullptr;
	}
	if (QuestJournalWidgetInstance)
	{
		QuestJournalWidgetInstance->RemoveFromParent();
		QuestJournalWidgetInstance = nullptr;
	}
	if (CharacterAttributesMenuInstance)
	{
		CharacterAttributesMenuInstance->OnCloseRequested.RemoveDynamic(
			this, &AEscapeGamePlayerController::HandleCharacterAttributesMenuCloseRequested);
		CharacterAttributesMenuInstance->RemoveFromParent();
		CharacterAttributesMenuInstance = nullptr;
	}
	if (MobileControlsWidget)
	{
		MobileControlsWidget->RemoveFromParent();
		MobileControlsWidget = nullptr;
	}
	if (bModalGameplayInput)
	{
		bModalGameplayInput = false;
		SetIgnoreMoveInput(false);
		SetIgnoreLookInput(false);
	}

	Super::EndPlay(EndPlayReason);
}

void AEscapeGamePlayerController::HandleCombatLockPawnChanged(APawn* PreviousPawn, APawn* NewPawn)
{
	// 相机锁定子模块仅维护 Targeting 与锁定标记；控制器本侧负责维护 UI/对话抢占所需的 Arbiter 委托。
	BindCombatLockForPawn(PreviousPawn, NewPawn);

	if (UCombatActionArbiterComponent* OldArbiter = BoundCombatArbiter.Get())
	{
		OldArbiter->OnPassivePreempted.RemoveDynamic(this, &ThisClass::HandlePawnPassivePreempted);
		OldArbiter->OnCombatModeChanged.RemoveDynamic(this, &ThisClass::HandlePawnCombatModeChanged);
	}
	BoundCombatArbiter.Reset();

	if (NewPawn)
	{
		if (UCombatActionArbiterComponent* NewArbiter = NewPawn->FindComponentByClass<UCombatActionArbiterComponent>())
		{
			NewArbiter->OnPassivePreempted.AddUniqueDynamic(this, &ThisClass::HandlePawnPassivePreempted);
			NewArbiter->OnCombatModeChanged.AddUniqueDynamic(this, &ThisClass::HandlePawnCombatModeChanged);
			BoundCombatArbiter = NewArbiter;
		}
	}
}

void AEscapeGamePlayerController::ToggleCombatDebugHUD()
{
#if !UE_BUILD_SHIPPING
	if (!IsLocalPlayerController())
	{
		return;
	}
	if (!CombatDebugHUDInstance)
	{
		CombatDebugHUDInstance = CreateWidget<UCombatPlayerDebugWidget>(this, UCombatPlayerDebugWidget::StaticClass());
		if (CombatDebugHUDInstance)
		{
			CombatDebugHUDInstance->AddToPlayerScreen(100);
		}
		return;
	}
	// 隐藏时保留订阅和三条历史，不影响战斗状态和游戏输入。
	CombatDebugHUDInstance->SetVisibility(CombatDebugHUDInstance->GetVisibility() == ESlateVisibility::Collapsed
		? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
#endif
}

void AEscapeGamePlayerController::SetupInputComponent()
{
	Super::SetupInputComponent();

	// only add IMCs for local player controllers
	if (IsLocalPlayerController())
	{
		// Add Input Mapping Contexts
		if (UEnhancedInputLocalPlayerSubsystem* Subsystem = ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(GetLocalPlayer()))
		{
			for (UInputMappingContext* CurrentContext : DefaultMappingContexts)
			{
				Subsystem->AddMappingContext(CurrentContext, 0);
			}

			// only add these IMCs if we're not using mobile touch input
			if (!SVirtualJoystick::ShouldDisplayTouchInterface())
			{
				for (UInputMappingContext* CurrentContext : MobileExcludedMappingContexts)
				{
					Subsystem->AddMappingContext(CurrentContext, 0);
				}
			}
		}
	}
}
void AEscapeGamePlayerController::ToggleInventoryUI()
{
    // 1. 如果 UI 还没创建，先创建

    UE_LOG(LogTemp, Warning, TEXT("控制器收到开包指令！")); // 第一步检查

	if (DialogueSubsystem && DialogueSubsystem->IsConversationActive())
	{
		UE_LOG(LogTemp, Warning, TEXT("背包打开被拒绝：当前正在进行对话。"));
		return;
	}

    if (!InventoryMenuClass)
    {
        UE_LOG(LogTemp, Error, TEXT("笨蛋！你忘了在蓝图里设置 InventoryMenuClass！"));
        return;
    }

    if (!InventoryMenuInstance && InventoryMenuClass)
    {
        InventoryMenuInstance = CreateWidget<UUserWidget>(this, InventoryMenuClass);

        // 通过解耦委托连接背包菜单与控制器跨菜单切换，避免 UI 强耦合控制器实现。
        if (UInventoryMenuWidget* MenuWidget = Cast<UInventoryMenuWidget>(InventoryMenuInstance))
        {
            MenuWidget->OnRequestCloseMenu.AddUObject(this, &AEscapeGamePlayerController::ToggleInventoryUI);
            MenuWidget->OnRequestToggleAttributesMenu.AddUObject(this, &AEscapeGamePlayerController::ToggleCharacterAttributesUI);
            MenuWidget->OnRequestToggleQuestJournal.AddUObject(this, &AEscapeGamePlayerController::ToggleQuestJournalUI);

            APawn* ControlledPawn = GetPawn();
            UInventoryComponent* InvComp = ControlledPawn ? ControlledPawn->FindComponentByClass<UInventoryComponent>() : nullptr;
            if (InvComp)
            {
                MenuWidget->InitializeInventory(InvComp);
            }
            else
            {
                UE_LOG(LogEscapeGame, Warning, TEXT("背包 UI 初始化警告：InventoryComponent=%s, Pawn=%s。"),
                    *GetNameSafe(InvComp),
                    *GetNameSafe(ControlledPawn));
            }
        }
        else if (InventoryMenuInstance)
        {
            UE_LOG(LogEscapeGame, Warning, TEXT("背包 UI 初始化警告：InventoryMenuInstance=%s 未继承 UInventoryMenuWidget。"),
                *GetNameSafe(InventoryMenuInstance));
        }
    }

    if (!InventoryMenuInstance)
    {
        UE_LOG(LogTemp, Error, TEXT("背包 UI 切换失败：InventoryMenuInstance 创建失败，Class=%s。"),
            InventoryMenuClass ? *InventoryMenuClass->GetName() : TEXT("None"));
        return;
    }

    // 2. 根据当前状态切换
    if (InventoryMenuInstance->IsInViewport())
    {
        // 如果开着，就关掉
        SetInventoryVisibility(false);
    }
    else
    {
		if (!CanOpenGameplayMenu())
		{
			return;
		}
        // 如果关着，就打开
		if (CharacterAttributesMenuInstance && CharacterAttributesMenuInstance->IsInViewport())
		{
			HandleCharacterAttributesMenuCloseRequested();
		}
		if (QuestJournalWidgetInstance && QuestJournalWidgetInstance->IsQuestJournalVisible())
		{
			SetQuestJournalVisibility(false);
		}
        SetInventoryVisibility(true);
    }
}

void AEscapeGamePlayerController::SetInventoryVisibility(bool bVisible)
{
    if (!InventoryMenuInstance)
    {
        UE_LOG(LogTemp, Warning, TEXT("设置背包可见性失败：InventoryMenuInstance 为空，bVisible=%s。"),
            bVisible ? TEXT("true") : TEXT("false"));
        return;
    }

    if (bVisible == InventoryMenuInstance->IsInViewport())
    {
        return;
    }

    if (bVisible)
    {
		// 每次打开重新注入当前 Pawn，兼容重生或更换角色后的组件。
		if (UInventoryMenuWidget* Menu = Cast<UInventoryMenuWidget>(InventoryMenuInstance))
		{
			Menu->InitializeInventory(GetPawn() ? GetPawn()->FindComponentByClass<UInventoryComponent>() : nullptr);
		}
        InventoryMenuInstance->AddToViewport();

        RefreshGameplayInputMode();
    }
    else
    {
        InventoryMenuInstance->RemoveFromParent();

        RefreshGameplayInputMode();
    }
}

void AEscapeGamePlayerController::ToggleQuestJournalUI()
{
	// 对话拥有最高交互优先级，不能让 Journal 抢走对话 UI 的焦点和输入模式。
	if (DialogueSubsystem && DialogueSubsystem->IsConversationActive())
	{
		UE_LOG(LogTemp, Warning, TEXT("QuestJournal 打开被拒绝：当前正在进行对话。"));
		return;
	}

	if (!QuestJournalClass)
	{
		UE_LOG(LogTemp, Error, TEXT("QuestJournal 打开失败：请在 PlayerController 蓝图中配置 QuestJournalClass。"));
		return;
	}

	// Lazy Create：未按过 J 时不创建全屏 Widget，也不生成任何动态任务行。
	if (!QuestJournalWidgetInstance)
	{
		QuestJournalWidgetInstance = CreateWidget<UQuestJournalWidget>(this, QuestJournalClass);
		if (!QuestJournalWidgetInstance)
		{
			UE_LOG(LogTemp, Error, TEXT("QuestJournal 打开失败：CreateWidget 返回空，Class=%s。"),
				*GetNameSafe(QuestJournalClass.Get()));
			return;
		}

		// 只 AddToViewport 一次，关闭时使用 Collapsed，保留动态行和 Dirty 委托。
		QuestJournalWidgetInstance->AddToViewport(20);
		QuestJournalWidgetInstance->InitializeQuestJournal(DialogueSubsystem);
		QuestJournalWidgetInstance->HideQuestJournal();
	}

	// 不能使用 IsInViewport 判断，因为缓存策略要求实例一直留在 Viewport。
	const bool bTargetVisible = !QuestJournalWidgetInstance->IsQuestJournalVisible();
	if (bTargetVisible && !CanOpenGameplayMenu())
	{
		return;
	}
	SetQuestJournalVisibility(bTargetVisible);
}

void AEscapeGamePlayerController::SetQuestJournalVisibility(const bool bVisible)
{
	if (!QuestJournalWidgetInstance)
	{
		UE_LOG(LogTemp, Warning, TEXT("QuestJournal 可见性切换失败：实例为空。"));
		return;
	}

	if (bVisible)
	{
		// Journal 与背包都是全屏交互界面，打开 Journal 前先关闭背包。
		if (CharacterAttributesMenuInstance && CharacterAttributesMenuInstance->IsInViewport())
		{
			HandleCharacterAttributesMenuCloseRequested();
		}
		if (InventoryMenuInstance && InventoryMenuInstance->IsInViewport())
		{
			SetInventoryVisibility(false);
		}

		// ShowQuestJournal 内部根据 Dirty 决定是否重建；Controller 不参与任务查询。
		QuestJournalWidgetInstance->ShowQuestJournal();

		RefreshGameplayInputMode();
	}
	else
	{
		// 关闭只切换 Collapsed，不 RemoveFromParent，确保关闭期间仍能接收任务变化事件。
		QuestJournalWidgetInstance->HideQuestJournal();

		RefreshGameplayInputMode();
	}
}

void AEscapeGamePlayerController::ToggleCharacterAttributesUI()
{
	if (DialogueSubsystem && DialogueSubsystem->IsConversationActive())
	{
		UE_LOG(LogTemp, Warning, TEXT("角色属性菜单打开被拒绝：当前正在进行对话。"));
		return;
	}

	if (!CharacterAttributesMenuClass)
	{
		UE_LOG(LogTemp, Error, TEXT("角色属性菜单打开失败：请在 PlayerController 蓝图中配置 CharacterAttributesMenuClass。"));
		return;
	}

	if (!CharacterAttributesMenuInstance)
	{
		CharacterAttributesMenuInstance = CreateWidget<UCharacterAttributesMenuWidget>(this, CharacterAttributesMenuClass);
		if (!CharacterAttributesMenuInstance)
		{
			UE_LOG(LogTemp, Error, TEXT("角色属性菜单 CreateWidget 失败：Class=%s。"), *GetNameSafe(CharacterAttributesMenuClass.Get()));
			return;
		}

		CharacterAttributesMenuInstance->OnCloseRequested.AddDynamic(
			this,
			&AEscapeGamePlayerController::HandleCharacterAttributesMenuCloseRequested);

		const AEscapeGameCharacter* CharacterPawn = Cast<AEscapeGameCharacter>(GetPawn());
		CharacterAttributesMenuInstance->InitializeAttributes(CharacterPawn ? CharacterPawn->GetAbilityAttributeSet() : nullptr);
	}

	if (CharacterAttributesMenuInstance->IsInViewport())
	{
		HandleCharacterAttributesMenuCloseRequested();
		return;
	}
	if (!CanOpenGameplayMenu())
	{
		return;
	}

	if (InventoryMenuInstance && InventoryMenuInstance->IsInViewport())
	{
		SetInventoryVisibility(false);
	}
	if (QuestJournalWidgetInstance && QuestJournalWidgetInstance->IsQuestJournalVisible())
	{
		SetQuestJournalVisibility(false);
	}

	const AEscapeGameCharacter* CharacterPawn = Cast<AEscapeGameCharacter>(GetPawn());
	CharacterAttributesMenuInstance->InitializeAttributes(CharacterPawn ? CharacterPawn->GetAbilityAttributeSet() : nullptr);
	CharacterAttributesMenuInstance->AddToViewport(20);
	RefreshGameplayInputMode();
}

void AEscapeGamePlayerController::HandleCharacterAttributesMenuCloseRequested()
{
	if (!CharacterAttributesMenuInstance || !CharacterAttributesMenuInstance->IsInViewport())
	{
		return;
	}

	CharacterAttributesMenuInstance->RemoveFromParent();
	RefreshGameplayInputMode();
}

void AEscapeGamePlayerController::HandleDialogueConversationStarted(const FConversationSession& Session)
{
	if (!Session.bIsActive)
	{
		UE_LOG(LogTemp, Warning, TEXT("对话 UI 打开失败：收到的 Session 不是激活状态。DialogueID=%s。"),
			*Session.DialogueID.ToString());
		return;
	}

	ShowDialogueUI();
}

void AEscapeGamePlayerController::HandleDialogueConversationEnded(EInterruptReason Reason)
{
	HideDialogueUI();
}

void AEscapeGamePlayerController::ShowDialogueUI()
{
	if (!DialogueWidgetClass)
	{
		UE_LOG(LogTemp, Error, TEXT("对话 UI 打开失败：请在 PlayerController 蓝图里设置 DialogueWidgetClass。"));
		return;
	}

	if (!DialogueSubsystem)
	{
		UE_LOG(LogTemp, Error, TEXT("对话 UI 打开失败：DialogueSubsystem 为空。"));
		return;
	}

	if (QuestJournalWidgetInstance && QuestJournalWidgetInstance->IsQuestJournalVisible())
	{
		SetQuestJournalVisibility(false);
	}
	if (CharacterAttributesMenuInstance && CharacterAttributesMenuInstance->IsInViewport())
	{
		HandleCharacterAttributesMenuCloseRequested();
	}
	if (InventoryMenuInstance && InventoryMenuInstance->IsInViewport())
	{
		SetInventoryVisibility(false);
	}

	if (!DialogueWidgetInstance)
	{
		DialogueWidgetInstance = CreateWidget<UDialogueWidget>(this, DialogueWidgetClass);
		if (!DialogueWidgetInstance)
		{
			UE_LOG(LogTemp, Error, TEXT("对话 UI 打开失败：CreateWidget 返回空，Class=%s。"), *GetNameSafe(DialogueWidgetClass));
			return;
		}
	}

	DialogueWidgetInstance->InitializeDialogueWidget(DialogueSubsystem);

	if (!DialogueWidgetInstance->IsInViewport())
	{
		DialogueWidgetInstance->AddToViewport();
	}

	RefreshGameplayInputMode();
}

void AEscapeGamePlayerController::HideDialogueUI()
{
	if (DialogueWidgetInstance && DialogueWidgetInstance->IsInViewport())
	{
		DialogueWidgetInstance->RemoveFromParent();
	}

	RefreshGameplayInputMode();
}

void AEscapeGamePlayerController::FlushPressedKeys()
{
	if (AEscapeGameCharacter* CharacterPawn = Cast<AEscapeGameCharacter>(GetPawn()))
	{
		CharacterPawn->ResetGameplayInput();
	}
	Super::FlushPressedKeys();
}

void AEscapeGamePlayerController::RefreshGameplayInputMode()
{
	UUserWidget* FocusWidget = nullptr;
	if (DialogueWidgetInstance && DialogueWidgetInstance->IsInViewport())
	{
		FocusWidget = DialogueWidgetInstance;
	}
	else if (CharacterAttributesMenuInstance && CharacterAttributesMenuInstance->IsInViewport())
	{
		FocusWidget = CharacterAttributesMenuInstance;
	}
	else if (QuestJournalWidgetInstance && QuestJournalWidgetInstance->IsQuestJournalVisible())
	{
		FocusWidget = QuestJournalWidgetInstance;
	}
	else if (InventoryMenuInstance && InventoryMenuInstance->IsInViewport())
	{
		FocusWidget = InventoryMenuInstance;
	}

	const bool bNewModalInput = FocusWidget != nullptr;
	if (bModalGameplayInput != bNewModalInput)
	{
		// 本控制器只增减自己持有的一层，保留 GAS 等系统叠加的移动和视角锁。
		bModalGameplayInput = bNewModalInput;
		SetIgnoreMoveInput(bModalGameplayInput);
		SetIgnoreLookInput(bModalGameplayInput);
		FlushPressedKeys();
	}

	if (FocusWidget)
	{
		FInputModeGameAndUI InputMode;
		InputMode.SetWidgetToFocus(FocusWidget->TakeWidget());
		InputMode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
		SetInputMode(InputMode);
	}
	else
	{
		SetInputMode(FInputModeGameOnly());
	}
	bShowMouseCursor = bModalGameplayInput;
}

bool AEscapeGamePlayerController::CanOpenGameplayMenu() const
{
	const APawn* ControlledPawn = GetPawn();
	const UCombatActionArbiterComponent* Arbiter = ControlledPawn
		? ControlledPawn->FindComponentByClass<UCombatActionArbiterComponent>()
		: nullptr;
	if (!Arbiter)
	{
		return true;
	}
	return !Arbiter->IsHardControlledOrDead() && !Arbiter->IsInCombatActionState();
}

void AEscapeGamePlayerController::HandlePawnPassivePreempted(
	EDamageReactionType ReactionType,
	const FGameplayTag& IncomingAttackTag)
{
	if (DialogueSubsystem && DialogueSubsystem->IsConversationActive())
	{
		if (ReactionType == EDamageReactionType::Death)
		{
			DialogueSubsystem->EndConversation(EInterruptReason::Death);
		}
		else
		{
			DialogueSubsystem->RequestInterruptConversation(EInterruptReason::CombatStart);
		}
	}
	if (InventoryMenuInstance && InventoryMenuInstance->IsInViewport())
	{
		SetInventoryVisibility(false);
	}
	if (QuestJournalWidgetInstance && QuestJournalWidgetInstance->IsQuestJournalVisible())
	{
		SetQuestJournalVisibility(false);
	}
	if (CharacterAttributesMenuInstance && CharacterAttributesMenuInstance->IsInViewport())
	{
		HandleCharacterAttributesMenuCloseRequested();
	}
	RefreshGameplayInputMode();
}

void AEscapeGamePlayerController::HandlePawnCombatModeChanged(
	EExplorationCombatMode NewMode,
	EExplorationCombatMode OldMode)
{
	if (NewMode != EExplorationCombatMode::InCombat || !DialogueSubsystem || !DialogueSubsystem->IsConversationActive())
	{
		return;
	}

	const UDialogueParticipantComponent* Participant = DialogueSubsystem->GetActiveParticipantComponent();
	const bool bForcedDialogue = Participant &&
		(Participant->bForceDialogueBeforeCombat ||
		 Participant->TriggerMode == EDialogueTriggerMode::ForcedBeforeCombat ||
		 Participant->TriggerMode == EDialogueTriggerMode::BossIntro ||
		 Participant->TriggerMode == EDialogueTriggerMode::ScriptedOnly);
	if (!bForcedDialogue)
	{
		DialogueSubsystem->RequestInterruptConversation(EInterruptReason::CombatStart);
	}
}
