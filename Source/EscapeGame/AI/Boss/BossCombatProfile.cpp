#include "AI/Boss/BossCombatProfile.h"

#include "Animation/AnimMontage.h"

const FBossMoveDefinition* UBossCombatProfile::FindMoveById(FName MoveId) const
{
	if (MoveId.IsNone())
	{
		return nullptr;
	}
	for (const FBossMoveDefinition& Move : Moves)
	{
		if (Move.MoveId == MoveId)
		{
			return &Move;
		}
	}
	return nullptr;
}

void UBossCombatProfile::GatherAllPreloadMontagePaths(TArray<FSoftObjectPath>& OutPaths) const
{
	auto AddSoftPath = [&OutPaths](const TSoftObjectPtr<UAnimMontage>& SoftPtr)
	{
		if (!SoftPtr.IsNull())
		{
			const FSoftObjectPath Path = SoftPtr.ToSoftObjectPath();
			if (Path.IsValid())
			{
				OutPaths.AddUnique(Path);
			}
		}
	};

	for (const FBossMoveDefinition& Move : Moves)
	{
		AddSoftPath(Move.AttackMontage);
	}
	AddSoftPath(TurnMontages.TurnLeft90);
	AddSoftPath(TurnMontages.TurnRight90);
	AddSoftPath(TurnMontages.TurnLeft180);
	AddSoftPath(TurnMontages.TurnRight180);
	AddSoftPath(Phase3TransitionMontage);
	AddSoftPath(IntroMontage);
	AddSoftPath(AdditiveHitReactMontage);
}
