#include "Combat/GAS/EscapeAttributeSet.h"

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
