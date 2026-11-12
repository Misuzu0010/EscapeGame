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
#include "EditorTools/CharacterAttributesMenuWidget.h"
#include "Character/EscapeGameCharacter.h"

void AEscapeGamePlayerController::BeginPlay()
{
	Super::BeginPlay();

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

        // --- 初始化 UI 数据 ---
        // 控制器要去问控制的 Pawn：“你身上有背包组件吗？”
        APawn* ControlledPawn = GetPawn();
        if (ControlledPawn && InventoryMenuInstance)
        {
            UInventoryComponent* InvComp = ControlledPawn->FindComponentByClass<UInventoryComponent>();
            UInventoryMenuWidget* MenuWidget = Cast<UInventoryMenuWidget>(InventoryMenuInstance);
            if (MenuWidget && InvComp)
            {
                MenuWidget->InitializeInventory(InvComp);
            }
            else
            {
                UE_LOG(LogTemp, Warning, TEXT("背包 UI 初始化警告：MenuWidget=%s, InventoryComponent=%s, Pawn=%s。"),
                    *GetNameSafe(MenuWidget),
                    *GetNameSafe(InvComp),
                    *GetNameSafe(ControlledPawn));
            }
        }
        else
        {
            UE_LOG(LogTemp, Warning, TEXT("背包 UI 初始化警告：ControlledPawn=%s, InventoryMenuInstance=%s。"),
                *GetNameSafe(ControlledPawn),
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

        // === 这里的代码完全是你原来的逻辑，只是换了个地方 ===
        FInputModeGameAndUI InputMode;
        InputMode.SetWidgetToFocus(InventoryMenuInstance->TakeWidget());
        InputMode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);

        SetInputMode(InputMode);
        bShowMouseCursor = true;

        // 既然是 Controller，直接设置自己就行，不用 GetController() 了
        SetIgnoreMoveInput(true);
        SetIgnoreLookInput(true);
    }
    else
    {
        InventoryMenuInstance->RemoveFromParent();

        FInputModeGameOnly InputMode;
        SetInputMode(InputMode);
        bShowMouseCursor = false;

        SetIgnoreMoveInput(false);
        SetIgnoreLookInput(false);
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
	SetQuestJournalVisibility(!QuestJournalWidgetInstance->IsQuestJournalVisible());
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

		FInputModeGameAndUI InputMode;
		InputMode.SetWidgetToFocus(QuestJournalWidgetInstance->TakeWidget());
		InputMode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
		SetInputMode(InputMode);
		bShowMouseCursor = true;
		SetIgnoreMoveInput(true);
		SetIgnoreLookInput(true);
	}
	else
	{
		// 关闭只切换 Collapsed，不 RemoveFromParent，确保关闭期间仍能接收任务变化事件。
		QuestJournalWidgetInstance->HideQuestJournal();

		FInputModeGameOnly InputMode;
		SetInputMode(InputMode);
		bShowMouseCursor = false;
		SetIgnoreMoveInput(false);
		SetIgnoreLookInput(false);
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
	FInputModeGameAndUI InputMode;
	InputMode.SetWidgetToFocus(CharacterAttributesMenuInstance->TakeWidget());
	InputMode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
	SetInputMode(InputMode);
	bShowMouseCursor = true;
	SetIgnoreMoveInput(true);
	SetIgnoreLookInput(true);
}

void AEscapeGamePlayerController::HandleCharacterAttributesMenuCloseRequested()
{
	if (!CharacterAttributesMenuInstance || !CharacterAttributesMenuInstance->IsInViewport())
	{
		return;
	}

	CharacterAttributesMenuInstance->RemoveFromParent();
	FInputModeGameOnly InputMode;
	SetInputMode(InputMode);
	bShowMouseCursor = false;
	SetIgnoreMoveInput(false);
	SetIgnoreLookInput(false);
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

	FInputModeGameAndUI InputMode;
	InputMode.SetWidgetToFocus(DialogueWidgetInstance->TakeWidget());
	InputMode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
	SetInputMode(InputMode);
	bShowMouseCursor = true;

	SetIgnoreMoveInput(true);
	SetIgnoreLookInput(true);
}

void AEscapeGamePlayerController::HideDialogueUI()
{
	if (DialogueWidgetInstance && DialogueWidgetInstance->IsInViewport())
	{
		DialogueWidgetInstance->RemoveFromParent();
	}

	FInputModeGameOnly InputMode;
	SetInputMode(InputMode);
	bShowMouseCursor = false;

	SetIgnoreMoveInput(false);
	SetIgnoreLookInput(false);
}
