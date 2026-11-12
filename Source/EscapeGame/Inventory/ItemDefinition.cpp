// Fill out your copyright notice in the Description page of Project Settings.


#include "Inventory/ItemDefinition.h"

bool UItemDefinition::OnUse_Implementation(AActor* User)
{
	// Ĭ��ʵ��Ϊ�գ���������������д
	return true;
}

bool UItemDefinition::CanUse_Implementation(AActor* TargetActor) const
{
	return IsValid(TargetActor);
}
