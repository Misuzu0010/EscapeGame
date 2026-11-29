#pragma once

#include "CoreMinimal.h"
#include "Abilities/GameplayAbility.h"
#include "GameplayTagContainer.h"
#include "EscapeGameplayAbility.generated.h"

class UEscapeAbilitySystemComponent;

/**
 * EscapeGame 的 GameplayAbility 基类。
 * 只提供 ActorInfo、ASC 和标签访问，不实现具体攻击、闪避或弹反规则。
 */
UCLASS(Abstract)
class ESCAPEGAME_API UEscapeGameplayAbility : public UGameplayAbility
{
	GENERATED_BODY()

public:
	UEscapeGameplayAbility();
	// 允许测试与运行时工具为瞬态 Ability 实例初始化 GAS ActorInfo。
	using UGameplayAbility::SetCurrentInfo;

	/** 硬直或死亡状态下拒绝启动战斗 Ability。 */
	virtual bool CanActivateAbility(
		const FGameplayAbilitySpecHandle Handle,
		const FGameplayAbilityActorInfo* ActorInfo,
		const FGameplayTagContainer* GameplayTags = nullptr,
		const FGameplayTagContainer* TargetTags = nullptr,
		FGameplayTagContainer* OptionalRelevantTags = nullptr) const override;

	/** 在仲裁器执行两阶段原子切招预检时，忽略即将被取消的同层主动动作标签，其余硬控/封锁严格按 GAS 规则校验。 */
	virtual bool DoesAbilitySatisfyTagRequirements(
		const UAbilitySystemComponent& AbilitySystemComponent,
		const FGameplayTagContainer* SourceTags = nullptr,
		const FGameplayTagContainer* TargetTags = nullptr,
		OUT FGameplayTagContainer* OptionalRelevantTags = nullptr) const override;

	/** 供仲裁器两阶段预检查询当前活跃能力持有的动作标签集合。 */
	const FGameplayTagContainer& GetActivationOwnedTagsForArbiter() const { return ActivationOwnedTags; }

	/** 供仲裁器两阶段预检查询当前活跃能力施加的能力阻止标签集合。 */
	const FGameplayTagContainer& GetBlockAbilitiesWithTagForArbiter() const { return BlockAbilitiesWithTag; }

	/** 当前 Ability 对应的稳定标签，用于调试和能力集合筛选。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|Ability", meta = (DisplayName = "能力标签"))
	FGameplayTag AbilityTag;

	/** 获取当前 Ability 所属的项目 ASC；ActorInfo 无效时返回 nullptr。 */
	UEscapeAbilitySystemComponent* GetEscapeAbilitySystemComponent() const;

	/** 获取当前 Ability 的 Avatar Actor；ActorInfo 无效时返回 nullptr。 */
	AActor* GetEscapeAvatarActor() const;

	/** 检查当前 Avatar 是否带有指定战斗标签。 */
	bool HasEscapeGameplayTag(const FGameplayTag& TagToCheck) const;
};
