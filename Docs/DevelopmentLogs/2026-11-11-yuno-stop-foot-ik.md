# Yuno 跑停足部 IK：调研、实现与交付状态

## 当前状态

已通过本项目 51405 WebSocket 桥接把足部 IK 装配到 `ABP_Final_Samurai`，并给 32 条走跑循环、停步动画增加控制曲线。原有高速 `Run_Loop → Idle` 实验转换已删除，高速与普通移动均回到 `Run_End`。

另外写好了进入停步状态时选择起播位置的 C++。**遵守项目约束，没有主动编译 C++、动画蓝图或启动 PIE，因此尚不能认定视觉效果已经验收，也未验证新增 C++ 的编译结果。** 当前编辑器进程仍使用旧的 C++ 类；完整的“选起播帧 + 锁脚”需要用户编译代码并重新加载后生效。

本次不修改 `RTG_Samurai`、IK Rig、骨架层级、动画骨骼轨道、Montage 和角色移动参数。

## 足部 IK 是什么，能解决什么

FK 根据髋、膝等关节的旋转算出脚的位置；IK 则给出脚的目标位置，反求膝盖和腿的姿势。实用的足部 IK 通常包含地面检测、脚底旋转适配、支撑脚位置缓存、解除锁定以及骨盆补偿。

“脚贴地”与“左右脚衔接正确”是两个问题。只增加向下射线，能够改善悬空、穿地，却不能把左脚支撑的循环姿势变成右脚支撑的停步姿势。本次同时做停步入口姿势选择与支撑脚锁定。

## 搜索并阅读的主要方案

| 方法 | 作用与代价 | 本次选择 |
| --- | --- | --- |
| Two Bone IK + 射线 | 两节腿链求解成本低；需要自行实现锁脚、骨盆、脚底朝向等状态 | 保留为备选，直接采用引擎现成的 Foot Placement + Leg IK |
| ALS 的曲线锁脚 | 用左右脚曲线控制落地和释放，补偿胶囊移动与旋转 | 采用其“脚速/支撑信息驱动锁定”的思路，不引入整套 ALS |
| Foot Placement + Leg IK | Foot Placement 管理目标与骨盆，Leg IK 才把 FK 腿链解到目标 | 本次实际装配的求解方案 |
| Control Rig + FBIK | 可做全身平衡、多个末端约束和精细关节控制；装配与调参范围更大 | 当前两条腿的需求不必改成全身求解 |
| Sync Groups + Sync Markers | 适合相同周期结构的走跑循环；需要标记与左右接触顺序一致 | 不直接把循环相位按比例套到一次性停步片段 |
| Distance Matching + Stride Warping | 对齐移动距离、动画进度和步幅；Lyra 用于起步、停步等 | 以后可以继续解决减速距离与脚步节奏，本次不改变移动规则 |
| Motion Matching / Pose Search | 用姿势和轨迹检索合适片段 | 当前只有单个问题，不替换整套状态机 |
| Inertialization | 保持过渡的速度连续性，改善姿势突变 | 保留已有节点，但它本身不提供支撑脚位置约束 |

阅读的原文：

- Epic：[Two Bone IK](https://dev.epicgames.com/documentation/en-us/unreal-engine/animation-blueprint-two-bone-ik-in-unreal-engine)
- Epic：[Full Body IK](https://dev.epicgames.com/documentation/en-us/unreal-engine/control-rig-full-body-ik-in-unreal-engine)
- Epic：[IK Rig Solvers](https://dev.epicgames.com/documentation/en-us/unreal-engine/ik-rig-solvers-in-unreal-engine)
- Epic：[Sync Groups](https://dev.epicgames.com/documentation/en-us/unreal-engine/animation-sync-groups-in-unreal-engine)
- Epic：[Distance Matching](https://dev.epicgames.com/documentation/en-us/unreal-engine/distance-matching-in-unreal-engine)
- Epic：[Pose Warping](https://dev.epicgames.com/documentation/en-us/unreal-engine/pose-warping-in-unreal-engine)
- Epic：[Lyra Animation](https://dev.epicgames.com/documentation/en-us/unreal-engine/animation-in-lyra-sample-game-in-unreal-engine)
- Epic：[Blend Nodes / Inertialization](https://dev.epicgames.com/documentation/en-us/unreal-engine/animation-blueprint-blend-nodes-in-unreal-engine)
- Epic：[Motion Matching](https://dev.epicgames.com/documentation/en-us/unreal-engine/motion-matching-in-unreal-engine)
- [ALS Community 足部 IK 原码](https://github.com/ShadowfallStudios/ALS-Community/blob/main/Source/ALSV4_CPP/Private/Character/Animation/ALSCharacterAnimInstance.cpp)，阅读了 `SetFootLocking`、`SetFootLockOffsets`。

在线 Epic 页面返回的默认版本为 5.9；具体节点属性、接口及回调时机以本机 **UE 5.7 源码** 为准。重点核对了：

- `Engine/Plugins/Animation/AnimationWarping/Source/Runtime/{Public,Private}/BoneControllers/AnimNode_FootPlacement.*`
- `Engine/Source/Runtime/AnimGraphRuntime/{Public,Private}/BoneControllers/AnimNode_LegIK.*`
- `Engine/Source/Runtime/AnimGraphRuntime/Private/AnimNodes/AnimNode_BlendSpacePlayer.cpp`
- `Engine/Source/Runtime/Engine/Private/Animation/AnimNode_StateMachine.cpp`
- `Engine/Source/Runtime/Engine/Private/Animation/AnimInstanceProxy.cpp`

UE 5.7 的 `FAnimNode_FootPlacement` 类型声明仍标注 Experimental，应把当前参数作为首版调校起点。

## 已由桥接与采样验证的事实

1. `BP_Yuno` 使用 `SK_尤诺` 与 `ABP_Final_Samurai`。
2. 原 `Run_Loop → Run_End` 是 0.20 秒普通混合，无足部 IK；原高速停步能绕过 `Run_End`。
3. 32 条动画原来均没有本次所需的脚速、IK 权重与入口曲线。
4. 源动画实际驱动 Yuno 的 `左/右足D → 左/右ひざD → 左/右足首D`，前掌为 `左/右足先EX`。
5. `ik_foot_l/r` 在采样中保持参考姿势，不能直接当作有效的动画目标。
6. 每个方向的 Loop 和 Stop 起始姿势相同，但松键不保证发生在第 0 帧。
7. `RTG_Samurai` 指向源 `IK_Samurai`、目标 `IK_尤诺`，目标左右腿链都已映射。桥接读到源右腿链终点 `ball_r`，这是源 Rig 的数据，不是声称 Yuno 有该骨骼。按用户要求不继续修改此处。

## 实际装配

基础姿势顺序：

```text
MainLocomotion
  → 原 Inertialization
  → Local To Component
  → Copy Bone：左足首D → ik_foot_l，组件空间，复制位置与旋转
  → Copy Bone：右足首D → ik_foot_r，组件空间，复制位置与旋转
  → Foot Placement：生成锁脚目标与骨盆补偿
  → Leg IK：两条 D 腿链跟随目标
  → Component To Local
  → 原 DefaultSlot
  → 原头发/衣物物理链
```

放在 Slot 前，使攻击 Montage 仍能覆盖基础移动姿势。Foot Placement 由动画曲线控制权重；脚踝复制和 Leg IK 保持完整权重，避免将未动画化的 IK 参考姿势混入求解目标。没有激活 Foot Placement 时，复制目标等于当前踝骨，Leg IK 不应引入新的目标位移。

新增曲线：

| 曲线 | 含义 |
| --- | --- |
| `Yuno_FootSpeed_L/R` | 原片段根运动空间的前掌速度，同时对离地高度施加抬脚惩罚，防止腾空时误锁 |
| `Yuno_StopIKWeight` | 循环与停步期间为 1；停步最后 0.18 秒衰减到 0；其他动画没有该曲线时不请求锁脚 |
| `Yuno_StopEntryPhase` | 只写入循环动画，给出同方向 Stop 的归一化起播位置 |

离线以 60 Hz 采样双踝和前掌，在停步前 0.48 秒内寻找位置和支撑状态较接近的帧。运行时读取上一帧已输出的入口曲线，在 `Run_End` 初始化完成后的原生进入回调中只设置一次播放器时间。没有逐帧搜索动画或反复重置时间。

为避免减速期间循环 BlendSpace 突然滑向 Idle 样本，`Run_Loop` 在松键后继续使用已有 `StopGroundSpeed/StopLocomotionAngle`，正常移动时仍使用原速度与方向。

性能与边界：

- 地面检测使用简单碰撞球扫，每脚一次；没有新增复杂碰撞检测。
- 骨盆补偿上限 7 cm，不改变胶囊和移动速度。
- 锁定半径 22 cm，脚速门限 85 cm/s，逐渐解除对齐的上限 175 cm/s；这些是待实机调节的首版数值。
- 4 个控制节点统一在 LOD 0、1 工作；LOD 2 起跳过。
- 起跑取消和落地进入 `Run_End` 保留原片段起点；入口匹配仅针对 `Run_Loop → Run_End`。
- 停步状态开启 Always Reset On Entry，避免快速重复停步复用上一段残余时间。

## 回读结果及未验证内容

已回读确认 6 个节点、骨名、前掌、复制选项、权重曲线的属性与引脚、完整姿势连线、32 条动画曲线键值，以及高速直达 Idle 转换已不存在。

离线指标是“相对于根骨的双踝/双前掌平均位置距离”，不是实际画面的滑步距离：

| 正向片段 | 固定 Stop 第 0 帧 | 选择起播帧后 |
| --- | --- | --- |
| Walk | 约 34.9 cm | 约 20.1 cm |
| Run | 约 75.9 cm | 约 35.0 cm |

单一停步片段不能覆盖循环中全部左右脚姿势，离线距离仍不为零。当前方案利用入口选择降低差异，再用 IK 约束支撑脚；**尚无运行时证据证明所有方向、所有松键相位都自然**。如果实机仍有明显换脚，下一步应补充另一侧脚领衔的停步片段或制作适合此骨架的镜像版本，再按支撑脚选择；不应无限增大锁定半径。

按项目要求没有主动执行编译、PIE、自动化测试或性能测试。用户需要编译 C++、重新加载编辑器，再编译保存 `ABP_Final_Samurai`。观察时尤其关注双脚交叉、膝盖反折、落地后残余锁脚以及斜向停步。

## 文件、备份和回滚

- 装配工具：`Tools/Editor/configure_yuno_stop_ik.cjs`
- 原生入口回调：`Source/EscapeGame/Character/Animation/CharacterAnimInstance.h/.cpp`
- 项目启用 `AnimationWarping`，避免仅当前会话加载而后续未声明依赖。
- 本次备份：`Saved/UE_MCP_Bridge/yuno-stop-ik-1794359132938/`。
- 备份保存原 AnimBP 与 32 个原 Sequence 的完整文件、装配前图信息和离线指标。

只读回查命令：

```bash
node Tools/Editor/configure_yuno_stop_ik.cjs --verify
```

工具不会对已装配资产重复烘焙。需要恢复二进制原件时，先关闭 UE，再把上述备份内的 `Content/` 覆盖回项目 `Content/` 的对应文件。不要在编辑器仍持有这些资产时直接替换磁盘文件。C++ 和插件声明应只撤销本次增加的部分，保留原有未提交修改。
