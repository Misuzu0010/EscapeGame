// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "UObject/Interface.h"
#include "Combat/EscapeCombatType.h"
#include "EscapeCombatDamageable.generated.h"

// This class does not need to be modified.
UINTERFACE(MinimalAPI)
class UEscapeCombatDamageable : public UInterface
{
	GENERATED_BODY()
};

/**
 * 
 */
class ESCAPEGAME_API IEscapeCombatDamageable
{
	GENERATED_BODY()

	// Add interface functions to this class. This is the class that will be inherited to implement this interface.
public:
	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category = "Combat|Damage")
	FCombatDamageResult ApplyDamage(const FCombatDamageContext& DamageContext);

	/** 受击结算完成后由目标接收一次完整结果请求；不在攻击方直接选择动画。 */
	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category = "Combat|Damage")
	void RequestDamageReaction(const FCombatDamageContext& DamageContext, const FCombatDamageResult& DamageResult);

};
