#include "Combat/GAS/EscapeAbilitySystemComponent.h"

#include "Combat/GAS/EscapeGameplayEffectTypes.h"
#include "Combat/GAS/Abilities/EscapeParryAbility.h"
#include "Combat/GAS/Abilities/EscapeLightComboAbility.h"
#include "Core/EscapeGameplayTags.h"
#include "Combat/Debug/CombatDebugSubsystem.h"

UEscapeAbilitySystemComponent::UEscapeAbilitySystemComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
	SetIsReplicatedByDefault(false);
}

void UEscapeAbilitySystemComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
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
	float StaminaCost)
{
	if (!IsValid(TargetASC))
	{
		UE_LOG(LogTemp, Warning, TEXT("Combat Effect 应用失败：目标 ASC 为空。"));
		return false;
	}

	const float SafeDamage = FMath::Max(0.f, Damage);
	const float SafePostureDamage = FMath::Max(0.f, PostureDamage);
	const float SafeStaminaCost = FMath::Max(0.f, StaminaCost);
	if (SafeDamage <= 0.f && SafePostureDamage <= 0.f && SafeStaminaCost <= 0.f)
	{
		UE_LOG(LogTemp, Warning, TEXT("Combat Effect 应用失败：Damage、PostureDamage 和 StaminaCost 均为零。"));
		return false;
	}

	FGameplayEffectContextHandle Context = MakeEffectContext();
	Context.AddSourceObject(GetAvatarActor());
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
	return AppliedHandle.IsValid();
}

void UEscapeAbilitySystemComponent::BeginCombatWindow(const FGameplayTag& WindowTag)
{
	if (!WindowTag.IsValid())
	{
		UE_LOG(LogTemp, Warning, TEXT("战斗窗口开始被忽略：WindowTag 无效。"));
		return;
	}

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

bool UEscapeAbilitySystemComponent::TryHandleIncomingAttack(AActor* AttackerActor)
{
	if (!ActiveParryAbility || !IsValid(AttackerActor))
	{
		return false;
	}

	return ActiveParryAbility->NotifyParrySuccess(AttackerActor);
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

void UEscapeAbilitySystemComponent::GrantPowerAttackReady(float DurationSeconds)
{
	AddLooseGameplayTag(EscapeGameplayTags::Combat_PowerAttackReady);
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

AActor* UEscapeAbilitySystemComponent::ConsumePendingExecutionTarget()
{
	AActor* TargetActor = PendingExecutionTarget;
	PendingExecutionTarget = nullptr;
	return TargetActor;
}

void UEscapeAbilitySystemComponent::InitializeAbilityActorInfo(AActor* OwnerActor, AActor* AvatarActor)
{
	if (!IsValid(OwnerActor) || !IsValid(AvatarActor))
	{
		UE_LOG(LogTemp, Warning, TEXT("GAS ActorInfo 初始化失败：OwnerActor=%s，AvatarActor=%s。"),
			*GetNameSafe(OwnerActor),
			*GetNameSafe(AvatarActor));
		return;
	}

	InitAbilityActorInfo(OwnerActor, AvatarActor);
}
