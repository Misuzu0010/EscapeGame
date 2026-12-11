#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "GameplayTagContainer.h"
#include "BossArenaController.generated.h"

class ABossArenaGate;
class AEscapeGameCharacter;
class APawn;
class UBoxComponent;
class UCombatEncounterDirector;
class UPrimitiveComponent;
class USceneComponent;
struct FHitResult;

/**
 * 首领竞技场遭遇编排控制器 Actor。
 * 统一协调门内触发盒、内置 UCombatEncounterDirector、ABossArenaGate 战斗雾墙、
 * 玩家复活后的无软锁遭遇重置（保持大门永久解锁、不掉战利品、不误判击杀）与 Boss 击败后的任务/旗标结算。
 */
UCLASS()
class ESCAPEGAME_API ABossArenaController : public AActor
{
	GENERATED_BODY()

public:
	ABossArenaController();

protected:
	/** 绑定门内触发盒、遭遇战导演、GameMode 复活回调与对话启战请求，并同步已击败状态。 */
	virtual void BeginPlay() override;

	/** 对称解绑所有外部委托，避免卸载时悬空回调。 */
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

public:
	/** 根场景节点。 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components", meta = (DisplayName = "根节点"))
	TObjectPtr<USceneComponent> RootScene = nullptr;

	/** 位于拱门内侧（约 12m）的开战触发盒（仅重叠 Pawn，忽略相机与视线）。 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components", meta = (DisplayName = "开战触发盒"))
	TObjectPtr<UBoxComponent> EncounterTriggerBox = nullptr;

	/** 内置三阶段战斗遭遇导演组件（空波次配置下直出 Boss 战）。 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components", meta = (DisplayName = "遭遇战导演组件"))
	TObjectPtr<UCombatEncounterDirector> EncounterDirector = nullptr;

	/** 关联的首领拱门实例（用于升起/降下战斗雾墙，绝不回锁门本体）。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BossArena", meta = (DisplayName = "关联首领拱门"))
	TObjectPtr<ABossArenaGate> LinkedGate = nullptr;

	/** 本场首领遭遇战标识（用于 GlobalFlagMap 数值状态：0=未开战, 1=战斗中, 2=已击败）。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BossArena", meta = (DisplayName = "遭遇战标识"))
	FGameplayTag EncounterID;

	/** Boss 被击败后置 true 的全局旗标（默认 Flag.Altus.BossDefeated）。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BossArena", meta = (DisplayName = "首领击败旗标"))
	FGameplayTag BossDefeatedFlagID;

	/** Boss 被击败后广播的世界事件标签（默认 WorldEvent.Altus.BossDefeated）。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BossArena", meta = (DisplayName = "首领击败世界事件"))
	FGameplayTag BossDefeatedWorldEventTag;

	/** 若关联了拱门，是否要求拱门先处于永久解锁态才允许触发开战。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BossArena", meta = (DisplayName = "需拱门解锁才可开战"))
	bool bRequireGateUnlockedToStart = true;

	/** 尝试启动首领遭遇战（校验未击败、未在战中、门已解锁后升雾墙并调用 Director->StartEncounter）。 */
	UFUNCTION(BlueprintCallable, Category = "BossArena")
	bool TryStartBossEncounter(APawn* TriggerPawn = nullptr);

	/** 查询当前是否处于活跃首领战斗状态。 */
	UFUNCTION(BlueprintPure, Category = "BossArena")
	bool IsEncounterActive() const { return bEncounterActive; }

	/** 查询本场首领是否已被正式击败。 */
	UFUNCTION(BlueprintPure, Category = "BossArena")
	bool IsBossDefeated() const { return bBossDefeated; }

	/** 获取内置遭遇战导演组件。 */
	UFUNCTION(BlueprintPure, Category = "BossArena")
	UCombatEncounterDirector* GetEncounterDirector() const { return EncounterDirector; }

private:
	/** 玩家跨入拱门内侧触发盒时尝试启动首领遭遇战。 */
	UFUNCTION()
	void HandleEncounterTriggerOverlap(
		UPrimitiveComponent* OverlappedComponent,
		AActor* OtherActor,
		UPrimitiveComponent* OtherComp,
		int32 OtherBodyIndex,
		bool bFromSweep,
		const FHitResult& SweepResult);

	/** 响应玩家复活完成事件：若仍在战中则重置导演并降下雾墙，保持大门解锁允许零钥匙重战。 */
	UFUNCTION()
	void HandlePlayerRespawned(AEscapeGameCharacter* RespawnedPlayer);

	/** 响应导演真实击败 Boss 回调：永久关雾墙、写入击败旗标与 BossState=2 并通知世界事件。 */
	UFUNCTION()
	void HandleDirectorBossDefeated(AActor* DefeatedBoss);

	/** 响应导演重置回调（含玩家战败或 Boss 异常非致死销毁）：同步降下雾墙与重置战中标志。 */
	UFUNCTION()
	void HandleDirectorEncounterReset();

	/** 响应对话效果 StartBossEncounter 请求，EncounterID 匹配时开战。 */
	UFUNCTION()
	void HandleDialogueBossEncounterStartRequested(FGameplayTag RequestedEncounterID);

	/** 当前是否正在进行首领战斗。 */
	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Category = "BossArena", meta = (AllowPrivateAccess = "true", DisplayName = "战斗进行中"))
	bool bEncounterActive = false;

	/** 首领是否已被正式击败。 */
	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Category = "BossArena", meta = (AllowPrivateAccess = "true", DisplayName = "首领已击败"))
	bool bBossDefeated = false;
};
