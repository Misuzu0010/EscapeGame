#pragma once

#include "CoreMinimal.h"
#include "CombatBenchmarkProfile.generated.h"

UENUM(BlueprintType)
enum class ECombatBenchmarkTier : uint8
{
	/** 固定生成 10 个敌人的轻量压力档。 */
	Enemies10 UMETA(DisplayName = "10 敌人"),
	/** 固定生成 30 个敌人的中量压力档。 */
	Enemies30 UMETA(DisplayName = "30 敌人"),
	/** 固定生成 50 个敌人的高量压力档。 */
	Enemies50 UMETA(DisplayName = "50 敌人"),
	/** 使用 CustomEnemyCount 指定敌人数量。 */
	Custom UMETA(DisplayName = "自定义")
};

UENUM(BlueprintType)
enum class ECombatBenchmarkVariant : uint8
{
	/** 优化前的基线测试，用于建立对照数据。 */
	Baseline UMETA(DisplayName = "基线版本"),
	/** 应用优化后的测试，用于和基线结果比较。 */
	Optimized UMETA(DisplayName = "优化版本")
};

/** 一次可重复战斗性能测试的配置。 */
USTRUCT(BlueprintType)
struct ESCAPEGAME_API FCombatBenchmarkProfile
{
	GENERATED_BODY()

	/** 固定敌人数量档位。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Benchmark", meta = (DisplayName = "敌人数量档位"))
	ECombatBenchmarkTier Tier = ECombatBenchmarkTier::Enemies10;

	/** 结果文件使用的 Baseline/Optimized 标签；组件本身不会据此自动切换优化策略。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Benchmark", meta = (DisplayName = "性能测试版本"))
	ECombatBenchmarkVariant Variant = ECombatBenchmarkVariant::Baseline;

	/** Tier 为 Custom 时使用的敌人数量。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Benchmark", meta = (ClampMin = "1", DisplayName = "自定义敌人数量"))
	int32 CustomEnemyCount = 10;

	/** 测试持续时间，单位为秒。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Benchmark", meta = (ClampMin = "1.0", DisplayName = "测试持续时长（秒）"))
	float DurationSeconds = 30.f;

	/** 性能样本间隔，单位为秒。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Benchmark", meta = (ClampMin = "0.05", DisplayName = "采样间隔"))
	float SampleInterval = 0.1f;

	/** 将数量档位解析为本轮实际需要生成的敌人数。 */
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

	/** 所有帧时间样本换算得到的平均帧率。 */
	UPROPERTY(BlueprintReadOnly, Category = "Benchmark", meta = (DisplayName = "平均帧率"))
	float AverageFPS = 0.f;

	/** 最慢 1% 帧时间均值换算出的帧率，用于反映卡顿下限。 */
	UPROPERTY(BlueprintReadOnly, Category = "Benchmark", meta = (DisplayName = "最低百分之一帧率"))
	float OnePercentLowFPS = 0.f;

	/** 所有采样帧的平均耗时，单位为毫秒。 */
	UPROPERTY(BlueprintReadOnly, Category = "Benchmark", meta = (DisplayName = "平均帧耗时（毫秒）"))
	float AverageFrameTimeMs = 0.f;

	/** 本轮实际成功生成并纳入测试的敌人数。 */
	UPROPERTY(BlueprintReadOnly, Category = "Benchmark", meta = (DisplayName = "实际生成敌人数"))
	int32 SpawnedEnemyCount = 0;

	/** 本轮有效帧时间样本数量。 */
	UPROPERTY(BlueprintReadOnly, Category = "Benchmark", meta = (DisplayName = "采样数量"))
	int32 SampleCount = 0;

	/** 测试结果 JSON 的绝对输出路径；写入失败时为空。 */
	UPROPERTY(BlueprintReadOnly, Category = "Benchmark", meta = (DisplayName = "输出文件路径"))
	FString OutputFilePath;
};
