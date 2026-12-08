#pragma once

#include "CoreMinimal.h"
#include "AI/AICharacter_1.h"
#include "EscapeBossCharacter.generated.h"

class UBossTacticalBrainComponent;

/**
 * 首领角色专用 C++ 基类（继承 AAICharacter_1 的 4 层同构 FSM/GAS 底座）。
 * 在不增加普通小怪组件负担的前提下，为 Boss 默认挂载数据驱动的 UBossTacticalBrainComponent 战术大脑。
 */
UCLASS()
class ESCAPEGAME_API AEscapeBossCharacter : public AAICharacter_1
{
	GENERATED_BODY()

public:
	AEscapeBossCharacter();

	/** 返回 Boss 挂载的战术决策大脑组件。 */
	UFUNCTION(BlueprintPure, Category = "Combat|Boss")
	UBossTacticalBrainComponent* GetTacticalBrainComponent() const { return TacticalBrainComp; }

	/** Boss 战术决策大脑：托管加权选招、SetCoolTime 冷却降权、拟人延迟读指令与招中动态派生。 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Combat|Boss", meta = (DisplayName = "Boss战术大脑组件"))
	TObjectPtr<UBossTacticalBrainComponent> TacticalBrainComp;
};
