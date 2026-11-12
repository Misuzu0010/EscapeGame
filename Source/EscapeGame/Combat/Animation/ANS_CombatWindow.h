#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimNotifies/AnimNotifyState.h"
#include "GameplayTagContainer.h"
#include "ANS_CombatWindow.generated.h"

/**
 * 通用战斗窗口 NotifyState。
 * 它只把动画时间点转发给 ASC，不直接决定伤害、状态或 Ability 激活结果。
 */
UCLASS(meta = (DisplayName = "Combat Window"))
class ESCAPEGAME_API UANS_CombatWindow : public UAnimNotifyState
{
	GENERATED_BODY()

public:
	UANS_CombatWindow();

	/** 当前 NotifyState 代表的窗口标签，例如 Combo、DodgeIFrame 或 Parry。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat|Window")
	FGameplayTag WindowTag;

	/** NotifyState 开始时通知 ASC 打开 WindowTag 对应窗口。 */
	virtual void NotifyBegin(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation, float TotalDuration, const FAnimNotifyEventReference& EventReference) override;
	/** NotifyState 结束时通知 ASC 关闭 WindowTag 对应窗口。 */
	virtual void NotifyEnd(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation, const FAnimNotifyEventReference& EventReference) override;
	/** 在动画编辑器中显示包含 WindowTag 的可识别标签。 */
	virtual FString GetNotifyName_Implementation() const override;
};
