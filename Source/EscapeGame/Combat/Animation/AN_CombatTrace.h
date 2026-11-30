#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimNotifies/AnimNotify.h"
#include "AN_CombatTrace.generated.h"

/**
 * 一次性攻击 Trace Notify。
 * Notify 只报告判定时刻和伤害来源骨骼，具体 Trace、去重和伤害由 Ability 处理。
 */
UCLASS(meta = (DisplayName = "攻击检测"))
class ESCAPEGAME_API UAN_CombatTrace : public UAnimNotify
{
	GENERATED_BODY()

public:
	/** 进行攻击判定时读取的武器或角色骨骼 Socket 名称。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat|Trace", meta = (DisplayName = "伤害来源骨骼插槽"))
	FName DamageSourceBone;

	/** 动画到达判定帧时，把 Socket 名转发给 Mesh Owner 的 ASC。 */
	virtual void Notify(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation, const FAnimNotifyEventReference& EventReference) override;
	/** 在动画编辑器中显示包含 Socket 名的可识别标签。 */
	virtual FString GetNotifyName_Implementation() const override;
};
