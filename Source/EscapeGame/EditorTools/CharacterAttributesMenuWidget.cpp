#include "EditorTools/CharacterAttributesMenuWidget.h"

#include "Combat/GAS/EscapeAttributeSet.h"

void UCharacterAttributesMenuWidget::NativeConstruct()
{
	Super::NativeConstruct();

	if (Button_Close)
	{
		Button_Close->OnClicked.AddDynamic(this, &UCharacterAttributesMenuWidget::HandleCloseClicked);
	}
}

void UCharacterAttributesMenuWidget::NativeDestruct()
{
	if (Button_Close)
	{
		Button_Close->OnClicked.RemoveDynamic(this, &UCharacterAttributesMenuWidget::HandleCloseClicked);
	}
	UnbindAttributeChanges();
	Super::NativeDestruct();
}

void UCharacterAttributesMenuWidget::InitializeAttributes(UEscapeAttributeSet* InAttributeSet)
{
	UnbindAttributeChanges();
	AttributeSet = InAttributeSet;
	UAbilitySystemComponent* AbilitySystem = InAttributeSet
		? InAttributeSet->GetOwningAbilitySystemComponent()
		: nullptr;
	BoundAbilitySystem = AbilitySystem;

	if (AbilitySystem)
	{
		const FGameplayAttribute Attributes[] = {
			UEscapeAttributeSet::GetHealthAttribute(),
			UEscapeAttributeSet::GetMaxHealthAttribute(),
			UEscapeAttributeSet::GetAttackPowerAttribute(),
			UEscapeAttributeSet::GetDefenseAttribute(),
			UEscapeAttributeSet::GetCriticalChanceAttribute(),
			UEscapeAttributeSet::GetCriticalDamageAttribute()};

		AttributeChangeHandles.Reserve(UE_ARRAY_COUNT(Attributes));
		for (const FGameplayAttribute& Attribute : Attributes)
		{
			FDelegateHandle Handle = AbilitySystem
				->GetGameplayAttributeValueChangeDelegate(Attribute)
				.AddUObject(this, &UCharacterAttributesMenuWidget::HandleAttributeChanged);
			AttributeChangeHandles.Emplace(Attribute, Handle);
		}
	}

	RefreshAttributeTexts();
}

void UCharacterAttributesMenuWidget::HandleCloseClicked()
{
	OnCloseRequested.Broadcast();
}

void UCharacterAttributesMenuWidget::HandleAttributeChanged(const FOnAttributeChangeData& ChangeData)
{
	RefreshAttributeTexts();
}

void UCharacterAttributesMenuWidget::RefreshAttributeTexts()
{
	const UEscapeAttributeSet* Attributes = AttributeSet.Get();
	if (!Attributes)
	{
		if (AttackPowerNum) AttackPowerNum->SetText(FText::FromString(TEXT("—")));
		if (LifeNum) LifeNum->SetText(FText::FromString(TEXT("—")));
		if (AttackNum) AttackNum->SetText(FText::FromString(TEXT("—")));
		if (DefenseNum) DefenseNum->SetText(FText::FromString(TEXT("—")));
		if (CirtNum) CirtNum->SetText(FText::FromString(TEXT("—")));
		if (CritDamageNum) CritDamageNum->SetText(FText::FromString(TEXT("—")));
		return;
	}

	const FText AttackPowerText = FText::AsNumber(FMath::RoundToInt(Attributes->GetAttackPower()));
	if (AttackPowerNum) AttackPowerNum->SetText(AttackPowerText);
	if (AttackNum) AttackNum->SetText(AttackPowerText);
	if (LifeNum)
	{
		LifeNum->SetText(FText::Format(
			FText::FromString(TEXT("{0} / {1}")),
			FText::AsNumber(FMath::RoundToInt(Attributes->GetHealth())),
			FText::AsNumber(FMath::RoundToInt(Attributes->GetMaxHealth()))));
	}
	if (DefenseNum) DefenseNum->SetText(FText::AsNumber(FMath::RoundToInt(Attributes->GetDefense())));
	if (CirtNum)
	{
		CirtNum->SetText(FText::Format(
			FText::FromString(TEXT("{0}%")),
			FText::AsNumber(FMath::RoundToInt(Attributes->GetCriticalChance()))));
	}
	if (CritDamageNum)
	{
		CritDamageNum->SetText(FText::Format(
			FText::FromString(TEXT("{0}%")),
			FText::AsNumber(FMath::RoundToInt(Attributes->GetCriticalDamage()))));
	}
}

void UCharacterAttributesMenuWidget::UnbindAttributeChanges()
{
	if (UAbilitySystemComponent* AbilitySystem = BoundAbilitySystem.Get())
	{
		for (const TPair<FGameplayAttribute, FDelegateHandle>& Binding : AttributeChangeHandles)
		{
			AbilitySystem->GetGameplayAttributeValueChangeDelegate(Binding.Key).Remove(Binding.Value);
		}
	}
	AttributeChangeHandles.Reset();
	BoundAbilitySystem.Reset();
	AttributeSet.Reset();
}
