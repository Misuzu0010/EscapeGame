# 2026-12-07：第三人称摄像机防穿墙与近身锁定修复、通用实时参数调优台（F6）及三段式 GAS 数值重构

> **记录起始日期**：2026-12-07 · **最后更新 / 日志回填日期**：2026-12-08  
> **基准分支**：`refactor/wave2-full-integration`（基于 `172a3e8` 之后未提交的摄像机与运行时调参工具专题工作）  
> **导航**：[返回开发日志索引](README.md) · [2026-12-07 UI v2 全量拼装日志](2026-12-07-ui-v2-astral-elden-assembly.md) · [2026-11-30 11 槽装备后端](2026-11-30.md) · [项目架构记忆](../AI_Memory/architecture.md) · [完整文档索引](../INDEX.md)

本专题记录 2026-12-07 ~ 2026-12-08 围绕**第三人称摄像机手感**与**实机调参效率**完成的两大闭环：
1. 针对玩家靠近敌人时镜头被敌人碰撞体顶偏/异常上抬的问题，落地自定义弹簧臂 `UEscapeSpringArmComponent`（通道感知 + 忽略全部角色/敌人 + 离墙平滑恢复）与近身锁定俯仰抑制/偏航死区，并通过冷编译与无头蓝图审计确认生效；
2. 从零构建纯原生 Slate 通用反射调参悬浮面板（`F6` / `TogglePropertyTuner`），并按实机使用反馈进一步重构为**「核心自研参数区（默认展开）→ 战斗数值区（GAS）→ 引擎基座核心参数（分组可折叠）」**三段式清晰卡片排版，接入玩家/敌人/Boss 的 GAS 战斗数值实时调节、一键战斗快捷测试与编辑器 CDO 回写。

**验证范围与边界声明**：
- **编辑器目标冷编译**：关闭 `UnrealEditor` 后执行 `Tools/build/Build-Cold.ps1`（`EscapeGameEditor Win64 Development`，含 UHT `-WarningsAsErrors`）退出码 `0`（最终增量 `21.57s`，`0` 错误 `0` 警告），已自动清除历史 HotReload DLL（`UnrealEditor-EscapeGame-9131.dll`）。
- **独立运行时目标编译**：`Build.bat EscapeGame Win64 Development -WaitMutex -NoHotReloadFromIDE -NoUBTMakefiles` 退出码 `0`（最终增量 `14.78s`，链接生成 `EscapeGame.exe`，`0` 错误 `0` 警告），确认 `Source/EscapeGame` 零编辑器模块泄漏。
- **无头蓝图 CDO 与关卡碰撞审计**：通过 `UnrealEditor-Cmd.exe -NullRHI -ExecutePythonScript` 实查冷编译后的蓝图与 `BattleScene.umap`，确认 `BP_Yuno` 的 `CameraBoom` 已真正实例为 `EscapeSpringArmComponent`，且 `BP_Yuno`、`BP_Enemy_Katana`、`BP_Boss_Godefroy` 的胶囊体与骨骼网格对 `ECC_Camera` 均为 `ECR_Ignore`；同步识别 `BP_ThirdPersonPlayerController.uasset` 本地磁盘保存着 `CombatLockPitchOffsetDegrees = -20.0°`（未擅自覆写用户蓝图资产，已提示可通过 `F6` 实时微调）。
- **无头自动化测试（`-NullRHI`）**：`Tools/Testing/RunAutomationTests.ps1 -TestFilter "EscapeGame.UI" -NullRHI` 共 **`8/8` 全部通过（`0` 失败、`0` `ensure`、`0` `LogClass` 错误）**，覆盖新增 3 组用例：`EscapeGame.UI.CameraAntiClipAndCloseLock`、`EscapeGame.UI.RuntimePropertyTunerReflection`、`EscapeGame.UI.RuntimePropertyTunerGASAndTiering`。
- **未覆盖边界**：本轮仅执行 `EscapeGame.UI` 专项测试与 `BattleScene`/蓝图 CDO 无头核验，**尚未**执行冷编译后新防穿墙手感与三段式 `F6` 面板的新一轮 PIE 实机目视/操控终审，也未复跑非 UI 模块全量跨系统 `-NullRHI` 回归；同期工作区中的《星月断章》UI v2、Boss 战术大脑与倒地蒙太奇改动分属各自专题日志。

---

## 一、摄像机防穿墙重构与近身锁定抑制（2026-12-07）

### 1. 目标与问题背景
- 原生 `USpringArmComponent` 直接按 `ECC_Camera` 单次扫掠，而 `Config/DefaultEngine.ini` 中 `Pawn` / `CharacterMesh` 碰撞预设默认对 `ECC_Camera` 为 `ECR_Block`；玩家贴近或绕行敌人身侧时，弹簧臂易把敌人胶囊体/网格误判为实体墙导致镜头突兀弹跳。
- 近身锁定状态下，玩家与敌人水平距离缩小时 `Atan2(Aim.Z, HorizontalDist)` 俯仰角陡增，叠加负俯仰偏移会把弹簧臂高高抬起，或在贴身穿过目标正上方/正下方时引发 `Yaw` 180° 猛甩。

### 2. 已完成内容与修改文件

| 文件 | 改动内容 |
| --- | --- |
| [EscapeSpringArmComponent.h](../../Source/EscapeGame/Camera/EscapeSpringArmComponent.h) / [.cpp](../../Source/EscapeGame/Camera/EscapeSpringArmComponent.cpp) | 新增自定义弹簧臂 `UEscapeSpringArmComponent`（继承 `USpringArmComponent`）：复用父类完整的旋转/位置延迟、子步进与偏移计算；重写 `PerformEnvironmentCameraSweep()`，按 `ProbeChannel`（默认 `ECC_Camera`）扫掠并在最多 8 次重试中剔除全部 `APawn`、附着于 `APawn` 的物体、`ECC_Pawn` 碰撞体以及开启 `bOnlyCollideWithWorldStatic` 时的非 `WorldStatic` 物体；提供 `bSmoothCollisionRecovery`、`CollisionPullInSpeed`（默认 `30.f`，`0` 为零穿墙瞬拉）与 `CollisionRecoverySpeed`（默认 `8.f`）及可单测的 `ComputeBlendedArmDistance()`；`BlendLocations()` 将命中向量沿弹簧臂方向投影并钳制到 `[0, DesiredDistance]`，安全处理 `bStartPenetrating`。 |
| [EscapeGameCharacter.cpp](../../Source/EscapeGame/Character/EscapeGameCharacter.cpp) | `CameraBoom` 默认子对象升级为 `CreateDefaultSubobject<UEscapeSpringArmComponent>(TEXT("CameraBoom"))`（保持 `USpringArmComponent*` 成员类型兼容既有蓝图）；玩家胶囊体与骨骼网格设置 `ECC_Camera = ECR_Ignore`。 |
| [AICharacter_1.cpp](../../Source/EscapeGame/AI/AICharacter_1.cpp) | 敌人基类（覆盖普通小怪与 Boss）胶囊体与骨骼网格统一设置 `ECC_Camera = ECR_Ignore`。 |
| [EscapeGamePlayerController.h](../../Source/EscapeGame/Character/EscapeGamePlayerController.h) / [CombatLockCamera.cpp](../../Source/EscapeGame/Camera/CombatLockCamera.cpp) | 将 `CombatLockRotationSpeed`、`CombatLockPitchOffsetDegrees` 开放为 `EditAnywhere, BlueprintReadWrite`；新增可实时调优的 `CombatLockMinPitchDegrees = -22°`、`CombatLockMaxPitchDegrees = 15°`、`CombatLockPitchHorizontalFloor = 260 cm`、`CombatLockYawDeadzoneDistance = 55 cm`；抽离纯计算静态函数 `ComputeCombatLockDesiredRotation(...)`；在 `BindCombatLockForPawn()` 中缓存 `CachedLockSpringArm` 与 `CachedLockTargeting` 避免 `UpdateRotation` 每帧遍历组件列表。 |

---

## 二、通用实时参数悬浮调优台（`F6`）与三段式 GAS 数值重构（2026-12-07 ~ 2026-12-08）

### 1. 初版落地（2026-12-07）
- 构建纯原生 Slate 反射调参悬浮窗（零 WBP 依赖，延续《星月断章》深曜石鎏金 × 月雾灰青色系）：
  - **纯模型后端**（[RuntimePropertyTunerModel.h](../../Source/EscapeGame/UI/RuntimePropertyTunerModel.h) / [.cpp](../../Source/EscapeGame/UI/RuntimePropertyTunerModel.cpp)）：基于 `TFieldIterator<FProperty>` 与 GC 安全的 `TArray<FName>` 属性名链寻址，支持 `Bool / Float / Int / Enum / Vector / Rotator / Vector2D / LinearColor / Name / String / ObjectLink` 与递归 `USTRUCT` 展开，内置原始值快照、单项/全量恢复、差异清单导出及 `#if WITH_EDITOR` 回写蓝图 CDO / DataAsset（标脏待保存）。
  - **原生 Slate 视图**（[RuntimePropertyTunerWidget.h](../../Source/EscapeGame/UI/RuntimePropertyTunerWidget.h) / [.cpp](../../Source/EscapeGame/UI/RuntimePropertyTunerWidget.cpp)）：圆角阴影 + GPU `SBackgroundBlur` 毛玻璃、DPI 归一化标题栏拖拽与右下角缩放、半透明透视模式、折叠迷你栏、实时搜索、仅看已改筛选、上下文 4 事件战斗震动试播条、对象下钻检视与 `← 返回` 导航栈。
  - **控制器与模块接线**（[EscapeGame.Build.cs](../../Source/EscapeGame/EscapeGame.Build.cs)、[EscapeGamePlayerController.h](../../Source/EscapeGame/Character/EscapeGamePlayerController.h) / [.cpp](../../Source/EscapeGame/Character/EscapeGamePlayerController.cpp)）：`EscapeGame.Build.cs` 新增纯运行时依赖 `ApplicationCore`（剪贴板复制）；控制器绑定 `PropertyTunerToggleKey`（默认 `F6`，暂停态可用）与 `Exec` 命令 `TogglePropertyTuner`，分配 `EscapeUIZOrder::PropertyTuner = 110`，默认不锁底层角色移动与镜头旋转（可在面板标题栏一键切换 `可操作角色 / 输入已锁`）。

### 2. 三段式分层、引擎核心白名单与 GAS 战斗数值适配（2026-12-08）
针对初版实机体验暴露的三大痛点（缺少玩家/敌人战斗数值修改器、官方基座组件上百个冷门参数淹没自研参数、排序与排版混乱）实施重构：
- **严格四层分离与稳定排序**（`ERuntimeTunerPropertyTier`）：
  1. `ProjectCustom`（**✦ 核心自研参数区**，默认展开、永远置顶）：凡声明于 `/Script/EscapeGame` 或 `/Game/` 的 C++/蓝图属性均归入此层，绝不与官方基座字段混排；
  2. `CombatStats`（**♥ 战斗数值区 · GAS**，默认展开）：自动发现玩家、当前锁定目标、场景敌人及 Boss 的 `UEscapeAttributeSet`（`FGameplayAttributeData`），按 `生命 → 耐力架势 → 攻防暴击` 固定权重排序，通过 `ASC->SetNumericAttributeBase` 实时修改基础值并同步驱动 HUD 血/耐/架势条、实战伤害结算与 `State.Status.Executable` 处决标签；装备或 Buff 产生加成时右侧自动显示 `实 XX.X` 实时值胶囊，并支持还原与 `同步到资产` 回写蓝图默认 `AbilityAttributeSet`；
  3. `EngineCore`（**⚙ 引擎基座核心参数**，分组可折叠）：为 `USpringArmComponent`、`UCameraComponent`、`APlayerCameraManager`、`UCharacterMovementComponent`、`UCapsuleComponent` 建立精选常用白名单并归并清晰中文分组，隐藏游泳/RVO/XR/后处理等上百个无关字段；
  4. `EngineExtended`（**⚙ 引擎基座进阶参数**）：仅当用户手动点击顶部 **`完整引擎参数`** 按钮时追加在最底部。
- **战斗快捷测试动作条**（`ERuntimeTunerCombatQuickAction`）：在 GAS 战斗数值区顶部内置针对玩家、锁定敌人或 Boss 的一键测试按钮：`♥ 满血满耐`、`⚡ 一键破架势`（立即激活处决窗口）、`½ 半血转阶段`（Boss 转阶段速测）、`☠ 1 HP 残血`、`↺ 恢复满架势`。
- **侧栏重整与平面排版精修**：侧栏分为 **快捷工作台**（`★ 摄像机全集`、`♥ 玩家数值与战斗`、`锁 / BOSS 敌人数值与 AI`）、**角色与战斗数值**、**控制器与镜头**、**玩家与组件**（自研组件自动排在引擎组件之前）、**关联配置资产**；右侧顶部增设当前对象摘要与各层计数胶囊（`✦ 自研 N · ♥ 数值 N · ⚙ 基座 N`），默认尺寸调整为 `840×640`（侧栏 `226 px`），属性行统一 `42% / 58%` 比例与右侧固定 `24 px` 重置槽位确保全列边缘对齐。

---

## 三、问题、根因与纠正

1. **编辑器打开态手动编译走 HotReload，防穿墙修改在 PIE 中未生效**
   - **现象**：用户手动编译一次后进 `BattleScene` 实测，靠近 `BP_Enemy_Katana` 时镜头问题仍未改善。
   - **根因**：审查 `Saved/Logs/EscapeGame-backup-2026.12.07-09.17.48.log` 确认该次编译生成了 `UnrealEditor-EscapeGame-9131.dll`（HotReload），仅重编译了 `BP_ThirdPersonPlayerController`，`112 classes unchanged` 未重实例化 `BP_Yuno` 与 `BP_Enemy_Katana`，导致运行时仍为原生 `USpringArmComponent` + `ECC_Camera = ECR_Block`。
   - **纠正**：关闭 `UnrealEditor` 执行 `Tools/build/Build-Cold.ps1` 冷编译清除 HotReload 残留，随后通过无头 Python 审计实证 `BP_Yuno:CameraBoom` 已切换为 `EscapeSpringArmComponent` 且玩家/敌人/Boss 均已忽略 `ECC_Camera`。
2. **`SweepSingleByObjectType(ECC_WorldStatic)` 会无视组件的 `ECC_Camera` 忽略/重叠响应**
   - **现象**：审查 UE 5.7 引擎源码 `CollisionQueryFilterCallback.cpp`（第 26–39 行）确认 `ObjectQuery` 不存在 Overlap/Ignore 概念，所有 `ObjectType == WorldStatic` 且启用查询的触发盒、装饰植被或显式设置 `Camera = Ignore` 的物体均会被当作实体阻挡。
   - **纠正**：将 [EscapeSpringArmComponent.cpp](../../Source/EscapeGame/Camera/EscapeSpringArmComponent.cpp) 的扫掠改为 `SweepSingleByChannel(..., ProbeChannel, ...)` 搭配最多 8 次迭代剔除（跳过全部 `APawn`/附着物/`ECC_Pawn` 及开启仅静态墙体时的非 `WorldStatic` 组件），既尊重 `ECC_Camera` 通道响应，又彻底排除敌人与动态物体干扰。
3. **`URuntimePropertyTunerWidget` 首轮双目标编译排障**
   - **纠正**：将 `Input/KeyEvent.h` 替换为 `InputCoreTypes.h`；头文件前置声明 `enum class ECombatCameraFeedback : uint8;`；改用 `TAttribute<T>::Create(TAttribute<T>::FGetter::CreateUObject(...))`；用弱引用指针调用 `SButton::SetButtonStyle(...)` 替代不兼容的属性绑定；将 `TUniquePtr<FRuntimePropertyTunerStyle>` 改为 `TSharedPtr<FRuntimePropertyTunerStyle>` 解决 `.gen.cpp` 中不完整类型析构编译错误。
4. **未初始化 ASC（CDO / 未 `BeginPlay` 对象）调用 GAS API 触发 `ensure(Owner)`**
   - **现象**：新增自动化测试 `EscapeGame.UI.RuntimePropertyTunerGASAndTiering` 在 `NewObject<AAICharacter_1>`（尚未执行 `RegisterComponent`/`InitializeComponent`）上读写 `AttackPower` 时，触发 `FActiveGameplayEffectsContainer::SetAttributeBaseValue` 的 `ensure(Owner)` 告警并读出 `0`。
   - **纠正**：在 [RuntimePropertyTunerModel.cpp](../../Source/EscapeGame/UI/RuntimePropertyTunerModel.cpp) 新增 `IsASCReadyForAttributeSet()` 统一守卫（要求 `IsRegistered() && HasBeenInitialized() && GetOwnerActor() != nullptr && GetSpawnedAttributes().Contains(AttrSet)`）；正式运行态走 `ASC->SetNumericAttributeBase()`，未就绪对象/CDO 安全回退直接读写 `FGameplayAttributeData`；同时在 `SyncModifiedToArchetypes()` 增补 `!PkgName.StartsWith("/Script/")` 防误标脏 C++ 包。
5. **定位用户蓝图中的 `-20°` 锁定俯仰配置**
   - **发现**：无头审计读取到 `BP_ThirdPersonPlayerController.uasset` 中本地保存着 `CombatLockPitchOffsetDegrees = -20.0°`（在 `TargetArmLength = 400 cm` 下会使锁定相机额外抬高约 `+137 cm`）。按协作原则未擅自改动用户 `.uasset`，已说明可在 PIE 按 `F6` 实时调回 `-6° ~ 0°` 并点击 `同步到资产` 保存。

---

## 四、新增自动化测试与验证结果总表

在 [EscapeUIRuntimeTest.cpp](../../Source/EscapeGame/Tests/EscapeUIRuntimeTest.cpp) 新增 3 组运行时自动化测试：
1. `EscapeGame.UI.CameraAntiClipAndCloseLock`：验证玩家默认 `CameraBoom` 为 `UEscapeSpringArmComponent`、玩家与敌人默认胶囊体/骨骼网格忽略 `ECC_Camera`、撞墙瞬拉与离墙平滑插值恢复、`ComputeCombatLockDesiredRotation` 近身俯仰钳制与贴身偏航死区稳定。
2. `EscapeGame.UI.RuntimePropertyTunerReflection`：验证 `USpringArmComponent` / `UCombatCameraFeedbackProfile` 嵌套 `USTRUCT` / 敌人 `FName` 属性反射读写、Clamp 钳制、变更摘要与单项/全量恢复。
3. `EscapeGame.UI.RuntimePropertyTunerGASAndTiering`：验证 `UEscapeSpringArmComponent` 自研属性严格排在 `EngineCore` 之前且默认隐藏冷门引擎字段、`UCharacterMovementComponent` 精简白名单过滤、`UEscapeAttributeSet` 10 维 GAS 属性有序反射/读写/还原及 4 项战斗快捷测试动作。

| 验证层次 | 执行入口 / 范围 | 结果与证据 |
| --- | --- | --- |
| **编辑器目标冷编译** | `Tools/build/Build-Cold.ps1`（`EscapeGameEditor Win64 Development`，含 UHT `-WarningsAsErrors`） | 退出码 `0`（最终增量 `21.57s`，`0` 错 `0` 警，已清除旧 HotReload DLL）。 |
| **独立游戏目标编译** | `Build.bat EscapeGame Win64 Development -NoHotReloadFromIDE -NoUBTMakefiles` | 退出码 `0`（最终增量 `14.78s`，生成 `EscapeGame.exe`，`0` 错 `0` 警）。 |
| **无头蓝图与关卡审计** | `UnrealEditor-Cmd.exe -NullRHI` 审计 `BP_Yuno` / `BP_ThirdPersonPlayerController` / `BP_Enemy_Katana` / `BP_Boss_Godefroy` / `BattleScene` | 确认 `BP_Yuno:CameraBoom` 已切换为 `EscapeSpringArmComponent`，角色与敌人 `ECC_Camera = ECR_Ignore`；定位 `BP_ThirdPersonPlayerController` 的 `-20°` 锁定俯仰保存值。 |
| **无头自动化测试** | `Tools/Testing/RunAutomationTests.ps1 -TestFilter "EscapeGame.UI" -NullRHI` | **`8/8` 全部通过**（`0` 失败、`0` `ensure`、`0` `LogClass` 错误）。 |
| **PIE 实机手感与 UI 视觉确认** | 重开编辑器在 `BattleScene` 实测冷编译后防穿墙、近身锁定及新版三段式 `F6` 面板 | **待用户实机验收**。 |

### 下一步
1. 重新打开虚幻编辑器进入 `BattleScene` PIE，实机验收冷编译后的防穿墙表现；按 `F6` 验收三段式面板、玩家/敌人/Boss GAS 数值调节与快捷测试条，并按需把 `BP_ThirdPersonPlayerController` 的 `锁定镜头俯仰偏移` 调至舒适角度后点击 `同步到资产` 保存。
2. 封版提交前执行一次全模块 `-NullRHI` 回归（串联 `EscapeGame.UI`、`EscapeGame.Editor`、`EscapeGame.BossBrain`、`EscapeGame.GAS`、`EscapeGame.Combat.FSM` 等全部测试组），确保同期多专题改动整体保持全绿。
