#include "Combat/GAS/CombatPostureRecoveryComponent.h"

#include "Combat/GAS/EscapeAbilitySystemComponent.h"
#include "Combat/GAS/EscapeAttributeSet.h"

UCombatPostureRecoveryComponent::UCombatPostureRecoveryComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

void UCombatPostureRecoveryComponent::NotifyPostureDamaged()
{
	UWorld* World = GetWorld();
	if (!World || RecoveryRate <= 0.f)
	{
		return;
	}

	// 新一次架势伤害会同时打断等待与恢复，重新从完整延迟开始计时。
	World->GetTimerManager().ClearTimer(RecoveryDelayTimerHandle);
	World->GetTimerManager().ClearTimer(RecoveryTimerHandle);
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
	if (bRecoveryPaused)
	{
		World->GetTimerManager().PauseTimer(RecoveryDelayTimerHandle);
	}
}

void UCombatPostureRecoveryComponent::SetRecoveryPaused(bool bPaused)
{
	bRecoveryPaused = bPaused;
	if (UWorld* World = GetWorld())
	{
		FTimerManager& Timers = World->GetTimerManager();
		if (bPaused)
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

void UCombatPostureRecoveryComponent::BeginRecovery()
{
	if (UWorld* World = GetWorld())
	{
		// 以 0.1 秒固定步长恢复，避免为每个战斗实体启用组件 Tick。
		World->GetTimerManager().SetTimer(
			RecoveryTimerHandle,
			this,
			&UCombatPostureRecoveryComponent::RecoverPosture,
			0.1f,
			true);
		if (bRecoveryPaused)
		{
			World->GetTimerManager().PauseTimer(RecoveryTimerHandle);
		}
	}
}

void UCombatPostureRecoveryComponent::RecoverPosture()
{
	if (bRecoveryPaused)
	{
		return;
	}
	AActor* OwnerActor = GetOwner();
	if (!OwnerActor)
	{
		return;
	}

	UEscapeAbilitySystemComponent* ASC = OwnerActor->FindComponentByClass<UEscapeAbilitySystemComponent>();
	const UEscapeAttributeSet* Attributes = ASC ? ASC->GetSet<UEscapeAttributeSet>() : nullptr;
	if (!ASC || !Attributes || Attributes->GetPosture() >= Attributes->GetMaxPosture())
	{
		if (UWorld* World = GetWorld())
		{
			World->GetTimerManager().ClearTimer(RecoveryTimerHandle);
		}
		return;
	}

	// 恢复通过瞬时 GameplayEffect 写回，保证 AttributeSet 同步更新 Executable 等派生状态。
	if (!ASC->ApplyPostureRecoveryEffect(RecoveryRate * 0.1f))
	{
		UE_LOG(LogTemp, Warning, TEXT("架势恢复已停止：无法向 %s 应用恢复 Effect。"), *GetNameSafe(OwnerActor));
		if (UWorld* World = GetWorld())
		{
			World->GetTimerManager().ClearTimer(RecoveryTimerHandle);
		}
	}
}

void UCombatPostureRecoveryComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(RecoveryDelayTimerHandle);
		World->GetTimerManager().ClearTimer(RecoveryTimerHandle);
	}
	Super::EndPlay(EndPlayReason);
}
