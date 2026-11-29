#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Inventory/ItemData.h"
#include "Inventory/UI/InventorySlotWidgetPool.h"
#include "Styling/SlateTypes.h"
#include "TimerManager.h"
#include "InventoryMenuWidget.generated.h"

class UButton;
class UWrapBox;
class UCanvasPanel;
class UComboBoxString;
class UEditableTextBox;
class UTextBlock;
class UImage;
class UBorder;
class USpinBox;
class UProgressBar;
class UScrollBox;
class UInventoryComponent;
class UInventorySlotWidget;

/** 背包视图协调器：只负责筛选、选择、显示和调用组件命令。 */
UCLASS()
class ESCAPEGAME_API UInventoryMenuWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	UInventoryMenuWidget(const FObjectInitializer& ObjectInitializer);
	virtual void ReleaseSlateResources(bool bReleaseChildren) override;

	UFUNCTION(BlueprintCallable, Category = "Inventory")
	void InitializeInventory(UInventoryComponent* InventoryComp);

protected:
	/** 兼容现有蓝图的第一个分类页签，功能为装备筛选。 */
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UButton> FooterEquipmentButton;

	/** 关闭背包。 */
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UButton> FooterCloseButton;

	/** 动态格子容器。 */
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UWrapBox> ItemGrid;

	/** 现有格子蓝图类。 */
	UPROPERTY(EditDefaultsOnly, Category = "Inventory", meta = (DisplayName = "背包格子控件类"))
	TSubclassOf<UInventorySlotWidget> SlotWidgetClass;

	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;
	virtual FReply NativeOnPreviewKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent) override;
	virtual FReply NativeOnKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent) override;
	virtual FReply NativeOnMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) override;
	virtual FReply NativeOnMouseButtonUp(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) override;
	virtual FReply NativeOnMouseWheel(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) override;

private:
	/** 所属背包弱引用，重新注入和关闭时解绑旧组件。 */
	TWeakObjectPtr<UInventoryComponent> InventoryRef;
	/** 按筛选结果领取/归还格子的实例池，保留空闲格子供后续刷新复用。 */
	UPROPERTY(Transient)
	FInventorySlotWidgetPool SlotPool;
	/** 常驻滚动容器；内容增减时复用同一个容器和下滑条。 */
	UPROPERTY(Transient)
	TObjectPtr<UScrollBox> ItemScrollBox;
	/** 同一显示集合刷新时保留的位置。 */
	float SavedGridScrollOffset = 0.0f;
	/** 切换筛选或排序后要求回到列表顶部。 */
	bool bResetGridScroll = true;
	/** 合并同一帧多次刷新，布局更新后校正滚动范围。 */
	FTimerHandle GridScrollRefreshHandle;
	/** 当前可见顺序映射到真实槽位。 */
	TArray<int32> VisibleIndices;
	/** 分类页签按钮，依次为装备、消耗品、工具、任务、其他。 */
	UPROPERTY(Transient)
	TArray<TObjectPtr<UButton>> CategoryButtons;
	/** 各分类未选中时的原生三态样式。 */
	UPROPERTY(Transient)
	TArray<FButtonStyle> CategoryNormalStyles;
	/** 各分类选中时的样式缓存，筛选刷新不重复加载素材。 */
	UPROPERTY(Transient)
	TArray<FButtonStyle> CategorySelectedStyles;
	/** 底部操作按钮，依次为排序、拆分、丢弃、标记、关闭。 */
	UPROPERTY(Transient)
	TArray<TObjectPtr<UButton>> ActionButtons;
	/** 真实输入框，替代原本不可输入的 SearchButton。 */
	UPROPERTY(Transient)
	TObjectPtr<UEditableTextBox> SearchInput;
	/** 侧栏下拉框：排序、类型、堆叠数量、玩家标记。 */
	UPROPERTY(Transient)
	TArray<TObjectPtr<UComboBoxString>> FilterCombos;
	/** 选中物品名称。 */
	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> DetailName;
	/** 选中物品类型及数量。 */
	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> DetailMeta;
	/** 选中物品描述，复用既有 Description。 */
	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> DetailDescription;
	/** 右侧物品大图，保持源比例。 */
	UPROPERTY(Transient)
	TObjectPtr<UImage> DetailIcon;
	/** 使用当前选中物品。 */
	UPROPERTY(Transient)
	TObjectPtr<UButton> UseButton;
	/** 独立的角色属性菜单入口。 */
	UPROPERTY(Transient)
	TObjectPtr<UButton> EquipmentMenuButton;
	/** 筛选结果为空时的提示。 */
	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> EmptyText;
	/** 操作提示及结果。 */
	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> StatusText;
	/** 真实的已用格数。 */
	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> CapacityText;
	/** 格子占用比例条。 */
	UPROPERTY(Transient)
	TObjectPtr<UProgressBar> CapacityBar;
	/** 全屏命中遮罩，确认期间阻止后台按钮和拖拽。 */
	UPROPERTY(Transient)
	TObjectPtr<UBorder> ModalShield;
	/** 数量确认面板。 */
	UPROPERTY(Transient)
	TObjectPtr<UBorder> ModalPanel;
	/** 确认面板标题。 */
	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> ModalTitle;
	/** 确认面板说明。 */
	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> ModalDescription;
	/** 拆分或丢弃的整数数量。 */
	UPROPERTY(Transient)
	TObjectPtr<USpinBox> AmountInput;
	/** 确认提交操作。 */
	UPROPERTY(Transient)
	TObjectPtr<UButton> ConfirmButton;
	/** 取消当前操作。 */
	UPROPERTY(Transient)
	TObjectPtr<UButton> CancelButton;
	/** 当前选中的真实槽位。 */
	int32 SelectedIndex = INDEX_NONE;
	/** 选中身份校验，外部交换或耗尽时清除过期选择。 */
	FName SelectedItemId;
	/** 当前分类；INDEX_NONE 表示全部，再点已选分类恢复全部。 */
	int32 ActiveCategory = INDEX_NONE;
	/** 显示排序：原槽位、名称、类型、数量降序。 */
	int32 SortMode = 0;
	/** 类型筛选，零为全部，其余与 EItemType 顺序对应。 */
	int32 TypeFilter = 0;
	/** 数量筛选：全部、单件、堆叠。 */
	int32 QuantityFilter = 0;
	/** 标记筛选：全部、已标记、未标记。 */
	int32 MarkFilter = 0;
	/** 已去除首尾空格的搜索词。 */
	FString SearchQuery;
	/** 确认动作：零无动作，一拆分，二丢弃。 */
	int32 PendingAction = 0;
	/** 确认时锁定的来源槽位。 */
	int32 PendingIndex = INDEX_NONE;
	/** 确认时锁定的物品快照，防止外部更新后误操作。 */
	FItemStack PendingStack;
	/** 程序同步下拉框时避免回调递归刷新。 */
	bool bUpdatingControls = false;
	/** 当前 WidgetTree 是否已装配运行时辅助控件。 */
	bool bViewBuilt = false;

	void BuildInteractionView();
	void BuildConfirmationPanel(UCanvasPanel* Canvas);
	void ConfigureGridScrollBox();
	void QueueGridScrollRefresh();
	void ApplyGridScrollOffset();
	UFUNCTION() void HandleGridScrolled(float CurrentOffset);
	bool MatchesFilters(const FItemStack& Stack) const;
	void SetCategory(int32 Category);
	void RefreshSelection();
	void SetStatus(const FString& Message);
	void OpenAmountDialog(int32 Action);
	void CloseAmountDialog();
	const FItemStack* GetSelectedStack() const;

	UFUNCTION() void RefreshInventory();
	UFUNCTION() void HandleSlotSelected(int32 SlotIndex);
	UFUNCTION() void HandleEquipmentButtonClicked();
	UFUNCTION() void HandleConsumablesClicked();
	UFUNCTION() void HandleToolsClicked();
	UFUNCTION() void HandleQuestItemsClicked();
	UFUNCTION() void HandleMiscClicked();
	UFUNCTION() void HandleCloseButtonClicked();
	UFUNCTION() void HandleAttributesClicked();
	UFUNCTION() void HandleSortClicked();
	UFUNCTION() void HandleSplitClicked();
	UFUNCTION() void HandleDiscardClicked();
	UFUNCTION() void HandleMarkClicked();
	UFUNCTION() void HandleUseClicked();
	UFUNCTION() void HandleFilterClicked();
	UFUNCTION() void HandleSearchChanged(const FText& Text);
	UFUNCTION() void HandleSortChanged(FString SelectedItem, ESelectInfo::Type SelectionType);
	UFUNCTION() void HandleTypeChanged(FString SelectedItem, ESelectInfo::Type SelectionType);
	UFUNCTION() void HandleQuantityChanged(FString SelectedItem, ESelectInfo::Type SelectionType);
	UFUNCTION() void HandleMarkFilterChanged(FString SelectedItem, ESelectInfo::Type SelectionType);
	UFUNCTION() void HandleConfirmClicked();
	UFUNCTION() void HandleCancelClicked();
};
