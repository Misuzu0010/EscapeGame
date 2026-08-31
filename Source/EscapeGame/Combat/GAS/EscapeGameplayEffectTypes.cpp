#include "Combat/GAS/EscapeGameplayEffectTypes.h"

#include "AbilitySystemComponent.h"
#include "Combat/GAS/EscapeAttributeSet.h"
#include "Core/EscapeGameplayTags.h"

void UEscapeCombatExecutionCalculation::Execute_Implementation(
	const FGameplayEffectCustomExecutionParameters& ExecutionParams,
	FGameplayEffectCustomExecutionOutput& OutExecutionOutput) const
{
	const FGameplayEffectSpec& Spec = ExecutionParams.GetOwningSpec();
	const UAbilitySystemComponent* TargetASC = ExecutionParams.GetTargetAbilitySystemComponent();
	if (!TargetASC)
	{
		UE_LOG(LogTemp, Warning, TEXT("Combat Effect 执行失败：目标 ASC 为空。"));
		return;
	}

	if (TargetASC->HasMatchingGameplayTag(EscapeGameplayTags::State_Status_Invincible))
	{
		return;
	}

	const float Damage = FMath::Max(0.f, Spec.GetSetByCallerMagnitude(
		EscapeGameplayTags::Data_SetByCaller_Damage, false, 0.f));
	const float PostureDamage = FMath::Max(0.f, Spec.GetSetByCallerMagnitude(
		EscapeGameplayTags::Data_SetByCaller_PostureDamage, false, 0.f));
	const float StaminaCost = FMath::Max(0.f, Spec.GetSetByCallerMagnitude(
		EscapeGameplayTags::Data_SetByCaller_StaminaCost, false, 0.f));

	if (Damage > 0.f)
	{
		OutExecutionOutput.AddOutputModifier(FGameplayModifierEvaluatedData(
			UEscapeAttributeSet::GetHealthAttribute(), EGameplayModOp::Additive, -Damage));
	}

	if (PostureDamage > 0.f)
	{
		OutExecutionOutput.AddOutputModifier(FGameplayModifierEvaluatedData(
			UEscapeAttributeSet::GetPostureAttribute(), EGameplayModOp::Additive, -PostureDamage));
	}

	if (StaminaCost > 0.f)
	{
		OutExecutionOutput.AddOutputModifier(FGameplayModifierEvaluatedData(
			UEscapeAttributeSet::GetStaminaAttribute(), EGameplayModOp::Additive, -StaminaCost));
	}
}

UEscapeCombatInstantEffect::UEscapeCombatInstantEffect()
{
	DurationPolicy = EGameplayEffectDurationType::Instant;

	FGameplayEffectExecutionDefinition ExecutionDefinition;
	ExecutionDefinition.CalculationClass = UEscapeCombatExecutionCalculation::StaticClass();
	Executions.Add(ExecutionDefinition);
}
