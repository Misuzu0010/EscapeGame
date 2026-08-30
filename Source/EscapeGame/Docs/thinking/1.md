# 切片 0：修正现有接口定义

- FQuestDisplayData 增加 QuestID，未来任务列表点击某项时需要靠它定位详情。
- 把 OnQuestRuntimeChanged 改为只带一个 FGameplayTag QuestID 参数。
- 在 UDialogueQuestSubsystem 增加 Transient 的 TrackedQuestID。
- 本切片不写查询实现、不广播。

# 切片 1：完成 StartQuest 的任务定义缓存

- 只改 StartQuest case。
- Effect.QuestDefinition 未配置时，保留原有接任务规则。
- 已配置时，在 FindOrAdd 前加载软引用。
- 加载失败或定义 QuestID 与 Effect 的 QuestID 不一致时直接返回，不创建任务运行时状态。
- 校验成功后写入 LoadedQuestDefinitions。

# 切片 2：写入当前追踪任务

- 仍只改 StartQuest case。
- 仅当任务真实从 NotStarted 切换为 Active 时，写入 TrackedQuestID。
- 已经是 Active、ReadyToTurnIn 或终态的任务，不覆盖当前追踪任务。
- 本切片先不广播事件。

# 切片 3：实现单任务显示快照的内部组装函数

- 在 Subsystem 内新增私有辅助函数，输入 QuestID、输出 FQuestDisplayData、返回成功或失败。
- 从 QuestRuntimeMap 找运行时状态。
- 从 LoadedQuestDefinitions 找对应定义。
- 找不到任意一方时返回失败。
- 标题、描述、目标描述、目标数量来自 UQuestDefinition。
- 当前数量、目标完成标记、任务状态来自运行时状态。
- 定义里存在但运行时尚未创建的目标，组装为 0 / RequiredCount、未完成。
- 该函数不广播、不写 Map。

# 切片 4：实现“查询当前追踪任务”

- 实现已有的 GetTrackedQuestDisplayData。
- TrackedQuestID 无效时返回失败。
- 有效时直接调用切片 3 的内部组装函数。
- 不在该函数里自动选择或修改追踪任务。

# 切片 5：实现“查询任务列表”

- 实现已有的 GetQuestDisplayDataList。
- 遍历 QuestRuntimeMap 的每一项。
- 对每个 QuestID 调用切片 3 的组装函数；成功才加入临时数组。
- 当前不增加排序规则，也不创建 DefinitionList 成员。
- 要接受 TMap 遍历顺序不稳定；详细面板真正制作时再单独设计排序。

# 切片 6：在 StartQuest 广播刷新事件

- 只在任务确实从 NotStarted 变为 Active 后广播一次 OnQuestRuntimeChanged(QuestID)。
- 定义加载失败、ID 不匹配、任务本来已经不是 NotStarted 时不广播。
- 广播放在写完 TrackedQuestID 后。

# 切片 7：在 AddObjectiveProgress 广播刷新事件

- 保存写入前的当前进度和任务状态。
- 成功推进后，若当前数量变化或任务状态变为 ReadyToTurnIn，广播一次。
- Count <= 0、非 Active、无定义、无目标、RequiredCount <= 0 等返回路径不广播。
- 已到目标数量、再次施加进度却没有任何状态变化时不广播。

# 切片 8：新增目标行 Widget

- 新建 UQuestObjectiveRowWidget。
- 只包含：目标描述文本、当前 / 目标 文本、完成状态控件。
- 提供一个接收 FQuestObjectiveDisplayData 的设置函数。
- 不引用 Subsystem，不绑定委托，不创建其他行。

# 切片 9：新增任务栏 Widget 的首次显示

- 新建 UQuestTrackerWidget。
- 包含：标题、描述、任务状态、目标行容器、目标行 Widget Class。
- 初始化时接收 UDialogueQuestSubsystem。
- 调用切片 4 的查询接口。
- 查询失败时隐藏自身；查询成功时显示标题、描述、状态，并按目标数组创建行。
- 先只做首次显示，不绑定刷新委托。

# 切片 10：任务栏绑定刷新事件

- UQuestTrackerWidget 绑定 OnQuestRuntimeChanged。
- 收到事件后重新执行切片 9 的刷新流程，不直接使用事件中的数据。
- 重复初始化前先解绑旧 Subsystem。
- NativeDestruct 中解绑委托。
- 全程不使用 Tick。

# 切片 11：接入现有 HUD

- UGameHUDWidget 增加 UQuestTrackerWidget 子控件引用。
- 在现有 InitializeWidget 中通过 GameInstance 获取 UDialogueQuestSubsystem。
- 调用任务栏的初始化函数。
- AEscapeGameCharacter 不需要直接访问 Quest Map；它继续只创建并初始化 HUD。

# 切片 12：Editor 任务栏资产

- 创建目标行 WBP。
- 创建任务栏 WBP。
- 将任务栏嵌入现有 HUD WBP。
- 配置 BindWidget 名称和目标行 Class。
- 在测试 StartQuest Effect 上配置 QuestDefinition 软引用。
- 最后才进入 PIE 人工验证。
