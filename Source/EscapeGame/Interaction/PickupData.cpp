// Fill out your copyright notice in the Description page of Project Settings.

#include "Interaction/PickupData.h"

#include "Components/SphereComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/DataTable.h"
#include "GameFramework/Pawn.h"
#include "Interaction/InteractComponent.h"
#include "Inventory/InventoryComponent.h"

APickupData::APickupData()
{
	PrimaryActorTick.bCanEverTick = false;

	MeshComp = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("MeshComp"));
	RootComponent = MeshComp;
	MeshComp->SetCollisionEnabled(ECollisionEnabled::NoCollision);

	SphereComp = CreateDefaultSubobject<USphereComponent>(TEXT("SphereComp"));
	SphereComp->SetupAttachment(RootComponent);
	SphereComp->SetSphereRadius(80.0f);

	// 仅开启查询碰撞；清空全部通道并保持 ECC_Visibility 为 Ignore，避免阻挡相机弹簧臂和战斗锁定视线。
	SphereComp->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	SphereComp->SetCollisionResponseToAllChannels(ECR_Ignore);
	SphereComp->SetCollisionResponseToChannel(ECC_Pawn, ECR_Overlap);
	SphereComp->SetCollisionResponseToChannel(ECC_WorldDynamic, ECR_Block);
}

void APickupData::BeginPlay()
{
	Super::BeginPlay();
}

void APickupData::ConfigurePickup(UDataTable* InDataTable, FName InItemID, int32 InItemCount)
{
	ItemDataTable = InDataTable;
	ItemID = InItemID;
	ItemCount = FMath::Max(0, InItemCount);

	if (const FItemData* RowData = FindPickupItemData())
	{
		if (MeshComp && RowData->WorldMesh)
		{
			MeshComp->SetStaticMesh(RowData->WorldMesh);
		}
	}
}

const FItemData* APickupData::FindPickupItemData() const
{
	if (!IsValid(ItemDataTable) || ItemID.IsNone())
	{
		return nullptr;
	}
	return ItemDataTable->FindRow<FItemData>(ItemID, TEXT("APickupData::FindPickupItemData"), false);
}

bool APickupData::Interact_Implementation(APawn* InstigatorPawn)
{
	return AttemptPickUp_Implementation(InstigatorPawn);
}

bool APickupData::CanInteract_Implementation(AActor* Interactor) const
{
	return CanPickUp_Implementation(Interactor);
}

FText APickupData::GetInteractText_Implementation(AActor* Interactor) const
{
	return GetPickUpText_Implementation(Interactor);
}

bool APickupData::CanPickUp_Implementation(AActor* Interactor) const
{
	if (IsActorBeingDestroyed() || ItemCount <= 0 || !FindPickupItemData())
	{
		return false;
	}

	if (const APawn* InteractorPawn = Cast<APawn>(Interactor))
	{
		return InteractorPawn->FindComponentByClass<UInventoryComponent>() != nullptr;
	}

	return true;
}

FText APickupData::GetPickUpText_Implementation(AActor* Interactor) const
{
	if (!CanPickUp_Implementation(Interactor))
	{
		return FText::GetEmpty();
	}

	const FItemData* RowData = FindPickupItemData();
	const FText DisplayName = (RowData && !RowData->ItemText.Name.IsEmpty())
		? RowData->ItemText.Name
		: FText::FromName(ItemID);
	return FText::Format(NSLOCTEXT("EscapeGameInteraction", "PickupPromptFormat", "拾取 {0}"), DisplayName);
}

bool APickupData::AttemptPickUp_Implementation(APawn* InstigatorPawn)
{
	if (!IsValid(InstigatorPawn))
	{
		UE_LOG(LogEscapeInteraction, Warning, TEXT("拾取失败：InstigatorPawn 无效，Pickup=%s, ItemID=%s。"),
			*GetNameSafe(this), *ItemID.ToString());
		return false;
	}

	if (!CanPickUp_Implementation(InstigatorPawn))
	{
		UE_LOG(LogEscapeInteraction, Verbose, TEXT("拾取被拒绝：Pickup=%s 不满足拾取条件，ItemID=%s, Count=%d。"),
			*GetNameSafe(this), *ItemID.ToString(), ItemCount);
		return false;
	}

	const FItemData* RowData = FindPickupItemData();
	if (!RowData)
	{
		UE_LOG(LogEscapeInteraction, Warning, TEXT("拾取失败：ItemDataTable 中找不到 ItemID=%s，Pickup=%s。"),
			*ItemID.ToString(), *GetNameSafe(this));
		return false;
	}

	UInventoryComponent* Inventory = InstigatorPawn->FindComponentByClass<UInventoryComponent>();
	if (!Inventory)
	{
		UE_LOG(LogEscapeInteraction, Warning, TEXT("拾取失败：Pawn=%s 没有 InventoryComponent，ItemID=%s。"),
			*GetNameSafe(InstigatorPawn), *ItemID.ToString());
		return false;
	}

	FItemData ItemToGrant = *RowData;
	if (!ItemToGrant.IsValidItem())
	{
		ItemToGrant.ID = ItemID;
	}

	const int32 LeftOver = Inventory->AddItem(ItemToGrant, ItemCount);
	if (LeftOver < ItemCount)
	{
		UE_LOG(LogEscapeInteraction, Log, TEXT("拾取物品成功：Pawn=%s, ItemID=%s, 获得=%d, 剩余=%d。"),
			*GetNameSafe(InstigatorPawn), *ItemToGrant.ID.ToString(), ItemCount - LeftOver, LeftOver);

		if (LeftOver <= 0)
		{
			ItemCount = 0;
			Destroy();
		}
		else
		{
			ItemCount = LeftOver;
		}
		return true;
	}

	UE_LOG(LogEscapeInteraction, Log, TEXT("拾取失败：背包已满，Pawn=%s, ItemID=%s。"),
		*GetNameSafe(InstigatorPawn), *ItemToGrant.ID.ToString());
	return false;
}

void APickupData::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);

	if (!IsValid(ItemDataTable) || ItemID.IsNone())
	{
		return;
	}

	if (const FItemData* RowData = FindPickupItemData())
	{
		UE_LOG(LogEscapeInteraction, Verbose, TEXT("PickupData 查表同步模型成功：Pickup=%s, ItemID=%s, WorldMesh=%s。"),
			*GetNameSafe(this), *ItemID.ToString(), *GetNameSafe(RowData->WorldMesh.Get()));

		if (MeshComp && RowData->WorldMesh)
		{
			MeshComp->SetStaticMesh(RowData->WorldMesh);
		}
	}
	else
	{
		UE_LOG(LogEscapeInteraction, Warning, TEXT("PickupData 查表失败：在数据表 %s 中找不到 ItemID=%s，Pickup=%s。"),
			*GetNameSafe(ItemDataTable.Get()), *ItemID.ToString(), *GetNameSafe(this));
	}
}
