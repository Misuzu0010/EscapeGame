# UE UMG Builder 与反射编译排障经验

本文总结通过 Editor C++ Builder 生成 Widget Blueprint 时容易混在一起的三类问题：视觉坐标、UE API/模板类型，以及 UHT/热重载反射对象冲突。后续遇到类似错误时，应先判断所属层级，不要把所有问题都归因于当前 UI 功能。

## 1. 先区分四个问题层级

| 层级 | 常见现象 | 首要检查 |
| --- | --- | --- |
| 美术/布局 | 拉伸、槽位错位、重复叠图 | 源图尺寸、Alpha、裁片坐标、设计画布 |
| C++ API | 成员函数不存在、模板参数不匹配 | 当前 UE 版本头文件、Slot 类型、精确模板类型 |
| UHT | 同名头、重复反射类型、生成代码失败 | 同一 Target 是否编译两份模块副本 |
| 模块加载/热重载 | `Cannot replace existing object`、CDO 冲突 | UE 是否仍运行、是否修改过反射结构 |

编译器只报告最先阻塞的层级。修复 UHT 冲突后才可能暴露 C++ 编译问题；修复 C++ 后，运行中的 UE 才可能暴露旧模块/CDO 冲突。这是依次出现的新问题，不代表前一个修复无效。

## 2. 镂空底图必须按原始尺寸装配

如果底图包含为子控件预留的透明孔位，固定设计画布应与源图像素尺寸一致：

```text
源图 1536×1079
SizeBox_DesignCanvas 1536×1079
Image_MenuBackground 1536×1079
外层 ScaleBox = ScaleToFit
```

不要把它先拉到 `1920×1080` 再按视觉估算坐标。横纵缩放比例不同会同时破坏：

- 圆形装饰的比例；
- 透明孔位与子控件边缘；
- 面板与关闭按钮的位置；
- 后续像素级裁片的重组关系。

正确流程：

1. 读取源图宽高和 Alpha 通道。
2. 找出透明连通区域的边界框。
3. 用边界框作为子控件初始位置和尺寸。
4. 在原始画布上检查一比一对齐。
5. 只让外层 `ScaleBox` 负责适配视口。

## 3. 母图与子图重复时的拆分方法

如果属性面板母图已经包含五条属性行，而五张子图又是母图的精确裁片，直接把五个子控件覆盖到完整母图上会产生两个问题：

- 相同像素重复绘制；
- 以后替换子行、做选中态或动画时，底层旧行仍然存在。

可采用“chrome + 子控件”拼合：

```text
Canvas_AttributeArea
├─ Canvas_AttributePanelChrome
│  ├─ Top UV slice
│  ├─ Left UV slice
│  ├─ Right UV slice
│  └─ Bottom UV slice
├─ Row_CriticalRate
├─ Row_CriticalDamage
├─ Row_Health
├─ Row_Attack
└─ Row_Defense
```

`FSlateBrush::SetUVRegion` 可以让多个 `UImage` 引用同一张母图但只绘制指定像素区域。实施前应验证每张子图确实与母图对应裁片完全一致；可以用只读像素比较检查最大通道差和变化像素数。若不是精确裁片，则不能声称无缝重组，应重新出图或明确接受接缝。

## 4. `UScaleBox` 与 `UScaleBoxSlot` 的职责

在 UE 5.7 中：

- `UScaleBox::SetStretch` 设置缩放规则。
- `UScaleBox::SetStretchDirection` 设置允许的缩放方向。
- 子内容的水平/垂直对齐属于 `UScaleBoxSlot`。

因此应在 `SetContent` 之后取得内容的 `Slot`：

```cpp
MenuScale->SetContent(DesignCanvasSize);
if (UScaleBoxSlot* Slot = Cast<UScaleBoxSlot>(DesignCanvasSize->Slot))
{
    Slot->SetHorizontalAlignment(HAlign_Center);
    Slot->SetVerticalAlignment(VAlign_Center);
}
```

遇到“控件上没有某个布局 Setter”时，先检查该属性是否属于 Panel Slot。UMG 中位置、Padding、对齐、锚点等经常由父容器对应的 Slot 持有。

## 5. Blueprint `GeneratedClass` 的精确类型

`UWidgetBlueprint::GeneratedClass` 是通用生成类引用。传给 `UWidgetTree::ConstructWidget` 时，模板参数和 `TSubclassOf` 必须兼容。

不要依赖：

```cpp
ConstructWidget<UUserWidget>(Blueprint->GeneratedClass, Name);
```

更稳妥的方式是表达真实原生父类：

```cpp
const TSubclassOf<UCharacterEquipmentSlotWidget> SlotClass(
    Blueprint->GeneratedClass.Get());
if (!SlotClass)
{
    // 报告父类/生成类错误
}

UCharacterEquipmentSlotWidget* Widget =
    WidgetTree->ConstructWidget<UCharacterEquipmentSlotWidget>(SlotClass, Name);
```

这样同时完成运行时 `IsChildOf` 校验，并让编译器得到准确返回类型。

## 6. UHT 同名头冲突：先查模块所有权

典型错误：

```text
Two headers with the same name is not allowed.
Plugin/.../ResourceImportToolLibrary.h conflicts with
Source/EscapeGameEditor/.../ResourceImportToolLibrary.h
```

这不是 Intermediate 缓存问题。它表示同一 Editor Target 正在扫描两份真实源码：通常是功能迁移到插件后，旧项目模块副本仍被 `ExtraModuleNames` 编译，而插件又通过 `.uplugin` 自动启用。

处理原则：

1. 确认两套文件是否声明同名 `UCLASS/USTRUCT/UENUM`。
2. 确认旧模块和插件是否同时进入同一 Target。
3. 明确唯一源码所有者。
4. 删除、移出 Target 或禁用另一套实现及其专属测试。
5. 不要只改文件名来掩盖两个同名反射类型；类型本身仍会冲突。

插件迁移完成后，“保留旧可编译模块作为回退”不是安全的长期方案。回退应依赖版本控制，而不是让两套反射实现同时留在构建图中。

## 7. `Cannot replace existing object`：识别反射热重载冲突

典型 Fatal：

```text
Cannot replace existing object of a different class.
New Object: /Script/EscapeGame.SomeClass /Script/EscapeGame.Default__SomeClass
Existing Object: /Script/EscapeGame.SomeClass /Script/EscapeGame.Default__SomeClass
```

当 New/Existing 的模块、类名和 CDO 路径完全相同，优先怀疑同一 UE 进程仍持有旧版反射类，而新 DLL 又尝试注册新版类。报错落在哪个类上，只表示它是注册时首先撞到的对象，不代表最近改动一定发生在该类。

先做只读排查：

1. 全源码搜索该 `UCLASS` 是否只有一份定义。
2. 检查是否有旧模块副本或插件副本。
3. 检查本轮是否新增/删除/移动过反射头，或修改了 `UCLASS`、继承、`UPROPERTY`、`UFUNCTION`。

若源码唯一，恢复顺序为：

1. 完全退出 UE 和崩溃窗口。
2. 确认任务管理器没有 `UnrealEditor.exe` / `UnrealEditor-Cmd.exe`。
3. 使用 `Development Editor | Win64` 普通 Build `EscapeGameEditor`。
4. 编译成功后再启动 UE。

Git Bash 命令示例：

```bash
cmd.exe /c '"E:\SoftWare\UE_Engine\UE_5.7\Engine\Build\BatchFiles\Build.bat" EscapeGameEditor Win64 Development "D:\unreal project\EscapeGame\EscapeGame.uproject" -WaitMutex -NoHotReloadFromIDE'
```

第一次不要立刻删除整个 `Binaries` 或 `Intermediate`。只有完全退出 UE 后冷编译成功，重新启动仍出现同一反射冲突，才进一步检查并清理旧 Live Coding patch 或相关模块产物。

## 8. 哪些修改必须冷编译

建议关闭 UE 后冷编译：

- 新增、删除、重命名 `UCLASS/USTRUCT/UENUM`；
- 修改反射类继承关系；
- 新增、删除、改变 `UPROPERTY/UFUNCTION` 签名；
- 移动或删除包含 `.generated.h` 的头文件；
- 调整模块、插件、Target 或反射类型的源码所有权。

通常更适合 Live Coding：

- 不改变反射布局的普通 `.cpp` 函数体；
- 局部算法、日志和早退条件；
- 不影响类布局的实现细节。

无法确定时，冷编译比冒险热重载反射结构更稳妥。

## 9. Builder 交付边界

Builder 成功创建 WBP 只能证明静态装配入口存在，不能自动证明完整功能完成。交付时必须分别列出：

静态已完成：

- WBP 父类与 WidgetTree；
- 控件命名、位置、尺寸、Brush；
- 默认占位和可见性；
- Python 重建入口。

仍需运行时接入：

- PlayerController 菜单互斥状态；
- 输入模式和鼠标控制；
- 关闭按钮事件；
- 属性事件绑定与数据显示；
- 装备点击、穿脱、Tooltip、稀有度和图标；
- PIE 与多分辨率人工验收。

不要只因为 Designer 中“已经摆出来”就声称功能完成。
