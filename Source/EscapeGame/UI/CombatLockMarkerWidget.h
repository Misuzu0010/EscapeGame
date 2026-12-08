#pragma once

#include "Blueprint/UserWidget.h"
#include "Styling/SlateBrush.h"
#include "CombatLockMarkerWidget.generated.h"

/** 本地玩家锁定标记；直接读取当前锁定点与目标可处决标签，绘制《星月断章》锁定准星，不拦截输入。 */
UCLASS(meta = (DisableNativeTick))
class UCombatLockMarkerWidget : public UUserWidget
{
	GENERATED_BODY()

protected:
	virtual void NativeConstruct() override;
	virtual int32 NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry,
		const FSlateRect& MyCullingRect, FSlateWindowElementList& OutDrawElements,
		int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;

private:
	FSlateBrush StandardReticleBrush;
	FSlateBrush ExecutableReticleBrush;
	bool bHasStandardTexture = false;
	bool bHasExecutableTexture = false;
};
