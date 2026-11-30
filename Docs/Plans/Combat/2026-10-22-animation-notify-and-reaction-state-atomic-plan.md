# 动画通知与受击状态任务导航

原计划日期：2026-10-22；整理日期：2026-11-13。

本页保留任务 ID、已确认契约和证据缺口。各日期的实施过程归入[项目技术迭代过程](../../History/project_technical_evolution.md#animation-notify)，当前职责与证据只维护于[战斗运行时入口](../../Architecture/Combat/combat_runtime_overview.md)。本次没有重新验收源码或资产，不将历史未勾选项直接认定为未实现。

相关资料：[原设计](../../Designs/Combat/2026-10-22-animation-notify-and-reaction-state-design.md)、[检测解耦设计](../../Designs/Combat/2026-10-23-attack-detection-decoupling-design.md)、[资产矩阵](../../Reference/Build/advanced-combat-asset-assembly-matrix.md)。旧设计的历史基线不覆盖后续修正。

## 范围与证据口径

- 通知只提供时机和来源身份；效果、受击判断、数量变更和生命周期由接收者处理。
- 这里保留原已确认契约，不构成新业务规则授权；差异应结合源码、当前用户决定和历史来源判断。
- 未证实的运行问题留作以后获得授权后的定位依据；本轮不执行这些检查，也不要求新增测试。
- UE 编译由用户执行，历史成功只覆盖对应批次；源码、资产回读、构建与运行结果分别记录。
- 二段跳、土狼时间、跳跃缓存与二跳 Montage 暂缓；Boss AI、伤害公式和双人处决规则不在本页扩展。
- `Variant_Combat` 残留不在原计划的新战斗接口接线范围内。

## 任务依赖

```text
A01 动画清册 → A02 战斗通知
            → B01 受击结果 → B02 优先级 → B03 硬直 → B04 倒地
            → C01 Buff / C02 喝药 → A03 道具通知
B02/B03/B04 → A04 配置；全部任务 → D01 证据归档
```

## A01：Montage、骨架和输出链

- 记录逐角色的最终资产、Skeleton、Slot、AnimBP 输出、Root Motion、长度与方向映射；候选存在或同名不证明可配对。
- Dodge 与接跑/停步演变统一见[移动迭代](../../History/project_technical_evolution.md#movement)。原方向契约为相对角色朝向的最近八方向，分界 ±22.5°，无方向使用前向。
- 11 月 10 日 Parry 尝试动作确认固定使用可配置 Parry_R，取代按尚未发生的命中选择左右。
- 玩家 Stun 曾确认由 AnimBP 的 Stunned 状态复用 Hit Break Sequence；存在动画不证明存在 `ApplyStun` 施加方。
- Execution_02/03 与 Target_02 仅是旧候选。11 月 10 日用户已将双人兼容配对延至后续 AI 动画任务，不按名称强填引用。

证据缺口：逐角色视觉、Root Motion、武器位置、双人匹配，以及实际关卡/生成实例覆写。

## A02：战斗窗口和处决通知

- 无敌使用 `ANS_CombatWindow` / `Window.Combat.DodgeIFrame`；弹反使用 `Window.Combat.Parry`。
- 历史装配为 60 fps：普通 Dodge 与 Dodge_To_Run 第 18–34 帧，Parry_R 第 8–20 帧，Parry_L 第 0–6 帧；保留第 0 帧引擎偏移，不因显示差异移动通知。
- 处决伤害只由玩家 Montage 的单次 `AN_ExecutionHit` 提交，目标 Montage 不承担伤害通知。
- 用户已有帧位保留；轻/重击取消窗口、Queued Combo 与武器检测职责见[近战生命周期](../../History/project_technical_evolution.md#melee-lifecycle)。

证据缺口：窗口边界、几何命中后的弹反拦截、取消、中断与单次结算，不能用资产回读替代。

## B01：结算后的受击结果

- 完整生命/架势结算后，目标端获得一致结果并请求一次判断，避免兼容入口重复扣数值或重复请求。
- 生命或架势任一实际变化可触发判断，纯架势伤害也适用；无实际架势变化不制造破势/倒地。
- 结果携带实际变化、攻击/受击分类和来源；Notify 不是伤害结果来源。
- 处决沿独立流程，不附加普通 Hit/Hit Break；当前对象职责以统一战斗入口为准。

证据缺口：跨兼容入口是否仍只有一次请求和一次结算。

## B02：受击优先级与资格

1. Death 优先，同次致死不再播放 Hit、Hit Break 或 Knock Down。
2. Posture 实际从正值降至零进入 Knock Down；已为零的后续生命伤害不重启倒地。
3. 有效 Stun 优先于 Hit/Hit Break。
4. 仅明确启用架势的角色应用其配置阈值，不由缺项推导统一默认值。
5. 首次从阈值以上跌至严格低于阈值可触发 Hit Break，等于阈值不触发；实际恢复至严格高于阈值才重获资格，倒地不提前重置。
6. 其余为普通 Hit；相对来源选择最近 F/B/L/R，分界 ±45°；普通/Large 档来自配置，不按伤害临时推算。

- 普通 Hit 中首次破势可被 Hit Break 抢占并重新计时；持续低于阈值的后续命中不重复触发。
- 站立致死使用普通/Large 死亡配置；倒地致死 B/F 映射逐角色配置。历史玩家为 Front/Left→B、Back/Right→F，不向其他角色硬套。
- 空中 Large Hit 为 To_Air→Floor_Loop→Floor_End，接触可行走地面后进 End；重复命中不重播 Loop、不刷新计时。Hit Break 可抢占，结束仍滞空则恢复 Loop。
- Death/Knock Down 抢占清理旧计时与动画；普通空中 Hit 结束后恢复 AnimBP 默认空中状态。

证据缺口：资格重置、纯架势变化、同次致死和空中链抢占的实际结果。

## B03：Hit、Hit Break 与 Stun 生命周期

- 原默认 Hit 0.2 秒、Hit Break 0.5 秒，可按角色覆盖；Stun 时长逐施加方配置，不设统一默认值。
- 仅忽略移动输入，不改模式/速度，保留重力和击退。输入锁采用计数，只成对持有/归还自身一份。
- 重复同类命中照常伤害，不重播或刷新原计时；新 Stun 也不刷新已有 Stun。
- 架势归零转倒地，死亡立即抢占；动画失败仍须收尾，EndPlay 清理委托、计时、动画和自有锁。

证据缺口：与其他输入锁共存、失败播放、旧回调清理及 Stun 实际来源。

## B04：Knock Down 生命周期

- Start 完成进 Loop，原默认至少 2 秒且可覆盖；未满已落地仍等，已满仍滞空则等脚底接触可行走地面后进 End。
- End 完成回 Idle；Start/Loop/End 任一阶段致死立即切 Death。
- 重复倒地不刷新计时，倒地忽略 Stun，生命伤害不改变当前动画/计时；架势沿原系统恢复。
- 结束释放自有输入/移动限制，旧动画回调不得覆盖 Death/Idle。

证据缺口：最短 Loop 与落地组合、死亡抢占、重复命中和架势恢复配合。

## C01：Buff 单次提交

- 单次 `AN_ApplyBuff` 只转发来源；地面/空中变体共享效果，开始记录变体，地面状态变化时中断。
- 成功启动对应 Montage 且动作活动时返回成功并消费一份；失败不扣。Notify 前中断不生效但不退款，提交后不回滚。
- 校验来源 Mesh、Montage 和实例，一次动作只提交一次，拒绝过期或其他动画的通知。
- 同类型速度 Buff 重施刷新时长并保留倍率，不同类型倍率相乘；数值与时长来自配置。

## C02：喝药预留、提交与释放

- 条件仅启动前检查；稳定 ItemID/FGuid 预留一份，不只记录可交换 SlotIndex；普通移除保护预留量。
- 按静止/行走/奔跑选 Montage；移动分类变化中断。Notify 校验活动动作、来源和预留身份后单次提交效果与数量。
- 帧前取消释放、不生效/不扣量，帧后中断不回滚；不新增“效果无法应用就退款”规则。
- 覆盖失效 Owner、背包销毁、重复 Notify、动画替换和回调重入；提交与释放互斥且恰好一次。
- `Consumable` 接喝药，`BuffItem` 保留 C01，其他物品沿兼容入口；不混淆两种消费时机。

历史和配置分别见[道具迭代](../../History/project_technical_evolution.md#item-animation)、[桥接清单](2026-10-23-item-animation-bridge-checklist.md)。证据缺口为前后取消、移动分类变化、治疗与单次扣量。

## A03：道具通知装配

- Buff Ground/Air 各一个正确单次通知，旧 24/25 帧要求已作废，沿用户现有帧位。
- 静止/Walk/Run 喝药各对应一个 `AN_UsePotion`，记录移动分类、Skeleton、Slot、Root Motion 和时间，不按文件名互换。
- 原生 Branching Point 标志与编辑器 Queued 显示分别理解，不为显示值改资产。

## A04：角色配置完整性

- 核对启用架势的角色、各自阈值、硬直/倒地时长和动作引用，未知项明确为配置阻塞。
- 历史三角色阈值从 100 改为 30，为避免与默认满架势 100 及严格跨阈值冲突；30 是当时可编辑配置，不是全局常量。
- Stun 独立时长来自施加方，动画或状态布尔存在不证明普通攻击能施加它。

## D01：证据归档与遗留项

- 编译只记录对应批次及实际模块加载，不用 11 月 9/10 日成功覆盖后来代码。
- 原文含资产回读和部分近战采样日志，未提供完整计划运行/视觉验收通过证据；处决配对明确延后。
- 历史定向边界：阈值 30 时 `50→20` 首次破势、`20→10` 不重复、`10→0` 倒地；恢复 30 不重置，恢复 40 后 `40→20` 重获资格，同次致死优先 Death。
- 未证实项统一见[战斗入口](../../Architecture/Combat/combat_runtime_overview.md)。以后获授权时选具体任务与源码批次，不重跑整套旧流程。

历史来源：[Montage 审计](../../DevelopmentLogs/2026-10-23-animation-notify-montage-editor-audit.md)、[近战记录](../../DevelopmentLogs/2026-11-09-player-melee-lifecycle-followup.md)、[移动日志](../../DevelopmentLogs/2026-11-10-jump-cancel-and-dodge-run.md)。
