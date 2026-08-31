#pragma once

#include "CoreMinimal.h"
#include "CombatBenchmarkProfile.generated.h"

UENUM(BlueprintType)
enum class ECombatBenchmarkTier : uint8
{
	Enemies10 UMETA(DisplayName = "10 敌人"),
	Enemies30 UMETA(DisplayName = "30 敌人"),
	Enemies50 UMETA(DisplayName = "50 敌人"),
	Custom UMETA(DisplayName = "自定义")
};

UENUM(BlueprintType)
enum class ECombatBenchmarkVariant : uint8
{
	Baseline UMETA(DisplayName = "Baseline"),
	Optimized UMETA(DisplayName = "Optimized")
};

/** 一次可重复战斗性能测试的配置。 */
USTRUCT(BlueprintType)
struct ESCAPEGAME_API FCombatBenchmarkProfile
{
	GENERATED_BODY()

	/** 固定敌人数量档位。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Benchmark")
	ECombatBenchmarkTier Tier = ECombatBenchmarkTier::Enemies10;

	/** 优化前或优化后变体。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Benchmark")
	ECombatBenchmarkVariant Variant = ECombatBenchmarkVariant::Baseline;

	/** Tier 为 Custom 时使用的敌人数量。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Benchmark", meta = (ClampMin = "1"))
	int32 CustomEnemyCount = 10;

	/** 测试持续时间，单位为秒。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Benchmark", meta = (ClampMin = "1.0"))
	float DurationSeconds = 30.f;

	/** 性能样本间隔，单位为秒。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Benchmark", meta = (ClampMin = "0.05"))
	float SampleInterval = 0.1f;

	int32 ResolveEnemyCount() const
	{
		switch (Tier)
		{
		case ECombatBenchmarkTier::Enemies10: return 10;
		case ECombatBenchmarkTier::Enemies30: return 30;
		case ECombatBenchmarkTier::Enemies50: return 50;
		default: return FMath::Max(1, CustomEnemyCount);
		}
	}
};

/** 一次 Benchmark 结束后的摘要。 */
USTRUCT(BlueprintType)
struct ESCAPEGAME_API FCombatBenchmarkResult
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Benchmark")
	float AverageFPS = 0.f;

	UPROPERTY(BlueprintReadOnly, Category = "Benchmark")
	float OnePercentLowFPS = 0.f;

	UPROPERTY(BlueprintReadOnly, Category = "Benchmark")
	float AverageFrameTimeMs = 0.f;

	UPROPERTY(BlueprintReadOnly, Category = "Benchmark")
	int32 SpawnedEnemyCount = 0;

	UPROPERTY(BlueprintReadOnly, Category = "Benchmark")
	int32 SampleCount = 0;

	UPROPERTY(BlueprintReadOnly, Category = "Benchmark")
	FString OutputFilePath;
};
