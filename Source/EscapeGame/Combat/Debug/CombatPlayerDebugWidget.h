#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Combat/CombatReactionTypes.h"
#include "CombatPlayerDebugWidget.generated.h"

class APawn;
class STextBlock;
class UEscapeAbilitySystemComponent;

/** 玩家战斗只读调试面板；原生创建布局，不需要额外制作 WBP。 */
UCLASS()
class ESCAPEGAME_API UCombatPlayerDebugWidget : public UUserWidget
{
	GENERATED_BODY()

protected:
	virtual TSharedRef<SWidget> RebuildWidget() override;
	virtual void ReleaseSlateResources(bool bReleaseChildren) override;
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;

private:
	/** 低频读取当前玩家数据；切换 Pawn 时重绑事件并清空历史。 */
	void RefreshDisplay();
	/** 对称解除旧 Pawn 的受击事件订阅。 */
	void UnbindPlayer();

	/** 直接订阅选择结果，保留短于显示刷新间隔的受击与破势事件。 */
	UFUNCTION()
	void HandleReactionSelected(FCombatDamageContext DamageContext, FCombatDamageResult DamageResult,
		FDamageReactionSelection Selection);

	/** 只缓存当前控制的 Pawn，避免逐帧遍历场景。 */
	TWeakObjectPtr<APawn> ObservedPawn;
	/** 当前订阅的 GAS ASC；切换角色及销毁面板时解除受击反应委托。 */
	TWeakObjectPtr<UEscapeAbilitySystemComponent> ObservedASC;
	/** 原生 Slate 文本控件，随 Slate 资源一起释放。 */
	TSharedPtr<STextBlock> DebugText;
	/** 以 10 Hz 刷新数值的计时器，不启用逐帧 Widget Tick。 */
	FTimerHandle RefreshTimerHandle;
	/** 最多保留三次受击选择，便于停下战斗后查看。 */
	TArray<FString> RecentReactions;
	/** 当前 Pawn 在面板订阅期间的受击选择次数。 */
	int32 ReactionCount = 0;
	/** 当前 Pawn 在面板订阅期间选中并请求启动破势的次数。 */
	int32 HitBreakCount = 0;
	/** 当前 Pawn 在面板订阅期间选中并请求启动倒地的次数。 */
	int32 KnockDownCount = 0;
};
