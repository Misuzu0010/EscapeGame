#pragma once

#include "CoreMinimal.h"
#include "CombatWaveData.generated.h"

/** 固定波次的敌人生成与性能负载配置。 */
USTRUCT(BlueprintType)
struct ESCAPEGAME_API FCombatWaveDefinition
{
	GENERATED_BODY()

	/** 本波生成的敌人类。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Encounter|Wave")
	TSubclassOf<AActor> EnemyClass;

	/** 本波固定出生变换；数量超过数组长度时循环使用。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Encounter|Wave")
	TArray<FTransform> SpawnTransforms;

	/** 本波期望生成的敌人数量。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Encounter|Wave", meta = (ClampMin = "0"))
	int32 SpawnCount = 0;

	/** 每个敌人之间的生成间隔，单位为秒。0 表示同一时刻生成。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Encounter|Wave", meta = (ClampMin = "0.0"))
	float SpawnInterval = 0.f;

	/** 是否启用本波配置的命中特效和死亡特效负载。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Encounter|Wave")
	bool bEnableVFX = true;
};
