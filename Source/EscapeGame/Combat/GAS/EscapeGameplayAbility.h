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

	/** 当前 Ability 对应的稳定标签，用于调试和能力集合筛选。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|Ability")
	FGameplayTag AbilityTag;

	/** 获取当前 Ability 所属的项目 ASC；ActorInfo 无效时返回 nullptr。 */
	UEscapeAbilitySystemComponent* GetEscapeAbilitySystemComponent() const;

	/** 获取当前 Ability 的 Avatar Actor；ActorInfo 无效时返回 nullptr。 */
	AActor* GetEscapeAvatarActor() const;

	/** 检查当前 Avatar 是否带有指定战斗标签。 */
	bool HasEscapeGameplayTag(const FGameplayTag& TagToCheck) const;
};
