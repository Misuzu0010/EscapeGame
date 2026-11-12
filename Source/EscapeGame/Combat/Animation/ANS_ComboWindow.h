#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimNotifies/AnimNotifyState.h"
#include "ANS_ComboWindow.generated.h"

/** 队列式连段输入窗口；只转发来源身份，不保存共享的角色或播放状态。 */
UCLASS(meta = (DisplayName = "连段输入窗口（队列）"))
class ESCAPEGAME_API UANS_ComboWindow : public UAnimNotifyState
{
	GENERATED_BODY()

public:
	UANS_ComboWindow();

	/** 由 Montage 队列上下文转发当前播放实例的窗口开始。 */
	virtual void NotifyBegin(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation,
		float TotalDuration, const FAnimNotifyEventReference& EventReference) override;
	/** 转发原播放实例的窗口结束及自然到尾标记，不用当前播放实例代替旧事件身份。 */
	virtual void NotifyEnd(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation,
		const FAnimNotifyEventReference& EventReference) override;
	/** 在通知轨道显示中文名称。 */
	virtual FString GetNotifyName_Implementation() const override;

#if WITH_EDITOR
	/** 新建通知时使用 Queued，避免与同起点的检测 Branching Point 重叠。 */
	virtual void OnAnimNotifyCreatedInEditor(FAnimNotifyEvent& ContainingAnimNotifyEvent) override;
#endif
};
