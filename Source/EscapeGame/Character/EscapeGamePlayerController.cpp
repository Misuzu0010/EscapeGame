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
#include "UI/GameHUDWidget.h"
#include "UI/QuestJournalWidget.h"
#include "UI/CharacterAttributesMenuWidget.h"
#include "Character/EscapeGameCharacter.h"
#include "Combat/Debug/CombatPlayerDebugWidget.h"
#include "UI/RuntimePropertyTunerWidget.h"
#include "Combat/FSM/CombatActionArbiterComponent.h"
#include "Dialogue/DialogueParticipantComponent.h"
#include "Interaction/InteractComponent.h"

namespace EscapeUIZOrder
{
	constexpr int32 MainHUD = 0;
	constexpr int32 GameplayMenu = 20;
	constexpr int32 Dialogue = 30;
	constexpr int32 DebugHUD = 100;
	constexpr int32 PropertyTuner = 110;
}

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
	if (SVirtualJoystick::ShouldDisplayTouchInterface() && IsLocalPlayerController() && MobileControlsWidgetClass)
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

	if (HUDWidgetInstance)
	{
		HUDWidgetInstance->RemoveFromParent();
		HUDWidgetInstance = nullptr;
	}
	if (CombatDebugHUDInstance)
	{
		CombatDebugHUDInstance->RemoveFromParent();
		CombatDebugHUDInstance = nullptr;
	}
	if (PropertyTunerInstance)
	{
		PropertyTunerInstance->OnCloseRequested.Unbind();
		PropertyTunerInstance->OnInputLockToggled.Unbind();
		PropertyTunerInstance->RemoveFromParent();
		PropertyTunerInstance = nullptr;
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
		QuestJournalWidgetInstance->OnCloseRequested.RemoveDynamic(
			this, &AEscapeGamePlayerController::HandleQuestJournalCloseRequested);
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
	bDialogueCursorActive = false;
	if (bModalGameplayInput)
	{
		bModalGameplayInput = false;
		SetIgnoreMoveInput(false);
		SetIgnoreLookInput(false);
	}

	Super::EndPlay(EndPlayReason);
}

void AEscapeGamePlayerController::EnsureHUDForPawn(APawn* NewPawn)
{
	if (!IsLocalPlayerController())
	{
		return;
	}

	AEscapeGameCharacter* CharacterPawn = Cast<AEscapeGameCharacter>(NewPawn);
	if (!CharacterPawn)
	{
		if (HUDWidgetInstance)
		{
			HUDWidgetInstance->BindInteractComponent(nullptr);
			HUDWidgetInstance->BindHotbarCharacter(nullptr);
		}
		return;
	}

	if (!HUDWidgetInstance)
	{
		TSubclassOf<UUserWidget> EffectiveHUDClass = HUDWidgetClass ? HUDWidgetClass : CharacterPawn->GetHUDWidgetClass();
		if (!EffectiveHUDClass)
		{
			UE_LOG(LogEscapeGame, Warning, TEXT("跳过 HUD 创建：PlayerController 与角色 %s 均未配置 HUDWidgetClass。"),
				*GetNameSafe(CharacterPawn));
			return;
		}

		HUDWidgetInstance = CreateWidget<UGameHUDWidget>(this, EffectiveHUDClass);
		if (!HUDWidgetInstance)
		{
			UE_LOG(LogEscapeGame, Error, TEXT("HUD 创建失败：请检查 HUDWidgetClass 是否继承自 UGameHUDWidget。Class=%s。"),
				*GetNameSafe(EffectiveHUDClass.Get()));
			return;
		}

		HUDWidgetInstance->AddToViewport(EscapeUIZOrder::MainHUD);
	}
	else if (!HUDWidgetInstance->IsInViewport())
	{
		HUDWidgetInstance->AddToViewport(EscapeUIZOrder::MainHUD);
	}

	HUDWidgetInstance->InitializeGASWidget(CharacterPawn->GetAbilityAttributeSet(), CharacterPawn->InventoryComp);
	HUDWidgetInstance->BindInteractComponent(CharacterPawn->InteractComp);
	HUDWidgetInstance->BindHotbarCharacter(CharacterPawn);

	const bool bAnyModalOpen =
		(DialogueWidgetInstance && DialogueWidgetInstance->IsInViewport())
		|| (CharacterAttributesMenuInstance && CharacterAttributesMenuInstance->IsInViewport())
		|| (QuestJournalWidgetInstance && QuestJournalWidgetInstance->IsQuestJournalVisible())
		|| (InventoryMenuInstance && InventoryMenuInstance->IsInViewport());
	HUDWidgetInstance->SetVisibility(bAnyModalOpen
		? ESlateVisibility::Collapsed
		: ESlateVisibility::SelfHitTestInvisible);
}

void AEscapeGamePlayerController::HandleCombatLockPawnChanged(APawn* PreviousPawn, APawn* NewPawn)
{
	// 相机锁定子模块仅维护 Targeting 与锁定标记；控制器本侧负责维护 UI/对话抢占所需的 Arbiter 与交互委托。
	BindCombatLockForPawn(PreviousPawn, NewPawn);

	if (UCombatActionArbiterComponent* OldArbiter = BoundCombatArbiter.Get())
	{
		OldArbiter->OnPassivePreempted.RemoveDynamic(this, &ThisClass::HandlePawnPassivePreempted);
		OldArbiter->OnCombatModeChanged.RemoveDynamic(this, &ThisClass::HandlePawnCombatModeChanged);
	}
	BoundCombatArbiter.Reset();

	if (UInteractComponent* OldInteract = BoundInteractComponent.Get())
	{
		OldInteract->OnRequestToggleInventory.RemoveDynamic(this, &ThisClass::ToggleInventoryUI);
	}
	BoundInteractComponent.Reset();

	if (NewPawn)
	{
		if (UCombatActionArbiterComponent* NewArbiter = NewPawn->FindComponentByClass<UCombatActionArbiterComponent>())
		{
			NewArbiter->OnPassivePreempted.AddUniqueDynamic(this, &ThisClass::HandlePawnPassivePreempted);
			NewArbiter->OnCombatModeChanged.AddUniqueDynamic(this, &ThisClass::HandlePawnCombatModeChanged);
			BoundCombatArbiter = NewArbiter;
		}
		if (UInteractComponent* NewInteract = NewPawn->FindComponentByClass<UInteractComponent>())
		{
			NewInteract->OnRequestToggleInventory.AddUniqueDynamic(this, &ThisClass::ToggleInventoryUI);
			BoundInteractComponent = NewInteract;
		}
	}

	EnsureHUDForPawn(NewPawn);

	// 更换或销毁 Pawn 时同步关闭或重绑已打开的菜单，防止界面停留在失效角色的组件引用上。
	if (PreviousPawn != NewPawn)
	{
		if (InventoryMenuInstance && InventoryMenuInstance->IsInViewport())
		{
			if (UInventoryMenuWidget* Menu = Cast<UInventoryMenuWidget>(InventoryMenuInstance))
			{
				UInventoryComponent* NewInv = NewPawn ? NewPawn->FindComponentByClass<UInventoryComponent>() : nullptr;
				if (NewInv)
				{
					Menu->InitializeInventory(NewInv);
				}
				else
				{
					SetInventoryVisibility(false);
				}
			}
		}
		if (CharacterAttributesMenuInstance && CharacterAttributesMenuInstance->IsInViewport())
		{
			if (AEscapeGameCharacter* NewCharacter = Cast<AEscapeGameCharacter>(NewPawn))
			{
				CharacterAttributesMenuInstance->InitializeForCharacter(NewCharacter);
			}
			else
			{
				CloseCharacterAttributesMenu(true);
			}
		}
		if (PropertyTunerInstance && PropertyTunerInstance->IsTunerOpen())
		{
			PropertyTunerInstance->RefreshAllTargets();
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
			CombatDebugHUDInstance->AddToPlayerScreen(EscapeUIZOrder::DebugHUD);
		}
		return;
	}
	// 隐藏时保留订阅和三条历史，不影响战斗状态和游戏输入。
	CombatDebugHUDInstance->SetVisibility(CombatDebugHUDInstance->GetVisibility() == ESlateVisibility::Collapsed
		? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
#endif
}

void AEscapeGamePlayerController::TogglePropertyTuner()
{
#if !UE_BUILD_SHIPPING
	if (!IsLocalPlayerController())
	{
		return;
	}
	if (!PropertyTunerInstance)
	{
		PropertyTunerInstance = CreateWidget<URuntimePropertyTunerWidget>(this, URuntimePropertyTunerWidget::StaticClass());
		if (!PropertyTunerInstance)
		{
			return;
		}
		PropertyTunerInstance->SetToggleKey(PropertyTunerToggleKey);
		PropertyTunerInstance->OnCloseRequested.BindUObject(this, &AEscapeGamePlayerController::TogglePropertyTuner);
		PropertyTunerInstance->OnInputLockToggled.BindUObject(this, &AEscapeGamePlayerController::RefreshGameplayInputMode);
		PropertyTunerInstance->AddToPlayerScreen(EscapeUIZOrder::PropertyTuner);
		RefreshGameplayInputMode();
		return;
	}

	const bool bWillOpen = !PropertyTunerInstance->IsTunerOpen();
	PropertyTunerInstance->SetVisibility(bWillOpen ? ESlateVisibility::SelfHitTestInvisible : ESlateVisibility::Collapsed);
	if (bWillOpen)
	{
		PropertyTunerInstance->RefreshAllTargets();
	}
	RefreshGameplayInputMode();
#endif
}

void AEscapeGamePlayerController::SetupInputComponent()
{
	Super::SetupInputComponent();

	// only add IMCs for local player controllers
	if (IsLocalPlayerController())
	{
#if !UE_BUILD_SHIPPING
		if (InputComponent && PropertyTunerToggleKey.IsValid())
		{
			FInputKeyBinding& Binding = InputComponent->BindKey(PropertyTunerToggleKey, IE_Pressed, this, &AEscapeGamePlayerController::TogglePropertyTuner);
			Binding.bExecuteWhenPaused = true;
		}
#endif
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
        SetInventoryVisibility(false, true);
    }
    else
    {
		if (!CanOpenGameplayMenu())
		{
			return;
		}
        // 切页时先静默关闭其他全屏菜单，待本界面打开后再一次性刷新输入模式，避免闪烁。
        CloseOtherGameplayMenus(InventoryMenuInstance);
        SetInventoryVisibility(true, true);
    }
}

void AEscapeGamePlayerController::SetInventoryVisibility(bool bVisible, bool bRefreshInputMode)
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
        InventoryMenuInstance->AddToViewport(EscapeUIZOrder::GameplayMenu);
    }
    else
    {
        InventoryMenuInstance->RemoveFromParent();
    }

	if (bRefreshInputMode)
	{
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
		QuestJournalWidgetInstance->AddToViewport(EscapeUIZOrder::GameplayMenu);
		QuestJournalWidgetInstance->OnCloseRequested.AddUniqueDynamic(
			this, &AEscapeGamePlayerController::HandleQuestJournalCloseRequested);
		QuestJournalWidgetInstance->InitializeQuestJournal(DialogueSubsystem);
		QuestJournalWidgetInstance->HideQuestJournal();
	}

	// 不能使用 IsInViewport 判断，因为缓存策略要求实例一直留在 Viewport。
	const bool bTargetVisible = !QuestJournalWidgetInstance->IsQuestJournalVisible();
	if (bTargetVisible && !CanOpenGameplayMenu())
	{
		return;
	}
	SetQuestJournalVisibility(bTargetVisible, true);
}

void AEscapeGamePlayerController::SetQuestJournalVisibility(const bool bVisible, const bool bRefreshInputMode)
{
	if (!QuestJournalWidgetInstance)
	{
		UE_LOG(LogTemp, Warning, TEXT("QuestJournal 可见性切换失败：实例为空。"));
		return;
	}

	if (bVisible)
	{
		// Journal 与其他全屏界面互斥，打开前先静默关闭其余界面。
		CloseOtherGameplayMenus(QuestJournalWidgetInstance);

		// ShowQuestJournal 内部根据 Dirty 决定是否重建；Controller 不参与任务查询。
		QuestJournalWidgetInstance->ShowQuestJournal();
	}
	else
	{
		// 关闭只切换 Collapsed，不 RemoveFromParent，确保关闭期间仍能接收任务变化事件。
		QuestJournalWidgetInstance->HideQuestJournal();
	}

	if (bRefreshInputMode)
	{
		RefreshGameplayInputMode();
	}
}

void AEscapeGamePlayerController::HandleQuestJournalCloseRequested()
{
	if (!QuestJournalWidgetInstance || !QuestJournalWidgetInstance->IsQuestJournalVisible())
	{
		return;
	}

	SetQuestJournalVisibility(false, true);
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

		CharacterAttributesMenuInstance->OnCloseRequested.AddUniqueDynamic(
			this,
			&AEscapeGamePlayerController::HandleCharacterAttributesMenuCloseRequested);
	}

	if (CharacterAttributesMenuInstance->IsInViewport())
	{
		CloseCharacterAttributesMenu(true);
		return;
	}
	if (!CanOpenGameplayMenu())
	{
		return;
	}

	CloseOtherGameplayMenus(CharacterAttributesMenuInstance);

	AEscapeGameCharacter* CharacterPawn = Cast<AEscapeGameCharacter>(GetPawn());
	CharacterAttributesMenuInstance->InitializeForCharacter(CharacterPawn);
	CharacterAttributesMenuInstance->AddToViewport(EscapeUIZOrder::GameplayMenu);
	RefreshGameplayInputMode();
}

void AEscapeGamePlayerController::CloseCharacterAttributesMenu(bool bRefreshInputMode)
{
	if (!CharacterAttributesMenuInstance || !CharacterAttributesMenuInstance->IsInViewport())
	{
		return;
	}

	CharacterAttributesMenuInstance->RemoveFromParent();
	if (bRefreshInputMode)
	{
		RefreshGameplayInputMode();
	}
}

void AEscapeGamePlayerController::HandleCharacterAttributesMenuCloseRequested()
{
	CloseCharacterAttributesMenu(true);
}

void AEscapeGamePlayerController::CloseOtherGameplayMenus(const UUserWidget* ExceptWidget)
{
	if (InventoryMenuInstance && InventoryMenuInstance != ExceptWidget && InventoryMenuInstance->IsInViewport())
	{
		SetInventoryVisibility(false, false);
	}
	if (QuestJournalWidgetInstance && QuestJournalWidgetInstance != ExceptWidget && QuestJournalWidgetInstance->IsQuestJournalVisible())
	{
		SetQuestJournalVisibility(false, false);
	}
	if (CharacterAttributesMenuInstance && CharacterAttributesMenuInstance != ExceptWidget && CharacterAttributesMenuInstance->IsInViewport())
	{
		CloseCharacterAttributesMenu(false);
	}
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

	CloseOtherGameplayMenus(nullptr);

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
		DialogueWidgetInstance->AddToViewport(EscapeUIZOrder::Dialogue);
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

bool AEscapeGamePlayerController::IsDialogueBlockingCombat() const
{
	return bDialogueCursorActive || (DialogueWidgetInstance && DialogueWidgetInstance->IsInViewport());
}

void AEscapeGamePlayerController::RefreshGameplayInputMode()
{
	UUserWidget* FocusWidget = nullptr;
	bool bDialogueActiveInViewport = false;
	if (DialogueWidgetInstance && DialogueWidgetInstance->IsInViewport())
	{
		FocusWidget = DialogueWidgetInstance;
		bDialogueActiveInViewport = true;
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

	const bool bTunerOpen = PropertyTunerInstance && PropertyTunerInstance->IsTunerOpen();
	const bool bTunerLocksInput = bTunerOpen && PropertyTunerInstance->WantsLockGameplayInput();

	// 非锁玩家移动对话（bLockPlayer=false）保持鼠标可选选项且拦截战斗出招，但不锁死移动输入，允许走远触发 LeaveRange。
	// 参数调优面板默认不锁移动与镜头，允许边操控角色/锁定边拖滑块；勾选「输入已锁」后才锁定底层输入。
	const bool bShouldLockMoveAndLook =
		(FocusWidget != nullptr && (!bDialogueActiveInViewport || !DialogueSubsystem || DialogueSubsystem->ActiveSession.bLockPlayer))
		|| bTunerLocksInput;
	const bool bWasDialogueCursorActive = bDialogueCursorActive;
	bDialogueCursorActive = bDialogueActiveInViewport && !bShouldLockMoveAndLook;

	if (bModalGameplayInput != bShouldLockMoveAndLook)
	{
		// 本控制器只增减自己持有的一层，保留 GAS 等系统叠加的移动和视角锁。
		bModalGameplayInput = bShouldLockMoveAndLook;
		SetIgnoreMoveInput(bModalGameplayInput);
		SetIgnoreLookInput(bModalGameplayInput);
		FlushPressedKeys();
	}
	else if (bWasDialogueCursorActive && !bDialogueCursorActive)
	{
		// 非锁移动对话结束时清空当帧鼠标/按键残留，防止点击「告辞」或结束最后一句时误触发一次挥刀进入 InCombat。
		FlushPressedKeys();
	}

	if (HUDWidgetInstance)
	{
		HUDWidgetInstance->SetVisibility(FocusWidget != nullptr
			? ESlateVisibility::Collapsed
			: ESlateVisibility::SelfHitTestInvisible);
	}

	UUserWidget* EffectiveUIWidget = FocusWidget ? FocusWidget : (bTunerOpen ? PropertyTunerInstance.Get() : nullptr);
	if (EffectiveUIWidget)
	{
		FInputModeGameAndUI InputMode;
		if (FocusWidget)
		{
			InputMode.SetWidgetToFocus(FocusWidget->TakeWidget());
		}
		InputMode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
		InputMode.SetHideCursorDuringCapture(false);
		SetInputMode(InputMode);
	}
	else
	{
		SetInputMode(FInputModeGameOnly());
	}
	bShowMouseCursor = (EffectiveUIWidget != nullptr);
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
	CloseOtherGameplayMenus(nullptr);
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
