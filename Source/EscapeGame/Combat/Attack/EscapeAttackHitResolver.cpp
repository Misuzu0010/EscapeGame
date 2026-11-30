#include "Combat/Attack/EscapeAttackHitResolver.h"

#include "AbilitySystemInterface.h"
#include "Combat/GAS/EscapeAbilitySystemComponent.h"
#include "Combat/GAS/EscapeAttributeSet.h"
#include "Core/EscapeGameplayTags.h"
#include "Interfaces/EscapeCombatDamageable.h"

FEscapeAttackResult FEscapeAttackHitResolver::Resolve(const FEscapeAttackContext& Context,
	const FEscapeAttackCandidate& Candidate, TFunctionRef<bool()> IsStillActive)
{
	FEscapeAttackResult Result;
	Result.Handle = Context.Handle;
	Result.ActionTag = Context.ActionTag;
	Result.Target = Candidate.Hit.GetActor();
	AActor* Target = Result.Target.Get();
	AActor* Attacker = Context.Attacker.Get();
	UEscapeAbilitySystemComponent* SourceASC = Context.SourceASC.Get();
	if (!IsStillActive())
	{
		Result.Resolution = EEscapeAttackResolution::Cancelled;
		return Result;
	}
	if (!IsValid(Target) || !IsValid(Attacker) || !IsValid(SourceASC) || Target == Attacker ||
		!Target->Implements<UEscapeCombatDamageable>())
	{
		return Result;
	}
	IAbilitySystemInterface* TargetInterface = Cast<IAbilitySystemInterface>(Target);
	UEscapeAbilitySystemComponent* TargetASC = TargetInterface
		? Cast<UEscapeAbilitySystemComponent>(TargetInterface->GetAbilitySystemComponent()) : nullptr;
	const UEscapeAttributeSet* Attributes = IsValid(TargetASC) ? TargetASC->GetSet<UEscapeAttributeSet>() : nullptr;
	if (!IsValid(Attributes) || Attributes->GetHealth() <= 0.f ||
		TargetASC->HasMatchingGameplayTag(EscapeGameplayTags::Action_State_Dead))
	{
		return Result;
	}

	const TWeakObjectPtr<UEscapeAbilitySystemComponent> WeakTargetASC(TargetASC);
	// 几何命中准入后才尝试弹反；顺序与现有 GAS 攻击入口一致。
	if (TargetASC->TryHandleIncomingAttack(Attacker, Context.IncomingAttackTag))
	{
		Result.Resolution = EEscapeAttackResolution::Parried;
		return Result;
	}
	// 防御可同步取消技能、销毁参与者或切换属性组件，旧裸指针不可继续提交。
	if (!IsStillActive() || !Context.Attacker.IsValid() || !Context.SourceASC.IsValid())
	{
		Result.Resolution = EEscapeAttackResolution::Cancelled;
		return Result;
	}
	Target = Result.Target.Get();
	TargetASC = WeakTargetASC.Get();
	if (!IsValid(Target) || !TargetASC ||
		!(Attributes = TargetASC->GetSet<UEscapeAttributeSet>()) || Attributes->GetHealth() <= 0.f ||
		TargetASC->HasMatchingGameplayTag(EscapeGameplayTags::Action_State_Dead))
	{
		return Result;
	}
	if (TargetASC->HasMatchingGameplayTag(EscapeGameplayTags::State_Status_Invincible))
	{
		Result.Resolution = EEscapeAttackResolution::Invincible;
		return Result;
	}

	const float OldHealth = Attributes->GetHealth();
	const float OldPosture = Attributes->GetPosture();
	// 生命和架势一次提交，绝不先调用旧 ApplyDamage 再补 Effect。
	const bool bEffectApplied = Context.SourceASC->ApplyAttackEffectToTarget(TargetASC,
		Context.DamageMultiplier, Context.PostureDamage, 0.f, Context.DamageCauser.Get(), &Candidate.Hit);
	if (!bEffectApplied)
	{
		Result.Resolution = EEscapeAttackResolution::EffectFailed;
		return Result;
	}
	TargetASC = WeakTargetASC.Get();
	Attributes = IsValid(TargetASC) ? TargetASC->GetSet<UEscapeAttributeSet>() : nullptr;
	if (!Attributes)
	{
		// 数值已经提交，但目标销毁后无法诚实推算实际差值，不伪造击杀或命中资格。
		Result.Resolution = EEscapeAttackResolution::EffectAppliedTargetInvalidated;
		return Result;
	}
	Result.DamageResult.ActualDamage = FMath::Max(0.f, OldHealth - Attributes->GetHealth());
	Result.DamageResult.bApplied = Result.DamageResult.ActualDamage > 0.f;
	Result.DamageResult.ActualPostureDamage = FMath::Max(0.f, OldPosture - Attributes->GetPosture());
	Result.DamageResult.bPostureDamageApplied = Result.DamageResult.ActualPostureDamage > 0.f;
	Result.DamageResult.bKilled = OldHealth > 0.f && Attributes->GetHealth() <= 0.f;
	const bool bChanged = Result.DamageResult.bApplied || Result.DamageResult.bPostureDamageApplied;
	Result.Resolution = bChanged ? EEscapeAttackResolution::Applied : EEscapeAttackResolution::NoAttributeChange;
	Target = Result.Target.Get();
	if (bChanged && IsValid(Target))
	{
		FCombatDamageContext DamageContext;
		DamageContext.DamageMultiplier = Context.DamageMultiplier;
		DamageContext.PostureDamageValue = Context.PostureDamage;
		DamageContext.InstigatorActor = Context.Attacker.Get();
		DamageContext.TargetActor = Target;
		DamageContext.ActionTag = Context.ActionTag;
		DamageContext.DamageTypeTag = Context.DamageTypeTag;
		DamageContext.HitSize = Context.HitSize;
		DamageContext.HitLocation = Candidate.Hit.ImpactPoint;
		DamageContext.HitResult = Candidate.Hit;
		DamageContext.HitImpulse = -Candidate.Hit.ImpactNormal * Context.KnockbackImpulse +
			FVector::UpVector * Context.LaunchImpulse;
		// Effect 已完成，即使攻击在生命事件中取消，仍提交已发生伤害的完整反应。
		IEscapeCombatDamageable::Execute_RequestDamageReaction(Target, DamageContext, Result.DamageResult);
	}
	if (bChanged)
	{
		if (UEscapeAbilitySystemComponent* ResolvedSourceASC = Context.SourceASC.Get())
		{
			// 新攻击运行时同样通知 ASC；不借用可被取消的 Ability 回调传递表现结果。
			FEscapeCombatHitResolvedData HitData;
			HitData.TargetActor = Result.Target.Get();
			HitData.ActionTag = Result.ActionTag;
			HitData.DamageResult = Result.DamageResult;
			ResolvedSourceASC->NotifyCombatHitResolved(HitData);
		}
	}
	return Result;
}
