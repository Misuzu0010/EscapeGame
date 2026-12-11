// Copyright Epic Games, Inc. All Rights Reserved.

#include "Core/EscapeGameGameMode.h"

#include "AI/Spawning/EscapeWorldZoneSubsystem.h"
#include "Character/EscapeGameCharacter.h"
#include "Character/EscapeGamePlayerController.h"
#include "Core/EscapeGameplayTags.h"
#include "Dialogue/DialogueQuestSubsystem.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerStart.h"
#include "Inventory/InventoryComponent.h"
#include "TimerManager.h"
#include "UI/GameHUDWidget.h"

AEscapeGameGameMode::AEscapeGameGameMode()
{
}

AActor* AEscapeGameGameMode::ChoosePlayerStart_Implementation(AController* Player)
{
	if (!PreferredPlayerStartTag.IsNone())
	{
		if (UWorld* World = GetWorld())
		{
			for (TActorIterator<APlayerStart> It(World); It; ++It)
			{
				APlayerStart* CandidateStart = *It;
				if (IsValid(CandidateStart) && CandidateStart->PlayerStartTag == PreferredPlayerStartTag)
				{
					return CandidateStart;
				}
			}
		}
	}

	return Super::ChoosePlayerStart_Implementation(Player);
}

void AEscapeGameGameMode::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(PendingRespawnTimerHandle);
	}
	PendingRespawnTimerHandle.Invalidate();
	PendingRespawnCharacter.Reset();

	for (const TWeakObjectPtr<AEscapeGameCharacter>& PlayerPtr : RegisteredPlayers)
	{
		if (AEscapeGameCharacter* PlayerChar = PlayerPtr.Get(true))
		{
			PlayerChar->OnPlayerDied.RemoveDynamic(this, &AEscapeGameGameMode::HandlePlayerDied);
			if (IsValid(PlayerChar->InventoryComp))
			{
				PlayerChar->InventoryComp->OnItemAdded.RemoveDynamic(this, &AEscapeGameGameMode::HandlePlayerItemAdded);
			}
		}
	}
	RegisteredPlayers.Reset();

	Super::EndPlay(EndPlayReason);
}

void AEscapeGameGameMode::RegisterPlayerCharacter(AEscapeGameCharacter* PlayerChar)
{
	if (!IsValid(PlayerChar))
	{
		return;
	}

	PlayerChar->OnPlayerDied.AddUniqueDynamic(this, &AEscapeGameGameMode::HandlePlayerDied);
	if (IsValid(PlayerChar->InventoryComp))
	{
		PlayerChar->InventoryComp->OnItemAdded.AddUniqueDynamic(this, &AEscapeGameGameMode::HandlePlayerItemAdded);
	}

	const TWeakObjectPtr<AEscapeGameCharacter> WeakPlayer(PlayerChar);
	if (!RegisteredPlayers.Contains(WeakPlayer))
	{
		RegisteredPlayers.Add(WeakPlayer);
	}

	// 开局兜底初始化 Z0 默认检查点（优先级 0），确保玩家未踏入任何体积直接死亡也能精准返回 Z0 营地。
	if (UWorld* World = GetWorld())
	{
		if (UEscapeWorldZoneSubsystem* ZoneSubsystem = World->GetSubsystem<UEscapeWorldZoneSubsystem>())
		{
			if (!ZoneSubsystem->HasActiveCheckpoint())
			{
				AActor* InitialStart = ChoosePlayerStart_Implementation(PlayerChar->GetController());
				const FTransform InitialTransform = IsValid(InitialStart)
					? InitialStart->GetActorTransform()
					: PlayerChar->GetActorTransform();
				ZoneSubsystem->SetActiveCheckpoint(
					InitialTransform,
					EscapeGameplayTags::Location_Altus_SafeCamp,
					0,
					false);
			}
		}
	}
}

bool AEscapeGameGameMode::IsRespawnPending() const
{
	const UWorld* World = GetWorld();
	return IsValid(World) && World->GetTimerManager().IsTimerActive(PendingRespawnTimerHandle);
}

void AEscapeGameGameMode::HandlePlayerDied(AEscapeGameCharacter* DeadChar)
{
	if (!IsValid(DeadChar) || DeadChar->IsActorBeingDestroyed())
	{
		return;
	}

	UWorld* World = GetWorld();
	if (!IsValid(World))
	{
		return;
	}

	// 防重入：倒计时进行中收到重复死亡事件直接忽略。
	if (World->GetTimerManager().IsTimerActive(PendingRespawnTimerHandle))
	{
		return;
	}

	PendingRespawnCharacter = DeadChar;
	if (RespawnDelaySeconds <= 0.0f)
	{
		RespawnPlayerNow(DeadChar);
		return;
	}

	World->GetTimerManager().SetTimer(
		PendingRespawnTimerHandle,
		this,
		&AEscapeGameGameMode::HandlePendingRespawnTimer,
		RespawnDelaySeconds,
		false);
}

void AEscapeGameGameMode::HandlePendingRespawnTimer()
{
	AEscapeGameCharacter* TargetChar = PendingRespawnCharacter.Get();
	PendingRespawnTimerHandle.Invalidate();
	PendingRespawnCharacter.Reset();

	if (IsValid(TargetChar) && !TargetChar->IsActorBeingDestroyed())
	{
		RespawnPlayerNow(TargetChar);
	}
}

bool AEscapeGameGameMode::RespawnPlayerNow(AEscapeGameCharacter* PlayerChar)
{
	UWorld* World = GetWorld();
	if (IsValid(World))
	{
		World->GetTimerManager().ClearTimer(PendingRespawnTimerHandle);
	}
	PendingRespawnTimerHandle.Invalidate();
	PendingRespawnCharacter.Reset();

	if (!IsValid(PlayerChar) || PlayerChar->IsActorBeingDestroyed())
	{
		return false;
	}

	FTransform RespawnTransform = PlayerChar->GetActorTransform();
	bool bHasCheckpoint = false;
	if (IsValid(World))
	{
		if (const UEscapeWorldZoneSubsystem* ZoneSubsystem = World->GetSubsystem<UEscapeWorldZoneSubsystem>())
		{
			bHasCheckpoint = ZoneSubsystem->GetActiveCheckpoint(RespawnTransform);
		}
	}

	if (!bHasCheckpoint)
	{
		if (AActor* FallbackStart = ChoosePlayerStart_Implementation(PlayerChar->GetController()); IsValid(FallbackStart))
		{
			RespawnTransform = FallbackStart->GetActorTransform();
		}
	}

	// 先清空残余速度再 TeleportPhysics 传送，彻底消除复活滑步。
	if (UCharacterMovementComponent* MoveComp = PlayerChar->GetCharacterMovement())
	{
		MoveComp->StopMovementImmediately();
		MoveComp->Velocity = FVector::ZeroVector;
	}

	PlayerChar->SetActorLocationAndRotation(
		RespawnTransform.GetLocation(),
		RespawnTransform.Rotator(),
		false,
		nullptr,
		ETeleportType::TeleportPhysics);

	// 恢复满状态、停播死亡蒙太奇、清理死亡标签与硬控锁，完整保留背包与已穿戴装备。
	PlayerChar->ResetForRespawn();

	if (APlayerController* PC = Cast<APlayerController>(PlayerChar->GetController()))
	{
		PC->SetControlRotation(RespawnTransform.Rotator());
		if (AEscapeGamePlayerController* EscapePC = Cast<AEscapeGamePlayerController>(PC))
		{
			if (UGameHUDWidget* HUDWidget = EscapePC->GetHUDWidget())
			{
				HUDWidget->ClearBossCharacter();
			}
		}
	}

	if (OnPlayerRespawned.IsBound())
	{
		OnPlayerRespawned.Broadcast(PlayerChar);
	}
	return true;
}

void AEscapeGameGameMode::HandlePlayerItemAdded(const FItemData& ItemData, const int32 AddedCount)
{
	if (!ItemData.IsValidItem() || AddedCount <= 0)
	{
		return;
	}

	const FGameplayTag ItemTag = FGameplayTag::RequestGameplayTag(ItemData.ID, false);
	if (!ItemTag.IsValid())
	{
		return;
	}

	if (UGameInstance* GI = GetGameInstance())
	{
		if (UDialogueQuestSubsystem* DQSubsystem = GI->GetSubsystem<UDialogueQuestSubsystem>())
		{
			DQSubsystem->NotifyItemCollected(ItemTag, AddedCount);
		}
	}
}
