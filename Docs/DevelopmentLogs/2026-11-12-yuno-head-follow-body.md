# 尤诺八向移动：头颈跟随身体的动画序列修正

## 本次结果

原八向移动中，胸口已经转向，头部局部旋转却抵消了胸口的转动，导致脸部大体朝前。本次生成并保存 48 个修正版 AnimSequence：走路、跑步各包含八方向起步、循环、停步。三个现有 Locomotion 混合空间的 54 个移动样本引用已经切换至修正版；待机样本保持原引用。

修正版目录：`/Game/ThirdPerson/AnimationAsset/Sequences/HeadFollowBody`。

名称示例：`AS_Run_Loop_F_R_90_Seq_HeadFollow`。

使用的混合空间仍为：

- `/Game/ThirdPerson/AnimationAsset/Locomotion/BS_Yuno_Locomotion`
- `/Game/ThirdPerson/AnimationAsset/Locomotion/BS_Move_Start`
- `/Game/ThirdPerson/AnimationAsset/Locomotion/BS_Move_End`

## 修正逻辑

本次核心表现决策为：头部与脖子的水平朝向跟随胸口骨骼 `上半身2`，保留各自原有组件空间俯仰、侧倾及局部位移、缩放。

逐个原始采样关键帧读取胸口、脖子 `首`、头部 `頭` 的组件空间旋转；用各骨骼的参考姿势消除初始轴向差异，计算水平朝向。只绕组件竖直轴旋转头颈，使其朝向与胸口一致，再换算为父骨局部旋转并烘焙。相邻四元数保持同一半球，不对上一帧结果累计修正。

这是完全烘焙到动画序列中的修正，没有添加运行时 Control Rig、逐帧扫描骨骼或新的物理解算器。身体动作、根运动、脚步曲线、通知数量和同步标记数量随资源复制保留。头发骨骼自身的局部动画姿势未改写，会通过层级继承修正后的头颈旋转。

本次没有修改 AnimBP、C++、原始 Sequence、Montage 或 Kawaii 配置。保留头发物理意味着实际运动中仍存在惯性和身体碰撞，不承诺发束与脸部严格同向。

## 已完成的资源回读与视觉检查

- 48 个序列按原帧率烘焙，并在关键帧与半帧位置回读原始姿势。
- 右侧跑示例：头部与胸口平均水平朝向差由约 36.85° 降至约 0.0028°。
- 全部修正版的最大水平朝向差约 0.04594°；该数值是离线姿势采样结果，不是 PIE 运行时保证。
- 俯仰、侧倾用各旋转轴竖直分量核对，最大差约 0.001047；关键帧间的四元数插值会带来小量差异。
- 抽样核对脚部、胸口、根骨、左右主马尾根和末端的局部姿势，并核对头颈局部位移及缩放，最大数值误差约 3.84e-7。
- 原始 338 个资源文件（原 Sequence、Montage、AnimBP 等）的 SHA-256 与修改前一致。
- 三个混合空间样本数量、顺序、坐标及新资源引用已完整回读。
- 在编辑器中创建临时 SkeletalMeshActor，渲染同一右侧跑动画 0.50 秒处的修改前后姿势；确认实际角色网格的头部转向发生变化。对比截图不含运行中的 Kawaii 模拟。
- 临时预览演员及灯光已按完整对象路径清理，未产生未保存的关卡修改。
- 编辑器脚本通过语法检查。遵循项目要求，未手动编译 UE，未启动 PIE。

实际截图：`Saved/Codex/head_follow_comparison.png`。

完整备份和回读报告：`Saved/UE_MCP_Bridge/yuno-head-follow-1794455470723/report.json`。目录内另有修改前三个混合空间的磁盘备份。

## 工具与回退

工具：`Tools/Editor/configure_yuno_head_follow.cjs` 及同名 Python 实现。

在项目根目录运行（需要编辑器桥接在线，写入前结束 PIE）：

```bash
# 只读预检；当前已装配时会拒绝重复生成。
node Tools/Editor/configure_yuno_head_follow.cjs

# 仅读回当前修正版与装配关系。
node Tools/Editor/configure_yuno_head_follow.cjs --verify "Saved/UE_MCP_Bridge/yuno-head-follow-1794455470723"

# 恢复三个混合空间的原始动画引用，保留修正版用于对照。
node Tools/Editor/configure_yuno_head_follow.cjs --rollback "Saved/UE_MCP_Bridge/yuno-head-follow-1794455470723"
```

回退不直接覆盖磁盘中的已加载混合空间，而是通过编辑器替换原样本引用并重建采样数据、保存资源。当前混合空间若有未保存修改或样本引用来自其他操作，工具会拒绝覆盖。
