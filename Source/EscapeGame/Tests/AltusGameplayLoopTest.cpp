// Copyright Epic Games, Inc. All Rights Reserved.

#if WITH_DEV_AUTOMATION_TESTS

#include "AI/AICharacter_1.h"
#include "AI/Boss/BossTacticalBrainComponent.h"
#include "AI/Boss/EscapeBossCharacter.h"
#include "AI/Services/BTService_UpdateCombatTarget.h"
#include "AI/Spawning/AltusEnemyAIController.h"
#include "AI/Spawning/EscapeWorldZoneSubsystem.h"
#include "AI/Spawning/FreeRoamEnemySpawner.h"
#include "AI/Spawning/SafeZoneVolume.h"
#include "Animation/AnimMontage.h"
#include "BehaviorTree/Blackboard/BlackboardKeyType_Bool.h"
#include "BehaviorTree/Blackboard/BlackboardKeyType_Float.h"
#include "BehaviorTree/Blackboard/BlackboardKeyType_Object.h"
#include "BehaviorTree/Blackboard/BlackboardKeyType_Vector.h"
#include "BehaviorTree/BlackboardComponent.h"
#include "BehaviorTree/BlackboardData.h"
#include "Character/EscapeGameCharacter.h"
#include "Combat/CombatReactionProfileDataAsset.h"
#include "Combat/Encounter/BossArenaController.h"
#include "Combat/Encounter/CombatEncounterDirector.h"
#include "Combat/FSM/CombatActionArbiterComponent.h"
#include "Combat/GAS/Abilities/EscapeExecutionAbility.h"
#include "Combat/GAS/CombatPostureRecoveryComponent.h"
#include "Combat/GAS/EscapeAbilitySystemComponent.h"
#include "Combat/GAS/EscapeAttributeSet.h"
#include "Combat/Loot/EnemyLootDropComponent.h"
#include "Combat/Loot/LootTableAsset.h"
#include "Components/BoxComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/SceneComponent.h"
#include "Core/EscapeGameGameMode.h"
#include "Core/EscapeGameplayTags.h"
#include "Dialogue/DialogueDefinition.h"
#include "Dialogue/DialogueParticipantComponent.h"
#include "Dialogue/DialogueQuestSubsystem.h"
#include "Dialogue/QuestDefinition.h"
#include "Engine/DataTable.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerStart.h"
#include "GameFramework/WorldSettings.h"
#include "Interaction/BossArenaGate.h"
#include "Interaction/InteractChest.h"
#include "Interaction/PickupData.h"
#include "Interfaces/InteractableInterface.h"
#include "Inventory/InventoryComponent.h"
#include "Inventory/ItemData.h"
#include "Inventory/ItemDefinition.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/AutomationTest.h"
#include "Perception/AIPerceptionComponent.h"

namespace
{
	/** 独立无头测试世界 + GameInstance + 可选 GameMode 的 RAII 夹具，确保测试间零状态泄漏。 */
	struct FAltusTestWorldRig
	{
		UGameInstance* GameInstance = nullptr;
		UWorld* World = nullptr;
		UDialogueQuestSubsystem* DQSubsystem = nullptr;
		UEscapeWorldZoneSubsystem* ZoneSubsystem = nullptr;
		AEscapeGameGameMode* GameMode = nullptr;
		bool bBegunPlay = false;

		FAltusTestWorldRig() = default;
		FAltusTestWorldRig(const FAltusTestWorldRig&) = delete;
		FAltusTestWorldRig& operator=(const FAltusTestWorldRig&) = delete;

		~FAltusTestWorldRig()
		{
			if (IsValid(World))
			{
				World->WorldType = EWorldType::Game;
				if (bBegunPlay)
				{
					World->EndPlay(EEndPlayReason::Quit);
				}
			}
			if (IsValid(GameInstance))
			{
				GameInstance->Shutdown();
				GameInstance = nullptr;
			}
			if (IsValid(World))
			{
				if (GEngine)
				{
					GEngine->DestroyWorldContext(World);
				}
				World->DestroyWorld(false);
				World = nullptr;
			}
		}

		bool Init(const bool bWithEscapeGameMode = false)
		{
			if (!GEngine)
			{
				return false;
			}

			GameInstance = NewObject<UGameInstance>(GEngine);
			if (!IsValid(GameInstance))
			{
				return false;
			}
			GameInstance->Init();
			DQSubsystem = GameInstance->GetSubsystem<UDialogueQuestSubsystem>();

			World = UWorld::CreateWorld(EWorldType::Game, false);
			if (!IsValid(World))
			{
				return false;
			}

			FWorldContext& WorldContext = GEngine->CreateNewWorldContext(EWorldType::Game);
			WorldContext.SetCurrentWorld(World);
			WorldContext.OwningGameInstance = GameInstance;
			World->SetGameInstance(GameInstance);

			if (AWorldSettings* WorldSettings = World->GetWorldSettings())
			{
				WorldSettings->DefaultGameMode = bWithEscapeGameMode
					? TSubclassOf<AGameModeBase>(AEscapeGameGameMode::StaticClass())
					: TSubclassOf<AGameModeBase>(AGameModeBase::StaticClass());
			}
			World->CreateAISystem();
			World->SetGameMode(FURL());
			if (bWithEscapeGameMode)
			{
				GameMode = Cast<AEscapeGameGameMode>(World->GetAuthGameMode());
			}

			World->InitializeActorsForPlay(FURL());
			World->BeginPlay();
			bBegunPlay = true;

			ZoneSubsystem = World->GetSubsystem<UEscapeWorldZoneSubsystem>();
			return IsValid(DQSubsystem) && IsValid(ZoneSubsystem);
		}
	};

	/** 创建临时内存 UDataTable 并写入测试行。 */
	UDataTable* CreateTransientItemDataTable(UObject* Outer)
	{
		UDataTable* Table = NewObject<UDataTable>(Outer, NAME_None, RF_Transient);
		Table->RowStruct = FItemData::StaticStruct();
		return Table;
	}

	/** 向临时物品数据表追加一行（可选是否可堆叠）。 */
	void AddTestItemRow(
		UDataTable* Table,
		const FName RowName,
		const EItemType ItemType,
		const bool bStackable,
		const int32 MaxStackCount = 99)
	{
		UItemDefinition* Logic = NewObject<UItemDefinition>(Table, NAME_None, RF_Transient);
		Logic->bStackable = bStackable;
		Logic->MaxStackCount = MaxStackCount;

		FItemData RowData;
		RowData.ID = RowName;
		RowData.ItemType = ItemType;
		RowData.ItemText.Name = FText::FromName(RowName);
		RowData.DefaultCount = 1;
		RowData.ItemLogic = Logic;
		Table->AddRow(RowName, RowData);
	}

	/** 统计当前测试世界中符合指定 ItemID 的地面 APickupData 数量与总件数。 */
	int32 CountWorldPickups(UWorld* World, const FName FilterItemID, int32& OutTotalItemCount, TArray<APickupData*>& OutPickups)
	{
		OutTotalItemCount = 0;
		OutPickups.Reset();
		if (!IsValid(World))
		{
			return 0;
		}
		for (TActorIterator<APickupData> It(World); It; ++It)
		{
			APickupData* Pickup = *It;
			if (!IsValid(Pickup) || Pickup->IsActorBeingDestroyed())
			{
				continue;
			}
			if (!FilterItemID.IsNone() && Pickup->GetItemID() != FilterItemID)
			{
				continue;
			}
			OutPickups.Add(Pickup);
			OutTotalItemCount += Pickup->GetItemCount();
		}
		return OutPickups.Num();
	}

	/** 为测试世界生成玩家角色与控制它的 PlayerController（具备自定义容量背包与初始化 GAS）。 */
	AEscapeGameCharacter* SpawnTestPlayer(UWorld* World, const FVector& Location, const int32 InventoryCapacity = 20, APlayerController** OutPC = nullptr)
	{
		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;

		APlayerController* PC = World->SpawnActor<APlayerController>(APlayerController::StaticClass(), Location, FRotator::ZeroRotator, Params);
		AEscapeGameCharacter* PlayerChar = World->SpawnActor<AEscapeGameCharacter>(AEscapeGameCharacter::StaticClass(), Location, FRotator::ZeroRotator, Params);
		if (IsValid(PlayerChar) && IsValid(PlayerChar->InventoryComp))
		{
			PlayerChar->InventoryComp->InventoryCapacity = InventoryCapacity;
			PlayerChar->InventoryComp->Items.SetNum(InventoryCapacity);
		}
		if (IsValid(PC) && IsValid(PlayerChar))
		{
			PC->Possess(PlayerChar);
		}
		if (OutPC)
		{
			*OutPC = PC;
		}
		return PlayerChar;
	}

	/** 构造亚坛主线任务 UQuestDefinition（4 项标准目标，bAutoComplete=false）。 */
	UQuestDefinition* CreateAltusMainQuestDefinition(UObject* Outer)
	{
		UQuestDefinition* QuestDef = NewObject<UQuestDefinition>(Outer, NAME_None, RF_Transient);
		QuestDef->QuestID = EscapeGameplayTags::Quest_Altus_ClearArena;
		QuestDef->QuestTitle = FText::FromString(TEXT("肃清亚坛首领竞技场"));
		QuestDef->QuestGiverNPC_ID = EscapeGameplayTags::NPC_Altus_Guide;
		QuestDef->TurnInNPC_ID = EscapeGameplayTags::NPC_Altus_Guide;
		QuestDef->bAutoComplete = false;

		{
			FQuestObjectiveDefinition Obj;
			Obj.ObjectiveID = EscapeGameplayTags::Quest_Objective_Altus_ExploreWarmup;
			Obj.ObjectiveType = EObjectiveType::KillEnemy;
			Obj.TargetID = EscapeGameplayTags::Enemy_Altus;
			Obj.RequiredCount = 3;
			QuestDef->Objectives.Add(Obj);
		}
		{
			FQuestObjectiveDefinition Obj;
			Obj.ObjectiveID = EscapeGameplayTags::Quest_Objective_Altus_FindRelicKey;
			Obj.ObjectiveType = EObjectiveType::CollectItem;
			Obj.TargetID = EscapeGameplayTags::Item_Key_AltusRelic;
			Obj.RequiredCount = 1;
			QuestDef->Objectives.Add(Obj);
		}
		{
			FQuestObjectiveDefinition Obj;
			Obj.ObjectiveID = EscapeGameplayTags::Quest_Objective_Altus_UnlockBossGate;
			Obj.ObjectiveType = EObjectiveType::TriggerWorldEvent;
			Obj.TargetID = EscapeGameplayTags::WorldEvent_Altus_BossGateUnlocked;
			Obj.RequiredCount = 1;
			QuestDef->Objectives.Add(Obj);
		}
		{
			FQuestObjectiveDefinition Obj;
			Obj.ObjectiveID = EscapeGameplayTags::Quest_Objective_Altus_DefeatGodefroy;
			Obj.ObjectiveType = EObjectiveType::TriggerWorldEvent;
			Obj.TargetID = EscapeGameplayTags::WorldEvent_Altus_BossDefeated;
			Obj.RequiredCount = 1;
			QuestDef->Objectives.Add(Obj);
		}

		return QuestDef;
	}
}

// ============================================================================
// 1. 宝箱满包拒开、钥匙优先入包/溢出永存与生成失败保物零重复重试
// ============================================================================
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FAltusChestFullInventoryAndKeyOverflowTest,
	"EscapeGame.AltusLoop.ChestFullInventoryAndKeyOverflow",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FAltusChestFullInventoryAndKeyOverflowTest::RunTest(const FString& Parameters)
{
	FAltusTestWorldRig Rig;
	if (!TestTrue(TEXT("测试世界初始化成功"), Rig.Init()))
	{
		return false;
	}

	UDataTable* ItemTable = CreateTransientItemDataTable(Rig.World);
	const FName FillerID(TEXT("Test_Filler"));
	const FName HelmetID(TEXT("Equip_Helmet_Test"));
	const FName KeyID = EscapeGameplayTags::Item_Key_AltusRelic.GetTag().GetTagName();
	AddTestItemRow(ItemTable, FillerID, EItemType::Armor, false, 1);
	AddTestItemRow(ItemTable, HelmetID, EItemType::Armor, false, 1);
	AddTestItemRow(ItemTable, KeyID, EItemType::Key, false, 1);

	AEscapeGameCharacter* Player = SpawnTestPlayer(Rig.World, FVector::ZeroVector, 2);
	if (!TestNotNull(TEXT("测试玩家已生成"), Player))
	{
		return false;
	}

	const FItemData* FillerRow = ItemTable->FindRow<FItemData>(FillerID, TEXT("Test"));
	Player->InventoryComp->AddItem(*FillerRow, 2); // 2/2 满包

	// A. RefuseOpen 满包拒开且零副作用
	AInteractChest* NormalChest = Rig.World->SpawnActor<AInteractChest>(FVector(300.f, 0.f, 0.f), FRotator::ZeroRotator);
	NormalChest->ItemDataTable = ItemTable;
	NormalChest->FullInventoryPolicy = EChestFullInventoryPolicy::RefuseOpen;
	NormalChest->PersistenceFlagID = EscapeGameplayTags::Flag_Altus_Chest_POI1;
	NormalChest->LootItems.Add({ HelmetID, 1 });

	const bool bRefuseResult = IInteractableInterface::Execute_Interact(NormalChest, Player);
	TestFalse(TEXT("RefuseOpen 满包应拒绝开启"), bRefuseResult);
	TestFalse(TEXT("RefuseOpen 拒开后 bIsOpened 必须保持 false"), NormalChest->IsOpened());
	TestTrue(TEXT("RefuseOpen 拒开后仍可再次交互"), IInteractableInterface::Execute_CanInteract(NormalChest, Player));
	TestFalse(TEXT("RefuseOpen 拒开后不得写入开箱旗标"), Rig.DQSubsystem->GetGlobalFlagBool(EscapeGameplayTags::Flag_Altus_Chest_POI1));

	// B. SpawnOverflowPickup：腾出 1 格 + 模拟 OverflowPickupClass=nullptr 导致非关键物品溢出生成失败
	Player->InventoryComp->DiscardFromSlot(1, 1); // 1/2 仅剩 1 格

	AInteractChest* KeyChest = Rig.World->SpawnActor<AInteractChest>(FVector(600.f, 0.f, 100.f), FRotator::ZeroRotator);
	KeyChest->ItemDataTable = ItemTable;
	KeyChest->FullInventoryPolicy = EChestFullInventoryPolicy::SpawnOverflowPickup;
	KeyChest->PersistenceFlagID = EscapeGameplayTags::Flag_Altus_Chest_POI4;
	// 故意把装备排在钥匙前面，验证钥匙优先入包排序
	KeyChest->LootItems.Add({ HelmetID, 1 });
	KeyChest->LootItems.Add({ KeyID, 1 });
	KeyChest->OverflowPickupClass = nullptr; // 模拟 SpawnActor 失败

	AddExpectedError(TEXT("InteractChest 溢出拾取物生成失败"), EAutomationExpectedErrorFlags::Contains, 1);
	IInteractableInterface::Execute_Interact(KeyChest, Player);
	TestEqual(TEXT("钥匙应优先进入仅剩的 1 个背包格"), Player->InventoryComp->GetTotalCountOfItem(KeyID), 1);
	TestEqual(TEXT("装备未能入包也未能生成拾取物"), Player->InventoryComp->GetTotalCountOfItem(HelmetID), 0);
	TestFalse(TEXT("存在溢出生成失败残余项时，宝箱绝不能标记为已开启"), KeyChest->IsOpened());
	TestTrue(TEXT("宝箱应保持可交互等待二次补领"), IInteractableInterface::Execute_CanInteract(KeyChest, Player));
	TestFalse(TEXT("未清空全部残余项前不得写入 PersistenceFlagID"), Rig.DQSubsystem->GetGlobalFlagBool(EscapeGameplayTags::Flag_Altus_Chest_POI4));
	TestEqual(TEXT("RemainingLootItems 应仅保留未能交付的装备"), KeyChest->GetRemainingLootItems().Num(), 1);
	if (KeyChest->GetRemainingLootItems().Num() == 1)
	{
		TestEqual(TEXT("残余项应为装备而非已交付的钥匙"), KeyChest->GetRemainingLootItems()[0].ItemID, HelmetID);
	}

	// 恢复合法 OverflowPickupClass 进行二次重试（空测试世界无地表，同时覆盖无命中回退 +20cm）
	KeyChest->OverflowPickupClass = APickupData::StaticClass();
	const bool bRetryOpened = IInteractableInterface::Execute_Interact(KeyChest, Player);
	TestTrue(TEXT("二次补领成功清空残余项"), bRetryOpened);
	TestTrue(TEXT("清空后宝箱置为 bIsOpened"), KeyChest->IsOpened());
	TestFalse(TEXT("已开启宝箱不可再次交互"), IInteractableInterface::Execute_CanInteract(KeyChest, Player));
	TestTrue(TEXT("清空后写入 PersistenceFlagID"), Rig.DQSubsystem->GetGlobalFlagBool(EscapeGameplayTags::Flag_Altus_Chest_POI4));
	TestEqual(TEXT("二次补领绝不重复发放钥匙"), Player->InventoryComp->GetTotalCountOfItem(KeyID), 1);

	int32 HelmetPickupTotal = 0;
	TArray<APickupData*> HelmetPickups;
	TestEqual(TEXT("装备溢出落地应生成 1 个世界拾取物"), CountWorldPickups(Rig.World, HelmetID, HelmetPickupTotal, HelmetPickups), 1);
	if (HelmetPickups.Num() == 1)
	{
		TestEqual(TEXT("溢出拾取物必须永不消失（LifeSpan == 0）"), HelmetPickups[0]->GetLifeSpan(), 0.0f);
		TestTrue(TEXT("无地表命中时 Z 应回退至箱前 +20cm 附近"),
			FMath::IsNearlyEqual(HelmetPickups[0]->GetActorLocation().Z, KeyChest->GetActorLocation().Z + 20.0f, 5.0f));
	}

	// C. 全满包（2/2）开第二口钥匙箱 -> 钥匙本身溢出落地且 LifeSpan == 0
	AInteractChest* FullKeyChest = Rig.World->SpawnActor<AInteractChest>(FVector(900.f, 0.f, 50.f), FRotator::ZeroRotator);
	FullKeyChest->ItemDataTable = ItemTable;
	FullKeyChest->FullInventoryPolicy = EChestFullInventoryPolicy::SpawnOverflowPickup;
	FullKeyChest->LootItems.Add({ KeyID, 1 });
	TestTrue(TEXT("满包开钥匙箱应通过溢出落地成功开启"), IInteractableInterface::Execute_Interact(FullKeyChest, Player));

	int32 KeyPickupTotal = 0;
	TArray<APickupData*> KeyPickups;
	TestEqual(TEXT("满包钥匙应落地生成 1 个永久拾取物"), CountWorldPickups(Rig.World, KeyID, KeyPickupTotal, KeyPickups), 1);
	if (KeyPickups.Num() == 1)
	{
		TestEqual(TEXT("落地钥匙 LifeSpan 必须为 0"), KeyPickups[0]->GetLifeSpan(), 0.0f);
	}

	return true;
}

// ============================================================================
// 2. 敌人掉落与任务击杀仅在 HandleDeath 触发，Destroy() 绝不刷掉落与误计杀
// ============================================================================
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FAltusEnemyLootOnlyOnDefeatNotDestroyTest,
	"EscapeGame.AltusLoop.EnemyLootOnlyOnDefeatNotDestroy",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FAltusEnemyLootOnlyOnDefeatNotDestroyTest::RunTest(const FString& Parameters)
{
	FAltusTestWorldRig Rig;
	if (!TestTrue(TEXT("测试世界初始化成功"), Rig.Init()))
	{
		return false;
	}

	UDataTable* ItemTable = CreateTransientItemDataTable(Rig.World);
	const FName PotionID(TEXT("Item_HealingPotion"));
	AddTestItemRow(ItemTable, PotionID, EItemType::Consumable, true, 10);

	ULootTableAsset* LootTable = NewObject<ULootTableAsset>(Rig.World, NAME_None, RF_Transient);
	LootTable->ItemDataTable = ItemTable;
	FLootDropEntry GuaranteedPotion;
	GuaranteedPotion.ItemID = PotionID;
	GuaranteedPotion.MinCount = 1;
	GuaranteedPotion.MaxCount = 1;
	GuaranteedPotion.DropChance = 1.0f;
	LootTable->GuaranteedDrops.Add(GuaranteedPotion);

	UQuestDefinition* QuestDef = CreateAltusMainQuestDefinition(Rig.World);
	Rig.DQSubsystem->LoadedQuestDefinitions.Add(QuestDef->QuestID, QuestDef);
	FDialogueEffect StartQuestEffect;
	StartQuestEffect.EffectType = EDialogueEffectType::StartQuest;
	StartQuestEffect.QuestID = QuestDef->QuestID;
	Rig.DQSubsystem->ApplyEffect(StartQuestEffect);

	auto SpawnLootEnemy = [&](const FVector& Loc) -> AAICharacter_1*
	{
		const FTransform T(FRotator::ZeroRotator, Loc);
		AAICharacter_1* Enemy = Rig.World->SpawnActorDeferred<AAICharacter_1>(
			AAICharacter_1::StaticClass(), T, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
		Enemy->EnemyTypeTag = EscapeGameplayTags::Enemy_Altus_Katana;
		UEnemyLootDropComponent* LootComp = NewObject<UEnemyLootDropComponent>(Enemy, TEXT("TestLootComp"));
		Enemy->AddInstanceComponent(LootComp);
		LootComp->LootTable = LootTable;
		LootComp->DeterministicSeedOverride = 42;
		LootComp->RegisterComponent();
		UGameplayStatics::FinishSpawningActor(Enemy, T);
		Enemy->GetAbilityAttributeSet()->InitMaxHealth(100.f);
		Enemy->GetAbilityAttributeSet()->InitHealth(100.f);
		Enemy->GetAbilityAttributeSet()->InitDefense(0.f);
		return Enemy;
	};

	// 敌人 A：非致死直接 Destroy()
	AAICharacter_1* EnemyA = SpawnLootEnemy(FVector(200.f, 0.f, 100.f));
	EnemyA->Destroy();

	int32 TotalCountAfterDestroy = 0;
	TArray<APickupData*> PickupsAfterDestroy;
	TestEqual(TEXT("Destroy() 绝不能刷出战利品"), CountWorldPickups(Rig.World, PotionID, TotalCountAfterDestroy, PickupsAfterDestroy), 0);
	const FQuestRuntimeState* QuestStateAfterDestroy = Rig.DQSubsystem->QuestRuntimeMap.Find(QuestDef->QuestID);
	const FObjectiveRuntimeState* WarmupAfterDestroy = QuestStateAfterDestroy
		? QuestStateAfterDestroy->ObjectiveStates.Find(EscapeGameplayTags::Quest_Objective_Altus_ExploreWarmup)
		: nullptr;
	TestEqual(TEXT("Destroy() 绝不能增加任务击杀计数"), WarmupAfterDestroy ? WarmupAfterDestroy->CurrentCount : 0, 0);

	// 敌人 B：通过真实 GAS 致死伤害进入 HandleDeath()
	AAICharacter_1* Attacker = SpawnLootEnemy(FVector(-300.f, 0.f, 100.f));
	Attacker->GetAbilityAttributeSet()->InitAttackPower(200.f);
	AAICharacter_1* EnemyB = SpawnLootEnemy(FVector(400.f, 0.f, 100.f));

	FCombatDamageContext LethalCtx;
	LethalCtx.InstigatorActor = Attacker;
	LethalCtx.DamageMultiplier = 1.0f;
	// 测试用纯 C++ AAICharacter_1 未运行行为树黑板，HandleDeath 记录一条预期告警/错误日志。
	AddExpectedError(TEXT("HandleDeath failed to update blackboard"), EAutomationExpectedErrorFlags::Contains, 1);
	const FCombatDamageResult LethalRes = IEscapeCombatDamageable::Execute_ApplyDamage(EnemyB, LethalCtx);
	TestTrue(TEXT("致命攻击应击杀敌人 B"), LethalRes.bKilled);
	TestTrue(TEXT("敌人 B 应完成 HandleDeath"), EnemyB->IsDeathHandled());

	int32 TotalCountAfterDefeat = 0;
	TArray<APickupData*> PickupsAfterDefeat;
	TestEqual(TEXT("HandleDeath() 必须掉落 1 份战利品"), CountWorldPickups(Rig.World, PotionID, TotalCountAfterDefeat, PickupsAfterDefeat), 1);

	const FQuestRuntimeState* QuestStateAfterDefeat = Rig.DQSubsystem->QuestRuntimeMap.Find(QuestDef->QuestID);
	const FObjectiveRuntimeState* WarmupAfterDefeat = QuestStateAfterDefeat
		? QuestStateAfterDefeat->ObjectiveStates.Find(EscapeGameplayTags::Quest_Objective_Altus_ExploreWarmup)
		: nullptr;
	TestEqual(TEXT("HandleDeath() 必须推进任务击杀计数至 1"), WarmupAfterDefeat ? WarmupAfterDefeat->CurrentCount : 0, 1);

	return true;
}

// ============================================================================
// 3. 敌人 GAS 动态倍率单次施加防叠加与真实攻击计算验证
// ============================================================================
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FAltusEnemyStatScaleSingleApplicationGASTest,
	"EscapeGame.AltusLoop.EnemyStatScaleSingleApplicationGAS",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FAltusEnemyStatScaleSingleApplicationGASTest::RunTest(const FString& Parameters)
{
	FAltusTestWorldRig Rig;
	if (!TestTrue(TEXT("测试世界初始化成功"), Rig.Init()))
	{
		return false;
	}

	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AAICharacter_1* Elite = Rig.World->SpawnActor<AAICharacter_1>(AAICharacter_1::StaticClass(), FVector::ZeroVector, FRotator::ZeroRotator, Params);
	AAICharacter_1* Target = Rig.World->SpawnActor<AAICharacter_1>(AAICharacter_1::StaticClass(), FVector(200.f, 0.f, 0.f), FRotator::ZeroRotator, Params);
	if (!TestNotNull(TEXT("精英怪生成成功"), Elite) || !TestNotNull(TEXT("受击目标生成成功"), Target))
	{
		return false;
	}

	Elite->GetAbilityAttributeSet()->InitMaxHealth(100.f);
	Elite->GetAbilityAttributeSet()->InitHealth(100.f);
	Elite->GetAbilityAttributeSet()->InitAttackPower(20.f);
	Elite->GetAbilityAttributeSet()->InitCriticalChance(0.f);

	Target->GetAbilityAttributeSet()->InitMaxHealth(100.f);
	Target->GetAbilityAttributeSet()->InitHealth(100.f);
	Target->GetAbilityAttributeSet()->InitDefense(0.f);

	// 首次施加 1.8x HP / 1.35x ATK
	Elite->ApplyStatScaleMultipliers(1.8f, 1.35f);
	TestTrue(TEXT("首次缩放后 MaxHealth == 180"), FMath::IsNearlyEqual(Elite->GetAbilityAttributeSet()->GetMaxHealth(), 180.f, 0.01f));
	TestTrue(TEXT("首次缩放后 Health 补满 == 180"), FMath::IsNearlyEqual(Elite->GetAbilityAttributeSet()->GetHealth(), 180.f, 0.01f));
	TestTrue(TEXT("首次缩放后 AttackPower == 27"), FMath::IsNearlyEqual(Elite->GetAbilityAttributeSet()->GetAttackPower(), 27.f, 0.01f));

	// 重复施加同一倍率：必须先移除旧句柄，绝不重复叠加成 1.8*1.8
	Elite->ApplyStatScaleMultipliers(1.8f, 1.35f);
	TestTrue(TEXT("重复调用后 MaxHealth 仍为 180（零叠加）"), FMath::IsNearlyEqual(Elite->GetAbilityAttributeSet()->GetMaxHealth(), 180.f, 0.01f));
	TestTrue(TEXT("重复调用后 AttackPower 仍为 27（零叠加）"), FMath::IsNearlyEqual(Elite->GetAbilityAttributeSet()->GetAttackPower(), 27.f, 0.01f));

	// 经真实 ApplyAttackEffectToTarget 验证攻击倍率接入 UEscapeCombatExecutionCalculation
	const bool bHitApplied = Elite->GetEscapeAbilitySystemComponent()->ApplyAttackEffectToTarget(
		Target->GetEscapeAbilitySystemComponent(), 1.0f, 0.f, 0.f, Elite);
	TestTrue(TEXT("ApplyAttackEffectToTarget 执行成功"), bHitApplied);
	TestTrue(TEXT("目标受击扣血 27 后应剩余 73 HP"), FMath::IsNearlyEqual(Target->GetAbilityAttributeSet()->GetHealth(), 73.f, 0.01f));

	return true;
}

// ============================================================================
// 4. 对话 Branch 6 态纯路由（零污染历史）+ 环路与无匹配安全关闭
// ============================================================================
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FAltusDialogueBranchCycleAndNoMatchSafetyTest,
	"EscapeGame.AltusLoop.DialogueBranchCycleAndNoMatchSafety",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FAltusDialogueBranchCycleAndNoMatchSafetyTest::RunTest(const FString& Parameters)
{
	FAltusTestWorldRig Rig;
	if (!TestTrue(TEXT("测试世界初始化成功"), Rig.Init()))
	{
		return false;
	}

	AEscapeGameCharacter* Player = SpawnTestPlayer(Rig.World, FVector::ZeroVector, 10);
	AActor* NpcActor = Rig.World->SpawnActor<AActor>(FVector(100.f, 0.f, 0.f), FRotator::ZeroRotator);
	UDialogueParticipantComponent* Participant = NewObject<UDialogueParticipantComponent>(NpcActor, TEXT("TestParticipant"));
	NpcActor->AddInstanceComponent(Participant);
	Participant->ParticipantID = EscapeGameplayTags::NPC_Altus_Guide;
	Participant->DisplayName = FText::FromString(TEXT("艾尔文"));
	Participant->RegisterComponent();

	// 构造 6 态 Branch 路由对话
	UDialogueDefinition* GuideDialogue = NewObject<UDialogueDefinition>(Rig.World, NAME_None, RF_Transient);
	GuideDialogue->DialogueID = EscapeGameplayTags::Dialogue_Altus_Guide;
	GuideDialogue->StartNodeID = EscapeGameplayTags::Dialogue_Node_Altus_Guide_Router;

	FDialogueNode RouterNode;
	RouterNode.NodeID = EscapeGameplayTags::Dialogue_Node_Altus_Guide_Router;
	RouterNode.NodeType = EDialogueNodeType::Branch;
	RouterNode.SpeakerText = FText::FromString(TEXT("SHOULD_NEVER_ENTER_TRANSCRIPT"));

	auto AddRoute = [&](int32 Order, FGameplayTag OptID, FGameplayTag NextID, TArray<FDialogueCondition> Conds)
	{
		FDialogueOption Opt;
		Opt.SortOrder = Order;
		Opt.OptionID = OptID;
		Opt.NextNodeID = NextID;
		Opt.Conditions = MoveTemp(Conds);
		RouterNode.Options.Add(Opt);
	};

	{
		FDialogueCondition C;
		C.ConditionType = EDialogueConditionType::QuestStateIs;
		C.QuestID = EscapeGameplayTags::Quest_Altus_ClearArena;
		C.ExpectedQuestState = EQuestState::RewardClaimed;
		AddRoute(10, EscapeGameplayTags::Dialogue_Option_Altus_Guide_Branch_PostClear, EscapeGameplayTags::Dialogue_Node_Altus_Guide_PostClear, { C });
	}
	{
		FDialogueCondition C;
		C.ConditionType = EDialogueConditionType::QuestStateIs;
		C.QuestID = EscapeGameplayTags::Quest_Altus_ClearArena;
		C.ExpectedQuestState = EQuestState::ReadyToTurnIn;
		AddRoute(20, EscapeGameplayTags::Dialogue_Option_Altus_Guide_Branch_TurnIn, EscapeGameplayTags::Dialogue_Node_Altus_Guide_TurnIn, { C });
	}
	{
		FDialogueCondition C1;
		C1.ConditionType = EDialogueConditionType::QuestStateIs;
		C1.QuestID = EscapeGameplayTags::Quest_Altus_ClearArena;
		C1.ExpectedQuestState = EQuestState::Active;
		FDialogueCondition C2;
		C2.ConditionType = EDialogueConditionType::GlobalFlagIs;
		C2.FlagID = EscapeGameplayTags::Flag_Altus_BossGateUnlocked;
		C2.ExpectedBoolValue = true;
		AddRoute(30, EscapeGameplayTags::Dialogue_Option_Altus_Guide_Branch_GateOpened, EscapeGameplayTags::Dialogue_Node_Altus_Guide_GateOpened, { C1, C2 });
	}
	{
		FDialogueCondition C1;
		C1.ConditionType = EDialogueConditionType::QuestStateIs;
		C1.QuestID = EscapeGameplayTags::Quest_Altus_ClearArena;
		C1.ExpectedQuestState = EQuestState::Active;
		FDialogueCondition C2;
		C2.ConditionType = EDialogueConditionType::HasItem;
		C2.ItemID = EscapeGameplayTags::Item_Key_AltusRelic;
		C2.ComparisonMode = EConditionCompareMode::GreaterOrEqual;
		C2.RequiredCount = 1;
		AddRoute(40, EscapeGameplayTags::Dialogue_Option_Altus_Guide_Branch_HasKey, EscapeGameplayTags::Dialogue_Node_Altus_Guide_HasKeyNotOpen, { C1, C2 });
	}
	{
		FDialogueCondition C;
		C.ConditionType = EDialogueConditionType::QuestStateIs;
		C.QuestID = EscapeGameplayTags::Quest_Altus_ClearArena;
		C.ExpectedQuestState = EQuestState::Active;
		AddRoute(50, EscapeGameplayTags::Dialogue_Option_Altus_Guide_Branch_InProgress, EscapeGameplayTags::Dialogue_Node_Altus_Guide_InProgressNoKey, { C });
	}
	AddRoute(60, EscapeGameplayTags::Dialogue_Option_Altus_Guide_Branch_Offer, EscapeGameplayTags::Dialogue_Node_Altus_Guide_Offer, {});

	GuideDialogue->Nodes.Add(RouterNode);
	const TArray<FGameplayTag> DisplayNodes = {
		EscapeGameplayTags::Dialogue_Node_Altus_Guide_Offer,
		EscapeGameplayTags::Dialogue_Node_Altus_Guide_InProgressNoKey,
		EscapeGameplayTags::Dialogue_Node_Altus_Guide_HasKeyNotOpen,
		EscapeGameplayTags::Dialogue_Node_Altus_Guide_GateOpened,
		EscapeGameplayTags::Dialogue_Node_Altus_Guide_TurnIn,
		EscapeGameplayTags::Dialogue_Node_Altus_Guide_PostClear
	};
	for (const FGameplayTag& NodeID : DisplayNodes)
	{
		FDialogueNode DisplayNode;
		DisplayNode.NodeID = NodeID;
		DisplayNode.NodeType = EDialogueNodeType::Choice;
		DisplayNode.SpeakerID = EscapeGameplayTags::NPC_Altus_Guide;
		DisplayNode.SpeakerText = FText::FromString(NodeID.ToString());
		GuideDialogue->Nodes.Add(DisplayNode);
	}

	Participant->DialogueDefinition = GuideDialogue;

	auto VerifyRoutedNode = [&](const TCHAR* CaseLabel, const FGameplayTag ExpectedNode)
	{
		TestTrue(CaseLabel, Rig.DQSubsystem->StartConversation(Player, Participant));
		TestEqual(CaseLabel, Rig.DQSubsystem->ActiveSession.CurrentNodeID, ExpectedNode);
		const FDialogueRuntimeState* RT = Rig.DQSubsystem->DialogueRuntimeMap.Find(GuideDialogue->DialogueID);
		TestTrue(TEXT("Branch 路由节点绝不能污染 SeenNodeIDs"),
			RT && !RT->SeenNodeIDs.Contains(EscapeGameplayTags::Dialogue_Node_Altus_Guide_Router));
		TestEqual(TEXT("Transcript 不得包含 Branch 路由节点文本"), Rig.DQSubsystem->GetActiveSessionTranscript().Num(), 1);
		Rig.DQSubsystem->EndConversation(EInterruptReason::NormalEnd);
	};

	// 状态 1: Offer
	VerifyRoutedNode(TEXT("态1: NotStarted -> Offer"), EscapeGameplayTags::Dialogue_Node_Altus_Guide_Offer);
	// 状态 2: Active 无钥匙
	Rig.DQSubsystem->QuestRuntimeMap.FindOrAdd(EscapeGameplayTags::Quest_Altus_ClearArena).QuestState = EQuestState::Active;
	VerifyRoutedNode(TEXT("态2: Active无钥 -> InProgressNoKey"), EscapeGameplayTags::Dialogue_Node_Altus_Guide_InProgressNoKey);
	// 状态 3: Active 有钥匙
	FItemData KeyItem;
	KeyItem.ID = EscapeGameplayTags::Item_Key_AltusRelic.GetTag().GetTagName();
	KeyItem.ItemType = EItemType::Key;
	Player->InventoryComp->AddItem(KeyItem, 1);
	VerifyRoutedNode(TEXT("态3: Active有钥 -> HasKeyNotOpen"), EscapeGameplayTags::Dialogue_Node_Altus_Guide_HasKeyNotOpen);
	// 状态 4: Active 已开门
	Rig.DQSubsystem->SetGlobalFlagBool(EscapeGameplayTags::Flag_Altus_BossGateUnlocked, true, 1);
	VerifyRoutedNode(TEXT("态4: Active已开门 -> GateOpened"), EscapeGameplayTags::Dialogue_Node_Altus_Guide_GateOpened);
	// 状态 5: ReadyToTurnIn
	Rig.DQSubsystem->QuestRuntimeMap[EscapeGameplayTags::Quest_Altus_ClearArena].QuestState = EQuestState::ReadyToTurnIn;
	VerifyRoutedNode(TEXT("态5: ReadyToTurnIn -> TurnIn"), EscapeGameplayTags::Dialogue_Node_Altus_Guide_TurnIn);
	// 状态 6: RewardClaimed
	Rig.DQSubsystem->QuestRuntimeMap[EscapeGameplayTags::Quest_Altus_ClearArena].QuestState = EQuestState::RewardClaimed;
	VerifyRoutedNode(TEXT("态6: RewardClaimed -> PostClear"), EscapeGameplayTags::Dialogue_Node_Altus_Guide_PostClear);

	// 环路保护测试（BranchA -> BranchB -> BranchA）
	UDialogueDefinition* CycleDialogue = NewObject<UDialogueDefinition>(Rig.World, NAME_None, RF_Transient);
	CycleDialogue->DialogueID = EscapeGameplayTags::Dialogue_Altus_Merchant;
	CycleDialogue->StartNodeID = EscapeGameplayTags::Dialogue_Node_Altus_Merchant_Router;
	{
		FDialogueNode A;
		A.NodeID = EscapeGameplayTags::Dialogue_Node_Altus_Merchant_Router;
		A.NodeType = EDialogueNodeType::Branch;
		FDialogueOption ToB;
		ToB.OptionID = EscapeGameplayTags::Dialogue_Option_Altus_Merchant_Branch_Default;
		ToB.NextNodeID = EscapeGameplayTags::Dialogue_Node_Altus_Merchant_Root;
		A.Options.Add(ToB);

		FDialogueNode B;
		B.NodeID = EscapeGameplayTags::Dialogue_Node_Altus_Merchant_Root;
		B.NodeType = EDialogueNodeType::Branch;
		FDialogueOption ToA;
		ToA.OptionID = EscapeGameplayTags::Dialogue_Option_Altus_Merchant_Branch_PostClear;
		ToA.NextNodeID = EscapeGameplayTags::Dialogue_Node_Altus_Merchant_Router;
		B.Options.Add(ToA);

		CycleDialogue->Nodes.Add(A);
		CycleDialogue->Nodes.Add(B);
	}
	Participant->DialogueDefinition = CycleDialogue;
	AddExpectedError(TEXT("ResolveDisplayNodeFromBranchChain 失败：检测到 Branch 环路"), EAutomationExpectedErrorFlags::Contains, 1);
	TestFalse(TEXT("Branch 环路必须安全失败并关闭对话"), Rig.DQSubsystem->StartConversation(Player, Participant));
	TestFalse(TEXT("环路失败后对话不得保持激活"), Rig.DQSubsystem->IsConversationActive());
	TestEqual(TEXT("环路失败应以 ForcedBySystem 结束"), Rig.DQSubsystem->ActiveSession.InterruptReason, EInterruptReason::ForcedBySystem);

	// 无匹配路由安全关闭测试
	UDialogueDefinition* NoMatchDialogue = NewObject<UDialogueDefinition>(Rig.World, NAME_None, RF_Transient);
	NoMatchDialogue->DialogueID = EscapeGameplayTags::Dialogue_Gatekeeper_Intro;
	NoMatchDialogue->StartNodeID = EscapeGameplayTags::Dialogue_Node_Gatekeeper_Root;
	{
		FDialogueNode NoMatchBranch;
		NoMatchBranch.NodeID = EscapeGameplayTags::Dialogue_Node_Gatekeeper_Root;
		NoMatchBranch.NodeType = EDialogueNodeType::Branch;
		FDialogueOption ImpossibleOpt;
		ImpossibleOpt.OptionID = EscapeGameplayTags::Dialogue_Option_Gatekeeper_AskKey;
		ImpossibleOpt.NextNodeID = EscapeGameplayTags::Dialogue_Node_Gatekeeper_KeyHint;
		FDialogueCondition ImpossibleCond;
		ImpossibleCond.ConditionType = EDialogueConditionType::GlobalFlagIs;
		ImpossibleCond.FlagID = EscapeGameplayTags::Flag_Altus_MainLoopCompleted;
		ImpossibleCond.ExpectedBoolValue = true;
		ImpossibleOpt.Conditions.Add(ImpossibleCond);
		NoMatchBranch.Options.Add(ImpossibleOpt);
		NoMatchDialogue->Nodes.Add(NoMatchBranch);
	}
	Participant->DialogueDefinition = NoMatchDialogue;
	AddExpectedError(TEXT("ResolveDisplayNodeFromBranchChain 失败：Branch 节点无任何条件匹配的路由选项"), EAutomationExpectedErrorFlags::Contains, 1);
	TestFalse(TEXT("Branch 无匹配路由必须安全失败并关闭对话"), Rig.DQSubsystem->StartConversation(Player, Participant));
	TestFalse(TEXT("无匹配失败后对话不得保持激活"), Rig.DQSubsystem->IsConversationActive());
	TestEqual(TEXT("无匹配失败应以 ForcedBySystem 结束"), Rig.DQSubsystem->ActiveSession.InterruptReason, EInterruptReason::ForcedBySystem);

	return true;
}

// ============================================================================
// 5. 任务发奖零副作用预检、部分物品余量持久化与属性恢复失败原子回滚
// ============================================================================
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FAltusQuestRewardPreflightAndIdempotentRetryTest,
	"EscapeGame.AltusLoop.QuestRewardPreflightAndIdempotentRetry",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FAltusQuestRewardPreflightAndIdempotentRetryTest::RunTest(const FString& Parameters)
{
	FAltusTestWorldRig Rig;
	if (!TestTrue(TEXT("测试世界初始化成功"), Rig.Init()))
	{
		return false;
	}

	UDataTable* ItemTable = CreateTransientItemDataTable(Rig.World);
	const FName BeltID = EscapeGameplayTags::Item_Equip_RelicBelt_GodefroyCrest.GetTag().GetTagName();
	const FName FillerID(TEXT("Filler_NonStack"));
	AddTestItemRow(ItemTable, BeltID, EItemType::Armor, false, 1);
	AddTestItemRow(ItemTable, FillerID, EItemType::Armor, false, 1);
	Rig.DQSubsystem->SetItemDataTable(ItemTable);

	AEscapeGameCharacter* Player = SpawnTestPlayer(Rig.World, FVector::ZeroVector, 2);
	Player->GetAbilityAttributeSet()->InitMaxHealth(100.f);
	Player->GetAbilityAttributeSet()->InitHealth(100.f);
	Rig.DQSubsystem->ActiveInstigatorActor = Player;

	// A. 缺行预检拒发（零副作用）
	UQuestDefinition* MissingRowQuest = NewObject<UQuestDefinition>(Rig.World, NAME_None, RF_Transient);
	MissingRowQuest->QuestID = EscapeGameplayTags::Quest_NPC01_FindTestKey;
	{
		FQuestRewardDefinition BadItem;
		BadItem.RewardType = ERewardType::Item;
		BadItem.TargetID = EscapeGameplayTags::Item_Key_NPC01_TestKey; // 未写入 ItemTable
		BadItem.Count = 1;
		MissingRowQuest->Rewards.Add(BadItem);

		FQuestRewardDefinition GoodAttr;
		GoodAttr.RewardType = ERewardType::Attribute;
		GoodAttr.TargetID = EscapeGameplayTags::Attribute_Player_MaxHealth;
		GoodAttr.AttributeDelta = 20.f;
		MissingRowQuest->Rewards.Add(GoodAttr);
	}
	Rig.DQSubsystem->LoadedQuestDefinitions.Add(MissingRowQuest->QuestID, MissingRowQuest);
	Rig.DQSubsystem->QuestRuntimeMap.FindOrAdd(MissingRowQuest->QuestID).QuestState = EQuestState::ReadyToTurnIn;

	FDialogueEffect BadGrantEffect;
	BadGrantEffect.EffectType = EDialogueEffectType::GrantReward;
	BadGrantEffect.QuestID = MissingRowQuest->QuestID;
	AddExpectedError(TEXT("ApplyEffect GrantReward 预检失败"), EAutomationExpectedErrorFlags::Contains, 1);
	Rig.DQSubsystem->ApplyEffect(BadGrantEffect);

	TestFalse(TEXT("缺行预检失败时不得置 bRewardClaimed"), Rig.DQSubsystem->QuestRuntimeMap[MissingRowQuest->QuestID].bRewardClaimed);
	TestTrue(TEXT("缺行预检失败时不得提前发放 MaxHealth"),
		FMath::IsNearlyEqual(Player->GetAbilityAttributeSet()->GetMaxHealth(), 100.f, 0.01f));

	// B. 缺 ASC 预检拒发（零副作用）
	AActor* NoAscActor = Rig.World->SpawnActor<AActor>(FVector(100.f, 0.f, 0.f), FRotator::ZeroRotator);
	UInventoryComponent* NoAscInv = NewObject<UInventoryComponent>(NoAscActor, TEXT("NoAscInv"));
	NoAscActor->AddInstanceComponent(NoAscInv);
	NoAscInv->InventoryCapacity = 5;
	NoAscInv->RegisterComponent();

	UQuestDefinition* MainQuest = CreateAltusMainQuestDefinition(Rig.World);
	{
		FQuestRewardDefinition ItemReward;
		ItemReward.RewardType = ERewardType::Item;
		ItemReward.TargetID = EscapeGameplayTags::Item_Equip_RelicBelt_GodefroyCrest;
		ItemReward.Count = 3; // 用 3 份非堆叠物品测试「1 份入包 + 2 份溢出」
		MainQuest->Rewards.Add(ItemReward);

		FQuestRewardDefinition AttrReward;
		AttrReward.RewardType = ERewardType::Attribute;
		AttrReward.TargetID = EscapeGameplayTags::Attribute_Player_MaxHealth;
		AttrReward.AttributeDelta = 20.f;
		MainQuest->Rewards.Add(AttrReward);
	}
	Rig.DQSubsystem->LoadedQuestDefinitions.Add(MainQuest->QuestID, MainQuest);
	Rig.DQSubsystem->QuestRuntimeMap.FindOrAdd(MainQuest->QuestID).QuestState = EQuestState::ReadyToTurnIn;

	Rig.DQSubsystem->ActiveInstigatorActor = NoAscActor;
	FDialogueEffect MainGrantEffect;
	MainGrantEffect.EffectType = EDialogueEffectType::GrantReward;
	MainGrantEffect.QuestID = MainQuest->QuestID;
	AddExpectedError(TEXT("ApplyEffect GrantReward 预检失败"), EAutomationExpectedErrorFlags::Contains, 1);
	Rig.DQSubsystem->ApplyEffect(MainGrantEffect);
	TestFalse(TEXT("缺 ASC 预检失败不得置 bRewardClaimed"), Rig.DQSubsystem->QuestRuntimeMap[MainQuest->QuestID].bRewardClaimed);
	TestEqual(TEXT("缺 ASC 预检失败不得提前发放物品"), NoAscInv->GetTotalCountOfItem(BeltID), 0);

	// C + D. 部分入包+溢出失败余量持久化 + 属性恢复失败回滚 MaxHealthHandle + 最终重试成功
	Rig.DQSubsystem->ActiveInstigatorActor = Player;
	const FItemData* FillerRow = ItemTable->FindRow<FItemData>(FillerID, TEXT("Test"));
	Player->InventoryComp->AddItem(*FillerRow, 1); // 1/2，仅余 1 格

	// 第 1 次尝试：OverflowPickupClass=nullptr -> 1 份入包，2 份落地失败
	Rig.DQSubsystem->OverflowPickupClass = nullptr;
	AddExpectedError(TEXT("GrantItemWithOverflowFallback 失败"), EAutomationExpectedErrorFlags::Contains, 1);
	AddExpectedError(TEXT("Item 溢出落地失败"), EAutomationExpectedErrorFlags::Contains, 1);
	Rig.DQSubsystem->ApplyEffect(MainGrantEffect);

	FQuestRuntimeState& MainState = Rig.DQSubsystem->QuestRuntimeMap[MainQuest->QuestID];
	TestFalse(TEXT("部分溢出失败时 bRewardClaimed 保持 false"), MainState.bRewardClaimed);
	TestEqual(TEXT("背包应正好收到 1 份奖励物品"), Player->InventoryComp->GetTotalCountOfItem(BeltID), 1);
	TestEqual(TEXT("PartialRewardItemRemainingCounts[0] 应记录余量 2"), MainState.PartialRewardItemRemainingCounts.FindRef(0), 2);
	TestFalse(TEXT("未全部交付前不得把 Index 0 记入 GrantedRewardIndices"), MainState.GrantedRewardIndices.Contains(0));

	// 第 2 次尝试：恢复 OverflowPickupClass，同时注入生命恢复失败以验证 MaxHealthHandle 原子回滚
	Rig.DQSubsystem->OverflowPickupClass = APickupData::StaticClass();
	Rig.DQSubsystem->SetQuestHealthRecoveryOverrideForTest([](UEscapeAbilitySystemComponent*, float) { return false; });
	AddExpectedError(TEXT("ApplyHealthRecoveryEffect 失败，已回滚 MaxHealthHandle"), EAutomationExpectedErrorFlags::Contains, 1);
	Rig.DQSubsystem->ApplyEffect(MainGrantEffect);

	TestFalse(TEXT("生命恢复失败时 bRewardClaimed 仍为 false"), MainState.bRewardClaimed);
	TestTrue(TEXT("物品余量补发成功后 Index 0 应标记已发放"), MainState.GrantedRewardIndices.Contains(0));
	TestTrue(TEXT("PartialRewardItemRemainingCounts 应已清空"), MainState.PartialRewardItemRemainingCounts.IsEmpty());
	TestEqual(TEXT("背包内仍为 1 份（零重复发已入包部分）"), Player->InventoryComp->GetTotalCountOfItem(BeltID), 1);
	int32 BeltGroundTotal = 0;
	TArray<APickupData*> BeltGroundPickups;
	CountWorldPickups(Rig.World, BeltID, BeltGroundTotal, BeltGroundPickups);
	TestEqual(TEXT("地面溢出拾取物总件数应正好为余量 2"), BeltGroundTotal, 2);
	TestTrue(TEXT("生命恢复失败后刚施加的 MaxHealth GE 必须立刻回滚回 100"),
		FMath::IsNearlyEqual(Player->GetAbilityAttributeSet()->GetMaxHealth(), 100.f, 0.01f));

	// 第 3 次尝试：解除失败注入 -> 跳过已发的 Index 0，正常应用 MaxHealth +20 与同步回血 +20
	Rig.DQSubsystem->SetQuestHealthRecoveryOverrideForTest({});
	int32 HealthChangeEvents = 0;
	int32 MaxHealthChangeEvents = 0;
	Player->GetAbilitySystemComponent()->GetGameplayAttributeValueChangeDelegate(
		UEscapeAttributeSet::GetHealthAttribute()).AddLambda([&](const FOnAttributeChangeData&) { ++HealthChangeEvents; });
	Player->GetAbilitySystemComponent()->GetGameplayAttributeValueChangeDelegate(
		UEscapeAttributeSet::GetMaxHealthAttribute()).AddLambda([&](const FOnAttributeChangeData&) { ++MaxHealthChangeEvents; });

	Rig.DQSubsystem->ApplyEffect(MainGrantEffect);
	TestTrue(TEXT("全部奖励成功后 bRewardClaimed == true"), MainState.bRewardClaimed);
	TestEqual(TEXT("任务状态流转为 RewardClaimed"), MainState.QuestState, EQuestState::RewardClaimed);
	CountWorldPickups(Rig.World, BeltID, BeltGroundTotal, BeltGroundPickups);
	TestEqual(TEXT("第 3 次重试跳过 Index 0，地面物品总数仍为 2（零重复）"), BeltGroundTotal, 2);
	TestTrue(TEXT("MaxHealth 准确提升至 120（绝不双叠加）"),
		FMath::IsNearlyEqual(Player->GetAbilityAttributeSet()->GetMaxHealth(), 120.f, 0.01f));
	TestTrue(TEXT("当前 Health 同步提升至 120"),
		FMath::IsNearlyEqual(Player->GetAbilityAttributeSet()->GetHealth(), 120.f, 0.01f));
	TestTrue(TEXT("GAS 属性变化通知应触发供 HUD 刷新"), HealthChangeEvents > 0 && MaxHealthChangeEvents > 0);

	return true;
}

// ============================================================================
// 6. 一次性事件 SourceID 去重 vs 同类不同小怪 InstanceGuid 累计至 3/3
// ============================================================================
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FAltusSourceIdAndInstanceGuidDeduplicationTest,
	"EscapeGame.AltusLoop.SourceIdAndInstanceGuidDeduplication",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FAltusSourceIdAndInstanceGuidDeduplicationTest::RunTest(const FString& Parameters)
{
	FAltusTestWorldRig Rig;
	if (!TestTrue(TEXT("测试世界初始化成功"), Rig.Init()))
	{
		return false;
	}

	UQuestDefinition* QuestDef = CreateAltusMainQuestDefinition(Rig.World);
	// 把 UnlockBossGate RequiredCount 临时设为 2，用于严格检验相同 SourceID 去重不会加到 2
	for (FQuestObjectiveDefinition& Obj : QuestDef->Objectives)
	{
		if (Obj.ObjectiveID == EscapeGameplayTags::Quest_Objective_Altus_UnlockBossGate)
		{
			Obj.RequiredCount = 2;
		}
	}

	Rig.DQSubsystem->LoadedQuestDefinitions.Add(QuestDef->QuestID, QuestDef);
	FDialogueEffect StartEffect;
	StartEffect.EffectType = EDialogueEffectType::StartQuest;
	StartEffect.QuestID = QuestDef->QuestID;
	Rig.DQSubsystem->ApplyEffect(StartEffect);

	// 一次性世界事件按 SourceID 去重
	Rig.DQSubsystem->NotifyWorldEventTriggered(EscapeGameplayTags::WorldEvent_Altus_BossGateUnlocked, EscapeGameplayTags::Flag_Altus_BossGateUnlocked);
	Rig.DQSubsystem->NotifyWorldEventTriggered(EscapeGameplayTags::WorldEvent_Altus_BossGateUnlocked, EscapeGameplayTags::Flag_Altus_BossGateUnlocked);

	const FQuestRuntimeState& State = Rig.DQSubsystem->QuestRuntimeMap[QuestDef->QuestID];
	TestEqual(TEXT("相同 SourceID 重复事件只应计 1 次"),
		State.ObjectiveStates[EscapeGameplayTags::Quest_Objective_Altus_UnlockBossGate].CurrentCount, 1);

	// 击杀不同小怪按 InstanceGuid 去重且支持层级标签 Enemy.Altus.* 匹配 Enemy.Altus
	const FGuid Mob1 = FGuid::NewGuid();
	const FGuid Mob2 = FGuid::NewGuid();
	const FGuid Mob3 = FGuid::NewGuid();

	Rig.DQSubsystem->NotifyEnemyKilled(EscapeGameplayTags::Enemy_Altus_Katana, FGameplayTag(), Mob1);
	Rig.DQSubsystem->NotifyEnemyKilled(EscapeGameplayTags::Enemy_Altus_Katana, FGameplayTag(), Mob1); // 同怪重复回调
	TestEqual(TEXT("同一 InstanceGuid 重复回调只算 1 次"),
		State.ObjectiveStates[EscapeGameplayTags::Quest_Objective_Altus_ExploreWarmup].CurrentCount, 1);

	Rig.DQSubsystem->NotifyEnemyKilled(EscapeGameplayTags::Enemy_Altus_Katana, FGameplayTag(), Mob2);
	Rig.DQSubsystem->NotifyEnemyKilled(EscapeGameplayTags::Enemy_Altus_EliteGuard, FGameplayTag(), Mob3);
	const FObjectiveRuntimeState& WarmupState = State.ObjectiveStates[EscapeGameplayTags::Quest_Objective_Altus_ExploreWarmup];
	TestEqual(TEXT("3 只不同亚坛敌人应正确累计至 3/3"), WarmupState.CurrentCount, 3);
	TestTrue(TEXT("达到 3/3 后热身目标应完成"), WarmupState.bCompleted);

	return true;
}

// ============================================================================
// 7. 倒序探索回溯：先杀小怪/拿钥匙/耗钥开门/击败 Boss，再接任务瞬间 ReadyToTurnIn
// ============================================================================
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FAltusOutOfOrderRetroactiveQuestSyncTest,
	"EscapeGame.AltusLoop.OutOfOrderRetroactiveQuestSync",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FAltusOutOfOrderRetroactiveQuestSyncTest::RunTest(const FString& Parameters)
{
	FAltusTestWorldRig Rig;
	if (!TestTrue(TEXT("测试世界初始化成功"), Rig.Init()))
	{
		return false;
	}

	AEscapeGameCharacter* Player = SpawnTestPlayer(Rig.World, FVector::ZeroVector, 10);
	Rig.DQSubsystem->ActiveInstigatorActor = Player;

	// 在尚未接取任务前完成全部步骤（甚至钥匙已被开门消耗，当前背包中为 0！）
	Rig.DQSubsystem->NotifyEnemyKilled(EscapeGameplayTags::Enemy_Altus_Katana, FGameplayTag(), FGuid::NewGuid());
	Rig.DQSubsystem->NotifyEnemyKilled(EscapeGameplayTags::Enemy_Altus_Katana, FGameplayTag(), FGuid::NewGuid());
	Rig.DQSubsystem->NotifyEnemyKilled(EscapeGameplayTags::Enemy_Altus_EliteGuard, FGameplayTag(), FGuid::NewGuid());
	Rig.DQSubsystem->NotifyItemCollected(EscapeGameplayTags::Item_Key_AltusRelic, 1);
	Rig.DQSubsystem->NotifyWorldEventTriggered(EscapeGameplayTags::WorldEvent_Altus_BossGateUnlocked, EscapeGameplayTags::Flag_Altus_BossGateUnlocked);
	Rig.DQSubsystem->NotifyWorldEventTriggered(EscapeGameplayTags::WorldEvent_Altus_BossDefeated, EscapeGameplayTags::Flag_Altus_BossDefeated);

	UQuestDefinition* QuestDef = CreateAltusMainQuestDefinition(Rig.World);
	Rig.DQSubsystem->LoadedQuestDefinitions.Add(QuestDef->QuestID, QuestDef);

	FDialogueEffect StartQuestEffect;
	StartQuestEffect.EffectType = EDialogueEffectType::StartQuest;
	StartQuestEffect.QuestID = QuestDef->QuestID;
	Rig.DQSubsystem->ApplyEffect(StartQuestEffect);

	const FQuestRuntimeState* QuestState = Rig.DQSubsystem->QuestRuntimeMap.Find(QuestDef->QuestID);
	if (!TestNotNull(TEXT("接任务后应创建运行时状态"), QuestState))
	{
		return false;
	}

	TestEqual(TEXT("倒序全部完成后接任务必须瞬间回溯为 ReadyToTurnIn"), QuestState->QuestState, EQuestState::ReadyToTurnIn);
	TestFalse(TEXT("bAutoComplete=false 时绝不可自动发奖"), QuestState->bRewardClaimed);
	TestEqual(TEXT("HUD 应自动追踪可交付主线任务"), Rig.DQSubsystem->GetTrackedQuestID(), QuestDef->QuestID);

	for (const FQuestObjectiveDefinition& Def : QuestDef->Objectives)
	{
		const FObjectiveRuntimeState* ObjState = QuestState->ObjectiveStates.Find(Def.ObjectiveID);
		TestTrue(FString::Printf(TEXT("目标 %s 应瞬间回溯完成"), *Def.ObjectiveID.ToString()), ObjState && ObjState->bCompleted);
	}

	return true;
}

// ============================================================================
// 8. 防软锁 Boss 门、零二钥重战与三阶段过渡期击杀/异常销毁幂等闭环
// ============================================================================
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FAltusBossGateAntiSoftLockAndPhase3TransitionDeathTest,
	"EscapeGame.AltusLoop.BossGateAntiSoftLockAndPhase3TransitionDeath",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FAltusBossGateAntiSoftLockAndPhase3TransitionDeathTest::RunTest(const FString& Parameters)
{
	FAltusTestWorldRig Rig;
	if (!TestTrue(TEXT("测试世界初始化成功"), Rig.Init(true)))
	{
		return false;
	}

	AEscapeGameCharacter* Player = SpawnTestPlayer(Rig.World, FVector::ZeroVector, 10);
	ABossArenaGate* Gate = Rig.World->SpawnActor<ABossArenaGate>(FVector(300.f, 0.f, 0.f), FRotator::ZeroRotator);
	ABossArenaController* Controller = Rig.World->SpawnActor<ABossArenaController>(FVector(600.f, 0.f, 0.f), FRotator::ZeroRotator);
	Controller->LinkedGate = Gate;
	UCombatEncounterDirector* Director = Controller->GetEncounterDirector();
	Director->BossClass = AEscapeBossCharacter::StaticClass();
	Director->BossSpawnTransform = FTransform(FRotator::ZeroRotator, FVector(1200.f, 0.f, 100.f));
	Director->Phase3TransitionInvulnerabilityDuration = 2.0f;

	// 1. 无钥匙拒开 & 门未解锁前不可开战
	TestFalse(TEXT("无钥匙时拱门拒开"), IInteractableInterface::Execute_Interact(Gate, Player));
	TestFalse(TEXT("拱门未解锁"), Gate->IsGateUnlocked());
	TestFalse(TEXT("门未解锁前不得启动 Boss 遭遇战"), Controller->TryStartBossEncounter(Player));

	// 2. 给 1 把钥匙 -> 永久解锁并消耗钥匙
	FItemData KeyData;
	KeyData.ID = EscapeGameplayTags::Item_Key_AltusRelic.GetTag().GetTagName();
	KeyData.ItemType = EItemType::Key;
	Player->InventoryComp->AddItem(KeyData, 1);

	TestTrue(TEXT("持钥匙应永久解锁拱门"), IInteractableInterface::Execute_Interact(Gate, Player));
	TestEqual(TEXT("钥匙消耗后剩余 0 把"), Player->InventoryComp->GetTotalCountOfItem(KeyData.ID), 0);
	TestTrue(TEXT("拱门永久解锁"), Gate->IsGateUnlocked());
	TestTrue(TEXT("写入 Flag.Altus.BossGateUnlocked"), Rig.DQSubsystem->GetGlobalFlagBool(EscapeGameplayTags::Flag_Altus_BossGateUnlocked));
	TestEqual(TEXT("锁门阻挡盒应关闭碰撞"), Gate->DoorBlockingBox->GetCollisionEnabled(), ECollisionEnabled::NoCollision);

	// 3. 启动 Boss 战 -> 验证动态注入与雾墙升起
	TestTrue(TEXT("解锁后跨门触发 Boss 战"), Controller->TryStartBossEncounter(Player));
	TestTrue(TEXT("开战后战斗雾墙升起"), Gate->IsCombatBarrierActive());
	TestEqual(TEXT("空波次应直入 Phase2_Boss"), Director->GetCurrentPhase(), ECombatEncounterPhase::Phase2_Boss);
	AEscapeBossCharacter* SpawnedBoss = Cast<AEscapeBossCharacter>(Director->GetBossActor());
	if (!TestNotNull(TEXT("应成功延迟生成 AEscapeBossCharacter"), SpawnedBoss))
	{
		return false;
	}
	TestFalse(TEXT("Boss 大脑自主转阶段必须被 Director 接管关闭（bAllowAutonomousPhase3 == false）"),
		SpawnedBoss->GetTacticalBrainComponent()->bAllowAutonomousPhase3);
	TestEqual(TEXT("Boss 索敌半径覆盖应注入为 5500"), SpawnedBoss->AggroRadiusOverride, 5500.f);

	// 4. 玩家战败复活 -> 雾墙降下、遭遇重置、大门仍永久解锁，无需第二把钥匙直接重开
	TestTrue(TEXT("事务复活执行成功"), Rig.GameMode->RespawnPlayerNow(Player));
	TestFalse(TEXT("玩家复活后战斗雾墙必须降下"), Gate->IsCombatBarrierActive());
	TestTrue(TEXT("玩家复活后大门必须保持永久解锁（防软锁）"), Gate->IsGateUnlocked());
	TestFalse(TEXT("战败重置绝不可误判 Boss 胜利"), Controller->IsBossDefeated());
	TestFalse(TEXT("战败重置绝不可置 Flag.Altus.BossDefeated"), Rig.DQSubsystem->GetGlobalFlagBool(EscapeGameplayTags::Flag_Altus_BossDefeated));

	// 5. 零钥匙重开 -> 进入三阶段过渡计时器期间发生非致死异常 Destroy()
	TestTrue(TEXT("零钥匙即可重新开战"), Controller->TryStartBossEncounter(Player));
	AEscapeBossCharacter* BossAttempt2 = Cast<AEscapeBossCharacter>(Director->GetBossActor());
	if (!TestNotNull(TEXT("重开后应生成新 Boss"), BossAttempt2))
	{
		return false;
	}
	BossAttempt2->GetAbilityAttributeSet()->InitMaxHealth(1000.f);
	BossAttempt2->GetAbilityAttributeSet()->InitHealth(500.f); // <= 60%
	Director->CheckEncounterProgress();
	TestEqual(TEXT("低于 60% 血切入三阶段"), Director->GetCurrentPhase(), ECombatEncounterPhase::Phase3_BossEnraged);
	TestTrue(TEXT("转阶段无敌计时器处于激活状态"), Director->IsBossPhase3TransitionActive());

	// 监听 OnEncounterReset 验证单次广播与二次幂等空操作
	UActorComponent* ResetObserver = NewObject<USceneComponent>(Controller, NAME_None, RF_Transient);
	Director->OnEncounterReset.AddDynamic(ResetObserver, &UActorComponent::Deactivate);
	ResetObserver->Activate(true);

	BossAttempt2->Destroy();
	Director->CheckEncounterProgress();
	TestFalse(TEXT("异常销毁应触发 OnEncounterReset 一次"), ResetObserver->IsActive());
	TestFalse(TEXT("异常销毁必须清理转阶段计时器"), Director->IsBossPhase3TransitionActive());
	TestEqual(TEXT("异常销毁后 Director 回到 Completed"), Director->GetCurrentPhase(), ECombatEncounterPhase::Completed);
	TestFalse(TEXT("异常销毁绝不可误判 Boss 胜利"), Controller->IsBossDefeated());
	TestFalse(TEXT("异常销毁后雾墙必须降下"), Gate->IsCombatBarrierActive());

	// 幂等保护：再次外部调用 ResetEncounter() 不得重复广播 OnEncounterReset
	ResetObserver->Activate(true);
	Director->ResetEncounter();
	TestTrue(TEXT("已处于干净 Completed 态时重复 ResetEncounter 绝不重复广播 OnEncounterReset"), ResetObserver->IsActive());
	Director->OnEncounterReset.RemoveDynamic(ResetObserver, &UActorComponent::Deactivate);

	// 6. 再次重开 -> 转阶段计时器期间 Boss 真实血量归零击杀 -> 清理计时器并判胜
	TestTrue(TEXT("异常销毁重置后可再次开战"), Controller->TryStartBossEncounter(Player));
	AEscapeBossCharacter* BossAttempt3 = Cast<AEscapeBossCharacter>(Director->GetBossActor());
	if (!TestNotNull(TEXT("第 3 次开战应生成新 Boss"), BossAttempt3))
	{
		return false;
	}
	BossAttempt3->GetAbilityAttributeSet()->InitMaxHealth(1000.f);
	BossAttempt3->GetAbilityAttributeSet()->InitHealth(500.f);
	Director->CheckEncounterProgress();
	TestTrue(TEXT("第 3 次开战进入转阶段计时期"), Director->IsBossPhase3TransitionActive());

	BossAttempt3->GetAbilityAttributeSet()->SetHealth(0.f);
	Director->CheckEncounterProgress();
	TestFalse(TEXT("转阶段期间 Boss 真实击杀必须清理转阶段计时器"), Director->IsBossPhase3TransitionActive());
	TestEqual(TEXT("击败后 Director 进入 Completed"), Director->GetCurrentPhase(), ECombatEncounterPhase::Completed);
	TestTrue(TEXT("Boss 真实击杀后 Controller 标记为已击败"), Controller->IsBossDefeated());
	TestFalse(TEXT("击败后永久降下战斗雾墙"), Gate->IsCombatBarrierActive());
	TestTrue(TEXT("写入 Flag.Altus.BossDefeated == true"), Rig.DQSubsystem->GetGlobalFlagBool(EscapeGameplayTags::Flag_Altus_BossDefeated));
	TestEqual(TEXT("EncounterID 数值状态应为 2（已击败）"),
		Rig.DQSubsystem->GetGlobalFlagNumeric(EscapeGameplayTags::Encounter_Boss_AltusGodefroy), 2);

	return true;
}

// ============================================================================
// 9. 安全区过滤、软脱战 bIsReturningHome 归位与无感知 AltusEnemyAIController
// ============================================================================
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FAltusSafeZoneAndSoftLeashBlackboardTest,
	"EscapeGame.AltusLoop.SafeZoneAndSoftLeashBlackboard",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FAltusSafeZoneAndSoftLeashBlackboardTest::RunTest(const FString& Parameters)
{
	FAltusTestWorldRig Rig;
	if (!TestTrue(TEXT("测试世界初始化成功"), Rig.Init()))
	{
		return false;
	}

	// 安全区覆盖 [-500..+500]
	ASafeZoneVolume* SafeZone = Rig.World->SpawnActor<ASafeZoneVolume>(FVector::ZeroVector, FRotator::ZeroRotator);
	SafeZone->ZoneBox->SetBoxExtent(FVector(500.f, 500.f, 500.f));

	AEscapeGameCharacter* Player = SpawnTestPlayer(Rig.World, FVector(0.f, 0.f, 50.f), 10);

	// 构造使用 AAltusEnemyAIController 的敌人（验证无 UAIPerceptionComponent）
	FActorSpawnParameters SpawnParams;
	SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AAltusEnemyAIController* AltusAIC = Rig.World->SpawnActor<AAltusEnemyAIController>(
		AAltusEnemyAIController::StaticClass(), FVector(800.f, 0.f, 50.f), FRotator::ZeroRotator, SpawnParams);
	TestNull(TEXT("AAltusEnemyAIController 绝不能挂载 UAIPerceptionComponent"),
		AltusAIC->FindComponentByClass<UAIPerceptionComponent>());

	AAICharacter_1* Enemy = Rig.World->SpawnActor<AAICharacter_1>(
		AAICharacter_1::StaticClass(), FVector(800.f, 0.f, 50.f), FRotator::ZeroRotator, SpawnParams);
	Enemy->SetHomeLocation(FVector(800.f, 0.f, 50.f));
	Enemy->SoftLeashRadius = 1000.f;
	Enemy->AggroRadiusOverride = 2000.f;
	AltusAIC->Possess(Enemy);

	// 构造内存黑板并绑定到 AltusAIC
	UBlackboardData* BBData = NewObject<UBlackboardData>(Rig.World, NAME_None, RF_Transient);
	{
		FBlackboardEntry Entry;
		Entry.EntryName = TEXT("TargetActor");
		Entry.KeyType = NewObject<UBlackboardKeyType_Object>(BBData);
		BBData->Keys.Add(Entry);
	}
	{
		FBlackboardEntry Entry;
		Entry.EntryName = TEXT("TargetDistance");
		Entry.KeyType = NewObject<UBlackboardKeyType_Float>(BBData);
		BBData->Keys.Add(Entry);
	}
	{
		FBlackboardEntry Entry;
		Entry.EntryName = TEXT("bIsReturningHome");
		Entry.KeyType = NewObject<UBlackboardKeyType_Bool>(BBData);
		BBData->Keys.Add(Entry);
	}
	{
		FBlackboardEntry Entry;
		Entry.EntryName = TEXT("HomeLocation");
		Entry.KeyType = NewObject<UBlackboardKeyType_Vector>(BBData);
		BBData->Keys.Add(Entry);
	}
	BBData->UpdateParentKeys();

	UBlackboardComponent* BBComp = nullptr;
	TestTrue(TEXT("初始化内存黑板成功"), AltusAIC->UseBlackboard(BBData, BBComp));
	if (!TestNotNull(TEXT("BlackboardComponent 有效"), BBComp))
	{
		return false;
	}

	UBTService_UpdateCombatTarget* TargetService = NewObject<UBTService_UpdateCombatTarget>(Rig.World, NAME_None, RF_Transient);
	TargetService->TargetActorKey.SelectedKeyName = TEXT("TargetActor");
	TargetService->TargetDistanceKey.SelectedKeyName = TEXT("TargetDistance");
	TargetService->IsReturningHomeKey.SelectedKeyName = TEXT("bIsReturningHome");
	TargetService->HomeLocationKey.SelectedKeyName = TEXT("HomeLocation");
	TargetService->ReturnHomeArrivalRadius = 250.f;

	// 1. 玩家在安全区内：即使在索敌半径内也不得索敌，受击也不得写入 TargetActor
	TargetService->UpdateCombatTarget(AltusAIC, BBComp);
	TestNull(TEXT("玩家位于安全区内时 TargetActor 必须为空"), BBComp->GetValueAsObject(TEXT("TargetActor")));

	FCombatDamageContext SafeZoneHitCtx;
	SafeZoneHitCtx.InstigatorActor = Player;
	FCombatDamageResult HitRes;
	HitRes.bApplied = true;
	HitRes.ActualDamage = 10.f;
	IEscapeCombatDamageable::Execute_RequestDamageReaction(Enemy, SafeZoneHitCtx, HitRes);
	TestNull(TEXT("安全区内玩家攻击敌人不得写入 TargetActor"), BBComp->GetValueAsObject(TEXT("TargetActor")));

	// 2. 玩家走出安全区 -> 正常索敌
	Player->SetActorLocation(FVector(1100.f, 0.f, 50.f));
	TargetService->UpdateCombatTarget(AltusAIC, BBComp);
	TestEqual(TEXT("玩家离开安全区后正常锁定为 TargetActor"), BBComp->GetValueAsObject(TEXT("TargetActor")), static_cast<UObject*>(Player));

	// 3. 敌人超出 SoftLeashRadius (800 + 1500 = 2300 > 1000) -> 切 bIsReturningHome=true 且清 TargetActor
	Enemy->SetActorLocation(FVector(2300.f, 0.f, 50.f));
	TargetService->UpdateCombatTarget(AltusAIC, BBComp);
	TestTrue(TEXT("超出 SoftLeashRadius 必须置 bIsReturningHome=true"), BBComp->GetValueAsBool(TEXT("bIsReturningHome")));
	TestNull(TEXT("切入归位态后必须清空 TargetActor"), BBComp->GetValueAsObject(TEXT("TargetActor")));

	// 归位途中挨打不得覆写 TargetActor 打断归位
	IEscapeCombatDamageable::Execute_RequestDamageReaction(Enemy, SafeZoneHitCtx, HitRes);
	TestNull(TEXT("bIsReturningHome=true 期间受击绝不可覆写 TargetActor"), BBComp->GetValueAsObject(TEXT("TargetActor")));

	// 4. 敌人回到原点 250cm 内 -> 解除 bIsReturningHome 并恢复索敌
	Enemy->SetActorLocation(FVector(900.f, 0.f, 50.f));
	TargetService->UpdateCombatTarget(AltusAIC, BBComp);
	TestFalse(TEXT("到达归位半径内应解除 bIsReturningHome"), BBComp->GetValueAsBool(TEXT("bIsReturningHome")));
	TestEqual(TEXT("归位完成后恢复对安全区外玩家的正常索敌"), BBComp->GetValueAsObject(TEXT("TargetActor")), static_cast<UObject*>(Player));

	return true;
}

// ============================================================================
// 10. 双检查点默认 Z0 初始化、速度清零防重入事务复活与 Z5 优先级升级
// ============================================================================
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FAltusDualCheckpointDefaultZ0AndRespawnTransactionTest,
	"EscapeGame.AltusLoop.DualCheckpointDefaultZ0AndRespawnTransaction",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FAltusDualCheckpointDefaultZ0AndRespawnTransactionTest::RunTest(const FString& Parameters)
{
	FAltusTestWorldRig Rig;
	if (!TestTrue(TEXT("测试世界初始化成功"), Rig.Init(true)))
	{
		return false;
	}

	const FVector Z0StartLoc(-16800.f, -13100.f, 1314.f);
	APlayerStart* Z0Start = Rig.World->SpawnActor<APlayerStart>(Z0StartLoc, FRotator(0.f, 45.f, 0.f));
	Z0Start->PlayerStartTag = TEXT("Altus_Z0_Start");

	AEscapeGameCharacter* Player = SpawnTestPlayer(Rig.World, FVector(500.f, 500.f, 100.f), 10);
	Rig.GameMode->RegisterPlayerCharacter(Player);

	// 1. 未触碰任何检查点体积前，开局默认检查点必须已初始化为 Z0 PlayerStart
	TestTrue(TEXT("开局应显式初始化默认 Z0 检查点"), Rig.ZoneSubsystem->HasActiveCheckpoint());
	FTransform ActiveCP;
	TestTrue(TEXT("读取默认检查点成功"), Rig.ZoneSubsystem->GetActiveCheckpoint(ActiveCP));
	TestTrue(TEXT("默认检查点坐标应匹配 Altus_Z0_Start"), ActiveCP.GetLocation().Equals(Z0StartLoc, 1.0f));

	// 放入背包物品并注入残余速度，验证死亡复活保留背包、清零速度、防重入计时器
	FItemData KeepItem;
	KeepItem.ID = TEXT("Item_KeepAcrossDeath");
	KeepItem.ItemType = EItemType::Armor;
	Player->InventoryComp->AddItem(KeepItem, 1);
	Player->GetCharacterMovement()->Velocity = FVector(600.f, -400.f, 0.f);
	Player->GetAbilityAttributeSet()->InitMaxHealth(100.f);
	Player->GetAbilityAttributeSet()->InitHealth(10.f);

	// 模拟两次连续死亡事件 -> 仅启动单次待复活计时器
	Player->OnPlayerDied.Broadcast(Player);
	TestTrue(TEXT("死亡后应进入延迟复活等待态"), Rig.GameMode->IsRespawnPending());
	Player->OnPlayerDied.Broadcast(Player);
	TestTrue(TEXT("重复死亡事件保持防重入待复活态"), Rig.GameMode->IsRespawnPending());

	TestTrue(TEXT("立即执行事务复活返回 true"), Rig.GameMode->RespawnPlayerNow(Player));
	TestFalse(TEXT("复活完成后清空待复活计时器"), Rig.GameMode->IsRespawnPending());
	TestTrue(TEXT("玩家应精确传送回 Z0 出生点"), Player->GetActorLocation().Equals(Z0StartLoc, 1.0f));
	TestTrue(TEXT("复活后残余速度必须归零（消除滑步）"), Player->GetCharacterMovement()->Velocity.IsNearlyZero(0.01f));
	TestTrue(TEXT("复活后生命值补满"), FMath::IsNearlyEqual(Player->GetAbilityAttributeSet()->GetHealth(), 100.f, 0.01f));
	TestEqual(TEXT("复活后背包物品完整保留"), Player->InventoryComp->GetTotalCountOfItem(KeepItem.ID), 1);

	// 2. 踏入 Z5 高优先级检查点（Priority=10）
	const FVector Z5AnchorLoc(3700.f, 2800.f, 1200.f);
	ASafeZoneVolume* Z5Zone = Rig.World->SpawnActor<ASafeZoneVolume>(FVector(4000.f, 3000.f, 1200.f), FRotator::ZeroRotator);
	Z5Zone->bActivateCheckpointOnEnter = true;
	Z5Zone->CheckpointPriority = 10;
	Z5Zone->ZoneLocationTag = EscapeGameplayTags::Location_Altus_BossForecourt;
	Z5Zone->RespawnAnchor->SetWorldLocation(Z5AnchorLoc);
	Z5Zone->ActivateZoneForPawn(Player);

	TestEqual(TEXT("进入 Z5 后检查点标签应切至 BossForecourt"),
		Rig.ZoneSubsystem->GetActiveCheckpointLocationTag(), EscapeGameplayTags::Location_Altus_BossForecourt.GetTag());

	// 低优先级 Z0 不可覆盖高优先级 Z5
	TestFalse(TEXT("低优先级 Z0 不得覆盖高优先级 Z5 检查点"),
		Rig.ZoneSubsystem->SetActiveCheckpoint(FTransform(Z0StartLoc), EscapeGameplayTags::Location_Altus_SafeCamp, 0, false));

	TestTrue(TEXT("再次复活应直接回 Z5 近点锚点"), Rig.GameMode->RespawnPlayerNow(Player));
	TestTrue(TEXT("玩家复活坐标应精确匹配 Z5 近点锚点"), Player->GetActorLocation().Equals(Z5AnchorLoc, 1.0f));

	return true;
}

// ============================================================================
// 11. WorldCleanup 归属隔离与无 NavMesh 时刷怪器优雅退避不崩
// ============================================================================
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FAltusWorldCleanupIsolationAndNoNavMeshGracefulTest,
	"EscapeGame.AltusLoop.WorldCleanupIsolationAndNoNavMeshGraceful",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FAltusWorldCleanupIsolationAndNoNavMeshGracefulTest::RunTest(const FString& Parameters)
{
	FAltusTestWorldRig RigA;
	FAltusTestWorldRig RigB;
	if (!TestTrue(TEXT("世界 A 初始化成功"), RigA.Init()) || !TestTrue(TEXT("世界 B 初始化成功"), RigB.Init()))
	{
		return false;
	}

	// 写入单局运行时状态
	RigA.DQSubsystem->SetGlobalFlagBool(EscapeGameplayTags::Flag_Altus_BossGateUnlocked, true, 1);
	RigA.DQSubsystem->QuestRuntimeMap.FindOrAdd(EscapeGameplayTags::Quest_Altus_ClearArena).QuestState = EQuestState::Active;

	// 1. 非 PIE（EWorldType::Game）世界清理不得清空状态
	FWorldDelegates::OnWorldCleanup.Broadcast(RigA.World, true, true);
	TestTrue(TEXT("普通 Game 测试世界 Cleanup 不得清空状态"),
		RigA.DQSubsystem->GetGlobalFlagBool(EscapeGameplayTags::Flag_Altus_BossGateUnlocked));

	// 2. 其他 GameInstance 归属的 PIE 世界结束不得误伤 RigA
	RigB.World->WorldType = EWorldType::PIE;
	FWorldDelegates::OnWorldCleanup.Broadcast(RigB.World, true, true);
	RigB.World->WorldType = EWorldType::Game;
	TestTrue(TEXT("其他 GameInstance 的 PIE 结束不得清空 RigA 状态"),
		RigA.DQSubsystem->GetGlobalFlagBool(EscapeGameplayTags::Flag_Altus_BossGateUnlocked));

	// 3. 本 GameInstance 的 PIE 普通切图（bSessionEnded == false）不得清空状态
	RigA.World->WorldType = EWorldType::PIE;
	FWorldDelegates::OnWorldCleanup.Broadcast(RigA.World, false, true);
	TestTrue(TEXT("本 PIE 切图（bSessionEnded=false）不得清空状态"),
		RigA.DQSubsystem->GetGlobalFlagBool(EscapeGameplayTags::Flag_Altus_BossGateUnlocked));

	// 4. 本 GameInstance 的 PIE 会话真正结束（bSessionEnded == true）-> 清空全部单局状态
	FWorldDelegates::OnWorldCleanup.Broadcast(RigA.World, true, true);
	RigA.World->WorldType = EWorldType::Game;
	TestFalse(TEXT("本 PIE 会话结束必须清空全局旗标"),
		RigA.DQSubsystem->GetGlobalFlagBool(EscapeGameplayTags::Flag_Altus_BossGateUnlocked));
	TestTrue(TEXT("本 PIE 会话结束必须清空任务状态表"), RigA.DQSubsystem->QuestRuntimeMap.IsEmpty());

	// 5. 无 NavMesh 环境下刷怪器保留非零世界坐标并连续 3 周期优雅退避不崩
	const FVector ExpectedSpawnerLoc(5600.f, -7800.f, 1720.f);
	AFreeRoamEnemySpawner* Spawner = RigA.World->SpawnActor<AFreeRoamEnemySpawner>(ExpectedSpawnerLoc, FRotator::ZeroRotator);
	TestTrue(TEXT("AFreeRoamEnemySpawner 必须具备 RootScene 且正确保留非零世界坐标"),
		Spawner && Spawner->GetRootComponent() != nullptr && Spawner->GetActorLocation().Equals(ExpectedSpawnerLoc, 1.0f));
	Spawner->EnemyClass = AAICharacter_1::StaticClass();
	Spawner->MaxAliveCount = 2;
	Spawner->bSpawnOnBeginPlay = false;

	Spawner->EvaluateSpawnerTick();
	Spawner->EvaluateSpawnerTick();
	TestFalse(TEXT("失败 2 次时尚未进入退避模式"), Spawner->IsInBackoffMode());
	Spawner->EvaluateSpawnerTick();
	TestEqual(TEXT("无 NavMesh 下不崩溃且连续失败计数为 3"), Spawner->GetConsecutiveSampleFailures(), 3);
	TestTrue(TEXT("连续 3 次采样失败后自动切入 8.0s 退避模式"), Spawner->IsInBackoffMode());
	TestEqual(TEXT("无 NavMesh 下不产生非法位置敌人"), Spawner->GetActiveEnemyCount(), 0);

	return true;
}

// ============================================================================
// 12. Boss 倒地 Section 乱序拦截、受击原子回滚与三阶段硬控避让回归
// ============================================================================
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FAltusBossKnockDownAndPhase3SafetyTest,
	"EscapeGame.AltusLoop.BossKnockDownAndPhase3Safety",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FAltusBossKnockDownAndPhase3SafetyTest::RunTest(const FString& Parameters)
{
	FAltusTestWorldRig Rig;
	if (!TestTrue(TEXT("测试世界初始化成功"), Rig.Init()))
	{
		return false;
	}

	// 1. 逆序 CompositeSections（End/Loop/Start，复现 AM_Godefroy_KnockDown 鬼畜死循环缺陷）必须被拒绝。
	UCombatReactionProfileDataAsset* Profile = NewObject<UCombatReactionProfileDataAsset>(Rig.World, NAME_None, RF_Transient);
	Profile->bPostureReactionEnabled = true;
	Profile->HitBreakThreshold = 35.f;
	Profile->KnockDownRearmThreshold = 40.f;

	UAnimMontage* UnsortedMontage = NewObject<UAnimMontage>(Rig.World, NAME_None, RF_Transient);
	auto AddSec = [](UAnimMontage* M, FName Name, FName NextName, float Time)
	{
		FCompositeSection S;
		S.SectionName = Name;
		S.NextSectionName = NextName;
		S.SetTime(Time);
		M->CompositeSections.Add(S);
	};
	AddSec(UnsortedMontage, TEXT("End"), NAME_None, 3.467f);
	AddSec(UnsortedMontage, TEXT("Loop"), TEXT("Loop"), 1.400f);
	AddSec(UnsortedMontage, TEXT("Start"), TEXT("Loop"), 0.000f);
	Profile->KnockDownMontage = UnsortedMontage;
	AddExpectedError(TEXT("倒地整合蒙太奇 Section 顺序非法"), EAutomationExpectedErrorFlags::Contains, 1);
	TestFalse(TEXT("逆序 End/Loop/Start 整合倒地蒙太奇必须被 HasValidUnifiedKnockDownMontage 拒绝"),
		Profile->HasValidUnifiedKnockDownMontage());

	UAnimMontage* SortedMontage = NewObject<UAnimMontage>(Rig.World, NAME_None, RF_Transient);
	AddSec(SortedMontage, TEXT("Start"), TEXT("Loop"), 0.000f);
	AddSec(SortedMontage, TEXT("Loop"), TEXT("Loop"), 1.400f);
	AddSec(SortedMontage, TEXT("End"), NAME_None, 3.467f);
	Profile->KnockDownMontage = SortedMontage;
	TestTrue(TEXT("升序 Start/Loop/End 整合倒地蒙太奇必须通过校验"),
		Profile->HasValidUnifiedKnockDownMontage());

	// 2. Boss 倒地硬控期间血量跌破 60%，Director 必须延后三阶段；倒地解除后才切入三阶段并对称清理锁与 Intent。
	ABossArenaController* ArenaController = Rig.World->SpawnActor<ABossArenaController>(FVector::ZeroVector, FRotator::ZeroRotator);
	ArenaController->bRequireGateUnlockedToStart = false;
	ArenaController->EncounterDirector->BossClass = AEscapeBossCharacter::StaticClass();
	ArenaController->EncounterDirector->BossSpawnTransform = FTransform(FVector(500.f, 0.f, 100.f));
	ArenaController->EncounterDirector->Phase3TransitionInvulnerabilityDuration = 2.0f;

	TestTrue(TEXT("启动 Boss 战成功"), ArenaController->TryStartBossEncounter(nullptr));
	AEscapeBossCharacter* Boss = Cast<AEscapeBossCharacter>(ArenaController->EncounterDirector->GetBossActor());
	if (!TestNotNull(TEXT("应成功生成 EscapeBossCharacter"), Boss))
	{
		return false;
	}

	UEscapeAbilitySystemComponent* BossASC = Cast<UEscapeAbilitySystemComponent>(Boss->GetAbilitySystemComponent());
	UEscapeAttributeSet* BossAttr = BossASC ? const_cast<UEscapeAttributeSet*>(BossASC->GetSet<UEscapeAttributeSet>()) : nullptr;
	UCombatActionArbiterComponent* BossArbiter = Boss->FindComponentByClass<UCombatActionArbiterComponent>();
	UBossTacticalBrainComponent* BossBrain = Boss->FindComponentByClass<UBossTacticalBrainComponent>();
	BossASC->SetReactionProfile(Profile);
	BossAttr->InitMaxHealth(1000.f);
	BossAttr->InitHealth(1000.f);
	BossAttr->InitMaxPosture(100.f);
	BossAttr->InitPosture(100.f);

	// 2a. 模拟 Boss 进入倒地且架势归零（此时 State_Debuff_Knockdown + State_Status_Executable 生效）
	BossAttr->SetPosture(0.f);
	BossASC->AddLooseGameplayTag(EscapeGameplayTags::State_Debuff_Knockdown);
	BossArbiter->EnterPassiveReactionState(EDamageReactionType::KnockDown, FGameplayTag(), nullptr, 1.f, false);
	BossAttr->SetHealth(500.f); // 50% <= 60% 阈值
	ArenaController->EncounterDirector->CheckEncounterProgress();

	TestEqual(TEXT("Boss 倒地硬控期间不得提前强切三阶段"),
		ArenaController->EncounterDirector->GetCurrentPhase(), ECombatEncounterPhase::Phase2_Boss);
	TestFalse(TEXT("倒地避让期不得提前挂载 Phase3 标签"),
		BossASC->HasMatchingGameplayTag(EscapeGameplayTags::Boss_Phase_3));

	// 2b. 模拟倒地自然起身、架势恢复，再轮询应平滑切入三阶段并挂上 State_Lock_PhaseTransition
	BossASC->RemoveLooseGameplayTag(EscapeGameplayTags::State_Debuff_Knockdown);
	BossArbiter->ExitPassiveReactionState(EMasterCombatState::KnockDown);
	BossAttr->SetPosture(100.f);
	ArenaController->EncounterDirector->CheckEncounterProgress();

	TestEqual(TEXT("倒地结束后应正常切入三阶段"),
		ArenaController->EncounterDirector->GetCurrentPhase(), ECombatEncounterPhase::Phase3_BossEnraged);
	TestTrue(TEXT("三阶段过渡期必须持有 State_Lock_PhaseTransition"),
		BossASC->HasMatchingGameplayTag(EscapeGameplayTags::State_Lock_PhaseTransition));

	// 2c. 处于 State_Lock_PhaseTransition 时若收到归零架势伤害，DispatchDamageReaction 不得把 Arbiter 永久锁死在 KnockDown
	BossAttr->SetPosture(0.f);
	FCombatDamageContext KDContext;
	KDContext.ActionTag = EscapeGameplayTags::Ability_Combat_LightCombo;
	KDContext.PostureDamageValue = 100.f;
	FCombatDamageResult KDResult;
	KDResult.bApplied = true;
	KDResult.ActualDamage = 10.f;
	KDResult.bPostureDamageApplied = true;
	KDResult.ActualPostureDamage = 100.f;
	BossASC->DispatchDamageReaction(KDContext, KDResult);
	TestNotEqual(TEXT("转阶段锁定期间受击不得将 Arbiter 永久锁死在 KnockDown"),
		BossArbiter->GetMasterState(), EMasterCombatState::KnockDown);

	// 2d. 结束三阶段过渡后，必须对称移除 State_Lock_PhaseTransition 并复位 Brain Intent 为 Idle
	ArenaController->EncounterDirector->FinishBossPhase3Transition();
	TestFalse(TEXT("三阶段过渡结束后必须移除 State_Lock_PhaseTransition"),
		BossASC->HasMatchingGameplayTag(EscapeGameplayTags::State_Lock_PhaseTransition));
	TestEqual(TEXT("三阶段过渡结束后 BossBrain 战术意图必须复位回 Idle"),
		BossBrain->GetTacticalIntent(), EBossTacticalIntent::Idle);

	return true;
}

// ============================================================================
// 13. 节点内 TArray<FText> Lines 逐句推进、零资产污染重播、旧 SpeakerText 兜底与安全区脱战放行
// ============================================================================
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FAltusLinearDialogueAndSafeZoneTalkTest,
	"EscapeGame.AltusLoop.LinearDialogueAndSafeZoneTalk",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FAltusLinearDialogueAndSafeZoneTalkTest::RunTest(const FString& Parameters)
{
	FAltusTestWorldRig Rig;
	if (!TestTrue(TEXT("测试世界初始化成功"), Rig.Init()))
	{
		return false;
	}

	// 1. 构造含 3 句 Lines 的 Choice 节点 + 2 句 Lines 的跳转 Line 节点 + 旧单句 SpeakerText 收尾节点
	UDialogueDefinition* MultiLineDef = NewObject<UDialogueDefinition>(Rig.World, NAME_None, RF_Transient);
	MultiLineDef->DialogueID = EscapeGameplayTags::Dialogue_Altus_Guide;
	MultiLineDef->StartNodeID = EscapeGameplayTags::Dialogue_Node_Altus_Guide_Offer;

	FDialogueNode OfferNode;
	OfferNode.NodeID = EscapeGameplayTags::Dialogue_Node_Altus_Guide_Offer;
	OfferNode.SpeakerID = EscapeGameplayTags::NPC_Altus_Guide;
	OfferNode.Lines = {
		FText::FromString(TEXT("第一句：欢迎来到亚坛高地安全营地。")),
		FText::FromString(TEXT("第二句：东北方竞技场已被葛孚亚盘踞。")),
		FText::FromString(TEXT("第三句：你愿意接下肃清竞技场的试炼吗？")),
	};
	OfferNode.NodeType = EDialogueNodeType::Choice;
	FDialogueOption AcceptOpt;
	AcceptOpt.OptionID = EscapeGameplayTags::Dialogue_Option_Altus_Guide_AcceptQuest;
	AcceptOpt.OptionText = FText::FromString(TEXT("接受试炼"));
	AcceptOpt.NextNodeID = EscapeGameplayTags::Dialogue_Node_Altus_Guide_Accepted;
	OfferNode.Options.Add(AcceptOpt);
	MultiLineDef->Nodes.Add(OfferNode);

	FDialogueNode AcceptedNode;
	AcceptedNode.NodeID = EscapeGameplayTags::Dialogue_Node_Altus_Guide_Accepted;
	AcceptedNode.SpeakerID = EscapeGameplayTags::NPC_Altus_Guide;
	AcceptedNode.Lines = {
		FText::FromString(TEXT("接取句1：先搜刮三处据点强化装备。")),
		FText::FromString(TEXT("接取句2：再去东南断塔圣坛取得钥匙。")),
	};
	AcceptedNode.NodeType = EDialogueNodeType::Line;
	AcceptedNode.NextNodeID = EscapeGameplayTags::Dialogue_Node_Altus_Guide_PostClear;
	MultiLineDef->Nodes.Add(AcceptedNode);

	// 兼容旧单句节点（Lines 为空，仅填 SpeakerText）
	FDialogueNode LegacyTailNode;
	LegacyTailNode.NodeID = EscapeGameplayTags::Dialogue_Node_Altus_Guide_PostClear;
	LegacyTailNode.SpeakerID = EscapeGameplayTags::NPC_Altus_Guide;
	LegacyTailNode.SpeakerText = FText::FromString(TEXT("旧单句兜底：祝你武运昌隆。"));
	LegacyTailNode.NodeType = EDialogueNodeType::Line;
	MultiLineDef->Nodes.Add(LegacyTailNode);

	// 2. 在安全区内放置玩家与 NPC；即使玩家因误挥刀残留 InCombat=true，无遭遇威胁时仍可顺畅开启对话
	ASafeZoneVolume* SafeZone = Rig.World->SpawnActor<ASafeZoneVolume>(FVector::ZeroVector, FRotator::ZeroRotator);
	SafeZone->ZoneBox->SetBoxExtent(FVector(1000.f, 1000.f, 500.f));
	AEscapeGameCharacter* Player = SpawnTestPlayer(Rig.World, FVector(100.f, 0.f, 50.f));
	UCombatActionArbiterComponent* PlayerArbiter = Player->FindComponentByClass<UCombatActionArbiterComponent>();
	PlayerArbiter->EnterCombatMode();
	TestTrue(TEXT("模拟安全区内残留短时 InCombat"), PlayerArbiter->IsInCombat());

	AActor* NpcActor = Rig.World->SpawnActor<AActor>(FVector(200.f, 0.f, 50.f), FRotator::ZeroRotator);
	UDialogueParticipantComponent* Participant = NewObject<UDialogueParticipantComponent>(NpcActor, TEXT("DialogueParticipant"));
	NpcActor->AddInstanceComponent(Participant);
	Participant->ParticipantID = EscapeGameplayTags::NPC_Altus_Guide;
	Participant->DisplayName = FText::FromString(TEXT("营地向导·艾尔文"));
	Participant->DialogueDefinition = MultiLineDef;
	Participant->RegisterComponent();

	TestTrue(TEXT("安全区内无外部遭遇威胁时应清除残留 InCombat 并成功开启对话"),
		Rig.DQSubsystem->StartConversation(Player, Participant));
	TestFalse(TEXT("安全区开启对话后玩家应已退出残留 InCombat"), PlayerArbiter->IsInCombat());

	// 3. 验证单节点内 Lines 逐句推进、选项延迟至末句弹出、历史记录逐句入库
	TestEqual(TEXT("进入 Offer 时 LineIndex 必须为 0"), Rig.DQSubsystem->GetCurrentLineIndex(), 0);
	TestEqual(TEXT("Offer 总句数应为 3"), Rig.DQSubsystem->GetCurrentNodeLineCount(), 3);
	TestTrue(TEXT("第 0 句尚未播完，HasMoreLinesInCurrentNode 应为 true"), Rig.DQSubsystem->HasMoreLinesInCurrentNode());
	TestEqual(TEXT("第 0 句文本匹配"), Rig.DQSubsystem->GetCurrentSpeakerText().ToString(),
		FString(TEXT("第一句：欢迎来到亚坛高地安全营地。")));
	TestTrue(TEXT("未到最后一句时 GetDisplayOptions 必须为空"), Rig.DQSubsystem->GetDisplayOptions().IsEmpty());
	TestFalse(TEXT("未到最后一句时 SelectOption 必须拒绝"),
		Rig.DQSubsystem->SelectOption(EscapeGameplayTags::Dialogue_Option_Altus_Guide_AcceptQuest));
	TestEqual(TEXT("第 0 句时历史记录仅含 1 条（不剧透后续句子）"), Rig.DQSubsystem->GetActiveSessionTranscript().Num(), 1);

	TestTrue(TEXT("第一次左键/继续推进至第 1 句"), Rig.DQSubsystem->AdvanceOrCloseConversation());
	TestEqual(TEXT("LineIndex 应推进至 1"), Rig.DQSubsystem->GetCurrentLineIndex(), 1);
	TestEqual(TEXT("第 1 句文本匹配"), Rig.DQSubsystem->GetCurrentSpeakerText().ToString(),
		FString(TEXT("第二句：东北方竞技场已被葛孚亚盘踞。")));
	TestTrue(TEXT("第 1 句仍隐藏选项"), Rig.DQSubsystem->GetDisplayOptions().IsEmpty());
	TestEqual(TEXT("历史记录递增至 2 条"), Rig.DQSubsystem->GetActiveSessionTranscript().Num(), 2);

	TestTrue(TEXT("第二次左键/继续推进至第 2 句（末句）"), Rig.DQSubsystem->AdvanceOrCloseConversation());
	TestEqual(TEXT("LineIndex 应推进至 2"), Rig.DQSubsystem->GetCurrentLineIndex(), 2);
	TestFalse(TEXT("到达末句后 HasMoreLinesInCurrentNode 为 false"), Rig.DQSubsystem->HasMoreLinesInCurrentNode());
	TestEqual(TEXT("末句文本匹配"), Rig.DQSubsystem->GetCurrentSpeakerText().ToString(),
		FString(TEXT("第三句：你愿意接下肃清竞技场的试炼吗？")));
	TestEqual(TEXT("到达末句后应弹出 1 条选项"), Rig.DQSubsystem->GetDisplayOptions().Num(), 1);
	TestFalse(TEXT("末句存在选项时左键推进不得跳过选择"), Rig.DQSubsystem->AdvanceOrCloseConversation());
	TestEqual(TEXT("历史记录递增至 3 条"), Rig.DQSubsystem->GetActiveSessionTranscript().Num(), 3);

	// 4. 选择选项跳入 Accepted（2 句 Lines + NextNodeID -> LegacyTailNode）
	TestTrue(TEXT("末句选择接受选项应进入 Accepted"),
		Rig.DQSubsystem->SelectOption(EscapeGameplayTags::Dialogue_Option_Altus_Guide_AcceptQuest));
	TestEqual(TEXT("切换节点后 LineIndex 自动归零"), Rig.DQSubsystem->GetCurrentLineIndex(), 0);
	TestEqual(TEXT("Accepted 第 0 句文本匹配"), Rig.DQSubsystem->GetCurrentSpeakerText().ToString(),
		FString(TEXT("接取句1：先搜刮三处据点强化装备。")));

	TestTrue(TEXT("推进至 Accepted 第 1 句"), Rig.DQSubsystem->AdvanceOrCloseConversation());
	TestEqual(TEXT("Accepted 第 1 句文本匹配"), Rig.DQSubsystem->GetCurrentSpeakerText().ToString(),
		FString(TEXT("接取句2：再去东南断塔圣坛取得钥匙。")));
	TestFalse(TEXT("Accepted 到达末句"), Rig.DQSubsystem->HasMoreLinesInCurrentNode());

	// 末句无选项时按 NextNodeID 自动跳转至旧单句兜底节点
	TestTrue(TEXT("Accepted 末句再继续应沿 NextNodeID 跳入 LegacyTailNode"),
		Rig.DQSubsystem->AdvanceOrCloseConversation());
	TestEqual(TEXT("当前节点应为 LegacyTailNode"), Rig.DQSubsystem->GetCurrentNode().NodeID,
		EscapeGameplayTags::Dialogue_Node_Altus_Guide_PostClear.GetTag());
	TestEqual(TEXT("旧单句兜底节点句数为 1"), Rig.DQSubsystem->GetCurrentNodeLineCount(), 1);
	TestEqual(TEXT("旧单句兜底文本匹配"), Rig.DQSubsystem->GetCurrentSpeakerText().ToString(),
		FString(TEXT("旧单句兜底：祝你武运昌隆。")));

	TestTrue(TEXT("无 NextNodeID 的收尾节点点击继续应正常结束对话"),
		Rig.DQSubsystem->AdvanceOrCloseConversation());
	TestFalse(TEXT("对话结束后 IsConversationActive 必须为 false"), Rig.DQSubsystem->IsConversationActive());

	// 5. 静态 UDialogueDefinition 零状态污染校验：播到第 1 句时被中断，再次重开必须从第 0 句起播
	TestTrue(TEXT("再次开启同一份 UDialogueDefinition"), Rig.DQSubsystem->StartConversation(Player, Participant));
	TestTrue(TEXT("推进到第 1 句"), Rig.DQSubsystem->AdvanceOrCloseConversation());
	TestEqual(TEXT("中断前停在第 1 句"), Rig.DQSubsystem->GetCurrentLineIndex(), 1);
	TestTrue(TEXT("模拟中途离开范围打断"), Rig.DQSubsystem->EndConversation(EInterruptReason::LeaveRange));

	TestTrue(TEXT("打断后重新开启同一份资产"), Rig.DQSubsystem->StartConversation(Player, Participant));
	TestEqual(TEXT("静态资产无状态残留，重开后 LineIndex 必须归零"), Rig.DQSubsystem->GetCurrentLineIndex(), 0);
	TestEqual(TEXT("重开首句仍为第 0 句"), Rig.DQSubsystem->GetCurrentSpeakerText().ToString(),
		FString(TEXT("第一句：欢迎来到亚坛高地安全营地。")));
	Rig.DQSubsystem->EndConversation(EInterruptReason::NormalEnd);

	return true;
}

// ============================================================================
// 14. 处决修复回归：目标级受处决蒙太奇、大体型 Boss 表面净距/对位间距覆盖与无锁定近身检索
// ============================================================================
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FAltusExecutionTargetResolutionAndBossGeometryTest,
	"EscapeGame.AltusLoop.ExecutionTargetResolutionAndBossGeometry",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FAltusExecutionTargetResolutionAndBossGeometryTest::RunTest(const FString& Parameters)
{
	FAltusTestWorldRig Rig;
	if (!TestTrue(TEXT("测试世界初始化成功"), Rig.Init()))
	{
		return false;
	}

	AEscapeGameCharacter* Player = SpawnTestPlayer(Rig.World, FVector(0.f, 0.f, 90.f));
	if (!TestNotNull(TEXT("玩家生成成功"), Player))
	{
		return false;
	}
	Player->SetActorRotation(FRotator::ZeroRotator); // 朝向 +X
	Player->GetCapsuleComponent()->SetCapsuleSize(35.f, 90.f);

	AEscapeBossCharacter* GiantBoss = Rig.World->SpawnActor<AEscapeBossCharacter>(
		FVector(250.f, 0.f, 155.f), FRotator(0.f, 180.f, 0.f));
	if (!TestNotNull(TEXT("大体型 Boss 生成成功"), GiantBoss))
	{
		return false;
	}
	GiantBoss->GetCapsuleComponent()->SetCapsuleSize(72.f, 155.f);

	UEscapeAbilitySystemComponent* BossASC = Cast<UEscapeAbilitySystemComponent>(GiantBoss->GetAbilitySystemComponent());
	UEscapeAttributeSet* BossAttr = BossASC ? const_cast<UEscapeAttributeSet*>(BossASC->GetSet<UEscapeAttributeSet>()) : nullptr;
	BossAttr->InitMaxHealth(1000.f);
	BossAttr->InitHealth(1000.f);
	BossAttr->InitMaxPosture(100.f);
	BossAttr->InitPosture(100.f);
	BossAttr->SetPosture(0.f); // 经 PostAttributeChange 自动挂上 State.Status.Executable
	TestTrue(TEXT("Boss 架势归零后必须持有 State.Status.Executable"),
		BossASC->HasMatchingGameplayTag(EscapeGameplayTags::State_Status_Executable));

	// 1. 校验按目标 ReactionProfile 解析受处决蒙太奇与对位间距覆盖
	UAnimMontage* FallbackVictimMontage = NewObject<UAnimMontage>(Rig.World, NAME_None, RF_Transient);
	UAnimMontage* BossVictimMontage = NewObject<UAnimMontage>(Rig.World, NAME_None, RF_Transient);
	UCombatReactionProfileDataAsset* BossProfile = NewObject<UCombatReactionProfileDataAsset>(Rig.World, NAME_None, RF_Transient);
	BossProfile->ExecutionVictimMontage = BossVictimMontage;
	BossProfile->ExecutionAlignmentDistanceOverride = 140.f;
	BossASC->SetReactionProfile(BossProfile);

	UEscapeExecutionAbility* ExecAbility = NewObject<UEscapeExecutionAbility>(Player, NAME_None, RF_Transient);
	ExecAbility->TargetExecutionMontage = FallbackVictimMontage;

	TestEqual(TEXT("目标 ReactionProfile 配置了受处决蒙太奇时应优先使用目标资产"),
		ExecAbility->ResolveTargetExecutionMontage(GiantBoss), BossVictimMontage);
	TestTrue(TEXT("目标 ReactionProfile 配置对位间距覆盖 140cm 应生效"),
		FMath::IsNearlyEqual(ExecAbility->ResolveEffectiveAlignmentDistance(Player, GiantBoss), 140.f, 0.1f));

	BossProfile->ExecutionVictimMontage = nullptr;
	BossProfile->ExecutionAlignmentDistanceOverride = 0.f;
	TestEqual(TEXT("目标未配受处决蒙太奇时应回退玩家 Ability 默认值"),
		ExecAbility->ResolveTargetExecutionMontage(GiantBoss), FallbackVictimMontage);
	TestTrue(TEXT("未配间距覆盖时大体型 Boss 应自动按 35+72+15=122cm 计算防重叠间距"),
		FMath::IsNearlyEqual(ExecAbility->ResolveEffectiveAlignmentDistance(Player, GiantBoss), 122.f, 0.1f));

	// 2. 校验大体型 Boss 表面净距（中心 2D 距 250cm，减 35+72 = 净距 143cm <= 180cm，且高度差 65cm 在容差内）
	TestTrue(TEXT("中心距 250cm（净距 143cm <= 180cm）的大体型 Boss 应允许处决"),
		ExecAbility->CanExecuteTargetFromActor(Player, GiantBoss));

	// 3. 校验无锁定状态下 Arbiter::FindCurrentExecutableTarget 自动检索近身可处决 Boss
	UCombatActionArbiterComponent* PlayerArbiter = Player->FindComponentByClass<UCombatActionArbiterComponent>();
	TestNotNull(TEXT("玩家 Arbiter 有效"), PlayerArbiter);
	TestEqual(TEXT("未按中键锁定时也必须自动检索到面前近身可处决 Boss"),
		PlayerArbiter->FindCurrentExecutableTarget(), static_cast<AActor*>(GiantBoss));

	// 4. 超出净距（中心距 400cm，净距 293cm > 180cm）时，必须返回 nullptr 以防吞掉普通轻击
	GiantBoss->SetActorLocation(FVector(400.f, 0.f, 155.f));
	TestFalse(TEXT("净距 293cm 超出 180cm 上限时必须拒绝处决"),
		ExecAbility->CanExecuteTargetFromActor(Player, GiantBoss));
	TestNull(TEXT("超出处决距离时 Arbiter 必须返回 nullptr"),
		PlayerArbiter->FindCurrentExecutableTarget());

	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
