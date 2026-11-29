# 参照《艾尔登法环》重构 EscapeGame 角色/战斗状态机架构分析与移植设计

> **状态**：已拍板实施并完成源码 / 自动化测试 / UE 资产核验（2026-11-27；选定方案 A + 魂系独立分键/架势模型，Phase 0-2 与 Phase 4 已落地，Phase 3 `ABP_Final_Samurai` 多 Slot 重构按兼容性策略延后；尚待游戏内 PIE 手感实操验收）  
> **参考蓝本**：`E:\Project\ReverseEngineering\EldenRing\docs\`（`fsm-guide/README.md`、`player-fsm/README.md`、`gameplay/01-movement-and-action-requests.md`、`02-combat-damage-and-projectiles.md`、`05-enemy-ai-and-boss-encounters.md`）  
> **项目核验基线**：`Source/EscapeGame/` 战斗/角色/动画/AI 源码、[当前战斗运行时](../../Architecture/Combat/combat_runtime_overview.md)，以及通过 `ue-mcp` 实时检视的 UE 5.7 资产（`BP_Yuno`、`ABP_Final_Samurai`、`BOSS_Gate_Keeper`、`BP_GA_*`、`DA_Anim_LightCombo_Yuno`、Montage Notify 配置）。  
> **导航**：[返回设计索引](../README.md#combat) · [实施与回填开发日志](../../DevelopmentLogs/2026-11-27.md) · [返回文档导航](../../README.md)

---

## 一、诊断：当前 EscapeGame 状态机为何“衔接差、转换乱、难迭代”？

通过源码与 UE 资产双向核对，当前项目的痛苦**不是局部 Bug 堆积，而是缺少“单一状态事实源（Single Source of Truth）”和“集中式优先级仲裁”导致的架构性分裂**。状态目前被撕裂在 **6 个平行层** 中：

```mermaid
flowchart TB
    subgraph Current["当前 EscapeGame：6 层平行状态互相打架"]
        L1["L1 输入手势层\nEscapeGameCharacterInput\n(AttackPressState / HoldDeadline / LastDodgeTime)"]
        L2["L2 枚举状态机层\nUStateMachineComponent\n(9态 ECharacterState + HitReact/KnockDown/AirHit)"]
        L3["L3 GAS 能力与标签层\nUEscapeAbilitySystemComponent\n(10个GA + LooseTag + 9个专用Pending/Active指针)"]
        L4["L4 移动与冲刺层\nUSprintComponent\n(每帧Tick直写 StateMachine->SetState)"]
        L5["L5 动画蓝图与通知层\nABP_Final_Samurai (26条显式边) + DefaultSlot\n+ 3套分裂的 NotifyState"]
        L6["L6 僵尸遗留层\nUEscapeCombatComponent\n(仍在创建并绑定全局 OnMontageEnded)"]
    end

    L1 -.->|"手写查 StateMachine + 查 WindowTag + 直接触发GA"| L3
    L4 -->|"攻击中也能强切 Sprinting"| L2
    L2 -.->|"播受击Montage但不Cancel GA"| L5
    L3 -.->|"从未更新 StateMachine::Attacking"| L2
    L5 -.->|"无InstanceId隔离的LooseTag"| L3
```

### 4 个经代码与资产实锤的核心病灶

| 病灶 | 具体代码与资产实锤 | 直接导致的体感问题 |
| :--- | :--- | :--- |
| **1. 两套大脑打架 + 假门禁 Tag** | ① 10 个 GAS Ability 无一写入 `ECharacterState::Attacking`（仅僵尸组件 `UEscapeCombatComponent.cpp:154` 写过）；<br>② 8 个 GA 拦截 `State.Debuff.Stun`，但全项目**没有任何地方添加过该 Tag**；玩家也从未向 ASC 添加 `Action.State.Dead`；<br>③ `SprintComponent.cpp:213-229` 漏查 `!bAttacking`，攻击按住 Shift 会被强行切 `Sprinting` 拉高移速并扣耐力。 | 状态互相覆盖；被迫在 6 处重复查 `StateMachineComp` 枚举黑名单；改一处漏五处。 |
| **2. 几乎无声明式互斥矩阵，硬控不取消 GA** | ① 经 `ue-mcp` 与源码核实：`BP_GA_LightCombo/Dodge/Parry/BossAttack/EnemyMelee` 的 `CancelAbilitiesWithTag` **全为空**，`BlockAbilitiesWithTag` 仅 `PowerAttack` 有 1 条；<br>② `Parry / Buff / DrinkPotion` 无 `ActivationOwnedTags` 且不阻塞 `Attacking/Dodging`，任意帧可粗暴抢占 `DefaultSlot`；<br>③ `LightCombo` 漏配 `Dodging/Rolling/Dead/Stun`，闪避非无敌帧按左键会直接打断闪避；<br>④ `StateMachineComponent` 进入受击/倒地/眩晕/死亡时**从未 `CancelAbilities`**，全靠受击 Montage 碰运气撞掉旧 GA。 | 动作间乱打断、互吞状态；无 Montage 受击时旧 GA 永不结束、残留判定盒和标签。 |
| **3. 无双门控预输入 + 窗口无隔离 + 死等 BlendOut** | ① `EscapeLightComboAbility.cpp:106-130` 窗口前按直接丢键、窗口一开立刻硬切下一段；闪避/跳跃/弹反/重击均无预输入缓冲；<br>② 所有 GA 的 `HandleMontageBlendOut` 为空，死等 `OnCompleted` 才释放状态；<br>③ `ANS_CombatWindow` 非心跳且无 `MontageInstanceId` 隔离，残留 LooseTag 迫使 `DoJumpStart()` 遍历 `Montage->Notifies` 绕开（`EscapeGameCharacter.cpp:486`）；<br>④ 靠 **120Hz/60Hz/20Hz 轮询 Timer** + 工作线程硬改 `FAnimNode_StateMachine` 强行修补衔接。 | 吃输入、收招发粘、动作切太急或卡死；Dodge 蓝图里塞了 8×8 `RunHandoffSettings` 矩阵依然难调。 |
| **4. $O(N^2)$ 扩展成本 + 动画图层单一** | ① `UEscapeAbilitySystemComponent` 塞了 9 个专用 `Active*/Pending*` 指针；<br>② 动作配置分散在 `DA_Anim_LightCombo_Yuno`、各 GA 蓝图、C++ 硬编码路径、Character、StateMachineComp 五处；<br>③ `ABP_Final_Samurai` 仅 1 个 `DefaultSlot`（连跑动喝药 `AS_Drink_Potion_Run_Seq_Montage` 也是全身 Slot），且 `MainLocomotion` 手工连了 **26 条显式边**（7 个移动/跳状态逐一连到 `Stunned`）。 | 每加一个动作改 5~8 个文件；完全无法做“边走边举盾/边跑边喝药/霸体受击不打断”。 |

---

## 二、《艾尔登法环》状态机可移植核心设计（7 大核心机制）

《艾尔登法环》之所以能支撑 1,371 个玩家状态且手感丝滑、易扩展，核心不在“写了一张巨大的状态图”，而在于**“四层单向解耦 + 脉冲窗口 + 集中仲裁 + 通配扁平化 + 多图层并发”**。以下 7 项机制最值得直接移植到 EscapeGame：

### 1. 四层严格解耦架构（终结 6 层混战）

法环将角色运行严格拆分为 4 层，**层间只走明确的只读状态查询或事件/信箱契约，绝不跨层乱改内部态**：

```mermaid
flowchart TB
    subgraph L1["Layer 1: 输入采样 / AI 战术决策层"]
        INP["UActionRequestComponent\n(位图边沿 + 屏蔽 + 长按计时 + 双窗口预输入)"]
        AI["AI BT / StateTree\n(选招权重 + 冷却降权 + 中断反制 -> 写入同构 ActionRequest)"]
    end

    subgraph L2["Layer 2: 动作仲裁与唯一状态事实源 (对标 HKS)"]
        ARB["UCombatActionArbiterComponent\n(Passive抢占栈 > Active取消栈 + 唯一主态 MasterState)"]
        WIN["UCombatWindowComponent\n(带 MontageInstanceId 的每帧心跳窗口托管)"]
    end

    subgraph L3["Layer 3: 动作执行与多图层动画表现层 (对标 HKX)"]
        GA["精简动作执行器 (GAS Abilities / Reaction Runner)\n(通配切入 + 少量固定显式衔接)"]
        ABP["分层 AnimGraph\nFullBody Slot + UpperBody(HalfBlend) + Additive Overlay\n+ 极简 Locomotion + Inertialization"]
    end

    subgraph L4["Layer 4: 时间轴脉冲与原生战斗结算层 (对标 TAE + Native)"]
        TAE["AnimNotify / NotifyState 脉冲\n(Hitbox心跳 / 延迟扣费 / 状态效果施加 / 窗口供电)"]
        NATIVE["原生结算管线 (复用现有)\nAttackRuntimeComp + HitResolver + AttributeSet + GE Bus"]
    end

    INP --> ARB
    AI --> ARB
    WIN -->|"允许采集 / 允许取消掩码"| INP
    WIN -->|"当前开放取消位"| ARB
    ARB -->|"统一取消旧态 + 激活新态"| GA
    GA --> ABP
    ABP --> TAE
    TAE -->|"每帧心跳刷新"| WIN
    TAE --> NATIVE
    NATIVE -->|"受击包 / 破势 / 死亡轮询 / GE状态总线"| ARB
    NATIVE -->|"受击/破防/喝药中断事件"| AI
```

---

### 2. 双窗口脉冲门控位图预输入器（对标 `CSChrActionRequestModule`）

这是**改善手感、根治“吃键”与“提前硬切”的头号必移机制**。法环不用“时间戳 + 过期秒数”的脆弱队列，而是用**位图 + 双门控窗口每帧清零**：

- **位图定义**：把所有动作意图统一抽象为 `ECombatActionRequest`（如 `LightAttack / HeavyAttack / Dodge / Roll / Jump / Parry / Guard / DrinkPotion / Buff / Execution / Interact`）。
- **核心字段**：
  - `CurrentMask / PrevMask` → 自动产出 `PressedEdgeMask`（上升沿）与 `ReleasedEdgeMask`（下降沿）。
  - `SuppressMask`（防误触/防连发掩码）：每帧末尾执行 `SuppressMask &= RawInputMask`——**只要按键松开，屏蔽自动解除**，按住绝不连发。
  - `HoldDuration[Action]`：统一记录长按时长（长按重击、长按冲刺、长按防御、交互键抑制攻防全由这里驱动，彻底清空 `EscapeGameCharacterInput.cpp` 里的散装计时器）。
- **双门控预输入（核心精髓）**：
  - **`AllowLatchMask`（允许采集/锁存窗）**：在攻击/翻滚挥动中后段开启。只要 `AllowLatchMask & PressedEdgeMask` 命中，就把按键写入 `BufferedMask`（**此时不立刻打断当前动画！**）。
  - **`AllowEmitMask`（允许发射/派生取消窗）**：到达最佳衔接帧开启。只要 `AllowEmitMask & BufferedMask` 命中，就写入 `ActiveRequestMask` 交由仲裁器无缝派生。
  - **脉冲供电铁律**：`AllowLatchMask` 与 `AllowEmitMask` **每帧 Tick 末自动清零**，必须由动画窗（或中立态）每帧供电。一旦动画被受击打断，窗口下一帧自然归零，**零残留风险**。
- **延迟清栈 + 区分失败原因**：
  - 仲裁器消费请求后调用 `RequestReset()`：置 `bPendingReset = true`，**留待下一帧统一清空 `BufferedMask`**（避免同帧内上下半身/多模块竞态），且**清栈严格晚于 `HoldDuration` 累加**，绝不打断长按举盾/蓄力计时。
  - **条件性销毁缓冲**：因“精力 ≤ 0”被拒时销毁缓冲（防止回精瞬间自动乱滚）；因“尚未到落地/取消帧”被拒时保留缓冲（落地即滚）。

---

### 3. 集中式两级优先级短路仲裁栈（对标 HKS `ExecPassiveAction` & `AttackCommonFunction`）

法环把“谁能打断谁”从几十个状态里抽离出来，收拢到**唯一的仲裁函数**中，按固定序位短路截断：

1. **第一级：被动抢占栈（`EvaluatePassiveTransitions`，永远压倒任何主动请求）**
   - 任意主态每帧第 1 步先跑被动栈（命中即短路，**并由仲裁器强制取消当前所有主动动作**）：
   - `1. 处决/双人演出锁（State.Lock.Execution）` → `2. 死亡（异步轮询 HP<=0 且无延迟死亡锁）` → `3. 强制空中/倒地硬控（KnockDown / AirLargeHit）` → `4. 破势/被弹反硬直（HitBreak / BlockBreak / Stun）` → `5. 常规受击（HitReact；若持 SuperArmor 则分流至 Additive 轻晃，不打断主态！）` → `6. 离地坠落（FallStart）`。
2. **第二级：主动/取消仲裁栈（`EvaluateActiveTransitions`，按当前主态开放的取消掩码短路）**
   - 中立态（Idle/Move）开放全部掩码；动作中（Attack/Dodge/Parry 等）只检查 `ActiveCancelMask` 放行的位，按统一优先级短路：
   - `1. 处决发起（近身可执行目标）` → `2. 闪避/翻滚（Dodge/Roll）` → `3. 弹反/防御（Parry/Guard）` → `4. 喝药/Buff（半身或取消窗）` → `5. 蓄力/强化重击（PowerAttack）` → `6. 下一段轻击连段（NextCombo）` → `7. 跳跃取消（Jump）` → `8. 移动取消（MoveStart，提前解除后摇）`。
- **移植收益**：新增任何动作，**只需在仲裁优先级表里插入一行 + 配置它在哪些窗口开放什么取消位**，彻底终结 $O(N^2)$ 互改！

---

### 4. “通配切入 + 少量显式衔接”的扁平状态拓扑（对标 HKX 92.6% Wildcard）

- 法环 1,425 条边中 **92.6% 是通配入口（Wildcard）**，仅 105 条是“动画播完自动进下阶段”的显式边（如 `JumpStart → JumpLoop`、`DeathStart → DeathIdle`）。
- **对 EscapeGame 的直接改造**：
  - `ABP_Final_Samurai` 里的 `MainLocomotion` **删除 `Stunned` 及其 10 条来回连线**，只保留纯粹的基础运动状态（`Idle / MoveStart / MoveLoop / MoveStop / JumpStart / JumpLoop / Land`）。
  - 所有战斗主动动作、受击硬直、倒地、处决、死亡，全部通过**单一主态枚举（`EMasterActionState`）+ 蒙太奇槽 + 惯性化（`Inertialization`）**通配切入；
  - 仅对多段固定流程保留显式阶段推进（`KnockDown: Start → Loop → End`、`AirLargeHit: ToAir → FloorLoop → FloorEnd`、`Death: Start → DeadIdle`）。
  - **收招衔接升级**：允许动作在 `MoveCancel` 窗或 `OnBlendOut` 提前归还移动控制权（结合 `Inertialization` 节点平滑融合），不再死等 Montage 播放到 100% 末尾，彻底治好收招发粘！

---

### 5. 多图层并发表现（对标 `Master_SM` + `HalfBlend` + `Additive Overlays`）

法环手感流畅的另一大秘密是**拒绝把所有动作都塞进单线程全身状态机**，而是用 3 个并发图层：

| 图层 | UE5 AnimGraph 对应实现 | 承担的动作 | 解决的现有痛点 |
| :--- | :--- | :--- | :--- |
| **全身主干层** | `MainLocomotion` → `Slot(FullBody)` | 待机/移动/跳跃、轻重连段、翻滚/闪避、弹反、重受击/倒地/处决/死亡 | 互斥主动作，同一时刻只有 1 个主态 |
| **上下半身并发层（HalfBlend）** | `LayeredBlendPerBone(Spine_01)` → `Slot(UpperBody)` | **喝药（`DrinkPotion`）、持盾/防御、Buff、切武器、拾取** | 立刻消灭 `EscapeDrinkPotionAbility` 的 20Hz 速度轮询 Timer 和 3 套静止/走/跑重复蒙太奇！下半身继续跑 `MainLocomotion`，上半身播喝药/防御 |
| **全身并行叠加层（Additive）** | `ApplyAdditive` → `Slot(AdditiveReaction)` | **霸体/高韧性未破防轻受击（`SuperArmor`）、防御受击微晃** | 霸体挥刀挨打时仅叠加方向抖动，**零打断**当前连段 |

---

### 6. 时间轴心跳脉冲制 + 资格校验与扣费分离（对标 TAE 两阶段 & 心跳攻击槽）

- **心跳脉冲制（根治残留 Tag 与幽灵 Hitbox）**：
  - 将 `ANS_CombatWindow`、`ANS_ComboWindow`、`ANS_MeleeWeaponDetection` 全部升级为在 **`NotifyTick` 中每帧向 `UCombatWindowComponent` 发送带 `MontageInstanceId` 的心跳脉冲**；
  - `UCombatWindowComponent` 在帧末扫描：凡本帧未收到心跳、或 `MontageInstanceId` 与当前活跃动作不匹配的窗口/判定盒，**自动关闭并清除对应 Tag / 停止轨迹检测**。
  - **极大优势**：**完全兼容现有 76 个 Montage 里已经手工打好的 Notify 帧点**，只需改 Notify 的 C++ 基类实现，无需重做动画资产！
- **起手资格检查与帧事件扣费分离**：
  - 借鉴法环战技/法术/道具模型：起手仅做 `CheckEligibility`（如耐力 `> 0` 即可起手、可适度透支至下限、扣精当帧暂停自然回复）；药瓶消耗、Buff 施加、高耗技能扣费延后至动画关键帧 Notify（复用现有的 `AN_UsePotion` / `AN_ApplyBuff`），前摇被打断不白亏资源。
- **跨态保连段与防连按衰减（可选高阶手感）**：
  - 若未来引入快速道具或防反系统，可直接复用：`FComboContext` 支持 `KeepCombo` 标志跨态保留下一段；即时弹反/防御使用短期 `GameplayEffect` 阶梯（`0.20s → 0.10s → 0.067s → 失效`）防连按抖盾；连续受击 `HitStunChainCount` 逐次提前开放闪避脱出窗口，防无限连死。

---

### 7. 玩家与 AI/Boss 同构解耦 + 跨层状态效果总线（对标 `c9997` + `SpEffect` + `EMEVD`）

- **执行层完全同构**：
  - 玩家（`AEscapeGameCharacter`）、小怪（`BP_Enemy_Katana`）、Boss（`BOSS_Gate_Keeper`）共用同一套 `UActionRequestComponent` + `UCombatActionArbiterComponent` + `UCombatWindowComponent` + `UEscapeAttackRuntimeComponent`。
  - **玩家**由 Enhanced Input 写入 `ActionRequest`；**AI/Boss** 由 BehaviorTree/StateTree 的原子 Task（对标法环 `2200 CommonAttack`）写入同一个 `ActionRequest`。
  - 统一废除 `EscapeBossAttackAbility` 还在用的旧 `UAN_CombatTrace`，全部走 `AttackRuntimeComp` + 心跳检测。
- **AI 战术层与状态机解耦**：
  - 受击/破势/被弹反由 `PassiveTransition` 统一强制抢占并向 AI 发送 `Replan` 信号（类似法环 `Replanning()`），不再让各子类分别监听 `OnStateChanged` 打补丁。
  - Boss 选招引入法环的**冷却降权（而非硬禁）** + **TAE 观察窗派生（在招式后摇通过窗口 Tag 让 AI 根据玩家距离/方位无缝变招）**。
- **跨层状态总线（`GameplayEffect` + 强归属 Tag）**：
  - 明确 3 类 Tag 的唯一写手，杜绝乱写 LooseTag：
    - `MasterState.*`：仅 `UCombatActionArbiterComponent` 可写（唯一状态事实源）。
    - `Window.*`：仅 `UCombatWindowComponent` 每帧心跳维护。
    - `Status.*`（`Invincible / SuperArmor / Executable / Boss.PhaseLock / DeathDeferred`）：仅由 `UGameplayEffect` 施加与过期回收。
  - **处决与转阶段防竞态**：复刻法环玛莲妮亚范式——处决/抓投期间通过 GE 挂 `Status.DeathDeferred` 与 `Status.Boss.PhaseLock`，死亡与转阶段轮询见到锁即暂缓，处决一结束自动放行。

---

## 三、本土化取舍：哪些该改造，哪些“坚决不要照搬”？

| 艾尔登法环原版实现 | 是否照搬？ | 原因与 UE5 + GAS 本土化替代方案 |
| :--- | :---: | :--- |
| **四层解耦、双窗口脉冲预输入、两级短路仲裁、心跳窗口/攻击槽、多图层并发、AI同构请求、GE跨层锁** | **直接移植** | 核心架构灵魂，直接根治 EscapeGame 所有痛点，且与 UE5 + GAS 高度契合。 |
| **128 台嵌套 Havok 子状态机** | **坚决不搬** | Havok 时代产物，UE5 下极其难维护。UE5 用 **极简 Locomotion 状态机 + 3 组 Montage Slot + Inertialization + DataAsset 驱动动作** 表达力更强、迭代快 10 倍。 |
| **HKS (Lua) + `env(1106)` / `act(9101)` 魔法数字** | **坚决不搬** | 逆向出来的数字编号极易出错。UE5 用 **强类型 C++ `UCombatActionArbiterComponent` + `FGameplayTag` + `UDataAsset` 动作定义表**，兼顾策划可配与编译期安全。 |
| **全局可变变量 `g_r1..g_b2` 传连段** | **坚决不搬** | 易泄漏串态。改为封装在仲裁器的 `FCombatComboContext` 结构体中，随主态切换自动生命周期管理。 |
| **全角色 1:1 镜像 `Lower_SM` + `Upper_SM`（30 态镜像）** | **简化移植** | 仅在需要边走边做动作时使用 UE5 `LayeredBlendPerBone` + `UpperBody` Slot，无需复制一份 30 态的对称子机。 |
| **原生/Lua/EMEVD 四套不恒等索敌状态编号** | **坚决不搬** | 法环自身的历史坑；本项目统一使用一套强类型 `EAICombatAwarenessState` 枚举。 |

---

## 四、针对 EscapeGame 的分阶段重构路线图

为保证项目随时可编译、可跑现有测试（`EscapeGASCombatTest`）并逐步验证手感，建议分 **4 个阶段** 推进：

### Phase 0：清淤止血与建立契约基线（低风险，先消明确 Bug）
1. **彻底移除僵尸组件 `UEscapeCombatComponent`**（解除其 `OnMontageEnded` 绑定，将 `GetCurrentComboCount` 迁移到新架构），清理 `FCombatActionDefinition` 里的废弃字段。
2. **统一清理 `UEscapeAbilitySystemComponent` 中的 9 个散装 `Active*/Pending*` 指针**，规划标准 `FGameplayEventData` 或轻量上下文结构体替代。
3. **补齐玩家死亡与状态标签闭环**：绑定玩家 `OnDeathRequested`、梳理并冻结三类 Tag 归属表（`MasterState.*` / `Window.*` / `Status.*`）。

### Phase 1：落地核心中枢（Layer 1 + Layer 2，兼容旧资产）
1. 实现 **`UActionRequestComponent`**（位图边沿、防连发屏蔽、长按/双击手势统一托管、双门控预输入 `AllowLatch`/`AllowEmit`、延迟清栈）。
2. 实现 **`UCombatWindowComponent`**（心跳脉冲窗口托管，强制校验 `MontageInstanceId`，帧末自动清理）。改造现有 `ANS_CombatWindow`、`ANS_ComboWindow`、`ANS_MeleeWeaponDetection` 走心跳转发，**零资产重做兼容现有 76 个 Montage**。
3. 实现 **`UCombatActionArbiterComponent`**（唯一主态 `EMasterActionState` + 两级短路仲裁栈：`PassiveStack > ActiveCancelStack`），作为所有系统查询角色状态的唯一入口。

### Phase 2：收编主动动作与被动受击，打通动作衔接闭环
1. **将 `UStateMachineComponent` 收编为被动反应执行层（`UCombatReactionComponent` 或重构原组件）**：保留四向受击/破势/倒地/空中大受击/被弹反配置资产兼容性，但进入任何受击/硬控/死亡时**必须经 Arbiter 强制取消所有活跃 GAS Ability**。
2. **收编全部玩家主动 GA**（LightCombo / PowerAttack / Dodge / Roll / AirAttack / Parry / Buff / DrinkPotion / Execution）：
   - 由 Arbiter 按优先级和取消窗统一激活/打断，彻底消除 GA 内部手写硬编码互取消；
   - 统一接入 `AllowLatch`（连段/闪避/重击预输入）与 `AllowEmit` / `OnBlendOut` 提前衔接；
   - 将散落 5 处的动作配置逐步收拢到统一的数据资产（`UCombatActionSetDataAsset`）；
   - `SprintComponent` 改为只读 Arbiter 状态（禁止攻击/受击中切冲刺，不再直接写 `StateMachine->SetState`）。

### Phase 3：AnimBP 多图层并发与移除轮询 Hack（可结合 `ue-mcp` 协同改造）
1. **重构 `ABP_Final_Samurai`**：
   - `MainLocomotion` 移除 `Stunned` 及 10 条冗余连线；
   - 搭建三层槽位管线：`MainLocomotion` → `FullBody Slot` → `LayeredBlendPerBone(UpperBody Slot)` → `AdditiveReaction Slot` → `Inertialization` → `IK / KawaiiPhysics`。
2. **升级半身并发与平滑过渡**：
   - 喝药、Buff、防御切换至 `UpperBody` Slot，删除 `EscapeDrinkPotionAbility` 的 20Hz 速度轮询 Timer；
   - 用窗口 + `MoveCancel` + `Inertialization`（或标准化 SyncMarker/DistanceMatching）取代 `EscapeDodgeAbility` 的 120Hz Timer + 8×8 相位硬编表和工作线程篡改 `FAnimNode_StateMachine`。

### Phase 4：AI / Boss 同构化与高阶战斗闭环
1. **统一 Boss 与小怪执行管线**：将 `BOSS_Gate_Keeper` 从旧 `UAN_CombatTrace` 迁至 `UEscapeAttackRuntimeComponent` + `UCombatActionArbiterComponent`，AI BT/StateTree 统一通过 `ActionRequest` 驱动动作。
2. **接入受击/破势 `Replan`、冷却降权选招与转阶段锁**：处决与转阶段引入 `Status.Boss.PhaseLock` 与 `Status.DeathDeferred` GE，杜绝处决卡死转阶段或异步死亡竞态。
3. **补齐自动化测试**：更新并扩展 `EscapeGASCombatTest`，覆盖预输入缓冲、双窗口取消、被动抢占取消主动 GA、心跳防残留、连击脱出与双人处决锁。

---

## 五、拍板决策与落地验证记录（2026-11-27）

1. **已拍板并实施的核心方案**：
   - **架构边界（方案 A）**：保留 GAS `AttributeSet` / `GameplayEffect` / `ExecutionCalculation` 与现有 `UEscapeGameplayAbility` 子类；收缴各 GA 内部互取消权，统一由 [`UCombatActionArbiterComponent`](../../../Source/EscapeGame/Combat/FSM/CombatActionArbiterComponent.h) 作为唯一主态 `EMasterCombatState` 与 `State.Master.*` 事实源进行两级优先级短路仲裁（`Level 1 被动抢占 > Level 2 主动请求`）。
   - **输入与手势体系（魂系独立分键 + L2 架势模型）**：移除旧 `0.3s` 长按左键重击与 `0.28s` 双击 Alt 闪避阻滞，改为 `R1`（`IA_Attack` 轻击）、`R2`（`IA_PowerAttack` 独立重击）、`L2`（`IA_Stance` 按住架势，派生强化 R1/R2）、`L1`（`IA_Parry` 弹反）、即时闪避（`IA_Dodge`）与 `Interact` 长按抑制保护。
   - **落地范围**：已完成 **Phase 0（遗留清理/Tag 冻结/弹反防自断）、Phase 1（4 层 FSM 与心跳脉冲窗口）、Phase 2（主动 GA/被动反应/冲刺收编）、Phase 4（AI/Boss 同构请求、转阶段锁 `State.Lock.PhaseTransition` 与延迟死亡锁 `State.Lock.DeathDeferred`、FSM 自动化测试）**；**Phase 3** 中的 `ABP_Final_Samurai` 多层 Slot 重构为避免破坏现有 22 个 `KawaiiPhysics` 与 IK/FootPlacement 节点而延后，当前通过 `UStateMachineComponent::SyncMirrorStateFromArbiter` 保持零警告兼容驱动。
2. **UE 5.7 资产改动（经 `ue-mcp` 修改并显式保存）**：
   - `/Game/Input/Actions/IA_PowerAttack`：清除旧 `InputTriggerHold(0.3s)`（`triggerCount=0`）。
   - `/Game/Input/Actions/IA_Stance`：新建布尔输入动作（`ValueType=Boolean`，`triggerCount=0`）。
   - `/Game/Input/Actions/IA_InteractCharacter`：清除 `InputTriggerPressed` + `InputTriggerReleased`，避免按住交互键第 2 帧误发 `Completed`。
   - `/Game/Input/IMC_Default`：补充 `IA_PowerAttack`（`ThumbMouseButton2` / `Gamepad_RightTrigger` / `C`）与 `IA_Stance`（`ThumbMouseButton` / `Gamepad_LeftTrigger` / `Q`），映射总数 30 条。
   - `/Game/ThirdPerson/Blueprints/BP_Yuno`：绑定 `HeavyAttackAction=IA_PowerAttack`、`StanceAction=IA_Stance`（`StanceAbilityClass=EscapeStanceAbility`，继承原生 `ActionRequestComp` / `CombatWindowComp` / `CombatArbiterComp`）。
   - `/Game/ThirdPerson/Blueprints/Abilities/BP_GA_PowerAttack_Yuno`：`bRequirePowerAttackReadyTag=False`（保留 `PowerAttackMontage` 与 `bRequireLockedTarget=False`）。
3. **验证结果（仅陈述本轮实测输出）**：
   - **冷编译**：`powershell -ExecutionPolicy Bypass -File "Tools/build/Build-Cold.ps1"` 退出码 `0`（最新增量冷编译 `31.62s`；首轮全量冷编译 `87.34s`）。
   - **无头自动化测试**：`EscapeGame.GAS+EscapeGame.CombatEncounter+EscapeGame.Combat.FSM+EscapeGame.Dialogue` 共 `42/42` 全部通过（`0` 失败），含 [`EscapeActionFSMTest.cpp`](../../../Source/EscapeGame/Tests/EscapeActionFSMTest.cpp) 的 6 项 FSM 用例（新增 `NonCombatClosureAndRespawn` 与 `ExplorationCombatModeAndFreeSprint`）。
   - **蓝图与输入校验**：`blueprint.compile_all`（9 个目标蓝图/AnimBP 全部编译成功，`0` 失败、`0` 警告）、`blueprint.validate`（9/9 `valid=true`、`errorCount=0`、`warningCount=0`，含 `BP_Yuno` 与 `BP_ThirdPersonCharacter`）、`gameplay.validate_input` 对 `IMC_Default` 返回 `valid=true, errorCount=0`（29 条映射，仅余 `IA_Move` 4 条既有的轴宽警告）。
   - **待完成边界**：游戏内 PIE 实机手感、L2 架势动画装配、Boss 三阶段与处决完整实战仍需在编辑器 PIE 中独立验收。

### 补充落地：非战斗 ↔ 战斗闭环、探索/交战双模式与第一人称退役（2026-11-27 晚）
1. **战斗 FSM 边缘闭合**：
   - `AirLargeHitChain`（[StateMachineComponent.cpp](../../../Source/EscapeGame/Character/Components/StateMachineComponent.cpp)）：空中大受击 `ToAir → FloorLoop → FloorEnd` 改由动画链自身持有 `HitReact` 生命周期，不再被固定秒数 `TimerHandle_HitReaction` 提前打断；`FloorEnd` 播完及异常停止时同步回归中立态，`ClearHitReaction()` 闪避脱出时同步清链。
   - `Execution` 自愈与复活重置（[CombatActionArbiterComponent.cpp](../../../Source/EscapeGame/Combat/FSM/CombatActionArbiterComponent.cpp)）：失锁异常退出的处决不再永久挂在 `Execution`，可经 `SyncNeutralLocomotionState()` 自愈；新增 `ResetForRespawn()` 统一重置 `Dead` 终态锁、属性、Buff/状态机计时器与武器挂点。
2. **非战斗 ↔ 战斗闭环（`Crouching` / `Interacting` / `Dialogue & UI`）**：
   - 新增 `EMasterCombatState::Crouching` (`State.Master.Crouching`) 与 `Interacting` (`State.Master.Interacting`)；下蹲经 `CanCrouch()` 仲裁校验，出招/架势/弹反/冲刺/跳跃/受击调用 `EnsureStandingFromCrouch()` 同步退蹲（`Character->UnCrouch()` + `Movement->UnCrouch(false)`）。
   - `TryInteract()` 与 `BeginInteractionState(0.2s)` 禁止攻击/受击/死亡态发起世界交互，交互保护窗内拦截攻防连击只保留急闪脱出。
   - [DialogueQuestSubsystem.cpp](../../../Source/EscapeGame/Dialogue/DialogueQuestSubsystem.cpp) 在 `StartConversation` 拦截交战警戒态普通对话与出招/硬控中的全部对话；[EscapeGamePlayerController.cpp](../../../Source/EscapeGame/Character/EscapeGamePlayerController.cpp) 门控背包/日志/属性菜单打开时机，并在被动受击/死亡或进入交战时自动关闭阻塞 UI 与日常对话。
3. **探索脱战态 ↔ 交战警戒态（`EExplorationCombatMode`）**：
   - 新增 `State.CombatMode.OutOfCombat` 与 `State.CombatMode.InCombat`；攻击/架势/弹反/处决/锁定/受击/遭遇战（`CombatEncounterDirector::SyncPlayerEncounterCombatThreat`）自动切入 `InCombat`，无战斗锁与威胁持续 `OutOfCombatDelaySeconds`（默认 `6.0s`）后自动回落 `OutOfCombat`。
   - `OutOfCombat` 下 `USprintComponent` 开启跑图冲刺免耗耐力（`bFreeSprintOutOfCombat = true`），且 `AEscapeGameCharacter` 按 `UWeaponDefinition::SheathedWeaponSocketName` 自动收刀挂鞘、入战拔刀持握。
4. **第一人称相机退役**：
   - `AEscapeGameCharacter` 不再创建 `FirstPersonCameraComponent` 子对象并在 `BeginPlay` 清理旧资产残留实例，`IsUsingFirstPersonCamera()` 恒返回 `false`，`EscapeGameCharacterInput` 解除 `ToggleCameraAction` 绑定；已从 `IMC_Default` 移除 `IA_ToggleCameraMode` (`V`) 并清空 `BP_Yuno` 与 `BP_ThirdPersonCharacter` 的 `ToggleCameraAction` 并显式保存。
