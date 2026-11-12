# 尤诺移动换向平滑

## 已验证的原因

当前动画实例直接根据速度方向计算 LocomotionAngle。BS_Yuno_Locomotion 与 BS_Move_Start 的输入轴平滑时间均为 0，Target Weight Interpolation Speed Per Sec 也为 0，原生样本权重平滑未启用。上一轮头颈跟随胸口后，原有方向姿势突变更容易被看到。

## 本次修改

仅调整两个已有 Blend Space：

| 资源 | 样本权重插值速度 | 缓入缓出 | Angle 环绕 |
| --- | --- | --- | --- |
| BS_Yuno_Locomotion | 6 | 开启 | 开启 |
| BS_Move_Start | 8 | 开启 | 开启 |

参数位于各混合空间的 `target_weight_interpolation_speed_per_sec`、`target_weight_interpolation_ease_in_out` 与 Angle 轴 `wrap_input`。

依据当前 UE 编辑器暴露的 BlendSpace 原文说明，样本权重平滑允许从旧方向样本直接渐变到新方向样本，无需先按角度依次播放中间方向。数值越小平滑越慢，0 表示关闭；开启缓入缓出后不能把速度倒数当成精确完成时间。

本次没有另外平滑 LocomotionAngle 或速度轴，避免叠加两套迟滞；停步混合空间使用锁存方向，不在本次修改范围。未修改 C++、AnimBP、动画序列、样本位置或引用。新增的每帧工作由引擎现有样本权重插值完成。

角度轴 ±180°两端的对应样本引用相同，已在启用环绕前核对。

## 回读与限制

两个资源已保存并回读，目标参数一致；样本数量、顺序、位置、动画引用、轴范围及输入平滑时间未变化。390 个其他动画资源文件的 SHA-256 未变化。编辑器工具通过语法检查，未手动编译 UE，未启动 PIE。实际快速换向手感尚未经 PIE 观察，当前数值是首轮调校值。

备份及报告：`Saved/UE_MCP_Bridge/yuno-direction-smoothing-1794456816965/report.json`。该目录包含修改前的两个混合空间磁盘备份。

## 工具与回退

在项目根目录执行，编辑器桥接需要在线：

```bash
# 只读当前配置。
node Tools/Editor/configure_yuno_direction_smoothing.cjs

# 恢复本次管理的三个参数，不覆盖当前样本或其他设置。
node Tools/Editor/configure_yuno_direction_smoothing.cjs --rollback "Saved/UE_MCP_Bridge/yuno-direction-smoothing-1794456816965"
```

需要更柔和时，可以在循环移动混合空间中适当降低样本权重插值速度；若感觉动作跟不上输入，可适当提高。不要同时启用较长的方向输入平滑，避免重复产生延迟。
