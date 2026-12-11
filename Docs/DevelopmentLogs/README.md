# 开发日志

合并项目根目录和原源码目录中的日志，并收录原计划目录中的审计、修复与恢复记录。按记录日期倒序查找。

日志保留当次问题、根因、证据和验证范围；跨日期的技术演变统一见[项目技术迭代过程](../History/project_technical_evolution.md)。重复的当前状态从本轮涉及的日志中移出，独特读数和报告路径仍留在原日志；历史构建通过不覆盖后来的修改。

[返回文档导航](../README.md)

## 2026-12

- [2026-12-11-docs-architecture-sync-and-repo-cleanup](2026-12-11-docs-architecture-sync-and-repo-cleanup.md)：2026-12-11：全量架构文档补全与同步、主干合入推送及废弃分支/Stash 归零清理
- [2026-12-11-altus-plateau-phase-b-gameplay-loop](2026-12-11-altus-plateau-phase-b-gameplay-loop.md)：2026-12-11：亚坛高原阶段 B 完整玩法闭环、Boss 倒地/处决根治与多句对话系统重构
- [2026-12-10-boss-godefroy-materials-textures-and-winding-fix](2026-12-10-boss-godefroy-materials-textures-and-winding-fix.md)：2026-12-10：「接肢」葛孚亚（c4750）贴图材质重构与全网格翻面绕序根治（2026-12-11 回填）
- [2026-12-10-altus-plateau-level-and-pcg-biome](2026-12-10-altus-plateau-level-and-pcg-biome.md)：2026-12-10：亚坛高原正式关卡 `/Game/Maps/L_AltusPlateau` 搭建、生态聚簇 PCG 与渲染性能闭环
- [2026-12-08-retire-statemachine-to-gas](2026-12-08-retire-statemachine-to-gas.md)：2026-12-08：退役旧 `UStateMachineComponent` / `UEscapeCombatComponent` 并将被动战斗反应全量迁移至 GAS（2026-12-10 回填）
- [2026-12-08-boss-multi-hitbox-posture-recovery-and-moveset](2026-12-08-boss-multi-hitbox-posture-recovery-and-moveset.md)：2026-12-08：Boss 多部位近战判定、破势/倒地恢复状态机闭环与葛孚亚（c4750）招式扩充
- [2026-12-08-knockdown-unified-montage-and-hitbreak-fix](2026-12-08-knockdown-unified-montage-and-hitbreak-fix.md)：2026-12-08：倒地（BreakDown / KnockDown）三段整合蒙太奇重构与破势（HitBreak）状态机边界修复
- [2026-12-07-camera-anticlip-and-runtime-property-tuner](2026-12-07-camera-anticlip-and-runtime-property-tuner.md)：2026-12-07 ~ 2026-12-08：第三人称摄像机防穿墙与近身锁定修复、通用实时参数调优台（F6）及三段式 GAS 数值重构
- [2026-12-07-boss-godefroy-ai-assets-and-targeting](2026-12-07-boss-godefroy-ai-assets-and-targeting.md)：2026-12-07：Boss 战术大脑、「接肢」葛孚亚（c4750）闭环装配与敌人出招朝向/RootMotion 追踪系统级修复（2026-12-08 回填）
- [2026-12-07-ui-v2-astral-elden-assembly](2026-12-07-ui-v2-astral-elden-assembly.md)：2026-12-07：《星月断章》UI v2 素材套件、5 套界面 14 个蓝图全量拼装与平面排版精修（2026-12-08 回填）

## 2026-11

- [2026-11-30](2026-11-30.md)：2026-11-30：仓库目录整理与主干合入、11 槽装备后端全链路扩展
- [2026-11-29](2026-11-29.md)：2026-11-29：双 Worktree 两波全域架构重构、战斗手感/翻滚与蒙太奇轨道统一、UI 拼接优化与后端接入收尾
- [2026-11-27](2026-11-27.md)：2026-11-27：参照《艾尔登法环》重构四层状态机、魂系输入与非战斗闭环（2026-11-29 回填）
- [2026-11-13](2026-11-13.md)：2026-11-13：角色属性迁移与编译错误复盘
- [2026-11-12-yuno-skirt-layers](2026-11-12-yuno-skirt-layers.md)：尤诺前后裙分层与腿部碰撞修正
- [2026-11-12-yuno-skirt-constraints](2026-11-12-yuno-skirt-constraints.md)：尤诺前裙衣片交错：结构约束修正
- [2026-11-12-yuno-skirt-collision](2026-11-12-yuno-skirt-collision.md)：尤诺裙摆与腿部碰撞首轮修正
- [2026-11-12-yuno-pelvis-collision](2026-11-12-yuno-pelvis-collision.md)：尤诺臀部覆盖缺口修正
- [2026-11-12-yuno-jump-smoothing](2026-11-12-yuno-jump-smoothing.md)：尤诺三段跳跃衔接调整
- [2026-11-12-yuno-jump-sequences-reconnect](2026-11-12-yuno-jump-sequences-reconnect.md)：恢复原始起跳与落地动作
- [2026-11-12-yuno-head-follow-body](2026-11-12-yuno-head-follow-body.md)：尤诺八向移动：头颈跟随身体的动画序列修正
- [2026-11-12-yuno-hair-baseline](2026-11-12-yuno-hair-baseline.md)：尤诺头发首轮修正
- [2026-11-12-yuno-direction-smoothing](2026-11-12-yuno-direction-smoothing.md)：尤诺移动换向平滑
- [2026-11-12-quest-ui-reassembly](2026-11-12-quest-ui-reassembly.md)：2026-11-12 任务界面素材清理与重装
- [2026-11-12-player-air-roll-jump](2026-11-12-player-air-roll-jump.md)：玩家跳劈、翻滚、跑跳接入（2026-11-12）
- [2026-11-12-normal-enemy-melee](2026-11-12-normal-enemy-melee.md)：普通近战小怪：源码与独立资产装配
- [2026-11-11-yuno-stop-foot-ik](2026-11-11-yuno-stop-foot-ik.md)：Yuno 跑停足部 IK：调研、实现与交付状态
- [2026-11-10-w-key-jump-fix](2026-11-10-w-key-jump-fix.md)：W 移动误播跳跃动画修复
- [2026-11-10-player-power-attack-input](2026-11-10-player-power-attack-input.md)：玩家重击长按输入与第四段轻击循环
- [2026-11-10-player-assets-migration](2026-11-10-player-assets-migration.md)：玩家资产迁移与旧太刀资源整理（2026-11-10）
- [2026-11-10-player-animation-checkpoint](2026-11-10-player-animation-checkpoint.md)：玩家战斗与动画阶段总结（2026-11-10）
- [2026-11-10-katana-retarget-recovery](2026-11-10-katana-retarget-recovery.md)：剑与剑鞘重定向修复：崩溃恢复记录
- [2026-11-10-jump-cancel-and-dodge-run](2026-11-10-jump-cancel-and-dodge-run.md)：跳跃取消后摇与闪避接跑（2026-11-10）
- [2026-11-09-player-melee-lifecycle-followup](2026-11-09-player-melee-lifecycle-followup.md)：玩家近战检测生命周期续接记录

## 2026-10

- [2026-10-23-animation-notify-montage-editor-audit](2026-10-23-animation-notify-montage-editor-audit.md)：Montage 与通知 Editor 审计记录

## 2026-09

- [2026-09-17](2026-09-17.md)：2026-09-17 开发日志

## 2026-08

- [2026-08-31](2026-08-31.md)：2026-08-31 开发日志
- [2026-08-30](2026-08-30.md)：2026-08-30 开发日志
- [2026-08-28](2026-08-28.md)：2026-08-28 开发日志

## 2026-07

- [2026-07-30](2026-07-30.md)：2026-07-30 开发日志
- [2026-07-28](2026-07-28.md)：2026-07-28 开发日志
- [2026-07-26](2026-07-26.md)：2026-07-26 开发日志
- [2026-07-14](2026-07-14.md)：2026-07-14 开发日志
- [2026-07-11](2026-07-11.md)：2026-07-11 开发日志
- [2026-07-02](2026-07-02.md)：2026-07-02 开发日志

## 2026-06

- [2026-06-29](2026-06-29.md)：2026-06-29 开发日志
- [2026-06-27](2026-06-27.md)：2026-06-27 开发日志

## 新日志怎么写

综合日志使用 `YYYY-MM-DD.md`；同一天的独立主题使用 `YYYY-MM-DD-主题.md`。同一主题后续进展优先追加到原文件，并标明实际更新日期。文件名是起始记录日期，不代表最后更新时间。

记录目标、原因、修改范围、问题与纠正、学到的内容、验证结果和下一步。明确区分“源码已写入”“编译成功”“资产已回读”和“运行验收通过”。

```md
## HH:mm - 阶段名称

### 目标与学习重点

### 已完成内容与修改文件

### 问题、原因与纠正

### 验证结果与边界

### 学到的内容与下一步
```
