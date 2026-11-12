# 跳跃取消后摇与闪避接跑（2026-11-10）

## 用户确认的规则

> 最新增量：用户确认保持原第 18–34 帧无敌，允许在第 34 帧结束后提前混合到冲刺跑。下文旧的“必须完整播放”仅适用于未启用提前交接、配置不完整、交接前松方向等情况；正常保持方向时不再等待整段完成。实现与装配状态见文末。

- 四段轻击及重击复用现有 `Window.Combat.DodgeCancel` 的时间范围进行跳跃取消；不移动任何通知，不新增跳跃窗口。
- 最新动作关系：Alt 起手时无方向输入，播放普通 `Dodge`；有方向输入且接跑开关开启，直接播放对应八方向的完整 `Dodge_To_Run`，正常完成后交给移动 AnimBP 的 RunLoop/冲刺跑。不再串行播放 `Dodge → Dodge_To_Run`。
- 松开方向退出持续跑。`Dodge_To_Run` 期间松方向仍完整播完闪避，只作废本次后续接跑；重新按方向不恢复已作废的这次请求。受击、其他 Montage 替换或 Ability 取消不能启动接跑。
- 两种起手都只支付一次现有闪避成本，后续跑沿用原跑速和冲刺耗耐。用户明确授权为八方向 `Dodge_To_Run` 新增第 18–34 帧的 DodgeIFrame，无敌只来自所选动作的通知；普通 Dodge 帧位不变。

## 实现与修改文件

### 最新增量：实际停步姿势采样与冲刺直接回 Idle

Editor 重启后，用户手动 PIE 完成只读采样并退出。临时采样脚本只读取标准动画属性、移动数据及 Mesh 骨骼组件空间变换，没有调用内部状态机索引查询。`Saved/UE_MCP_Bridge/stop-pose-20261110-191748/samples.json` 共 1085 条，采样结束原因“PIE 已结束”，回调已注销。完整冲刺松键样本位于游戏时间约 16.739 秒：停步前锁存速度约 550，松键后约 0.1 秒实际速度为零，随后骨盆仍下沉约 28 厘米、向后约 30 厘米，再恢复 Idle 附近姿势。使用实际根骨骼“尤诺”、COMPRESSED 数据并提取根运动的 Run_Stop 参考采样表明，停步后约 0.7–1.3 秒运行姿势与该动作近乎一致；这是原约 1.5 秒急刹动作的显著蹲身过程，不能再仅归因于停步末尾的混合时长。姿势匹配不等同直接读取动画状态；本次有效完整冲刺停止样本只有一次，不泛化为全部方向验收。

用户确认：保持当前实际停止速度，冲刺松键改为约 0.25 秒平滑回 Idle，跳过完整急刹；并再次确认冲刺不经过 End。已运行项目根 `Tools/Editor/configure_yuno_soft_sprint_stop.cjs`，备份并实际保存正式 `ABP_Final_Samurai`：

- 新增 `MainLocomotion/Run_Loop→Idle`，条件为 `!bShouldMove && StopGroundSpeed>425 && !bIsFalling && !bIsStunned`，惯性混合时长 0.25 秒。425 是当前行走速度层 300 与冲刺速度层 550 之间的动画分界，可在此转换的比较节点 B 中微调；它不设定角色实际跑速，也不是新增玩法上的冲刺判定。
- 新转换优先级为 0，高于原 Run_Loop→Run_End 的 1；保留原停步规则及其优先级，普通行走仍走 Run_End。新路径不在空中或眩晕时成立，避免覆盖这些状态的出口。
- 在 `MainLocomotion→DefaultSlot` 之间接入 `Inertialization`，承接新增转换的惯性混合请求。只平滑基础移动姿势，原 Slot 与后续物理节点接线保持；不承诺足底锁定或脚步完全对齐。
- 没有修改 C++、实际制动、跑速、输入、伤害、无敌、任何 Sequence/Montage 或通知帧。原 Run_End→Idle 的 0.1 秒混合不变。

工具支持 `--preflight` 只读检查，拒绝 PIE、未保存的目标修改和重复装配；异常时只恢复本工具改动的输出接线并移除新增节点。备份及完整前后报告：`Saved/UE_MCP_Bridge/yuno-soft-sprint-stop-1794310114493/`。新路径条件、优先级、0.25 秒与惯性节点连接均回读通过；原两条停步转换图及 274 个 Sequence/Montage 文件保护哈希一致。工具语法检查通过；没有编译蓝图或 C++、没有启动 PIE。用户需手动编译保存 AnimBP 后复测 W+Alt 接跑松 W，以及普通走路停步、停步时起跳/重新移动；修改后视觉仍未验收，不标记顺滑问题已解决。

### 最新诊断：19:07:08 录像仍不协调，19:14 查询引发 Editor 崩溃

上批锁存接线后用户仍报告不协调，并要求至少让表现顺滑。本批只读提取约 8.52 秒录像，尚未修改源图、混合参数或动画资产。运行实例回读 `StopGroundSpeed≈549.99`、`StopLocomotionAngle≈0`，说明实例中已具备预期锁存数据，但这不是完整停步过程轨迹。

诊断中曾提出“停步原始姿势存在约 2.47 米水平位移，可能在回 Idle 时被拉回”。后续读取真正根骨骼“尤诺”并对比启用根运动提取的 RAW/COMPRESSED 采样，确认提取后停步末帧骨盆约 `(-0.14,-2.46,121.15)`，与 Idle 接近；运行静止姿势也在此附近。最初采样没有提取根运动，且错误使用不存在的 `root` 骨骼名，不能用该结果认定运行时发生位移回拉。因此没有按这条未经验证的推测修改任何轨迹；后续采样必须使用实际骨骼名和与运行一致的提取方式。

19:14:39 通过 Bridge/Python 尝试 `AnimInstance.call_method('GetCurrentStateName',(0,))`，接着计划读取状态耗时；调用未返回，19:14:44 Editor 记录 `EXCEPTION_ACCESS_VIOLATION reading address 0x18`。日志调用栈经过 Engine、PythonScriptPlugin、UE_MCP_Bridge 的 ExecutePython，项目 Editor 进程随后退出。引擎 `AnimInstance.cpp` 的 GetCurrentStateName 使用动画节点属性反向索引，只有 checkSlow 检查节点类型，之后直接按 FAnimNode_StateMachine 访问；本次没有解析 MainLocomotion 的真实节点索引而传入 0，存在将普通动画节点错误解释为状态机的风险。现有无 Engine 符号的调用栈不能给出内部精确故障行，但最后请求与引擎访问方式支持本次只读查询引发崩溃；代理已向用户明确承认查询错误，不归咎用户或据此认定动画资产损坏。

崩溃材料：`Saved/Crashes/UECC-Windows-C59FC92245DAFB4DEF3B84BA91220837_0000/`。临时脚本、录像拼图和采样：`Saved/UE_MCP_Bridge/sprint-idle-190708/`。本次查询没有写资产、注册采样回调或设置自动重试，不会随 Editor 重启自动再次执行；停止使用硬编码动画节点索引和该反射查询路径。后续先由用户重启 Editor 恢复桥接，再以已验证的属性及 Mesh 组件骨骼变换记录真实停步过程。顺滑问题仍未解决，不能将本批诊断或此前装配回读标记为视觉通过。

### 最新增量：18:59:28 冲刺回 Idle 不协调，补齐停步锁存接线

用户提供 `2026-11-10 18-59-28.mp4`，本批读取完整约 5.48 秒录像并提取 0.15 秒间隔拼图，重点检查约 3.6–4.5 秒的停步收尾。画面可见停步期间腿部与身体姿势变化，但单靠录像不能确定每帧实际状态或将不协调全部归因于某项参数。

正式源图回读确认此前停步修复尚有未落地的部分：Run_End 的 BS_Move_End 仍用实时 CachedVelocity 长度作为 X、实时 LocomotionAngle 作为 Y；Loop 已关闭，Run_End→Idle 混合已为用户确认的 0.1 秒。BlendSpace 的 300 速度层为 Walk_Stop，550 层为 Run_Stop，故减速会改变停步动作选择。与此前缺字段不同，本批 Editor 中 StopGroundSpeed、StopLocomotionAngle 均已加载，且不在 PIE、目标无未保存修改，可以补齐已有授权的锁存接线。

已运行项目根 `Tools/Editor/configure_yuno_stop.cjs` 完整模式，将 Run_End 的 X 改接 StopGroundSpeed、Y 改接 StopLocomotionAngle，并保存回读。保留原循环关闭、0.1 秒混合、转换条件、停步播放速率和全部动画帧位；没有新增 C++ 或改变实际跑速、制动、耗耐、输入与状态规则。脚本连接和失败恢复均显式替换目标输入连线，避免保留旧输入。

本批资产备份和前后完整图报告：`Saved/UE_MCP_Bridge/yuno-stop-1794308642771/`。录像拼图、修改前图和 274 个受保护动画文件的前后哈希：`Saved/UE_MCP_Bridge/sprint-idle-185928/`，动画文件哈希一致。工具语法及接线回读通过，未编译蓝图、未启动 PIE；用户需手动编译保存 ABP_Final_Samurai 后验收冲刺松方向回 Idle。此结果覆盖下文“两个字段未加载、X/Y 仍为旧接线”的历史状态；不等同停步脚步相位或全部视觉表现已验收。

### 最新增量：连续原地跳未及时重入起跳

上批起播与混合调整后，用户报告连续原地跳仍能复现。继续读取正式状态机，确认 `Jump_End` 只有到 Idle、Run_Loop、Run_End、Stunned 的出口，没有回到 Jump_Start 的直接路径。原地返回 Idle 的规则为 `!bShouldMove && Jump_End剩余时间<0.1秒`，落地动画长约 0.583333 秒，即通常约播放 0.483333 秒后才能退出；该出口也没有地面门禁。因此“物理已能再次起跳，但动画还在前一次落地收尾”是已确认的结构缺口。上批跳过蓄力只处理首次起跳的相位问题，未覆盖这条路径，不能将上批装配回读等同完整解决。

用户明确确认：落地后允许立即再跳，落地动作可以被再次起跳打断。用户退出 PIE 后，本批通过项目根 `Tools/Editor/configure_yuno_repeat_jump.cjs` 实际备份并保存：

- 新增 `Jump_End→Jump_Start`，条件 `bIsFalling && VerticalVelocity>0 && !bIsStunned`，混合 0.05 秒。读取实际离地和向上速度，不因单纯按下跳跃就强行动画起跳，也不增加空中跳跃次数。
- 原 `Jump_End→Idle` 保留原条件，额外要求 `!bIsFalling`，避免再次离地时继续选择落地→Idle。
- 保留上批 Jump_Start 起播 11/60 秒、其余四条进入混合 0.05 秒；保留所有物理参数、输入门禁、动画/通知帧位及 Montage。
- 写入经状态机 Schema 自动创建转换，所有 Bridge 图写入均 `deferCompile=true`；没有调用会自动编译的 `animation/add_transition`。现有起跳工具导出共享只读/写入辅助函数，作为模块加载不执行原配置。

备份与前后完整图回读：`Saved/UE_MCP_Bridge/yuno-repeat-jump-1794308163958/`。工具语法、配置与接线回读通过，保护目录 Sequence/Montage 哈希一致；没有编译蓝图或启动 PIE。仍需用户手动编译保存 `ABP_Final_Samurai`，用落地后立即再按跳跃的连续原地跳验收。本批证据说明结构缺口和接线修正，不包含修改后运行轨迹或视觉通过记录。

### 最新增量：立即离地与起跳动画错位（18:41:59 录像）

用户反馈先升空后播放起跳动作。只读核查确认 `DoJumpStart()` 最后直接调用 `Jump()`，动画在 `MovementComponent->IsFalling()` 为真后进入 `Jump_Start`；Idle、Run_Start、Run_Loop、Run_End 四条进入转换原混合均为 0.2 秒。当前起跳 `AS_Jump_Start_0_Seq` 长约 0.416667 秒，起播位置 0、速率 1、不循环。按原始姿势采样，前约 0.13 秒骨盆向下，之后蹬伸；立即起跳时继续从头播放这段动作，会造成物理上升与预备姿势错位。录像与配置支持此解释，但没有本次运行状态逐帧轨迹，不能声称已验证所有跳跃表现问题。

用户确认保留按键立即离地，动画跳过蓄力并缩短进入混合。本批不改 C++，新增项目根工具 `Tools/Editor/configure_yuno_jump_start.cjs`，默认起播 11/60 秒、进入混合 0.05 秒；可用两个命令行秒数覆盖。工具检查无 PIE、目标无未保存修改及起跳动画引用，备份 AnimBP，所有图写入使用 `deferCompile=true`；写入后回读参数，比较原转换条件和 Sequence/Montage 文件哈希，失败时尝试仅恢复本次属性并记录结果。

已实际保存 `/Game/ThirdPerson/AnimationAsset/ABP_Final_Samurai`：Jump_Start 播放器 `Start Position=0.183333` 秒，四条地面→Jump_Start 的 `Crossfade Duration=0.05` 秒。播放速率、循环与原转换条件保持，保护目录下的 Sequence/Montage 哈希前后一致，没有编辑动画或通知帧。备份、前后回读与调用报告：`Saved/UE_MCP_Bridge/yuno-jump-start-1794307762923/`。工具语法检查和装配回读通过，未编译蓝图、未启动 PIE，用户仍需手动编译保存 AnimBP 并验收原地/移动起跳及攻击后摇跳跃取消。本批不据源图保存标记运行验收完成。

手工微调：打开该 AnimBP，进入 `MainLocomotion/Jump_Start`，选序列播放器修改 `Start Position`；选 Idle、Run_Start、Run_Loop、Run_End 各自指向 Jump_Start 的转换箭头修改混合时长。物理 JumpZVelocity=500、GravityScale=1 的现有默认配置未修改；没有增加起跳延迟。

### 最新增量：冲刺途中疑似 Start→Loop 顿挫（17:48:56 录像）

用户提供 `2026-11-10 17-48-56.mp4`，明确关注冲刺途中的停顿，怀疑 Start→Loop。录像约 0.8–1.5 秒含闪避与接跑姿势变化；不单凭姿势认定当前动画状态。源图回读确认 `Run_Start/BS_Move_Start` 开启循环，`Run_Start→Run_Loop` 条件仍为剩余时间比率小于 0.1、混合 0.2 秒。

进一步发现默认属性复制缓存的实际问题：`BP_GA_Dodge_Yuno` 的 CDO 有 8 行、每行 8 个相位，但实际 PIE Ability 的 `RunHandoffSettings` 为空；停止/开始 PIE 之外新建的临时 Ability 对象也为空，证明问题不只是在运行中修改后旧实例未刷新。按当前源码，数组为空会在 `InitializeRunHandoff` 提前返回，无法执行直接进入 RunLoop 的交接。这个事实解释了为何不能把之前 CDO 配置保存当作提前交接已生效；尚未用状态轨迹证明原录像每一处顿挫的具体来源。

新增项目根工具 `Tools/Editor/configure_yuno_run_start.cjs`，已在用户停止 PIE 后完整执行：

- 备份正式 AnimBP、闪避 Ability 蓝图，关闭源 Run_Start 播放器循环。
- 更新闪避蓝图未连接事件节点的说明标记，调用 Bridge 的 `set_node_property(deferCompile=true)`，走 `FBlueprintEditorUtils::MarkBlueprintAsModified` 刷新 `UBlueprintGeneratedClass` 默认属性复制缓存。只改说明，不改事件引脚或可执行逻辑，不调用编译，不修改运行中的 Ability 对象。
- 写入后重新创建临时 Ability 对象，确认全部 8×8 相位与 CDO 导出文本逐项相同；CDO 配置值保持原样，起跑循环关闭回读通过。报告与备份：`Saved/UE_MCP_Bridge/yuno-run-start-1794304725083/`。
- `configure_dodge_run_handoff.py` 补充新对象继承回读；若不一致，不再报告 `early_handoff_configured=true`，提示刷新缓存或人工编译蓝图。未重新运行该配置工具覆写用户参数。

保持 Start→Loop 的原转换条件与 0.2 秒混合，保留原 Montage、Sequence、通知与帧位。本批不新增 C++；用户仍须手动编译保存 `ABP_Final_Samurai`、`BP_GA_Dodge_Yuno`，再用新 PIE 实例验收。本批回读只证明配置复制与源图设置，不代表新画面已通过。上一批停步锁存 C++ 字段仍未加载，该问题独立保留。

### 最新增量：松开方向后的停步顿挫

用户提供 `2026-11-10 17-24-58.mp4`，随后明确异常位于接跑后松开 W 的收尾，而不只是 Dodge_To_Run→RunLoop。没有据原录像中的静止画面直接认定加载或游戏线程卡顿。第一次临时采样因 Python 角色移动组件访问接口错误提前停止；修正接口后的采样由用户手动操作，代理未启动 PIE。

有效记录为 `Saved/UE_MCP_Bridge/dodge-hitches-20261110-174046/`。三次松键后的采样窗口共 240 次更新，最大墙钟间隔约 30.9 ms；其中一次速度在连续帧内从约 549.7 降为 303.1、122.3、0。该记录支持检查停步姿势接线，不能据此声称所有帧耗时均正常，也不能用之后的采样反推原录像每个停顿的根因。采样已停止，工具自行开启的 Trace 已关闭，新增 Trace 通道已撤销。

只读核查正式 AnimBP：`Run_End` 的 `BS_Move_End` 播放器仍循环，X 直接连接实时 `CachedVelocity` 的长度，Y 直接连接实时 `LocomotionAngle`。BlendSpace 的 300 速度层为 Walk_Stop，550 层为 Run_Stop；减速期间会改变停步动作的混合权重。`Run_End→Idle` 在剩余时间比率小于 0.1 时触发，原混合时长为 0.5 秒；Run_Stop 时长 1.5 秒，关闭循环后原混合可能超过剩余播放时间。用户确认这条转换改为 0.1 秒，之后自行微调。

- `CharacterAnimInstance.h/.cpp` 新增只读瞬态 `StopGroundSpeed`、`StopLocomotionAngle`，在覆盖本帧移动数据前保存上一轮有效地面移动帧参数；停步期间保持，恢复移动后自然刷新。不改实际速度、制动、Sprint 请求或攻击规则。
- 新增项目根工具 `Tools/Editor/configure_yuno_stop.cjs`。正常执行前检查两个新字段已加载、无 PIE、目标无未保存修改；备份后将 `Run_End` 的 X/Y 接到两个锁存字段，关闭停步循环，将 `Run_End→Idle` 混合设为用户确认的 0.1 秒，保存并回读。所有图编辑调用均 `deferCompile=true`；不编译蓝图。`--preflight` 只读；`--existing-only` 仅装配已加载的循环和混合属性，不宣称锁存接线完成。
- 当前源码新增字段尚未编译；工具预检已准确报告字段缺失，没有创建无效 getter。已完成第一步关闭源 `Run_End` 循环并保存回读，备份 `Saved/UE_MCP_Bridge/yuno-stop-1794303949364/`。后续装配结果单独记录，不以源码完成代替运行结果。

后续 Editor 装配已完成：用户停止 PIE 后，运行 `--existing-only`，再次确认停步循环关闭，并将 `Run_End→Idle` 混合从 0.5 改为 0.1 秒，源图保存回读通过。备份与完整调用报告在 `Saved/UE_MCP_Bridge/yuno-stop-1794304169740/`。没有编译蓝图；当前生成类的行为仍须用户编译后确认。完整模式因两个新字段尚未加载未执行，X/Y 仍为旧接线，需要下一次 C++ 编译重启后执行正常模式。

用户完成 C++ 编译并重启 Editor、停止 PIE 后，在项目根命令行执行：

```text
node Tools/Editor/configure_yuno_stop.cjs
```

再手动编译并保存 `ABP_Final_Samurai`。也可手工将 `Run_End/BS_Move_End` 的 X 改接“停步起始速度”、Y 改接“停步起始方向”，Loop 关闭，`Run_End→Idle` 的混合时长设为 0.1 秒。Montage、Sequence、通知帧、现有转换条件均保留。完整接线与修改后的视觉表现仍需用户编译加载后验证；没有实现足底 IK 或停步左右脚相位匹配。

### 最新增量：第 34 帧后提前接跑与脚步相位

工具修正与正式装配（2026-11-10 17:18）：用户执行配置脚本出现“预期一个 DefaultSlot，实际为 2”。只读核查发现源 `AnimGraph.AnimGraphNode_Slot_0` 与编译产物 `ExecuteUbergraph_ABP_Final_Samurai.AnimGraphNode_Slot_0` 被 ObjectIterator 同时计入；不是源图里重复放置了两个 Slot。已通过 `BlueprintEditorLibrary.find_graph` 获取实际源 AnimGraph，按节点 Outer 精确筛选，排除编译副本。修正脚本已在当前 Editor 完整运行，八向时间及 8×8 相位写入并保存；开关开启、混合 0.08 秒、DefaultSlot 持续更新均回读通过，目标蓝图无未保存修改。28 个相关 Sequence/Montage 文件前后 SHA-256 一致。备份与保护报告：`Saved/UE_MCP_Bridge/dodge-run-handoff-20261110-171823-568424/`。新增 C++ 字段已加载，不再是下文历史记录中的缺失状态；代理没有编译蓝图或启动 PIE，仍需用户手动编译保存两个蓝图后进行游戏验收。

编译修正（2026-11-10 17:09 用户构建日志）：`CharacterAnimInstance.cpp` 两处 C2248 来自直接调用 Proxy 的受保护 `GetStateMachineIndex` / `GetStateMachineInstanceDesc`。已改为继承自 `UAnimInstance` 的公共封装；调用前的 GameThread Proxy 同步仍保留。核对了本地 UE 5.7 头文件访问权限与封装实现，源码差异检查通过；代理未重新编译，修复后的构建结果待用户确认。

- 起因核查：原 Ability 只在 `OnCompleted` 后提出跑步请求；SprintComponent 再等下一次 Tick 刷新实际状态；DefaultSlot 的 `bAlwaysUpdateSourcePose=false`，RunLoop BlendSpace 没有同步组。ToRun 的默认 0.25 秒淡出还会在 0.45 秒开始，早于 0.566667 秒的无敌末尾。
- 用户确认保留原无敌，最早第 34 帧结束后交接。`FDodgeRunHandoffSettings` 的时间及 8 个目标方向相位、八向设置数组、提前接跑开关和混合时长均可编辑。配置数据先采用 34/60 秒与 0.08 秒混合，用户可微调；修改时间后也需重新核对对应脚步相位。
- `EscapeDodgeAbility` 仅对可交接的当前实例推迟自动淡出。检查时使用实际 Montage 位置、实例 ID、当前 AnimatingAbility、自身无敌持有状态和最后一个无敌通知结束。短期计时器每次只做常数级检查，不运行姿势搜索。结束、取消、失去资格或松方向会清理计时器并恢复实例参数；通知异常或跳播到末尾也退回原结束路径。配置不完整时沿用完整播放。
- 安全交接先解绑 Montage Task、通过 ASC 用自定义时长停播，再结束闪避并归还 Dodging，调用 SprintComponent。组件本帧同步实际跑步标志和状态，持续速度插值、成本与耗耐沿用既有 Tick。交接前松方向仍完整播放并作废本次接跑。
- `CharacterAnimInstance` 接收一次相位请求，下一轮游戏线程缓存阶段再核对移动/状态条件，在动画更新线程通过已解析的节点索引进入 `MainLocomotion/Run_Loop`、设置 BlendSpace 的归一化累计时间并刷新坐标过滤。基础姿势不再重播 Run_Start；外层 Slot 负责表现混合。原有地面/跳跃转换策略继续作为门禁。
- 当前 RunLoop 实际使用 `BS_Yuno_Locomotion`，速度轴最高 550，对应八向 `AS_Run_Loop_*`，没有使用 FastLoop。只读采样以去掉根旋转后的左右足首相对骨盆位置及运动速度匹配，生成 8×8 相位表；动画搜索在 Editor 离线执行，游戏中只查表。相位匹配不等于足底 IK，也不保证不同身体姿势完全重合；当前同向采样仍有约 17–29 cm 双足位置差，实际混合观感待验收。

新增工具/数据位于项目根 `Tools/Editor/configure_dodge_run_handoff.py` 与 `dodge_run_handoff_yuno.json`。脚本先校验采样 Sequence 哈希，检查目标蓝图未保存状态并备份；填入八向配置、开启 Slot 基础姿势更新、保存回读，不自动编译。不覆盖已填写的时间和相位。当前只执行了 `slot_only=True`：DefaultSlot 已保存回读为 `True`，备份与报告在 `Saved/UE_MCP_Bridge/dodge-run-handoff-20261110-170411-722431/`；Editor 缺少三个新增 C++ 字段，提前交接配置尚未写入。Montage、Sequence、原通知和帧位未修改。

用户编译 C++ 并重启后，在 Editor Python 控制台执行：

```python
exec(open(unreal.Paths.project_dir() + 'Tools/Editor/configure_dodge_run_handoff.py', encoding='utf-8').read())
```

然后手动编译并保存 `BP_GA_Dodge_Yuno`、`ABP_Final_Samurai`。可在闪避 Ability 默认值中调整“允许提前接跑”“提前接跑混合时长”“八向提前接跑配置”；八向顺序为前、前右、右、后右、后、后左、左、前左。工具可用 `configure_dodge_run_handoff(preflight_only=True)` 只读检查。新增 USTRUCT 需要 C++ 编译加载；本次没有调用 C++ 或蓝图编译，没有启动 PIE。源码/引擎签名检查、Python 语法检查与资产读取不能替代编译或运行验收。

本次源码涉及 `EscapeDodgeAbility.h/.cpp`、`CharacterAnimInstance.h/.cpp`、`SprintComponent.h/.cpp` 和 `EscapeGame.Build.cs`（私有依赖 AnimGraphRuntime）。只在现有未提交改动上局部追加，未提交 Git。帧率低时位置检查可能晚于交接点一个游戏帧；快速改向、Root Motion 到移动组件的位移和脚底滑动仍须游戏中核验。

| 文件 | 作用 |
| --- | --- |
| `Character/EscapeGameCharacter.h/.cpp` | 新增可配置的“允许跳跃取消攻击后摇”。起跳前核对当前轻击/重击 Ability、所属 Montage 与实际播放位置，仅在该 Montage 的 DodgeCancel 范围内取消当前 Ability；通过其现有结束路径清理检测与输入，再请求 Jump。移动输入及松开事件通知 SprintComponent 和当前闪避 Ability。 |
| `Character/Components/SprintComponent.h/.cpp` | 单独保存闪避接跑请求，与 Shift 请求并存；以真实方向输入判断接跑，不把 Root Motion 速度当作按键。接跑前核对地面、体力、输入锁与状态；松方向、攻击、重新闪避或进入受控状态时清除接跑请求。沿用现有速度插值、跑步状态与耗耐。 |
| `Combat/GAS/Abilities/EscapeDodgeAbility.h/.cpp` | 起手按真实方向选择一种 Montage，共用八向索引和一次扣费，不再在完成回调中播放第二个动作。监听所选动作的无敌窗口。只有 Dodge_To_Run 正常完成且期间没有松方向，才在归还 Dodging 标签后请求持续跑；取消不接跑。 |
| `Tools/Editor/configure_dodge_to_run.py`（项目根） | 为 `BP_GA_Dodge_Yuno` 填入八个对应引用。写入前核对原闪避骨架、Slot、长度和反射字段，备份该蓝图；允许用户新增的无敌通知并保持原样，只保存该蓝图并回读字段。报告同类实例与 CDO 的差异，提示人工编译蓝图，不代为编译或修改动画资产。 |

起手选中的 Dodge_To_Run 缺配置或加载失败时，记录对应类型的警告并结束本次 Ability；不支付成本，不取消原攻击，不静默改播普通 Dodge。

跳跃门禁不扩展到旧 CombatComponent 攻击或其他 Ability。旧全局窗口标签不能单独放行；按当前 Ability 的 Montage 内通知范围检查，优先取活动实例，淡出时取仍在播放的实例。无法起跳时不取消攻击。开关默认开启。

## Editor 装配

正式资源路径以 `/Game/ThirdPerson` 为准。当前 `Dodge_To_Run` 八方向资源均可加载，长度约 0.7 秒、60 fps、`DefaultSlot`，与原单次闪避 Skeleton 相同；不使用 `Fast_F_0` 变体。按用户最新授权，八份 Montage 均已新增一个原生 Branching Point 的 `ANS_CombatWindow`，Tag=`Window.Combat.DodgeIFrame`，第 18 帧开始、第 34 帧结束，即 0.300000–0.566667 秒。已逐项保存回读；原长度、Slot、Sequence、Section、播放速率和混合参数不变。普通 Dodge 八份、ToRun Sequence 八份及 Fast 变体共 17 份保护资产哈希保持。

通知操作备份与报告：项目根 `Saved/UE_MCP_Bridge/dodge-to-run-iframes-1794299504499/`，`report.json` 中 `complete=true`，8/8 通过。仅新增获授权的通知，没有重导出动画。

| 中文字段 | 动作后缀 |
| --- | --- |
| 前向接跑过渡 | `F_0` |
| 前右向接跑过渡 | `F_R_45` |
| 右向接跑过渡 | `R_90` |
| 后右向接跑过渡 | `B_R_45` |
| 后向接跑过渡 | `B_180` |
| 后左向接跑过渡 | `B_L_45` |
| 左向接跑过渡 | `L_90` |
| 前左向接跑过渡 | `F_L_45` |

全部位于 `/Game/ThirdPerson/AnimationAsset/Montages/Dodge/Dodge_To_Run/AS_Dodge_to_Run_<后缀>_Seq_Montage`。

用户编译 C++ 并重启 Editor 后，在 Python 控制台执行：

```python
import unreal
exec(open(unreal.Paths.project_dir() + 'Tools/Editor/configure_dodge_to_run.py', encoding='utf-8').read())
```

脚本只配置 `/Game/ThirdPerson/Blueprints/Abilities/BP_GA_Dodge_Yuno`，新增开关设为开启。若该蓝图有未保存修改，脚本会要求先手动保存。也可在其类默认值中手工设置表中八项。跳跃取消不需要新的通知装配。

历史初次预检时模块未加载九个新字段，`ready=false/written=false`，报告为项目根 `Saved/UE_MCP_Bridge/dodge-to-run-preflight-20261110.json`；随后用户编译、执行脚本并保存了八项默认引用，详见下方纠正记录。已有引用无需因本次入口逻辑修正再次填写。

### 用户执行脚本后的运行时核查纠正

用户随后编译并重启 Editor，执行脚本。`Saved/UE_MCP_Bridge/dodge-to-run-20261110-161216-465372/after.json` 记录 `written=true`；默认对象八项引用已填好，玩家配置类引用也正确。但是用户反馈长按 W 后 Alt 闪避仍有停顿，不能据默认对象回读判定接跑已经运行。

只读核查发现 `/Game/Maps/UEDPIE_0_BattleScene.BattleScene:PersistentLevel.BP_Yuno_C_0.BP_GA_Dodge_Yuno_C_0` 的八项接跑引用全部为 None；蓝图 CDO 的八项均非空。16:16:46、16:16:48、16:16:50（本地时间）的日志明确报告“Dodge 接跑未启动：当前方向的接跑过渡 Montage 未配置或加载失败”。本次先修复实例配置生效问题，不能据此断言接跑动画本身或通知时间有误。

UE 5.7 `FBlueprintEditorUtils::MarkBlueprintAsModified` 会调用 `UBlueprintGeneratedClass::UpdateCustomPropertyListForPostConstruction`。原脚本只修改 CDO 并保存，没有刷新这个默认属性复制缓存，CDO 回读不足以验证后来由 GAS 创建的 Ability 实例。现补充现有同类实例与 CDO 的差异报告，并明确写入后的人工步骤：停止 PIE，打开 `BP_GA_Dodge_Yuno`，点击蓝图编译并保存，再重新开始游戏。本脚本及代理均不代为编译，不修改运行中实例以掩盖后续生成问题。

该次核查后的最新修正：用户进一步明确 Dodge 与 Dodge_To_Run 应为两种起手，已授权改为本文开头的直接选择逻辑，并确认新动作的无敌窗口及松方向仍播完。旧的串行播放设计作废。人工编译后新实例的默认配置继承，以及修正后与持续跑的真实衔接表现仍待运行验证。

## 验证边界

- 已核对源码调用、UE 5.7 的 CanJump、Notify 时间方法和 Montage Task 完成/取消/任务释放行为，局部差异空白检查通过。
- 未启动 C++ 编译、蓝图编译、自动化测试或 PIE。此前编译成功不覆盖本批源码。
- 待用户编译及运行确认：四轻击/重击窗口内外跳跃、跳跃后检测/连段清理、Alt 单独起手与八向有方向起手、Dodge_To_Run 接持续跑、途中松方向仍播完且不接跑、新无敌帧/受击中断/体力耗尽、Shift 与接跑请求独立，以及实际 Root Motion 衔接手感。
- 初轮代码任务未改资产；本次按用户最新明确授权仅新增八份 Dodge_To_Run 的第 18–34 帧通知，其他原帧位不变。保留已有未提交修改，未暂存或提交。
