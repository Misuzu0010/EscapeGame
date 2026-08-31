#include "Combat/Encounter/CombatEncounterDirector.h"

#include "AbilitySystemInterface.h"
#include "Combat/GAS/EscapeAbilitySystemComponent.h"
#include "Combat/GAS/EscapeAttributeSet.h"
#include "Abilities/GameplayAbility.h"
#include "Core/EscapeGameplayTags.h"
#include "Combat/Debug/CombatDebugSubsystem.h"
#include "AIController.h"
#include "BrainComponent.h"
#include "BehaviorTree/BlackboardComponent.h"
#include "GameFramework/Pawn.h"
#include "Engine/World.h"

UCombatEncounterDirector::UCombatEncounterDirector()
{
	PrimaryComponentTick.bCanEverTick = false;
}

void UCombatEncounterDirector::BeginPlay()
{
	Super::BeginPlay();

	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().SetTimer(
			ProgressTimerHandle,
			this,
			&UCombatEncounterDirector::CheckEncounterProgress,
			0.25f,
			true);
	}
}

void UCombatEncounterDirector::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(WaveSpawnTimerHandle);
		World->GetTimerManager().ClearTimer(ProgressTimerHandle);
		World->GetTimerManager().ClearTimer(BossPhase3TransitionTimerHandle);
	}

	Super::EndPlay(EndPlayReason);
}

void UCombatEncounterDirector::StartEncounter()
{
	ResetEncounter();
	CurrentWaveIndex = INDEX_NONE;
	bBossPhase3Triggered = false;
	SetPhase(ECombatEncounterPhase::Phase1_Waves);
	StartNextWave();
}

void UCombatEncounterDirector::ResetEncounter()
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(WaveSpawnTimerHandle);
		World->GetTimerManager().ClearTimer(BossPhase3TransitionTimerHandle);
	}

	ClearSpawnedActors();
	BossActor = nullptr;
	bBossBrainPausedForTransition = false;
	CurrentWaveIndex = INDEX_NONE;
	bBossPhase3Triggered = false;
	SetPhase(ECombatEncounterPhase::Completed);
	if (UWorld* World = GetWorld())
	{
		if (UCombatDebugSubsystem* DebugSubsystem = World->GetSubsystem<UCombatDebugSubsystem>())
		{
			DebugSubsystem->UpdateEncounterState(TEXT("Completed"), INDEX_NONE, 0);
		}
	}
}

void UCombatEncounterDirector::StartNextWave()
{
	if (CurrentPhase != ECombatEncounterPhase::Phase1_Waves)
	{
		return;
	}

	++CurrentWaveIndex;
	if (!WaveDefinitions.IsValidIndex(CurrentWaveIndex))
	{
		SpawnBoss();
		return;
	}

	SpawnedWaveActors.Reset();
	OnWaveChanged.Broadcast(CurrentWaveIndex);
	if (UWorld* World = GetWorld())
	{
		if (UCombatDebugSubsystem* DebugSubsystem = World->GetSubsystem<UCombatDebugSubsystem>())
		{
			DebugSubsystem->UpdateEncounterState(TEXT("Phase1_Waves"), CurrentWaveIndex, SpawnedWaveActors.Num());
		}
	}
	SpawnCurrentWave();
}

void UCombatEncounterDirector::SpawnCurrentWave()
{
	if (!GetWorld() || !WaveDefinitions.IsValidIndex(CurrentWaveIndex))
	{
		return;
	}

	const FCombatWaveDefinition& Wave = WaveDefinitions[CurrentWaveIndex];
	if (!Wave.EnemyClass || Wave.SpawnCount <= 0 || Wave.SpawnTransforms.Num() == 0)
	{
		UE_LOG(LogTemp, Warning, TEXT("Encounter 波次配置无效：WaveIndex=%d。"), CurrentWaveIndex);
		return;
	}

	for (int32 Index = 0; Index < Wave.SpawnCount; ++Index)
	{
		const FTransform& SpawnTransform = Wave.SpawnTransforms[Index % Wave.SpawnTransforms.Num()];
		FActorSpawnParameters SpawnParameters;
		SpawnParameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn;
		if (AActor* SpawnedActor = GetWorld()->SpawnActor<AActor>(Wave.EnemyClass, SpawnTransform, SpawnParameters))
		{
			SpawnedWaveActors.Add(SpawnedActor);
		}
	}
	if (UCombatDebugSubsystem* DebugSubsystem = GetWorld()->GetSubsystem<UCombatDebugSubsystem>())
	{
		DebugSubsystem->UpdateEncounterState(TEXT("Phase1_Waves"), CurrentWaveIndex, SpawnedWaveActors.Num());
	}
}

void UCombatEncounterDirector::CheckEncounterProgress()
{
	if (UWorld* World = GetWorld())
	{
		if (UCombatDebugSubsystem* DebugSubsystem = World->GetSubsystem<UCombatDebugSubsystem>())
		{
			DebugSubsystem->UpdateEncounterState(
				UEnum::GetValueAsString(CurrentPhase),
				CurrentWaveIndex,
				CountAliveWaveActors() + (IsValid(BossActor) ? 1 : 0));
		}
	}

	if (CurrentPhase == ECombatEncounterPhase::Phase1_Waves && !HasAliveWaveActors())
	{
		StartNextWave();
		return;
	}

	if (CurrentPhase == ECombatEncounterPhase::Phase2_Boss && IsValid(BossActor))
	{
		const IAbilitySystemInterface* AbilityInterface = Cast<IAbilitySystemInterface>(BossActor);
		const UEscapeAbilitySystemComponent* ASC = AbilityInterface
			? Cast<UEscapeAbilitySystemComponent>(AbilityInterface->GetAbilitySystemComponent())
			: nullptr;
		const UEscapeAttributeSet* Attributes = ASC
			? ASC->GetSet<UEscapeAttributeSet>()
			: nullptr;
		if (Attributes && Attributes->GetHealth() <= 0.f)
		{
			SetPhase(ECombatEncounterPhase::Completed);
		}
		else if (Attributes && Attributes->GetMaxHealth() > 0.f &&
			Attributes->GetHealth() / Attributes->GetMaxHealth() <= BossPhase3HealthThreshold)
		{
			EnterBossPhase3();
		}
	}
	else if (CurrentPhase == ECombatEncounterPhase::Phase3_BossEnraged)
	{
		if (!IsValid(BossActor))
		{
			SetPhase(ECombatEncounterPhase::Completed);
		}
		else if (const IAbilitySystemInterface* AbilityInterface = Cast<IAbilitySystemInterface>(BossActor))
		{
			const UEscapeAbilitySystemComponent* ASC = Cast<UEscapeAbilitySystemComponent>(AbilityInterface->GetAbilitySystemComponent());
			const UEscapeAttributeSet* Attributes = ASC ? ASC->GetSet<UEscapeAttributeSet>() : nullptr;
			if (Attributes && Attributes->GetHealth() <= 0.f)
			{
				SetPhase(ECombatEncounterPhase::Completed);
			}
		}
	}
}

void UCombatEncounterDirector::SpawnBoss()
{
	if (!GetWorld() || !BossClass)
	{
		UE_LOG(LogTemp, Warning, TEXT("Encounter Boss 生成失败：BossClass 或 World 无效。"));
		SetPhase(ECombatEncounterPhase::Completed);
		return;
	}

	FActorSpawnParameters SpawnParameters;
	SpawnParameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn;
	BossActor = GetWorld()->SpawnActor<AActor>(BossClass, BossSpawnTransform, SpawnParameters);
	if (!BossActor)
	{
		SetPhase(ECombatEncounterPhase::Completed);
		return;
	}
	if (const IAbilitySystemInterface* AbilityInterface = Cast<IAbilitySystemInterface>(BossActor))
	{
		if (UEscapeAbilitySystemComponent* ASC = Cast<UEscapeAbilitySystemComponent>(AbilityInterface->GetAbilitySystemComponent()))
		{
			ASC->AddLooseGameplayTag(EscapeGameplayTags::Boss_Phase_2);
		}
	}
	if (APawn* BossPawn = Cast<APawn>(BossActor))
	{
		if (AAIController* AIController = Cast<AAIController>(BossPawn->GetController()))
		{
			if (UBlackboardComponent* Blackboard = AIController->GetBlackboardComponent())
			{
				Blackboard->SetValueAsBool(TEXT("bBossPhase3"), false);
			}
		}
	}

	SetPhase(ECombatEncounterPhase::Phase2_Boss);
}

void UCombatEncounterDirector::EnterBossPhase3()
{
	if (bBossPhase3Triggered || !IsValid(BossActor))
	{
		return;
	}

	bBossPhase3Triggered = true;
	if (APawn* BossPawn = Cast<APawn>(BossActor))
	{
		if (AAIController* AIController = Cast<AAIController>(BossPawn->GetController()))
		{
			if (UBlackboardComponent* Blackboard = AIController->GetBlackboardComponent())
			{
				Blackboard->SetValueAsBool(TEXT("bBossPhase3"), true);
			}
			if (AIController->GetBrainComponent())
			{
				AIController->GetBrainComponent()->PauseLogic(TEXT("Boss phase transition"));
				bBossBrainPausedForTransition = true;
			}
			AIController->StopMovement();
		}
	}
	if (const IAbilitySystemInterface* AbilityInterface = Cast<IAbilitySystemInterface>(BossActor))
	{
		if (UEscapeAbilitySystemComponent* ASC = Cast<UEscapeAbilitySystemComponent>(AbilityInterface->GetAbilitySystemComponent()))
		{
			ASC->AddLooseGameplayTag(EscapeGameplayTags::State_Status_Invincible);
			ASC->AddLooseGameplayTag(EscapeGameplayTags::State_Status_SuperArmor);
			ASC->RemoveLooseGameplayTag(EscapeGameplayTags::Boss_Phase_2);
			ASC->AddLooseGameplayTag(EscapeGameplayTags::Boss_Phase_3);
			for (const TSubclassOf<UGameplayAbility>& AbilityClass : Phase3BossAbilities)
			{
				if (AbilityClass)
				{
					ASC->GiveAbility(FGameplayAbilitySpec(AbilityClass, 1, INDEX_NONE, BossActor));
				}
			}
		}
	}
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().SetTimer(
			BossPhase3TransitionTimerHandle,
			this,
			&UCombatEncounterDirector::FinishBossPhase3Transition,
			FMath::Max(0.f, Phase3TransitionInvulnerabilityDuration),
			false);
		if (UCombatDebugSubsystem* DebugSubsystem = World->GetSubsystem<UCombatDebugSubsystem>())
		{
			DebugSubsystem->RecordCombatEvent(TEXT("BossPhase3Transition"), BossActor, nullptr);
		}
	}
	OnBossPhaseTransition.Broadcast(BossActor);
	SetPhase(ECombatEncounterPhase::Phase3_BossEnraged);
}

void UCombatEncounterDirector::FinishBossPhase3Transition()
{
	if (!IsValid(BossActor))
	{
		return;
	}

	if (const IAbilitySystemInterface* AbilityInterface = Cast<IAbilitySystemInterface>(BossActor))
	{
		if (UEscapeAbilitySystemComponent* ASC = Cast<UEscapeAbilitySystemComponent>(AbilityInterface->GetAbilitySystemComponent()))
		{
			ASC->RemoveLooseGameplayTag(EscapeGameplayTags::State_Status_Invincible);
			if (!bKeepPhase3SuperArmor)
			{
				ASC->RemoveLooseGameplayTag(EscapeGameplayTags::State_Status_SuperArmor);
			}
		}
	}

	if (bBossBrainPausedForTransition)
	{
		if (APawn* BossPawn = Cast<APawn>(BossActor))
		{
			if (AAIController* AIController = Cast<AAIController>(BossPawn->GetController()))
			{
			if (AIController->GetBrainComponent())
			{
					AIController->GetBrainComponent()->ResumeLogic(TEXT("Boss phase transition complete"));
				}
			}
		}
		bBossBrainPausedForTransition = false;
	}
}

void UCombatEncounterDirector::SetPhase(ECombatEncounterPhase NewPhase)
{
	if (CurrentPhase == NewPhase)
	{
		return;
	}

	CurrentPhase = NewPhase;
	OnPhaseChanged.Broadcast(NewPhase);
	if (UWorld* World = GetWorld())
	{
		if (UCombatDebugSubsystem* DebugSubsystem = World->GetSubsystem<UCombatDebugSubsystem>())
		{
			DebugSubsystem->UpdateEncounterState(
				UEnum::GetValueAsString(NewPhase),
				CurrentWaveIndex,
				SpawnedWaveActors.Num() + (IsValid(BossActor) ? 1 : 0));
		}
	}
}

bool UCombatEncounterDirector::HasAliveWaveActors() const
{
	for (const TObjectPtr<AActor>& Actor : SpawnedWaveActors)
	{
		if (IsWaveActorAlive(Actor))
		{
			return true;
		}
	}
	return false;
}

bool UCombatEncounterDirector::IsWaveActorAlive(AActor* Actor) const
{
	if (!IsValid(Actor))
	{
		return false;
	}

	const IAbilitySystemInterface* AbilityInterface = Cast<IAbilitySystemInterface>(Actor);
	const UEscapeAbilitySystemComponent* ASC = AbilityInterface
		? Cast<UEscapeAbilitySystemComponent>(AbilityInterface->GetAbilitySystemComponent())
		: nullptr;
	const UEscapeAttributeSet* Attributes = ASC ? ASC->GetSet<UEscapeAttributeSet>() : nullptr;
	return !Attributes || Attributes->GetHealth() > 0.f;
}

int32 UCombatEncounterDirector::CountAliveWaveActors() const
{
	int32 AliveCount = 0;
	for (const TObjectPtr<AActor>& Actor : SpawnedWaveActors)
	{
		if (IsWaveActorAlive(Actor))
		{
			++AliveCount;
		}
	}
	return AliveCount;
}

void UCombatEncounterDirector::ClearSpawnedActors()
{
	for (TObjectPtr<AActor>& Actor : SpawnedWaveActors)
	{
		if (IsValid(Actor))
		{
			Actor->Destroy();
		}
	}
	SpawnedWaveActors.Reset();

	if (IsValid(BossActor))
	{
		BossActor->Destroy();
	}
}
