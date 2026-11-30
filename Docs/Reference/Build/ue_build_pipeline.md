# Unreal Engine 编译流程：从源码到 UClass

本文面向已经掌握 C++ 基础语法、面向对象和部分现代 C++，但尚未系统学习 Unreal Build Tool、反射代码生成和模块加载的开发者。

目标不是记住所有命令，而是建立一条可用于预测和排错的因果链：

~~~text
项目与构建规则
  -> UBT 生成构建图
  -> UHT 生成反射代码
  -> C++ 编译器生成目标文件
  -> 链接器生成模块
  -> UE 加载模块
  -> 注册 UClass / UFunction / FProperty
  -> 创建 CDO
  -> 蓝图、Python 和资产引用这些反射对象
~~~

读完后应当能够回答：

1. `.uproject`、`Target.cs` 和 `Build.cs` 分别控制什么。
2. UBT、UHT、MSVC 和链接器各负责哪一层。
3. `.generated.h` 与 `.gen.cpp` 为什么存在。
4. UE 如何从一个 C++ 类得到 `UClass` 和 CDO。
5. 为什么普通 `.cpp` 修改适合 Live Coding，而反射结构修改需要冷编译。
6. 编译、Blueprint Compile、Cook、Stage 和 Package 有什么区别。
7. 如何根据错误发生的阶段缩小排查范围。

---

## 1. 先区分几个容易混淆的动作

### 1.1 Build

Build 主要处理 C++：

~~~text
C++ 源码
  -> .obj
  -> DLL / EXE
~~~

对于本项目的编辑器目标，最终模块包括：

~~~text
UnrealEditor-EscapeGame.dll
UnrealEditor-EscapeGameEditor.dll
~~~

### 1.2 Blueprint Compile

Blueprint Compile 由 Kismet 编译器处理蓝图图表，生成或更新：

- `UBlueprintGeneratedClass`；
- 蓝图字节码；
- 默认属性；
- Widget Blueprint 的 WidgetTree 与绑定信息。

它不会替代 C++ 编译。如果 Blueprint 的原生父类来自新写的 C++ `UCLASS`，必须先成功构建并加载对应 C++ 模块。

### 1.3 Shader Compile

材质、Niagara 和渲染功能可能触发独立的 Shader 编译。Shader 编译成功不表示项目 C++ 或蓝图编译成功，反之亦然。

### 1.4 Cook、Stage、Package 与 Archive

~~~text
Cook
  将编辑器资产转换为目标平台可运行的数据

Stage
  根据 Staging Manifest 收集可执行文件、模块和已 Cook 内容；
  启用 Pak/IoStore 时通常也在这一流程生成内容容器

Package
  调用目标平台的打包逻辑，例如生成平台安装包、应用包或执行签名

Archive
  把已经暂存或完成平台打包的结果复制到最终归档目录
~~~

因此，“项目能够在编辑器中编译”不等于“项目能够成功打包”。

---

## 2. 项目描述：.uproject 决定模块与插件入口

本项目的 `EscapeGame.uproject` 声明两个项目模块：

| 模块 | 类型 | 用途 |
| --- | --- | --- |
| `EscapeGame` | Runtime | 游戏运行逻辑、角色、任务、背包和运行时 UI 类 |
| `EscapeGameEditor` | Editor | WBP Builder、AssetTools、UMGEditor 和 Python 桥接 |

`Type = Runtime` 表示模块可以进入游戏目标。

`Type = Editor` 表示模块只在编辑器目标中加载，不能成为 Shipping 游戏的运行时依赖。

`.uproject` 还启用了 `PythonScriptPlugin`，并将其限制在 Editor Target。这就是 Editor Python 脚本能够找到反射 C++ Builder 的前提之一。

当前 `EscapeGame.uproject` 还在 `EscapeGame` 模块描述中声明了：

~~~text
AdditionalDependencies:
  Engine
  AIModule
  UMG
~~~

UE 5.7 的 UBT 会把这些描述符依赖合入模块的 Private 依赖，因此当前有效依赖并非只来自 `Build.cs`。这三项已经同时出现在 `EscapeGame.Build.cs` 中，属于重复声明。后续应以 `Build.cs` 作为 C++ 模块依赖的主要事实来源，只在确有描述符层需求时保留 `AdditionalDependencies`。

需要注意：

- `.uproject` 描述模块和插件，不列举每一个 `.cpp`。
- 插件通常由 `.uplugin` 描述自己的模块。
- 同一个 Target 同时编译项目模块和插件模块时，不能出现两份同名反射类型。

---

## 3. Target.cs：决定要构建什么产品

Target 是一次构建的顶层产品定义。

本项目有两个主要 Target：

| 文件 | Target 类型 | 主要模块 |
| --- | --- | --- |
| `EscapeGame.Target.cs` | Game | `EscapeGame` |
| `EscapeGameEditor.Target.cs` | Editor | `EscapeGame`、`EscapeGameEditor` |

`EscapeGameEditorTarget` 中的关键关系是：

~~~csharp
Type = TargetType.Editor;
ExtraModuleNames.AddRange(new[] { "EscapeGame", "EscapeGameEditor" });
~~~

这意味着构建 `EscapeGameEditor` 时，不是只构建 Editor 工具模块；运行时 `EscapeGame` 模块也属于这个 Target 的依赖图。

常见 Target 类型：

| Target 类型 | 用途 |
| --- | --- |
| Game | 独立游戏客户端 |
| Editor | 带项目模块的 Unreal Editor |
| Client | 网络客户端专用 |
| Server | Dedicated Server |
| Program | 独立 UE 工具程序 |

可以把 Target 理解为：

> 最终要生产什么，以及这个产品由哪些顶层模块组成。

---

## 4. Build.cs：定义模块的主要编译依赖

每个模块由一个 `ModuleRules` 类描述。UBT 会将这里的规则与 `.uproject` / `.uplugin` 描述符提供的模块信息合并；对 C++ 项目而言，`Build.cs` 应作为模块依赖和编译设置的主要维护位置。

`EscapeGameEditor.Build.cs` 声明了：

- Core、CoreUObject、Engine、UMG 等基础依赖；
- AssetTools、UnrealEd、UMGEditor 等 Editor-only 依赖；
- 对运行时 `EscapeGame` 模块的依赖；
- 对 `PythonScriptPlugin` 的依赖。

### 4.1 Public 与 Private 依赖

简化理解：

- Public dependency：该依赖会通过本模块的公开头文件继续暴露给下游模块。
- Private dependency：只在本模块内部实现中使用。

如果一个公开头文件暴露了另一个模块的类型，该依赖通常需要是 Public；如果只在 `.cpp` 中使用，优先 Private。

错误的依赖声明可能表现为：

- 找不到头文件；
- 链接阶段 unresolved external symbol；
- 其他模块包含本模块头文件后无法编译；
- Runtime Target 意外依赖 Editor 模块。

### 4.2 模块边界

Editor API 不应该进入 Shipping Runtime 模块。

例如这些类型应留在 `EscapeGameEditor` 或 Editor 插件中：

- `UWidgetBlueprint`；
- `UWidgetBlueprintFactory`；
- `FAssetToolsModule`；
- `FKismetEditorUtilities`；
- `UMGEditor` 和 `UnrealEd` API。

模块边界不仅是目录整理，它最终决定链接、加载和打包边界。

当前项目的 `EscapeGame.Build.cs` 仍在 `Target.bBuildEditor` 分支中为历史 EditorTools 添加了一部分 Editor 依赖。这个条件分支不会进入非 Editor Target，但会让 Runtime 模块在编辑器构建时承担额外工具依赖。新的 WBP Builder 已统一放入独立的 `EscapeGameEditor` 模块；后续新增工具也应遵守该边界，而不是继续扩大 Runtime 模块的 Editor 依赖。

---

## 5. UBT：构建图的生成者

Unreal Build Tool 的主要职责是读取：

- `.uproject` / `.uplugin`；
- `Target.cs`；
- 各模块的 `Build.cs`；
- 源文件、头文件和依赖关系；
- 平台与 Configuration；
- 编译器、PCH、Unity Build 等设置。

然后生成并执行一张 Action Graph：

~~~text
运行 Rules
  -> 判断 Target 与 Module
  -> 检查 UHT 是否需要运行
  -> 计算需要重新编译的翻译单元
  -> 调用编译器
  -> 调用链接器
  -> 写入模块清单
~~~

UBT 不是 C++ 编译器。它是 UE 构建流程的调度器。

### 5.1 增量编译

UBT 会根据输入、依赖和产物判断哪些 Action 已过期。

一般来说：

| 修改 | 典型影响 |
| --- | --- |
| 单个 `.cpp` 函数体 | 重编对应翻译单元并重链所属模块 |
| 普通公共头文件 | 重编所有直接或间接包含它的翻译单元 |
| 反射头文件 | 先运行 UHT，再重编生成代码与受影响源码 |
| `Build.cs` / `Target.cs` | 重新计算 Rules 与模块构建图 |
| `.uproject` / `.uplugin` 模块设置 | 重新计算模块发现、构建和加载关系 |

“冷编译”不等于“全量编译”。编辑器关闭后，UBT 仍然可以执行增量构建。

### 5.2 PCH 与 Unity Build

PCH 用于复用常用头文件的预编译结果。

Unity Build 会把多个 `.cpp` 合并成较大的编译单元，以减少编译器启动和头文件解析成本。

它们会带来两个现象：

- 修改一个头文件可能导致比预期更多的源码重编；
- 某些缺失 include 的代码可能因 Unity Build 中其他 `.cpp` 偶然包含了该头而暂时通过。

因此每个 `.cpp` 仍应显式包含自己真正依赖的头文件。

---

## 6. UHT：生成 UE 反射代码

标准 C++ 编译器不了解 UE 对这些宏赋予的语义：

- `UCLASS`；
- `USTRUCT`；
- `UENUM`；
- `UPROPERTY`；
- `UFUNCTION`；
- `GENERATED_BODY`。

UBT 在需要时先调用 Unreal Header Tool。UHT 读取 Target 的反射清单并生成 C++ 胶水代码。

### 6.1 generated.h

一个反射头通常包含：

~~~cpp
#include "CoreMinimal.h"
#include "SomeBaseClass.h"
#include "MyType.generated.h"
~~~

`MyType.generated.h` 应当是该头文件最后一个 include。

`GENERATED_BODY()` 会接入 UHT 生成的声明，例如：

- `StaticClass` 支持；
- 构造和序列化胶水；
- RPC、接口和蓝图事件辅助代码；
- 访问反射元数据所需的声明。

不要手动编辑 `.generated.h`。

### 6.2 gen.cpp

UHT 还会生成 `MyType.gen.cpp`，其中通常可以看到：

- `Z_Construct_UClass_*`；
- `FClassRegistrationInfo`；
- `FRegisterCompiledInInfo`；
- 属性和函数元数据；
- 类大小、对齐、父类和构造函数指针；
- Reload Version 信息。

本项目的生成代码位于：

~~~text
Intermediate/Build/Win64/UnrealEditor/Inc/EscapeGame/UHT/
~~~

这些文件是诊断证据，不是源码所有者。修改源码头文件后，它们会被 UHT 覆盖。

### 6.3 UHT 不是完整 C++ 编译器

UHT 主要解析 UE 反射相关的 C++ 子集和宏结构。

因此可能出现：

1. UHT 通过，但 MSVC 编译失败。
2. UHT 先因反射声明失败，导致普通 C++ 编译尚未开始。
3. 同名反射头或同名类型在 UHT 阶段直接阻断 Target。

排错时必须先识别日志前缀和失败层级。

---

## 7. C++ 编译器：每个翻译单元独立编译

预处理器展开：

- `#include`；
- 宏；
- 条件编译；
- `generated.h` 内容。

每个 `.cpp` 连同展开后的头文件形成一个翻译单元，然后被 MSVC 编译为 `.obj`。

常见编译错误：

- 类型不完整；
- 成员不存在；
- 模板参数不兼容；
- 访问权限错误；
- 函数声明和定义不一致；
- include 缺失；
- UE 版本 API 差异。

这类错误和 UHT 错误不同：它们通常带有 C++ 文件、行号和 MSVC 错误代码，例如 `C2039`、`C2665`。

---

## 8. 链接器：把目标文件组合成模块

编译成功只证明每个翻译单元能够独立生成 `.obj`。链接器还要解析跨文件、跨模块符号。

常见链接错误：

- 声明了函数但没有定义；
- `Build.cs` 缺少提供符号的模块依赖；
- 跨 DLL 类型缺少正确的 `MODULENAME_API`；
- Debug/Development 或平台产物混用；
- 模块实现宏缺失。

编辑器的模块化构建通常会输出：

~~~text
Binaries/Win64/UnrealEditor-EscapeGame.dll
Binaries/Win64/UnrealEditor-EscapeGameEditor.dll
~~~

`ESCAPEGAME_API`、`ESCAPEGAMEEDITOR_API` 在构建所属模块时展开为导出，在其他模块使用时展开为导入。

---

## 9. 模块加载：DLL 进入 Unreal Editor

模块需要实现入口。

运行时主模块使用：

~~~cpp
IMPLEMENT_PRIMARY_GAME_MODULE(FDefaultGameModuleImpl, EscapeGame, "EscapeGame");
~~~

Editor 模块使用：

~~~cpp
IMPLEMENT_MODULE(FDefaultModuleImpl, EscapeGameEditor);
~~~

UE 的 ModuleManager 根据 Target、模块描述和 LoadingPhase 加载 DLL。

`Binaries/Win64/UnrealEditor.modules` 记录当前 BuildId 与模块文件映射。例如正常冷编译后应指向：

~~~text
EscapeGame       -> UnrealEditor-EscapeGame.dll
EscapeGameEditor -> UnrealEditor-EscapeGameEditor.dll
~~~

若它指向 `UnrealEditor-EscapeGame-8130.dll`、`UnrealEditor-EscapeGameEditor-0001.dll` 一类编号文件，说明当前清单引用的是 Hot Reload 产物。

---

## 10. 从 C++ 类到 UClass

以 `UAnimNotify_CheckChargedAttack` 为例：

~~~cpp
UCLASS()
class UAnimNotify_CheckChargedAttack : public UAnimNotify
{
    GENERATED_BODY()
};
~~~

其生成代码包含：

~~~text
GetPrivateStaticClass
Z_Construct_UClass_UAnimNotify_CheckChargedAttack
FClassRegistrationInfo
FRegisterCompiledInInfo
~~~

模块加载时，这些注册信息让 UE 建立：

~~~text
/Script/EscapeGame.AnimNotify_CheckChargedAttack
~~~

这个路径由模块名和不带 `U` 前缀的反射类名组成。蓝图和资产通过稳定的 UObject 路径引用类型，而不是直接保存一个 C++ 内存地址。

---

## 11. CDO：类默认对象

每个 `UClass` 都有一个 Class Default Object：

~~~text
/Script/EscapeGame.Default__AnimNotify_CheckChargedAttack
~~~

CDO 的用途包括：

- 保存 C++ 构造函数与默认属性产生的类默认值；
- 作为新 UObject 实例的默认模板；
- 为编辑器 Details、蓝图默认值和序列化差异提供基准。

重要结论：

1. UObject 构造函数可能为了创建 CDO 而在模块加载期执行。
2. 此时通常没有可用的游戏世界和运行时 Actor。
3. 构造函数中不应依赖关卡状态、玩家控制器或运行时单例。
4. 同一反射类路径在一个进程中只能对应一套有效的 `UClass` 与 CDO。

---

## 12. Live Coding 与旧式 Hot Reload

### 12.1 Live Coding

Live Coding 主要通过补丁修改运行进程中的机器码。它最适合：

- 普通 `.cpp` 函数体；
- 局部算法；
- 日志；
- 不改变类布局的早退和条件。

UE 可以尝试对部分 UObject 改动进行 Reinstancing，但这不代表所有反射结构变化都能稳定迁移已有的：

- `UClass`；
- CDO；
- 蓝图生成类；
- 已实例化 UObject；
- 资产引用。

本项目采取保守规则：反射结构变化一律关闭 UE 冷编译。

### 12.2 旧式 Hot Reload

旧式 Hot Reload 常通过加载新的编号 DLL 与旧模块并存：

~~~text
UnrealEditor-EscapeGame.dll
UnrealEditor-EscapeGame-8130.dll
~~~

旧反射对象可能仍留在进程中，新 DLL 又尝试注册同一路径的类和 CDO。

典型错误：

~~~text
Cannot replace existing object of a different class.
New Object: /Script/EscapeGame.SomeClass /Script/EscapeGame.Default__SomeClass
Existing Object: /Script/EscapeGame.SomeClass /Script/EscapeGame.Default__SomeClass
~~~

显示路径相同不表示内部 `UClass*` 相同。一个可能属于旧 DLL 的注册结果，另一个属于新 DLL。

引擎在第一个冲突点立即 Fatal，因此日志反复显示同一个类，不代表该类本身是根因。

---

## 13. 冷编译、增量编译、Clean 与 Rebuild

这些词描述不同维度：

| 名称 | 含义 |
| --- | --- |
| 冷编译 | UE 进程完全关闭后，由 UBT 正常构建 |
| 增量编译 | 只执行依赖图中已过期的编译和链接 Action |
| Clean | 删除或作废现有构建产物 |
| Rebuild | Clean 后重新 Build |
| Live Coding | 在 UE 运行时生成并加载代码补丁 |
| Hot Reload | 在 UE 运行时加载带编号的新模块 DLL |

冷编译可以是增量编译。发生一次 Hot Reload 冲突，不意味着必须立即删除整个 `Binaries` 和 `Intermediate`。

推荐恢复顺序：

1. 完全关闭 UE 和崩溃窗口。
2. 确认没有 `UnrealEditor.exe` / `UnrealEditor-Cmd.exe`。
3. 构建 `Development Editor | Win64` 的 `EscapeGameEditor`。
4. 成功后重新启动 UE。
5. 只有同一冲突仍然出现，才清理旧模块与 Intermediate 构建产物并 Rebuild。

---

## 14. Configuration 应该如何选择

常用组合：

| Configuration | 特点 | 典型用途 |
| --- | --- | --- |
| Debug | Engine 与项目代码尽可能使用调试设置，开销最大；安装版引擎可能受限 | 深入调试源码版 Engine |
| Development Editor | 项目开发的默认选择 | 日常编辑器开发、Editor 工具、PIE |
| DebugGame Editor | 游戏模块更便于调试，Engine 通常仍优化 | 调试项目 C++ |
| Development | 不含 Editor 的游戏目标 | 独立运行测试 |
| Test | 接近 Shipping，但保留部分测试、统计和分析能力 | 发布候选与性能验证 |
| Shipping | 移除大量开发功能并优化 | 发布构建 |

对本项目新增 Editor Builder 后，标准人工步骤是：

~~~text
关闭 UE
  -> 构建 EscapeGameEditor / Win64 / Development
  -> 启动 UE
  -> 执行 Editor Python 脚本
  -> 检查生成的 WBP
~~~

“Development Editor”是 IDE 中常见的配置显示；传给 UBT 时，Target 名称和 Configuration 通常分别是 `EscapeGameEditor` 与 `Development`。

---

## 15. 修改类型与推荐编译方式

项目采用以下硬性规则：

| 修改类型 | UHT | 推荐方式 |
| --- | --- | --- |
| 普通 `.cpp` 函数体 | 通常不需要 | 可以 Live Coding |
| 普通 `.h` | 视内容而定 | 项目规则要求关闭 UE 冷编译 |
| 新增/删除/重命名反射类型 | 需要 | 关闭 UE 冷编译 |
| 修改反射继承关系 | 需要 | 关闭 UE 冷编译 |
| 修改 `UPROPERTY/UFUNCTION` | 需要 | 关闭 UE 冷编译 |
| 新增 WBP Editor Builder `UCLASS` | 需要 | 关闭 UE 冷编译 |
| 修改 `Build.cs/Target.cs` | 重新计算构建图 | 关闭 UE 冷编译 |
| 修改普通 Python 脚本 | 不需要 | 直接重新执行 |
| 修改 Blueprint 图表 | 不需要 C++ UHT | Blueprint Compile |
| 替换贴图或材质资产 | 不需要 C++ UHT | 保存资产，必要时编译 Shader |

保守规则的目的不是说所有头文件改动在理论上都不能热更新，而是保证项目不再把反射迁移风险当作日常工作流。

---

## 16. Python WBP Builder 为什么仍需要 C++

Unreal Python 能很好地：

- 加载资产；
- 调用反射函数；
- 执行 Editor 命令；
- 作为一键工具入口。

但 `UWidgetTree::ConstructWidget` 等核心 API 包含未完整暴露给 Python 的 C++ 模板接口。

因此本项目采用：

~~~text
Python 薄入口
  -> 调用 Editor-only UBlueprintFunctionLibrary
  -> C++ Builder 操作 UWidgetTree
  -> 编译并保存 Widget Blueprint
~~~

第一次新增 Builder 的 `UCLASS/UFUNCTION` 时必须冷编译。冷编译并重启后，Python 才能通过反射看到 snake_case 形式的函数。

如果后续只修改 Python 入口文本或参数，不涉及新的 C++ 反射声明，则不需要再次编译 C++。

---

## 17. 错误分层：先判断失败发生在哪里

| 层级 | 常见信号 | 优先检查 |
| --- | --- | --- |
| UBT / Rules | Target、ModuleRules、Rules assembly 错误 | `Target.cs`、`Build.cs`、模块发现 |
| UHT | Header、generated、重复反射类型错误 | 反射声明、头文件名、模块所有权 |
| C++ Compile | `Cxxxx`（包括 `C1083`）、模板或成员错误 | include、类型、UE 版本 API |
| Link | `LNKxxxx`、unresolved external | 函数定义、API 宏、模块依赖 |
| Module Load | DLL、BuildId、入口加载失败 | 模块清单、版本、依赖 DLL |
| Reflection/CDO | `Cannot replace existing object` | UE 进程、Hot Reload、重复类型 |
| Blueprint Compile | Blueprint GeneratedClass、节点或绑定错误 | 原生父类、节点、Widget 名称 |
| Cook | 资产引用、平台数据、Editor-only 依赖 | Cook 日志、模块边界、软引用 |
| Stage/Container | Staging Manifest、文件复制、Pak/IoStore 错误 | Stage 日志、容器设置、文件规则 |
| Platform Package | SDK、签名、平台应用包错误 | 平台工具链和打包日志 |
| Archive | 最终目录复制、路径或权限错误 | Archive 路径、磁盘空间和权限 |

不要在 UHT 失败时调试 WidgetTree 布局，也不要把模块加载期的 CDO Fatal 当成业务类函数体错误。

---

## 18. 本项目这次 CDO 冲突的证据与最可能链条

现有证据包括：

- 全源码搜索确认 `UAnimNotify_CheckChargedAttack` 只有一份定义；
- Fatal 中 New/Existing 的模块、类名和 CDO 路径完全相同；
- 崩溃后冷编译前，模块清单曾指向带编号的 `EscapeGame` 与 `EscapeGameEditor` DLL；
- 完全退出 UE 并冷编译后，模块清单恢复为无编号 DLL，问题消失。

这些证据支持下面的最可能链条，但不应把“UE 开启时发起构建”直接等同于“必然生成编号 DLL”。UE 5.7 在活动的 Live Coding 会话中通常会拒绝普通 IDE Build；只有构建进入旧式 Hot Reload 路径，或者已有编号模块仍被清单选择时，才会出现相应的并存风险。

~~~text
新增 WBP Editor Builder
  -> 新增 UCLASS / UFUNCTION
  -> UHT 生成新的 Editor 模块反射代码
  -> UE 运行期间发起构建
  -> 构建进入旧式 Hot Reload 路径，或继续选择已有编号模块
  -> 旧 EscapeGame UClass / CDO 仍在进程中
  -> 新模块按固定注册顺序注册原生类
  -> 首先撞到 Default__AnimNotify_CheckChargedAttack
  -> CoreUObject 为保护 UObject 唯一性触发 Fatal
~~~

`UAnimNotify_CheckChargedAttack` 源码只有一份。结合现有证据，它是稳定注册顺序中第一个被检测到的冲突点，而不是最近修改或重复定义的类。

冷编译后 `UnrealEditor.modules` 重新指向无编号 DLL，说明旧 Hot Reload 模块状态已经退出当前构建清单。

---

## 19. 推荐的日常工作流

### 19.1 普通游戏逻辑函数体

~~~text
确认只修改 .cpp 函数体
  -> Live Coding
  -> 在 PIE 中验证
~~~

### 19.2 反射或模块改动

~~~text
写代码
  -> 关闭 UE
  -> 确认 UE 进程退出
  -> Development Editor 冷编译
  -> 启动 UE
  -> 验证 Blueprint / Python / PIE
~~~

### 19.3 自动装配 WBP

~~~text
设计 WidgetTree 与资产契约
  -> 写 Editor Builder 和 Python 薄入口
  -> 关闭 UE 冷编译一次
  -> 重启 UE
  -> 执行 Python
  -> 检查 Designer
  -> 重复执行验证幂等重建
~~~

Agent 只负责代码、脚本和验证说明，不主动替开发者运行 UE C++ 编译。

---

## 20. 阅读本项目源码的建议顺序

1. `EscapeGame.uproject`：找 Runtime / Editor 模块和插件。
2. `Source/EscapeGame.Target.cs`：看 Game Target。
3. `Source/EscapeGameEditor.Target.cs`：看 Editor Target 为什么包含两个模块。
4. `Source/EscapeGame/EscapeGame.Build.cs`：看 Runtime 模块依赖。
5. `Source/EscapeGameEditor/EscapeGameEditor.Build.cs`：看 Editor 工具依赖。
6. `Source/EscapeGame/Core/EscapeGame.cpp`：看主模块入口。
7. `Source/EscapeGameEditor/Private/EscapeGameEditorModule.cpp`：看 Editor 模块入口。
8. 一个包含 `UCLASS` 的头文件。
9. `Intermediate/.../UHT/<Class>.gen.cpp`：对应观察 UHT 生成结果。
10. `Binaries/Win64/UnrealEditor.modules`：观察当前模块文件映射。

不要修改 `Intermediate` 内的生成代码。

---

## 21. 练习

### 练习一：预测构建阶段

分别判断下列修改会经过哪些阶段：

1. 只修改 `UAnimNotify_CheckChargedAttack::Notify` 函数体。
2. 为该类增加一个 `UPROPERTY(EditAnywhere) float HoldTime`。
3. 新增一个带 `UCLASS` 的 Editor Builder。
4. 只修改 `create_quest_journal_widget.py` 的日志文字。
5. 只替换 `T_Menu.uasset`。

参考判断：

| 修改 | 主要阶段 |
| --- | --- |
| Notify 函数体 | UBT 增量判断 -> C++ Compile -> Link |
| 新增 UPROPERTY | UBT -> UHT -> C++ Compile -> Link -> 冷启动注册 |
| 新增 Builder UCLASS | UBT -> UHT -> Editor Module Compile/Link -> 冷启动注册 |
| Python 日志 | 重新执行 Python，不需要 C++ Build |
| 替换贴图 | 资产保存；打包时再 Cook |

### 练习二：追踪一个 UClass

选择 `UAnimNotify_CheckChargedAttack`：

1. 在源码头中找到 `UCLASS` 与 `GENERATED_BODY`。
2. 在 UHT 生成文件中找到 `GetPrivateStaticClass`。
3. 找到 `Z_Construct_UClass_UAnimNotify_CheckChargedAttack`。
4. 找到 `FRegisterCompiledInInfo`。
5. 写出它的类路径和 CDO 路径。

答案：

~~~text
Class: /Script/EscapeGame.AnimNotify_CheckChargedAttack
CDO:   /Script/EscapeGame.Default__AnimNotify_CheckChargedAttack
~~~

### 练习三：识别错误层级

看到错误后先给它分类：

- `Two headers with the same name is not allowed` -> UHT。
- `C2039: xxx is not a member` -> C++ Compile。
- `LNK2019 unresolved external symbol` -> Link。
- `Cannot replace existing object of a different class` -> Module Load / Reflection。
- `Unknown Cook Failure` -> 继续向前找 Cook 日志中的首个具体错误。

---

## 22. 最终心智模型

把 UE C++ 类看成两部分：

~~~text
普通 C++ 部分
  函数机器码、对象内存布局、链接符号

UE 反射部分
  UClass、FProperty、UFunction、序列化、CDO、蓝图与资产引用
~~~

普通编译器负责第一部分；UHT 生成第二部分所需的 C++ 胶水；模块加载时，生成代码把第二部分注册进 CoreUObject。

因此反射修改不能只问“C++ 能不能编过”，还必须问：

> 当前 UE 进程是否已经持有旧版 UClass、CDO、蓝图生成类和对象实例？

这就是冷编译规则背后的底层原因。

---

## 相关项目文档

- `Docs/AI_Memory/collaboration_rules.md`：项目强制编译边界。
- `Docs/Reference/Debugging/umg_builder_and_reflection_debug_lessons.md`：WBP Builder、UHT 与反射冲突排障。
- `Docs/DevelopmentLogs/2026-07-30.md`：`Default__AnimNotify_CheckChargedAttack` 实际案例。
- `Docs/DevelopmentLogs/2026-07-26.md`：插件迁移后的重复反射源码案例。
