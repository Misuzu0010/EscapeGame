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

	// 无敌是统一数值入口的硬门禁，因此任何通过该 Effect 的生命、架势和耐力输出都会被拦截。
	if (TargetASC->HasMatchingGameplayTag(EscapeGameplayTags::State_Status_Invincible))
	{
		return;
	}

	// 缺失的 SetByCaller 默认按 0 处理，同一个瞬时 Effect 可以只修改其中任意属性。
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
	// Instant Effect 不在 ASC 上驻留，所有结果在应用当帧由 ExecutionCalculation 产出。
	DurationPolicy = EGameplayEffectDurationType::Instant;

	FGameplayEffectExecutionDefinition ExecutionDefinition;
	ExecutionDefinition.CalculationClass = UEscapeCombatExecutionCalculation::StaticClass();
	Executions.Add(ExecutionDefinition);
}

UEscapePostureRecoveryEffect::UEscapePostureRecoveryEffect()
{
	DurationPolicy = EGameplayEffectDurationType::Instant;

	FGameplayModifierInfo& RecoveryModifier = Modifiers.AddDefaulted_GetRef();
	RecoveryModifier.Attribute = UEscapeAttributeSet::GetPostureAttribute();
	RecoveryModifier.ModifierOp = EGameplayModOp::Additive;

	FSetByCallerFloat RecoveryMagnitude;
	RecoveryMagnitude.DataTag = EscapeGameplayTags::Data_SetByCaller_PostureRecovery;
	RecoveryModifier.ModifierMagnitude = FGameplayEffectModifierMagnitude(RecoveryMagnitude);
}

UEscapeHealthRecoveryEffect::UEscapeHealthRecoveryEffect()
{
	DurationPolicy = EGameplayEffectDurationType::Instant;

	FGameplayModifierInfo& RecoveryModifier = Modifiers.AddDefaulted_GetRef();
	RecoveryModifier.Attribute = UEscapeAttributeSet::GetHealthAttribute();
	RecoveryModifier.ModifierOp = EGameplayModOp::Additive;

	FSetByCallerFloat RecoveryMagnitude;
	RecoveryMagnitude.DataTag = EscapeGameplayTags::Data_SetByCaller_HealthRecovery;
	RecoveryModifier.ModifierMagnitude = FGameplayEffectModifierMagnitude(RecoveryMagnitude);
}
