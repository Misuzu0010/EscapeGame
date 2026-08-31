#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Combat/Encounter/CombatWaveData.h"
#include "CombatEncounterDirector.generated.h"

UENUM(BlueprintType)
enum class ECombatEncounterPhase : uint8
{
	Phase1_Waves UMETA(DisplayName = "阶段一：固定波次"),
	Phase2_Boss UMETA(DisplayName = "阶段二：Boss"),
	Phase3_BossEnraged UMETA(DisplayName = "阶段三：Boss 转阶段"),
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
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Encounter|Phase1")
	TArray<FCombatWaveDefinition> WaveDefinitions;

	/** 阶段二生成的 Boss 类。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Encounter|Boss")
	TSubclassOf<AActor> BossClass;

	/** Boss 出生变换。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Encounter|Boss")
	FTransform BossSpawnTransform;

	/** Boss 低于该生命百分比时进入阶段三。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Encounter|Boss", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float BossPhase3HealthThreshold = 0.6f;

	/** Boss 进入阶段三后追加授予的 Ability 集合。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Encounter|Boss|Phase3")
	TArray<TSubclassOf<class UGameplayAbility>> Phase3BossAbilities;

	/** Boss 转阶段期间的无敌时长，单位为秒。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Encounter|Boss|Phase3", meta = (ClampMin = "0.0"))
	float Phase3TransitionInvulnerabilityDuration = 2.0f;

	/** 阶段三 Boss 是否继续保留霸体；默认只在转阶段期间使用霸体。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Encounter|Boss|Phase3")
	bool bKeepPhase3SuperArmor = false;

	/** 当前遭遇阶段变化事件。 */
	UPROPERTY(BlueprintAssignable, Category = "Encounter|Events")
	FOnEncounterPhaseChanged OnPhaseChanged;

	/** 当前波次变化事件，索引从 0 开始。 */
	UPROPERTY(BlueprintAssignable, Category = "Encounter|Events")
	FOnEncounterWaveChanged OnWaveChanged;

	/** Boss 阶段切换事件，供 AIController 或行为树切换决策分支。 */
	UPROPERTY(BlueprintAssignable, Category = "Encounter|Events")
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
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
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

	/** 当前波次生成计时器。 */
	FTimerHandle WaveSpawnTimerHandle;

	/** 低频检查清场和 Boss 阶段阈值的计时器。 */
	FTimerHandle ProgressTimerHandle;

	/** 是否已经触发过阶段三。 */
	bool bBossPhase3Triggered = false;

	/** 转阶段期间是否暂停了 Boss Brain。 */
	bool bBossBrainPausedForTransition = false;

	/** 转阶段无敌结束计时器。 */
	FTimerHandle BossPhase3TransitionTimerHandle;
};
