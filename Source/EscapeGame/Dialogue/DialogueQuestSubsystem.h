// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Engine/EngineTypes.h"
#include "Engine/TimerHandle.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "Dialogue/EscapeDialogueTypes.h"
#include "DialogueQuestSubsystem.generated.h"

class AActor;
class UDialogueDefinition;
class UQuestDefinition;
class UDialogueParticipantComponent;
class UEscapeDialogueSaveGame;
class UEscapeAttributeSet;
class UWorld;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnDialogueConversationStarted, const FConversationSession&, Session);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnDialogueConversationEnded, EInterruptReason, Reason);
// 对话进入新节点（含起始节点及选项跳转后）且未被 OnEnterEffects 关闭时广播。
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnDialogueNodeChanged, FGameplayTag, NewNodeID);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnQuestRuntimeChanged, const FGameplayTag, QuestID);
// 全局追踪任务切换事件；参数只携带新的 QuestID，监听者收到后重新查询显示快照。
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnTrackedQuestChanged, FGameplayTag, QuestID);

// 对话与任务运行时管理器。
// 负责管理跨世界对话会话、中断策略、节点跳转与效果求值、任务进度、全局旗标及 SaveGame 序列化闭环。
UCLASS()
class ESCAPEGAME_API UDialogueQuestSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	// 注册跨世界卸载与清理回调，避免关卡切换残留悬空对话会话。
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;

	// 解绑世界委托、清理范围计时器并强制收尾任何未结束对话。
	virtual void Deinitialize() override;

	// 当前正在进行的对话会话。没有打开对话时应保持非激活状态。
	UPROPERTY(Transient, BlueprintReadOnly, Category="Dialogue", meta = (DisplayName = "当前对话会话"))
	FConversationSession ActiveSession;

	// 对话运行时进度缓存（只读暴露给蓝图，避免绕过规则层直接篡改状态）。
	// Key 是 DialogueID，Value 记录已看节点、已选选项、当前节点与分支旗标。
	UPROPERTY(Transient, BlueprintReadOnly, Category="Dialogue", meta = (DisplayName = "对话运行时状态表"))
	TMap<FGameplayTag, FDialogueRuntimeState> DialogueRuntimeMap;

	// 任务运行时进度缓存（只读暴露给蓝图，状态流转统一经由 Subsystem 接口驱动）。
	// Key 是 QuestID，Value 记录任务状态、目标进度和奖励领取情况。
	UPROPERTY(Transient, BlueprintReadOnly, Category="Dialogue", meta = (DisplayName = "任务运行时状态表"))
	TMap<FGameplayTag, FQuestRuntimeState> QuestRuntimeMap;

	// 全局旗标缓存（只读暴露给蓝图，写入应通过 ApplyEffect 等受控入口完成）。
	// 用于记录门、机关、剧情分支、Boss 状态等跨系统共享状态。
	UPROPERTY(Transient, BlueprintReadOnly, Category="Dialogue", meta = (DisplayName = "全局旗标状态表"))
	TMap<FGameplayTag, FGlobalFlagState> GlobalFlagMap;

	// 已加载的对话资产缓存，避免同一段对话反复查找或加载。
	UPROPERTY(Transient)
	TMap<FGameplayTag, TObjectPtr<UDialogueDefinition>> LoadedDialogueDefinitions;

	// 已加载的任务资产缓存，供任务查询、目标推进、条件判断和 UI 快照构建使用。
	UPROPERTY(Transient)
	TMap<FGameplayTag, TObjectPtr<UQuestDefinition>> LoadedQuestDefinitions;

	// 当前正在使用的存档对象缓存。
	UPROPERTY(Transient)
	TObjectPtr<UEscapeDialogueSaveGame> CurrentSaveGame;

	// 存档槽名。例："DialogueQuestSlot"。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Save", meta = (DisplayName = "存档槽名称"))
	FString SaveSlotName = TEXT("DialogueQuestSlot");

	// UE SaveGame 使用的用户索引。单机项目通常保持 0。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Save", meta = (DisplayName = "用户索引"))
	int32 UserIndex = 0;

	// true：关键对话效果执行后允许自动保存。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Save", meta = (DisplayName = "启用自动存档"))
	bool bAutoSaveEnabled = true;

	// true：当前有对话 UI 或对话流程处于打开状态。
	UPROPERTY(Transient, BlueprintReadOnly, Category="Dialogue", meta = (DisplayName = "对话是否打开"))
	bool bConversationOpen = false;

	// 对话成功开始时广播。Controller 用它来创建并显示对话 UI。
	UPROPERTY(BlueprintAssignable, Category="Dialogue", meta = (DisplayName = "对话开始事件"))
	FOnDialogueConversationStarted OnConversationStarted;

	// 对话结束时广播。Controller 用它来关闭 UI 并恢复输入模式。
	UPROPERTY(BlueprintAssignable, Category="Dialogue", meta = (DisplayName = "对话结束事件"))
	FOnDialogueConversationEnded OnConversationEnded;

	// 进入新对话节点且会话保持开启时广播。DialogueWidget 监听它执行界面刷新。
	UPROPERTY(BlueprintAssignable, Category="Dialogue", meta = (DisplayName = "对话节点变化事件"))
	FOnDialogueNodeChanged OnDialogueNodeChanged;

	// 任务运行时进度或状态变化时广播；传入空 Tag 表示全量读档重建。
	UPROPERTY(BlueprintAssignable, Category="Dialogue", meta = (DisplayName = "任务运行时状态变化事件"))
	FOnQuestRuntimeChanged OnQuestRuntimeChanged;

	// 全局追踪任务 ID 改变时广播；HUD Tracker 用它重新查询显示快照，不与任务进度事件混用。
	UPROPERTY(BlueprintAssignable, Category="Quest", meta = (DisplayName = "追踪任务变化事件"))
	FOnTrackedQuestChanged OnTrackedQuestChanged;

	// 等待发放的奖励队列。
	UPROPERTY(Transient)
	TArray<FRewardEffect> PendingRewardQueue;

	// 当前对话参与方组件的弱引用，避免 GameInstanceSubsystem 跨世界强持有场景组件导致 GC 泄漏。
	UPROPERTY(Transient)
	TWeakObjectPtr<UDialogueParticipantComponent> ActiveParticipantComponent;

	// 当前发起对话的 Actor 弱引用（通常为玩家角色），用于距离监控、物品条件查询与死亡/销毁监听。
	UPROPERTY(Transient)
	TWeakObjectPtr<AActor> ActiveInstigatorActor;

	// 全局 HUD 当前追踪的任务 ID。它与 Journal 临时预览的 SelectedQuestID 相互独立。
	UPROPERTY(Transient)
	FGameplayTag TrackedGameplayTag;

	// 尝试开始一段对话。Instigator 为发起者，Participant 为被交互对象上的对话组件。
	UFUNCTION(BlueprintCallable, Category = "Dialogue")
	bool StartConversation(AActor* Instigator, UDialogueParticipantComponent* Participant);

	// 选择当前节点中的一个可用选项，执行效果并完成节点跳转或关闭会话。
	UFUNCTION(BlueprintCallable, Category="Dialogue")
	bool SelectOption(FGameplayTag OptionID);

	// 无条件结束当前对话并记录原因；供正常结束、自动化测试及强销毁路径确定性调用。
	UFUNCTION(BlueprintCallable, Category="Dialogue")
	bool EndConversation(EInterruptReason Reason);

	// 依据当前生效的 FInterruptPolicy 判断是否允许该中断原因，允许时调用 EndConversation。
	UFUNCTION(BlueprintCallable, Category="Dialogue")
	bool RequestInterruptConversation(EInterruptReason Reason);

	// 当会话激活且当前节点无任何可用选项时，以 NormalEnd 关闭对话并返回 true，防止无选项节点卡死。
	UFUNCTION(BlueprintCallable, Category="Dialogue")
	bool AdvanceOrCloseConversation();

	// 校验当前参与方与节点允许跳过后，以 NormalEnd 结束当前对话。
	UFUNCTION(BlueprintCallable, Category="Dialogue")
	bool SkipConversation();

	// 当前是否存在激活中的对话。
	UFUNCTION(BlueprintPure, Category="Dialogue")
	bool IsConversationActive() const;

	// 获取当前正在显示的对话节点副本；无活跃会话或节点缺失时返回空结构体。
	UFUNCTION(BlueprintPure, Category="Dialogue")
	FDialogueNode GetCurrentNode() const;

	// 获取当前节点下满足全部条件的选项列表，并按 SortOrder 升序执行稳定排序。
	UFUNCTION(BlueprintPure, Category="Dialogue")
	TArray<FDialogueOption> GetAvailableOptions() const;

	// 获取当前节点面向 UI 的完整展示选项（保留 bHideWhenUnavailable=false 的未达标选项及其失败提示），按 SortOrder 稳定排序。
	UFUNCTION(BlueprintPure, Category="Dialogue")
	TArray<FDialogueOptionDisplayData> GetDisplayOptions() const;

	// 获取本次会话的有序对话历史记录，供对话界面历史按钮回看。
	UFUNCTION(BlueprintPure, Category="Dialogue")
	const TArray<FDialogueTranscriptEntry>& GetActiveSessionTranscript() const { return ActiveSessionTranscript; }

	// 将 SpeakerID 解析为可读显示名（优先匹配当前参与者 DisplayName，其次语义化玩家/旁白/末段标签）。
	UFUNCTION(BlueprintPure, Category="Dialogue")
	FText ResolveSpeakerDisplayName(const FGameplayTag& SpeakerID) const;

	// 解析当前生效的中断策略（优先当前节点定制策略，其次对话资产默认策略，最后默认 FInterruptPolicy）。
	UFUNCTION(BlueprintPure, Category="Dialogue")
	FInterruptPolicy ResolveEffectiveInterruptPolicy() const;

	// 求值单条对话/任务条件，统一支持全部 EConditionCompareMode 与 bInvert 反转。
	UFUNCTION(BlueprintPure, Category="Dialogue")
	bool EvaluateCondition(const FDialogueCondition& Condition) const;

	// 执行单条对话效果；修改任务、旗标、物品或会话状态，不可标记为 BlueprintPure。
	UFUNCTION(BlueprintCallable, Category="Dialogue")
	void ApplyEffect(const FDialogueEffect& Effect);

	// 查询全局 HUD 当前追踪任务的只读显示快照。
	UFUNCTION(BlueprintPure, Category="Dialogue")
	bool GetTrackedQuestDisplayData(FQuestDisplayData& OutDisplayData) const;

	// 汇总所有已存在运行时状态且已加载定义的任务显示快照列表。
	UFUNCTION(BlueprintPure, Category="Dialogue")
	TArray<FQuestDisplayData> GetQuestDisplayDataList() const;

	// 提供只读访问，避免 UI 为恢复选择而直接读取内部字段。
	UFUNCTION(BlueprintPure, Category="Quest")
	FGameplayTag GetTrackedQuestID() const { return TrackedGameplayTag; }

	// 解析当前对话参与者组件裸指针（底层以弱引用维护，失效后安全返回 nullptr）。
	UFUNCTION(BlueprintPure, Category="Dialogue")
	UDialogueParticipantComponent* GetActiveParticipantComponent() const;

	// 请求切换全局 HUD 追踪任务；只允许已存在、非终态且具备静态定义的任务，成功变化时广播 OnTrackedQuestChanged。
	UFUNCTION(BlueprintCallable, Category="Quest")
	bool SetTrackedQuest(FGameplayTag QuestID);

	// 取消当前全局 HUD 追踪任务并广播 OnTrackedQuestChanged(空标签)；原本未追踪时返回 false。
	UFUNCTION(BlueprintCallable, Category="Quest")
	bool ClearTrackedQuest();

	// 将当前对话进度、任务进度、全局旗标与追踪任务写入指定 SaveGame 对象（纯内存序列化）。
	UFUNCTION(BlueprintCallable, Category="Dialogue|Save")
	void WriteStateToSaveGame(UEscapeDialogueSaveGame* OutSaveGame) const;

	// 从 SaveGame 对象恢复运行时状态；先以 ForcedBySystem 结束进行中对话，重建状态并校验追踪任务后广播刷新事件。
	UFUNCTION(BlueprintCallable, Category="Dialogue|Save")
	bool ReadStateFromSaveGame(const UEscapeDialogueSaveGame* InSaveGame);

	// 将当前对话与任务状态序列化并保存到本地磁盘存档槽位。
	UFUNCTION(BlueprintCallable, Category="Dialogue|Save")
	bool SaveStateToSlot(const FString& InSlotName, int32 InUserIndex = 0) const;

	// 从本地磁盘存档槽位加载 SaveGame 并恢复运行时状态。
	UFUNCTION(BlueprintCallable, Category="Dialogue|Save")
	bool LoadStateFromSlot(const FString& InSlotName, int32 InUserIndex = 0);

private:
	// 组装指定任务的只读展示快照；缺少运行时状态或静态定义时返回 false。
	bool BuildQuestDisplayData(const FGameplayTag& QuestID, FQuestDisplayData& OutDisplayData) const;

	// 无错误日志噪声地查找当前活跃节点指针，供内部策略解析与节点进入流程复用。
	const FDialogueNode* FindCurrentNode() const;

	// 统一的节点进入管线：更新会话与运行时当前节点、记录已看集合、执行 OnEnterEffects 并在会话存活时广播节点变化。
	void EnterDialogueNode(const FGameplayTag& TargetNodeID);

	// 判断指定任务状态是否属于不可再追踪的终态（Completed / RewardClaimed / Failed）。
	static bool IsTerminalQuestState(EQuestState QuestState);

	// 若指定任务转入终态且正好是当前全局追踪任务，则清空 TrackedGameplayTag 并广播 OnTrackedQuestChanged(FGameplayTag())。
	void ClearTrackedQuestIfTerminal(const FGameplayTag& QuestID, EQuestState NewState);

	// 响应世界开始卸载通知，强制收尾关联该世界的活跃对话。
	void HandleWorldBeginTearDown(UWorld* InWorld);

	// 响应世界资源清理通知，强制收尾关联该世界或参与方失效的活跃对话。
	void HandleWorldCleanup(UWorld* InWorld, bool bSessionEnded, bool bCleanupResources);

	// 统一处理世界失效时的活跃对话自动中断检查。
	void HandleConversationWorldInvalidated(UWorld* InWorld);

	// 为发起者与参与方宿主 Actor 绑定 OnEndPlay 及 GAS 属性集 OnDeathRequested 委托。
	void BindConversationLifecycleDelegates(AActor* Instigator, UDialogueParticipantComponent* Participant);

	// 对称解绑所有已注册的对话参与方生命周期与死亡委托。
	void UnbindConversationLifecycleDelegates();

	// 按 Participant->MaxTalkDistance 启动 0.2s 周期三维距离监控定时器。
	void StartConversationRangeTimer(UDialogueParticipantComponent* Participant);

	// 清理对话距离监控定时器并置空句柄。
	void ClearConversationRangeTimer();

	// 周期性校验双方三维距离与 bAllowLeaveRangeInterrupt 策略，超距时触发 LeaveRange 中断。
	void EvaluateConversationRange();

	// 对话参与方退出世界或销毁时的自动收尾回调。
	UFUNCTION()
	void HandleConversationActorEndPlay(AActor* Actor, EEndPlayReason::Type EndPlayReason);

	// 对话参与方被销毁时的兜底自动收尾回调（覆盖尚未执行 BeginPlay 即销毁的场景）。
	UFUNCTION()
	void HandleConversationActorDestroyed(AActor* DestroyedActor);

	// 对话参与方生命归零触发死亡广播时的自动收尾回调。
	UFUNCTION()
	void HandleConversationActorDeath();

	// FWorldDelegates::OnWorldBeginTearDown 绑定句柄，Deinitialize 时对称移除。
	FDelegateHandle WorldBeginTearDownHandle;

	// FWorldDelegates::OnWorldCleanup 绑定句柄，Deinitialize 时对称移除。
	FDelegateHandle WorldCleanupHandle;

	// 活跃对话离开范围周期检测定时器句柄（周期 0.2s）。
	FTimerHandle ConversationRangeTimerHandle;

	// 当前活跃对话所属世界的弱引用，用于跨世界卸载匹配与定时器清理。
	TWeakObjectPtr<UWorld> ActiveConversationWorld;

	// 本次会话是否由 StartConversation 绑定过场景参与方，防止纯内存单元测试误触无关世界清理。
	bool bHasBoundConversationParticipants = false;

	// 本次对话已绑定 OnEndPlay 的场景 Actor 列表，供结束时对称解绑。
	TArray<TWeakObjectPtr<AActor>> BoundLifecycleActors;

	// 本次对话已绑定 OnDeathRequested 的 GAS 属性集列表，供结束时对称解绑。
	TArray<TWeakObjectPtr<UEscapeAttributeSet>> BoundLifecycleAttributeSets;

	// 当前会话的有序对白历史记录（仅存于当前会话生命周期，不写入存档）。
	UPROPERTY(Transient)
	TArray<FDialogueTranscriptEntry> ActiveSessionTranscript;
};
