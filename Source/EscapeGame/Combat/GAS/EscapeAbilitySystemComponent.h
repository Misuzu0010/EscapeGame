#pragma once

#include "CoreMinimal.h"
#include "AbilitySystemComponent.h"
#include "EscapeAbilitySystemComponent.generated.h"

/**
 * 项目统一使用的 AbilitySystemComponent。
 * 该类只提供项目级初始化入口，不承载具体技能或伤害业务规则。
 */
UCLASS(ClassGroup = (Combat), meta = (BlueprintSpawnableComponent))
class ESCAPEGAME_API UEscapeAbilitySystemComponent : public UAbilitySystemComponent
{
	GENERATED_BODY()

public:
	UEscapeAbilitySystemComponent();

	/** 初始化 GAS 所需的 OwnerActor 与 AvatarActor 信息。 */
	void InitializeAbilityActorInfo(AActor* OwnerActor, AActor* AvatarActor);

	/**
	 * 对指定目标应用一次战斗数值 Effect。
	 * Damage、PostureDamage 和 StaminaCost 均为非负输入，0 表示不输出该属性。
	 */
	bool ApplyCombatEffectToTarget(
		UAbilitySystemComponent* TargetASC,
		float Damage,
		float PostureDamage,
		float StaminaCost);
};
