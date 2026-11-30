# 批量启用动画 Root Motion 工具

工具脚本：`Content/Python/batch_enable_anim_root_motion.py`

## 前置条件

在 UE 插件管理器中启用 `PythonScriptPlugin` 和 `EditorScriptingUtilities`，按编辑器提示重启。该工具编辑的是 Anim Sequence 资源的 `Enable Root Motion` 属性；它不自动生成根骨骼位移，也不改 Root Motion 提取、Root Lock、Root Motion Mode 或角色移动组件设置。

## 直接运行脚本

1. 在内容浏览器中选中目标 Anim Sequence。非动画资源会被跳过，不会递归扫描文件夹。
2. 选择 `Tools -> Execute Python Script`。
3. 运行 `Content/Python/batch_enable_anim_root_motion.py`。
4. 在 Output Log 查看修改、已启用、跳过和失败数量及逐资源结果。

脚本仅保存发生更改的动画；未选中资源时会给出提示。建议先选少量动画验证效果。

## 生成可直接使用的 Editor Utility Widget

项目使用编辑器原生 `.uasset`，不要手写或通过文本补丁伪造资产。运行下面的装配脚本，会在 `/Game/EditorTools` 创建一个继承原生批处理 Widget 的 EUW；按钮、界面和处理逻辑都已包含，已存在同名资产时脚本会停止，不会覆盖：

```text
Content/Python/create_batch_anim_root_motion_euw.py
```

在编译并重启 UE Editor 后，在 UE 的 `Tools -> Execute Python Script` 中运行该文件。创建完成后，直接右键 `/Game/EditorTools/EUW_BatchAnimRootMotion`，选择 `Run Editor Utility Widget`。

Widget 会显示说明文字、执行按钮和汇总结果。操作顺序：选资产 -> 运行 EUW -> 点击按钮。

## 验收

1. 选中一个未启用 Root Motion 的 Anim Sequence，运行脚本，确认资源被保存且属性启用。
2. 再运行一次，确认报告“原已启用”，不会无谓修改资源。
3. 混选动画和非动画，确认非动画显示跳过且其他动画继续处理。
4. 不选择资源运行，确认收到空选择提示。
5. 再运行生成脚本，确认它检测到同名资产后停止且不覆盖。
6. 从 EUW 按钮触发一次，确认界面和 Output Log 都给出汇总结果。

UE 编辑器没有在本环境中运行，因此尚未实际创建或验收 EUW `.uasset`；本交付包含原生可运行 Widget、自动创建 EUW 的 Python 脚本和独立 Python 后端。
