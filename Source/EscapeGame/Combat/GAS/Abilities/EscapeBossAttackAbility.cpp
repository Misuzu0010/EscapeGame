#include "Combat/GAS/Abilities/EscapeBossAttackAbility.h"

#include "Abilities/Tasks/AbilityTask_PlayMontageAndWait.h"
#include "AIController.h"
#include "Animation/AnimMontage.h"
#include "BehaviorTree/BlackboardComponent.h"
#include "Combat/Attack/EscapeAttackHitResolver.h"
#include "Combat/Attack/EscapeAttackRuntimeComponent.h"
#include "Combat/GAS/EscapeAbilitySystemComponent.h"
#include "Combat/GAS/EscapeCombatTraceLibrary.h"
#include "Core/EscapeGameplayTags.h"
#include "Interfaces/EscapeCombatDamageable.h"

UEscapeBossAttackAbility::UEscapeBossAttackAbility()
{
	InitializeEscapeAbilityTags(EscapeGameplayTags::Ability_Combat_BossAttack);
	ActivationOwnedTags.AddTag(EscapeGameplayTags::Action_State_Attacking);
	ActivationBlockedTags.AddTag(EscapeGameplayTags::Action_State_Dead);
	ActivationBlockedTags.AddTag(EscapeGameplayTags::State_Status_Executable);
}

void UEscapeBossAttackAbility::GatherPreloadMontagePaths(TArray<FSoftObjectPath>& OutPaths) const
{
	AddPreloadMontagePath(OutPaths, AttackMontage);
}

bool UEscapeBossAttackAbility::CanActivateAbility(
	const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayTagContainer* SourceTags,
	const FGameplayTagContainer* TargetTags,
	OUT FGameplayTagContainer* OptionalRelevantTags) const
{
	if (AttackMontage.IsNull())
	{
		return false;
	}
	return Super::CanActivateAbility(Handle, ActorInfo, SourceTags, TargetTags, OptionalRelevantTags);
}

void UEscapeBossAttackAbility::ActivateAbility(
	const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo,
	const FGameplayEventData* TriggerEventData)
{
	bAttackTraceWindowActive = false;
	AttackWindowSegmentIndex = 0;
	EndActiveWindowAttack();

	UEscapeAbilitySystemComponent* ASC = GetEscapeAbilitySystemComponent();
	if (!ActorInfo || !ASC || AttackMontage.IsNull())
	{
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}

	UAnimMontage* Montage = ResolvePreloadedMontage(AttackMontage);
	if (!Montage)
	{
		UE_LOG(LogTemp, Warning, TEXT("Boss Attack 激活失败：Montage 加载失败。"));
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}

	// 仅在 Ability 生命周期内接收该 Boss 动画发出的窗口与判定事件。
	ASC->OnCombatTraceRequested.AddDynamic(this, &UEscapeBossAttackAbility::HandleCombatTraceRequested);
	ASC->OnCombatWindowBegin.AddDynamic(this, &UEscapeBossAttackAbility::HandleCombatWindowBegin);
	ASC->OnCombatWindowEnd.AddDynamic(this, &UEscapeBossAttackAbility::HandleCombatWindowEnd);
	MontageTask = CreateAbilityMontageTask(Montage, FMath::Max(0.1f, PlayRate), NAME_None, true, 1.f, 0.f, true);
	if (!MontageTask)
	{
		UnbindCombatDelegates();
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}

	MontageTask->OnCompleted.AddDynamic(this, &UEscapeBossAttackAbility::HandleMontageCompleted);
	MontageTask->OnBlendOut.AddDynamic(this, &UEscapeBossAttackAbility::HandleMontageBlendOut);
	MontageTask->OnInterrupted.AddDynamic(this, &UEscapeBossAttackAbility::HandleMontageInterrupted);
	MontageTask->OnCancelled.AddDynamic(this, &UEscapeBossAttackAbility::HandleMontageCancelled);
	MontageTask->ReadyForActivation();
	if (IsActive() && !IsEndingEscapeAbility())
	{
		// 统一同步 Boss 仲裁器主状态，使硬控抢占与行为树闭环完全同构。
		NotifyArbiterAbilityActivated(EMasterCombatState::Attacking);
	}
}

void UEscapeBossAttackAbility::OnEscapeAbilityEnd(
	const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo,
	bool bReplicateEndAbility,
	bool bWasCancelled)
{
	bAttackTraceWindowActive = false;
	UnbindCombatDelegates();
	EndActiveWindowAttack();
	// 走基类 TaskOwnerEnded 停播路径，修复旧 EndTask() 跳过 Montage 停播的缺陷。
	StopAbilityMontageTask(MontageTask);
}

void UEscapeBossAttackAbility::UnbindCombatDelegates()
{
	if (UEscapeAbilitySystemComponent* ASC = GetEscapeAbilitySystemComponent())
	{
		ASC->OnCombatTraceRequested.RemoveDynamic(this, &UEscapeBossAttackAbility::HandleCombatTraceRequested);
		ASC->OnCombatWindowBegin.RemoveDynamic(this, &UEscapeBossAttackAbility::HandleCombatWindowBegin);
		ASC->OnCombatWindowEnd.RemoveDynamic(this, &UEscapeBossAttackAbility::HandleCombatWindowEnd);
	}
}

UEscapeAttackRuntimeComponent* UEscapeBossAttackAbility::GetBossAttackRuntime() const
{
	AActor* BossActor = GetEscapeAvatarActor();
	return BossActor ? BossActor->FindComponentByClass<UEscapeAttackRuntimeComponent>() : nullptr;
}

void UEscapeBossAttackAbility::EndActiveWindowAttack()
{
	if (ActiveWindowAttackHandle.IsValid())
	{
		if (UEscapeAttackRuntimeComponent* Runtime = GetBossAttackRuntime())
		{
			Runtime->EndAttack(ActiveWindowAttackHandle);
		}
		ActiveWindowAttackHandle = FEscapeAttackHandle();
	}
}

void UEscapeBossAttackAbility::HandleCombatWindowBegin(FGameplayTag WindowTag)
{
	// 仅响应 AttackTrace 窗口，避免同蒙太奇中的其他窗口（如霸体/取消窗）将判定开关误覆写为 false。
	if (WindowTag == EscapeGameplayTags::Window_Combat_AttackTrace)
	{
		bAttackTraceWindowActive = true;
		EndActiveWindowAttack();
		++AttackWindowSegmentIndex;
	}
}

void UEscapeBossAttackAbility::HandleCombatWindowEnd(FGameplayTag WindowTag)
{
	if (WindowTag == EscapeGameplayTags::Window_Combat_AttackTrace)
	{
		bAttackTraceWindowActive = false;
		EndActiveWindowAttack();
	}
}

void UEscapeBossAttackAbility::HandleMontageCompleted()
{
	if (IsActive() && !IsEndingEscapeAbility() && CurrentActorInfo)
	{
		EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, false);
	}
}

void UEscapeBossAttackAbility::HandleMontageBlendOut()
{
	NotifyArbiterBlendOut();
}

void UEscapeBossAttackAbility::HandleMontageInterrupted()
{
	if (IsActive() && !IsEndingEscapeAbility() && CurrentActorInfo)
	{
		EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, true);
	}
}

void UEscapeBossAttackAbility::HandleMontageCancelled()
{
	if (IsActive() && !IsEndingEscapeAbility() && CurrentActorInfo)
	{
		EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, true);
	}
}

void UEscapeBossAttackAbility::HandleCombatTraceRequested(FName DamageSourceBone)
{
	if (!IsActive() || IsEndingEscapeAbility() || !bAttackTraceWindowActive)
	{
		return;
	}

	// 攻击目标来自行为树维护的黑板键，保留 AN_CombatTrace 作为现存 Boss 蒙太奇的候选喂入器。
	AActor* BossActor = GetEscapeAvatarActor();
	APawn* BossPawn = Cast<APawn>(BossActor);
	AAIController* AIController = BossPawn ? Cast<AAIController>(BossPawn->GetController()) : nullptr;
	AActor* TargetActor = nullptr;
	if (AIController && AIController->GetBlackboardComponent())
	{
		TargetActor = Cast<AActor>(AIController->GetBlackboardComponent()->GetValueAsObject(TEXT("TargetActor")));
	}
	if (!IsValid(TargetActor) || !TargetActor->Implements<UEscapeCombatDamageable>())
	{
		return;
	}

	UEscapeAbilitySystemComponent* OwnerASC = GetEscapeAbilitySystemComponent();
	if (!OwnerASC)
	{
		return;
	}

	const FVector Start = BossActor->GetActorLocation();
	const FVector ToTarget = TargetActor->GetActorLocation() - Start;
	if (ToTarget.IsNearlyZero())
	{
		return;
	}
	const float TargetDistance = ToTarget.Size();
	if (TraceDistance > 0.f && TargetDistance > TraceDistance)
	{
		return;
	}
	if (MaxTargetAngle < 180.f)
	{
		const FVector Forward = BossActor->GetActorForwardVector().GetSafeNormal2D();
		const FVector DirectionToTarget = ToTarget.GetSafeNormal2D();
		const float CosineLimit = FMath::Cos(FMath::DegreesToRadians(FMath::Clamp(MaxTargetAngle, 0.f, 180.f)));
		if (Forward.IsNearlyZero() || DirectionToTarget.IsNearlyZero() ||
			FVector::DotProduct(Forward, DirectionToTarget) < CosineLimit)
		{
			return;
		}
	}

	TArray<FHitResult> Hits;
	if (!UEscapeCombatTraceLibrary::SweepCombatTargets(
		GetWorld(), BossActor, Start, TargetActor->GetActorLocation(), FMath::Max(0.f, TraceRadius), Hits))
	{
		return;
	}

	// Sweep 只用于确认黑板目标在当前攻击体积中，不对其他命中 Actor 造成范围伤害。
	bool bTargetWasHit = false;
	FHitResult TargetHit;
	for (const FHitResult& Hit : Hits)
	{
		if (Hit.GetActor() == TargetActor)
		{
			bTargetWasHit = true;
			TargetHit = Hit;
			break;
		}
	}
	if (!bTargetWasHit)
	{
		return;
	}

	FEscapeAttackContext Context;
	Context.Attacker = BossActor;
	Context.DamageCauser = BossActor;
	Context.SourceASC = OwnerASC;
	Context.ActionTag = AbilityTag;
	Context.IncomingAttackTag = EscapeGameplayTags::Ability_Combat_BossAttack;
	Context.DamageMultiplier = DamageMultiplier;
	Context.PostureDamage = PostureDamage;
	Context.HitSize = HitSize;
	Context.bRestrictToTarget = true;
	Context.RestrictedTarget = TargetActor;

	// 优先走统一 UEscapeAttackRuntimeComponent -> FEscapeAttackHitResolver 结算管线（含去重、防友伤、弹反与受击反应）。
	if (UEscapeAttackRuntimeComponent* Runtime = GetBossAttackRuntime())
	{
		if (!ActiveWindowAttackHandle.IsValid())
		{
			ActiveWindowAttackHandle = Runtime->CreateAttack(Context, AttackWindowSegmentIndex);
		}
		if (ActiveWindowAttackHandle.IsValid())
		{
			Runtime->SubmitDirectHitCandidate(ActiveWindowAttackHandle, TargetHit);
			return;
		}
	}

	// 兼容极简测试 Pawn（无 AttackRuntimeComp 时仍直接走唯一 FEscapeAttackHitResolver 结算）。
	if (UEscapeAttackRuntimeComponent::AreCombatActorsFriendly(BossActor, TargetActor))
	{
		return;
	}
	FEscapeAttackCandidate Candidate;
	Candidate.Hit = TargetHit;
	FEscapeAttackHitResolver::Resolve(Context, Candidate, [this]()
	{
		return IsValid(this) && IsActive() && !IsEndingEscapeAbility() && bAttackTraceWindowActive;
	});
}
