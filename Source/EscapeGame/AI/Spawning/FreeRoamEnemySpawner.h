#pragma once

#include "CoreMinimal.h"
#include "Engine/TimerHandle.h"
#include "GameFramework/Actor.h"
#include "GameplayTagContainer.h"
#include "Templates/SubclassOf.h"
#include "FreeRoamEnemySpawner.generated.h"

class AAICharacter_1;
class ULootTableAsset;
class USceneComponent;

/**
 * 亚坛自由区敌人刷怪器 Actor。
 * 使用 SpawnActorDeferred 在 BeginPlay 前注入敌人类型、归位原点、软脱战半径、索敌半径、GAS 倍率与掉落表；
 * 通过 UNavigationSystemV1 在合法可走导航点采样并过滤安全区/禁刷区及玩家最小距离，
 * 具备错峰定时检查、连续采样失败自动退避与「击杀冷却 vs 意外销毁」分离契约。
 */
UCLASS()
class ESCAPEGAME_API AFreeRoamEnemySpawner : public AActor
{
	GENERATED_BODY()

public:
	AFreeRoamEnemySpawner();

	/** 根场景组件，确保刷怪器在关卡与运行时能正确保存世界坐标。 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<USceneComponent> RootScene = nullptr;

protected:
	/** 启动错峰检查定时器并按需触发首轮生成。 */
	virtual void BeginPlay() override;

	/** 清理检查定时器并对称解绑全部活跃敌人委托。 */
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

public:
	/** 要生成的敌人角色蓝图类（例如 BP_Altus_Enemy_Katana）。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Spawner", meta = (DisplayName = "敌人类"))
	TSubclassOf<AAICharacter_1> EnemyClass;

	/** 本刷怪点允许同时存活的最大敌人数量。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Spawner", meta = (ClampMin = "1", DisplayName = "最大同时存活数"))
	int32 MaxAliveCount = 2;

	/** 围绕刷怪器中心采样导航点的半径（cm）。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Spawner", meta = (ClampMin = "100.0", DisplayName = "生成采样半径"))
	float SpawnRadius = 900.0f;

	/** 与玩家保持的最小安全刷怪距离（cm），避免在玩家脸上突兀刷怪。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Spawner", meta = (ClampMin = "0.0", DisplayName = "玩家最小避让距离"))
	float MinPlayerDistance = 1200.0f;

	/** 敌人被玩家真实击杀后的补刷冷却时间（秒）。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Spawner", meta = (ClampMin = "0.0", DisplayName = "击杀后补刷冷却（秒）"))
	float RespawnCooldownSeconds = 25.0f;

	/** 注入给生成敌人的软脱战牵引半径（cm）。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Spawner|EnemyConfig", meta = (ClampMin = "0.0", DisplayName = "敌人软脱战半径"))
	float SoftLeashRadius = 2400.0f;

	/** 注入给生成敌人的索敌距离覆盖值（cm）。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Spawner|EnemyConfig", meta = (ClampMin = "0.0", DisplayName = "敌人索敌距离"))
	float AggroRadiusOverride = 1600.0f;

	/** 注入给生成敌人的生命上限倍率（经 GAS 单次施加）。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Spawner|EnemyConfig", meta = (ClampMin = "0.01", DisplayName = "敌人生命倍率"))
	float HealthScaleMultiplier = 1.0f;

	/** 注入给生成敌人的攻击力倍率（经 GAS 单次施加）。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Spawner|EnemyConfig", meta = (ClampMin = "0.01", DisplayName = "敌人攻击倍率"))
	float AttackPowerScaleMultiplier = 1.0f;

	/** 注入给生成敌人的类型层级标签（如 Enemy.Altus.Katana / Enemy.Altus.EliteGuard）。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Spawner|EnemyConfig", meta = (DisplayName = "敌人类型标签"))
	FGameplayTag EnemyTypeTag;

	/** 可选：覆盖生成敌人身上的战利品掉落表资产。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Spawner|EnemyConfig", meta = (DisplayName = "覆盖战利品掉落表"))
	TObjectPtr<ULootTableAsset> OverrideLootTable = nullptr;

	/** 是否在 BeginPlay 启动后立即允许补刷。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Spawner", meta = (DisplayName = "开局自动刷怪"))
	bool bSpawnOnBeginPlay = true;

	/** 常规检查周期基准（秒），实际启动时叠加随机抖动错峰。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Spawner|Timing", meta = (ClampMin = "0.5", DisplayName = "常规检查间隔（秒）"))
	float CheckIntervalSeconds = 2.0f;

	/** 连续 3 周期导航采样失败后的退避检查间隔（秒）。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Spawner|Timing", meta = (ClampMin = "1.0", DisplayName = "采样失败退避间隔（秒）"))
	float BackoffIntervalSeconds = 8.0f;

	/** 执行一次刷怪检查（供定时器与无头自动化测试直接调用）。 */
	UFUNCTION(BlueprintCallable, Category = "Spawner")
	void EvaluateSpawnerTick();

	/** 查询当前刷怪器存活的受管敌人数量。 */
	UFUNCTION(BlueprintPure, Category = "Spawner")
	int32 GetActiveEnemyCount() const;

	/** 查询刷怪器当前是否处于导航采样退避态。 */
	UFUNCTION(BlueprintPure, Category = "Spawner")
	bool IsInBackoffMode() const { return bInBackoffMode; }

	/** 查询连续导航采样失败次数（供测试断言）。 */
	UFUNCTION(BlueprintPure, Category = "Spawner")
	int32 GetConsecutiveSampleFailures() const { return ConsecutiveSampleFailures; }

private:
	/** 使用 SpawnActorDeferred 在 FinishSpawning 前完成全部字段与掉落组件注入。 */
	AAICharacter_1* SpawnManagedEnemyAt(const FVector& SpawnLocation);

	/** 检查目标坐标是否与所有玩家保持至少 MinPlayerDistance 间距。 */
	bool IsFarEnoughFromAllPlayers(const FVector& CandidateLocation) const;

	/** 按当前退避状态重新调度下一次检查定时器。 */
	void ScheduleNextCheckTimer(bool bUseInitialJitter);

	/** 采样失败时累加计数，达到 3 次后切入退避周期并仅输出一次节流告警。 */
	void HandleSamplingFailure(const TCHAR* ReasonText);

	/** 采样恢复成功时清除连续失败计数并退出退避模式。 */
	void ResetSamplingBackoff();

	/** 敌人被玩家真实击杀时触发：解绑委托、移除槽位并记入 RespawnCooldownSeconds 冷却时间戳。 */
	UFUNCTION()
	void HandleSpawnedEnemyDefeated(AAICharacter_1* DefeatedEnemy, FGameplayTag DefeatedEnemyTypeTag);

	/** 敌人非致死销毁时触发：仅清理槽位允许立即补位，不误记击杀冷却。 */
	UFUNCTION()
	void HandleSpawnedEnemyDestroyed(AActor* DestroyedActor);

	/** 对称解绑单只受管敌人的全部委托。 */
	void UnbindEnemyDelegates(AAICharacter_1* Enemy);

	/** 当前由本刷怪器托管的活跃敌人弱指针列表。 */
	TArray<TWeakObjectPtr<AAICharacter_1>> ActiveEnemies;

	/** 击杀冷却期内的未来允许补刷世界时间（秒）队列。 */
	TArray<double> PendingRespawnReadyTimes;

	/** 周期检查定时器句柄。 */
	FTimerHandle SpawnerCheckTimerHandle;

	/** 连续导航采样失败周期计数。 */
	int32 ConsecutiveSampleFailures = 0;

	/** 是否已切入 8.0s 退避检查模式。 */
	bool bInBackoffMode = false;

	/** 节流标记：进入退避期后仅输出一次警告日志。 */
	bool bHasLoggedBackoffWarning = false;
};
