# 01 角色、ActorInfo 与 ASC

这一章回答两个问题：**GAS 及配套战斗组件到底挂在谁身上？玩家输入与 AI 决策怎样经过 4 层 FSM 到达 Ability？**

## 一、玩家身上的 GAS 与战斗组件树

文件：[EscapeGameCharacter.h](../../../Source/EscapeGame/Character/EscapeGameCharacter.h)、[EscapeGameCharacter.cpp](../../../Source/EscapeGame/Character/EscapeGameCharacter.cpp)

玩家构造函数创建了一套职责正交的组件树（历史 `UAttributeComponent`、`UStateMachineComponent`、`UEscapeCombatComponent` 均已物理删除）：

```text
AEscapeGameCharacter
  ├─ 4 层 FSM 中枢
  │    ├─ UActionRequestComponent          ActionRequestComp   （Layer 1 输入边沿与双门控缓冲）
  │    ├─ UCombatWindowComponent           CombatWindowComp    （Layer 2A 心跳窗口与实例隔离）
  │    └─ UCombatActionArbiterComponent    CombatArbiterComp   （Layer 2B 唯一主态与优先级仲裁）
  ├─ GAS 核心
  │    ├─ UEscapeAbilitySystemComponent    AbilitySystemComponent
  │    ├─ UEscapeAttributeSet              AbilityAttributeSet （10 维属性唯一真相源）
  │    ├─ UCombatPostureRecoveryComponent  PostureRecoveryComp （架势延迟恢复 + 命名暂停 + 滞回）
  │    └─ UCombatReactionProfileDataAsset* ReactionProfile     （DA_Reaction_Yuno 数据资产）
  └─ 攻击运行时与周边协作
       ├─ UEscapeAttackRuntimeComponent    AttackRuntimeComp   （攻击实例、检测器池与去重）
       ├─ UEquipmentComponent              EquipmentComp       （11 槽装备与 7 维常驻 GAS 加成）
       ├─ UCombatTargetingComponent        CombatTargetingComp （锁定目标与屏幕筛选）
       └─ UCombatCameraFeedbackComponent   CameraFeedbackComp  （监听 ASC 播放本地镜头震动）
```

### 玩家授予的 10 项主动 Ability + 4 项被动 Reaction Ability

玩家在蓝图 CDO 中可配置 **10 项主动能力类**（统一继承 `UEscapeGameplayAbility`）：

| 字段名 | 默认能力类 | 职责 |
| --- | --- | --- |
| `LightComboAbilityClass` | `UEscapeLightComboAbility` | 地面 1–4 段轻击连招与起手转向 |
| `PowerAttackAbilityClass` | `UEscapePowerAttackAbility` | 独立重击 `R2` 及 `L2` 架势强化重击 |
| `StanceAbilityClass` | `UEscapeStanceAbility` | 魂系长按 `L2` 战技架势（减速 `0.65x`、派生 `R1`/`R2`） |
| `DodgeAbilityClass` | `UEscapeDodgeAbility` | 零延迟八向闪避（支持双击升格翻滚与闪避接跑） |
| `RollAbilityClass` | `UEscapeRollAbility` | 独立八向翻滚（与双击闪避共存，防跳互斥） |
| `AirAttackAbilityClass` | `UEscapeAirAttackAbility` | 空中三段跳劈（含 `MoveCancel`） |
| `ParryAbilityClass` | `UEscapeParryAbility` | 独立弹反 `L1`，成功削减攻击者架势并触发弹反后摇 |
| `ExecutionAbilityClass` | `UEscapeExecutionAbility` | 独立 `F` 键处决（`BP_GA_Execution_Yuno`） |
| `BuffAbilityClass` | `UEscapeBuffAbility` | `BuffItem` 动作与 `AN_ApplyBuff` 帧提交 |
| `DrinkPotionAbilityClass` | `UEscapeDrinkPotionAbility` | `Consumable` 喝药动作与 `AN_UsePotion` 帧提交 |

此外，`UEscapeAbilitySystemComponent::EnsurePassiveReactionAbilitiesGranted()` 会自动幂等授予 **4 项内置 C++ 被动反应能力**（直接继承 `UGameplayAbility`，归属 `Ability.Reaction.*`）：
- `UEscapeHitReactAbility`（普通四向受击、破势 `HitBreak`、被弹反后摇 `Parried`、空中三段大受击）
- `UEscapeStunAbility`（独立眩晕，唯一授予 `State.Debuff.Stun`）
- `UEscapeKnockDownAbility`（三段整合倒地、命名暂停架势恢复、起身回满架势）
- `UEscapeDeathAbility`（施加 `UEscapeDeadEffect`，站立/倒地死亡演出）

## 二、ASC、AttributeSet、Arbiter、Ability 各自管什么

| 对象 | 负责 | 不负责 |
| --- | --- | --- |
| `CombatActionArbiterComponent` | 维护唯一 `EMasterCombatState` / `EExplorationCombatMode`、两阶段原子切招、`Level 1 被动 > Level 2 主动` 抢占 | 计算伤害数值或直接修改属性 |
| `UEscapeAbilitySystemComponent` | 能力授予与激活、GameplayTag、Effect 应用、窗口/命中/处决/道具事件转发、被动反应路由与移动输入计数锁 | 连招段数、武器几何扫描与 AI 战术选招 |
| `UEscapeAttributeSet` | 保存 10 维属性、Clamp 不变量、UI 广播、`Executable` 标签、单次致死广播与 `bPostureDepleted` 守卫 | 决策激活哪个 Ability 或播哪个动画 |
| `GameplayAbility` | 激活门禁、Montage 生命周期、攻击上下文与结束清理 | 直接写目标 C++ 浮点成员变量 |

## 三、ActorInfo 与初始化时序

GAS 的 Ability 需要知道 `OwnerActor`（能力归属者）、`AvatarActor`（能力表现的 Pawn）与 `ASC`。当前项目玩家与敌人均采用：

```cpp
AbilitySystemComponent->InitializeAbilityActorInfo(this, this);
```

玩家为了覆盖 UE 中 `BeginPlay` 与 `PossessedBy` 先后顺序差异，在两处均调用幂等入口 `InitializeGASActorInfo()`：

```text
BeginPlay / PossessedBy(HasAuthority)
  ↓
InitializeGASActorInfo()
  ├─ Owner/Avatar 变更时初始化 ActorInfo
  ├─ 绑定 ASC->SetReactionProfile(ReactionProfile)
  ├─ 幂等授予 4 项被动 Reaction Ability 与 10 项主动 Ability（bConfiguredAbilitiesGranted 防重）
  ├─ 绑定 AttributeSet->OnDeathRequested 与 Action.State.Dead 标签监听
  └─ 通知 EquipmentComp->ReapplyAllGASModifiers() 恢复装备常驻加成
```

## 四、玩家输入怎样经 4 层 FSM 到达 Ability

旧版“输入函数直接调用 `ASC->TryActivateAbilitiesByTag`”已升级为 4 层解耦流（[EscapeGameCharacterInput.cpp](../../../Source/EscapeGame/Character/EscapeGameCharacterInput.cpp)）：

```text
Enhanced Input（R1 / R2 / L2 / L1 / Dodge / Roll / F 处决 / Jump / Interact）
  ↓
UActionRequestComponent（记录按下/松开边沿、防连发屏蔽、带 TTL 的双门控预输入缓冲）
  ↓
UCombatActionArbiterComponent（查询当前主态、窗口 AllowLatch/AllowEmit 与两阶段原子切招预检）
  ↓ 允许切招时先取消旧主动能力，再调用：
ASC->TryActivateAbilitiesByTag(...)
  ↓
UEscapeGameplayAbility::CanActivateAbility / ActivateAbility
```

这也意味着：不要从输入回调中绕过 Arbiter 手动创建或直接激活战斗 Ability；处决已由 `IA_Execution`（`F` 键）独占，左键 `R1` 不再自动吸附处决。

## 五、敌人与 Boss 的初始化方式

文件：[AICharacter_1.h](../../../Source/EscapeGame/AI/AICharacter_1.h)、[EscapeMeleeEnemyCharacter.h](../../../Source/EscapeGame/AI/Enemies/EscapeMeleeEnemyCharacter.h)、[EscapeBossCharacter.h](../../../Source/EscapeGame/AI/Boss/EscapeBossCharacter.h)

```text
AAICharacter_1（实现 IAbilitySystemInterface / IEscapeCombatDamageable / IEscapeCombatTargetable）
  ├─ UEscapeAbilitySystemComponent + UEscapeAttributeSet（初始值直接在蓝图默认值配置）
  ├─ UCombatPostureRecoveryComponent + UCombatReactionProfileDataAsset* ReactionProfile
  ├─ 4 层 FSM（ActionRequestComp / CombatWindowComp / CombatArbiterComp）+ AttackRuntimeComp
  ├─ 子类 AEscapeMeleeEnemyCharacter（普通持械小怪，如 BP_Enemy_Katana）
  └─ 子类 AEscapeBossCharacter（挂载 UBossTacticalBrainComponent，默认开启常驻基础韧性）
```

旧 `UAttributeComponent` 已彻底删除，不再存在“启动时从旧组件拷贝 MaxHealth”或“反向同步健康镜像”的过渡逻辑。敌人在 `BeginPlay` 初始化 ActorInfo、同步 `ReactionProfile`、授予启动能力与 4 项被动反应能力，并监听 `OnDeathRequested` 进入统一死亡清理与 `OnEnemyDefeated` 真实击杀广播。

## 六、当前运行模式的现实限制

`UEscapeAbilitySystemComponent` 构造函数仍保持：

```cpp
PrimaryComponentTick.bCanEverTick = false;
SetIsReplicatedByDefault(false);
```

当前架构面向单机动作 RPG 体验组织，未实现多客户端预测、服务端回滚或网络属性复制；相关扩展需另行设计网络同步层。

## 这一章读完后应该能回答

1. 玩家身上的 4 层 FSM 组件与 GAS 组件各自承担什么边界？
2. 为什么被动反应能力要与主动战斗能力分成 `Ability.Reaction.*` 和 `Ability.Combat.*` 两条线？
3. `InitializeGASActorInfo()` 为什么需要在 `BeginPlay` 与 `PossessedBy` 两处幂等调用？
4. 为什么输入不能绕过 `CombatActionArbiterComponent` 直接调用 `ActivateAbility`？
5. 敌人的生命、攻防与受击配置现在分别存储在哪里？
