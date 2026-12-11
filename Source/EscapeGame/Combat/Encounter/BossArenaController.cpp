#include "Combat/Encounter/BossArenaController.h"

#include "Combat/Encounter/CombatEncounterDirector.h"
#include "Components/BoxComponent.h"
#include "Components/SceneComponent.h"
#include "Core/EscapeGameGameMode.h"
#include "Core/EscapeGameplayTags.h"
#include "Dialogue/DialogueQuestSubsystem.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "Interaction/BossArenaGate.h"

ABossArenaController::ABossArenaController()
{
	PrimaryActorTick.bCanEverTick = false;

	RootScene = CreateDefaultSubobject<USceneComponent>(TEXT("RootScene"));
	SetRootComponent(RootScene);

	EncounterTriggerBox = CreateDefaultSubobject<UBoxComponent>(TEXT("EncounterTriggerBox"));
	EncounterTriggerBox->SetupAttachment(RootScene);
	EncounterTriggerBox->SetBoxExtent(FVector(350.0f, 900.0f, 400.0f));
	EncounterTriggerBox->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	EncounterTriggerBox->SetCollisionObjectType(ECC_WorldDynamic);
	EncounterTriggerBox->SetCollisionResponseToAllChannels(ECR_Ignore);
	EncounterTriggerBox->SetCollisionResponseToChannel(ECC_Pawn, ECR_Overlap);
	EncounterTriggerBox->SetCollisionResponseToChannel(ECC_Visibility, ECR_Ignore);
	EncounterTriggerBox->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);
	EncounterTriggerBox->SetGenerateOverlapEvents(true);

	EncounterDirector = CreateDefaultSubobject<UCombatEncounterDirector>(TEXT("EncounterDirector"));
	EncounterDirector->BossEnemyTypeTag = EscapeGameplayTags::Enemy_Boss_AltusGodefroy;
	EncounterDirector->BossAggroRadiusOverride = 5500.0f;

	EncounterID = EscapeGameplayTags::Encounter_Boss_AltusGodefroy;
	BossDefeatedFlagID = EscapeGameplayTags::Flag_Altus_BossDefeated;
	BossDefeatedWorldEventTag = EscapeGameplayTags::WorldEvent_Altus_BossDefeated;
}

void ABossArenaController::BeginPlay()
{
	Super::BeginPlay();

	if (IsValid(EncounterTriggerBox))
	{
		EncounterTriggerBox->OnComponentBeginOverlap.AddUniqueDynamic(this, &ABossArenaController::HandleEncounterTriggerOverlap);
	}

	if (IsValid(EncounterDirector))
	{
		EncounterDirector->OnBossDefeated.AddUniqueDynamic(this, &ABossArenaController::HandleDirectorBossDefeated);
		EncounterDirector->OnEncounterReset.AddUniqueDynamic(this, &ABossArenaController::HandleDirectorEncounterReset);
	}

	if (UWorld* World = GetWorld())
	{
		if (AEscapeGameGameMode* GameMode = Cast<AEscapeGameGameMode>(World->GetAuthGameMode()))
		{
			GameMode->OnPlayerRespawned.AddUniqueDynamic(this, &ABossArenaController::HandlePlayerRespawned);
		}
	}

	if (UGameInstance* GI = GetGameInstance())
	{
		if (UDialogueQuestSubsystem* DQSubsystem = GI->GetSubsystem<UDialogueQuestSubsystem>())
		{
			DQSubsystem->OnBossEncounterStartRequested.AddUniqueDynamic(
				this,
				&ABossArenaController::HandleDialogueBossEncounterStartRequested);

			if (BossDefeatedFlagID.IsValid() && DQSubsystem->GetGlobalFlagBool(BossDefeatedFlagID))
			{
				bBossDefeated = true;
				bEncounterActive = false;
				if (IsValid(LinkedGate))
				{
					LinkedGate->SetCombatBarrierActive(false);
				}
			}
		}
	}
}

void ABossArenaController::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (IsValid(EncounterTriggerBox))
	{
		EncounterTriggerBox->OnComponentBeginOverlap.RemoveDynamic(this, &ABossArenaController::HandleEncounterTriggerOverlap);
	}

	if (IsValid(EncounterDirector))
	{
		EncounterDirector->OnBossDefeated.RemoveDynamic(this, &ABossArenaController::HandleDirectorBossDefeated);
		EncounterDirector->OnEncounterReset.RemoveDynamic(this, &ABossArenaController::HandleDirectorEncounterReset);
	}

	if (UWorld* World = GetWorld())
	{
		if (AEscapeGameGameMode* GameMode = Cast<AEscapeGameGameMode>(World->GetAuthGameMode()))
		{
			GameMode->OnPlayerRespawned.RemoveDynamic(this, &ABossArenaController::HandlePlayerRespawned);
		}
	}

	if (UGameInstance* GI = GetGameInstance())
	{
		if (UDialogueQuestSubsystem* DQSubsystem = GI->GetSubsystem<UDialogueQuestSubsystem>())
		{
			DQSubsystem->OnBossEncounterStartRequested.RemoveDynamic(
				this,
				&ABossArenaController::HandleDialogueBossEncounterStartRequested);
		}
	}

	Super::EndPlay(EndPlayReason);
}

bool ABossArenaController::TryStartBossEncounter(APawn* TriggerPawn)
{
	if (bBossDefeated || bEncounterActive || !IsValid(EncounterDirector))
	{
		return false;
	}

	if (IsValid(TriggerPawn) && !TriggerPawn->IsPlayerControlled())
	{
		return false;
	}

	if (bRequireGateUnlockedToStart && IsValid(LinkedGate) && !LinkedGate->IsGateUnlocked())
	{
		return false;
	}

	bEncounterActive = true;
	if (IsValid(LinkedGate))
	{
		LinkedGate->SetCombatBarrierActive(true);
	}

	if (EncounterID.IsValid())
	{
		if (UGameInstance* GI = GetGameInstance())
		{
			if (UDialogueQuestSubsystem* DQSubsystem = GI->GetSubsystem<UDialogueQuestSubsystem>())
			{
				// 1 表示首领战进行中。
				DQSubsystem->SetGlobalFlagBool(EncounterID, false, 1);
			}
		}
	}

	EncounterDirector->StartEncounter();
	return true;
}

void ABossArenaController::HandleEncounterTriggerOverlap(
	UPrimitiveComponent* OverlappedComponent,
	AActor* OtherActor,
	UPrimitiveComponent* OtherComp,
	int32 OtherBodyIndex,
	bool bFromSweep,
	const FHitResult& SweepResult)
{
	if (APawn* OverlappingPawn = Cast<APawn>(OtherActor))
	{
		if (OverlappingPawn->IsPlayerControlled())
		{
			TryStartBossEncounter(OverlappingPawn);
		}
	}
}

void ABossArenaController::HandlePlayerRespawned(AEscapeGameCharacter* RespawnedPlayer)
{
	if (!bEncounterActive || bBossDefeated)
	{
		return;
	}

	if (IsValid(EncounterDirector))
	{
		// ResetEncounter 内部直接销毁 Boss（不走 HandleDeath），杜绝刷掉落与误计击杀，并触发 OnEncounterReset。
		EncounterDirector->ResetEncounter();
	}

	// 兜底确保雾墙降下且允许零钥匙重开（门永久解锁态保持不变）。
	bEncounterActive = false;
	if (IsValid(LinkedGate))
	{
		LinkedGate->SetCombatBarrierActive(false);
	}
}

void ABossArenaController::HandleDirectorBossDefeated(AActor* DefeatedBoss)
{
	if (bBossDefeated)
	{
		return;
	}

	bBossDefeated = true;
	bEncounterActive = false;
	if (IsValid(LinkedGate))
	{
		LinkedGate->SetCombatBarrierActive(false);
	}

	if (UGameInstance* GI = GetGameInstance())
	{
		if (UDialogueQuestSubsystem* DQSubsystem = GI->GetSubsystem<UDialogueQuestSubsystem>())
		{
			if (BossDefeatedFlagID.IsValid())
			{
				DQSubsystem->SetGlobalFlagBool(BossDefeatedFlagID, true, 1);
			}
			if (EncounterID.IsValid())
			{
				// 2 表示首领已被击败。
				DQSubsystem->SetGlobalFlagBool(EncounterID, true, 2);
			}
			if (BossDefeatedWorldEventTag.IsValid())
			{
				const FGameplayTag SourceTag = BossDefeatedFlagID.IsValid() ? BossDefeatedFlagID : BossDefeatedWorldEventTag;
				DQSubsystem->NotifyWorldEventTriggered(BossDefeatedWorldEventTag, SourceTag);
			}
		}
	}
}

void ABossArenaController::HandleDirectorEncounterReset()
{
	if (bBossDefeated)
	{
		return;
	}

	bEncounterActive = false;
	if (IsValid(LinkedGate))
	{
		LinkedGate->SetCombatBarrierActive(false);
	}

	if (EncounterID.IsValid())
	{
		if (UGameInstance* GI = GetGameInstance())
		{
			if (UDialogueQuestSubsystem* DQSubsystem = GI->GetSubsystem<UDialogueQuestSubsystem>())
			{
				// 0 表示未开战/已重置，可再次触发。
				DQSubsystem->SetGlobalFlagBool(EncounterID, false, 0);
			}
		}
	}
}

void ABossArenaController::HandleDialogueBossEncounterStartRequested(const FGameplayTag RequestedEncounterID)
{
	if (EncounterID.IsValid() && RequestedEncounterID == EncounterID)
	{
		TryStartBossEncounter(nullptr);
	}
}
