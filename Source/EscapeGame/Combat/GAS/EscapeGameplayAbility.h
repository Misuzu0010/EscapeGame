#pragma once

#include "CoreMinimal.h"
#include "Abilities/GameplayAbility.h"
#include "Combat/Attack/EscapeAttackTypes.h"
#include "Combat/FSM/CombatFSMTypes.h"
#include "Engine/StreamableManager.h"
#include "GameplayTagContainer.h"
#include "EscapeGameplayAbility.generated.h"

class IEscapeCombatWeaponProvider;
class UAbilityTask_PlayMontageAndWait;
class UAnimMontage;
class UAnimSequenceBase;
class UCombatActionArbiterComponent;
class UEscapeAbilitySystemComponent;
class USkeletalMeshComponent;

/**
 * EscapeGame 的分层 GameplayAbility 基类。
 * 统一提供：
 * - 能力标签同步初始化（InitializeEscapeAbilityTags）
 * - 仲裁器权威激活门禁与两阶段原子切招标签预检
 * - ScopeLockCount > 0 延迟重入安全守卫与统一 EndAbility 钩子（根治永久激活死锁）
 * - OnGiveAbility 异步 Montage 预加载（FStreamableManager）与零卡顿解析
 * - MontageTask 启停、Arbiter 状态/BlendOut 同步与基于 IEscapeCombatWeaponProvider 的近战检测模板
 */
UCLASS(Abstract)
class ESCAPEGAME_API UEscapeGameplayAbility : public UGameplayAbility
{
	GENERATED_BODY()

public:
	UEscapeGameplayAbility();
	// 允许测试与运行时工具为瞬态 Ability 实例初始化 GAS ActorInfo。
	using UGameplayAbility::SetCurrentInfo;

	/** 授予能力时异步预加载子类声明的软引用 Montage 资产，降低首次释放同步加载卡顿。 */
	virtual void OnGiveAbility(const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilitySpec& Spec) override;

	/** 移除能力时对称释放预加载句柄。 */
	virtual void OnRemoveAbility(const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilitySpec& Spec) override;

	/** 销毁能力实例前确保释放流式预加载句柄。 */
	virtual void BeginDestroy() override;

	/** 硬直或死亡状态下拒绝启动战斗 Ability；存在仲裁器时以仲裁器状态为唯一权威。 */
	virtual bool CanActivateAbility(
		const FGameplayAbilitySpecHandle Handle,
		const FGameplayAbilityActorInfo* ActorInfo,
		const FGameplayTagContainer* GameplayTags = nullptr,
		const FGameplayTagContainer* TargetTags = nullptr,
		FGameplayTagContainer* OptionalRelevantTags = nullptr) const override;

	/** 在仲裁器执行两阶段原子切招预检时，忽略即将被取消的同层主动动作标签，其余硬控/封锁严格按 GAS 规则校验。 */
	virtual bool DoesAbilitySatisfyTagRequirements(
		const UAbilitySystemComponent& AbilitySystemComponent,
		const FGameplayTagContainer* SourceTags = nullptr,
		const FGameplayTagContainer* TargetTags = nullptr,
		OUT FGameplayTagContainer* OptionalRelevantTags = nullptr) const override;

	/** 供仲裁器两阶段预检查询当前活跃能力持有的动作标签集合。 */
	const FGameplayTagContainer& GetActivationOwnedTagsForArbiter() const { return ActivationOwnedTags; }

	/** 供仲裁器两阶段预检查询当前活跃能力施加的能力阻止标签集合。 */
	const FGameplayTagContainer& GetBlockAbilitiesWithTagForArbiter() const { return BlockAbilitiesWithTag; }

	/** 当前 Ability 对应的稳定标签，用于调试和能力集合筛选。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|Ability", meta = (DisplayName = "能力标签"))
	FGameplayTag AbilityTag;

	/** 获取当前 Ability 所属的项目 ASC；ActorInfo 无效时返回 nullptr。 */
	UEscapeAbilitySystemComponent* GetEscapeAbilitySystemComponent() const;

	/** 获取当前 Ability 的 Avatar Actor；ActorInfo 无效时返回 nullptr。 */
	AActor* GetEscapeAvatarActor() const;

	/** 检查当前 Avatar 是否带有指定战斗标签。 */
	bool HasEscapeGameplayTag(const FGameplayTag& TagToCheck) const;

protected:
	/**
	 * 统一收尾入口：先检查 ScopeLockCount > 0 并直接透传给 GAS 延迟队列，
	 * 解锁后在 bEndingEscapeAbility 作用域守卫下依次调用 OnEscapeAbilityEnd -> Super::EndAbility -> OnEscapeAbilityPostEnd。
	 */
	virtual void EndAbility(
		const FGameplayAbilitySpecHandle Handle,
		const FGameplayAbilityActorInfo* ActorInfo,
		const FGameplayAbilityActivationInfo ActivationInfo,
		bool bReplicateEndAbility,
		bool bWasCancelled) override final;

	/** 子类可覆写以在关键不可中断窗口（例如处决命中提交瞬间）延迟本次 EndAbility。 */
	virtual bool ShouldDeferEscapeAbilityEnd(bool bWasCancelled) { return false; }

	/** 在 Super::EndAbility 前执行的子类资源与任务收尾钩子（已在 ScopeLockCount==0 且重入守卫内）。 */
	virtual void OnEscapeAbilityEnd(
		const FGameplayAbilitySpecHandle Handle,
		const FGameplayAbilityActorInfo* ActorInfo,
		const FGameplayAbilityActivationInfo ActivationInfo,
		bool bReplicateEndAbility,
		bool bWasCancelled) {}

	/** 在 Super::EndAbility 释放 GAS 激活标签与任务之后执行的子类后续收尾钩子（如处决释锁、闪避接跑）。 */
	virtual void OnEscapeAbilityPostEnd(
		const FGameplayAbilitySpecHandle Handle,
		const FGameplayAbilityActorInfo* ActorInfo,
		const FGameplayAbilityActivationInfo ActivationInfo,
		bool bReplicateEndAbility,
		bool bWasCancelled) {}

	/** 子类覆写以收集授予后需要异步预加载的软引用 Montage 路径。 */
	virtual void GatherPreloadMontagePaths(TArray<FSoftObjectPath>& OutPaths) const {}

	/** 同步初始化 AbilityTag 与 GAS AssetTags，保证全部子类标签口径一致。 */
	void InitializeEscapeAbilityTags(const FGameplayTag& InAbilityTag);

	/** 查询当前是否处于基类 EndAbility 收尾作用域内，防止停播或回调重入。 */
	bool IsEndingEscapeAbility() const { return bEndingEscapeAbility; }

	/** 将有效软引用 Montage 路径去重加入预加载列表。 */
	static void AddPreloadMontagePath(TArray<FSoftObjectPath>& OutPaths, const TSoftObjectPtr<UAnimMontage>& SoftMontage);

	/** 优先返回已预加载的 Montage 指针，仅在未完成异步加载时回退同步加载。 */
	static UAnimMontage* ResolvePreloadedMontage(const TSoftObjectPtr<UAnimMontage>& SoftMontage);

	/** 释放本能力持有的异步预加载流式句柄。 */
	void ReleasePreloadedMontages();

	/** 创建标准 Montage 播放任务；调用方绑定回调后调用 ReadyForActivation()。 */
	UAbilityTask_PlayMontageAndWait* CreateAbilityMontageTask(
		UAnimMontage* Montage,
		float PlayRate = 1.f,
		FName StartSection = NAME_None,
		bool bStopWhenAbilityEnds = true,
		float AnimRootMotionTranslationScale = 1.f,
		float StartTimeSeconds = 0.f,
		bool bAllowInterruptAfterBlendOut = true);

	/** 解绑任务上的全部委托并安全结束任务（默认走 TaskOwnerEnded 正确停播归属 Montage）。 */
	void StopAbilityMontageTask(
		TObjectPtr<UAbilityTask_PlayMontageAndWait>& TaskSlot,
		bool bCallTaskOwnerEnded = true);

	/** 获取当前 Avatar 上的战斗仲裁器组件。 */
	UCombatActionArbiterComponent* GetEscapeCombatArbiter() const;

	/** 向仲裁器同步当前能力激活及对应主状态与轻击连段步数。 */
	void NotifyArbiterAbilityActivated(EMasterCombatState TargetState, int32 LightComboStep = 0);

	/** 向仲裁器通知当前动作 Montage 已进入 BlendOut 阶段，提前开放派生/移动取消。 */
	void NotifyArbiterBlendOut();

	/** 在地面出招或连段切换起手瞬间将角色水平朝向对齐至锁定目标或最近移动输入方向。 */
	void AlignAvatarFacingForAttack() const;

	/** 获取当前 Avatar 的武器与攻击运行时领域接口。 */
	IEscapeCombatWeaponProvider* GetEscapeWeaponProvider() const;

	/** 在 CanActivateAbility 等无 CurrentActorInfo 上下文中获取武器提供者领域接口。 */
	static const IEscapeCombatWeaponProvider* GetEscapeWeaponProvider(const FGameplayAbilityActorInfo* ActorInfo);

	/** 校验收到的近战检测窗口通知是否严格属于本 Ability 当前活跃播放的 Montage 实例。 */
	bool ValidateActiveMontageDetectionWindow(
		USkeletalMeshComponent* SourceMesh,
		UAnimSequenceBase* Animation,
		const UAnimMontage* ExpectedMontage,
		int32 MontageInstanceId) const;

	/** 经由 IEscapeCombatWeaponProvider 为指定攻击实例启动武器轨迹检测窗口。 */
	bool BeginWeaponMeleeDetection(const FEscapeAttackHandle& AttackHandle) const;

	/** 经由 IEscapeCombatWeaponProvider 关闭指定攻击实例的当前检测窗口（保留去重集合）。 */
	void EndWeaponMeleeDetection(const FEscapeAttackHandle& AttackHandle) const;

	/** 经由 IEscapeCombatWeaponProvider 终结并作废指定攻击实例。 */
	void EndWeaponAttack(FEscapeAttackHandle& AttackHandle) const;

private:
	/** 基类统一收尾重入守卫标记，仅在 ScopeLockCount == 0 时由 TGuardValue 作用域管理。 */
	bool bEndingEscapeAbility = false;

	/** OnGiveAbility 发起的软引用 Montage 异步预加载流式句柄，在移除或销毁时释放。 */
	TSharedPtr<FStreamableHandle> PreloadMontageHandle;
};
