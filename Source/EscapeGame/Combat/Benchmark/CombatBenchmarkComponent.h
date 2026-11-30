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
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Benchmark", meta = (DisplayName = "敌人类"))
	TSubclassOf<AActor> EnemyClass;

	/** 固定出生点；敌人数量超过数组长度时循环使用。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Benchmark", meta = (DisplayName = "出生变换列表"))
	TArray<FTransform> SpawnTransforms;

	/** 测试完成事件。 */
	UPROPERTY(BlueprintAssignable, Category = "Benchmark", meta = (DisplayName = "性能测试完成事件"))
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
	/** 组件退出世界时停止计时并销毁测试生成物。 */
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	/** 按配置数量循环使用出生点生成测试敌人。 */
	void SpawnBenchmarkActors(int32 EnemyCount);
	/** 记录一次当前帧时间样本。 */
	void SamplePerformance();
	/** 停止采样、计算结果、写入 JSON 并广播完成事件。 */
	void FinishBenchmark();
	/** 销毁本组件生成的全部测试敌人并清空引用。 */
	void DestroyBenchmarkActors();
	/** 根据累计帧时间样本构建统计摘要。 */
	FCombatBenchmarkResult BuildResult() const;
	/** 将结果序列化到 Saved/CombatBenchmarks，返回成功写入的路径。 */
	FString WriteResultJson(const FCombatBenchmarkResult& Result) const;

	/** 本轮由 Benchmark 生成的敌人，用于统计和统一清理。 */
	UPROPERTY(Transient)
	TArray<TObjectPtr<AActor>> SpawnedActors;

	/** 当前正在执行的测试配置快照，运行期间不受外部参数变化影响。 */
	UPROPERTY(Transient)
	FCombatBenchmarkProfile ActiveProfile;

	/** 最近一次完成或提前停止的测试结果。 */
	UPROPERTY(Transient)
	FCombatBenchmarkResult LastResult;

	/** 本轮采集的帧时间，单位为毫秒。 */
	TArray<float> FrameTimeSamplesMs;
	/** 周期性触发性能采样的计时器句柄。 */
	FTimerHandle SampleTimerHandle;
	/** 到达测试时长后触发结束流程的计时器句柄。 */
	FTimerHandle FinishTimerHandle;
	/** 标记测试是否正在运行，防止重复启动和重复结算。 */
	bool bRunning = false;
};
