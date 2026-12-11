#pragma once

#include "CoreMinimal.h"
#include "AI/Spawning/EscapeWorldZoneSubsystem.h"
#include "GameFramework/Actor.h"
#include "GameplayTagContainer.h"
#include "SafeZoneVolume.generated.h"

class APawn;
class UBoxComponent;
class UPrimitiveComponent;
class USceneComponent;
struct FHitResult;

/**
 * 世界安全区 / Boss 竞技场禁刷区体积 Actor。
 * 启动时自动向 UEscapeWorldZoneSubsystem 注册边界，支持开局默认 Z0 复活锚点与玩家踏入时自动激活高优先级近点检查点。
 */
UCLASS()
class ESCAPEGAME_API ASafeZoneVolume : public AActor
{
	GENERATED_BODY()

public:
	ASafeZoneVolume();

protected:
	/** 注册区域边界、可选初始化开局默认检查点并绑定进入重叠事件。 */
	virtual void BeginPlay() override;

	/** 注销区域边界并解绑重叠事件。 */
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

public:
	/** 区域边界盒体（仅重叠 Pawn，忽略镜头与视线通道）。 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components", meta = (DisplayName = "区域边界盒体"))
	TObjectPtr<UBoxComponent> ZoneBox = nullptr;

	/** 关联的复活点锚点场景组件（决定玩家在此检查点复活时的位置与朝向）。 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components", meta = (DisplayName = "复活锚点"))
	TObjectPtr<USceneComponent> RespawnAnchor = nullptr;

	/** 该区域在世界分区子系统中的语义类型。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "WorldZone", meta = (DisplayName = "区域类型"))
	EEscapeWorldZoneType ZoneType = EEscapeWorldZoneType::SafeZone;

	/** 玩家踏入此区域时是否自动激活检查点。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "WorldZone|Checkpoint", meta = (DisplayName = "进入时激活检查点"))
	bool bActivateCheckpointOnEnter = false;

	/** 若为 true 且关卡尚无检查点，则在 BeginPlay 时立即将本锚点写入为开局默认复活点。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "WorldZone|Checkpoint", meta = (DisplayName = "作为开局默认检查点"))
	bool bIsInitialDefaultCheckpoint = false;

	/** 检查点优先级（Z0 营地默认 0，Z5 门前近点 10）。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "WorldZone|Checkpoint", meta = (DisplayName = "检查点优先级"))
	int32 CheckpointPriority = 0;

	/** 进入区域时同步上报给任务系统的地点标签。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "WorldZone|Quest", meta = (DisplayName = "区域地点标签"))
	FGameplayTag ZoneLocationTag;

	/** 获取本区域复活锚点的世界变换。 */
	UFUNCTION(BlueprintPure, Category = "WorldZone|Checkpoint")
	FTransform GetRespawnAnchorTransform() const;

	/** 玩家进入区域时的核心处理逻辑（供重叠回调与自动化测试复用）。 */
	UFUNCTION(BlueprintCallable, Category = "WorldZone")
	void ActivateZoneForPawn(APawn* PlayerPawn);

private:
	/** 响应盒体开始重叠事件，仅对受玩家控制的 Pawn 生效。 */
	UFUNCTION()
	void HandleZoneBeginOverlap(
		UPrimitiveComponent* OverlappedComponent,
		AActor* OtherActor,
		UPrimitiveComponent* OtherComp,
		int32 OtherBodyIndex,
		bool bFromSweep,
		const FHitResult& SweepResult);
};
