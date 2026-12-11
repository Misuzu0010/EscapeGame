#include "Interaction/InteractChest.h"

#include "Algo/StableSort.h"
#include "Components/BoxComponent.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Dialogue/DialogueQuestSubsystem.h"
#include "Engine/DataTable.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "Interaction/InteractComponent.h"
#include "Interaction/PickupData.h"
#include "Inventory/InventoryComponent.h"

namespace
{
	/** 判断物品类型是否属于钥匙/任务关键物品（在溢出策略下优先进入背包）。 */
	bool IsHighPriorityChestItemType(const EItemType ItemType)
	{
		return ItemType == EItemType::Key || ItemType == EItemType::QuestItem;
	}
}

AInteractChest::AInteractChest()
{
	PrimaryActorTick.bCanEverTick = false;
	OverflowPickupClass = APickupData::StaticClass();

	RootScene = CreateDefaultSubobject<USceneComponent>(TEXT("RootScene"));
	SetRootComponent(RootScene);

	BaseMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("BaseMesh"));
	BaseMesh->SetupAttachment(RootScene);
	BaseMesh->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);

	LidMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("LidMesh"));
	LidMesh->SetupAttachment(BaseMesh);
	LidMesh->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);

	InteractBox = CreateDefaultSubobject<UBoxComponent>(TEXT("InteractBox"));
	InteractBox->SetupAttachment(RootScene);
	InteractBox->SetBoxExtent(FVector(120.0f, 120.0f, 100.0f));
	InteractBox->SetRelativeLocation(FVector(0.0f, 0.0f, 70.0f));
	InteractBox->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	InteractBox->SetCollisionObjectType(ECC_WorldDynamic);
	InteractBox->SetCollisionResponseToAllChannels(ECR_Ignore);
	InteractBox->SetCollisionResponseToChannel(ECC_WorldDynamic, ECR_Block);
	InteractBox->SetCollisionResponseToChannel(ECC_Visibility, ECR_Ignore);
	InteractBox->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);
}

void AInteractChest::BeginPlay()
{
	Super::BeginPlay();

	if (PersistenceFlagID.IsValid())
	{
		if (UGameInstance* GI = GetGameInstance())
		{
			if (const UDialogueQuestSubsystem* DQSubsystem = GI->GetSubsystem<UDialogueQuestSubsystem>())
			{
				if (DQSubsystem->GetGlobalFlagBool(PersistenceFlagID))
				{
					bIsOpened = true;
					bRemainingLootInitialized = true;
					RemainingLootItems.Reset();
					ApplyOpenedVisualState();
				}
			}
		}
	}
}

bool AInteractChest::CanInteract_Implementation(AActor* Interactor) const
{
	return !bIsOpened && IsValid(Interactor);
}

FText AInteractChest::GetInteractText_Implementation(AActor* Interactor) const
{
	if (!CanInteract_Implementation(Interactor))
	{
		return FText::GetEmpty();
	}

	if (!InteractPromptText.IsEmpty())
	{
		return InteractPromptText;
	}

	return NSLOCTEXT("EscapeGameInteraction", "ChestOpenPrompt", "打开宝箱");
}

bool AInteractChest::Interact_Implementation(APawn* InstigatorPawn)
{
	if (!IsValid(InstigatorPawn) || !IInteractableInterface::Execute_CanInteract(this, InstigatorPawn))
	{
		return false;
	}

	UInventoryComponent* Inventory = InstigatorPawn->FindComponentByClass<UInventoryComponent>();
	if (!IsValid(Inventory))
	{
		UE_LOG(LogEscapeInteraction, Warning,
			TEXT("InteractChest 开启失败：Pawn=%s 缺少 UInventoryComponent。Chest=%s。"),
			*GetNameSafe(InstigatorPawn),
			*GetNameSafe(this));
		return false;
	}

	EnsureRemainingLootInitialized();
	if (RemainingLootItems.IsEmpty())
	{
		CommitChestOpened();
		return true;
	}

	UDataTable* DataTable = ResolveDataTable();
	TArray<FItemGrantRequest> ValidatedRequests;
	if (!ValidateRemainingEntries(DataTable, ValidatedRequests))
	{
		UE_LOG(LogEscapeInteraction, Error,
			TEXT("InteractChest 开启中止：存在无效 ItemID 或数据表缺失，零副作用退出。Chest=%s。"),
			*GetNameSafe(this));
		return false;
	}

	if (FullInventoryPolicy == EChestFullInventoryPolicy::RefuseOpen)
	{
		if (!Inventory->CanFitItems(ValidatedRequests))
		{
			UE_LOG(LogEscapeInteraction, Log,
				TEXT("InteractChest 拒开：玩家背包空间不足（RefuseOpen）。Chest=%s。"),
				*GetNameSafe(this));
			OnChestInventoryFull();
			return false;
		}

		for (const FItemGrantRequest& Request : ValidatedRequests)
		{
			const int32 Leftover = Inventory->AddItem(Request.ItemData, Request.Count);
			if (Leftover > 0)
			{
				UE_LOG(LogEscapeInteraction, Error,
					TEXT("InteractChest RefuseOpen 异常：CanFitItems 通过但 AddItem 仍有余量 %d（ItemID=%s）。"),
					Leftover,
					*Request.ItemData.ID.ToString());
			}
		}

		RemainingLootItems.Reset();
		CommitChestOpened();
		return true;
	}

	if (FullInventoryPolicy == EChestFullInventoryPolicy::SpawnOverflowPickup)
	{
		// 按 Key/QuestItem 优先稳定排序，确保关键任务物品最先尝试进入背包。
		struct FResolvedEntry
		{
			FChestItemEntry Entry;
			FItemData ItemData;
		};
		TArray<FResolvedEntry> OrderedEntries;
		OrderedEntries.Reserve(RemainingLootItems.Num());
		for (int32 Index = 0; Index < RemainingLootItems.Num(); ++Index)
		{
			FResolvedEntry Resolved;
			Resolved.Entry = RemainingLootItems[Index];
			Resolved.ItemData = ValidatedRequests[Index].ItemData;
			OrderedEntries.Add(MoveTemp(Resolved));
		}

		Algo::StableSort(OrderedEntries, [](const FResolvedEntry& Left, const FResolvedEntry& Right)
		{
			const bool bLeftHigh = IsHighPriorityChestItemType(Left.ItemData.ItemType);
			const bool bRightHigh = IsHighPriorityChestItemType(Right.ItemData.ItemType);
			return bLeftHigh && !bRightHigh;
		});

		TArray<FChestItemEntry> UndeliveredEntries;
		bool bDeliveredAnything = false;

		for (const FResolvedEntry& Resolved : OrderedEntries)
		{
			const int32 Leftover = Inventory->AddItem(Resolved.ItemData, Resolved.Entry.Count);
			if (Leftover < Resolved.Entry.Count)
			{
				bDeliveredAnything = true;
			}

			if (Leftover <= 0)
			{
				continue;
			}

			APickupData* OverflowActor = SpawnOverflowPickupActor(DataTable, Resolved.Entry.ItemID, Leftover);
			if (IsValid(OverflowActor))
			{
				bDeliveredAnything = true;
				continue;
			}

			// 生成失败保物品契约：将未交付余量保留在 RemainingLootItems，拒绝提交开箱态，支持二次零重复补领。
			FChestItemEntry RetainedEntry;
			RetainedEntry.ItemID = Resolved.Entry.ItemID;
			RetainedEntry.Count = Leftover;
			UndeliveredEntries.Add(RetainedEntry);
			UE_LOG(LogEscapeInteraction, Error,
				TEXT("InteractChest 溢出拾取物生成失败，已保留余量待补领：Chest=%s，ItemID=%s，Leftover=%d。"),
				*GetNameSafe(this),
				*Resolved.Entry.ItemID.ToString(),
				Leftover);
		}

		RemainingLootItems = MoveTemp(UndeliveredEntries);
		if (RemainingLootItems.IsEmpty())
		{
			CommitChestOpened();
			return true;
		}

		return bDeliveredAnything;
	}

	// PartialAccept：能收多少收多少，未放入余量保留在箱内等待下次补领。
	TArray<FChestItemEntry> UndeliveredEntries;
	bool bDeliveredAnything = false;
	for (int32 Index = 0; Index < RemainingLootItems.Num(); ++Index)
	{
		const FChestItemEntry& Entry = RemainingLootItems[Index];
		const FItemData& ItemData = ValidatedRequests[Index].ItemData;
		const int32 Leftover = Inventory->AddItem(ItemData, Entry.Count);
		if (Leftover < Entry.Count)
		{
			bDeliveredAnything = true;
		}
		if (Leftover > 0)
		{
			FChestItemEntry Retained;
			Retained.ItemID = Entry.ItemID;
			Retained.Count = Leftover;
			UndeliveredEntries.Add(Retained);
		}
	}

	RemainingLootItems = MoveTemp(UndeliveredEntries);
	if (RemainingLootItems.IsEmpty())
	{
		CommitChestOpened();
		return true;
	}

	if (!bDeliveredAnything)
	{
		OnChestInventoryFull();
	}
	return bDeliveredAnything;
}

UDataTable* AInteractChest::ResolveDataTable()
{
	if (IsValid(ItemDataTable))
	{
		return ItemDataTable;
	}

	ItemDataTable = LoadObject<UDataTable>(nullptr, TEXT("/Game/Data/DT_ItemData.DT_ItemData"));
	return ItemDataTable;
}

void AInteractChest::EnsureRemainingLootInitialized()
{
	if (bRemainingLootInitialized)
	{
		return;
	}

	RemainingLootItems = LootItems;
	bRemainingLootInitialized = true;
}

bool AInteractChest::ValidateRemainingEntries(UDataTable* DataTable, TArray<FItemGrantRequest>& OutRequests) const
{
	OutRequests.Reset();
	if (!IsValid(DataTable))
	{
		return false;
	}

	OutRequests.Reserve(RemainingLootItems.Num());
	for (const FChestItemEntry& Entry : RemainingLootItems)
	{
		if (Entry.ItemID.IsNone() || Entry.Count <= 0)
		{
			return false;
		}

		const FItemData* Row = DataTable->FindRow<FItemData>(Entry.ItemID, TEXT("AInteractChest::ValidateRemainingEntries"), false);
		if (!Row)
		{
			return false;
		}

		FItemGrantRequest Request;
		Request.ItemData = *Row;
		if (Request.ItemData.ID.IsNone())
		{
			Request.ItemData.ID = Entry.ItemID;
		}
		Request.Count = Entry.Count;
		OutRequests.Add(MoveTemp(Request));
	}

	return true;
}

APickupData* AInteractChest::SpawnOverflowPickupActor(UDataTable* DataTable, const FName ItemID, const int32 Count) const
{
	UWorld* World = GetWorld();
	if (!IsValid(World) || !OverflowPickupClass || ItemID.IsNone() || Count <= 0)
	{
		return nullptr;
	}

	const FVector FrontPoint = GetActorLocation() + GetActorForwardVector() * 100.0f;
	const FVector TraceStart = FrontPoint + FVector(0.0f, 0.0f, 200.0f);
	const FVector TraceEnd = FrontPoint - FVector(0.0f, 0.0f, 600.0f);
	FHitResult GroundHit;
	FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(ChestOverflowGroundTrace), false, this);
	const bool bHitGround = World->LineTraceSingleByChannel(GroundHit, TraceStart, TraceEnd, ECC_WorldStatic, QueryParams);
	const FVector SpawnLocation = bHitGround
		? (GroundHit.ImpactPoint + FVector(0.0f, 0.0f, 15.0f))
		: (FrontPoint + FVector(0.0f, 0.0f, 20.0f));

	FActorSpawnParameters SpawnParams;
	SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn;
	APickupData* SpawnedPickup = World->SpawnActor<APickupData>(
		OverflowPickupClass,
		SpawnLocation,
		FRotator::ZeroRotator,
		SpawnParams);
	if (!IsValid(SpawnedPickup))
	{
		return nullptr;
	}

	SpawnedPickup->ConfigurePickup(DataTable, ItemID, Count);
	SpawnedPickup->SetLifeSpan(0.0f);
	return SpawnedPickup;
}

void AInteractChest::CommitChestOpened()
{
	bIsOpened = true;
	ApplyOpenedVisualState();

	if (UGameInstance* GI = GetGameInstance())
	{
		if (UDialogueQuestSubsystem* DQSubsystem = GI->GetSubsystem<UDialogueQuestSubsystem>())
		{
			if (PersistenceFlagID.IsValid())
			{
				DQSubsystem->SetGlobalFlagBool(PersistenceFlagID, true, 1);
			}
			if (OnOpenedWorldEventTag.IsValid())
			{
				DQSubsystem->NotifyWorldEventTriggered(OnOpenedWorldEventTag, PersistenceFlagID);
			}
		}
	}

	OnChestOpened();
}

void AInteractChest::ApplyOpenedVisualState()
{
	if (IsValid(LidMesh))
	{
		FRotator LidRot = LidMesh->GetRelativeRotation();
		LidRot.Pitch = OpenLidPitchAngle;
		LidMesh->SetRelativeRotation(LidRot);
	}
}
