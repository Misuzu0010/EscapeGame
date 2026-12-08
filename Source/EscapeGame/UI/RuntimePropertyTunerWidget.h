// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "InputCoreTypes.h"
#include "UI/RuntimePropertyTunerModel.h"
#include "RuntimePropertyTunerWidget.generated.h"

class AActor;
class SBackgroundBlur;
class SBorder;
class SBox;
class SButton;
class SEditableTextBox;
class SScrollBox;
class STextBlock;
class SVerticalBox;
struct FRuntimePropertyTunerStyle;
enum class ECombatCameraFeedback : uint8;

DECLARE_DELEGATE(FOnPropertyTunerStateChanged);

/**
 * 通用运行时反射参数悬浮调优面板（《星月断章》深曜石鎏金视觉风格）。
 * 纯原生 Slate 实现，零 WBP 资产依赖，采用「核心自研参数区 → 战斗数值区（GAS）→ 引擎基座核心参数」
 * 三段式清晰卡片排版，支持自由拖拽、边角缩放、半透明预览、玩家/敌人 GAS 数值直调与快捷测试、
 * 实时搜索、嵌套结构体展开、资产下钻检视、震动试播、单项/全量还原、剪贴板导出与编辑器 CDO 同步。
 */
UCLASS()
class ESCAPEGAME_API URuntimePropertyTunerWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	URuntimePropertyTunerWidget(const FObjectInitializer& ObjectInitializer);
	virtual ~URuntimePropertyTunerWidget() override;

	/** 请求关闭面板（由控制器统一切回游戏输入模式）。 */
	FOnPropertyTunerStateChanged OnCloseRequested;

	/** 用户切换“锁定游戏输入”开关时通知控制器刷新 InputMode。 */
	FOnPropertyTunerStateChanged OnInputLockToggled;

	/** 设置触发关闭的快捷键（与控制器配置保持一致）。 */
	void SetToggleKey(const FKey& InToggleKey) { ToggleKey = InToggleKey; }

	/** 当前是否要求锁定底层角色移动与视角旋转（默认 false：允许一边移动/锁定一边拖滑块）。 */
	bool WantsLockGameplayInput() const { return bLockGameplayInput; }

	/** 面板当前是否处于可见打开状态。 */
	bool IsTunerOpen() const { return GetVisibility() != ESlateVisibility::Collapsed && GetVisibility() != ESlateVisibility::Hidden; }

	/** 打开面板时刷新对象目录与属性列表。 */
	void RefreshAllTargets();

	/** 暴露只读统计供自动化测试校验。 */
	int32 GetModifiedPropertyCount() const { return Model.GetModifiedCount(); }
	const FRuntimePropertyTunerModel& GetModel() const { return Model; }

protected:
	virtual TSharedRef<SWidget> RebuildWidget() override;
	virtual void ReleaseSlateResources(bool bReleaseChildren) override;
	virtual void NativeConstruct() override;
	virtual FReply NativeOnPreviewKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent) override;

private:
	/** 初始化持久存在的 Slate 样式表与圆角画刷，保证整个控件生命周期内指针有效。 */
	void EnsureStyleInitialized();

	/** 刷新侧边栏导航列表与当前选中目标。 */
	void RebuildSidebar();

	/** 刷新右侧属性检视区（严格按「核心自研 → 战斗数值 GAS → 引擎基座核心 → 引擎进阶」三段式卡片渲染）。 */
	void RebuildInspector();

	/** 构建右侧顶部的当前视图摘要与各层级数量统计条。 */
	TSharedRef<SWidget> BuildInspectorOverviewBar(
		int32 ProjectCount,
		int32 CombatStatCount,
		int32 EngineCoreCount,
		int32 EngineExtendedCount) const;

	/** 构建战斗数值（GAS）专属一键测试动作条（满血满耐 / 一键破架势 / 半血转阶段 / 1HP 残血 / 满架势）。 */
	TSharedRef<SWidget> BuildCombatQuickActionStrip(AActor* TargetActor);

	/** 构建单个层级区块（含层级标题头、折叠开关与内部对象/分组卡片）。 */
	void AppendTierSection(
		ERuntimeTunerPropertyTier Tier,
		const TArray<FRuntimeTunerPropertyEntry>& TierEntries,
		bool bHasHigherPriorityContent);

	/** 刷新震动试播快捷栏可见性。 */
	void UpdateQuickPreviewVisibility();

	/** 渲染单个属性编辑行（含已修改金边指示、中文名+英文标识、对应类型控件、单项重置按钮）。 */
	TSharedRef<SWidget> BuildPropertyRow(const FRuntimeTunerPropertyEntry& Entry, int32 RowIndex);

	/** 按值类型创建对应的交互控件。 */
	TSharedRef<SWidget> BuildValueEditor(const FRuntimeTunerPropertyEntry& Entry);

	/** 构建带 UE 轴向色条的浮点微调框（供 Vector/Rotator/Vector2D/LinearColor 复用）。 */
	TSharedRef<SWidget> BuildAxisSpinBox(
		const FString& AxisLabel,
		const FLinearColor& AxisColor,
		double Delta,
		TAttribute<double> ValueAttr,
		TFunction<void(double)> OnWrite);

	/** 切换选中侧边栏目标或从 ObjectLink 下钻检视资产。 */
	void SelectTargetById(const FString& TargetId, bool bClearHistory = true);
	void DrillIntoObject(UObject* TargetObject, const FString& BadgeText);
	void NavigateBack();

	/** 判断某层级/分组卡片当前是否折叠（搜索状态下自动展开全部匹配项）。 */
	bool IsTierCollapsed(ERuntimeTunerPropertyTier Tier, bool bHasHigherPriorityContent) const;
	bool IsCategoryCollapsed(const FString& CollapseKey) const;

	/** 更新窗口位置与尺寸（带视口边界安全钳制，防止拖丢）。 */
	void ApplyWindowOffsetDelta(const FVector2D& LocalDelta);
	void ApplyWindowResizeDelta(const FVector2D& LocalDelta);
	FMargin GetWindowSlotPadding() const;
	FOptionalSize GetWindowWidthOverride() const;
	FOptionalSize GetWindowHeightOverride() const;
	FLinearColor GetShellTintColor() const;

	/** 更新底部状态提示与修改计数。 */
	void SetStatusFeedback(const FString& Message, bool bIsAccent = true);
	FText GetHeaderTitleBadgeText() const;
	FText GetModifiedCountBadgeText() const;
	FText GetFooterStatusText() const;
	FSlateColor GetFooterStatusColor() const;

	/** 快捷按钮回调。 */
	FReply HandleCloseClicked();
	FReply HandleToggleCollapseClicked();
	FReply HandleToggleGhostOpacityClicked();
	FReply HandleToggleLockInputClicked();
	FReply HandleToggleOnlyModifiedClicked();
	FReply HandleToggleAllEngineClicked();
	FReply HandleRefreshClicked();
	FReply HandleClearSearchClicked();
	FReply HandleNavigateBackClicked();
	FReply HandleResetAllClicked();
	FReply HandleCopyDiffClicked();
	FReply HandleSyncToArchetypesClicked();
	FReply HandlePreviewShakeClicked(ECombatCameraFeedback Feedback);
	FReply HandleStopShakeClicked();
	FReply HandleCombatQuickActionClicked(TWeakObjectPtr<AActor> WeakActor, ERuntimeTunerCombatQuickAction Action);

	/** 通用反射数据模型。 */
	FRuntimePropertyTunerModel Model;

	/** 持久 Slate 样式资源集合（TSharedPtr 类型擦除析构，避免 .gen.cpp 依赖完整样式定义）。 */
	TSharedPtr<FRuntimePropertyTunerStyle> Style;

	/** 快捷键备份（用于在输入框聚焦时也能按 F6 关闭）。 */
	FKey ToggleKey = EKeys::F6;

	/** 当前采集到的目标目录、当前活动目标与下钻导航栈。 */
	TArray<FRuntimeTunerTargetEntry> Targets;
	FRuntimeTunerTargetEntry ActiveTarget;
	TArray<FRuntimeTunerTargetEntry> NavigationHistory;

	/** 筛选与视图状态。 */
	FString SearchFilter;
	bool bOnlyShowModified = false;
	bool bIncludeAllEngineProperties = false;
	bool bLockGameplayInput = false;
	bool bCollapsedToMiniBar = false;
	bool bGhostTranslucentMode = false;
	TSet<FString> CollapsedCategoryKeys;
	/** 用户显式切换过的层级折叠覆写表（Key = TargetId::TierIndex，Value = bCollapsed）。 */
	TMap<FString, bool> TierCollapseOverrides;

	/** 浮动窗口几何状态（默认锚定右上侧，避免遮挡屏幕中央主角与锁定目标）。 */
	FVector2D WindowOffset = FVector2D(28.f, 24.f);
	FVector2D WindowSize = FVector2D(840.f, 640.f);
	bool bInitializedDefaultPosition = false;

	/** 底部状态栏即时反馈文本。 */
	FString StatusToastMessage;
	bool bStatusToastIsAccent = false;

	/** 关键 Slate 容器引用（随 ReleaseSlateResources 清理）。 */
	TSharedPtr<SBox> RootWindowBox;
	TSharedPtr<SBackgroundBlur> BackdropBlur;
	TSharedPtr<SVerticalBox> SidebarListBox;
	TSharedPtr<SVerticalBox> InspectorListBox;
	TSharedPtr<SScrollBox> InspectorScrollBox;
	TSharedPtr<SEditableTextBox> SearchTextBox;
	TSharedPtr<SWidget> MainBodyContainer;
	TSharedPtr<SWidget> QuickPreviewRibbon;
	TSharedPtr<SWidget> BackNavButtonContainer;
	TSharedPtr<SButton> GhostOpacityButton;
	TSharedPtr<SButton> LockInputButton;
	TSharedPtr<SButton> OnlyModifiedButton;
	TSharedPtr<SButton> AllEngineButton;
};
