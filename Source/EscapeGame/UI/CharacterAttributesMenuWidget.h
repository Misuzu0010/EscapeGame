#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "AbilitySystemComponent.h"
#include "Components/Button.h"
#include "Components/TextBlock.h"
#include "Equipment/EscapeEquipmentTypes.h"

#include "CharacterAttributesMenuWidget.generated.h"

class AEscapeGameCharacter;
class UCharacterEquipmentSlotWidget;
class UEquipmentComponent;
class UEscapeAttributeSet;
class UImage;

DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnCharacterAttributesMenuCloseRequested);

UCLASS()
class ESCAPEGAME_API UCharacterAttributesMenuWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	/** 菜单关闭请求；由 PlayerController 接管输入模式与 Viewport 状态。 */
	UPROPERTY(BlueprintAssignable, Category = "Character Attributes", meta = (DisplayName = "关闭请求事件"))
	FOnCharacterAttributesMenuCloseRequested OnCloseRequested;

	/** 设置当前角色的 GAS 属性源并立即刷新显示。 */
	UFUNCTION(BlueprintCallable, Category = "Character Attributes")
	void InitializeAttributes(UEscapeAttributeSet* InAttributeSet);

	/** 绑定当前玩家角色：同步 GAS 属性、11 槽装备组件状态与立绘显隐。 */
	UFUNCTION(BlueprintCallable, Category = "Character Attributes")
	void InitializeForCharacter(AEscapeGameCharacter* InCharacter);

	/** 根据基础战斗属性（攻击、双暴、生命、防御、耐力、架势）计算确定性综合战斗力。 */
	UFUNCTION(BlueprintPure, Category = "Character Attributes")
	static int32 ComputeCombatPower(const UEscapeAttributeSet* Attributes);

protected:
	/** 每次进入视口生命周期时开启焦点并幂等绑定关闭按钮与 11 个装备槽交互事件。 */
	virtual void NativeConstruct() override;

	/** 每次离开视口生命周期时清理按钮、装备组件与属性委托。 */
	virtual void NativeDestruct() override;

	/** 支持 Esc / 属性快捷键关闭，以及背包/任务快捷键无缝切页。 */
	virtual FReply NativeOnPreviewKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent) override;
	virtual FReply NativeOnKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent) override;
	virtual FReply NativeOnMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) override;
	virtual FReply NativeOnMouseButtonUp(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) override;

	/** 关闭菜单按钮。 */
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UButton> Button_Close;

	/** 综合战斗力数值文本（对应界面“战斗力:”标签）。 */
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UTextBlock> AttackPowerNum;

	/** 生命值数值文本。 */
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UTextBlock> LifeNum;

	/** 攻击数值文本。 */
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UTextBlock> AttackNum;

	/** 防御力数值文本。 */
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UTextBlock> DefenseNum;

	/** 暴击率数值文本；历史控件名称保留以匹配现有 WidgetTree。 */
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UTextBlock> CirtNum;

	/** 暴击伤害数值文本。 */
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UTextBlock> CritDamageNum;

	/** 可选主武器装备槽；在 WBP_CharacterAttributesMenu 中自动绑定 Slot_MainWeapon。 */
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UCharacterEquipmentSlotWidget> Slot_MainWeapon;

	/** 可选角色立绘控件；未配置纹理资源时自动折叠隐藏，避免显示默认白方块。 */
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UImage> Image_CharacterPortrait;

	/** 可选角色名标题文本块。 */
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> Text_CharacterName;

	/** 顶部统一菜单导航按钮：切换到背包界面。 */
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UButton> Button_NavInventory;

	/** 顶部统一菜单导航按钮：切换到任务日志界面。 */
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UButton> Button_NavQuest;

private:
	/** 处理关闭按钮点击并向控制器发送关闭请求。 */
	UFUNCTION()
	void HandleCloseClicked();

	/** 顶部导航页签切换至背包。 */
	UFUNCTION()
	void HandleNavInventoryClicked();

	/** 顶部导航页签切换至任务日志。 */
	UFUNCTION()
	void HandleNavQuestClicked();

	/** 响应装备组件任意槽位变动事件并刷新装备展示。 */
	UFUNCTION()
	void HandleEquipmentChanged(EEquipmentSlot ChangedSlot);

	/** 响应任意装备槽的左键或右键交互（已装备槽位执行卸下并放回背包）。 */
	UFUNCTION()
	void HandleEquipmentSlotActivated(EEquipmentSlot ClickedSlot);

	/** 任一显示属性变化时刷新所有数值文本。 */
	void HandleAttributeChanged(const FOnAttributeChangeData& ChangeData);

	/** 从当前 AttributeSet 刷新综合战力、生命及基础战斗属性文本。 */
	void RefreshAttributeTexts();

	/** 收集并绑定 WBP 中全部 11 个装备槽控件的点击委托。 */
	void BindAllEquipmentSlotWidgets();

	/** 对称解绑全部 11 个装备槽控件的点击委托。 */
	void UnbindAllEquipmentSlotWidgets();

	/** 刷新全部 11 个装备槽的图标、稀有度描边与悬浮说明，并处理空白立绘兜底隐藏。 */
	void RefreshEquipmentAndPortrait();

	/** 移除已注册的 GAS 属性变化监听。 */
	void UnbindAttributeChanges();

	/** 移除已注册的装备组件变更监听。 */
	void UnbindEquipmentChanges();

	/** 当前绑定的玩家角色弱引用，用于读取装备组件与武器回退。 */
	TWeakObjectPtr<AEscapeGameCharacter> BoundCharacter;

	/** 当前绑定的角色装备组件弱引用。 */
	TWeakObjectPtr<UEquipmentComponent> BoundEquipmentComponent;

	/** 当前菜单读取的角色属性集合。 */
	TWeakObjectPtr<UEscapeAttributeSet> AttributeSet;

	/** 当前菜单读取属性的 AbilitySystemComponent。 */
	TWeakObjectPtr<UAbilitySystemComponent> BoundAbilitySystem;

	/** 缓存全部已查找到的装备槽控件映射（最多 11 槽）。 */
	TMap<EEquipmentSlot, TWeakObjectPtr<UCharacterEquipmentSlotWidget>> SlotWidgetMap;

	/** GAS 属性变化委托句柄，用于关闭菜单时精确解绑。 */
	TArray<TPair<FGameplayAttribute, FDelegateHandle>> AttributeChangeHandles;
};
