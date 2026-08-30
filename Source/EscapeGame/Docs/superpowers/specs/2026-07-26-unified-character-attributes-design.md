# 统一角色属性组件迁移设计

日期：2026-07-26  
状态：设计已确认，尚未实现。

## 1. 目标与范围

本设计把玩家角色的生命、体力和基础战斗数值收束为一个唯一数据源，同时保持现有冲刺、HUD、体力道具和战斗门槛的可用行为。

本轮第一个小切片只处理“数据归属迁移”。它不创建属性面板，不修改左上角 HUD 的 UMG 资产，不修改背包 UI，不实现伤害结算公式，也不改变武器、敌人或物品的伤害效果。

完成后，`UAttributeComponent` 是下列数值的唯一权威来源：

| 数值 | 类型 | 说明 |
| --- | --- | --- |
| `CurrentHealth` | `float` | 当前生命，范围为 `[0, MaxHealth]`。 |
| `MaxHealth` | `float` | 最大生命，最小为 `0`。 |
| `CurrentStamina` | `float` | 当前体力，范围为 `[0, MaxStamina]`。 |
| `MaxStamina` | `float` | 最大体力，最小为 `0`。 |
| `Attack` | `float` | 非负基础攻击；本切片不参与伤害计算。 |
| `CritChance` | `float` | 暴击概率，范围 `[0, 1]`。 |
| `CritDamage` | `float` | 暴击后的总伤害倍率；`1.5` 代表 150% 伤害。最小为 `0`。 |
| `Defense` | `float` | 非负防御；本切片不参与伤害计算。 |
| `DamageReductionRate` | `float` | 通用最终伤害减免，范围 `[0, 1]`；不预先区分伤害类型。 |

## 2. 当前状态与迁移动机

当前生命已经存放在 `UAttributeComponent`；体力却存放在 `USprintComponent`。后者同时负责：冲刺输入状态、移动速度平滑、体力消耗与恢复、耗尽状态、体力变化广播。

当前体力引用点包括：

- `USprintComponent` 内部的 Tick、恢复、消耗、最大值修改和广播。
- `UGameHUDWidget` 对 `USprintComponent::OnStaminaChanged`、查询函数及 `MaxStamina` 的订阅。
- `UEscapeCombatComponent` 对当前体力与最大体力的战斗门槛读取。
- `UItemAction_RestoreStamina` 与 `UItemAction_EnhanceStamina` 对 Sprint 的体力修改调用。

因此不能只把同名字段复制到属性组件：复制会形成两份可变状态，HUD、冲刺、道具和未来属性面板可能读取不同数值。迁移必须保证任意时刻只有一份体力真值。

## 3. 目标架构与职责

```text
AEscapeGameCharacter
  ├─ UAttributeComponent
  │    角色全部数值的唯一数据源。
  │    负责数值合法化、Clamp、变更通知和只读查询。
  │
  └─ USprintComponent
       只负责冲刺规则：输入请求、可否冲刺判断、移动速度、
       每秒消耗/恢复计算、耗尽锁与恢复延迟。
       通过 UAttributeComponent 读写体力，不保存 Current/MaxStamina。
```

`AEscapeGameCharacter` 仍然聚合两个组件，但不新增重复的数值字段。角色“拥有属性”指角色拥有属性组件，而不是将同一数值散落在 Character、Sprint 和 Widget 中。

### 3.1 UAttributeComponent 的职责

- 保存全部表中列出的属性。
- 初始化时将当前生命和当前体力规范化到各自最大值范围内。
- 通过明确接口修改生命、体力、最大值和战斗属性。
- 每次实际数值变化后广播对应委托。
- 不判断冲刺条件、不设置移动速度、不播放 UI、不计算最终伤害。

### 3.2 USprintComponent 的职责

- 保留 `bSprintRequested`、`bIsActurallySprinting`、`bStaminaDrained`、恢复延迟、速度配置和 Buff 倍率。
- 从 `UAttributeComponent` 查询当前/最大体力，判断是否耗尽、是否可冲刺。
- 通过属性组件的体力修改接口进行每帧消耗、自然恢复和道具恢复。
- 不再拥有 `CurrentStamina` 或 `MaxStamina` 字段，不直接成为体力数值的权威来源。
- 在过渡期保留现有公开查询/修改函数与 `OnStaminaChanged`，内部转发到属性组件，以保持现有调用方不变。

### 3.3 UI 与战斗的职责

- 本切片不改 `WBP_HUD` 和 `UGameHUDWidget` 的显示结构；左上角仍只显示生命与体力。
- `UGameHUDWidget` 可以继续监听 `USprintComponent::OnStaminaChanged`。Sprint 的转发确保该委托仍从唯一体力数据源产生。
- 属性面板在后续 UI 小切片中直接读取 `UAttributeComponent`，不从 Character、Sprint 或 Inventory 复制数值。
- `UEscapeCombatComponent` 本切片继续经由 `USprintComponent` 获取体力。后续可在独立接口重构中改为直接查询属性组件。
- 攻击、暴击、爆伤、防御和减伤本切片只保存和暴露；任何伤害公式、暴击随机和防御/减伤顺序均明确延后。

## 4. 接口草图

以下是实现边界，不是本轮要直接粘贴的完整代码。

### 4.1 生命与体力接口

`UAttributeComponent` 需要提供：

- `ApplyHealthChange(Delta)`：将 `CurrentHealth + Delta` Clamp 到 `[0, MaxHealth]`，沿用 `OnHealthChanged(CurrentHealth, MaxHealth)`。
- `ApplyStaminaChange(Delta)`：将 `CurrentStamina + Delta` Clamp 到 `[0, MaxStamina]`，广播 `OnStaminaChanged(CurrentStamina, MaxStamina)`。
- `ApplyMaxHealthChange(Delta)`：修改最大生命并保证当前生命合法，然后广播生命事件。
- `ApplyMaxStaminaChange(Delta)`：修改最大体力并保证当前体力合法，然后广播体力事件。
- `GetCurrentHealthPercent()`、`GetCurrentStamina()`、`GetCurrentStaminaPercent()`：只读查询，不产生广播。

最大值变小而当前值超出上限时，当前值必须同步 Clamp。最大值增加不自动回复当前值；若未来需要“升级时完全回复”，应由调用方在修改最大值后显式调用回复接口，避免隐式规则。

### 4.2 战斗属性接口

`UAttributeComponent` 需要为 `Attack`、`CritChance`、`CritDamage`、`Defense`、`DamageReductionRate` 提供只读 getter 和受约束的 setter/修改入口。设计原则：

- 概率与减伤在入口处 Clamp 到 `[0, 1]`。
- 攻击与防御 Clamp 到不小于 `0`。
- 暴伤 Clamp 到不小于 `0`。
- 静态属性实际变化后广播一个独立的 `OnCombatAttributesChanged` 无参数委托，供后续属性面板和装备/Buff 系统刷新。
- 不在本切片创建“最终伤害”“是否暴击”“防御穿透”等函数，以免提前冻结未来的战斗接口。

### 4.3 Sprint 兼容适配接口

为避免一次性修改所有消费者，`USprintComponent` 暂时保留：

- `GetCurrentStamina()` 与 `GetCurrentStaminaPercent()`：转发到属性组件。
- `StaminaChange(Delta)`：转发为 `AttributeComponent->ApplyStaminaChange(Delta)`。
- `ApplyMaxChange(Delta)`：转发为 `AttributeComponent->ApplyMaxStaminaChange(Delta)`。
- `OnStaminaChanged`：由 Sprint 监听属性组件的体力事件后原样转播，供现有 HUD 使用。

适配层不得缓存第二份当前/最大体力，也不得在 Tick 中自行 Clamp 体力。它只是保持调用接口稳定的过渡边界。

## 5. 精确迁移顺序

### 步骤 0：人工记录 Blueprint 配置

在修改代码前，开发者检查玩家 Character Blueprint 上 `SprintComp.MaxStamina` 是否被改成非默认值。若有，记录该值。迁移后将其填入 `AttributeComp.MaxStamina`。这是必要的资产配置迁移，不由 C++ 猜测或自动复制。

### 步骤 1：扩展唯一数据源

只改 `UAttributeComponent`：加入当前体力、最大体力、五项战斗属性、体力事件、体力/最大体力接口及战斗属性事件。保留现有生命字段、事件和接口名称，避免生命消费者迁移。

初始化规则：BeginPlay 中把 `MaxHealth`、`MaxStamina` Clamp 到非负，把 `CurrentHealth`、`CurrentStamina` Clamp 到各自范围。组件不主动替 Widget 创建 UI。

### 步骤 2：将 Sprint 改为规则组件

`USprintComponent::BeginPlay` 缓存 Owner 的 `UAttributeComponent`；找不到时输出错误并使冲刺/体力计算安全早退。

Sprint Tick 的所有体力读写改为调用属性组件。保留已有速度、输入、状态机、恢复延迟和耗尽逻辑；本步骤不改变具体的消耗速率、恢复速率、最低恢复阈值或移动速度公式。

Sprint 绑定属性组件的体力事件，并转播为旧的 `OnStaminaChanged`。通过事件转播使 HUD 的外观和 `UGameHUDWidget` 的现有逻辑完全不变。

### 步骤 3：兼容现有消费者

不修改下列调用点的行为：

- `UItemAction_RestoreStamina` 继续调用 `SprintComp->StaminaChange`。
- `UItemAction_EnhanceStamina` 继续调用 `SprintComp->ApplyMaxChange`。
- `UEscapeCombatComponent` 继续调用 `SprintComp->GetCurrentStamina`；若它读取 `SprintComp->MaxStamina`，改为一个 Sprint 查询函数，而不是暴露第二份字段。
- `UGameHUDWidget` 继续订阅 Sprint 的兼容委托，左上角 UI 不改。

这样保证本切片验证的唯一行为变化是数据最终来自 `UAttributeComponent`；不会在同一切片混入 UI 布局或战斗数值改动。

### 步骤 4：Blueprint 配置迁移

开发者把步骤 0 记录的最大体力值填到 Character Blueprint 的 `AttributeComp.MaxStamina`。之后不再把 `MaxStamina` 暴露在 Sprint 配置中。

攻击、暴击、爆伤、防御和减伤的初始值在同一 Character Blueprint 的 `AttributeComp` 中配置。由于尚未接入公式，初始值不会改变当前战斗结果；它们只决定未来属性面板的显示和未来公式的输入。

### 步骤 5：本切片停止点

当以下条件满足时立即停止，不进入属性面板或伤害公式：

- 运行时唯一的体力真值位于 `UAttributeComponent`。
- 冲刺消耗与恢复仍工作。
- 体力恢复道具与最大体力道具仍通过兼容入口生效。
- 左上角生命/体力 HUD 显示保持原样。
- 新增五项战斗属性可在 AttributeComp 中配置和读取，但不影响伤害。

## 6. 事件与生命周期

### 6.1 事件流

```text
Sprint Tick / 体力道具
  -> UAttributeComponent::ApplyStaminaChange
  -> UAttributeComponent::OnStaminaChanged(Current, Max)
  -> USprintComponent 转播 OnStaminaChanged(Current, Max)
  -> 现有 UGameHUDWidget::OnStaminaUpdate
```

```text
未来装备、Buff 或配置修改战斗属性
  -> UAttributeComponent 的受约束修改接口
  -> OnCombatAttributesChanged
  -> 后续 WBP_CharacterAttributes 刷新
```

### 6.2 委托解绑

Sprint 转发体力事件时需要在 `EndPlay` 中从 Attribute 的委托解绑，避免组件销毁/重生后保留无效动态绑定。`UGameHUDWidget` 本轮不改；其生命周期策略应在后续 HUD 维护时单独处理。

## 7. 错误处理与边界

- Attribute 组件缺失：Sprint、道具与战斗查询必须输出一条明确日志并安全返回，不能访问空指针。
- `MaxHealth` 或 `MaxStamina` 小于零：修正为 `0`。
- 当前数值超出上限：立即 Clamp；不允许 UI 显示超量。
- 最大体力为 `0`：体力百分比返回 `0`；Sprint 不允许开始冲刺。
- 减伤/暴击率越界：入口 Clamp，不能依靠调用方遵守范围。
- 同一数值没有实际变化：不广播，避免 Tick 期间无意义 UI 刷新。
- Sprint 初始化顺序：组件在 BeginPlay 缓存 Attribute；若此时缺失不尝试创建新组件，避免产生第二数据源。

## 8. 验证责任与人工检查点

Agent 不编译、不启动 UE、不运行 PIE 或 Automation Test。开发者验证时按下列顺序手动执行：

1. 编译工程；若失败，仅处理第一个完整编译错误。
2. 打开玩家 Character Blueprint，确认 `AttributeComp` 可配置最大体力和五项新增属性，且 Sprint 不再是最大体力数据源。
3. PIE：确认左上角生命、体力的初始显示正确。
4. PIE：冲刺至耗尽，确认移动速度、停止冲刺和 HUD 体力变化保持原行为。
5. PIE：等待体力恢复，确认 HUD 与再次冲刺条件正常。
6. PIE：使用恢复体力和增加最大体力的道具，确认数值与 HUD 同步。
7. 检查攻击、暴击、爆伤、防御和减伤的配置存在，但当前伤害结果未因这些字段改变。

## 9. 非目标与后续切片

本设计故意不决定以下问题：

- 最终伤害公式、暴击判定时机、Defense 与 DamageReductionRate 的结算顺序。
- 是否支持护甲穿透、分伤害类型减伤、元素抗性、装备加成或临时 Buff 层。
- 属性面板的布局、字段排版、图标、打开方式和刷新 Widget。
- 背包动态 UI 的视觉重构。

后续建议顺序：

1. 实现并人工验证本规格的统一属性源迁移。
2. 单独设计伤害结算接口与防御/减伤/暴击公式。
3. 设计并实现新的角色属性面板 UI；它直接监听 `OnHealthChanged`、`OnStaminaChanged` 与 `OnCombatAttributesChanged`。
4. 回到动态背包 UI 的 Slot 模板重构。
