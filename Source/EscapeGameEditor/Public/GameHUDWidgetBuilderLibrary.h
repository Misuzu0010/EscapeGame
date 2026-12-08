#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"

#include "GameHUDWidgetBuilderLibrary.generated.h"

/**
 * 主战斗 HUD（WBP_HUD）与全套 5 大系统 14 个 UI_v2 蓝图控件的一键确定性装配库。
 */
UCLASS()
class ESCAPEGAMEEDITOR_API UGameHUDWidgetBuilderLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	/** 按《星月断章》(UI_v2) 视觉规范重建并保存 /Game/UI/Inventory/WBP_HUD。 */
	UFUNCTION(BlueprintCallable, Category = "Editor|HUD UI")
	static bool BuildGameHUDWidgets();

	/** 在指定 /Game/... 目录下构建 WBP_HUD（供自动化测试与沙盒校验使用）。 */
	UFUNCTION(BlueprintCallable, Category = "Editor|HUD UI")
	static bool BuildGameHUDWidgetsAtPath(
		const FString& AssetDirectory,
		FString& OutError);

	/** 按依赖顺序一键重建并保存全部 5 套系统（任务、对话、背包、属性、主 HUD）共 14 个 WBP。 */
	UFUNCTION(BlueprintCallable, Category = "Editor|UI")
	static bool BuildAllEscapeUIv2Widgets(FString& OutSummary);
};
