// Fill out your copyright notice in the Description page of Project Settings.

#include "Inventory/ItemDefinition.h"

#include "GameFramework/Actor.h"

bool UItemDefinition::OnUse_Implementation(AActor* TargetActor)
{
	// 默认空实现，由具体道具行为子类重写。
	return true;
}

bool UItemDefinition::CanUse_Implementation(AActor* TargetActor) const
{
	return IsValid(TargetActor);
}

bool UItemDefinition::ApplyCommittedEffect(AActor* TargetActor)
{
	return OnUse(TargetActor);
}
