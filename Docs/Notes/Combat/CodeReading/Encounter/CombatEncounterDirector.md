# 1，基础字段：

```cpp
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Encounter|Phase1")
	TArray<FCombatWaveDefinition> WaveDefinitions;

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

```
存储的是阶段1中 多波次战斗的数据

BOSS类声明与出生变换

```cpp
/** 阶段二生成的 Boss 类。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Encounter|Boss")
	TSubclassOf<AActor> BossClass;

    /** Boss 出生变换。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Encounter|Boss")
	FTransform BossSpawnTransform;

```

BOSS的能力由：

```cpp
/** Boss 进入阶段三后追加授予的 Ability 集合。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Encounter|Boss|Phase3")
	TArray<TSubclassOf<class UGameplayAbility>> Phase3BossAbilities;
```

存储

即 可以自定义boss在这个阶段中拥有的能力

三个事件声明

```cpp
/** 当前遭遇阶段变化事件。 */
	UPROPERTY(BlueprintAssignable, Category = "Encounter|Events")
	FOnEncounterPhaseChanged OnPhaseChanged;

	/** 当前波次变化事件，索引从 0 开始。 */
	UPROPERTY(BlueprintAssignable, Category = "Encounter|Events")
	FOnEncounterWaveChanged OnWaveChanged;

	/** Boss 阶段切换事件，供 AIController 或行为树切换决策分支。 */
	UPROPERTY(BlueprintAssignable, Category = "Encounter|Events")
	FOnBossPhaseTransition OnBossPhaseTransition;

```


```cpp
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnEncounterPhaseChanged, ECombatEncounterPhase, NewPhase);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnEncounterWaveChanged, int32, WaveIndex);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnBossPhaseTransition, AActor*, BossActor);
```
阶段变更的新阶段 波次序号 转阶段boss的actor实例

StartEncounter()与ResetEncounter()

第一个函数调用reset函数是为了刷新当前战斗的状态

防止垃圾资源污染

三个对外暴露的辅助函数

```cpp
/** 获取当前阶段。 */
	UFUNCTION(BlueprintPure, Category = "Encounter")
	ECombatEncounterPhase GetCurrentPhase() const { return CurrentPhase; }

	/** 获取当前波次索引。 */
	UFUNCTION(BlueprintPure, Category = "Encounter")
	int32 GetCurrentWaveIndex() const { return CurrentWaveIndex; }

	/** 获取当前 Boss。 */
	UFUNCTION(BlueprintPure, Category = "Encounter")
	AActor* GetBossActor() const { return BossActor; }

```


# 2. 内部函数

```cpp
    void StartNextWave();
	void SpawnCurrentWave();
	void CheckEncounterProgress();
	void SpawnBoss();
	void EnterBossPhase3();
	void FinishBossPhase3Transition();
	void SetPhase(ECombatEncounterPhase NewPhase);
	bool HasAliveWaveActors() const;
	bool IsWaveActorAlive(AActor* Actor) const;
	int32 CountAliveWaveActors() const;
	void ClearSpawnedActors();
```

1. 调控第一波小怪生成 

## 2.1 问题

SpawnTransform 的意义是什么 (129:19)