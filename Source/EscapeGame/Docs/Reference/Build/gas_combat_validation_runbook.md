# GAS 战斗 Demo 验证手册

## 1. 冷编译前准备

本轮修改涉及 `GameplayAbilities`、`GameplayTasks`、UHT 反射类、AttributeSet、GameplayAbility、GameplayEffect、AnimNotifyState 和行为树节点。不能使用 Live Coding 作为第一次验证方式。

1. 关闭所有 `UnrealEditor.exe` 和 `UnrealEditor-Cmd.exe`。
2. 确认 `EscapeGame.uproject` 已启用 `GameplayAbilities`。
3. 重新生成项目文件。
4. 使用 `Development Editor | Win64` 执行完整冷编译。
5. 若出现多个错误，先修复日志中最早的 UHT/模块错误，再重新编译。

## 2. Automation Test 顺序

先运行不依赖地图和资产的契约测试：

```text
EscapeGame.GAS.AttributeSet.Defaults
EscapeGame.GAS.CombatEffect.Validation
EscapeGame.GAS.CombatTags.Contract
EscapeGame.CombatBenchmark.ProfileTiers
EscapeGame.CombatEncounter.DirectorDefaults
EscapeGame.CombatEncounter.WaveDefinitionDefaults
```

测试通过只能证明数据契约和 UObject 创建路径，不能证明 Montage、碰撞、行为树或 Blueprint 配置正确。

## 3. Blueprint 装配

### 玩家角色

- `AbilitySystemComponent` 使用 `UEscapeAbilitySystemComponent`。
- `AbilityAttributeSet` 存在且默认 Health/Stamina/Posture 均为 100。
- 配置 `CharacterAnimData`，至少存在 Light 1～4 的 Montage。
- 配置 `DodgeAction`、`ParryAction`、`LockOnAction`、`ExecutionAction`。
- 确认 `PowerAttackMontage`、`DodgeMontage`、`ParryMontage` 和 `ExecutionMontage` 有效。
- 每个攻击 Montage 放置对应的 `UANS_CombatWindow` 和 `UAN_CombatTrace`。

### 敌人/Boss

- `AAICharacter_1` 存在 ASC、AttributeSet 和 PostureRecoveryComponent。
- `StartupAbilities` 至少配置 `UEscapeBossAttackAbility`。
- Boss 的攻击 Montage 放置 `Window.Combat.AttackTrace` 对应 Notify。
- Blackboard 增加 `TargetActor`、`TargetDistance` 和 `bBossPhase3`。
- Behavior Tree 使用 `BTService_UpdateCombatTarget` 和 `BTTask_ActivateCombatAbility`。

### Encounter Director

- `WaveDefinitions` 配置固定出生点和 EnemyClass。
- `BossClass` 与 `BossSpawnTransform` 有效。
- `Phase3BossAbilities` 配置阶段三 Ability。
- `BossPhase3HealthThreshold` 保持 0.6。
- `Phase3TransitionInvulnerabilityDuration` 根据演出长度调整。

## 4. PIE 功能验收

按以下顺序记录日志或截图：

1. 玩家锁定敌人，镜头可有限旋转，目标死亡/超距后解除。
2. Light 1～4 连招播放，攻击 Trace 命中后 Health 和 Posture 下降。
3. Light4 命中或击杀后获得 `Combat.PowerAttackReady`。
4. 没有锁定目标时按普攻不会消费 PowerAttackReady。
5. 有合法目标时 PowerAttack 激活并消费资格。
6. 攻击恢复后段可 DodgeCancel，其他阶段不能取消。
7. DodgeIFrame 窗口内受到攻击不扣 Health，窗口外正常受击。
8. Parry 窗口内成功拦截 BossAttack，并对攻击者造成 PostureDamage。
9. Posture 归零后目标获得 `State.Status.Executable`，可在距离/角度合法时处决。
10. Phase1 波次清空后生成 Boss，Boss Health <= 60% 只触发一次 Phase3。
11. Phase3 期间 Boss Brain 暂停，转阶段无敌结束后恢复。
12. Boss Health 归零或 Actor 销毁后 Encounter 进入 Completed。

### 4.1 C07 Parry 专项验收（待后续统一执行）

2026-09-18 本轮仅完成源码静态复核。现有 `EscapeGame.GAS.Enemy.Contract` 的 Parry 断言只验证默认成本、资源前置、空 Montage 引用及攻击分类，不播放真实动画。以下每一项都需要单独记录实际结果，不得用该 Automation 通过代替。

准备：配置真实 Parry Montage 和单段 `Window.Combat.Parry` NotifyState；默认成本 20，玩家 Stamina=100；Boss Posture=100，双方无无敌标签，排除其他伤害和恢复的干扰。观察属性和 `State.Status.Parrying`；需要检查内部 Task/活动引用时使用调试器断点，不在正式资产中添加测试逻辑。

| 独立场景 | 操作 | 预期结果 |
| --- | --- | --- |
| 成功 | 在 Parry 窗口内由 BossAttack 发出一次有效攻击判定 | Stamina 100→80；Boss Posture 100→60；原始攻击不扣玩家 Health；动作结束后活动引用和 Parrying 清空 |
| 窗口外失败 | 分别在窗口开始前、结束后让 BossAttack 实际命中 | 正常受击，Boss 不因弹反减 Posture；有效启动的 Parry 仍消耗 20，失败后摇沿用 Montage 自然长度 |
| 不可弹反 | 窗口内通过 LightCombo、PowerAttack 或旧兼容路径命中玩家 | 不返回弹反成功、不额外削减攻击者 Posture；原攻击走各自正常结算 |
| 资源不足 | Stamina=19 时输入 Parry | 不播放，不扣费，不注册活动弹反，不产生 Parrying |
| 播放失败 | 分别使用空引用、零长度 Montage；用临时测试蓝图配置不兼容骨架或无 AnimInstance，使播放确实返回失败 | 不扣费；Task、活动引用和 Parrying 均清理；恢复有效配置后可再次激活 |
| 扣费未生效 | 临时赋予玩家无敌标签并尝试 Parry（统一 Effect 拦截耐力输出） | 不开放有效弹反，已启动 Montage 进入停止/淡出，活动引用和 Parrying 清空；耐力保持原值 |
| 中断/取消 | 分别在窗口前、窗口内、窗口后取消 Ability 或用其他 Montage 打断 | Montage 停止/淡出，Task 和活动引用释放，Parrying 清空；已成功支付的耐力不退回；可重新激活 |
| 重复窗口通知 | 在临时调试夹具内重复调用 Begin，再调用 End；重复 End 后结束 Ability | Parrying 最多由本 Ability 持有一份，结束后无残留；这里测试重复通知，不宣称支持重叠窗口 |
| 生命周期限制 | Montage 未结束时连续按 Parry，结束后再次按下 | 同一 Ability 不重新激活、不重复扣费；结束后可重新激活，无显式 Cooldown |

已知边界：BossAttack 在 Sweep 命中确认前请求弹反，当前成功不能证明攻击范围合法；需单独记录，待核心规则评审。无敌攻击者的 Posture 伤害仍受统一 Effect 拦截，本轮没有更改该成功返回协议。

### 4.2 C09 Execution 装配与验收（待后续统一执行）

用户已确认：玩家专用 Notify 单次结算、双 Montage、前方对位、Boss 最大生命值 15% 伤害、存活目标回满架势；处决期间禁用双方输入/移动/其他战斗并暂停架势恢复。以下为待执行步骤，没有运行通过记录。

装配：

1. 在玩家授予的 Execution Ability 默认值中设置 `ExecutionMontage` 和 `TargetExecutionMontage`，分别兼容玩家和目标骨架；目标目前共用该 Ability 配置的受处决 Montage，不自动重定向骨架。
2. 在**玩家 Montage 本体的 Notify 轨道**添加 `Execution Hit`（`UAN_ExecutionHit`），放在伤害接触帧；不要用 Combat Trace 代替。目标 Montage 不放伤害 Notify。
3. 双方 Slot 都要接到各自 AnimBP 输出，Montage 使用有限、非循环的 Section；目标动作不能早于玩家的伤害帧结束。第一次对齐建议使用匹配的一对动画。
4. `AlignmentDistance` 默认 120，表示胶囊中心的水平间距；按动画和双方胶囊半径调整。代码只在开始时移动玩家，目标位置不变；期间忽略根运动位移，需检查贴地、穿模和脚滑。路径被墙或目标胶囊阻挡会取消，不能以关闭碰撞绕过。
5. 普通目标保留 `ExecutionDamage=10000`；Boss 必须持有 `Boss.Phase.2`、`Boss.Phase.3` 或 `Enemy.Boss.Gatekeeper` 之一，`BossExecutionHealthFraction=0.15`。通过 Director 生成的 Boss 已有阶段标签。

| 独立场景 | 预期结果 |
| --- | --- |
| 普通活体、Executable、范围合法 | 玩家对位，双方播放；Notify 前不掉血，Notify 后仅一次生命伤害 |
| Boss MaxHealth=1000、Health=1000、Posture=0 | Notify 后 Health=850、Posture=MaxPosture、Executable 移除；重复 Notify 不继续扣血 |
| 不足距离/角度、无资格、Dead、Health=0、Invincible、无 ASC | 拒绝处决，不消费资格、不造成伤害 |
| 玩家/目标任一 Montage 缺失、零长度或骨架不兼容 | 失败后无伤害，双方战斗占用/输入/移动/AI 恢复；已成功对位后播放失败不会传回原坐标 |
| 对位路径被墙阻挡或间距小于碰撞体所需空间 | 取消；部分移动回到起点，资格保留 |
| Notify 前打断任一方动画或取消 Ability | 无伤害、不消费资格；双方停播、恢复行动，架势恢复从暂停时的剩余计时继续 |
| Notify 后打断 | 已生效伤害和回满架势保留；双方清理，不能重复结算 |
| 双方动画正常完成、长度略有差异 | 等双方结束才恢复行动；若任一方在伤害 Notify 前结束，按失败退出 |
| 漏放 Notify、放在目标动画或无关动画 | 不结算；正常动作结束后退出并保留资格，无无限占用 |
| 处决中尝试移动、跳跃、攻击、闪避、弹反、再次处决 | 输入禁用，GAS 和旧战斗入口均不能发起其他战斗；目标架势不自动恢复 |
| 外部伤害致死/参与者销毁或离开关卡 | 另一方及时释放；死亡角色不会重新启用移动或 AI |
| 处决自身致死 | 保留既有死亡清理，允许演出继续；目标 3 秒生命周期到期会终止演出并释放玩家 |
| Boss 从 Health=700/1000 处决至 550/1000 | 伤害帧不立即转阶段；处决结束后由 Director 后续检查进入 Phase3，避免 Brain 状态交叉覆盖 |
| 连续两次独立处决（第二次重新打空架势） | 每次最多一次伤害；无残留占用、输入禁用、动画委托或暂停计时器 |

当前实现面向已有单机 Demo；本轮未实现网络同步和动画资产批量装配。双方动画循环、不同骨架及外部系统同时切换输入/移动模式仍需在真实装配中检查。C10 的无资产契约尚待补齐，不能用这些步骤声称自动化已完成。

## 5. Benchmark 验收

分别使用 Baseline 和 Optimized 配置运行 10、30、50 敌人档位，每档固定地图、出生点和 30 秒时长。保存 `Saved/CombatBenchmarks/*.json`，并使用以下命令补充引擎分项：

```text
stat unit
stat game
stat ai
stat niagara
```

需要记录：平均 FPS、1% Low、总帧时间、Game Thread、Render Thread、GPU、AI、活跃敌人数、攻击 Trace 数、Niagara 粒子数和死亡对象数量。JSON 中没有的 Game/Render/GPU/AI 分项不能自行推断。

## 6. 失败分类

- `Cannot replace existing object`：先按模块/UHT/旧 DLL 冲突处理，关闭 UE 后冷编译。
- `Ability 没有激活`：检查 Ability Spec 是否授予、AbilityTag 是否一致、ActivationBlockedTags 是否存在。
- `血条不刷新`：确认 HUD 使用 `InitializeGASWidget`，而不是旧 AttributeComponent 入口。
- `Boss 不攻击`：检查 Blackboard `TargetActor`、BossAttack Montage 的 AttackTrace Window 和 BossAttack Ability Class。
- `波次不推进`：检查 Enemy 是否拥有 AttributeSet，Health 是否归零，或是否存在未实现伤害接口的 Actor。
- `阶段三不切换`：检查 Boss ASC、AttributeSet、MaxHealth 和 Health 初始化，以及 `bBossPhase3` Blackboard 键。
