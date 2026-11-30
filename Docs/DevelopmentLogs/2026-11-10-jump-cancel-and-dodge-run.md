# 跳跃取消后摇与闪避接跑（2026-11-10）

本文保留 2026-11-10 的问题、修改与证据边界，不再充当当前资产装配步骤。文中的帧数、速度层和蓝图参数均为当日快照，不能据此覆盖后续资产。
项目演进见[移动动画历史](../History/project_technical_evolution.md#movement)；当前战斗职责与状态入口见[战斗运行时概览](../Architecture/Combat/combat_runtime_overview.md)。

## 与后继记录的关系

- [11 月 11 日停步 IK](2026-11-11-yuno-stop-foot-ik.md) 已删除本文末段的高速 Run_Loop→Idle 实验转换，普通/高速均回 Run_End，采用入口相位选择与 Foot Placement + Leg IK。本文的“跳过 End”仅为 11 月 10 日历史授权，不是当前要求；后继记录也未宣称视觉验收通过。
- [11 月 12 日三段衔接](2026-11-12-yuno-jump-smoothing.md) 后又有[恢复原始序列](2026-11-12-yuno-jump-sequences-reconnect.md)：Jump_Start 回原序列并从 0 秒起播，因此本文 11/60 秒跳过蓄力已被替代；立即物理离地仍保留。
- [11 月 12 日动作日志](2026-11-12-player-air-roll-jump.md) 的后续追加再次将 Jump_End 接回方向落地 BlendSpace，故不能将“恢复原始序列”误当成最终落地输出。其后加入三个出口的播放器长度 >0 初始化保护，以及按 300–550 速度映射接走/接跑；Run_Loop 出口窗口由 0.24 过渡至 0.16 秒。这些替代了本文早期落地计时快照，连续起跳路径保留。
- 同一后继日志另增翻滚/跳跃互斥和空中 Alt 门禁；本文旧起手说明须结合该限制阅读。上述后继修改仍以保存/回读和源码核对为证，没有修改后运行通过记录。

## 当日确认的契约与旧方案替换

- 四段轻击、重击复用所属 Montage 内 `Window.Combat.DodgeCancel` 的范围允许跳跃取消，不移动通知、不新增跳跃窗口；不能仅凭全局窗口标签放行。确认能够起跳后，才通过原 Ability 结束路径清理检测与输入并请求 Jump。
- Alt 起手无方向选普通 Dodge，有方向且开关开启直接选八向 Dodge_To_Run；旧的 `Dodge → Dodge_To_Run` 串行方案作废。起手仅扣一次闪避成本，后续沿用现有冲刺速度和耗耐。
- ToRun 期间松方向仍播完动作，但锁存作废本次接跑，重新按方向不恢复；受击、Montage 替换或 Ability 取消不接跑。缺失所选 ToRun 配置时警告并结束，不扣费、不取消原攻击、不静默改播普通 Dodge。
- 用户当日授权为八份 ToRun Montage 新增原生 Branching Point `ANS_CombatWindow`：`Window.Combat.DodgeIFrame`，第 18–34 帧（60 fps，0.300000–0.566667 秒）；普通 Dodge 帧位未动。
- 当日八向资源约 0.7 秒、DefaultSlot、同 Skeleton，位于 `/Game/ThirdPerson/AnimationAsset/Montages/Dodge/Dodge_To_Run/AS_Dodge_to_Run_<后缀>_Seq_Montage`；不用 Fast_F_0。后缀依次为 F_0、F_R_45、R_90、B_R_45、B_180、B_L_45、L_90、F_L_45。
- 通知装配报告：`Saved/UE_MCP_Bridge/dodge-to-run-iframes-1794299504499/`，8/8 回读通过；17 份普通 Dodge、ToRun Sequence 和 Fast 保护资产哈希一致。

## 16:12–17:18：配置继承、提前接跑与相位

最初 `Tools/Editor/configure_dodge_to_run.py` 只改 CDO 并保存。预检曾因九个字段未加载返回 `ready=false/written=false`，报告 `Saved/UE_MCP_Bridge/dodge-to-run-preflight-20261110.json`；这只是早期状态。
用户编译重启后，`Saved/UE_MCP_Bridge/dodge-to-run-20261110-161216-465372/after.json` 已记录 `written=true`，但 PIE Ability 的八项引用仍全为 None，CDO 全非空。16:16:46、48、50 的日志明确报告接跑 Montage 未配置或加载失败，不能把 CDO 保存等同运行生效。
UE 5.7 的 `FBlueprintEditorUtils::MarkBlueprintAsModified` 会刷新 `UBlueprintGeneratedClass::UpdateCustomPropertyListForPostConstruction`；原工具缺少默认属性复制缓存刷新。工具补充实例/CDO 差异报告，并提示停止 PIE 后人工编译保存蓝图，不改运行实例掩盖问题。

- 提前交接的根因：旧 Ability 只在 OnCompleted 后请求跑步，SprintComponent 再等 Tick；DefaultSlot 的 `bAlwaysUpdateSourcePose=false`，RunLoop 无同步组。ToRun 默认 0.25 秒淡出从 0.45 秒开始，早于当日无敌结束。
- 用户确认保留原无敌，最早在第 34 帧结束后提前接跑。`FDodgeRunHandoffSettings` 保存八向交接时间及每方向 8 个目标相位；当日配置 34/60 秒、混合 0.08 秒，改时间也需重核相位。
- Ability 只对可交接的当前实例推迟自动淡出；检查实际 Montage 位置、实例 ID、AnimatingAbility、无敌持有和最后无敌通知结束。短期计时器常数级检查；取消、松方向或失去资格清理并恢复实例参数，配置不完整沿用完整播放。
- 交接依次解绑 Montage Task、经 ASC 自定义时长停播、结束闪避归还 Dodging、请求 SprintComponent。组件同帧同步实际跑步标志；原速度插值、成本和耗耐沿用 Tick。
- AnimInstance 接收一次相位请求，下一轮游戏线程缓存时核对条件；动画更新线程使用已解析节点索引进入 MainLocomotion/Run_Loop，设置 BlendSpace 归一化累计时间并刷新坐标过滤。Slot 混合基础姿势，不重播 Run_Start。
- 当日 RunLoop 使用 `BS_Yuno_Locomotion` 的 550 速度层、八向 AS_Run_Loop_*，未用 FastLoop。Editor 离线按去根旋转后的双足首相对骨盆位置和速度生成 8×8 表，运行仅查表；同向仍有约 17–29 cm 双足位置差，不等同足底 IK 或视觉通过。
- 工具及数据：`Tools/Editor/configure_dodge_run_handoff.py`、`Tools/Editor/dodge_run_handoff_yuno.json`。校验采样 Sequence 哈希、备份、保存回读，不覆盖已填时间/相位，不自动编译；`preflight_only=True` 为只读。

17:09 用户构建出现 C2248：直接调用 Proxy 受保护的 GetStateMachineIndex/GetStateMachineInstanceDesc；改为 UAnimInstance 公共封装并保留 GameThread Proxy 同步，只做头文件和差异核对，未由代理重新构建。
17:18 工具曾误报两个 DefaultSlot：ObjectIterator 同时计入源图节点和 ExecuteUbergraph 编译副本。改用 `BlueprintEditorLibrary.find_graph` 并按 Outer 精确筛源图后，实际保存八向时间、8×8 相位、开启开关、0.08 秒混合及 Slot 持续更新；28 份 Sequence/Montage 哈希一致。
完整装配报告为 `Saved/UE_MCP_Bridge/dodge-run-handoff-20261110-171823-568424/`；它覆盖仅完成 slot_only 的早期报告 `dodge-run-handoff-20261110-170411-722431/`，不保留“字段仍缺失”为现状。
源码涉及 EscapeDodgeAbility、CharacterAnimInstance、SprintComponent 及 Build.cs 的 AnimGraphRuntime 私有依赖；跳跃取消与输入通知位于 EscapeGameCharacter。低帧率可能晚一个游戏帧，快速改向、Root Motion 位移和脚滑当时仍待运行核验。

## 17:24–19:00：停步锁存与第二次复制缓存诊断

`2026-11-10 17-24-58.mp4` 的问题被用户定位到接跑后松 W 收尾。首次采样因移动组件 Python 接口错误停止；修正后由用户手动操作，代理未开 PIE。
有效采样 `Saved/UE_MCP_Bridge/dodge-hitches-20261110-174046/` 含三次松键窗口、240 次更新，最大墙钟间隔约 30.9 ms；一次速度由约 549.7 连续降至 303.1、122.3、0。它支持继续查停步姿势，不能反推原录像每处停顿或宣称全部帧耗时正常；采样和新增 Trace 均已关闭。

- 源图 Run_End 的 BS_Move_End 原循环，X/Y 接实时速度与 LocomotionAngle；300 层 Walk_Stop、550 层 Run_Stop，减速会改变停步动作权重。Run_End→Idle 剩余时间比率 <0.1，原混合 0.5 秒；Run_Stop 长 1.5 秒。
- CharacterAnimInstance 新增只读瞬态 StopGroundSpeed、StopLocomotionAngle，在覆盖本帧数据前锁存上一有效地面移动帧，停步保持、恢复移动后刷新；不改制动、真实速度或 Sprint 规则。
- `Tools/Editor/configure_yuno_stop.cjs` 完整模式接锁存 X/Y、关 Loop、将该转换混合改为用户确认的 0.1 秒；检查字段已加载、无 PIE 和未保存修改，备份并保存回读，图写入 deferCompile=true。`--preflight` 只读，`--existing-only` 只改已加载属性。
- 早期字段未加载，先关闭 Loop（`Saved/UE_MCP_Bridge/yuno-stop-1794303949364/`），再仅将混合改为 0.1 秒（`yuno-stop-1794304169740/`）；这些报告不能代表锁存已装配。
- 18:59:28 录像约 5.48 秒，重点为 3.6–4.5 秒收尾。字段已加载后完整执行工具，X/Y 实际改接两个锁存字段并保存，报告 `Saved/UE_MCP_Bridge/yuno-stop-1794308642771/`。录像拼图、原图及 274 个动画文件保护哈希见 `Saved/UE_MCP_Bridge/sprint-idle-185928/`，哈希一致。

17:48:56 录像另有疑似 Start→Loop 顿挫；源 Run_Start 播放器循环，转换仍为剩余比率 <0.1、混合 0.2 秒。更关键的是 CDO 有 8×8 相位，但 PIE 和新建临时 Ability 的 RunHandoffSettings 都为空，说明不只是旧 PIE 实例没刷新。
`Tools/Editor/configure_yuno_run_start.cjs` 在停止 PIE 后备份并关闭 Run_Start 循环，借未连接事件节点说明的 `set_node_property(deferCompile=true)` 触发 MarkBlueprintAsModified；不改事件逻辑、不编译、不改运行实例。随后新对象的 8×8 配置与 CDO 导出逐项相同。
报告 `Saved/UE_MCP_Bridge/yuno-run-start-1794304725083/`；提前交接工具亦补充新对象继承校验，不一致便不报告 `early_handoff_configured=true`。Start→Loop 原条件和 0.2 秒混合保留，未据此认定录像顿挫全部解决。

## 18:41 起：立即离地与连续起跳的两阶段修复

18:41:59 录像反馈先升空后播起跳。DoJumpStart 最后直接 Jump，动画在 IsFalling 后进入 Jump_Start；四条地面入口原混合 0.2 秒。AS_Jump_Start_0_Seq 长约 0.416667 秒，前约 0.13 秒骨盆下蹲，再蹬伸，从头播放会与立即离地错位。
用户确认保留按键立即离地。`Tools/Editor/configure_yuno_jump_start.cjs` 将起播设为 11/60 秒（0.183333），Idle/Run_Start/Run_Loop/Run_End 四条入口混合设为 0.05 秒，支持两个命令行秒数覆盖；不改速率、原条件、物理 JumpZVelocity=500、GravityScale=1 或通知。
正式 AnimBP 保存回读与保护哈希报告：`Saved/UE_MCP_Bridge/yuno-jump-start-1794307762923/`。工具具备前置检查、备份及失败恢复，所有图编辑 deferCompile=true；未由代理编译或运行验收。

连续原地跳仍复现后，源图确认 Jump_End 没有直回 Jump_Start 的出口；原回 Idle 条件为不移动且剩余 <0.1 秒，无地面门禁。落地动画长约 0.583333 秒，通常要播约 0.483333 秒才能退出，形成“物理已能再跳、动画仍收尾”的结构缺口。
用户明确允许再次起跳打断落地。`Tools/Editor/configure_yuno_repeat_jump.cjs` 经状态机 Schema 新增 Jump_End→Jump_Start：`bIsFalling && VerticalVelocity>0 && !bIsStunned`，混合 0.05 秒；Jump_End→Idle 追加 `!bIsFalling`。只按真实离地上升重入，不增加空中跳次数。
保留上批起播及四入口参数；工具复用起跳模块辅助函数，导入不执行原配置；不调用会自动编译的 animation/add_transition。报告 `Saved/UE_MCP_Bridge/yuno-repeat-jump-1794308163958/`，源图和哈希回读通过，未含修改后运行轨迹或视觉通过证据。

## 19:07–19:14：错误采样结论纠正与 Editor 崩溃

19:07:08 约 8.52 秒录像仍不协调；实例 StopGroundSpeed≈549.99、StopLocomotionAngle≈0，仅证明存在锁存数据，不能代替完整停步轨迹。
早先“约 2.47 米位移回拉”推测使用不存在的 root 骨骼且未提取根运动。改读真实根骨骼“尤诺”，对比 RAW/COMPRESSED 并提取根运动后，末帧骨盆约 (-0.14,-2.46,121.15)，接近 Idle；原推测撤回，未据其改轨迹。
19:14:39，Bridge/Python 调用 `AnimInstance.call_method('GetCurrentStateName',(0,))` 未返回；19:14:44 Editor 记录访问地址 0x18 的 EXCEPTION_ACCESS_VIOLATION 并退出。未解析真实状态机索引而传 0，有把普通节点当 FAnimNode_StateMachine 的风险；引擎仅 checkSlow 校验后即访问。
调用栈经过 Engine、PythonScriptPlugin、UE_MCP_Bridge ExecutePython；缺 Engine 符号不能断言内部精确故障行，但最后请求与访问方式支持本次查询触发崩溃。代理已承认查询错误，不归咎用户或据此判定资产损坏。
崩溃目录 `Saved/Crashes/UECC-Windows-C59FC92245DAFB4DEF3B84BA91220837_0000/`；脚本、拼图、采样 `Saved/UE_MCP_Bridge/sprint-idle-190708/`。该查询没写资产、注册回调或自动重试；后续停止硬编码节点索引及此反射查询路径。

## 重启后的真实姿势采样与直接回 Idle

Editor 重启后，用户手动 PIE；只读采样标准动画属性、移动数据和 Mesh 组件空间骨骼变换。`Saved/UE_MCP_Bridge/stop-pose-20261110-191748/samples.json` 有 1085 条，因 PIE 结束停止并注销回调。
唯一有效完整冲刺停止样本约在游戏时间 16.739 秒：锁存速度约 550，松键约 0.1 秒后真实速度已零，骨盆随后仍下沉约 28 cm、后移约 30 cm。采用真实根骨骼、COMPRESSED、提取根运动的 Run_Stop 参考后，停后约 0.7–1.3 秒运行姿势与动作近似；问题含 1.5 秒急刹自身蹲身，不能只归因混合时长。姿势匹配不等同直接读取状态，也不能泛化全部方向。
用户确认保持真实制动，冲刺松键约 0.25 秒回 Idle，跳过完整急刹且不经 End。`Tools/Editor/configure_yuno_soft_sprint_stop.cjs` 已备份并保存正式 ABP_Final_Samurai：

- 新增 MainLocomotion/Run_Loop→Idle：`!bShouldMove && StopGroundSpeed>425 && !bIsFalling && !bIsStunned`，惯性混合 0.25 秒，优先级 0 高于原 Run_Loop→Run_End 的 1；普通行走仍走原停步路径。
- 425 仅为当日 300/550 速度层间动画分界，可在比较节点 B 微调，不设真实速度或新增玩法冲刺判定。MainLocomotion→DefaultSlot 间新增 Inertialization，保持 Slot 后续物理接线；不承诺足底锁定。
- 工具支持 `--preflight`，拒绝 PIE、目标未保存修改和重复装配；异常只恢复本次输出接线并移除新增节点。报告 `Saved/UE_MCP_Bridge/yuno-soft-sprint-stop-1794310114493/`，条件、优先级、混合与连接回读通过；原停步转换和 274 份 Sequence/Montage 保护哈希一致。

## 当日验证边界与后续核验

本日志记录的源码检查、脚本语法、资产保存、哈希与源图回读均有各自边界；代理未执行 C++/蓝图编译或启动 PIE。历史用户构建和手动 PIE 不覆盖后来新增的全部修改。
截至日志收尾，直接回 Idle、连续起跳、起跳相位和完整接跑表现均没有修改后视觉通过记录；不能把当时“需用户编译/验收”直接当成今天仍未完成。应以较新记录和当前入口确认实际进度。
当时关注范围包括攻击窗口内外跳跃与清理、八向起手、松方向锁存、无敌/受击/体力中断、Shift 请求独立、Root Motion 衔接、普通行走停步以及停步时再次移动/起跳；本轮资料整理不新增测试或运行要求。
