#include "Combat/Benchmark/CombatBenchmarkComponent.h"

#include "Dom/JsonObject.h"
#include "HAL/FileManager.h"
#include "Misc/App.h"
#include "Misc/DateTime.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"

UCombatBenchmarkComponent::UCombatBenchmarkComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

bool UCombatBenchmarkComponent::StartBenchmark(const FCombatBenchmarkProfile& Profile)
{
#if !UE_BUILD_SHIPPING
	if (bRunning || !GetWorld() || !EnemyClass || SpawnTransforms.Num() == 0)
	{
		UE_LOG(LogTemp, Warning, TEXT("Benchmark 启动失败：运行状态、World、EnemyClass 或 SpawnTransforms 无效。"));
		return false;
	}

	// 保存配置快照并清理上轮状态，保证相同输入可重复运行和比较。
	ActiveProfile = Profile;
	FrameTimeSamplesMs.Reset();
	DestroyBenchmarkActors();
	SpawnBenchmarkActors(ActiveProfile.ResolveEnemyCount());
	bRunning = true;

	// 两个计时器分别负责固定间隔采样和到时结算，组件本身无需 Tick。
	GetWorld()->GetTimerManager().SetTimer(
		SampleTimerHandle,
		this,
		&UCombatBenchmarkComponent::SamplePerformance,
		FMath::Max(0.05f, ActiveProfile.SampleInterval),
		true);
	GetWorld()->GetTimerManager().SetTimer(
		FinishTimerHandle,
		this,
		&UCombatBenchmarkComponent::FinishBenchmark,
		FMath::Max(1.f, ActiveProfile.DurationSeconds),
		false);
	return true;
#else
	return false;
#endif
}

void UCombatBenchmarkComponent::StopBenchmark()
{
#if !UE_BUILD_SHIPPING
	if (bRunning)
	{
		FinishBenchmark();
	}
#endif
}

void UCombatBenchmarkComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
#if !UE_BUILD_SHIPPING
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(SampleTimerHandle);
		World->GetTimerManager().ClearTimer(FinishTimerHandle);
	}
	DestroyBenchmarkActors();
#endif
	Super::EndPlay(EndPlayReason);
}

void UCombatBenchmarkComponent::SpawnBenchmarkActors(int32 EnemyCount)
{
#if !UE_BUILD_SHIPPING
	// 出生点不足时循环复用变换，使 10/30/50 档位共享同一套场景配置。
	for (int32 Index = 0; Index < EnemyCount; ++Index)
	{
		const FTransform& SpawnTransform = SpawnTransforms[Index % SpawnTransforms.Num()];
		FActorSpawnParameters Parameters;
		Parameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn;
		if (AActor* Actor = GetWorld()->SpawnActor<AActor>(EnemyClass, SpawnTransform, Parameters))
		{
			SpawnedActors.Add(Actor);
		}
	}
#endif
}

void UCombatBenchmarkComponent::SamplePerformance()
{
#if !UE_BUILD_SHIPPING
	const float DeltaSeconds = FApp::GetDeltaTime();
	if (DeltaSeconds > SMALL_NUMBER)
	{
		FrameTimeSamplesMs.Add(DeltaSeconds * 1000.f);
	}
#endif
}

void UCombatBenchmarkComponent::FinishBenchmark()
{
#if !UE_BUILD_SHIPPING
	if (!bRunning)
	{
		return;
	}

	bRunning = false;
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(SampleTimerHandle);
		World->GetTimerManager().ClearTimer(FinishTimerHandle);
	}

	// 销毁测试实体前先统计实际生成数并写出结果。
	LastResult = BuildResult();
	LastResult.OutputFilePath = WriteResultJson(LastResult);
	OnBenchmarkFinished.Broadcast(LastResult);
	DestroyBenchmarkActors();
#endif
}

void UCombatBenchmarkComponent::DestroyBenchmarkActors()
{
#if !UE_BUILD_SHIPPING
	for (TObjectPtr<AActor>& Actor : SpawnedActors)
	{
		if (IsValid(Actor))
		{
			Actor->Destroy();
		}
	}
	SpawnedActors.Reset();
#endif
}

FCombatBenchmarkResult UCombatBenchmarkComponent::BuildResult() const
{
	FCombatBenchmarkResult Result;
#if !UE_BUILD_SHIPPING
	Result.SpawnedEnemyCount = SpawnedActors.Num();
	Result.SampleCount = FrameTimeSamplesMs.Num();
	if (FrameTimeSamplesMs.IsEmpty())
	{
		return Result;
	}

	// 平均 FPS 由平均帧时间换算，避免直接平均瞬时 FPS 带来的统计偏差。
	float TotalFrameTime = 0.f;
	for (float FrameTime : FrameTimeSamplesMs)
	{
		TotalFrameTime += FrameTime;
	}
	Result.AverageFrameTimeMs = TotalFrameTime / FrameTimeSamplesMs.Num();
	Result.AverageFPS = Result.AverageFrameTimeMs > SMALL_NUMBER ? 1000.f / Result.AverageFrameTimeMs : 0.f;

	// 按帧时间从慢到快排序，最慢 1% 帧时间的均值即 1% Low 的基础。
	TArray<float> SortedSamples = FrameTimeSamplesMs;
	SortedSamples.Sort([](const float Left, const float Right)
	{
		return Left > Right;
	});
	const int32 WorstSampleCount = FMath::Max(1, FMath::CeilToInt(SortedSamples.Num() * 0.01f));
	float WorstFrameTimeTotal = 0.f;
	for (int32 Index = 0; Index < WorstSampleCount; ++Index)
	{
		WorstFrameTimeTotal += SortedSamples[Index];
	}
	const float OnePercentFrameTimeMs = WorstFrameTimeTotal / WorstSampleCount;
	Result.OnePercentLowFPS = OnePercentFrameTimeMs > SMALL_NUMBER ? 1000.f / OnePercentFrameTimeMs : 0.f;
#endif
	return Result;
}

FString UCombatBenchmarkComponent::WriteResultJson(const FCombatBenchmarkResult& Result) const
{
#if !UE_BUILD_SHIPPING
	// 每轮生成带时间戳的独立 JSON，避免覆盖基线或上一次优化结果。
	const FString OutputDirectory = FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("CombatBenchmarks"));
	IFileManager::Get().MakeDirectory(*OutputDirectory, true);
	const FString Timestamp = FDateTime::Now().ToString(TEXT("%Y%m%d-%H%M%S"));
	const FString Variant = ActiveProfile.Variant == ECombatBenchmarkVariant::Baseline ? TEXT("Baseline") : TEXT("Optimized");
	const FString OutputPath = FPaths::Combine(OutputDirectory, FString::Printf(TEXT("CombatBenchmark-%s-%s.json"), *Variant, *Timestamp));

	TSharedRef<FJsonObject> Json = MakeShared<FJsonObject>();
	Json->SetStringField(TEXT("Timestamp"), Timestamp);
	Json->SetStringField(TEXT("Variant"), Variant);
	Json->SetNumberField(TEXT("EnemyCount"), Result.SpawnedEnemyCount);
	Json->SetNumberField(TEXT("DurationSeconds"), ActiveProfile.DurationSeconds);
	Json->SetNumberField(TEXT("SampleInterval"), ActiveProfile.SampleInterval);
	Json->SetNumberField(TEXT("AverageFPS"), Result.AverageFPS);
	Json->SetNumberField(TEXT("OnePercentLowFPS"), Result.OnePercentLowFPS);
	Json->SetNumberField(TEXT("AverageFrameTimeMs"), Result.AverageFrameTimeMs);
	Json->SetNumberField(TEXT("SampleCount"), Result.SampleCount);

	FString JsonText;
	TSharedRef<TJsonWriter<>> Writer = TJsonWriterFactory<>::Create(&JsonText);
	if (!FJsonSerializer::Serialize(Json, Writer) || !FFileHelper::SaveStringToFile(JsonText, *OutputPath))
	{
		UE_LOG(LogTemp, Warning, TEXT("Benchmark JSON 写入失败：%s。"), *OutputPath);
		return FString();
	}
	return OutputPath;
#else
	return FString();
#endif
}
