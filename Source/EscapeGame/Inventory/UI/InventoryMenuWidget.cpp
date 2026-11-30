#include "Inventory/UI/InventoryMenuWidget.h"

#include "Blueprint/WidgetTree.h"
#include "Brushes/SlateColorBrush.h"
#include "Character/EscapeGamePlayerController.h"
#include "Character/EscapeGameCharacter.h"
#include "EnhancedInputSubsystems.h"
#include "Engine/LocalPlayer.h"
#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/ComboBoxString.h"
#include "Components/EditableTextBox.h"
#include "Components/Image.h"
#include "Components/ProgressBar.h"
#include "Components/ScaleBox.h"
#include "Components/ScrollBox.h"
#include "Components/ScrollBoxSlot.h"
#include "Components/SpinBox.h"
#include "Components/TextBlock.h"
#include "Components/WrapBox.h"
#include "Combat/WeaponDefinition.h"
#include "Equipment/EquipmentDefinition.h"
#include "Inventory/InventoryComponent.h"
#include "Inventory/ItemDefinition.h"
#include "Inventory/UI/InventorySlotWidget.h"
#include "Inventory/UI/InventoryWidgetStyle.h"
#include "Engine/World.h"

namespace InventoryMenuView
{
	UCanvasPanelSlot* Place(UCanvasPanel* Canvas, UWidget* Widget, FVector2D Position, FVector2D Size, int32 ZOrder = 5)
	{
		UCanvasPanelSlot* Slot = Canvas->AddChildToCanvas(Widget);
		Slot->SetPosition(Position);
		Slot->SetSize(Size);
		Slot->SetZOrder(ZOrder);
		return Slot;
	}

	UTextBlock* MakeText(UWidgetTree* Tree, UCanvasPanel* Canvas, FName Name, FVector2D Position,
		FVector2D Size, int32 FontSize, bool bOnPaper = false)
	{
		UTextBlock* Text = Tree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), Name);
		InventoryWidgetStyle::ApplyTextStyle(Text, FontSize, bOnPaper);
		Text->SetAutoWrapText(true);
		Place(Canvas, Text, Position, Size);
		return Text;
	}

	UButton* MakeButton(UWidgetTree* Tree, UCanvasPanel* Canvas, FName Name, const FString& Label,
		FVector2D Position, FVector2D Size)
	{
		UButton* Button = Tree->ConstructWidget<UButton>(UButton::StaticClass(), Name);
		InventoryWidgetStyle::ApplySurfaceStyle(Button);
		UTextBlock* Text = Tree->ConstructWidget<UTextBlock>();
		InventoryWidgetStyle::ApplyTextStyle(Text, 17);
		Text->SetJustification(ETextJustify::Center);
		Text->SetText(FText::FromString(Label));
		Button->SetContent(Text);
		Place(Canvas, Button, Position, Size);
		return Button;
	}
}

UInventoryMenuWidget::UInventoryMenuWidget(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer), SlotPool(*this)
{
}

void UInventoryMenuWidget::ReleaseSlateResources(bool bReleaseChildren)
{
	SlotPool.ReleaseSlateResources();
	Super::ReleaseSlateResources(bReleaseChildren);
}

void UInventoryMenuWidget::InitializeInventory(UInventoryComponent* InventoryComp)
{
	if (InventoryRef.IsValid())
	{
		InventoryRef->OnInventoryUpdated.RemoveDynamic(this, &UInventoryMenuWidget::RefreshInventory);
	}
	if (InventoryRef.Get() != InventoryComp)
	{
		SelectedIndex = INDEX_NONE;
		SelectedItemId = NAME_None;
		bResetGridScroll = true;
	}
	InventoryRef = InventoryComp;
	if (InventoryRef.IsValid())
	{
		InventoryRef->OnInventoryUpdated.AddUniqueDynamic(this, &UInventoryMenuWidget::RefreshInventory);
	}
	RefreshInventory();
}

void UInventoryMenuWidget::NativeConstruct()
{
	Super::NativeConstruct();
	SetIsFocusable(true);
	BuildInteractionView();
	SlotPool.RebuildSlateResources();
	if (InventoryRef.IsValid())
	{
		InventoryRef->OnInventoryUpdated.AddUniqueDynamic(this, &UInventoryMenuWidget::RefreshInventory);
	}
	RefreshInventory();
}

void UInventoryMenuWidget::NativeDestruct()
{
	CloseAmountDialog();
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(GridScrollRefreshHandle);
	}
	if (ItemScrollBox)
	{
		SavedGridScrollOffset = ItemScrollBox->GetScrollOffset();
		ItemScrollBox->EndInertialScrolling();
	}
	SlotPool.ReleaseAll(true);
	if (InventoryRef.IsValid())
	{
		InventoryRef->OnInventoryUpdated.RemoveDynamic(this, &UInventoryMenuWidget::RefreshInventory);
	}
	Super::NativeDestruct();
}

void UInventoryMenuWidget::BuildInteractionView()
{
	if (bViewBuilt || !WidgetTree)
	{
		return;
	}
	UCanvasPanel* Canvas = Cast<UCanvasPanel>(GetWidgetFromName(TEXT("FrameCanvas")));
	if (!Canvas)
	{
		UE_LOG(LogEscapeInventory, Error, TEXT("背包交互装配失败：缺少 FrameCanvas。"));
		return;
	}
	using namespace InventoryMenuView;
	const FName CategoryNames[] = {TEXT("FooterEquipmentButton"), TEXT("PotionButton"),
		TEXT("ImproveStuffButton"), TEXT("MissionItemButton"), TEXT("RareItemButton")};
	const FString CategoryAssets[] = {TEXT("weapons"), TEXT("consumables"), TEXT("upgrade_materials"), TEXT("quest_items"), TEXT("misc")};
	const FString CategoryTips[] = {TEXT("装备：武器、防具、饰品"), TEXT("消耗品和增益道具"),
		TEXT("工具"), TEXT("钥匙和任务物品"), TEXT("全部物品")};
	for (int32 Index = 0; Index < 5; ++Index)
	{
		UButton* Button = Cast<UButton>(GetWidgetFromName(CategoryNames[Index]));
		if (!Button)
		{
			Button = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass(), CategoryNames[Index]);
			// 三态统一为 62 像素主体和 18 像素指示区，避免激活态主体被压矮。
			Place(Canvas, Button, FVector2D(318.0f + Index * 129.0f, 174.0f), FVector2D(123.0f, 80.0f * 60.0f / 62.0f));
		}
		Button->SetIsEnabled(true);
		Button->SetToolTipText(FText::FromString(CategoryTips[Index] + TEXT("；再次点击恢复全部")));
		CategoryButtons.Add(Button);
		CategoryNormalStyles.Add(InventoryWidgetStyle::CategoryStyle(CategoryAssets[Index], false));
		CategorySelectedStyles.Add(InventoryWidgetStyle::CategoryStyle(CategoryAssets[Index], true));
	}
	CategoryButtons[0]->OnClicked.AddUniqueDynamic(this, &UInventoryMenuWidget::HandleEquipmentButtonClicked);
	CategoryButtons[1]->OnClicked.AddUniqueDynamic(this, &UInventoryMenuWidget::HandleConsumablesClicked);
	CategoryButtons[2]->OnClicked.AddUniqueDynamic(this, &UInventoryMenuWidget::HandleToolsClicked);
	CategoryButtons[3]->OnClicked.AddUniqueDynamic(this, &UInventoryMenuWidget::HandleQuestItemsClicked);
	CategoryButtons[4]->OnClicked.AddUniqueDynamic(this, &UInventoryMenuWidget::HandleMiscClicked);

	const FName ActionNames[] = {TEXT("FooterSortButton"), TEXT("FooterSplitButton"), TEXT("FooterDiscardButton"), TEXT("FooterMarkButton"), TEXT("FooterCloseButton")};
	const FString ActionAssets[] = {TEXT("sort"), TEXT("split"), TEXT("discard"), TEXT("mark"), TEXT("close")};
	for (int32 Index = 0; Index < 5; ++Index)
	{
		UButton* Button = Cast<UButton>(GetWidgetFromName(ActionNames[Index]));
		if (!Button)
		{
			Button = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass(), ActionNames[Index]);
			Place(Canvas, Button, FVector2D(323.0f + Index * 216.0f, 774.0f), FVector2D(195.0f, 56.0f));
		}
		Button->SetStyle(InventoryWidgetStyle::ActionStyle(ActionAssets[Index]));
		ActionButtons.Add(Button);
	}
	ActionButtons[0]->OnClicked.AddUniqueDynamic(this, &UInventoryMenuWidget::HandleSortClicked);
	ActionButtons[1]->OnClicked.AddUniqueDynamic(this, &UInventoryMenuWidget::HandleSplitClicked);
	ActionButtons[2]->OnClicked.AddUniqueDynamic(this, &UInventoryMenuWidget::HandleDiscardClicked);
	ActionButtons[3]->OnClicked.AddUniqueDynamic(this, &UInventoryMenuWidget::HandleMarkClicked);
	ActionButtons[4]->OnClicked.AddUniqueDynamic(this, &UInventoryMenuWidget::HandleCloseButtonClicked);
	ActionButtons[0]->SetToolTipText(FText::FromString(TEXT("切换显示排序：名称 / 类型 / 数量 / 原槽位；快捷栏位置不受影响")));
	ActionButtons[4]->SetToolTipText(FText::FromString(TEXT("关闭背包（Esc 或当前背包快捷键）")));

	if (UWidget* OldSearch = GetWidgetFromName(TEXT("SearchButton")))
	{
		OldSearch->SetVisibility(ESlateVisibility::Collapsed);
	}
	SearchInput = WidgetTree->ConstructWidget<UEditableTextBox>(UEditableTextBox::StaticClass(), TEXT("InventorySearchInput"));
	FEditableTextBoxStyle SearchStyle = SearchInput->GetWidgetStyle();
	FSlateBrush Transparent;
	Transparent.DrawAs = ESlateBrushDrawType::NoDrawType;
	SearchStyle.BackgroundImageNormal = Transparent;
	SearchStyle.BackgroundImageHovered = Transparent;
	SearchStyle.BackgroundImageFocused = Transparent;
	SearchStyle.BackgroundImageReadOnly = Transparent;
	SearchStyle.ForegroundColor = FSlateColor(FLinearColor(0.95f, 0.80f, 0.50f));
	SearchStyle.TextStyle.Font.Size = 19;
	SearchInput->SetWidgetStyle(SearchStyle);
	SearchInput->SetHintText(FText::FromString(TEXT("搜索物品名称或描述")));
	SearchInput->SetRevertTextOnEscape(true);
	Place(Canvas, SearchInput, FVector2D(1062.0f, 180.0f), FVector2D(309.0f, 40.0f));
	SearchInput->OnTextChanged.AddUniqueDynamic(this, &UInventoryMenuWidget::HandleSearchChanged);
	UButton* FilterButton = Cast<UButton>(GetWidgetFromName(TEXT("ChooseButton")));
	if (!FilterButton)
	{
		FilterButton = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass(), TEXT("ChooseButton"));
		Place(Canvas, FilterButton, FVector2D(1378.0f, 179.0f), FVector2D(42.0f, 42.0f));
	}
	if (FilterButton)
	{
		FButtonStyle FilterStyle;
		FilterStyle.Normal = InventoryWidgetStyle::TextureBrush(TEXT("search/T_filter_button"));
		FilterStyle.Hovered = InventoryWidgetStyle::TextureBrush(TEXT("search/T_filter_button"), FLinearColor(1.25f, 1.2f, 0.9f));
		FilterStyle.Pressed = InventoryWidgetStyle::TextureBrush(TEXT("search/T_filter_button"), FLinearColor(0.7f, 0.8f, 1.0f));
		FilterButton->SetStyle(FilterStyle);
		FilterButton->SetIsEnabled(true);
		FilterButton->SetToolTipText(FText::FromString(TEXT("清空搜索和筛选，恢复原槽位顺序")));
		FilterButton->OnClicked.AddUniqueDynamic(this, &UInventoryMenuWidget::HandleFilterClicked);
	}

	// 避免原有静态占位文字与真实下拉框叠在一起。
	const FName OldLabels[] = {TEXT("TextBlock_42"), TEXT("TextBlock_2"), TEXT("TextBlock_1"), TEXT("TextBlock")};
	for (FName Name : OldLabels)
	{
		if (UWidget* Label = GetWidgetFromName(Name))
		{
			Label->SetVisibility(ESlateVisibility::Collapsed);
		}
	}
	const TArray<TArray<FString>> Options = {
		{TEXT("原槽位"), TEXT("按名称"), TEXT("按类型"), TEXT("按数量 ↓")},
		{TEXT("全部类型"), TEXT("钥匙"), TEXT("工具"), TEXT("消耗品"), TEXT("增益道具"), TEXT("武器"), TEXT("防具"), TEXT("饰品"), TEXT("任务物品")},
		{TEXT("全部数量"), TEXT("单件物品"), TEXT("堆叠物品")},
		{TEXT("全部标记"), TEXT("已标记 ★"), TEXT("未标记")}
	};
	bUpdatingControls = true;
	for (int32 Index = 0; Index < 4; ++Index)
	{
		UComboBoxString* Combo = WidgetTree->ConstructWidget<UComboBoxString>(UComboBoxString::StaticClass(),
			FName(*FString::Printf(TEXT("InventoryFilter%d"), Index)));
		for (const FString& Option : Options[Index])
		{
			Combo->AddOption(Option);
		}
		FComboBoxStyle ComboStyle = Combo->GetWidgetStyle();
		ComboStyle.ComboButtonStyle.ButtonStyle.Normal = Transparent;
		ComboStyle.ComboButtonStyle.ButtonStyle.Hovered = FSlateColorBrush(FLinearColor(0.2f, 0.3f, 0.5f, 0.25f));
		ComboStyle.ComboButtonStyle.ButtonStyle.Pressed = Transparent;
		ComboStyle.ComboButtonStyle.ButtonStyle.NormalPadding = FMargin(2.0f);
		ComboStyle.ComboButtonStyle.ButtonStyle.PressedPadding = FMargin(2.0f);
		Combo->SetWidgetStyle(ComboStyle);
		Combo->SetHasDownArrow(false);
		Combo->SetMaxListHeight(320.0f);
		Combo->SetSelectedIndex(0);
		Place(Canvas, Combo, FVector2D(123.0f, 415.0f + Index * 50.5f), FVector2D(150.0f, 39.0f));
		FilterCombos.Add(Combo);
	}
	bUpdatingControls = false;
	FilterCombos[0]->OnSelectionChanged.AddUniqueDynamic(this, &UInventoryMenuWidget::HandleSortChanged);
	FilterCombos[1]->OnSelectionChanged.AddUniqueDynamic(this, &UInventoryMenuWidget::HandleTypeChanged);
	FilterCombos[2]->OnSelectionChanged.AddUniqueDynamic(this, &UInventoryMenuWidget::HandleQuantityChanged);
	FilterCombos[3]->OnSelectionChanged.AddUniqueDynamic(this, &UInventoryMenuWidget::HandleMarkFilterChanged);
	FilterCombos[0]->SetToolTipText(FText::FromString(TEXT("仅排序当前视图，保留真实槽位和快捷栏")));
	FilterCombos[1]->SetToolTipText(FText::FromString(TEXT("物品类型")));
	FilterCombos[2]->SetToolTipText(FText::FromString(TEXT("按当前堆叠数量筛选")));
	FilterCombos[3]->SetToolTipText(FText::FromString(TEXT("按玩家标记筛选")));

	CapacityText = MakeText(WidgetTree, Canvas, TEXT("InventoryCapacityText"), FVector2D(98.0f, 329.0f), FVector2D(186.0f, 28.0f), 17);
	CapacityText->SetJustification(ETextJustify::Center);
	CapacityBar = WidgetTree->ConstructWidget<UProgressBar>(UProgressBar::StaticClass(), TEXT("InventoryCapacityBar"));
	CapacityBar->SetFillColorAndOpacity(FLinearColor(0.88f, 0.61f, 0.22f));
	CapacityBar->SetVisibility(ESlateVisibility::HitTestInvisible);
	Place(Canvas, CapacityBar, FVector2D(108.0f, 301.0f), FVector2D(158.0f, 8.0f));
	UTextBlock* CapacityLabel = MakeText(WidgetTree, Canvas, TEXT("InventoryCapacityLabel"), FVector2D(151.0f, 354.0f), FVector2D(125.0f, 27.0f), 16);
	CapacityLabel->SetText(FText::FromString(TEXT("背包格数")));
	EquipmentMenuButton = MakeButton(WidgetTree, Canvas, TEXT("InventoryAttributesButton"), TEXT("角色属性 (O)"), FVector2D(99.0f, 637.0f), FVector2D(176.0f, 42.0f));
	EquipmentMenuButton->OnClicked.AddUniqueDynamic(this, &UInventoryMenuWidget::HandleAttributesClicked);
	QuestJournalMenuButton = MakeButton(WidgetTree, Canvas, TEXT("InventoryQuestButton"), TEXT("任务日志 (J)"), FVector2D(99.0f, 687.0f), FVector2D(176.0f, 42.0f));
	QuestJournalMenuButton->OnClicked.AddUniqueDynamic(this, &UInventoryMenuWidget::HandleQuestJournalClicked);

	// 图标由 ScaleBox 等比缩放，避免细长物品图被压成方形。
	UScaleBox* IconScale = WidgetTree->ConstructWidget<UScaleBox>(UScaleBox::StaticClass(), TEXT("InventoryDetailIconScale"));
	IconScale->SetStretch(EStretch::ScaleToFit);
	IconScale->SetVisibility(ESlateVisibility::HitTestInvisible);
	DetailIcon = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass(), TEXT("InventoryDetailIcon"));
	IconScale->SetContent(DetailIcon);
	Place(Canvas, IconScale, FVector2D(1237.0f, 262.0f), FVector2D(160.0f, 137.0f));
	DetailName = MakeText(WidgetTree, Canvas, TEXT("InventoryDetailName"), FVector2D(1196.0f, 425.0f), FVector2D(244.0f, 40.0f), 21, true);
	DetailName->SetJustification(ETextJustify::Center);
	DetailMeta = MakeText(WidgetTree, Canvas, TEXT("InventoryDetailMeta"), FVector2D(1200.0f, 475.0f), FVector2D(236.0f, 42.0f), 16, true);
	DetailDescription = Cast<UTextBlock>(GetWidgetFromName(TEXT("Description")));
	if (!DetailDescription)
	{
		DetailDescription = MakeText(WidgetTree, Canvas, TEXT("Description"), FVector2D(1200.0f, 526.0f), FVector2D(236.0f, 128.0f), 16, true);
	}
	else
	{
		InventoryWidgetStyle::ApplyTextStyle(DetailDescription, 16, true);
		DetailDescription->SetAutoWrapText(true);
		if (UCanvasPanelSlot* DescriptionLayoutSlot = Cast<UCanvasPanelSlot>(DetailDescription->Slot))
		{
			DescriptionLayoutSlot->SetPosition(FVector2D(1200.0f, 526.0f));
			DescriptionLayoutSlot->SetSize(FVector2D(236.0f, 128.0f));
		}
	}
	UseButton = MakeButton(WidgetTree, Canvas, TEXT("InventoryUseButton"), TEXT("使用物品"), FVector2D(1217.0f, 665.0f), FVector2D(200.0f, 47.0f));
	UseButton->OnClicked.AddUniqueDynamic(this, &UInventoryMenuWidget::HandleUseClicked);
	// 长描述单独滚动，不让文字溢出到使用按钮上。
	DetailDescription->RemoveFromParent();
	UScrollBox* DescriptionScroll = WidgetTree->ConstructWidget<UScrollBox>(UScrollBox::StaticClass(), TEXT("InventoryDescriptionScroll"));
	InventoryWidgetStyle::ApplyScrollStyle(DescriptionScroll);
	UScrollBoxSlot* DescriptionLayout = CastChecked<UScrollBoxSlot>(DescriptionScroll->AddChild(DetailDescription));
	DescriptionLayout->SetHorizontalAlignment(HAlign_Fill);
	DescriptionLayout->SetPadding(FMargin(0.0f, 0.0f, 4.0f, 0.0f));
	Place(Canvas, DescriptionScroll, FVector2D(1200.0f, 526.0f), FVector2D(236.0f, 128.0f));
	EmptyText = MakeText(WidgetTree, Canvas, TEXT("InventoryEmptyText"), FVector2D(458.0f, 405.0f), FVector2D(556.0f, 100.0f), 22, true);
	EmptyText->SetJustification(ETextJustify::Center);
	StatusText = MakeText(WidgetTree, Canvas, TEXT("InventoryStatusText"), FVector2D(342.0f, 739.0f), FVector2D(797.0f, 28.0f), 15, true);
	StatusText->SetText(FText::FromString(TEXT("单击查看 · 右键使用 · 拖拽交换 · 再点分类查看全部")));

	if (ItemGrid && Cast<UCanvasPanelSlot>(ItemGrid->Slot))
	{
		UCanvasPanelSlot* OldSlot = CastChecked<UCanvasPanelSlot>(ItemGrid->Slot);
		const FVector2D Position = OldSlot->GetPosition();
		const FVector2D Size = OldSlot->GetSize();
		ItemGrid->RemoveFromParent();
		ItemScrollBox = WidgetTree->ConstructWidget<UScrollBox>(UScrollBox::StaticClass(), TEXT("InventoryGridScroll"));
		// 滚动条占用原网格内部空间，不向外扩宽压到右侧详情边框。
		Place(Canvas, ItemScrollBox, Position, Size, 3);
		UScrollBoxSlot* GridLayout = CastChecked<UScrollBoxSlot>(ItemScrollBox->AddChild(ItemGrid));
		GridLayout->SetHorizontalAlignment(HAlign_Fill);
		GridLayout->SetVerticalAlignment(VAlign_Top);
		ItemGrid->SetExplicitWrapSize(true);
		ItemGrid->SetWrapSize(FMath::Max(1.0f, Size.X - 14.0f));
	}
	else if (ItemGrid)
	{
		// 兼容设计器已预先放入 ScrollBox 的背包，不再套第二层滚动容器。
		ItemScrollBox = Cast<UScrollBox>(ItemGrid->GetParent());
	}
	ConfigureGridScrollBox();
	BuildConfirmationPanel(Canvas);
	bViewBuilt = true;
}

void UInventoryMenuWidget::ConfigureGridScrollBox()
{
	if (!ItemScrollBox)
	{
		return;
	}
	InventoryWidgetStyle::ApplyScrollStyle(ItemScrollBox);
	ItemScrollBox->OnUserScrolled.AddUniqueDynamic(this, &UInventoryMenuWidget::HandleGridScrolled);
}

void UInventoryMenuWidget::HandleGridScrolled(float CurrentOffset)
{
	SavedGridScrollOffset = FMath::Max(0.0f, CurrentOffset);
}

void UInventoryMenuWidget::QueueGridScrollRefresh()
{
	if (!ItemScrollBox)
	{
		return;
	}
	if (bResetGridScroll)
	{
		SavedGridScrollOffset = 0.0f;
		ItemScrollBox->EndInertialScrolling();
		bResetGridScroll = false;
	}
	ItemScrollBox->SetScrollOffset(SavedGridScrollOffset);
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(GridScrollRefreshHandle);
		GridScrollRefreshHandle = World->GetTimerManager().SetTimerForNextTick(
			FTimerDelegate::CreateUObject(this, &UInventoryMenuWidget::ApplyGridScrollOffset));
	}
}

void UInventoryMenuWidget::ApplyGridScrollOffset()
{
	if (!ItemScrollBox || !ItemGrid)
	{
		return;
	}
	ItemScrollBox->ForceLayoutPrepass();
	const float ViewHeight = ItemScrollBox->GetCachedGeometry().GetLocalSize().Y;
	if (ViewHeight > 0.0f)
	{
		// 使用本轮内容的期望高度，避免读取上一轮布局的 ScrollOffsetOfEnd。
		const float MaxOffset = FMath::Max(0.0f, ItemGrid->GetDesiredSize().Y - ViewHeight);
		SavedGridScrollOffset = FMath::Clamp(SavedGridScrollOffset, 0.0f, MaxOffset);
	}
	ItemScrollBox->SetScrollOffset(SavedGridScrollOffset);
}

void UInventoryMenuWidget::BuildConfirmationPanel(UCanvasPanel* Canvas)
{
	using namespace InventoryMenuView;
	ModalShield = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("InventoryModalShield"));
	ModalShield->SetBrush(FSlateColorBrush(FLinearColor(0.005f, 0.01f, 0.025f, 0.82f)));
	Place(Canvas, ModalShield, FVector2D::ZeroVector, FVector2D(1518.0f, 881.0f), 50);
	ModalPanel = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("InventoryModalPanel"));
	ModalPanel->SetBrush(FSlateColorBrush(FLinearColor(0.015f, 0.035f, 0.075f)));
	ModalPanel->SetPadding(FMargin(0.0f));
	Place(Canvas, ModalPanel, FVector2D(489.0f, 293.0f), FVector2D(540.0f, 295.0f), 51);
	UCanvasPanel* Content = WidgetTree->ConstructWidget<UCanvasPanel>();
	ModalPanel->SetContent(Content);
	ModalTitle = MakeText(WidgetTree, Content, TEXT("InventoryModalTitle"), FVector2D(30.0f, 20.0f), FVector2D(480.0f, 38.0f), 25);
	ModalTitle->SetJustification(ETextJustify::Center);
	ModalDescription = MakeText(WidgetTree, Content, TEXT("InventoryModalDescription"), FVector2D(35.0f, 72.0f), FVector2D(470.0f, 74.0f), 17);
	ModalDescription->SetJustification(ETextJustify::Center);
	AmountInput = WidgetTree->ConstructWidget<USpinBox>(USpinBox::StaticClass(), TEXT("InventoryAmountInput"));
	AmountInput->SetMinFractionalDigits(0);
	AmountInput->SetMaxFractionalDigits(0);
	AmountInput->SetDelta(1.0f);
	AmountInput->SetAlwaysUsesDeltaSnap(true);
	Place(Content, AmountInput, FVector2D(175.0f, 153.0f), FVector2D(190.0f, 43.0f));
	ConfirmButton = MakeButton(WidgetTree, Content, TEXT("InventoryConfirmButton"), TEXT("确认"), FVector2D(60.0f, 225.0f), FVector2D(185.0f, 44.0f));
	CancelButton = MakeButton(WidgetTree, Content, TEXT("InventoryCancelButton"), TEXT("取消（Esc）"), FVector2D(295.0f, 225.0f), FVector2D(185.0f, 44.0f));
	ConfirmButton->OnClicked.AddUniqueDynamic(this, &UInventoryMenuWidget::HandleConfirmClicked);
	CancelButton->OnClicked.AddUniqueDynamic(this, &UInventoryMenuWidget::HandleCancelClicked);
	ModalShield->SetVisibility(ESlateVisibility::Collapsed);
	ModalPanel->SetVisibility(ESlateVisibility::Collapsed);
}

void UInventoryMenuWidget::RefreshInventory()
{
	if (!bViewBuilt || !ItemGrid)
	{
		return;
	}
	// 打开确认窗后，物品更新立即取消旧快照，避免确认过期数量。
	if (PendingAction != EInventoryPendingModalAction::None)
	{
		CloseAmountDialog();
		SetStatus(TEXT("背包已变化，请重新选择操作数量。"));
	}
	VisibleIndices.Reset();
	int32 UsedCount = 0;
	const int32 Capacity = InventoryRef.IsValid()
		? FMath::Max(InventoryRef->InventoryCapacity, InventoryRef->Items.Num()) : 0;
	if (InventoryRef.IsValid())
	{
		FilterState.BuildVisibleSlotIndices(InventoryRef->Items, VisibleIndices, UsedCount);
	}
	// 仅领取当前筛选结果需要的格子，多余对象离开容器并归还池中。
	SlotPool.Resize(ItemGrid, SlotWidgetClass, VisibleIndices.Num());
	const auto& CachedSlots = SlotPool.GetActiveSlots();
	if (!GetSelectedStack() || !VisibleIndices.Contains(SelectedIndex))
	{
		SelectedIndex = INDEX_NONE;
		SelectedItemId = NAME_None;
	}
	for (int32 DisplayIndex = 0; DisplayIndex < CachedSlots.Num(); ++DisplayIndex)
	{
		UInventorySlotWidget* CachedSlotWidget = CachedSlots[DisplayIndex];
		CachedSlotWidget->SetSelectionMode(true);
		CachedSlotWidget->OnSlotSelected.AddUniqueDynamic(this, &UInventoryMenuWidget::HandleSlotSelected);
		const int32 RealIndex = VisibleIndices.IsValidIndex(DisplayIndex) ? VisibleIndices[DisplayIndex] : INDEX_NONE;
		CachedSlotWidget->InitSlot(InventoryRef.Get(), RealIndex);
		CachedSlotWidget->SetSelected(RealIndex != INDEX_NONE && RealIndex == SelectedIndex);
		CachedSlotWidget->SetVisibility(RealIndex != INDEX_NONE ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
	}
	for (int32 Index = 0; Index < CategoryButtons.Num(); ++Index)
	{
		CategoryButtons[Index]->SetStyle(FilterState.ActiveCategory == Index ? CategorySelectedStyles[Index] : CategoryNormalStyles[Index]);
	}
	CapacityText->SetText(FText::Format(FText::FromString(TEXT("已用 {0} / {1} 格")), FText::AsNumber(UsedCount), FText::AsNumber(Capacity)));
	CapacityBar->SetPercent(Capacity > 0 ? static_cast<float>(UsedCount) / Capacity : 0.0f);
	CapacityBar->SetFillColorAndOpacity(UsedCount >= Capacity && Capacity > 0
		? FLinearColor(0.85f, 0.22f, 0.12f) : FLinearColor(0.88f, 0.61f, 0.22f));
	EmptyText->SetText(FText::FromString(!InventoryRef.IsValid() ? TEXT("暂时无法读取背包")
		: UsedCount == 0 ? TEXT("背包还是空的\n拾取物品后会显示在这里") : TEXT("没有匹配的物品\n可点击搜索右侧按钮重置筛选")));
	EmptyText->SetVisibility(VisibleIndices.Num() == 0 || UsedCount == 0
		? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
	RefreshSelection();
	QueueGridScrollRefresh();
}

const FItemStack* UInventoryMenuWidget::GetSelectedStack() const
{
	if (!InventoryRef.IsValid() || !InventoryRef->Items.IsValidIndex(SelectedIndex))
	{
		return nullptr;
	}
	const FItemStack& Stack = InventoryRef->Items[SelectedIndex];
	return Stack.IsValidStack() && Stack.ItemData.ID == SelectedItemId ? &Stack : nullptr;
}

void UInventoryMenuWidget::RefreshSelection()
{
	if (!bViewBuilt)
	{
		return;
	}
	const FItemStack* Stack = GetSelectedStack();
	DetailName->SetText(Stack ? Stack->ItemData.ItemText.Name : FText::FromString(TEXT("物品详情")));
	DetailMeta->SetText(Stack ? FText::Format(FText::FromString(TEXT("{0}  ·  数量 {1}{2}")),
		InventoryWidgetStyle::ItemTypeText(static_cast<uint8>(Stack->ItemData.ItemType)),
		FText::AsNumber(Stack->Count), FText::FromString(Stack->bMarked ? TEXT("  ★") : TEXT(""))) : FText::GetEmpty());

	const UEquipmentDefinition* EquipDef = Stack ? Cast<UEquipmentDefinition>(Stack->ItemData.ItemLogic) : nullptr;
	const UWeaponDefinition* WeaponDef = Stack ? Cast<UWeaponDefinition>(Stack->ItemData.ItemLogic) : nullptr;
	const bool bIsEquippable = (EquipDef != nullptr) || (WeaponDef != nullptr);

	if (Stack)
	{
		if (EquipDef)
		{
			DetailDescription->SetText(EquipDef->BuildTooltipText(&Stack->ItemData, false));
		}
		else if (WeaponDef)
		{
			DetailDescription->SetText(WeaponDef->BuildTooltipText(&Stack->ItemData, false));
		}
		else
		{
			DetailDescription->SetText(Stack->ItemData.ItemText.Description);
		}
	}
	else
	{
		DetailDescription->SetText(FText::FromString(TEXT("点击一个物品查看说明。\n\n右键或双击物品可使用/装备。\n拖拽到另一格可交换位置。")));
	}

	DetailIcon->SetBrushFromTexture(Stack ? Stack->ItemData.Icon.Get() : nullptr, true);
	DetailIcon->SetVisibility(Stack && IsValid(Stack->ItemData.Icon) ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Hidden);
	const bool bHasLogic = Stack && IsValid(Stack->ItemData.ItemLogic);
	UseButton->SetIsEnabled(bHasLogic);
	if (UTextBlock* UseLabel = Cast<UTextBlock>(UseButton->GetChildAt(0)))
	{
		UseLabel->SetText(FText::FromString(bIsEquippable ? TEXT("装备物品") : TEXT("使用物品")));
	}
	UseButton->SetToolTipText(FText::FromString(!bHasLogic
		? TEXT("该物品当前无法主动使用")
		: bIsEquippable ? TEXT("穿戴选中的装备（目标槽已有装备时原位互换）") : TEXT("使用选中的物品")));
	ActionButtons[0]->SetIsEnabled(InventoryRef.IsValid() && InventoryRef->Items.Num() > 0);
	ActionButtons[1]->SetIsEnabled(Stack && InventoryRef->CanSplitStack(SelectedIndex));
	ActionButtons[2]->SetIsEnabled(Stack && InventoryRef->GetDiscardableCount(SelectedIndex) > 0);
	ActionButtons[3]->SetIsEnabled(Stack != nullptr);
	ActionButtons[4]->SetIsEnabled(true);
	ActionButtons[1]->SetToolTipText(FText::FromString(!Stack ? TEXT("先选择一个物品")
		: Stack->Count <= 1 ? TEXT("至少需要两件才能拆分") : !InventoryRef->CanSplitStack(SelectedIndex)
		? TEXT("需要一个空格才能拆分") : TEXT("选择拆分数量，拆到首个空格")));
	ActionButtons[2]->SetToolTipText(FText::FromString(!Stack ? TEXT("先选择一个物品")
		: InventoryRef->GetDiscardableCount(SelectedIndex) <= 0 ? TEXT("该物品正在使用中，暂时无法丢弃")
		: TEXT("选择数量后确认永久移除；不生成地面拾取物")));
	ActionButtons[3]->SetToolTipText(FText::FromString(Stack && Stack->bMarked ? TEXT("取消玩家标记") : TEXT("标记当前堆叠，便于筛选查找")));
	ActionButtons[3]->SetBackgroundColor(Stack && Stack->bMarked ? FLinearColor(1.35f, 1.15f, 0.65f) : FLinearColor::White);
	const auto& CachedSlots = SlotPool.GetActiveSlots();
	for (int32 Index = 0; Index < CachedSlots.Num(); ++Index)
	{
		CachedSlots[Index]->SetSelected(VisibleIndices.IsValidIndex(Index) && VisibleIndices[Index] == SelectedIndex);
	}
}

void UInventoryMenuWidget::SetStatus(const FString& Message)
{
	if (StatusText)
	{
		StatusText->SetText(FText::FromString(Message));
	}
}

void UInventoryMenuWidget::HandleSlotSelected(int32 SlotIndex)
{
	if (PendingAction != EInventoryPendingModalAction::None)
	{
		return;
	}
	SelectedIndex = SlotIndex;
	SelectedItemId = InventoryRef.IsValid() && InventoryRef->Items.IsValidIndex(SlotIndex)
		? InventoryRef->Items[SlotIndex].ItemData.ID : NAME_None;
	RefreshSelection();
	SetStatus(TEXT("单击查看 · 右键使用 · 拖拽交换 · 再点分类查看全部"));
}

void UInventoryMenuWidget::SetCategory(int32 Category)
{
	bResetGridScroll = true;
	FilterState.ActiveCategory = FilterState.ActiveCategory == Category ? INDEX_NONE : Category;
	// 分类页签替换类型筛选，避免旧的细分类型把另一个页签筛成空集。
	FilterState.TypeFilter = 0;
	if (FilterCombos.IsValidIndex(1))
	{
		bUpdatingControls = true;
		FilterCombos[1]->SetSelectedIndex(0);
		bUpdatingControls = false;
	}
	RefreshInventory();
}

void UInventoryMenuWidget::HandleEquipmentButtonClicked() { SetCategory(0); }
void UInventoryMenuWidget::HandleConsumablesClicked() { SetCategory(1); }
void UInventoryMenuWidget::HandleToolsClicked() { SetCategory(2); }
void UInventoryMenuWidget::HandleQuestItemsClicked() { SetCategory(3); }
void UInventoryMenuWidget::HandleMiscClicked() { SetCategory(4); }

void UInventoryMenuWidget::HandleCloseButtonClicked()
{
	if (OnRequestCloseMenu.IsBound())
	{
		OnRequestCloseMenu.Broadcast();
		return;
	}
	if (AEscapeGamePlayerController* Controller = Cast<AEscapeGamePlayerController>(GetOwningPlayer()))
	{
		Controller->ToggleInventoryUI();
	}
}

void UInventoryMenuWidget::HandleAttributesClicked()
{
	if (OnRequestToggleAttributesMenu.IsBound())
	{
		OnRequestToggleAttributesMenu.Broadcast();
		return;
	}
	if (AEscapeGamePlayerController* Controller = Cast<AEscapeGamePlayerController>(GetOwningPlayer()))
	{
		Controller->ToggleCharacterAttributesUI();
	}
}

void UInventoryMenuWidget::HandleQuestJournalClicked()
{
	if (OnRequestToggleQuestJournal.IsBound())
	{
		OnRequestToggleQuestJournal.Broadcast();
		return;
	}
	if (AEscapeGamePlayerController* Controller = Cast<AEscapeGamePlayerController>(GetOwningPlayer()))
	{
		Controller->ToggleQuestJournalUI();
	}
}

void UInventoryMenuWidget::HandleSortClicked()
{
	bResetGridScroll = true;
	const uint8 NextMode = (static_cast<uint8>(FilterState.SortMode) + 1) % 4;
	FilterState.SortMode = static_cast<EInventorySortMode>(NextMode);
	bUpdatingControls = true;
	if (FilterCombos.IsValidIndex(0))
	{
		FilterCombos[0]->SetSelectedIndex(static_cast<int32>(FilterState.SortMode));
	}
	bUpdatingControls = false;
	RefreshInventory();
	SetStatus(TEXT("已更新显示顺序，快捷栏仍使用原槽位。"));
}

void UInventoryMenuWidget::HandleSearchChanged(const FText& Text)
{
	if (!bUpdatingControls)
	{
		FilterState.SearchQuery = Text.ToString().TrimStartAndEnd();
		bResetGridScroll = true;
		RefreshInventory();
	}
}

void UInventoryMenuWidget::HandleSortChanged(FString SelectedItem, ESelectInfo::Type SelectionType)
{
	if (!bUpdatingControls && FilterCombos.IsValidIndex(0))
	{
		const int32 Index = FMath::Clamp(FilterCombos[0]->FindOptionIndex(SelectedItem), 0, 3);
		FilterState.SortMode = static_cast<EInventorySortMode>(Index);
		bResetGridScroll = true;
		RefreshInventory();
	}
}

void UInventoryMenuWidget::HandleTypeChanged(FString SelectedItem, ESelectInfo::Type SelectionType)
{
	if (!bUpdatingControls && FilterCombos.IsValidIndex(1))
	{
		FilterState.TypeFilter = FMath::Max(0, FilterCombos[1]->FindOptionIndex(SelectedItem));
		bResetGridScroll = true;
		FilterState.ActiveCategory = INDEX_NONE;
		RefreshInventory();
	}
}

void UInventoryMenuWidget::HandleQuantityChanged(FString SelectedItem, ESelectInfo::Type SelectionType)
{
	if (!bUpdatingControls && FilterCombos.IsValidIndex(2))
	{
		const int32 Index = FMath::Clamp(FilterCombos[2]->FindOptionIndex(SelectedItem), 0, 2);
		FilterState.QuantityFilter = static_cast<EInventoryQuantityFilter>(Index);
		bResetGridScroll = true;
		RefreshInventory();
	}
}

void UInventoryMenuWidget::HandleMarkFilterChanged(FString SelectedItem, ESelectInfo::Type SelectionType)
{
	if (!bUpdatingControls && FilterCombos.IsValidIndex(3))
	{
		const int32 Index = FMath::Clamp(FilterCombos[3]->FindOptionIndex(SelectedItem), 0, 2);
		FilterState.MarkFilter = static_cast<EInventoryMarkFilter>(Index);
		bResetGridScroll = true;
		RefreshInventory();
	}
}

void UInventoryMenuWidget::HandleFilterClicked()
{
	bResetGridScroll = true;
	bUpdatingControls = true;
	FilterState.Reset();
	if (SearchInput)
	{
		SearchInput->SetText(FText::GetEmpty());
	}
	for (UComboBoxString* Combo : FilterCombos)
	{
		Combo->SetSelectedIndex(0);
	}
	bUpdatingControls = false;
	RefreshInventory();
	SetStatus(TEXT("已恢复全部物品和原槽位顺序。"));
}

void UInventoryMenuWidget::HandleMarkClicked()
{
	if (GetSelectedStack())
	{
		InventoryRef->ToggleStackMarked(SelectedIndex);
		SetStatus(TEXT("已更新堆叠标记。"));
	}
}

void UInventoryMenuWidget::HandleUseClicked()
{
	const FItemStack* Stack = GetSelectedStack();
	if (!Stack || !IsValid(Stack->ItemData.ItemLogic))
	{
		SetStatus(TEXT("该物品当前无法主动使用。"));
		return;
	}
	const bool bIsEquippable = Stack->ItemData.ItemLogic->IsA<UEquipmentDefinition>()
		|| Stack->ItemData.ItemLogic->IsA<UWeaponDefinition>();
	if (!bIsEquippable && !Stack->ItemData.ItemLogic->CanUse(InventoryRef->GetOwner()))
	{
		SetStatus(TEXT("当前状态不满足物品的使用条件。"));
		return;
	}
	const bool bStarted = InventoryRef->TryUseItem(SelectedIndex);
	if (bIsEquippable)
	{
		SetStatus(bStarted ? TEXT("已穿戴选中装备，属性加成已同步生效。") : TEXT("当前无法穿戴该装备：请检查战斗状态、槽位配置或背包空间。"));
		return;
	}
	SetStatus(bStarted ? TEXT("已发起物品使用。") : TEXT("当前无法使用该物品：请检查状态、冷却或可用库存。"));
}

void UInventoryMenuWidget::HandleSplitClicked() { OpenAmountDialog(EInventoryPendingModalAction::Split); }
void UInventoryMenuWidget::HandleDiscardClicked() { OpenAmountDialog(EInventoryPendingModalAction::Discard); }

void UInventoryMenuWidget::OpenAmountDialog(EInventoryPendingModalAction Action)
{
	const FItemStack* Stack = GetSelectedStack();
	const bool bIsSplit = Action == EInventoryPendingModalAction::Split;
	if (!Stack || Action == EInventoryPendingModalAction::None
		|| (bIsSplit && !InventoryRef->CanSplitStack(SelectedIndex)))
	{
		return;
	}
	const int32 Maximum = bIsSplit ? Stack->Count - 1 : InventoryRef->GetDiscardableCount(SelectedIndex);
	if (Maximum <= 0)
	{
		return;
	}
	PendingAction = Action;
	PendingIndex = SelectedIndex;
	PendingStack = *Stack;
	ModalTitle->SetText(FText::FromString(bIsSplit ? TEXT("拆分物品") : TEXT("确认丢弃物品")));
	ModalDescription->SetText(FText::Format(FText::FromString(bIsSplit
		? TEXT("{0}\n选择拆出的数量，将放入首个空格。")
		: TEXT("{0}\n确认后永久移除所选数量，不会掉落到地面。")), Stack->ItemData.ItemText.Name));
	AmountInput->SetMinValue(1.0f);
	AmountInput->SetMaxValue(static_cast<float>(Maximum));
	AmountInput->SetMinSliderValue(1.0f);
	AmountInput->SetMaxSliderValue(static_cast<float>(Maximum));
	AmountInput->SetValue(bIsSplit ? static_cast<float>(FMath::Max(1, Stack->Count / 2)) : 1.0f);
	ModalShield->SetVisibility(ESlateVisibility::Visible);
	ModalPanel->SetVisibility(ESlateVisibility::Visible);
	// 丢弃默认聚焦取消，避免重复按确认键误删。
	CancelButton->SetKeyboardFocus();
}

void UInventoryMenuWidget::CloseAmountDialog()
{
	PendingAction = EInventoryPendingModalAction::None;
	PendingIndex = INDEX_NONE;
	PendingStack = FItemStack();
	if (ModalShield)
	{
		ModalShield->SetVisibility(ESlateVisibility::Collapsed);
		ModalPanel->SetVisibility(ESlateVisibility::Collapsed);
	}
}

void UInventoryMenuWidget::HandleCancelClicked()
{
	CloseAmountDialog();
	SetKeyboardFocus();
}

void UInventoryMenuWidget::HandleConfirmClicked()
{
	if (PendingAction == EInventoryPendingModalAction::None || !InventoryRef.IsValid() || !InventoryRef->Items.IsValidIndex(PendingIndex))
	{
		CloseAmountDialog();
		return;
	}
	const FItemStack& Current = InventoryRef->Items[PendingIndex];
	if (Current.ItemData.ID != PendingStack.ItemData.ID || Current.Count != PendingStack.Count || Current.bMarked != PendingStack.bMarked)
	{
		CloseAmountDialog();
		SetStatus(TEXT("物品已变化，操作已取消。"));
		return;
	}
	const EInventoryPendingModalAction Action = PendingAction;
	const int32 SourceIndex = PendingIndex;
	const int32 Amount = FMath::RoundToInt(AmountInput->GetValue());
	CloseAmountDialog();
	if (Action == EInventoryPendingModalAction::Split)
	{
		const int32 NewIndex = InventoryRef->SplitStack(SourceIndex, Amount);
		SetStatus(NewIndex != INDEX_NONE ? TEXT("已拆分到空格。") : TEXT("拆分失败：检查数量和空格。"));
	}
	else if (Action == EInventoryPendingModalAction::Discard)
	{
		const bool bRemoved = InventoryRef->DiscardFromSlot(SourceIndex, Amount);
		SetStatus(bRemoved ? TEXT("已移除指定数量。") : TEXT("丢弃失败：可用数量不足，可能正在使用中。"));
	}
	SetKeyboardFocus();
}

FReply UInventoryMenuWidget::NativeOnPreviewKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent)
{
	if (InKeyEvent.GetKey() == EKeys::Escape)
	{
		if (PendingAction != EInventoryPendingModalAction::None)
		{
			HandleCancelClicked();
		}
		else if (SearchInput && (SearchInput->HasKeyboardFocus() || SearchInput->HasFocusedDescendants()) && !SearchInput->GetText().IsEmpty())
		{
			SearchInput->SetText(FText::GetEmpty());
			SetKeyboardFocus();
		}
		else
		{
			HandleCloseButtonClicked();
		}
		return FReply::Handled();
	}
	const bool bEditingSearch = SearchInput && (SearchInput->HasKeyboardFocus() || SearchInput->HasFocusedDescendants());
	if (!bEditingSearch && PendingAction == EInventoryPendingModalAction::None)
	{
		AEscapeGamePlayerController* Controller = Cast<AEscapeGamePlayerController>(GetOwningPlayer());
		const AEscapeGameCharacter* Character = Controller ? Cast<AEscapeGameCharacter>(Controller->GetPawn()) : nullptr;
		const UEnhancedInputLocalPlayerSubsystem* Input = Controller && Controller->GetLocalPlayer()
			? Controller->GetLocalPlayer()->GetSubsystem<UEnhancedInputLocalPlayerSubsystem>() : nullptr;
		const bool bInventoryKey = Input && Character && Character->GetInventoryInputAction()
			&& Input->QueryKeysMappedToAction(Character->GetInventoryInputAction()).Contains(InKeyEvent.GetKey());
		if (bInventoryKey)
		{
			HandleCloseButtonClicked();
			return FReply::Handled();
		}
		if (Input && Character && Character->GetQuestInputAction()
			&& Input->QueryKeysMappedToAction(Character->GetQuestInputAction()).Contains(InKeyEvent.GetKey()))
		{
			HandleQuestJournalClicked();
			return FReply::Handled();
		}
		if (Input && Character && Character->GetAttributesInputAction()
			&& Input->QueryKeysMappedToAction(Character->GetAttributesInputAction()).Contains(InKeyEvent.GetKey()))
		{
			HandleAttributesClicked();
			return FReply::Handled();
		}
	}
	return Super::NativeOnPreviewKeyDown(InGeometry, InKeyEvent);
}

FReply UInventoryMenuWidget::NativeOnKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent)
{
	// 子控件先处理编辑和导航；剩余按键到此终止，避免传给角色攻击/闪避。
	return FReply::Handled();
}

FReply UInventoryMenuWidget::NativeOnMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent)
{
	if (PendingAction == EInventoryPendingModalAction::None)
	{
		SetKeyboardFocus();
	}
	return FReply::Handled();
}

FReply UInventoryMenuWidget::NativeOnMouseButtonUp(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent)
{
	return FReply::Handled();
}

FReply UInventoryMenuWidget::NativeOnMouseWheel(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent)
{
	return FReply::Handled();
}
