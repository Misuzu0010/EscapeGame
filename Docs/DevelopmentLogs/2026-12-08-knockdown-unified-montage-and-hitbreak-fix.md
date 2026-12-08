# 2026-12-08：倒地（BreakDown / KnockDown）三段整合蒙太奇重构与破势（HitBreak）状态机边界修复

> **记录起始日期**：2026-12-08 · **日志回填日期**：2026-12-08  
> **基准分支**：`refactor/wave2-full-integration`  
> **导航**：[返回开发日志索引](README.md) · [2026-11-27 四层状态机重构](2026-11-27.md) · [受击与倒地设计规格](../Designs/Combat/2026-10-22-animation-notify-and-reaction-state-design.md) · [项目架构记忆](../AI_Memory/architecture.md) · [完整文档索引](../INDEX.md)

本专题记录角色状态机中 `BreakDown`（架势清零 / `KnockDown`）与 `HitBreak`（破势）的转换排查、根因定位、三段整合倒地蒙太奇方案落地及边界缺陷修复。

**验证范围与边界声明**：
- **源码与编译**：首轮运行时改动通过独立游戏目标 `EscapeGame Win64 Development`（`EscapeGame.exe`，`91.56s`，`0` 错误）；补齐惰性架势基线修复后完成编辑器目标冷编译 `Tools/build/Build-Cold.ps1`（`EscapeGameEditor Win64 Development`，`25.64s`，`0` 错误 `0` 警告）。最终一次小改后**尚未**重新编译独立游戏目标 `EscapeGame.exe`。
- **资产构建与回读**：通过 `UnrealEditor-Cmd.exe -run=pythonscript -NullRHI` 执行 [build_yuno_knockdown_montage.py](../../Tools/Editor/build_yuno_knockdown_montage.py)，创建并落盘 `/Game/ThirdPerson/AnimationAsset/Montages/Knock_Down/AM_KnockDown`（总长 `3.733s`、`DefaultSlot` 三段串联、3 个 Section），装配至 `/Game/ThirdPerson/Blueprints/BP_Yuno` 的 `StateMachineComp->KnockDownMontage`，完成蓝图编译、CDO 回读校验与保存；原有 5 份旧 `AS_Knock_Down_*_Seq_Montage.uasset` 保持只读未改。
- **无头自动化测试（`-NullRHI`）**：`EscapeGame.Combat.FSM + EscapeGame.GAS + EscapeGame.Editor.KnockDownMontageBuilder` 共 **`19/19` 全部通过（`0` 失败）**，含新增的 `EscapeGame.Combat.FSM.UnifiedKnockDownAndHitBreakBoundary` 与 `EscapeGame.Editor.KnockDownMontageBuilder.SectionsAndLinks`。
- **待验收边界**：编辑器 PIE 下开启 Animation Insights 实机核验混合权重波形（确认两个 `AS_Idle_Seq` 尖峰完全消失）留待人工运行验收。

---

## 10:19 - 根因诊断：排除 `MainLocomotion::Stunned` 冲突，定位 `Idle` 尖峰真因

### 目标与现象
- PIE 实测 Animation Insights 混合权重曲线显示，角色架势清零进入倒地时出现异常波形：
  - `AS_Knock_Down_Start_Seq` → **`AS_Idle_Seq` 三角峰** → `AS_Knock_Down_Loop_Seq` → **`AS_Idle_Seq` 三角峰** → `AS_Knock_Down_Loop_Seq` → `AS_Knock_Down_End_Seq` → `AS_Idle_Seq`。
- 同步排查是否由 `ABP_Final_Samurai` 中 `MainLocomotion::Stunned` 状态与 `HitBreak` 代码判定冲突引起。

### 排查结论与证据
1. **排除 `MainLocomotion::Stunned` 与 `HitBreak` 冲突**：
   - Animation Insights 暴露出的底层动画为 `AS_Idle_Seq`，而非 `MainLocomotion::Stunned` 播放的 `AS_Block_Hit_Break_Seq`。
   - [CharacterAnimInstance.cpp](../../Source/EscapeGame/Character/Animation/CharacterAnimInstance.cpp) 仅在 `StateMachineComp->IsState(ECharacterState::Stunned)` 时置位 `bIsStunned`。`StateMachineComponent::RequestDamageReaction()` 在进入 `HitBreak` 与 `KnockDown` 调用 `Arbiter->EnterPassiveReactionState(...)` 时均传入 `bSyncMirrorState = false`，将自身镜像保持在 `HitReact` / `KnockDown`，因此 `bIsStunned` 始终为 `false`，`MainLocomotion` 停留在 `Idle`。
2. **两次 `AS_Idle_Seq` 尖峰的真正根因（代码 + 资产叠加）**：
   - **Start → Loop 闪回 `Idle`**：原 `StartKnockDown()` 绑定 `Montage_SetEndDelegate`（`OnMontageEnded`），而 `AS_Knock_Down_Start_Seq_Montage`（`1.00s`）处于 UE 默认 `BlendIn=0.25s / BlendOut=0.25s / bEnableAutoBlendOut=true / BlendOutTriggerTime=-1`。在 `0.75s ~ 1.00s` 自动混出回底层 `Idle` 后，`OnMontageEnded` 才在 `1.00s` 触发起播 `Loop`（再 `0.25s` 混入），形成首个 `AS_Idle_Seq` 尖峰。
   - **Loop → Loop 闪回 `Idle`**：`AS_Knock_Down_Loop_Seq_Montage` 长度 `1.2667s < KnockDownLoopMinimumDuration(2.0s)`，且其 `Default` Section 的 `NextSectionName = None`（未自循环）并开启 `AutoBlendOut=true`，代码靠 `OnMontageEnded` 手动重播第二轮，在 `1.0167s ~ 1.2667s` 再次混出暴露 `Idle`。
   - **反证**：第二轮 `Loop → End` 由 `TryFinishKnockDownLoop()` 在同一帧 `StopAnimMontage(Loop)` + `PlayAnimMontage(End)` 直接交叉融合，因此波形中该处完全没有 `AS_Idle_Seq` 尖峰。
3. **顺带审计出的 4 处状态机隐患**：
   - `HitBreak` 阈值判定 `PreviousPosture > HitBreakThreshold` 存在边界漏判：若架势先恰好被打到阈值 `30`（不触发），再从 `30` 跌至 `10`，因 `30 > 30` 为假导致整轮架势耗尽都不触发 `HitBreak`。
   - `TryFinishKnockDownLoop()` 缺少阶段防重入守卫（未区分 `Ending` 阶段）。
   - 空中大受击链 `StartAirLargeHitChain` / `OnAirLargeHitMontageEnded` 存在同类 `OnMontageEnded` 切段暴露底层 `Idle` 的隐患。
   - `HitBreak` 在 `Arbiter` 侧为 `EMasterCombatState::Stunned`、在 `StateMachineComponent` 侧为 `ECharacterState::HitReact`，需保持 `bSyncMirrorState = false` 契约防止误触发 `MainLocomotion::Stunned`（后续 Phase 3 清理 `MainLocomotion::Stunned` 后可彻底收口）。

---

## 10:35 - 方案 2 落地：单 Montage 三段 Section 整合与资产自动装配

### 已完成内容与修改文件

1. **运行时倒地与受击状态机升级**
   - [StateMachineComponent.h](../../Source/EscapeGame/Character/Components/StateMachineComponent.h) / [StateMachineComponent.cpp](../../Source/EscapeGame/Character/Components/StateMachineComponent.cpp)：
     - 新增统一属性 `KnockDownMontage`、`KnockDownStartSectionName`（`Start`）、`KnockDownLoopSectionName`（`Loop`）、`KnockDownEndSectionName`（`End`）、`bWaitLoopCycleBeforeKnockDownEnd`（默认 `true`）及蓝图查询接口 `HasValidUnifiedKnockDownMontage()`。
     - `StartKnockDown()` 优先走单 Montage 三段流程：从 `Start` 起播，运行时显式锁定 `Montage_SetNextSection(Start, Loop)` 与 `Montage_SetNextSection(Loop, Loop)`，按 `StartLength + max(2.0s, KnockDownLoopMinimumDuration)` 启动计时器。
     - 引入 `EKnockDownStage`（`Inactive / Start / Loop / Ending`）防重入守卫与统一 `RefreshComponentTickEnabled()`；`TryFinishKnockDownLoop()` 确认满足最短循环时长、角色着地且已离开 `Start` 后，默认执行 `Montage_SetNextSection(Loop, End)` 在 `Loop` 与 `End` 骨骼姿态逐帧一致的接缝处无缝衔接起身（`bWaitLoopCycleBeforeKnockDownEnd = false` 时可切换为 `Montage_JumpToSection(End)` 立即跳转）。
     - 保留旧三段独立 Montage 作为兼容回退，并将旧倒地路径与 `AirLargeHitChain` 的 `ToAir / FloorLoop` 同步改为绑定 `Montage_SetBlendingOutDelegate`（`OnKnockDownMontageBlendingOut` / `OnAirLargeHitMontageBlendingOut`）实现交叉融合。
     - 修复 `HitBreak` 边界判定为 `CurrentPosture < HitBreakThreshold && PreviousPosture >= HitBreakThreshold && !bHitBreakTriggered`。
   - [CombatPlayerDebugWidget.cpp](../../Source/EscapeGame/Combat/Debug/CombatPlayerDebugWidget.cpp)：调试 HUD 新增整合倒地蒙太奇状态显示。

2. **原生编辑器构建器与资产装配**
   - 新增 [KnockDownMontageBuilderLibrary.h](../../Source/EscapeGameEditor/Public/KnockDownMontageBuilderLibrary.h) / [KnockDownMontageBuilderLibrary.cpp](../../Source/EscapeGameEditor/Private/KnockDownMontageBuilderLibrary.cpp)：提供 `ConfigureUnifiedKnockDownMontage`、`CreateOrUpdateUnifiedKnockDownMontage` 与 `BuildAndWireYunoKnockDownMontage`。
   - 新增 [build_yuno_knockdown_montage.py](../../Tools/Editor/build_yuno_knockdown_montage.py)：无头/编辑器 Python 一键执行入口。
   - 生成并落盘资产 `Content/ThirdPerson/AnimationAsset/Montages/Knock_Down/AM_KnockDown.uasset`（`DefaultSlot` 依次串联 `AS_Knock_Down_Start_Seq` `1.000s`、`AS_Knock_Down_Loop_Seq` `1.267s`、`AS_Knock_Down_End_Seq` `1.467s`，总长 `3.733s`，`Start→Loop`、`Loop→Loop`、`End→None`，`BlendIn=0.20s`、`BlendOut=0.25s`、`bEnableAutoBlendOut=true`，预览网格 `SK_尤诺`）。
   - 更新、编译并保存 `Content/ThirdPerson/Blueprints/BP_Yuno.uasset`（`StateMachineComp->KnockDownMontage = AM_KnockDown`）。

3. **自动化回归测试**
   - [EscapeActionFSMTest.cpp](../../Source/EscapeGame/Tests/EscapeActionFSMTest.cpp)：新增 `EscapeGame.Combat.FSM.UnifiedKnockDownAndHitBreakBoundary`。
   - 新增 [KnockDownMontageBuilderLibraryTest.cpp](../../Source/EscapeGameEditor/Private/Tests/KnockDownMontageBuilderLibraryTest.cpp)：新增 `EscapeGame.Editor.KnockDownMontageBuilder.SectionsAndLinks`。

---

## 10:45 - 问题、原因与纠正

1. **UHT 拒绝 `UFUNCTION` 中 `FName(...)` 默认参数**
   - **原因**：`ConfigureUnifiedKnockDownMontage` 初始签名写了 `FName SlotName = FName(TEXT("DefaultSlot"))`，UHT 仅接受 `NAME_None` 作为 `FName` 函数默认实参。
   - **纠正**：改为 `FName SlotName = NAME_None`，在函数体内兜底解析为 `DefaultSlot`。
2. **新增自动化测试暴露出 `BindPostureChangeDelegate()` 惰性绑定基线缺陷**
   - **现象**：首次跑 `UnifiedKnockDownAndHitBreakBoundary` 时，前两段 `HitBreak` 边界断言通过，但第三段 `10 → 0` 触发 `KnockDown` 失败。
   - **根因**：当角色在 `BeginPlay` 时因初始化顺序或开关延后尚未绑定架势委托，首次受击进入 `RequestDamageReaction()` 才惰性调用 `BindPostureChangeDelegate()`；此时 `Attributes->GetPosture()` 已经是**扣减后的值**（如首击从 `100` 打到 `30` 或 `0`），导致 `bKnockDownArmed = CurrentPosture > KnockDownRearmThreshold` 被误初始化为 `false`（且直接跌破阈值时 `bHitBreakTriggered` 也会被误置 `true`）。
   - **纠正**：将 `BindPostureChangeDelegate(float InitialPostureOverride = -1.f)` 改为支持传入受击前基线，在 `RequestDamageReaction()` 中传入 `PreviousPosture` 初始化 `bHitBreakTriggered` 与 `bKnockDownArmed`；重编 `EscapeGameEditor` 后全套测试一次通过。

---

## 验证结果与下一步

| 验证项 | 命令 / 范围 | 结果 |
| --- | --- | --- |
| **独立游戏目标编译（修复惰性基线前）** | `Build.bat EscapeGame Win64 Development` | 退出码 `0`（`91.56s`，`0` 错误） |
| **编辑器目标冷编译（最终版）** | `Tools/build/Build-Cold.ps1`（`EscapeGameEditor Win64 Development`） | 退出码 `0`（`25.64s`，`0` 错误 `0` 警告） |
| **整合蒙太奇构建与蓝图装配** | `UnrealEditor-Cmd.exe -run=pythonscript -script=Tools/Editor/build_yuno_knockdown_montage.py -NullRHI` | 退出码 `0`（`AM_KnockDown.uasset` `3.733s` / 3 Sections 已落盘；`BP_Yuno` 编译保存并回读通过） |
| **无头自动化测试（`-NullRHI`）** | `EscapeGame.Combat.FSM + EscapeGame.GAS + EscapeGame.Editor.KnockDownMontageBuilder` | **`19/19` 通过、`0` 失败**（FSM `11/11`、GAS `7/7`、Editor Builder `1/1`） |

### 下一步
- 打开 Unreal Editor 在 `BattleScene` 进入 PIE 并挂载 Animation Insights，实机核验倒地全流程波形无 `AS_Idle_Seq` 尖峰。
- 后续按需评估普通受击 `HitReactionDuration(0.20s)` 与 `AS_Hit_Large_F_Seq_Montage` 默认 `BlendIn(0.25s)` 的时长匹配，以及 Phase 3 从 `ABP_Final_Samurai` 彻底移除冗余 `MainLocomotion::Stunned`。
