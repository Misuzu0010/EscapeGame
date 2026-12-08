#pragma once

#include "CoreMinimal.h"
#include "Combat/Attack/EscapeAttackDetector.h"
#include "EscapeMeleeWeaponDetector.generated.h"

class UMeshComponent;

/** 按武器两个 Socket 的刚体轨迹沿刀身胶囊体插值 Sweep；只生成候选，不负责伤害。 */
UCLASS()
class ESCAPEGAME_API UEscapeMeleeWeaponDetector : public UEscapeAttackDetector
{
	GENERATED_BODY()
public:
	/** 设置本次攻击的武器/部位几何来源；允许 EndSocket 留空以退化为单骨骼球形扫掠，来源失效或 Socket 缺失时拒绝启动。 */
	bool Configure(UMeshComponent* InWeaponMesh, FName InStartSocket, FName InEndSocket,
		float InRadius, float InMaxSampleSpacing, int32 InSoftQueryBudget);

protected:
	virtual bool OnDetectionStarted(const FEscapeAttackContext& Context) override;
	virtual void TickDetection(float DeltaSeconds) override;
	virtual void OnDetectionStopped() override;

private:
	/** 当前 Mesh 变换下的刀身端点。 */
	bool ReadCurrentPose(FVector& OutStart, FVector& OutEnd, FTransform& OutComponentTransform) const;
	/** 在相邻两帧姿态间做连续时间切片，每个切片用沿刀身对齐的单次胶囊体 Sweep 覆盖整段刀锋。 */
	void SweepPoseInterval(const FTransform& FromTransform, const FVector& FromStartLocal,
		const FVector& FromEndLocal, const FTransform& ToTransform, const FVector& ToStartLocal,
		const FVector& ToEndLocal);
	/** 执行一次沿刀身胶囊体（退化为点时回退球体）的帧间 Sweep 查询并上报命中候选。 */
	void SweepBladeCapsule(const FVector& PrevStart, const FVector& PrevEnd,
		const FVector& CurrStart, const FVector& CurrEnd);

	/** 单帧近战物理查询硬上限，防止极端卡顿帧或异常缩放触发物理引擎雪崩。 */
	static constexpr int32 MaxFrameQueryHardCap = 64;

	/** 装备提供的真实武器 Mesh，不回退到角色骨骼或前向线段。 */
	TWeakObjectPtr<UMeshComponent> WeaponMesh;
	/** 沿刀身靠近刀柄一端的 Socket。 */
	FName StartSocket;
	/** 沿刀身靠近刀尖一端的 Socket。 */
	FName EndSocket;
	/** 刀身胶囊体查询半径。 */
	float Radius = 8.f;
	/** 相邻时间切片最大弧长间距，单位 Unreal Units。 */
	float MaxSampleSpacing = 10.f;
	/** 每帧建议查询预算；超过时仅告警，超硬上限时截断保护。 */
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
	/** 当前窗口是否曾触及单帧硬上限保护。 */
	bool bWindowHitHardCap = false;
	/** 当前攻击者，用于忽略自身碰撞。 */
	TWeakObjectPtr<AActor> Attacker;
};
