# 亚坛高原正式关卡（`L_AltusPlateau`）与阶段 B 玩法闭环架构

整理日期：2026-12-11。

本文梳理 EscapeGame 首个完整单局正式关卡 **`/Game/Maps/L_AltusPlateau`**（非 World Partition，与战斗测试沙盒 `BattleScene.umap` 完全隔离）的空间拓扑、阶段 A 地形/植被/PCG 渲染性能闭环，以及阶段 B 端到端 C++ 玩法闭环架构。

[返回架构索引](../README.md) · [Boss AI 与敌人体系](../AI/boss_and_enemy_ai_overview.md) · [背包装备与世界交互](../Inventory/inventory_equipment_interaction_overview.md) · [对话与任务架构](../Dialogue/dialogue_system_overview.md) · [12 月 10 日地图与 PCG 日志](../../DevelopmentLogs/2026-12-10-altus-plateau-level-and-pcg-biome.md) · [12 月 11 日阶段 B 闭环日志](../../DevelopmentLogs/2026-12-11-altus-plateau-phase-b-gameplay-loop.md)

## 1. 全关卡空间拓扑与三线无死胡同动线

关卡在 `756m × 756m`（`757×757` / `1m/格`）程序化 Landscape 中划定 **`360m × 320m` 可玩高原区**，构建「眺望安全营地 → 三线自由探索发育 → 寻钥解锁拱门 → 直入 Boss 战盆地」完整单局动线：

```text
                       [Z7 风车山脊 +33.9m]   [33m 骑马黄金树骑士巨像]
                                                    ▲
                                           [Z6 亚坛 Boss 战盆地]
                                           95m×75m (60m 净空核心)
                                            ▲ (ABossArenaController)
                                            │ [Z5 锁门广场 +11.5m]
                                            │ (ABossArenaGate + 近点检查点 P=10)
                  ┌─────────────────────────┼─────────────────────────┐
                  │ 西线高地捷径            │ 中线 S 弯王城古道       │ 东线折返
         [POI-4 断塔钥匙堡垒 +16.1m]   [中央砂岩障景岩丘 +12.1m]  [POI-2 古战场洼地 +3.1m]
         (Item.Key.AltusRelic 宝箱)         │                     + 东崖 NavArea_Null
                  ▲                         │                         ▲
         [POI-3 双巨根拱廊林地 +8.2m]  [三岔探索枢纽 +5.5m]           │
                  └───────────────────────┬─┴─────────────────────────┘
                                          │
                                 [POI-1 跨道残拱哨卡 +7.0m]
                                          ▲
                         [Z0 眺望安全营地 -162,-125,+12.0m]
                         (PlayerStart Altus_Z0_Start / P=0 检查点
                          引路 NPC 艾尔文 / 商人 NPC 马洛 / 起步药水)
```

- **导航与防坠崖边界**：覆盖全局的 `NavMeshBounds_AltusPlateau`（`390m × 340m × 50m`）配合东崖 `NavMod_EastCliff_NoWalk`（`NavArea_Null`），防止自由区小怪寻路坠崖。

## 2. 阶段 A：环境资产、三层植被生态与渲染性能架构

全部环境资产独立托管于 `Content/AltusBossArena/`（共 **`1,031` 份 `.uasset`** + `L_AltusPlateau.umap`），关键技术决策如下：

| 渲染层次 | 核心资产 | 性能与视觉工程契约 |
| --- | --- | --- |
| **5 层程序化地形材质** | `M_Altus_LandscapeAuto`<br>`Landscape/LayerInfos/*` | `GoldenGrass` / `RoadDirt` / `CliffRock` / `RuinSlab` / `ForestFloor` 5 层归一化权重 + 宏观 Noise 破重复 + `AmberAutumnGrass` 斑块混色 + `LandscapeGrassOutput` 三路驱动 |
| **三母材质职责分流** | `M_Altus_FoliageStatic`<br>`M_Altus_FoliageMaster`<br>`M_Altus_OpaqueMaster` | **核心 VSM 优化**：投射 VSM 阴影的树木/落叶/藤蔓走**零 WPO** 的 `M_Altus_FoliageStatic`，100% 命中 UE 5.7 VSM 静态缓存（避免每帧全森林失效重绘）；不投阴影的草/花走 `M_Altus_FoliageMaster`（`TwoSidedFoliage` 次表面透射 + 单实例空间微风）；全部主材质开启 `UsedWithInstancedStaticMeshes = True` |
| **单实例草根固定风场** | `M_Altus_FoliageMaster` | 在 `LandscapeGrassType` / PCG HISM 上必须使用 **`TransformPosition(WORLD → INSTANCE)`**（`TRANSFORMPOSSOURCE_INSTANCE`）配合 `WPT_EXCLUDE_ALL_SHADER_OFFSETS`，绝不能用组件级 `LOCAL`（否则高原高程处根部高度恒为 `1200cm` 导致整株滑步）；叠加 `4cm` 根部死区与二次悬臂曲线 |
| **金黄麦草海（A2）** | `GT_Altus_{GoldenGrass,ForestFloor,RoadClutter}` | 17 种草/蕨/落叶/碎石变体，零碰撞、关动态阴影、关距离场；视距收拢至 `42~100m` 控制 Overdraw |
| **生态聚簇 PCG（A3）** | `PCG_Altus_Biome`<br>`BP_Altus_PCGSpline` | 双级可拖拽闭环 Spline 禁区（`PCG_Exclude_Trees` 10 块 + `PCG_Exclude_Ground` 6 块）、Perlin `PCGSpatialNoise` 疏林聚簇、**母树 `PCGProjection` 伴生灌木裙边**与 `11°~34°` 斜坡岩台；全员采用 **HISM + 分层视距剔除**（灌木 `55~85m`、野花 `30~48m`）+ **`bAffectDistanceFieldLighting = False`**（防拖爆 Software Lumen `TraceMeshSDFs`）；共落盘 `6,982` 实例，编辑器主线程帧耗时由 **`256 ms` 降至 `13.8 ms`** |

## 3. 阶段 B：端到端 C++ 玩法闭环架构

阶段 B 在不污染沙盒 `BattleScene` 的前提下新增 21 个 C++ 文件，将安全区、检查点复活、自由区刷怪、宝箱掉落、任务回溯与防软锁 Boss 战串联为确定性闭环：

```text
开局：AEscapeGameGameMode::ChoosePlayerStart (Altus_Z0_Start)
  ├─ RegisterPlayerCharacter：写入 Z0 默认检查点 (Priority=0)，桥接背包入包 → DialogueQuestSubsystem::NotifyItemCollected
  └─ Z0 ASafeZoneVolume (SafeZone)：禁止敌人索敌/刷怪；清除玩家安全区内残留挥刀 InCombat 以便与艾尔文/马洛交谈
        ↓
探索发育（三线自由区）：
  ├─ AFreeRoamEnemySpawner（5 处）：SpawnActorDeferred 注入类型/软拴绳/索敌/掉落表/UEscapeEnemyStatScaleEffect
  │    · 采样过滤 NavMesh + SafeZone/BossArenaExclusion + 玩家最小距离；3 次失败退避 8s
  │    · AAltusEnemyAIController（无 UAIPerceptionComponent）保障 ReturnHome 不被打断
  │    · 真实击杀（OnEnemyDefeated）→ UEnemyLootDropComponent 贴地掉落 + NotifyEnemyKilled(InstanceGuid) + 补刷冷却
  ├─ AInteractChest（POI-1~4）：事务化开箱（钥匙箱启用 SpawnOverflowPickup 防吞物）→ 写 PersistenceFlagID
  └─ AQuestLocationTrigger / ASafeZoneVolume(Z5)：上报 NotifyLocationReached，Z5 踏入自动激活近点检查点 (Priority=10)
        ↓
解锁与 Boss 战（防软锁闭环）：
  ├─ ABossArenaGate：消耗 Item.Key.AltusRelic 永久解锁 DoorBlockingBox 并写 Flag.Altus.BossGateUnlocked
  └─ 跨入 Z6 触发盒 → ABossArenaController::TryStartBossEncounter
       ├─ 校验门已解锁 → Gate->SetCombatBarrierActive(true) 升战斗雾墙 → Director 延迟生成 BP_Boss_Godefroy
       ├─ 若玩家阵亡 → GameMode 3s 防重入延迟调用 RespawnPlayerNow（传送至 Z5 近点，恢复 GAS 状态）
       │    → 广播 OnPlayerRespawned → BossArenaController 重置 Director 并降雾墙（大门保持永久解锁，零钥匙重战！）
       └─ 若葛孚亚被真实击败 → 永久降雾墙、写 Flag.Altus.BossDefeated & BossState=2、广播 WorldEvent.Altus.BossDefeated
            → 返回 Z0 与艾尔文交付 DA_Quest_Altus_ClearArena → 事务化发奖（传说腰带 + 永久 MaxHealth +20）
```

### 核心新增模块职责速查

| 模块 | 核心类与源码入口 | 关键不变量 |
| --- | --- | --- |
| **开局与事务复活** | [EscapeGameGameMode.h](../../../Source/EscapeGame/Core/EscapeGameGameMode.h) | 优先匹配 `PreferredPlayerStartTag = Altus_Z0_Start`（兼容 `BattleScene` 回退）；3 秒防重入复活计时器；`RespawnPlayerNow` 清速度并 `TeleportPhysics` 传送至最高优先级激活检查点，随后调用 `ResetForRespawn` 与广播 `OnPlayerRespawned` |
| **世界分区与检查点** | [EscapeWorldZoneSubsystem.h](../../../Source/EscapeGame/AI/Spawning/EscapeWorldZoneSubsystem.h)、[SafeZoneVolume.h](../../../Source/EscapeGame/AI/Spawning/SafeZoneVolume.h) | 关卡级 `UWorldSubsystem` 随 `UWorld` 卸载自动清零；检查点遵循优先级不可逆降（`Z5=10 > Z0=0`，回 Z0 交任务不覆盖 Z5 近点） |
| **自由区刷怪与 AI 隔离** | [FreeRoamEnemySpawner.h](../../../Source/EscapeGame/AI/Spawning/FreeRoamEnemySpawner.h)、[AltusEnemyAIController.h](../../../Source/EscapeGame/AI/Spawning/AltusEnemyAIController.h) | 击杀冷却与意外销毁分离；无 `UAIPerceptionComponent` 杜绝归位打断 |
| **宝箱与敌人掉落** | [InteractChest.h](../../../Source/EscapeGame/Interaction/InteractChest.h)、[LootTableAsset.h](../../../Source/EscapeGame/Combat/Loot/LootTableAsset.h)、[EnemyLootDropComponent.h](../../../Source/EscapeGame/Combat/Loot/EnemyLootDropComponent.h) | `RemainingLootItems` 清空才置已开；掉落组件只绑 `OnEnemyDefeated` |
| **防软锁门与 Boss 竞技场** | [BossArenaGate.h](../../../Source/EscapeGame/Interaction/BossArenaGate.h)、[BossArenaController.h](../../../Source/EscapeGame/Combat/Encounter/BossArenaController.h)、[QuestLocationTrigger.h](../../../Source/EscapeGame/Interaction/QuestLocationTrigger.h) | 永久解锁与战斗雾墙正交；玩家复活不回锁门、Boss 非致死销毁不误判击败 |

### 阶段 B 关卡装配摘要（`Content/AltusBossArena/Gameplay/` 共 19 项 + `L_AltusPlateau.umap`）
- **物品与装备**：`DT_ItemData` 扩充至 15 行，装配 9 个亚坛数据资产（星月桂冠、月影胸甲、月纹戒、黄金树指环、新月护符、白刃太刀·刺身、遗迹钥匙 `Item.Key.AltusRelic`、通关传说腰带 `Item.Equip.RelicBelt.GodefroyCrest` 等）。
- **任务与双 NPC**：`DA_Quest_Altus_ClearArena`（4 目标 + 传说腰带 + 永久 `MaxHealth +20`）、向导艾尔文 `DA_Dialogue_Altus_Guide`（6 态分支）、流浪商人马洛 `DA_Dialogue_Altus_Merchant`（2 态分支 + 商店预留 + 4 句藏宝线索）。
- **场景实例**：`L_AltusPlateau.umap` 幂等装配 22 个 `AltusGameplay` Actor，全部经实测贴合地表（偏差 `≤ 0.2 cm`）且全部 NPC/刷怪点/宝箱/拱门通过 NavMesh 投影校验。

## 4. 验证边界与阶段 C 演进方向

- **已通过验证**：
  - `Tools/build/Build-Cold.ps1` 冷编译 `0` 错 `0` 警；
  - `-NullRHI` 全域自动化测试 **`109/109` 通过**（含 [AltusGameplayLoopTest.cpp](../../../Source/EscapeGame/Tests/AltusGameplayLoopTest.cpp) 14 项全闭环与回归测试）；
  - `EditorValidatorSubsystem` 12 项核心资产全员 `VALID`；22 个玩法 Actor 贴地与 NavMesh 审计通过；
  - 用户多轮 PIE 实机验证了艾尔文/马洛逐句对话、安全营地交谈、宝箱与掉落拾取、钥匙永久开拱门、葛孚亚 Boss 战（架势倒地恢复、三阶段、`F` 键处决）与任务交付完整单局闭环。
- **阶段 C 延后边界**：
  1. 跨会话 SaveGame 磁盘持久化串联（统一持久化任务、宝箱/Boss 门旗标、背包与 11 槽装备）；
  2. 流浪商人马洛完整商店买卖 UI 与经济系统；
  3. 背包组件 V2 架构重构；
  4. Excel/CSV 导表或通用节点图剧情编辑器工具链；
  5. 独立打包游戏目标（`EscapeGame.exe`）全关卡运行验收。
