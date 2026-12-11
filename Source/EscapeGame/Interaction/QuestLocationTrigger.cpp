#include "Interaction/QuestLocationTrigger.h"

#include "AI/Spawning/EscapeWorldZoneSubsystem.h"
#include "Components/BoxComponent.h"
#include "Components/SceneComponent.h"
#include "Dialogue/DialogueQuestSubsystem.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"

AQuestLocationTrigger::AQuestLocationTrigger()
{
	PrimaryActorTick.bCanEverTick = false;

	TriggerBox = CreateDefaultSubobject<UBoxComponent>(TEXT("TriggerBox"));
	SetRootComponent(TriggerBox);
	TriggerBox->SetBoxExtent(FVector(400.0f, 400.0f, 300.0f));
	TriggerBox->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	TriggerBox->SetCollisionObjectType(ECC_WorldDynamic);
	TriggerBox->SetCollisionResponseToAllChannels(ECR_Ignore);
	TriggerBox->SetCollisionResponseToChannel(ECC_Pawn, ECR_Overlap);
	TriggerBox->SetCollisionResponseToChannel(ECC_Visibility, ECR_Ignore);
	TriggerBox->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);
	TriggerBox->SetGenerateOverlapEvents(true);

	RespawnAnchor = CreateDefaultSubobject<USceneComponent>(TEXT("RespawnAnchor"));
	RespawnAnchor->SetupAttachment(TriggerBox);
}

void AQuestLocationTrigger::BeginPlay()
{
	Super::BeginPlay();

	if (IsValid(TriggerBox))
	{
		TriggerBox->OnComponentBeginOverlap.AddUniqueDynamic(this, &AQuestLocationTrigger::HandleTriggerBeginOverlap);
	}
}

void AQuestLocationTrigger::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (IsValid(TriggerBox))
	{
		TriggerBox->OnComponentBeginOverlap.RemoveDynamic(this, &AQuestLocationTrigger::HandleTriggerBeginOverlap);
	}

	Super::EndPlay(EndPlayReason);
}

void AQuestLocationTrigger::TriggerForPawn(APawn* PlayerPawn)
{
	if (!IsValid(PlayerPawn) || !PlayerPawn->IsPlayerControlled())
	{
		return;
	}

	if (bTriggerOnce && bHasTriggered)
	{
		return;
	}

	bHasTriggered = true;

	if (bAlsoSetCheckpoint)
	{
		if (UWorld* World = GetWorld())
		{
			if (UEscapeWorldZoneSubsystem* ZoneSubsystem = World->GetSubsystem<UEscapeWorldZoneSubsystem>())
			{
				const FTransform AnchorTransform = IsValid(RespawnAnchor) ? RespawnAnchor->GetComponentTransform() : GetActorTransform();
				ZoneSubsystem->SetActiveCheckpoint(AnchorTransform, LocationTag, CheckpointPriority, false);
			}
		}
	}

	if (LocationTag.IsValid())
	{
		if (UGameInstance* GI = GetGameInstance())
		{
			if (UDialogueQuestSubsystem* DQSubsystem = GI->GetSubsystem<UDialogueQuestSubsystem>())
			{
				DQSubsystem->NotifyLocationReached(LocationTag, LocationTag);
			}
		}
	}
}

void AQuestLocationTrigger::HandleTriggerBeginOverlap(
	UPrimitiveComponent* OverlappedComponent,
	AActor* OtherActor,
	UPrimitiveComponent* OtherComp,
	int32 OtherBodyIndex,
	bool bFromSweep,
	const FHitResult& SweepResult)
{
	if (APawn* OverlappingPawn = Cast<APawn>(OtherActor))
	{
		TriggerForPawn(OverlappingPawn);
	}
}
