# Advanced Combat Boss Demo 总验收清单

本清单是交付记录模板。源码静态检查、冷编译、Automation、PIE 和 Benchmark 分开记录；没有实际日志或截图时保持未勾选。

## G0 工作区与代码静态检查

- [ ] 分支为 `Advanced-Combat-System`，未重置或覆盖用户工作区。
- [ ] C07/C09 源码、测试和文档修改前已保存仓库外备份。
- [ ] 运行 `git diff --no-ext-diff --no-textconv --check -- <本轮源码和文档>` 无格式错误；若全仓命令被 Git LFS 权限阻断，记录原始错误。
- [ ] 核对新增 UHT 类型、头文件路径、模块依赖和中文字段注释。
- [ ] `EscapeGame.GAS.Execution.Contract` 已加入无资产测试清单。

## G1 UE 5.7 冷编译

- [ ] 关闭 Editor、Live Coding 和旧编译进程。
- [ ] 重新生成项目文件。
- [ ] 执行 `Development Editor | Win64` 冷编译。
- [ ] 记录第一个真实错误及前后文；通过后保存完整日志。
- [ ] 不把静态 API 对照或 IDE 无错误当作冷编译通过。

## G2 无资产 Automation

依次运行并记录每项精确名称、通过/失败和断言：

- [ ] `EscapeGame.GAS.AttributeSet.Defaults`
- [ ] `EscapeGame.GAS.CombatEffect.Validation`
- [ ] `EscapeGame.GAS.CombatTags.Contract`
- [ ] `EscapeGame.GAS.Enemy.Contract`
- [ ] `EscapeGame.GAS.Execution.Contract`
- [ ] `EscapeGame.CombatBenchmark.ProfileTiers`
- [ ] `EscapeGame.CombatEncounter.DirectorDefaults`
- [ ] `EscapeGame.CombatEncounter.WaveDefinitionDefaults`

这些测试不能证明 Montage、碰撞、Notify、Behavior Tree 或 Blueprint 装配正确。

## G3 玩家 GAS 与动画 PIE

- [ ] 玩家 ASC/AttributeSet 初始化一次，默认 Health/Stamina/Posture 为 100。
- [ ] Light 1～4 依次播放；Combo Window 和 Trace 时间正确，命中只结算一次。
- [ ] 第四段实际命中后获得 `Combat.PowerAttackReady`；超时清理。
- [ ] 无目标、死目标、超距、超角时 PowerAttack 不消费 Ready。
- [ ] Dodge 耐力不足不播放、不位移、不产生负耐力；DodgeCancel 和 IFrame 只在 Notify 窗口有效。
- [ ] Parry 默认消耗 20；只有 BossAttack 可弹反，成功削减攻击者 40 Posture 并跳过原攻击。
- [ ] Parry 播放失败、扣费失败、中断后 Task、窗口、活动引用和标签均清理。
- [ ] Execution 目标带 Executable 且范围合法时双方对位并播放双 Montage。
- [ ] Execution Notify 前不掉血；Notify 单次结算；普通目标伤害为 10000。
- [ ] Boss 处决伤害为最大生命值 15%；存活目标回满 Posture 并移除 Executable。
- [ ] Execution 期间双方不能移动、输入或激活其他战斗；架势恢复暂停，结束后继续剩余计时。
- [ ] Execution 前中断保留资格且无伤害；结算后中断不回滚已生效伤害。

## G4 Boss 与三阶段 PIE

- [ ] Phase1 波次按定义生成，未生成完不得判定清场。
- [ ] 波次清空后只生成一次 Boss，Boss ASC/AttributeSet/AbilitySet 有效。
- [ ] BossAttack 由 Behavior Tree Task 激活，攻击窗口和 Blackboard 目标有效。
- [ ] Boss Health <= 60% 只触发一次 Phase3；转阶段期间 Brain、无敌和 Ability 状态一致。
- [ ] Execution 期间不会和 Director 同时切换 Phase3。
- [ ] Boss Health 归零或 Actor 销毁后 Encounter 进入 `Completed`。
- [ ] Reset 恢复阶段、Brain、计时器、Ability 和 Tag。

## G5 锁定、Debug 与 Benchmark

- [ ] 锁定目标死亡、超距或遮挡超过宽限后解除；切换方向符合当前规则。
- [ ] Debug 开关能显示目标线、Trace、窗口和命中事件，关闭后不做额外几何查询。
- [ ] Baseline/Optimized 使用相同地图、出生点、数量和时长，只改变已确认策略。
- [ ] 10/30/50 敌人档位分别生成 JSON，包含引擎版本、平台、地图、配置、时长和实际生成数。
- [ ] 记录 FPS、1% Low、Game/Render/GPU/AI/Niagara 分项；JSON 缺失项不自行推断。

## G6 交付记录

- [ ] 资产矩阵逐项填写实际路径、Skeleton、Slot、Notify 时间和截图/日志链接。
- [ ] 冷编译、Automation、PIE、Benchmark 原始记录归档。
- [ ] 未通过项单独创建修复任务，不在验收表中用“源码存在”替代运行证据。
- [ ] 开发日志记录已完成项、未完成项、已知限制和复现步骤。

## 当前代码交付边界

截至 2026-09-18，C07/C09 代码、C10 无资产契约、D01 矩阵和本清单已写入工作区；冷编译、Automation、资产装配、PIE 和 Benchmark 尚未在本轮执行。该状态不能标记 G1～G6 通过。

