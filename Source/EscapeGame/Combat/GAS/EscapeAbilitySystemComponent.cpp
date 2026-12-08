#include "Combat/GAS/EscapeAbilitySystemComponent.h"
#include "Combat/GAS/Abilities/EscapeExecutionAbility.h"
#include "Combat/GAS/Abilities/EscapeBuffAbility.h"
#include "Combat/GAS/Abilities/EscapeDrinkPotionAbility.h"

#include "Combat/GAS/EscapeGameplayEffectTypes.h"
#include "Combat/GAS/EscapeAttributeSet.h"
#include "Combat/GAS/Abilities/EscapeParryAbility.h"
#include "Combat/GAS/Abilities/EscapeLightComboAbility.h"
#include "Core/EscapeGameplayTags.h"
#include "Combat/Debug/CombatDebugSubsystem.h"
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
}
