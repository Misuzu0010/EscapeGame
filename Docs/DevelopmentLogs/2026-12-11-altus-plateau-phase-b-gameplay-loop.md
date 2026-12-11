# 2026-12-11：亚坛高原阶段 B 完整玩法闭环、Boss 倒地/处决根治与多句对话系统重构

> **记录起始日期**：2026-12-11 · **日志回填日期**：2026-12-11  
> **基准分支**：`refactor/wave2-full-integration`（基于 `3475980`；工作区既有 `Content/Maps/L_TerrainPractice.umap` 与 3 份未提交 Altus 材质及 `BattleScene.umap`、`Content/AI/Normal/Katana/**` 全程保持隔离未触碰）  
> **导航**：[返回开发日志索引](README.md) · [2026-12-10 亚坛高原地图与 PCG 闭环](2026-12-10-altus-plateau-level-and-pcg-biome.md) · [2026-12-10 葛孚亚材质与绕序修复](2026-12-10-boss-godefroy-materials-textures-and-winding-fix.md) · [完整文档索引](../INDEX.md)

本专题记录 `/Game/Maps/L_AltusPlateau` **阶段 B（任务 / 对话 / 自由探索 / 宝箱掉落 / 装备 / 防软锁 Boss 门 / 死亡复活 / Boss 战完整单局闭环）** 的全部 C++ 系统、数据资产、关卡装配落地，以及用户在两轮 PIE 实机验收中暴露出的 **Boss 架势归零死循环抽风、对话排版/头像/逐句播放、安全区误拦交谈、无法处决（4 层断链）** 等问题的逐帧溯源、架构修正与最终回归验证。

**验证范围与边界声明**：
- **源码与冷编译**：[Build-Cold.ps1](../../Tools/build/Build-Cold.ps1)（`EscapeGameEditor Win64 Development`）最终冷编译通过（`0` 错误、`0` 警告）。
- **无头自动化测试**：`UnrealEditor-Cmd.exe -ExecCmds="Automation RunTests EscapeGame.;Quit" -NullRHI` 最终全量通过 **`109 / 109`（0 失败）**，其中新增 [AltusGameplayLoopTest.cpp](../../Source/EscapeGame/Tests/AltusGameplayLoopTest.cpp) 共 **14 项**亚坛闭环与回归测试。
- **编辑器资产与关卡审计**：`EditorValidatorSubsystem` 校验核心资产（对话、任务、UI、`BP_NPC`、`BP_Yuno`、`BP_GA_Execution_Yuno`、`DA_Reaction_Boss_Godefroy`、`DA_Reaction_Enemy_Katana`、`AM_Godefroy_KnockDown`、`AM_Godefroy_KnockDownDeath`、`AM_AltusKatana_ExecutionVictim`、`DT_ItemData`）全员 `DataValidationResult.VALID`；关卡审计 22 个 `AltusGameplay` Actor 全部贴合地表（偏差 `≤ 0.2 cm`）且全部 NPC / 刷怪点 / 宝箱 / 拱门通过 NavMesh 投影校验；玩家 / Boss / 太刀小怪三套处决骨架 100% 匹配。
- **运行验收**：用户经多轮 PIE 实机验证了艾尔文/马洛逐句对话、安全营地交谈、宝箱/掉落拾取、钥匙永久开拱门、葛孚亚 Boss 战（架势倒地、三阶段、F 键处决）完整闭环。
- **延后边界（留待阶段 C）**：SaveGame 磁盘持久化串联、商人马洛商店买卖 UI、背包组件 V2 重构、Excel/Graph 通用剧情编辑器工具链以及独立打包目标运行验证。

---

## 一、阶段 B 玩法闭环 C++ 架构与资产落地

### 1. 新增 C++ 模块（21 个新文件）
| 模块 | 核心文件 | 核心职责 |
| --- | --- | --- |
| **安全区与自由刷怪** | [SafeZoneVolume.h](../../Source/EscapeGame/AI/Spawning/SafeZoneVolume.h) / `.cpp`<br>[EscapeWorldZoneSubsystem.h](../../Source/EscapeGame/AI/Spawning/EscapeWorldZoneSubsystem.h) / `.cpp`<br>[FreeRoamEnemySpawner.h](../../Source/EscapeGame/AI/Spawning/FreeRoamEnemySpawner.h) / `.cpp`<br>[AltusEnemyAIController.h](../../Source/EscapeGame/AI/Spawning/AltusEnemyAIController.h) / `.cpp` | 安全营地/禁入区登记与多优先级复活检查点（Z0 默认 0 级、Z5 门前近点自动激活）；自由区 5 处刷怪点（延迟加载、脱离软拴绳回巢、安全区禁入）；隔离式 `AltusEnemyAIController` 替代旧感知控制器 |
| **宝箱与敌人掉落** | [InteractChest.h](../../Source/EscapeGame/Interaction/InteractChest.h) / `.cpp`<br>[LootTableAsset.h](../../Source/EscapeGame/Combat/Loot/LootTableAsset.h) / `.cpp`<br>[EnemyLootDropComponent.h](../../Source/EscapeGame/Combat/Loot/EnemyLootDropComponent.h) / `.cpp` | 宝箱一次性开启旗标去重、背包满时溢出生成地面拾取物；敌人击杀按权重表掉落并支持精英属性倍率单次 GAS 缩放 |
| **防软锁 Boss 门与遭遇控制** | [BossArenaGate.h](../../Source/EscapeGame/Interaction/BossArenaGate.h) / `.cpp`<br>[BossArenaController.h](../../Source/EscapeGame/Combat/Encounter/BossArenaController.h) / `.cpp`<br>[QuestLocationTrigger.h](../../Source/EscapeGame/Interaction/QuestLocationTrigger.h) / `.cpp` | 消耗 `Item.Key.AltusRelic` 永久解锁拱门并写入 `Flag.Altus.BossGateUnlocked`（战败重战绝不索要第二把钥匙）；开战升雾墙/战败重置降雾墙；`BossArenaController` 延迟生成葛孚亚并接管唯一三阶段控制权 |
| **全闭环自动化测试** | [AltusGameplayLoopTest.cpp](../../Source/EscapeGame/Tests/AltusGameplayLoopTest.cpp) | 14 项端到端与回归测试：安全区/刷怪/宝箱/掉落/属性单次缩放/发奖溢出与属性原子回滚/SourceID 与 InstanceGuid 去重/倒序探索回溯/防软锁拱门与三阶段击杀/Boss 倒地与三阶段安全/节点内多句对话与零资产污染/处决目标解析与大体型 Boss 几何 |

### 2. 既有系统关键增强
- **死亡营地事务复活**（[EscapeGameGameMode.cpp](../../Source/EscapeGame/Core/EscapeGameGameMode.cpp)）：支持按最高已激活检查点（Z5 近点优先于 Z0 营地）原地复位角色、恢复 GAS 属性并同步重置 Boss 遭遇与雾墙。
- **任务系统闭环补强**（[DialogueQuestSubsystem.cpp](../../Source/EscapeGame/Dialogue/DialogueQuestSubsystem.cpp)）：新增纯 Branch 链解析（防环路/无匹配脏状态）、`StartQuest` 倒序探索回溯同步（先清怪/拿钥/开门/杀 Boss 后接任务直接进入 `ReadyToTurnIn`）、发奖溢出落地部分计数持久化与 `MaxHealth` GE 失败原子回滚、安全区内无外部遭遇威胁时清除残留挥刀 `InCombat` 以便正常对话。
- **编辑器资产装配（`Content/AltusBossArena/Gameplay/` 共 19 项 + `L_AltusPlateau.umap` + `DT_ItemData`）**：
  - 物品与装备：`DT_ItemData` 扩充至 15 行，装配 9 个物品/装备 DataAsset（含星月桂冠、月影胸甲、月纹戒、黄金树指环、新月护符、白刃太刀·刺身、遗迹钥匙与通关传说腰带 `Item.Equip.RelicBelt.GodefroyCrest`）。
  - 任务与双 NPC 对话：`DA_Quest_Altus_ClearArena`（4 目标 + 传说腰带 + 永久最大生命 +20 奖励）、向导艾尔文 `DA_Dialogue_Altus_Guide`（6 态分支）、流浪商人马洛 `DA_Dialogue_Altus_Merchant`（2 态分支 + 商店预留 + 4 句藏宝线索）。
  - 关卡实例：`L_AltusPlateau.umap` 幂等装配 22 个 `AltusGameplay` Actor（Z0 安全区/双 NPC/起步药水、POI-1~POI-4 宝箱与 5 处刷怪点、4 处路径拾取物、Z5 近点复活区/锁门拱门/Z6 禁刷区与 `BossArenaController_AltusGodefroy`）。

---

## 二、PIE 实测问题、根因溯源与彻底纠正

### 1. Boss 架势归零无限抽风与三阶段冲突（Rewind Debugger `.utrace` 逐帧解码）
- **现象**：葛孚亚在 PIE 中架势归零触发倒地后反复抽搐无法起身，伴随三阶段转场冲突与倒地致死尾帧弹回站姿。
- **根因**：
  1. 解码 UE Protocol 7 `.utrace` 并全仓审计 109 个 `UAnimMontage`，确认 `/Game/AI/BOSS/Godefroy/Montages/AM_Godefroy_KnockDown` 是全工程唯一 `CompositeSections` **逆序存储**的蒙太奇（`[0]=End@3.467s, [1]=Loop@1.400s, [2]=Start@0.000s`）。UE `GetSectionIndexFromPosition` 严格假设升序区间，导致 `Start` 误覆 `[0.000, 5.833]`，`Montage_GetCurrentSection()` 永远返回 `"Start"`，`UEscapeKnockDownAbility` 在 `1.4s -> 5.833s` 无限死循环。
  2. `AM_Godefroy_KnockDownDeath` 误开 `bEnableAutoBlendOut=true`，致死尾帧弹回站姿。
  3. `DispatchDamageReaction()` 在 GAS 事件未成功激活被动能力时未回滚 `Arbiter` 状态；`CombatEncounterDirector::EnterBossPhase3()` 未避让 Boss 倒地/硬控态，且死亡收尾存在 `State.Lock.PhaseTransition` 重复移除警告。
- **纠正**：
  - [KnockDownMontageBuilderLibrary.cpp](../../Source/EscapeGameEditor/Private/KnockDownMontageBuilderLibrary.cpp) 新增 `SortMontageSectionsAndSave` 与 `SetMontageAutoBlendOutAndSave`，重排 `AM_Godefroy_KnockDown` 为升序并关闭 `AM_Godefroy_KnockDownDeath` 自动 BlendOut。
  - [CombatReactionProfileDataAsset.cpp](../../Source/EscapeGame/Combat/CombatReactionProfileDataAsset.cpp) 强化 `HasValidUnifiedKnockDownMontage()` 强制校验 `StartIdx < LoopIdx < EndIdx && StartTime < LoopTime < EndTime`。
  - [EscapeKnockDownAbility.cpp](../../Source/EscapeGame/Combat/GAS/Abilities/EscapeKnockDownAbility.cpp)、[EscapeAbilitySystemComponent.cpp](../../Source/EscapeGame/Combat/GAS/EscapeAbilitySystemComponent.cpp)、[BossTacticalBrainComponent.cpp](../../Source/EscapeGame/AI/Boss/BossTacticalBrainComponent.cpp) 与 [CombatEncounterDirector.cpp](../../Source/EscapeGame/Combat/Encounter/CombatEncounterDirector.cpp) 补齐倒地超期兜底、受击事件原子回滚、三阶段避让倒地及 `State.Lock.PhaseTransition` 对称加解锁。

### 2. 对话头像错乱、文本溢出错位与多句线性播放重构
- **现象**：NPC 头像框内渲染出尤诺裙子 UV 贴图 `T_Alpha_D` 且顶出八角切角框；马洛 5 行提示一次性全铺出并捅穿对白框底金线；安全营地挥刀后被 `StartConversation 被战斗仲裁拦截` 卡住。
- **根因**：
  1. `/Game/NPC/BP_NPC` CDO 误绑了不透明方形贴图 `T_Alpha_D`；旧 `WBP_Dialogue` 未收折无头像外框且正文直接裸挂 `CanvasPanel` 无裁切。
  2. 旧 `FDialogueNode` 仅支持单条 `SpeakerText`，且 `AdvanceOrCloseConversation()` 遇无选项节点直接关闭会话，被迫用 `\n` 硬塞多行文本。
- **纠正**：
  - 清理 `BP_NPC` CDO 与关卡 NPC 实例的 `Portrait = None`；重建 `WBP_Dialogue`（[DialogueWidget.cpp](../../Source/EscapeGame/UI/DialogueWidget.cpp)、[DialogueWidgetBuilderLibrary.cpp](../../Source/EscapeGameEditor/Private/DialogueWidgetBuilderLibrary.cpp)）：无有效立绘时自动收折 `Overlay_Portrait` 并对称左扩铭牌/正文，正文包入 `ClipToBounds` 的 `ScrollBox_SpeakerContext`，底层铺设全屏透明左键承接层防止点对白时误挥刀；退出非锁定对话光标时刷新按键状态（[EscapeGamePlayerController.cpp](../../Source/EscapeGame/Character/EscapeGamePlayerController.cpp)）。
  - **架构定案（零垃圾子节点 Tag + 静态资产不可变）**：在 [EscapeDialogueTypes.h](../../Source/EscapeGame/Dialogue/EscapeDialogueTypes.h) 为 `FDialogueNode` 新增 `TArray<FText> Lines` 与纯只读解析方法 `GetLineCount()` / `GetLineText(Index)` / `HasNextLine(Index)`（保留 `SpeakerText` 兼容兜底与 `NextNodeID` 节点间跳转），将唯一可变游标 `CurrentLineIndex` 放进瞬态会话 [FConversationSession](../../Source/EscapeGame/Dialogue/EscapeDialogueRuntimeTypes.h) 由 `DialogueQuestSubsystem` 托管——逐句追加历史记录、末句才弹出选项、切节点/打断重开自动归零。

### 3. 处决系统 4 层断链全量打通（并收口为 `F` 键独占）
- **现象**：PIE 中打空 Boss 或小怪架势后无法触发处决。
- **根因**：
  1. `BP_Yuno::ExecutionAbilityClass` 仍指向裸 C++ `UEscapeExecutionAbility`，缺少 `BP_GA_Execution_Yuno` 蓝图子类，导致 `ExecutionMontage` 与 `TargetExecutionMontage` 均为 `None`。
  2. 原 `TargetExecutionMontage` 写死单一槽位在玩家 Ability 上，无法同时兼容葛孚亚（`SKEL_Godefroy`）与太刀小怪（`SKEL_Enemy_UE4`）；`AM_Godefroy_ExecutionVictim` 处于孤立未挂载状态。
  3. `FindCurrentExecutableTarget()` 仅查中键锁定目标，未锁定时静默失败。
  4. 大体型 Boss（`R=72, H=155`）在旧 3D `180 cm` 中心距门槛下余量过紧，且侧/背面触发时 `SetActorLocation(..., bSweep=true)` 会直线扫掠撞上 Boss 自身胶囊体导致取消处决。
- **纠正**：
  - [CombatReactionProfileDataAsset.h](../../Source/EscapeGame/Combat/CombatReactionProfileDataAsset.h) 新增 `ExecutionVictimMontage` 与 `ExecutionAlignmentDistanceOverride`，实现按目标骨架独立配置受处决动画与间距。
  - [EscapeExecutionAbility.cpp](../../Source/EscapeGame/Combat/GAS/Abilities/EscapeExecutionAbility.cpp) 改为 **2D 表面净距 + 竖直容差 + 2D 水平前方夹角**；`ComputeAlignmentTransform()` 自动结合双方胶囊半径、贴墙回退玩家接近方向并完成静态墙体重叠与视线预检后无扫掠瞬移对位；补齐骨架兼容预检、拒收日志与 `Enemy_Boss_AltusGodefroy` Boss 伤害比例判定。
  - [CombatActionArbiterComponent.cpp](../../Source/EscapeGame/Combat/FSM/CombatActionArbiterComponent.cpp) 升级 `FindCurrentExecutableTarget()` 支持未锁定时球体重叠自动检索前方最近有效可处决目标；同时按玩家实操手感确认，移除左键（R1）自动转处决逻辑，**处决严格仅由独立 `F` 键触发**。
  - 编辑器侧新建并装配 `BP_GA_Execution_Yuno` → `BP_Yuno`，为 `DA_Reaction_Boss_Godefroy` 装配 `AM_Godefroy_ExecutionVictim`（间距 `140 cm`），在 `/Game/AltusBossArena/Gameplay/AI/` 下新建 `AM_AltusKatana_ExecutionVictim` 并装配至 `DA_Reaction_Enemy_Katana`。

---

## 三、验证结果与下一步

| 验证层次 | 检查范围 | 实测结果 |
| --- | --- | --- |
| **冷编译** | `Tools/build/Build-Cold.ps1` (`EscapeGameEditor Win64 Development`) | ✅ `0` 错误 / `0` 警告（增量 `9.42s`） |
| **无头自动化测试** | `Automation RunTests EscapeGame.` (`-NullRHI`) | ✅ **`109 / 109` PASSED（`0` FAILED）**（含 `AltusLoop` 14 项与旧 FSM/GAS/UI/Dialogue 全套回归） |
| **编辑器资产与关卡审计** | `EditorValidatorSubsystem` + 关卡贴地/NavMesh/骨架审计 | ✅ 12 项核心资产全员 `VALID`；22 个玩法 Actor 全部贴地 & NavMesh 可达；三套处决骨架 100% 匹配 |
| **用户 PIE 实机验收** | `L_AltusPlateau` 完整单局跑测 | ✅ 对话逐句/排版、安全区交谈、探索拾取、解锁拱门、Boss 战倒地/三阶段与 `F` 键处决全部确认通过 |

### 经验沉淀与下一步（阶段 C）
- **经验沉淀**：
  1. UE `UAnimMontage::CompositeSections` 必须在保存期维持时间严格升序，运行时检验应把序关系作为强前置条件；
  2. `UDataAsset` 在 PIE 与运行时全局只读共享，节点多句播放进度必须托管在瞬态 `FConversationSession` 中，静态 `FDialogueNode` 只保留 `Lines` 与纯只读查询方法；
  3. 双人交互动作（如处决）中，受击方蒙太奇与对位间距应归属目标的 `ReactionProfile` 而非写死在玩家 Ability 上，且对位判定必须以胶囊表面净距并避开目标自身胶囊体扫掠阻挡。
- **下一步（阶段 C）**：
  1. 接入 SaveGame 跨会话持久化（任务进度、宝箱/Boss 门开启状态、玩家背包/装备存档）；
  2. 落地流浪商人马洛完整商店界面与交易系统；
  3. 开展背包组件 V2 架构重构；
  4. 评估并搭建面向长久化剧情生产的 Excel/CSV 导表或通用对话节点编辑器。
