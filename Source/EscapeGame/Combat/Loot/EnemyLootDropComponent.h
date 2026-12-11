#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "GameplayTagContainer.h"
#include "Templates/SubclassOf.h"
#include "EnemyLootDropComponent.generated.h"

class AAICharacter_1;
class APickupData;
class ULootTableAsset;

/**
 * 敌人战利品掉落组件。
 * 严格仅绑定宿主 AAICharacter_1::OnEnemyDefeated（绝不绑定 OnDestroyed），
 * 确保仅在玩家真正击杀敌人时按掉落表贴地生成世界拾取物，遭遇重置或关卡销毁绝不误刷战利品。
 */
UCLASS(ClassGroup = (Combat), meta = (BlueprintSpawnableComponent))
class ESCAPEGAME_API UEnemyLootDropComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UEnemyLootDropComponent();

protected:
	/** 绑定宿主 AAICharacter_1::OnEnemyDefeated。 */
	virtual void BeginPlay() override;

	/** 对称解绑宿主死亡委托。 */
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

public:
	/** 敌人死亡时使用的战利品掉落表资产。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Loot", meta = (DisplayName = "战利品掉落表"))
	TObjectPtr<ULootTableAsset> LootTable = nullptr;

	/** 生成世界拾取物所用的 Actor 类（默认 APickupData::StaticClass()）。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Loot", meta = (DisplayName = "掉落拾取物类"))
	TSubclassOf<APickupData> PickupClass;

	/** 掉落物相对敌人尸体的水平随机散落半径（cm）。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Loot", meta = (ClampMin = "0.0", DisplayName = "水平散落半径"))
	float DropScatterRadius = 80.0f;

	/** 普通掉落物存续时长（秒，0 表示永不消失；Key/QuestItem 强制为 0）。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Loot", meta = (ClampMin = "0.0", DisplayName = "普通掉落物存活时长"))
	float DropLifeSpanSeconds = 180.0f;

	/** 可选确定性随机种子（非 0 时固定抽签结果，供自动化测试使用）。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Loot|Debug", meta = (DisplayName = "固定随机种子"))
	int32 DeterministicSeedOverride = 0;

	/** 查询该组件是否已经完成过本次死亡掉落。 */
	UFUNCTION(BlueprintPure, Category = "Loot")
	bool HasDroppedLoot() const { return bHasDroppedLoot; }

private:
	/** 响应宿主 AAICharacter_1 真实致死事件，幂等执行抽签与贴地掉落生成。 */
	UFUNCTION()
	void HandleOwnerEnemyDefeated(AAICharacter_1* DefeatedEnemy, FGameplayTag EnemyTypeTag);

	/** 幂等锁：防止单只敌人多次触发掉落。 */
	bool bHasDroppedLoot = false;
};
