#include "Combat/Loot/LootTableAsset.h"

void ULootTableAsset::RollDrops(FRandomStream& Rng, TArray<FLootRolledItem>& OutDrops) const
{
	OutDrops.Reset();

	auto RollEntryCount = [&Rng](const FLootDropEntry& Entry) -> int32
	{
		const int32 SafeMin = FMath::Max(1, Entry.MinCount);
		const int32 SafeMax = FMath::Max(SafeMin, Entry.MaxCount);
		return (SafeMin == SafeMax) ? SafeMin : Rng.RandRange(SafeMin, SafeMax);
	};

	// 1. 独立保底掉落池
	for (const FLootDropEntry& Entry : GuaranteedDrops)
	{
		if (Entry.ItemID.IsNone() || Entry.DropChance <= 0.0f)
		{
			continue;
		}

		if (Entry.DropChance >= 1.0f || Rng.FRand() <= Entry.DropChance)
		{
			FLootRolledItem Rolled;
			Rolled.ItemID = Entry.ItemID;
			Rolled.Count = RollEntryCount(Entry);
			OutDrops.Add(Rolled);
		}
	}

	// 2. 加权随机池
	if (RandomRollCount <= 0 || RandomPoolTriggerChance <= 0.0f || RandomPool.IsEmpty())
	{
		return;
	}

	float TotalWeight = 0.0f;
	for (const FLootDropEntry& Entry : RandomPool)
	{
		if (!Entry.ItemID.IsNone() && Entry.Weight > 0.0f)
		{
			TotalWeight += Entry.Weight;
		}
	}

	if (TotalWeight <= 0.0f)
	{
		return;
	}

	for (int32 RollIdx = 0; RollIdx < RandomRollCount; ++RollIdx)
	{
		if (RandomPoolTriggerChance < 1.0f && Rng.FRand() > RandomPoolTriggerChance)
		{
			continue;
		}

		float PickValue = Rng.FRandRange(0.0f, TotalWeight);
		for (const FLootDropEntry& Entry : RandomPool)
		{
			if (Entry.ItemID.IsNone() || Entry.Weight <= 0.0f)
			{
				continue;
			}

			PickValue -= Entry.Weight;
			if (PickValue <= 0.0f)
			{
				FLootRolledItem Rolled;
				Rolled.ItemID = Entry.ItemID;
				Rolled.Count = RollEntryCount(Entry);
				OutDrops.Add(Rolled);
				break;
			}
		}
	}
}
