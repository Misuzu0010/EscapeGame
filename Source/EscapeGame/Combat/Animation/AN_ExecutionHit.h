#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimNotifies/AnimNotify.h"
#include "AN_ExecutionHit.generated.h"

/** 放在玩家处决 Montage 的伤害帧；只转发时点，不直接修改属性。 */
UCLASS(meta = (DisplayName = "Execution Hit"))
class ESCAPEGAME_API UAN_ExecutionHit : public UAnimNotify
{
	GENERATED_BODY()

public:
	UAN_ExecutionHit();
	virtual void Notify(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation, const FAnimNotifyEventReference& EventReference) override;
	virtual FString GetNotifyName_Implementation() const override;
};
