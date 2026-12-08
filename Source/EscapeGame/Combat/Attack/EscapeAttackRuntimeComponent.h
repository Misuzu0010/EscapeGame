#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Combat/Attack/EscapeAttackHitReceiver.h"
#include "UObject/ObjectKey.h"
#include "EscapeAttackRuntimeComponent.generated.h"

class UEscapeAttackDetector;
class UEscapeMeleeWeaponDetector;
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
	/** 本实例强持有的一组检测器（支持多部位/多骨骼段并行扫掠并共享 SubmittedTargets 去重）；检测器仅弱引用接收端。 */
	UPROPERTY(Transient)
	TArray<TObjectPtr<UEscapeAttackDetector>> Detectors;
};

/** 角色侧持有攻击实例；按需开关 Tick、池化近战检测器并执行阵营过滤，不执行伤害公式或动画状态选择。 */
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
	/** 每实例绑定单个检测器（保留单通道语义），允许窗口关闭后再次开启同段。 */
	bool BeginDetection(const FEscapeAttackHandle& Handle, UEscapeAttackDetector* Detector);
	/** 向同一攻击实例追加并行检测器（多部位同时激活时共享 SubmittedTargets 命中去重）。 */
	bool AddDetection(const FEscapeAttackHandle& Handle, UEscapeAttackDetector* Detector);
	/** 为指定攻击从对象池复用或创建武器轨迹检测器（单通道语义），供 Ability/动画窗口适配器调用。 */
	bool BeginMeleeWeaponDetection(const FEscapeAttackHandle& Handle, UMeshComponent* WeaponMesh,
		FName StartSocket, FName EndSocket, float Radius, float MaxSampleSpacing, int32 SoftQueryBudget);
	/** 向同一攻击实例追加一个近战部位/武器轨迹检测器（允许 EndSocket 留空作单点球形扫掠），与同句柄其他部位共享去重。 */
	bool AddMeleeWeaponDetection(const FEscapeAttackHandle& Handle, UMeshComponent* WeaponMesh,
		FName StartSocket, FName EndSocket, float Radius, float MaxSampleSpacing, int32 SoftQueryBudget);
	/** 仅停止对应窗口并回收全部近战检测器至对象池，不清除本段去重集合。 */
	void EndDetection(const FEscapeAttackHandle& Handle);
	/** 先作废身份再停止检测并回收检测器，取消回调无法继续提交。 */
	void EndAttack(const FEscapeAttackHandle& Handle);
	/** 一次关闭全部身份，供死亡或取消编排调用。 */
	void EndAllAttacks();
	bool IsAttackActive(const FEscapeAttackHandle& Handle) const;
	/** 返回指定攻击实例当前处于活跃状态的检测器数量。 */
	int32 GetActiveDetectorCount(const FEscapeAttackHandle& Handle) const;
	/** 接收持续检测器生成的命中候选并统一去重、阵营过滤与伤害结算。 */
	virtual FEscapeAttackResult SubmitAttackCandidate(const FEscapeAttackCandidate& Candidate) override;
	/** 供瞬时动画判定（如 Boss AN_CombatTrace）直接喂入命中候选，共享同一去重、阵营过滤与 HitResolver 结算管线。 */
	FEscapeAttackResult SubmitDirectHitCandidate(const FEscapeAttackHandle& Handle, const FHitResult& Hit);

	/** 判断攻防双方是否属于同一阵营（防 AI 友伤，优先兼容 IGenericTeamAgentInterface）。 */
	static bool AreCombatActorsFriendly(const AActor* Attacker, const AActor* Target);

protected:
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
private:
	UEscapeAttackInstance* FindAttack(const FEscapeAttackHandle& Handle) const;
	bool IsCandidateActive(const FEscapeAttackCandidate& Candidate) const;
	/** 统一的候选验证、去重、阵营过滤、TargetGate 与 HitResolver 结算入口。 */
	FEscapeAttackResult ResolveCandidateInternal(const FEscapeAttackCandidate& Candidate, bool bRequireActiveDetector);
	/** 从对象池弹出可用近战检测器，池空时按需创建。 */
	UEscapeMeleeWeaponDetector* AcquireMeleeDetector();
	/** 内部统一的检测器挂载与启动逻辑（bAllowParallel=false 为单检测器模式，true 为多部位并行追加模式）。 */
	bool AttachAndStartDetector(const FEscapeAttackHandle& Handle, UEscapeAttackDetector* Detector, bool bAllowParallel);
	/** 内部统一的近战轨迹检测器配置与挂载辅助。 */
	bool StartMeleeWeaponDetectorInternal(const FEscapeAttackHandle& Handle, UMeshComponent* WeaponMesh,
		FName StartSocket, FName EndSocket, float Radius, float MaxSampleSpacing, int32 SoftQueryBudget, bool bAllowParallel);
	/** 停止检测器并将近战检测器归还对象池（最多保留 MaxPooledMeleeDetectors 个）。 */
	void ReleaseDetectorToPool(TObjectPtr<UEscapeAttackDetector>& DetectorSlot);
	/** 停止并回收一组检测器（先移走数组防止 Stop 回调重入读取）。 */
	void ReleaseAllDetectorsToPool(TArray<TObjectPtr<UEscapeAttackDetector>>& Detectors);
	/** 根据是否存在活跃检测器动态开启或关闭组件 Tick，闲时零开销。 */
	void UpdateTickState();

	/** 近战检测器池上限，支持多部位并发同时防止极端场景无限驻留内存。 */
	static constexpr int32 MaxPooledMeleeDetectors = 16;

	/** 当前活动实例映射，避免每帧搜索 Ability。 */
	UPROPERTY(Transient)
	TMap<FGuid, TObjectPtr<UEscapeAttackInstance>> ActiveAttacks;
	/** 池化复用的空闲近战武器检测器，消除每次攻击窗口的 UObject 分配与 GC 抖动。 */
	UPROPERTY(Transient)
	TArray<TObjectPtr<UEscapeMeleeWeaponDetector>> PooledMeleeDetectors;
	/** 分配身份代次；Guid 保证代次回绕时也不复用实例身份。 */
	int32 NextGeneration = 0;
	/** 组件退出世界后拒绝启动，防止停止回调重建实例。 */
	bool bEndingPlay = false;
};
