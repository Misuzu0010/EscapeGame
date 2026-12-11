#include "AI/Spawning/SafeZoneVolume.h"

#include "Components/BoxComponent.h"
#include "Components/SceneComponent.h"
#include "Dialogue/DialogueQuestSubsystem.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"

ASafeZoneVolume::ASafeZoneVolume()
{
	PrimaryActorTick.bCanEverTick = false;

	ZoneBox = CreateDefaultSubobject<UBoxComponent>(TEXT("ZoneBox"));
	SetRootComponent(ZoneBox);
	ZoneBox->SetBoxExtent(FVector(1200.0f, 1200.0f, 600.0f));
	ZoneBox->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	ZoneBox->SetCollisionObjectType(ECC_WorldDynamic);
	ZoneBox->SetCollisionResponseToAllChannels(ECR_Ignore);
	ZoneBox->SetCollisionResponseToChannel(ECC_Pawn, ECR_Overlap);
	ZoneBox->SetCollisionResponseToChannel(ECC_Visibility, ECR_Ignore);
	ZoneBox->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);
	ZoneBox->SetGenerateOverlapEvents(true);

	RespawnAnchor = CreateDefaultSubobject<USceneComponent>(TEXT("RespawnAnchor"));
	RespawnAnchor->SetupAttachment(ZoneBox);
}

void ASafeZoneVolume::BeginPlay()
{
	Super::BeginPlay();

	if (IsValid(ZoneBox))
	{
		ZoneBox->OnComponentBeginOverlap.AddUniqueDynamic(this, &ASafeZoneVolume::HandleZoneBeginOverlap);
	}

	if (UWorld* World = GetWorld())
	{
		if (UEscapeWorldZoneSubsystem* ZoneSubsystem = World->GetSubsystem<UEscapeWorldZoneSubsystem>())
		{
			ZoneSubsystem->RegisterZone(this, ZoneType);
			if (bIsInitialDefaultCheckpoint && !ZoneSubsystem->HasActiveCheckpoint())
			{
				ZoneSubsystem->SetActiveCheckpoint(GetRespawnAnchorTransform(), ZoneLocationTag, CheckpointPriority, false);
			}
		}
	}
}

void ASafeZoneVolume::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (IsValid(ZoneBox))
	{
		ZoneBox->OnComponentBeginOverlap.RemoveDynamic(this, &ASafeZoneVolume::HandleZoneBeginOverlap);
	}

	if (UWorld* World = GetWorld())
	{
		if (UEscapeWorldZoneSubsystem* ZoneSubsystem = World->GetSubsystem<UEscapeWorldZoneSubsystem>())
		{
			ZoneSubsystem->UnregisterZone(this);
		}
	}

	Super::EndPlay(EndPlayReason);
}

FTransform ASafeZoneVolume::GetRespawnAnchorTransform() const
{
	return IsValid(RespawnAnchor) ? RespawnAnchor->GetComponentTransform() : GetActorTransform();
}

void ASafeZoneVolume::ActivateZoneForPawn(APawn* PlayerPawn)
{
	if (!IsValid(PlayerPawn) || !PlayerPawn->IsPlayerControlled())
	{
		return;
	}

	if (bActivateCheckpointOnEnter)
	{
		if (UWorld* World = GetWorld())
		{
			if (UEscapeWorldZoneSubsystem* ZoneSubsystem = World->GetSubsystem<UEscapeWorldZoneSubsystem>())
			{
				ZoneSubsystem->SetActiveCheckpoint(GetRespawnAnchorTransform(), ZoneLocationTag, CheckpointPriority, false);
			}
		}
	}

	if (ZoneLocationTag.IsValid())
	{
		if (UGameInstance* GI = GetGameInstance())
		{
			if (UDialogueQuestSubsystem* DQSubsystem = GI->GetSubsystem<UDialogueQuestSubsystem>())
			{
				DQSubsystem->NotifyLocationReached(ZoneLocationTag, ZoneLocationTag);
			}
		}
	}
}

void ASafeZoneVolume::HandleZoneBeginOverlap(
	UPrimitiveComponent* OverlappedComponent,
	AActor* OtherActor,
	UPrimitiveComponent* OtherComp,
	int32 OtherBodyIndex,
	bool bFromSweep,
	const FHitResult& SweepResult)
{
	if (APawn* OverlappingPawn = Cast<APawn>(OtherActor))
	{
		ActivateZoneForPawn(OverlappingPawn);
	}
}
