# 道具与动画通知桥接清单

本文承接 C01、C02、A03，保留道具装配入口、消费契约和运行证据缺口；不新增业务规则。
当前职责与总体状态见[战斗运行架构](../../Architecture/Combat/combat_runtime_overview.md)；配置、构建与通知装配沿革见[道具动画历史](../../History/project_technical_evolution.md#item-animation)。

## 操作入口与数据装配

以下物品资产、原生类引用与配置值来自 2026-11-10 的保存回读记录，本次未重新连接编辑器确认它们是否又被调整。运行时属性路径已按 11 月 13 日迁移及现有治疗源码修正。

- 背包 UI/快捷栏通过 `InventoryComponent.UseItem` 发起使用；按 R 读取 `CurrentSelectedSlotIndex`，必须先拾取并选中目标槽位。
- 喝药验收可将 `/Game/临时目录/Items/BP_HealingPotion` 拖入关卡；其父类为 `PickupData`，表为 `DT_ItemData`、ItemID 为 `HealingPotion`、数量为 1，WorldMesh 暂用引擎 Sphere。
- `DT_ItemData.HealingPotion` 为 Consumable，逻辑指向 `DA_Logic_HealingPotion`；`ItemAction_Healing` 的 `HealAmount=25`、`bConsumeOnUse=true`。实际恢复量来自治疗 DA，旧 `RestoreHealthAmount` 不参与此使用流程。
- `DT_ItemData.Boost` 为 BuffItem，逻辑指向 `Da_Logic_Boosting`；`BP_BoostPotion` 拾取时重新读行。已有背包快照/旧存档不会因改表自动迁移。
- `BP_Yuno.BuffAbilityClass` / `DrinkPotionAbilityClass` 分别使用原生 `EscapeBuffAbility` / `EscapeDrinkPotionAbility`，通过 `GrantConfiguredAbilities` 授予；实例 ASC 与实际 UI 接线仍需运行核验。
- 使用角色需有 ASC、CharacterMovement、SprintComponent、Mesh/AnimInstance。单独播放 Montage 不会建立 Buff 或喝药动作上下文。

## Buff：启动成功扣数量，Notify 应用效果

调用链：`UseItem → ItemLogic.OnUse → StartBuffAction → ASC → Buff Ability → Montage → AN_ApplyBuff → ASC.NotifyBuffCommit → Ability 校验/去重 → ApplyBuff → SprintComponent.ApplyTimedSpeedBuff`。

| 项目 | 装配与行为契约 |
| --- | --- |
| 消费时机 | `bConsumeOnUse=true` 时，Buff 动画成功启动即扣一份；Notify 前中断无效果，但不退款 |
| 地空动画 | Boosting 的 Ground/Air Montage 分别指向临时目录 Buff/Buff Air；两个 Montage 各一个 `AN_ApplyBuff_C`，父类为 `UAN_ApplyBuff` |
| 参数与来源 | 保留倍率 1.5、持续 15 秒；参数须为有限正数，来自 Boosting 定义，表内 `SpeedBoostAmount` 等不自动驱动效果 |
| 类型与合成 | 当前以 `GetClass()` 标识类型；同类不同 DA 共用类型。同类型刷新持续时间并保留倍率，不同类型倍率相乘；独立共存需核对派生类配置 |
| 状态变化 | 地空变化立即中断；Notify 后不回滚效果。运行结果尚待核验 |

## Consumable：预留后由喝药 Notify 提交

所有 `EItemType::Consumable` 进入喝药 Ability；非 Consumable 经原有 `OnUse` 分发，BuffItem 启动 Buff 动画。Consumable 表示当前喝药入口，不能当作“是否扣数量”的总开关。

| 项目 | C02 事务约定 |
| --- | --- |
| 启动检查 | `UItemDefinition::CanUse` 只在开始前检查物品和使用条件；治疗在此检查满血，Notify 后 `OnUse` 直接应用效果，不重复检查满血 |
| 预留身份 | Inventory 用 `FGuid` 动作编号保存 ItemID 与 `FItemData` 快照，并按 ItemID 锁定数量；换 Slot 不改变预留对象，普通移除不能消费已预留数量 |
| 动画选择 | BP_Yuno 静止/Walk/Run 分别引用临时目录 Drink_Potion 下的三个对应 Montage；Ability 按地面移动/实际冲刺状态选择 |
| 正式提交 | Notify 校验当前动作、预留身份和来源后，效果与正式扣除各执行一次；旧 `UseItem` 路径不得再额外扣一份 |
| 帧前取消 | 无效果、不扣数量、释放预留；播放失败和移动状态变化走同一取消收尾 |
| 帧后取消 | 保留效果与扣除，不退款、不回滚；提交态防止回调重入和重复消费 |
| 结束清理 | `EndAbility` 释放未提交预留；仅解除自身持有的通知绑定，组件 `EndPlay` 清理残留委托 |
| 治疗落点 | 经 GAS `HealthRecovery` Effect；当前治疗源码要求 Escape ASC 和 AttributeSet，缺失时拒绝。旧 AttributeComponent 镜像与无 ASC 回退已随属性统一移除，见[现行属性指南](../../Reference/Guides/character_attribute_defaults.md) |

通知链：`AN_UsePotion → ASC.NotifyPotionCommit → OnPotionCommitRequested`。通知只发送来源 Mesh、动画与 Montage 实例编号，不直接访问背包或修改药效。
单播接收函数以 `BindUObject` 绑定，签名为 `bool(USkeletalMeshComponent*, UAnimSequenceBase*, int32 MontageInstanceId)`；不做逐帧轮询。
接收者验证活动动作、预留身份、Mesh、Montage 和实例编号，负责单次提交并拒绝重复请求；ASC 转发不替代这些校验。
无接收者时返回失败并记录警告，不产生药效或数量变化；编辑器预览不发送运行时提交。
移动类别变化以 0.05 秒低频计时器检测，并在 Notify 同步复核；这一中断时序仍待 PIE 核验。

## 通知位置与收尾约束

- 历史审计读数：Buff 地面约 0.335776240 秒、空中约 0.340844065 秒；喝药静止约 0.516666651 秒、Walk 约 0.452759951 秒、Run 约 0.220472366 秒。它们不覆盖后续用户调整，本次不回写帧位。
- 不按旧 24/25 帧约定移动 Buff，不把喝药通知对齐整帧；每个喝药变体应只有一个原生 `AN_UsePotion`，无 NotifyState。
- 通知父类带 `bIsNativeBranchingPoint=true`；界面显示 Queued 不推翻 `FAnimNotifyEvent::IsBranchingPoint` 的判断，不需在通知蓝图重复施加效果。
- Montage Task 收尾使用 `TaskOwnerEnded()` 并先移除本 Ability 回调；门禁拒绝旧 Notify/重复结束，再解除 ASC 动作占用。引擎依据与修复证据边界见历史。

## 尚缺的运行证据

- 已记录用户 C++ 成功构建及资产保存回读；这些不能替代运行验证，也不意味着新增表行已进入背包。
- Buff：实际 UseItem/UI 入口、实例 Ability 授予、启动扣数量、Notify 效果、地空中断、同类刷新及不同类合成尚待核验。
- 喝药：拾取与选槽后 R 发起、来源身份拒绝/去重、Notify 单次扣除与效果、帧前释放预留、帧后不回滚及移动中断尚待核验。
- 治疗：实际恢复量、生命上限钳制与 HUD 单次通知在所引用记录中尚缺运行证据；旧生命镜像不再列为现行要求。
- 本清单不把历史“待编译”沿用为当前阻塞；后续证据写入统一架构入口，历史报告路径见[技术迭代记录](../../History/project_technical_evolution.md#item-animation)。
