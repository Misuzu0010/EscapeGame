# EscapeGame 项目架构记忆

更新日期：2026-11-27。

本页用于恢复当前源码的职责划分。此次已同步核对 4 层战斗 FSM 组件、GAS、攻击运行时、角色输入与通过 `ue-mcp` 更新的 Enhanced Input / 蓝图资产；源码与无头自动化测试已在本轮验证，但游戏内 PIE 运行表现仍待实操确认。

旧结构、方案变更和阶段性判断统一参见[项目技术迭代过程](../History/project_technical_evolution.md)。当前会话与适用的 `AGENTS.md` 决定协作方式；本页不重复保存操作授权规则。

## 1. 项目与模块

EscapeGame 是 UE 5.7 第三人称探索与战斗原型，包含近战、敌人 AI、背包、交互、对话任务和编辑器装配工具。

| 边界 | 当前入口与职责 |
| --- | --- |
| 运行时模块 | [EscapeGame.Build.cs](../../Source/EscapeGame/EscapeGame.Build.cs)：角色、战斗、任务、背包、运行时 UI |
| 编辑器模块 | [EscapeGameEditor.Build.cs](../../Source/EscapeGameEditor/EscapeGameEditor.Build.cs)：Quest/Inventory Builder、属性默认值详情定制 |
| 资源导入器插件 | [ResourceImporter.uplugin](../../Plugins/ResourceImporter/ResourceImporter.uplugin)：`ResourceImporterEditor` 与插件自己的工具内容 |
| 项目与插件配置 | [EscapeGame.uproject](../../EscapeGame.uproject)：模块、引擎版本与插件开关 |

运行时模块已依赖 `GameplayAbilities`、`GameplayTasks` 和 `GameplayTags`。部分历史 EditorTools 仍通过 `Target.bBuildEditor` 条件依赖编辑器模块，因此“所有工具都已从 Runtime 移除”并不成立。

## 2. 核心对象与状态归属

| 对象 | 持有或协调的内容 |
| --- | --- |
| `AEscapeGameCharacter` | 玩家输入、第三人称相机（第一人称已退役）、按探索/交战态自动收拔刀的装备挂载与组件聚合；将独立分键/架势/下蹲/交互请求送入 Arbiter 并支持 `ResetForRespawn` |
| `AEscapeGamePlayerController` | 输入上下文、菜单开启门禁（战斗动作/硬控禁开）、被动受击/入战自动中断对话与 UI，协调背包和任务日志 |
| `AAICharacter_1` | 敌人的 ASC、AttributeSet、攻击运行时、4 层 FSM 组件、被动状态机及死亡清理 |
| `AEscapeMeleeEnemyCharacter` | 普通持械敌人的武器/剑鞘装配和攻击中断清理 |
| `UActionRequestComponent` | Layer 1 输入边沿、防连发屏蔽、双门控预输入缓冲（`AllowLatch`/`AllowEmit`）、`Interact` 抑制与 AI 请求汇聚 |
| `UCombatWindowComponent` | Layer 2A 脉冲窗口托管，按 `MontageInstanceId` + 纪元防残留回收并对称同步近战检测 |
| `UCombatActionArbiterComponent` | Layer 2B 唯一 `EMasterCombatState`（含 `Crouching`/`Interacting`）/ `State.Master.*` 与 `EExplorationCombatMode`（`OutOfCombat`/`InCombat`）仲裁中枢，含 `ResetForRespawn` |
| `UEscapeAbilitySystemComponent` | 能力激活、处决/转阶段锁与 GAS 数值提交接口 |
| `UEscapeAttributeSet` | 玩家与敌人的生命、耐力、架势和基础战斗属性 |
| `UEscapeAttackRuntimeComponent` | 单次攻击身份、活动实例、检测器与目标去重 |
| `UStateMachineComponent` | 被动反应（含与三段动画同步的 `AirLargeHitChain`）执行层、`Arbiter` 镜像同步与复活清理；不是主动仲裁源或数值源 |
| `USprintComponent` | 冲刺请求、速度、消耗/恢复时机与架势移速缩放；脱战 `OutOfCombat` 跑图免耗耐力，交战态按 `Arbiter` 准入扣耐 |
| `UInventoryComponent` | 槽位、数量、物品使用和消耗品预留 |
| `UDialogueQuestSubsystem` | 对话会话（受 Arbiter 交战/硬控门禁约束）、任务进度、全局旗标、配置缓存和全局追踪任务 |

角色入口：[玩家](../../Source/EscapeGame/Character/EscapeGameCharacter.cpp)、[控制器](../../Source/EscapeGame/Character/EscapeGamePlayerController.cpp)、[敌人基类](../../Source/EscapeGame/AI/AICharacter_1.cpp)、[普通近战敌人](../../Source/EscapeGame/AI/Enemies/EscapeMeleeEnemyCharacter.h)。

## 3. 属性与 HUD

`UAttributeComponent` 已从当前角色属性路径移除。玩家与敌人分别持有自己的 `UEscapeAttributeSet`，不能重新建立 Sprint 或 HUD 的生命/耐力镜像。

```text
角色持有 ASC + AttributeSet
  → Ability / Sprint / ItemAction 经 GAS 修改数值
  → AttributeSet Clamp 并广播生命、耐力和死亡事件
  → HUD 更新显示；角色执行死亡与 AI 清理
```

- [EscapeAttributeSet.h](../../Source/EscapeGame/Combat/GAS/EscapeAttributeSet.h)：属性、访问器和变化事件；基础属性包含攻击、防御、暴击率和暴击伤害。
- [SprintComponent.cpp](../../Source/EscapeGame/Character/Components/SprintComponent.cpp)：只缓存 GAS 对象引用，耐力查询和修改通过属性集/ASC。
- [GameHUDWidget.h](../../Source/EscapeGame/UI/GameHUDWidget.h)：`InitializeGASWidget(AttributeSet, Inventory)`；销毁时解除订阅。
- [角色战斗属性默认值](../Reference/Guides/character_attribute_defaults.md)：角色蓝图中的初始值入口，以及详情面板与模块加载问题。

攻击、防御、暴击等属性字段的存在不代表所有公式已经接入。具体效果以 `GameplayEffect` 与 Execution 实现为准。

## 4. 战斗的当前调用边界

详细事实和待办集中在[当前战斗架构](../Architecture/Combat/combat_runtime_overview.md)。本页只保留职责入口：

```text
输入（R1/R2/L2/L1/Dodge/Interact）/ 行为树请求
  → ActionRequestComponent 采样边沿与双门控预输入缓冲
  → CombatActionArbiterComponent 短路仲裁（Level 1 被动抢占 > Level 2 主动请求）
  → GameplayAbility 校验并通过 AttackRuntime 为动作段创建攻击身份
  → Montage 的 Notify / NotifyState 经 CombatWindowComponent（MontageInstanceId + 心跳隔离）同步窗口与检测
  → AttackRuntime 启动独立 Detector，产生命中候选并校验身份/准入/去重
  → HitResolver 统一提交既有 GAS 后端
  → AttributeSet 更新属性；受击/死亡/处决锁回流 Arbiter 触发被动抢占或延迟死亡
```

- [CombatFSMTypes.h](../../Source/EscapeGame/Combat/FSM/CombatFSMTypes.h)、[ActionRequestComponent.h](../../Source/EscapeGame/Combat/FSM/ActionRequestComponent.h)、[CombatWindowComponent.h](../../Source/EscapeGame/Combat/FSM/CombatWindowComponent.h)、[CombatActionArbiterComponent.h](../../Source/EscapeGame/Combat/FSM/CombatActionArbiterComponent.h)：4 层解耦 FSM 中枢实现。
- [EscapeStanceAbility.h](../../Source/EscapeGame/Combat/GAS/Abilities/EscapeStanceAbility.h)：`L2` 按住架势能力，协作派生强化 `R1`/`R2` 攻击。
- [EscapeLightComboAbility.cpp](../../Source/EscapeGame/Combat/GAS/Abilities/EscapeLightComboAbility.cpp)：轻击段、双门控续段、`BlendOut` 提前放行与攻击生命周期。
- [EscapeAttackRuntimeComponent.h](../../Source/EscapeGame/Combat/Attack/EscapeAttackRuntimeComponent.h)：用 `TMap<FGuid, AttackInstance>` 保存活动攻击，每段用 `TSet` 保留已准入目标。
- [EscapeMeleeWeaponDetector.h](../../Source/EscapeGame/Combat/Attack/EscapeMeleeWeaponDetector.h)：武器轨迹检测；轨迹历史属于运行实例，不属于共享动画通知资产。
- [EscapeAttackHitResolver.h](../../Source/EscapeGame/Combat/Attack/EscapeAttackHitResolver.h)：结算入口不承担几何查询，不保存跨攻击可变状态。
- [ANS_MeleeWeaponDetection.h](../../Source/EscapeGame/Combat/Animation/ANS_MeleeWeaponDetection.h)：检测窗口适配器；通过心跳脉冲与 `CombatWindowComponent` 联动。
- [ANS_ComboWindow.h](../../Source/EscapeGame/Combat/Animation/ANS_ComboWindow.h)：连段输入窗口；转发 `MontageInstanceId` 心跳脉冲并交由 `ActionRequestComponent` 双门控消费。
- 处决与转阶段使用 `State.Lock.PhaseTransition` 与 `State.Lock.DeathDeferred` 协同锁定，避免处决过程卡死 Boss 转阶段或触发异步死亡竞态。

`UEscapeCombatComponent` 已退场为仅保留资产反序列化兼容性的空壳，不再承担运行时状态机与输入逻辑。

角色换装、动作取消和死亡通过 `CombatWindowComponent` 与 `AttackRuntime` 同步作废对应窗口与攻击身份，避免幽灵 Hitbox 或残留无敌。具体动作衔接、成本、伤害和中断规则读取各 Ability 与[4 层 FSM 设计](../Designs/Combat/2026-11-27-elden-ring-fsm-overhaul-design.md)。

敌人 AI 的请求入口在 `AI/Tasks/`；普通小怪与 Boss 的动作选择不能混为同一套规则。Director 管理遭遇阶段，Benchmark 与 Debug 提供观察数据，这些源码入口本身不证明完整 Demo 已通过验收。

## 5. 对话、任务与显示快照

配置与运行时分离：`UDialogueDefinition` 和 `UQuestDefinition` 描述内容；`UDialogueQuestSubsystem` 持有可变状态；Widget 消费显示快照。

| 数据 | 稳定标识与内容 |
| --- | --- |
| `ActiveSession` | 当前对话参与者、DialogueID、CurrentNodeID 与会话状态 |
| `DialogueRuntimeMap` | 以 DialogueID 为键，记录节点与选项访问进度 |
| `QuestRuntimeMap` | 以 QuestID 为键，记录任务状态与目标进度 |
| `GlobalFlagMap` | 以 FlagID 为键，保存跨对象共享旗标 |
| 配置缓存 | `LoadedDialogueDefinitions`、`LoadedQuestDefinitions` |
| 追踪任务 | `TrackedGameplayTag`；与 Journal 的 `SelectedQuestID` 分开 |

[DialogueQuestSubsystem.cpp](../../Source/EscapeGame/Dialogue/DialogueQuestSubsystem.cpp) 已包含以下实际实现：

- `StartConversation` / `EndConversation`、查询节点、筛选选项、`SelectOption` 及效果分发。
- `EvaluateCondition` 支持 `GlobalFlagIs`、`DialogueNodeSeen` 和 `QuestStateIs`，不能推断所有枚举都已支持。
- `ApplyEffect` 支持 `SetGlobalFlag`、`CloseDialogue`、`StartQuest` 与 `AddObjectiveProgress`，不再是单纯日志占位。
- `BuildQuestDisplayData` 合并定义与进度；`GetTrackedQuestDisplayData`、`GetQuestDisplayDataList` 提供只读显示快照。
- `SetTrackedQuest` 校验任务存在、状态与快照，实际切换后广播 `OnTrackedQuestChanged`。

`OnQuestRuntimeChanged` 携带 QuestID；Widget 收到事件后重新查询快照。源码中尚不支持的效果会进入警告分支，不应把枚举和字段当作已实现功能。

`UEscapeDialogueSaveGame` 是已有存档容器；本次所读 Subsystem 没有完整 Save/Load 映射，奖励与完整剧情联动也不能认定已经交付。

## 6. 任务与菜单 UI

```text
Subsystem 状态变化
  → QuestID 事件
  → Widget 查询 FQuestDisplayData
  → 任务行 / 目标行显示数据
```

- [QuestJournalWidget.cpp](../../Source/EscapeGame/UI/QuestJournalWidget.cpp)：缓存任务快照、Dirty 刷新、创建任务行、恢复本地选择及右栏预览；追踪按钮调用 `SetTrackedQuest`。
- [QuestTrackerWidget.h](../../Source/EscapeGame/UI/QuestTrackerWidget.h)：HUD 自动追踪与 Journal 手动预览的显示边界。
- [QuestListRowWidget.h](../../Source/EscapeGame/UI/QuestListRowWidget.h)：任务行显示与选择事件。
- [QuestObjectiveRowWidget.h](../../Source/EscapeGame/UI/QuestObjectiveRowWidget.h)：目标文字与数量显示。

Journal 普通关闭使用 `Collapsed` 并保留缓存；退出生命周期才解绑。不能用 `IsInViewport` 代替逻辑打开状态，也不应在 Tick 中重新构建整个任务列表。

WidgetTree、BindWidget 名称、控件类与贴图配置由 Builder 和蓝图共同决定；只读 C++ 无法证明当前资产装配和实际画面正确。最新装配记录见[任务 UI 重装日志](../DevelopmentLogs/2026-11-12-quest-ui-reassembly.md)。

## 7. 背包、物品与交互

[InventoryComponent.h](../../Source/EscapeGame/Inventory/InventoryComponent.h) 用 `TArray<FItemStack>` 保存槽位，提供堆叠、添加/移除、交换、拆分、丢弃数量与玩家标记。变化通过 `OnInventoryUpdated` 通知 Menu、Hotbar 和 Slot。

- 普通物品使用经 `UItemDefinition::OnUse` 多态分发；物品显示数据来自 `FItemData` 与 DataTable。
- `Consumable` 使用包含 `StartConsumableUse`、`CommitConsumableUse`、`CancelConsumableUse` 的动画事务。
- 预留使用 FGuid 标识动作、ItemID 标识物品，数量锁定不依赖可交换的 SlotIndex；普通移除和丢弃也要扣除预留量。
- 喝药提交帧由动画通知发送，效果与库存事务归 Ability / Inventory；不能从“物品已经配置”推断使用和扣数量已验收。
- [ItemAction_Healing.cpp](../../Source/EscapeGame/Inventory/Items/ItemAction_Healing.cpp) 等 ItemAction 读取当前 GAS 属性；旧组件调用不能作为新功能模板。

交互组件当前名为 [UInteractComponent](../../Source/EscapeGame/Interaction/InteractComponent.h)。拾取和门分别通过接口接入 [PickupData](../../Source/EscapeGame/Interaction/PickupData.cpp) 与 [InteractDoor](../../Source/EscapeGame/Interaction/InteractDoor.cpp)，由对象检查数据、库存和钥匙条件。

## 8. 动画、布料与工具

[CharacterAnimInstance.cpp](../../Source/EscapeGame/Character/Animation/CharacterAnimInstance.cpp) 在 GameThread 更新时提取移动、状态、冲刺、风力和布料信息，再在 `NativeThreadSafeUpdateAnimation` 中读取缓存计算动画输出。线程边界不能被后续扩展打破。

- [ClothLODControllerComponent.h](../../Source/EscapeGame/Character/Components/ClothLODControllerComponent.h)：按距离、可见性和 Mesh LOD 调整布料质量，包含传送重置。
- [WindSimulationComponent.h](../../Source/EscapeGame/Character/Components/WindSimulationComponent.h)：合成基础风、移动风和噪声风，供动画表现读取。
- [WeaponImportToolLibrary.h](../../Source/EscapeGame/EditorTools/WeaponImportToolLibrary.h)：武器资源与定义资产导入工具。
- [QuestJournalWidgetBuilderLibrary.h](../../Source/EscapeGameEditor/Public/QuestJournalWidgetBuilderLibrary.h)、[QuestTrackerWidgetBuilderLibrary.h](../../Source/EscapeGameEditor/Public/QuestTrackerWidgetBuilderLibrary.h)、[InventoryWidgetBuilderLibrary.h](../../Source/EscapeGameEditor/Public/InventoryWidgetBuilderLibrary.h)：编辑器 WidgetTree 装配，运行时任务/库存规则仍归各系统。
- [ResourceImportToolLibrary.h](../../Plugins/ResourceImporter/Source/ResourceImporterEditor/Public/ResourceImportToolLibrary.h)：独立插件中的资源导入后端；安装和重建步骤见[使用指南](../Reference/Guides/resource_importer_euw_setup.md)。
- [UTACurveToolLibrary.h](../../Source/EscapeGame/EditorTools/UTACurveToolLibrary.h)：数学曲线采样与编辑器资产写入。

工具代码、编辑器资产生成与游戏运行效果是不同验证层次；文档维护不触发工具执行或 UE 编译。

## 9. 继续工作前读什么

1. 先按任务定位本页对应的源码入口，再看相关设计和最近日志；不要重新加载整份旧方案。
2. 战斗状态与待办读[当前战斗架构](../Architecture/Combat/combat_runtime_overview.md)；演变原因读[技术迭代过程](../History/project_technical_evolution.md)。
3. 属性默认值问题读[配置指南](../Reference/Guides/character_attribute_defaults.md)和[2026-11-13 诊断](../DevelopmentLogs/2026-11-13.md)。磁盘存在 DLL、模块清单指向 DLL 和进程已经加载 DLL 是三件事。
4. 对话任务以当前 Subsystem 为准；历史架构或设计里的“尚未实现”不能覆盖已存在源码，也不能据源码推断运行通过。
5. 修改性能敏感路径前确认数据归属、每帧查询和委托生命周期；本页列出的容器和缓存是现有结构，不是新增优化已经生效的证明。

## 10. 当前验证边界

截至 2026-11-27（含晚间非战斗 ↔ 战斗闭环与第一人称退役）：已完成 `Build-Cold.ps1` 冷编译（退出码 `0`）、`EscapeGame.GAS+EscapeGame.CombatEncounter+EscapeGame.Combat.FSM+EscapeGame.Dialogue` 共 `42/42` 无头自动化测试，以及经 `ue-mcp` 执行的 9 份核心蓝图/AnimBP 编译/校验（0 错 0 警）与 `IMC_Default`（已移除 `IA_ToggleCameraMode` `V`）、`IA_PowerAttack`、`IA_Stance`、`IA_InteractCharacter`、`BP_Yuno`、`BP_ThirdPersonCharacter`、`BP_GA_PowerAttack_Yuno` 显式保存。PIE 实机战斗手感、武器收拔刀与下蹲动画衔接、Boss 三阶段、处决配对、Benchmark 与存档闭环仍待独立运行验收。

不在架构记忆中维护旧 PID、端口、资产数量、逐批编译状态和固定帧数；这些现场证据留在对应开发日志与统一的迭代过程。
