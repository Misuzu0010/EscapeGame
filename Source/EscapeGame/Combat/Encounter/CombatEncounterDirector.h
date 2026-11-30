#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Combat/Encounter/CombatWaveData.h"
#include "CombatEncounterDirector.generated.h"

UENUM(BlueprintType)
enum class ECombatEncounterPhase : uint8
{
	/** 固定波次的小怪压力测试阶段。 */
	Phase1_Waves UMETA(DisplayName = "阶段一：固定波次"),
	/** Boss 使用基础技能组的第一战斗阶段。 */
	Phase2_Boss UMETA(DisplayName = "阶段二：首领"),
	/** Boss 生命到达阈值后启用追加技能的阶段。 */
	Phase3_BossEnraged UMETA(DisplayName = "阶段三：首领转阶段"),
	/** 所有波次或 Boss 战结束后的终态。 */
	Completed UMETA(DisplayName = "完成")
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnEncounterPhaseChanged, ECombatEncounterPhase, NewPhase);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnEncounterWaveChanged, int32, WaveIndex);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnBossPhaseTransition, AActor*, BossActor);

/**
 * 三阶段战斗遭遇导演。
 * 只管理固定波次、Boss 生成、阶段切换和重置，不直接实现攻击或伤害规则。
 */
UCLASS(ClassGroup = (Combat), meta = (BlueprintSpawnableComponent))
class ESCAPEGAME_API UCombatEncounterDirector : public UActorComponent
{
	GENERATED_BODY()

public:
	UCombatEncounterDirector();

	/** 固定阶段一波次配置。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Encounter|Phase1", meta = (DisplayName = "波次配置列表"))
	TArray<FCombatWaveDefinition> WaveDefinitions;

	/** 阶段二生成的 Boss 类。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Encounter|Boss", meta = (DisplayName = "首领类"))
	TSubclassOf<AActor> BossClass;

	/** Boss 出生变换。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Encounter|Boss", meta = (DisplayName = "首领出生变换"))
	FTransform BossSpawnTransform;

	/** Boss 低于该生命百分比时进入阶段三。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Encounter|Boss", meta = (ClampMin = "0.0", ClampMax = "1.0", DisplayName = "首领第三阶段生命比例阈值"))
	float BossPhase3HealthThreshold = 0.6f;

	/** Boss 进入阶段三后追加授予的 Ability 集合。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Encounter|Boss|Phase3", meta = (DisplayName = "首领第三阶段追加能力"))
	TArray<TSubclassOf<class UGameplayAbility>> Phase3BossAbilities;

	/** Boss 转阶段期间的无敌时长，单位为秒。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Encounter|Boss|Phase3", meta = (ClampMin = "0.0", DisplayName = "第三阶段切换无敌时长"))
	float Phase3TransitionInvulnerabilityDuration = 2.0f;

	/** 阶段三 Boss 是否继续保留霸体；默认只在转阶段期间使用霸体。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Encounter|Boss|Phase3", meta = (DisplayName = "第三阶段保留霸体"))
	bool bKeepPhase3SuperArmor = false;

	/** 当前遭遇阶段变化事件。 */
	UPROPERTY(BlueprintAssignable, Category = "Encounter|Events", meta = (DisplayName = "遭遇阶段变化事件"))
	FOnEncounterPhaseChanged OnPhaseChanged;

	/** 当前波次变化事件，索引从 0 开始。 */
	UPROPERTY(BlueprintAssignable, Category = "Encounter|Events", meta = (DisplayName = "波次变化事件"))
	FOnEncounterWaveChanged OnWaveChanged;

	/** Boss 阶段切换事件，供 AIController 或行为树切换决策分支。 */
	UPROPERTY(BlueprintAssignable, Category = "Encounter|Events", meta = (DisplayName = "首领阶段切换事件"))
	FOnBossPhaseTransition OnBossPhaseTransition;

	/** 开始一次固定三阶段遭遇。 */
	UFUNCTION(BlueprintCallable, Category = "Encounter")
	void StartEncounter();

	/** 重置遭遇并销毁导演生成的敌人。 */
	UFUNCTION(BlueprintCallable, Category = "Encounter")
	void ResetEncounter();

	/** 获取当前阶段。 */
	UFUNCTION(BlueprintPure, Category = "Encounter")
	ECombatEncounterPhase GetCurrentPhase() const { return CurrentPhase; }

	/** 获取当前波次索引。 */
	UFUNCTION(BlueprintPure, Category = "Encounter")
	int32 GetCurrentWaveIndex() const { return CurrentWaveIndex; }

	/** 获取当前 Boss。 */
	UFUNCTION(BlueprintPure, Category = "Encounter")
	AActor* GetBossActor() const { return BossActor; }

protected:
	/** 组件进入世界时保持空载，等待 StartEncounter 按需启动进度监测计时器。 */
	virtual void BeginPlay() override;
	/** 组件退出世界时清理全部遭遇计时器。 */
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	/** 按需启动遭遇进度低频监测计时器。 */
	void StartProgressMonitoring();
	/** 遭遇完成或重置时停止进度监测计时器，消除空闲轮询。 */
	void StopProgressMonitoring();
	/** 推进波次索引；波次耗尽后转入 Boss 阶段。 */
	void StartNextWave();
	/** 根据当前波次配置启动同帧或分时生成。 */
	void SpawnCurrentWave();
	/** 生成当前波次的下一个敌人，并在波次完成后停止生成计时器。 */
	void SpawnNextWaveActor();
	/** 低频检查清场、Boss 死亡和阶段三生命阈值。 */
	void CheckEncounterProgress();
	/** 生成 Boss、设置阶段标签并进入阶段二。 */
	void SpawnBoss();
	/** 暂停 Boss AI、添加过渡状态并授予阶段三技能。 */
	void EnterBossPhase3();
	/** 移除过渡无敌并恢复 Boss AI。 */
	void FinishBossPhase3Transition();
	/** 更新当前阶段，广播事件并同步调试快照。 */
	void SetPhase(ECombatEncounterPhase NewPhase);
	/** 判断当前波次数组中是否仍有存活敌人。 */
	bool HasAliveWaveActors() const;
	/** 通过对象有效性和 GAS Health 判断单个波次敌人是否存活。 */
	bool IsWaveActorAlive(AActor* Actor) const;
	/** 统计当前波次数组中的存活敌人数。 */
	int32 CountAliveWaveActors() const;
	/** 销毁导演生成的波次敌人和 Boss。 */
	void ClearSpawnedActors();
	/** 向本地玩家同步外部遭遇战威胁标记，维持交战警戒态直到遭遇完成或重置。 */
	void SyncPlayerEncounterCombatThreat(bool bThreatActive);

	/** 当前阶段。 */
	UPROPERTY(Transient)
	ECombatEncounterPhase CurrentPhase = ECombatEncounterPhase::Completed;

	/** 当前波次索引。 */
	UPROPERTY(Transient)
	int32 CurrentWaveIndex = INDEX_NONE;

	/** 导演生成且尚未确认死亡的敌人。 */
	UPROPERTY(Transient)
	TArray<TObjectPtr<AActor>> SpawnedWaveActors;

	/** 导演生成的 Boss。 */
	UPROPERTY(Transient)
	TObjectPtr<AActor> BossActor;

	/** 当前波次分时生成计时器。 */
	FTimerHandle WaveSpawnTimerHandle;

	/** 当前波次下一个待生成的敌人索引。 */
	int32 NextWaveSpawnIndex = 0;

	/** 当前波次是否仍有敌人等待按间隔生成。 */
	bool bWaveSpawningInProgress = false;

	/** 低频检查清场和 Boss 阶段阈值的计时器。 */
	FTimerHandle ProgressTimerHandle;

	/** 是否已经触发过阶段三。 */
	bool bBossPhase3Triggered = false;

	/** 转阶段期间是否暂停了 Boss Brain。 */
	bool bBossBrainPausedForTransition = false;

	/** 转阶段无敌结束计时器。 */
	FTimerHandle BossPhase3TransitionTimerHandle;
};
