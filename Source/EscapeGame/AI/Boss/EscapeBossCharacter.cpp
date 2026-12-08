#include "AI/Boss/EscapeBossCharacter.h"

#include "AI/Boss/BossTacticalBrainComponent.h"
#include "Combat/FSM/CombatActionArbiterComponent.h"
#include "GameFramework/CharacterMovementComponent.h"

AEscapeBossCharacter::AEscapeBossCharacter()
{
	TacticalBrainComp = CreateDefaultSubobject<UBossTacticalBrainComponent>(TEXT("TacticalBrainComp"));

	if (CombatArbiterComp)
	{
		// Boss 常驻基础韧性：普通轻重击仅播叠加晃动并正常扣血/扣架势，不把待机/走位中的 Boss 打进 HitReact 无限僵直；
		// 破势(HitBreak)、弹反(Block)、倒地(KnockDown)、眩晕(Stun)、处决(Execution) 与死亡仍正常硬控打断。
		CombatArbiterComp->bRouteNormalHitToAdditiveReaction = true;
	}

	if (UCharacterMovementComponent* MoveComp = GetCharacterMovement())
	{
		MoveComp->bOrientRotationToMovement = true;
		MoveComp->RotationRate = FRotator(0.f, 360.f, 0.f);
		MoveComp->MaxWalkSpeed = 300.f;
	}
}
