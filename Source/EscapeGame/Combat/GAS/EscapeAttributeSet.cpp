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
	, AttackPower(0.f)
	, Defense(0.f)
	, CriticalChance(0.f)
	, CriticalDamage(0.f)
{
}

void UEscapeAttributeSet::PreAttributeChange(const FGameplayAttribute& Attribute, float& NewValue)
{
	Super::PreAttributeChange(Attribute, NewValue);

	// 所有基础战斗属性先保证非负；与最大值的关联 Clamp 在 Effect 执行后统一完成。
	if (Attribute == GetHealthAttribute() ||
		Attribute == GetMaxHealthAttribute() ||
		Attribute == GetStaminaAttribute() ||
		Attribute == GetMaxStaminaAttribute() ||
		Attribute == GetPostureAttribute() ||
		Attribute == GetMaxPostureAttribute() ||
		Attribute == GetAttackPowerAttribute() ||
		Attribute == GetDefenseAttribute() ||
		Attribute == GetCriticalChanceAttribute() ||
		Attribute == GetCriticalDamageAttribute())
	{
		NewValue = FMath::Max(0.f, NewValue);
	}
}

void UEscapeAttributeSet::PostGameplayEffectExecute(const FGameplayEffectModCallbackData& Data)
{
	Super::PostGameplayEffectExecute(Data);

	// 当前值发生变化时限制在各自最大值内，避免伤害、消耗或恢复产生越界结果。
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

	// 最大值变化后同步收缩当前值，维持 Current <= Max 的属性不变量。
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

	// Executable 是由 Posture 派生的状态：只在 Posture 或其最大值变化后更新，避免无关 Effect 重复移除标签。
	if (Data.EvaluatedData.Attribute == GetPostureAttribute() ||
		Data.EvaluatedData.Attribute == GetMaxPostureAttribute())
	{
		if (UAbilitySystemComponent* OwningASC = GetOwningAbilitySystemComponent())
		{
			const int32 ExecutableTagCount = GetPosture() <= 0.f && GetMaxPosture() > 0.f ? 1 : 0;
			OwningASC->SetLooseGameplayTagCount(EscapeGameplayTags::State_Status_Executable, ExecutableTagCount);
		}
	}

	// 生命事件只在相关属性变化时广播；死亡请求对同一次归零过程只发送一次。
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

	// 只有架势受到负向修改才刷新恢复延迟，正向恢复不会反复重置计时器。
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
