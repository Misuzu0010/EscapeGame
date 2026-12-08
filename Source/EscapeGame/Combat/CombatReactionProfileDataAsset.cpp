#include "Combat/CombatReactionProfileDataAsset.h"

#include "Animation/AnimMontage.h"
#include "GameFramework/Actor.h"

bool UCombatReactionProfileDataAsset::HasValidUnifiedKnockDownMontage() const
{
	if (!KnockDownMontage ||
		KnockDownStartSectionName.IsNone() ||
		KnockDownLoopSectionName.IsNone() ||
		KnockDownEndSectionName.IsNone())
	{
		return false;
	}

	const int32 StartIdx = KnockDownMontage->GetSectionIndex(KnockDownStartSectionName);
	const int32 LoopIdx = KnockDownMontage->GetSectionIndex(KnockDownLoopSectionName);
	const int32 EndIdx = KnockDownMontage->GetSectionIndex(KnockDownEndSectionName);
	return StartIdx != INDEX_NONE && LoopIdx != INDEX_NONE && EndIdx != INDEX_NONE;
}

bool UCombatReactionProfileDataAsset::HasValidAirLargeHitChain() const
{
	return AirLargeHitToAirMontage != nullptr
		&& AirLargeHitFloorLoopMontage != nullptr
		&& AirLargeHitFloorEndMontage != nullptr;
}

UAnimMontage* UCombatReactionProfileDataAsset::ResolveDirectionalHitMontage(
	ECombatHitSize HitSize,
	EDamageReactionDirection Direction) const
{
	const FHitReactionMontageSet& Set = (HitSize == ECombatHitSize::Large) ? LargeHitMontages : NormalHitMontages;
	switch (Direction)
	{
	case EDamageReactionDirection::Back:
		return Set.Back.Get();
	case EDamageReactionDirection::Left:
		return Set.Left.Get();
	case EDamageReactionDirection::Right:
		return Set.Right.Get();
	case EDamageReactionDirection::Front:
	default:
		return Set.Front.Get();
	}
}

UAnimMontage* UCombatReactionProfileDataAsset::ResolveStandingDeathMontage(ECombatHitSize HitSize) const
{
	return (HitSize == ECombatHitSize::Large)
		? LargeHitDeathMontage.Get()
		: NormalHitDeathMontage.Get();
}

UAnimMontage* UCombatReactionProfileDataAsset::ResolveKnockDownDeathMontage(EDamageReactionDirection Direction) const
{
	EKnockDownDeathVariant Variant = EKnockDownDeathVariant::Unspecified;
	switch (Direction)
	{
	case EDamageReactionDirection::Front:
		Variant = KnockDownDeathDirectionMapping.Front;
		break;
	case EDamageReactionDirection::Back:
		Variant = KnockDownDeathDirectionMapping.Back;
		break;
	case EDamageReactionDirection::Left:
		Variant = KnockDownDeathDirectionMapping.Left;
		break;
	case EDamageReactionDirection::Right:
		Variant = KnockDownDeathDirectionMapping.Right;
		break;
	default:
		break;
	}

	switch (Variant)
	{
	case EKnockDownDeathVariant::DeathB:
		return KnockDownDeathBMontage.Get();
	case EKnockDownDeathVariant::DeathF:
		return KnockDownDeathFMontage.Get();
	case EKnockDownDeathVariant::Unspecified:
	default:
		return nullptr;
	}
}

EDamageReactionDirection UCombatReactionProfileDataAsset::ComputeHitDirection(
	const AActor* VictimActor,
	const FCombatDamageContext& DamageContext)
{
	if (!VictimActor || !IsValid(DamageContext.InstigatorActor) || DamageContext.InstigatorActor == VictimActor)
	{
		return EDamageReactionDirection::Front;
	}

	FVector ToSource = DamageContext.InstigatorActor->GetActorLocation() - VictimActor->GetActorLocation();
	ToSource.Z = 0.f;
	const FVector Forward = VictimActor->GetActorForwardVector().GetSafeNormal2D();
	ToSource = ToSource.GetSafeNormal2D();
	if (Forward.IsNearlyZero() || ToSource.IsNearlyZero())
	{
		return EDamageReactionDirection::Front;
	}

	const float Angle = FMath::RadiansToDegrees(FMath::Atan2(
		FVector::CrossProduct(Forward, ToSource).Z,
		FVector::DotProduct(Forward, ToSource)));
	const float AbsoluteAngle = FMath::Abs(Angle);
	if (AbsoluteAngle <= 45.f)
	{
		return EDamageReactionDirection::Front;
	}
	if (AbsoluteAngle >= 135.f)
	{
		return EDamageReactionDirection::Back;
	}
	return Angle > 0.f ? EDamageReactionDirection::Right : EDamageReactionDirection::Left;
}
