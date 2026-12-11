#include "Combat/GAS/CombatPostureRecoveryComponent.h"

#include "Combat/CombatReactionProfileDataAsset.h"
#include "Combat/GAS/EscapeAbilitySystemComponent.h"
#include "Combat/GAS/EscapeAttributeSet.h"
#include "Core/EscapeGameplayTags.h"
#include "Engine/World.h"
#include "GameplayEffectTypes.h"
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

void UCombatPostureRecoveryComponent::BeginPlay()
{
	Super::BeginPlay();

	if (UEscapeAbilitySystemComponent* ASC = ResolveOwnerASC())
	{
		if (const UCombatReactionProfileDataAsset* Profile = ASC->GetReactionProfile())
		{
			EnsurePostureThresholdDelegateBound(Profile);
		}
	}
}

void UCombatPostureRecoveryComponent::EnsurePostureThresholdDelegateBound(
	const UCombatReactionProfileDataAsset* Profile,
	float InitialPostureOverride)
{
	if (!Profile || !Profile->bPostureReactionEnabled)
	{
		return;
	}

	UEscapeAbilitySystemComponent* ASC = ResolveOwnerASC();
	if (!ASC || !ASC->GetSet<UEscapeAttributeSet>())
	{
		return;
	}

	if (BoundThresholdASC.Get() == ASC && PostureThresholdDelegateHandle.IsValid())
	{
		return;
	}

	UnbindPostureThresholdDelegate();

	BoundThresholdASC = ASC;
	PostureThresholdDelegateHandle = ASC->GetGameplayAttributeValueChangeDelegate(
		UEscapeAttributeSet::GetPostureAttribute()).AddUObject(
			this, &UCombatPostureRecoveryComponent::HandlePostureAttributeChanged);

	if (const UEscapeAttributeSet* Attributes = ASC->GetSet<UEscapeAttributeSet>())
	{
		// 使用受击前架势覆盖值初始化，防止懒绑定读到扣架势后的数值导致首轮误判已破势/已解臂。
		const float BaselinePosture = (InitialPostureOverride >= 0.f) ? InitialPostureOverride : Attributes->GetPosture();
		if (Profile->HitBreakThreshold > 0.f)
		{
			bHitBreakTriggered = BaselinePosture < Profile->HitBreakThreshold;
		}
		bKnockDownArmed = BaselinePosture > Profile->KnockDownRearmThreshold;
	}
}

void UCombatPostureRecoveryComponent::HandlePostureAttributeChanged(const FOnAttributeChangeData& ChangeData)
{
	UEscapeAbilitySystemComponent* ASC = BoundThresholdASC.Get();
	const UCombatReactionProfileDataAsset* Profile = ASC ? ASC->GetReactionProfile() : nullptr;
	if (!Profile || !Profile->bPostureReactionEnabled)
	{
		return;
	}

	// 严格 > 阈值才允许重臂：恢复至恰好等于阈值不得提前重臂。
	if (Profile->HitBreakThreshold > 0.f && ChangeData.NewValue > Profile->HitBreakThreshold)
	{
		bHitBreakTriggered = false;
	}
	if (ChangeData.NewValue > Profile->KnockDownRearmThreshold)
	{
		bKnockDownArmed = true;
	}
}

void UCombatPostureRecoveryComponent::UnbindPostureThresholdDelegate()
{
	if (UEscapeAbilitySystemComponent* PreviousASC = BoundThresholdASC.Get())
	{
		if (PostureThresholdDelegateHandle.IsValid())
		{
			PreviousASC->GetGameplayAttributeValueChangeDelegate(UEscapeAttributeSet::GetPostureAttribute())
				.Remove(PostureThresholdDelegateHandle);
		}
	}
	PostureThresholdDelegateHandle.Reset();
	BoundThresholdASC.Reset();
}

void UCombatPostureRecoveryComponent::ResetReactionThresholds()
{
	ClearRecoveryTimers();
	bRecoveryPaused = false;
	PauseReasons.Reset();
	bHitBreakTriggered = false;
	bKnockDownArmed = true;
}

void UCombatPostureRecoveryComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	UnbindPostureThresholdDelegate();
	ClearRecoveryTimers();
	PauseReasons.Reset();
	CachedASC.Reset();
	Super::EndPlay(EndPlayReason);
}
