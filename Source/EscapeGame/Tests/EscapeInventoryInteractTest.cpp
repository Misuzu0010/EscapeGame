// Fill out your copyright notice in the Description page of Project Settings.

#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"

#include "Character/Components/SprintComponent.h"
#include "Combat/GAS/EscapeAbilitySystemComponent.h"
#include "Combat/GAS/EscapeAttributeSet.h"
#include "Components/SceneComponent.h"
#include "Components/SphereComponent.h"
#include "Engine/DataTable.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "GameFramework/Pawn.h"
#include "Interaction/InteractComponent.h"
#include "Interaction/InteractDoor.h"
#include "Interaction/PickupData.h"
#include "Interfaces/InteractableInterface.h"
#include "Interfaces/PickupInterface.h"
#include "Inventory/InventoryComponent.h"
#include "Inventory/ItemData.h"
#include "Inventory/ItemDefinition.h"
#include "Inventory/Items/ItemAction_Boosting.h"
#include "Inventory/Items/ItemAction_EnhanceStamina.h"
#include "Inventory/Items/ItemAction_Healing.h"
#include "Inventory/Items/ItemAction_RestoreStamina.h"
#include "Inventory/UI/InventoryViewTypes.h"

namespace
{
	/** 无头测试专用独立游戏世界夹具，析构时严格对称清理 WorldContext 与 World。 */
	struct FInventoryInteractTestWorldFixture
	{
		UWorld* World = nullptr;
		bool bBegunPlay = false;
		TArray<TWeakObjectPtr<AActor>> SpawnedActors;

		bool Init()
		{
			if (!GEngine)
			{
				return false;
			}

			World = UWorld::CreateWorld(EWorldType::Game, false);
			if (!World)
			{
				return false;
			}

			FWorldContext& WorldContext = GEngine->CreateNewWorldContext(EWorldType::Game);
			WorldContext.SetCurrentWorld(World);

			const FURL WorldUrl;
			World->InitializeActorsForPlay(WorldUrl);
			World->BeginPlay();
			bBegunPlay = true;
			return true;
		}

		template <typename TActor>
		TActor* SpawnTestActor(const FTransform& Transform = FTransform::Identity)
		{
			if (!World)
			{
				return nullptr;
			}

			FActorSpawnParameters SpawnParams;
			SpawnParams.ObjectFlags = RF_Transient;
			SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			TActor* Actor = World->SpawnActor<TActor>(TActor::StaticClass(), Transform, SpawnParams);
			if (Actor)
			{
				SpawnedActors.Add(Actor);
			}
			return Actor;
		}

		~FInventoryInteractTestWorldFixture()
		{
			for (const TWeakObjectPtr<AActor>& ActorPtr : SpawnedActors)
			{
				if (AActor* Actor = ActorPtr.Get(); IsValid(Actor))
				{
					Actor->Destroy();
				}
			}
			SpawnedActors.Reset();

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
	};

	/** 为无默认根组件的测试 Actor（如裸 APawn 或 AInteractDoor）补齐根组件并定位。 */
	void EnsureTestActorRootAndTransform(AActor* Actor, const FVector& Location, const FRotator& Rotation = FRotator::ZeroRotator)
	{
		if (!IsValid(Actor))
		{
			return;
		}

		if (!Actor->GetRootComponent())
		{
			USceneComponent* Root = NewObject<USceneComponent>(Actor, NAME_None, RF_Transient);
			Actor->AddOwnedComponent(Root);
			Actor->SetRootComponent(Root);
			Root->RegisterComponent();
		}

		Actor->SetActorLocationAndRotation(Location, Rotation);
	}

	/** 构造一条测试用 FItemData 记录。 */
	FItemData MakeTestItemData(
		FName Id,
		EItemType Type,
		const TCHAR* DisplayName,
		const TCHAR* Description,
		UItemDefinition* Logic = nullptr)
	{
		FItemData Data;
		Data.ID = Id;
		Data.ItemType = Type;
		Data.ItemText.Name = FText::FromString(DisplayName);
		Data.ItemText.Description = FText::FromString(Description);
		Data.ItemLogic = Logic;
		return Data;
	}

	/** 为测试 Pawn 装配已初始化的 GAS ASC + AttributeSet + InventoryComponent。 */
	bool SetupPawnWithGASAndInventory(
		APawn* Pawn,
		int32 Capacity,
		UEscapeAbilitySystemComponent*& OutASC,
		UEscapeAttributeSet*& OutAttributes,
		UInventoryComponent*& OutInventory)
	{
		OutASC = nullptr;
		OutAttributes = nullptr;
		OutInventory = nullptr;
		if (!IsValid(Pawn))
		{
			return false;
		}

		OutASC = NewObject<UEscapeAbilitySystemComponent>(Pawn, NAME_None, RF_Transient);
		OutAttributes = NewObject<UEscapeAttributeSet>(Pawn, NAME_None, RF_Transient);
		OutInventory = NewObject<UInventoryComponent>(Pawn, NAME_None, RF_Transient);
		if (!OutASC || !OutAttributes || !OutInventory)
		{
			return false;
		}

		Pawn->AddOwnedComponent(OutASC);
		OutASC->RegisterComponent();
		OutASC->AddAttributeSetSubobject(OutAttributes);
		OutASC->InitializeAbilityActorInfo(Pawn, Pawn);

		OutInventory->InventoryCapacity = Capacity;
		Pawn->AddOwnedComponent(OutInventory);
		OutInventory->RegisterComponent();
		// 无头测试中显式设置槽位容量，避免依赖 Actor::BeginPlay 时序。
		OutInventory->Items.SetNum(OutInventory->InventoryCapacity);
		return true;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FEscapeInventoryStackingTest,
	"EscapeGame.Inventory.Stacking.AddRemoveSplitDiscardAndMark",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FEscapeInventoryStackingTest::RunTest(const FString& Parameters)
{
	// 1. 验证 FItemData / FItemStack 默认初始化契约（消除 UE 5.7 未初始化枚举警告）。
	const FItemData DefaultItem;
	TestEqual(TEXT("FItemData::ItemType 默认应显式初始化为 EItemType::Key。"), DefaultItem.ItemType, EItemType::Key);
	TestFalse(TEXT("默认 FItemData 应视为无效物品。"), DefaultItem.IsValidItem());

	const FItemStack EmptyStack;
	TestTrue(TEXT("默认 FItemStack 应为空。"), EmptyStack.IsEmpty());
	TestFalse(TEXT("默认 FItemStack 不应为有效堆叠。"), EmptyStack.IsValidStack());

	// 2. 构建 4 格背包与最大堆叠 5 的测试消耗品。
	UInventoryComponent* Inventory = NewObject<UInventoryComponent>(GetTransientPackage(), NAME_None, RF_Transient);
	UItemAction_Healing* PotionLogic = NewObject<UItemAction_Healing>(GetTransientPackage(), NAME_None, RF_Transient);
	if (!TestNotNull(TEXT("应成功创建 InventoryComponent。"), Inventory) ||
		!TestNotNull(TEXT("应成功创建 UItemAction_Healing。"), PotionLogic))
	{
		return false;
	}

	Inventory->InventoryCapacity = 4;
	Inventory->Items.SetNum(Inventory->InventoryCapacity);
	PotionLogic->bStackable = true;
	PotionLogic->MaxStackCount = 5;

	const FItemData PotionData = MakeTestItemData(
		TEXT("Potion_Test"), EItemType::Consumable, TEXT("生命药水"), TEXT("恢复生命值"), PotionLogic);

	// 3. 入包合并与分槽：12 个物品按上限 5 拆分为 5 + 5 + 2 + 空。
	TestEqual(TEXT("存入 12 个物品应无剩余。"), Inventory->AddItem(PotionData, 12), 0);
	TestEqual(TEXT("槽位 0 应有 5 个。"), Inventory->Items[0].Count, 5);
	TestEqual(TEXT("槽位 1 应有 5 个。"), Inventory->Items[1].Count, 5);
	TestEqual(TEXT("槽位 2 应有 2 个。"), Inventory->Items[2].Count, 2);
	TestTrue(TEXT("槽位 3 应为空。"), Inventory->Items[3].IsEmpty());
	TestEqual(TEXT("总数量应为 12。"), Inventory->GetTotalCountOfItem(TEXT("Potion_Test")), 12);
	TestEqual(TEXT("未预留数量应为 12。"), Inventory->GetUnreservedCountOfItem(TEXT("Potion_Test")), 12);

	// 4. 标记与拆分：拆分应放入首个空槽 3 且继承玩家标记。
	Inventory->ToggleStackMarked(0);
	TestTrue(TEXT("切换标记后槽位 0 应为已标记。"), Inventory->Items[0].bMarked);
	TestTrue(TEXT("存在空槽且数量大于 1 时应允许拆分。"), Inventory->CanSplitStack(0));
	const int32 SplitTarget = Inventory->SplitStack(0, 2);
	TestEqual(TEXT("拆分应落入首个空槽 3。"), SplitTarget, 3);
	TestEqual(TEXT("拆分后槽位 0 剩余 3 个。"), Inventory->Items[0].Count, 3);
	TestEqual(TEXT("拆分后槽位 3 获得 2 个。"), Inventory->Items[3].Count, 2);
	TestTrue(TEXT("拆分出的堆叠应继承原槽位的标记状态。"), Inventory->Items[3].bMarked);
	TestFalse(TEXT("所有槽位占满后不应允许继续拆分。"), Inventory->CanSplitStack(0));

	// 5. 满包溢出：4 格总上限 20，当前 12，再加 10 应剩余 2。
	TestEqual(TEXT("再加 10 个物品时应溢出 2 个。"), Inventory->AddItem(PotionData, 10), 2);
	TestEqual(TEXT("满包后总数量应为 20。"), Inventory->GetTotalCountOfItem(TEXT("Potion_Test")), 20);

	// 6. 单槽丢弃与倒序移除。
	TestTrue(TEXT("应成功丢弃槽位 3 全部 5 个物品。"), Inventory->DiscardFromSlot(3, 5));
	TestTrue(TEXT("槽位 3 丢弃清空后应为空槽。"), Inventory->Items[3].IsEmpty());
	TestEqual(TEXT("丢弃槽位 3 后总数量应为 15。"), Inventory->GetTotalCountOfItem(TEXT("Potion_Test")), 15);

	Inventory->RemoveItem(PotionData, 6);
	TestEqual(TEXT("倒序移除 6 个后总数量应为 9。"), Inventory->GetTotalCountOfItem(TEXT("Potion_Test")), 9);
	TestTrue(TEXT("槽位 2 应已被倒序清空。"), Inventory->Items[2].IsEmpty());
	TestEqual(TEXT("槽位 1 应剩余 4 个。"), Inventory->Items[1].Count, 4);
	TestEqual(TEXT("槽位 0 应保持 5 个不受影响。"), Inventory->Items[0].Count, 5);

	// 7. 槽位交换应完整迁移物品与标记。
	Inventory->SwapSlots(0, 3);
	TestTrue(TEXT("交换后槽位 0 应为空。"), Inventory->Items[0].IsEmpty());
	TestEqual(TEXT("交换后槽位 3 应持有原槽位 0 的 5 个物品。"), Inventory->Items[3].Count, 5);
	TestTrue(TEXT("交换后槽位 3 应保留原槽位 0 的标记状态。"), Inventory->Items[3].bMarked);

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FEscapeInventoryReservationDoubleSpendTest,
	"EscapeGame.Inventory.Reservation.PreventsDoubleSpendAndDeductsPreferredSlot",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FEscapeInventoryReservationDoubleSpendTest::RunTest(const FString& Parameters)
{
	FInventoryInteractTestWorldFixture Fixture;
	if (!TestTrue(TEXT("应成功初始化无头测试世界。"), Fixture.Init()))
	{
		return false;
	}

	APawn* TestPawn = Fixture.SpawnTestActor<APawn>();
	UEscapeAbilitySystemComponent* ASC = nullptr;
	UEscapeAttributeSet* Attributes = nullptr;
	UInventoryComponent* Inventory = nullptr;
	if (!TestTrue(TEXT("应成功装配测试 Pawn 的 GAS 与背包组件。"),
		SetupPawnWithGASAndInventory(TestPawn, 6, ASC, Attributes, Inventory)))
	{
		return false;
	}

	Attributes->InitMaxHealth(100.0f);
	Attributes->InitHealth(50.0f);

	UItemAction_Healing* HealLogic = NewObject<UItemAction_Healing>(TestPawn, NAME_None, RF_Transient);
	HealLogic->HealAmount = 20.0f;
	HealLogic->bConsumeOnUse = true;
	HealLogic->bStackable = true;
	HealLogic->MaxStackCount = 10;

	const FItemData HealPotion = MakeTestItemData(
		TEXT("Potion_HP"), EItemType::Consumable, TEXT("治疗药水"), TEXT("恢复 20 点生命"), HealLogic);

	// 1. 单瓶药水防双花：第二次并发预留与丢弃必须被拦截。
	TestEqual(TEXT("存入 1 瓶药水应成功。"), Inventory->AddItem(HealPotion, 1), 0);

	FGuid FirstReservation;
	TestTrue(TEXT("首次预留单瓶药水应成功。"), Inventory->ReserveItemForAsyncUse(0, FirstReservation));
	TestTrue(TEXT("预留编号必须有效。"), FirstReservation.IsValid());
	TestEqual(TEXT("预留期间总数量仍为 1。"), Inventory->GetTotalCountOfItem(TEXT("Potion_HP")), 1);
	TestEqual(TEXT("预留期间未预留可用数量应为 0。"), Inventory->GetUnreservedCountOfItem(TEXT("Potion_HP")), 0);
	TestEqual(TEXT("预留期间可丢弃数量应为 0。"), Inventory->GetDiscardableCount(0), 0);

	FGuid DuplicateReservation;
	TestFalse(TEXT("单瓶药水已被预留时禁止第二次预留（防双花）。"),
		Inventory->ReserveItemForAsyncUse(0, DuplicateReservation));
	TestFalse(TEXT("单瓶药水已被预留时禁止丢弃。"), Inventory->DiscardFromSlot(0, 1));

	// 2. 提交预留：扣减库存、落地治疗效果，且同一预留不可重复提交。
	TestTrue(TEXT("首次提交预留应成功。"), Inventory->CommitConsumableUse(FirstReservation));
	TestTrue(TEXT("提交后槽位 0 应清空。"), Inventory->Items[0].IsEmpty());
	TestEqual(TEXT("提交后总数量应归零。"), Inventory->GetTotalCountOfItem(TEXT("Potion_HP")), 0);
	TestEqual(TEXT("提交后生命值应从 50 恢复至 70。"), Attributes->GetHealth(), 70.0f);
	TestFalse(TEXT("同一预留编号不得重复提交。"), Inventory->CommitConsumableUse(FirstReservation));
	TestEqual(TEXT("重复提交不得再次回复生命。"), Attributes->GetHealth(), 70.0f);

	// 3. 源槽位优先扣减：槽位 0 与槽位 4 各有 1 瓶，从槽位 0 发起预留提交时必须优先扣除槽位 0。
	Inventory->AddItem(HealPotion, 2);
	TestEqual(TEXT("拆分 1 瓶到槽位 1 应成功。"), Inventory->SplitStack(0, 1), 1);
	Inventory->SwapSlots(1, 4);
	TestEqual(TEXT("槽位 0 应有 1 瓶。"), Inventory->Items[0].Count, 1);
	TestEqual(TEXT("槽位 4 应有 1 瓶。"), Inventory->Items[4].Count, 1);

	FGuid PreferredSlotReservation;
	TestTrue(TEXT("从槽位 0 发起预留应成功。"), Inventory->ReserveItemForAsyncUse(0, PreferredSlotReservation));
	TestTrue(TEXT("提交槽位 0 预留应成功。"), Inventory->CommitConsumableUse(PreferredSlotReservation));
	TestTrue(TEXT("提交应优先扣空源槽位 0。"), Inventory->Items[0].IsEmpty());
	TestEqual(TEXT("非源槽位 4 的堆叠应完好保留。"), Inventory->Items[4].Count, 1);
	TestEqual(TEXT("生命值应恢复至 90。"), Attributes->GetHealth(), 90.0f);

	// 4. 源槽位在动作期间被移走时应回退到同 ItemID 槽位扣减。
	Inventory->AddItem(HealPotion, 1); // 槽位 4 合并到 2，再拆回槽位 0
	Inventory->SplitStack(4, 1);       // 槽位 0 = 1, 槽位 4 = 1
	FGuid MovedSlotReservation;
	TestTrue(TEXT("再次从槽位 0 预留应成功。"), Inventory->ReserveItemForAsyncUse(0, MovedSlotReservation));
	Inventory->SwapSlots(0, 2);        // 源槽位 0 变空，槽位 2 = 1，槽位 4 = 1
	TestTrue(TEXT("源槽位被移走后提交应倒序回退扣减同 ItemID 槽位。"),
		Inventory->CommitConsumableUse(MovedSlotReservation));
	TestEqual(TEXT("回退扣减后总数量应剩余 1。"), Inventory->GetTotalCountOfItem(TEXT("Potion_HP")), 1);
	TestTrue(TEXT("倒序回退应优先扣空槽位 4。"), Inventory->Items[4].IsEmpty());
	TestEqual(TEXT("槽位 2 应仍保留 1 瓶。"), Inventory->Items[2].Count, 1);
	TestEqual(TEXT("生命值应恢复并钳制至 100。"), Attributes->GetHealth(), 100.0f);

	// 5. 实物异常缺失门禁：若背包实物已不存在，提交必须失败且不得白嫖药效。
	Attributes->InitHealth(60.0f);
	FGuid GhostReservation;
	TestTrue(TEXT("对槽位 2 创建预留应成功。"), Inventory->ReserveItemForAsyncUse(2, GhostReservation));
	Inventory->Items[2] = FItemStack();
	TestFalse(TEXT("实物数量不足时提交必须返回 false。"), Inventory->CommitConsumableUse(GhostReservation));
	TestEqual(TEXT("提交中止时绝不能应用治疗效果。"), Attributes->GetHealth(), 60.0f);
	TestEqual(TEXT("提交中止后预留计数应清理归零。"), Inventory->GetUnreservedCountOfItem(TEXT("Potion_HP")), 0);

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FEscapeInventoryReservationCancelTest,
	"EscapeGame.Inventory.Reservation.CancelRestoresAvailableCountWithoutConsumption",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FEscapeInventoryReservationCancelTest::RunTest(const FString& Parameters)
{
	FInventoryInteractTestWorldFixture Fixture;
	if (!TestTrue(TEXT("应成功初始化无头测试世界。"), Fixture.Init()))
	{
		return false;
	}

	APawn* TestPawn = Fixture.SpawnTestActor<APawn>();
	UEscapeAbilitySystemComponent* ASC = nullptr;
	UEscapeAttributeSet* Attributes = nullptr;
	UInventoryComponent* Inventory = nullptr;
	if (!TestTrue(TEXT("应成功装配测试 Pawn 的 GAS 与背包组件。"),
		SetupPawnWithGASAndInventory(TestPawn, 4, ASC, Attributes, Inventory)))
	{
		return false;
	}

	Attributes->InitMaxHealth(100.0f);
	Attributes->InitHealth(40.0f);

	UItemAction_Healing* HealLogic = NewObject<UItemAction_Healing>(TestPawn, NAME_None, RF_Transient);
	HealLogic->HealAmount = 25.0f;
	const FItemData HealPotion = MakeTestItemData(
		TEXT("Potion_Cancel"), EItemType::Consumable, TEXT("取消测试药水"), TEXT("恢复 25 生命"), HealLogic);
	Inventory->AddItem(HealPotion, 1);

	FGuid ReservationId;
	TestTrue(TEXT("预留单瓶药水应成功。"), Inventory->ReserveItemForAsyncUse(0, ReservationId));
	TestEqual(TEXT("预留后未预留可用数量应为 0。"), Inventory->GetUnreservedCountOfItem(TEXT("Potion_Cancel")), 0);
	TestEqual(TEXT("预留后可丢弃数量应为 0。"), Inventory->GetDiscardableCount(0), 0);

	// 模拟动作在 Notify 前被打断：取消预留必须恢复可用数量且不消耗物品、不触发效果。
	Inventory->CancelConsumableUse(ReservationId);
	TestEqual(TEXT("取消后总数量仍应为 1。"), Inventory->GetTotalCountOfItem(TEXT("Potion_Cancel")), 1);
	TestEqual(TEXT("取消后未预留可用数量应恢复为 1。"), Inventory->GetUnreservedCountOfItem(TEXT("Potion_Cancel")), 1);
	TestEqual(TEXT("取消后可丢弃数量应恢复为 1。"), Inventory->GetDiscardableCount(0), 1);
	TestEqual(TEXT("取消预留不应触发任何治疗效果。"), Attributes->GetHealth(), 40.0f);
	TestFalse(TEXT("已取消的预留编号不得再被提交。"), Inventory->CommitConsumableUse(ReservationId));

	// 取消后应可重新预留，且重复取消具备幂等性。
	FGuid SecondReservationId;
	TestTrue(TEXT("取消后应允许再次预留同一药水。"), Inventory->ReserveItemForAsyncUse(0, SecondReservationId));
	Inventory->CancelConsumableUse(SecondReservationId);
	Inventory->CancelConsumableUse(SecondReservationId);
	TestEqual(TEXT("重复取消后未预留可用数量仍应稳定为 1。"), Inventory->GetUnreservedCountOfItem(TEXT("Potion_Cancel")), 1);

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FEscapeInventoryItemActionsCanUseTest,
	"EscapeGame.Inventory.ItemActions.CanUseGatesFullHealthAndStamina",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FEscapeInventoryItemActionsCanUseTest::RunTest(const FString& Parameters)
{
	FInventoryInteractTestWorldFixture Fixture;
	if (!TestTrue(TEXT("应成功初始化无头测试世界。"), Fixture.Init()))
	{
		return false;
	}

	APawn* TestPawn = Fixture.SpawnTestActor<APawn>();
	UEscapeAbilitySystemComponent* ASC = nullptr;
	UEscapeAttributeSet* Attributes = nullptr;
	UInventoryComponent* Inventory = nullptr;
	if (!TestTrue(TEXT("应成功装配测试 Pawn 的 GAS 与背包组件。"),
		SetupPawnWithGASAndInventory(TestPawn, 4, ASC, Attributes, Inventory)))
	{
		return false;
	}

	USprintComponent* SprintComp = NewObject<USprintComponent>(TestPawn, NAME_None, RF_Transient);
	TestPawn->AddOwnedComponent(SprintComp);
	SprintComp->RegisterComponent();

	Attributes->InitMaxHealth(100.0f);
	Attributes->InitHealth(100.0f);
	Attributes->InitMaxStamina(100.0f);
	Attributes->InitStamina(100.0f);

	// 1. 治疗道具：满血拦截，掉血放行，非正恢复量拦截。
	UItemAction_Healing* HealingAction = NewObject<UItemAction_Healing>(TestPawn, NAME_None, RF_Transient);
	HealingAction->HealAmount = 25.0f;
	TestFalse(TEXT("满血时 Healing::CanUse 必须返回 false。"), HealingAction->CanUse(TestPawn));
	Attributes->InitHealth(60.0f);
	TestTrue(TEXT("掉血时 Healing::CanUse 应返回 true。"), HealingAction->CanUse(TestPawn));
	HealingAction->HealAmount = 0.0f;
	TestFalse(TEXT("恢复量非正时 Healing::CanUse 必须返回 false。"), HealingAction->CanUse(TestPawn));
	TestFalse(TEXT("空目标时 Healing::CanUse 必须返回 false。"), HealingAction->CanUse(nullptr));

	// 2. 恢复耐力道具：满耐力拦截，亏耐力放行并正确恢复耐力。
	UItemAction_RestoreStamina* RestoreStaminaAction = NewObject<UItemAction_RestoreStamina>(TestPawn, NAME_None, RF_Transient);
	RestoreStaminaAction->StaminaHealing = 25.0f;
	TestFalse(TEXT("满耐力时 RestoreStamina::CanUse 必须返回 false。"), RestoreStaminaAction->CanUse(TestPawn));
	Attributes->InitStamina(50.0f);
	TestTrue(TEXT("耐力未满时 RestoreStamina::CanUse 应返回 true。"), RestoreStaminaAction->CanUse(TestPawn));
	TestTrue(TEXT("RestoreStamina::OnUse 应成功应用耐力恢复。"), RestoreStaminaAction->OnUse(TestPawn));
	TestEqual(TEXT("耐力应从 50 恢复至 75。"), Attributes->GetStamina(), 75.0f);
	RestoreStaminaAction->StaminaHealing = 0.0f;
	TestFalse(TEXT("耐力恢复量非正时 RestoreStamina::CanUse 必须返回 false。"), RestoreStaminaAction->CanUse(TestPawn));

	// 3. 提升耐力上限道具：校验 ASC 与正增量。
	UItemAction_EnhanceStamina* EnhanceStaminaAction = NewObject<UItemAction_EnhanceStamina>(TestPawn, NAME_None, RF_Transient);
	EnhanceStaminaAction->StaminaBoostAmount = 20.0f;
	TestTrue(TEXT("具备有效 ASC 且增量为正时 EnhanceStamina::CanUse 应返回 true。"), EnhanceStaminaAction->CanUse(TestPawn));
	TestTrue(TEXT("EnhanceStamina::OnUse 应提升最大耐力。"), EnhanceStaminaAction->OnUse(TestPawn));
	TestEqual(TEXT("最大耐力应从 100 提升至 120。"), Attributes->GetMaxStamina(), 120.0f);
	EnhanceStaminaAction->StaminaBoostAmount = 0.0f;
	TestFalse(TEXT("增量非正时 EnhanceStamina::CanUse 必须返回 false。"), EnhanceStaminaAction->CanUse(TestPawn));

	// 4. 加速增益道具：校验 ASC + SprintComponent，且 ApplyCommittedEffect 直接应用速度倍率。
	UItemAction_Boosting* BoostingAction = NewObject<UItemAction_Boosting>(TestPawn, NAME_None, RF_Transient);
	BoostingAction->SpeedMultiplier = 1.5f;
	BoostingAction->Duration = 10.0f;
	TestTrue(TEXT("具备 ASC 与 SprintComponent 的 Pawn 应通过 Boosting::CanUse。"), BoostingAction->CanUse(TestPawn));
	TestTrue(TEXT("Boosting::ApplyCommittedEffect 应直接落地速度倍率而不重拉蒙太奇。"),
		BoostingAction->ApplyCommittedEffect(TestPawn));
	TestEqual(TEXT("SprintComponent 当前速度倍率应更新为 1.5。"), SprintComp->CurrentBuffMultiplier, 1.5f);

	AActor* BareActor = Fixture.SpawnTestActor<AActor>();
	TestFalse(TEXT("缺少 ASC 与 SprintComponent 的对象不得通过 Boosting::CanUse。"),
		BoostingAction->CanUse(BareActor));

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FEscapeInventoryFilterModelTest,
	"EscapeGame.Inventory.FilterModel.MatchesCategoriesSearchAndSortDeterministically",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FEscapeInventoryFilterModelTest::RunTest(const FString& Parameters)
{
	TArray<FItemStack> Items;
	Items.SetNum(6);

	Items[0].ItemData = MakeTestItemData(TEXT("Sword_Iron"), EItemType::Weapon, TEXT("铁剑"), TEXT("基础近战武器"));
	Items[0].Count = 1;
	Items[0].bMarked = false;

	// 槽位 1 故意留空以验证原槽位与排序视图对空槽的差异化保留规则。
	Items[1] = FItemStack();

	Items[2].ItemData = MakeTestItemData(TEXT("Potion_HP"), EItemType::Consumable, TEXT("治疗药水"), TEXT("恢复生命值"));
	Items[2].Count = 5;
	Items[2].bMarked = true;

	Items[3].ItemData = MakeTestItemData(TEXT("Key_Cell"), EItemType::Key, TEXT("牢房钥匙"), TEXT("用于开启生锈铁门"));
	Items[3].Count = 1;
	Items[3].bMarked = true;

	Items[4].ItemData = MakeTestItemData(TEXT("Herb_Wind"), EItemType::BuffItem, TEXT("疾风草"), TEXT("短时间内提升移速"));
	Items[4].Count = 3;
	Items[4].bMarked = false;

	Items[5].ItemData = MakeTestItemData(TEXT("Torch_01"), EItemType::Tool, TEXT("火把"), TEXT("照亮昏暗走廊"));
	Items[5].Count = 2;
	Items[5].bMarked = false;

	FInventoryFilterState Filter;
	TArray<int32> Visible;
	int32 UsedCount = 0;

	// 1. 默认未筛选原槽位视图：保留空槽 1，已用格数 5。
	TestFalse(TEXT("默认状态下 IsFiltered 应为 false。"), Filter.IsFiltered());
	Filter.BuildVisibleSlotIndices(Items, Visible, UsedCount);
	TestEqual(TEXT("实际已用格数应为 5。"), UsedCount, 5);
	TestEqual(TEXT("原槽位未筛选视图应包含全部 6 个槽位。"), Visible, TArray<int32>({0, 1, 2, 3, 4, 5}));

	// 2. 分类页签筛选：0 装备 / 1 消耗品与增益 / 2 工具 / 3 钥匙与任务。
	Filter.ActiveCategory = 0;
	TestTrue(TEXT("激活分类 0 时 IsFiltered 应为 true。"), Filter.IsFiltered());
	Filter.BuildVisibleSlotIndices(Items, Visible, UsedCount);
	TestEqual(TEXT("装备分类应仅命中槽位 0。"), Visible, TArray<int32>({0}));

	Filter.ActiveCategory = 1;
	Filter.BuildVisibleSlotIndices(Items, Visible, UsedCount);
	TestEqual(TEXT("消耗品与增益分类应命中槽位 2 与 4。"), Visible, TArray<int32>({2, 4}));

	Filter.ActiveCategory = 2;
	Filter.BuildVisibleSlotIndices(Items, Visible, UsedCount);
	TestEqual(TEXT("工具分类应命中槽位 5。"), Visible, TArray<int32>({5}));

	Filter.ActiveCategory = 3;
	Filter.BuildVisibleSlotIndices(Items, Visible, UsedCount);
	TestEqual(TEXT("钥匙/任务分类应命中槽位 3。"), Visible, TArray<int32>({3}));

	// 3. 搜索关键字匹配描述与 ItemID。
	Filter.Reset();
	Filter.SearchQuery = TEXT("生命");
	Filter.BuildVisibleSlotIndices(Items, Visible, UsedCount);
	TestEqual(TEXT("描述搜索应命中治疗药水（槽位 2）。"), Visible, TArray<int32>({2}));

	Filter.SearchQuery = TEXT("Key_Cell");
	Filter.BuildVisibleSlotIndices(Items, Visible, UsedCount);
	TestEqual(TEXT("ItemID 搜索应命中牢房钥匙（槽位 3）。"), Visible, TArray<int32>({3}));

	// 4. 数量与标记筛选。
	Filter.Reset();
	Filter.QuantityFilter = EInventoryQuantityFilter::SingleOnly;
	Filter.BuildVisibleSlotIndices(Items, Visible, UsedCount);
	TestEqual(TEXT("单件筛选应命中槽位 0 与 3。"), Visible, TArray<int32>({0, 3}));

	Filter.QuantityFilter = EInventoryQuantityFilter::StackedOnly;
	Filter.BuildVisibleSlotIndices(Items, Visible, UsedCount);
	TestEqual(TEXT("堆叠筛选应命中槽位 2、4、5。"), Visible, TArray<int32>({2, 4, 5}));

	Filter.Reset();
	Filter.MarkFilter = EInventoryMarkFilter::MarkedOnly;
	Filter.BuildVisibleSlotIndices(Items, Visible, UsedCount);
	TestEqual(TEXT("已标记筛选应命中槽位 2 与 3。"), Visible, TArray<int32>({2, 3}));

	Filter.MarkFilter = EInventoryMarkFilter::UnmarkedOnly;
	Filter.BuildVisibleSlotIndices(Items, Visible, UsedCount);
	TestEqual(TEXT("未标记筛选应命中槽位 0、4、5。"), Visible, TArray<int32>({0, 4, 5}));

	// 5. 确定性排序：按类型升序与按数量降序，未筛选时将空槽 1 追加至末尾。
	Filter.Reset();
	Filter.SortMode = EInventorySortMode::ByType;
	Filter.BuildVisibleSlotIndices(Items, Visible, UsedCount);
	// EItemType 顺序：Key(3) < Tool(5) < Consumable(2) < BuffItem(4) < Weapon(0)，末尾追加空槽 1。
	TestEqual(TEXT("按类型排序应严格遵循 EItemType 顺序并把空槽放在末尾。"),
		Visible, TArray<int32>({3, 5, 2, 4, 0, 1}));

	Filter.SortMode = EInventorySortMode::ByQuantityDesc;
	Filter.BuildVisibleSlotIndices(Items, Visible, UsedCount);
	if (TestEqual(TEXT("按数量降序未筛选视图应包含 6 个槽位。"), Visible.Num(), 6))
	{
		TestEqual(TEXT("按数量降序第一项应为 5 件的槽位 2。"), Visible[0], 2);
		TestEqual(TEXT("按数量降序第二项应为 3 件的槽位 4。"), Visible[1], 4);
		TestEqual(TEXT("按数量降序第三项应为 2 件的槽位 5。"), Visible[2], 5);
		TestEqual(TEXT("按数量降序末尾应追加空槽 1。"), Visible.Last(), 1);
	}

	Filter.Reset();
	TestFalse(TEXT("Reset 后 IsFiltered 应回到 false。"), Filter.IsFiltered());
	TestEqual(TEXT("Reset 后 SortMode 应回到 SlotOrder。"), Filter.SortMode, EInventorySortMode::SlotOrder);

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FEscapeInteractionWorldActorsTest,
	"EscapeGame.Interaction.WorldActors.DoorSingleKeyConsumeAndCandidatePriority",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FEscapeInteractionWorldActorsTest::RunTest(const FString& Parameters)
{
	FInventoryInteractTestWorldFixture Fixture;
	if (!TestTrue(TEXT("应成功初始化无头测试世界。"), Fixture.Init()))
	{
		return false;
	}

	APawn* TestPawn = Fixture.SpawnTestActor<APawn>();
	if (!TestNotNull(TEXT("应成功生成测试 Pawn。"), TestPawn))
	{
		return false;
	}
	EnsureTestActorRootAndTransform(TestPawn, FVector::ZeroVector, FRotator::ZeroRotator);

	UInventoryComponent* Inventory = NewObject<UInventoryComponent>(TestPawn, NAME_None, RF_Transient);
	Inventory->InventoryCapacity = 10;
	TestPawn->AddOwnedComponent(Inventory);
	Inventory->RegisterComponent();
	Inventory->Items.SetNum(Inventory->InventoryCapacity);

	UInteractComponent* InteractComp = NewObject<UInteractComponent>(TestPawn, NAME_None, RF_Transient);
	InteractComp->InteractRadius = 150.0f;
	TestPawn->AddOwnedComponent(InteractComp);
	InteractComp->RegisterComponent();

	// 1. 验证 AInteractDoor 钥匙校验、单次扣减与已开门拦截（修复重复扣钥匙 Bug）。
	AInteractDoor* LockedDoor = Fixture.SpawnTestActor<AInteractDoor>();
	if (!TestNotNull(TEXT("应成功生成测试门。"), LockedDoor))
	{
		return false;
	}
	EnsureTestActorRootAndTransform(LockedDoor, FVector(80.0f, 0.0f, 0.0f));
	LockedDoor->RequireKeyID = MakeTestItemData(TEXT("Key_Iron"), EItemType::Key, TEXT("铁钥匙"), TEXT("开启铁门"));
	LockedDoor->bConsumeKey = true;
	LockedDoor->bIsInteractable = true;
	LockedDoor->bIsOpen = false;

	TestTrue(TEXT("未打开且允许交互的门应通过 CanInteract。"),
		IInteractableInterface::Execute_CanInteract(LockedDoor, TestPawn));
	TestFalse(TEXT("可交互门应返回非空提示文本。"),
		IInteractableInterface::Execute_GetInteractText(LockedDoor, TestPawn).IsEmpty());
	TestFalse(TEXT("缺少钥匙时开门必须失败。"),
		IInteractableInterface::Execute_Interact(LockedDoor, TestPawn));
	TestFalse(TEXT("缺少钥匙时门应保持关闭。"), LockedDoor->bIsOpen);

	Inventory->AddItem(LockedDoor->RequireKeyID, 2);
	TestTrue(TEXT("持有钥匙时首次开门应成功。"),
		IInteractableInterface::Execute_Interact(LockedDoor, TestPawn));
	TestTrue(TEXT("首次开门成功后 bIsOpen 应置为 true。"), LockedDoor->bIsOpen);
	TestEqual(TEXT("首次开门应只消耗 1 把钥匙，剩余 1 把。"),
		Inventory->GetTotalCountOfItem(TEXT("Key_Iron")), 1);
	TestFalse(TEXT("门已打开后 CanInteract 必须返回 false。"),
		IInteractableInterface::Execute_CanInteract(LockedDoor, TestPawn));
	TestTrue(TEXT("门已打开后 GetInteractText 必须返回空文本。"),
		IInteractableInterface::Execute_GetInteractText(LockedDoor, TestPawn).IsEmpty());
	TestFalse(TEXT("对已打开的门二次交互必须被拦截并返回 false。"),
		IInteractableInterface::Execute_Interact(LockedDoor, TestPawn));
	TestEqual(TEXT("二次交互不得重复消耗钥匙，仍应剩余 1 把。"),
		Inventory->GetTotalCountOfItem(TEXT("Key_Iron")), 1);

	// 2. 验证 APickupData 统一 IInteractableInterface 协议与 ECC_Visibility 碰撞通道修复。
	UDataTable* ItemTable = NewObject<UDataTable>(TestPawn, NAME_None, RF_Transient);
	ItemTable->RowStruct = FItemData::StaticStruct();
	const FItemData NearItemData = MakeTestItemData(TEXT("Item_Near"), EItemType::Tool, TEXT("近处火把"), TEXT("近距离拾取物"));
	const FItemData FarItemData = MakeTestItemData(TEXT("Item_Far"), EItemType::Tool, TEXT("远处火把"), TEXT("远距离拾取物"));
	ItemTable->AddRow(TEXT("Item_Near"), NearItemData);
	ItemTable->AddRow(TEXT("Item_Far"), FarItemData);

	APickupData* PickupInvalid = Fixture.SpawnTestActor<APickupData>(FTransform(FRotator::ZeroRotator, FVector(20.0f, 0.0f, 0.0f)));
	APickupData* PickupNear = Fixture.SpawnTestActor<APickupData>(FTransform(FRotator::ZeroRotator, FVector(60.0f, 0.0f, 0.0f)));
	APickupData* PickupFar = Fixture.SpawnTestActor<APickupData>(FTransform(FRotator::ZeroRotator, FVector(120.0f, 0.0f, 0.0f)));
	if (!TestNotNull(TEXT("应成功生成无效测试拾取物。"), PickupInvalid) ||
		!TestNotNull(TEXT("应成功生成近处测试拾取物。"), PickupNear) ||
		!TestNotNull(TEXT("应成功生成远处测试拾取物。"), PickupFar))
	{
		return false;
	}

	PickupNear->ConfigurePickup(ItemTable, TEXT("Item_Near"), 1);
	PickupFar->ConfigurePickup(ItemTable, TEXT("Item_Far"), 1);

	USphereComponent* NearSphere = PickupNear->GetPickupSphere();
	if (TestNotNull(TEXT("PickupData 必须拥有球形碰撞组件。"), NearSphere))
	{
		TestEqual(TEXT("PickupData 球体必须忽略 ECC_Visibility，避免阻挡镜头与锁定视线。"),
			NearSphere->GetCollisionResponseToChannel(ECC_Visibility), ECR_Ignore);
		TestEqual(TEXT("PickupData 球体应对 ECC_WorldDynamic 响应 Block 供球扫命中。"),
			NearSphere->GetCollisionResponseToChannel(ECC_WorldDynamic), ECR_Block);
		TestEqual(TEXT("PickupData 球体应对 ECC_Pawn 响应 Overlap。"),
			NearSphere->GetCollisionResponseToChannel(ECC_Pawn), ECR_Overlap);
	}

	TestTrue(TEXT("APickupData 必须实现统一 IInteractableInterface。"),
		PickupNear->Implements<UInteractableInterface>());
	TestTrue(TEXT("APickupData 应保留兼容 IPickupInterface。"),
		PickupNear->Implements<UPickupInterface>());
	TestFalse(TEXT("未配置数据的拾取物不得通过 CanInteract。"),
		IInteractableInterface::Execute_CanInteract(PickupInvalid, TestPawn));
	TestTrue(TEXT("配置完整的拾取物应对持有背包的 Pawn 通过 CanInteract。"),
		IInteractableInterface::Execute_CanInteract(PickupNear, TestPawn));
	TestFalse(TEXT("可拾取对象应生成非空本地化提示文本。"),
		IInteractableInterface::Execute_GetInteractText(PickupNear, TestPawn).IsEmpty());

	// 3. 验证 UInteractComponent 候选过滤与排序优先级（距离平方升序，等距时朝向点积降序）。
	AInteractDoor* DoorFront = Fixture.SpawnTestActor<AInteractDoor>();
	AInteractDoor* DoorBehind = Fixture.SpawnTestActor<AInteractDoor>();
	AInteractDoor* DoorFar = Fixture.SpawnTestActor<AInteractDoor>();
	EnsureTestActorRootAndTransform(DoorFront, FVector(80.0f, 0.0f, 0.0f));
	EnsureTestActorRootAndTransform(DoorBehind, FVector(-80.0f, 0.0f, 0.0f));
	EnsureTestActorRootAndTransform(DoorFar, FVector(120.0f, 0.0f, 0.0f));

	TestFalse(TEXT("已打开门应被 IsCandidateInteractable 过滤。"),
		UInteractComponent::IsCandidateInteractable(LockedDoor, TestPawn));
	TestFalse(TEXT("无效拾取物应被 IsCandidateInteractable 过滤。"),
		UInteractComponent::IsCandidateInteractable(PickupInvalid, TestPawn));
	TestTrue(TEXT("有效拾取物应通过 IsCandidateInteractable。"),
		UInteractComponent::IsCandidateInteractable(PickupNear, TestPawn));

	TArray<AActor*> SortCandidates = {DoorFar, DoorBehind, DoorFront};
	UInteractComponent::SortInteractableCandidates(FVector::ZeroVector, FVector::ForwardVector, SortCandidates);
	if (TestEqual(TEXT("排序后候选数量应保持为 3。"), SortCandidates.Num(), 3))
	{
		TestEqual(TEXT("等距时正前方目标应排第一。"), SortCandidates[0], static_cast<AActor*>(DoorFront));
		TestEqual(TEXT("等距时背后目标应排第二。"), SortCandidates[1], static_cast<AActor*>(DoorBehind));
		TestEqual(TEXT("更远目标应排最后。"), SortCandidates[2], static_cast<AActor*>(DoorFar));
	}

	// 4. 验证世界球扫 FindBestInteractableActor 与 TryInteract 真实消费返回值。
	PickupInvalid->GetPickupSphere()->UpdateOverlaps();
	PickupNear->GetPickupSphere()->UpdateOverlaps();
	PickupFar->GetPickupSphere()->UpdateOverlaps();

	TestEqual(TEXT("FindBestInteractableActor 应跳过不可交互的近处对象，命中有效近处拾取物。"),
		InteractComp->FindBestInteractableActor(), static_cast<AActor*>(PickupNear));
	TestTrue(TEXT("首次 TryInteract 应成功拾取近处物品并返回 true。"), InteractComp->TryInteract());
	TestEqual(TEXT("首次 TryInteract 后背包应获得近处物品。"), Inventory->GetTotalCountOfItem(TEXT("Item_Near")), 1);
	TestEqual(TEXT("首次 TryInteract 不应同时拾取远处物品。"), Inventory->GetTotalCountOfItem(TEXT("Item_Far")), 0);

	TestEqual(TEXT("近处物品被拾取销毁后，FindBestInteractableActor 应切换为远处拾取物。"),
		InteractComp->FindBestInteractableActor(), static_cast<AActor*>(PickupFar));
	TestTrue(TEXT("第二次 TryInteract 应成功拾取远处物品并返回 true。"), InteractComp->TryInteract());
	TestEqual(TEXT("第二次 TryInteract 后背包应获得远处物品。"), Inventory->GetTotalCountOfItem(TEXT("Item_Far")), 1);

	TestNull(TEXT("所有有效拾取物消耗后，FindBestInteractableActor 应返回 nullptr。"),
		InteractComp->FindBestInteractableActor());
	TestFalse(TEXT("没有有效交互候选时，TryInteract 必须返回 false。"), InteractComp->TryInteract());

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FEscapeInventoryBuffItemAsyncReservationTest,
	"EscapeGame.Inventory.Reservation.BuffItemAsyncReserveCommitAndCancelRollback",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter
)

bool FEscapeInventoryBuffItemAsyncReservationTest::RunTest(const FString& Parameters)
{
	FInventoryInteractTestWorldFixture Fixture;
	if (!TestTrue(TEXT("应成功创建独立测试世界。"), Fixture.Init()))
	{
		return false;
	}

	APawn* TestPawn = Fixture.SpawnTestActor<APawn>();
	if (!TestNotNull(TEXT("应成功生成测试 Pawn。"), TestPawn))
	{
		return false;
	}

	UEscapeAbilitySystemComponent* ASC = NewObject<UEscapeAbilitySystemComponent>(TestPawn);
	USprintComponent* SprintComp = NewObject<USprintComponent>(TestPawn);
	UInventoryComponent* Inventory = NewObject<UInventoryComponent>(TestPawn);
	ASC->RegisterComponent();
	SprintComp->RegisterComponent();
	Inventory->RegisterComponent();
	ASC->InitializeAbilityActorInfo(TestPawn, TestPawn);
	Inventory->Items.SetNum(Inventory->InventoryCapacity);

	UItemAction_Boosting* BoostLogic = NewObject<UItemAction_Boosting>(TestPawn);
	BoostLogic->bConsumeOnUse = true;
	BoostLogic->bStackable = true;
	BoostLogic->MaxStackCount = 10;
	BoostLogic->SpeedMultiplier = 1.6f;
	BoostLogic->Duration = 10.0f;

	const FItemData BoostData = MakeTestItemData(
		TEXT("Buff_SwiftOil"), EItemType::BuffItem, TEXT("疾风涂油"), TEXT("提升移动速度"), BoostLogic);
	Inventory->Items[0].ItemData = BoostData;
	Inventory->Items[0].Count = 1;
	Inventory->Items[2].ItemData = BoostData;
	Inventory->Items[2].Count = 1;

	// 1. 当未授予 Buff Ability 时直接 UseItem/StartBuffItemUse，应回滚预留且不扣减库存（避免动画未生效先丢道具）。
	TestFalse(TEXT("未授予 Buff Ability 时 StartBuffItemUse 应返回 false 并回滚预留。"),
		Inventory->StartBuffItemUse(0));
	TestEqual(TEXT("失败回滚后未预留数量应保持为 2。"),
		Inventory->GetUnreservedCountOfItem(TEXT("Buff_SwiftOil")), 2);
	TestEqual(TEXT("失败回滚后原槽位数量不得被提前扣减。"), Inventory->Items[0].Count, 1);

	// 2. 预留槽位 0 的 BuffItem，再取消，验证不丢数量。
	FGuid CancelReservationId;
	TestTrue(TEXT("ReserveItemForAsyncUse 应对 BuffItem 槽位 0 创建预留成功。"),
		Inventory->ReserveItemForAsyncUse(0, CancelReservationId));
	TestEqual(TEXT("预留 1 份后未预留数量应减至 1。"),
		Inventory->GetUnreservedCountOfItem(TEXT("Buff_SwiftOil")), 1);
	Inventory->CancelConsumableUse(CancelReservationId);
	TestEqual(TEXT("取消预留后未预留数量应恢复为 2。"),
		Inventory->GetUnreservedCountOfItem(TEXT("Buff_SwiftOil")), 2);

	// 3. 预留槽位 0 后在提交帧 CommitConsumableUse，应优先扣减槽位 0 且通过 ApplyCommittedEffect 触发 ApplyBuff。
	FGuid CommitReservationId;
	TestTrue(TEXT("再次为槽位 0 创建预留应成功。"),
		Inventory->ReserveItemForAsyncUse(0, CommitReservationId));
	TestTrue(TEXT("CommitConsumableUse 应原子提交 BuffItem 扣减并应用效果。"),
		Inventory->CommitConsumableUse(CommitReservationId));
	TestTrue(TEXT("提交后槽位 0 应优先被扣空。"), Inventory->Items[0].IsEmpty());
	TestEqual(TEXT("提交后备用槽位 2 应保持不变。"), Inventory->Items[2].Count, 1);
	TestEqual(TEXT("提交后 BuffItem 总数量应为 1。"),
		Inventory->GetTotalCountOfItem(TEXT("Buff_SwiftOil")), 1);
	TestFalse(TEXT("同一预留编号不得二次提交。"),
		Inventory->CommitConsumableUse(CommitReservationId));

	return true;
}

#endif
