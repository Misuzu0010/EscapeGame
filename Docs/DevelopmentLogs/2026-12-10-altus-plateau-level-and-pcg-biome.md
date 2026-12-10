# 2026-12-10：亚坛高原正式关卡 `/Game/Maps/L_AltusPlateau` 搭建、生态聚簇 PCG 与渲染性能闭环

> **记录起始日期**：2026-12-10 · **日志回填日期**：2026-12-10  
> **基准分支**：`refactor/wave2-full-integration`（基于 `ab7f067`；战斗测试沙盒 `Content/Maps/BattleScene.umap` 与工作区既有 `Content/AI/BOSS/Godefroy/`、`Content/Maps/L_TerrainPractice.umap` 全程保持未触碰）  
> **导航**：[返回开发日志索引](README.md) · [2026-12-08 退役旧状态机迁入 GAS](2026-12-08-retire-statemachine-to-gas.md) · [项目架构记忆](../AI_Memory/architecture.md) · [完整文档索引](../INDEX.md)

本专题记录面向「任务 / 对话 / 自由探索 / 宝箱掉落 / 装备 / Boss 锁门战斗」全流程闭环设计的全新正式关卡 **`/Game/Maps/L_AltusPlateau`**（非 World Partition）从资产批导、程序化 V2/V2.5 地形雕刻、5 层地形材质、三层植被生态（Shader 透光微风 → `LandscapeGrassType` 金黄草海 → UE 5.7 生态聚簇 `PCG`）到 VSM/Lumen/HISM 性能救治与草根风场坐标系修复的完整落地过程。

**验证范围与边界声明**：
- **资产导入与官方校验**：全量导入外部亚坛环境资源包（52 张 PNG + 109 个 `.glb`），导入阶段经 UE 5.7 `validate_assets`（目录 `/Game/AltusBossArena`）返回 `checked: 1017, valid: 1017, invalid: 0, warnings: 0`；后续新增 14 个工程级材质/草海/PCG/蓝图资产，现 `Content/AltusBossArena/` 共计 **`1,031` 个 `.uasset`**（`811.0 MB`，Git LFS 托管），[L_AltusPlateau.umap](../../Content/Maps/L_AltusPlateau.umap) 体积 **`8.59 MB`**，均已落盘保存且着色器编译清零（`shaders: 0`）。
- **地形与高程实测回读**：通过 UE 实机地形高度探针核实关键点位：`Z0 营地 +12.03m`、`POI-1 +6.99m`、`三岔口 +5.49m`、`中央岩丘 +12.13m`、`POI-2 +3.11m`、`POI-3 +8.22m`、`POI-4 +16.06m`、`Z5 锁门 +11.53m`、`Z6 Boss 核心 +12.72m`（60m 核心区 `11.55~12.99m`、中心坡度 `1.6°`、最大 `18.4°`）、`Z7 风车山脊 +33.85m`、`东崖谷底 -14.04m`。
- **实机视觉验收与性能实测**：经 5 视角（Z0 第一帧框景、Z5 Boss 拱门、高空全局俯瞰、S 弯古道人眼、Boss 战盆地内部）多轮实机截图目检与用户 PIE 实跑确认；性能优化后 UE 编辑器主线程单帧阻塞读数由 `256 ms`（~4 FPS）降至 `13.8 ms`（~72 FPS 级别），风场草根固定修复后经用户 PIE 实测确认可用。
- **未覆盖边界**：本提交仅覆盖**环境资产、地形、光影大气、动态草海、PCG 生态与 `NavMeshBoundsVolume` / `NavArea_Null` 寻路边界**；**阶段 0 C++ 玩法闭环**（宝箱、敌人掉落、安全营地、自由区刷怪、防软锁 Boss 锁门、死亡复活、任务事件桥接）、**双 NPC / `BP_Boss_Godefroy` / 小怪实例装配**以及独立打包目标测试尚未开始，保持为待推进状态。

---

## 一、全关卡闭环空间拓扑与 V2/V2.5 动线设计

### 目标与设计决策
- 以《艾尔登法环》亚坛高原为视觉蓝本，在不改动 `/Game/Maps/BattleScene.umap` 的前提下，规划 **`360m × 320m` 可玩高原区**（嵌于 `756m × 756m`、`757×757` / `1m/格` Landscape 中），打通「自由探索发育 → 寻钥解锁 → 直入 Boss 战」单局大闭环：
  1. **Z0 眺望安全营地（`-162, -125, +12m`）**：预留引路任务 NPC「艾尔文」与预留商人 NPC「马洛」营帐马车点位，出口以垂枝白桦、废墟矮墙与拒马围出前景画框，第一帧视野兼顾左前断塔、正中 Boss 拱门/33m 骑马巨像/24m 风车与右前古战场。
  2. **三线无死胡同闭环动线**：
     - **中线 S 弯王城古道**：宽 `6~10m`，每隔 `15~20m` 交替布置路缘石、残柱、战旗与墓碑，经 **POI-1 跨道残拱哨卡（`-102, -62`）**、**三岔探索枢纽（`-52, -28`）**，绕行 **中央多层砂岩障景岩丘（`-25, +15, +12.1m`）** 抵达 Z5；
     - **西线森林与高地捷径**：经 **POI-3 双巨根拱廊林地（`-36, -118`）** 攀升至 **POI-4 断塔钥匙圣坛堡垒（`+56, -78, +16m`，24m 断塔 + 17m 持枪卫像，放置 `Item.Key.AltusRelic` 宝箱）**，经标旗高地捷径直返 Z5；
     - **东线古战场洼地**：经 **POI-2 古战场（`-56, +72, +3.1m`，三石剑碑、浅水池、拒马与战旗）** 及东崖 `-15m` 层岩观景缘线折返 Z5。
  3. **Z5 锁门前广场（`+40, +30`）与 Z6 亚坛 Boss 战盆地（`95m × 75m`）**：
     - 14.4m 石拱门（`AEG700_032`）配双侧封谷厚墙与双持枪卫像，门前预留近点复活赐福树（缩短 Boss 重试跑图）；
     - 门内保留 **60m 净空核心区**（零高树，大三角三点软掩体间距 `≥48m`），正北高台矗立 **33m 骑马黄金树骑士巨像**，东北山脊遥望 **24m 风车塔**，东崖布置 `NavMod_EastCliff_NoWalk`（`NavArea_Null`）防 AI 寻路坠崖。

---

## 二、资产批导与材质 / 地形 / 草海 / PCG 管线落地

### 已完成内容与落盘资产（`Content/AltusBossArena/` 共 1,031 个 `.uasset` + `L_AltusPlateau.umap`）

| 模块 | 核心资产路径 | 关键配置与实测规模 |
| --- | --- | --- |
| **全量源资产导入** | `Content/AltusBossArena/00_*` ~ `08_*` | 52 张 PNG 按 `*_BC`（`TC_DEFAULT` + sRGB）、`*_N_DX`（`TC_NORMALMAP`, `FlipGreenChannel=False`）、`*_ORM`（`TC_MASKS`）校准；109 个 `.glb` 经 Interchange 导入：`04`/`05`/`06` 53 个实心模型开 Nanite + Auto-Convex 凸包；`01` 19 棵乔木关 Nanite + 单树干 `KSphylElem` 胶囊碰撞；`02`/`03`/`07` 及灌木藤蔓 37 个关 Nanite + 零碰撞。 |
| **5 层地形与自动材质** | `Content/AltusBossArena/Materials/M_Altus_LandscapeAuto.uasset`<br>`Content/AltusBossArena/Landscape/LayerInfos/*` | `757×757` 程序化 16-bit 高度图与 5 层归一化权重图（`GoldenGrass` / `RoadDirt` / `CliffRock` / `RuinSlab` / `ForestFloor`）；含宏观 Noise 破重复、`AmberAutumnGrass` 焦橙斑块混色，并接入 `LandscapeGrassOutput` 三路权重驱动。 |
| **植被与 ISM 主材质族** | `Content/AltusBossArena/Materials/M_Altus_FoliageMaster.uasset`<br>`Content/AltusBossArena/Materials/M_Altus_FoliageStatic.uasset`<br>`Content/AltusBossArena/Materials/M_Altus_OpaqueMaster.uasset` | 全员开启 `UsedWithInstancedStaticMeshes=True` 并 100% 对齐 glTF 参数名（`BaseColorTexture` RGB+A、`AlphaCutoff`、`NormalTexture`、`MetallicRoughnessTexture` 线性采样、`EmissiveTexture` 保幻影树发光）；`FoliageMaster`（草/花）含 `TwoSidedFoliage` 焦金次表面透射 + 单实例局部空间根部固定微风；`FoliageStatic`（树冠/落叶/藤蔓）零 WPO 以命中 VSM 静态缓存；`OpaqueMaster` 覆盖 18 个树皮/碎石与 26 个岩体不透明 MI。 |
| **动态金黄麦草海（A2）** | `Content/AltusBossArena/Landscape/GrassTypes/GT_Altus_{GoldenGrass,ForestFloor,RoadClutter}.uasset` | 参照 `Altus_GrassTypeParam_Reference.json` 配置 17 种草/蕨/落叶/碎石变体（`LOCK_XY` 独立高宽缩放、零碰撞、关动态阴影、关距离场）；13 面打底草视距 `72~100m`，高细节草/野麦聚焦 `42~72m`。 |
| **生态聚簇 PCG（A3）** | `Content/AltusBossArena/PCG/PCG_Altus_Biome.uasset`<br>`Content/AltusBossArena/PCG/BP_Altus_PCGSpline.uasset` | 含双级可拖拽闭环 Spline 禁区（`PCG_Exclude_Trees` 10 块 + `PCG_Exclude_Ground` 6 块）、Perlin `PCGSpatialNoise` 疏林聚簇、**母树 `PCGProjection` 伴生灌木裙边**及 `11°~34°` 斜坡岩台分支；全部分支采用 **HISM + 分层剔除**（灌木 `55~85m`、野花 `30~48m`）+ `bAffectDistanceFieldLighting=False`；实测落盘 **`6,982` 个实例（22 种资产）**：聚簇秋树 `1,235` 棵、宽黄灌木/蕨类 `4,586` 丛、亚坛野花 `876` 簇、坡肩 Nanite 岩台 `285` 块。 |
| **场景与电影级光影** | [Content/Maps/L_AltusPlateau.umap](../../Content/Maps/L_AltusPlateau.umap) | `AltusPlateauLandscape` + 201 个手摆英雄地标/古道废墟/绝壁岩墙/环山巨树（统一带 `AltusStage1` Tag 幂等管理）+ `PlayerStart_Z0_Overlook` + `NavMeshBounds_AltusPlateau`（`390m × 340m × 50m`）+ `NavMod_EastCliff_NoWalk` + 黄金时刻斜射光（Pitch `-14.5°`、`#FFD590`、体积散射 `2.6`）、金色花粉体积雾（`ExponentialHeightFog`）与暖高光/微冷暗部/AO 后处理。 |

---

## 三、问题、原因与纠正

1. **导入后逆光花草发黑、且不透明树皮/岩石在 PCG ISM 下无 ISM 标志风险**
   - **原因**：Interchange 默认生成的 `MI_Default_Mask_DS` 底层仍为 `Default Lit`（无次表面背光透射）；同时 `MI_Default_Opaque` 未启用 `UsedWithInstancedStaticMeshes`。
   - **纠正**：先审计全部植被与岩体 MI 确认贴图键名与 `*_ORM` 实际压缩格式（`TC_DEFAULT` + `sRGB=Off` 须用 `SAMPLERTYPE_LINEAR_COLOR`），新建 `M_Altus_FoliageMaster` 与 `M_Altus_OpaqueMaster` 批量换父，保留 `SM_Altus_Tree_PhantomGold_AEG099_135` 的自发光通道。
2. **首版 PCG 空旷与“棒棒糖树”问题（V2 → V2.5 美学重构）**
   - **原因**：44m 宽单一全局禁区削平了中路 55% 区域；均匀 `SurfaceSampler -> SelfPruning` 缺乏生态聚簇与树下灌木裙边；单调灰白默认光照削弱层次。
   - **纠正**：拆分为 `PCG_Exclude_Trees` 与 `PCG_Exclude_Ground` 双级精细禁区、收窄古道与 Z0 石板、引入 Perlin `PCGSpatialNoise` 聚簇与母树 `PCGProjection` 伴生灌木、新增坡肩岩台分支，并重构黄金时刻 `-14.5°` 斜射光 + 金色花粉体积雾 + 电影级调色。
3. **高密度版（15,005 实例 + 175m 草海）在编辑器内严重卡顿（`256 ms/帧` ≈ 4 FPS）**
   - **原因**：四重叠加——① `2,223` 棵投射 VSM 阴影的树挂载含 WPO 的材质，导致 UE 5.7 VSM 每帧对整块森林失效重绘；② 上万个 PCG 植被开启 `AffectDistanceFieldLighting` 拖爆 `r.Lumen.TraceMeshSDFs=1`；③ 普通 ISM 无视距剔除叠加 `7,467` 面/丛的 `GoldenRowa` 灌木（单项超千万面）；④ 草海 `175m` 半径导致面积平方级 Overdraw 爆炸。
   - **纠正**：拆分零 WPO 透光材质 `M_Altus_FoliageStatic` 专供树木/落叶/藤蔓以 100% 命中 VSM 静态缓存；全量 PCG 切 HISM + 分层视距剔除（灌木 `55~85m`、野花 `30~48m`）+ 关闭距离场、灌木层以 `959` 面 `YellowSmall` 替代高面 `GoldenRowa`、草海收拢至 `42~100m`；实测主线程帧耗时由 `256 ms` 直降至 **`13.8 ms`（提速 18.5×）**。
4. **PIE 实测暴露草花风场“根部贴地横移滑步”缺陷**
   - **原因**：`M_Altus_FoliageMaster` 原先用 `TransformPosition(World → Local)` 计算根部高度；在 `LandscapeGrassType` / `PCG` 的 HISM 上，`Local` 指向的是**整块组件原点（`Z = 0`）**而非单株实例原点，导致 `+12m` 高原上每根草根部的 `Local.Z` 都高达 `+1200cm`，权重恒为 `1.0`。
   - **纠正**：改为 UE 5.7 单实例空间变换 **`TransformPosition(TRANSFORMPOSSOURCE_WORLD → TRANSFORMPOSSOURCE_INSTANCE)`**（配合 `WorldPosition` 的 `WPT_EXCLUDE_ALL_SHADER_OFFSETS` 防自反馈），加入 `4cm` 根部死区与悬臂梁二次曲线 `saturate((InstanceLocal.Z - 4) / WindHeightScale)²` + `+0.35` 顺风偏置，经用户 PIE 实测确认根部稳固、草尖自然起浪。

---

## 四、验证结果与下一步

| 验证层次 | 检查范围 | 实测结果 |
| --- | --- | --- |
| **资产完整性校验** | UE 5.7 `validate_assets`（导入完成态 `/Game/AltusBossArena`）+ 磁盘资产盘点 | 导入态 `1017/1017` valid（`0` 错 `0` 警）；新增 14 个工程资产后现共 `1,031` 个 `.uasset` + `L_AltusPlateau.umap`，着色器编译清零 |
| **地形高程与隔离核验** | 13 处关键地标高度探针 + `git status` 检查 | Boss 60m 核心区 `11.55~12.99m`（中心 `1.6°`）；`BattleScene.umap` 零改动 |
| **视觉构图与性能实测** | 5 视角实机截图目检 + `get_engine_state` 帧耗时 + 用户 PIE 实跑 | 5 视角通过；主线程帧耗时 `256ms → 13.8ms`；用户 PIE 实测草根风场修复与跑图可用 |
| **玩法闭环与打包运行** | Stage 0 C++ 任务/宝箱/掉落/Boss 锁门/双 NPC 与打包运行 | **待推进**（不在本轮环境与 PCG 提交范围内） |

### 学到的内容与下一步
- **可迁移 UE5 渲染与 PCG 经验**：
  1. 投射 VSM 阴影的树木与不投阴影的草花应分离为**零 WPO 静态主材质**与**含 WPO 动态主材质**，否则会触发 VSM 每帧全图阴影页失效；开启 Software Lumen (`TraceMeshSDFs=1`) 的项目必须为海量植被 HISM 关闭 `AffectDistanceFieldLighting`；
  2. HISM / `LandscapeGrassType` 的顶点着色器根部固定必须使用 **`TRANSFORMPOSSOURCE_INSTANCE`**，绝不能误用组件级 `TRANSFORMPOSSOURCE_LOCAL`；
  3. 开放世界植被真实感来自 **Perlin 噪波聚簇 + 母树伴生灌木裙边 + 双级精细禁区 + 空气透视光影**，而非均匀堆高单层密度。
- **下一步（路线 B — 阶段 0 C++ 玩法闭环）**：
  1. 关闭运行中编辑器，落地宝箱 `AInteractChest`、敌人掉落 `UEnemyLootDropComponent`、安全营地 `ASafeZoneVolume` + 自由区刷怪 `AFreeRoamEnemySpawner`、防软锁 `ABossArenaGate` + `ABossArenaController`、死亡营地复活与 `DialogueQuestSubsystem` 世界事件桥接，并补齐自动化测试与冷编译验证；
  2. 在 `L_AltusPlateau` 中装配 6 件示例装备、钥匙 `Item.Key.AltusRelic`、引路/商人双 NPC、自由区 `BP_Enemy_Katana` 与盆地 Boss「接肢」葛孚亚（`BP_Boss_Godefroy`），跑通完整任务-探索-装备-Boss 战实机闭环。
