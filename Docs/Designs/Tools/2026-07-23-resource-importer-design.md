# 资源导入器设计

日期：2026-07-23

## 目标

在 Unreal Editor 内提供一个 Editor Utility Widget，批量导入两类外部资源：AI 生成的 UI PNG 和道具 FBX。用户可选择多个源文件、编辑 `/Game/...` 目标目录、选择命名规则，并在界面中查看每个文件的导入结果。

## 架构

Editor Utility Widget 只负责表单、文件选择、调用和日志展示。`UResourceImportToolLibrary` 负责验证输入、生成名称、调用 `AssetTools` 和返回批量结果。Widget 不直接操作 Asset Tools。

```text
EUW_ResourceImporter
  -> OpenResourceFileDialog
  -> ImportResources
  -> AssetTools ImportAssetTasks
  -> FResourceImportBatchResult
```

导入函数按照 `EResourceImportType` 分流：PNG 使用纹理导入任务，FBX 使用 Static Mesh 导入任务。两条管线共享批量校验、名称生成、冲突避免和结果结构。

## 第一版范围

- 支持多选 PNG 或多选 FBX；单次导入不能混合两种文件类型。
- 支持编辑 `/Game/...` 目标目录。
- PNG 导入为 `UTexture2D`。
- FBX 导入为 `UStaticMesh`，关闭 FBX 内嵌材质与贴图导入，启用“缺失时自动生成基础碰撞”。
- 使用 `AssetTools::CreateUniqueAssetName` 避免覆盖已有资产。
- 逐文件返回成功、失败原因、请求名称和导入后的对象路径。
- 支持四个命名规则：
  - 保留源文件名：`Quest_Background`
  - 类型前缀：`T_Quest_Background`、`SM_Rusty_Key`
  - 自定义前缀：`UI_Quest_Background`
  - 类型加自定义前缀：`T_UI_Quest_Background`、`SM_Item_Rusty_Key`

## 扩展点

FBX 成功导入后会进入独立的 Static Mesh 后处理函数。第一版只记录该阶段完成，不查找贴图、不创建材质、不把材质赋给模型。后续可在该函数中加入“按同目录贴图创建材质并赋值”的逻辑，而不改变 EUW 或主导入流程。

## 非目标

- 不自动搜索或导入同目录贴图。
- 不创建或赋值材质。
- 不创建物品 DataAsset、背包数据或任务数据。
- 不重新导入或覆盖已有资产。
- 不支持 GLB、glTF、骨骼网格、动画或 FBX 批量材质槽规则。
- 不自动在角色、关卡或 UI 蓝图中引用新资产。

## 结果语义

一批文件中任意一个失败，`bSucceeded` 为 false；已成功的文件保留在 Content Browser，不做回滚。结果结构保留每个文件的状态，使 EUW 能显示部分成功和具体错误。

## 验收

1. 在 EUW 中切换 UI PNG 或道具 FBX。
2. 点击文件选择按钮并多选对应类型文件。
3. 输入合法 `/Game/...` 目标目录，选择任一命名规则后执行导入。
4. Content Browser 出现预期类型和命名的资产。
5. 输入无效目标目录、空自定义前缀、类型不匹配或不存在的文件时，界面日志显示对应失败原因。
6. FBX 不自动创建材质；后处理日志表明材质扩展点尚未启用。
