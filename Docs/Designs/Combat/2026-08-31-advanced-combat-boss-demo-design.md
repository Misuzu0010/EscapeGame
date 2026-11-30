# Advanced Combat System / Boss 战斗 Demo 设计

## 1. 目标与范围

本 Demo 用于求职展示，重点证明三件事：

1. 能把动作、输入、伤害、状态、AI 和关卡流程组织成可扩展的战斗系统。
2. 能在有限动作资产下完成可玩的 Boss 战斗闭环。
3. 能通过固定压力场景和可视化工具展示性能分析与优化结果。

本设计不承诺最终商业游戏的最低硬件规格，也不在第一阶段实现完整敌人生态、任务奖励或网络同步。

## 2. 已确认的战斗体验

- 玩家使用硬锁定，但镜头允许有限自由旋转，并对目标提供适度中心辅助。
- 闪避是主要防御手段；弹反是高风险、高收益的进阶手段。
- 轻攻击由 4 段连招组成。
- 第 4 段确认命中任意目标（包括被该段击杀的目标）后，玩家获得一次 `PowerAttackReady`。
- `PowerAttackReady` 是玩家持有的一次性资格，可施加给下一个合法活体目标；玩家可以暂不使用，直到资格窗口失效。
- 闪避消耗耐力。攻击恢复后段允许取消进入闪避；攻击前段、命中段和恢复前段保持动作承诺。
- 闪避无敌帧、弹反窗口、攻击命中窗口和取消窗口由动画 Notify/NotifyState 提供。
- 普通敌人允许被轻攻击连续硬直，但硬直效果递减；Boss 默认不受普通轻攻击硬直锁。

## 3. GAS 目标架构

当前自定义 `CombatComponent`、`AttributeComponent` 和状态机只作为迁移参考，不继续承载新能力。正式架构目标如下：

```text
输入 -> GameplayAbility -> 动画窗口/Trace -> GameplayEffect -> AttributeSet/GameplayTag
AI 决策 -> Ability 激活；CombatEncounterDirector -> 阶段与遭遇流程
```

### 3.1 主要对象

- 玩家和敌人角色：持有 `AbilitySystemComponent`，提供 Owner/Avatar。
- `AttributeSet`：至少包含 `Health`、`MaxHealth`、`Stamina`、`MaxStamina`、`Posture`、`MaxPosture`。
- `GameplayAbility`：`LightAttackCombo`、`PowerAttack`、`Dodge`、`Parry`、`Execution` 以及 Boss 攻击能力。
- `GameplayEffect`：生命伤害、架势伤害、耐力消耗、Buff/Debuff 和阶段强化。
- GameplayTag：动作、状态、窗口、免疫、霸体、可处决和 Boss 阶段。
- AnimNotify/AnimNotifyState：只报告时间窗口、Trace 和动画事件，不承担完整业务决策。
- Behavior Tree/AIController：决定距离、时机和能力选择，不直接实现伤害规则。

### 3.2 伤害与状态结果

伤害结果至少区分：普通命中、无敌规避、霸体承受、硬直、失衡和击杀。`Posture` 在受击后进入恢复延迟；延迟内再次受击会刷新计时并继续累积。架势归零后进入 `Staggered/Executable`，玩家在距离和角度合法时激活 `ExecutionAbility`。

弹反成功造成高额架势伤害并可能直接打开处决窗口，但不自动播放处决动画。弹反失败承担后摇和受击风险。

## 4. 玩家能力

基础攻击不是技能槽，而是四段轻攻击能力。第一批正式能力为：

1. `PowerAttack`：第 4 段命中后授予一次性资格，激活时消费。
2. `DodgeAbility`：Shift 触发，消耗耐力，恢复后段可取消，窗口内无敌。
3. `ParryAbility`：主动开启短弹反窗口，成功后高额削减 Posture。

处决是独立 `ExecutionAbility`，不占用上述三个技能槽。技能实现应采用独立 Ability + 统一数据定义，具体 Montage 可随资产增加替换。

## 5. 三阶段战斗遭遇

`CombatEncounterDirector` 独立管理阶段，不把关卡流程塞入 Boss 类或单个 Ability。

### 阶段一：固定波次性能场景

使用固定出生点、固定波次和固定运行时长。第一版可以只使用现有基础敌人，通过数量和负载档位施加压力。波次数据至少包含敌人类、出生变换、数量、间隔、特效预算、AI 更新模式和清场条件。

### 阶段二：基础 Boss

Boss 使用纯近战能力，优先复用玩家已有动作资产。基础行为包括近战连击、`PowerAttack` 风格重击和突进。Boss 行为由 AI 决策，Ability 负责执行。

### 阶段三：Boss 二阶段

Boss 生命降至 60% 时一次性触发转阶段。转阶段期间 Boss 暂时不可受伤并停止普通行为，完成过渡后切换 Ability 集合、行为树分支、攻击间隔、范围和架势抗性。第一版不依赖新动作资产，主要通过动作组合、参数和行为顺序体现变化。

## 6. 性能 Benchmark

目标是求职 Demo 的可验证优化展示，参考环境为中端 PC、1080p、60 FPS，不作为最终最低配置承诺。

建议预算：总帧时间不超过 16.67 ms；Game Thread 约 8 ms；GPU 约 12 ms；AI 约 3 ms。测试档位为 10、30、50 个并发敌人，并可继续增加到预算突破。

`BenchmarkMode` 与正常 `DemoMode` 分离。Benchmark 固定地图、出生点、波次、持续时间和负载配置，支持 `Baseline`/`Optimized` 对比。至少记录平均 FPS、1% Low、Game/Render/GPU、AI/行为树耗时、活跃敌人数、Tick 数、攻击 Trace 数、Niagara 粒子数、特效生成数和内存/死亡对象数量。

优化展示重点：AI 更新降频、远距离更新策略、仅在窗口内执行 Trace、减少每帧查找、特效预算控制、死亡对象回收和批量事件开销。

## 7. 可视化调试工具

工具同时服务战斗调试和性能展示：

- HUD：当前阶段、波次、活跃敌人数、FPS、Game/Render/GPU、AI 时间。
- 战斗信息：锁定目标、Health/Posture、当前 Ability、GameplayTag、状态和冷却。
- 世界空间：攻击 Trace、锁定线、受击结果、IFrame/Parry/Combo 窗口。
- 性能分层：敌人距离档位、Tick/更新频率、当前负载模式和特效预算。

## 8. 第一版验收标准

1. 玩家完成 4 段连招，第 4 段命中后可把一次 `PowerAttack` 施加给下一个活体目标，也可等待资格失效。
2. 玩家能在攻击恢复后段取消闪避，并在无敌窗口内规避伤害。
3. 玩家能主动弹反，成功削减 Boss/敌人的 Posture；架势归零后可处决。
4. 固定波次完成后进入 Boss，Boss 在 60% 生命值稳定进入阶段三。
5. Benchmark 能重复运行 10/30/50 敌人档位并输出对比数据。
6. 调试工具能同时显示战斗窗口、状态和性能指标。

## 9. 明确不在第一版范围

- 2～3 种完整敌人行为生态。
- 新增大量 Boss 专用动作资产。
- 复杂召唤、远程弹道和部位破坏。
- 网络同步和 GAS 全部高级预测能力。
- 任务提交、奖励和距离计算。
