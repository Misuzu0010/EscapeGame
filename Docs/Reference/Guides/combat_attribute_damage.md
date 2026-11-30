# 战斗属性与三类结算规则

2026-11-13，主角色 `AEscapeGameCharacter`、主敌人 `AAICharacter_1` 及其 GAS 攻击能力统一读取 `UEscapeAttributeSet`。玩家、普通敌人和 Boss 各有自己的属性集。

## 普通生命伤害

```text
普通伤害 = max(攻击者 AttackPower × 动作 DamageMultiplier − 目标 Defense, 0)
暴击伤害 = 普通伤害 × (攻击者 CriticalDamage / 100)
```

`CriticalChance` 使用 0～100 的百分比，`CriticalDamage = 150` 表示 1.5 倍暴击。攻击力、防御力不能为负，暴击伤害最低为 100。

攻击者 ASC 创建 GameplayEffect Spec，执行器通过 GAS 属性捕获读取攻击者的攻击力、暴击属性及目标防御，包含装备和 Buff 的聚合修正。捕获定义只构造一次。普通入口 `ApplyAttackEffectToTarget` 只接收动作倍率，不能直接指定最终扣血量；缺少参与方 ASC 或属性集时拒绝结算。

旧受击接口仍负责转交命中信息，但已改为由真实攻击者 ASC 发起效果，避免将受击者误当作属性捕获来源。

## 架势削减与击破

架势独立计算：`Posture = max(Posture − PostureDamage, 0)`，不套用普通生命伤害的攻击力、防御力和暴击公式。一击可以同时造成生命与架势伤害；即使生命伤害被防御减至零，仍可削减架势。

`Posture`、`MaxPosture` 保存在 AttributeSet。现有规则在架势归零且最大架势大于零时派生 `State.Status.Executable` 标签；架势恢复仍经过 GAS 和既有恢复组件。击破后的控制、表现与恢复时机沿用现有逻辑，本次没有另定规则。

动作上的 `PostureDamage` 是本次攻击的配置参数，不是另一份角色属性存储。本次没有增加“架势攻击力”或“架势防御力”属性。

## 处决

处决使用专用的 `ApplyExecutionDamageToTarget` 接口及 `Data.SetByCaller.ExecutionDamage`，不套用普通攻防、暴击公式，最终仍通过 GAS 修改目标 AttributeSet 的生命值。

具体规则按用户要求暂缓重新设计：现有普通目标固定处决伤害、Boss 最大生命值比例伤害，以及命中后的架势恢复流程暂时保留。独立结算不代表再建立一套角色生命数据。

三类输出目前复用瞬时 GameplayEffect 执行器；处决有独立接口和数据键，架势有独立输出属性。现有无敌标签仍会拦截该执行器的生命、架势和耐力输出。

## 配置位置与迁移

角色蓝图 → 类默认值 → `Combat | GAS` → 战斗属性集，编辑攻击力、防御力、暴击率和暴击伤害。动作资产或对应攻击能力只配置倍率、架势伤害等动作参数。

已移除主战斗链中武器与动作的 `BaseDamage`、攻击能力的固定普通 `Damage`、攻击者接口的 `GetBaseDamage` 及通用直接伤害键。武器导入工具不再配置基础伤害。今后装备需要增加攻击力时，应通过 GAS 修改 AttributeSet。

本次保存并回读的攻击力：BP_Yuno 保留用户已设的 40；BP_Enemy_Base、BP_Enemy_Katana、BP_ThirdPersonCharacter 为 20；Boss 为 25。原占位暴击伤害 0 已迁移为 150，防御与暴击率保持原配置。

Yuno 四段轻击倍率已由旧基础伤害按基准 20 换算为 `0.75、1、2.25、1`。在攻击力 40、目标防御 0、未暴击时，伤害分别为 `30、40、90、40`。该换算保留动作之间的强弱比例，并使用户配置的攻击力正式生效。重击原生倍率为 1.5，空中攻击、敌人近战及 Boss 攻击原生倍率为 1。

一次性迁移工具为 `Tools/Editor/migrate_combat_attribute_sources.py`。本次已执行成功；记录与迁移前备份位于 `Saved/UE_MCP_Bridge/attribute-damage-migration/`。重复执行会读取完成记录。工具需要旧模块仍保留旧字段才能首次迁移，新模块中首次执行会在写入前停止；它不是运行时兼容通道。旧字段的二进制序列化记录可能要在加载新类并重新保存资产后才清除。

## 验证范围

`EscapeGameEditor / Win64 / Development` 编译、链接成功，属性迁移阶段的模块产物为 `6317` 后缀，删除 Variant 示例后的最新模块为 `6318` 后缀；同时编译了更新过接口调用的现有测试源码，没有运行测试或 PIE。

当前打开的编辑器没有由本次构建触发模块重载。保存未保存资产并重新启动编辑器，才能加载新的反射字段、接口及属性面板。运行效果尚未通过 PIE 验证。

本次覆盖 BP_Yuno 和主敌人使用的主战斗框架。随后已按用户要求删除 `Variant_Combat`、`Variant_Platforming`、`Variant_SideScrolling` 三套示例源码及资源，示例角色中的独立生命与伤害通道随之移除。仍被主角色使用的示例交互输入与 Drop 输入已迁到 `/Game/Input/Actions/IA_InteractCharacter` 和 `/Game/Input/Actions/IA_Drop`，并保存引用方。
