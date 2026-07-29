# 统一角色属性组件迁移 Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** 将生命、体力与五项基础战斗属性收束为 `UAttributeComponent` 的唯一数据源，同时不改变现有 HUD 外观、冲刺表现、体力道具行为或伤害结算。

**Architecture:** `UAttributeComponent` 保存和约束所有角色数值，并分别广播生命、体力与战斗属性变化。`USprintComponent` 仅处理冲刺规则和速度，通过属性组件读写体力；它暂时转发原有体力接口和委托，保护现有 HUD、物品和战斗调用点。伤害公式与属性面板在本计划之外。

**Tech Stack:** Unreal Engine 5.7、C++、UActorComponent、UMG 动态多播委托、UE Automation Test。

---

> 本项目协作规则覆盖上方通用提示：这是核心系统迁移，代码由开发者实现；Agent 只做设计 review、局部纠错和在获得明确授权后进行局部实现。不要委派子 Agent，不自动提交，不由 Agent 编译、运行 Automation Test 或启动 PIE。

## 文件与职责映射

| 文件 | 本计划中的职责 |
| --- | --- |
| `Character/Components/AttributeComponent.h` | 声明唯一属性源、数值字段、共享的体力委托类型与受约束接口。 |
| `Character/Components/AttributeComponent.cpp` | 实现 Clamp、实际变更检测、委托广播和只读查询。 |
| `Character/Components/SprintComponent.h` | 移除体力数据所有权；声明属性组件缓存、兼容查询/转发与生命周期函数。 |
| `Character/Components/SprintComponent.cpp` | 将冲刺 Tick 改为经属性组件读写体力，并转发体力事件。 |
| `Combat/EscapeCombatComponent.cpp` | 把仅为日志读取的 `SprintComp->MaxStamina` 改为 Sprint 查询接口。 |
| `UI/GameHUDWidget.cpp` | 保持左上角 UMG 不变，仅把最大体力读取改为 Sprint 查询接口。 |
| `Tests/AttributeComponentTest.cpp` | 新建纯属性组件 Automation Test，覆盖 Clamp、百分比与战斗属性范围。 |
| `Docs/DevelopmentLogs/2026-07-26.md` | 在人工验证完成后记录真实验证结果；未验证前不得写“已通过”。 |

## 固定接口契约

先固定名称，后续任务不得引入同义的第二套 API：

```text
UAttributeComponent
  ApplyHealthChange(float Delta)
  ApplyMaxHealthChange(float Delta)
  ApplyStaminaChange(float Delta)
  ApplyMaxStaminaChange(float Delta)
  GetCurrentHealthPercent() const
  GetCurrentStamina() const
  GetMaxStamina() const
  GetCurrentStaminaPercent() const
  SetAttack(float NewValue) / GetAttack() const
  SetCritChance(float NewValue) / GetCritChance() const
  SetCritDamage(float NewValue) / GetCritDamage() const
  SetDefense(float NewValue) / GetDefense() const
  SetDamageReductionRate(float NewValue) / GetDamageReductionRate() const

USprintComponent compatibility boundary
  GetCurrentStamina() const
  GetMaxStamina() const
  GetCurrentStaminaPercent() const
  StaminaChange(float Delta)
  ApplyMaxChange(float Delta)
```

数值约束：`MaxHealth`、`MaxStamina`、`Attack`、`Defense`、`CritDamage` 均不小于 `0`；`CritChance`、`DamageReductionRate` 均在 `[0, 1]`；当前生命/体力均在各自 `[0, Max]` 区间内。`CritDamage = 1.5` 表示暴击总倍率 150%，但本计划不使用它计算伤害。

## Task 1：迁移前的资产配置记录

**Files:**

- 检查：`Content/ThirdPerson/Blueprints/BP_ThirdPersonCharacter.uasset`（或当前实际使用的玩家角色 Blueprint）
- 后续修改：同一 Blueprint 的 `AttributeComp` 默认值；不在本任务中修改 UMG Widget 资产。

- [ ] **Step 1：记录当前 Sprint 配置**

在 UE 编辑器中打开实际运行的玩家 Character Blueprint，选中 `SprintComp`，记录 `MaxStamina`、`StaminaConsumeRate`、`StaminaRegenRate`、`MaxStaminaRegenDelay`、`WalkSpeed`、`SprintSpeed`、`SpeedInterpRate` 的实际值。

验收：记录表中明确写出 `MaxStamina`；若值为默认 `100`，同样记录 `100`，不能根据 C++ 默认值猜测。

- [ ] **Step 2：确认 Blueprint 运行入口**

确认该 Blueprint 确实继承 `AEscapeGameCharacter`，并且其 `AttributeComp` 与 `SprintComp` 都存在。若实际 Player Character 不是 `BP_ThirdPersonCharacter`，在开发日志中记录实际资产路径，再继续后续步骤。

验收：后续要配置 `AttributeComp.MaxStamina` 的资产路径已确定。

## Task 2：先写属性组件的失败测试

**Files:**

- Create: `Tests/AttributeComponentTest.cpp`
- Read: `Tests/DialogueQuestSubsystemTest.cpp:1-45`
- Read: `Character/Components/AttributeComponent.h`

- [ ] **Step 1：创建生命/体力 Clamp 测试**

按现有 `IMPLEMENT_SIMPLE_AUTOMATION_TEST` 样式创建 `EscapeGame.Attributes.Resources.ClampAndPercent`。测试实例通过 `NewObject<UAttributeComponent>()` 创建，不依赖 World、Pawn 或 PIE；设置 `MaxStamina=100`、`CurrentStamina=90` 后调用 `ApplyStaminaChange(25)`，断言当前体力为 `100`；再调用 `ApplyStaminaChange(-130)`，断言为 `0`；将最大体力减到 `0` 后断言百分比为 `0`。

必须包含的断言语义：

```text
超过最大体力时被 Clamp 到最大值
低于零时被 Clamp 到零
最大体力为零时百分比安全返回零
```

- [ ] **Step 2：创建战斗属性 Clamp 测试**

创建 `EscapeGame.Attributes.CombatStats.Clamp`。依次传入 `SetAttack(-1)`、`SetDefense(-1)`、`SetCritDamage(-1)`、`SetCritChance(2)`、`SetDamageReductionRate(-0.5)`，断言 getter 分别返回 `0`、`0`、`0`、`1`、`0`。

必须使用属性组件公开 setter/getter；测试不得直接写入字段后声称已验证接口约束。

- [ ] **Step 3：由开发者运行新增测试，确认当前失败**

在 Unreal Automation 面板筛选 `EscapeGame.Attributes` 并运行。此时预期编译失败或测试无法发现，因为体力/战斗属性接口尚不存在；记录第一个完整错误。Agent 不运行该步骤。

## Task 3：实现 `UAttributeComponent` 的统一数据源

**Files:**

- Modify: `Character/Components/AttributeComponent.h:9-46`
- Modify: `Character/Components/AttributeComponent.cpp:7-59`
- Test: `Tests/AttributeComponentTest.cpp`

- [ ] **Step 1：声明体力与战斗属性字段**

在 `UAttributeComponent` 中保留已有 `CurrentHealth` / `MaxHealth`，增加 `CurrentStamina`、`MaxStamina`、`Attack`、`CritChance`、`CritDamage`、`Defense`、`DamageReductionRate`。所有字段属于 `Attributes` 分类；体力和战斗属性都不放入 `AEscapeGameCharacter` 或 `USprintComponent`。

默认值规则：保持生命/体力默认最大值 `100`，当前值 `100`；`Attack`、`CritChance`、`Defense`、`DamageReductionRate` 默认 `0`；`CritDamage` 默认 `1.5`。这些默认值只影响未来显示，不在本切片影响伤害。

- [ ] **Step 2：迁移共享委托类型并声明接口**

保留 `FOnHealthChanged` / `OnHealthChanged` 不改签名。将现有的 `FOnStaminaChanged(float CurrentStamina, float MaxStamina)` **从** `SprintComponent.h` **迁移到** `AttributeComponent.h`，名称和签名都不改变；这个类型只能定义一次。`SprintComponent.h` 随后包含 Attribute 头文件并复用该类型，不能再次声明同名委托。

新增：

```text
FOnCombatAttributesChanged()
OnStaminaChanged
OnCombatAttributesChanged
```

按“固定接口契约”逐个声明生命、体力、最大值和五项战斗属性的 setter/getter。Setter 应为可调用接口，getter 必须是只读接口；不要暴露一个可由任意调用方直接写入、且不会广播的第二入口。

- [ ] **Step 3：实现资源数值规范化与事件条件**

在 `BeginPlay` 先规范化最大值，再规范化当前值。实现中遵守以下流程：

```text
输入 Delta 或 NewValue
  -> 计算受约束的新值
  -> 与旧值做 FMath::IsNearlyEqual 比较
  -> 未变化：直接返回，不广播
  -> 已变化：写入字段，广播对应事件
```

`ApplyMaxHealthChange` 与 `ApplyMaxStaminaChange` 在最大值实际变化时必须广播，即使当前值恰好无需 Clamp；最大值减少导致当前值越界时，同一次操作仍只广播一次对应资源事件。

- [ ] **Step 4：实现战斗属性约束**

各 setter 的规则必须与契约一致：攻击、防御、暴伤取 `Max(0, NewValue)`；暴击率和通用减伤取 `Clamp(NewValue, 0, 1)`。任意一个战斗属性实际变更后只广播 `OnCombatAttributesChanged`，不广播生命或体力事件。

- [ ] **Step 5：由开发者再次运行 Task 2 的测试**

预期：两个 `EscapeGame.Attributes.*` 测试通过。若失败，先修复失败断言涉及的单个约束，不开始迁移 Sprint。Agent 不运行测试。

## Task 4：将 `USprintComponent` 变为体力规则与兼容适配层

**Files:**

- Modify: `Character/Components/SprintComponent.h:9-122`
- Modify: `Character/Components/SprintComponent.cpp:4-256`
- Read: `Character/Components/AttributeComponent.h`

- [ ] **Step 1：移除 Sprint 的体力数据所有权**

删除 `USprintComponent::CurrentStamina` 和 `USprintComponent::MaxStamina` 字段，禁止替换为另一个缓存数值。删除 Sprint 头文件中旧的 `DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnStaminaChanged, ...)`，改为包含 Attribute 头文件并复用其中唯一的 `FOnStaminaChanged` 定义。增加非公开的 `UAttributeComponent` 缓存指针，以及一个接收 `(CurrentStamina, MaxStamina)` 的体力事件转发回调。

为支持解绑，声明 `EndPlay(EEndPlayReason::Type)` override。缓存引用必须由 `UPROPERTY()` 持有，防止 GC 语义不清。

- [ ] **Step 2：在 BeginPlay 建立唯一体力来源**

在现有 Owner、Movement 和 StateMachine 缓存后，从 Owner 查找 `UAttributeComponent`。缺失时输出包含 Owner 名称的 Warning，并使后续体力相关函数安全返回；不得在 Sprint 中临时 `NewObject` 一个属性组件。

Attribute 有效时：绑定它的 `OnStaminaChanged` 到 Sprint 转发回调；不再把体力重设为最大值。这样游戏开始时保留 Attribute 配置的 `CurrentStamina`，不会覆盖它。

- [ ] **Step 3：把 Tick 中的所有读写改为属性访问**

替换原 `SprintComponent.cpp:119-191` 中每一处 `CurrentStamina` / `MaxStamina` 的读取和写入。严格保持现有冲刺门槛：耗尽阈值 `<= 0`、脱离耗尽阈值 `> 10`、冲刺消耗率、恢复延迟、恢复率、速度平滑和状态机切换均不改变。

Tick 的体力更新只调用一次 `ApplyStaminaChange`：冲刺传入负消耗，恢复传入正恢复；不在 Tick 末尾自行 Clamp 或手动广播。是否需要刷新 UI 由 Attribute 组件的“实际变化才广播”规则决定。

- [ ] **Step 4：实现兼容查询与修改接口**

保留 `GetCurrentStamina`、`GetCurrentStaminaPercent`、`StaminaChange`、`ApplyMaxChange` 的名称和 Blueprint 暴露；它们分别转发到 Attribute 的对应查询/修改接口。新增 `GetMaxStamina()`，供不应再直接访问字段的消费者读取。

当 Attribute 缺失时：查询函数返回 `0`；修改函数输出 Warning 后返回；不得广播伪造的数值事件。

- [ ] **Step 5：实现事件转发与解绑**

Sprint 的体力回调只做一件事：若 `OnStaminaChanged` 已绑定，原样广播收到的 `(Current, Max)`。在 `EndPlay` 中对 Attribute 的委托执行 `RemoveDynamic`，再调用 `Super::EndPlay`。不修改 `UGameHUDWidget` 的 WidgetTree、控件名称或显示格式。

- [ ] **Step 6：由开发者编译并修复第一个完整错误**

预期最先出现的编译错误通常来自仍直接访问 `SprintComp->MaxStamina` 的消费者。按编译器报告的第一个完整错误定位；不要在尚未完成的错误列表上同时做猜测性修改。Agent 不编译。

## Task 5：更新受保护的消费者调用点

**Files:**

- Modify: `Combat/EscapeCombatComponent.cpp:102-115`
- Modify: `UI/GameHUDWidget.cpp:41-47`
- Read only: `Inventory/Items/ItemAction_RestoreStamina.cpp:15-25`
- Read only: `Inventory/Items/ItemAction_EnhanceStamina.cpp:15-25`

- [ ] **Step 1：修正 Combat 的最大体力日志读取**

将 `Combat/EscapeCombatComponent.cpp:106` 的直接字段读取替换为 `SprintComp->GetMaxStamina()`。保留当前动作体力门槛 `10.0f`、失败原因和日志字段；本任务不把战斗改为直接依赖 Attribute，也不引入伤害公式。

- [ ] **Step 2：修正 HUD 的最大体力初始化读取**

将 `GameHUDWidget.cpp:44-46` 的 `NewSprintComponent->MaxStamina` 改为一次 `NewSprintComponent->GetMaxStamina()` 查询，再用该局部值计算初始体力和调用 `OnStaminaUpdate`。不要修改 `WBP_HUD`、`HealthProgressBar`、`StaminaProgressBar`、文本格式或委托绑定对象。

- [ ] **Step 3：保持体力物品调用路径不变**

确认 `ItemAction_RestoreStamina` 仍调用 `SprintComp->StaminaChange`，`ItemAction_EnhanceStamina` 仍调用 `SprintComp->ApplyMaxChange`。这是刻意保留的兼容边界，不要在本切片把两种道具改成直接查 Attribute。

- [ ] **Step 4：由开发者重新编译**

预期：所有 `MaxStamina` 的直接读取已通过查询函数替代，且没有残余 `USprintComponent::CurrentStamina` / `USprintComponent::MaxStamina` 符号。若有错误，先处理第一个完整错误；Agent 不编译。

## Task 6：迁移 Blueprint 默认值并做人工回归

**Files:**

- Modify: 实际玩家 Character Blueprint 的 `AttributeComp` 默认属性
- Do not modify: `Content/UI/WBP_HUD.uasset`
- Update after verification: `Docs/DevelopmentLogs/2026-07-26.md`

- [ ] **Step 1：迁移记录的最大体力配置**

把 Task 1 记录的 `SprintComp.MaxStamina` 填入 `AttributeComp.MaxStamina`。将 `CurrentStamina` 设为与最大体力一致，除非项目明确需要角色开局非满体力。将 Attack、CritChance、CritDamage、Defense、DamageReductionRate 设为已确认的初始值；这些值目前不应改变伤害结果。

- [ ] **Step 2：验证 HUD 与资源初始值**

由开发者启动 PIE，确认左上角仍只显示生命和体力，初始值与 AttributeComp 配置一致。确认没有新增属性面板、没有 HUD 布局变化、没有缺失 BindWidget 日志。Agent 不启动 PIE。

- [ ] **Step 3：验证冲刺闭环**

在 PIE 中持续冲刺至体力耗尽，确认体力递减、耗尽后无法继续冲刺、速度与状态退回逻辑保持原行为。松开冲刺并等待恢复，确认恢复延迟、恢复速率、HUD 刷新和体力超过 `10` 后可再次冲刺的行为都未改变。

- [ ] **Step 4：验证体力道具闭环**

使用恢复体力道具和增加最大体力道具。确认前者不会突破最大值，后者增加最大体力且当前体力保持在合法区间，左上角文本/进度条与实际值同步。道具不应修改攻击、暴击、爆伤、防御或减伤。

- [ ] **Step 5：验证新字段只存储不结算**

在 Character Blueprint 中修改 Attack、CritChance、CritDamage、Defense、DamageReductionRate，再进行一次当前已有攻击和受击流程。确认属性可配置且不存在错误日志；确认伤害结果仍未因为这些字段被读取而变化。

- [ ] **Step 6：如实回填开发日志**

只有在步骤 2-5 全部由开发者执行后，才在 `Docs/DevelopmentLogs/2026-07-26.md` 追加：修改文件、实际验证结果、首个编译错误（若有）及修复结果。若尚未验证，日志必须写“待开发者验证”，不能写“已通过”。

## 完成定义

- `UAttributeComponent` 是生命、体力和五项战斗属性的唯一数值来源。
- `USprintComponent` 不保存当前/最大体力，只负责规则和兼容转发。
- 现有 HUD 的 UMG 资产与显示内容不变，仍由 Sprint 兼容委托刷新体力。
- 冲刺、体力恢复、最大体力道具、战斗体力门槛保持当前行为。
- 攻击、暴击、爆伤、防御、通用减伤可以配置与读取，但不参与伤害结算。
- 没有实现属性面板、背包 UI 或伤害公式。

## 明确不在本计划中的后续工作

1. 单独设计最终伤害、暴击、防御和减伤的结算接口与测试。
2. 基于 `UAttributeComponent` 的委托设计 `WBP_CharacterAttributes`。
3. 重构 `WBP_InventoryMenu` / `WBP_InventorySlot` 的动态背包视觉与模板装配。
