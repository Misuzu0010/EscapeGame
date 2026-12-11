// Copyright Epic Games, Inc. All Rights Reserved.

#if WITH_DEV_AUTOMATION_TESTS

#include "Combat/GAS/EscapeAbilitySystemComponent.h"
#include "Combat/GAS/EscapeAttributeSet.h"
#include "Combat/WeaponDefinition.h"
#include "Core/EscapeGameplayTags.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Equipment/EquipmentComponent.h"
#include "Equipment/EquipmentDefinition.h"
#include "Equipment/EscapeEquipmentSaveGame.h"
#include "GameFramework/Actor.h"
#include "Inventory/InventoryComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/AutomationTest.h"
#include "UI/CharacterAttributesMenuWidget.h"

namespace
{
	struct FEquipmentTestRig
	{
		UWorld* World = nullptr;
		bool bBegunPlay = false;
		AActor* Owner = nullptr;
		UEscapeAbilitySystemComponent* ASC = nullptr;
		UEscapeAttributeSet* Attributes = nullptr;
		UInventoryComponent* Inventory = nullptr;
		UEquipmentComponent* Equipment = nullptr;

		FEquipmentTestRig() = default;
		FEquipmentTestRig(const FEquipmentTestRig&) = delete;
		FEquipmentTestRig& operator=(const FEquipmentTestRig&) = delete;

		FEquipmentTestRig(FEquipmentTestRig&& Other) noexcept
			: World(Other.World)
			, bBegunPlay(Other.bBegunPlay)
			, Owner(Other.Owner)
			, ASC(Other.ASC)
			, Attributes(Other.Attributes)
			, Inventory(Other.Inventory)
			, Equipment(Other.Equipment)
		{
			Other.World = nullptr;
			Other.bBegunPlay = false;
			Other.Owner = nullptr;
			Other.ASC = nullptr;
			Other.Attributes = nullptr;
			Other.Inventory = nullptr;
			Other.Equipment = nullptr;
		}

		~FEquipmentTestRig()
		{
			if (IsValid(Owner))
			{
				Owner->Destroy();
				Owner = nullptr;
			}
			if (World)
			{
				if (bBegunPlay)
				{
					World->EndPlay(EEndPlayReason::Quit);
				}
				if (GEngine)
				{
					GEngine->DestroyWorldContext(World);
				}
				World->DestroyWorld(false);
				World = nullptr;
			}
		}

		static FEquipmentTestRig Create(int32 InventoryCapacity = 20)
		{
			FEquipmentTestRig Rig;
			if (GEngine)
			{
				Rig.World = UWorld::CreateWorld(EWorldType::Game, false);
				if (Rig.World)
				{
					FWorldContext& WorldContext = GEngine->CreateNewWorldContext(EWorldType::Game);
					WorldContext.SetCurrentWorld(Rig.World);
					const FURL Url;
					Rig.World->InitializeActorsForPlay(Url);
					Rig.World->BeginPlay();
					Rig.bBegunPlay = true;

					FActorSpawnParameters SpawnParams;
					SpawnParams.ObjectFlags = RF_Transient;
					Rig.Owner = Rig.World->SpawnActor<AActor>(AActor::StaticClass(), FTransform::Identity, SpawnParams);
				}
			}

			if (!Rig.Owner)
			{
				Rig.Owner = NewObject<AActor>(GetTransientPackage(), NAME_None, RF_Transient);
			}

			Rig.ASC = NewObject<UEscapeAbilitySystemComponent>(Rig.Owner, TEXT("TestASC"), RF_Transient);
			Rig.Attributes = NewObject<UEscapeAttributeSet>(Rig.Owner, TEXT("TestAttributes"), RF_Transient);
			Rig.Inventory = NewObject<UInventoryComponent>(Rig.Owner, TEXT("TestInventory"), RF_Transient);
			Rig.Equipment = NewObject<UEquipmentComponent>(Rig.Owner, TEXT("TestEquipment"), RF_Transient);

			Rig.Owner->AddOwnedComponent(Rig.ASC);
			Rig.Owner->AddOwnedComponent(Rig.Inventory);
			Rig.Owner->AddOwnedComponent(Rig.Equipment);

			if (Rig.World)
			{
				Rig.ASC->RegisterComponent();
				Rig.Inventory->RegisterComponent();
				Rig.Equipment->RegisterComponent();
			}

			Rig.ASC->AddAttributeSetSubobject(Rig.Attributes);
			Rig.ASC->InitializeAbilityActorInfo(Rig.Owner, Rig.Owner);

			Rig.Attributes->InitHealth(100.f);
			Rig.Attributes->InitMaxHealth(100.f);
			Rig.Attributes->InitStamina(100.f);
			Rig.Attributes->InitMaxStamina(100.f);
			Rig.Attributes->InitPosture(100.f);
			Rig.Attributes->InitMaxPosture(100.f);
			Rig.Attributes->InitAttackPower(20.f);
			Rig.Attributes->InitDefense(5.f);
			Rig.Attributes->InitCriticalChance(10.f);
			Rig.Attributes->InitCriticalDamage(150.f);

			Rig.Inventory->InventoryCapacity = InventoryCapacity;
			Rig.Inventory->Items.SetNum(InventoryCapacity);
			return Rig;
		}
	};

	UEquipmentDefinition* MakeEquipmentDef(
		const TCHAR* Name,
		EEquipmentSlot Slot,
		const FEquipmentStatBonus& Bonus,
		EEquipmentRarity Rarity = EEquipmentRarity::Rare,
		bool bEitherRing = true)
	{
		UEquipmentDefinition* Def = NewObject<UEquipmentDefinition>(GetTransientPackage(), FName(Name));
		Def->EquipmentSlot = Slot;
		Def->bAllowEitherRingSlot = bEitherRing;
		Def->Rarity = Rarity;
		Def->DisplayName = FText::FromString(Name);
		Def->StatBonus = Bonus;
		return Def;
	}

	FItemData MakeEquipmentItemData(UEquipmentDefinition* Def, const TCHAR* ItemId)
	{
		FItemData Data;
		Data.ID = FName(ItemId);
		Data.ItemType = (Def->EquipmentSlot == EEquipmentSlot::Amulet
			|| Def->EquipmentSlot == EEquipmentSlot::RelicBelt
			|| EscapeEquipmentHelpers::IsRingSlot(Def->EquipmentSlot))
			? EItemType::Accessory
			: EItemType::Armor;
		Data.ItemText.Name = Def->DisplayName;
		Data.DefaultCount = 1;
		Data.ItemLogic = Def;
		return Data;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FEscapeEquipmentAllTenSlotsAndGASStatsTest,
	"EscapeGame.Equipment.AllTenSlotsAndGASStats",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter
)

bool FEscapeEquipmentAllTenSlotsAndGASStatsTest::RunTest(const FString& Parameters)
{
	FEquipmentTestRig Rig = FEquipmentTestRig::Create(20);
	const int32 BaseCombatPower = UCharacterAttributesMenuWidget::ComputeCombatPower(Rig.Attributes);

	struct FSlotSpec
	{
		const TCHAR* Name;
		EEquipmentSlot Slot;
		FEquipmentStatBonus Bonus;
		bool bGrantSharedTag;
	};

	FEquipmentStatBonus HelmetBonus;    HelmetBonus.MaxHealthBonus = 30.f; HelmetBonus.DefenseBonus = 4.f;
	FEquipmentStatBonus ChestBonus;     ChestBonus.MaxHealthBonus = 50.f; ChestBonus.DefenseBonus = 10.f;
	FEquipmentStatBonus GlovesBonus;    GlovesBonus.AttackPowerBonus = 6.f; GlovesBonus.CriticalChanceBonus = 5.f;
	FEquipmentStatBonus LegsBonus;      LegsBonus.MaxStaminaBonus = 25.f; LegsBonus.DefenseBonus = 6.f;
	FEquipmentStatBonus BootsBonus;     BootsBonus.MaxStaminaBonus = 15.f; BootsBonus.MaxPostureBonus = 20.f;
	FEquipmentStatBonus OffhandBonus;   OffhandBonus.DefenseBonus = 8.f; OffhandBonus.MaxPostureBonus = 30.f;
	FEquipmentStatBonus AmuletBonus;    AmuletBonus.AttackPowerBonus = 8.f; AmuletBonus.CriticalDamageBonus = 25.f;
	FEquipmentStatBonus BeltBonus;      BeltBonus.MaxHealthBonus = 20.f; BeltBonus.MaxPostureBonus = 10.f;
	FEquipmentStatBonus RingLeftBonus;  RingLeftBonus.CriticalChanceBonus = 7.f;
	FEquipmentStatBonus RingRightBonus; RingRightBonus.CriticalChanceBonus = 8.f; RingRightBonus.CriticalDamageBonus = 15.f;

	const FSlotSpec Specs[] = {
		{TEXT("Test_Helmet"),    EEquipmentSlot::Helmet,    HelmetBonus,    true},
		{TEXT("Test_Chest"),     EEquipmentSlot::Chest,     ChestBonus,     true},
		{TEXT("Test_Gloves"),    EEquipmentSlot::Gloves,    GlovesBonus,    false},
		{TEXT("Test_Legs"),      EEquipmentSlot::Legs,      LegsBonus,      false},
		{TEXT("Test_Boots"),     EEquipmentSlot::Boots,     BootsBonus,     false},
		{TEXT("Test_Offhand"),   EEquipmentSlot::Offhand,   OffhandBonus,   false},
		{TEXT("Test_Amulet"),    EEquipmentSlot::Amulet,    AmuletBonus,    false},
		{TEXT("Test_RelicBelt"), EEquipmentSlot::RelicBelt, BeltBonus,      false},
		{TEXT("Test_RingLeft"),  EEquipmentSlot::RingLeft,  RingLeftBonus,  false},
		{TEXT("Test_RingRight"), EEquipmentSlot::RingRight, RingRightBonus, false},
	};

	const FGameplayTag SharedSetTag = EscapeGameplayTags::State_Status_HyperArmor;

	for (int32 Index = 0; Index < UE_ARRAY_COUNT(Specs); ++Index)
	{
		UEquipmentDefinition* Def = MakeEquipmentDef(Specs[Index].Name, Specs[Index].Slot, Specs[Index].Bonus);
		if (Specs[Index].bGrantSharedTag)
		{
			Def->GrantedTags.AddTag(SharedSetTag);
		}
		const FItemData ItemData = MakeEquipmentItemData(Def, Specs[Index].Name);
		TestEqual(TEXT("Equipment added to inventory"), Rig.Inventory->AddItem(ItemData, 1), 0);
	}

	// 依次经 InventoryComponent::TryUseItem 穿戴全部 10 件装备
	for (int32 Index = 0; Index < UE_ARRAY_COUNT(Specs); ++Index)
	{
		TestTrue(FString::Printf(TEXT("TryUseItem equips slot %d"), Index), Rig.Inventory->TryUseItem(Index));
	}

	TestEqual(TEXT("All 10 armor/accessory slots occupied"), Rig.Equipment->GetEquippedCount(), 10);
	TestEqual(TEXT("MaxHealth reflects +100 bonus"), Rig.Attributes->GetMaxHealth(), 200.f);
	TestEqual(TEXT("Health does not exploit-heal on MaxHealth rise"), Rig.Attributes->GetHealth(), 100.f);
	TestEqual(TEXT("MaxStamina reflects +40 bonus"), Rig.Attributes->GetMaxStamina(), 140.f);
	TestEqual(TEXT("MaxPosture reflects +60 bonus"), Rig.Attributes->GetMaxPosture(), 160.f);
	TestEqual(TEXT("AttackPower reflects +14 bonus"), Rig.Attributes->GetAttackPower(), 34.f);
	TestEqual(TEXT("Defense reflects +28 bonus"), Rig.Attributes->GetDefense(), 33.f);
	TestEqual(TEXT("CriticalChance reflects +20% bonus"), Rig.Attributes->GetCriticalChance(), 30.f);
	TestEqual(TEXT("CriticalDamage reflects +40% bonus"), Rig.Attributes->GetCriticalDamage(), 190.f);
	TestTrue(TEXT("CombatPower increased after full equipment"),
		UCharacterAttributesMenuWidget::ComputeCombatPower(Rig.Attributes) > BaseCombatPower);
	TestTrue(TEXT("Shared GrantedTag active"), Rig.ASC->HasMatchingGameplayTag(SharedSetTag));

	// 满血后卸下头盔 (+30 MaxHealth)：MaxHealth 降为 170 且 Health 同步钳制为 170；共享 Tag 因胸甲仍在而保持有效
	Rig.Attributes->SetHealth(200.f);
	TestTrue(TEXT("Unequip Helmet succeeds"), Rig.Equipment->UnequipSlotToInventory(EEquipmentSlot::Helmet));
	TestEqual(TEXT("MaxHealth dropped by 30"), Rig.Attributes->GetMaxHealth(), 170.f);
	TestEqual(TEXT("Health clamped to new MaxHealth 170"), Rig.Attributes->GetHealth(), 170.f);
	TestTrue(TEXT("Shared GrantedTag retained while Chest still equipped"), Rig.ASC->HasMatchingGameplayTag(SharedSetTag));

	// 再卸下胸甲：共享 Tag 引用计数归零移除
	TestTrue(TEXT("Unequip Chest succeeds"), Rig.Equipment->UnequipSlotToInventory(EEquipmentSlot::Chest));
	TestFalse(TEXT("Shared GrantedTag removed after both granting items unequipped"), Rig.ASC->HasMatchingGameplayTag(SharedSetTag));

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FEscapeEquipmentFullInventorySwapAndDualRingTest,
	"EscapeGame.Equipment.FullInventorySwapAndDualRing",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter
)

bool FEscapeEquipmentFullInventorySwapAndDualRingTest::RunTest(const FString& Parameters)
{
	FEquipmentTestRig Rig = FEquipmentTestRig::Create(4);

	FEquipmentStatBonus RingBonusA; RingBonusA.CriticalChanceBonus = 5.f;
	FEquipmentStatBonus RingBonusB; RingBonusB.CriticalChanceBonus = 9.f;
	FEquipmentStatBonus HelmBonus1; HelmBonus1.DefenseBonus = 10.f;
	FEquipmentStatBonus HelmBonus2; HelmBonus2.DefenseBonus = 25.f;

	UEquipmentDefinition* RingA = MakeEquipmentDef(TEXT("DualRing_A"), EEquipmentSlot::RingLeft, RingBonusA, EEquipmentRarity::Uncommon, true);
	UEquipmentDefinition* RingB = MakeEquipmentDef(TEXT("DualRing_B"), EEquipmentSlot::RingLeft, RingBonusB, EEquipmentRarity::Rare, true);
	UEquipmentDefinition* Helm1 = MakeEquipmentDef(TEXT("Helm_V1"), EEquipmentSlot::Helmet, HelmBonus1, EEquipmentRarity::Common, false);
	UEquipmentDefinition* Helm2 = MakeEquipmentDef(TEXT("Helm_V2"), EEquipmentSlot::Helmet, HelmBonus2, EEquipmentRarity::Epic, false);

	Rig.Inventory->Items[0].ItemData = MakeEquipmentItemData(RingA, TEXT("RingA"));
	Rig.Inventory->Items[0].Count = 1;
	Rig.Inventory->Items[0].bMarked = true;

	Rig.Inventory->Items[1].ItemData = MakeEquipmentItemData(RingB, TEXT("RingB"));
	Rig.Inventory->Items[1].Count = 1;

	Rig.Inventory->Items[2].ItemData = MakeEquipmentItemData(Helm1, TEXT("Helm1"));
	Rig.Inventory->Items[2].Count = 1;
	Rig.Inventory->Items[2].bMarked = true;

	Rig.Inventory->Items[3].ItemData = MakeEquipmentItemData(Helm2, TEXT("Helm2"));
	Rig.Inventory->Items[3].Count = 1;
	Rig.Inventory->Items[3].bMarked = false;

	// 双戒通用装备自动先填左戒再填右戒
	TestTrue(TEXT("Equip RingA to RingLeft"), Rig.Inventory->TryUseItem(0));
	TestTrue(TEXT("RingLeft occupied"), Rig.Equipment->IsSlotOccupied(EEquipmentSlot::RingLeft));
	TestFalse(TEXT("RingRight still empty"), Rig.Equipment->IsSlotOccupied(EEquipmentSlot::RingRight));

	TestTrue(TEXT("Equip RingB auto-routes to empty RingRight"), Rig.Inventory->TryUseItem(1));
	TestTrue(TEXT("RingRight now occupied"), Rig.Equipment->IsSlotOccupied(EEquipmentSlot::RingRight));
	TestEqual(TEXT("CritChance sums both rings (10 + 5 + 9)"), Rig.Attributes->GetCriticalChance(), 24.f);

	// 穿戴 Helm1 后将背包全部 4 格填满，测试满包 4/4 原位原子换装 Helm2
	TestTrue(TEXT("Equip Helm1"), Rig.Inventory->TryUseItem(2));
	TestEqual(TEXT("Defense after Helm1 (5 + 10)"), Rig.Attributes->GetDefense(), 15.f);

	FItemData Filler;
	Filler.ID = TEXT("FillerKey");
	Filler.ItemType = EItemType::Key;
	for (int32 SlotIdx : {0, 1, 2})
	{
		Rig.Inventory->Items[SlotIdx].ItemData = Filler;
		Rig.Inventory->Items[SlotIdx].Count = 1;
	}

	// 满包状态下尝试卸下应被安全拒绝
	TestFalse(TEXT("Unequip refused when inventory is full"), Rig.Equipment->UnequipSlotToInventory(EEquipmentSlot::Helmet));
	TestEqual(TEXT("Defense unchanged after refused unequip"), Rig.Attributes->GetDefense(), 15.f);

	// 满包状态下从 3 号槽穿戴 Helm2 应原位与 Helm1 互换，且保留 Helm1 的 bMarked=true
	TestTrue(TEXT("Full-inventory atomic swap Helm2 <-> Helm1 succeeds"), Rig.Inventory->TryUseItem(3));
	TestEqual(TEXT("Defense updated to Helm2 (5 + 25)"), Rig.Attributes->GetDefense(), 30.f);
	TestEqual(TEXT("Slot 3 now holds swapped-out Helm1"), Rig.Inventory->Items[3].ItemData.ID, FName(TEXT("Helm1")));
	TestEqual(TEXT("Slot 3 count is 1"), Rig.Inventory->Items[3].Count, 1);
	TestTrue(TEXT("Swapped-out Helm1 preserved bMarked"), Rig.Inventory->Items[3].bMarked);

	// 腾出 1 个空槽后卸下 Helm2 成功
	Rig.Inventory->Items[0] = FItemStack();
	TestTrue(TEXT("Unequip succeeds once inventory has free slot"), Rig.Equipment->UnequipSlotToInventory(EEquipmentSlot::Helmet));
	TestEqual(TEXT("Defense returned to base 5"), Rig.Attributes->GetDefense(), 5.f);
	TestEqual(TEXT("Helm2 returned to slot 0"), Rig.Inventory->Items[0].ItemData.ID, FName(TEXT("Helm2")));

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FEscapeEquipmentSaveLoadAndCombatGateTest,
	"EscapeGame.Equipment.SaveLoadAndCombatGate",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter
)

bool FEscapeEquipmentSaveLoadAndCombatGateTest::RunTest(const FString& Parameters)
{
	FEquipmentTestRig Rig = FEquipmentTestRig::Create(10);

	FEquipmentStatBonus ChestBonus; ChestBonus.DefenseBonus = 18.f; ChestBonus.MaxHealthBonus = 40.f;
	FEquipmentStatBonus AmuletBonus; AmuletBonus.AttackPowerBonus = 12.f;

	UEquipmentDefinition* ChestDef = MakeEquipmentDef(TEXT("Persist_Chest"), EEquipmentSlot::Chest, ChestBonus, EEquipmentRarity::Legendary);
	UEquipmentDefinition* AmuletDef = MakeEquipmentDef(TEXT("Persist_Amulet"), EEquipmentSlot::Amulet, AmuletBonus, EEquipmentRarity::Epic);

	TestTrue(TEXT("Equip Chest direct"), Rig.Equipment->EquipItemDirect(MakeEquipmentItemData(ChestDef, TEXT("PersistChest")), EEquipmentSlot::Chest, true));
	TestTrue(TEXT("Equip Amulet direct"), Rig.Equipment->EquipItemDirect(MakeEquipmentItemData(AmuletDef, TEXT("PersistAmulet")), EEquipmentSlot::Amulet, false));
	TestEqual(TEXT("AttackPower = 32 before save"), Rig.Attributes->GetAttackPower(), 32.f);
	TestEqual(TEXT("Defense = 23 before save"), Rig.Attributes->GetDefense(), 23.f);

	// 1. SaveGame 对象序列化往返 + 本地槽位读写
	const FString TestSlotName = TEXT("EscapeEquipmentAutomationTestSlot");
	UGameplayStatics::DeleteGameInSlot(TestSlotName, 0);
	TestTrue(TEXT("SaveEquipmentToSlot succeeds"), Rig.Equipment->SaveEquipmentToSlot(TestSlotName, 0));

	Rig.Equipment->ClearAllEquipment();
	TestEqual(TEXT("Equipped count 0 after clear"), Rig.Equipment->GetEquippedCount(), 0);
	TestEqual(TEXT("AttackPower restored to base 20 after clear"), Rig.Attributes->GetAttackPower(), 20.f);
	TestEqual(TEXT("Defense restored to base 5 after clear"), Rig.Attributes->GetDefense(), 5.f);

	TestTrue(TEXT("LoadEquipmentFromSlot restores saved equipment"), Rig.Equipment->LoadEquipmentFromSlot(TestSlotName, 0));
	UGameplayStatics::DeleteGameInSlot(TestSlotName, 0);

	TestEqual(TEXT("Equipped count 2 after load"), Rig.Equipment->GetEquippedCount(), 2);
	TestEqual(TEXT("AttackPower restored to 32 after load"), Rig.Attributes->GetAttackPower(), 32.f);
	TestEqual(TEXT("Defense restored to 23 after load"), Rig.Attributes->GetDefense(), 23.f);
	TestEqual(TEXT("MaxHealth restored to 140 after load"), Rig.Attributes->GetMaxHealth(), 140.f);

	FEquippedItemEntry RestoredChest;
	TestTrue(TEXT("Chest entry restored"), Rig.Equipment->GetEquippedEntry(EEquipmentSlot::Chest, RestoredChest));
	TestTrue(TEXT("Restored Chest retained bMarked=true"), RestoredChest.bMarked);

	// 2. 损坏/槽位错配存档记录应被安全拒绝
	TArray<FEquipmentSaveRecord> CorruptedRecords = Rig.Equipment->ExportSaveRecords();
	FEquipmentSaveRecord BadRecord;
	BadRecord.Slot = EEquipmentSlot::Boots;
	BadRecord.ItemID = TEXT("CorruptedChestInBoots");
	BadRecord.ItemLogicPath = FSoftObjectPath(ChestDef);
	CorruptedRecords.Add(BadRecord);
	TestFalse(TEXT("ImportSaveRecords flags mismatched slot record"), Rig.Equipment->ImportSaveRecords(CorruptedRecords));
	TestFalse(TEXT("Corrupted item was not placed into Boots slot"), Rig.Equipment->IsSlotOccupied(EEquipmentSlot::Boots));
	TestTrue(TEXT("Valid Chest record still loaded"), Rig.Equipment->IsSlotOccupied(EEquipmentSlot::Chest));

	// 3. 死亡态禁止修改装备（以 GAS Action.State.Dead 为唯一死亡态真相）
	Rig.ASC->AddLooseGameplayTag(EscapeGameplayTags::Action_State_Dead);
	TestFalse(TEXT("CanModifyEquipment false when Dead"), Rig.Equipment->CanModifyEquipment());
	TestFalse(TEXT("Unequip blocked when Dead"), Rig.Equipment->UnequipSlotToInventory(EEquipmentSlot::Chest));

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FEscapeEquipmentCombatExecutionDamageTest,
	"EscapeGame.Equipment.CombatDamageUsesEquipmentStats",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter
)

bool FEscapeEquipmentCombatExecutionDamageTest::RunTest(const FString& Parameters)
{
	FEquipmentTestRig Attacker = FEquipmentTestRig::Create(10);
	FEquipmentTestRig Defender = FEquipmentTestRig::Create(10);

	// 攻击者基础 Attack=20, CritChance=0, CritDamage=150 -> 穿戴 +30 攻, +100% 暴击, +50% 暴伤 => 攻击=50, 100% 暴击, 2.0x 暴伤
	Attacker.Attributes->InitCriticalChance(0.f);
	FEquipmentStatBonus AtkBonus;
	AtkBonus.AttackPowerBonus = 30.f;
	AtkBonus.CriticalChanceBonus = 100.f;
	AtkBonus.CriticalDamageBonus = 50.f;
	UEquipmentDefinition* AtkAmulet = MakeEquipmentDef(TEXT("Combat_AtkAmulet"), EEquipmentSlot::Amulet, AtkBonus);
	TestTrue(TEXT("Attacker equips AtkAmulet"), Attacker.Equipment->EquipDefinitionDirect(AtkAmulet));

	// 防守者基础 Defense=5 -> 穿戴 +15 防御胸甲 => 防御=20；伤害 = (50 * 1.0 - 20) * 2.0 = 60
	FEquipmentStatBonus DefBonus;
	DefBonus.DefenseBonus = 15.f;
	UEquipmentDefinition* DefChest = MakeEquipmentDef(TEXT("Combat_DefChest"), EEquipmentSlot::Chest, DefBonus);
	TestTrue(TEXT("Defender equips DefChest"), Defender.Equipment->EquipDefinitionDirect(DefChest));

	TestTrue(TEXT("ApplyAttackEffectToTarget succeeds"),
		Attacker.ASC->ApplyAttackEffectToTarget(Defender.ASC, 1.0f, 0.f, 0.f, Attacker.Owner));
	TestEqual(TEXT("Defender took exact equipment-modified critical damage (100 - 60 = 40)"),
		Defender.Attributes->GetHealth(), 40.f);

	return true;
}

#endif
