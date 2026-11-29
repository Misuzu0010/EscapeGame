# 普通近战敌人续接计划

## 已确认范围

- 用户要求先普通小怪、Boss 最后；第一版单次斩击，完整前摇与后摇，受击可打断。
- 复用 Katana 动作，使用原 UE4 白模和独立原骨架动画副本；后续换模型，不把逻辑绑定尤诺或白模路径。
- 先延续原子计划的角色组件、GAS、统一攻击检测与结算后端，不套用 Boss E02 的距离、权重和连招决策。
- 参数是首次装配初值，尚未完成运行时平衡或视觉验收。

## N01：源码接线已完成，用户报告编译成功

采用角色装配、Ability 编排动作、行为树选择时机的职责划分。

- `EscapeMeleeEnemyCharacter` 继承现有 `AICharacter_1`，组合 WeaponDefinition、武器和剑鞘；硬控或死亡时作废攻击、取消本小怪近战 Ability、停止寻路。
- `EscapeEnemyMeleeAbility` 接入现有 AttackRuntime、武器轨迹检测与统一结算。启动时从黑板读取合法活体目标并锁定本次目标；校验 Mesh、Montage、实例号与 ASC 所有权，拒绝旧通知。
- `BTTask_EnemyMeleeAttack` 等待同一 Ability Spec 结束；中断时先解绑再取消，完成 Montage 后摇才返回，没有新增任务 Tick 轮询。
- 新标签 `Ability.Combat.EnemyMelee`。未扩大普通小怪的弹反资格。
- 用户已明确报告 C++ 编译成功；代理未调用 UE C++ 构建。

## N02–N04：独立资产装配已完成，PIE 待验收

正式目录：`/Game/AI/Normal/Katana`，共 37 个资产。

| 职责 | 资产 |
| --- | --- |
| 拖入关卡的小怪 | `BP_Enemy_Katana` |
| 专用控制器、行为树、黑板 | `BP_EnemyKatanaController`、`BT_Enemy_Katana`、`BB_Enemy_Katana` |
| 受控门禁 | `BTD_EnemyCanAct` |
| 单次斩击能力、武器配置 | `BP_GA_EnemyMelee`、`DA_Enemy_Katana` |
| 独立 UE4 网格、骨架 | `SK_Enemy_UE4`、`SKEL_Enemy_UE4` |
| 动画蓝图与移动混合 | `ABP_Enemy_Katana`、`Animations/BS_Enemy_Locomotion` |
| 武器、剑鞘 | `SM_Enemy_Katana`、`SM_Enemy_Sheath` |

动画目录包含 13 段原 UE4 序列、11 个 Montage 和一个 BlendSpace。待机/跑步接 GroundSpeed → BlendSpace → DefaultSlot → Root；沿用 CharacterAnimInstance 的角色速度读取，没有引用尤诺动画资产。

攻击使用 `AM_Enemy_Combo_Attack_01`，保留完整 2.5 秒。按 60fps 刀尖姿态采样，把首次拔刀斩的伤害窗口设为第 9–18 帧，即 0.15–0.30 秒，仅有一个 `ANS_MeleeWeaponDetection`。这是装配初值，窗口和动作可读性仍需 PIE 观察，未宣称手感已验收。攻击/受击/死亡序列开启 Root Motion，AnimBP 使用 MontagesOnly；待机/跑步锁根，死亡 Montage 关闭自动淡出以保持末帧。

武器挂点是 `katana_weapon_01`，剑鞘挂点是 `katana_sheath_01`；复制的武器保留 TraceStart/TraceEnd Socket。默认生命伤害 20、架势伤害 10、攻击起手距离 200、半角 70 度；普通受击控制时长沿用 0.2 秒。普通与 Large 各四向受击、两种站立死亡已配置。未擅自启用架势阈值、倒地或空中 Large Hit 链。

行为树优先级：死亡等待 → 可行动分支 → 受控等待。可行动分支内有感知目标时追击、转向、单次攻击、后摇完成后等待 0.6 秒；失败回退等待 0.25 秒；无目标时沿用随机巡逻。追击距离 120，关闭 MoveTo 的角色/目标半径叠加，避免与 Ability 的 200 距离门禁冲突。受控 Decorator 观察中断设 Both，持续读取 CanRunCombatActions，可阻止受击期间重新寻路。控制器保留原感知图，只替换行为树引用。

## 恢复记录与验证依据

上次桥接加载的旧备份引用了已经迁走的 `/Game/临时目录/.../UE4_Mannequin_Skeleton`，缺骨架初始化后继续复制触发 Editor 断言崩溃。用户重启后先临时恢复原骨架依赖，再加载备份，复制到独立目录并接到同结构的正式骨架。没有对尤诺骨架强换引用。正式副本全部接好后解除临时源引用，临时依赖骨架已清理。

已验证：

- 13 段动画各有 72 条轨道，均能匹配 UE4 网格；每段抽查首帧、四分之一、中间及末帧的所有骨轨，副本与原片姿态一致。
- 新 AnimBP、Decorator、Ability 蓝图、小怪和控制器蓝图编译均零错误、零警告；图连接、CDO、BT 节点、Socket 与攻击窗口已回读。
- 修正桥接创建 BT 编辑器根时自动改用默认 Boss 黑板的问题，同时修正图根和运行树引用；最终是专用 `BB_Enemy_Katana`。巡逻节点明确绑定 `PatrolLocation`。
- 551 个已有 ThirdPerson/AI 文件的 SHA-256 全部未变；最终 Content 无脏包，临时骨架不存在。
- 没有启动 PIE、Automation 或单元测试，没有修改地图或放置敌人实例；运行时命中、取消、导航和视觉表现待用户验收。

桥接报告：项目根 `Saved/UE_MCP_Bridge/normal-enemy-20261112/`，包含 `final-assembly.json`、`final-behavior-tree.json`、图连接快照、`final-attack-montage.json`、`final-protected-hashes.json` 与 `calls.jsonl`。

## 下一步

在有 NavMesh 的测试区拖入 `BP_Enemy_Katana`，观察发现玩家、追击、单斩、前后摇、受击打断与死亡。优先反馈挥刀太快/太慢、距离过远/过近、武器挂载偏移或受击仍移动等可观察现象，再调整对应资产参数。

N05 的硬直递减、普通敌人弹反、失衡/处决资格属于核心规则，需先由用户确定，不能据现有装配标成已完成。普通小怪闭环验收后再继续 Boss。

## 后续修正：巡逻与导航

用户反馈不移动后确认 BattleScene 缺少导航数据，已新增测试区导航范围并设动态生成。巡逻改为独立 BTT_EnemyPatrolPoint，明确绑定 PatrolLocation、半径 1000；显式执行一次随机可达点查询，失败正常结束任务。移动后停留 0.5±0.05 秒，感知目标和受控状态仍能抢占巡逻。专用任务蓝图编译通过，编辑器导航投影与完整路径查询通过；仍未启动 PIE。独立小怪目录目前共 38 个资产。
