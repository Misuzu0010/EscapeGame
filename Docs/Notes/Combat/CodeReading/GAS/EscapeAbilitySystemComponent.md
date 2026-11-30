# 定义多播委托
```cpp
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnEscapeCombatWindowChanged, FGameplayTag, WindowTag);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnEscapeCombatTraceRequested, FName, DamageSourceBone);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnEscapeCombatHitResolved, FEscapeCombatHitResolvedData, HitData);

```
广播当前窗口Tag 还有受伤的骨头部分

再加上受到伤害的Actor需要接收的数据

可能还要做一个伤害去重

# FEscapeCombatHitResolvedData
作为每一次接收到Hit的时候 发送给后端的数据包

# UEscapeAbilitySystemComponent
作为父组件AbilitySystem的继承

# ApplyCombatEffectToTarget

安全处理传入的伤害数据
首先 通过声明局部变量
```cpp
const float SafeDamage = FMath::Max(0.f, Damage);
	const float SafePostureDamage = FMath::Max(0.f, PostureDamage);
	const float SafeStaminaCost = FMath::Max(0.f, StaminaCost);
```
获得一个下限为0的安全伤害数值

当我们出现负数伤害值的时候 会由于这个预处理导致不造成伤害

这里设计的巧妙之处在于 当被攻击方收到的伤害类型数值均为0的时候

函数便会返回false 表示当前受击角色不会受到伤害

处理完数据之后 我们选择用

# BeginCombatWindow

接收到外界传来的WindowTag之后 对这个tag做广播 并且给Actor挂上
AddLooseGameplayTag(WindowTag)

# EndCombatWindow

同上的相反操作

# NotifyAttackTrace

接收DamageSourceBone 通过OnCombatTraceRequested广播tag

# NotifyCombatHitResolved

接收FEscapeCombatHitResolvedData& HitData 通过OnCombatHitResolved广播Data

# RegisterActiveParryAbility

注册弹刀能力


      

