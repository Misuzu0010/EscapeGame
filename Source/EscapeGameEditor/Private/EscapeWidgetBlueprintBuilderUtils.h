#pragma once

#include "CoreMinimal.h"
#include "Layout/Margin.h"
#include "Styling/SlateBrush.h"
#include "Styling/SlateTypes.h"

class FClassProperty;
class UCanvasPanel;
class UCanvasPanelSlot;
class UOverlaySlot;
class UTexture2D;
class UWidget;
class UWidgetBlueprint;
class UWidgetTree;

namespace EscapeWidgetBuilderUtils
{
	/** 既有 WidgetBlueprint 父类与期望不一致时的处理策略。 */
	enum class EParentMismatchPolicy : uint8
	{
		/** 自动修正为期望父类并标记蓝图结构变更。 */
		Reparent,
		/** 拒绝覆盖并返回不兼容错误。 */
		Reject,
		/** 暂不修改父类，由调用方在后续预检阶段统一规范化。 */
		Defer
	};

	/** 校验目标目录为合法的 /Game/... 长包路径。 */
	bool ValidateGameAssetDirectory(
		const FString& AssetDirectory,
		const TCHAR* ContextLabel,
		FString& OutError);

	/** 加载必需的 UI 纹理资源，缺失时写入明确错误信息。 */
	UTexture2D* LoadRequiredTexture(
		const TCHAR* ObjectPath,
		FString& OutError,
		const TCHAR* ContextLabel = TEXT("UI"));

	/** 预检目标对象路径上不存在与 UWidgetBlueprint 不兼容的同名对象。 */
	bool ValidateWidgetBlueprintTarget(
		const FString& AssetDirectory,
		const FString& AssetName,
		UClass* ParentClass,
		FString& OutError,
		const TCHAR* ContextLabel = TEXT("UI"));

	/** 将既有 WidgetBlueprint 的原生父类规范化为期望父类。 */
	bool NormalizeWidgetBlueprintParent(
		UWidgetBlueprint* Blueprint,
		UClass* ExpectedParentClass,
		FString& OutError);

	/** 加载或创建指定父类与路径的 WidgetBlueprint，并按策略处理父类不一致。 */
	UWidgetBlueprint* LoadOrCreateWidgetBlueprint(
		const FString& AssetDirectory,
		const FString& AssetName,
		UClass* ParentClass,
		FString& OutError,
		EParentMismatchPolicy MismatchPolicy = EParentMismatchPolicy::Reparent,
		const TCHAR* ContextLabel = TEXT("Widget Blueprint"));

	/** 为 WidgetBlueprint 分配全新的事务化 WidgetTree 以便幂等重建。 */
	UWidgetTree* ResetWidgetTree(UWidgetBlueprint* Blueprint);

	/** 构造基于纹理的 SlateBrush（默认按纹理原始像素尺寸填充 ImageSize）。 */
	FSlateBrush MakeTextureBrush(
		UTexture2D* Texture,
		ESlateBrushDrawType::Type DrawAs = ESlateBrushDrawType::Image,
		const FMargin& Margin = FMargin(0.0f),
		const FLinearColor& Tint = FLinearColor::White);

	/** 构造指定显式绘制尺寸的纹理 SlateBrush。 */
	FSlateBrush MakeTextureBrushWithSize(
		UTexture2D* Texture,
		const FVector2D& ImageSize,
		ESlateBrushDrawType::Type DrawAs = ESlateBrushDrawType::Image,
		const FMargin& Margin = FMargin(0.0f),
		const FLinearColor& Tint = FLinearColor::White);

	/** 构造全透明且不含默认纹理资源的按钮样式，适用于纯命中锚点或自定义子图层按钮。 */
	FButtonStyle MakeTransparentButtonStyle(bool bZeroPadding = true);

	/** 编译 WidgetBlueprint 并校验生成类有效、状态无错误且满足期望父类约束。 */
	bool CompileAndVerifyWidgetBlueprint(
		UWidgetBlueprint* Blueprint,
		const FString& DisplayName,
		FString& OutError,
		UClass* ExpectedParentClass = nullptr);

	/** 将控件添加到 CanvasPanel 的左上角绝对定位槽位。 */
	UCanvasPanelSlot* AddToCanvas(
		UCanvasPanel* Canvas,
		UWidget* Widget,
		const FVector2D& Position,
		const FVector2D& Size,
		int32 ZOrder = 0);

	/** 将控件添加到 CanvasPanel 的全屏拉伸填充槽位。 */
	UCanvasPanelSlot* AddFillToCanvas(
		UCanvasPanel* Canvas,
		UWidget* Widget,
		int32 ZOrder = 0);

	/** 将 OverlaySlot 设置为水平/垂直双向填充并应用内边距。 */
	void FillOverlaySlot(
		UOverlaySlot* Slot,
		const FMargin& Padding = FMargin(0.0f));

	/** 反射查找指定原生类上的必需 UClass 属性。 */
	FClassProperty* FindRequiredClassProperty(
		UClass* NativeOwnerClass,
		const TCHAR* PropertyName,
		FString& OutError);

	/** 将目标 WidgetBlueprint 生成类 CDO 上的指定 UClass 属性配置为目标类并标脏。 */
	bool SetWidgetClassProperty(
		UWidgetBlueprint* TargetBlueprint,
		FClassProperty* ClassProperty,
		UClass* ConfiguredClass,
		const TCHAR* PropertyName,
		FString& OutError);

	/** 查找并配置目标 WidgetBlueprint 生成类 CDO 上的指定 UClass 属性。 */
	bool ConfigureWidgetClassProperty(
		UWidgetBlueprint* TargetBlueprint,
		UClass* NativeOwnerClass,
		const TCHAR* PropertyName,
		UClass* ConfiguredClass,
		FString& OutError);

	/** 统一保存一组已构建资产对应的最外层包。 */
	bool SaveAssetPackages(
		const TArray<UObject*>& Assets,
		const FString& AssetDirectory,
		const TCHAR* ContextLabel,
		FString& OutError);

	/** 保存单个已构建资产对应的最外层包。 */
	bool SaveAssetPackage(
		UObject* Asset,
		const FString& AssetDirectory,
		const TCHAR* ContextLabel,
		FString& OutError);
}
