#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimNotifies/AnimNotifyState.h"
#include "ANS_ComboWindow.generated.h"

/** 即时续段的输入窗口，使用 Queued 通知转发播放实例身份。 */
UCLASS(meta = (DisplayName = "连段输入窗口（即时）"))
class ESCAPEGAME_API UANS_ComboWindow : public UAnimNotifyState
{
	GENERATED_BODY()

public:
	UANS_ComboWindow();

	/** 由 Montage 队列上下文转发当前播放实例的窗口开始。 */
	virtual void NotifyBegin(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation,
		float TotalDuration, const FAnimNotifyEventReference& EventReference) override;
	/** 每帧向 CombatWindowComponent 发送连段窗口心跳脉冲。 */
	virtual void NotifyTick(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation,
		float FrameDeltaTime, const FAnimNotifyEventReference& EventReference) override;
	/** 转发原播放实例的窗口结束，由 WindowComp/Ability 关闭匹配窗口。 */
	virtual void NotifyEnd(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation,
		const FAnimNotifyEventReference& EventReference) override;
	/** 兼容轨道被切换为 BranchingPoint 时，仍从 Payload 携带真实 MontageInstanceID 开始窗口。 */
	virtual void BranchingPointNotifyBegin(FBranchingPointNotifyPayload& BranchingPointPayload) override;
	/** BranchingPoint 模式每帧发送连段窗口心跳脉冲。 */
	virtual void BranchingPointNotifyTick(FBranchingPointNotifyPayload& BranchingPointPayload, float FrameDeltaTime) override;
	/** BranchingPoint 模式关闭与开始同实例的连段窗口。 */
	virtual void BranchingPointNotifyEnd(FBranchingPointNotifyPayload& BranchingPointPayload) override;
	/** 在通知轨道显示中文名称。 */
	virtual FString GetNotifyName_Implementation() const override;

#if WITH_EDITOR
	/** 新建通知时使用 Queued，避免与同起点的检测 Branching Point 重叠。 */
	virtual void OnAnimNotifyCreatedInEditor(FAnimNotifyEvent& ContainingAnimNotifyEvent) override;
#endif
};
