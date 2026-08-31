#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimNotifies/AnimNotify.h"
#include "AN_CombatTrace.generated.h"

/**
 * 一次性攻击 Trace Notify。
 * Notify 只报告判定时刻和伤害来源骨骼，具体 Trace、去重和伤害由 Ability 处理。
 */
UCLASS(meta = (DisplayName = "Combat Trace"))
class ESCAPEGAME_API UAN_CombatTrace : public UAnimNotify
{
	GENERATED_BODY()

public:
	/** 进行攻击判定时读取的武器或角色骨骼 Socket 名称。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat|Trace")
	FName DamageSourceBone;

	virtual void Notify(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation, const FAnimNotifyEventReference& EventReference) override;
	virtual FString GetNotifyName_Implementation() const override;
};
