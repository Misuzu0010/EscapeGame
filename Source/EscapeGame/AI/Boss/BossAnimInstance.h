#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimInstance.h"
#include "BossAnimInstance.generated.h"

class ACharacter;
class UBossTacticalBrainComponent;
class UCombatActionArbiterComponent;

/**
 * Boss 专用线程安全动画实例基类。
 * 在 GameThread 的 NativeUpdateAnimation 提取角色速度与主态，在 WorkerThread 仅读取缓存标量驱动 2D 步态混合空间。
 */
UCLASS()
class ESCAPEGAME_API UBossAnimInstance : public UAnimInstance
{
	GENERATED_BODY()

public:
	virtual void NativeInitializeAnimation() override;
	virtual void NativeUpdateAnimation(float DeltaSeconds) override;
	virtual void NativeThreadSafeUpdateAnimation(float DeltaSeconds) override;

	/** 角色局部前向速度（厘米/秒，前正后负，驱动 2D BlendSpace Y 轴）。 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Boss|Locomotion", meta = (DisplayName = "前向速度"))
	float ForwardSpeed = 0.f;

	/** 角色局部右向速度（厘米/秒，右正左负，驱动 2D BlendSpace X 轴）。 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Boss|Locomotion", meta = (DisplayName = "横向速度"))
	float RightSpeed = 0.f;

	/** 水平合速度（厘米/秒）。 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Boss|Locomotion", meta = (DisplayName = "地面速度"))
	float GroundSpeed = 0.f;

	/** 当前是否处于水平移动状态。 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Boss|Locomotion", meta = (DisplayName = "是否移动中"))
	bool bIsMoving = false;

	/** 当前是否已死亡。 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Boss|State", meta = (DisplayName = "是否已死亡"))
	bool bIsDead = false;

	/** 当前是否处于第三阶段狂暴态。 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Boss|State", meta = (DisplayName = "是否第三阶段"))
	bool bIsPhase3 = false;

private:
	/** 缓存宿主引用（仅在 GameThread 访问）。 */
	TWeakObjectPtr<ACharacter> CachedCharacter;
	TWeakObjectPtr<UCombatActionArbiterComponent> CachedArbiter;
	TWeakObjectPtr<UBossTacticalBrainComponent> CachedBrain;

	/** GameThread 采样的原始目标值，供 WorkerThread 平滑插值。 */
	FVector CachedWorldVelocity = FVector::ZeroVector;
	FVector CachedActorForward = FVector::ForwardVector;
	FVector CachedActorRight = FVector::RightVector;
	bool bCachedDead = false;
	bool bCachedPhase3 = false;
};
