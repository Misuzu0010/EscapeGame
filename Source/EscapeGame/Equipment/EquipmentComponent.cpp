#include "Equipment/EquipmentComponent.h"

#include "AbilitySystemComponent.h"
#include "AbilitySystemInterface.h"
#include "Character/EscapeGameCharacter.h"
#include "Combat/FSM/CombatActionArbiterComponent.h"
#include "Combat/GAS/EscapeGameplayEffectTypes.h"
#include "Combat/WeaponDefinition.h"
#include "Core/EscapeGameplayTags.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture2D.h"
#include "Equipment/EquipmentDefinition.h"
#include "Equipment/EscapeEquipmentSaveGame.h"
#include "GameplayEffect.h"
#include "Inventory/InventoryComponent.h"
#include "Kismet/GameplayStatics.h"

UEquipmentComponent::UEquipmentComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

void UEquipmentComponent::BeginPlay()
{
	Super::BeginPlay();

	bool bLoadedFromSave = false;
	if (bAutoLoadFromSaveSlot)
	{
		bLoadedFromSave = LoadEquipmentFromSlot();
	}

	if (!bLoadedFromSave)
	{
		// 应用蓝图配置的默认防具与饰品（主武器由 AEscapeGameCharacter::BeginPlay 负责并回调同步）。
		for (const TPair<EEquipmentSlot, TObjectPtr<UEquipmentDefinition>>& Pair : DefaultEquipment)
		{
			if (Pair.Key == EEquipmentSlot::None || Pair.Key == EEquipmentSlot::MainWeapon || !IsValid(Pair.Value))
			{
				continue;
			}
			EquipDefinitionDirect(Pair.Value, Pair.Key);
		}
	}

	// 确保若 BeginPlay 顺序晚于主武器装配或早于 ASC 初始化，全部槽位均已与 ASC 对齐。
	ReapplyAllGASModifiers();
}

void UEquipmentComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	TArray<EEquipmentSlot> ActiveSlots;
	ActiveGASStates.GetKeys(ActiveSlots);
	for (EEquipmentSlot Slot : ActiveSlots)
	{
		RemoveSlotGASModifiers(Slot);
	}
	ActiveGASStates.Reset();

	Super::EndPlay(EndPlayReason);
}

bool UEquipmentComponent::CanModifyEquipment() const
{
	const AActor* OwnerActor = GetOwner();
	if (!OwnerActor)
	{
		return false;
	}

	if (const UAbilitySystemComponent* ASC = ResolveOwnerASC())
	{
		if (ASC->HasMatchingGameplayTag(EscapeGameplayTags::Action_State_Dead) ||
			ASC->HasMatchingGameplayTag(EscapeGameplayTags::State_Debuff_Stun) ||
			ASC->HasMatchingGameplayTag(EscapeGameplayTags::State_Debuff_Knockdown) ||
			ASC->HasMatchingGameplayTag(EscapeGameplayTags::State_Debuff_HitBreak) ||
			ASC->HasMatchingGameplayTag(EscapeGameplayTags::State_Debuff_Parried) ||
			ASC->HasMatchingGameplayTag(EscapeGameplayTags::State_Control_HitReact))
		{
			return false;
		}
	}

	if (const UCombatActionArbiterComponent* Arbiter = OwnerActor->FindComponentByClass<UCombatActionArbiterComponent>())
	{
		switch (Arbiter->GetMasterState())
		{
		case EMasterCombatState::Attacking:
		case EMasterCombatState::Dodging:
		case EMasterCombatState::Parrying:
		case EMasterCombatState::UsingItem:
		case EMasterCombatState::Execution:
		case EMasterCombatState::HitReact:
		case EMasterCombatState::KnockDown:
		case EMasterCombatState::Stunned:
		case EMasterCombatState::Dead:
			return false;
		default:
			break;
		}
	}

	return true;
}

EEquipmentSlot UEquipmentComponent::ResolveTargetSlotForItem(const FItemData& ItemData, EEquipmentSlot PreferredSlot) const
{
	if (!ItemData.IsValidItem() || !IsValid(ItemData.ItemLogic))
	{
		return EEquipmentSlot::None;
	}

	if (ItemData.ItemLogic->IsA<UWeaponDefinition>())
	{
		if (PreferredSlot == EEquipmentSlot::None || PreferredSlot == EEquipmentSlot::MainWeapon)
		{
			return EEquipmentSlot::MainWeapon;
		}
		return EEquipmentSlot::None;
	}

	if (const UEquipmentDefinition* EquipmentDef = Cast<UEquipmentDefinition>(ItemData.ItemLogic))
	{
		if (PreferredSlot != EEquipmentSlot::None)
		{
			return EquipmentDef->CanEquipIntoSlot(PreferredSlot) ? PreferredSlot : EEquipmentSlot::None;
		}

		if (EquipmentDef->EquipmentSlot == EEquipmentSlot::None || EquipmentDef->EquipmentSlot == EEquipmentSlot::MainWeapon)
		{
			return EEquipmentSlot::None;
		}

		// 双戒通用装备在未指定槽位时优先填入空戒指槽，两槽皆满时回退替换其默认槽位。
		if (EquipmentDef->bAllowEitherRingSlot && EscapeEquipmentHelpers::IsRingSlot(EquipmentDef->EquipmentSlot))
		{
			if (!IsSlotOccupied(EEquipmentSlot::RingLeft))
			{
				return EEquipmentSlot::RingLeft;
			}
			if (!IsSlotOccupied(EEquipmentSlot::RingRight))
			{
				return EEquipmentSlot::RingRight;
			}
		}

		return EquipmentDef->EquipmentSlot;
	}

	return EEquipmentSlot::None;
}

bool UEquipmentComponent::EquipFromInventorySlot(int32 InventorySlotIndex, EEquipmentSlot PreferredSlot)
{
	if (!CanModifyEquipment())
	{
		UE_LOG(LogEscapeEquipment, Verbose, TEXT("穿戴装备被状态门禁拒绝：Owner=%s 当前处于战斗动作或硬控/死亡状态。"),
			*GetNameSafe(GetOwner()));
		return false;
	}

	UInventoryComponent* Inventory = ResolveOwnerInventory();
	if (!Inventory || !Inventory->Items.IsValidIndex(InventorySlotIndex))
	{
		return false;
	}

	const FItemStack& SourceStack = Inventory->Items[InventorySlotIndex];
	if (SourceStack.IsEmpty())
	{
		return false;
	}

	if (Inventory->GetDiscardableCount(InventorySlotIndex) <= 0)
	{
		UE_LOG(LogEscapeEquipment, Warning, TEXT("穿戴装备失败：背包槽位 %d 的物品 %s 正处于预留锁状态。"),
			InventorySlotIndex, *SourceStack.ItemData.ID.ToString());
		return false;
	}

	const EEquipmentSlot TargetSlot = ResolveTargetSlotForItem(SourceStack.ItemData, PreferredSlot);
	if (TargetSlot == EEquipmentSlot::None)
	{
		UE_LOG(LogEscapeEquipment, Verbose, TEXT("穿戴装备失败：ItemID=%s 不是可装备定义或目标槽位不匹配。"),
			*SourceStack.ItemData.ID.ToString());
		return false;
	}

	const FItemData NewItemData = SourceStack.ItemData;
	const bool bNewMarked = SourceStack.bMarked;
	const int32 RemainingCount = SourceStack.Count - 1;

	const FEquippedItemEntry* ExistingEntryPtr = EquippedItems.Find(TargetSlot);
	const bool bHasExisting = ExistingEntryPtr && ExistingEntryPtr->IsValidEntry();

	// 若源槽位堆叠 > 1 且目标装备槽已有旧装备，必须预先确认背包存在空槽承接旧装备，避免半途丢失。
	int32 FallbackEmptySlot = INDEX_NONE;
	if (bHasExisting && RemainingCount > 0)
	{
		FallbackEmptySlot = Inventory->Items.IndexOfByPredicate([](const FItemStack& Stack)
		{
			return Stack.IsEmpty();
		});
		if (!Inventory->Items.IsValidIndex(FallbackEmptySlot))
		{
			UE_LOG(LogEscapeEquipment, Warning, TEXT("换装失败：背包已满，无法安置被替换的旧装备 Slot=%d。"),
				static_cast<int32>(TargetSlot));
			return false;
		}
	}

	// 主武器穿戴前先让角色完成网格与插槽预检装配，失败时背包与旧装备保持零变更。
	if (TargetSlot == EEquipmentSlot::MainWeapon)
	{
		if (AEscapeGameCharacter* Character = Cast<AEscapeGameCharacter>(GetOwner()))
		{
			UWeaponDefinition* WeaponDef = Cast<UWeaponDefinition>(NewItemData.ItemLogic);
			bSyncingMainWeapon = true;
			const bool bMeshEquipped = Character->EquipWeapon(WeaponDef);
			bSyncingMainWeapon = false;
			if (!bMeshEquipped)
			{
				UE_LOG(LogEscapeEquipment, Warning, TEXT("主武器装备失败：角色未能挂载武器网格 WeaponDef=%s。"),
					*GetNameSafe(WeaponDef));
				return false;
			}
		}
	}

	FEquippedItemEntry ReplacedEntry;
	if (bHasExisting)
	{
		ReplacedEntry = *ExistingEntryPtr;
	}

	// 提交装备槽位状态并刷新常驻 GAS 效果。
	FEquippedItemEntry NewEntry;
	NewEntry.Slot = TargetSlot;
	NewEntry.ItemData = NewItemData;
	NewEntry.bMarked = bNewMarked;
	EquippedItems.Add(TargetSlot, NewEntry);
	ApplySlotGASModifiers(TargetSlot);

	// 原子更新背包：单件装备原位互换，保证满包 30/30 时仍可无损换装。
	if (RemainingCount <= 0)
	{
		if (bHasExisting)
		{
			FItemStack ReturnedStack;
			ReturnedStack.ItemData = ReplacedEntry.ItemData;
			ReturnedStack.Count = 1;
			ReturnedStack.bMarked = ReplacedEntry.bMarked;
			Inventory->Items[InventorySlotIndex] = ReturnedStack;
		}
		else
		{
			Inventory->Items[InventorySlotIndex] = FItemStack();
		}
	}
	else
	{
		Inventory->Items[InventorySlotIndex].Count = RemainingCount;
		if (bHasExisting && Inventory->Items.IsValidIndex(FallbackEmptySlot))
		{
			FItemStack ReturnedStack;
			ReturnedStack.ItemData = ReplacedEntry.ItemData;
			ReturnedStack.Count = 1;
			ReturnedStack.bMarked = ReplacedEntry.bMarked;
			Inventory->Items[FallbackEmptySlot] = ReturnedStack;
		}
	}

	if (Inventory->OnInventoryUpdated.IsBound())
	{
		Inventory->OnInventoryUpdated.Broadcast();
	}
	OnEquipmentChanged.Broadcast(TargetSlot);
	return true;
}

bool UEquipmentComponent::EquipItemDirect(
	const FItemData& InItemData,
	EEquipmentSlot PreferredSlot,
	bool bInMarked,
	FEquippedItemEntry* OutReplacedItem)
{
	if (OutReplacedItem)
	{
		*OutReplacedItem = FEquippedItemEntry();
	}

	const EEquipmentSlot TargetSlot = ResolveTargetSlotForItem(InItemData, PreferredSlot);
	if (TargetSlot == EEquipmentSlot::None)
	{
		return false;
	}

	if (TargetSlot == EEquipmentSlot::MainWeapon && !bSyncingMainWeapon)
	{
		if (AEscapeGameCharacter* Character = Cast<AEscapeGameCharacter>(GetOwner()))
		{
			UWeaponDefinition* WeaponDef = Cast<UWeaponDefinition>(InItemData.ItemLogic);
			bSyncingMainWeapon = true;
			const bool bMeshEquipped = Character->EquipWeapon(WeaponDef);
			bSyncingMainWeapon = false;
			if (!bMeshEquipped)
			{
				return false;
			}
		}
	}

	if (const FEquippedItemEntry* Existing = EquippedItems.Find(TargetSlot))
	{
		if (OutReplacedItem)
		{
			*OutReplacedItem = *Existing;
		}
	}

	FEquippedItemEntry NewEntry;
	NewEntry.Slot = TargetSlot;
	NewEntry.ItemData = InItemData;
	NewEntry.bMarked = bInMarked;
	EquippedItems.Add(TargetSlot, NewEntry);
	ApplySlotGASModifiers(TargetSlot);

	OnEquipmentChanged.Broadcast(TargetSlot);
	return true;
}

bool UEquipmentComponent::EquipDefinitionDirect(UEquipmentDefinition* EquipmentDef, EEquipmentSlot PreferredSlot)
{
	if (!IsValid(EquipmentDef))
	{
		return false;
	}

	const FItemData BuiltData = BuildItemDataFromDefinition(EquipmentDef);
	return EquipItemDirect(BuiltData, PreferredSlot, false, nullptr);
}

bool UEquipmentComponent::UnequipSlotToInventory(EEquipmentSlot Slot)
{
	if (!CanModifyEquipment() || Slot == EEquipmentSlot::None)
	{
		return false;
	}

	const FEquippedItemEntry* ExistingPtr = EquippedItems.Find(Slot);
	if (!ExistingPtr || !ExistingPtr->IsValidEntry())
	{
		return false;
	}

	UInventoryComponent* Inventory = ResolveOwnerInventory();
	if (!Inventory)
	{
		return false;
	}

	// 预先锁定首个空槽，背包已满时拒绝卸下，确保装备不会凭空消失。
	const int32 EmptyIndex = Inventory->Items.IndexOfByPredicate([](const FItemStack& Stack)
	{
		return Stack.IsEmpty();
	});
	if (!Inventory->Items.IsValidIndex(EmptyIndex))
	{
		UE_LOG(LogEscapeEquipment, Warning, TEXT("卸下装备失败：背包已满，无法收回槽位 %d 的装备。"),
			static_cast<int32>(Slot));
		return false;
	}

	FEquippedItemEntry RemovedEntry = *ExistingPtr;

	if (Slot == EEquipmentSlot::MainWeapon && !bSyncingMainWeapon)
	{
		if (AEscapeGameCharacter* Character = Cast<AEscapeGameCharacter>(GetOwner()))
		{
			bSyncingMainWeapon = true;
			Character->UnequipWeapon();
			bSyncingMainWeapon = false;
		}
	}

	RemoveSlotGASModifiers(Slot);
	EquippedItems.Remove(Slot);

	FItemStack ReturnedStack;
	ReturnedStack.ItemData = RemovedEntry.ItemData;
	ReturnedStack.Count = 1;
	ReturnedStack.bMarked = RemovedEntry.bMarked;
	Inventory->Items[EmptyIndex] = ReturnedStack;

	if (Inventory->OnInventoryUpdated.IsBound())
	{
		Inventory->OnInventoryUpdated.Broadcast();
	}
	OnEquipmentChanged.Broadcast(Slot);
	return true;
}

bool UEquipmentComponent::UnequipSlotDirect(EEquipmentSlot Slot, FEquippedItemEntry* OutRemovedItem)
{
	if (OutRemovedItem)
	{
		*OutRemovedItem = FEquippedItemEntry();
	}

	if (Slot == EEquipmentSlot::None)
	{
		return false;
	}

	const FEquippedItemEntry* ExistingPtr = EquippedItems.Find(Slot);
	if (!ExistingPtr || !ExistingPtr->IsValidEntry())
	{
		return false;
	}

	if (OutRemovedItem)
	{
		*OutRemovedItem = *ExistingPtr;
	}

	if (Slot == EEquipmentSlot::MainWeapon && !bSyncingMainWeapon)
	{
		if (AEscapeGameCharacter* Character = Cast<AEscapeGameCharacter>(GetOwner()))
		{
			bSyncingMainWeapon = true;
			Character->UnequipWeapon();
			bSyncingMainWeapon = false;
		}
	}

	RemoveSlotGASModifiers(Slot);
	EquippedItems.Remove(Slot);
	OnEquipmentChanged.Broadcast(Slot);
	return true;
}

bool UEquipmentComponent::UnequipSlot(EEquipmentSlot Slot)
{
	return UnequipSlotDirect(Slot, nullptr);
}

void UEquipmentComponent::ClearAllEquipment()
{
	const bool bHadMainWeapon = IsSlotOccupied(EEquipmentSlot::MainWeapon);

	TArray<EEquipmentSlot> ActiveSlots;
	ActiveGASStates.GetKeys(ActiveSlots);
	for (EEquipmentSlot Slot : ActiveSlots)
	{
		RemoveSlotGASModifiers(Slot);
	}
	ActiveGASStates.Reset();
	EquippedItems.Reset();

	if (bHadMainWeapon && !bSyncingMainWeapon)
	{
		if (AEscapeGameCharacter* Character = Cast<AEscapeGameCharacter>(GetOwner()))
		{
			bSyncingMainWeapon = true;
			Character->UnequipWeapon();
			bSyncingMainWeapon = false;
		}
	}

	OnEquipmentChanged.Broadcast(EEquipmentSlot::None);
}

void UEquipmentComponent::SyncMainWeaponFromCharacter(UWeaponDefinition* WeaponDef)
{
	if (bSyncingMainWeapon)
	{
		return;
	}

	if (!IsValid(WeaponDef))
	{
		if (EquippedItems.Contains(EEquipmentSlot::MainWeapon))
		{
			RemoveSlotGASModifiers(EEquipmentSlot::MainWeapon);
			EquippedItems.Remove(EEquipmentSlot::MainWeapon);
			OnEquipmentChanged.Broadcast(EEquipmentSlot::MainWeapon);
		}
		return;
	}

	// 若主武器已记录同一份定义，仅确保 GAS 加成已施加而不破坏原 FItemData 元数据。
	if (const FEquippedItemEntry* Existing = EquippedItems.Find(EEquipmentSlot::MainWeapon))
	{
		if (Existing->ItemData.ItemLogic == WeaponDef)
		{
			ApplySlotGASModifiers(EEquipmentSlot::MainWeapon);
			return;
		}
	}

	FEquippedItemEntry NewEntry;
	NewEntry.Slot = EEquipmentSlot::MainWeapon;
	NewEntry.ItemData = BuildItemDataFromWeapon(WeaponDef);
	NewEntry.bMarked = false;
	EquippedItems.Add(EEquipmentSlot::MainWeapon, NewEntry);
	ApplySlotGASModifiers(EEquipmentSlot::MainWeapon);
	OnEquipmentChanged.Broadcast(EEquipmentSlot::MainWeapon);
}

void UEquipmentComponent::ReapplyAllGASModifiers()
{
	if (!ResolveOwnerASC())
	{
		return;
	}

	for (const TPair<EEquipmentSlot, FEquippedItemEntry>& Pair : EquippedItems)
	{
		if (Pair.Value.IsValidEntry())
		{
			ApplySlotGASModifiers(Pair.Key);
		}
	}
}

bool UEquipmentComponent::IsSlotOccupied(EEquipmentSlot Slot) const
{
	const FEquippedItemEntry* Entry = EquippedItems.Find(Slot);
	return Entry && Entry->IsValidEntry();
}

bool UEquipmentComponent::GetEquippedEntry(EEquipmentSlot Slot, FEquippedItemEntry& OutEntry) const
{
	if (const FEquippedItemEntry* Entry = EquippedItems.Find(Slot))
	{
		if (Entry->IsValidEntry())
		{
			OutEntry = *Entry;
			return true;
		}
	}

	OutEntry = FEquippedItemEntry();
	return false;
}

UItemDefinition* UEquipmentComponent::GetEquippedDefinition(EEquipmentSlot Slot) const
{
	const FEquippedItemEntry* Entry = EquippedItems.Find(Slot);
	return (Entry && Entry->IsValidEntry()) ? Entry->ItemData.ItemLogic.Get() : nullptr;
}

UEquipmentDefinition* UEquipmentComponent::GetEquippedEquipmentDef(EEquipmentSlot Slot) const
{
	return Cast<UEquipmentDefinition>(GetEquippedDefinition(Slot));
}

FEquipmentStatBonus UEquipmentComponent::GetTotalStatBonus() const
{
	FEquipmentStatBonus Total;
	for (const TPair<EEquipmentSlot, FEquippedItemEntry>& Pair : EquippedItems)
	{
		FEquipmentStatBonus SlotBonus;
		if (Pair.Value.IsValidEntry() && ExtractStatBonus(Pair.Value.ItemData.ItemLogic, SlotBonus))
		{
			Total += SlotBonus;
		}
	}
	return Total;
}

TArray<FEquipmentSaveRecord> UEquipmentComponent::ExportSaveRecords() const
{
	TArray<FEquipmentSaveRecord> Records;
	Records.Reserve(EquippedItems.Num());

	for (EEquipmentSlot Slot : EscapeEquipmentHelpers::GetAllEquipableSlots())
	{
		const FEquippedItemEntry* Entry = EquippedItems.Find(Slot);
		if (!Entry || !Entry->IsValidEntry())
		{
			continue;
		}

		FEquipmentSaveRecord Record;
		Record.Slot = Slot;
		Record.ItemID = Entry->ItemData.ID;
		Record.ItemType = Entry->ItemData.ItemType;
		Record.ItemText = Entry->ItemData.ItemText;
		Record.ItemLogicPath = FSoftObjectPath(Entry->ItemData.ItemLogic.Get());
		Record.IconPath = IsValid(Entry->ItemData.Icon) ? FSoftObjectPath(Entry->ItemData.Icon.Get()) : FSoftObjectPath();
		Record.WorldMeshPath = IsValid(Entry->ItemData.WorldMesh) ? FSoftObjectPath(Entry->ItemData.WorldMesh.Get()) : FSoftObjectPath();
		Record.bMarked = Entry->bMarked;
		Records.Add(MoveTemp(Record));
	}

	return Records;
}

bool UEquipmentComponent::ImportSaveRecords(const TArray<FEquipmentSaveRecord>& Records)
{
	ClearAllEquipment();

	bool bAllValid = true;
	for (const FEquipmentSaveRecord& Record : Records)
	{
		if (Record.Slot == EEquipmentSlot::None || !Record.ItemLogicPath.IsValid())
		{
			bAllValid = false;
			UE_LOG(LogEscapeEquipment, Warning, TEXT("装备读档跳过无效记录：Slot=%d, Path=%s。"),
				static_cast<int32>(Record.Slot), *Record.ItemLogicPath.ToString());
			continue;
		}

		UItemDefinition* LoadedLogic = Cast<UItemDefinition>(Record.ItemLogicPath.TryLoad());
		if (!IsValid(LoadedLogic))
		{
			bAllValid = false;
			UE_LOG(LogEscapeEquipment, Warning, TEXT("装备读档加载定义资产失败：Slot=%d, Path=%s。"),
				static_cast<int32>(Record.Slot), *Record.ItemLogicPath.ToString());
			continue;
		}

		FItemData ReconstructedData;
		ReconstructedData.ID = !Record.ItemID.IsNone() ? Record.ItemID : LoadedLogic->GetFName();
		ReconstructedData.ItemType = Record.ItemType;
		ReconstructedData.ItemText = Record.ItemText;
		ReconstructedData.DefaultCount = 1;
		ReconstructedData.ItemLogic = LoadedLogic;
		if (Record.IconPath.IsValid())
		{
			ReconstructedData.Icon = Cast<UTexture2D>(Record.IconPath.TryLoad());
		}
		if (Record.WorldMeshPath.IsValid())
		{
			ReconstructedData.WorldMesh = Cast<UStaticMesh>(Record.WorldMeshPath.TryLoad());
		}

		if (ResolveTargetSlotForItem(ReconstructedData, Record.Slot) != Record.Slot)
		{
			bAllValid = false;
			UE_LOG(LogEscapeEquipment, Warning, TEXT("装备读档拒绝槽位不匹配记录：Slot=%d, Logic=%s。"),
				static_cast<int32>(Record.Slot), *GetNameSafe(LoadedLogic));
			continue;
		}

		if (!EquipItemDirect(ReconstructedData, Record.Slot, Record.bMarked, nullptr))
		{
			bAllValid = false;
		}
	}

	OnEquipmentChanged.Broadcast(EEquipmentSlot::None);
	return bAllValid;
}

bool UEquipmentComponent::WriteToSaveGame(UEscapeEquipmentSaveGame* SaveGameObj) const
{
	if (!IsValid(SaveGameObj))
	{
		return false;
	}

	SaveGameObj->SaveVersion = 1;
	SaveGameObj->SaveTimestamp = FDateTime::UtcNow();
	SaveGameObj->SavedEquipmentSlots = ExportSaveRecords();
	return true;
}

bool UEquipmentComponent::ReadFromSaveGame(const UEscapeEquipmentSaveGame* SaveGameObj)
{
	if (!IsValid(SaveGameObj))
	{
		return false;
	}

	return ImportSaveRecords(SaveGameObj->SavedEquipmentSlots);
}

bool UEquipmentComponent::SaveEquipmentToSlot(const FString& SlotName, int32 UserIndex) const
{
	FString ResolvedSlotName;
	int32 ResolvedUserIndex = 0;
	ResolveSaveSlotParams(SlotName, UserIndex, ResolvedSlotName, ResolvedUserIndex);
	if (ResolvedSlotName.IsEmpty())
	{
		return false;
	}

	UEscapeEquipmentSaveGame* SaveObj = Cast<UEscapeEquipmentSaveGame>(
		UGameplayStatics::CreateSaveGameObject(UEscapeEquipmentSaveGame::StaticClass()));
	if (!SaveObj || !WriteToSaveGame(SaveObj))
	{
		return false;
	}

	return UGameplayStatics::SaveGameToSlot(SaveObj, ResolvedSlotName, ResolvedUserIndex);
}

bool UEquipmentComponent::LoadEquipmentFromSlot(const FString& SlotName, int32 UserIndex)
{
	FString ResolvedSlotName;
	int32 ResolvedUserIndex = 0;
	ResolveSaveSlotParams(SlotName, UserIndex, ResolvedSlotName, ResolvedUserIndex);
	if (ResolvedSlotName.IsEmpty() || !UGameplayStatics::DoesSaveGameExist(ResolvedSlotName, ResolvedUserIndex))
	{
		return false;
	}

	const UEscapeEquipmentSaveGame* SaveObj = Cast<UEscapeEquipmentSaveGame>(
		UGameplayStatics::LoadGameFromSlot(ResolvedSlotName, ResolvedUserIndex));
	if (!SaveObj)
	{
		return false;
	}

	return ReadFromSaveGame(SaveObj);
}

UAbilitySystemComponent* UEquipmentComponent::ResolveOwnerASC() const
{
	AActor* OwnerActor = GetOwner();
	if (!OwnerActor)
	{
		return nullptr;
	}

	if (const IAbilitySystemInterface* ASI = Cast<IAbilitySystemInterface>(OwnerActor))
	{
		if (UAbilitySystemComponent* ASC = ASI->GetAbilitySystemComponent())
		{
			return ASC;
		}
	}

	return OwnerActor->FindComponentByClass<UAbilitySystemComponent>();
}

UInventoryComponent* UEquipmentComponent::ResolveOwnerInventory() const
{
	AActor* OwnerActor = GetOwner();
	return OwnerActor ? OwnerActor->FindComponentByClass<UInventoryComponent>() : nullptr;
}

void UEquipmentComponent::ApplySlotGASModifiers(EEquipmentSlot Slot)
{
	RemoveSlotGASModifiers(Slot);

	const FEquippedItemEntry* Entry = EquippedItems.Find(Slot);
	if (!Entry || !Entry->IsValidEntry())
	{
		return;
	}

	UAbilitySystemComponent* ASC = ResolveOwnerASC();
	if (!ASC)
	{
		return;
	}

	FSlotAppliedGASState AppliedState;
	UItemDefinition* Definition = Entry->ItemData.ItemLogic.Get();

	FEquipmentStatBonus StatBonus;
	if (ExtractStatBonus(Definition, StatBonus) && StatBonus.HasAnyBonus())
	{
		FGameplayEffectContextHandle Context = ASC->MakeEffectContext();
		Context.AddSourceObject(Definition);
		const FGameplayEffectSpecHandle SpecHandle = ASC->MakeOutgoingSpec(
			UEscapeEquipmentBonusEffect::StaticClass(), 1.0f, Context);
		if (SpecHandle.IsValid() && SpecHandle.Data.IsValid())
		{
			FGameplayEffectSpec* Spec = SpecHandle.Data.Get();
			// 显式写入全部 7 个 SetByCaller 键（未加成项为 0），避免 GAS 评估时输出缺失键告警。
			Spec->SetSetByCallerMagnitude(EscapeGameplayTags::Data_SetByCaller_Equipment_MaxHealth, StatBonus.MaxHealthBonus);
			Spec->SetSetByCallerMagnitude(EscapeGameplayTags::Data_SetByCaller_Equipment_MaxStamina, StatBonus.MaxStaminaBonus);
			Spec->SetSetByCallerMagnitude(EscapeGameplayTags::Data_SetByCaller_Equipment_MaxPosture, StatBonus.MaxPostureBonus);
			Spec->SetSetByCallerMagnitude(EscapeGameplayTags::Data_SetByCaller_Equipment_AttackPower, StatBonus.AttackPowerBonus);
			Spec->SetSetByCallerMagnitude(EscapeGameplayTags::Data_SetByCaller_Equipment_Defense, StatBonus.DefenseBonus);
			Spec->SetSetByCallerMagnitude(EscapeGameplayTags::Data_SetByCaller_Equipment_CriticalChance, StatBonus.CriticalChanceBonus);
			Spec->SetSetByCallerMagnitude(EscapeGameplayTags::Data_SetByCaller_Equipment_CriticalDamage, StatBonus.CriticalDamageBonus);

			AppliedState.StatBonusHandle = ASC->ApplyGameplayEffectSpecToSelf(*Spec);
		}
	}

	if (const UEquipmentDefinition* EquipmentDef = Cast<UEquipmentDefinition>(Definition))
	{
		for (const TSubclassOf<UGameplayEffect>& ExtraEffectClass : EquipmentDef->AdditionalGrantedEffects)
		{
			if (!ExtraEffectClass)
			{
				continue;
			}
			FGameplayEffectContextHandle ExtraContext = ASC->MakeEffectContext();
			ExtraContext.AddSourceObject(EquipmentDef);
			const FGameplayEffectSpecHandle ExtraSpec = ASC->MakeOutgoingSpec(ExtraEffectClass, 1.0f, ExtraContext);
			if (ExtraSpec.IsValid() && ExtraSpec.Data.IsValid())
			{
				const FActiveGameplayEffectHandle Handle = ASC->ApplyGameplayEffectSpecToSelf(*ExtraSpec.Data.Get());
				if (Handle.IsValid())
				{
					AppliedState.AdditionalEffectHandles.Add(Handle);
				}
			}
		}

		// 使用引用计数的 AddLooseGameplayTag，多件装备赋予同一标签时卸下单件不会误清其他件的标签。
		for (const FGameplayTag& Tag : EquipmentDef->GrantedTags)
		{
			if (Tag.IsValid())
			{
				ASC->AddLooseGameplayTag(Tag);
				AppliedState.AppliedLooseTags.AddTag(Tag);
			}
		}
	}

	if (AppliedState.StatBonusHandle.IsValid()
		|| AppliedState.AdditionalEffectHandles.Num() > 0
		|| !AppliedState.AppliedLooseTags.IsEmpty())
	{
		ActiveGASStates.Add(Slot, MoveTemp(AppliedState));
	}
}

void UEquipmentComponent::RemoveSlotGASModifiers(EEquipmentSlot Slot)
{
	FSlotAppliedGASState ExistingState;
	if (!ActiveGASStates.RemoveAndCopyValue(Slot, ExistingState))
	{
		return;
	}

	UAbilitySystemComponent* ASC = ResolveOwnerASC();
	if (!ASC)
	{
		return;
	}

	if (ExistingState.StatBonusHandle.IsValid())
	{
		ASC->RemoveActiveGameplayEffect(ExistingState.StatBonusHandle);
	}

	for (const FActiveGameplayEffectHandle& Handle : ExistingState.AdditionalEffectHandles)
	{
		if (Handle.IsValid())
		{
			ASC->RemoveActiveGameplayEffect(Handle);
		}
	}

	for (const FGameplayTag& Tag : ExistingState.AppliedLooseTags)
	{
		if (Tag.IsValid())
		{
			ASC->RemoveLooseGameplayTag(Tag);
		}
	}
}

bool UEquipmentComponent::ExtractStatBonus(const UItemDefinition* Definition, FEquipmentStatBonus& OutBonus)
{
	OutBonus = FEquipmentStatBonus();
	if (!IsValid(Definition))
	{
		return false;
	}

	if (const UEquipmentDefinition* EquipmentDef = Cast<UEquipmentDefinition>(Definition))
	{
		OutBonus = EquipmentDef->StatBonus;
		return true;
	}

	if (const UWeaponDefinition* WeaponDef = Cast<UWeaponDefinition>(Definition))
	{
		OutBonus = WeaponDef->StatBonus;
		return true;
	}

	return false;
}

FItemData UEquipmentComponent::BuildItemDataFromDefinition(UEquipmentDefinition* EquipmentDef)
{
	FItemData Data;
	if (!IsValid(EquipmentDef))
	{
		return Data;
	}

	Data.ID = EquipmentDef->GetFName();
	Data.ItemType = (EquipmentDef->EquipmentSlot == EEquipmentSlot::Amulet
		|| EquipmentDef->EquipmentSlot == EEquipmentSlot::RelicBelt
		|| EscapeEquipmentHelpers::IsRingSlot(EquipmentDef->EquipmentSlot))
		? EItemType::Accessory
		: EItemType::Armor;
	Data.ItemText.Name = EquipmentDef->ResolveDisplayName();
	Data.ItemText.Description = EquipmentDef->Description;
	Data.Icon = EquipmentDef->Icon;
	Data.DefaultCount = 1;
	Data.ItemLogic = EquipmentDef;
	return Data;
}

FItemData UEquipmentComponent::BuildItemDataFromWeapon(UWeaponDefinition* WeaponDef)
{
	FItemData Data;
	if (!IsValid(WeaponDef))
	{
		return Data;
	}

	Data.ID = WeaponDef->GetFName();
	Data.ItemType = EItemType::Weapon;
	Data.ItemText.Name = WeaponDef->ResolveDisplayName();
	Data.ItemText.Description = WeaponDef->Description;
	Data.Icon = WeaponDef->Icon;
	Data.DefaultCount = 1;
	Data.ItemLogic = WeaponDef;
	Data.WorldMesh = WeaponDef->WeaponMesh;
	return Data;
}

void UEquipmentComponent::ResolveSaveSlotParams(const FString& InSlotName, int32 InUserIndex, FString& OutSlotName, int32& OutUserIndex) const
{
	OutSlotName = InSlotName.IsEmpty() ? EquipmentSaveSlotName : InSlotName;
	OutUserIndex = InUserIndex >= 0 ? InUserIndex : EquipmentSaveUserIndex;
}
