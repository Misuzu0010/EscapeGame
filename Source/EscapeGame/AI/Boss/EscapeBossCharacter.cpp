#include "AI/Boss/EscapeBossCharacter.h"

#include "AI/Boss/BossTacticalBrainComponent.h"
#include "GameFramework/CharacterMovementComponent.h"

AEscapeBossCharacter::AEscapeBossCharacter()
{
	TacticalBrainComp = CreateDefaultSubobject<UBossTacticalBrainComponent>(TEXT("TacticalBrainComp"));

	if (UCharacterMovementComponent* MoveComp = GetCharacterMovement())
	{
		MoveComp->bOrientRotationToMovement = true;
		MoveComp->RotationRate = FRotator(0.f, 360.f, 0.f);
		MoveComp->MaxWalkSpeed = 300.f;
	}
}
