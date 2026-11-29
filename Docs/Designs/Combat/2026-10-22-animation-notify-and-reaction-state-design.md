# 动画通知与受击状态设计

## 1. 目标

2026-11-10 冲刺停步最新确认：实际移动保持当前停止速度，冲刺松键跳过完整 Run_End，约 0.25 秒惯性混合回 Idle；普通行走停步保留。正式 AnimBP 已新增 Run_Loop→Idle 的地面、非眩晕及停步前速度分流条件，并在 MainLocomotion 与 DefaultSlot 之间装配惯性节点。速度分界当前为 425（现有走路层300、冲刺层550），只用于动画选择，可在转换比较节点修改，不改变物理速度与制动。不修改 Sequence、Montage 或通知帧，不等于实现足底锁定；配置已保存回读，待用户编译保存 AnimBP 后验证视觉效果。

2026-11-10 闪避接跑最新确认：保持方向时，Dodge_To_Run 可在原无敌窗口第 34 帧结束后提前混合到 RunLoop，不必等完整动作结束。交接时间、混合时长及八向起手/八向目标的脚步相位均可配置，实际交接不得早于所选 Montage 最后一个 DodgeIFrame 结束。交接前松方向仍完整播完，只取消本次接跑；中断不接跑。脚步相位只在交接时重定位一次，不持续锁定，也不代表已实现足底 IK。原通知、动画帧位和 Montage 资产不变。此增量源码尚待用户编译及运行验收。

明确现有动画通知的职责、需要新增的单次动画事件，以及受击、倒地、Buff、喝药和二段跳的状态规则，为后续源码与动画资产装配提供共同约定。

动画通知只报告动画时间点。伤害、架势阈值、状态优先级、道具提交、跳跃次数和移动仍由对应的 Ability、角色状态流程、背包或移动逻辑负责。

## 2. 实现依据与历史基线

2026-11-09 最新实施事实：受击/倒地链、Buff 与喝药事务源码已接入，用户冷编译成功；玩家 22 项动画引用、死亡方向映射和 Buff 物品配置已保存回读。下列列表保留为设计形成时的基线，不再代表当前缺口。当前任务进度以原子计划第 6 节最新快照为准，PIE 尚未验收。

- `UANS_CombatWindow` 在 NotifyState 开始和结束时向 ASC 转发 `WindowTag`。Dodge 和 Parry Ability 监听窗口事件并开关状态。
- `UAN_ExecutionHit` 将来源 Mesh 和动画转发给 ASC；Execution Ability 只接受本次玩家 Mesh 和玩家 Montage，并通过单次门禁结算。目标处决 Montage 不应承担伤害。
- `UAN_CombatTrace` 是攻击判定入口，不是通用受击或动作事件。
- 当前玩家 `DoJumpStart()` 最终调用 `Jump()`；源码未见此角色的二段跳、顶点预输入或土狼时间实现。
- 当前受击入口结算生命伤害并处理无敌、死亡和冲量；现有状态机有 Stunned/Dead，但没有本规格要求的 Hit、Hit Break 和 Knock Down 动画链。
- 当前 `UInventoryComponent::UseItem()` 立即调用 `OnUse()`，成功后扣数量。帧同步喝药需要把使用流程改为预留与提交。
- `UCombatPostureRecoveryComponent` 已提供延迟后按固定步长恢复架势的流程。倒地期间继续使用该恢复系统。

## 3. 通知配置矩阵

| 动作 | 通知配置 | 责任边界 |
| --- | --- | --- |
| Dodge 闪避 | 普通 Dodge 和最新纳入的 Dodge_To_Run 各八向统一放 `UANS_CombatWindow`，Tag=`Window.Combat.DodgeIFrame`；时间轴第 18 帧整开始、第 34 帧整结束 | 当前均为 60 fps，对应 0.300000–0.566667 秒，跨度 16 帧；只控制无敌窗口，不覆盖整个闪避动作；本次 ToRun 通知为用户另行明确授权新增 |
| Parry 弹反 | 玩家尝试 Montage 的有效帧放 `UANS_CombatWindow`，Tag=`Window.Combat.Parry` | 按键先播尝试动作；实际攻击命中有效帧时成功。所有怪物攻击均可弹反，不设 BossAttack 白名单；未成功仍播放尝试动作 |
| 玩家 Execution | 玩家 Montage 实际命中帧放一次 `UAN_ExecutionHit` | 单次处决结算入口；不得放到目标 Montage |
| 目标 Execution 配合动画 | 不放伤害 Notify 或 Combat Trace | 只负责配合演出 |
| Hit / Hit Break | 不复用 `UAN_CombatTrace` | 受击流程选动画并管理硬直；当前无专用通知 |
| Knock Down Start / Loop / End / Death | 不使用 Combat Trace，也不依赖临时转段 Notify | 状态/动画流程组织 Start→Loop→End 或 Start→Loop→Death |
| Buff / Buff Air | 需要新增单次 Buff 提交通知 | 只在指定帧转发提交；不使用 `UANS_CombatWindow` |
| Drink Potion | 需要新增单次药水提交通知 | 只在指定帧转发提交；库存与效果由物品流程管理 |
| Double Jump（二段跳） | 暂缓，不属于当前实施范围 | 后续重新立项时再确认移动规则、动画资源和是否需要通知 |

2026-10-23 修正：不再将 AttackTrace Window 加单次 `UAN_CombatTrace` 作为正式近战方案。近战检测应跟随武器 Start/End Socket 的持续轨迹，魔法使用独立检测方式；动画时序、攻击实例、检测与结算分离。详见 `2026-10-23-attack-detection-decoupling-design.md`。新架构尚未实现，攻击通知暂不按旧前向扫描方案装配；用户已设置的其他通知帧位保持原样。

### 3.1 已有 Montage 候选资产

已检查 `Content/临时目录/Montage`，当前共找到 53 个 `.uasset` 文件。下列为文件名对应的候选动作；这确认了资产文件存在，不代表已经选定最终资产，也不代表 Skeleton、Slot、AnimBP 或 Notify 配置已验证。

最终 Montage 引用应由角色/动作配置提供，便于在 Unreal Editor 中替换；运行时选择逻辑不得硬编码候选资产路径。

Stun 采用 AnimBP 状态提供表现，不单独播放 Montage。2026-11-09 初次读取实际使用的 ABP_Final_Samurai，发现原先只有 7 个移动/跳跃状态，“现有 Stunned 可复用”的旧前提不成立。用户随后确认复用临时目录 Hit Break 动作并补 Stunned：现已装配 AS_Block_Hit_Break_Seq，循环、速率 1；七个原状态按 C++ 已同步的 bIsStunned 进入；退出条件分别为 `!bIsStunned && bIsFalling` 到 Jump_Loop、`!bIsStunned && !bIsFalling && bShouldMove` 到 Run_Loop、`!bIsStunned && !bIsFalling && !bShouldMove` 到 Idle。装配图已保存回读，待用户编译该 AnimBP 与运行验收，不改变眩晕时长/优先级，不新增攻击施加眩晕规则。

| 动作 | 目录 | 已发现的候选资产 |
| --- | --- | --- |
| Buff / Buff Air | `Buff/` | `AS_Buff_Seq_Montage`、`AS_Buff_Air_Seq_Montage` |
| Dodge 单次闪避 | `Dodge/Dodge_Single/` | `AS_Dodge_B_180`、`AS_Dodge_B_L_45`、`AS_Dodge_B_R_45`、`AS_Dodge_F_0`、`AS_Dodge_F_L_45`、`AS_Dodge_F_R_45`、`AS_Dodge_L_90`、`AS_Dodge_R_90`（均为 `*_Seq_Montage`） |
| Dodge 后接跑步 | `Dodge/Dodge_To_Run/` | `AS_Dodge_to_Run_B_180`、`B_L_45`、`B_R_45`、`F_0`、`F_L_45`、`F_R_45`、`Fast_F_0`、`L_90`、`R_90`（均为 `*_Seq_Montage`） |
| 喝药 | `Drink_Potion/` | `AS_Drink_Potion_Seq_Montage`、`AS_Drink_Potion_Walk_Seq_Montage`、`AS_Drink_Potion_Run_Seq_Montage` |
| 玩家 Execution | `Execution/Exec_Attack/` | `AS_Execution_02_Seq_Montage`、`AS_Execution_03_Seq_Montage` |
| 目标 Execution | `Execution/Exec_Target/` | `AS_Execution_Target_02_Seq_Montage` |
| Hit / Hit Break / 空中受击 | `Hit_And_Hit_Back/` | `AS_Hit_F/B/L/R_Seq_Montage`、`AS_Hit_Large_F/B/L/R_Seq_Montage`、`AS_Block_Hit_Seq_Montage`、`AS_Block_Hit_Break_Seq_Montage`、`AS_Hit_Air_Large_To_Air_Seq_Montage`、`AS_Hit_Air_Large_To_Floor_Loop_Seq_Montage`、`AS_Hit_Air_Large_To_Floor_End_Seq_Montage`、`AS_Hit_Death_Seq_Montage`、`AS_Hit_Large_Death_Seq_Montage` |
| Knock Down | `Knock_Down/` | `AS_Knock_Down_Start_Seq_Montage`、`AS_Knock_Down_Loop_Seq_Montage`、`AS_Knock_Down_End_Seq_Montage`、`AS_Knock_Down_Death_B_Seq_Montage`、`AS_Knock_Down_Death_F_Seq_Montage` |
| Light Attack | `Light_Attack/` | `AS_Combo_Attack_05_01_Seq_Montage`～`AS_Combo_Attack_05_04_Seq_Montage` |
| Parry 防御 / 反击 | `Parry/Parry_Defend/`、`Parry/Parry_Attack/` | `AS_Parry_L/R_Seq_Montage`、`AS_Parry_Counter_Attack_L/R_Seq_Montage` |

当前目录清单没有发现二段跳 Montage。二段跳已暂缓，不纳入本轮实施；后续启动时再确认动画资源。Dodge 确认只用 Dodge_Single，Dodge_To_Run 留给其他流程；Dodge 方向按玩家输入相对角色朝向在 8 个方向中选最近方向，角度分界为正负 22.5 度；无方向输入时使用前向 Dodge。Parry、玩家 Execution、喝药状态和双人处决仍需从候选中确定实际配置。

2026-11-10 最新移动增量（按用户纠正，替代串行播放方案）：Alt 起手无方向时使用普通 Dodge；有方向且开关开启时直接播放对应八向的完整 `Dodge_To_Run`，正常结束后接移动 AnimBP 的持续跑。动作中松方向仍完整播完，只取消本次后续接跑；中断不接跑。用户已授权为八方向 Dodge_To_Run 新增第 18–34 帧 DodgeIFrame，8/8 已保存回读，原普通 Dodge 帧位不变。四段轻击和重击复用现有 DodgeCancel 时间范围允许跳跃取消后摇。接跑开关、八向引用和跳跃取消开关可配置；八向默认引用已填入，但此前发现运行实例仍为空，需用户编译蓝图并重开 PIE 核验。本次起手修正源码尚未编译，运行与视觉未验收。详情见 `../../DevelopmentLogs/2026-11-10-jump-cancel-and-dodge-run.md`。

喝药 Montage 按动作启动时的移动状态选择：静止使用 `AS_Drink_Potion_Seq_Montage`，行走使用 `AS_Drink_Potion_Walk_Seq_Montage`，奔跑使用 `AS_Drink_Potion_Run_Seq_Montage`。三者 Skeleton、Slot 与中断行为仍需在 Unreal Editor 核验。

2026-11-10 最新确认：第一版按键先播放的 Parry 尝试动作固定使用 AS_Parry_R_Seq_Montage，ParryMontage 保持可配置，之后由用户在 Editor 替换。不再按尚未发生的实际命中来源选择此次尝试动作的左右；左侧资产与原有效帧保留备用。

Parry_R 有效窗口确定为时间轴第 8 帧整开始、第 20 帧整结束；当前 60 fps，对应 0.133333–0.333333 秒，跨度 12 帧（0.2 秒）。Parry_L 独立确定为第 0 帧整开始、第 6 帧整结束，对应 0–0.1 秒，跨度 6 帧（0.1 秒）。两者 Tag 均为 `Window.Combat.Parry`；左侧保留引擎第 0 帧的边界触发偏移。

2026-10-23 确认（窗口帧位以其上方后续记录为准）：采用按键先播放尝试动作、由玩家动画有效帧判定弹反。尝试动作启动并完成资源提交后开放判定；沿用每次尝试消耗 20 Stamina、成功造成 40 Posture 伤害的可配置值。所有接入新战斗命中入口的怪物攻击均允许弹反，包括未配置 ActionTag 的旧 CombatComponent 攻击；攻击必须先通过自身命中几何判定，再请求弹反并决定是否跳过原伤害。独立处决流程与 Variant 残留仍不纳入。

玩家 Execution 由被处决目标的类别/配置选择 `AS_Execution_02_Seq_Montage` 或 `AS_Execution_03_Seq_Montage`；两者当前都尝试与 `AS_Execution_Target_02_Seq_Montage` 配对，须在 Unreal Editor 检查动作、Skeleton 与 Slot 是否匹配。文件命名不构成兼容性证明。

2026-11-10 用户确认：四段轻击和重击均新增 DodgeCancel 窗口，从既有挥刀检测结束后 1 帧开放到该段结束前 1 帧（60 fps），不移动检测或 Combo。窗口内成功支付既有闪避成本后取消 LightCombo/PowerAttack，并通过既有 Ability 结束流程清理攻击、检测和连段缓存；不将本规则扩展到其他 Ability。

2026-11-10 最新连段时机：前三段的队列式 `ANS_ComboWindow` 内只缓存一次轻击输入；通知正常结束时消费缓存并立即播放下一段（1→2、2→3、3→4），不再等待整个 Montage 播完。没有缓存输入时继续播完当前段；取消、受击/闪避中断导致的强制 End 不推进。End 必须对应当前 Ability 已接受的 Mesh、Montage 与播放实例，并携带 UE 的自然到尾标记。沿用用户调整的窗口时间及现有动画混合参数；Queued 通知按动画更新派发，不保证亚帧切换。第四段循环、重击资格及伤害规则以工作区现有实现为准，本次不修改。源码已接通，尚待用户编译与运行验收。

2026-11-10 范围调整：用户确认处决配对留到后续 AI 动画任务。本轮不为当前 UE5 敌人填入尤诺或 UE4 Skeleton 的目标 Montage；上文双人动画选择与兼容核验仍保留为后续要求，不视为已完成。

## 4. 受击、架势与倒地规则

### 4.1 结果选择

规则只应用于配置了架势系统的战斗角色。每个启用角色必须配置固定架势数值 `HitBreakThreshold`；不设统一阈值默认值。

每次受击先结算生命与架势，再按结算结果选择状态：

1. 生命归零：进入 Death，不播放 Hit、Hit Break 或 Knock Down。
2. 本次架势实际从正值降至零：进入 Knock Down，优先于 Hit Break。已经处于零值时，后续只扣生命的命中不重新启动倒地；倒地期间的重复命中不刷新原生命周期。
3. 处于有效 Stun 时：Stun 优先于 Hit / Hit Break。
4. 命中后架势首次从阈值以上降到阈值以下：播放 Hit Break。
5. 其他情况：播放普通 Hit。

只要本次结算实际改变架势，就请求一次受击结果判断；纯架势伤害也可触发 Hit Break 或 Knock Down。架势实际未变化时，不因纯架势伤害请求受击反应。

统一受击状态/动画流程覆盖玩家与所有实现新战斗伤害接口的 AI 角色。整个 `Variant_Combat` 目录均属残留内容，不纳入本轮设计、接线或验收。

Execution 命中走独立处决流程，不请求普通 Hit/Hit Break 反应，以免打断目标配合动画。

Hit Break 条件是严格小于（`Posture < HitBreakThreshold`）。命中后恰好等于阈值不触发。Hit Break 只在首次从阈值以上跌破时触发；状态流程监听 GAS 架势变化，只有实际恢复到严格大于阈值（`Posture > HitBreakThreshold`）才重新获得触发资格。在普通 Hit 硬直期间触发 Hit Break 时，立即打断当前 Hit 并以独立时长重新计时。Hit Break 触发后，在架势恢复到阈值以上前不会再次触发；若架势先降到 0，则 Knock Down 优先接管，并保留本轮已消耗标记直到架势恢复越过阈值。

普通 Hit 根据受击角色当前朝向与攻击来源方向的相对关系选择 F/B/L/R 动画，归入最近方向、以正负 45 度为分界；普通与 Large 的分档由攻击数据配置，不从生命伤害或冲量临时推导。未配置档位时默认使用普通 Hit。最终 Montage 仍须从候选资产中经 Unreal Editor 确认。

架势首次跌破 Hit Break 阈值时使用 `AS_Block_Hit_Break_Seq_Montage`；生命与架势归零仍按 Death/Knock Down 优先级处理。该资产的实际类型、Skeleton、Slot 及与角色的兼容性仍须在 Unreal Editor 核验。

角色处于 Knock Down Start、Loop 或 End 时死亡，立即打断当前动画并进入 Death；倒地死亡在 `AS_Knock_Down_Death_B_Seq_Montage` 与 `AS_Knock_Down_Death_F_Seq_Montage` 间按角色当前倒地方向选择，初始映射为 B=仰面、F=俯面。B/F 动画引用和映射均为可配置项，便于替换。

角色站立时因攻击致死，按致死攻击的普通/Large 档位选择可配置的 `AS_Hit_Death_Seq_Montage` / `AS_Hit_Large_Death_Seq_Montage`。

角色处于空中时受到 Large Hit，使用 `AS_Hit_Air_Large_To_Air_Seq_Montage`、`AS_Hit_Air_Large_To_Floor_Loop_Seq_Montage` 与 `AS_Hit_Air_Large_To_Floor_End_Seq_Montage` 专用链：播放 To_Air 后进入 To_Floor_Loop，直到脚底接触可行走地面，再播放 To_Floor_End。Loop 期间再次受击时继续当前 Loop，不重播 To_Air、不刷新计时，伤害照常结算。同次命中触发 Hit Break 时，Hit Break 立即打断空中链；Hit Break 硬直结束时若仍在空中，恢复 To_Floor_Loop，直到落地 End。空中普通 Hit 使用方向 Hit Montage；硬直结束仍在空中时回到 AnimBP 默认空中/下落状态。

### 4.2 硬直与重复受击

| 结果 | 默认控制时长 | 重复受击行为 |
| --- | ---: | --- |
| 普通 Hit | 0.2 秒，可按角色覆盖 | 正常结算伤害；不重播受击动画，不刷新原硬直计时 |
| Hit Break | 0.5 秒，可按角色覆盖 | 正常结算伤害；不重播受击动画，不刷新原硬直计时 |
| Stun | 每个施加 Stun 的攻击或效果分别配置时长；不设统一默认值 | 普通攻击仍结算伤害；不重播动画，不刷新 Stun 计时 |

以上控制时长结束时解除相应硬直。若硬直期间架势归零，Knock Down 立即打断当前 Hit、Hit Break 或 Stun 表现并接管。

### 4.3 Knock Down 生命周期

- 状态链为 Start→Loop→End，或 Start→Loop→Death。
- Loop 默认至少持续 2 秒，可按角色覆盖；计时未满时即使已落地也继续 Loop。计时结束时若仍在空中，继续 Loop 并等待脚底接触可行走地面，落地后进入 End。
- 倒地期间再次受到 Knock Down 不刷新原计时；Stun 被忽略；普通攻击仍结算生命伤害，但不改变倒地状态和计时。
- 倒地期间架势按现有恢复系统持续恢复。
- End 完成后固定回到 Idle。
- Start、Loop、End 任一阶段死亡时，立即打断倒地动画并播放 Death。
- 倒地期间死亡时，根据致死攻击来源相对角色朝向的 F/B/L/R 分类选择 Death_B/F；四方向到 B/F 的映射可按角色配置，默认 Front→B、Back→F，Left/Right 必须由角色配置。
- 2026-11-09 玩家尤诺映射确认：Front/Left→Death_B，Back/Right→Death_F；存储在 BP_Yuno 的组件配置中，不写成代码常量。

## 5. Buff / Buff Air

- 两个 Buff Montage 已由用户各放一次 AN_ApplyBuff_C，继承 UAN_ApplyBuff；以用户当前设置为准，不移动或对齐。旧地面 24 帧、空中 25 帧约定已被取代。最新只读时间：地面约 0.335776240 秒、空中约 0.340844065 秒。
- 初次预检的原生类缺失阻塞已解除：用户报告已编译，Editor 当前可加载该类。两个目标包无未保存改动。Queued 显示值不影响父类原生 Branching Point 标志；本轮未修改资产，运行时未验收。桥接事项见 ../plans/2026-10-23-item-animation-bridge-checklist.md。
- Buff 与 Buff Air 是同一种 Buff 施加行为对应的不同位置动画，不是两种独立 Buff 效果。
- 动画中的指定单次 Notify 帧提交效果；Notify 前中断不生效，Notify 后中断不回滚。
- 背包物品在 Buff Ability 确认匹配的动画已成功启动时立即扣除；Notify 前后任何中断都不退款。启动失败（无可用 Ability、状态不匹配或 Montage 无效）不扣除。
- Buff 只允许地面状态；Buff Air 只允许空中状态。动画开始时记录所选变体对应的移动状态；状态发生变化时立即中断动画，Notify 前不生效，需要重新发起匹配当前状态的动作。
- 不同种类 Buff 可以同时生效。同一种 Buff 再次施加只刷新持续时间，不叠加数值。
- 首个接入的具体 Buff 为现有 `UItemAction_Boosting`。不同速度 Buff 同时生效时倍率相乘；同一 Buff 再施加时只刷新该类型持续时间，保留已生效倍率。
- 具体 Buff 效果、持续时间和状态标识来自 Buff 数据/能力定义，不由 Notify 决定。
- 2026-11-09 实际配置：用户确认 `DT_ItemData` 的 Boost 行改为 `BuffItem`，经 `Da_Logic_Boosting` 播放临时目录地面/空中 Buff 动画，不先走喝药。倍率 1.5、持续 15 秒、`bConsumeOnUse=true` 保持原值；分类为 BuffItem 仍会消耗数量，消耗时序遵循本节规则。

## 6. Drink Potion

- 最新范围：所有 `EItemType::Consumable` 进入喝药事务；`BuffItem` 走第 5 节 Buff 时序。两类都可以消耗物品数量，不能把枚举名称当作唯一的消耗开关。2026-11-10 用户确认新增治疗药水，HealingPotion 行已设为 Consumable，效果 DA 的 HealAmount=25、可编辑。实际治疗量取自 ItemAction_Healing DA，不使用表的旧 RestoreHealthAmount 字段；Boost 仍为 BuffItem。
- 开始动画前检查药水和使用条件。动画开始后不再次检查其他使用条件；但移动状态变化会中断当前喝药动画。
- 动画开始时预留并锁定一份对应药水，避免动画期间槽位变化导致扣错物品。
- 指定单次 Notify 帧应用药效并正式扣除预留药水。帧前中断不生效并释放预留；帧后中断不回滚效果或物品消耗。
- 移动状态变化导致中断时，Notify 前释放预留且不生效；Notify 后药效与扣除保留，不回滚。
- 既有 `UseItem()->OnUse()` 的立即执行路径需要改为开始使用、预留、Notify 提交和取消释放的事务式流程。

## 7. 后续事项：二段跳（暂缓）

二段跳当前不实现，也不作为本轮交付或验收条件。以下是此前讨论形成的初步设计记录，仅供后续重新评估；启动实现前需再次确认规则、资产和工程接口。

### 7.1 次数和触发

- 正常地面起跳后最多再空中跳一次；总计两次起跳。
- 第一跳顶点以垂直速度降至零附近判定。到达顶点前收到的新跳跃键输入最多缓存一个；到顶时若有缓存则执行二跳。重复按键不增加队列长度。
- 二跳预输入必须来自第一跳开始后的新按键按下；长按第一跳按键不能触发二跳。
- 顶点后仍未使用二跳时，可在落地前通过新的按键直接触发一次。
- 第一跳到顶前受控制打断时清除预输入；恢复控制后要重新按键。普通掉血受击不打断跳跃时，缓存保持并在顶点执行。
- 二跳使用后不因受击或控制恢复返还次数。脚底接触可行走地面时立即重置次数。

### 7.2 离地、土狼时间和控制中断

- 未从地面起跳而走下平台时，只允许一次空中跳跃，该次就是本轮唯一一次跳跃。
- 土狼时间是可配置项，默认 0.2 秒。该时间内离地输入仍按地面起跳处理，因此之后可再使用一次二跳。
- 普通掉血受击始终保留未使用的二跳机会。
- Hit Break、Stun、Knock Down、跪下和击飞属于硬控制。角色/移动组件提供 Unreal Editor 可编辑开关，用于 PIE 手感调试：开启时这些硬控制使本轮二跳机会作废；关闭时保留机会。硬控制发生时始终清除已缓存预输入；机会保留时，控制恢复后必须重新按键。
- 二段跳当前暂缓；恢复实施时，Hit Break 与其他硬控制一样受该开关控制。

### 7.3 移动和动画

- 二跳力度独立配置，默认值与第一跳力度相同。
- 二跳只设置垂直速度，保留当前水平速度和方向。
- 使用独立二跳动画/Montage；Montage 使用原地动画且不提供 Root Motion，实际位移由移动逻辑控制。
- 动画资源缺失或播放失败时仍执行二跳，只跳过动画并记录警告。
- 不依赖 AnimNotify 施加跳跃位移或增加跳跃次数。

## 8. 实施计划

1. 在 Unreal Editor 建立 Montage 清册，确定每个动作的最终资产、角色、Skeleton、Slot、AnimBP、Notify 类型和精确帧点；标注未匹配资产。
2. 先装配已有通知：Dodge IFrame、Parry、玩家 ExecutionHit。检查 Tag、窗口边界、Notify 轨道、Execution 双 Montage 配对和 Combat Trace Socket/Bone。
3. 实现受击结果选择与状态优先级，再接入 Hit、Hit Break、Stun、Knock Down、Death 的动画播放和生命周期。保证硬直计时、倒地计时、重复伤害以及死亡抢占有一致清理路径。
4. 为 Buff 和喝药实现单次提交事件；改造药水预留/释放流程，保证动画中断与 Notify 提交恰好一次。
5. 配置各角色阈值、时长和 Montage。按项目约定，源码工作只运行编译检查；Montage、Notify 和 PIE 行为需在 Unreal Editor 中人工验收。

## 9. 实施前提与验收

- 可在 Unreal Editor 访问 `Content/临时目录/Montage` 中已发现的候选资产，并确定各动作最终使用的 Montage；文件存在不代表 Skeleton、Slot、AnimBP 和内部 Notify 已验证。
- 动画人员提供 Dodge 无敌帧、Parry 有效帧、Execution 接触帧、Buff/药水提交帧及各类 Hit/Hit Break/Stun/Knock Down/Death 动画。
- 玩家与目标处决 Montage 的 Skeleton、Slot、AnimBP 兼容；目标处决演出覆盖玩家命中帧。
- Combat Trace 所需 Socket/Bone 存在。已启用架势系统的角色配置固定 Hit Break 阈值；Buff/药水数据、效果和 Montage 配置可用。
- 编译检查验证 C++/UHT 接口；Editor 资产检查确认 Notify 类型、Tag、位置与 Skeleton；PIE 验收确认窗口、提交帧、取消清理和状态抢占。二段跳不属于本轮验收。
- 编译通过不能证明动画资产设置和 PIE 行为通过，需分别记录结果。

## 10. 待最终确认

1. 从已列候选中确定各角色实际使用的 Montage，确认所有精确 Notify 帧点与具体 Buff/药水数据；普通 Hit 的方向与普通/Large 分档规则已确认，方向按最近 F/B/L/R 分类，边界为正负 45 度，档位由攻击数据配置。
2. 各施加 Stun 的攻击或效果须分别配置时长，不设统一默认值；具体攻击配置仍需核验。
3. 二段跳设计已暂缓；后续启动时重新确认本规格第 7 节的初步规则，并另行选择或提供二跳 Montage。Hit Break 的二跳机会规则已确认受未来调试开关控制。
