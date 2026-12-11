#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "GameplayTagContainer.h"
#include "QuestLocationTrigger.generated.h"

class APawn;
class UBoxComponent;
class UPrimitiveComponent;
class USceneComponent;
struct FHitResult;

/**
 * 任务区域抵达与可选检查点激活触发器 Actor。
 * 玩家进入触发盒后上报 LocationTag 给 UDialogueQuestSubsystem，并可按配置同步写入复活检查点。
 */
UCLASS()
class ESCAPEGAME_API AQuestLocationTrigger : public AActor
{
	GENERATED_BODY()

public:
	AQuestLocationTrigger();

protected:
	/** 绑定盒体开始重叠事件。 */
	virtual void BeginPlay() override;

	/** 解绑盒体开始重叠事件。 */
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

public:
	/** 触发检测盒体（仅重叠 Pawn，忽略镜头与视线通道）。 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components", meta = (DisplayName = "触发检测盒"))
	TObjectPtr<UBoxComponent> TriggerBox = nullptr;

	/** 可选复活点锚点（当 bAlsoSetCheckpoint 为 true 时作为检查点变换）。 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components", meta = (DisplayName = "复活锚点"))
	TObjectPtr<USceneComponent> RespawnAnchor = nullptr;

	/** 抵达后上报给 UDialogueQuestSubsystem::NotifyLocationReached 的地点标签。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Quest", meta = (DisplayName = "地点标签"))
	FGameplayTag LocationTag;

	/** true：仅触发一次；false：每次进入均可触发。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Quest", meta = (DisplayName = "仅触发一次"))
	bool bTriggerOnce = true;

	/** 触发时是否同步激活复活检查点。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Checkpoint", meta = (DisplayName = "同步设置检查点"))
	bool bAlsoSetCheckpoint = false;

	/** 激活检查点时的优先级。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Checkpoint", meta = (DisplayName = "检查点优先级"))
	int32 CheckpointPriority = 0;

	/** 查询该触发器是否已触发过。 */
	UFUNCTION(BlueprintPure, Category = "Quest")
	bool HasTriggered() const { return bHasTriggered; }

	/** 处理玩家触发逻辑（供重叠回调与测试复用）。 */
	UFUNCTION(BlueprintCallable, Category = "Quest")
	void TriggerForPawn(APawn* PlayerPawn);

private:
	/** 响应盒体开始重叠事件。 */
	UFUNCTION()
	void HandleTriggerBeginOverlap(
		UPrimitiveComponent* OverlappedComponent,
		AActor* OtherActor,
		UPrimitiveComponent* OtherComp,
		int32 OtherBodyIndex,
		bool bFromSweep,
		const FHitResult& SweepResult);

	/** 单次触发防重标记。 */
	bool bHasTriggered = false;
};
