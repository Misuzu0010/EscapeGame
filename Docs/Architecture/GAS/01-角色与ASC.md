# 01 角色、ActorInfo 与 ASC

这一章只回答一个问题：**GAS 到底挂在谁身上，什么时候开始知道自己的 Owner 和 Avatar？**

## 一、玩家身上的 GAS 组成

文件：[EscapeGameCharacter.h](../../../Source/EscapeGame/Character/EscapeGameCharacter.h)、[EscapeGameCharacter.cpp](../../../Source/EscapeGame/Character/EscapeGameCharacter.cpp)

玩家构造函数创建了三类和 GAS 直接相关的对象：

```text
AEscapeGameCharacter
  ├─ UEscapeAbilitySystemComponent  AbilitySystemComponent
  ├─ UEscapeAttributeSet            AbilityAttributeSet
  └─ UCombatPostureRecoveryComponent PostureRecoveryComp
```

同时还创建了 `UCombatTargetingComponent`，它不是 GAS 对象，但 PowerAttack 和 Execution 会从它读取目标。

玩家还保存五个可在 CDO/Blueprint 中覆盖的 Ability 类：

- `LightComboAbilityClass`
- `PowerAttackAbilityClass`
- `DodgeAbilityClass`
- `ParryAbilityClass`
- `ExecutionAbilityClass`

这些字段只是“要授予哪种 Ability”的配置，不代表 Ability 已经激活。

## 二、ASC、AttributeSet、Ability 各自管什么

可以把它们想成三个岗位：

| 对象 | 负责 | 不负责 |
| --- | --- | --- |
| ASC | 能力授予和激活、GameplayTag、Effect 应用、窗口/命中事件转发 | 具体的连招段数和攻击公式 |
| AttributeSet | 保存属性数值、Clamp、死亡事件、架势派生状态 | 选择使用哪种 Ability |
| GameplayAbility | 激活门禁、Montage 生命周期、目标判断、何时应用 Effect | 直接把目标 C++ 成员变量改成某个数 |

当前项目的 `UEscapeAbilitySystemComponent` 只放项目级胶水，例如：

- `InitializeAbilityActorInfo`
- `ApplyCombatEffectToTarget`
- `BeginCombatWindow` / `EndCombatWindow`
- `NotifyAttackTrace`
- 活动 Parry、LightCombo、Execution 的引用管理

具体攻击规则仍然在各自 Ability 里。

## 三、ActorInfo 是什么

GAS 的 Ability 需要知道三件事：

```text
OwnerActor  —— 这套能力归谁所有
AvatarActor —— 这套能力当前表现在哪个角色身上
ASC         —— 从哪里读取 Tag、属性和能力
```

本项目玩家使用：

```cpp
AbilitySystemComponent->InitializeAbilityActorInfo(this, this);
```

也就是 Owner 和 Avatar 暂时都是玩家角色本身。后续如果把 ASC 移到 PlayerState，Owner/Avatar 才会分开；当前代码不是这种架构。

## 四、玩家的初始化时序

玩家有两个入口，是为了应对 UE 生命周期先后差异：

```text
BeginPlay
  ↓
InitializeGASActorInfo
  ↓
如果 Owner/Avatar 变化，调用 ASC 初始化
  ↓
服务器尝试 GrantConfiguredAbilities
```

服务器 Possess 也会走一次：

```text
PossessedBy
  ↓
HasAuthority()
  ↓
InitializeGASActorInfo
```

`bConfiguredAbilitiesGranted` 防止 `BeginPlay` 和 `PossessedBy` 两条路径重复授予同一批 Ability。

授予代码的核心逻辑是：

```cpp
for (const TSubclassOf<UGameplayAbility>& AbilityClass : AbilityClasses)
{
	if (AbilityClass)
	{
		AbilitySystemComponent->GiveAbility(
			FGameplayAbilitySpec(AbilityClass, 1, INDEX_NONE, this));
	}
}
```

注意：`GiveAbility` 是“把能力放进 ASC”，不是“立即执行能力”。输入或行为树后面还要通过标签请求激活。

## 五、玩家输入怎样找到 Ability

玩家输入回调在 `EscapeGameCharacter.cpp` 中完成标签转发：

```text
AttackAction
  ↓
Input_LightAttack
  ↓
有 PowerAttackReady 时先尝试 PowerAttack
  ↓ 失败则尝试 LightCombo
  ↓
ASC->TryActivateAbilitiesByTag(...)
```

闪避、弹反、处决也是同样的路径：

```text
输入回调
  ↓
构造 Ability Tag
  ↓
ASC->TryActivateAbilitiesByTag
  ↓
GAS 检查 Ability 自身门禁和阻塞 Tag
  ↓
CanActivateAbility / ActivateAbility
```

这也是为什么 GameplayTag 字符串一旦改名，输入、Ability 资产和测试可能一起断掉。

## 六、敌人的初始化方式

文件：[AICharacter_1.h](../../../Source/EscapeGame/AI/AICharacter_1.h)、[AICharacter_1.cpp](../../../Source/EscapeGame/AI/AICharacter_1.cpp)

基础敌人同样持有：

```text
AAICharacter_1
  ├─ UEscapeAbilitySystemComponent
  ├─ UEscapeAttributeSet
  └─ UCombatPostureRecoveryComponent
```

敌人在 `BeginPlay` 中初始化自己的 ActorInfo：

```cpp
AbilitySystemComponent->InitializeAbilityActorInfo(this, this);
```

然后把旧 `UAttributeComponent` 的初始最大生命值迁移到 GAS：

```text
旧 AttributeComponent.MaxHealth
  ↓ 只在初始化时读取
GAS MaxHealth / Health
```

运行时的 Health 以 GAS 为唯一事实来源，旧组件只接收 `OnHealthChanged` 做兼容镜像。这一点很重要：不要因为旧组件还存在，就认为现在有两套可以同时写入的 Health。

## 七、当前运行模式的现实限制

`UEscapeAbilitySystemComponent` 构造函数当前设置：

```cpp
PrimaryComponentTick.bCanEverTick = false;
SetIsReplicatedByDefault(false);
```

所以当前代码明显按本地单机 Demo 和本地验证路径组织，并不是完整的网络 GAS 方案。阅读时不要把它误解成已经具备服务器预测、复制和多客户端同步。

## 这一章读完后应该能回答

1. 谁创建 ASC 和 AttributeSet？
2. 谁调用 `InitAbilityActorInfo`？
3. 谁在服务器上授予默认 Ability？
4. 输入为什么不能直接调用 Ability 的 `ActivateAbility`？
5. 敌人的旧 Health 组件现在扮演什么角色？
