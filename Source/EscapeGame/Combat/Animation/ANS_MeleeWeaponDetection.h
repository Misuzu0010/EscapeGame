#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimNotifies/AnimNotifyState.h"
#include "ANS_MeleeWeaponDetection.generated.h"

/** 只转发 Montage 实例身份的武器近战检测窗口。 */
UCLASS(meta = (DisplayName = "Melee Weapon Detection"))
class ESCAPEGAME_API UANS_MeleeWeaponDetection : public UAnimNotifyState
{
	GENERATED_BODY()

public:
	UANS_MeleeWeaponDetection();

	/** 窗口开始时报告来源 Mesh、动画和 Montage 实例。 */
	virtual void NotifyBegin(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation,
		float TotalDuration, const FAnimNotifyEventReference& EventReference) override;
	/** 窗口结束时报告同一 Montage 实例，避免旧窗口关闭新攻击。 */
	virtual void NotifyEnd(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation,
		const FAnimNotifyEventReference& EventReference) override;
	/** Branching Point 从 Payload 直接读取实例编号，不依赖默认转发的空上下文。 */
	virtual void BranchingPointNotifyBegin(FBranchingPointNotifyPayload& BranchingPointPayload) override;
	/** Branching Point 关闭与开始时同一播放实例的检测窗口。 */
	virtual void BranchingPointNotifyEnd(FBranchingPointNotifyPayload& BranchingPointPayload) override;
	/** 在动画编辑器中显示可识别名称。 */
	virtual FString GetNotifyName_Implementation() const override;
};
