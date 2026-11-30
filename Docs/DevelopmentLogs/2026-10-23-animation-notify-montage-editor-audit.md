# Montage 与通知 Editor 审计记录

记录范围：2026-10-23 至 2026-11-10，对应原计划 A01–A04。2026-11-13 整理后保留本页的独特读数、诊断及报告路径；重复状态引用[战斗运行时职责与当前证据](../Architecture/Combat/combat_runtime_overview.md)，方案演变并入[项目技术迭代过程](../History/project_technical_evolution.md#animation-notify)。

以下均为历史记录，不能作为本次重新连接 UE 得到的当前状态。结构回读、保存、编译与运行效果分别记录，本次整理未执行这些操作。

## 初轮范围与兼容性基线

2026-10-23 的 UE 5.7.4 Editor Bridge 读取 `Content/临时目录/Montage/` 下53个Montage及53个Sequence：

| 对象 | 当时结果与边界 |
| --- | --- |
| Montage / Sequence | 53/53可加载，Slot均DefaultSlot，Sequence均绑定SK_尤诺_Samurai且开启Root Motion；可加载不等于动作兼容 |
| 玩家 | BP_Yuno使用SK_尤诺、ABP_Final_Samurai；后续确认RootMotionMode=MontagesOnly，DefaultSlot经空间转换及KawaiiPhysics可达最终Root |
| 敌人 / Boss | 初轮BP_Enemy_Base、BOSS_Gate_Keeper为SK_Mannequin，不能由同名Slot推定骨架兼容；不覆盖后续独立小怪资产 |
| 预览网格 | 经授权给A01的40个候选写入SK_尤诺：Buff2、Dodge8、药水3、Execution3、Hit/HitBreak15、KnockDown5、Parry4，40/40保存回读 |
| 修改边界 | 预览操作不改Skeleton、Notify、Slot或Root Motion，未改Dodge_To_Run9份及Light_Attack4份；不代表视觉适配 |

## 关键问题与修正

| 问题 | 当时定位及处理 |
| --- | --- |
| Dodge窗口不统一 | 8向中6份有窗口、2份缺失，多数缺Tag；首次新增因Tag格式被拒，改传Tag名字符串后完成8/8 |
| Queued显示是否意味着失效 | Buff及部分药水虽显示Queued，原生bIsNativeBranchingPoint=true仍被UE5.7的IsBranchingPoint认可；不能只看显示值修改资产 |
| Combo与检测同起点 | Combo独立采用ANS_ComboWindow、Queued；检测保留BranchingPoint身份转发，两类窗口职责不同 |
| Stunned图与生成类不同步 | 11月9日编辑图8状态/25转换，BakedStateMachines仍7状态/15转换；11月10日才回读生成类8/25含Stunned，C++构建不能替代此核验 |
| Stunned接线 | HitBreak序列循环，7条bIsStunned进入优先级-1；3条互斥退出按离地/移动回Jump_Loop、Run_Loop或Idle，原15条转换保留 |
| 架势阈值无效 | 三角色原为false/阈值0；用户先选100，发现默认架势100不能严格跨过同值阈值，改为可配置30并保存 |
| 新字段/HOTRELOAD类型不可读 | 冷编译重启后可读，旧缺字段/HOTRELOAD状态仅适用于此前时点 |
| 弹反尝试方向 | 按键先播尝试时无实际命中来源；11月10日用户固定第一版Parry_R并保留可配置，替代按命中来源选择此次尝试的旧方案 |
| 双人处决兼容性 | 11月10日预检的普通敌人UE5、临时目标尤诺、原版Katana目标UE4骨架不同，CompatibleSkeletons均空且Boss AnimClass空；用户决定后续AI动画任务再配对 |

Stunned循环不决定眩晕时长；旧审计时ApplyStun(Duration)要求正值，未找到已配置施加方，不能从动画推导统一Stun时长。

## 已保存窗口与单次通知读数

以下为当时60fps、RateScale=1的读数；后续用户微调时，以实际资产和新记录为准。

| 类别 | 当时结果 |
| --- | --- |
| 普通8向Dodge | 各一个ANS_CombatWindow_C、DodgeIFrame Tag、BranchingPoint；第18–34帧，即0.300000–0.566667秒；8/8保存回读，误差小于0.000001秒 |
| Parry_L / R | 各一个Parry窗口，L为0–6帧、R为8–20帧；L的LinkValue=0、EndLink=0.1，有效触发含引擎0.0001秒偏移，不是放错帧 |
| 轻击检测1–4 | 起点0.172406/0.083720/0.187715/0.201377秒，当轮时长均0.114870秒 |
| 重击检测 | AS_Power_Attack_Seq_Montage当轮1.100–2.050秒，即66–123帧 |
| Combo1–3 | 0.172406390–2.816666603、0.083720356–2.783333302、0.187715426–2.400000095秒；各一个Queued，无WindowTag，第4段当轮不新增 |
| 玩家Execution_02 / 03 | 各一个继承UAN_ExecutionHit的AN_ExecuteHit_C，约0.667377/0.574034秒；保留用户非整帧位置 |
| Execution_Target_02 | 无Notify/NotifyState，不承担伤害通知或Combat Trace；不能据玩家通知存在推定双方已配对 |
| Buff / BuffAir | 各一个正确继承的AN_ApplyBuff_C，约0.335776240/0.340844065秒；旧24/25帧建议及旧buff_notify.cjs失效 |
| 药水Standing / Walk / Run | 各一个原生AN_UsePotion，0.516666651/0.452759951/0.220472366秒；Standing显示BranchingPoint，Walk/Run显示Queued，不据显示改帧位 |

攻击取消独立装配，不能从Dodge无敌窗口推定存在。11月10日新增五个BranchingPoint ANS_CombatWindow，Tag=Window.Combat.DodgeCancel：

| 动作 | 当时起止秒 |
| --- | --- |
| 轻击05_01 | 0.303942680–2.816666603 |
| 轻击05_02 | 0.215256631–2.783333242 |
| 轻击05_03 | 0.319251716–2.400000036 |
| 轻击05_04 | 0.332913429–3.250000030 |
| 重击 | 2.066666603–4.983333588 |

该批保留原检测、Combo、Sections、Slot及播放参数，另49个Montage哈希不变；更早仅添加前三段Combo的批次另51个Montage哈希不变。保护范围按批次解释。

## 玩家受击引用的演进

初次14项为普通/Large Hit四向各4、HitBreak及KnockDown Start/Loop/End/DeathB/DeathF；写入前为空且Skeleton匹配，只保存BP_Yuno组件默认引用。后续模块可读后补Standing/Walk/Run药水、Normal/Large Hit Death、AirLargeHit ToAir/FloorLoop/FloorEnd，共22项。未因补引用修改Montage/Notify。

死亡方向从左右未指定改为Front/Left→Death_B、Back/Right→Death_F。当轮三角色架势启用、阈值30，Hit时长0.2秒、HitBreak0.5秒、最短倒地Loop2秒。蓝图默认回读不覆盖实例覆写，也不代表当时AI/Boss已有兼容动画。

## 原运行日志能证明什么

11月10日补读Saved/Logs/EscapeGame.log中01:51 UTC（北京时间09:51）的既有PIE记录，代理没有启动该次运行：

- 五次窗口停止总查询615/825/615/855/885，单帧峰值165/330/165/345/435，证明检测曾启动并停止清理；无完整Ability/段号/句柄，不能证明每段攻击通过。
- 三次峰值超软预算256，最高435；检测器完整覆盖后才记超限，不丢剩余采样，告警不等于漏检，也不代表性能已解决。
- 01:51:38.951和01:51:44.096出现Boss普通Hit缺动画警告，说明受击流程执行；缺生命前后值/命中次数，不能证明伤害数值或去重正确。
- BossAttack激活失败和缺动画是当时AI/Boss配置缺口，没有为了消除告警硬填尤诺动画。

## 证据位置与验证边界

报告均在项目根Saved/UE_MCP_Bridge/，保留供追溯；本次未重新读取报告/资产：

| 主题 | 原报告/备份 |
| --- | --- |
| 预览 / Dodge | a01-preview-preflight.json、a01-preview-apply.log、dodge-window-backup-*、dodge-window-report-first-attempt.json、dodge-window-report.json、dodge-window-apply.log |
| Stunned | yuno-stunned-assembly-2026-11-09.jsonl、yuno-stunned-before-graph-2026-11-09.json、yuno-stunned-final-graph-2026-11-09.json、yuno-stunned-assembly-summary-2026-11-09.json、stunned-editor-graph-recheck-2026-11-09.json、stunned-baked-runtime-state-2026-11-09.json、stunned-runtime-readback-2026-11-10.json |
| 用户帧位 | parry-l-window-report.json、parry-r-window-report.json、execution-user-notify-audit.json、buff-user-notify-audit.json、potion-user-notify-audit.json、potion-standing-notify-report.json、potion-notify-preflight.json |
| 引用 / Slot | yuno-hit-reaction-assembly-2026-11-09.json、yuno-knockdown-death-mapping-2026-11-09.json、yuno-slot-output-audit-2026-11-09.json、yuno-locomotion-states-audit-2026-11-09.json、yuno-remaining-montages-2026-11-09.json |
| Combo / 取消 | combo-assembly-readback-2026-11-10.json、combo-assembly-backup-2026-11-10/、dodge-cancel-assembly-readback-2026-11-10.json、dodge-cancel-backup-2026-11-10/ |
| 弹反 / 处决 | parry-attempt-selection-preflight-2026-11-09.json、parry-ability-before/created/after-2026-11-10.json、parry-ability-backup-2026-11-10/、execution-pairing-preflight-2026-11-10.json、execution-skeleton-compatibility-2026-11-10.json |
| 构建 / 原运行 | user-build-2628-2026-11-10.txt、player-post-user-build-2628-2026-11-10.json、melee-existing-runtime-log-2026-11-10.json |

药水物品配置和编译批次分别引用[道具桥接](../Plans/Combat/2026-10-23-item-animation-bridge-checklist.md)、[近战生命周期](2026-11-09-player-melee-lifecycle-followup.md)与统一战斗入口。历史构建成功只覆盖对应批次，后续源码不能借用早先结果。窗口边界、伤害/取消、药效提交、Root Motion及双人视觉在此记录中没有完整验收通过依据。
