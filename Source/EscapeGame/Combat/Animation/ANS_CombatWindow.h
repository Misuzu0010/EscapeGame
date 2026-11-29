#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimNotifies/AnimNotifyState.h"
#include "GameplayTagContainer.h"
#include "ANS_CombatWindow.generated.h"

/**
 * 通用战斗窗口 NotifyState。
 * 它只把动画时间点转发给 ASC，不直接决定伤害、状态或 Ability 激活结果。
 */
UCLASS(meta = (DisplayName = "战斗窗口"))
class ESCAPEGAME_API UANS_CombatWindow : public UAnimNotifyState
{
	GENERATED_BODY()

public:
	UANS_CombatWindow();

	/** 当前 NotifyState 代表的窗口标签，例如 Combo、DodgeIFrame 或 Parry。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat|Window", meta = (DisplayName = "战斗窗口标签"))
	FGameplayTag WindowTag;

	/** NotifyState 开始时通知窗口组件（并兼容降级到 ASC）打开 WindowTag 对应窗口。 */
	virtual void NotifyBegin(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation, float TotalDuration, const FAnimNotifyEventReference& EventReference) override;
	/** 每帧发送带 MontageInstanceId 的心跳脉冲，防止跳切或打断遗留幽灵标签。 */
	virtual void NotifyTick(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation, float FrameDeltaTime, const FAnimNotifyEventReference& EventReference) override;
	/** NotifyState 结束时关闭匹配的 WindowTag 对应窗口。 */
	virtual void NotifyEnd(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation, const FAnimNotifyEventReference& EventReference) override;
	/** Branching Point 直接从 Payload 携带真实 MontageInstanceID 开始窗口。 */
	virtual void BranchingPointNotifyBegin(FBranchingPointNotifyPayload& BranchingPointPayload) override;
	/** Branching Point 每帧心跳刷新窗口，解决原实现未覆写导致的 InstanceId 丢失问题。 */
	virtual void BranchingPointNotifyTick(FBranchingPointNotifyPayload& BranchingPointPayload, float FrameDeltaTime) override;
	/** Branching Point 精确关闭与开始同实例的战斗窗口。 */
	virtual void BranchingPointNotifyEnd(FBranchingPointNotifyPayload& BranchingPointPayload) override;
	/** 在动画编辑器中显示包含 WindowTag 的可识别标签。 */
	virtual FString GetNotifyName_Implementation() const override;
};
