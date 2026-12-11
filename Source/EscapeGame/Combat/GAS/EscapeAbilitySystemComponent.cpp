#include "Combat/GAS/EscapeAbilitySystemComponent.h"
#include "Combat/CombatReactionProfileDataAsset.h"
#include "Combat/FSM/CombatActionArbiterComponent.h"
#include "Combat/GAS/Abilities/EscapeDeathAbility.h"
#include "Combat/GAS/Abilities/EscapeExecutionAbility.h"
#include "Combat/GAS/Abilities/EscapeBuffAbility.h"
#include "Combat/GAS/Abilities/EscapeDrinkPotionAbility.h"
#include "Combat/GAS/Abilities/EscapeHitReactAbility.h"
#include "Combat/GAS/Abilities/EscapeKnockDownAbility.h"
#include "Combat/GAS/Abilities/EscapeStunAbility.h"
#include "Combat/GAS/CombatPostureRecoveryComponent.h"
#include "Combat/GAS/EscapeGameplayEffectTypes.h"
#include "Combat/GAS/EscapeAttributeSet.h"
#include "Combat/GAS/Abilities/EscapeParryAbility.h"
#include "Combat/GAS/Abilities/EscapeLightComboAbility.h"
#include "Core/EscapeGameplayTags.h"
#include "Combat/Debug/CombatDebugSubsystem.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/Controller.h"
#include "Inventory/InventoryComponent.h"
#include "Inventory/Items/ItemAction_Boosting.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "TimerManager.h"

UEscapeAbilitySystemComponent::UEscapeAbilitySystemComponent()
{
	// 当前 Demo 为本地单机验证，ASC 不逐帧更新，也不默认开启网络复制。
	PrimaryComponentTick.bCanEverTick = false;
	SetIsReplicatedByDefault(false);
}

bool UEscapeAbilitySystemComponent::ConsumeStamina(float StaminaCost)
{
	if (!FMath::IsFinite(StaminaCost) || StaminaCost < 0.f || !GetSet<UEscapeAttributeSet>())
	{
		UE_LOG(LogTemp, Warning, TEXT("耐力消耗 Effect 应用失败：消耗量必须为有限非负数且 ASC 必须拥有 EscapeAttributeSet。"));
		return false;
	}
	if (FMath::IsNearlyZero(StaminaCost))
	{
		return true;
	}

	FGameplayEffectContextHandle Context = MakeEffectContext();
	Context.AddSourceObject(GetAvatarActor());
	FGameplayEffectSpecHandle SpecHandle = MakeOutgoingSpec(
		UEscapeStaminaCostEffect::StaticClass(), 1.f, Context);
	if (!SpecHandle.IsValid() || !SpecHandle.Data.IsValid())
	{
		UE_LOG(LogTemp, Warning, TEXT("耐力消耗 Effect 应用失败：无法创建 GameplayEffectSpec。"));
		return false;
	}

	SpecHandle.Data->SetSetByCallerMagnitude(
		EscapeGameplayTags::Data_SetByCaller_StaminaCost,
		-StaminaCost);
	const FActiveGameplayEffectHandle AppliedHandle = ApplyGameplayEffectSpecToSelf(*SpecHandle.Data.Get());
	return AppliedHandle.WasSuccessfullyApplied();
}

bool UEscapeAbilitySystemComponent::ApplyStaminaChange(float Delta)
{
	if (!FMath::IsFinite(Delta) || !GetSet<UEscapeAttributeSet>())
	{
		return false;
	}

	// 冲刺每帧更新耐力，沿用 ASC 的即时修改，避免反复分配瞬时 GameplayEffect。
	ApplyModToAttribute(UEscapeAttributeSet::GetStaminaAttribute(), EGameplayModOp::Additive, Delta);
	return true;
}

bool UEscapeAbilitySystemComponent::ApplyMaxStaminaChange(float Delta)
{
	if (!FMath::IsFinite(Delta) || !GetSet<UEscapeAttributeSet>())
	{
		return false;
	}

	ApplyModToAttribute(UEscapeAttributeSet::GetMaxStaminaAttribute(), EGameplayModOp::Additive, Delta);
	return true;
}

void UEscapeAbilitySystemComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	ActiveExecutionAbility = nullptr;
	ActiveParryAbility = nullptr;
	ActiveLightComboAbility = nullptr;
	PendingExecutionTarget = nullptr;
	PendingBuffDefinition = nullptr;
	ActiveBuffAbility = nullptr;
	PendingBuffActionId = INDEX_NONE;
	ActiveBuffActionId = INDEX_NONE;
	OnPotionCommitRequested.Unbind();
	PendingPotionInventory.Reset();
	PendingPotionReservationId.Invalidate();
	ActivePotionAbility = nullptr;
	ActivePotionReservationId.Invalidate();
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(PowerAttackReadyTimerHandle);
	}
	if (DeathDeferredTagDelegateHandle.IsValid())
	{
		RegisterGameplayTagEvent(EscapeGameplayTags::State_Lock_DeathDeferred, EGameplayTagEventType::NewOrRemoved)
			.Remove(DeathDeferredTagDelegateHandle);
		DeathDeferredTagDelegateHandle.Reset();
	}
	ClearAllHardControlMoveLocks();
	Super::EndPlay(EndPlayReason);
}

bool UEscapeAbilitySystemComponent::ApplyAttackEffectToTarget(
	UAbilitySystemComponent* TargetASC,
	float DamageMultiplier,
	float PostureDamage,
	float StaminaCost,
	AActor* EffectCauserActor,
	const FHitResult* HitResult)
{
	return SubmitCombatAttributeEffect(TargetASC, DamageMultiplier, PostureDamage, StaminaCost, 0.f, EffectCauserActor, HitResult);
}

bool UEscapeAbilitySystemComponent::ApplyExecutionDamageToTarget(UAbilitySystemComponent* TargetASC, float ExecutionDamage)
{
	return SubmitCombatAttributeEffect(TargetASC, 0.f, 0.f, 0.f, ExecutionDamage);
}

bool UEscapeAbilitySystemComponent::SubmitCombatAttributeEffect(UAbilitySystemComponent* TargetASC,
	float DamageMultiplier, float PostureDamage, float StaminaCost, float ExecutionDamage,
	AActor* EffectCauserActor, const FHitResult* HitResult)
{
	if (!IsValid(TargetASC))
	{
		UE_LOG(LogTemp, Warning, TEXT("Combat Effect 应用失败：目标 ASC 为空。"));
		return false;
	}

	if (!FMath::IsFinite(DamageMultiplier) || !FMath::IsFinite(PostureDamage) ||
		!FMath::IsFinite(StaminaCost) || !FMath::IsFinite(ExecutionDamage) ||
		!GetSet<UEscapeAttributeSet>() || !TargetASC->GetSet<UEscapeAttributeSet>())
	{
		UE_LOG(LogTemp, Warning, TEXT("Combat Effect 应用失败：数值非法或参与方缺少属性集。"));
		return false;
	}
	// 禁止负倍率或负消耗绕过专用恢复入口。
	const float SafeMultiplier = FMath::Max(0.f, DamageMultiplier);
	const float SafeExecutionDamage = FMath::Max(0.f, ExecutionDamage);
	const float SafePostureDamage = FMath::Max(0.f, PostureDamage);
	const float SafeStaminaCost = FMath::Max(0.f, StaminaCost);
	if (SafeMultiplier <= 0.f && SafeExecutionDamage <= 0.f && SafePostureDamage <= 0.f && SafeStaminaCost <= 0.f)
	{
		UE_LOG(LogTemp, Warning, TEXT("Combat Effect 应用失败：动作倍率、处决伤害、架势伤害及耐力消耗均为零。"));
		return false;
	}

	// 必须由真正攻击者的 ASC 创建 Spec，保证 Source 捕获来自攻击者而非受击者。
	FGameplayEffectContextHandle Context = MakeEffectContext();
	AActor* ResolvedInstigator = Context.GetInstigator();
	AActor* ResolvedEffectCauser = IsValid(EffectCauserActor)
		? EffectCauserActor
		: Context.GetEffectCauser();
	Context.AddInstigator(ResolvedInstigator, ResolvedEffectCauser);
	Context.AddSourceObject(ResolvedEffectCauser ? ResolvedEffectCauser : ResolvedInstigator);
	if (HitResult)
	{
		Context.AddHitResult(*HitResult, true);
	}

	// 普通攻击与处决使用不同键，架势及耐力不参与生命伤害公式。
	FGameplayEffectSpecHandle SpecHandle = MakeOutgoingSpec(
		UEscapeCombatInstantEffect::StaticClass(), 1.f, Context);
	if (!SpecHandle.IsValid() || !SpecHandle.Data.IsValid())
	{
		UE_LOG(LogTemp, Warning, TEXT("Combat Effect 应用失败：无法创建 GameplayEffectSpec。"));
		return false;
	}

	SpecHandle.Data->SetSetByCallerMagnitude(EscapeGameplayTags::Data_SetByCaller_DamageMultiplier, SafeMultiplier);
	SpecHandle.Data->SetSetByCallerMagnitude(EscapeGameplayTags::Data_SetByCaller_ExecutionDamage, SafeExecutionDamage);
	SpecHandle.Data->SetSetByCallerMagnitude(EscapeGameplayTags::Data_SetByCaller_PostureDamage, SafePostureDamage);
	SpecHandle.Data->SetSetByCallerMagnitude(EscapeGameplayTags::Data_SetByCaller_StaminaCost, SafeStaminaCost);

	const FActiveGameplayEffectHandle AppliedHandle = TargetASC->ApplyGameplayEffectSpecToSelf(*SpecHandle.Data.Get());
	// Instant Effect 不会驻留在 ActiveGameplayEffects，因此必须使用执行结果而非持久句柄有效性判断成功。
	return AppliedHandle.WasSuccessfullyApplied();
}

bool UEscapeAbilitySystemComponent::ApplyPostureRecoveryEffect(float RecoveryAmount)
{
	const float SafeRecoveryAmount = FMath::Max(0.f, RecoveryAmount);
	if (SafeRecoveryAmount <= 0.f)
	{
		UE_LOG(LogTemp, Warning, TEXT("架势恢复 Effect 应用失败：恢复量必须大于零。"));
		return false;
	}

	FGameplayEffectContextHandle Context = MakeEffectContext();
	Context.AddSourceObject(GetAvatarActor());
	FGameplayEffectSpecHandle SpecHandle = MakeOutgoingSpec(
		UEscapePostureRecoveryEffect::StaticClass(), 1.f, Context);
	if (!SpecHandle.IsValid() || !SpecHandle.Data.IsValid())
	{
		UE_LOG(LogTemp, Warning, TEXT("架势恢复 Effect 应用失败：无法创建 GameplayEffectSpec。"));
		return false;
	}

	SpecHandle.Data->SetSetByCallerMagnitude(
		EscapeGameplayTags::Data_SetByCaller_PostureRecovery,
		SafeRecoveryAmount);
	const FActiveGameplayEffectHandle AppliedHandle = ApplyGameplayEffectSpecToSelf(*SpecHandle.Data.Get());
	return AppliedHandle.WasSuccessfullyApplied();
}

bool UEscapeAbilitySystemComponent::ApplyHealthRecoveryEffect(float RecoveryAmount)
{
	const float SafeRecoveryAmount = FMath::Max(0.f, RecoveryAmount);
	if (SafeRecoveryAmount <= 0.f || !GetSet<UEscapeAttributeSet>())
	{
		UE_LOG(LogTemp, Warning, TEXT("生命恢复 Effect 应用失败：恢复量必须大于零且 ASC 必须拥有 EscapeAttributeSet。"));
		return false;
	}

	FGameplayEffectContextHandle Context = MakeEffectContext();
	Context.AddSourceObject(GetAvatarActor());
	FGameplayEffectSpecHandle SpecHandle = MakeOutgoingSpec(
		UEscapeHealthRecoveryEffect::StaticClass(), 1.f, Context);
	if (!SpecHandle.IsValid() || !SpecHandle.Data.IsValid())
	{
		UE_LOG(LogTemp, Warning, TEXT("生命恢复 Effect 应用失败：无法创建 GameplayEffectSpec。"));
		return false;
	}

	SpecHandle.Data->SetSetByCallerMagnitude(
		EscapeGameplayTags::Data_SetByCaller_HealthRecovery,
		SafeRecoveryAmount);
	const FActiveGameplayEffectHandle AppliedHandle = ApplyGameplayEffectSpecToSelf(*SpecHandle.Data.Get());
	return AppliedHandle.WasSuccessfullyApplied();
}

void UEscapeAbilitySystemComponent::BeginCombatWindow(const FGameplayTag& WindowTag)
{
	if (!WindowTag.IsValid())
	{
		UE_LOG(LogTemp, Warning, TEXT("战斗窗口开始被忽略：WindowTag 无效。"));
		return;
	}

	// 事件供当前 Ability 更新本地状态，Loose Tag 供其他 Ability 的激活条件查询。
	OnCombatWindowBegin.Broadcast(WindowTag);
	AddLooseGameplayTag(WindowTag);
#if !UE_BUILD_SHIPPING
	if (UWorld* World = GetWorld())
	{
		if (UCombatDebugSubsystem* DebugSubsystem = World->GetSubsystem<UCombatDebugSubsystem>())
		{
			DebugSubsystem->RecordCombatEvent(FString::Printf(TEXT("WindowBegin:%s"), *WindowTag.ToString()), GetAvatarActor(), nullptr);
		}
	}
#endif
}

void UEscapeAbilitySystemComponent::EndCombatWindow(const FGameplayTag& WindowTag)
{
	if (!WindowTag.IsValid())
	{
		UE_LOG(LogTemp, Warning, TEXT("战斗窗口结束被忽略：WindowTag 无效。"));
		return;
	}

	// 先通知监听者关闭局部窗口，再移除 ASC 上对外可见的窗口标签。
	OnCombatWindowEnd.Broadcast(WindowTag);
	RemoveLooseGameplayTag(WindowTag);
#if !UE_BUILD_SHIPPING
	if (UWorld* World = GetWorld())
	{
		if (UCombatDebugSubsystem* DebugSubsystem = World->GetSubsystem<UCombatDebugSubsystem>())
		{
			DebugSubsystem->RecordCombatEvent(FString::Printf(TEXT("WindowEnd:%s"), *WindowTag.ToString()), GetAvatarActor(), nullptr);
		}
	}
#endif
}

void UEscapeAbilitySystemComponent::NotifyAttackTrace(FName DamageSourceBone)
{
	OnCombatTraceRequested.Broadcast(DamageSourceBone);
}

void UEscapeAbilitySystemComponent::NotifyMeleeDetectionBegin(
	USkeletalMeshComponent* SourceMesh, UAnimSequenceBase* Animation, int32 MontageInstanceId, FName HitboxChannelName)
{
	if (IsValid(SourceMesh) && Animation && MontageInstanceId != INDEX_NONE)
	{
		OnMeleeDetectionWindowBegin.Broadcast(SourceMesh, Animation, MontageInstanceId);
		OnMeleeDetectionChannelWindowBegin.Broadcast(SourceMesh, Animation, MontageInstanceId, HitboxChannelName);
	}
}

void UEscapeAbilitySystemComponent::NotifyMeleeDetectionEnd(
	USkeletalMeshComponent* SourceMesh, UAnimSequenceBase* Animation, int32 MontageInstanceId, FName HitboxChannelName)
{
	if (IsValid(SourceMesh) && Animation && MontageInstanceId != INDEX_NONE)
	{
		OnMeleeDetectionWindowEnd.Broadcast(SourceMesh, Animation, MontageInstanceId);
		OnMeleeDetectionChannelWindowEnd.Broadcast(SourceMesh, Animation, MontageInstanceId, HitboxChannelName);
	}
}

void UEscapeAbilitySystemComponent::NotifyCombatHitResolved(const FEscapeCombatHitResolvedData& HitData)
{
	if (!IsValid(HitData.TargetActor))
	{
		UE_LOG(LogTemp, Warning, TEXT("命中结果广播被忽略：TargetActor 无效。"));
		return;
	}

	OnCombatHitResolved.Broadcast(HitData);
#if !UE_BUILD_SHIPPING
	if (UWorld* World = GetWorld())
	{
		if (UCombatDebugSubsystem* DebugSubsystem = World->GetSubsystem<UCombatDebugSubsystem>())
		{
			DebugSubsystem->RecordCombatEvent(TEXT("HitResolved"), GetAvatarActor(), HitData.TargetActor);
		}
	}
#endif
}

void UEscapeAbilitySystemComponent::RegisterActiveParryAbility(UEscapeParryAbility* ParryAbility)
{
	if (!IsValid(ParryAbility))
	{
		return;
	}

	ActiveParryAbility = ParryAbility;
}

void UEscapeAbilitySystemComponent::UnregisterActiveParryAbility(UEscapeParryAbility* ParryAbility)
{
	if (ActiveParryAbility == ParryAbility)
	{
		ActiveParryAbility = nullptr;
	}
}

bool UEscapeAbilitySystemComponent::TryHandleIncomingAttack(AActor* AttackerActor, const FGameplayTag& IncomingAttackTag)
{
	if (!ActiveParryAbility || !IsValid(AttackerActor))
	{
		return false;
	}

	const bool bSucceeded = ActiveParryAbility->NotifyParrySuccess(AttackerActor, IncomingAttackTag);
	if (bSucceeded)
	{
		// 表现通知放在原有成功处理之后，不改变弹反判定或架势结算。
		OnParrySucceeded.Broadcast(AttackerActor);
	}
	return bSucceeded;
}

void UEscapeAbilitySystemComponent::RegisterActiveLightComboAbility(UEscapeLightComboAbility* LightComboAbility)
{
	if (IsValid(LightComboAbility))
	{
		ActiveLightComboAbility = LightComboAbility;
	}
}

void UEscapeAbilitySystemComponent::UnregisterActiveLightComboAbility(UEscapeLightComboAbility* LightComboAbility)
{
	if (ActiveLightComboAbility == LightComboAbility)
	{
		ActiveLightComboAbility = nullptr;
	}
}

bool UEscapeAbilitySystemComponent::HandleLightComboInput()
{
	if (ActiveLightComboAbility)
	{
		return ActiveLightComboAbility->HandleLightAttackInput();
	}
	return false;
}

bool UEscapeAbilitySystemComponent::CanStartPowerAttack() const
{
	return !IsValid(ActiveLightComboAbility) || ActiveLightComboAbility->CanTransitionToPowerAttack();
}

void UEscapeAbilitySystemComponent::NotifyComboWindowBegin(
	USkeletalMeshComponent* SourceMesh, UAnimSequenceBase* Animation, int32 MontageInstanceId)
{
	if (IsValid(ActiveLightComboAbility))
	{
		ActiveLightComboAbility->NotifyComboWindowBegin(SourceMesh, Animation, MontageInstanceId);
	}
}

void UEscapeAbilitySystemComponent::NotifyComboWindowEnd(
	USkeletalMeshComponent* SourceMesh, UAnimSequenceBase* Animation, int32 MontageInstanceId)
{
	if (IsValid(ActiveLightComboAbility))
	{
		ActiveLightComboAbility->NotifyComboWindowEnd(SourceMesh, Animation, MontageInstanceId);
	}
}

void UEscapeAbilitySystemComponent::GrantPowerAttackReady(float DurationSeconds)
{
	// 重复授予会刷新而不是叠加资格时长，角色始终只持有一次重击资格。
	if (!HasMatchingGameplayTag(EscapeGameplayTags::Combat_PowerAttackReady))
	{
		AddLooseGameplayTag(EscapeGameplayTags::Combat_PowerAttackReady);
	}
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(PowerAttackReadyTimerHandle);
		if (DurationSeconds > 0.f)
		{
			World->GetTimerManager().SetTimer(
				PowerAttackReadyTimerHandle,
				this,
				&UEscapeAbilitySystemComponent::ClearPowerAttackReady,
				DurationSeconds,
				false);
		}
	}
}

void UEscapeAbilitySystemComponent::ClearPowerAttackReady()
{
	RemoveLooseGameplayTag(EscapeGameplayTags::Combat_PowerAttackReady);
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(PowerAttackReadyTimerHandle);
	}
}

void UEscapeAbilitySystemComponent::SetPendingExecutionTarget(AActor* TargetActor)
{
	PendingExecutionTarget = IsValid(TargetActor) ? TargetActor : nullptr;
}

bool UEscapeAbilitySystemComponent::TryReserveExecution(UEscapeExecutionAbility* ExecutionAbility)
{
	if (!IsValid(ExecutionAbility) || ActiveExecutionAbility)
	{
		return false;
	}
	ActiveExecutionAbility = ExecutionAbility;
	FGameplayTagContainer CombatTags;
	CombatTags.AddTag(EscapeGameplayTags::Ability_Combat);
	BlockAbilitiesWithTags(CombatTags);
	// 处决双人演出期间对称挂载转阶段与延迟死亡跨层锁。
	AddLooseGameplayTag(EscapeGameplayTags::State_Lock_PhaseTransition);
	AddLooseGameplayTag(EscapeGameplayTags::State_Lock_DeathDeferred);
	return true;
}

void UEscapeAbilitySystemComponent::ReleaseExecution(UEscapeExecutionAbility* ExecutionAbility)
{
	if (ActiveExecutionAbility != ExecutionAbility)
	{
		return;
	}
	ActiveExecutionAbility = nullptr;
	FGameplayTagContainer CombatTags;
	CombatTags.AddTag(EscapeGameplayTags::Ability_Combat);
	UnBlockAbilitiesWithTags(CombatTags);
	RemoveLooseGameplayTag(EscapeGameplayTags::State_Lock_PhaseTransition);
	RemoveLooseGameplayTag(EscapeGameplayTags::State_Lock_DeathDeferred);
}

bool UEscapeAbilitySystemComponent::IsExecutionLocked() const
{
	return ActiveExecutionAbility != nullptr;
}

void UEscapeAbilitySystemComponent::NotifyExecutionHit(USkeletalMeshComponent* SourceMesh, UAnimSequenceBase* Animation)
{
	if (ActiveExecutionAbility)
	{
		ActiveExecutionAbility->HandleExecutionHit(SourceMesh, Animation);
	}
}

AActor* UEscapeAbilitySystemComponent::ConsumePendingExecutionTarget()
{
	// 读取后立即清空，确保下一次处决输入不会复用过期目标。
	AActor* TargetActor = PendingExecutionTarget;
	PendingExecutionTarget = nullptr;
	return TargetActor;
}

bool UEscapeAbilitySystemComponent::StartBuffAction(
	UItemAction_Boosting* BuffDefinition,
	UInventoryComponent* Inventory,
	const FGuid& ReservationId)
{
	if (!IsValid(BuffDefinition) || ActiveBuffAbility || PendingBuffDefinition)
	{
		return false;
	}

	PendingBuffDefinition = BuffDefinition;
	PendingBuffInventory = Inventory;
	PendingBuffReservationId = ReservationId;
	PendingBuffActionId = ++NextBuffActionId;
	const int32 RequestedActionId = PendingBuffActionId;
	FGameplayTagContainer AbilityTags;
	AbilityTags.AddTag(EscapeGameplayTags::Ability_Combat_Buff);
	if (TryActivateAbilitiesByTag(AbilityTags, true) &&
		ActiveBuffAbility && ActiveBuffActionId == RequestedActionId)
	{
		return true;
	}

	if (PendingBuffActionId == RequestedActionId)
	{
		PendingBuffDefinition = nullptr;
		PendingBuffInventory.Reset();
		PendingBuffReservationId.Invalidate();
		PendingBuffActionId = INDEX_NONE;
	}
	return false;
}

bool UEscapeAbilitySystemComponent::HasPendingBuffAction() const
{
	return IsValid(PendingBuffDefinition) && PendingBuffActionId != INDEX_NONE;
}

bool UEscapeAbilitySystemComponent::NotifyPotionCommit(
	USkeletalMeshComponent* SourceMesh, UAnimSequenceBase* Animation, int32 MontageInstanceId)
{
	if (!IsValid(SourceMesh) || !Animation || MontageInstanceId == INDEX_NONE ||
		SourceMesh->GetOwner() != GetAvatarActor() || !ActivePotionAbility)
	{
		return false;
	}
	if (!OnPotionCommitRequested.IsBound())
	{
		UE_LOG(LogTemp, Warning, TEXT("喝药通知尚未连接当前喝药流程：Owner=%s；本次不应用药效或扣除物品。"),
			*GetNameSafe(GetAvatarActor()));
		return false;
	}
	return OnPotionCommitRequested.Execute(SourceMesh, Animation, MontageInstanceId);
}

bool UEscapeAbilitySystemComponent::StartPotionAction(
	UInventoryComponent* Inventory, const FGuid& ReservationId)
{
	if (!IsValid(Inventory) || !ReservationId.IsValid() || ActivePotionAbility || PendingPotionReservationId.IsValid())
	{
		return false;
	}

	PendingPotionInventory = Inventory;
	PendingPotionReservationId = ReservationId;
	FGameplayTagContainer AbilityTags;
	AbilityTags.AddTag(EscapeGameplayTags::Ability_Combat_DrinkPotion);
	if (TryActivateAbilitiesByTag(AbilityTags, true) && ActivePotionAbility &&
		ActivePotionReservationId == ReservationId)
	{
		return true;
	}

	if (PendingPotionReservationId == ReservationId)
	{
		PendingPotionInventory.Reset();
		PendingPotionReservationId.Invalidate();
	}
	return false;
}

bool UEscapeAbilitySystemComponent::ConsumePendingPotionAction(
	UEscapeDrinkPotionAbility* Ability,
	UInventoryComponent*& OutInventory,
	FGuid& OutReservationId)
{
	OutInventory = nullptr;
	OutReservationId.Invalidate();
	UInventoryComponent* Inventory = PendingPotionInventory.Get();
	if (!IsValid(Ability) || !IsValid(Inventory) || !PendingPotionReservationId.IsValid() || ActivePotionAbility)
	{
		return false;
	}

	OutInventory = Inventory;
	OutReservationId = PendingPotionReservationId;
	PendingPotionInventory.Reset();
	PendingPotionReservationId.Invalidate();
	ActivePotionAbility = Ability;
	ActivePotionReservationId = OutReservationId;
	return true;
}

void UEscapeAbilitySystemComponent::FinishPotionAction(
	UEscapeDrinkPotionAbility* Ability, const FGuid& ReservationId)
{
	if (ActivePotionAbility == Ability && ActivePotionReservationId == ReservationId)
	{
		ActivePotionAbility = nullptr;
		ActivePotionReservationId.Invalidate();
		OnPotionCommitRequested.Unbind();
	}
}

bool UEscapeAbilitySystemComponent::ConsumePendingBuffAction(
	UEscapeBuffAbility* Ability,
	UItemAction_Boosting*& OutDefinition,
	int32& OutActionId,
	UInventoryComponent*& OutInventory,
	FGuid& OutReservationId)
{
	OutDefinition = nullptr;
	OutActionId = INDEX_NONE;
	OutInventory = nullptr;
	OutReservationId.Invalidate();
	if (!IsValid(Ability) || !HasPendingBuffAction() || ActiveBuffAbility)
	{
		return false;
	}

	OutDefinition = PendingBuffDefinition;
	OutActionId = PendingBuffActionId;
	OutInventory = PendingBuffInventory.Get();
	OutReservationId = PendingBuffReservationId;
	PendingBuffDefinition = nullptr;
	PendingBuffInventory.Reset();
	PendingBuffReservationId.Invalidate();
	PendingBuffActionId = INDEX_NONE;
	ActiveBuffAbility = Ability;
	ActiveBuffActionId = OutActionId;
	return true;
}

bool UEscapeAbilitySystemComponent::NotifyBuffCommit(
	USkeletalMeshComponent* SourceMesh,
	UAnimSequenceBase* Animation,
	int32 MontageInstanceId)
{
	return ActiveBuffAbility && ActiveBuffAbility->NotifyBuffCommit(
		SourceMesh, Animation, ActiveBuffActionId, MontageInstanceId);
}

void UEscapeAbilitySystemComponent::FinishBuffAction(UEscapeBuffAbility* Ability, int32 ActionId)
{
	if (ActiveBuffAbility == Ability && ActiveBuffActionId == ActionId)
	{
		ActiveBuffAbility = nullptr;
		ActiveBuffActionId = INDEX_NONE;
	}
}

void UEscapeAbilitySystemComponent::InitializeAbilityActorInfo(AActor* InOwnerActor, AActor* InAvatarActor)
{
	if (!IsValid(InOwnerActor) || !IsValid(InAvatarActor))
	{
		UE_LOG(LogTemp, Warning, TEXT("GAS ActorInfo 初始化失败：OwnerActor=%s，AvatarActor=%s。"),
			*GetNameSafe(InOwnerActor),
			*GetNameSafe(InAvatarActor));
		return;
	}

	InitAbilityActorInfo(InOwnerActor, InAvatarActor);
	EnsurePassiveReactionAbilitiesGranted();
}

void UEscapeAbilitySystemComponent::EnsurePassiveReactionAbilitiesGranted()
{
	if (!DeathDeferredTagDelegateHandle.IsValid())
	{
		DeathDeferredTagDelegateHandle = RegisterGameplayTagEvent(
			EscapeGameplayTags::State_Lock_DeathDeferred,
			EGameplayTagEventType::NewOrRemoved).AddUObject(
				this, &UEscapeAbilitySystemComponent::HandleDeathDeferredTagChanged);
	}

	if (bPassiveReactionAbilitiesGranted)
	{
		return;
	}

	AActor* ResolvedOwner = GetOwner();
	if (!ResolvedOwner || !ResolvedOwner->HasAuthority())
	{
		return;
	}

	const TSubclassOf<UGameplayAbility> PassiveClasses[] = {
		UEscapeHitReactAbility::StaticClass(),
		UEscapeStunAbility::StaticClass(),
		UEscapeKnockDownAbility::StaticClass(),
		UEscapeDeathAbility::StaticClass()
	};

	for (const TSubclassOf<UGameplayAbility>& AbilityClass : PassiveClasses)
	{
		if (AbilityClass && !FindAbilitySpecFromClass(AbilityClass))
		{
			GiveAbility(FGameplayAbilitySpec(AbilityClass, 1, INDEX_NONE, ResolvedOwner));
		}
	}

	bPassiveReactionAbilitiesGranted = true;
}

void UEscapeAbilitySystemComponent::HandleDeathDeferredTagChanged(const FGameplayTag Tag, int32 NewCount)
{
	if (NewCount == 0 && bDeathPending && !bDeathApplied)
	{
		RequestDeathReaction(true);
	}
}

void UEscapeAbilitySystemComponent::AcquireHardControlMoveLock(FName Reason)
{
	if (Reason.IsNone())
	{
		return;
	}

	const bool bWasEmpty = HardControlMoveLockReasons.IsEmpty();
	HardControlMoveLockReasons.Add(Reason);
	if (!bWasEmpty)
	{
		return;
	}

	ACharacter* OwnerChar = Cast<ACharacter>(GetAvatarActor());
	AController* Controller = OwnerChar ? OwnerChar->GetController() : nullptr;
	if (!Controller)
	{
		return;
	}

	HardControlMoveLockController = Controller;
	Controller->SetIgnoreMoveInput(true);
}

void UEscapeAbilitySystemComponent::ReleaseHardControlMoveLock(FName Reason)
{
	if (Reason.IsNone() || HardControlMoveLockReasons.Remove(Reason) == 0)
	{
		return;
	}

	if (!HardControlMoveLockReasons.IsEmpty())
	{
		return;
	}

	if (AController* Controller = HardControlMoveLockController.Get())
	{
		Controller->SetIgnoreMoveInput(false);
	}
	HardControlMoveLockController.Reset();
}

void UEscapeAbilitySystemComponent::ClearAllHardControlMoveLocks()
{
	if (!HardControlMoveLockReasons.IsEmpty())
	{
		if (AController* Controller = HardControlMoveLockController.Get())
		{
			Controller->SetIgnoreMoveInput(false);
		}
	}
	HardControlMoveLockReasons.Reset();
	HardControlMoveLockController.Reset();
}

void UEscapeAbilitySystemComponent::CancelPassiveHitReactAbility()
{
	FGameplayTagContainer Tags;
	Tags.AddTag(EscapeGameplayTags::Ability_Reaction_HitReact);
	CancelAbilities(&Tags);
}

void UEscapeAbilitySystemComponent::CancelPassiveReactionAbilities()
{
	FGameplayTagContainer Tags;
	Tags.AddTag(EscapeGameplayTags::Ability_Reaction_HitReact);
	Tags.AddTag(EscapeGameplayTags::Ability_Reaction_Stun);
	Tags.AddTag(EscapeGameplayTags::Ability_Reaction_KnockDown);
	CancelAbilities(&Tags);
}

bool UEscapeAbilitySystemComponent::ApplyStunReaction(float Duration, bool bNotifyArbiter)
{
	if (!FMath::IsFinite(Duration) || Duration <= 0.f)
	{
		UE_LOG(LogTemp, Warning, TEXT("GAS 眩晕申请被拒绝：Duration 必须为有限正数，Duration=%.2f。"), Duration);
		return false;
	}
	if (bDeathApplied || HasMatchingGameplayTag(EscapeGameplayTags::Action_State_Dead))
	{
		return false;
	}
	if (HasMatchingGameplayTag(EscapeGameplayTags::State_Debuff_Knockdown) ||
		HasMatchingGameplayTag(EscapeGameplayTags::State_Debuff_Stun))
	{
		return false;
	}

	EnsurePassiveReactionAbilitiesGranted();

	AActor* ResolvedAvatar = GetAvatarActor() ? GetAvatarActor() : GetOwner();
	if (bNotifyArbiter && ResolvedAvatar)
	{
		if (UCombatActionArbiterComponent* Arbiter = ResolvedAvatar->FindComponentByClass<UCombatActionArbiterComponent>())
		{
			if (!Arbiter->EnterPassiveReactionState(EDamageReactionType::Stun, FGameplayTag::EmptyTag, nullptr, 0.f, false))
			{
				return false;
			}
		}
	}

	UCombatDamageReactionEventPayload* Payload = NewObject<UCombatDamageReactionEventPayload>(this);
	Payload->Selection.ReactionType = EDamageReactionType::Stun;
	Payload->StunDuration = Duration;

	FGameplayEventData EventData;
	EventData.EventTag = EscapeGameplayTags::Event_Combat_Reaction_Stun;
	EventData.Target = ResolvedAvatar;
	EventData.EventMagnitude = Duration;
	EventData.OptionalObject = Payload;

	return HandleGameplayEvent(EventData.EventTag, &EventData) > 0;
}

void UEscapeAbilitySystemComponent::RequestDeathReaction(bool bNotifyArbiter)
{
	if (bDeathApplied)
	{
		return;
	}

	if (HasMatchingGameplayTag(EscapeGameplayTags::State_Lock_DeathDeferred))
	{
		bDeathPending = true;
		bPendingKnockDownDeathContext = bPendingKnockDownDeathContext ||
			HasMatchingGameplayTag(EscapeGameplayTags::State_Debuff_Knockdown);
		if (bNotifyArbiter)
		{
			if (AActor* ResolvedAvatar = GetAvatarActor() ? GetAvatarActor() : GetOwner())
			{
				if (UCombatActionArbiterComponent* Arbiter = ResolvedAvatar->FindComponentByClass<UCombatActionArbiterComponent>())
				{
					Arbiter->RequestDeferredDeath();
				}
			}
		}
		return;
	}

	EnsurePassiveReactionAbilitiesGranted();
	bDeathPending = false;
	bPendingKnockDownDeathContext = bPendingKnockDownDeathContext ||
		HasMatchingGameplayTag(EscapeGameplayTags::State_Debuff_Knockdown);

	AActor* ResolvedAvatar = GetAvatarActor() ? GetAvatarActor() : GetOwner();
	if (bNotifyArbiter && ResolvedAvatar)
	{
		if (UCombatActionArbiterComponent* Arbiter = ResolvedAvatar->FindComponentByClass<UCombatActionArbiterComponent>())
		{
			Arbiter->EnterPassiveReactionState(EDamageReactionType::Death, FGameplayTag::EmptyTag, nullptr, 1.f, false);
		}
	}

	UCombatDamageReactionEventPayload* Payload = NewObject<UCombatDamageReactionEventPayload>(this);
	Payload->Selection.ReactionType = EDamageReactionType::Death;
	Payload->bWasKnockedDownAtDeath = bPendingKnockDownDeathContext;

	FGameplayEventData EventData;
	EventData.EventTag = EscapeGameplayTags::Event_Combat_Reaction_Death;
	EventData.Target = ResolvedAvatar;
	EventData.OptionalObject = Payload;
	HandleGameplayEvent(EventData.EventTag, &EventData);
}

bool UEscapeAbilitySystemComponent::TriggerPassiveReactionAbilityFromArbiter(
	EDamageReactionType ReactionType,
	float OptionalStunDuration)
{
	EnsurePassiveReactionAbilitiesGranted();
	AActor* ResolvedAvatar = GetAvatarActor() ? GetAvatarActor() : GetOwner();

	switch (ReactionType)
	{
	case EDamageReactionType::Death:
		RequestDeathReaction(false);
		return bDeathApplied;

	case EDamageReactionType::KnockDown:
	{
		if (HasMatchingGameplayTag(EscapeGameplayTags::State_Debuff_Knockdown))
		{
			return true;
		}
		UCombatDamageReactionEventPayload* Payload = NewObject<UCombatDamageReactionEventPayload>(this);
		Payload->Selection.ReactionType = EDamageReactionType::KnockDown;
		FGameplayEventData EventData;
		EventData.EventTag = EscapeGameplayTags::Event_Combat_Reaction_KnockDown;
		EventData.Target = ResolvedAvatar;
		EventData.OptionalObject = Payload;
		return HandleGameplayEvent(EventData.EventTag, &EventData) > 0;
	}

	case EDamageReactionType::Stun:
		return ApplyStunReaction(OptionalStunDuration > 0.f ? OptionalStunDuration : 1.0f, false);

	case EDamageReactionType::HitBreak:
	case EDamageReactionType::Block:
	case EDamageReactionType::Hit:
	{
		if ((ReactionType == EDamageReactionType::HitBreak || ReactionType == EDamageReactionType::Block) &&
			HasMatchingGameplayTag(EscapeGameplayTags::State_Control_HitReact))
		{
			CancelPassiveHitReactAbility();
		}
		UCombatDamageReactionEventPayload* Payload = NewObject<UCombatDamageReactionEventPayload>(this);
		Payload->Selection.ReactionType = ReactionType;
		FGameplayEventData EventData;
		EventData.EventTag = (ReactionType == EDamageReactionType::HitBreak)
			? EscapeGameplayTags::Event_Combat_Reaction_HitBreak
			: ((ReactionType == EDamageReactionType::Block)
				? EscapeGameplayTags::Event_Combat_Reaction_Parried
				: EscapeGameplayTags::Event_Combat_Reaction_Hit);
		EventData.Target = ResolvedAvatar;
		EventData.OptionalObject = Payload;
		return HandleGameplayEvent(EventData.EventTag, &EventData) > 0;
	}

	default:
		return false;
	}
}

void UEscapeAbilitySystemComponent::DispatchDamageReaction(
	const FCombatDamageContext& DamageContext,
	const FCombatDamageResult& DamageResult)
{
	EnsurePassiveReactionAbilitiesGranted();

	const UCombatReactionProfileDataAsset* Profile = GetReactionProfile();
	FDamageReactionSelection Selection;
	Selection.HitSize = DamageContext.HitSize;

	const bool bIsParry = DamageContext.ActionTag == EscapeGameplayTags::Ability_Combat_Parry;
	if (bIsParry && !DamageResult.bPostureDamageApplied && (!Profile || !Profile->BlockHitBreakMontage))
	{
		// 未装配被弹反后摇的角色继续沿用原规则，不为零架势伤害额外启动普通受击。
		return;
	}

	AActor* ResolvedAvatar = GetAvatarActor() ? GetAvatarActor() : GetOwner();
	const UEscapeAttributeSet* Attributes = GetSet<UEscapeAttributeSet>();
	const float CurrentPosture = Attributes ? Attributes->GetPosture() : -1.f;
	const float PreviousPosture = (CurrentPosture >= 0.f)
		? (CurrentPosture + DamageResult.ActualPostureDamage)
		: -1.f;

	UCombatPostureRecoveryComponent* PostureRecovery = ResolvedAvatar
		? ResolvedAvatar->FindComponentByClass<UCombatPostureRecoveryComponent>()
		: nullptr;
	if (PostureRecovery && Profile)
	{
		PostureRecovery->EnsurePostureThresholdDelegateBound(Profile, PreviousPosture);
	}

	Selection.Direction = UCombatReactionProfileDataAsset::ComputeHitDirection(ResolvedAvatar, DamageContext);

	const bool bPostureEnabled = Profile && Profile->bPostureReactionEnabled;
	if (bPostureEnabled && !Attributes)
	{
		UE_LOG(LogTemp, Error, TEXT("受击规则配置错误：%s 启用了架势反应，但没有可读取的 EscapeAttributeSet。"),
			*GetNameSafe(ResolvedAvatar));
	}
	if (bPostureEnabled && Attributes && PostureRecovery &&
		Profile->HitBreakThreshold > 0.f && CurrentPosture > Profile->HitBreakThreshold)
	{
		PostureRecovery->ClearHitBreakTriggered();
	}

	UCombatActionArbiterComponent* Arbiter = ResolvedAvatar
		? ResolvedAvatar->FindComponentByClass<UCombatActionArbiterComponent>()
		: nullptr;
	const float PostureRatio = (Attributes && Attributes->GetMaxPosture() > 0.f)
		? (DamageResult.ActualPostureDamage / Attributes->GetMaxPosture())
		: 0.f;

	// 全部运行态均从唯一真相源 GAS Tags 读取，彻底消除 ECharacterState 与 Arbiter 的双写分叉。
	const bool bIsDead = bDeathApplied || HasMatchingGameplayTag(EscapeGameplayTags::Action_State_Dead);
	const bool bIsKnockedDown = HasMatchingGameplayTag(EscapeGameplayTags::State_Debuff_Knockdown);
	const bool bHasStandaloneStun = HasMatchingGameplayTag(EscapeGameplayTags::State_Debuff_Stun);
	const bool bHasBlockReaction =
		HasMatchingGameplayTag(EscapeGameplayTags::State_Debuff_Parried) ||
		HasMatchingGameplayTag(EscapeGameplayTags::State_Status_Blocking);
	const bool bHasHitBreakReaction = HasMatchingGameplayTag(EscapeGameplayTags::State_Debuff_HitBreak);
	const bool bHasNormalHitReact = HasMatchingGameplayTag(EscapeGameplayTags::State_Control_HitReact);

	// 查询当前是否正在播放空中大型受击链（若被 HitBreak 打断需记录续播意图）。
	const UEscapeHitReactAbility* ActiveHitReactAbility = nullptr;
	if (const FGameplayAbilitySpec* HitReactSpec = FindAbilitySpecFromClass(UEscapeHitReactAbility::StaticClass());
		HitReactSpec && HitReactSpec->IsActive())
	{
		ActiveHitReactAbility = Cast<UEscapeHitReactAbility>(HitReactSpec->GetPrimaryInstance());
	}
	const bool bAirLargeHitActive = ActiveHitReactAbility && ActiveHitReactAbility->IsAirLargeHitActive();

	bool bResumeAirLargeHitAfterHitBreak = false;

	if (DamageResult.bKilled || (Attributes && Attributes->GetHealth() <= 0.f) || bIsDead)
	{
		if (HasMatchingGameplayTag(EscapeGameplayTags::State_Lock_DeathDeferred))
		{
			bDeathPending = true;
			bPendingKnockDownDeathContext = bPendingKnockDownDeathContext || bIsKnockedDown;
			if (Arbiter)
			{
				Arbiter->RequestDeferredDeath();
			}
			return;
		}

		const bool bWasKnockedDown = bIsKnockedDown || bPendingKnockDownDeathContext;
		Selection.ReactionType = EDamageReactionType::Death;
		if (Profile)
		{
			Selection.ReactionMontage = bWasKnockedDown
				? Profile->ResolveKnockDownDeathMontage(Selection.Direction)
				: Profile->ResolveStandingDeathMontage(Selection.HitSize);
		}

		if (Arbiter)
		{
			Arbiter->EnterPassiveReactionState(
				EDamageReactionType::Death, DamageContext.ActionTag, DamageContext.InstigatorActor, PostureRatio, false);
		}

		if (!bDeathApplied)
		{
			UCombatDamageReactionEventPayload* Payload = NewObject<UCombatDamageReactionEventPayload>(this);
			Payload->DamageContext = DamageContext;
			Payload->DamageResult = DamageResult;
			Payload->Selection = Selection;
			Payload->bWasKnockedDownAtDeath = bWasKnockedDown;

			FGameplayEventData EventData;
			EventData.EventTag = EscapeGameplayTags::Event_Combat_Reaction_Death;
			EventData.Instigator = DamageContext.InstigatorActor;
			EventData.Target = ResolvedAvatar;
			EventData.OptionalObject = Payload;
			HandleGameplayEvent(EventData.EventTag, &EventData);
		}
		else if (Selection.ReactionMontage && !bDeathMontagePlayed)
		{
			// 若 OnDeathRequested 已在同帧先完成物理停机，此处按致死受击方向/倒地上下文补播一次死亡蒙太奇。
			bDeathMontagePlayed = true;
			if (ACharacter* OwnerCharacter = Cast<ACharacter>(ResolvedAvatar))
			{
				OwnerCharacter->PlayAnimMontage(Selection.ReactionMontage);
			}
		}

		bPendingKnockDownDeathContext = false;
	}
	else if (bIsKnockedDown)
	{
		Selection.ReactionType = EDamageReactionType::KnockDown;
		Selection.bShouldStartReaction = false;
	}
	else if (bPostureEnabled && Attributes && DamageResult.bPostureDamageApplied &&
		PreviousPosture > 0.f && CurrentPosture <= 0.f &&
		(!PostureRecovery || PostureRecovery->IsKnockDownArmed()))
	{
		if (!Arbiter || Arbiter->EnterPassiveReactionState(
			EDamageReactionType::KnockDown, DamageContext.ActionTag, DamageContext.InstigatorActor, PostureRatio, false))
		{
			Selection.ReactionType = EDamageReactionType::KnockDown;

			UCombatDamageReactionEventPayload* Payload = NewObject<UCombatDamageReactionEventPayload>(this);
			Payload->DamageContext = DamageContext;
			Payload->DamageResult = DamageResult;
			Payload->Selection = Selection;

			FGameplayEventData EventData;
			EventData.EventTag = EscapeGameplayTags::Event_Combat_Reaction_KnockDown;
			EventData.Instigator = DamageContext.InstigatorActor;
			EventData.Target = ResolvedAvatar;
			EventData.OptionalObject = Payload;
			const int32 ActivatedCount = HandleGameplayEvent(EventData.EventTag, &EventData);
			if (ActivatedCount > 0)
			{
				if (PostureRecovery)
				{
					PostureRecovery->DisarmKnockDown();
				}
			}
			else
			{
				// 原子回滚：若 KnockDown 能力被标签阻断未能激活，必须撤销 Arbiter 的 KnockDown 主态以防永久硬控锁死。
				UE_LOG(LogTemp, Warning, TEXT("GAS KnockDown 激活失败（事件返回 0），已回滚 Arbiter 倒地状态：Owner=%s。"),
					*GetNameSafe(ResolvedAvatar));
				Selection.bShouldStartReaction = false;
				if (Arbiter)
				{
					Arbiter->ExitPassiveReactionState(EMasterCombatState::KnockDown);
				}
			}
		}
		else
		{
			Selection.bShouldStartReaction = false;
		}
	}
	else if (bHasStandaloneStun)
	{
		Selection.ReactionType = EDamageReactionType::Stun;
		Selection.bShouldStartReaction = false;
	}
	else if (bHasBlockReaction)
	{
		Selection.ReactionType = EDamageReactionType::Block;
		Selection.bShouldStartReaction = false;
	}
	else if (bIsParry && Profile && Profile->BlockHitBreakMontage)
	{
		Selection.ReactionType = EDamageReactionType::Block;
		Selection.ReactionMontage = Profile->BlockHitBreakMontage;
	}
	else if (bHasHitBreakReaction)
	{
		Selection.ReactionType = EDamageReactionType::HitBreak;
		Selection.bShouldStartReaction = false;
	}
	else if (bPostureEnabled && DamageResult.bPostureDamageApplied && Attributes)
	{
		if (Profile->HitBreakThreshold <= 0.f)
		{
			UE_LOG(LogTemp, Error, TEXT("受击规则配置错误：%s 启用了架势反应，但 HitBreakThreshold 未配置为正数。"),
				*GetNameSafe(ResolvedAvatar));
		}
		else if (CurrentPosture < Profile->HitBreakThreshold && PreviousPosture >= Profile->HitBreakThreshold &&
			(!PostureRecovery || !PostureRecovery->IsHitBreakTriggered()))
		{
			Selection.ReactionType = EDamageReactionType::HitBreak;
			Selection.ReactionMontage = Profile->HitBreakMontage;
			if (PostureRecovery)
			{
				PostureRecovery->MarkHitBreakTriggered();
			}
		}
	}
	else if (bHasNormalHitReact)
	{
		Selection.ReactionType = EDamageReactionType::Hit;
		Selection.bShouldStartReaction = false;
	}

	if (bHasNormalHitReact && Selection.ReactionType == EDamageReactionType::Hit)
	{
		Selection.bShouldStartReaction = false;
	}

	if (Selection.ReactionType == EDamageReactionType::Hit)
	{
		const ACharacter* OwnerCharacter = Cast<ACharacter>(ResolvedAvatar);
		const UCharacterMovementComponent* Movement = OwnerCharacter ? OwnerCharacter->GetCharacterMovement() : nullptr;
		Selection.bAirborneLargeHit = Selection.HitSize == ECombatHitSize::Large && Movement &&
			Movement->IsFalling() && Profile && Profile->HasValidAirLargeHitChain();
		if (Profile)
		{
			Selection.ReactionMontage = Selection.bAirborneLargeHit
				? Profile->AirLargeHitToAirMontage.Get()
				: Profile->ResolveDirectionalHitMontage(Selection.HitSize, Selection.Direction);
		}
	}

	if (bAirLargeHitActive && Selection.ReactionType == EDamageReactionType::Hit)
	{
		Selection.bShouldStartReaction = false;
	}
	if (bAirLargeHitActive && Selection.ReactionType == EDamageReactionType::HitBreak)
	{
		const ACharacter* OwnerCharacter = Cast<ACharacter>(ResolvedAvatar);
		const UCharacterMovementComponent* Movement = OwnerCharacter ? OwnerCharacter->GetCharacterMovement() : nullptr;
		bResumeAirLargeHitAfterHitBreak = Movement && Movement->IsFalling();
	}

	if (Selection.bShouldStartReaction &&
		(Selection.ReactionType == EDamageReactionType::Hit ||
		 Selection.ReactionType == EDamageReactionType::HitBreak ||
		 Selection.ReactionType == EDamageReactionType::Block))
	{
		if (Arbiter && !Arbiter->EnterPassiveReactionState(
			Selection.ReactionType, DamageContext.ActionTag, DamageContext.InstigatorActor, PostureRatio, false))
		{
			// 持 SuperArmor/HyperArmor/Boss 常驻基础韧性或处于处决锁定时，分流至叠加反应并保留当前动作。
			Selection.bShouldStartReaction = false;
		}
		else
		{
			// 破势或被弹反抢占常规 HitReact 时，先干净取消旧受击能力，再启动更高优先级硬直。
			if (bHasNormalHitReact &&
				(Selection.ReactionType == EDamageReactionType::HitBreak ||
				 Selection.ReactionType == EDamageReactionType::Block))
			{
				CancelPassiveHitReactAbility();
			}

			UCombatDamageReactionEventPayload* Payload = NewObject<UCombatDamageReactionEventPayload>(this);
			Payload->DamageContext = DamageContext;
			Payload->DamageResult = DamageResult;
			Payload->Selection = Selection;
			Payload->bResumeAirLargeHitAfterHitBreak = bResumeAirLargeHitAfterHitBreak;

			FGameplayEventData EventData;
			EventData.EventTag = (Selection.ReactionType == EDamageReactionType::HitBreak)
				? EscapeGameplayTags::Event_Combat_Reaction_HitBreak
				: ((Selection.ReactionType == EDamageReactionType::Block)
					? EscapeGameplayTags::Event_Combat_Reaction_Parried
					: EscapeGameplayTags::Event_Combat_Reaction_Hit);
			EventData.Instigator = DamageContext.InstigatorActor;
			EventData.Target = ResolvedAvatar;
			EventData.OptionalObject = Payload;
			const int32 ActivatedCount = HandleGameplayEvent(EventData.EventTag, &EventData);
			if (ActivatedCount <= 0)
			{
				// 原子回滚：若受击/破势/弹反后摇能力未能激活，对称释放 Arbiter 主态避免永久卡死硬控。
				Selection.bShouldStartReaction = false;
				if (Arbiter)
				{
					const EMasterCombatState ExpectedState =
						(Selection.ReactionType == EDamageReactionType::HitBreak ||
						 Selection.ReactionType == EDamageReactionType::Block)
						? EMasterCombatState::Stunned
						: EMasterCombatState::HitReact;
					Arbiter->ExitPassiveReactionState(ExpectedState);
				}
			}
		}
	}

	OnDamageReactionRequested.Broadcast(DamageContext, DamageResult);
	OnDamageReactionSelected.Broadcast(DamageContext, DamageResult, Selection);
}

void UEscapeAbilitySystemComponent::ResetPassiveReactionsForRespawn()
{
	if (ActiveDeathEffectHandle.IsValid())
	{
		RemoveActiveGameplayEffect(ActiveDeathEffectHandle);
		ActiveDeathEffectHandle.Invalidate();
	}
	// 兜底清除可能残留的死亡 GE 与散装 Action.State.Dead 标签。
	FGameplayTagContainer DeadTags;
	DeadTags.AddTag(EscapeGameplayTags::Action_State_Dead);
	RemoveActiveEffectsWithGrantedTags(DeadTags);
	SetLooseGameplayTagCount(EscapeGameplayTags::Action_State_Dead, 0);

	FGameplayTagContainer AllReactionTags;
	AllReactionTags.AddTag(EscapeGameplayTags::Ability_Reaction);
	CancelAbilities(&AllReactionTags);

	bDeathApplied = false;
	bDeathMontagePlayed = false;
	bDeathPending = false;
	bPendingKnockDownDeathContext = false;
	ClearAllHardControlMoveLocks();

	if (AActor* ResolvedAvatar = GetAvatarActor() ? GetAvatarActor() : GetOwner())
	{
		if (UCombatPostureRecoveryComponent* PostureRecovery = ResolvedAvatar->FindComponentByClass<UCombatPostureRecoveryComponent>())
		{
			PostureRecovery->ResetReactionThresholds();
		}
		if (ACharacter* OwnerCharacter = Cast<ACharacter>(ResolvedAvatar))
		{
			// 复活/重置时主动停播可能残留的死亡或倒地蒙太奇，避免复活后仍停留在倒地动作。
			OwnerCharacter->StopAnimMontage();
			if (UCharacterMovementComponent* CharMoveComp = OwnerCharacter->GetCharacterMovement();
				CharMoveComp && CharMoveComp->MovementMode == MOVE_None)
			{
				CharMoveComp->SetMovementMode(MOVE_Walking);
			}
		}
	}
}
