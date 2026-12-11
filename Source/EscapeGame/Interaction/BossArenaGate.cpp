#include "Interaction/BossArenaGate.h"

#include "Components/BoxComponent.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Core/EscapeGameplayTags.h"
#include "Dialogue/DialogueQuestSubsystem.h"
#include "Engine/GameInstance.h"
#include "GameFramework/Pawn.h"
#include "Interaction/InteractComponent.h"
#include "Inventory/InventoryComponent.h"

ABossArenaGate::ABossArenaGate()
{
	PrimaryActorTick.bCanEverTick = false;

	GateRoot = CreateDefaultSubobject<USceneComponent>(TEXT("GateRoot"));
	SetRootComponent(GateRoot);

	DoorBlockingBox = CreateDefaultSubobject<UBoxComponent>(TEXT("DoorBlockingBox"));
	DoorBlockingBox->SetupAttachment(GateRoot);
	DoorBlockingBox->SetBoxExtent(FVector(120.0f, 750.0f, 450.0f));
	DoorBlockingBox->SetRelativeLocation(FVector(0.0f, 0.0f, 450.0f));
	DoorBlockingBox->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	DoorBlockingBox->SetCollisionObjectType(ECC_WorldDynamic);
	DoorBlockingBox->SetCollisionResponseToAllChannels(ECR_Ignore);
	DoorBlockingBox->SetCollisionResponseToChannel(ECC_Pawn, ECR_Block);
	DoorBlockingBox->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);

	InteractBox = CreateDefaultSubobject<UBoxComponent>(TEXT("InteractBox"));
	InteractBox->SetupAttachment(GateRoot);
	InteractBox->SetBoxExtent(FVector(320.0f, 420.0f, 220.0f));
	InteractBox->SetRelativeLocation(FVector(0.0f, 0.0f, 180.0f));
	InteractBox->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	InteractBox->SetCollisionObjectType(ECC_WorldDynamic);
	InteractBox->SetCollisionResponseToAllChannels(ECR_Ignore);
	InteractBox->SetCollisionResponseToChannel(ECC_WorldDynamic, ECR_Block);
	InteractBox->SetCollisionResponseToChannel(ECC_Visibility, ECR_Ignore);
	InteractBox->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);

	CombatBarrierBox = CreateDefaultSubobject<UBoxComponent>(TEXT("CombatBarrierBox"));
	CombatBarrierBox->SetupAttachment(GateRoot);
	CombatBarrierBox->SetBoxExtent(FVector(100.0f, 750.0f, 450.0f));
	CombatBarrierBox->SetRelativeLocation(FVector(0.0f, 0.0f, 450.0f));
	CombatBarrierBox->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	CombatBarrierBox->SetCollisionObjectType(ECC_WorldDynamic);
	CombatBarrierBox->SetCollisionResponseToAllChannels(ECR_Ignore);
	CombatBarrierBox->SetCollisionResponseToChannel(ECC_Pawn, ECR_Block);
	CombatBarrierBox->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);
	CombatBarrierBox->SetCollisionResponseToChannel(ECC_Visibility, ECR_Ignore);

	CombatBarrierVisualMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("CombatBarrierVisualMesh"));
	CombatBarrierVisualMesh->SetupAttachment(GateRoot);
	CombatBarrierVisualMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	CombatBarrierVisualMesh->SetCollisionResponseToAllChannels(ECR_Ignore);
	CombatBarrierVisualMesh->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);
	CombatBarrierVisualMesh->SetVisibility(false, true);

	PersistenceFlagID = EscapeGameplayTags::Flag_Altus_BossGateUnlocked;
	OnUnlockedWorldEventTag = EscapeGameplayTags::WorldEvent_Altus_BossGateUnlocked;
	RequireKeyID.ItemType = EItemType::Key;
	RequireKeyID.ID = EscapeGameplayTags::Item_Key_AltusRelic.GetTag().GetTagName();
	bConsumeKey = true;
}

void ABossArenaGate::BeginPlay()
{
	Super::BeginPlay();

	if (bIsOpen)
	{
		bGateUnlocked = true;
	}

	if (!bGateUnlocked && PersistenceFlagID.IsValid())
	{
		if (UGameInstance* GI = GetGameInstance())
		{
			if (const UDialogueQuestSubsystem* DQSubsystem = GI->GetSubsystem<UDialogueQuestSubsystem>())
			{
				if (DQSubsystem->GetGlobalFlagBool(PersistenceFlagID))
				{
					bGateUnlocked = true;
					bIsOpen = true;
				}
			}
		}
	}

	SyncDoorBlockingCollision();
	SyncCombatBarrierState();
}

bool ABossArenaGate::CanInteract_Implementation(AActor* Interactor) const
{
	return bIsInteractable && !bGateUnlocked && !bIsOpen && IsValid(Interactor);
}

FText ABossArenaGate::GetInteractText_Implementation(AActor* Interactor) const
{
	if (!CanInteract_Implementation(Interactor))
	{
		return FText::GetEmpty();
	}

	if (!LockedInteractPromptText.IsEmpty())
	{
		return LockedInteractPromptText;
	}

	if (RequireKeyID.IsValidItem())
	{
		return NSLOCTEXT("EscapeGameInteraction", "BossGateUseKeyPrompt", "使用遗迹钥匙解锁首领拱门");
	}

	return NSLOCTEXT("EscapeGameInteraction", "BossGateOpenPrompt", "开启首领拱门");
}

bool ABossArenaGate::Interact_Implementation(APawn* InstigatorPawn)
{
	if (!IsValid(InstigatorPawn) || !CanInteract_Implementation(InstigatorPawn))
	{
		return false;
	}

	if (RequireKeyID.IsValidItem())
	{
		UInventoryComponent* InventoryComp = InstigatorPawn->FindComponentByClass<UInventoryComponent>();
		if (!IsValid(InventoryComp) || InventoryComp->GetUnreservedCountOfItem(RequireKeyID.ID) <= 0)
		{
			UE_LOG(LogEscapeInteraction, Log,
				TEXT("BossArenaGate 拒开：Pawn=%s 缺少钥匙 ItemID=%s。Gate=%s。"),
				*GetNameSafe(InstigatorPawn),
				*RequireKeyID.ID.ToString(),
				*GetNameSafe(this));
			OnDoorLocked();
			return false;
		}

		if (bConsumeKey)
		{
			InventoryComp->RemoveItem(RequireKeyID, 1);
		}
	}

	bGateUnlocked = true;
	bIsOpen = true;
	SyncDoorBlockingCollision();

	if (UGameInstance* GI = GetGameInstance())
	{
		if (UDialogueQuestSubsystem* DQSubsystem = GI->GetSubsystem<UDialogueQuestSubsystem>())
		{
			if (PersistenceFlagID.IsValid())
			{
				DQSubsystem->SetGlobalFlagBool(PersistenceFlagID, true, 1);
			}
			if (OnUnlockedWorldEventTag.IsValid())
			{
				const FGameplayTag SourceTag = PersistenceFlagID.IsValid() ? PersistenceFlagID : OnUnlockedWorldEventTag;
				DQSubsystem->NotifyWorldEventTriggered(OnUnlockedWorldEventTag, SourceTag);
			}
		}
	}

	if (OnGateUnlocked.IsBound())
	{
		OnGateUnlocked.Broadcast(this);
	}
	OnDoorOpen();
	return true;
}

void ABossArenaGate::SetCombatBarrierActive(const bool bActive)
{
	// 严格保持正交：切换战斗雾墙绝不改动 bGateUnlocked、bIsOpen 或 DoorBlockingBox。
	bCombatBarrierActive = bActive;
	SyncCombatBarrierState();
}

void ABossArenaGate::SyncDoorBlockingCollision()
{
	if (IsValid(DoorBlockingBox))
	{
		DoorBlockingBox->SetCollisionEnabled(bGateUnlocked ? ECollisionEnabled::NoCollision : ECollisionEnabled::QueryAndPhysics);
	}
}

void ABossArenaGate::SyncCombatBarrierState()
{
	if (IsValid(CombatBarrierBox))
	{
		CombatBarrierBox->SetCollisionEnabled(bCombatBarrierActive ? ECollisionEnabled::QueryAndPhysics : ECollisionEnabled::NoCollision);
	}
	if (IsValid(CombatBarrierVisualMesh))
	{
		CombatBarrierVisualMesh->SetVisibility(bCombatBarrierActive, true);
	}
}
