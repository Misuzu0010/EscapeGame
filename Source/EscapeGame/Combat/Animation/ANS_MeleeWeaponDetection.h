#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimNotifies/AnimNotifyState.h"
#include "ANS_MeleeWeaponDetection.generated.h"

/** 只转发 Montage 实例身份的武器近战检测窗口。 */
UCLASS(meta = (DisplayName = "近战武器检测"))
class ESCAPEGAME_API UANS_MeleeWeaponDetection : public UAnimNotifyState
{
	GENERATED_BODY()

public:
	UANS_MeleeWeaponDetection();

	/** 可选检测部位标识（如 Axe、LeftHand、Tail 或骨骼名）；留空沿用默认武器或 Boss 当前窗口全部通道。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat|Detection", meta = (DisplayName = "检测部位标识"))
	FName HitboxChannelName = NAME_None;

	/** 窗口开始时报告来源 Mesh、动画和 Montage 实例。 */
	virtual void NotifyBegin(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation,
		float TotalDuration, const FAnimNotifyEventReference& EventReference) override;
	/** 每帧发送近战检测心跳，确保非正常断播时检测盒立即关闭。 */
	virtual void NotifyTick(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation,
		float FrameDeltaTime, const FAnimNotifyEventReference& EventReference) override;
	/** 窗口结束时报告同一 Montage 实例，避免旧窗口关闭新攻击。 */
	virtual void NotifyEnd(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation,
		const FAnimNotifyEventReference& EventReference) override;
	/** Branching Point 从 Payload 直接读取实例编号，不依赖默认转发的空上下文。 */
	virtual void BranchingPointNotifyBegin(FBranchingPointNotifyPayload& BranchingPointPayload) override;
	/** Branching Point 每帧刷新近战检测窗口心跳。 */
	virtual void BranchingPointNotifyTick(FBranchingPointNotifyPayload& BranchingPointPayload, float FrameDeltaTime) override;
	/** Branching Point 关闭与开始时同一播放实例的检测窗口。 */
	virtual void BranchingPointNotifyEnd(FBranchingPointNotifyPayload& BranchingPointPayload) override;
	/** 在动画编辑器中显示可识别名称。 */
	virtual FString GetNotifyName_Implementation() const override;
};
