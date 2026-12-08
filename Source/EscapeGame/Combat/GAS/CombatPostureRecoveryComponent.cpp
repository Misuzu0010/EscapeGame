#include "Combat/GAS/CombatPostureRecoveryComponent.h"

#include "Combat/GAS/EscapeAbilitySystemComponent.h"
#include "Combat/GAS/EscapeAttributeSet.h"
#include "Core/EscapeGameplayTags.h"
#include "Engine/World.h"
#include "TimerManager.h"

UCombatPostureRecoveryComponent::UCombatPostureRecoveryComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

UEscapeAbilitySystemComponent* UCombatPostureRecoveryComponent::ResolveOwnerASC()
{
	if (UEscapeAbilitySystemComponent* ASC = CachedASC.Get())
	{
		return ASC;
	}
	if (AActor* OwnerActor = GetOwner())
	{
		CachedASC = OwnerActor->FindComponentByClass<UEscapeAbilitySystemComponent>();
	}
	return CachedASC.Get();
}

void UCombatPostureRecoveryComponent::ClearRecoveryTimers()
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(RecoveryDelayTimerHandle);
		World->GetTimerManager().ClearTimer(RecoveryTimerHandle);
	}
}

void UCombatPostureRecoveryComponent::NotifyPostureDamaged()
{
	UWorld* World = GetWorld();
	if (!World || RecoveryRate <= 0.f)
	{
		return;
	}

	// 新一次架势伤害会同时打断等待与恢复；若宿主已死亡则直接停表不再启动恢复。
	ClearRecoveryTimers();
	UEscapeAbilitySystemComponent* ASC = ResolveOwnerASC();
	const UEscapeAttributeSet* Attributes = ASC ? ASC->GetSet<UEscapeAttributeSet>() : nullptr;
	if (!ASC || !Attributes || Attributes->GetHealth() <= 0.f ||
		ASC->HasMatchingGameplayTag(EscapeGameplayTags::Action_State_Dead))
	{
		return;
	}

	if (RecoveryDelay <= 0.f)
	{
		BeginRecovery();
		return;
	}

	World->GetTimerManager().SetTimer(
		RecoveryDelayTimerHandle,
		this,
		&UCombatPostureRecoveryComponent::BeginRecovery,
		RecoveryDelay,
		false);
	if (IsRecoveryPaused())
	{
		World->GetTimerManager().PauseTimer(RecoveryDelayTimerHandle);
	}
}

void UCombatPostureRecoveryComponent::RefreshTimerPauseState()
{
	if (UWorld* World = GetWorld())
	{
		FTimerManager& Timers = World->GetTimerManager();
		if (IsRecoveryPaused())
		{
			Timers.PauseTimer(RecoveryDelayTimerHandle);
			Timers.PauseTimer(RecoveryTimerHandle);
		}
		else
		{
			Timers.UnPauseTimer(RecoveryDelayTimerHandle);
			Timers.UnPauseTimer(RecoveryTimerHandle);
		}
	}
}

void UCombatPostureRecoveryComponent::SetRecoveryPaused(bool bPaused)
{
	bRecoveryPaused = bPaused;
	RefreshTimerPauseState();
}

void UCombatPostureRecoveryComponent::AddRecoveryPauseReason(FName Reason)
{
	if (Reason.IsNone())
	{
		return;
	}
	PauseReasons.Add(Reason);
	RefreshTimerPauseState();
}

void UCombatPostureRecoveryComponent::RemoveRecoveryPauseReason(FName Reason)
{
	if (Reason.IsNone())
	{
		return;
	}
	PauseReasons.Remove(Reason);
	RefreshTimerPauseState();
}

void UCombatPostureRecoveryComponent::ResetRecoveryTimers()
{
	ClearRecoveryTimers();
}

void UCombatPostureRecoveryComponent::BeginRecovery()
{
	UEscapeAbilitySystemComponent* ASC = ResolveOwnerASC();
	const UEscapeAttributeSet* Attributes = ASC ? ASC->GetSet<UEscapeAttributeSet>() : nullptr;
	if (!ASC || !Attributes || Attributes->GetHealth() <= 0.f ||
		ASC->HasMatchingGameplayTag(EscapeGameplayTags::Action_State_Dead) ||
		Attributes->GetPosture() >= Attributes->GetMaxPosture())
	{
		ClearRecoveryTimers();
		return;
	}

	if (UWorld* World = GetWorld())
	{
		// 以 0.1 秒固定步长恢复，避免为每个战斗实体启用组件 Tick。
		World->GetTimerManager().SetTimer(
			RecoveryTimerHandle,
			this,
			&UCombatPostureRecoveryComponent::RecoverPosture,
			0.1f,
			true);
		if (IsRecoveryPaused())
		{
			World->GetTimerManager().PauseTimer(RecoveryTimerHandle);
		}
	}
}

void UCombatPostureRecoveryComponent::RecoverPosture()
{
	if (IsRecoveryPaused())
	{
		return;
	}

	UEscapeAbilitySystemComponent* ASC = ResolveOwnerASC();
	const UEscapeAttributeSet* Attributes = ASC ? ASC->GetSet<UEscapeAttributeSet>() : nullptr;
	if (!ASC || !Attributes || Attributes->GetHealth() <= 0.f ||
		ASC->HasMatchingGameplayTag(EscapeGameplayTags::Action_State_Dead) ||
		Attributes->GetPosture() >= Attributes->GetMaxPosture())
	{
		ClearRecoveryTimers();
		return;
	}

	// 直接经 ApplyModToAttribute 无分配写回 Posture：
	// 会自动经过 PreAttributeBaseChange/PreAttributeChange 钳制与 PostAttributeChange 同步清除 Executable 标签。
	const float StepDelta = FMath::Min(
		RecoveryRate * 0.1f,
		FMath::Max(0.f, Attributes->GetMaxPosture() - Attributes->GetPosture()));
	if (StepDelta > KINDA_SMALL_NUMBER)
	{
		ASC->ApplyModToAttribute(UEscapeAttributeSet::GetPostureAttribute(), EGameplayModOp::Additive, StepDelta);
	}

	if (Attributes->GetPosture() >= Attributes->GetMaxPosture() - KINDA_SMALL_NUMBER)
	{
		ClearRecoveryTimers();
	}
}

void UCombatPostureRecoveryComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	ClearRecoveryTimers();
	PauseReasons.Reset();
	CachedASC.Reset();
	Super::EndPlay(EndPlayReason);
}
