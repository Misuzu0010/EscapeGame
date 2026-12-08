#pragma once

#include "CoreMinimal.h"
#include "AttributeSet.h"
#include "AbilitySystemComponent.h"
#include "GameplayEffectExtension.h"
#include "EscapeAttributeSet.generated.h"

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnEscapeHealthChanged, float, CurrentHealth, float, MaxHealth);
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnEscapeDeathRequested);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnEscapeStaminaChanged, float, CurrentStamina, float, MaxStamina);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnEscapePostureChanged, float, CurrentPosture, float, MaxPosture);

#define ESCAPE_ATTRIBUTE_ACCESSORS(ClassName, PropertyName) \
	GAMEPLAYATTRIBUTE_PROPERTY_GETTER(ClassName, PropertyName) \
	GAMEPLAYATTRIBUTE_VALUE_GETTER(PropertyName) \
	GAMEPLAYATTRIBUTE_VALUE_SETTER(PropertyName) \
	GAMEPLAYATTRIBUTE_VALUE_INITTER(PropertyName)

/**
 * 玩家与敌人共用的基础战斗属性集合。
 * 初始数值直接在角色蓝图默认值中配置，运行时由 GAS 统一读写。
 */
UCLASS(EditInlineNew)
class ESCAPEGAME_API UEscapeAttributeSet : public UAttributeSet
{
	GENERATED_BODY()

public:
	UEscapeAttributeSet();

	/** GAS Health 变化事件，供 HUD 和战斗反馈读取。 */
	UPROPERTY(BlueprintAssignable, Category = "Combat|Attributes", meta = (DisplayName = "生命值变化事件"))
	FOnEscapeHealthChanged OnHealthChanged;

	/** Health 归零事件，角色应在回调中执行死亡和 AI 清理。 */
	UPROPERTY(BlueprintAssignable, Category = "Combat|Attributes", meta = (DisplayName = "死亡请求事件"))
	FOnEscapeDeathRequested OnDeathRequested;

	/** GAS Stamina 变化事件，供 Dodge、技能和 HUD 使用。 */
	UPROPERTY(BlueprintAssignable, Category = "Combat|Attributes", meta = (DisplayName = "耐力值变化事件"))
	FOnEscapeStaminaChanged OnStaminaChanged;

	/** GAS Posture 变化事件，供玩家/敌人 HUD 架势条使用。 */
	UPROPERTY(BlueprintAssignable, Category = "Combat|Attributes", meta = (DisplayName = "架势值变化事件"))
	FOnEscapePostureChanged OnPostureChanged;

	/** 当前生命值，归零表示角色进入死亡判定。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|Attributes", meta = (DisplayName = "当前生命值"))
	FGameplayAttributeData Health;
	ESCAPE_ATTRIBUTE_ACCESSORS(UEscapeAttributeSet, Health)

	/** 最大生命值，决定 Health 的上限。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|Attributes", meta = (DisplayName = "最大生命值"))
	FGameplayAttributeData MaxHealth;
	ESCAPE_ATTRIBUTE_ACCESSORS(UEscapeAttributeSet, MaxHealth)

	/** 当前耐力值，用于闪避和其他消耗动作。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|Attributes", meta = (DisplayName = "当前耐力值"))
	FGameplayAttributeData Stamina;
	ESCAPE_ATTRIBUTE_ACCESSORS(UEscapeAttributeSet, Stamina)

	/** 最大耐力值，决定 Stamina 的上限。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|Attributes", meta = (DisplayName = "最大耐力值"))
	FGameplayAttributeData MaxStamina;
	ESCAPE_ATTRIBUTE_ACCESSORS(UEscapeAttributeSet, MaxStamina)

	/** 当前架势值，归零时进入失衡或可处决状态。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|Attributes", meta = (DisplayName = "当前架势值"))
	FGameplayAttributeData Posture;
	ESCAPE_ATTRIBUTE_ACCESSORS(UEscapeAttributeSet, Posture)

	/** 最大架势值，决定角色可承受的失衡压力。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|Attributes", meta = (DisplayName = "最大架势值"))
	FGameplayAttributeData MaxPosture;
	ESCAPE_ATTRIBUTE_ACCESSORS(UEscapeAttributeSet, MaxPosture)

	/** 普通攻击的基础攻击力；动作只提供倍率，装备与 Buff 通过 GAS 修正该属性。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|Attributes", meta = (DisplayName = "攻击力"))
	FGameplayAttributeData AttackPower;
	ESCAPE_ATTRIBUTE_ACCESSORS(UEscapeAttributeSet, AttackPower)

	/** 普通生命伤害的固定减伤值，不影响架势伤害和处决。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|Attributes", meta = (DisplayName = "防御力"))
	FGameplayAttributeData Defense;
	ESCAPE_ATTRIBUTE_ACCESSORS(UEscapeAttributeSet, Defense)

	/** 普通生命伤害的暴击概率；数值单位为百分比，例如 15 表示 15%。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|Attributes", meta = (DisplayName = "暴击率", ClampMin = "0", ClampMax = "100"))
	FGameplayAttributeData CriticalChance;
	ESCAPE_ATTRIBUTE_ACCESSORS(UEscapeAttributeSet, CriticalChance)

	/** 暴击后的总伤害百分比；例如 150 表示 1.5 倍，最小为 100。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|Attributes", meta = (DisplayName = "暴击伤害", ClampMin = "100"))
	FGameplayAttributeData CriticalDamage;
	ESCAPE_ATTRIBUTE_ACCESSORS(UEscapeAttributeSet, CriticalDamage)

	/** 查询当前生命周期是否已触发过死亡请求广播（供复活不变量与自动化测试观测）。 */
	bool HasBroadcastDeathRequested() const { return bDeathRequestedBroadcast; }

	/** 属性写入前保证全部基础战斗属性非负且满足 Current <= Max 等核心不变量。 */
	virtual void PreAttributeChange(const FGameplayAttribute& Attribute, float& NewValue) override;
	/** 与 PreAttributeChange 对称执行全属性钳制，保证基础值与当前值维持同一不变量。 */
	virtual void PreAttributeBaseChange(const FGameplayAttribute& Attribute, float& NewValue) const override;
	/** 单一状态不变量中心：统一处理最大值收缩、UI 广播、复活死亡锁复位与 Executable 标签同步。 */
	virtual void PostAttributeChange(const FGameplayAttribute& Attribute, float OldValue, float NewValue) override;
	/** 仅处理瞬时负向 Effect 事件（首次致死广播与架势受击恢复延迟刷新），避免与 PostAttributeChange 重复广播。 */
	virtual void PostGameplayEffectExecute(const FGameplayEffectModCallbackData& Data) override;

private:
	/** 统一执行全部战斗属性的非负、有限值与上限钳制。 */
	void ClampAttributeValue(const FGameplayAttribute& Attribute, float& NewValue) const;

	/** 防止同一条生命在连续负向 Effect 下重复广播死亡事件。 */
	bool bDeathRequestedBroadcast = false;

	/** 标记架势是否已归零耗尽，避免在 0 架势下持续受击无限重置恢复延迟导致目标永久卡死在 Executable 态。 */
	bool bPostureDepleted = false;
};

#undef ESCAPE_ATTRIBUTE_ACCESSORS
