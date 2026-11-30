#pragma once

#include "CoreMinimal.h"
#include "Combat/GAS/EscapeGameplayAbility.h"
#include "Combat/EscapeCombatType.h"
#include "Combat/Attack/EscapeAttackTypes.h"
#include "EscapePowerAttackAbility.generated.h"

class UAbilityTask_PlayMontageAndWait;
class UAnimMontage;
class UAnimSequenceBase;
class USkeletalMeshComponent;

/**
 * 轻击连招授予资格后可激活的一次性重击/终结技。
 * 负责 Ready Tag 的校验、消费和动作生命周期；命中由武器轨迹检测及统一结算入口处理。
 */
UCLASS()
class ESCAPEGAME_API UEscapePowerAttackAbility : public UEscapeGameplayAbility
{
	GENERATED_BODY()

public:
	UEscapePowerAttackAbility();

	/** 重击 Montage，具体攻击窗口由动画 Notify 配置。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|PowerAttack", meta = (DisplayName = "重击蒙太奇"))
	TSoftObjectPtr<UAnimMontage> PowerAttackMontage;

	/** 开启时必须锁定有效目标且只命中该目标；关闭后允许空挥，并按武器轨迹检测范围内的敌人。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|PowerAttack", meta = (DisplayName = "重击需要锁定目标"))
	bool bRequireLockedTarget = true;

	/** 开启时必须持有 Combat.PowerAttackReady 资格（兼容旧连招前置）；关闭后支持魂系独立 R2 重击随时释放。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|PowerAttack", meta = (DisplayName = "需要前置重击资格标签"))
	bool bRequirePowerAttackReadyTag = true;

	/** 重击耐力消耗（0 表示不额外耗耐；独立 R2 模式推荐配置为正数）。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|PowerAttack", meta = (ClampMin = "0.0", DisplayName = "耐力消耗"))
	float StaminaCost = 20.f;

	/** 未授予架势能力或仅由 PowerAttackReady 触发时使用的回退伤害倍率加成；架势派生优先读取 UEscapeStanceAbility。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|PowerAttack", meta = (ClampMin = "0.0", DisplayName = "架势衍生伤害加成"))
	float StanceDamageMultiplierBonus = 0.35f;

	/** 未授予架势能力或仅由 PowerAttackReady 触发时使用的回退架势削减加成；架势派生优先读取 UEscapeStanceAbility。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|PowerAttack", meta = (ClampMin = "0.0", DisplayName = "架势衍生削韧加成"))
	float StancePostureDamageBonus = 15.f;

	/** 重击动作倍率；基础攻击力统一来自攻击者属性集。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|PowerAttack", meta = (DisplayName = "伤害倍率"))
	float DamageMultiplier = 1.5f;

	/** 重击基础架势伤害，交由近战命中结算器使用。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|PowerAttack", meta = (DisplayName = "架势伤害"))
	float PostureDamage = 35.f;

	/** 重击显式提供的受击分档。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|PowerAttack", meta = (DisplayName = "受击分档"))
	ECombatHitSize HitSize = ECombatHitSize::Normal;

	/** 重击目标判定距离；关闭锁定要求时仍约束实际命中，单位为 Unreal Units。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|PowerAttack", meta = (ClampMin = "0.0", DisplayName = "检测距离"))
	float TraceDistance = 120.f;

	/** 判断玩家是否拥有一次性 PowerAttackReady 资格。 */
	virtual bool CanActivateAbility(
		const FGameplayAbilitySpecHandle Handle,
		const FGameplayAbilityActorInfo* ActorInfo,
		const FGameplayTagContainer* SourceTags = nullptr,
		const FGameplayTagContainer* TargetTags = nullptr,
		OUT FGameplayTagContainer* OptionalRelevantTags = nullptr) const override;

protected:
	/** 收集重击软引用 Montage 供授予时异步预加载。 */
	virtual void GatherPreloadMontagePaths(TArray<FSoftObjectPath>& OutPaths) const override;

	/** 消费 Ready 资格、绑定武器检测窗口并启动重击 Montage Task。 */
	virtual void ActivateAbility(
		const FGameplayAbilitySpecHandle Handle,
		const FGameplayAbilityActorInfo* ActorInfo,
		const FGameplayAbilityActivationInfo ActivationInfo,
		const FGameplayEventData* TriggerEventData) override;

	/** 基类统一收尾钩子：解绑 ASC 委托、销毁攻击实例并结束 Montage Task。 */
	virtual void OnEscapeAbilityEnd(
		const FGameplayAbilitySpecHandle Handle,
		const FGameplayAbilityActorInfo* ActorInfo,
		const FGameplayAbilityActivationInfo ActivationInfo,
		bool bReplicateEndAbility,
		bool bWasCancelled) override;

private:
	/** 读取当前 Ability 蓝图的类级锁定配置，不依赖运行时实例的默认值副本。 */
	bool RequiresLockedTarget() const;

	/** 读取类级配置：是否仍强依赖 Combat.PowerAttackReady 标签门禁。 */
	bool RequiresPowerAttackReadyTag() const;

	/** 检查当前耐力是否足够支付重击消耗。 */
	bool HasSufficientStamina(const UEscapeAbilitySystemComponent* ASC) const;

	/** 校验候选目标是可受击、存活且处于重击距离和前方角度内的 GAS Actor。 */
	bool IsValidPowerAttackTarget(const AActor* AvatarActor, const AActor* TargetActor) const;

	/** 解除 ASC 的武器检测窗口委托。 */
	void UnbindCombatDelegates();
	/** 结束当前重击的攻击实例及所有活动检测窗口。 */
	void EndActiveAttack();

	/** Montage 正常完成时成功结束 Ability。 */
	UFUNCTION()
	void HandleMontageCompleted();

	/** Montage 淡出回调；不重复执行收尾。 */
	UFUNCTION()
	void HandleMontageBlendOut();

	/** Montage 被打断时取消 Ability。 */
	UFUNCTION()
	void HandleMontageInterrupted();

	/** Montage Task 被取消时取消 Ability。 */
	UFUNCTION()
	void HandleMontageCancelled();

	/** 仅响应当前重击 Montage 的武器检测窗口开始。 */
	UFUNCTION()
	void HandleMeleeDetectionWindowBegin(USkeletalMeshComponent* SourceMesh, UAnimSequenceBase* Animation, int32 MontageInstanceId);

	/** 仅关闭匹配 Montage 窗口的检测采样。 */
	UFUNCTION()
	void HandleMeleeDetectionWindowEnd(USkeletalMeshComponent* SourceMesh, UAnimSequenceBase* Animation, int32 MontageInstanceId);

	/** 当前负责播放重击动作的 Montage Task。 */
	UPROPERTY()
	TObjectPtr<UAbilityTask_PlayMontageAndWait> MontageTask;

	/** 当前重击 Montage，用于拒绝其他动作发来的 Notify。 */
	UPROPERTY()
	TObjectPtr<UAnimMontage> ActivePowerAttackMontage;
	/** 要求锁定时保存通过门禁的唯一目标；自由释放时为空，不限制为单一目标。 */
	TWeakObjectPtr<AActor> PowerAttackTarget;
	/** 同一 Montage 实例的攻击句柄，跨多个检测窗口保留去重状态。 */
	FEscapeAttackHandle ActiveAttackHandle;
	/** 当前攻击窗口来源，用于精确匹配 Begin/End。 */
	TWeakObjectPtr<USkeletalMeshComponent> ActiveDetectionMesh;
	/** 当前攻击窗口所属的 Montage 资产。 */
	TWeakObjectPtr<UAnimSequenceBase> ActiveDetectionAnimation;
	/** 当前检测窗口的 Montage 实例编号，旧窗口 End 不得关闭新实例。 */
	int32 ActiveMontageInstanceId = INDEX_NONE;

	/** 本次重击激活时的实际伤害倍率（含 L2 架势或 Ready 加成）。 */
	float ActiveDamageMultiplier = 1.5f;

	/** 本次重击激活时的实际架势伤害（含 L2 架势或 Ready 加成）。 */
	float ActivePostureDamage = 35.f;
};
