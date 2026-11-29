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
