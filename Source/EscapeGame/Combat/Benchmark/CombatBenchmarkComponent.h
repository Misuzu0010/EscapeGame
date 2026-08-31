#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Combat/Benchmark/CombatBenchmarkProfile.h"
#include "CombatBenchmarkComponent.generated.h"

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnCombatBenchmarkFinished, FCombatBenchmarkResult, Result);

/**
 * 可重复战斗压力测试组件。
 * 固定生成实体、采集帧率样本并输出 JSON，不负责修改敌人 AI 或战斗规则。
 */
UCLASS(ClassGroup = (Combat), meta = (BlueprintSpawnableComponent))
class ESCAPEGAME_API UCombatBenchmarkComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UCombatBenchmarkComponent();

	/** Benchmark 使用的敌人类。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Benchmark")
	TSubclassOf<AActor> EnemyClass;

	/** 固定出生点；敌人数量超过数组长度时循环使用。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Benchmark")
	TArray<FTransform> SpawnTransforms;

	/** 测试完成事件。 */
	UPROPERTY(BlueprintAssignable, Category = "Benchmark")
	FOnCombatBenchmarkFinished OnBenchmarkFinished;

	/** 启动一次固定 Benchmark。 */
	UFUNCTION(BlueprintCallable, Category = "Benchmark")
	bool StartBenchmark(const FCombatBenchmarkProfile& Profile);

	/** 提前结束并输出当前结果。 */
	UFUNCTION(BlueprintCallable, Category = "Benchmark")
	void StopBenchmark();

	/** 当前是否正在运行。 */
	UFUNCTION(BlueprintPure, Category = "Benchmark")
	bool IsBenchmarkRunning() const { return bRunning; }

	/** 获取最近一次结果。 */
	UFUNCTION(BlueprintPure, Category = "Benchmark")
	FCombatBenchmarkResult GetLastResult() const { return LastResult; }

protected:
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	void SpawnBenchmarkActors(int32 EnemyCount);
	void SamplePerformance();
	void FinishBenchmark();
	void DestroyBenchmarkActors();
	FCombatBenchmarkResult BuildResult() const;
	FString WriteResultJson(const FCombatBenchmarkResult& Result) const;

	UPROPERTY(Transient)
	TArray<TObjectPtr<AActor>> SpawnedActors;

	UPROPERTY(Transient)
	FCombatBenchmarkProfile ActiveProfile;

	UPROPERTY(Transient)
	FCombatBenchmarkResult LastResult;

	TArray<float> FrameTimeSamplesMs;
	FTimerHandle SampleTimerHandle;
	FTimerHandle FinishTimerHandle;
	bool bRunning = false;
};
