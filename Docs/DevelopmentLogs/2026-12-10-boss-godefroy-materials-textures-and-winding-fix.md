# 2026-12-10：「接肢」葛孚亚（c4750）贴图材质重构与全网格翻面绕序根治

> **记录起始日期**：2026-12-10 · **日志回填日期**：2026-12-11  
> **基准分支**：`refactor/wave2-full-integration`（基于 `a40b581`；工作区其他并行线改动如 `Content/AltusBossArena/`、`Content/Maps/L_AltusPlateau.umap`、`Source/` 均保持原样未纳入本次提交）  
> **导航**：[返回开发日志索引](README.md) · [2026-12-07 Boss 葛孚亚闭环装配](2026-12-07-boss-godefroy-ai-assets-and-targeting.md) · [2026-12-08 Boss 多部位判定与招式扩充](2026-12-08-boss-multi-hitbox-posture-recovery-and-moveset.md) · [项目架构记忆](../AI_Memory/architecture.md) · [完整文档索引](../INDEX.md)

本专题记录最终 Boss「接肢」葛孚亚（`SK_Godefroy`，源自《艾尔登法环》`c4750`）从**全量 51 材质槽与原版 `matxml`/`NpcParam` 审计、45 张贴图解码补齐（含 BC1 1-bit Alpha 保留、`UV1` 面部 `Ch2`、SSS 遮罩与 24 张 `AAT100` 细节贴图）、6 套母材质与 17 个材质实例重构**，到根治解包导出器造成的**全模型 53/53 子网格 100% 翻面（脸部畸形 + 躯干中空）与 Havok 布料代理发片穿帮**的完整排查、修复与实机渲染验证过程。

**验证范围与边界声明**：
- **资产落盘与提交隔离**：`Content/AI/BOSS/Godefroy/` 下共计 **71 项 Git 变更**（修改 `20`、新增 `49`、删除废弃母材质 `2`），所有 `.uasset` 已在 UE 5.7 编辑器内保存落盘并通过 `ue-mcp` 属性与几何回读核验；未改动 `E:` 盘外部解包源文件，未触碰 `Source/`、关卡 `.umap` 及亚坛高原环境线文件。
- **几何绕序与法线实测回读**：通过 `asset.get_mesh_geometry` 对重导后的 `SK_Godefroy` `body` 槽位（`[49]`）实测验证：UE 左手系 CW 三角面法线与顶点法线一致率达 **`99.96%`（`27048 / 27058`）**，面部正前方顶点法线由修复前朝内 `+Y (+0.214)` 转为正确朝外 `-Y`，双通道 **`UV0` / `UV1`（`uvChannelCount = 2`）** 完整保留。
- **骨骼 / 物理 / Socket / 动画兼容性回读**：通过 `asset.get_mesh_info` 与 `asset.read_properties` 核验重导后 `heightM = 5.740 m`、`vertexCount = 199,926`、`materialCount = 51`、`Skeleton = SKEL_Godefroy`、`PhysicsAsset = PA_Godefroy`、`socketCount = 3`（`BossAxe_Start`、`BossAxe_End`、`BossLockPoint`，已清理重导产生的 3 个重复项），`AS_Godefroy_Idle` 骨骼引用完好。
- **渲染目检与未覆盖边界**：已通过 UE 5.7 `editor.render_mesh_studio` 渲染 `2048px` 正面全身、正面面部/皇冠/上半身裁剪特写与 `1024px` 背面全身目检通过（`texturesFullyResident = true`）；**PIE 实战战斗连招全程回放与独立打包目标验收**待后续在关卡实跑阶段一并确认。

---

## 一、目标与问题背景

1. **首轮材质错误与大量 `Hidden` 槽位核查**：
   - 用户反馈 `SK_Godefroy` 外观存在多处材质错误，且材质列表出现大量 `M_Godefroy_Hidden` 槽位，怀疑缺失角色贴图。
   - 对照《艾尔登法环》`c4750` `material-manifest.json`、`NpcParam.param.xml` 与 `EldenAssetRestorer` 导出器源码逐槽审计全部 51 个材质槽后确认：
     - 18 个 `#20#*`（二阶段龙首/羽毛变体）、`#21#cutoff`、`#23#`/`#23#_cloth`、`#29#`、`#30#_Band2*` 属于法环 `NpcParam` 运行时分段显隐子网格，在一阶段（葛孚亚本体）中本就应当隐藏，并非缺贴图；
     - 真正缺失与错误的是：**布料/飘带 BC1 1-bit Alpha 通道丢失**、**腰带/毛皮/头发/飘带/龙羽法线与 ORM 缺口**、**面部 `UV1` 专属 `Ch2` 贴图与 SSS 遮罩未接入**、**24 张 `AAT100_*` DetailBlend 细节纹理缺失**，以及旧母材质 `M_Godefroy_SimpleOpaque`/`SimpleMasked` 与原版 `C[DetailBlend]`/`C[Fur]`/`C[Crystal]`/`SkinSSS` 管线偏差较大。
2. **脸部畸形、躯干中空与皇冠后纸板条爆发**：
   - 材质重构后，用户贴出近景特写截图指出三个严重视觉缺陷：① **脸部呈现紫色团块 + 粉色下颌框 + 苍白凸眼珠**；② **躯干内部中空**；③ **皇冠后方竖起巨大灰色硬纸板片**。

---

## 二、已完成内容与修改资产（`Content/AI/BOSS/Godefroy/` 共 71 项）

| 模块 | 变更统计 | 核心资产路径与关键改动 |
| --- | --- | --- |
| **骨骼网格重导与绕序修复** | 修改 `1` | [SK_Godefroy.uasset](../../Content/AI/BOSS/Godefroy/Mesh/SK_Godefroy.uasset)：离线翻转全部 53 个子网格三角面索引（`i1 <-> i2`）并经无头 Blender 4.5.3 导出固定绕序 FBX，在 UE 5.7 临时关闭 `Interchange.FeatureFlags.Import.FBX` 后通过 Legacy FBX 导入器以 `importUniformScale = 100` 重导覆盖；保留 `SKEL_Godefroy`、`PA_Godefroy` 与 3 个干净 Socket；全量对齐 51 槽（32 可见 / 19 隐藏，将 `[41] Hiar_cloth` 设回 `M_Godefroy_Hidden`）。 |
| **6 套母材质体系重构** | 修改 `4`<br>新增 `2`<br>删除 `2` | 完善 [M_Godefroy_Opaque](../../Content/AI/BOSS/Godefroy/Materials/M_Godefroy_Opaque.uasset)、[M_Godefroy_Cloth](../../Content/AI/BOSS/Godefroy/Materials/M_Godefroy_Cloth.uasset)、[M_Godefroy_Masked](../../Content/AI/BOSS/Godefroy/Materials/M_Godefroy_Masked.uasset)、[M_Godefroy_Hair](../../Content/AI/BOSS/Godefroy/Materials/M_Godefroy_Hair.uasset)；新增 [M_Godefroy_SkinSSS](../../Content/AI/BOSS/Godefroy/Materials/M_Godefroy_SkinSSS.uasset)（接入 `UV1` `Ch2` 面部贴图叠加、DetailBlend 与 `sssMaskTex` 次表面散射）和 [M_Godefroy_Crystal](../../Content/AI/BOSS/Godefroy/Materials/M_Godefroy_Crystal.uasset)（斧刃水晶折射/高光）；删除废弃的 `M_Godefroy_SimpleOpaque` 与 `M_Godefroy_SimpleMasked`。 |
| **17 个材质实例精校** | 修改 `14`<br>新增 `3` | 新增 [MI_Godefroy_Body](../../Content/AI/BOSS/Godefroy/Materials/MI_Godefroy_Body.uasset)（绑定 `M_Godefroy_SkinSSS` + `T_Godefroy_FaceCh2_*` + `T_Godefroy_BodySSS`）、[MI_Godefroy_Cloth_Opaque](../../Content/AI/BOSS/Godefroy/Materials/MI_Godefroy_Cloth_Opaque.uasset)、[MI_Godefroy_Eye](../../Content/AI/BOSS/Godefroy/Materials/MI_Godefroy_Eye.uasset)（对齐 `C[c4750]_Eye` 使用本体图集 `T_Godefroy_BodyArmor_*` 的淡金瞳孔区域）；更新 `MI_Godefroy_{Axe02,AxeBlade,AxeCrystal,Band,Belt,BodyArmor,Cloth,Crown,CutOff,DragonEye,DragonFur,Flesh,Fur,Hair}`（含 `MI_Godefroy_Band` 的 `BaseColorBoost` 从 `2.4` 回调至 `1.5` 以匹配深棕金纹披肩质感）。 |
| **基础 / 面部 / SSS 贴图补齐** | 修改 `1`<br>新增 `20` | 重解码覆盖 [T_Godefroy_Cloth_BC](../../Content/AI/BOSS/Godefroy/Textures/T_Godefroy_Cloth_BC.uasset)（保留 BC1 1-bit Alpha 破损边缘）；新增 `T_Godefroy_Band_M`、`T_Godefroy_BandPattern_{N,ORM}`、`T_Godefroy_Belt_{N,ORM}`、`T_Godefroy_Fur_{N,ORM}`、`T_Godefroy_Hair_{N,ORM}`、`T_Godefroy_DragonFeather1_{M,N,ORM}`、`T_Godefroy_DragonFeather2_{M,N,ORM}`、`T_Godefroy_FaceCh2_{BC,N,ORM}`、`T_Godefroy_BodySSS`、`T_Godefroy_Meatball_SSS`。 |
| **DetailBlend 细节贴图库** | 新增 `24` | `Content/AI/BOSS/Godefroy/Textures/Detail/` 下补齐 `T_Detail_Bone01_N`、`T_Detail_Crystal_G`、`T_Detail_Fabric01_{A,N}`、`T_Detail_Fabric03_{A,N}`、`T_Detail_Fabric04_{A,N}`、`T_Detail_Fabric05_N`、`T_Detail_Leather01_A`、`T_Detail_Leather03_N`、`T_Detail_Metal01_{A,N}`、`T_Detail_Metal02_N`、`T_Detail_Metal03_{A,N}`、`T_Detail_Mud01_{A,N}`、`T_Detail_Neutral_{A,N}`、`T_Detail_Rust01_{A,N}`、`T_Detail_Scale01_{A,N}`。 |

---

## 三、问题、原因与纠正

1. **脸部出现“紫色小丑鼻 + 白眼珠”与躯干中空（最核心根因）**
   - **原因**：排查 `EldenAssetRestorer` 的 `FlverToGlbExporter.cs:397-400` 与 UE 实机几何顶点数据发现，导出器在做完 LH→RH 的 X 轴镜像后再次翻转了三角面索引 `(i0, i2, i1)`，导致 `c4750.glb → c4750.fbx → SK_Godefroy` 全部 **53/53 个子网格三角面绕序 100% 反向（inside-out）**，UE 导入时进一步据反向三角面重算出朝内的顶点法线（实测面部正前方平均法线为 `Y = +0.214`，正确朝外应为 `-Y`）。因此所有单面材质把外表面全部背面剔除：胸甲/躯干正面被剔除后直接透视出空腔内壁，人脸正面被剔除后透视看到**口腔/舌头内壁（紫色团块）与眼球背面（白色球背）**。
   - **纠正**：不采用会令背面光照反转的 `TwoSided` 权宜补丁，而是编写离线脚本对临时副本全部 53 个子网格逐一翻转 `i1 <-> i2`（校验 53/53 与外法线一致），经无头 Blender 4.5.3 导出固定绕序 FBX 并重导覆盖 `SK_Godefroy`；重导后 `body` 槽位绕序与顶点法线一致率恢复至 **`99.96%`**，外表面与面部五官完全实体化。
2. **皇冠后方竖起巨大灰色纸板条**
   - **原因**：此前材质审计阶段将 `[41] Hiar_cloth`（3,659 面）从隐藏改为了可见。该槽位在法环中依赖 Havok Cloth 实时物理仿真下垂，在 UE 无布料物理绑定状态下会按绑定姿势僵直朝上竖起。
   - **纠正**：将 `[41] Hiar_cloth` 恢复绑定 `M_Godefroy_Hidden`，仅保留带完整骨骼蒙皮的 `[40] Hair`（12,532 面），纸板穿帮彻底消除。
3. **UE 5.7 默认 Interchange FBX 导入器在覆盖 1,223 骨高模时卡死（>12 分钟）**
   - **原因**：UE 5.7 默认开启 `Interchange.FeatureFlags.Import.FBX = true`，叠加 `SK_Godefroy` 资产编辑器窗口处于打开状态，覆盖导入 72 MB / 198k 顶点 / 1,223 骨骼模型时 Interchange 在 Frame `[163]` 陷入双核 100% 空转死锁（内存停滞于 `12.3 GB` 无增长）；同时首次调用漏传 `importUniformScale: 100`。
   - **纠正**：关闭编辑器重启后，在导入前通过 `editor.set_cvars` 临时设置 `Interchange.FeatureFlags.Import.FBX = 0` 切回 Legacy FBX 导入器，使用纯 ASCII 临时路径与 `importUniformScale: 100` 执行重导，**1 分 29 秒**即干净完成（与首次导入耗时 88 秒一致），随后恢复该 CVar 并清理重导产生的 3 个重复 Socket。
4. **披肩飘带（`#28#_Band_Cloth`）局部色块过浅复核**
   - **原因**：近景特写复核发现飘带直条呈深棕与金纹交替块；核查 `c4750_Band_a.dds`（`T_Godefroy_Band_M`）与 `UV0` 象限分布确认这是原版设计（左上金纹织锦、右上流苏、下半深棕织布底带配 `BandPattern_N` 织纹法线），但 `MI_Godefroy_Band` 的 `BaseColorBoost = 2.4` 在强棚灯下令纯棕布段显得偏浅。
   - **纠正**：将 `MI_Godefroy_Band` 的 `BaseColorBoost` 从 `2.4` 下调至 `1.5` 并保存，重新渲染特写确认深棕金纹与孔雀绿披风整体色调融合自然。

---

## 四、验证结果与下一步

| 验证层次 | 检查范围 | 实测结果 |
| --- | --- | --- |
| **离线网格与 FBX 校验** | `c4750_fixed_winding.glb` / `.fbx`（Blender 4.5.3 回读） | `53/53` 子网格绕序与外法线一致；`UV_LAYER_HIST = {2: 53}` 双通道完好；高度 `5.740 m` |
| **UE 几何与法线实测** | `asset.get_mesh_geometry`（`SK_Godefroy` 槽位 `[49] body`） | UE LH-CW 绕序与顶点法线一致率 **`99.96%`（`27048/27058`）**；面部正前法线朝外（`-Y`）；`uvChannelCount = 2` |
| **资产引用与元数据校验** | `asset.get_mesh_info` + `asset.read_properties` | `heightM = 5.740 m`、`51` 槽完整、`3` 个干净 Socket、`SKEL_Godefroy` / `PA_Godefroy` / `AS_Godefroy_Idle` 引用正常、全部已落盘 |
| **近景与全身渲染目检** | `editor.render_mesh_studio`（`2048px` 正面 + 脸部裁剪特写 + `1024px` 背面） | 脸部五官、淡金瞳孔、金冠宝石、白灰长发、胸背披风与多臂躯干均完全实体化且无中空/纸板穿帮 |
| **PIE 实战连招验收** | `BattleScene` / `L_AltusPlateau` Boss 战实机回放 | **待后续实跑验证**（不在本轮纯资产修复与渲染验证闭环内） |

### 学到的内容与下一步
- **可迁移工程经验**：
  1. **绝不用 `TwoSided` 掩盖网格翻面**：法线与三角面绕序反向会导致光照翻转、阴影异常与透明/SSS 错误，必须通过几何法线实测（`get_mesh_geometry`）直接确认并从 FBX/GLB 根源修正绕序；
  2. **UE 5.7 高骨骼数 FBX 覆盖重导避坑**：超过千骨的复杂骨骼网格覆盖重导前先关闭其资产编辑器窗口，并可临时设置 `Interchange.FeatureFlags.Import.FBX = 0` 走 Legacy FBX 导入器，避免 Interchange 死锁并完整保留既有材质槽绑定；重导后需顺手检查并去重 Mesh Socket；
  3. **外观修复必须做近景裁剪目检**：全身远景缩略图很容易掩盖面部翻面、眼球贴图错绑与布料代理穿帮，修复角色资产后必须输出高分辨率近景特写逐部位核验。
- **下一步**：
  - 在 `BattleScene` / `L_AltusPlateau` 中进 PIE 实跑验证 `BP_Boss_Godefroy` 各类攻击蒙太奇与受击/破势表现下的材质、法线与光影效果；如后续需要启用二阶段龙首变体，已预置好的 `T_Godefroy_DragonFeather1/2_*` 与 `MI_Godefroy_Dragon*` 可直接按需切换显示对应 `#20#*` 槽位。
