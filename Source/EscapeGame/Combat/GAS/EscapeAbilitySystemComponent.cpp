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

UEscapeAbilitySystemComponent::UEscapeAbilitySystemComponent()
{
	// 当前 Demo 为本地单机验证，ASC 不逐帧更新，也不默认开启网络复制。
	PrimaryComponentTick.bCanEverTick = false;
	SetIsReplicatedByDefault(false);
}

void UEscapeAbilitySystemComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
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

bool UEscapeAbilitySystemComponent::ApplyCombatEffectToTarget(
	UAbilitySystemComponent* TargetASC,
	float Damage,
	float PostureDamage,
	float StaminaCost,
	AActor* InstigatorActor,
	AActor* EffectCauserActor,
	const FHitResult* HitResult)
{
	if (!IsValid(TargetASC))
	{
		UE_LOG(LogTemp, Warning, TEXT("Combat Effect 应用失败：目标 ASC 为空。"));
		return false;
	}

	// 统一在 Effect 边界收敛输入，避免调用方用负伤害意外实现治疗或资源返还。
	const float SafeDamage = FMath::Max(0.f, Damage);
	const float SafePostureDamage = FMath::Max(0.f, PostureDamage);
	const float SafeStaminaCost = FMath::Max(0.f, StaminaCost);
	if (SafeDamage <= 0.f && SafePostureDamage <= 0.f && SafeStaminaCost <= 0.f)
	{
		UE_LOG(LogTemp, Warning, TEXT("Combat Effect 应用失败：Damage、PostureDamage 和 StaminaCost 均为零。"));
		return false;
	}

	// 默认 Context 来自当前 ASC；受击兼容入口可传入真正攻击者，覆盖目标 ASC 的默认 Owner/Avatar。
	FGameplayEffectContextHandle Context = MakeEffectContext();
	AActor* DefaultInstigator = Context.GetInstigator();
	AActor* DefaultEffectCauser = Context.GetEffectCauser();
	AActor* ResolvedInstigator = IsValid(InstigatorActor)
		? InstigatorActor
		: DefaultInstigator;
	AActor* ResolvedEffectCauser = IsValid(EffectCauserActor)
		? EffectCauserActor
		: (IsValid(InstigatorActor) ? InstigatorActor : DefaultEffectCauser);
	Context.AddInstigator(ResolvedInstigator, ResolvedEffectCauser);
	Context.AddSourceObject(ResolvedEffectCauser ? ResolvedEffectCauser : ResolvedInstigator);
	if (HitResult)
	{
		Context.AddHitResult(*HitResult, true);
	}

	// 三项数值通过 SetByCaller 交给统一 ExecutionCalculation。
	FGameplayEffectSpecHandle SpecHandle = MakeOutgoingSpec(
		UEscapeCombatInstantEffect::StaticClass(), 1.f, Context);
	if (!SpecHandle.IsValid() || !SpecHandle.Data.IsValid())
	{
		UE_LOG(LogTemp, Warning, TEXT("Combat Effect 应用失败：无法创建 GameplayEffectSpec。"));
		return false;
	}

	SpecHandle.Data->SetSetByCallerMagnitude(EscapeGameplayTags::Data_SetByCaller_Damage, SafeDamage);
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
	if (UWorld* World = GetWorld())
	{
		if (UCombatDebugSubsystem* DebugSubsystem = World->GetSubsystem<UCombatDebugSubsystem>())
		{
			DebugSubsystem->RecordCombatEvent(FString::Printf(TEXT("WindowBegin:%s"), *WindowTag.ToString()), GetAvatarActor(), nullptr);
		}
	}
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
	if (UWorld* World = GetWorld())
	{
		if (UCombatDebugSubsystem* DebugSubsystem = World->GetSubsystem<UCombatDebugSubsystem>())
		{
			DebugSubsystem->RecordCombatEvent(FString::Printf(TEXT("WindowEnd:%s"), *WindowTag.ToString()), GetAvatarActor(), nullptr);
		}
	}
}

void UEscapeAbilitySystemComponent::NotifyAttackTrace(FName DamageSourceBone)
{
	OnCombatTraceRequested.Broadcast(DamageSourceBone);
}

void UEscapeAbilitySystemComponent::NotifyMeleeDetectionBegin(
	USkeletalMeshComponent* SourceMesh, UAnimSequenceBase* Animation, int32 MontageInstanceId)
{
	if (IsValid(SourceMesh) && Animation && MontageInstanceId != INDEX_NONE)
	{
		OnMeleeDetectionWindowBegin.Broadcast(SourceMesh, Animation, MontageInstanceId);
	}
}

void UEscapeAbilitySystemComponent::NotifyMeleeDetectionEnd(
	USkeletalMeshComponent* SourceMesh, UAnimSequenceBase* Animation, int32 MontageInstanceId)
{
	if (IsValid(SourceMesh) && Animation && MontageInstanceId != INDEX_NONE)
	{
		OnMeleeDetectionWindowEnd.Broadcast(SourceMesh, Animation, MontageInstanceId);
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
	if (UWorld* World = GetWorld())
	{
		if (UCombatDebugSubsystem* DebugSubsystem = World->GetSubsystem<UCombatDebugSubsystem>())
		{
			DebugSubsystem->RecordCombatEvent(TEXT("HitResolved"), GetAvatarActor(), HitData.TargetActor);
		}
	}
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

	return ActiveParryAbility->NotifyParrySuccess(AttackerActor, IncomingAttackTag);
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

void UEscapeAbilitySystemComponent::QueueLightComboInput()
{
	if (ActiveLightComboAbility)
	{
		ActiveLightComboAbility->QueueLightAttackInput();
	}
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
	USkeletalMeshComponent* SourceMesh, UAnimSequenceBase* Animation, int32 MontageInstanceId, bool bReachedEnd)
{
	if (IsValid(ActiveLightComboAbility))
	{
		ActiveLightComboAbility->NotifyComboWindowEnd(SourceMesh, Animation, MontageInstanceId, bReachedEnd);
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

bool UEscapeAbilitySystemComponent::StartBuffAction(UItemAction_Boosting* BuffDefinition)
{
	if (!IsValid(BuffDefinition) || ActiveBuffAbility || PendingBuffDefinition)
	{
		return false;
	}

	PendingBuffDefinition = BuffDefinition;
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
	int32& OutActionId)
{
	OutDefinition = nullptr;
	OutActionId = INDEX_NONE;
	if (!IsValid(Ability) || !HasPendingBuffAction() || ActiveBuffAbility)
	{
		return false;
	}

	OutDefinition = PendingBuffDefinition;
	OutActionId = PendingBuffActionId;
	PendingBuffDefinition = nullptr;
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
