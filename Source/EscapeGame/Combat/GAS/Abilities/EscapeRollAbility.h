#pragma once

#include "CoreMinimal.h"
#include "Combat/GAS/Abilities/EscapeDodgeAbility.h"
#include "EscapeRollAbility.generated.h"

/** 八向翻滚复用闪避的成本、窗口、方向选择与对称清理，只更换动作配置。 */
UCLASS()
class ESCAPEGAME_API UEscapeRollAbility : public UEscapeDodgeAbility
{
	GENERATED_BODY()
public:
	UEscapeRollAbility();
	/** 翻滚仅在可行走地面启动；空中仍由原有跳跃/攻击处理。 */
	virtual bool CanActivateAbility(const FGameplayAbilitySpecHandle Handle,
		const FGameplayAbilityActorInfo* ActorInfo, const FGameplayTagContainer* SourceTags = nullptr,
		const FGameplayTagContainer* TargetTags = nullptr,
		FGameplayTagContainer* OptionalRelevantTags = nullptr) const override;
};
