# 第三人称摄像机系统全景架构

整理日期：2026-12-11。

本文汇总 EscapeGame 纯第三人称摄像机的四个核心层次：**第一人称退役边界**、**环境专属防穿墙弹簧臂**、**中键锁定镜头与近身抑制**，以及**战斗镜头震动反馈**（震动参数调优与资产脚本详见 [战斗摄像机反馈](../Combat/combat_camera_feedback.md)）。

[返回架构索引](../README.md) · [战斗摄像机反馈细则](../Combat/combat_camera_feedback.md) · [战斗运行时](../Combat/combat_runtime_overview.md) · [12 月 7 日摄像机防穿墙日志](../../DevelopmentLogs/2026-12-07-camera-anticlip-and-runtime-property-tuner.md)

## 1. 系统分层与职责

```text
玩家鼠标输入 / CombatTargetingComponent（10Hz 锁定状态单一真源）
  ↓
AEscapeGamePlayerController（CombatLockCamera.cpp）
  ├─ 锁定态：ComputeCombatLockDesiredRotation()（近身俯仰钳制 + 水平地板 + 偏航死区）
  └─ 缓存 CachedLockSpringArm / CachedLockTargeting（避免 UpdateRotation 逐帧查表）
  ↓
UEscapeSpringArmComponent（CameraBoom，继承 USpringArmComponent）
  ├─ 复用父类延迟、子步进与偏移
  └─ PerformEnvironmentCameraSweep()：ECC_Camera 通道扫掠 + ≤8 次迭代剔除 Pawn/非静态体 + 撞墙瞬拉/离墙平滑恢复
  ↓
APlayerCameraManager
  ├─ UCombatCameraFeedbackComponent 监听 ASC 命中/弹反/受击叠加 CameraLocal 震动
  └─ UCombatLockMarkerWidget 按同一锁定点绘制微星环 / 可处决古金八芒星
```

| 对象 | 职责 | 源码入口 |
| --- | --- | --- |
| `UEscapeSpringArmComponent` | 定制第三人称环境防穿墙弹簧臂，隔离角色/敌人碰撞干扰并提供平滑离墙恢复 | [EscapeSpringArmComponent.h](../../../Source/EscapeGame/Camera/EscapeSpringArmComponent.h) |
| `CombatLockCamera` + `CombatLockView` | 控制器侧第三人称锁定视角平滑追踪、近身俯仰钳制与贴身偏航死区纯计算函数 | [CombatLockView.h](../../../Source/EscapeGame/Camera/CombatLockView.h)、[CombatLockCamera.cpp](../../../Source/EscapeGame/Camera/CombatLockCamera.cpp) |
| `UCombatTargetingComponent` | 唯一战斗锁定状态真源：屏幕中心档宽筛选、可见性检测、10Hz 存活/距离/遮挡校验 | [CombatTargetingComponent.h](../../../Source/EscapeGame/Combat/Targeting/CombatTargetingComponent.h)、[CombatTargetingMath.h](../../../Source/EscapeGame/Combat/Targeting/CombatTargetingMath.h) |
| `UCombatLockMarkerWidget` | 与锁定镜头共享锁定点的原生准星控件：常规微星环 / `State.Status.Executable` 古金八芒星双态 | [CombatLockMarkerWidget.h](../../../Source/EscapeGame/UI/CombatLockMarkerWidget.h) |
| `UCombatCameraFeedbackComponent` | 非 Tick 观察者组件：订阅 ASC 命中、弹反成功与负向生命 GE，按优先级与冷却播本地镜头震动 | [CombatCameraFeedbackComponent.h](../../../Source/EscapeGame/Camera/CombatCameraFeedbackComponent.h)、[CombatCameraFeedbackProfile.h](../../../Source/EscapeGame/Camera/CombatCameraFeedbackProfile.h) |

## 2. 第一人称视角退役边界

2026-11-27 已正式废弃第一人称相机，系统仅保留第三人称探索与战斗视角：
- `AEscapeGameCharacter` 不再创建 `FirstPersonCameraComponent` 实例，`IsUsingFirstPersonCamera()` 恒返回 `false`；
- `IMC_Default` 已解绑 `IA_ToggleCameraMode`（`V` 键），`BP_Yuno` 与 `BP_ThirdPersonCharacter` 的 `ToggleCameraAction` 已设为 `None`（属性字段仅保留 `[Legacy]` 标记维持旧蓝图反序列化兼容）。

## 3. 环境专属防穿墙弹簧臂（`UEscapeSpringArmComponent`）

### 为什么替换原生 `USpringArmComponent`
- 原生 `USpringArmComponent` 直接按 `ECC_Camera` 单次扫掠，而 UE 默认 `Pawn` / `CharacterMesh` 碰撞预设阻挡 `ECC_Camera`，玩家贴身绕行敌人或 Boss 时弹簧臂会把敌人胶囊体误判为实体墙导致镜头猛弹。
- 2026-12-07 曾评估 `SweepSingleByObjectType(ECC_WorldStatic)`，但核对 UE 5.7 引擎源码确认 `ObjectQuery` 不存在 Ignore/Overlap 语义，会误把触发盒、装饰植被等全部当成实体阻挡，因此否决该方案。

### 现行防穿墙机制
1. **双端忽略相机通道**：`AEscapeGameCharacter`（`BP_Yuno`）与 `AAICharacter_1`（覆盖 `BP_Enemy_Katana`、`BP_Boss_Godefroy` 等全部敌人）的胶囊体与骨骼网格均在构造期显式设置 `ECC_Camera = ECR_Ignore`；世界拾取物 `APickupData`、宝箱底座与触发盒同样忽略 `ECC_Camera`。
2. **通道感知迭代扫掠**：`PerformEnvironmentCameraSweep()` 沿 `ProbeChannel`（默认 `ECC_Camera`）执行 `SweepSingleByChannel`，并在最多 **8 次迭代**中剔除全部 `APawn`、附着于 `APawn` 的组件、`ECC_Pawn` 碰撞体，以及开启 `bOnlyCollideWithWorldStatic` 时的非 `WorldStatic` 组件，既尊重场景物体显式设置的 `Camera = Ignore`，又彻底免疫角色/敌人干扰。
3. **撞墙快拉 + 离墙平滑恢复**：`BlendLocations()` 将命中点沿臂长投影并钳制到 `[0, DesiredDistance]`，安全处理 `bStartPenetrating`；`ComputeBlendedArmDistance()` 提供可单测的双向速度插值（`bSmoothCollisionRecovery`、`CollisionPullInSpeed = 30.f` 且 `0` 为零穿墙瞬拉、`CollisionRecoverySpeed = 8.f`）。

## 4. 中键锁定镜头与近身抑制

- **选敌与维持（`UCombatTargetingComponent`）**：
  - 通过 `IA_LockOn`（中键 `Started`）开关；基于领域接口 [IEscapeCombatTargetable](../../../Source/EscapeGame/Interfaces/EscapeCombatTargetable.h) 解耦具体敌人类。
  - 最大距离默认 `2000 UU`；要求目标存活、可锁定、投影在屏幕内且从相机到锁定点 `Visibility` 射线无遮挡；按屏幕高度 `4%` 为中心优先档宽，同档选更近目标，单次扫描不排序。
  - 锁定后不自动换人，以 `10 Hz` 校验存活、距离与遮挡（遮挡宽限 `0.35s`）；换 Pawn、玩家死亡或目标失效自动清锁。
  - 敌人蓝图可指定锁定点骨骼/插槽（如葛孚亚 `BossLockPoint`），默认取胶囊中心上方 `45%` 半高。
- **近身俯仰抑制与贴身偏航死区（`CombatLockCamera.cpp`）**：
  - 解决贴身锁定或穿越目标上下方时 `Atan2(Aim.Z, HorizontalDist)` 俯仰角陡增与 `Yaw` 180° 猛甩问题；
  - 核心参数均开放为 `EditAnywhere, BlueprintReadWrite` 并可通过 PIE 按 `F6` 实时调优与回写：`CombatLockRotationSpeed`、`CombatLockPitchOffsetDegrees`、`CombatLockMinPitchDegrees = -22°`、`CombatLockMaxPitchDegrees = 15°`、`CombatLockPitchHorizontalFloor = 260 cm`、`CombatLockYawDeadzoneDistance = 55 cm`；
  - 纯计算函数 `ComputeCombatLockDesiredRotation(...)` 与组件级缓存（`CachedLockSpringArm` / `CachedLockTargeting`）兼顾可单测与零每帧查找开销。

## 5. 战斗镜头震动反馈

`UCombatCameraFeedbackComponent` 以无 Tick 观察者模式监听 `ASC::OnCombatHitResolved`、`ASC::OnParrySucceeded` 与负向生命 GE 属性回调，按 `DA_CombatCameraFeedback` 的四组配置（轻击命中 `0`、重击命中 `1`、玩家受击 `2`、弹反成功 `3` 优先级）与最短间隔在 `CameraLocal` 空间叠加局部震动，不修改 `ControlRotation` 或弹簧臂。

详细的编辑器调参项、4 个震动蓝图路径、播放约束及装配回退脚本，请直接查阅 [战斗摄像机反馈](../Combat/combat_camera_feedback.md)。

## 6. 验证边界

- **冷编译与无头审计**：`Tools/build/Build-Cold.ps1` 与 `EscapeGame.exe` 双目标 `0` 错 `0` 警通过；无头 CDO 审计实证 `BP_Yuno:CameraBoom` 已实例为 `UEscapeSpringArmComponent`，且 `BP_Yuno` / `BP_Enemy_Katana` / `BP_Boss_Godefroy` 胶囊体与骨骼网格均对 `ECC_Camera = ECR_Ignore`（同时记录 `BP_ThirdPersonPlayerController.uasset` 本地磁盘保存了 `CombatLockPitchOffsetDegrees = -20.0°`，可通过 `F6` 按需微调并同步回资产）。
- **自动化测试**：`EscapeGame.UI.CameraAntiClipAndCloseLock` 纳入 `-NullRHI` **`109/109` 全部通过**，覆盖默认弹簧臂类型、角色/敌人碰撞忽略、撞墙快拉/离墙平滑插值与近身俯仰/偏航死区稳定断言。
