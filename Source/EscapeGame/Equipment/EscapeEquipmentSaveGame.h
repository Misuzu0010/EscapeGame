#pragma once

#include "CoreMinimal.h"
#include "GameFramework/SaveGame.h"
#include "Equipment/EscapeEquipmentTypes.h"
#include "EscapeEquipmentSaveGame.generated.h"

/**
 * 角色装备栏持久化存档对象。
 * 仅保存各槽位已穿戴装备的软路径与元数据快照，读档时通过 UEquipmentComponent 统一重建并重新施加 GAS 加成。
 */
UCLASS()
class ESCAPEGAME_API UEscapeEquipmentSaveGame : public USaveGame
{
	GENERATED_BODY()

public:
	/** 存档结构版本号，用于后续字段演进兼容。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Save", meta = (DisplayName = "存档版本"))
	int32 SaveVersion = 1;

	/** 最近一次写入装备存档的时间戳。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Save", meta = (DisplayName = "存档时间"))
	FDateTime SaveTimestamp;

	/** 全部已装备槽位的持久化记录数组。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Save", meta = (DisplayName = "已保存装备槽列表"))
	TArray<FEquipmentSaveRecord> SavedEquipmentSlots;
};
