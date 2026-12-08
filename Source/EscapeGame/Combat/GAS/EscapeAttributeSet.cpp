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
	, AttackPower(20.f)
	, Defense(0.f)
	, CriticalChance(0.f)
	, CriticalDamage(150.f)
{
}

void UEscapeAttributeSet::ClampAttributeValue(const FGameplayAttribute& Attribute, float& NewValue) const
{
	if (Attribute == GetCriticalDamageAttribute())
	{
		NewValue = FMath::IsFinite(NewValue) ? FMath::Max(100.f, NewValue) : 100.f;
		return;
	}

	if (!FMath::IsFinite(NewValue))
	{
		NewValue = 0.f;
	}

	if (Attribute == GetHealthAttribute())
	{
		NewValue = FMath::Clamp(NewValue, 0.f, FMath::Max(0.f, GetMaxHealth()));
	}
	else if (Attribute == GetStaminaAttribute())
	{
		NewValue = FMath::Clamp(NewValue, 0.f, FMath::Max(0.f, GetMaxStamina()));
	}
	else if (Attribute == GetPostureAttribute())
	{
		NewValue = FMath::Clamp(NewValue, 0.f, FMath::Max(0.f, GetMaxPosture()));
	}
	else if (Attribute == GetCriticalChanceAttribute())
	{
		NewValue = FMath::Clamp(NewValue, 0.f, 100.f);
	}
	else if (Attribute == GetMaxHealthAttribute() ||
		Attribute == GetMaxStaminaAttribute() ||
		Attribute == GetMaxPostureAttribute() ||
		Attribute == GetAttackPowerAttribute() ||
		Attribute == GetDefenseAttribute())
	{
		NewValue = FMath::Max(0.f, NewValue);
	}
}

void UEscapeAttributeSet::PreAttributeChange(const FGameplayAttribute& Attribute, float& NewValue)
{
	Super::PreAttributeChange(Attribute, NewValue);
	ClampAttributeValue(Attribute, NewValue);
}

void UEscapeAttributeSet::PreAttributeBaseChange(const FGameplayAttribute& Attribute, float& NewValue) const
{
	Super::PreAttributeBaseChange(Attribute, NewValue);
	ClampAttributeValue(Attribute, NewValue);
}

void UEscapeAttributeSet::PostAttributeChange(const FGameplayAttribute& Attribute, float OldValue, float NewValue)
{
	Super::PostAttributeChange(Attribute, OldValue, NewValue);

	// 1. 最大值收缩时同步钳制当前值，维持 Current <= Max 单一不变量（嵌套 Set* 会触发当前值变更广播）。
	if (Attribute == GetMaxHealthAttribute() && GetHealth() > NewValue)
	{
		SetHealth(NewValue);
		return;
	}
	if (Attribute == GetMaxStaminaAttribute() && GetStamina() > NewValue)
	{
		SetStamina(NewValue);
		return;
	}
	if (Attribute == GetMaxPostureAttribute() && GetPosture() > NewValue)
	{
		SetPosture(NewValue);
		return;
	}

	// 2. 生命与最大生命变化：统一广播 HUD，且只要生命回到正数（如 ResetForRespawn 直接 SetHealth）立即复位死亡广播锁。
	if (Attribute == GetHealthAttribute() || Attribute == GetMaxHealthAttribute())
	{
		if (GetHealth() > 0.f)
		{
			bDeathRequestedBroadcast = false;
		}
		OnHealthChanged.Broadcast(GetHealth(), GetMaxHealth());
		return;
	}

	// 3. 耐力与最大耐力变化：统一广播 HUD 与 SprintComponent 负向扣耐延迟刷新。
	if (Attribute == GetStaminaAttribute() || Attribute == GetMaxStaminaAttribute())
	{
		OnStaminaChanged.Broadcast(GetStamina(), GetMaxStamina());
		return;
	}

	// 4. 架势与最大架势变化：无论通过 GE 还是直接 SetPosture/ApplyModToAttribute，均实时对齐 State.Status.Executable 并广播 HUD。
	if (Attribute == GetPostureAttribute() || Attribute == GetMaxPostureAttribute())
	{
		if (GetPosture() > 0.f)
		{
			bPostureDepleted = false;
		}
		if (UAbilitySystemComponent* OwningASC = GetOwningAbilitySystemComponent())
		{
			const int32 ExecutableTagCount = (GetPosture() <= 0.f && GetMaxPosture() > 0.f) ? 1 : 0;
			OwningASC->SetLooseGameplayTagCount(EscapeGameplayTags::State_Status_Executable, ExecutableTagCount);
		}
		OnPostureChanged.Broadcast(GetPosture(), GetMaxPosture());
	}
}

void UEscapeAttributeSet::PostGameplayEffectExecute(const FGameplayEffectModCallbackData& Data)
{
	Super::PostGameplayEffectExecute(Data);

	// 数值钳制、OnHealthChanged/OnStaminaChanged 广播及 State.Status.Executable 均已由 Pre/PostAttributeChange 统一维护；
	// 此处仅处理瞬时负向 Effect 触发的一次性战斗事件，杜绝重复双广播。
	if (Data.EvaluatedData.Attribute == GetHealthAttribute() &&
		Data.EvaluatedData.Magnitude < 0.f &&
		GetHealth() <= 0.f &&
		!bDeathRequestedBroadcast)
	{
		bDeathRequestedBroadcast = true;
		OnDeathRequested.Broadcast();
	}

	// 只有架势受到负向 Effect 修改才刷新恢复延迟，正向恢复不会反复重置计时器。
	// 若架势在此前已归零耗尽，连续受击不再无限重置恢复延迟，防止目标被连击永久锁死在 State.Status.Executable。
	if (Data.EvaluatedData.Attribute == GetPostureAttribute() && Data.EvaluatedData.Magnitude < 0.f)
	{
		const bool bAlreadyDepletedBeforeHit = (GetPosture() <= 0.f) && bPostureDepleted;
		if (GetPosture() <= 0.f)
		{
			bPostureDepleted = true;
		}
		if (!bAlreadyDepletedBeforeHit)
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
	}
}
