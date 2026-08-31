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
EscapeGame.GAS.AttributeSet.Default
EscapeGame.GAS.CombatEffect.Validation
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
