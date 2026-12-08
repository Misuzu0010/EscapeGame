#include "AI/Boss/BossAnimInstance.h"

#include "AI/Boss/BossTacticalBrainComponent.h"
#include "Combat/FSM/CombatActionArbiterComponent.h"
#include "GameFramework/Character.h"

void UBossAnimInstance::NativeInitializeAnimation()
{
	Super::NativeInitializeAnimation();
	if (APawn* PawnOwner = TryGetPawnOwner())
	{
		CachedCharacter = Cast<ACharacter>(PawnOwner);
		CachedArbiter = PawnOwner->FindComponentByClass<UCombatActionArbiterComponent>();
		CachedBrain = PawnOwner->FindComponentByClass<UBossTacticalBrainComponent>();
	}
}

void UBossAnimInstance::NativeUpdateAnimation(float DeltaSeconds)
{
	Super::NativeUpdateAnimation(DeltaSeconds);

	ACharacter* OwnerChar = CachedCharacter.Get();
	if (!OwnerChar)
	{
		if (APawn* PawnOwner = TryGetPawnOwner())
		{
			OwnerChar = Cast<ACharacter>(PawnOwner);
			CachedCharacter = OwnerChar;
			CachedArbiter = PawnOwner->FindComponentByClass<UCombatActionArbiterComponent>();
			CachedBrain = PawnOwner->FindComponentByClass<UBossTacticalBrainComponent>();
		}
	}

	if (!OwnerChar)
	{
		CachedWorldVelocity = FVector::ZeroVector;
		bCachedDead = false;
		bCachedPhase3 = false;
		return;
	}

	CachedWorldVelocity = OwnerChar->GetVelocity();
	CachedActorForward = OwnerChar->GetActorForwardVector().GetSafeNormal2D();
	CachedActorRight = OwnerChar->GetActorRightVector().GetSafeNormal2D();

	const UCombatActionArbiterComponent* Arbiter = CachedArbiter.Get();
	bCachedDead = Arbiter && Arbiter->GetMasterState() == EMasterCombatState::Dead;

	const UBossTacticalBrainComponent* Brain = CachedBrain.Get();
	bCachedPhase3 = Brain && Brain->CurrentPhase >= 3;
}

void UBossAnimInstance::NativeThreadSafeUpdateAnimation(float DeltaSeconds)
{
	Super::NativeThreadSafeUpdateAnimation(DeltaSeconds);

	const FVector HorizontalVel(CachedWorldVelocity.X, CachedWorldVelocity.Y, 0.f);
	const float TargetForward = FVector::DotProduct(HorizontalVel, CachedActorForward);
	const float TargetRight = FVector::DotProduct(HorizontalVel, CachedActorRight);
	const float TargetGround = HorizontalVel.Size();

	const float InterpSpeed = 10.f;
	ForwardSpeed = FMath::FInterpTo(ForwardSpeed, TargetForward, DeltaSeconds, InterpSpeed);
	RightSpeed = FMath::FInterpTo(RightSpeed, TargetRight, DeltaSeconds, InterpSpeed);
	GroundSpeed = FMath::FInterpTo(GroundSpeed, TargetGround, DeltaSeconds, InterpSpeed);
	bIsMoving = GroundSpeed > 15.f;
	bIsDead = bCachedDead;
	bIsPhase3 = bCachedPhase3;
}
