# W 移动误播跳跃动画修复

## 原因与实际改动

- 当前 `IMC_Default` 的 W 正确绑定 `IA_Move`，空格与手柄底部按钮绑定 `IA_Jump`。`BP_Yuno` 的 MoveAction、JumpAction 引用正确，原生移动函数未调用 Jump；控制器默认加载 `IMC_Default` 和鼠标视角映射。
- 玩家实际使用 `/Game/临时目录/ABP_Final_Samurai`。其中 `MainLocomotion` 的 `Run_End → Jump_Start` 错误使用 `bShouldMove && TimeRemainingRatio(BS_Move_End) > 0.1`，与 `Run_End → Run_Start` 条件重复，缺少离地判断。因此停步动画尚未结束时重新输入移动，可能进入跳跃动画。
- 已将该转换的规则修正为 `bIsFalling`，与 Idle、Run_Start、Run_Loop 进入 Jump_Start 的现有规则一致；移除这一规则图内不再使用的移动输入、剩余时间和 AND 节点。未新增跳跃规则，未改 C++、输入映射、动画片段或通知帧位。

## 核对与验证边界

- 修复前备份目标 AnimBP，并保存全部 36 张蓝图图表快照。修复后回读确认只有 `Transition[11]`（转换 GUID `A0CB7324405E0436D9A819A975A6DCA4`）变化，其余 35 张图的节点与接线保持一致；状态、动画引用、转换 GUID 和混合时间保持一致。
- IMC_Default、IMC_MouseLook、IA_Jump、BP_Yuno 和 54 个 Montage 共 58 个资产的磁盘 SHA-256 前后相同。用户原有三份未保存的轻击 Montage 仍保持未保存，没有执行保存全部。
- 未执行 C++ 编译、蓝图编译或 PIE。蓝图接线已保存，但运行结果尚未验证；用户需在 `ABP_Final_Samurai` 中点击 Compile 后验收。
- 建议验收操作：W 跑动后松开，在停步动画尚未结束时再按 W，应恢复移动；重复短按 W、换用其他方向键检查；最后检查站立及跑动时按空格仍正常跳跃。

本轮备份及图表证据目录记录在 `Saved/UE_MCP_Bridge/w-jump-fix-verification.json`，实施脚本仅作 Saved 下审计留存，不应在用户继续修改资产后直接重跑。
