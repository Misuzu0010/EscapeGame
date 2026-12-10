# 2026-12-08：退役旧 `UStateMachineComponent` / `UEscapeCombatComponent` 并将被动战斗反应全量迁移至 GAS

> **记录起始日期**：2026-12-08 · **日志回填日期**：2026-12-10  
> **基准分支**：`refactor/wave2-full-integration`（重构提交 `08e933b`，基于 `1397e1b`；`main @ 9c06798` 保持未改）  
> **导航**：[返回开发日志索引](README.md) · [2026-12-08 Boss 多部位与破势恢复](2026-12-08-boss-multi-hitbox-posture-recovery-and-moveset.md) · [2026-12-08 倒地整合蒙太奇重构](2026-12-08-knockdown-unified-montage-and-hitbreak-fix.md) · [战斗运行时职责](../Architecture/Combat/combat_runtime_overview.md) · [项目架构记忆](../AI_Memory/architecture.md) · [完整文档索引](../INDEX.md)

本专题记录 2026-12-08 在隔离 Git 工作树（`EscapeGame-wt-gas-migration`，后线性变基合入 `refactor/wave2-full-integration` 并安全清理）中完成的全量战斗架构收敛：
1. **彻底退役并物理删除旧状态机与旧战斗组件**：删除 `StateMachineComponent.{h,cpp}`（含 `ECharacterState`）与 `EscapeCombatComponent.{h,cpp}` 共 2,506 行历史耦合代码与反序列化空桩，消除 GAS、`CombatActionArbiterComponent` 与旧 `ECharacterState` 三套状态镜像并存的维护分裂；
2. **数据层解耦与 6 份蓝图资产无损迁移**：将 29 项序列化受击/破势/弹反后摇/空中大受击/倒地/死亡配置抽离至 `UCombatReactionProfileDataAsset`（`/Game/Combat/Reactions/DA_Reaction_*.uasset`），通过自动化脚本逐字段校验并重编译落盘 6 份角色/敌人/Boss 蓝图，剥离旧序列化子对象残余；
3. **被动战斗反应全量迁入 GAS（唯一状态真相源）**：新增 4 项直接继承 `UGameplayAbility` 的 `Ability.Reaction.*` 被动能力与 2 项 `UGameplayEffect`（`UEscapeStunEffect`、`UEscapeDeadEffect`），将架势阈值滞回与重臂逻辑迁入 `UCombatPostureRecoveryComponent`，由 `UEscapeAbilitySystemComponent` 统一承载事件路由与引用计数移动输入锁；通过分离 `State.Debuff.Stun` 与 `State.Debuff.HitBreak` / `State.Debuff.Parried` 保持 `ABP_Final_Samurai.uasset` **零修改兼容**；
4. **Arbiter 瘦身与 3 处实查缺陷顺带修复**：清理 `CombatActionArbiterComponent` 全部旧镜像同步与裸写 `State.Debuff.*` / `Action.State.Dead` 代码；修复 Dodge→Roll 跨蒙太奇重叠 `DodgeIFrame` 丢失、`UEscapeBuffAbility` 无待执行载荷预检误打断动作、以及历史 `EscapeEquipmentTest.cpp` `-NullRHI` 注册断言失败。

**验证范围与边界声明**：
- **双目标编译（隔离工作树 `21c3d58` / `08e933b`）**：`Build.bat EscapeGameEditor Win64 Development`（含 UHT `-WarningsAsErrors`）与非 Editor 独立游戏目标 `Build.bat EscapeGame Win64 Development`（成功生成 `EscapeGame.exe`，`95.97s`）均 **退出码 `0`**，本项目源码 `0` 错 `0` 警，实证 Runtime/Editor 模块边界纯净。
- **主目录合入后完整编译（`refactor/wave2-full-integration @ 08e933b`）**：关闭运行中编辑器后在主目录 `d:\unreal project\EscapeGame` 切至 `refactor/wave2-full-integration` 并执行 `Build.bat EscapeGameEditor Win64 Development`，**退出码 `0`（`129.18s`，199 个动作）**，本项目源码 `0` 错 `0` 警。
- **蓝图清残与零告警复检（`-NullRHI`）**：经 [migrate_statemachine_to_reaction_profile.py](../../Tools/Editor/migrate_statemachine_to_reaction_profile.py) 迁出 6 份 `DA_Reaction_*.uasset` 并逐字段比对一致；删除旧 C++ 类后运行 [resave_migrated_blueprints.py](../../Tools/Editor/resave_migrated_blueprints.py) 剥离 8 条旧子对象残余；再次无头加载全部 6 份角色/敌人/Boss 蓝图与 `ABP_Final_Samurai`，结果 **`Success - 0 error(s), 0 warning(s)`**。
- **全量无头自动化测试（`-NullRHI`）**：12 组测试全量执行共 **`102/102` 全部通过（`Failed=0, NotRun=0`）**，整份测试日志（含启动加载 `BattleScene`）中 `StateMachineComp` / `EscapeCombatComp` / `LogClass` 告警均为 `0`。
- **未覆盖边界**：编辑器 PIE 实机手感与动画表现（四向受击、破势硬直不误触 `ABP_Final_Samurai::Stunned`、弹反后摇、Boss 破架势倒地/起身回架势、三段空中大受击、站立/倒地死亡与复活、Dodge→Roll 连续闪避无敌帧）留待人工实机验收；工作区未跟踪目录 `Content/AltusBossArena/` 不属于本专题，全程保留未纳入提交。

---

## 15:10 - 四路架构调研、方案选型与隔离工作树搭建

### 目标与问题
- 在 2026-11-27 四层 FSM 重构之后，`UStateMachineComponent` 仍承担着被动反应（受击、破势、弹反后摇、空中大受击链、独立眩晕、倒地与死亡）的执行层以及 29 项蓝图序列化配置，`CombatActionArbiterComponent` 与其之间维持着复杂的双向同步与 `bSyncMirrorState` 脆弱契约；同时 `UEscapeCombatComponent` 虽已掏空但仍作为反序列化空桩滞留工程中。
- 开始重构前需要确认：(a) 蓝图资产是否依赖 `ECharacterState` / `OnStateChanged`；(b) 是否与刚合并的 `1397e1b`（Boss 多部位、破势起身回架势、常驻基础韧性、`HitBreakDuration == 0` 自动播完）冲突；(c) 在主目录编辑器持续运行期间如何零干扰并行施工。

### 已完成内容与关键决策
1. **4 路只读子代理全域审计**（方案产出见会话报告，核心结论归档如下）：
   - **资产耦合边界**：全项目蓝图 EventGraph / AnimGraph 均**无**对 `ECharacterState` / `SetState` / `OnStateChanged` 的蓝图节点调用；全部资产耦合仅限于 6 份 Character/AI 蓝图上的 `StateMachineComp` 29 项配置字段，以及 `ABP_Final_Samurai` 消费 `UCharacterAnimInstance::bIsStunned`。
   - **保留层 vs 退役层判定**：`UActionRequestComponent` 与 `UCombatWindowComponent` 与旧 `StateMachineComponent` **0% 耦合**，完整保留；`UCombatActionArbiterComponent` 负责活跃主动状态仲裁与单调被动优先级门禁，保留并瘦身；`UStateMachineComponent`、`ECharacterState` 与 `UEscapeCombatComponent` 彻底物理删除。
   - **完整继承 `1397e1b` 战斗不变量**：保留 `bRestorePostureOnKnockDownRecover`、`KnockDownRecoverPostureRatio`、`HitBreakDuration == 0.0` 自动跟随含 `RateScale` 完整蒙太奇时长、`"KnockDown"` 命名架势恢复暂停原因与 Boss 常驻基础韧性分流（`bRouteNormalHitToAdditiveReaction`）。
2. **隔离工作树与分离式本地插件 Junction**：
   - 基于当前代码树创建工作树 `d:\unreal project\EscapeGame-wt-gas-migration`（分支 `refactor/retire-statemachine-to-gas`）。
   - 为 `DerivedDataCache` 建立目录联接，为 5 个未入库本地插件（`Developer\RiderLink`、`KawaiiPhysics_5.7_1.20.0\KawaiiPhysics`、`SageBridge`、`UE_MCP_Bridge`、`VRM4U_5_3_20260101`）采用**分离式目录联接**：仅只读子目录（`Source`/`Content`/`Resources`/`Shaders`/`ThirdParty`/`Config`）指向主目录、`.uplugin` 拷贝独立副本，而 `Binaries/` 与 `Intermediate/` 保留为工作树独立实目录，彻底规避与主目录运行中 `UnrealEditor.exe` 的 DLL 写入锁冲突。

---

## 15:35 - 数据资产迁移与 6 份蓝图清残

### 已完成内容与修改文件
1. **共享反应类型与配置 DataAsset**
   - 新增 [CombatReactionTypes.h](../../Source/EscapeGame/Combat/CombatReactionTypes.h)：独立承载 `EDamageReactionType`、`EDamageReactionDirection`、`EKnockDownDeathVariant`、`FKnockDownDeathDirectionMapping`、`FHitReactionMontageSet`、`FDamageReactionSelection`、事件委托及 `UCombatDamageReactionEventPayload`，供角色、ASC、Arbiter、控制器与 Boss 大脑共享，切断对 `StateMachineComponent.h` 的头文件依赖。
   - 新增 [CombatReactionProfileDataAsset.h](../../Source/EscapeGame/Combat/CombatReactionProfileDataAsset.h) / [.cpp](../../Source/EscapeGame/Combat/CombatReactionProfileDataAsset.cpp)：完整承接原 `StateMachineComponent` 的 29 项配置字段及纯数据解析辅助（`HasValidUnifiedKnockDownMontage`、`HasValidAirLargeHitChain`、`ResolveDirectionalHitMontage`、`ResolveStandingDeathMontage`、`ResolveKnockDownDeathMontage`、`ComputeHitDirection`）。
   - [EscapeGameCharacter.h](../../Source/EscapeGame/Character/EscapeGameCharacter.h) / [.cpp](../../Source/EscapeGame/Character/EscapeGameCharacter.cpp) 与 [AICharacter_1.h](../../Source/EscapeGame/AI/AICharacter_1.h) / [.cpp](../../Source/EscapeGame/AI/AICharacter_1.cpp)：新增 `UPROPERTY ReactionProfile` 并在初始化时同步至 `UEscapeAbilitySystemComponent::SetReactionProfile()`，随后移除 `StateMachineComp` 与 `EscapeCombatComp` 默认子对象。
2. **自动化资产迁移与蓝图重编译落盘**
   - 新增 [migrate_statemachine_to_reaction_profile.py](../../Tools/Editor/migrate_statemachine_to_reaction_profile.py)：在删除旧类前无头执行，提取 6 份蓝图 CDO 上 `StateMachineComp` 的全部 29 项配置，创建并逐字段比对校验 6 份 DataAsset 后绑定到各蓝图 `ReactionProfile`：
     - `Content/Combat/Reactions/DA_Reaction_Yuno.uasset` → `BP_Yuno`
     - `Content/Combat/Reactions/DA_Reaction_ThirdPersonCharacter.uasset` → `BP_ThirdPersonCharacter`
     - `Content/Combat/Reactions/DA_Reaction_Enemy_Base.uasset` → `BP_Enemy_Base`
     - `Content/Combat/Reactions/DA_Reaction_Enemy_Katana.uasset` → `BP_Enemy_Katana`
     - `Content/Combat/Reactions/DA_Reaction_Boss_GateKeeper.uasset` → `BOSS_Gate_Keeper`
     - `Content/Combat/Reactions/DA_Reaction_Boss_Godefroy.uasset` → `BP_Boss_Godefroy`
   - 新增 [resave_migrated_blueprints.py](../../Tools/Editor/resave_migrated_blueprints.py)：在物理删除 `StateMachineComponent` / `EscapeCombatComponent` 并完成编译后运行，重新打开、编译、校验 `ReactionProfile` 并保存全部 6 份蓝图，清除旧子对象反序列化残余。
   - 同步迁移编辑器工具与脚本：[KnockDownMontageBuilderLibrary.h](../../Source/EscapeGameEditor/Public/KnockDownMontageBuilderLibrary.h) / [.cpp](../../Source/EscapeGameEditor/Private/KnockDownMontageBuilderLibrary.cpp)、[KnockDownMontageBuilderLibraryTest.cpp](../../Source/EscapeGameEditor/Private/Tests/KnockDownMontageBuilderLibraryTest.cpp)、[build_yuno_knockdown_montage.py](../../Tools/Editor/build_yuno_knockdown_montage.py)、[audit_normal_enemy.cjs](../../Tools/Editor/audit_normal_enemy.cjs)、[finish_normal_enemy.cjs](../../Tools/Editor/finish_normal_enemy.cjs)。

---

## 15:55 - 被动反应全量 GAS 化、Arbiter 瘦身与 3 处缺陷修复

### 已完成内容与修改文件
1. **原生标签、Effect 与架势滞回迁移**
   - [EscapeGameplayTags.h](../../Source/EscapeGame/Core/EscapeGameplayTags.h) / [.cpp](../../Source/EscapeGame/Core/EscapeGameplayTags.cpp)：新增 `Ability.Reaction`、`Ability.Reaction.{HitReact,Stun,KnockDown,Death}`、`State.Control.HitReact`、`State.Debuff.{HitBreak,Parried}`、`Event.Combat.Reaction.{Hit,HitBreak,Parried,Stun,KnockDown,Death}`、`Data.SetByCaller.StunDuration`。
   - [EscapeGameplayEffectTypes.h](../../Source/EscapeGame/Combat/GAS/EscapeGameplayEffectTypes.h) / [.cpp](../../Source/EscapeGame/Combat/GAS/EscapeGameplayEffectTypes.cpp)：新增 `UEscapeStunEffect`（`HasDuration` + `SetByCaller` `Data.SetByCaller.StunDuration`，授予 `State.Debuff.Stun`）与 `UEscapeDeadEffect`（`Infinite`，授予 `Action.State.Dead`）。
   - [CombatPostureRecoveryComponent.h](../../Source/EscapeGame/Combat/GAS/CombatPostureRecoveryComponent.h) / [.cpp](../../Source/EscapeGame/Combat/GAS/CombatPostureRecoveryComponent.cpp)：迁入 `bHitBreakTriggered`、`bKnockDownArmed`、`EnsurePostureThresholdDelegateBound(Profile, InitialPostureOverride)`（保留受击前基线初始化防惰性绑定漏判）、严格大于 `>` 重臂逻辑与 `ResetReactionThresholds()`。
2. **4 项 GAS 被动反应能力与统一 ASC 路由器**
   - 4 项能力均**直接继承 `UGameplayAbility`**（不继承 `UEscapeGameplayAbility`，避免被 `CanActivateAbility` 的硬控门禁反锁，且归属 `Ability.Reaction.*` 不受 `CancelAbilitiesWithTag(Ability.Combat)` 误杀）：
     - [EscapeHitReactAbility.h](../../Source/EscapeGame/Combat/GAS/Abilities/EscapeHitReactAbility.h) / [.cpp](../../Source/EscapeGame/Combat/GAS/Abilities/EscapeHitReactAbility.cpp)：统一执行常规 `Hit`（`State.Control.HitReact`）、`HitBreak`（`State.Debuff.HitBreak`，`HitBreakDuration == 0` 自动取完整蒙太奇时长）、`Parried/Block`（`State.Debuff.Parried`）以及三段 `AirLargeHit`（`BlendingOut` 交叉融合 + `HitBreak` 打断后空中续播）；**永不授予 `State.Debuff.Stun`**。
     - [EscapeStunAbility.h](../../Source/EscapeGame/Combat/GAS/Abilities/EscapeStunAbility.h) / [.cpp](../../Source/EscapeGame/Combat/GAS/Abilities/EscapeStunAbility.cpp)：校验有限正数 `Duration > 0`（根治历史 [code_review_bugs.md](../AI_Memory/code_review_bugs.md) #6 无效时长永久眩晕风险），经 `UEscapeStunEffect` 唯一授予 `State.Debuff.Stun` 并在提前取消/自然到期时对称释放。
     - [EscapeKnockDownAbility.h](../../Source/EscapeGame/Combat/GAS/Abilities/EscapeKnockDownAbility.h) / [.cpp](../../Source/EscapeGame/Combat/GAS/Abilities/EscapeKnockDownAbility.cpp)：持有 `State.Debuff.Knockdown`，完整承接三段整合 `AM_KnockDown` 与旧三蒙太奇 `BlendingOut` 回退、`>=2.0s` 倒地最短滞留、`"KnockDown"` 命名暂停与起身自动回架势解除 `Executable`。
     - [EscapeDeathAbility.h](../../Source/EscapeGame/Combat/GAS/Abilities/EscapeDeathAbility.h) / [.cpp](../../Source/EscapeGame/Combat/GAS/Abilities/EscapeDeathAbility.cpp)：施加 `UEscapeDeadEffect`，幂等停用移动（`MOVE_None` / `StopMovementImmediately`）并播放站立/倒地死亡蒙太奇。
   - [EscapeAbilitySystemComponent.h](../../Source/EscapeGame/Combat/GAS/EscapeAbilitySystemComponent.h) / [.cpp](../../Source/EscapeGame/Combat/GAS/EscapeAbilitySystemComponent.cpp)：集中实现 `EnsurePassiveReactionAbilitiesGranted`、`DispatchDamageReaction`、`ApplyStunReaction`、`RequestDeathReaction`、`TriggerPassiveReactionAbilityFromArbiter`、`CancelPassiveHitReactAbility`、`CancelPassiveReactionAbilities`、`ResetPassiveReactionsForRespawn`、引用计数 `AcquireHardControlMoveLock` / `ReleaseHardControlMoveLock`、`State.Lock.DeathDeferred` 解锁自动结算，以及 `OnDeathRequested` 先于 `DispatchDamageReaction` 同帧触发时的 `bDeathApplied` + `bDeathMontagePlayed` 双幂等守卫与 `bPendingKnockDownDeathContext` 提前快照（防止 `PreActivate` 取消 `KnockDown` 后丢失倒地死亡蒙太奇上下文）。
3. **Arbiter 瘦身、全量读方解耦与 3 处缺陷修复**
   - [CombatActionArbiterComponent.h](../../Source/EscapeGame/Combat/FSM/CombatActionArbiterComponent.h) / [.cpp](../../Source/EscapeGame/Combat/FSM/CombatActionArbiterComponent.cpp)：彻底移除 `CachedStateMachineComp`、`ToLegacyCharacterState`、`SyncMirrorStateFromArbiter` 以及全部直接裸写 `State.Debuff.*` / `Action.State.Dead` / `State.Status.Blocking` 代码，被动能力触发/取消/复活收尾统一委托给 `ASC`。
   - [EscapeGameplayAbility.cpp](../../Source/EscapeGame/Combat/GAS/EscapeGameplayAbility.cpp)：在主动能力基类构造函数中集中配置硬控与死亡 `ActivationBlockedTags`（`Action.State.Dead`、`State.Debuff.{Stun,Knockdown,HitBreak,Parried}`、`State.Status.Blocking`）。
   - 全量读方改读 GAS Tag / Arbiter 委托：[CharacterAnimInstance.h](../../Source/EscapeGame/Character/Animation/CharacterAnimInstance.h) / [.cpp](../../Source/EscapeGame/Character/Animation/CharacterAnimInstance.cpp)（`bIsStunned = CachedASC->HasMatchingGameplayTag(State_Debuff_Stun)`，保护 `ABP_Final_Samurai` 零修改）、[SprintComponent.h](../../Source/EscapeGame/Character/Components/SprintComponent.h) / [.cpp](../../Source/EscapeGame/Character/Components/SprintComponent.cpp)（移除旧依赖并补齐 `!Action.State.Rolling` 门禁）、[InventoryComponent.cpp](../../Source/EscapeGame/Inventory/InventoryComponent.cpp)、[EquipmentComponent.cpp](../../Source/EscapeGame/Equipment/EquipmentComponent.cpp)、[EscapeGameCharacterInput.cpp](../../Source/EscapeGame/Character/EscapeGameCharacterInput.cpp)、[EscapeMeleeEnemyCharacter.h](../../Source/EscapeGame/AI/Enemies/EscapeMeleeEnemyCharacter.h) / [.cpp](../../Source/EscapeGame/AI/Enemies/EscapeMeleeEnemyCharacter.cpp)（改订 `CombatArbiterComp->OnPassivePreempted`）、[EscapeAirAttackAbility.h](../../Source/EscapeGame/Combat/GAS/Abilities/EscapeAirAttackAbility.h) / [.cpp](../../Source/EscapeGame/Combat/GAS/Abilities/EscapeAirAttackAbility.cpp)、[EscapePowerAttackAbility.cpp](../../Source/EscapeGame/Combat/GAS/Abilities/EscapePowerAttackAbility.cpp)、[CombatPlayerDebugWidget.h](../../Source/EscapeGame/Combat/Debug/CombatPlayerDebugWidget.h) / [.cpp](../../Source/EscapeGame/Combat/Debug/CombatPlayerDebugWidget.cpp)、[RuntimePropertyTunerModel.cpp](../../Source/EscapeGame/UI/RuntimePropertyTunerModel.cpp)。
   - **修复 Dodge→Roll 重叠 I-Frame 丢失**：[CombatWindowComponent.cpp](../../Source/EscapeGame/Combat/FSM/CombatWindowComponent.cpp) 对跨蒙太奇重叠 `DodgeIFrame` / `Parry` 实例重发窗口开启通知，[EscapeDodgeAbility.cpp](../../Source/EscapeGame/Combat/GAS/Abilities/EscapeDodgeAbility.cpp) 在切入翻滚替换活跃闪避时显式关闭旧实例窗口。
   - **修复 `UEscapeBuffAbility` 空载荷误打断**：[EscapeBuffAbility.h](../../Source/EscapeGame/Combat/GAS/Abilities/EscapeBuffAbility.h) / [.cpp](../../Source/EscapeGame/Combat/GAS/Abilities/EscapeBuffAbility.cpp) 重写 `CanActivateAbility` 要求 `ASC->HasPendingBuffAction()`（保留 `UEscapeDrinkPotionAbility` 原预检契约不变）。
   - **修复 `EscapeEquipmentTest.cpp` 历史 `-NullRHI` 断言失败**：[EscapeEquipmentTest.cpp](../../Source/EscapeGame/Tests/EscapeEquipmentTest.cpp) 为 `FEquipmentTestRig` 补齐瞬态 `UWorld` 与组件 `RegisterComponent()`，死亡门禁改用 `Action.State.Dead`；[EscapeActionFSMTest.cpp](../../Source/EscapeGame/Tests/EscapeActionFSMTest.cpp) 与 [EscapeBossBrainTest.cpp](../../Source/EscapeGame/Tests/EscapeBossBrainTest.cpp) 切换至 `UCombatReactionProfileDataAsset` + `ASC->DispatchDamageReaction`，并新增回归用例 `EscapeGame.Combat.FSM.GASPassiveReactionsAndBugFixes`。
4. **物理删除旧文件**
   - 删除 `Source/EscapeGame/Character/Components/StateMachineComponent.{h,cpp}` 与 `Source/EscapeGame/Combat/EscapeCombatComponent.{h,cpp}`。

---

## 16:08 - 问题、原因与纠正

1. **工作树首次构建触发 `LNK1104`（本地插件 DLL 被主目录运行中编辑器锁定）**
   - **原因**：初始直接对 `Plugins/*` 根目录建立 Junction，导致 UBT 把插件链接产物写回主目录的 `Plugins/.../Binaries/Win64/*.dll`。
   - **纠正**：将 5 个本地插件改为分离式目录结构（只读子目录 Junction + 工作树独立 `Binaries/` 与 `Intermediate/`），工作树冷编与主目录运行中编辑器完全隔离通过。
2. **UE 5.7 `UEscapeStunEffect` / `UEscapeDeadEffect` CDO 构造期崩溃**
   - **原因**：`UGameplayEffect::AddComponent<UTargetTagsGameplayEffectComponent>()` 内部使用空名 `NewObject`，在 UE 5.7 C++ 构造函数（CDO 初始化）中会触发 `UObjectGlobals.cpp:4998` 致命断言。
   - **纠正**：改用 `CreateDefaultSubobject<UTargetTagsGameplayEffectComponent>(...)` 配合 `SetAndApplyTargetTagChanges(...)` 与 `GEComponents.Add(...)`，启动与测试全通过。
3. **UE Python 反射迁移脚本的两处差异与命令行反斜杠转义**
   - **原因**：UE Python 会剥离 C++ 布尔属性前缀 `b`（如 `bPostureReactionEnabled` 对应 `posture_reaction_enabled`）；`repr(unreal.StructBase)` 含内存地址导致值比对误报；`-script="...\resave_migrated_blueprints.py"` 中的 `\r` 被 UE 参数解析器转义为回车符。
   - **纠正**：统一改用去掉 `b` 前缀的属性名、`val.export_text()` 比对结构体以及正斜杠路径参数，迁移与清残脚本均以退出码 `0` 完成。
4. **增量编译暴露成员遮蔽（`C4458`）及 `ResetPassiveReactionsForRespawn` 潜在死循环隐患**
   - **原因**：`EscapeAbilitySystemComponent.cpp` 中局部变量 `OwnerActor` / `AvatarActor` 遮蔽基类 `UAbilitySystemComponent` 成员；复查同时发现 `while (HasMatchingGameplayTag(Action_State_Dead)) RemoveLooseGameplayTag(...)` 在标签来源于 GE 而非 LooseTag 时会死循环。
   - **纠正**：重命名为 `ResolvedOwner` / `ResolvedAvatar`，并将复活清死改为 `RemoveActiveEffectsWithGrantedTags(DeadTags)` + `SetLooseGameplayTagCount(Action_State_Dead, 0)`；同步修复 `EscapeMeleeEnemyCharacter::HandlePassivePreempted` 的 `const FGameplayTag&` 委托签名与 `EscapeActionFSMTest.cpp` 中 `PulseWindow` 实参顺序。
5. **新增回归用例 `GASPassiveReactionsAndBugFixes` 首跑 1 项断言失败**
   - **原因**：`AAICharacter_1` 生成在无地板瞬态测试 `UWorld` 中默认处于 `MOVE_Falling`，导致 `UEscapeStunAbility` 正常到期后 `Arbiter::SyncNeutralLocomotionState()` 切入 `Jumping` 而非 `Idle`。
   - **纠正**：补齐 `Movement->SetMovementMode(MOVE_Walking)` 并顺带增补 `HitBreak` 不污染 `State.Debuff.Stun` 的标签分离断言；复跑全量测试 **102/102 通过**。
6. **合入分支与工作树安全清理**
   - **处理**：核实主目录当时位于 `main @ 9c06798` 且与 `refactor/wave2-full-integration @ 1397e1b` 文件树完全一致后，在工作树中将 `21c3d58` 线性变基至 `1397e1b` 之上形成 `08e933b`（`TREE_MATCH=True`，零 `main` 历史污染），快进更新 `refactor/wave2-full-integration` 并保留 `main` 不变；待用户关闭主目录编辑器后完成主目录切分支与完整编译，清理工作树前先逐一解除全部 14 处 NTFS Junction 再执行 `git worktree remove` 与 `git branch -d refactor/retire-statemachine-to-gas`，主目录 `DerivedDataCache` 与 5 个本地插件源码核验完好。

---

## 验证结果与下一步

| 验证项 | 命令 / 范围 | 结果 |
| --- | --- | --- |
| **工作树编辑器编译** | `Build.bat EscapeGameEditor Win64 Development`（工作树） | 退出码 `0`（含 UHT `-WarningsAsErrors`，本项目源码 `0` 错 `0` 警） |
| **工作树独立游戏目标编译** | `Build.bat EscapeGame Win64 Development`（工作树） | 退出码 `0`（`95.97s`，成功生成 `EscapeGame.exe`，Runtime/Editor 边界纯净） |
| **资产迁移与清残复检** | `migrate_statemachine_to_reaction_profile.py` → `resave_migrated_blueprints.py` → 二次无头加载 6 份 BP + `ABP_Final_Samurai` | 退出码 `0`；二次加载 **`0 error(s), 0 warning(s)`**，6 份 `ReactionProfile` 全量一致 |
| **全域无头自动化测试（`-NullRHI`）** | `EscapeGame.Combat.FSM(12)` + `GAS(7)` + `BossBrain(8)` + `Equipment(4)` + `Editor(12)` + `Dialogue(34)` + `Inventory(6)` + `UI(8)` + `CombatEncounter(2)` + `CombatBenchmark(1)` + `Interaction(1)` + `ResourceImporter.Editor(7)` | **`102/102` 全部通过（`Failed=0, NotRun=0`）**，`StateMachineComp`/`EscapeCombatComp`/`LogClass` 告警 `0` 条 |
| **主目录合入后编辑器编译** | `git checkout refactor/wave2-full-integration` (`08e933b`) + `Build.bat EscapeGameEditor Win64 Development`（主目录） | 退出码 `0`（`129.18s`，199 动作，本项目源码 `0` 错 `0` 警） |
| **工作树与临时分支清理** | 解除 14 处 Junction → `git worktree remove` → `git branch -d refactor/retire-statemachine-to-gas` | 退出码 `0`；主目录 `DerivedDataCache` 与 5 个本地插件源码核验完整 |

### 学到的内容与下一步
- **关键工程经验**：
  1. GAS 被动反应能力必须独立成 `Ability.Reaction.*` 分支并直接继承 `UGameplayAbility`，才能既避免被主动能力的 `CancelAbilitiesWithTag(Ability.Combat)` 误杀，又不受主动能力基类硬控门禁反锁；
  2. `UGameplayEffect::AddComponent<T>()` 不能用于 UE 5.7 C++ 构造函数（CDO 初始化期必须使用 `CreateDefaultSubobject` + `GEComponents.Add`）；
  3. 仅靠把 `State.Debuff.Stun` 严格限定为独立眩晕专属标签、将破势与弹反拆分为 `State.Debuff.HitBreak` / `State.Debuff.Parried`，即可在不触碰 `ABP_Final_Samurai.uasset` 的前提下彻底根除历史镜像同步耦合；
  4. Windows PowerShell 5.1 环境下清理含 NTFS Junction 的 UE 隔离工作树前，必须先按 `ReparsePoint` 属性逐个解除联接，严禁直接递归删除目录。
- **下一步（待人工 PIE 验收）**：
  1. 在 `BattleScene` PIE 下实机核验：玩家与敌人四向受击、破势硬直（确认 `ABP_Final_Samurai` 未被误切至眩晕态）、弹反后摇、Boss 破架势倒地与起身回架势、三段空中大受击、站立/倒地死亡与 `ResetForRespawn` 复活、以及 Dodge 升格 Roll 连续无敌帧手感。
  2. 验收稳定后，择机将 `refactor/wave2-full-integration` 合并推送至 `main` / 远端仓库。
