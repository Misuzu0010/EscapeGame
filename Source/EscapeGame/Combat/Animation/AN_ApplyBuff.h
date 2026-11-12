#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimNotifies/AnimNotify.h"
#include "AN_ApplyBuff.generated.h"

/** Buff 动画到达效果帧时，通知当前 Buff Ability 尝试提交一次效果。 */
UCLASS(meta = (DisplayName = "Apply Buff"))
class ESCAPEGAME_API UAN_ApplyBuff : public UAnimNotify
{
	GENERATED_BODY()

public:
	UAN_ApplyBuff();
	/** 在 Buff Montage 的效果帧把动画来源转发给 Mesh Owner 的 ASC。 */
	virtual void Notify(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation, const FAnimNotifyEventReference& EventReference) override;
	/** Branching Point 路径通过 Payload 提供精确的 Montage 实例编号。 */
	virtual void BranchingPointNotify(FBranchingPointNotifyPayload& BranchingPointPayload) override;
	/** 在动画编辑器中显示易识别的通知名称。 */
	virtual FString GetNotifyName_Implementation() const override;

private:
	/** 将当前动画来源和实例编号交给 ASC 校验。 */
	void DispatchBuffCommit(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation, int32 MontageInstanceId);
};
