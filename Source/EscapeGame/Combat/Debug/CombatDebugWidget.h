#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Combat/Debug/CombatDebugSubsystem.h"
#include "CombatDebugWidget.generated.h"

/**
 * 战斗调试信息 Widget。
 * Widget 只读取 WorldSubsystem 快照；具体布局和字体由 WBP 决定。
 */
UCLASS()
class ESCAPEGAME_API UCombatDebugWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	/** 获取当前性能快照供 WBP 文本绑定。 */
	UFUNCTION(BlueprintPure, Category = "Combat|Debug")
	FCombatDebugPerformanceSnapshot GetPerformanceSnapshot() const;

	/** 获取最近战斗事件供 WBP 列表绑定。 */
	UFUNCTION(BlueprintPure, Category = "Combat|Debug")
	TArray<FCombatDebugEvent> GetRecentEvents() const;

	/** 切换世界空间战斗窗口绘制。 */
	UFUNCTION(BlueprintCallable, Category = "Combat|Debug")
	void SetDrawCombatWindows(bool bEnabled);

	/** 切换锁定辅助线绘制。 */
	UFUNCTION(BlueprintCallable, Category = "Combat|Debug")
	void SetDrawTargeting(bool bEnabled);

	/** 切换攻击 Trace 绘制。 */
	UFUNCTION(BlueprintCallable, Category = "Combat|Debug")
	void SetDrawAttackTrace(bool bEnabled);
};
