# Advanced Combat Boss Demo 历史总路线与任务导航

本计划提出于 2026-08-31；2026-09-17 曾追加迁移审计。现仅保留原 Task 1–10 的目标与导航，不再作为逐项执行清单，也不维护当前完成百分比。

历史动机与取舍见 [GAS 迁移](../../History/project_technical_evolution.md#gas-migration)；源码职责和证据以 [当前战斗入口](../../Architecture/Combat/combat_runtime_overview.md) 为准。
具体执行使用 [原子级开发计划](2026-09-17-advanced-combat-boss-demo-atomic-development-plan.md)，并结合其后续记录；旧清单中的未勾选项不能直接解释为今天尚未实现。

原始目标：把单敌人 Combat MVP 迁移到 GAS，形成包含玩家连招、重击、闪避、弹反、处决、架势、性能对照和可视化工具的求职 Demo。技术背景为 UE 5.7、C++、GAS、Enhanced Input、Behavior Tree、UMG 与 Niagara。
原始职责边界：Character 提供上下文，Ability 执行动作，AttributeSet 保存数值，Effect 修改数值，Tag 表达状态；AI 决策与动作执行分离。此处说明设计意图，具体实现以当前入口为准。

## 2. Task 1：启用 GAS 并建立最小 ASC/AttributeSet

原目标为玩家和基础敌人建立项目 ASC、六项 Health/MaxHealth、Stamina/MaxStamina、Posture/MaxPosture 属性及 ActorInfo 生命周期。对应原子任务 A01–A05、B01–B05；不再保留旧“敌人尚未接入”的快照。

## 3. Task 2：迁移标签和基础 GameplayEffect

原计划提出三类 Instant Effect；后续改用统一 Instant Combat Effect + ExecutionCalculation，并确认保留现有稳定 Tag 命名。数值通过 SetByCaller 传入，属性边界负责 Clamp、变化事件与死亡请求。取舍及来源见历史；执行定位 C01–C03。

## 4. Task 3：建立动画窗口协议

原目标是让动画通知只报告窗口和命中时机，不直接扣血或推进阶段；窗口曾改为用稳定 GameplayTag 表达。动画与检测职责后来继续演变，参见当前入口；资产装配定位 D01–D04，不能照搬旧文件地图重建入口。

## 5. Task 4：迁移玩家基础能力

原范围包括四段轻击、限时 PowerAttackReady、闪避取消与无敌、弹反削架势、处决。段数、资格时点和手感属于历史方案，后续规则以源码与已确认决定为准。执行定位 C04–C10、D01–D04；处决的双方动画、对位、中断和单次伤害仍需独立运行证据。

## 6. Task 5：迁移敌人受击与基础 Boss Ability

原目标为敌人统一 GAS 数值入口，分离受击反馈与 AI 决策，Boss 复用动作并参数化。首版动作范围限近战连击、重击与突进，不扩展远程、召唤、部位破坏或 2～3 类敌人生态。执行定位 B01–B05、E01–E04；旧组件镜像方案是迁移过程，不是当前组件清单。

## 7. Task 6：锁定与战斗相机最小闭环

保留有限锁定、有效活体目标过滤、镜头夹角/距离排序、失效与遮挡解除、目标切换、相对移动和四方向闪避目标。相机参数和屏幕方向规则须依据已确认决定；执行定位 F01–F05，不由旧勾选状态推断完成度。

## 8. Task 7：CombatEncounterDirector 与三阶段流程

总路线为 `Phase1_Waves → Phase2_Boss → Phase3_BossEnraged → Completed`。Boss 生命 <=60% 时只触发一次过渡；过渡保护、行为暂停、阶段参数与 Ability 集合、结束和 Reset 必须能形成闭环。Director/GAS 所有权边界与波次 SpawnInterval 定位 E05–E11；完整三阶段 Demo 尚需独立证据。

## 9. Task 8：BenchmarkMode 与优化对照

保留 Demo/Benchmark 模式、固定地图/出生点/时长/负载、10/30/50/Custom 并发档位及同负载 Baseline/Optimized 对照目标；仅写 Variant 标签不能证明优化。执行定位 G01–G08。
结果需结构化记录时间、引擎版本、平台和配置，并覆盖平均 FPS、1% Low、Game/Render/GPU、AI、Tick、Trace、Niagara、内存和死亡对象等指标。原参考预算为 1080p/60 FPS、总帧 <=16.67ms、Game <=8ms、GPU <=12ms、AI <=3ms；这些是目标，不能写成已测成绩。

## 10. Task 9：战斗与性能可视化调试工具

保留低频采样缓存、只读 Widget、命中/窗口/Ability/阶段事件、世界空间窗口与 Trace 绘制，以及独立调试开关目标；工具不能修改战斗规则。阶段、波次、目标、属性、Tag、冷却、负载与性能应可追踪；执行定位 H01–H06，源码数据层不等于 WBP 和运行验收。

## 11. Task 10：删除重复路径、回归测试与求职展示验收

迁移时保留兼容路径用于对照，清理前应确认唯一数值写入源、旧委托/UI/资产依赖与替代入口。不能据此认定某个旧组件今天仍存在，也不能直接删除旧实现；执行定位 I01–I06。
最终目标仍是三分钟内展示玩家攻防、Boss 阶段变化、真实压力测试对照和调试工具。完整 Demo、性能结论、处决表现分别保留证据，不能由“已有源码”代替。

## 证据边界与后续使用

[2026-09-17 开发日志](../../DevelopmentLogs/2026-09-17.md) 已记录 A03 的 UE 5.7 Development Editor Win64 冷编译复验通过，以及后续部分 Automation 的用户反馈；旧“等待第一次冷编译”不是当前结论。
历史审计中的 `13/82（约16%）` 仅对应当时清单口径，已移交历史，不作为现阶段进度。一次构建或少数契约通过也不能覆盖后续全部源码、资产、PIE 或性能结果。
后续只按具体改动批次记录证据；本轮整理未执行编译、Automation、Editor、PIE 或 Benchmark，也不新增测试要求。UE 编译由用户执行，核心规则、重要状态转换和性能策略仍先由用户确认。
原设计见 [设计稿](../../Designs/Combat/2026-08-31-advanced-combat-boss-demo-design.md)；需要历史验证操作时查 [验证手册](../../Reference/Build/gas_combat_validation_runbook.md)，并以当前会话约束为准，不沿用旧模板的自动提交或强制执行要求。
