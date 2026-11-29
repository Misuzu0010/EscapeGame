#pragma once

#include "CoreMinimal.h"
#include "CombatWaveData.generated.h"

/** 固定波次的敌人生成与性能负载配置。 */
USTRUCT(BlueprintType)
struct ESCAPEGAME_API FCombatWaveDefinition
{
	GENERATED_BODY()

	/** 本波生成的敌人类。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Encounter|Wave", meta = (DisplayName = "敌人类"))
	TSubclassOf<AActor> EnemyClass;

	/** 本波固定出生变换；数量超过数组长度时循环使用。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Encounter|Wave", meta = (DisplayName = "出生变换列表"))
	TArray<FTransform> SpawnTransforms;

	/** 本波期望生成的敌人数量。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Encounter|Wave", meta = (ClampMin = "0", DisplayName = "生成数量"))
	int32 SpawnCount = 0;

	/** 分批生成间隔，单位为秒；非正数时同帧生成整波敌人。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Encounter|Wave", meta = (ClampMin = "0.0", DisplayName = "生成间隔"))
	float SpawnInterval = 0.f;

	/** 本波是否期望启用命中/死亡特效负载；当前仅保存配置，需由敌人或特效系统接入。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Encounter|Wave", meta = (DisplayName = "启用特效"))
	bool bEnableVFX = true;
};
