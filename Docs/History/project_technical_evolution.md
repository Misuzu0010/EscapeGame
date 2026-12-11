# EscapeGame 项目技术迭代过程

整理日期：2026-11-13；最近增量更新：2026-12-11。

本篇统一保存旧架构、旧方案与多份计划中反复出现的阶段状态。阅读顺序是“当时遇到了什么问题 → 为什么选择该方案 → 后来如何修正 → 证据支持到哪一步”。当前职责见[架构记忆](../AI_Memory/architecture.md)和[战斗运行时](../Architecture/Combat/combat_runtime_overview.md)，配置操作见对应指南。

下文区分三种材料：**历史设计**只证明当时做过取舍；**历史记录**只支持其所注明的实现、构建或回读范围；**本次源码核对**说明现在文件里有什么。本次没有重新编译、运行测试、连接编辑器或执行 PIE。过去某批构建通过，不能自动覆盖之后的修改。

文档相互矛盾时，按最新文档的明确结论整理；先后依据实际更新日期和追加章节，不只依据文件名。旧结论在下文标明何时被替代；最新记录仍缺验证时保留缺口。不能判定先后的材料保留证据差异，不擅自补齐完成状态。

[返回文档导航](../README.md)

## 时间概览

| 时段 | 技术演进 | 解决的问题 |
| --- | --- | --- |
| 2026年5—6月 | 角色/组件组织战斗，逐步收拢动作状态和输入窗口 | 先得到单敌人最小闭环，减少分散 bool 与 Tag 清理失配 |
| 2026年6—7月 | Dialogue 分层、最小选项执行、条件/效果与任务显示快照 | 将内容配置、当前会话、长期进度和 UI 分开 |
| 2026-07-23—07-26 | 资源导入后端、EUW Builder、目录导入与独立插件 | 让工具可重复构建并可跨项目使用 |
| 2026-07-26 | 属性从 Sprint 分散存储收束到 AttributeComponent 的过渡设计 | 消除两份耐力真值，并以临时适配保护消费者 |
| 2026年7—8月 | Quest Journal 从方案、静态预览、动态容器走向运行时接线 | 区分编辑器装配、UI 本地选择与全局任务追踪 |
| 2026-08-31—09月 | Combat MVP 迁入 GAS，补敌人、动作和遭遇基础 | 分开动作编排、数值权威与 AI 决策 |
| 2026-10-22—11月 | 通知、检测、攻击身份和命中结算解耦 | 解决共享动画对象、旧通知、取消与换装的生命周期问题 |
| 2026-11-09—11-10 | Buff/药水提交事务、Combo 窗口和动画实例配对 | 将效果提交时刻与库存消费、动作结束分别管理 |
| 2026-11-10—11-12 | 闪避接跑、停步、连续起跳、翻滚与跳劈 | 用实际反馈修正过早退出、错误相位与配置继承问题 |
| 2026-11-12 | 普通近战小怪独立装配，补导航和巡逻 | 验证共享战斗设施如何接入独立敌人入口 |
| 2026-11-13 | AttributeSet 成为统一属性源，诊断编辑器模块加载 | 清除旧镜像与配置覆盖，分清磁盘产物和已加载模块 |
| 2026-11-13 | 文档归类、旧内容合并与重复状态集中维护 | 防止历史方案继续充当当前事实或执行清单 |
| 2026-11-27 | 参照法环重构四层状态机、魂系独立输入架势、探索/交战闭环并废弃第一人称 | 收束六层平行状态冲突，落地双窗口预输入、心跳窗口、唯一主态仲裁与脱战收刀免耗耐冲刺 |
| 2026-11-29 | 双 Worktree 两波全域架构重构、PIE 战斗手感调优、5 组攻击蒙太奇校准与基线封版 | 解耦 Runtime/Editor 模块与 UMG Builder，硬化战斗原子过渡、对话任务生命周期、背包预留事务，修复轻重击/滞空跳/Boss BT 告警刷屏 |
| 2026-11-30 | 仓库清理合入 `main`、11 槽装备后端全链路与 Boss 战术大脑/葛孚亚初版闭环 | 打通 10 防具/饰品槽 + 主武器联动、常驻 GAS 7 维属性聚合与满包原位换装；落地数据驱动 Boss 战术大脑与 `c4750` 资产装配 |
| 2026-12-07 | 《星月断章》UI v2 14 份 WBP 全量拼装、防穿墙弹簧臂与 `F6` 实时调优台、敌人 RootMotion 追踪根治 | 确立 2× 超采样 1× 护角 UMG 管线；根治贴身镜头穿墙/近身锁定抖动与法环旋身 RootMotion 倒冲/停步死区 |
| 2026-12-08 | 倒地三段整合蒙太奇、Boss 多部位判定/破势起身恢复/17 招扩充，以及彻底退役 `UStateMachineComponent`/`UEscapeCombatComponent` 迁入 GAS | 消除倒地 `Idle` 尖峰与 0 架势呆坐死锁；物理删除旧状态机与旧战斗组件，将 29 项配置迁入 `DA_Reaction_*` DataAsset 实现被动反应全 GAS 化 |
| 2026-12-10 | 亚坛高原正式关卡 `/Game/Maps/L_AltusPlateau`（生态 PCG 与 VSM/风场闭环）与葛孚亚 53/53 绕序/材质根治 | 拆离零 WPO 静态树材质 + HISM 剔除将主线程耗时由 `256ms` 降至 `13.8ms`，修复草根实例空间风场；根治葛孚亚 100% 翻面绕序与 6 套母材质 |
| 2026-12-11 | 亚坛阶段 B 完整玩法闭环、Boss 倒地 Section 升序/`F` 键独占处决根治与多句对话重构 | 落地安全区/检查点复活/自由刷怪/宝箱掉落/防软锁 Boss 门全链路，修复处决 4 层断链与多句台词排版，达成 `109/109` 自动化与 PIE 单局通关 |

以下按技术主题保留演进链；各章节中的日期仍按发生先后组织。

<a id="combat-input"></a>

## 1. 从组件战斗到输入窗口

2026-05-25 的路线先围绕组件得到最小闭环：轻击、连段、蓄力与重击释放共用动作数据，运行字段收拢到 `FCombatRuntimeState`，动作 Tag 按所有权成对清理，避免用 `ActiveTags.Reset()` 清掉其他系统状态。原清单已勾选统一入口和部分状态同步，但没有附运行证据；输入优先级、DamageContext、命中确认、反馈和敌人闭环仍是当时目标，不能根据后来源码替整张旧清单补勾。

随后一份未注明形成日期的输入重构草案，针对轻击缓存 bool、长按 Timer 与窗口判断彼此耦合的问题，提出 `BufferedInput + ActiveWindows + TryConsumeBufferedInput()`：输入只记录 Light/Heavy 意图，Combo/HeavyCancel 窗口提供时机，组件集中消费。输入发生与窗口 Begin 各尝试一次，从而覆盖先输入、后开窗的顺序；长按阈值触发后松手不能再补一次 Light。它是旧组件的设计，不是今天所有 Ability 的统一行为。

本次源码核对发现，旧 `UEscapeCombatComponent` 中仍有输入枚举、活动窗口、消费和兼容入口，说明方案有落地痕迹，也说明旧组件尚未整体移除。当前 LightCombo 则只缓存窗口内输入，前三段在匹配窗口自然 End 时推进，强制结束只清理；通知还核对 Mesh、Montage 和播放实例。两代实现不能用同一套“开窗立即推进”的文字描述。后续修正见[近战生命周期](#melee-lifecycle)。

来源：[五月战斗路线](../Plans/Combat/combat_system_plan.md)、[旧输入重构入口](../Plans/Combat/combat_input_window_refactor_guide.md)。原草案里的窗口位置和测试条目只是建议，没有资产读数或实测记录；注：文中提及的旧 `UEscapeCombatComponent` 已于 `2026-12-08` 彻底物理删除（见[第 14 节](#elden-ring-fsm-overhaul)与[第 18 节](#retire-statemachine)），当前职责及源码入口见[战斗运行时](../Architecture/Combat/combat_runtime_overview.md)。

<a id="dialogue"></a>

## 2. 对话与任务从骨架到显示快照

2026年6—7月的 Dialogue 原型把内容配置、场景参与者、运行会话、长期进度与存档容器分开。参与者组件提供身份和触发配置，NPC 转发交互，GameInstanceSubsystem 管理会话与任务；稳定 Tag 作为节点、选项、任务和目标的 ID，避免把显示顺序或资产路径当持久化主键。

2026-06-24 的旧快照已从“计划中的类型尚未创建”推进到会话骨架：能开始、查询当前节点/原始选项并结束，选项执行、条件、效果仍是占位。下一切片才补 LastSelectedOptionID、VisitedOptionIDs 与选项跳转。该快照本身已经纠正更早计划的类型缺失说法，而它自己的占位描述又被七月及后续记录替代，不能跨阶段照搬。

2026-07-01 的架构记录已经能开始/结束会话、查询节点和可用选项并跳转，但条件只记载 GlobalFlagIs、DialogueNodeSeen，`ApplyEffect` 仍被描述为日志占位，UI 接线和 StartQuest 留给后续切片。主体与结尾的“下一步”已有不同版本；本轮将这些学习步骤移入历史，当前架构改为按实际接口说明职责。

旧架构记忆的 2026-07-14 增量已记录 StartQuest、目标进度与显示快照：先核对定义，再创建目标状态；事件携带稳定 QuestID，UI 重新查询。该增量注明只做静态核对，因此它能纠正后文的“仍是占位”，不能证明当时运行闭环已经通过。

本次核对源码，条件已有 GlobalFlagIs、DialogueNodeSeen、QuestStateIs 三类，效果已有 SetGlobalFlag、CloseDialogue、StartQuest、AddObjectiveProgress 四类。目标进度可让 Active 任务进入 ReadyToTurnIn；任务显示快照合成定义与进度，Journal 已调用 SetTrackedQuest。UI 本地选择和全局追踪分离，预览详情不自动改追踪。

仍需保留边界：StartQuest 直接设置追踪且只广播 RuntimeChanged，尚未复用 SetTrackedQuest 的校验和追踪事件路径；SelectOption 不二次验证条件；不支持条件先得到 false，最后仍应用 bInvert。SaveGame 和 SaveRecord 的存在只证明容器建模，不证明写盘、读取恢复或运行时映射完成。奖励、交付与 Encounter 等预留领域也不能视为已实现。

来源：[六月历史入口](../Archive/Architecture/Dialogue/2026-06-24-dialogue-folder-architecture-overview.md)、[当前 Dialogue 架构](../Architecture/Dialogue/dialogue_system_overview.md)、[早期路线](../Archive/Plans/Dialogue/mission_and_dialogue.md)。注：上述 2026-11-13 核对时的“条件/效果/存档尚待实现”已在 2026-11-29 Wave 2 与 2026-12-11 阶段 B 中补齐（6/7 条件、11/11 效果、纯 Branch 链、节点内多句线性播放、倒序回溯、事务发奖与 SaveGame API，见[第 19 节](#altus-plateau-loop)及现行[Dialogue 架构](../Architecture/Dialogue/dialogue_system_overview.md)）；界面演进见[任务界面](#quest-journal)。

<a id="resource-importer"></a>

## 3. 资源导入工具从项目内实现到插件

2026-07-23—07-26，导入工具从项目内 C++ 后端和 EUW Builder，扩展到递归文件夹导入、相对路径映射和每类型目标路径记忆。后端负责导入、命名和结果，原生 EUW 管来源选择与配置，Builder 构造 WidgetTree，Python 只提供编辑器调用入口，避免只有界面没有真实导入链。

递归模式新增的关键区别是：手动多选直接进入目标根目录，文件夹模式才保留来源根以下的相对层级；路径规范化后拒绝越出源根，每个目录段按 UE 规则清洗。来源目录仅留当前会话，UI PNG/道具 FBX 分别记忆合法 `/Game/...` 目标，非法值不覆盖旧值。文件清单与结果各显示前 200 项只是显示限制，不能截断实际导入数组。

后续插件化使源码迁到 `Plugins/ResourceImporter/Source/ResourceImporterEditor`，首次创建/重建脚本和工具资产也改用插件入口。现行指南明确：日常使用已有 EUW 不需 Python；重建会替换 Designer WidgetTree，且脚本不自动备份。同名通过唯一命名保留原资产，逐文件失败允许同批其他文件继续；不能把旧计划中的“同名处理”误写成覆盖或必然失败。

本轮按最新指南修正旧项目 Editor 路径、脚本与资产入口、滚动布局和测试命名。旧迁移步骤里关于删除整个 EscapeGameEditor 模块的设想不能继续执行：当前该模块仍有任务/背包 Builder 和属性面板。原计划没有实际导入、构建或运行通过报告，不从空框推断当前待办，也不补造成功结论。

来源：[递归导入旧计划与契约入口](../Plans/Tools/2026-07-26-resource-importer-recursive-folder-import.md)、[插件迁移方案](../Plans/Tools/2026-07-26-resource-importer-plugin-migration.md)。实际操作统一以[现行 EUW 指南](../Reference/Guides/resource_importer_euw_setup.md)为准。

<a id="attributes"></a>

## 4. 属性单一数据源的两次收束

2026-07-26 的问题是：生命保存在 `UAttributeComponent`，耐力却由 `USprintComponent` 保存和广播；冲刺、HUD、道具与战斗门槛依赖不同入口。只复制同名字段会制造两份可变状态。因此旧设计先把生命、耐力及基础战斗属性收束到 `UAttributeComponent`，Sprint 只保留冲刺请求、速度和消耗/恢复时机。

当时采用临时适配层降低迁移范围：`Sprint → AttributeComponent` 修改耐力，属性组件广播后再由 Sprint 转播给旧 HUD。Combat、道具和 HUD 可以分阶段更换调用点，但 Sprint 不再保存第二份当前/最大耐力。设计要求变化后才广播、销毁时解绑；提升最大值不自动补满当前值。攻击、暴击、防御和减伤先作数据建模，最终伤害公式明确留在其他切片。

旧计划拆为六步：补属性源 → 转接 Sprint → 兼容现有消费者 → 改公开最大值读取 → 迁移蓝图配置 → 由开发者验证。原设计头部的“尚未实现”和计划中的待办属于当时预期，不证明这六步当时全部完成。

2026-11-13，GAS 已成为战斗数值路径后，继续维护旧组件又形成第二数据源。此次迁移清理 `AttributeComponent`、Sprint 的耐力镜像与兼容广播，HUD 直接订阅 AttributeSet，生命/耐力道具统一经 GAS；Sprint 每帧耐力修改沿用 ASC 的即时接口，避免为每次变化创建瞬时 GameplayEffect。

旧字段 `CritChance`、`CritDamage`、`DamageReductionRate` 属于七月方案。当前属性集使用 `CriticalChance`、`CriticalDamage` 等名称，本次所读属性集没有旧 `DamageReductionRate`；不能把旧字段、范围或公式直接当成今天的接口契约。

十一月的配置迁移记录为：BP_Yuno 生命 200/200、BOSS_Gate_Keeper 6000/6000、BP_Enemy_Base 1000/1000；另两份角色蓝图原为 100/100。BP_Yuno 旧 Sprint 的 10000 最大耐力实际已被 GAS 的 100 覆盖，所以迁移保留生效值 100。这些数值属于当次保存/回读，不是所有实例的永久配置。

同日出现的“只有属性名、没有数值框”经日志记录为模块不同步：进程已加载新运行时模块，却仍使用旧编辑器模块。磁盘上已有 `EscapeGameEditor-0005.dll`、模块清单也指向它，并不证明运行进程已加载它。期间还修复了旧 `HitAttribute` 标识残留和编辑器 `InputCore` 依赖遗漏。面板定制、模块加载和 PIE 各需独立证据，不能从默认值已回读推断全部通过。

来源：[七月属性设计](../Designs/Character/2026-07-26-unified-character-attributes-design.md)、[七月计划](../Plans/Character/2026-07-26-unified-character-attributes.md)、[十一月迁移复盘](../DevelopmentLogs/2026-11-13.md)。现行配置及回读报告路径统一见[角色属性默认值指南](../Reference/Guides/character_attribute_defaults.md)。

<a id="quest-journal"></a>

## 5. 任务界面从静态装配到运行时协作

2026-07-26，Journal 初版希望用 J 键打开任务列表、预览详情并显式切换 HUD 追踪。Subsystem 拥有任务与全局追踪，Journal 只保存 SelectedQuestID；点击列表行只是预览，追踪按钮才提交请求。拟议查询由核心层筛选 Active/ReadyToTurnIn，并按追踪优先、接取时间、QuestID 稳定排序，首次接取时间与独立追踪事件一起设计。

这些是初版取舍，不全是现行接口。旧设计还要求 StartQuest 复用 SetTrackedQuest；当前架构记录它实际仍直接写追踪。因此旧“应当如此”不能改写为现在“已经如此”。七月原文只有计划和验收目标，同日日志的资源导入器构建结果也不能借来证明 Journal 已运行。

7 月 30 日的架构增量已有目标行、Tracker、HUD 与编辑器 Builder 接入记录，但没有视觉/PIE 通过证据。8 月 2 日转向先确认素材和静态分区：1920×1080、六条固定示例行、右栏只嵌入未初始化 Tracker。Python 反射调用 C++ Builder，只重建 Journal，不承担任务查询和运行规则；计划部分勾选没有附输出，不能视为 UE 装配验收。

8 月 3 日后继设计明确替代上述静态方案：母版 2048×1152，列表初始为空，由独立任务行模板供后续动态创建；T_Panel 为左栏，T_SideBar 为滚动轨道，T_SideBarSub 为 Thumb，T_Title 弃用。六行预览和旧素材职责不再是当前装配步骤。这是方案更正，不证明当时资产全部完成。

8 月 29 日运行时方案把缓存、Dirty、筛选排序和动态列表交给 Journal，右栏复用 Tracker 手动预览模式，HUD 则自动显示全局追踪。当前架构与源码核对记载：Journal 自行筛选并按可交付优先、标题、QuestID 排序，关闭用 Collapsed 保留实例；SetTrackedQuest 已实现并有调用。七月的 FQuestListQuery、多种时间排序和后继计划中的“追踪尚待实现”不能再恢复为当前待办。

11 月 12 日最新 UI 重装记录再次替代旧尺寸和路径快照：Journal 使用 1600×900 缩放母版，Tracker 使用 496×840，任务行资产为 WBP_QuestRow，Tracker 路径位于 QuestTrack 子目录。Builder 中仍有旧模板常量不意味着应该把最新资产回退。该次素材、布局、绑定与透明度修正属于资产装配，任务规则没有随之改变。

同一最新日志明确四个任务 Widget 蓝图诊断通过，但当时会话的 WBP_HUD 仍有六个 HOTRELOAD 类型错误；隔离 ColdWorkspace 冷加载退出码 0，也不等于原工程 HUD 编译或游戏运行通过。模块混装诊断、截图和工具节点记录保留在原日志，不能只摘取“零错误”覆盖另一个范围的失败。

来源：[七月设计](../Designs/Dialogue/2026-07-26-quest-journal-design.md)、[初版计划](../Plans/Dialogue/2026-07-26-quest-journal.md)、[八月静态设计](../Designs/Dialogue/2026-08-02-quest-journal-static-assembly-design.md)与[静态计划](../Plans/Dialogue/2026-08-02-quest-journal-python-assembly.md)、[动态容器设计](../Designs/Dialogue/2026-08-03-quest-journal-dynamic-ready-assembly-design.md)、[运行时设计](../Designs/Dialogue/2026-08-29-quest-journal-runtime-design.md)。最新装配与证据统一以[11 月 12 日重装日志](../DevelopmentLogs/2026-11-12-quest-ui-reassembly.md)为准；当前职责见[Dialogue 架构](../Architecture/Dialogue/dialogue_system_overview.md)。

<a id="gas-migration"></a>

## 6. GAS 与战斗 Demo 的阶段推进

2026-08-31，总路线希望把单敌人 Combat MVP 变成可重复展示的三阶段 Boss Demo，并附性能对照与 Debug。职责开始转为 Character 提供上下文、Ability 编排动作、AttributeSet 保存属性、Effect 修改数值、Tag 表达状态；Controller/BT 选择动作，Director 管遭遇流程。它是目标架构，不能单凭文件地图认定所有功能已完成。

9 月原子计划进一步拆为 A 编译基线、B 玩家/敌人接入、C 能力规则、D 资产装配、E Boss/Director、F 锁定相机、G Benchmark、H Debug、I 清理展示。原有 A01–I06 共 60 个任务 ID、依赖和独特契约保留在[原子任务导航](../Plans/Combat/2026-09-17-advanced-combat-boss-demo-atomic-development-plan.md)，不复制多份执行清单。

迁移中的两项实际取舍取代早期草案：C01 保留现有稳定 Tag 命名；C02 使用统一 Instant Combat Effect + ExecutionCalculation，正向架势恢复另设 Effect，而不是照搬三类数值 Effect。B03 确认 GAS 为权威、旧组件单向镜像只是兼容期；到十一月属性再次统一后，旧 AttributeComponent 路径已移除。通知与近战检测后来也继续解耦，旧 Ability 直接 Trace 的地图不能覆盖当前运行链。

编译与功能推进并不同步。9 月 17 日开头曾记“等待第一次冷编译”，A02 随后得到头文件缺失 C1083，A03 已记录用户 Development Editor Win64 冷编译通过；A04/A05、B05 和 C04 修正也有各自的构建或契约反馈。因此旧 `13/82（约16%）` 只属于当时的混合验收口径，不能作为今天的进度，更不能代表源码覆盖率。

9 月 18 日 C07/C08/C09 内容实际追加在[9 月 17 日日志](../DevelopmentLogs/2026-09-17.md)，没有独立的 9 月 18 日日志。C07、C09 有实现和静态复核记录，原子表空框并不证明未实现；C08 则是规则确认，三者不能混成同一种完成状态。处决记录涉及双方 Montage、前方对位、Notify 单次提交及失败清理；参数与两份仓库外备份路径保留在任务导航和原日志，十一月的骨架配对问题仍需独立证据。

9 月 20—21 日继续推进 Boss 决策、BT 桥接和波次。Service 维护目标/距离，Task 请求 Ability；SpawnInterval 的正值定时生成必须在 Reset、EndPlay、切阶段时清理，未生成完不能提前清场。Director 直接管理 Tag/能力还是转发给阶段接收者，属于当时留下的所有权取舍，文档整理不替用户做重构决定。

性能部分始终需要区分“框架存在”和“实测结论”：10/30/50/Custom 档位、同负载 Baseline/Optimized、结构化结果和真实策略切换是目标；1080p/60 FPS、总帧 16.67ms 等只是预算。Variant 标签和基础帧率采样不证明优化生效。Debug 也应依赖显式事件与缓存，不能为观察逐帧扫描全世界。

完整三阶段流程、双人处决、实际优化对照和展示没有因为零散构建记录而整体验收。原目标、参数和证据缺口见[历史总路线](../Plans/Combat/2026-08-31-advanced-combat-boss-demo-plan.md)与原子导航；当前源码职责集中在[战斗运行时](../Architecture/Combat/combat_runtime_overview.md)。旧模板的自动提交、强制测试或固定代理流程不继承为本轮指令。

<a id="animation-notify"></a>

## 7. 动画时序、攻击检测与受击状态

2026-10-22 的计划把工作拆为 A01 动画清册、A02 战斗窗口、B01—B04 受击结果与状态、C01/C02 道具、A03 道具通知、A04 配置和 D01 证据。目标是让动画只报告时间点，由明确的接收者处理效果与生命周期；这些任务 ID 和独特契约现保留在[任务导航](../Plans/Combat/2026-10-22-animation-notify-and-reaction-state-atomic-plan.md)，不在多处复制进度快照。

早期近战仍采用角色前向 Sweep 或单次 Trace，无法表达完整武器挥动；旧组件和 GAS 又各自维护去重与结算。2026-10-23 的修正因此分开 Ability 编排、攻击身份、Detector 几何、候选准入与 HitResolver 结算。十一月阶段旧 `CombatComponent` 兼容代码曾暂时保留，现已于 `2026-12-08` 随旧状态机一并物理删除（见[第 18 节](#retire-statemachine)）。

受击方案同时解决“命中一次却重复反应”和“持续低架势反复破势”：完整数值结算后只提交一次反应请求，优先级为 Death → 实际正架势归零的 Knock Down → 有效 Stun → 首次严格跨阈值 Hit Break → 普通方向 Hit。破势资格只在架势实际恢复到严格高于阈值时重获；已经为零的后续生命伤害不重新启动倒地。阈值 30 的历史边界是 `50→20` 破势、`20→10` 不重复、`10→0` 倒地，恢复到 30 不重置，恢复至 40 后 `40→20` 可再次破势。

硬直和倒地从“播放一个动画”推进为有明确所有者的生命周期：重复同类命中继续结算伤害但不刷新原时钟；输入计数锁只归还本流程持有的一份；倒地 Start→Loop 至少两秒且确认着地→End，死亡可抢占任何阶段。Hit 默认 0.2 秒、Hit Break 0.5 秒、倒地 Loop 两秒属于当时可覆盖配置，不应成为所有角色的新常量。Stunned 动画状态可用也不证明普通攻击已有 Stun 施加点。

2026-11-09—11-10，玩家受击/倒地、死亡和喝药共 22 项动画引用逐批接入；Stunned 从编辑图写入推进到生成类回读为 8 状态、25 转换。通知装配保留用户帧位：普通 Dodge 和 Dodge_To_Run 当批为第 18—34 帧无敌，Parry_R 第 8—20 帧，Parry_L 第 0—6 帧。弹反尝试动作最终固定为可配置的 Parry_R，取代“在尚未命中时按实际命中来源选左右”的不可落实步骤。Buff 旧地面 24/空中 25 帧约定被用户现有通知取代。

双人处决没有因为存在同名片段就强行配对：11 月 10 日记录中的普通敌人、尤诺和原版 Katana 目标片段使用不同 Skeleton，兼容列表为空，Boss 的 AnimClass 也有缺项。用户将配对留到后续 AI 动画任务，因此这一阶段不记作双人演出完成。此后普通敌人资产又继续演进，不能把那日骨架快照当作永久现状。

历史运行日志还纠正了“完全没有运行记录”的旧说法：五次窗口总查询为 615、825、615、855、885，单帧峰值为 165、330、165、345、435。它说明检测曾启动并清理；日志没有完整攻击身份、每目标次数和生命前后值，不能证明每段连击、伤害或去重正确。软预算 256 当时只告警，不截断剩余采样；超限应成为后续测量依据。

完整问题与报告索引保留于[Montage 审计](../DevelopmentLogs/2026-10-23-animation-notify-montage-editor-audit.md)。关键来源包括 `Saved/UE_MCP_Bridge/` 下的 `yuno-stunned-final-graph-2026-11-09.json`、`stunned-runtime-readback-2026-11-10.json`、`completion-character-config-audit-2026-11-10.json`、`melee-existing-runtime-log-2026-11-10.json` 和两份 `execution-*-2026-11-10.json` 配对报告；本次未重新读取或执行这些现场报告。

<a id="melee-lifecycle"></a>

## 8. 近战生命周期与 Combo 衔接修正

2026-11-09 的检测失效并非单纯“通知没有配”：原代码只从 EventReference 中的 `FAnimNotifyMontageInstanceContext` 读播放实例，而 UE 5.7 原生 Branching Point 默认转发使用空上下文。修复改为直接转发 Payload 中的 Montage 与实例号，再由 Ability 核对 Mesh、动画、活动实例及 ASC 归属，避免旧 Begin 重开检测或旧 End 关闭新攻击。

动作结束也存在不同层次：`EndTask()` 不等于 Ability 结束，Montage Task 不一定因此停播；改用 `TaskOwnerEnded()` 时仍需引擎的动画所有权校验。GAS 在 ScopeLock 中会延迟 `EndAbility`，因此防重入标记必须在保留延迟机制之后设置。结束流程先解绑回调、作废攻击，再停止任务，避免旧回调改变新段。

换装复用同一个 Mesh 时，弱引用仍有效却已指向新 StaticMesh，不能表示“仍是原武器”。成功装备或卸下前先作废旧攻击；失败装备保留旧状态。检测器在命中回调取消/换装后立即退出采样，不能再写回停止流程已经清空的轨迹。

随后发现同起点 Branching Point 的检测和 Combo 通知存在冲突。用户选择新增专用 **Queued `ANS_ComboWindow`**，而不是推迟原检测帧；ASC 只转给登记的活动轻击 Ability，不扫描全部能力或新增通用广播。连段输入窗口与武器检测窗口自此分工明确。

11 月 10 日首次只为前三段增加 Combo。该批历史起止秒约为 `0.172406390–2.8166666`、`0.083720356–2.7833333`、`0.187715426–2.4000001`，保留原检测、Sections、Slot、时长和速率；这些是装配快照，后续用户缩短窗口时不能按旧表回退。另 51 个 Montage 的保护哈希仅支持当批操作范围。

连段起初“缓存一次输入后等整段播完”，之后用户明确要求**自然 Combo 窗口结束且有缓存时立即接下一段**。强制结束只清缓存；关闭标签的同步回调若已经换段、取消或变更归属，不得继续推进。`MontageCompleted` 不再重复消费输入。第四段循环、四段命中位掩码和重击资格是当时工作树已有修改，本次历史修复只改变前三段推进入口。

Katana 初装也保留了一个重要经验：从旧 DA 复制只换 Mesh，不按模板名称猜测 Socket；WeaponSocket 挂 Katana_weapon_01，TraceStart/End 来自网格采样，模板零偏移只是初值。剑、剑鞘的重定向和视觉修复另见[崩溃恢复记录](../DevelopmentLogs/2026-11-10-katana-retarget-recovery.md)，不混同“通知已装配”和“握持已经对齐”。

当日存在包含 `ANS_ComboWindow.cpp` 的 68.63 秒冷编译记录，以及后续 EscapeGame-2628、123.36 秒的热重载记录；它们不覆盖再后来的自然窗口结束推进改动。对应日志只证明各批次构建及结构回读，不能外推为取消、命中和视觉验收通过。

引擎原文依据、独特装配和报告目录保留在[近战生命周期日志](../DevelopmentLogs/2026-11-09-player-melee-lifecycle-followup.md)，包含 `AnimNotifyState.cpp`、`AnimMontage.cpp`、`AbilityTask_PlayMontageAndWait.cpp` 与 `GameplayAbility.cpp` 的定位依据，以及 `katana-assembly-*`、`combo-assembly-*`、`dodge-cancel-*` 报告索引。

<a id="item-animation"></a>

## 9. Buff 与喝药从调用入口到动画事务

早期工作先确认动画“有没有正确通知”：静止喝药原片约 64 帧，用户指定第 31 帧；Editor 曾无法加载 `AN_UsePotion`，只能记录帧位。后续用户编译后才完成通知装配。静止、Walk、Run 各有通知只证明动画时点存在，当时尚未写入 C02 事务，不能反推库存已经安全扣除。

2026-11-09，C02 用稳定 `FGuid + ItemID` 保存物品快照和预留数量，不再依赖会交换的 SlotIndex。启动前判断 `CanUse`，Notify 校验活动动作、Mesh、Montage、实例号和预留身份后提交一次；帧前取消释放，帧后不回滚。播放失败、移动分类变化、重复通知和回调重入都要进入对称清理。新增反射字段曾返回 `property not found`，用户冷编译并重开后字段可读；旧加载失败没有继续作为当前阻塞保留。

同日将 Boost 从 `Consumable` 改为 `BuffItem`，是为了明确两种时序：**Buff 成功启动动画时消费，Notify 才应用效果；药水在 Notify 提交效果与数量**。Buff 中断不退款，不能把药水的帧前释放规则套给 Buff。历史 Boost 配置为倍率 1.5、15 秒和 `bConsumeOnUse=true`；它们是当批数据，不是本次新设定。

11 月 10 日才补齐实际治疗物品数据：新建 `DA_Logic_HealingPotion`，`HealAmount=25`，表增加 HealingPotion 第四行，原 Boost、key-01、石板_1 保留；新增 `BP_HealingPotion` 继承 PickupData，以 Sphere 作占位网格。治疗量由 ItemAction 的 DA 驱动，旧表 `RestoreHealthAmount` 不参与这条使用流程。创建数据没有把药水加入背包、放进地图或实际触发恢复/扣数。

治疗最初还存在 GAS 与旧组件镜像的过渡同步和无 ASC 回退。11 月 13 日属性统一后，这些兼容步骤已移除，当前治疗只经 GAS。此次复核也从清单中删除了继续验收旧镜像的要求，避免历史策略残留为当前接口。

通知秒数、原生 Branching Point 标志与 Queued 显示的区别，以及 TaskOwnerEnded 收尾的引擎依据，分别保留在[Montage 审计](../DevelopmentLogs/2026-10-23-animation-notify-montage-editor-audit.md)和[近战日志](../DevelopmentLogs/2026-11-09-player-melee-lifecycle-followup.md)。现行配置入口、分类、消费时序及证据缺口集中于[道具桥接清单](../Plans/Combat/2026-10-23-item-animation-bridge-checklist.md)。

独特证据在 `Saved/UE_MCP_Bridge/`：`potion-notify-preflight.json`、`potion-standing-notify-report.json`、`potion-user-notify-audit.json`、`boost-item-type-correction-2026-11-09.json`、`item-logic-availability-audit-2026-11-09.json`、`healing-item-created-2026-11-10.json`、`healing-item-readback-2026-11-10.json` 及 `healing-item-backup-2026-11-10/`。这些分别支持通知、分类或数据保存，未提供 Buff/药水全过程运行通过结论。

<a id="movement"></a>

## 10. 移动与动作衔接的反馈迭代

2026-11-10，跳跃取消复用每个攻击 Montage 自身的 DodgeCancel 窗口，先确认可跳，再经过原 Ability 清理。闪避接跑则否决了“先 Dodge、再播 ToRun”的串行方案：无方向普通 Dodge，有方向直接选八向 ToRun；松方向锁存作废本次接跑，重新按下也不恢复，取消和受击同样不能接跑。

配置回读暴露了两次同类问题：CDO 引用/8×8 相位非空，新建 Ability 和 PIE 对象却为空。原因指向蓝图默认属性复制缓存没有刷新；只保存 CDO 不等于新对象继承配置。工具后来补上新对象与 CDO 的逐项核对，失败不再报告装配完成。报告与引擎接口依据留在[11 月 10 日日志](../DevelopmentLogs/2026-11-10-jump-cancel-and-dodge-run.md)。

用户当日确认最早在无敌结束的第 34 帧后交接，取代等待完整 Montage 再等 Sprint Tick。Ability 核对实际实例和窗口，清理闪避后同帧请求 Sprint；动画接一次相位请求直入 Run_Loop。八方向各八个相位由离线足部位置/速度拟合，运行查表；仍有约 17–29 cm 误差，不等于 IK 或视觉通过。34/60 秒和 0.08 秒只是该次配置，不覆盖后续资产。

停步排查又分开了物理速度与动画姿势：速度已归零，实时速度却还在改变停步 BlendSpace 权重，于是锁存上一有效地面速度和方向。随后撤回了“2.47 米位移回拉”的错误推测——原采样使用不存在的 root，改用真实根骨骼并提取根运动后不能支持该结论。一次硬编码状态机索引的查询还触发 Editor 崩溃；原日志保留最后请求、调用栈和崩溃目录，不把查询事故归成资产损坏。

重启后采样显示急刹动画本身仍有明显蹲身，11 月 10 日因此试过高速 Run_Loop 直接回 Idle。**11 月 11 日最新停步 IK 记录已删除这条转换**，高低速统一回 Run_End，改入口相位和 Foot Placement/Leg IK。旧“不经 End”只作为中间实验保留，不能继续指导当前装配；后继也没有宣称运行验收通过。

起跳同样经过多次修正：11 月 10 日为立即离地尝试从 11/60 秒跳过起跳下蹲，并补 Jump_End 直接重入 Jump_Start，解决物理能再跳而动画仍在落地的问题。11 月 12 日恢复原始序列的记录已将 Jump_Start 改回 0 秒起播；随后动作日志的追加内容又将 Jump_End 接回方向 BlendSpace，增加播放器长度 >0 初始化门禁、互斥出口和接走/接跑映射，Run_Loop 出口窗口从 0.24 调为 0.16 秒。不能只按同日文件名认定“恢复序列”是最后结论。

后继还补翻滚/跳跃互斥和空中 Alt 门禁，连续起跳路径保留。当前取舍按[11 月 11 日停步 IK](../DevelopmentLogs/2026-11-11-yuno-stop-foot-ik.md)、[11 月 12 日三段衔接](../DevelopmentLogs/2026-11-12-yuno-jump-smoothing.md)、[恢复原始序列](../DevelopmentLogs/2026-11-12-yuno-jump-sequences-reconnect.md)及[动作日志的后续追加](../DevelopmentLogs/2026-11-12-player-air-roll-jump.md)阅读。历史构建、回读、哈希和离线采样只覆盖当批，不能替代后续修改的运行证据。

<a id="normal-enemy"></a>

## 11. 普通近战小怪与独立装配

2026-11-12，用户选择先完成普通小怪，Boss 留后。新增普通持械敌人子类、单斩 Ability 与等待能力结束的 BTTask，复用现有攻击运行时、武器轨迹检测和结算。第一版使用 UE4 白模与 Katana 动作，完整前后摇且受击可打断。

独立资产入口为 `/Game/AI/Normal/Katana/BP_Enemy_Katana`，配套 Controller、BB/BT、受控门禁、武器、剑鞘、AnimBP 和动作。恢复旧动画备份时曾因原骨架路径缺失导致编辑器断言；后续先补临时依赖，再复制并重接独立骨架。采样和引用匹配只支持结构/姿态保留，不证明实际战斗通过。

当用户反馈敌人不移动时，回读发现 BattleScene 没有导航数据；未开始 PIE 的 Pawn 没有 Controller 不能直接判为控制器故障。随后增加测试区导航，并将随机巡逻任务改为一次显式查询，成功写 PatrolLocation，失败明确结束。导航投影和路径查询有回读，实际移动仍待运行观察。

日志记载当批用户报告 C++ 编译成功、相关蓝图/AnimBP 零错误零警告、已有资产保护哈希不变；没有完整 PIE 通过记录。这一阶段说明“能力接口可复用”和“敌人真正可运行”需要分别取证。

来源及独特报告位置：[普通近战敌人日志](../DevelopmentLogs/2026-11-12-normal-enemy-melee.md)、[续接计划](../Plans/Combat/2026-11-12-normal-enemy-melee-continuation.md)。

<a id="collaboration"></a>

## 12. 协作方式的收敛

旧协作文档的出发点是保护学习过程：让用户练习拆对象、职责、状态和事件流，避免直接依赖整套实现。它把确认目标、解释学习重点、先写设计、Review、每点给两三种方案、自己尝试、纠错和复盘扩展成固定长流程，还包含架构记忆十节模板、固定加载回复、审查范围确认和 TA 限制。旧文档没有完整创建/修改时间，本篇不补造这些规则的出现日期。

这种流程对核心业务设计有帮助，但套到文档维护、映射、接口连接和工具装配时，会反复等待同一种确认；旧模板中的默认新增单元测试和主动最小编译也与当前约定不一致。

在本轮开始时，约定按内容划边界：普通文档和明确可回滚的本地工作直接推进；序列化、UI 装配、数据结构、映射、Debug UI、编辑器工具和模式基础设施可直接实现。核心业务、复杂算法、重要状态转换、系统决策和性能关键逻辑先指出非胶水部分，默认只做连接和辅助设施，用户明确要求后才接管。UE 编译由用户运行，代码验证只检查编译；先读直接相关文件、采用最小局部修改并保留已有工作。

学习目的没有消失，只是不再把固定模板设为每个任务的前置门槛。当前用户为大二，解释可以建立在其已有 C++、算法和组件化基础上；设计模式、性能与中文字段注释仍按当前要求执行。本轮多代理属于用户对这次文档整理的明确授权，不扩展为后续任务必须派团队。

2026-11-13，用户进一步明确学习方针：通过 AI 让想法迅速落地，再从实现、反馈与迭代中学习、思考和汲取经验。因此，明确的实现请求也授权完成必要的核心逻辑，不再因“非胶水代码”而默认停下；用户保留玩法目标与关键取舍的决定权。前述“核心逻辑默认只做辅助设施”属于此前阶段的约定，不作为当前默认边界。

当前约定统一见[协作规则](../AI_Memory/collaboration_rules.md)，实际优先级仍由当前会话和适用的 `AGENTS.md` 决定，不从历史模板恢复旧审批步骤。

<a id="documentation"></a>

## 13. 文档维护方式的调整

2026-11-13 首轮整理将项目根和源码目录中的 124 份文档统一到根目录 `Docs/`，区分架构、设计、计划、参考资料、日志、笔记和归档，保留旧路径入口并修复链接。

后续正文审查发现，混乱不仅来自位置：1722 行架构记忆保留多个不一致快照；旧属性计划继续描述已移除组件；动画通知计划、Montage 审计、近战日志和道具清单重复维护相同构建与装配状态。用户据此要求子代理每份文档单独处理，再由主代理汇入本篇。

本轮采用三种处理：旧方案保留简短历史入口；含有效契约和待办的计划保留任务结构；日志保留独特问题、根因、证据及验证范围。历史演变集中在本篇，当前源码职责集中在架构入口，单次修复证据留在原日志，避免同一“最新状态”反复复制。

修改前原文备份保存在本机 `D:/vcpkg_temp/Temp/escape_docs_team_originals_20261113_5ehhnth5/Docs/`。备份用于本次追溯，不作为项目内第二套当前文档；旧文件路径继续可用。[目录迁移记录](../MIGRATION.md)记录第一轮位置变化，本篇记录第二轮内容演进整理。

文档精简不会替代实现、编译或运行验证。新增进展先判断它是当前事实、实施步骤还是历史证据，再维护对应位置并引用，避免继续向每份计划的开头追加互相覆盖的状态段。

<a id="elden-ring-fsm-overhaul"></a>

## 14. 四层动作状态机重构、魂系输入与非战斗闭环

2026-11-27，针对前期组件、GAS 与动画通知混合演进后暴露出的“六层平行状态冲突”（GA 未回写 `ECharacterState::Attacking`、冲刺组件越权改态、硬控不取消活动 GA、窗口缺心跳与实例隔离、遗留 `UEscapeCombatComponent` 仍在绑定全局 Montage 回调），项目参照《艾尔登法环》逆向状态机架构完成四层单向解耦重构。

新架构收敛为：`UActionRequestComponent` 统一采集玩家魂系独立分键/`L2` 架势长按与 AI 行为树请求并托管双门控预输入（`AllowLatch` + `AllowEmit`）；`UCombatWindowComponent` 按 `MontageInstanceId` 与脉冲纪元托管每帧心跳窗口；`UCombatActionArbiterComponent` 作为唯一权威 `EMasterCombatState` 仲裁中枢（`Level 1 被动抢占 > Level 2 主动取消`），同步维护 `State.Master.*` GameplayTag 与计数锁，并单向镜像至 `UStateMachineComponent`。这替代了第 1 节与第 7 节中“旧 `UEscapeCombatComponent` 兼容路径仍在运行”的历史描述——该组件已正式退场为仅保留 `UPROPERTY` 反序列化兼容的空壳，不再在 `AEscapeGameCharacter` 中创建。

同日进一步完成战斗边缘闭环（浮空大受击链由 `FloorEnd` 驱动结束、处决失锁自愈、双端 `ResetForRespawn`）与非战斗 ↔ 战斗全态闭环：主态纳入 `Crouching` 与 `Interacting`，并引入 `EExplorationCombatMode`（`OutOfCombat` / `InCombat`，脱离动作与遭遇威胁后 6 秒回落），联动脱战免耗耐冲刺、脱战自动收刀/进战自动拔刀以及交互、对话、UI 菜单和遭遇战威胁锁；同时彻底废弃第一人称相机功能并清理对应蓝图与 `IMC_Default` 按键。

该批次已完成冷编译（退出码 `0`）、`42/42` 无头自动化测试通过（`-NullRHI`，含 6 项 `EscapeGame.Combat.FSM.*` 专项用例）以及 `ue-mcp` 对 9 个核心蓝图/动画蓝图与输入资产的零错误零警告落盘校验；`ABP_Final_Samurai` 多 Slot 拆分（Phase 3）按兼容性策略延后，游戏内 PIE 实操手感、收拔刀挂点视觉表现与三阶段 Boss 实战流程仍保留为待验证边界。详细设计、当前职责与当次排障记录见[重构设计](../Designs/Combat/2026-11-27-elden-ring-fsm-overhaul-design.md)、[战斗运行时](../Architecture/Combat/combat_runtime_overview.md)与[11 月 27 日开发日志](../DevelopmentLogs/2026-11-27.md)。

<a id="equipment-and-ui-v2"></a>

## 15. 双 Worktree 重构、11 槽装备后端与《星月断章》UI v2 体系

2026-11-29 通过双 Worktree 两波重构彻底拆离 Runtime 与 Editor 模块边界（`Source/EscapeGameEditor/` 接管全部 UMG Builder、武器与曲线导入工具；`DefaultEngine.ini` 配 `[CoreRedirects]`），完成战斗原子过渡、对话跨世界安全与存档 API、统一交互协议及消耗品/增益统一 `FGuid` 异步预留事务，并校准 5 组攻击蒙太奇与独立翻滚输入。

2026-11-30 将角色属性菜单中长期占位的 10 个防具/饰品槽与主武器联动落地为 `UEquipmentComponent` 11 槽后端：支持满包原位原子换装、双戒择空、每槽独立常驻 `UEscapeEquipmentBonusEffect`（7 维属性聚合直接参与 `UEscapeCombatExecutionCalculation` 攻防暴击结算）、引用计数 `GrantedTags` 与 `UEscapeEquipmentSaveGame` 软路径序列化。

2026-11-30 ~ 2026-12-07 确立《星月断章》UI v2 美术规范与 114 枚 2× 透明素材套件，由 `UGameHUDWidgetBuilderLibrary::BuildAllEscapeUIv2Widgets` 一键确定性拼装 5 套界面 14 份规范 WBP，并解决 UE 5.7 异步贴图 `GetSizeX()==32` 导致 9-Slice UV 倒置与 Slate 2× 九宫格护角翻倍两大引擎痛点（采用 `GetImportedSize()` + `MakeNineSlice2xBox` 超采样封装），经两轮 `BattleScene` PIE 截图审查达成 `5/5 PASS`。详见 [11 月 30 日日志](../DevelopmentLogs/2026-11-30.md)、[12 月 7 日 UI v2 日志](../DevelopmentLogs/2026-12-07-ui-v2-astral-elden-assembly.md) 与 [UI v2 架构](../Architecture/UI/ui_v2_and_tuner_overview.md)。

<a id="camera-and-tuner"></a>

## 16. 第三人称防穿墙摄像机与通用实时参数调优台（F6）

2026-12-07 针对原生 `USpringArmComponent` 贴身绕怪时把敌人胶囊体误判为实体墙导致镜头猛弹、以及近身锁定俯仰陡增/Yaw 180° 甩头问题，实查 UE 5.7 引擎源码后否决会无视 Ignore/Overlap 的 `SweepSingleByObjectType`，落地定制 `UEscapeSpringArmComponent`（`ECC_Camera` 通道扫掠 + ≤8 次迭代剔除全部 Pawn 与非静态体 + 撞墙快拉/离墙平滑恢复），并将玩家与全体敌人胶囊体/网格统一设为 `ECC_Camera = ECR_Ignore`；同步在 `CombatLockCamera.cpp` 增加近身俯仰钳制（`[-22°, +15°]`）、水平地板（`260 cm`）与偏航死区（`55 cm`）。

2026-12-07 ~ 2026-12-08 从零构建纯原生 Slate 悬浮调参工作台（`F6` / `TogglePropertyTuner`），重构为「核心自研参数 → 战斗数值 GAS → 引擎基座白名单 → 可选进阶」四层稳定排序，经 `IsASCReadyForAttributeSet()` 守卫支持实时修改玩家/敌人/Boss 的 10 维 GAS 属性、5 项战斗快捷测试与 `#if WITH_EDITOR` 回写蓝图 CDO / DataAsset。详见 [12 月 7 日日志](../DevelopmentLogs/2026-12-07-camera-anticlip-and-runtime-property-tuner.md) 与 [摄像机架构](../Architecture/Camera/camera_system_overview.md)。

<a id="boss-brain-and-godefroy"></a>

## 17. Boss 战术大脑、多部位判定、RootMotion 追踪与葛孚亚绕序根治

2026-11-30 参照法环落地数据驱动 `UBossTacticalBrainComponent` + `UBossCombatProfile` + 薄行为树，导入最终 Boss「接肢」葛孚亚（`c4750`）全套资产。2026-12-07 针对实战“出招不瞄准/反向倒冲/贴边罚站”根治 5 项系统缺陷：解耦 `ApproachFaceToleranceDeg = 22°`、关闭 `FAIMoveRequest` 胶囊半径叠加消除死区、在 `EscapeBossAttackAbility` 与 `EscapeEnemyMeleeAbility` 中以 `ExtractRootMotionFromTrackRange(0, Position)` 追踪 `TargetYaw + AnimRootYawDeg` 根治法环蓄力旋身倒冲、并在命中判定窗锁死朝向。

2026-12-08 进一步引入多部位并行 `FBossHitboxChannel`、60Hz 贴身内圈协同扫掠、默认击退/挑飞冲量归零、Boss 常驻基础韧性（`bRouteNormalHitToAdditiveReaction`），并将葛孚亚招式由 12 招扩充至 17 招、读指令反制由 6 条扩至 8 条。2026-12-10 针对葛孚亚近景脸部畸形与躯干中空，定位出解包导出器导致全部 **53/53 子网格 100% 翻面绕序**，离线翻转绕序后改用 UE Legacy FBX 导入器重导（避开 UE 5.7 Interchange 死锁），实测法线一致率达 `99.96%`，同步重构 6 套母材质（含 `SkinSSS`/`Crystal`）、17 个 MI 与 45 张贴图并隐藏无布料物理的 `[41] Hiar_cloth`。详见 [Boss AI 架构](../Architecture/AI/boss_and_enemy_ai_overview.md) 与对应三篇日志。

<a id="retire-statemachine"></a>

## 18. 倒地整合蒙太奇、破势恢复闭环与旧状态机全量 GAS 化退役

2026-12-08 针对 Animation Insights 暴露的倒地双 `AS_Idle_Seq` 尖峰与实战“破势后原地呆坐不还手”，先后完成三层根治：① 落地单 Montage 三段 Section 整合倒地方案（`AM_KnockDown` / `AM_Godefroy_KnockDown`）及 `HitBreak` 边界修复；② 新增 `CombatPostureRecoveryComponent` 命名暂停锁与 `UEscapeAttributeSet::bPostureDepleted` 守卫，实现倒地起身自动回满架势解除 `Executable` 死锁；③ 在隔离工作树中彻底物理删除 `StateMachineComponent.{h,cpp}`（含 `ECharacterState`）与 `EscapeCombatComponent.{h,cpp}`，将 6 份蓝图的 29 项受击配置无损迁入 `/Game/Combat/Reactions/DA_Reaction_*.uasset` 并清残重存，新增 4 项直接继承 `UGameplayAbility` 的 `Ability.Reaction.*` 被动能力与 `UEscapeStunEffect`/`UEscapeDeadEffect`，通过将 `State.Debuff.Stun` 与 `HitBreak`/`Parried` 语义分离实现 `ABP_Final_Samurai` 零修改兼容。双目标编译 `0` 错 `0` 警，`-NullRHI` 全域测试升至 `102/102`。详见 [12 月 8 日退役至 GAS 日志](../DevelopmentLogs/2026-12-08-retire-statemachine-to-gas.md)。

<a id="altus-plateau-loop"></a>

## 19. 亚坛高原正式关卡（`L_AltusPlateau`）、PCG 性能闭环与阶段 B 玩法闭环

2026-12-10 在保持 `BattleScene.umap` 零改动前提下搭建正式关卡 `/Game/Maps/L_AltusPlateau`（`Content/AltusBossArena/` 1,031 份资产）：通过拆离零 WPO 静态树材质 `M_Altus_FoliageStatic` 命中 VSM 静态缓存、PCG 全切 HISM 分层剔除并关闭距离场（`6,982` 实例），将主线程帧耗时由 `256ms` 降至 `13.8ms`（提速 `18.5×`）；并将 `M_Altus_FoliageMaster` 根部高度计算由组件级 `LOCAL` 修正为单实例 `TRANSFORMPOSSOURCE_INSTANCE` 根治草花滑步。

2026-12-11 完成阶段 B 端到端玩法闭环（21 个新 C++ 文件 + 22 个 `AltusGameplay` 场景 Actor）：落地安全区与多优先级检查点（`UEscapeWorldZoneSubsystem`/`ASafeZoneVolume`）、自由区刷怪与无感知控制器（`AFreeRoamEnemySpawner`/`AAltusEnemyAIController`）、事务宝箱与敌人掉落、防软锁 `ABossArenaGate` + `ABossArenaController`、GameMode 3 秒防重入复活与倒序探索任务回溯；并在两轮 PIE 实测中彻底根治三项隐蔽缺陷：① 通过 `.utrace` 解码定位 `AM_Godefroy_KnockDown` 逆序 `CompositeSections` 并写入强校验；② 重构节点内多句线性播放（静态 `FDialogueNode::Lines` + 瞬态 `FConversationSession::CurrentLineIndex`）与 `WBP_Dialogue` 排版裁切；③ 打通处决 4 层断链（目标侧 `ReactionProfile::ExecutionVictimMontage` + 2D 表面净距无扫掠对位 + 三套骨架匹配）并收口为 `F` 键独占。最终达成 `Build-Cold.ps1` `0` 错 `0` 警、`-NullRHI` **`109/109` 通过**与用户多轮 PIE 单局通关验收；跨会话持久化串联、商人商店与独立打包验证留待阶段 C。详见 [亚坛关卡与玩法闭环架构](../Architecture/World/altus_plateau_level_and_gameplay_loop.md) 与 [12 月 11 日日志](../DevelopmentLogs/2026-12-11-altus-plateau-phase-b-gameplay-loop.md)。
