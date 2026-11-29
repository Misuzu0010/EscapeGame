#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "AbilitySystemComponent.h"
#include "Components/Button.h"
#include "Components/TextBlock.h"

#include "CharacterAttributesMenuWidget.generated.h"

class UEscapeAttributeSet;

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

protected:
	/** 每次进入视口生命周期时绑定关闭按钮点击事件。 */
	virtual void NativeConstruct() override;

	/** 每次离开视口生命周期时清理关闭按钮委托。 */
	virtual void NativeDestruct() override;

	/** 关闭菜单按钮。 */
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UButton> Button_Close;

	/** 攻击力数值文本。 */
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

private:
	/** 处理关闭按钮点击并向控制器发送关闭请求。 */
	UFUNCTION()
	void HandleCloseClicked();

	/** 任一显示属性变化时刷新所有数值文本。 */
	void HandleAttributeChanged(const FOnAttributeChangeData& ChangeData);

	/** 从当前 AttributeSet 刷新生命及战斗属性占位值。 */
	void RefreshAttributeTexts();

	/** 移除已注册的 GAS 属性变化监听。 */
	void UnbindAttributeChanges();

	/** 当前菜单读取的角色属性集合。 */
	TWeakObjectPtr<UEscapeAttributeSet> AttributeSet;

	/** 当前菜单读取属性的 AbilitySystemComponent。 */
	TWeakObjectPtr<UAbilitySystemComponent> BoundAbilitySystem;

	/** GAS 属性变化委托句柄，用于关闭菜单时精确解绑。 */
	TArray<TPair<FGameplayAttribute, FDelegateHandle>> AttributeChangeHandles;
};
