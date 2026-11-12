# Advanced Combat Boss Demo Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** 将现有单敌人 Combat MVP 迁移到 GAS，并交付可重复的三阶段 Boss 战斗求职 Demo，包含玩家连招/重击/闪避/弹反/处决、架势状态、性能 Benchmark 和可视化调试工具。

**Architecture:** 角色只持有 ASC 并提供输入、锁定和动画上下文；GameplayAbility 承担动作执行，AttributeSet 承担生命/耐力/架势，GameplayEffect 承担数值变化，GameplayTag 承担状态与窗口。独立的 `CombatEncounterDirector` 管理固定波次、Boss 阶段和 Benchmark 模式；AIController/Behavior Tree 只做决策，不直接修改战斗属性。

**Tech Stack:** Unreal Engine 5.7、C++、Gameplay Ability System、GameplayTags、Enhanced Input、Behavior Tree、UMG、Niagara、Automation Test、UE Insights/Stat 命令。

---

## 当前进度审计（2026-09-17）

**进度口径：** `[x]` 仅表示当前分支源码或文档已满足该条目；`[ ]` 表示未完成，条目后的“部分完成”只说明已有代码基础。冷编译、Automation、PIE、资产装配和性能数据没有实际记录时，不因源码存在而视为完成。

**当前里程碑：** 主要 C++ 骨架已经写入，正在等待第一轮 UE 5.7 冷编译。尚不能声称 GAS 迁移可运行，也尚未进入旧路径删除阶段。

- Task 1-4：玩家侧 GAS 基础、数值入口、动画协议和五个 Ability 已形成源码闭环，但 ActorInfo 生命周期、耐力前置校验、部分能力规则、资产配置与运行验证未完成。
- Task 5：BossAttack 和 Behavior Tree 到 GAS 的桥接已存在；`AICharacter_1` 尚未接入 ASC/AttributeSet，敌人迁移仍是主要缺口。
- Task 6-7：有限锁定和三阶段 Director 已有基础实现；相机、分时波次、完整阶段参数和 PIE 闭环未完成。
- Task 8-9：Benchmark 与 Debug 只有最小数据层。Baseline/Optimized 尚未切换真实策略，WBP 和性能分项尚未验收。
- Task 10：未开始。旧 `EscapeCombatComponent`、`AttributeComponent` 等兼容路径仍然保留。

**验证状态：** 未执行 UE 5.7 冷编译，未运行新增 Automation Test，未完成 Montage/Input/Behavior Tree/WBP 资产装配，未执行完整三阶段 PIE，也未产生 10/30/50 Benchmark 实测数据。

**清单统计：** 当前严格完成 `13 / 82` 项（约 16%）。该比例包含编译、测试、资产和提交门槛，不能等同于 C++ 代码量；源码骨架覆盖度明显高于最终交付完成度。

---

## 0. 执行约束与基线

**现有基线：** `Combat/EscapeCombatComponent.*`、`Character/Components/AttributeComponent.*`、`Character/Components/StateMachineComponent.*` 和 `AI/AICharacter_1.*` 保留作为迁移参考。每个迁移阶段都必须能独立编译，旧 MVP 在删除前必须有可复现的对照场景。

**反射规则：** 新增或修改 `UCLASS`、`USTRUCT`、`UENUM`、`UFUNCTION`、`UPROPERTY`、模块依赖或 `.uproject` 插件后，关闭 Unreal Editor，由开发者执行 Development Editor Win64 冷编译；Agent 不调用 UE 编译。

**提交规则：** 每个任务通过静态检查和对应测试后单独提交；不回滚工作区中与本计划无关的用户改动。

## 1. 文件地图

**创建：**

- `Combat/GAS/EscapeAbilitySystemComponent.h/.cpp`：项目 ASC 子类，只放项目级激活、调试和初始化辅助。
- `Combat/GAS/EscapeAttributeSet.h/.cpp`：Health、MaxHealth、Stamina、MaxStamina、Posture、MaxPosture。
- `Combat/GAS/EscapeGameplayAbility.h/.cpp`：共享 Ability 基类和数据访问接口。
- `Combat/GAS/Abilities/EscapeLightComboAbility.h/.cpp`：四段轻攻击 Ability。
- `Combat/GAS/Abilities/EscapePowerAttackAbility.h/.cpp`：一次性 PowerAttackReady 消费。
- `Combat/GAS/Abilities/EscapeDodgeAbility.h/.cpp`：耐力消耗、取消和无敌标签。
- `Combat/GAS/Abilities/EscapeParryAbility.h/.cpp`：弹反窗口和成功结果。
- `Combat/GAS/Abilities/EscapeExecutionAbility.h/.cpp`：可处决目标校验和处决效果。
- `Combat/GAS/Abilities/EscapeBossAttackAbility.h/.cpp`：Boss 复用动作的攻击 Ability。
- `Combat/GAS/EscapeGameplayEffectTypes.h/.cpp`：项目伤害/架势/耐力 Effect 上下文和结果辅助。
- `Combat/Encounter/CombatEncounterDirector.h/.cpp`：阶段、波次、Boss 转阶段和 Benchmark 状态。
- `Combat/Encounter/CombatWaveData.h`：固定波次与负载配置结构。
- `Combat/Debug/CombatDebugSubsystem.h/.cpp`：战斗事件和性能采样缓存。
- `Combat/Debug/CombatDebugWidget.h/.cpp`：UMG 调试面板。
- `Tests/EscapeGASCombatTest.cpp`：属性、资格、窗口和伤害规则测试。
- `Tests/CombatEncounterDirectorTest.cpp`：波次和阶段切换测试。

**修改：**

- `EscapeGame.uproject`：启用 `GameplayAbilities`、`GameplayTasks`。
- `EscapeGame.Build.cs`：增加 `GameplayAbilities`、`GameplayTasks` 依赖。
- `Character/EscapeGameCharacter.h/.cpp`：持有 ASC、AttributeSet、技能输入绑定和锁定入口。
- `AI/AICharacter_1.h/.cpp`：接入 ASC/AttributeSet，保留 AI 决策入口。
- `Core/EscapeGameplayTags.h/.cpp`：补充 Ability、Window、Defense、Posture、Execution、Boss Phase 标签。
- `Character/Animation/CharacterAnimData.h`：仅在数据仍被复用时补充技能/窗口配置，不再把执行逻辑放入 DataAsset。
- `Docs/DevelopmentLogs/2026-08-31.md`：记录每个可验收切片和开发者冷编译结果。

## 2. Task 1：启用 GAS 并建立最小 ASC/AttributeSet

**Files:** 修改 `.uproject`、`EscapeGame.Build.cs`；创建 `Combat/GAS/EscapeAbilitySystemComponent.*`、`Combat/GAS/EscapeAttributeSet.*`；修改玩家和基础敌人头/源文件。

- [x] 在 `.uproject` 中启用 `GameplayAbilities`；`GameplayTasks` 作为模块依赖接入，保持已有插件不变。
- [x] 在 `Build.cs` 的公共依赖中加入 `GameplayAbilities`、`GameplayTasks`，不删除现有 `GameplayTags`。
- [ ] 创建 ASC 子类，默认构造时允许 Ability 激活日志，但不在 Tick 中轮询。**部分完成：** ASC 已关闭 Tick，并提供 Effect、窗口、输入缓存和目标传递辅助入口；没有独立的 Ability 激活日志配置。
- [x] 创建 AttributeSet，定义六个 `FGameplayAttributeData` 属性并提供访问器；字段已补充中文注释。
- [ ] 在角色构造函数创建 ASC 和 AttributeSet，使用 `BeginPlay` 初始化 `Health=MaxHealth`、`Stamina=MaxStamina`、`Posture=MaxPosture`。**部分完成：** 玩家已创建 ASC/AttributeSet；默认值目前由 AttributeSet 构造函数直接设为 100，并非从 Max 属性初始化。
- [ ] 在 `AICharacter_1` 接入同一 ASC/AttributeSet，旧 `UAttributeComponent` 暂时只读对照，不允许两套组件同时写 Health。**尚未实现：** 当前 `AICharacter_1.*` 没有 GAS 接入。
- [ ] 增加 `InitAbilityActorInfo`，在角色 `PossessedBy` 和本地 `BeginPlay` 路径分别初始化 Owner/Avatar。**部分完成：** 当前只在玩家 `BeginPlay` 调用项目封装入口，没有 `PossessedBy` 路径。
- [ ] 添加 `EscapeGASCombatTest` 的最小测试：创建测试 ASC/AttributeSet，验证初始属性和属性句柄存在。**部分完成：** 已验证 AttributeSet 默认值和无效 Effect 输入，尚未显式验证全部属性句柄。
- [ ] 开发者关闭 Editor 后执行冷编译；预期 `EscapeGame` Runtime 和 Editor Target 均通过。
- [ ] 提交：`feat: add gas ability system and combat attributes`。**说明：** 已有多个相关源码提交，但本任务的冷编译与敌人接入验收尚未完成。

## 3. Task 2：迁移标签和基础 GameplayEffect

**Files:** 修改 `Core/EscapeGameplayTags.*`；创建 `Combat/GAS/EscapeGameplayEffectTypes.*`、Health/Stamina/Posture Effect 类；扩展测试。

- [ ] 增加以下标签并保持命名稳定：`State.Dead`、`State.Stunned`、`State.Dodging`、`State.Parrying`、`State.SuperArmor`、`State.Executable`、`Window.DodgeIFrame`、`Window.Parry`、`Window.Combo`、`Window.DodgeCancel`、`Combat.PowerAttackReady`、`Boss.Phase.1/2`。**部分完成：** 所需语义基本已有，但实际命名采用 `Action.State.*`、`State.Status.*`、`Window.Combat.*`、`Boss.Phase.2/3`，且没有 `Boss.Phase.1`。
- [ ] 定义 Instant Health Damage、Instant Posture Damage、Instant Stamina Cost 三类 Effect 资产/类的边界；数值通过 Spec SetByCaller 传入，不在 Effect 类中硬编码攻击伤害。**实现偏差：** 当前使用一个统一 Instant Combat Effect 与 ExecutionCalculation 处理三种数值，没有拆分三类 Effect 边界。
- [ ] 在 ASC 辅助函数中实现 `ApplyDamageSpec(TargetASC, Damage, PostureDamage, Context)`，目标无效、伤害非正或 Target 无 ASC 时记录 Warning 并返回未应用结果。**部分完成：** 已有 `ApplyCombatEffectToTarget` 校验 Target ASC、收敛负数并拒绝空 Effect，但不接收外部 Context，也不返回详细应用结果。
- [x] AttributeSet 在写入边界和 Effect 执行后 Clamp 数值，广播 Health/Stamina，并派生死亡请求与 `State.Status.Executable`。
- [ ] 添加测试覆盖：Health 伤害、Posture 伤害、耐力消耗、无敌标签存在时伤害拒绝、Posture 归零产生 `State.Executable`。
- [ ] 冷编译并运行 `EscapeGame.GAS.*` Automation 测试；预期所有新增断言通过。
- [ ] 提交：`feat: add gas damage posture and defense effects`。**说明：** 源码已有拆分提交，但测试和冷编译验收尚未完成。

## 4. Task 3：建立动画窗口协议

**Files:** 创建 `Combat/Animation/ANS_CombatWindow.*`、`AN_CombatTrace.*`；修改 `Character/Animation/CharacterAnimData.h`；创建窗口测试辅助。

- [ ] 定义窗口类型枚举：Combo、DodgeCancel、DodgeIFrame、Parry、AttackTrace、Execution。**实现偏差：** 当前没有枚举，直接使用稳定 GameplayTag 表达窗口类型。
- [x] `AnimNotifyState` 进入时向 ASC 广播窗口开始，退出时广播窗口结束；Notify 不直接扣血、不直接切换 Boss 阶段。
- [ ] Trace Notify 只在 AttackTrace 窗口内调用 ASC/Ability 的命中入口，并由 Ability 维护同一动作的命中去重集合。**部分完成：** Notify 只转发请求，LightCombo 有单动作去重；不同 Ability 对 AttackTrace 窗口的门禁尚未完全统一。
- [ ] 所有窗口进入/退出都验证 Avatar 和 Ability 是否有效；失效时安全返回并输出上下文日志。**部分完成：** 已验证 WindowTag，并对缺失 Mesh Owner/ASC 安全返回；只有无效 WindowTag 会记录日志，没有完整 Avatar/Ability 上下文日志。
- [ ] 为窗口增加 `Duration`, `bAllowMovement`, `bAllowRotation` 配置，注明动画速率变化时以 Notify 时间为准。
- [ ] 添加静态契约测试，验证窗口类型和 GameplayTag 映射完整，不允许出现未映射窗口。**部分完成：** 已有核心 GameplayTag 有效性测试，没有窗口枚举到 Tag 的完整映射测试。
- [ ] 冷编译；开发者在一个现有 Montage 上手动放置窗口 Notify，记录编辑器检查点。
- [ ] 提交：`feat: add montage combat window protocol`。**说明：** 协议源码已有提交，Montage 装配与冷编译门槛未通过。

## 5. Task 4：迁移玩家基础能力

**Files:** 创建五个 Ability 文件；修改玩家角色输入和初始化；保留旧 CombatComponent 只作为禁用对照。

- [ ] `LightComboAbility` 使用一个 Ability 实例维护当前段数和输入缓存；段 1-4 从统一数据定义取 Montage、倍率、架势伤害和 NextTag。**部分完成：** 已使用 InstancedPerActor、段索引和输入缓存，并从 CharacterAnimData 读取 Montage/数值；段关系仍由固定 Tag 数组表达，没有 NextTag 链。
- [x] 第 4 段确认一次有效生命伤害后，在玩家 ASC 授予 `Combat.PowerAttackReady`；击杀同样满足条件。
- [ ] `PowerAttackAbility` 激活前检查 Ready Tag、合法活体目标、距离和角度；激活开始立即移除 Ready Tag，失败不消费。**部分完成：** Ready、接口、距离、角度和延迟消费已实现；Ability 内没有独立检查目标 Dead Tag，依赖锁定组件的低频清理。
- [x] Ready Tag 使用 Loose Tag 与过期计时器；超时自动移除，不自动释放，也不阻塞下一轮 Combo。
- [ ] `DodgeAbility` 检查 Stamina，提交消耗后授予 `State.Dodging` 和 `Window.DodgeIFrame`；攻击仅在 `Window.DodgeCancel` 时允许取消。**部分完成：** DodgeCancel、耐力 Effect 和 Notify 驱动的 IFrame 已实现；尚未检查“当前耐力是否足够”，低耐力仍可能被 Clamp 后激活。
- [ ] `ParryAbility` 检查 Stamina 或冷却配置，授予 `State.Parrying`；收到命中事件时按攻击上下文判定成功，成功应用高额 Posture Effect，失败进入后摇。**部分完成：** Parry 窗口、攻击拦截和 PostureDamage 已实现；耐力/冷却、攻击上下文分类和失败后摇规则未完成。
- [ ] `ExecutionAbility` 只接受带 `State.Executable` 的目标，校验距离、角度、目标存活和双方 Montage 条件，成功后应用处决伤害并清理 Executable。**部分完成：** 已检查 Executable、距离、角度并应用伤害；双方 Montage/对位与完整存活条件尚未形成闭环。
- [x] 玩家战斗输入改为按 GameplayTag 激活 Ability；旧 CombatComponent 仍保留为兼容路径，但不再接收玩家轻攻击输入绑定。
- [ ] 增加测试：PowerAttack 资格授予/消费/超时；DodgeCancel 窗口前后激活结果；IFrame 拒绝伤害；Parry 成功/失败；Execution 合法性。
- [ ] 冷编译并在 PIE 手动验收：4 段连招、击杀后 Ready、换目标 PowerAttack、闪避无敌、弹反削架势、处决。
- [ ] 提交：`feat: migrate player combat abilities to gas`。**说明：** 五个 Ability 与修复已有多个源码提交，完整测试与 PIE 验收未完成。

## 6. Task 5：迁移敌人受击与基础 Boss Ability

**Files:** 修改 `AI/AICharacter_1.*`；创建 `Combat/GAS/Abilities/EscapeBossAttack.*`；修改 AI Controller/Behavior Tree 任务文件（若当前存在）。

- [ ] 删除敌人 Health 写入旧 `UAttributeComponent` 的路径，统一通过 AttributeSet 和 GameplayEffect 改变 Health/Posture。
- [ ] 受击结果按普通命中、硬直、失衡、击杀分类；轻攻击硬直采用递减抗性，Boss 默认加入 `State.SuperArmor` 防止普通硬直锁。
- [ ] AI 受击后只更新目标和行为状态，不在角色类直接实现攻击决策。
- [ ] Boss Ability 复用玩家已有 Montage，通过数据参数改变 PlayRate、范围、伤害、PostureDamage 和前摇。**部分完成：** Montage、PlayRate、Damage、PostureDamage 可配置；范围仍有硬编码，前摇没有独立参数。
- [ ] 基础 Boss 可使用近战连击、PowerAttack 风格重击和突进；不要新增远程、召唤或部位破坏。
- [ ] 添加测试：普通敌人硬直递减、Boss SuperArmor、死亡后禁止新 Ability、受击目标更新。
- [ ] 冷编译并 PIE 验收敌人受击、失衡、死亡和 Boss 基础攻击。
- [ ] 提交：`feat: migrate enemy damage and boss melee abilities`。**说明：** BossAttack 与 BT GAS 桥接已有提交，但基础敌人 GAS 迁移尚未开始。

## 7. Task 6：锁定与战斗相机最小闭环

**Files:** 创建 `Combat/Targeting/CombatTargetingComponent.*`；修改玩家角色和 PlayerController；必要时新增锁定调试绘制。

- [x] 目标筛选只接受实现伤害接口、拥有项目 ASC、未带死亡 Tag 且在最大距离内的 Actor。
- [ ] 初次锁定按镜头方向夹角优先，夹角相同按距离优先；持续锁定允许有限镜头旋转，不强制视角完全跟随。**部分完成：** 已实现镜头夹角加距离评分；有限镜头旋转/相机行为尚未实现。
- [ ] 锁定期间角色平滑朝向目标；移动输入转换为目标相对空间，前后左右对应目标空间方向。**部分完成：** 移动输入已转换为目标相对空间，没有平滑朝向逻辑。
- [ ] 目标死亡、失效、超过距离或遮挡持续超时自动解除；左右输入切换到屏幕方向最近的有效目标。**部分完成：** 自动解除条件已实现；左右切换基于当前目标的局部左右平面，并非严格的屏幕空间排序。
- [ ] 添加自动化可测的纯函数：候选筛选、夹角排序、遮挡超时和解除条件。
- [ ] PIE 验收锁定、攻击朝向、四方向闪避和目标切换；记录相机辅助参数。
- [ ] 提交：`feat: add limited hard lock targeting`。**说明：** 锁定组件源码已有提交，纯函数测试和 PIE 验收未完成。

## 8. Task 7：CombatEncounterDirector 与三阶段流程

**Files:** 创建 `Combat/Encounter/CombatWaveData.h`、`CombatEncounterDirector.*`；创建阶段测试。

- [x] 定义 `ECombatEncounterPhase`：Phase1_Waves、Phase2_Boss、Phase3_BossEnraged、Completed。
- [ ] 定义固定波次数据：敌人类、出生 Transform、数量、间隔、特效预算、AI 更新模式、清场条件。**部分完成：** 已有敌人类、Transform、数量、预留间隔与 VFX 标记；间隔未消费，特效预算、AI 模式和显式清场条件缺失。
- [ ] Director 只负责生成、波次完成检测、Boss 生成、阶段事件和重置；不直接修改 Ability 或 Attribute。**实现偏差：** 当前 Director 会直接增删 Boss 阶段/无敌/霸体 Tag，并直接授予阶段三 Ability。
- [x] Phase 1 的源码流程会在全部配置波次清空后生成 Boss 并进入 Phase 2。
- [ ] Boss Health <= 60% 且尚未转阶段时，Director 请求一次 PhaseTransition；Boss 过渡期间授予免伤 Tag、停止普通行为，完成后切换 Ability 集合、行为树分支、攻击间隔、范围和架势抗性。**部分完成：** 单次阈值、Brain 暂停、停止移动、临时无敌/霸体、阶段 Tag、黑板键和追加 Ability 已实现；攻击间隔、范围与架势抗性切换未实现。
- [ ] Phase 3 继续复用玩家动作，使用不同参数和动作顺序体现变化。**部分完成：** 可配置追加 Ability 集合存在，实际动作资产、参数差异和行为树顺序尚未装配。
- [ ] 添加测试：波次顺序、清场条件、Boss 60% 单次触发、转阶段期间伤害拒绝、重置后状态恢复。
- [ ] PIE 验收完整 Phase1 -> Phase2 -> Phase3 -> Completed 闭环。
- [ ] 提交：`feat: add three phase combat encounter director`。**说明：** Director 源码已有提交，阶段行为测试与完整 PIE 未完成。

## 9. Task 8：BenchmarkMode 与优化对照

**Files:** 扩展 `CombatEncounterDirector.*`；创建 `Combat/Benchmark/CombatBenchmarkProfile.*`、采样器和 CSV/JSON 输出辅助；添加文档日志。

- [ ] 定义 `DemoMode` 和 `BenchmarkMode`，Benchmark 固定地图、出生点、持续时间、波次、敌人数量和负载配置。**部分完成：** 有独立 BenchmarkComponent 和 Profile，没有 Demo/Benchmark 模式切换，也未连接固定 BattleScene 流程。
- [x] 提供 10、30、50 和 Custom 并发敌人数量档位。
- [ ] Baseline 与 Optimized 使用同一波次和运行时长，仅切换 AI 更新、远距离更新、Trace、特效和死亡对象策略。**尚未实现：** Variant 当前只写入结果标签，不切换任何运行策略。
- [ ] 采样平均 FPS、1% Low、Game/Render/GPU、AI/BehaviorTree、活跃敌人数、Tick 数、攻击 Trace 数、Niagara 粒子数、特效生成数、内存和死亡对象数。**部分完成：** 当前只采样平均 FPS、1% Low、平均帧时间、样本数和生成敌人数。
- [ ] 每次测试写入带时间戳、引擎版本、配置名和平台信息的结构化结果；不要只输出屏幕文本。**部分完成：** 已输出时间戳、Variant、敌人数、时长、采样间隔和帧率数据的 JSON；缺少引擎版本、平台和硬件信息。
- [ ] 使用 `stat unit`, `stat game`, `stat niagara`, `stat ai` 和 UE Insights 作为人工验证路径，Agent 不替开发者宣称硬件结果。
- [ ] 验收参考预算：1080p/60 FPS、总帧 <=16.67ms、Game Thread 约 <=8ms、GPU 约 <=12ms、AI 约 <=3ms。
- [ ] 提交：`feat: add repeatable combat benchmark mode`。**说明：** 最小 Benchmark 组件已有提交，模式对照和实测验收未完成。

## 10. Task 9：战斗与性能可视化调试工具

**Files:** 创建 `CombatDebugSubsystem.*`、`CombatDebugWidget.*`、必要的 UMG Blueprint 资产和 Debug Draw helper；添加工具测试。

- [ ] Subsystem 订阅战斗事件并缓存最近 N 条命中、窗口、Ability、阶段和性能样本；对象失效时移除引用。**部分完成：** 已缓存命中、窗口、锁定和阶段字符串及低频性能快照；Ability 生命周期事件和对象引用管理尚不完整。
- [ ] Widget 显示阶段、波次、活跃敌人数、FPS、Game/Render/GPU、AI 时间、当前锁定目标、Health/Posture、Ability、GameplayTag、冷却和负载模式。**部分完成：** C++ Widget 可读取阶段、波次、活跃数、FPS、帧时间、ASC 数和最近事件；其余字段及 WBP 布局未完成。
- [ ] 世界空间绘制攻击 Trace、锁定线、命中点、IFrame/Parry/Combo 窗口和 Posture 状态。**部分完成：** 已有旧 Trace 和锁定线绘制；其余窗口、命中点和 Posture 可视化未完成。
- [ ] 增加 Debug 开关：战斗窗口、目标锁定、AI/距离分层、Trace、特效预算、性能图层可独立启停。**部分完成：** 已有战斗窗口、目标锁定、Trace 和性能布尔开关；AI 分层和特效预算缺失，部分已有开关尚未连接实际绘制。
- [x] 调试子系统不修改战斗规则，使用低频计时器采样而非组件 Tick；Widget 只读取缓存快照。
- [ ] PIE 验收打开/关闭工具、切换 Benchmark 档位、观察窗口与性能数据同步。
- [ ] 提交：`feat: add combat and performance debug overlay`。**说明：** Subsystem/Widget C++ 已有提交，WBP 与 PIE 验收未完成。

## 11. Task 10：删除重复路径、回归测试与求职展示验收

**Files:** 删除或停用已迁移的旧 Combat/Attribute 写入路径；更新 `Tests/`、`Docs/DevelopmentLogs/2026-08-31.md` 和 README/展示说明。

- [ ] 全局搜索 `UEscapeCombatComponent`、`UAttributeComponent::ApplyHealthChange` 和旧输入入口，确认没有玩家/敌人双写 Health、Posture 或 Stamina。
- [ ] 只在 GAS 路径稳定后删除旧路径；保留必要的兼容读取或明确标记为迁移完成。
- [ ] 运行所有相关 Automation Test：GAS、战斗 Ability、Director、现有 Quest/Weapon 测试，记录测试名称和结果。
- [ ] 开发者执行一次冷编译、一次 PIE 完整三阶段、一次 10/30/50 Benchmark，并保存截图或结构化结果。
- [ ] 验收求职 Demo：能在 3 分钟内展示玩家攻防、Boss 二阶段、压力测试前后对比和调试工具。
- [ ] 更新开发日志：记录为什么采用 GAS、迁移中遇到的生命周期/反射问题、优化前后指标和仍未实现的内容。**部分完成：** 已记录源码切片和验证边界，尚无冷编译问题记录与优化前后指标。
- [ ] 提交：`refactor: remove duplicated legacy combat paths`。

## 12. 计划自检

- 设计中的玩家能力、Health/Stamina/Posture、锁定、三阶段 Director、Benchmark 和 Debug Tool 均有对应任务。
- 2～3 种敌人生态明确排除在第一版；当前只有压力生成框架和 BossAttack 源码，基础敌人的 GAS 接入仍未完成。
- `PowerAttackReady` 的击杀命中、暂不使用、窗口失效和下一个活体目标规则已有对应源码，仍需在 Task 4 的 Automation/PIE 中验收。
- Boss 阶段三固定 60% 阈值、转阶段免伤和一次性触发已有对应源码，仍需在 Task 7 的 Automation/PIE 中验收。
- 未使用 `TBD`、`TODO` 或“稍后补充”等占位描述；所有测试均给出对象、行为和验证方式。
