#pragma once

#include "CoreMinimal.h"
#include "UObject/Interface.h"
#include "EscapeCombatTargetable.generated.h"

UINTERFACE(MinimalAPI, meta = (CannotImplementInterfaceInBlueprint))
class UEscapeCombatTargetable : public UInterface
{
	GENERATED_BODY()
};

/**
 * 战斗可锁定目标领域接口。
 * 解耦目标锁定系统与具体敌人类继承树，允许任意战斗实体接入硬锁定。
 */
class ESCAPEGAME_API IEscapeCombatTargetable
{
	GENERATED_BODY()

public:
	/** 当前目标是否允许被锁定（例如未禁用锁定开关）。 */
	virtual bool CanBeCombatTargeted() const = 0;

	/** 返回镜头与锁定标记共用的世界空间锁定点。 */
	virtual FVector GetCombatLockWorldLocation() const = 0;
};
