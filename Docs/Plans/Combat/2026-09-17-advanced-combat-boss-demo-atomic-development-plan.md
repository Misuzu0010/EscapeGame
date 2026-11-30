# Advanced Combat Boss Demo 原子任务索引

> 2026-11-13 整理。本文保留 2026-09-17 起的任务 ID、依赖和独特契约，供追溯与后续拆项；不再作为按旧顺序直接执行的指令。旧勾选状态不等于当前验收状态。

当前源码职责与证据统一见 [战斗运行时概览](../../Architecture/Combat/combat_runtime_overview.md)。迁移经过见 [项目技术迭代过程 · GAS 迁移](../../History/project_technical_evolution.md#gas-migration)。

## 使用边界

- 原目标是在 `Advanced-Combat-System` 分支建立三阶段 Boss Demo，并展示可重复的性能对照；该分支名是历史背景，不要求后续会话切换分支。
- `[GLUE]` 表示接口连接与辅助设施；`[CORE-REVIEW]` 表示核心规则、重要状态转换、AI 决策或性能策略；`[USER-UE]` 表示用户侧引擎操作；`[AUDIT]` 表示只读审计。这些是任务性质，不是完成状态。
- 已明确确认的规则无需重复确认；尚未确认的核心决策仍需用户决定。以当前会话授权和最新源码为准。
- 本轮只维护文档，不编译、不运行 Automation/PIE、不装配资产、不删除旧路径。当前代码工作仅检查编译，UE 编译由用户执行。
- 表中的旧测试与运行项目只保留原验收范围，不构成本轮新增测试要求，也不能据旧空框推断今天仍未实现。
- 修改前只读检查工作区，保留用户修改；只读直接依赖，采用局部可回滚修改。不得从旧启动模板继承自动备份、提交或强制固定任务流程。

相关原始设计：[三阶段设计](../../Designs/Combat/2026-08-31-advanced-combat-boss-demo-design.md)、[总计划](2026-08-31-advanced-combat-boss-demo-plan.md)、[历史验证手册](../../Reference/Build/gas_combat_validation_runbook.md)。

## 历史门禁与证据

原门禁为 `G0 审计 → G1 冷编译 → G2 无资产 Automation → G3 玩家 PIE → G4 三阶段 PIE → G5 Benchmark/Debug → G6 清理与展示`。它说明原计划的依赖关系，不代表当前必须重新从 G0 开始。

| 日期 / 任务 | 原文记录的进展 | 证据边界 |
| --- | --- | --- |
| 09-17 / A01–A05 | 首次冷编译取得 `BTService_UpdateCombatTarget.h` 的 C1083，修复后用户报告 Development Editor Win64 冷编译通过；六项基线测试及六属性句柄断言复跑通过 | 原开头“尚无冷编译记录”已被同文后续记录取代；不外推到最新源码 |
| 09-17 / B01–B04 | 玩家补 `PossessedBy` 幂等初始化；敌人接 ASC/AttributeSet；用户确认 GAS 唯一状态源、旧组件兼容镜像；接通一次性死亡清理 | B01 有当批冷编译报告，B02/B04 当时只记录静态复核；“敌人尚无 ASC”不再是当前事实 |
| 09-17/18 / B05 | 用户报告 `EscapeGame.GAS.Enemy.Contract` 通过；曾修正瞬时 Effect 成功判定、临时 World 夹具、恢复 Effect 与 Executable 标签计数 | 只支持该批契约，不代表后续能力和资产全部通过 |
| 09-18 / C01–C05 | 确认保留稳定 Tag 与统一 Effect；接来源 Context、Dodge 耐力门禁、PowerAttack 活体目标校验；C04 修正 `GiveAbility` 句柄误用后用户报告冷编译通过 | C05 当时仍待复验；旧“待编译”不能直接延续为今天的状态 |
| 09-18 / C06–C09 | Parry 与 Execution 规则已确认；09-17 日志追加了 C07 收尾复核及 C09 源码实现，旧表却仍留空框 | C07/C09 当时有实现与静态证据、无运行验收；C08 完成的是决策，非双人动画运行验证 |
| 09-20 / E01、E07 | Boss Trace 参数化；接入分时生成与定时器清理 | 当时只记静态检查，后续结果须查对应批次证据 |
| 09-21 / E02、E03 | 确认攻击决策表与 350/900/2000 UU 初值；接通 BT 到 GAS 的目标与激活事件 | 仍待当时资产装配和 PIE 调参，不能将参数初值视为最终手感 |

9 月 18 日用户曾允许测试留到后续统一执行、先推进功能与 C08；这解释了旧表中“代码完成但运行未验”的混合状态，不表示验证已经通过。

历史出处：[9 月 17 日起的开发日志](../../DevelopmentLogs/2026-09-17.md)，其中包含 09-18 的 C07 收尾复核、C08 用户决定和 C09 源码实现。最新证据仅在当前运行时概览维护，不在此复制整张状态表。

## A：编译基线（A01–A05）

| ID / 性质 | 原依赖 | 保留的任务与契约 |
| --- | --- | --- |
| A01 `[AUDIT]` | 无 | 固化分支、HEAD、工作区及迁移清单；核对 `.uproject`、Build.cs、UHT 声明；风险分 UHT、模块、C++ API、蓝图资产 |
| A02 `[USER-UE]` | A01 | 关闭 Editor/Live Coding 后获取 UE 5.7 Development Editor Win64 冷编译完整结果，失败保留第一个真实错误上下文 |
| A03 `[GLUE]` | A02 失败 | 按 UHT/include/模块/API/链接定位首个错误，局部修复并记录原文、根因和复验；原目标覆盖 Runtime 与 Editor Target |
| A04 `[USER-UE]` | G1 | 原六项无资产 Automation 基线，逐项保存精确名称与结果 |
| A05 `[GLUE]` | A04 | 对齐文档/实际测试名称，补六个 Attribute 句柄断言；原范围不含 Montage、碰撞、World 与 BT 行为 |

A04 原名清单：

```text
EscapeGame.GAS.AttributeSet.Defaults
EscapeGame.GAS.CombatEffect.Validation
EscapeGame.GAS.CombatTags.Contract
EscapeGame.CombatBenchmark.ProfileTiers
EscapeGame.CombatEncounter.DirectorDefaults
EscapeGame.CombatEncounter.WaveDefinitionDefaults
```

A05 原入口是 `Tests/EscapeGASCombatTest.cpp`、`Tests/CombatEncounterDirectorTest.cpp`；这里只保留历史名称，不声称这些仍是当前全部测试。

## B：GAS 所有者与敌人迁移（B01–B05）

| ID / 性质 | 原依赖 | 保留的任务与契约 |
| --- | --- | --- |
| B01 `[GLUE]` | G1 | 玩家 `PossessedBy`/`BeginPlay` ActorInfo 初始化幂等，明确 Owner/Avatar/权限端，默认 Ability 不重复授予 |
| B02 `[GLUE]` | B01 | 九月接入 `IAbilitySystemInterface`、ASC、AttributeSet、PostureRecovery；当时保留旧 AttributeComponent，十一月已移除，不再接回兼容路径 |
| B03 `[CORE-REVIEW]` | B02 | 九月确认 GAS 唯一写入源、旧组件只读镜像；十一月已删除旧组件及镜像同步，该兼容方案仅作历史记录，同次攻击不得双写仍是约束 |
| B04 `[GLUE]` | B03 | `OnDeathRequested` 接 `HandleDeath`，EndPlay 对称解绑、重复死亡门禁；首次归零只触发一次流程 |
| B05 `[GLUE]` | B04 | 原敌人契约含标准接口、六属性、死亡去重、Posture 归零加 Executable/恢复正值移除 |

B01 入口为 `Character/EscapeGameCharacter.*`，B02–B04 为 `AI/AICharacter_1.*`。`Character/Components/AttributeComponent.*` 是已删除的历史源码路径；[11 月 13 日属性迁移日志](../../DevelopmentLogs/2026-11-13.md) 明确记录删除旧组件类、玩家/敌人挂载、敌人出生覆盖和镜像同步。与九月兼容策略冲突时按该最新记录及当前运行时概览理解，不再将旧镜像列为待执行契约。

## C：玩家能力（C01–C10）

| ID / 性质 | 原依赖 | 保留的任务与契约 |
| --- | --- | --- |
| C01 `[CORE-REVIEW]` | G2 | 已确认保留稳定 Tag；原对照范围含 `Action.State.*`/`State.*`、`State.Status.*`、`Window.Combat.*`、`Boss.Phase.2/3`；不得擅自重命名资产 Tag |
| C02 `[CORE-REVIEW]` | C01 | 已确认统一 Instant Effect + ExecutionCalculation 承载 Health/Posture/Stamina 负向战斗数值；正向 Posture 恢复 Effect 保留，不拆三类 Effect |
| C03 `[GLUE]` | C02 | 给统一入口传可选 Instigator/EffectCauser Context，保留旧调用机械迁移能力；不扩伤害公式 |
| C04 `[GLUE]` | C02 | Dodge 负成本/耐力不足拒绝；Montage Task 创建且消耗成功后才位移；零成本不造零值 Effect；不改 DodgeCancel/IFrame |
| C05 `[GLUE]` | C01 | PowerAttack 激活前与结算前查 ASC、Dead、Health、距离/角度；无效目标不消费 Ready，抵御低频锁定清理延迟 |
| C06 `[CORE-REVIEW]` | C01 | 已确认 Parry 资源、失败和攻击分类规则，详见下文历史决策 |
| C07 `[GLUE]` | C06 | 只接已确认 Parry 成本/标签门禁，不扩完美弹反、反击或自动处决；旧表空框已由日志实现记录补足，但不证明现行运行通过 |
| C08 `[CORE-REVIEW]` | C01 | 已确认 Execution 时序、双 Montage 和对位，详见下文；无需重新把已答复问题当待决策 |
| C09 `[GLUE]` | C08 | 日志记有源码实现：Notify 前失败不消费 Executable、成功单次结算，之后中断不回滚伤害，双方状态收尾 |
| C10 `[GLUE]` | C04/05/07/09 | 原契约范围为 Ready 授予/超时/消费、DodgeCancel/耐力、IFrame 拒伤、Parry 分类、Execution 活体/距离/角度/单次结算 |

已确认的历史参数与时序：

- C06：Parry 消耗 **20 Stamina**，无显式 Cooldown/Debuff；仅 BossAttack 可弹反，成功削攻击者 **40 Posture** 并跳过原始伤害。
- C08：Notify 单次提交；攻击者与目标双 Montage 前方对位；Boss 承受最大生命 **15%**；存活目标回满架势；执行期间禁输入/移动/其他战斗并暂停恢复；普通目标沿用 `ExecutionDamage=10000`。
- C09 日志补充：初始 180 UU / 70° 门禁，默认间距 120 UU 为装配初值；`AN_ExecutionHit` 只接本次玩家 Mesh/Montage，实际 Health 下降才算提交；这些不替代双人资产验证。
- 这些是 09-18 决策来源。后续如已修改，以最新源码和明确决定为准；规则确认不证明参数、资产和运行表现已验收。

原源码入口为 `Core/EscapeGameplayTags.*`、`Combat/GAS/EscapeGameplayEffectTypes.*`、`EscapeAbilitySystemComponent.*` 与 `Combat/GAS/Abilities/Escape{Dodge,PowerAttack,Parry,Execution}Ability.*`。

C05 的旧 Trace 结算表述仅保留当时目标门禁目的。当前近战由 Ability 建攻击上下文、Montage 通知报窗口、检测器提交候选、AttackRuntime 校验身份/来源并去重、HitResolver 接 GAS；通知不直接承载伤害逻辑。C08/C09 的处决历史协议也不能用来推导所有动作共用的当前动画规则。

## D：动画与输入装配（D01–D04）

| ID / 性质 | 原依赖 | 保留的任务与契约 |
| --- | --- | --- |
| D01 `[AUDIT]` | G2 | 资产矩阵含 Ability、InputAction、Montage、CombatWindow Tag、Trace Notify、Socket、窗口顺序与资产存在性 |
| D02 `[USER-UE]` | D01 | 接 Dodge/Parry/LockOn/Execution，轻击指向 GAS 输入；核对一次动作一次触发、无旧输入重复绑定 |
| D03 `[USER-UE]` | D01 | 原装配对象 Light1–4、PowerAttack、Dodge、Parry、Execution；保存窗口时间段与来源 |
| D04 `[USER-UE]` | D02/03、C10 | 原玩家能力 PIE 范围对应验证手册 1–9 项；结果决定 G3，不以源码存在代替 |

上表 D01/D03 的 Trace Notify/窗口名称属于九月装配约定，已由后续 AttackRuntime/近战检测方案接管；不要照旧表恢复旧通知。当前 `ANS_MeleeWeaponDetection` 转发近战检测 Begin/End 与 Montage 身份，`ANS_ComboWindow` 独立转发连段窗口，`ANS_CombatWindow` 转发闪避取消/无敌/弹反标签窗口；以运行时概览及 [动画通知演变](../../History/project_technical_evolution.md#animation-notify) 为装配依据。

## E：Boss AI 与三阶段（E01–E11）

| ID / 性质 | 原依赖 | 保留的任务与契约 |
| --- | --- | --- |
| E01 `[GLUE]` | B02 | BossAttack 将 `TraceDistance`、`TraceRadius`、`MaxTargetAngle` 数据化，默认值保留原行为；后续检测入口按当前源码核对 |
| E02 `[CORE-REVIEW]` | E01 | 已确认近战连击/重击/突进决策表，含距离、冷却、权重、前后摇和连续限制；350/900/2000 UU 是初值，先过滤再按权重抽选 |
| E03 `[GLUE]` | E02 | `BTService_UpdateCombatTarget` 只维护目标/距离，`BTTask_ActivateCombatAbility` 按 AbilityTag 请求激活并记结果，不直接伤害或写权重 |
| E04 `[USER-UE]` | E03 | Blackboard 原键 `TargetActor`、`TargetDistance`、`bBossPhase3`；装 Service/Decorator/Task 与阶段分支 |
| E05 `[CORE-REVIEW]` | G3 | 阶段所有权旧待决策：Director 直接改 Tag/授 Ability，或只发事件由 Boss 阶段接收者应用；原建议后者，未据此自动重构 |
| E06 `[GLUE]` | E05 | 落实确认的所有权；阶段三单次触发，Reset 恢复 Tag、Brain、计时器和 Ability |
| E07 `[GLUE]` | E06（原依赖） | `SpawnInterval <= 0` 同帧生成；正值首个立即生成、每次计时一个；Reset/EndPlay/切阶段清计时器；未生成完不得判清场 |
| E08 `[CORE-REVIEW]` | E02/E05 | Phase3 差异需具体化新增 Ability、攻击间隔、范围倍率、Posture 抗性、动作顺序和霸体，保留 Phase2/3 对照表 |
| E09 `[GLUE]` | E08 | 原 **60%** 阈值单次触发；过渡无敌结束时参数与 BT 分支同步切换；Reset 还原 Phase2 |
| E10 `[GLUE]` | E07/E09 | 原 Director 契约覆盖波次顺序、未生成完、清场、Boss 生成、60% 单触发、过渡免伤、Brain 与 Reset |
| E11 `[USER-UE]` | E04/E10 | 原完整轨迹 `Phase1 → Phase2 → Phase3 → Completed`；Boss 死亡与 Actor 销毁均能结束遭遇，作为 G4 范围 |

E07 在 09-20 已记录实现，早于 E02/E03 的 09-21 记录；原依赖顺序与实际推进不一致，不能由旧严格顺序倒推未实现。

E06–E10 原入口为 `Combat/Encounter/CombatWaveData.h`、`CombatEncounterDirector.*` 与阶段接收设施；阶段所有权仍须以最新代码与决策核对。

## F：有限锁定与相机（F01–F05）

| ID / 性质 | 原依赖 | 保留的任务与契约 |
| --- | --- | --- |
| F01 `[GLUE]` | G2 | 从 Targeting 提取距离/角度、左右评分和遮挡宽限纯函数，保留权重、隔离 World 依赖 |
| F02 `[GLUE]` | F01 | 原范围：死目标、超距、镜头夹角、同分距离、左右切换、遮挡超时；不借辅助设施调整手感 |
| F03 `[CORE-REVIEW]` | F02 | 相机最大偏角、回正速度、角色转向速度、输入死区、屏幕空间/目标局部空间切换依据需明确参数表 |
| F04 `[GLUE]` | F03 | Targeting 与 Controller/Character 连接有限相机辅助及朝向；不锁死镜头，目标失效平滑退出 |
| F05 `[USER-UE]` | F04/D04 | 原范围为锁定、切换、遮挡解除、攻击朝向、四方向闪避；参数变更回写 F03 |

## G：Benchmark 与性能对照（G01–G08）

| ID / 性质 | 原依赖 | 保留的任务与契约 |
| --- | --- | --- |
| G01 `[GLUE]` | G4 | JSON 元数据含引擎、平台、地图、配置名、时长、实际生成数和测试版本，保持向后可读 |
| G02 `[GLUE]` | G01 | 活跃敌人、AI 更新、Trace、VFX Spawn、死亡对象的显式计数接口；不为统计逐帧扫全世界，禁用时开销接近零 |
| G03 `[CORE-REVIEW]` | G02 | 用户选择 AI Service 频率、远距 Tick、Trace 门禁、VFX 预算、死亡回收、事件批处理等真实策略及参数；说明指标与玩法风险 |
| G04 `[GLUE]` | G03 | Baseline/Optimized 固定地图、出生点、数量、时长，只切已确认策略，并在 JSON 记实际策略值 |
| G05 `[USER-UE]` | G04 | BattleScene 固定出生点/EnemyClass，**10/30/50** 档、**30 秒**，固定镜头/分辨率/负载，可重复运行并写 JSON |
| G06 `[USER-UE]` | G05 | Baseline 原采集范围：JSON、`stat unit/game/ai/niagara`、必要 Insights Trace |
| G07 `[USER-UE]` | G06 | Optimized 同条件同指标，记录场景或玩法差异，不补写推测数据 |
| G08 `[AUDIT]` | G07 | 只据实测分析平均 FPS、1% Low、Game/Render/GPU/AI 差值与瓶颈迁移；说明因果限制和负优化 |

原开头“Baseline/Optimized 只是标签”是立项时状态。是否已接真实策略，现需独立证据；不能把两个命名结果当作优化完成。

## H：Debug 工具（H01–H06）

| ID / 性质 | 原依赖 | 保留的任务与契约 |
| --- | --- | --- |
| H01 `[GLUE]` | G02 | Snapshot 含锁定目标、Health/Posture、Ability/Tag、Variant、计数器；Subsystem 只读，不强引用失效 Actor |
| H02 `[GLUE]` | H01 | 接 Ability 开始/结束、窗口、命中、Parry/IFrame、阶段和 Benchmark 显式事件；不逐帧扫描 Ability，订阅与清理成对 |
| H03 `[GLUE]` | H02 | Widget 只读格式化数据和独立开关；空 World/Subsystem 返回默认值，不承载战斗/统计逻辑 |
| H04 `[USER-UE]` | H03 | WBP 展示阶段、波次、活跃数、FPS、线程/GPU 人工区、目标、属性、Ability/Tag、计数器与开关；1080p/窗口布局不重叠 |
| H05 `[GLUE]` | H02 | 独立绘制 Trace、锁定线、命中点、IFrame/Parry/Combo；关闭不额外查几何，Shipping 不依赖调试绘制 |
| H06 `[USER-UE]` | H04/05、G05 | 原 G5 范围：开关面板/绘制/档位数据同步，且调试开关不改战斗结果 |

原入口为 `Combat/Debug/CombatDebugSubsystem.*`、`CombatDebugWidget.*` 及直接事件/绘制辅助。

## I：旧路径清理与展示（I01–I06）

| ID / 性质 | 原依赖 | 保留的任务与契约 |
| --- | --- | --- |
| I01 `[AUDIT]` | G3/G4/G5 | 旧 Health/Stamina/Posture 写入与输入调用图分类为使用中、只读兼容、可删；每个候选附替代路径和证据 |
| I02 `[CORE-REVIEW]` | I01 | 逐项确认保留/删除；无资产引用证据不移反射类型，不一次删目录 |
| I03 `[GLUE]` | I02 | 原方案按输入/Health/Stamina/Trace/委托分批清理；避免同批混改，GAS 唯一写入源是原目标 |
| I04 `[USER-UE]` | I03 | 原清理后回归范围含编译、GAS/Combat、Quest/Weapon、三阶段及 Benchmark；这里只保留范围，不启动这些操作 |
| I05 `[AUDIT]` | I04 | 三分钟脚本只展示有录屏时间点/数据/截图支撑的玩家攻防、阶段、压力对照和 Debug |
| I06 `[GLUE]` | I05 | 原最终材料记录 GAS 选型、UHT/生命周期问题、取舍、实测数据、未实现范围与复现入口，对应 G6 |

## 后续如何接续

优先查当前运行时概览和与目标直接相关的源码，再按本文 ID 定位历史契约；不要从旧空框生成完成比例或自动指定“下一任务”。当前仍缺证据的完整三阶段、双人处决、真实性能策略/数据和最新批次构建，应分别保留证据边界。

A01 的历史工作区快照与迁移提交背景已并入 [GAS 技术迭代](../../History/project_technical_evolution.md#gas-migration)。这些日期、计数与旧 UHT 风险只能解释当时起点，不应作为今天的工作区判断。
