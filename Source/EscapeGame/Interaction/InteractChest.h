#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "GameplayTagContainer.h"
#include "Interfaces/InteractableInterface.h"
#include "Inventory/ItemData.h"
#include "Templates/SubclassOf.h"
#include "InteractChest.generated.h"

class APickupData;
class UBoxComponent;
class UDataTable;
class USceneComponent;
class UStaticMeshComponent;

/** 宝箱开启时遇到玩家背包空间不足的处理策略。 */
UENUM(BlueprintType)
enum class EChestFullInventoryPolicy : uint8
{
	/** 预检空间不足时拒绝开启，保持未开启态且零副作用（普通装备/补给宝箱默认）。 */
	RefuseOpen UMETA(DisplayName = "满包拒绝开启"),

	/** 钥匙/任务物品优先入包，背包满时溢出部分在箱前贴地生成永久拾取物（关键钥匙箱强制启用）。 */
	SpawnOverflowPickup UMETA(DisplayName = "溢出贴地生成拾取物"),

	/** 尽可能入包，未能放入的剩余条目保留在箱内等待下次补领。 */
	PartialAccept UMETA(DisplayName = "部分领取并保留余量")
};

/** 宝箱内的单个物品条目配置。 */
USTRUCT(BlueprintType)
struct ESCAPEGAME_API FChestItemEntry
{
	GENERATED_BODY()

	/** 物品数据表行名（需与 DT_ItemData RowName 严格一致）。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Chest", meta = (DisplayName = "物品标识"))
	FName ItemID = NAME_None;

	/** 该条目包含的数量。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Chest", meta = (ClampMin = "1", DisplayName = "数量"))
	int32 Count = 1;
};

/**
 * 可交互事务化宝箱 Actor。
 * 严格遵循防吞物契约：仅当 RemainingLootItems 全部交付（入包或成功落地生成拾取物）后，
 * 才将宝箱标记为 bIsOpened、写入持久化旗标并广播世界事件；生成失败时保留余量支持二次零重复补领。
 */
UCLASS()
class ESCAPEGAME_API AInteractChest : public AActor, public IInteractableInterface
{
	GENERATED_BODY()

public:
	AInteractChest();

protected:
	/** 初始化箱体已开状态（若单局全局旗标已记录）并同步箱盖表现。 */
	virtual void BeginPlay() override;

public:
	/** 宝箱根场景节点。 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components", meta = (DisplayName = "根节点"))
	TObjectPtr<USceneComponent> RootScene = nullptr;

	/** 宝箱底座静态网格（忽略相机防顶飞镜头）。 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components", meta = (DisplayName = "箱体底座网格"))
	TObjectPtr<UStaticMeshComponent> BaseMesh = nullptr;

	/** 宝箱盖子静态网格（开启后自动旋转翻盖）。 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components", meta = (DisplayName = "箱盖网格"))
	TObjectPtr<UStaticMeshComponent> LidMesh = nullptr;

	/** 交互检测盒（QueryOnly，ECC_WorldDynamic = Block，忽略 Visibility/Camera）。 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components", meta = (DisplayName = "交互检测盒"))
	TObjectPtr<UBoxComponent> InteractBox = nullptr;

	/** 物品静态数据表（未配置时按需懒加载 /Game/Data/DT_ItemData.DT_ItemData）。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Chest", meta = (DisplayName = "物品数据表"))
	TObjectPtr<UDataTable> ItemDataTable = nullptr;

	/** 宝箱配置物品列表（首次交互时拷贝至 RemainingLootItems 进行事务扣减）。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Chest", meta = (DisplayName = "宝箱物品列表"))
	TArray<FChestItemEntry> LootItems;

	/** 满包处理策略。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Chest", meta = (DisplayName = "满包处理策略"))
	EChestFullInventoryPolicy FullInventoryPolicy = EChestFullInventoryPolicy::RefuseOpen;

	/** 溢出落地时生成的拾取物 Actor 类（默认 APickupData::StaticClass()）。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Chest", meta = (DisplayName = "溢出拾取物类"))
	TSubclassOf<APickupData> OverflowPickupClass;

	/** 可选：完全清空宝箱后写入 UDialogueQuestSubsystem::GlobalFlagMap 的持久化旗标。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Chest|Quest", meta = (DisplayName = "开箱记录旗标"))
	FGameplayTag PersistenceFlagID;

	/** 可选：完全清空宝箱后通知的世界事件标签。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Chest|Quest", meta = (DisplayName = "开箱世界事件标签"))
	FGameplayTag OnOpenedWorldEventTag;

	/** 未开启状态下的自定义交互提示文本（留空使用默认文案）。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Chest", meta = (DisplayName = "交互提示文本"))
	FText InteractPromptText;

	/** 开启后箱盖绕 Pitch 翻开的角度（度）。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Chest|Visual", meta = (DisplayName = "开盖翻起角度"))
	float OpenLidPitchAngle = -95.0f;

	/** 查询宝箱是否已彻底开启并清空全部物品。 */
	UFUNCTION(BlueprintPure, Category = "Chest")
	bool IsOpened() const { return bIsOpened; }

	/** 查询箱内尚未交付的剩余物品条目（用于调试与自动化测试校验）。 */
	UFUNCTION(BlueprintPure, Category = "Chest")
	const TArray<FChestItemEntry>& GetRemainingLootItems() const { return RemainingLootItems; }

	// --- IInteractableInterface 统一交互接口实现 ---
	virtual bool Interact_Implementation(APawn* InstigatorPawn) override;
	virtual bool CanInteract_Implementation(AActor* Interactor) const override;
	virtual FText GetInteractText_Implementation(AActor* Interactor) const override;

	/** 蓝图事件：宝箱彻底清空并开启成功时触发（用于播放开箱音效、特效或自定义动画）。 */
	UFUNCTION(BlueprintImplementableEvent, Category = "Chest")
	void OnChestOpened();

	/** 蓝图事件：RefuseOpen 策略下玩家背包空间不足拒开时触发（用于 UI 飘字/音效反馈）。 */
	UFUNCTION(BlueprintImplementableEvent, Category = "Chest")
	void OnChestInventoryFull();

private:
	/** 解析可用物品数据表（优先本地引用，缺失时懒加载默认 DT_ItemData）。 */
	UDataTable* ResolveDataTable();

	/** 首次交互前把 LootItems 初始化到 RemainingLootItems。 */
	void EnsureRemainingLootInitialized();

	/** 按 RemainingLootItems 全部条目查表校验有效性。 */
	bool ValidateRemainingEntries(UDataTable* DataTable, TArray<FItemGrantRequest>& OutRequests) const;

	/** 在箱前 100cm 贴地（失败回退箱前 +20cm）生成永久（LifeSpan=0）溢出拾取物。 */
	APickupData* SpawnOverflowPickupActor(UDataTable* DataTable, FName ItemID, int32 Count) const;

	/** 提交彻底开启态：置 bIsOpened、翻盖、写旗标、发世界事件并通知蓝图。 */
	void CommitChestOpened();

	/** 更新箱盖静态网格局部旋转表现。 */
	void ApplyOpenedVisualState();

	/** 宝箱是否已彻底开启（仅在 RemainingLootItems 清空后为 true）。 */
	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Category = "Chest", meta = (AllowPrivateAccess = "true", DisplayName = "已开启"))
	bool bIsOpened = false;

	/** 尚未交付给玩家的剩余物品快照，保证溢出落地失败后二次交互零重复补领。 */
	UPROPERTY(Transient)
	TArray<FChestItemEntry> RemainingLootItems;

	/** 标记 RemainingLootItems 是否已从 LootItems 初始化。 */
	bool bRemainingLootInitialized = false;
};
