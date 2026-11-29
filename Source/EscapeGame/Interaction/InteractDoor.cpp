// Fill out your copyright notice in the Description page of Project Settings.

#include "Interaction/InteractDoor.h"

#include "Components/StaticMeshComponent.h"
#include "GameFramework/Pawn.h"
#include "Interaction/InteractComponent.h"
#include "Inventory/InventoryComponent.h"

AInteractDoor::AInteractDoor()
{
	PrimaryActorTick.bCanEverTick = false;
}

void AInteractDoor::BeginPlay()
{
	Super::BeginPlay();

	if (!DoorMesh)
	{
		DoorMesh = FindComponentByClass<UStaticMeshComponent>();
	}
}

bool AInteractDoor::CanInteract_Implementation(AActor* Interactor) const
{
	return bIsInteractable && !bIsOpen;
}

FText AInteractDoor::GetInteractText_Implementation(AActor* Interactor) const
{
	if (!CanInteract_Implementation(Interactor))
	{
		UE_LOG(LogEscapeInteraction, VeryVerbose, TEXT("门交互文本为空：Door=%s 当前不可交互或已打开，Interactor=%s。"),
			*GetNameSafe(this), *GetNameSafe(Interactor));
		return FText::GetEmpty();
	}

	if (RequireKeyID.IsValidItem())
	{
		return NSLOCTEXT("EscapeGameInteraction", "DoorUseKeyPrompt", "使用钥匙开门");
	}

	return NSLOCTEXT("EscapeGameInteraction", "DoorOpenPrompt", "开门");
}

bool AInteractDoor::Interact_Implementation(APawn* InstigatorPawn)
{
	if (!IsValid(InstigatorPawn) || !IInteractableInterface::Execute_CanInteract(this, InstigatorPawn))
	{
		UE_LOG(LogEscapeInteraction, Verbose,
			TEXT("开门交互被拒绝：Door=%s, InstigatorPawn=%s, bIsInteractable=%s, bIsOpen=%s。"),
			*GetNameSafe(this),
			*GetNameSafe(InstigatorPawn),
			bIsInteractable ? TEXT("true") : TEXT("false"),
			bIsOpen ? TEXT("true") : TEXT("false"));
		return false;
	}

	if (!RequireKeyID.IsValidItem())
	{
		bIsOpen = true;
		OnDoorOpen();
		return true;
	}

	UInventoryComponent* InventoryComp = InstigatorPawn->FindComponentByClass<UInventoryComponent>();
	if (!InventoryComp)
	{
		UE_LOG(LogEscapeInteraction, Warning, TEXT("开门失败：Pawn=%s 没有 InventoryComponent，无法校验钥匙 ItemID=%s。"),
			*GetNameSafe(InstigatorPawn), *RequireKeyID.ID.ToString());
		return false;
	}

	if (InventoryComp->GetUnreservedCountOfItem(RequireKeyID.ID) > 0)
	{
		if (bConsumeKey)
		{
			InventoryComp->RemoveItem(RequireKeyID, 1);
		}
		bIsOpen = true;
		OnDoorOpen();
		return true;
	}

	UE_LOG(LogEscapeInteraction, Log, TEXT("开门失败：Pawn=%s 缺少未预留钥匙 ItemID=%s。"),
		*GetNameSafe(InstigatorPawn), *RequireKeyID.ID.ToString());
	OnDoorLocked();
	return false;
}
