# 玩家重击长按输入与第四段轻击循环

本次按用户要求实现核心战斗规则：本轮四段轻击各造成一次实际生命伤害，第四段约第 45 帧解锁一次重击；左键按住至少 0.3 秒后松开释放。用户另行确认保留重击的锁定目标及 120 距离限制。

## 当前行为

- 没有重击资格时，按下左键立即提交轻击。有资格且当前允许接重击时，等待松开区分短按与长按：不足 0.3 秒提交轻击，达到阈值则尝试重击。持续时间使用游戏时间，不新增 Tick 或轮询计时器。
- 第四段的 `ANS_ComboWindow` 从 0.75 秒到 3.25 秒。实际源动画采样率回读为 60 fps，因此起点为第 45 帧。默认允许窗口内继续轻击立即播放第一段并重置本轮命中记录，可通过“允许第四段循环轻击”开关禁用。
- 默认要求四段各命中一次。命中用四位掩码记录，每段只占一位。一段打中多个敌人不能代替其他段；空挥、无敌和弹反不计入。没有要求四段必须命中同一个敌人。关闭“重击需要四段全部命中”后，只需推进到第四段资格窗口即可解锁；仍不会在第四段窗口前发放资格，每轮仅发放一次。
- 资格沿用临时目录轻击 Ability 的 `PowerAttackReadyDuration=5` 秒，成功释放后消费一次。短按继续轻击不会消费已取得的资格；下一轮命中记录独立计算。重复获得资格只刷新期限，不叠加标签计数。
- 重击默认要求锁定存活 GAS 敌人、距离 120 和原有前方角度校验。要求锁定时，长按释放的目标无效则保留资格，不自动改为轻击。关闭“重击需要锁定目标”后允许无锁定、无目标空挥并消费资格，实际命中依旧经过武器轨迹、距离和角度校验，每个接触到的有效目标在该重击内只结算一次。重击只允许从第四段开放窗口接管活动轻击，或在轻击已结束时释放。
- 取消输入、轻击被打断，以及成功发动闪避、弹反或处决时，清掉当前左键按住状态，避免之后松开回放旧输入。

## 代码与资产

角色在 `Started/Completed/Canceled` 三个输入事件分别接收按下、松开和取消。`PowerAttackHoldSeconds` 默认 0.3 秒。连招 Ability 负责命中计数、资格和第四段立即循环，ASC 只转发输入、查询接管条件并管理资格期限。换段先关闭旧窗口、停止检测、解绑旧任务回调，再启动新 Montage；接重击通过原有 Ability 取消路径清理轻击。

工作区同时更新了前三段的衔接规则：有缓存输入时在各段输入窗口自然结束处换段。本次保留该实现及用户当前修改的窗口长度，没有恢复历史上的“整段播完再接段”。

| 配置 | 当前资源 |
| --- | --- |
| 轻击 Ability | `/Game/临时目录/BP_GA_LightCombo_Yuno` |
| 轻击数据 | `/Game/临时目录/DA_Anim_LightCombo_Yuno` |
| 四段轻击 | `/Game/临时目录/Montage/Light_Attack/AS_Combo_Attack_05_01_Seq_Montage` 至 `05_04` |
| 新建重击 Ability | `/Game/临时目录/Abilities/BP_GA_PowerAttack_Yuno` |
| 重击 Montage | `/Game/临时目录/Montage/power_attack/AS_Power_Attack_Seq_Montage` |
| 玩家引用 | `BP_Yuno.PowerAttackAbilityClass` 已指向临时目录的新重击 Ability |

新重击蓝图直接继承原生 `EscapePowerAttackAbility`，没有复制旧目录的重击蓝图；伤害 60、架势伤害 35、普通受击分档和距离 120 使用当前原生默认值。第四段只新增一个队列式 Combo 窗口，原检测、闪避取消、动画序列、时长、Slot、Section 和混合参数保持原值。原有 IA_Attack 已映射左键且没有触发器，不需加 Hold 触发器，由 C++ 按下和松开时间区分。

## 已核实与验证边界

通过当前 Editor 的 Bridge 完成资产装配、保存并独立回读：四段映射和重击资源全部位于临时目录；第四段窗口为 0.75–3.25 秒；其他玩家 Ability 引用保持一致。操作前已有的前三段未保存 Montage 修改仍保留，没有批量保存其他资产。

源码已核对调用签名、GAS 取消及 Montage Task 清理 API，并通过差异空白检查。代理没有启动 UE 构建、显式蓝图编译、PIE 或自动化测试；既有成功构建不覆盖本轮 C++。需要用户编译并加载新模块后，新输入与解锁规则才会生效，实际命中、循环和释放表现尚未经运行验收。

备份与原始回读位于项目根 `Saved/UE_MCP_Bridge/`：`combat-input-backup-2026-11-10/`、`combat-input-fourth-before.json`、`combat-input-fourth-after.json`、`combat-input-sequence.json`、`combat-input-imc-before.json`、`combat-input-power-configured.json`、`combat-input-readback-2026-11-10.json`。

## 2026-11-10 后续：三项规则改为蓝图配置

用户要求将四段命中要求、锁定要求及第四段轻击循环设为可配置项。新增三个 `EditDefaultsOnly / BlueprintReadOnly` 布尔字段，默认均为 `true`，沿用现有 Ability 承载规则，不增加策略类、Tick 或定时器。新模块编译并加载后，在以下资产的 Class Defaults 中修改：

| 中文显示名 | 字段 | 所在蓝图与分类 | 关闭后的行为 |
| --- | --- | --- | --- |
| 重击需要四段全部命中 | `bRequireAllLightSegmentsHit` | `/Game/临时目录/BP_GA_LightCombo_Yuno` → Combat / Combo | 第四段资格窗口开启即授予一次资格，不要求实际命中；仍须推进四段 |
| 允许第四段循环轻击 | `bLoopLightCombo` | `/Game/临时目录/BP_GA_LightCombo_Yuno` → Combat / Combo | 第四段窗口内忽略轻击续接，让当前段自然结束；重击资格和出口继续可用 |
| 重击需要锁定目标 | `bRequireLockedTarget` | `/Game/临时目录/Abilities/BP_GA_PowerAttack_Yuno` → Combat / PowerAttack | 允许空挥；检测不再限制为某一个锁定目标，仍保留既有距离、角度、防御和每目标去重 |

锁定开关同时接入激活前检查、消费资格前复查、检测窗口准入、攻击上下文的单目标限制和命中候选门禁，避免只放开播放却无法造成伤害。窗口的起止时间继续通过第四段 Montage 的“连段输入（队列）”通知配置，与是否允许循环互相独立。

本次仅修改两个 Ability 的头文件、实现和本文档，没有修改动画或数据资产。新增字段按原生默认值继承，当前未编译的 Editor 无法显示新字段；代理遵照 UE 工作约定没有启动编译或 PIE，没有新增测试。差异空白检查通过，源码各分支与现有攻击运行时调用接口已核对；尚无本轮编译或运行通过的结论。
