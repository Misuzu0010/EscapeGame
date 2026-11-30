#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "BatchAnimRootMotionWidgetBuilderLibrary.generated.h"

class UWidgetBlueprint;

UCLASS()
class ESCAPEGAMEEDITOR_API UBatchAnimRootMotionWidgetBuilderLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	/** 将工具的原生父类和实际 Designer WidgetTree 写入 EUW 资产。 */
	UFUNCTION(BlueprintCallable, Category = "Editor|Animation Tools")
	static bool BuildBatchAnimRootMotionWidget(UWidgetBlueprint* WidgetBlueprint);
};
