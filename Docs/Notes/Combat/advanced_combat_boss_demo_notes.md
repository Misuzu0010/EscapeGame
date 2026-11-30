## mvp需求
需要的动作资产

喝药动作
AS_Drink_Potion Idle Walk Run

闪避无敌帧动作
AS_Dodge_F_0

攻击
combo 1 2 3 4
PowerAttack
(备注，当前的战斗板块是 实现了玩家combo攻击 1 2 3 4段 以及随时可以进行PowerAttack，受击方未配置动画)

PowerAttack需要在Attack4段打完之后 才能获得释放资格 否则不允许释放

Execution
三段attack周期之后可累计满敌人的处决表，此时在正前方点击普攻的时候即可触发处决

Execution_Target
累积处决表

Buff 
AS_Buff_Seq
AS_Buff_Air_Seq

Hit Hit_break

击倒动画

AS_Knock_Down_Start_Seq
AS_Knock_Down_Loop_Seq
AS_Knock_Down_End_Seq

AS_Knock_Down_Death_B_Seq

start-loop-end
start-loop-death
两条链条

顿帧
待学习

弹刀
AS_Parry_L_Seq 
AS_Parry_R_Seq

二段跳
AS_Double_Jump_0_Seq
## 阶段1
大量小怪生成
## 阶段2 boss

### Boss Phase 2/3 基础攻击决策表

第一版只开放近战连击、重击和突进三类动作。Phase 3 继承这套基础规则，后续可通过蓝图调整参数或增加动作，不在 C++ 中写死攻击选择权重。

距离均以 Boss 与当前目标的二维水平距离计算，单位为 Unreal Units（UU）。以下距离阈值是便于装配的初始值，后续可在蓝图中调试：

- 近距离：`0 < Distance <= 350`。
- 中距离：`350 < Distance <= 900`。
- 远距离：`900 < Distance <= 2000`。
- 超过 `2000` UU 时没有可选攻击动作，行为树应进入追击或等待分支。

| 动作 | 可用距离 | Ability 冷却 | 选择权重 | 前摇 | 后摇 | 连续限制 |
| --- | --- | ---: | ---: | --- | --- | --- |
| 近战连击 | 近距离 | 3 秒 | 60 | 1~1.5 秒随机 | 1~1.5 秒随机 | 不连续两次 |
| 重击 | 近/中距离 | 5 秒 | 10 | 2 秒 | 2 秒 | 冷却期间不可重复 |
| 突进 | 中/远距离 | 5 秒 | 30 | 2 秒 | 2 秒 | 目标处于近距离时不可用 |

选择流程固定为：先过滤距离、冷却和连续限制不满足的动作，再对剩余动作按权重抽选；权重总和为 100 仅表示相对权重，不表示每个动作独立成功率。冷却从 Ability 激活时开始计时；激活失败不视为成功使用，不额外延长冷却。

## 阶段3 boss的二阶段
