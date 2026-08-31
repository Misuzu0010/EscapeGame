# Advanced Combat Boss Demo Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** 将现有单敌人 Combat MVP 迁移到 GAS，并交付可重复的三阶段 Boss 战斗求职 Demo，包含玩家连招/重击/闪避/弹反/处决、架势状态、性能 Benchmark 和可视化调试工具。

**Architecture:** 角色只持有 ASC 并提供输入、锁定和动画上下文；GameplayAbility 承担动作执行，AttributeSet 承担生命/耐力/架势，GameplayEffect 承担数值变化，GameplayTag 承担状态与窗口。独立的 `CombatEncounterDirector` 管理固定波次、Boss 阶段和 Benchmark 模式；AIController/Behavior Tree 只做决策，不直接修改战斗属性。

**Tech Stack:** Unreal Engine 5.7、C++、Gameplay Ability System、GameplayTags、Enhanced Input、Behavior Tree、UMG、Niagara、Automation Test、UE Insights/Stat 命令。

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

- [ ] 在 `.uproject` 的 `Plugins` 中启用 `GameplayAbilities` 和 `GameplayTasks`，保持已有插件不变。
- [ ] 在 `Build.cs` 的公共依赖中加入 `GameplayAbilities`、`GameplayTasks`，不删除现有 `GameplayTags`。
- [ ] 创建 ASC 子类，默认构造时允许 Ability 激活日志，但不在 Tick 中轮询。
- [ ] 创建 AttributeSet，定义六个 `FGameplayAttributeData` 属性，并提供 `ATTRIBUTE_ACCESSORS`；属性注释使用中文，说明数值单位和归属。
- [ ] 在角色构造函数创建 ASC 和 AttributeSet，使用 `BeginPlay` 初始化 `Health=MaxHealth`、`Stamina=MaxStamina`、`Posture=MaxPosture`。
- [ ] 在 `AICharacter_1` 接入同一 ASC/AttributeSet，旧 `UAttributeComponent` 暂时只读对照，不允许两套组件同时写 Health。
- [ ] 增加 `InitAbilityActorInfo`，在角色 `PossessedBy` 和本地 `BeginPlay` 路径分别初始化 Owner/Avatar。
- [ ] 添加 `EscapeGASCombatTest` 的最小测试：创建测试 ASC/AttributeSet，验证初始属性和属性句柄存在。
- [ ] 开发者关闭 Editor 后执行冷编译；预期 `EscapeGame` Runtime 和 Editor Target 均通过。
- [ ] 提交：`feat: add gas ability system and combat attributes`。

## 3. Task 2：迁移标签和基础 GameplayEffect

**Files:** 修改 `Core/EscapeGameplayTags.*`；创建 `Combat/GAS/EscapeGameplayEffectTypes.*`、Health/Stamina/Posture Effect 类；扩展测试。

- [ ] 增加以下标签并保持命名稳定：`State.Dead`、`State.Stunned`、`State.Dodging`、`State.Parrying`、`State.SuperArmor`、`State.Executable`、`Window.DodgeIFrame`、`Window.Parry`、`Window.Combo`、`Window.DodgeCancel`、`Combat.PowerAttackReady`、`Boss.Phase.1/2`。
- [ ] 定义 Instant Health Damage、Instant Posture Damage、Instant Stamina Cost 三类 Effect 资产/类的边界；数值通过 Spec SetByCaller 传入，不在 Effect 类中硬编码攻击伤害。
- [ ] 在 ASC 辅助函数中实现 `ApplyDamageSpec(TargetASC, Damage, PostureDamage, Context)`，目标无效、伤害非正或 Target 无 ASC 时记录 Warning 并返回未应用结果。
- [ ] 在 AttributeSet 的 `PreAttributeChange` Clamp Health/Stamina/Posture 到 `[0, Max]`，在 `PostGameplayEffectExecute` 广播 Health/Poise 变化并产生死亡/失衡事件。
- [ ] 添加测试覆盖：Health 伤害、Posture 伤害、耐力消耗、无敌标签存在时伤害拒绝、Posture 归零产生 `State.Executable`。
- [ ] 冷编译并运行 `EscapeGame.GAS.*` Automation 测试；预期所有新增断言通过。
- [ ] 提交：`feat: add gas damage posture and defense effects`。

## 4. Task 3：建立动画窗口协议

**Files:** 创建 `Combat/Animation/ANS_CombatWindow.*`、`AN_CombatTrace.*`；修改 `Character/Animation/CharacterAnimData.h`；创建窗口测试辅助。

- [ ] 定义窗口类型枚举：Combo、DodgeCancel、DodgeIFrame、Parry、AttackTrace、Execution。
- [ ] `AnimNotifyState` 进入时向当前 Ability/ASC 广播窗口开始，退出时广播窗口结束；Notify 不直接扣血、不直接切换 Boss 阶段。
- [ ] Trace Notify 只在 AttackTrace 窗口内调用 ASC/Ability 的命中入口，并由 Ability 维护同一动作的命中去重集合。
- [ ] 所有窗口进入/退出都验证 Avatar 和 Ability 是否有效；失效时安全返回并输出上下文日志。
- [ ] 为窗口增加 `Duration`, `bAllowMovement`, `bAllowRotation` 配置，注明动画速率变化时以 Notify 时间为准。
- [ ] 添加静态契约测试，验证窗口类型和 GameplayTag 映射完整，不允许出现未映射窗口。
- [ ] 冷编译；开发者在一个现有 Montage 上手动放置窗口 Notify，记录编辑器检查点。
- [ ] 提交：`feat: add montage combat window protocol`。

## 5. Task 4：迁移玩家基础能力

**Files:** 创建五个 Ability 文件；修改玩家角色输入和初始化；保留旧 CombatComponent 只作为禁用对照。

- [ ] `LightComboAbility` 使用一个 Ability 实例维护当前段数和输入缓存；段 1-4 从统一数据定义取 Montage、倍率、架势伤害和 NextTag。
- [ ] 第 4 段 AttackTrace 至少确认一次有效命中后，在玩家 ASC 授予 `Combat.PowerAttackReady`，命中击杀目标也算成功。
- [ ] `PowerAttackAbility` 激活前检查 Ready Tag、合法活体目标、距离和角度；激活开始立即移除 Ready Tag，失败不消费。
- [ ] Ready Tag 设计为带时限的 Loose/Granted Tag；超时自动移除，不自动释放，不阻塞下一轮 Combo。
- [ ] `DodgeAbility` 检查 Stamina，提交消耗后授予 `State.Dodging` 和 `Window.DodgeIFrame`；攻击仅在 `Window.DodgeCancel` 时允许取消。
- [ ] `ParryAbility` 检查 Stamina 或冷却配置，授予 `State.Parrying`；收到命中事件时按攻击上下文判定成功，成功应用高额 Posture Effect，失败进入后摇。
- [ ] `ExecutionAbility` 只接受带 `State.Executable` 的目标，校验距离、角度、目标存活和双方 Montage 条件，成功后应用处决伤害并清理 Executable。
- [ ] 玩家输入路径改为激活 Ability，不再从输入函数直接调用旧 CombatComponent 的动作函数。
- [ ] 增加测试：PowerAttack 资格授予/消费/超时；DodgeCancel 窗口前后激活结果；IFrame 拒绝伤害；Parry 成功/失败；Execution 合法性。
- [ ] 冷编译并在 PIE 手动验收：4 段连招、击杀后 Ready、换目标 PowerAttack、闪避无敌、弹反削架势、处决。
- [ ] 提交：`feat: migrate player combat abilities to gas`。

## 6. Task 5：迁移敌人受击与基础 Boss Ability

**Files:** 修改 `AI/AICharacter_1.*`；创建 `Combat/GAS/Abilities/EscapeBossAttack.*`；修改 AI Controller/Behavior Tree 任务文件（若当前存在）。

- [ ] 删除敌人 Health 写入旧 `UAttributeComponent` 的路径，统一通过 AttributeSet 和 GameplayEffect 改变 Health/Posture。
- [ ] 受击结果按普通命中、硬直、失衡、击杀分类；轻攻击硬直采用递减抗性，Boss 默认加入 `State.SuperArmor` 防止普通硬直锁。
- [ ] AI 受击后只更新目标和行为状态，不在角色类直接实现攻击决策。
- [ ] Boss Ability 复用玩家已有 Montage，通过数据参数改变 PlayRate、范围、伤害、PostureDamage 和前摇。
- [ ] 基础 Boss 可使用近战连击、PowerAttack 风格重击和突进；不要新增远程、召唤或部位破坏。
- [ ] 添加测试：普通敌人硬直递减、Boss SuperArmor、死亡后禁止新 Ability、受击目标更新。
- [ ] 冷编译并 PIE 验收敌人受击、失衡、死亡和 Boss 基础攻击。
- [ ] 提交：`feat: migrate enemy damage and boss melee abilities`。

## 7. Task 6：锁定与战斗相机最小闭环

**Files:** 创建 `Combat/Targeting/CombatTargetingComponent.*`；修改玩家角色和 PlayerController；必要时新增锁定调试绘制。

- [ ] 目标筛选只接受实现伤害接口、拥有 ASC、未死亡且在最大距离内的 Actor。
- [ ] 初次锁定按镜头方向夹角优先，夹角相同按距离优先；持续锁定允许有限镜头旋转，不强制视角完全跟随。
- [ ] 锁定期间角色平滑朝向目标；移动输入转换为目标相对空间，前后左右对应目标空间方向。
- [ ] 目标死亡、失效、超过距离或遮挡持续超时自动解除；左右输入切换到屏幕方向最近的有效目标。
- [ ] 添加自动化可测的纯函数：候选筛选、夹角排序、遮挡超时和解除条件。
- [ ] PIE 验收锁定、攻击朝向、四方向闪避和目标切换；记录相机辅助参数。
- [ ] 提交：`feat: add limited hard lock targeting`。

## 8. Task 7：CombatEncounterDirector 与三阶段流程

**Files:** 创建 `Combat/Encounter/CombatWaveData.h`、`CombatEncounterDirector.*`；创建阶段测试。

- [ ] 定义 `ECombatEncounterPhase`：Phase1_Waves、Phase2_Boss、Phase3_BossEnraged、Completed。
- [ ] 定义固定波次数据：敌人类、出生 Transform、数量、间隔、特效预算、AI 更新模式、清场条件。
- [ ] Director 只负责生成、波次完成检测、Boss 生成、阶段事件和重置；不直接修改 Ability 或 Attribute。
- [ ] Phase 1 清空所有配置波次后生成 Boss 并进入 Phase 2。
- [ ] Boss Health <= 60% 且尚未转阶段时，Director 请求一次 PhaseTransition；Boss 过渡期间授予免伤 Tag、停止普通行为，完成后切换 Ability 集合、行为树分支、攻击间隔、范围和架势抗性。
- [ ] Phase 3 继续复用玩家动作，使用不同参数和动作顺序体现变化。
- [ ] 添加测试：波次顺序、清场条件、Boss 60% 单次触发、转阶段期间伤害拒绝、重置后状态恢复。
- [ ] PIE 验收完整 Phase1 -> Phase2 -> Phase3 -> Completed 闭环。
- [ ] 提交：`feat: add three phase combat encounter director`。

## 9. Task 8：BenchmarkMode 与优化对照

**Files:** 扩展 `CombatEncounterDirector.*`；创建 `Combat/Benchmark/CombatBenchmarkProfile.*`、采样器和 CSV/JSON 输出辅助；添加文档日志。

- [ ] 定义 `DemoMode` 和 `BenchmarkMode`，Benchmark 固定地图、出生点、持续时间、波次、敌人数量和负载配置。
- [ ] 提供 10、30、50 并发敌人档位；允许继续增加数量直到预算突破，但不影响固定档位结果。
- [ ] Baseline 与 Optimized 使用同一波次和运行时长，仅切换 AI 更新、远距离更新、Trace、特效和死亡对象策略。
- [ ] 采样平均 FPS、1% Low、Game/Render/GPU、AI/BehaviorTree、活跃敌人数、Tick 数、攻击 Trace 数、Niagara 粒子数、特效生成数、内存和死亡对象数。
- [ ] 每次测试写入带时间戳、引擎版本、配置名和平台信息的结构化结果；不要只输出屏幕文本。
- [ ] 使用 `stat unit`, `stat game`, `stat niagara`, `stat ai` 和 UE Insights 作为人工验证路径，Agent 不替开发者宣称硬件结果。
- [ ] 验收参考预算：1080p/60 FPS、总帧 <=16.67ms、Game Thread 约 <=8ms、GPU 约 <=12ms、AI 约 <=3ms。
- [ ] 提交：`feat: add repeatable combat benchmark mode`。

## 10. Task 9：战斗与性能可视化调试工具

**Files:** 创建 `CombatDebugSubsystem.*`、`CombatDebugWidget.*`、必要的 UMG Blueprint 资产和 Debug Draw helper；添加工具测试。

- [ ] Subsystem 订阅战斗事件并缓存最近 N 条命中、窗口、Ability、阶段和性能样本；对象失效时移除引用。
- [ ] Widget 显示阶段、波次、活跃敌人数、FPS、Game/Render/GPU、AI 时间、当前锁定目标、Health/Posture、Ability、GameplayTag、冷却和负载模式。
- [ ] 世界空间绘制攻击 Trace、锁定线、命中点、IFrame/Parry/Combo 窗口和 Posture 状态。
- [ ] 增加 Debug 开关：战斗窗口、目标锁定、AI/距离分层、Trace、特效预算、性能图层可独立启停。
- [ ] 调试工具不改变战斗规则，不在 Tick 中重新查找角色组件；只消费已缓存事件和显式采样。
- [ ] PIE 验收打开/关闭工具、切换 Benchmark 档位、观察窗口与性能数据同步。
- [ ] 提交：`feat: add combat and performance debug overlay`。

## 11. Task 10：删除重复路径、回归测试与求职展示验收

**Files:** 删除或停用已迁移的旧 Combat/Attribute 写入路径；更新 `Tests/`、`Docs/DevelopmentLogs/2026-08-31.md` 和 README/展示说明。

- [ ] 全局搜索 `UEscapeCombatComponent`、`UAttributeComponent::ApplyHealthChange` 和旧输入入口，确认没有玩家/敌人双写 Health、Posture 或 Stamina。
- [ ] 只在 GAS 路径稳定后删除旧路径；保留必要的兼容读取或明确标记为迁移完成。
- [ ] 运行所有相关 Automation Test：GAS、战斗 Ability、Director、现有 Quest/Weapon 测试，记录测试名称和结果。
- [ ] 开发者执行一次冷编译、一次 PIE 完整三阶段、一次 10/30/50 Benchmark，并保存截图或结构化结果。
- [ ] 验收求职 Demo：能在 3 分钟内展示玩家攻防、Boss 二阶段、压力测试前后对比和调试工具。
- [ ] 更新开发日志：记录为什么采用 GAS、迁移中遇到的生命周期/反射问题、优化前后指标和仍未实现的内容。
- [ ] 提交：`refactor: remove duplicated legacy combat paths`。

## 12. 计划自检

- 设计中的玩家能力、Health/Stamina/Posture、锁定、三阶段 Director、Benchmark 和 Debug Tool 均有对应任务。
- 2～3 种敌人生态明确排除在第一版，但基础敌人压力单元和 Boss Ability 已覆盖性能与 AI 展示目标。
- `PowerAttackReady` 的击杀命中、暂不使用、窗口失效和下一个活体目标规则已在 Task 4 验收。
- Boss 阶段三固定 60% 阈值、转阶段免伤和一次性触发已在 Task 7 验收。
- 未使用 `TBD`、`TODO` 或“稍后补充”等占位描述；所有测试均给出对象、行为和验证方式。
