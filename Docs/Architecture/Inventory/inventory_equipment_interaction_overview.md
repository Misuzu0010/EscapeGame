# 背包、11 槽装备与世界交互/掉落架构

整理日期：2026-12-11。

本文梳理 EscapeGame 物品数据层、背包异步预留事务、11 槽装备 GAS 聚合体系，以及世界交互（拾取物、钥匙门、事务宝箱、防软锁 Boss 门、地点触发器）与敌人战利品掉落架构。

[返回架构索引](../README.md) · [UI v2 与调优台](../UI/ui_v2_and_tuner_overview.md) · [对话与任务架构](../Dialogue/dialogue_system_overview.md) · [亚坛关卡与玩法闭环](../World/altus_plateau_level_and_gameplay_loop.md)

## 1. 数据契约与职责分层

| 层次 | 核心类型 / 资产 | 职责与边界 | 源码入口 |
| --- | --- | --- | --- |
| 物品表与基类 | `FItemData`、`DT_ItemData`（15 行）、`UItemDefinition` | `FItemData::ItemType` 默认显式初始化为 `EItemType::Key`（防未初始化 `EnumProperty`）；`UItemDefinition`（`ItemLogic`）作为物品行为唯一真源 | [ItemData.h](../../../Source/EscapeGame/Inventory/ItemData.h)、[ItemDefinition.h](../../../Source/EscapeGame/Inventory/ItemDefinition.h) |
| 消耗品与增益逻辑 | `UItemAction_Healing`、`UItemAction_RestoreStamina`、`UItemAction_EnhanceStamina`、`UItemAction_Boosting` | 全部实现 `CanUse_Implementation` 准入校验与 `ApplyCommittedEffect`（通过 GAS 修改属性或启动 `USprintComponent` 定时速度 Buff），接入 `LogEscapeInventory` | [Inventory/Items](../../../Source/EscapeGame/Inventory/Items) |
| 装备与武器定义 | `UEquipmentDefinition`、`UWeaponDefinition`、`EscapeEquipmentTypes.h` | `UEquipmentDefinition` 继承 `UItemDefinition`，配置 11 槽位 `EEquipmentSlot`、`bAllowEitherRingSlot`、5 档稀有度、7 维常驻属性加成 `FEquipmentStatBonus`、`GrantedTags` 与额外常驻效果；`UWeaponDefinition` 向下兼容扩展稀有度/图标/7 维加成 | [EquipmentDefinition.h](../../../Source/EscapeGame/Equipment/EquipmentDefinition.h)、[WeaponDefinition.h](../../../Source/EscapeGame/Combat/WeaponDefinition.h) |
| 背包运行时 | `UInventoryComponent` | 持有 `TArray<FItemStack>`、堆叠/拆分/交换/标记、未预留库存查询 `GetUnreservedCountOfItem`、统一 `FGuid` 异步预留事务及装备使用路由 | [InventoryComponent.h](../../../Source/EscapeGame/Inventory/InventoryComponent.h) |
| 装备运行时 | `UEquipmentComponent`、`UEscapeEquipmentSaveGame` | 11 槽装备单一事实源、满包原位原子换装、双戒择空、每槽独立 `UEscapeEquipmentBonusEffect`、引用计数 `GrantedTags` 及软路径存档读写 | [EquipmentComponent.h](../../../Source/EscapeGame/Equipment/EquipmentComponent.h)、[EscapeEquipmentSaveGame.h](../../../Source/EscapeGame/Equipment/EscapeEquipmentSaveGame.h) |
| 战利品掉落 | `ULootTableAsset`、`UEnemyLootDropComponent` | 保底池 + 加权随机池确定性 `FRandomStream` 抽签；组件严格仅绑 `AAICharacter_1::OnEnemyDefeated` | [LootTableAsset.h](../../../Source/EscapeGame/Combat/Loot/LootTableAsset.h)、[EnemyLootDropComponent.h](../../../Source/EscapeGame/Combat/Loot/EnemyLootDropComponent.h) |
| 世界交互对象 | `UInteractComponent`、`IInteractableInterface`、`APickupData`、`AInteractDoor`、`AInteractChest`、`ABossArenaGate`、`AQuestLocationTrigger` | 统一探测、准入过滤、排序交互协议；防重复扣钥匙、防满包吞物、防 Boss 门软锁 | [Interaction 目录](../../../Source/EscapeGame/Interaction)、[Interfaces 目录](../../../Source/EscapeGame/Interfaces) |

## 2. 背包与统一异步蒙太奇预留事务

`UInventoryComponent::TryUseItem()` 按 `ItemLogic` 类型分流：
- **装备/武器**（`UEquipmentDefinition` / `UWeaponDefinition`）→ 路由至 `UEquipmentComponent::EquipFromInventorySlot(SlotIndex)`；
- **消耗品（`Consumable`）与增益物品（`BuffItem`）** → 共享同一套基于 `FGuid` 的异步预留事务，彻底解耦易变的槽位下标（`SlotIndex`）：

```text
发起使用（StartConsumableUse / StartBuffItemUse）
  ├─ 校验 GetUnreservedCountOfItem > 0（防单份物品双花）、角色非 Dead、ItemLogic->CanUse()
  ├─ 创建 FGuid 预留记录（记录 ItemID、PreferredSlotIndex、ReservationCount）
  └─ 经 ASC::StartPotionAction / StartBuffAction 激活 UEscapeDrinkPotionAbility / UEscapeBuffAbility
       ├─ 正常抵达 AN_UsePotion / AN_ApplyBuff 提交帧
       │    → 校验 MontageInstanceId 与 FGuid 预留归属
       │    → CommitConsumableUse：优先从 PreferredSlotIndex 扣减实物（槽位变动时倒序回退）
       │    → 扣减成功后调用 UItemDefinition::ApplyCommittedEffect 落地效果
       └─ 帧前被打断 / 激活失败（含 UEscapeBuffAbility::CanActivateAbility 空载荷预检）
            → CancelConsumableUse 无损释放 FGuid 预留（不丢物品、不生效）
```

同时，`AEscapeGameGameMode` 监听玩家背包的物品入包事件并自动桥接至 `UDialogueQuestSubsystem::NotifyItemCollected`，使探索拾取、宝箱获取与敌人掉落无缝驱动任务进度及倒序回溯。

## 3. 11 槽装备与 GAS 常驻加成体系

`UEquipmentComponent` 统一管理 **11 个装备槽**（`MainWeapon` + `Offhand` / `Helmet` / `Chest` / `Gloves` / `Legs` / `Boots` / `Amulet` / `RelicBelt` / `RingLeft` / `RingRight`）：

- **满包原位原子换装与双戒择空**：
  - `EquipFromInventorySlot()` 对单件装备执行背包原位互换（30/30 满包亦可无损替换并保留 `bMarked` 标记）；
  - 双戒通用饰品（`bAllowEitherRingSlot = true`）在未指定槽位时自动优先填充空戒槽；
  - `UnequipSlotToInventory()` 预检空槽，满包拒绝卸下防止丢件；
  - `CanModifyEquipment()` 在死亡、硬控或主动战斗动作态拦截穿脱。
- **主武器双向联动**：`AEscapeGameCharacter::EquipWeapon` / `UnequipWeapon` 经 `SyncMainWeaponFromCharacter()` 与 `MainWeapon` 槽双向同步，同时在武器切换前作废旧近战攻击实例（防复用同一 `StaticMeshComponent` 残留轨迹）。
- **常驻 GAS 7 维聚合与引用计数标签**：
  - 每个槽位独立施加 `UEscapeEquipmentBonusEffect`（`DurationPolicy = Infinite`），通过 7 个 `Data.SetByCaller.Equipment.*` 键聚合修改 `MaxHealth`/`MaxStamina`/`MaxPosture`/`AttackPower`/`Defense`/`CriticalChance`/`CriticalDamage`，天然参与 `UEscapeCombatExecutionCalculation` 实际伤害结算与 `UEscapeAttributeSet::PostAttributeChange` 上限收缩钳制（抬升上限不白嫖回血）；
  - 每槽独立追踪 `FActiveGameplayEffectHandle` 与 `AppliedLooseTags`，标签使用引用计数 `AddLooseGameplayTag`/`RemoveLooseGameplayTag`（多件装备授予同一 Tag 时卸下单件不会误清）；`InitializeGASActorInfo()` 幂等调用 `ReapplyAllGASModifiers()`，`EndPlay` 对称回收。
- **软路径存档 API**：[EscapeEquipmentSaveGame.h](../../../Source/EscapeGame/Equipment/EscapeEquipmentSaveGame.h) 以 `FSoftObjectPath` 持久化 11 槽装备记录；`SaveEquipmentToSlot` / `LoadEquipmentFromSlot` 在读档时校验槽位匹配并安全跳过损坏或错配记录。

## 4. 统一世界交互、事务宝箱、防软锁 Boss 门与敌人掉落

### 4.1 统一交互探测协议
- [InteractableInterface.cpp](../../../Source/EscapeGame/Interfaces/InteractableInterface.cpp) 与 [PickupInterface.cpp](../../../Source/EscapeGame/Interfaces/PickupInterface.cpp) 提供 C++ 默认 `_Implementation`，根除蓝图未重写时 `CanInteract`/`CanPickUp` 默认返回 `false` 的静默陷阱。
- [InteractComponent.cpp](../../../Source/EscapeGame/Interaction/InteractComponent.cpp) 的 `FindBestInteractableActor()` 对探测结果执行去重、`Execute_CanInteract` 准入过滤、按距离平方升序+朝向点积综合排序，并校验真实交互返回值。
- [PickupData.cpp](../../../Source/EscapeGame/Interaction/PickupData.cpp) 双实现 `IInteractableInterface` 与兼容 `IPickupInterface`，并移除 `ECC_Visibility` 阻挡以防遮挡第三人称镜头与索敌射线。

### 4.2 关键世界交互 Actor 与防吞物/防软锁契约
- **常规钥匙门（`AInteractDoor`）**：入口严格校验 `Execute_CanInteract`（含 `!bIsOpen`）与 `GetUnreservedCountOfItem`，阻断已开门二次交互扣钥匙。
- **事务化宝箱（`AInteractChest`）**：
  - 支持 3 档 `EChestFullInventoryPolicy`：`RefuseOpen`（普通装备/补给箱默认，满包拒开零副作用）、`SpawnOverflowPickup`（钥匙/任务箱强制启用，溢出在箱前 `100 cm` 贴地生成永久 `LifeSpan=0` 拾取物）、`PartialAccept`（保留剩余条目）；
  - 仅当 `RemainingLootItems` 全部成功交付后才置 `bIsOpened`、旋转箱盖、写入 `PersistenceFlagID` 并广播 `OnOpenedWorldEventTag`，彻底防吞物与重复领取。
- **防软锁 Boss 拱门（`ABossArenaGate` 继承 `AInteractDoor`）**：
  - 将 **永久钥匙解锁态**（`bGateUnlocked` / `DoorBlockingBox` / `Flag.Altus.BossGateUnlocked`）与 **战斗雾墙态**（`bCombatBarrierActive` / `CombatBarrierBox` / `CombatBarrierVisualMesh`）完全正交解耦；
  - 玩家消耗 `Item.Key.AltusRelic` 解锁后，即便 Boss 战败撤回，雾墙降下而大门永久开放，绝不索要第二把钥匙。
- **敌人战利品掉落（`ULootTableAsset` + `UEnemyLootDropComponent`）**：
  - `ULootTableAsset` 区分独立判定 `GuaranteedDrops` 与加权随机 `RandomPool`，通过 `FRandomStream` 支持自动化测试确定性种子；
  - `UEnemyLootDropComponent` **只绑定 `AAICharacter_1::OnEnemyDefeated`**（绝不绑 `OnDestroyed`），带 `bHasDroppedLoot` 幂等锁；关键物品（`Key` / `QuestItem`）强制 `LifeSpan = 0` 永不消失。

## 5. 背包 UI 视图模型解耦

- 筛选与排序状态已抽离至纯 C++ 视图模型 [InventoryViewTypes.h](../../../Source/EscapeGame/Inventory/UI/InventoryViewTypes.h)（`FInventoryFilterState` 与强类型枚举）；
- `UInventoryMenuWidget` 通过 `OnRequestCloseMenu` / `OnRequestToggleAttributesMenu` / `OnRequestToggleQuestJournal` 与控制器解耦；`UInventorySlotWidgetPool` 负责槽位控件复用；`UInventoryWidgetStyle` 缓存软路径贴图查询；`UInventoryHotbarWidget` 同步 `1..5` 快捷键高亮。完整界面排版与 14 份 WBP 装配见 [UI v2 与实时调优台架构](../UI/ui_v2_and_tuner_overview.md)。

## 6. 验证边界与阶段 C 延后项

- **已验证闭环**：`EscapeGame.Equipment`（`4/4`）、`EscapeGame.Inventory`（`6/6`）、`EscapeGame.Interaction`（`1/1`）及 `EscapeGame.AltusLoop` 宝箱/掉落/防软锁门用例均纳入 `-NullRHI` **`109/109` 全部通过**；`L_AltusPlateau` 9 项亚坛物品/装备、宝箱、路径拾取与钥匙开拱门已经用户多轮 PIE 实机验收。
- **阶段 C 延后边界**：跨会话 SaveGame 自动写盘与恢复串联（联动背包、装备、宝箱与 Boss 门状态）、流浪商人马洛完整商店买卖 UI，以及背包组件 V2 架构重构留待阶段 C。

## 7. 相关日志

- [11 月 29 日 Wave 2 交互与预留事务](../../DevelopmentLogs/2026-11-29.md)
- [11 月 30 日 11 槽装备后端全链路](../../DevelopmentLogs/2026-11-30.md)
- [12 月 11 日亚坛阶段 B 闭环](../../DevelopmentLogs/2026-12-11-altus-plateau-phase-b-gameplay-loop.md)
