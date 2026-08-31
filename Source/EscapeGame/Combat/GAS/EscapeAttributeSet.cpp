#include "Combat/GAS/EscapeAttributeSet.h"
#include "Core/EscapeGameplayTags.h"
#include "Combat/GAS/CombatPostureRecoveryComponent.h"

UEscapeAttributeSet::UEscapeAttributeSet()
	: Health(100.f)
	, MaxHealth(100.f)
	, Stamina(100.f)
	, MaxStamina(100.f)
	, Posture(100.f)
	, MaxPosture(100.f)
{
}

void UEscapeAttributeSet::PreAttributeChange(const FGameplayAttribute& Attribute, float& NewValue)
{
	Super::PreAttributeChange(Attribute, NewValue);

	if (Attribute == GetHealthAttribute() ||
		Attribute == GetMaxHealthAttribute() ||
		Attribute == GetStaminaAttribute() ||
		Attribute == GetMaxStaminaAttribute() ||
		Attribute == GetPostureAttribute() ||
		Attribute == GetMaxPostureAttribute())
	{
		NewValue = FMath::Max(0.f, NewValue);
	}
}

void UEscapeAttributeSet::PostGameplayEffectExecute(const FGameplayEffectModCallbackData& Data)
{
	Super::PostGameplayEffectExecute(Data);

	if (Data.EvaluatedData.Attribute == GetHealthAttribute())
	{
		SetHealth(FMath::Clamp(GetHealth(), 0.f, GetMaxHealth()));
	}
	else if (Data.EvaluatedData.Attribute == GetStaminaAttribute())
	{
		SetStamina(FMath::Clamp(GetStamina(), 0.f, GetMaxStamina()));
	}
	else if (Data.EvaluatedData.Attribute == GetPostureAttribute())
	{
		SetPosture(FMath::Clamp(GetPosture(), 0.f, GetMaxPosture()));
	}

	if (Data.EvaluatedData.Attribute == GetMaxHealthAttribute())
	{
		SetHealth(FMath::Clamp(GetHealth(), 0.f, GetMaxHealth()));
	}
	else if (Data.EvaluatedData.Attribute == GetMaxStaminaAttribute())
	{
		SetStamina(FMath::Clamp(GetStamina(), 0.f, GetMaxStamina()));
	}
	else if (Data.EvaluatedData.Attribute == GetMaxPostureAttribute())
	{
		SetPosture(FMath::Clamp(GetPosture(), 0.f, GetMaxPosture()));
	}

	if (UAbilitySystemComponent* OwningASC = GetOwningAbilitySystemComponent())
	{
		if (GetPosture() <= 0.f && GetMaxPosture() > 0.f)
		{
			OwningASC->AddLooseGameplayTag(EscapeGameplayTags::State_Status_Executable);
		}
		else if (GetPosture() > 0.f)
		{
			OwningASC->RemoveLooseGameplayTag(EscapeGameplayTags::State_Status_Executable);
		}
	}

	if (Data.EvaluatedData.Attribute == GetHealthAttribute() ||
		Data.EvaluatedData.Attribute == GetMaxHealthAttribute())
	{
		OnHealthChanged.Broadcast(GetHealth(), GetMaxHealth());
		if (GetHealth() > 0.f)
		{
			bDeathRequestedBroadcast = false;
		}
		else if (Data.EvaluatedData.Attribute == GetHealthAttribute() &&
			Data.EvaluatedData.Magnitude < 0.f && !bDeathRequestedBroadcast)
		{
			bDeathRequestedBroadcast = true;
			OnDeathRequested.Broadcast();
		}
	}

	if (Data.EvaluatedData.Attribute == GetPostureAttribute() && Data.EvaluatedData.Magnitude < 0.f)
	{
		if (UAbilitySystemComponent* OwningASC = GetOwningAbilitySystemComponent())
		{
			if (AActor* AvatarActor = OwningASC->GetAvatarActor())
			{
				if (UCombatPostureRecoveryComponent* Recovery = AvatarActor->FindComponentByClass<UCombatPostureRecoveryComponent>())
				{
					Recovery->NotifyPostureDamaged();
				}
			}
		}
	}

	if (Data.EvaluatedData.Attribute == GetStaminaAttribute() ||
		Data.EvaluatedData.Attribute == GetMaxStaminaAttribute())
	{
		OnStaminaChanged.Broadcast(GetStamina(), GetMaxStamina());
	}
}
