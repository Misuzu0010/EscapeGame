// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Interfaces/InteractableInterface.h"
#include "Interfaces/PickupInterface.h"
#include "Inventory/ItemData.h"
#include "PickupData.generated.h"

class UDataTable;
class USphereComponent;
class UStaticMeshComponent;

/**
 * 场景世界拾取物 Actor。
 * 同时实现统一交互接口 IInteractableInterface 与兼容拾取接口 IPickupInterface，
 * 通过 ItemDataTable + ItemID 解析物品静态数据并在拾取成功后写入交互者的 UInventoryComponent。
 */
UCLASS()
class ESCAPEGAME_API APickupData : public AActor, public IInteractableInterface, public IPickupInterface
{
	GENERATED_BODY()

public:
	APickupData();

protected:
	virtual void BeginPlay() override;

	/** 场景中用于展示拾取物外观的静态网格组件（禁用碰撞）。 */
	UPROPERTY(VisibleAnywhere, Category = "Components", meta = (DisplayName = "网格组件"))
	TObjectPtr<UStaticMeshComponent> MeshComp = nullptr;

	/** 专用于世界交互球扫与角色重叠检测的球形碰撞体；保持 ECC_Visibility 忽略以避免遮挡镜头与视线。 */
	UPROPERTY(VisibleAnywhere, Category = "Components", meta = (DisplayName = "球形碰撞组件"))
	TObjectPtr<USphereComponent> SphereComp = nullptr;

	/** 物品数据表引用，用于按 ItemID 查询 FItemData。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Item Data", meta = (DisplayName = "物品数据表"))
	TObjectPtr<UDataTable> ItemDataTable = nullptr;

	/** 对应物品数据表的行名标识。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Pickup", meta = (ExposeOnSpawn = "true", DisplayName = "物品标识"))
	FName ItemID = NAME_None;

	/** 当前场景拾取物包含的物品数量。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Pickup", meta = (DisplayName = "物品数量"))
	int32 ItemCount = 1;

public:
	/** 运行时或测试中配置拾取物的数据表、物品 ID 与数量，并同步刷新静态网格展示。 */
	void ConfigurePickup(UDataTable* InDataTable, FName InItemID, int32 InItemCount = 1);

	/** 返回用于交互与重叠检测的球形碰撞组件。 */
	USphereComponent* GetPickupSphere() const { return SphereComp; }

	/** 返回用于外观展示的静态网格组件。 */
	UStaticMeshComponent* GetPickupMesh() const { return MeshComp; }

	/** 返回当前拾取物配置的物品标识。 */
	FName GetItemID() const { return ItemID; }

	/** 返回当前拾取物剩余可拾取数量。 */
	int32 GetItemCount() const { return ItemCount; }

	// --- IInteractableInterface 统一交互接口实现 ---
	virtual bool Interact_Implementation(APawn* InstigatorPawn) override;
	virtual bool CanInteract_Implementation(AActor* Interactor) const override;
	virtual FText GetInteractText_Implementation(AActor* Interactor) const override;

	// --- IPickupInterface 兼容拾取接口实现 ---
	virtual bool AttemptPickUp_Implementation(APawn* InstigatorPawn) override;
	virtual bool CanPickUp_Implementation(AActor* Interactor) const override;
	virtual FText GetPickUpText_Implementation(AActor* Interactor) const override;

	/** 编辑器修改属性或拖放实例时自动查表并同步展示模型。 */
	virtual void OnConstruction(const FTransform& Transform) override;

private:
	/** 无日志噪音地按 ItemID 查询物品静态数据行。 */
	const FItemData* FindPickupItemData() const;
};
