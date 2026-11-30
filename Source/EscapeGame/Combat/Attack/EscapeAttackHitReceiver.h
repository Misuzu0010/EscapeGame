#pragma once

#include "CoreMinimal.h"
#include "UObject/Interface.h"
#include "Combat/Attack/EscapeAttackTypes.h"
#include "EscapeAttackHitReceiver.generated.h"

UINTERFACE(MinimalAPI, meta = (CannotImplementInterfaceInBlueprint))
class UEscapeAttackHitReceiver : public UInterface
{
	GENERATED_BODY()
};

/** 检测器只依赖此接收契约，不依赖具体 Ability、旧战斗组件或数值后端。 */
class ESCAPEGAME_API IEscapeAttackHitReceiver
{
	GENERATED_BODY()

public:
	virtual FEscapeAttackResult SubmitAttackCandidate(const FEscapeAttackCandidate& Candidate) = 0;
};
