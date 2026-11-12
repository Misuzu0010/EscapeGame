#pragma once

#include "CoreMinimal.h"
#include "Combat/Attack/EscapeAttackDetector.h"
#include "EscapeMeleeWeaponDetector.generated.h"

class UMeshComponent;

/** 按武器两个 Socket 的刚体轨迹采样；只生成候选，不负责伤害。 */
UCLASS()
class ESCAPEGAME_API UEscapeMeleeWeaponDetector : public UEscapeAttackDetector
{
	GENERATED_BODY()
public:
	/** 设置本次攻击的武器几何来源；来源失效或 Socket 缺失时拒绝启动。 */
	bool Configure(UMeshComponent* InWeaponMesh, FName InStartSocket, FName InEndSocket,
		float InRadius, float InMaxSampleSpacing, int32 InSoftQueryBudget);

protected:
	virtual bool OnDetectionStarted(const FEscapeAttackContext& Context) override;
	virtual void TickDetection(float DeltaSeconds) override;
	virtual void OnDetectionStopped() override;

private:
	/** 当前 Mesh 变换下的刀身端点。 */
	bool ReadCurrentPose(FVector& OutStart, FVector& OutEnd, FTransform& OutComponentTransform) const;
	/** 查询姿态间连续插值并沿刀身取样，超软预算时记录警告但不降采样。 */
	void SweepPoseInterval(const FTransform& FromTransform, const FVector& FromStartLocal,
		const FVector& FromEndLocal, const FTransform& ToTransform, const FVector& ToStartLocal,
		const FVector& ToEndLocal);
	/** 对一个球形采样点的帧间路径执行 Sweep。 */
	void SweepPointPath(const FVector& From, const FVector& To);

	/** 装备提供的真实武器 Mesh，不回退到角色骨骼或前向线段。 */
	TWeakObjectPtr<UMeshComponent> WeaponMesh;
	/** 沿刀身靠近刀柄一端的 Socket。 */
	FName StartSocket;
	/** 沿刀身靠近刀尖一端的 Socket。 */
	FName EndSocket;
	/** 刀身轨迹球形查询半径。 */
	float Radius = 8.f;
	/** 轨迹任意相邻采样点最大间距，单位 Unreal Units。 */
	float MaxSampleSpacing = 10.f;
	/** 每帧建议查询预算；超过时仅告警，不截断覆盖。 */
	int32 SoftQueryBudget = 256;
	/** 上一帧武器 Mesh 刚体变换。 */
	FTransform PreviousTransform = FTransform::Identity;
	/** 上一采样时刀身两端 Socket 的组件空间位置，覆盖骨骼动画引起的局部运动。 */
	FVector PreviousStartLocal = FVector::ZeroVector;
	FVector PreviousEndLocal = FVector::ZeroVector;
	/** 当前帧实际执行的 Sweep 数。 */
	int32 FrameQueryCount = 0;
	/** 当前检测窗口内实际执行的 Sweep 总数。 */
	int64 WindowQueryCount = 0;
	/** 当前检测窗口内单帧 Sweep 数峰值。 */
	int32 PeakFrameQueryCount = 0;
	/** 当前窗口是否曾超过软预算。 */
	bool bWindowExceededSoftBudget = false;
	/** 当前攻击者，用于忽略自身碰撞。 */
	TWeakObjectPtr<AActor> Attacker;
};
