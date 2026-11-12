#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimNotifies/AnimNotify.h"
#include "AN_UsePotion.generated.h"

/** 喝药动画到达提交帧时转发请求；药效、扣除和去重由当前喝药流程处理。 */
UCLASS(meta = (DisplayName = "Use Potion"))
class ESCAPEGAME_API UAN_UsePotion : public UAnimNotify
{
	GENERATED_BODY()

public:
	UAN_UsePotion();

	/** 普通通知路径只在携带 Montage 实例上下文时转发。 */
	virtual void Notify(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation, const FAnimNotifyEventReference& EventReference) override;
	/** 原生 Branching Point 路径携带精确的 Montage 实例编号。 */
	virtual void BranchingPointNotify(FBranchingPointNotifyPayload& BranchingPointPayload) override;
	/** 动画编辑器中的通知显示名称。 */
	virtual FString GetNotifyName_Implementation() const override;

private:
	/** 仅转发运行中角色的提交信号，不直接访问背包或修改属性。 */
	void DispatchPotionCommit(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation, int32 MontageInstanceId);
};
