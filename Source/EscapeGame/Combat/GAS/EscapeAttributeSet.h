#pragma once

#include "CoreMinimal.h"
#include "AttributeSet.h"
#include "AbilitySystemComponent.h"
#include "GameplayEffectExtension.h"
#include "EscapeAttributeSet.generated.h"

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnEscapeHealthChanged, float, CurrentHealth, float, MaxHealth);
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnEscapeDeathRequested);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnEscapeStaminaChanged, float, CurrentStamina, float, MaxStamina);

#define ESCAPE_ATTRIBUTE_ACCESSORS(ClassName, PropertyName) \
	GAMEPLAYATTRIBUTE_PROPERTY_GETTER(ClassName, PropertyName) \
	GAMEPLAYATTRIBUTE_VALUE_GETTER(PropertyName) \
	GAMEPLAYATTRIBUTE_VALUE_SETTER(PropertyName) \
	GAMEPLAYATTRIBUTE_VALUE_INITTER(PropertyName)

/**
 * 玩家与敌人共用的基础战斗属性集合。
 * 第一阶段只定义数据边界；伤害、消耗和 Buff 在 GameplayEffect 中实现。
 */
UCLASS()
class ESCAPEGAME_API UEscapeAttributeSet : public UAttributeSet
{
	GENERATED_BODY()

public:
	UEscapeAttributeSet();

	/** GAS Health 变化事件，供 HUD 和战斗反馈读取。 */
	UPROPERTY(BlueprintAssignable, Category = "Combat|Attributes")
	FOnEscapeHealthChanged OnHealthChanged;

	/** Health 归零事件，角色应在回调中执行死亡和 AI 清理。 */
	UPROPERTY(BlueprintAssignable, Category = "Combat|Attributes")
	FOnEscapeDeathRequested OnDeathRequested;

	/** GAS Stamina 变化事件，供 Dodge、技能和 HUD 使用。 */
	UPROPERTY(BlueprintAssignable, Category = "Combat|Attributes")
	FOnEscapeStaminaChanged OnStaminaChanged;

	/** 当前生命值，归零表示角色进入死亡判定。 */
	UPROPERTY(BlueprintReadOnly, Category = "Combat|Attributes")
	FGameplayAttributeData Health;
	ESCAPE_ATTRIBUTE_ACCESSORS(UEscapeAttributeSet, Health)

	/** 最大生命值，决定 Health 的上限。 */
	UPROPERTY(BlueprintReadOnly, Category = "Combat|Attributes")
	FGameplayAttributeData MaxHealth;
	ESCAPE_ATTRIBUTE_ACCESSORS(UEscapeAttributeSet, MaxHealth)

	/** 当前耐力值，用于闪避和其他消耗动作。 */
	UPROPERTY(BlueprintReadOnly, Category = "Combat|Attributes")
	FGameplayAttributeData Stamina;
	ESCAPE_ATTRIBUTE_ACCESSORS(UEscapeAttributeSet, Stamina)

	/** 最大耐力值，决定 Stamina 的上限。 */
	UPROPERTY(BlueprintReadOnly, Category = "Combat|Attributes")
	FGameplayAttributeData MaxStamina;
	ESCAPE_ATTRIBUTE_ACCESSORS(UEscapeAttributeSet, MaxStamina)

	/** 当前架势值，归零时进入失衡或可处决状态。 */
	UPROPERTY(BlueprintReadOnly, Category = "Combat|Attributes")
	FGameplayAttributeData Posture;
	ESCAPE_ATTRIBUTE_ACCESSORS(UEscapeAttributeSet, Posture)

	/** 最大架势值，决定角色可承受的失衡压力。 */
	UPROPERTY(BlueprintReadOnly, Category = "Combat|Attributes")
	FGameplayAttributeData MaxPosture;
	ESCAPE_ATTRIBUTE_ACCESSORS(UEscapeAttributeSet, MaxPosture)

	/** 攻击力占位属性；装备系统接入后由基础属性与装备加成共同决定。 */
	UPROPERTY(BlueprintReadOnly, Category = "Combat|Attributes")
	FGameplayAttributeData AttackPower;
	ESCAPE_ATTRIBUTE_ACCESSORS(UEscapeAttributeSet, AttackPower)

	/** 防御力占位属性；装备系统接入后由基础属性与装备加成共同决定。 */
	UPROPERTY(BlueprintReadOnly, Category = "Combat|Attributes")
	FGameplayAttributeData Defense;
	ESCAPE_ATTRIBUTE_ACCESSORS(UEscapeAttributeSet, Defense)

	/** 暴击率占位属性；数值单位为百分比，例如 15 表示 15%。 */
	UPROPERTY(BlueprintReadOnly, Category = "Combat|Attributes")
	FGameplayAttributeData CriticalChance;
	ESCAPE_ATTRIBUTE_ACCESSORS(UEscapeAttributeSet, CriticalChance)

	/** 暴击伤害占位属性；数值单位为百分比，例如 150 表示 150%。 */
	UPROPERTY(BlueprintReadOnly, Category = "Combat|Attributes")
	FGameplayAttributeData CriticalDamage;
	ESCAPE_ATTRIBUTE_ACCESSORS(UEscapeAttributeSet, CriticalDamage)

	/** 属性写入前保证基础战斗数值非负。 */
	virtual void PreAttributeChange(const FGameplayAttribute& Attribute, float& NewValue) override;
	/** Effect 执行后完成 Clamp、派生状态和 UI/死亡事件广播。 */
	virtual void PostGameplayEffectExecute(const FGameplayEffectModCallbackData& Data) override;

private:
	/** 防止同一条生命在连续负向 Effect 下重复广播死亡事件。 */
	bool bDeathRequestedBroadcast = false;
};

#undef ESCAPE_ATTRIBUTE_ACCESSORS
