// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Dialogue/EscapeDialogueTypes.h"
#include "GameFramework/PlayerController.h"
#include "EscapeGamePlayerController.generated.h"

class UInventoryComponent;
class UInputMappingContext;
class UUserWidget;
class UDialogueQuestSubsystem;
class UDialogueWidget;
class UQuestJournalWidget;
class UCharacterAttributesMenuWidget;

/**
 *  Basic PlayerController class for a third person game
 *  Manages input mappings
 */
UCLASS(abstract)
class AEscapeGamePlayerController : public APlayerController
{
	GENERATED_BODY()
	
protected:

	/** Input Mapping Contexts */
	UPROPERTY(EditAnywhere, Category ="Input|Input Mappings")
	TArray<UInputMappingContext*> DefaultMappingContexts;

	/** Input Mapping Contexts */
	UPROPERTY(EditAnywhere, Category="Input|Input Mappings")
	TArray<UInputMappingContext*> MobileExcludedMappingContexts;

	/** Mobile controls widget to spawn */
	UPROPERTY(EditAnywhere, Category="Input|Touch Controls")
	TSubclassOf<UUserWidget> MobileControlsWidgetClass;

	/** Pointer to the mobile controls widget */
	TObjectPtr<UUserWidget> MobileControlsWidget;

	UPROPERTY(EditDefaultsOnly, Category = "UI")
	TSubclassOf<UUserWidget> InventoryMenuClass;

	// 运行时保存的实例
	UPROPERTY()
	UUserWidget* InventoryMenuInstance;

	// 对话 UI 蓝图类。需要在 PlayerController 蓝图里设置为继承 UDialogueWidget 的 WBP。
	UPROPERTY(EditDefaultsOnly, Category = "UI|Dialogue")
	TSubclassOf<UDialogueWidget> DialogueWidgetClass;

	// 当前正在显示的对话 UI 实例。
	UPROPERTY()
	TObjectPtr<UDialogueWidget> DialogueWidgetInstance;

	// 运行时对话子系统引用，用来绑定开始/结束会话事件。
	UPROPERTY()
	TObjectPtr<UDialogueQuestSubsystem> DialogueSubsystem;

	// 要创建的 Journal WBP 类；应在 PlayerController 蓝图中配置为 WBP_QuestJournal。
	UPROPERTY(EditDefaultsOnly, Category="UI|Quest")
	TSubclassOf<UQuestJournalWidget> QuestJournalClass;

	// Journal 唯一运行时实例。UPROPERTY 强引用防止 GC；创建后常驻 Viewport 以保留缓存和委托。
	UPROPERTY()
	TObjectPtr<UQuestJournalWidget> QuestJournalWidgetInstance;

	/** 角色属性菜单类；在 PlayerController 蓝图默认值中指定属性菜单 WBP。 */
	UPROPERTY(EditDefaultsOnly, Category = "UI|Character Attributes")
	TSubclassOf<UCharacterAttributesMenuWidget> CharacterAttributesMenuClass;

	/** 角色属性菜单运行时实例；关闭时保留实例并从 Viewport 移除。 */
	UPROPERTY()
	TObjectPtr<UCharacterAttributesMenuWidget> CharacterAttributesMenuInstance;

	/** Gameplay initialization */
	virtual void BeginPlay() override;

	/** Input mapping context setup */
	virtual void SetupInputComponent() override;

	// 辅助函数：专门用来开关
	void SetInventoryVisibility(bool bVisible);

	UFUNCTION()
	void HandleDialogueConversationStarted(const FConversationSession& Session);

	UFUNCTION()
	void HandleDialogueConversationEnded(EInterruptReason Reason);

	void ShowDialogueUI();
	void HideDialogueUI();

	// 只负责 Journal 的 Visible/Collapsed 与输入模式，不查询或修改任务状态。
	void SetQuestJournalVisibility(bool bVisible);

	/** 响应属性菜单关闭请求并恢复游戏输入模式。 */
	UFUNCTION()
	void HandleCharacterAttributesMenuCloseRequested();
public:
	UFUNCTION()
	void ToggleInventoryUI();

	// J 键最终调用入口：首次创建并初始化 Journal，后续只切换其逻辑可见状态。
	UFUNCTION()
	void ToggleQuestJournalUI();

	/** 供现有 UI 按钮调用，创建或切换角色属性菜单。 */
	UFUNCTION(BlueprintCallable, Category = "UI|Character Attributes")
	void ToggleCharacterAttributesUI();


};
