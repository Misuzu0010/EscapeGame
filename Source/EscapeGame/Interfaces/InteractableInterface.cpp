// Fill out your copyright notice in the Description page of Project Settings.

#include "Interfaces/InteractableInterface.h"

#include "GameFramework/Actor.h"
#include "GameFramework/Pawn.h"

bool IInteractableInterface::Interact_Implementation(APawn* InstigatorPawn)
{
	return false;
}

bool IInteractableInterface::CanInteract_Implementation(AActor* Interactor) const
{
	return IsValid(Interactor);
}

FText IInteractableInterface::GetInteractText_Implementation(AActor* Interactor) const
{
	return FText::GetEmpty();
}
