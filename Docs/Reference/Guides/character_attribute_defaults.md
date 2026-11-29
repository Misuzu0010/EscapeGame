# 角色战斗属性默认值

生命、耐力、架势、攻击力、防御力、暴击率和暴击伤害统一保存在 `UEscapeAttributeSet`。玩家与敌人各自持有独立的属性集，运行时由 ASC 读写。HUD 只订阅属性集，不再订阅冲刺组件的属性镜像。

## 配置入口

1. 在编辑器关闭后，由开发者编译项目并重新打开编辑器。这次修改删除了原生组件和反射接口，同时增加编辑器详情面板定制，不能用旧模块的运行结果判断是否生效。
2. 打开 `BP_Yuno` 或敌人角色蓝图，选择“类默认值”。
3. 在 `Combat | GAS` 分类展开“战斗属性集”，编辑 `Combat | Attributes` 中的初始属性。
4. 当前生命值与最大生命值分别配置。例如开局满血 200，二者均填写 200；开局残血则单独降低当前生命值。耐力、架势同理，当前值应位于 0 与最大值之间。
5. 数值框自动同时写入该属性的 GAS `BaseValue` 与 `CurrentValue`，支持编辑器撤销。不需要分别修改内部字段。
6. 编译并保存相关蓝图。删除旧原生组件之后，重新保存会清除资产里不再使用的旧序列化记录。

各属性使用 `EditDefaultsOnly`：只开放初始默认值配置，蓝图运行时仍只读；游戏中的扣血、回血和耐力修改继续经过 GAS。

敌人还提供“敌人初始属性”和“敌人攻击配置”两个直接编辑分类，可从敌人类默认值或能力系统组件进入。每次命中削减的目标架势连接到实际攻击能力的 `PostureDamage`，详见 [敌人属性与攻击配置](enemy_attribute_editing.md)。

## 已移除的入口

- 删除 `UAttributeComponent` 类，以及玩家、敌人的 `AttributeComp` 默认子对象。
- 删除敌人出生时从旧组件覆盖 GAS 生命值的逻辑与生命镜像同步。
- 删除 HUD 的旧 `InitializeWidget` 入口，以及从 SprintComponent 读取或订阅耐力的路径。
- 删除 SprintComponent 的 `CurrentStamina`、`MaxStamina` 存储与兼容广播。组件只负责冲刺行为，耐力读取来自属性集，写入经过 ASC。
- 回血、恢复耐力和提升最大耐力道具只使用 GAS，不再回退到旧组件。

冲刺每帧修改耐力沿用 ASC 的即时修改接口，避免每帧创建瞬时 GameplayEffect；耐力范围限制与变化通知由 AttributeSet 的属性回调统一处理。普通伤害现已读取属性集中的攻防与暴击，架势及处决分别结算，详见 [战斗属性与三类结算规则](combat_attribute_damage.md)。

## 2026-11-13 配置迁移

已通过编辑器将旧生命配置一次性写入并保存到蓝图的 AttributeSet：

| 蓝图 | 当前生命值 | 最大生命值 |
| --- | ---: | ---: |
| BP_Yuno | 200 | 200 |
| BOSS_Gate_Keeper | 6000 | 6000 |
| BP_Enemy_Base | 1000 | 1000 |

`BP_Enemy_Katana` 和 `BP_ThirdPersonCharacter` 的属性集原本就是 100/100，保持该配置。

BP_Yuno 旧 SprintComponent 中的最大耐力为 10000，但原运行路径已被 GAS 的 100 覆盖。此次保留原本生效的 GAS 耐力配置 100；需要其他数值时直接修改属性集。

迁移前的配置、资产备份和回读记录位于项目 `Saved/UE_MCP_Bridge` 下的 `attribute-config-before.json`、`health-defaults-migration.json` 与 `health-defaults-backup-1794538308382`。

生命迁移阶段仅进行源码引用核对、差异检查和编辑器资产配置回读，未执行编译、自动化测试或 PIE。后续根据用户更新的项目约定，已完成 `EscapeGameEditor / Win64 / Development` 编译及链接，结果成功（模块后缀 `6317`）；仍未运行自动化测试或 PIE。默认值面板显示仍需加载新模块后确认。

## 只有属性名称，没有数值框

2026-11-13 现场回读确认 BP_Yuno 的生命默认值仍是 200/200。当前进程加载了新的运行时模块，但编辑器模块仍是 11 月 12 日的旧 DLL；11 月 13 日生成的 `EscapeGameEditor-0005.dll` 尚未加载。因此属性名称可见，而负责显示数值框的定制没有生效。

先保存未保存的资产，再关闭并重开编辑器，加载磁盘上的新模块后查看。`UnrealEditor.modules` 指向新 DLL 不代表已经运行的进程也加载了它。完整证据见 [错误复盘第七节](../../DevelopmentLogs/2026-11-13.md)。
