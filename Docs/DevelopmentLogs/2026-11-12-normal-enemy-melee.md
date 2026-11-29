# 普通近战小怪：源码与独立资产装配

## 本轮结果

用户确认先普通小怪、Boss 最后，第一版单次斩击，完整前后摇且受击可打断。使用原 UE4 白模和 Katana 动作，后续可换敌人模型。

已新增普通小怪角色子类、单斩 Ability、等待 Ability 结束的 BTTask 与 EnemyMelee 标签。采用角色装配、Ability 生命周期、行为树行动选择的职责划分；复用既有 AttackRuntime、武器轨迹检测和统一伤害结算。没有新增扣血入口或接管未冻结的硬直递减规则。用户已报告 C++ 编译成功。

通过已打开 Editor 的桥接创建 `/Game/AI/Normal/Katana` 下 37 个独立资产。入口是 `BP_Enemy_Katana`，配套专用 Controller/BB/BT、受控 Decorator、Ability/WeaponDefinition、UE4 网格/骨架、武器/剑鞘、AnimBP、13 段序列、11 个 Montage 和移动 BlendSpace。

行为树保留原感知机制，接通追击 → 转向 → 等待单斩完整结束 → 0.6 秒间隔，并保留无目标巡逻。受控门禁同时覆盖战斗和巡逻，设 Both abort；攻击取消仍由角色事件即时关闭。巡逻任务绑定 PatrolLocation。修正桥接新建 BT 编辑器根自动套用 Boss 黑板的问题，最终图根与运行树都使用独立小怪黑板。

攻击 Montage 长 2.5 秒，根据原片 60fps 刀尖姿态采样在 0.15–0.30 秒配置唯一的 ANS_MeleeWeaponDetection 窗口。默认伤害 20、架势伤害 10、起手距离 200、受击时长 0.2 秒。四向普通/Large 受击与两种站立死亡已接入；攻击/受击/死亡开启根运动，死亡关闭自动淡出，待机/跑步锁根。这些是装配初值，未宣称手感或运行时行为已通过验收。

## 崩溃恢复

旧动画备份仍引用已迁走的原骨架路径。上次在缺骨架初始化的包上继续复制导致 Editor 断言崩溃；用户重启后先恢复临时依赖，再正常复制和改接同结构独立骨架。13 段副本的 72 条骨轨均匹配白模，四组抽样帧的所有轨道姿态与原片一致。完成正式引用后已移除临时骨架，没有恢复旧目录作为运行依赖。

## 验证范围

- 用户报告 C++ 编译成功；代理没有调用 UE C++ 构建。
- 本轮涉及的五个蓝图/AnimBP 编译零错误、零警告，引用、图连接、BT 参数、武器 Socket 与唯一伤害窗口均已回读。
- 551 个已有 ThirdPerson/AI 文件哈希未变。最终 Content 无脏包，临时骨架不存在。
- 本轮三个 Editor 脚本通过 Node 语法检查；差异空白检查无输出。
- 没有启动 PIE、Automation 或单元测试，没有修改地图。导航、实际伤害、打断、死亡和动作视觉表现仍需运行验收。
- 原有未跟踪文件保留，没有提交或切换分支。

工具位于项目根 `Tools/Editor/assemble_normal_enemy.cjs`、`finish_normal_enemy.cjs`、`audit_normal_enemy.cjs`。资产创建阶段只运行一次；回读用 `node Tools/Editor/audit_normal_enemy.cjs`。原危险旧恢复流程已移除。报告保存在 `Saved/UE_MCP_Bridge/normal-enemy-20261112/`。

完整装配参数与后续规则边界见 `../Plans/Combat/2026-11-12-normal-enemy-melee-continuation.md`。下一步将 BP_Enemy_Katana 拖到有 NavMesh 的测试区进行运行验收，再按观察结果调整资产参数。

## 续修：BattleScene 不移动与巡逻

用户反馈小怪看起来不能移动并要求加入巡逻。桥接回读确认当前 BattleScene 没有 NavMeshBoundsVolume 或 Recast 导航数据，原有 MoveTo 无法寻路；编辑器中 Pawn 没有 Controller 属于未开始 PIE 的正常现象，未把它误判为控制器配置故障。

- 在测试区新增 NavMeshBounds_EnemyDemo，中心 (500,300,100)、半尺寸 (4000,4000,500)。Recast 使用 Dynamic，导航范围体不随 World Partition 空间流送卸载；只保存两个新建导航 Actor 的外部包，保留用户原有未保存敌人摆放包。
- 将共享随机巡逻任务复制为独立 BTT_EnemyPatrolPoint，修复纯随机导航查询被多次计算，以及无效 Pawn/第二次选点失败时任务不结束的问题。查询改为显式执行一次，成功结果写入 PatrolLocation；失败明确返回失败。
- 行为树巡逻分支更换为专用任务，半径 1000（10 米），MoveTo 后停留 0.5±0.05 秒。原感知追击和受控门禁继续生效。
- 专用任务蓝图编译零错误、零警告；小怪位置 (1070,280,88) 成功投影至导航面 Z=10，至 (1800,900,0) 的路径查询有效且非部分路径。没有启动 PIE 或调用 C++ 构建，实际移动仍待用户重开 PIE 观察。
- 新工具 fix_normal_enemy_patrol.cjs 已执行，navigation 阶段负责测试区导航装配与独立外部包保存。修改前的小怪树与角色资产备份在本轮报告的 patrol-before 目录；巡逻任务图和行为树回读在 patrol-final-graph.json / patrol-final-tree.json。
