# 2026-12-11：全量架构文档补全与同步、主干合入推送及废弃分支/Stash 归零清理

> **记录起始日期**：2026-12-11 · **日志日期**：2026-12-11  
> **基准分支**：`main`（合入提交 `6518a0e`，同步推送至 `origin/main`；清理前开发分支 `refactor/wave2-full-integration @ 1b358d3`）  
> **导航**：[返回开发日志索引](README.md) · [2026-12-11 亚坛阶段 B 玩法闭环](2026-12-11-altus-plateau-phase-b-gameplay-loop.md) · [项目架构记忆](../AI_Memory/architecture.md) · [架构总索引](../Architecture/README.md) · [完整文档索引](../INDEX.md)

本专题完整记录 `2026-12-11` 下午完成的两项收口工作，并作为后续开启**渲染特效与网络同步双 Worktree**前的干净基线留痕：
1. **全量架构文档补全与信息刷新（提交 `1b358d3`）**：依据 `2026-11-27` ~ `2026-12-11` 开发日志并交叉核对 `Source/EscapeGame` / `Source/EscapeGameEditor` 源码，补齐 5 个缺失子系统的架构文档、全面重写升级过时的 GAS/Dialogue/Combat 文档，并同步技术演进史、调试 HUD 指南、历史代码审查状态与全套索引；
2. **主干合入、工作区清理与废弃分支/Stash 归零（提交 `6518a0e` 及远端同步）**：将最新完整版本 `--no-ff` 合入 `main` 并连同 Git LFS 资产推送至 `origin/main`，随后彻底清理本地与远端全部历史/废弃分支及旧 Stash，使本地与远端均收口为单一干净 `main`。

**验证范围与边界声明**：
- **文档与索引自动化校验（PowerShell UTF-8）**：覆盖 `Docs/` 全部 Markdown 文档，校验结果 **`MISSING_IN_INDEX: 0`**、本次新建与修改文档相对链接 **`BROKEN_LINKS: 0`**；过时组件巡检确认 `Docs/Architecture/` 与 `combat_player_debug_hud.md` 中已无将 `UAttributeComponent` / `UAN_CombatTrace` / `UStateMachineComponent` / `UEscapeCombatComponent` 描述为现行活跃路径的条目。
- **Git 合并、LFS 推送与清理校验**：`git diff --stat refactor/wave2-full-integration..main` 输出为空（100% 树一致）；`git push origin main` 退出码 `0`（`a25e3f2..6518a0e`，`1143/1143` LFS 对象共 `926 MB` 全部上传）；清理后本地与远端均仅余 `main` / `origin/main`，`git stash list` 为空。
- **未覆盖边界**：本次仅涉及文档维护与 Git 仓库整理，未改动任何 `Source/` 代码与 `Content/` 资产，不触发 UE 编译、自动化测试或 PIE 运行验收（运行与测试证据仍沿用 [亚坛阶段 B 闭环日志](2026-12-11-altus-plateau-phase-b-gameplay-loop.md) 的 `109/109` 与 PIE 结论）。

---

## 一、架构文档补全与同步清单（提交 `1b358d3`，共 23 份文档）

### 1. 新增 5 份缺失子系统架构文档
| 新增文档 | 覆盖系统与核心内容 |
| --- | --- |
| [boss_and_enemy_ai_overview.md](../Architecture/AI/boss_and_enemy_ai_overview.md) | 敌人继承层次、Boss 战术大脑与薄行为树、22° 对准与无胶囊死区、多部位判定与 RootMotion 偏航补偿、葛孚亚 17 招与 53/53 绕序/6 母材质及自由刷怪架构 |
| [inventory_equipment_interaction_overview.md](../Architecture/Inventory/inventory_equipment_interaction_overview.md) | `DT_ItemData` 15 行、消耗品/Buff 统一 `FGuid` 异步预留事务、11 槽装备常驻 GAS 7 维聚合与满包换装、统一交互协议、事务宝箱、防软锁 Boss 门与敌人掉落 |
| [camera_system_overview.md](../Architecture/Camera/camera_system_overview.md) | 第一人称退役边界、`UEscapeSpringArmComponent` 环境防穿墙、中键锁定近身俯仰/偏航抑制及战斗镜头震动反馈总览 |
| [ui_v2_and_tuner_overview.md](../Architecture/UI/ui_v2_and_tuner_overview.md) | 《星月断章》UI v2（5 套 14 份 WBP）、`EscapeUIStyleTokens`、`EscapeGameEditor` Builder（`MakeNineSlice2xBox` 与 9-Slice 防护）及 `F6` 原生 Slate 实时调优台 |
| [altus_plateau_level_and_gameplay_loop.md](../Architecture/World/altus_plateau_level_and_gameplay_loop.md) | `L_AltusPlateau` 空间拓扑、阶段 A VSM 静态缓存/单实例风场/PCG 性能闭环（`256ms → 13.8ms`）与阶段 B 完整玩法闭环 |

### 2. 刷新既有架构、演进史、参考指南与全套索引（18 份）
- **核心架构与项目记忆**：同步 [architecture.md](../AI_Memory/architecture.md) 与 [combat_runtime_overview.md](../Architecture/Combat/combat_runtime_overview.md) 至 `2026-12-11`（补齐多部位判定、Boss 韧性、`F` 键独占处决、倒地 Section 升序校验、亚坛关卡与阶段 B 闭环）；全面重写升级 [dialogue_system_overview.md](../Architecture/Dialogue/dialogue_system_overview.md)（多句线性播放、`6/7` 条件、`11/11` 效果、倒序回溯）与 [GAS 导读（README + 01~06）](../Architecture/GAS/README.md)（4 层 FSM、10 维属性公式、全部 9 项 GE、主动/被动双轨 Ability、`109/109` 测试与 `F6` 调优台）。
- **演进史、调试指南与历史审查表**：[project_technical_evolution.md](../History/project_technical_evolution.md) 补齐 `11-30`～`12-11` 时间概览与第 15～19 节；[combat_player_debug_hud.md](../Reference/Guides/combat_player_debug_hud.md) 移除已退役 `StateMachineComponent` 描述并交链 `F6` 调优台；[code_review_bugs.md](../AI_Memory/code_review_bugs.md) 保留 `2026-06-06` 原文并逐条补充 `2026-12-11` 已修复/随组件退役回溯状态。
- **索引与导航**：刷新 [Architecture/README.md](../Architecture/README.md)、[INDEX.md](../INDEX.md)（补齐原漏录的 4 份既有文档及 5 份新建架构文档）、[Docs/README.md](../README.md)、[AI_Memory/README.md](../AI_Memory/README.md) 与 [Reference/README.md](../Reference/README.md)。

---

## 二、主干合并、工作区整理与分支/Stash 清理留痕台账

### 1. 主干合入、推送与工作区处理
- **工作区资产处理（按用户确认执行）**：
  - `git restore` 回退 3 份未提交的 `2026-12-10` 材质修改：`Content/AltusBossArena/Materials/M_Altus_FoliageStatic.uasset`、`Content/AltusBossArena/Materials/M_Altus_OpaqueMaster.uasset`、`Content/AltusBossArena/03_Flowers_Vines_Foliage/SM_Altus_Flower_ErdtreeFlower_AEG099_680/Materials/MI_Surface_AET005_084_A.uasset`；
  - 保留未跟踪练习地图 `Content/Maps/L_TerrainPractice.umap`（不删除也不入库）。
- **主干合并与远端同步**：
  - `refactor/wave2-full-integration`（`1b358d3`）以 `--no-ff` 无冲突合并入 `main`（`6518a0e`），`git diff --stat refactor/wave2-full-integration..main` 为空；
  - `git push origin main` 成功将 `a25e3f2..6518a0e` 及 `1143/1143` 个 Git LFS 对象（`926 MB`）推送至 `https://github.com/Misuzu0010/EscapeGame.git`。

### 2. 已清理分支与 Stash 留痕清单（便于日后追溯）

| 类型 | 名称 | 清理范围 | 清理前最终 SHA / 记录 | 清理依据 |
| --- | --- | --- | --- | --- |
| 分支（已合并） | `Advanced-Combat-System` | 本地（`-d`） | `e77fa67` | 已完整合入 `main` |
| 分支（已合并） | `Mission-and-Dialogue-System` | 本地（`-d`）+ 远端 | 本地 `57403a6` / 远端 `d8017fc` | 已完整合入 `main` |
| 分支（已合并） | `feature/codex/combat-demo-plan` | 本地（`-d`） | `7f6c38d` | 已完整合入 `main` |
| 分支（已合并） | `refactor/baseline-2026-11-27` | 本地（`-d`） | `df7c0bd` | 已完整合入 `main` |
| 分支（已合并） | `refactor/wave1-core-integration` | 本地（`-d`） | `452dc52` | 已完整合入 `main` |
| 分支（已合并） | `upgrade-to-5.7` | 本地（`-d`）+ 远端 | 本地 `ce42d52` / 远端 `85f00e9` | 已完整合入 `main` |
| 分支（已合并） | `refactor/wave2-full-integration` | 本地（`-d`）+ 远端 | 本地 `1b358d3` / 远端 `1397e1b` | 已完整合入 `main`（`6518a0e`） |
| 分支（废弃未合并） | `codex/weapon-importer-tool` | 本地（`-D`）+ 远端 | `31392ad`（`2026-06-15`） | 早期旧战斗组件原型，已被后续架构完全替代 |
| 分支（废弃未合并） | `copilot/implement-character-state-machine` | 远端 | `ead393a`（`2025-12-03`） | 建库初期 Copilot 废弃草稿，从未合入 |
| 旧 Stash | `stash@{0}` | 本地 `stash clear` | `WIP on Advanced-Combat-System: f0744b4`（7 文件） | 半年前旧重构前废弃暂存 |
| 旧 Stash | `stash@{1}` | 本地 `stash clear` | `WIP on main: 31392ad`（已退役 `EscapeCombatComponent.h` 1 行） | 半年前旧组件废弃暂存 |

清理并 `git fetch --prune origin` 后，本地与远端均仅保留同步的 **`main`** / **`origin/main`**。

---

## 三、问题、原因与纠正

1. **`git branch -d` 拒绝删除已合入 `main` 的 `Mission-and-Dialogue-System` 与 `upgrade-to-5.7`**
   - **原因**：Git 安全删除 `-d` 在分支配置了上游跟踪分支（`origin/*`）时会额外检查该分支是否已合并到其上游；这两个旧本地分支领先旧远端上游提交，因此虽已合入 `HEAD` 仍被 `-d` 拦截。
   - **纠正**：先将 `main` 推上远端并执行 `git push origin --delete Mission-and-Dialogue-System upgrade-to-5.7` + `git fetch --prune origin` 清除失效上游，再用安全 `-d` 零风险删除，无需滥用 `-D`。
2. **首次推送 `origin/main` 耗时约 6 分钟且非交互日志无实时进度**
   - **原因**：自 `a25e3f2` 以来新增了亚坛高原与葛孚亚等 `1,143` 个 Git LFS 二进制资产（合计 `926 MB`），且 `git-lfs` 在重定向日志模式下缓冲进度输出直至结束。
   - **纠正**：确认 `git-lfs` 进程 CPU 正常活跃后耐心等待完成，全部 `1143/1143` LFS 对象以 `2.8 MB/s` 完整上传无丢包。

---

## 四、下一步

基于当前干净且与远端同步的 `main` 基线，按既定双线方案开启隔离开发：
1. **建立双隔离 Worktree（复用 2026-12-08 分离式本地插件 Junction 方案）**：
   - 渲染与特效工作树（如 `wt-render-vfx`）：聚焦战斗刀光/命中/弹反/破势/Boss 风暴特效（统一走 GAS `GameplayCue` + 局部时间缩放顿帧 + Tag 驱动动态材质）、尤诺与写实亚坛光影融合及基础音效；
   - 网络同步工作树（如 `wt-networking`）：聚焦 GAS 复制/预测、4 层 FSM 权限分离与双人共斗 Boss 最小联机闭环（尽量在 C++ 设网络默认值，避免与渲染树争抢 `.uasset`）。
2. **保持单编辑器运行纪律**：同一时刻只打开当前调试工作树的 `UnrealEditor.exe`，避免 Lumen + VSM 撑爆显存或引发插件 DLL 锁冲突。
