#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "MontageNotifyOrganizerLibrary.generated.h"

class UAnimMontage;

/**
 * 蒙太奇通知轨道整理工具库。
 * 按语义分类重建中文通知轨道、自动拆分同轨时间重叠的通知、统一同步中文 NotifyName 与配色。
 */
UCLASS()
class ESCAPEGAMEEDITOR_API UMontageNotifyOrganizerLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	/** 整理单个 AnimMontage 的通知轨道、轨道名称、NotifyName 与配色；返回是否产生改动。 */
	UFUNCTION(BlueprintCallable, Category = "EscapeGame|Animation|Editor")
	static bool OrganizeMontageNotifyTracks(UAnimMontage* Montage, bool bMarkDirty = true);

	/** 批量整理指定内容目录下所有 AnimMontage 的通知轨道，可选自动保存修改包；返回整理汇总字符串。 */
	UFUNCTION(BlueprintCallable, Category = "EscapeGame|Animation|Editor")
	static FString OrganizeMontagesInDirectory(
		const FString& DirectoryPath = TEXT("/Game/ThirdPerson/AnimationAsset/Montages"),
		bool bRecursive = true,
		bool bSaveModified = true);
};
