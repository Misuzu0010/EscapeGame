# 玩家跳劈、翻滚、跑跳接入（2026-11-12）

## 已确定的规则

- 单次 Alt 沿用原闪避；首次闪避成功后 0.28 秒内再次按 Alt，启动八向 Roll，替换首击闪避。间隔可在 BP_Yuno 的“翻滚双击间隔”调整。第二击失败不取消第一击，不回退成普通闪避。
- 翻滚复用闪避 Ability 的方向选择、耐力支付及结束/中断清理，独立使用 Roll 动画。普通闪避、翻滚分别沿用每次 15 耐力的成本，因此完整“闪避→翻滚”共消耗 30。此次没有擅自指定 Roll 无敌帧，也不播放 Roll_to_Run 或复用 Dodge_To_Run 的脚步相位。
- 跑动中空格起跳，方向起跳后经真实离地/落地状态，播放方向落地接跑片，再进入跑步循环。起跳物理和原冲刺请求保持原有规则；不会因为跳跃额外强制开启 Shift 冲刺。
- 用户确认空中左键触发跳劈：生命伤害 40、架势伤害 25、耗耐 15，落地劈砍段通过原武器 Start/End Socket 轨迹设施检测命中，不增加落地范围伤害。

## 资源核对与八向边界

- Roll 有八份原始方向序列，已建立八份 DefaultSlot Montage，位于 `/Game/ThirdPerson/AnimationAsset/Montages/Roll`。
- Jump_Start 与 Jump_to_Run 仅有四个普通方向，另有原地起跳/落地和前向 Fast 变体。新建 `BlendSpaces/BS_Yuno_JumpStart`、`BS_Yuno_JumpLand`，用四个普通方向与原地片混合；四个斜向由相邻方向插值，**不是八份独立原片**。未使用 Fast 变体。
- `Jump_to_Run` 骨骼采样表现为从空中姿势过渡到前倾跑姿，接在落地阶段。起跳原地片长约 0.4167 秒，方向片长 0.75 秒；新播放器保留旧原地片第 11 帧对应的归一化起播相位约 0.44，方向片按相同比例起播。运行观感仍需确认。
- 跳劈 02、03 都是 Start/Loop/End 三段。02 的 Start 是举刀、Loop 保持空中举刀、End 是劈砍及收刀；因此只预览 Loop 不代表整套动作。新建 `Montages/AirAttack/AM_Yuno_AirAttack_02`，Start→Loop，Loop 自循环，End 无后继。按真实着地切 End。八向通过起手时相对角色朝向量化输入、转向后共用这套片，**不是八份侧向跳劈原片**。
- 新跳劈 Montage 的武器检测通知覆盖 End 原片第 3–21 帧，即原片 0.05–0.35 秒。这是依据举刀下劈采样给出的初始配置，可在新 Montage 中调整；未改原序列或原有通知。
- 玩家原有 StateMachineComp 已配置 `Knock_Down_Start / Loop / End` 三份 Montage；既有生命周期为 Start→至少两秒 Loop→确认着地→End→Idle，期间维持受控状态。骨骼采样中 Loop 与 End 姿势连续，因此保留现有起立链，不额外接 `Get_Up_B/F`。后两者分别从仰卧/俯卧起身，不具备八向版本；需要布娃娃倒地时应另行定义正反面和方向规则。

## 代码与蓝图

- `UEscapeRollAbility` 继承 `UEscapeDodgeAbility`，只配置 Roll 资产、关闭接跑、约束地面启动。父类新增受保护开关，翻滚在自身资源校验、支付成本之后才取消前一个 Dodge，避免复制整套闪避实现。
- 角色输入层记录一次成功闪避的时间，不增加常驻 Tick 或双击等待计时器。空中左键与原地面轻/重击按住判定分流，空中松键不会意外释放地面重击。
- `UEscapeAirAttackAbility` 持有一个 Montage Task。着地检查仅在本次动作期间以 60 Hz 运行，读取移动模式与 Montage 实例，不做姿势搜索。无强制下坠或重力改写；空中最多等待 12 秒，超时、受控、死亡、失去播放所有权或落地后再次离地时取消。
- 跳劈检测核对角色 Mesh、Montage、实例编号、End Section 和地面状态，复用 AttackRuntimeComp 的一次目标去重。结束时清理检测实例、通知/状态监听、计时器、播放任务和临时转身设置；正常淡出交给 Task 完成回调，不误判为外部取消。
- 角色构造函数默认配置 `EscapeRollAbility`、`EscapeAirAttackAbility`，并加入现有 GrantConfiguredAbilities 列表。新增原生能力标签为 `Ability.Combat.Roll`、`Ability.Combat.AirAttack`。
- `ABP_Final_Samurai` 的 Jump_Start、Jump_End 改接方向 BlendSpace。移动意图选择完整移动/原地权重，方向读取现有 LocomotionAngle；同步重接原剩余时间 getter 到新播放器。Jump_End→Run_Loop、Jump_End→Run_End 保留原条件并增加剩余时间小于 0.1 秒门禁，避免直接绕过落地动作。再次起跳和眩晕入口保留。原 SequencePlayer 节点暂作断线备份，已无 getter 指向它们。
- 旧 `configure_yuno_jump_start.cjs` 新增方向图门禁，避免修改停用节点后错误报告已经生效。方向装配工具重复运行会保留现有调整。

## 已完成的装配与证据

- `Tools/Editor/configure_player_action_assets.cjs` 已实际运行成功：八份 Roll、一份三段跳劈 Montage、两份 BlendSpace 已创建，骨架、DefaultSlot、三段/循环及检测通知回读通过。
- `Tools/Editor/configure_yuno_directional_jump.cjs` 已实际运行成功，源图、输出连接及 getter 引用已经保存回读；之后补齐完整移动权重和原地起跳相位。
- 全部 274 份原序列和 54 份原 Montage，共 328 份保护资产的 SHA-256 从首次操作前到末次核查一致。没有保存全部、启动 PIE 或提交 Git。
- 资源报告：项目根 `Saved/UE_MCP_Bridge/player-action-assets-1794450449592/`。首次创建资源时发现 Python 不暴露 Montage 内部 Section 数组，已改用桥接原生 Section 操作，仅恢复本轮新建的跳劈资源后重新完成回读。
- AnimBP 操作前磁盘备份：`Saved/UE_MCP_Bridge/directional-jump-1794450687982/ABP_Final_Samurai.uasset`。原图及新增接线报告同目录；权重、相位增量分别保存在 `jump-blend-weight-fix.json`、`jump-start-phase-preserved.json`。
- 综合回读：`Saved/UE_MCP_Bridge/player-actions-final-audit.json`。姿势采样与示意图：同目录 `action-poses.json`、`action-poses.png`。采样图仅辅助辨认动作阶段，不能替代实际角色运行观感。

## 编译与运行边界

本轮遵守“不手动调用 UE 编译”。**C++ 和蓝图均未编译，也未进行游戏验收**；编辑器仍加载旧模块，因此当前会话内新原生 Roll/AirAttack 类尚不可用。静态引擎签名核对、资产读取、源图保存及哈希一致均不代表编译成功或游戏中已经可用。

用户自行编译 C++ 并重启 Editor 后，编译保存 `BP_Yuno` 与 `ABP_Final_Samurai`。`BP_Yuno` 新字段“Roll Ability Class / Air Attack Ability Class”应分别继承原生 `EscapeRollAbility / EscapeAirAttackAbility`；如被蓝图默认值覆盖为空，应手工选回对应类再编译保存。要在编辑器调整跳劈数值，可基于原生能力创建专用 Ability 蓝图并替换角色类引用。

待人工验收：八向 Alt→双击 Roll、第二击耐力不足保留首击、受击取消；原地/跑动跳跃、八向落地接跑、空中及落地松方向、再次起跳；空中左键的三段衔接、落地前不造成伤害、落地同一目标只命中一次、受击/倒地/死亡与超时清理。Roll 无敌窗口、原片重定向观感与脚底滑动尚未配置或确认，不能声称完成最终动作手感验收。

## 跑跳落地不明显的后续修复

用户反馈跑跳效果不明显后，实际回读发现：`Jump_End` 输出已被恢复为 `AS_Jump_End_0_Seq`，方向落地 BlendSpace 虽然保留且接有输入，但 Pose 未连接输出，三个剩余时间 getter 也指向原序列。因此当时的跑跳落地片未参与状态姿势输出，并非两个独立落地状态混合冲突。另有 `Jump_End→Run_Loop`、`Jump_End→Run_End` 同时要求 `bShouldMove`，两条转换优先级同为 1。

在用户停止 PIE 后，执行项目根 `Tools/Editor/fix_yuno_jump_land_handoff.cjs`，仅修改目标 AnimBP：

- 将 `BS_Yuno_JumpLand` 接回 `Jump_End` 输出，三个剩余时间 getter 同步改指该播放器。
- 保留着地门禁与剩余时间小于 0.16 秒门禁。仍在移动时进入 `Run_Loop`；不再移动且从跑动起跳时进入 `Run_End`；不再移动且从原地起跳时进入 `Idle`。三个出口互斥，原地起跳后在空中开始移动也可落地接跑。
- 保留当前原始起跳播放器、再次起跳规则及转换混合时长。方向片仍为四向插值覆盖八向，未更改原序列、Montage 或 BlendSpace 样本。

源图、输出接线、计时引用及相邻图均已回读；其他动画资源哈希一致。执行报告及操作前磁盘备份在项目根 `Saved/UE_MCP_Bridge/yuno-jump-land-fix-1794461976929/`。工具已完成 Node 语法检查并实际执行，未调用 UE 编译、启动 PIE 或进行运行验收；用户需手动编译保存 `ABP_Final_Samurai` 后观察持续按方向落地、松方向落地与八向接跑。

## 落地状态刚进入即退出的初始化保护

用户随后反馈 `Jump_Loop→Jump_End→Idle` 疑似跳过落地。当前图已确认落地 BlendSpace 输出和计时引用正确，自动转换规则未启用。引擎源码揭示上一轮遗漏的边界：`FAnimNode_BlendSpacePlayerBase::Reinitialize` 清空样本缓存；无样本时 `GetCurrentAssetLength` 返回 0，`GetCurrentAssetTimePlayRateAdjusted` 也为 0，因此 `FAnimInstanceProxy::GetInstanceAssetPlayerTimeFromEnd` 返回 0，立即满足原有 `remaining < 0.16`。`FAnimNode_StateMachine::Update_AnyThread` 允许同帧连续转换，而样本尚未更新，因此具备同帧进入落地又退出的条件。此因果链已由 UE 5.7 源码核对，尚未捕获用户这次跳跃的逐帧运行数据。

用户停止 PIE 后，更新并执行项目根 `Tools/Editor/fix_yuno_jump_land_handoff.cjs`：三个落地出口均增加 `GetInstanceAssetPlayerLength(实际落地播放器) > 0`，与原完整条件做 AND。保留剩余秒数门禁、互斥分流、混合时长、再次起跳和落地姿势图；不设置固定等待时长，也不限制整个状态机每帧的转换次数。

新增长度 getter 的引用、函数和接线已回读；既有规则输入及其他动画资源哈希保持一致。备份及报告位于项目根 `Saved/UE_MCP_Bridge/yuno-jump-land-init-guard-1794462564486/`。Node 语法检查及工具执行成功；未调用 UE 编译或启动 PIE，仍需用户手动编译保存 `ABP_Final_Samurai` 后确认原地跳跃的落地段、跑跳落地、连续起跳表现。

## 使用现有落地动画补齐接走

用户明确要求执行接走方案。资源目录未发现 `Jump_to_Walk`；读取当前 `/Game/ThirdPerson/AnimationAsset/Locomotion/BS_Yuno_Locomotion`，行走样本速度为 300，跑步样本速度为 550，移动循环已覆盖八向。因此继续复用现有 `Jump_End` 和地面移动循环，不新建伪装成原片的动画序列，也不增加独立 Walk 状态。

实际执行项目根 `Tools/Editor/configure_yuno_jump_walk_handoff.cjs`：

- `Jump_End` 的落地 BlendSpace 保留 `bShouldMove` 门禁。移动时，将 `GroundSpeed` 从 300–550 映射到原有落地速度轴 0–500；300 及以下使用原地落地片，550 及以上使用方向 `Jump_to_Run`，中间按速度混合。松方向时轴输入仍为 0。
- `Jump_End→Run_Loop` 的剩余时间阈值按相同速度区间从 0.24 秒过渡到 0.16 秒。低速时略早混入已有行走循环，保留着地缓冲并减少完整收势再迈步的停顿；该状态名虽为 Run_Loop，实际承载同一个走跑 BlendSpace。0.24 秒是本轮初始调参，尚未经过运行观感确认。
- 保留该转换的 0.16 秒混合时长、三个出口的初始化保护和互斥规则，以及起跳、再次起跳、停步和待机配置。没有更改原动画序列、Montage 或任何 BlendSpace 样本。

工具已完成 Node 语法检查并实际执行；新增节点、输入连线、速度区间和窗口值均已回读，其他动画资产哈希一致。备份及报告：项目根 `Saved/UE_MCP_Bridge/yuno-jump-walk-1794464787621/`。未调用 UE 编译或启动 PIE；需手动编译保存 `ABP_Final_Samurai` 后观察八向走跳落地、跑跳落地、落地前变速和松方向表现。专用落地接走原片仍然缺失，因此此方案属于姿势混合替代，不能据源图回读认定脚步已完全自然。

## 翻滚与跳跃的状态互斥

用户明确要求翻滚期间禁止跳跃、跳跃期间禁止 Alt。Alt 当前绑定 `Input_Dodge`，单击为闪避、双击为翻滚；本轮据此限制这两个动作的空中起手。

- `UEscapeRollAbility` 持有新增的 `Action.State.Rolling` 激活标签。`AEscapeGameCharacter::Jump` 在该标签存在时直接丢弃请求，不缓存到翻滚结束；`CanJumpInternal_Implementation` 在移动组件真正尝试起跳时再次检查。正常结束、取消、受击中断或激活失败均由 GAS 的既有生命周期移除标签，不新增 Tick、计时器或独立锁标志。
- `Input_Dodge` 在非地面状态或已有 `bPressedJump` 请求时拒绝 Alt，清除双击时间。`Jump` 接受请求时也清除旧双击时间，避免跨越跳跃把旧 Alt 判成翻滚首击。
- `UEscapeDodgeAbility::CanActivateAbility` 和真正激活阶段共用地面检查，覆盖直接调用 Ability 及同帧先按空格、尚未切换 Falling 的情况；检查发生在扣耐力与取消攻击之前。Roll 继承这条限制。

此次仅修改 C++ 与本文档，未修改动画资产。已核对引擎 `Jump`、`CanJumpInternal_Implementation` 的虚函数签名及 `bPressedJump` 可见性；未调用 UE 编译或进行运行测试，需用户自行编译 C++ 后确认翻滚中空格无效、跳跃中单/双击 Alt 无效、落地或翻滚结束后重新按键恢复动作。
