// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Character/Components/StateMachineComponent.h"
#include "Combat/FSM/CombatFSMTypes.h"
#include "Dialogue/EscapeDialogueTypes.h"
#include "GameFramework/PlayerController.h"
#include "InputCoreTypes.h"
#include "EscapeGamePlayerController.generated.h"

class UCombatActionArbiterComponent;
class UCombatTargetingComponent;
class USpringArmComponent;

class UGameHUDWidget;
class UInteractComponent;
class UInventoryComponent;
class UInputMappingContext;
class UCombatLockMarkerWidget;
class UUserWidget;
class UDialogueQuestSubsystem;
class UDialogueWidget;
class UQuestJournalWidget;
class UCharacterAttributesMenuWidget;
class UCombatPlayerDebugWidget;
class URuntimePropertyTunerWidget;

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
	UPROPERTY(EditAnywhere, Category ="Input|Input Mappings", meta = (DisplayName = "默认输入映射上下文"))
	TArray<UInputMappingContext*> DefaultMappingContexts;

	/** Input Mapping Contexts */
	UPROPERTY(EditAnywhere, Category="Input|Input Mappings", meta = (DisplayName = "移动端排除的输入映射上下文"))
	TArray<UInputMappingContext*> MobileExcludedMappingContexts;

	/** Mobile controls widget to spawn */
	UPROPERTY(EditAnywhere, Category="Input|Touch Controls", meta = (DisplayName = "移动端操作控件类"))
	TSubclassOf<UUserWidget> MobileControlsWidgetClass;

	/** Pointer to the mobile controls widget */
	TObjectPtr<UUserWidget> MobileControlsWidget;

	/** 主 HUD 控件类；为空时自动回退读取所控角色蓝图的 HUDWidgetClass。 */
	UPROPERTY(EditDefaultsOnly, Category = "UI", meta = (DisplayName = "主界面控件类"))
	TSubclassOf<UUserWidget> HUDWidgetClass;

	/** 本地玩家唯一主 HUD 实例，由控制器托管生命周期并在换 Pawn / 重生时复用重绑，避免重复叠加泄漏。 */
	UPROPERTY(Transient)
	TObjectPtr<UGameHUDWidget> HUDWidgetInstance;

	UPROPERTY(EditDefaultsOnly, Category = "UI", meta = (DisplayName = "背包菜单控件类"))
	TSubclassOf<UUserWidget> InventoryMenuClass;

	// 运行时保存的实例
	UPROPERTY()
	UUserWidget* InventoryMenuInstance;

	// 对话 UI 蓝图类。需要在 PlayerController 蓝图里设置为继承 UDialogueWidget 的 WBP。
	UPROPERTY(EditDefaultsOnly, Category = "UI|Dialogue", meta = (DisplayName = "对话控件类"))
	TSubclassOf<UDialogueWidget> DialogueWidgetClass;

	// 当前正在显示的对话 UI 实例。
	UPROPERTY()
	TObjectPtr<UDialogueWidget> DialogueWidgetInstance;

	// 运行时对话子系统引用，用来绑定开始/结束会话事件。
	UPROPERTY()
	TObjectPtr<UDialogueQuestSubsystem> DialogueSubsystem;

	// 要创建的 Journal WBP 类；应在 PlayerController 蓝图中配置为 WBP_QuestJournal。
	UPROPERTY(EditDefaultsOnly, Category="UI|Quest", meta = (DisplayName = "任务日志控件类"))
	TSubclassOf<UQuestJournalWidget> QuestJournalClass;

	// Journal 唯一运行时实例。UPROPERTY 强引用防止 GC；创建后常驻 Viewport 以保留缓存和委托。
	UPROPERTY()
	TObjectPtr<UQuestJournalWidget> QuestJournalWidgetInstance;

	/** 角色属性菜单类；在 PlayerController 蓝图默认值中指定属性菜单 WBP。 */
	UPROPERTY(EditDefaultsOnly, Category = "UI|Character Attributes", meta = (DisplayName = "角色属性菜单控件类"))
	TSubclassOf<UCharacterAttributesMenuWidget> CharacterAttributesMenuClass;

	/** 角色属性菜单运行时实例；关闭时保留实例并从 Viewport 移除。 */
	UPROPERTY()
	TObjectPtr<UCharacterAttributesMenuWidget> CharacterAttributesMenuInstance;

	/** 是否在开发版本进入游戏时自动显示战斗调试面板。 */
	UPROPERTY(EditDefaultsOnly, Category = "UI|Debug", meta = (DisplayName = "自动显示战斗调试 HUD"))
	bool bShowCombatDebugHUD = true;

	/** 当前本地玩家的原生调试面板；不需要配置蓝图资源。 */
	UPROPERTY(Transient)
	TObjectPtr<UCombatPlayerDebugWidget> CombatDebugHUDInstance;

	/** 开关通用实时参数悬浮调优面板的快捷键（默认 F6，仅非 Shipping 构建生效）。 */
	UPROPERTY(EditDefaultsOnly, Category = "UI|Debug", meta = (DisplayName = "参数调优面板快捷键"))
	FKey PropertyTunerToggleKey = EKeys::F6;

	/** 本地玩家的通用反射参数调优悬浮面板实例。 */
	UPROPERTY(Transient)
	TObjectPtr<URuntimePropertyTunerWidget> PropertyTunerInstance;

	/** 锁定期间第三人称视角追上目标的速度；数值越大越快。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera|Combat Lock", meta = (ClampMin = "0.1", DisplayName = "锁定镜头跟随速度"))
	float CombatLockRotationSpeed = 8.f;

	/** 仅在锁定时调整镜头俯仰（度）：负值向下看，正值向上看，不移动敌人的锁定点。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera|Combat Lock", meta = (ClampMin = "-20.0", ClampMax = "20.0", Units = "deg", DisplayName = "锁定镜头俯仰偏移"))
	float CombatLockPitchOffsetDegrees = 0.f;

	/** 锁定期间允许的最低俯角（度，负值向下看）；防止靠近敌人时镜头异常上抬到头顶。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera|Combat Lock", meta = (ClampMin = "-60.0", ClampMax = "0.0", Units = "deg", DisplayName = "锁定最低俯角上限"))
	float CombatLockMinPitchDegrees = -22.f;

	/** 锁定期间允许的最高仰角（度，正值向上看）；防止贴近高大 Boss 仰视把弹簧臂压进地面。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera|Combat Lock", meta = (ClampMin = "0.0", ClampMax = "60.0", Units = "deg", DisplayName = "锁定最高仰角上限"))
	float CombatLockMaxPitchDegrees = 15.f;

	/** 锁定俯仰角计算时的最小水平基准距离（厘米）；玩家比此更近时不再继续把俯仰掰陡。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera|Combat Lock", meta = (ClampMin = "50.0", UIMin = "100.0", UIMax = "600.0", DisplayName = "锁定俯仰近距抑制基准"))
	float CombatLockPitchHorizontalFloor = 260.f;

	/** 锁定贴身水平死区（厘米）；水平距离小于该值时保持当前偏航，避免极点 180° 猛甩。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera|Combat Lock", meta = (ClampMin = "1.0", UIMin = "10.0", UIMax = "150.0", DisplayName = "锁定贴身偏航死区"))
	float CombatLockYawDeadzoneDistance = 55.f;

	/** Gameplay initialization */
	virtual void BeginPlay() override;
	/** 控制器结束时移除自身的 UI 并解绑玩家事件。 */
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	/** 在原生视角更新中合并锁定跟随与 UE 自带的视角限制。 */
	virtual void UpdateRotation(float DeltaTime) override;

	/** Input mapping context setup */
	virtual void SetupInputComponent() override;

	// 辅助函数：专门用来开关背包（bRefreshInputMode=false 用于切页时避免先闪回 GameOnly）。
	void SetInventoryVisibility(bool bVisible, bool bRefreshInputMode = true);

	UFUNCTION()
	void HandleDialogueConversationStarted(const FConversationSession& Session);

	UFUNCTION()
	void HandleDialogueConversationEnded(EInterruptReason Reason);

	void ShowDialogueUI();
	void HideDialogueUI();

	// 只负责 Journal 的 Visible/Collapsed 与输入模式，不查询或修改任务状态。
	void SetQuestJournalVisibility(bool bVisible, bool bRefreshInputMode = true);

	/** 响应任务日志关闭按钮或 Esc 请求并恢复游戏输入模式。 */
	UFUNCTION()
	void HandleQuestJournalCloseRequested();

	/** 关闭角色属性菜单；bRefreshInputMode=false 用于切页时合并输入模式刷新。 */
	void CloseCharacterAttributesMenu(bool bRefreshInputMode = true);

	/** 响应属性菜单关闭请求并恢复游戏输入模式。 */
	UFUNCTION()
	void HandleCharacterAttributesMenuCloseRequested();

	/** 关闭除 ExceptWidget 以外的所有全屏游戏菜单且暂不刷新输入模式，由目标界面打开后统一刷新一次。 */
	void CloseOtherGameplayMenus(const UUserWidget* ExceptWidget);
private:
	/** 只创建一个本地锁定标记，解锁时折叠，换目标时复用。 */
	UPROPERTY(Transient)
	TObjectPtr<UCombatLockMarkerWidget> CombatLockMarker;

	/** 切换 Pawn 时统一协调控制器侧仲裁器委托绑定与相机锁定绑定。 */
	UFUNCTION()
	void HandleCombatLockPawnChanged(APawn* PreviousPawn, APawn* NewPawn);

	/** 相机锁定边界：只负责绑定/解绑新旧 Pawn 的 CombatTargetingComponent 与锁定标记。 */
	void BindCombatLockForPawn(APawn* PreviousPawn, APawn* NewPawn);

	/** 被动受击或死亡抢占时关闭阻塞菜单与非强制对话，交还操作权。 */
	UFUNCTION()
	void HandlePawnPassivePreempted(EDamageReactionType ReactionType, const FGameplayTag& IncomingAttackTag);

	/** 进入交战警戒态时中断正在进行的日常对话并交还操作权。 */
	UFUNCTION()
	void HandlePawnCombatModeChanged(EExplorationCombatMode NewMode, EExplorationCombatMode OldMode);

	/** 当前主战斗态是否允许开启背包、日志、属性等非强制游戏菜单。 */
	bool CanOpenGameplayMenu() const;

	/** 当前绑定的角色动作仲裁器弱引用（切 Pawn 或 EndPlay 时解绑）。 */
	TWeakObjectPtr<UCombatActionArbiterComponent> BoundCombatArbiter;

	/** 当前绑定的角色交互组件弱引用（切 Pawn 或 EndPlay 时解绑）。 */
	TWeakObjectPtr<UInteractComponent> BoundInteractComponent;

	/** 缓存当前 Pawn 的弹簧臂与锁定组件，避免 UpdateRotation 每帧遍历组件列表。 */
	TWeakObjectPtr<USpringArmComponent> CachedLockSpringArm;
	TWeakObjectPtr<UCombatTargetingComponent> CachedLockTargeting;

	/** 将标记显隐同步到现有组件；不在控制器另存一份目标。 */
	UFUNCTION()
	void HandleCombatLockTargetChanged(AActor* NewTarget);

	/** 移除当前控制器持有的锁定标记。 */
	void RemoveCombatLockMarker();

	/** 有阻止游戏操作的菜单持有输入时为 true，同时记录本控制器持有的移动与视角锁。 */
	bool bModalGameplayInput = false;

	/** 非锁玩家移动对话（bLockPlayer=false）开启鼠标交互时为 true，仅拦截战斗出招、允许移动脱距。 */
	bool bDialogueCursorActive = false;

	/** 根据当前显示的菜单更新输入归属、焦点和鼠标。 */
	void RefreshGameplayInputMode();

public:
	/** 键盘鼠标刷新前取消所有待提交手势，防止把失焦当成正常松键。 */
	virtual void FlushPressedKeys() override;
	/** 当前游戏输入是否由菜单或锁人对话完全拦截。 */
	bool HasModalGameplayInput() const { return bModalGameplayInput; }
	/** 当前对话界面是否正在拦截战斗出招（含可边走边听的非锁移动对话）。 */
	bool IsDialogueBlockingCombat() const;

	/** 确保本地玩家持有唯一主 HUD 实例并重新绑定至指定 Pawn 的 GAS、背包与交互组件。 */
	void EnsureHUDForPawn(APawn* NewPawn);

	/** 获取控制器当前托管的主 HUD 实例。 */
	UFUNCTION(BlueprintPure, Category = "UI")
	UGameHUDWidget* GetHUDWidget() const { return HUDWidgetInstance; }

	/** 纯计算：根据当前视角与锁定指向向量计算带近距抑制与俯仰限位的目标旋转（便于测试复验）。 */
	static FRotator ComputeCombatLockDesiredRotation(
		const FRotator& CurrentRotation,
		const FVector& AimVector,
		float PitchOffsetDegrees,
		float MinPitchDegrees,
		float MaxPitchDegrees,
		float PitchHorizontalFloor,
		float YawDeadzoneDistance);

	/** 在开发版本控制台执行 ToggleCombatDebugHUD 切换只读调试面板。 */
	UFUNCTION(Exec, BlueprintCallable, Category = "UI|Debug")
	void ToggleCombatDebugHUD();

	/** 在开发版本通过快捷键（默认 F6）或控制台 TogglePropertyTuner 开关通用实时参数调优悬浮面板。 */
	UFUNCTION(Exec, BlueprintCallable, Category = "UI|Debug", meta = (DisplayName = "开关参数实时调优面板"))
	void TogglePropertyTuner();

	UFUNCTION()
	void ToggleInventoryUI();

	// J 键最终调用入口：首次创建并初始化 Journal，后续只切换其逻辑可见状态。
	UFUNCTION()
	void ToggleQuestJournalUI();

	/** 供现有 UI 按钮调用，创建或切换角色属性菜单。 */
	UFUNCTION(BlueprintCallable, Category = "UI|Character Attributes")
	void ToggleCharacterAttributesUI();


};
