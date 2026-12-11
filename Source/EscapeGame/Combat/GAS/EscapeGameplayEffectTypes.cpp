#include "Combat/GAS/EscapeGameplayEffectTypes.h"

#include "AbilitySystemComponent.h"
#include "Combat/GAS/EscapeAttributeSet.h"
#include "Core/EscapeGameplayTags.h"
#include "GameplayEffectComponents/TargetTagsGameplayEffectComponent.h"

namespace
{
	/** 捕获定义只构造一次；每次命中读取当前聚合属性，不逐命中搜索角色组件。 */
	struct FEscapeDamageCaptures
	{
		/** 攻击者当前攻击力，包含 GAS 装备及 Buff 修正。 */
		FGameplayEffectAttributeCaptureDefinition AttackPower{UEscapeAttributeSet::GetAttackPowerAttribute(), EGameplayEffectAttributeCaptureSource::Source, false};
		/** 目标当前防御力。 */
		FGameplayEffectAttributeCaptureDefinition Defense{UEscapeAttributeSet::GetDefenseAttribute(), EGameplayEffectAttributeCaptureSource::Target, false};
		/** 攻击者当前暴击概率，单位为百分比。 */
		FGameplayEffectAttributeCaptureDefinition CriticalChance{UEscapeAttributeSet::GetCriticalChanceAttribute(), EGameplayEffectAttributeCaptureSource::Source, false};
		/** 攻击者当前暴击伤害，150 表示普通伤害的 1.5 倍。 */
		FGameplayEffectAttributeCaptureDefinition CriticalDamage{UEscapeAttributeSet::GetCriticalDamageAttribute(), EGameplayEffectAttributeCaptureSource::Source, false};
	};

	const FEscapeDamageCaptures& DamageCaptures()
	{
		static const FEscapeDamageCaptures Captures;
		return Captures;
	}
}

UEscapeCombatExecutionCalculation::UEscapeCombatExecutionCalculation()
{
	const FEscapeDamageCaptures& Captures = DamageCaptures();
	RelevantAttributesToCapture = {Captures.AttackPower, Captures.Defense, Captures.CriticalChance, Captures.CriticalDamage};
}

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

	// 普通入口只能提交动作倍率，不能绕过属性集直接提交生命伤害。
	const float DamageMultiplier = FMath::Max(0.f, Spec.GetSetByCallerMagnitude(
		EscapeGameplayTags::Data_SetByCaller_DamageMultiplier, false, 0.f));
	// 处决沿用原有专用规则；后续单独确定，不参与普通攻防与暴击计算。
	float Damage = FMath::Max(0.f, Spec.GetSetByCallerMagnitude(
		EscapeGameplayTags::Data_SetByCaller_ExecutionDamage, false, 0.f));
	if (DamageMultiplier > 0.f)
	{
		const UAbilitySystemComponent* SourceASC = ExecutionParams.GetSourceAbilitySystemComponent();
		if (!SourceASC || !SourceASC->GetSet<UEscapeAttributeSet>() || !TargetASC->GetSet<UEscapeAttributeSet>())
		{
			UE_LOG(LogTemp, Warning, TEXT("攻击结算失败：攻击者或目标缺少战斗属性集。"));
			return;
		}
		FAggregatorEvaluateParameters Parameters;
		Parameters.SourceTags = Spec.CapturedSourceTags.GetAggregatedTags();
		Parameters.TargetTags = Spec.CapturedTargetTags.GetAggregatedTags();
		const FEscapeDamageCaptures& Captures = DamageCaptures();
		float AttackPower = 0.f;
		float Defense = 0.f;
		float CriticalChance = 0.f;
		float CriticalDamage = 0.f;
		if (!ExecutionParams.AttemptCalculateCapturedAttributeMagnitude(Captures.AttackPower, Parameters, AttackPower) ||
			!ExecutionParams.AttemptCalculateCapturedAttributeMagnitude(Captures.Defense, Parameters, Defense) ||
			!ExecutionParams.AttemptCalculateCapturedAttributeMagnitude(Captures.CriticalChance, Parameters, CriticalChance) ||
			!ExecutionParams.AttemptCalculateCapturedAttributeMagnitude(Captures.CriticalDamage, Parameters, CriticalDamage))
		{
			UE_LOG(LogTemp, Warning, TEXT("攻击结算失败：无法捕获攻防或暴击属性。"));
			return;
		}
		Damage = FMath::Max(FMath::Max(0.f, AttackPower) * DamageMultiplier - FMath::Max(0.f, Defense), 0.f);
		const float Chance = FMath::Clamp(CriticalChance, 0.f, 100.f);
		if (Damage > 0.f && Chance > 0.f && (Chance >= 100.f || FMath::FRand() < Chance / 100.f))
		{
			Damage *= FMath::Max(100.f, CriticalDamage) / 100.f;
		}
	}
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

UEscapeStaminaCostEffect::UEscapeStaminaCostEffect()
{
	DurationPolicy = EGameplayEffectDurationType::Instant;

	FGameplayModifierInfo& CostModifier = Modifiers.AddDefaulted_GetRef();
	CostModifier.Attribute = UEscapeAttributeSet::GetStaminaAttribute();
	CostModifier.ModifierOp = EGameplayModOp::Additive;

	FSetByCallerFloat CostMagnitude;
	CostMagnitude.DataTag = EscapeGameplayTags::Data_SetByCaller_StaminaCost;
	CostModifier.ModifierMagnitude = FGameplayEffectModifierMagnitude(CostMagnitude);
}

UEscapeEquipmentBonusEffect::UEscapeEquipmentBonusEffect()
{
	// 默认不叠加（每个槽位独立持有各自的 ActiveGameplayEffectHandle）。
	DurationPolicy = EGameplayEffectDurationType::Infinite;

	auto AddEquipmentModifier = [this](const FGameplayAttribute& Attribute, const FGameplayTag& DataTag)
	{
		FGameplayModifierInfo& Mod = Modifiers.AddDefaulted_GetRef();
		Mod.Attribute = Attribute;
		Mod.ModifierOp = EGameplayModOp::Additive;

		FSetByCallerFloat Magnitude;
		Magnitude.DataTag = DataTag;
		Mod.ModifierMagnitude = FGameplayEffectModifierMagnitude(Magnitude);
	};

	AddEquipmentModifier(UEscapeAttributeSet::GetMaxHealthAttribute(), EscapeGameplayTags::Data_SetByCaller_Equipment_MaxHealth);
	AddEquipmentModifier(UEscapeAttributeSet::GetMaxStaminaAttribute(), EscapeGameplayTags::Data_SetByCaller_Equipment_MaxStamina);
	AddEquipmentModifier(UEscapeAttributeSet::GetMaxPostureAttribute(), EscapeGameplayTags::Data_SetByCaller_Equipment_MaxPosture);
	AddEquipmentModifier(UEscapeAttributeSet::GetAttackPowerAttribute(), EscapeGameplayTags::Data_SetByCaller_Equipment_AttackPower);
	AddEquipmentModifier(UEscapeAttributeSet::GetDefenseAttribute(), EscapeGameplayTags::Data_SetByCaller_Equipment_Defense);
	AddEquipmentModifier(UEscapeAttributeSet::GetCriticalChanceAttribute(), EscapeGameplayTags::Data_SetByCaller_Equipment_CriticalChance);
	AddEquipmentModifier(UEscapeAttributeSet::GetCriticalDamageAttribute(), EscapeGameplayTags::Data_SetByCaller_Equipment_CriticalDamage);
}

UEscapeStunEffect::UEscapeStunEffect()
{
	DurationPolicy = EGameplayEffectDurationType::HasDuration;

	FSetByCallerFloat StunDurationMagnitude;
	StunDurationMagnitude.DataTag = EscapeGameplayTags::Data_SetByCaller_StunDuration;
	DurationMagnitude = FGameplayEffectModifierMagnitude(StunDurationMagnitude);

	UTargetTagsGameplayEffectComponent* TargetTagsComp =
		CreateDefaultSubobject<UTargetTagsGameplayEffectComponent>(TEXT("StunTargetTagsComponent"));
	FInheritedTagContainer TagContainer;
	TagContainer.Added.AddTag(EscapeGameplayTags::State_Debuff_Stun);
	TargetTagsComp->SetAndApplyTargetTagChanges(TagContainer);
	GEComponents.Add(TargetTagsComp);
}

UEscapeDeadEffect::UEscapeDeadEffect()
{
	DurationPolicy = EGameplayEffectDurationType::Infinite;

	UTargetTagsGameplayEffectComponent* TargetTagsComp =
		CreateDefaultSubobject<UTargetTagsGameplayEffectComponent>(TEXT("DeadTargetTagsComponent"));
	FInheritedTagContainer TagContainer;
	TagContainer.Added.AddTag(EscapeGameplayTags::Action_State_Dead);
	TargetTagsComp->SetAndApplyTargetTagChanges(TagContainer);
	GEComponents.Add(TargetTagsComp);
}

UEscapeEnemyStatScaleEffect::UEscapeEnemyStatScaleEffect()
{
	DurationPolicy = EGameplayEffectDurationType::Infinite;

	auto AddMultiplicativeModifier = [this](const FGameplayAttribute& Attribute, const FGameplayTag& DataTag)
	{
		FGameplayModifierInfo& Mod = Modifiers.AddDefaulted_GetRef();
		Mod.Attribute = Attribute;
		Mod.ModifierOp = EGameplayModOp::Multiplicitive;

		FSetByCallerFloat Magnitude;
		Magnitude.DataTag = DataTag;
		Mod.ModifierMagnitude = FGameplayEffectModifierMagnitude(Magnitude);
	};

	AddMultiplicativeModifier(
		UEscapeAttributeSet::GetMaxHealthAttribute(),
		EscapeGameplayTags::Data_SetByCaller_EnemyScale_MaxHealth);
	AddMultiplicativeModifier(
		UEscapeAttributeSet::GetAttackPowerAttribute(),
		EscapeGameplayTags::Data_SetByCaller_EnemyScale_AttackPower);
}

UEscapeQuestAttributeRewardEffect::UEscapeQuestAttributeRewardEffect()
{
	DurationPolicy = EGameplayEffectDurationType::Infinite;

	FGameplayModifierInfo& MaxHealthModifier = Modifiers.AddDefaulted_GetRef();
	MaxHealthModifier.Attribute = UEscapeAttributeSet::GetMaxHealthAttribute();
	MaxHealthModifier.ModifierOp = EGameplayModOp::Additive;

	FSetByCallerFloat MaxHealthMagnitude;
	MaxHealthMagnitude.DataTag = EscapeGameplayTags::Data_SetByCaller_Reward_MaxHealth;
	MaxHealthModifier.ModifierMagnitude = FGameplayEffectModifierMagnitude(MaxHealthMagnitude);
}
