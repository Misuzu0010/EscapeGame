#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Combat/Attack/EscapeAttackHitReceiver.h"
#include "UObject/ObjectKey.h"
#include "EscapeAttackRuntimeComponent.generated.h"

class UEscapeAttackDetector;
class UMeshComponent;

/** 单次动作段的运行数据；只由运行组件持有，不向动画资产保存历史。 */
UCLASS()
class ESCAPEGAME_API UEscapeAttackInstance : public UObject
{
	GENERATED_BODY()
	friend class UEscapeAttackRuntimeComponent;
private:
	/** 创建后固定的攻击快照。 */
	FEscapeAttackContext Context;
	/** 本段的单播结果接收者。 */
	FOnEscapeAttackResolved OnResolved;
	/** 编排方提供的距离、角度等已有技能门禁。 */
	FEscapeAttackTargetGate TargetGate;
	/** 本段已经准入的目标，不因窗口重新开启而清空。 */
	TSet<TObjectKey<AActor>> SubmittedTargets;
	/** 本实例强持有的检测器；检测器仅弱引用接收端。 */
	UPROPERTY(Transient)
	TObjectPtr<UEscapeAttackDetector> Detector;
};

/** 角色侧持有攻击实例；不执行场景查询、伤害公式或动画状态选择。 */
UCLASS(ClassGroup = (Combat), meta = (BlueprintSpawnableComponent))
class ESCAPEGAME_API UEscapeAttackRuntimeComponent : public UActorComponent, public IEscapeAttackHitReceiver
{
	GENERATED_BODY()
public:
	UEscapeAttackRuntimeComponent();
	/** 分配新身份；段号由技能提供，不从动作 Tag 猜测。 */
	FEscapeAttackHandle CreateAttack(const FEscapeAttackContext& Context, int32 SegmentId,
		FOnEscapeAttackResolved OnResolved = FOnEscapeAttackResolved(),
		FEscapeAttackTargetGate TargetGate = FEscapeAttackTargetGate());
	/** 每实例绑定独立检测器，允许窗口关闭后再次开启同段。 */
	bool BeginDetection(const FEscapeAttackHandle& Handle, UEscapeAttackDetector* Detector);
	/** 为指定攻击创建并启动独立武器轨迹检测器，供 Ability/动画窗口适配器调用。 */
	bool BeginMeleeWeaponDetection(const FEscapeAttackHandle& Handle, UMeshComponent* WeaponMesh,
		FName StartSocket, FName EndSocket, float Radius, float MaxSampleSpacing, int32 SoftQueryBudget);
	/** 仅停止对应窗口，不清除本段去重。 */
	void EndDetection(const FEscapeAttackHandle& Handle);
	/** 先作废身份再停止检测，取消回调无法继续提交。 */
	void EndAttack(const FEscapeAttackHandle& Handle);
	/** 一次关闭全部身份，供死亡或取消编排调用。 */
	void EndAllAttacks();
	bool IsAttackActive(const FEscapeAttackHandle& Handle) const;
	virtual FEscapeAttackResult SubmitAttackCandidate(const FEscapeAttackCandidate& Candidate) override;
protected:
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
private:
	UEscapeAttackInstance* FindAttack(const FEscapeAttackHandle& Handle) const;
	bool IsCandidateActive(const FEscapeAttackCandidate& Candidate) const;
	/** 当前活动实例映射，避免每帧搜索 Ability。 */
	UPROPERTY(Transient)
	TMap<FGuid, TObjectPtr<UEscapeAttackInstance>> ActiveAttacks;
	/** 分配身份代次；Guid 保证代次回绕时也不复用实例身份。 */
	int32 NextGeneration = 0;
	/** 组件退出世界后拒绝启动，防止停止回调重建实例。 */
	bool bEndingPlay = false;
};
