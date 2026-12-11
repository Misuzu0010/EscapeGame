#include "Combat/Loot/EnemyLootDropComponent.h"

#include "AI/AICharacter_1.h"
#include "Combat/Loot/LootTableAsset.h"
#include "Engine/DataTable.h"
#include "Engine/World.h"
#include "Interaction/PickupData.h"
#include "Inventory/ItemData.h"

UEnemyLootDropComponent::UEnemyLootDropComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
	PickupClass = APickupData::StaticClass();
}

void UEnemyLootDropComponent::BeginPlay()
{
	Super::BeginPlay();

	if (AAICharacter_1* EnemyOwner = Cast<AAICharacter_1>(GetOwner()))
	{
		EnemyOwner->OnEnemyDefeated.AddUniqueDynamic(this, &UEnemyLootDropComponent::HandleOwnerEnemyDefeated);
	}
}

void UEnemyLootDropComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (AAICharacter_1* EnemyOwner = Cast<AAICharacter_1>(GetOwner()))
	{
		EnemyOwner->OnEnemyDefeated.RemoveDynamic(this, &UEnemyLootDropComponent::HandleOwnerEnemyDefeated);
	}

	Super::EndPlay(EndPlayReason);
}

void UEnemyLootDropComponent::HandleOwnerEnemyDefeated(AAICharacter_1* DefeatedEnemy, FGameplayTag EnemyTypeTag)
{
	if (bHasDroppedLoot || !IsValid(LootTable) || !PickupClass)
	{
		return;
	}

	AActor* OwnerActor = IsValid(DefeatedEnemy) ? static_cast<AActor*>(DefeatedEnemy) : GetOwner();
	UWorld* World = GetWorld();
	if (!IsValid(OwnerActor) || !IsValid(World))
	{
		return;
	}

	bHasDroppedLoot = true;

	FRandomStream Rng(DeterministicSeedOverride != 0 ? DeterministicSeedOverride : FMath::Rand());
	TArray<FLootRolledItem> RolledDrops;
	LootTable->RollDrops(Rng, RolledDrops);
	if (RolledDrops.IsEmpty())
	{
		return;
	}

	UDataTable* DataTable = LootTable->ItemDataTable;
	if (!IsValid(DataTable))
	{
		DataTable = LoadObject<UDataTable>(nullptr, TEXT("/Game/Data/DT_ItemData.DT_ItemData"));
	}

	const FVector EnemyLocation = OwnerActor->GetActorLocation();
	FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(EnemyLootGroundTrace), false, OwnerActor);

	for (const FLootRolledItem& Drop : RolledDrops)
	{
		if (Drop.ItemID.IsNone() || Drop.Count <= 0)
		{
			continue;
		}

		const float AngleRad = Rng.FRandRange(0.0f, 2.0f * PI);
		const float Radius = (DropScatterRadius > 0.0f) ? Rng.FRandRange(0.0f, DropScatterRadius) : 0.0f;
		const FVector HorizontalOffset(FMath::Cos(AngleRad) * Radius, FMath::Sin(AngleRad) * Radius, 0.0f);
		const FVector DropBase = EnemyLocation + HorizontalOffset;

		const FVector TraceStart = DropBase + FVector(0.0f, 0.0f, 150.0f);
		const FVector TraceEnd = DropBase - FVector(0.0f, 0.0f, 500.0f);
		FHitResult GroundHit;
		const bool bHitGround = World->LineTraceSingleByChannel(GroundHit, TraceStart, TraceEnd, ECC_WorldStatic, QueryParams);
		const FVector SpawnLocation = bHitGround
			? (GroundHit.ImpactPoint + FVector(0.0f, 0.0f, 15.0f))
			: (DropBase + FVector(0.0f, 0.0f, 20.0f));

		FActorSpawnParameters SpawnParams;
		SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn;
		APickupData* PickupActor = World->SpawnActor<APickupData>(
			PickupClass,
			SpawnLocation,
			FRotator::ZeroRotator,
			SpawnParams);
		if (!IsValid(PickupActor))
		{
			continue;
		}

		PickupActor->ConfigurePickup(DataTable, Drop.ItemID, Drop.Count);

		bool bIsPermanentKeyOrQuest = false;
		if (IsValid(DataTable))
		{
			if (const FItemData* Row = DataTable->FindRow<FItemData>(Drop.ItemID, TEXT("EnemyLootDropComponent"), false))
			{
				bIsPermanentKeyOrQuest = (Row->ItemType == EItemType::Key || Row->ItemType == EItemType::QuestItem);
			}
		}

		PickupActor->SetLifeSpan(bIsPermanentKeyOrQuest ? 0.0f : FMath::Max(0.0f, DropLifeSpanSeconds));
	}
}
