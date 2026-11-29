# 战斗摄像机反馈

## 编辑器中的调参位置

当前玩家蓝图：`/Game/ThirdPerson/Blueprints/BP_Yuno`。

选中继承的 `CameraFeedbackComp`（战斗摄像机反馈组件），在“战斗镜头”分组中调整：

- **启用战斗镜头反馈**：是否接收新的播放请求；需要立即清除已有反馈时调用“停止战斗镜头反馈”。
- **摄像机反馈配置**：默认接入 `/Game/Camera/Combat/DA_CombatCameraFeedback`。
- **全局震动强度倍率**：所有战斗反馈的总倍率；设为零后不再启动新震动。
- **最大播放强度倍率**：限制最终传给引擎的 Scale，不限制资产本身的振幅。
- **仅架势伤害也播放命中反馈**：默认开启。
- **空中攻击使用重击反馈**：默认开启。
- **触发受击的最小生命减少量**：过滤很小的生命减少。
- **输出镜头反馈调试日志**：默认关闭；开启后记录实际开始播放的事件、蓝图和倍率。

`DA_CombatCameraFeedback` 提供轻击命中、重击命中、弹反成功、玩家受击四组配置。每组包括震动蓝图、播放强度倍率、最短播放间隔和播放优先级。默认优先级：弹反成功 3、玩家受击 2、重击 1、轻击 0。

打开下列蓝图，在“类默认值 → 镜头震动”中调整时间、位置振幅、旋转振幅、噪声变化速度和视野角振幅：

- `/Game/Camera/Combat/BP_Shake_LightHit`
- `/Game/Camera/Combat/BP_Shake_HeavyHit`
- `/Game/Camera/Combat/BP_Shake_ParrySuccess`
- `/Game/Camera/Combat/BP_Shake_PlayerHurt`

三维向量的位置 X/Y/Z 对应相机局部前后、左右、上下；旋转 X/Y/Z 对应俯仰、偏航、侧倾。位置单位为厘米，旋转与视野角单位为度。默认只使用较小的旋转振幅，位置和视野角振幅为零。

持续时间包含淡入、淡出。噪声变化速度控制 Perlin 采样速度，不表示固定周期的 Hz。每次播放按蓝图最新配置交给引擎 Perlin Pattern；不需要修改内部 Root Shake Pattern。

## 接入链路

```text
新攻击运行时命中结算成功 ─┐
旧 Trace／已有 GAS 命中 ──┴→ ASC.OnCombatHitResolved
                              → 镜头组件：选择轻击／重击配置

ASC.TryHandleIncomingAttack
  → 原有 Parry Ability 成功处理返回 true
  → ASC.OnParrySucceeded
  → 镜头组件：选择弹反成功配置

GAS 负向生命 GameplayEffect
  → ASC 生命属性变化委托
  → 镜头组件：选择玩家受击配置

对应配置 → 检查本地玩家、间隔、优先级与倍率
         → PlayerCameraManager.StartCameraShake
```

新增组件使用观察者模式监听 ASC，不启用 Tick。新攻击运行时只在实际生命或架势发生变化后转发命中事件；挥空、无敌、重复命中与被弹反不会作为普通命中播放。旧入口沿用原有广播，不增加第二次广播。

普通动作默认使用轻击反馈；重击能力、原有重击动作标签使用重击反馈；空中跳劈可通过组件开关选择轻击或重击配置。处决仅在其入口发送统一命中事件时适用重击映射，本次不改处决结算流程。

弹反通知在原有成功处理之后广播，不改变判定窗口、耐力消耗和架势结算。玩家受击只监听负向生命 GameplayEffect；治疗、初始化和最大生命调整不作为受击反馈。纯架势受损不触发玩家受击。

## 播放约束

- 仅当组件所属 Pawn 是本地玩家且为当前 ViewTarget 时播放；不会使用玩家索引 0 寻找其他人的摄像机。
- 使用 CameraLocal 空间叠加最终视角，不修改 ControlRotation、角色旋转、弹簧臂或战斗方向。
- 同类事件受“最短播放间隔”限制；不会为每个命中目标重复叠加强度。
- 同一时刻最多播放一个由本组件管理的战斗震动。较低优先级请求被丢弃，相同或更高优先级立即替换当前战斗震动。
- 结束时只停止本组件持有的实例，不调用 StopAllCameraShakes。
- 生命周期结束时解除所有 GAS 监听并停止自身震动。修改“启用”或总倍率不会自动终止已经在播放的短震动。
- 这是本地表现接入，没有新增网络 RPC。若未来改为服务器独占战斗结算，需要另行把反馈事件送到拥有该角色的客户端。

“播放战斗镜头反馈”是蓝图可调用入口，可以用临时输入分别预览四种反馈；自动战斗播放不依赖该手动入口。

## 资源装配与回退

编辑器脚本：项目根目录 `Tools/Editor/create_combat_camera_feedback.py`。完成 C++ 编译并重新打开编辑器后，可在 Python 控制台执行：

```python
exec(compile(open(unreal.Paths.project_dir() + "Tools/Editor/create_combat_camera_feedback.py", encoding="utf-8").read(), "create_combat_camera_feedback.py", "exec"))
```

脚本创建四个真实 Camera Shake 蓝图和一个数据资产，编译蓝图，并把配置设置到 BP_Yuno 继承的镜头组件上。重复执行保留已有调参；若角色已经指定其他配置，脚本拒绝覆盖。脚本只保存目标资源，不保存其他未完成的编辑器工作。

修改前的相关已有资产备份位于 `Saved/UE_MCP_Bridge/camera-feedback-backup-时间戳/`；装配回读报告位于 `Saved/UE_MCP_Bridge/camera-feedback-assembly.json`。

其他玩家角色蓝图会继承原生组件，但需自行给“摄像机反馈配置”赋值。需要整体停用时，关闭组件开关并调用“停止战斗镜头反馈”，无需修改 GAS 规则。
