# 玩家近战检测生命周期续接记录

本页保留 2026-11-09 至 2026-11-10 的局部修复、引擎依据和当时验证边界，不作为当前整批战斗装配状态表。
当前职责与状态入口见[战斗运行时总览](../Architecture/Combat/combat_runtime_overview.md)；跨系统演变见[项目技术迭代：近战生命周期](../History/project_technical_evolution.md#melee-lifecycle)。

## 问题与引擎原文依据

- 本机 UE 5.7 `Engine/Source/Runtime/Engine/Private/Animation/AnimNotifyState.cpp`：`BranchingPointNotifyBegin/End` 创建空 EventReference，End 仅可能补结束上下文，均未添加 `FAnimNotifyMontageInstanceContext`。项目原先只从该上下文读实例号，导致原生 Branching Point 不启动检测。
- `Engine/Source/Runtime/Engine/Private/Animation/AnimMontage.cpp`：创建 `FBranchingPointNotifyPayload` 时已传入实际 Montage 与 InstanceID，应直接转发，不能靠当前资产名推断旧事件身份。
- GameplayAbilities 的 `AbilityTask_PlayMontageAndWait.cpp::OnDestroy`：仅在 AbilityEnded 且 `bStopWhenAbilityEnds` 时停播；`EndTask()` 不等于 Ability 结束。`TaskOwnerEnded()` 才进入该路径，内部还核对当前动画归本 Ability 所有。
- `GameplayAbility.cpp::EndAbility`：`ScopeLockCount > 0` 时延迟执行；局部防重入标记必须放在该检查之后，避免延迟调用被自身拦截。

## 生命周期修复与身份契约

| 文件／范围 | 当时修改及原因 |
| --- | --- |
| `ANS_MeleeWeaponDetection.h/.cpp` | 显式覆盖 BranchingPoint Begin/End，转发 Payload 的 Mesh、Montage、InstanceID；保留普通通知入口，不调用默认转发造成二次派发。 |
| `EscapeLightComboAbility.h/.cpp`、`EscapePowerAttackAbility.h/.cpp` | Begin 检查活动状态、收尾标记、ASC 动画归属、当前 Montage 和实际实例号；结束先停止检测、解绑，再用 TaskOwnerEnded 停播。 |
| `EscapeGameCharacter.cpp` | 成功装备前和卸下时先调用已有 `EndAllAttacks`，再替换／清空复用武器 Mesh；装备失败保留原武器与检测。 |
| `EscapeMeleeWeaponDetector.cpp` | Sweep 命中回调取消攻击或换装后立即退出采样；Tick 不覆盖停止流程已清空的轨迹历史，保留原采样密度与覆盖策略。 |

防重入字段在每次 ActivateAbility 重置；EndAbility 保留 GAS 延迟结束机制，再执行一次性清理。检测 End 依原 Mesh、动画、实例记录关闭，不能改查“当前播放实例”，因为正常 End 也可能在 Montage 停止时发出。

换装清理落实攻击检测设计第 7 节及执行计划 R04 的“换装／结束时失效检测引用”：`EquippedWeaponMesh` 是复用组件，弱引用不能识别其 StaticMesh 已替换。旧句柄失效后，后续旧窗口不得重启攻击；下一动作段创建新实例。本轮未定义未来魔法投递物的存续规则。

检测器在有效窗口内逐帧采样，窗口 End 停止检测，攻击结束作废句柄；实例内目标集合保留到段结束。轻重击既有锁定、距离、角度、Ready、伤害和去重规则未在本次调整。

## 同起点通知冲突与队列式 Combo

`UANS_CombatWindow` 和检测 ANS 均强制原生 Branching Point；引擎 `AnimMontage.cpp` 警告同一时间 Marker 可能漏触发。用户选择新增普通队列式 `UANS_ComboWindow`，保留原检测起点，不采用延后一帧。

- Combo ANS 从普通 EventReference 读取 `FAnimNotifyMontageInstanceContext`；缺少 Montage 或实例上下文不派发，通知对象不保存角色、Ability 或窗口状态。
- ASC 只转给已登记的 `ActiveLightComboAbility`，不增加全局窗口多播或 Ability 扫描；轻击不再订阅无来源身份的通用窗口事件。
- Begin 核对角色 Mesh、当前 Montage、实例号、活动及收尾状态和 ASC 动画归属；重复 Begin 不重复添加 `Window.Combat.Combo`。
- End 只关闭已登记 Mesh、Montage、实例号完全匹配的窗口；`CloseComboWindow` 先清本地身份，再移除自身持有的一份标签。过期 End 不能关新窗口，收尾后的 Begin 不能重开。
- 换段、取消、结束均成对清窗口；Dodge／Parry 等通用窗口保留原入口。范围为每段一个 Combo 窗口，前三段配置，第 4 段不配置。

2026-11-10 经 Bridge 保存并回读以下资产（目录 `/Game/临时目录/Montage/Light_Attack/`），`MontageTickType=Queued`，无需配置 WindowTag。下表是当时装配帧位；后续用户缩短过窗口，不应据此回退资产。

| Montage | 当时开始秒 | 当时结束秒 |
| --- | ---: | ---: |
| `AS_Combo_Attack_05_01_Seq_Montage` | 0.172406390 | 2.816666587 |
| `AS_Combo_Attack_05_02_Seq_Montage` | 0.083720356 | 2.783333286 |
| `AS_Combo_Attack_05_03_Seq_Montage` | 0.187715426 | 2.400000079 |

三个原检测通知、Sections、Slot 轨道、时长、速率和混合时间逐项不变；其余 51 个 Montage（含第 4 段）哈希与备份一致。保存后 dirty content packages 为空，结构核验不等于运行通过。

## 后续规则变更：窗口自然结束立即接段

用户缩短通知后明确要求在通知结束时接下一段。此前 End 仅关窗口，`HandleMontageCompleted` 才消费缓存，通知长度只影响输入范围。本节取代旧的“整段播完才衔接”规则。

- 前三段窗口自然结束且有缓存输入时，先消费缓存、关窗口，再 `AdvanceComboSegment`；无缓存则当前段自然播完并结束 Ability。Montage 完成回调不再消费缓存。
- `ANS_ComboWindow` 用 `UAnimNotifyLibrary::NotifyStateReachedEnd` 取得自然到尾标记，由 ASC 连同 Mesh、Montage、实例号传递；中断 End 清缓存，不推进。
- 关闭标签的同步回调若已换 Task、换 Montage 或结束 Ability，本次推进作废；ASC 动画归属变化也拒绝推进。自然淡出时 `GetCurrentMontage` 可能为空，不能因此丢弃已配对的自然 End。
- 换段使用已有 `StopCurrentMontageTask`：先清任务指针、解绑四个 Ability 回调，再 `TaskOwnerEnded`；新段前清旧 Montage 身份和攻击，清理回调已取消 Ability 时不再建新任务。每段伤害与目标去重记录独立。
- 当时工作区另有第 4 段立即循环、四段命中位掩码、重击资格的新实现；本次保留，只调整前三段推进入口，没有增加 Tick、计时器、资产字段或架构类。
- 本批仅改 Combo ANS、ASC、轻击 Ability 的 `.h/.cpp`，未保存 `.uasset`；现有队列通知继续使用，其结束位置控制接段，视觉过渡仍受 Montage 混合参数影响。

## Katana 装配证据与保留边界

- 默认武器改为 `/Game/临时目录/Weapons/DA_Weapon_Katana_Yuno`，由旧 Sashimi DA 复制，仅换原版 `Katana_sword` Mesh；伤害 115、物理标签、半径 20、采样间距 12、预算 256 和继承参数回读不变，旧 DA 哈希未变。
- `SK_尤诺` 的 `WeaponSocket` 挂在 `Katana_weapon_01`，位置／旋转 0、缩放 1；剑 Mesh 的 `TraceStart=(1,0,12)`、`TraceEnd=(-3.14,0,105.08)` 来自 LOD0 几何，不按 `_02` 骨骼猜刀尖。未新增剑鞘组件，原剑鞘资产哈希不变。
- 参考 UE4 骨架及 `SK_Mannequin` 的 Socket、Preview AttachedObjects 均为空；虽有 Katana 定位骨骼，其父骨骼局部坐标与尤诺不同。零偏移只是待视觉微调的初值，不能宣称已对齐模板。
- Katana 装配时 54 个临时目录 Montage 哈希全部一致；BattleScene 当时无已加载 BP_Yuno，不能据此排除关卡或运行时覆写。

## 当时验证与报告

2026-11-10 用户冷编译成功（UBT `Log.txt`，68.63 秒，包含 `ANS_ComboWindow.cpp`，链接无后缀 `UnrealEditor-EscapeGame.dll`）；Bridge 确认新类可加载。这仅覆盖当时批次。生成类回读另确认 `MainLocomotion` 为 8 状态、25 转换且包含 Stunned，不能据此认定 PIE 通过。

窗口自然结束接段这批仅完成源码、调用签名、引擎 API 与 `git diff --check` 检查；当时未编译、未写／运行测试、未启动 PIE，先前构建不能覆盖它。本页未将历史待编译提升为今天的构建结论。

当时尚缺运行验收：窗口内缓存提前接段、无输入播完、窗口外输入无效、中断／闪避不接段，以及换段后命中、旧检测和句柄清理；未据此标记完整计划完成。本轮只是文档整理，没有运行构建或 PIE。

以下路径均相对项目根 `Saved/UE_MCP_Bridge/`：

- Katana：`katana-assembly-backup-2026-11-09/`、`katana-assembly-final-readback-2026-11-09.json`、`katana-assembly-preservation-check-2026-11-09.json`。
- 模板查询：`katana-template-preview-UE4_Mannequin_Skeleton-2026-11-09.json`、`katana-template-preview-SK_Mannequin-2026-11-09.json`；只读查询未切换 BattleScene。
- Combo：`combo-assembly-backup-2026-11-10/`、`combo-assembly-readback-2026-11-10.json`；生成类：`stunned-runtime-readback-2026-11-10.json`。

同日弹反引用、闪避取消、药水数据、热重载和处决范围快照已从本页移交[统一技术迭代记录](../History/project_technical_evolution.md#melee-lifecycle)；当前状态查战斗运行时总览。
