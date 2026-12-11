// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Engine/EngineTypes.h"
#include "Engine/TimerHandle.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "Dialogue/EscapeDialogueTypes.h"
#include "Inventory/ItemData.h"
#include "Templates/SubclassOf.h"
#include "DialogueQuestSubsystem.generated.h"

class AActor;
class APickupData;
class UDataTable;
class UDialogueDefinition;
class UQuestDefinition;
class UDialogueParticipantComponent;
class UEscapeAbilitySystemComponent;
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
// 世界事件触发广播（供关卡机关、Boss 控制器与任务监听方解耦响应）。
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnDialogueWorldEventTriggered, FGameplayTag, EventID);
// 对话请求启动首领遭遇战广播。
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnDialogueBossEncounterStartRequested, FGameplayTag, EncounterID);

// 对话与任务运行时管理器。
// 负责管理跨世界对话会话、中断策略、节点跳转与效果求值、任务进度、全局旗标及 SaveGame 序列化闭环。
UCLASS()
class ESCAPEGAME_API UDialogueQuestSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	UDialogueQuestSubsystem();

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

	// 世界事件被通知或由对话效果广播时触发。
	UPROPERTY(BlueprintAssignable, Category="Dialogue", meta = (DisplayName = "世界事件广播事件"))
	FOnDialogueWorldEventTriggered OnWorldEventTriggered;

	// 对话效果请求启动指定首领遭遇战时触发。
	UPROPERTY(BlueprintAssignable, Category="Dialogue", meta = (DisplayName = "首领遭遇战启动请求事件"))
	FOnDialogueBossEncounterStartRequested OnBossEncounterStartRequested;

	// 物品发奖溢出背包时落地生成的世界拾取物类（默认 APickupData::StaticClass()）。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Dialogue|Items", meta = (DisplayName = "溢出落地拾取物类"))
	TSubclassOf<APickupData> OverflowPickupClass;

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

	// 推进当前节点下一句；若已至末句且无可用选项，则沿 NextNodeID 跳转下一节点或以 NormalEnd 结束对话。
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

	// 解析当前会话节点与 CurrentLineIndex 对应的应展示台词文本（优先 Lines，自动兼容单句 SpeakerText）。
	UFUNCTION(BlueprintPure, Category="Dialogue")
	FText GetCurrentSpeakerText() const;

	// 获取当前节点正在播放的句下标（从 0 起算）。
	UFUNCTION(BlueprintPure, Category="Dialogue")
	int32 GetCurrentLineIndex() const { return ActiveSession.CurrentLineIndex; }

	// 获取当前节点总句数。
	UFUNCTION(BlueprintPure, Category="Dialogue")
	int32 GetCurrentNodeLineCount() const;

	// 当前节点是否还有未播放完的后续句子（为 true 时应隐藏选项并通过点击/确认键逐句推进）。
	UFUNCTION(BlueprintPure, Category="Dialogue")
	bool HasMoreLinesInCurrentNode() const;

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

	// 推进所有处于 Active 状态且匹配类型、层级目标标签与附加条件的任务目标；支持 SourceID 一次性去重与 InstanceEventId 实例去重。
	UFUNCTION(BlueprintCallable, Category="Quest")
	bool AdvanceObjectivesByWorldEvent(
		EObjectiveType ObjectiveType,
		FGameplayTag TargetID,
		int32 Delta = 1,
		FGameplayTag SourceID = FGameplayTag(),
		FGuid InstanceEventId = FGuid());

	// 通知玩家已与指定 NPC 完成有效对话启动。
	UFUNCTION(BlueprintCallable, Category="Quest")
	bool NotifyNPCTalked(FGameplayTag NPCID, FGameplayTag SourceID = FGameplayTag());

	// 通知玩家收集到指定物品（同时记录单局收集历史以支持先取钥匙开门再接任务的倒序回溯）。
	UFUNCTION(BlueprintCallable, Category="Quest")
	bool NotifyItemCollected(FGameplayTag ItemID, int32 Count = 1, FGameplayTag SourceID = FGameplayTag());

	// 通知指定类型敌人被真实击败（使用 InstanceEventId 保证同怪不重复计数、不同怪正确累加）。
	UFUNCTION(BlueprintCallable, Category="Quest")
	bool NotifyEnemyKilled(FGameplayTag EnemyTypeTag, FGameplayTag SourceID = FGameplayTag(), FGuid InstanceEventId = FGuid());

	// 通知玩家抵达指定区域地点标签。
	UFUNCTION(BlueprintCallable, Category="Quest")
	bool NotifyLocationReached(FGameplayTag LocationTag, FGameplayTag SourceID = FGameplayTag());

	// 通知世界事件发生：记录单局事件历史、广播 OnWorldEventTriggered 并推进 TriggerWorldEvent 目标。
	UFUNCTION(BlueprintCallable, Category="Quest")
	bool NotifyWorldEventTriggered(FGameplayTag EventID, FGameplayTag SourceID = FGameplayTag());

	// 受控写入全局旗标的布尔与数值状态（供宝箱、锁门、Boss 控制器及测试调用）。
	UFUNCTION(BlueprintCallable, Category="Dialogue")
	void SetGlobalFlagBool(FGameplayTag FlagID, bool bValue, int32 NumericValue = 0);

	// 读取全局旗标布尔开关状态（缺失时返回 false）。
	UFUNCTION(BlueprintPure, Category="Dialogue")
	bool GetGlobalFlagBool(FGameplayTag FlagID) const;

	// 读取全局旗标数值状态（缺失时返回 0）。
	UFUNCTION(BlueprintPure, Category="Dialogue")
	int32 GetGlobalFlagNumeric(FGameplayTag FlagID) const;

	// 显式注入物品静态数据表（未设置时按需懒加载 /Game/Data/DT_ItemData.DT_ItemData）。
	UFUNCTION(BlueprintCallable, Category="Dialogue|Items")
	void SetItemDataTable(UDataTable* InItemDataTable);

	// 解析指定物品 ID 对应的完整静态 FItemData 行。
	UFUNCTION(BlueprintPure, Category="Dialogue|Items")
	bool ResolveItemData(FName ItemID, FItemData& OutItemData) const;

	// 向目标角色发放物品；背包满时在玩家前方贴地生成永久 APickupData，并返回未交付余量 OutUndeliveredCount。
	UFUNCTION(BlueprintCallable, Category="Dialogue|Items")
	bool GrantItemWithOverflowFallback(
		AActor* TargetActor,
		FName ItemID,
		int32 Count,
		const FText& FallbackName,
		int32& OutUndeliveredCount);

	// 仅重置当前单局内存态表（对话/任务/旗标/追踪/事件历史），不改存档槽位。
	UFUNCTION(BlueprintCallable, Category="Dialogue")
	void ResetSessionRuntimeState();

#if WITH_DEV_AUTOMATION_TESTS
	// 仅自动化测试用：注入任务生命恢复失败钩子以确定性验证 MaxHealth GE 原子回滚。
	void SetQuestHealthRecoveryOverrideForTest(TFunction<bool(UEscapeAbilitySystemComponent*, float)> InOverride)
	{
		QuestHealthRecoveryOverrideForTest = MoveTemp(InOverride);
	}
#endif

private:
	// 组装指定任务的只读展示快照；缺少运行时状态或静态定义时返回 false。
	bool BuildQuestDisplayData(const FGameplayTag& QuestID, FQuestDisplayData& OutDisplayData) const;

	// 无错误日志噪声地查找当前活跃节点指针，供内部策略解析与节点进入流程复用。
	const FDialogueNode* FindCurrentNode() const;

	// 统一的节点进入管线：先纯解析 Branch 链到真实展示节点，再提交状态与广播。返回是否成功进入展示节点。
	bool EnterDialogueNode(const FGameplayTag& TargetNodeID);

	// 纯解析 Branch 节点链（绝不写 CurrentNodeID/SeenNodeIDs/Transcript），带环路与最大跳数保护。
	bool ResolveDisplayNodeFromBranchChain(const FGameplayTag& StartNodeID, FGameplayTag& OutDisplayNodeID);

	// 将已解析的真实展示节点写入会话、已看集合、对白历史，执行 OnEnterEffects 并在存活时广播节点变化。
	void CommitDisplayNode(const FGameplayTag& DisplayNodeID);

	// 解析当前对话或任务发奖的目标玩家 Actor（优先 ActiveInstigatorActor，失效时回退 PlayerPawn 0）。
	AActor* ResolveDialoguePlayerActor() const;

	// 获取当前可用的物品数据表（优先注入表，否则懒加载默认 DT_ItemData）。
	UDataTable* ResolveItemDataTable() const;

	// 接取任务时根据当前背包与单局内存历史回溯同步已完成目标与任务状态。
	void SyncQuestObjectivesFromWorldState(const FGameplayTag& QuestID, bool bBroadcastIfChanged);

	// 执行任务生命上限奖励后的当前生命同步恢复（支持测试失败注入）。
	bool ApplyQuestRewardHealthRecovery(UEscapeAbilitySystemComponent* TargetASC, float Delta);

	// 事务化执行任务奖励发放：零副作用预检 + 部分物品余量持久化 + 属性恢复失败原子补偿。
	bool ExecuteGrantQuestRewards(const FDialogueEffect& Effect);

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

	// 缓存的物品静态数据表（可由外部/测试显式注入或按需懒加载）。
	UPROPERTY(Transient)
	mutable TObjectPtr<UDataTable> CachedItemDataTable = nullptr;

	// 单局已触发的世界事件集合，供倒序接任务回溯同步。
	TSet<FGameplayTag> SessionTriggeredWorldEvents;

	// 单局已到达的地点标签集合，供倒序接任务回溯同步。
	TSet<FGameplayTag> SessionReachedLocations;

	// 单局已对话的 NPC 标签集合，供倒序接任务回溯同步。
	TSet<FGameplayTag> SessionTalkedNPCs;

	// 单局已收集的物品累计数量表（防止钥匙已消耗解锁 Boss 门后再接任务时背包数为 0 导致无法回溯）。
	TMap<FGameplayTag, int32> SessionCollectedItemCounts;

	// 单局已击败各类型敌人计数表，供倒序接任务回溯同步。
	TMap<FGameplayTag, int32> SessionEnemyKillCounts;

	// 单局已计入 SessionEnemyKillCounts 的敌人实例 GUID 集合，防止同怪重复累计历史击杀。
	TSet<FGuid> SessionCountedKillGuids;

#if WITH_DEV_AUTOMATION_TESTS
	// 自动化测试专用：覆盖任务奖励生命恢复调用返回值。
	TFunction<bool(UEscapeAbilitySystemComponent*, float)> QuestHealthRecoveryOverrideForTest;
#endif
};
