// Fill out your copyright notice in the Description page of Project Settings.

#include "UI/GameHUDWidget.h"

#include "AI/Boss/EscapeBossCharacter.h"
#include "Character/EscapeGameCharacter.h"
#include "Combat/GAS/EscapeAttributeSet.h"
#include "Components/Image.h"
#include "Components/ProgressBar.h"
#include "Components/TextBlock.h"
#include "Components/Widget.h"
#include "Core/EscapeGame.h"
#include "Dialogue/DialogueQuestSubsystem.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "Interaction/InteractComponent.h"
#include "Inventory/InventoryComponent.h"
#include "UI/QuestTrackerWidget.h"

namespace
{
	constexpr float GhostHoldSeconds = 0.35f;
	constexpr float GhostDecaySpeed = 0.65f;
	constexpr float BossEngageDistance = 2600.0f;
	constexpr float BossDisengageDistance = 3400.0f;

	FText ResolveBossDisplayName(const AEscapeBossCharacter* Boss)
	{
		if (!Boss)
		{
			return FText::GetEmpty();
		}

		FString ClassName = Boss->GetClass()->GetName();
		ClassName.RemoveFromEnd(TEXT("_C"));
		if (ClassName.Contains(TEXT("Godefroy"), ESearchCase::IgnoreCase))
		{
			return FText::FromString(TEXT("接肢遗影 · 葛德弗雷"));
		}
		if (ClassName.Contains(TEXT("Gate_Keeper"), ESearchCase::IgnoreCase)
			|| ClassName.Contains(TEXT("Gatekeeper"), ESearchCase::IgnoreCase))
		{
			return FText::FromString(TEXT("圣门守卫"));
		}
		ClassName.RemoveFromStart(TEXT("BP_Boss_"));
		ClassName.RemoveFromStart(TEXT("BOSS_"));
		ClassName.RemoveFromStart(TEXT("BP_"));
		ClassName.ReplaceInline(TEXT("_"), TEXT(" "));
		return FText::FromString(ClassName.IsEmpty() ? TEXT("首领") : ClassName);
	}
}

void UGameHUDWidget::UnbindAttributeSet()
{
	if (UEscapeAttributeSet* PreviousAttributeSet = AttributeSetRef.Get())
	{
		PreviousAttributeSet->OnHealthChanged.RemoveDynamic(this, &UGameHUDWidget::OnGASHealthUpdate);
		PreviousAttributeSet->OnStaminaChanged.RemoveDynamic(this, &UGameHUDWidget::OnGASStaminaUpdate);
		PreviousAttributeSet->OnPostureChanged.RemoveDynamic(this, &UGameHUDWidget::OnGASPostureUpdate);
	}
	AttributeSetRef.Reset();
}

void UGameHUDWidget::UnbindInteractComponent()
{
	if (UInteractComponent* PreviousInteract = InteractCompRef.Get())
	{
		PreviousInteract->OnFocusedInteractableChanged.RemoveDynamic(this, &UGameHUDWidget::HandleFocusedInteractableChanged);
	}
	InteractCompRef.Reset();
}

void UGameHUDWidget::UnbindBossCharacter()
{
	if (UEscapeAttributeSet* PrevBossAttr = BossAttributeSetRef.Get())
	{
		PrevBossAttr->OnHealthChanged.RemoveDynamic(this, &UGameHUDWidget::OnBossHealthUpdate);
		PrevBossAttr->OnPostureChanged.RemoveDynamic(this, &UGameHUDWidget::OnBossPostureUpdate);
		PrevBossAttr->OnDeathRequested.RemoveDynamic(this, &UGameHUDWidget::OnBossDeathRequested);
	}
	BossAttributeSetRef.Reset();
	BoundBossRef.Reset();
}

void UGameHUDWidget::InitializeGASWidget(UEscapeAttributeSet* NewAttributeSet, UInventoryComponent* NewInventoryComp)
{
	// 重新初始化或角色重生时先对称解绑旧属性集，杜绝动态委托重复叠加或残留悬空订阅。
	UnbindAttributeSet();

	if (NewAttributeSet)
	{
		AttributeSetRef = NewAttributeSet;
		NewAttributeSet->OnHealthChanged.AddUniqueDynamic(this, &UGameHUDWidget::OnGASHealthUpdate);
		NewAttributeSet->OnStaminaChanged.AddUniqueDynamic(this, &UGameHUDWidget::OnGASStaminaUpdate);
		NewAttributeSet->OnPostureChanged.AddUniqueDynamic(this, &UGameHUDWidget::OnGASPostureUpdate);
		const float InitHealthPct = NewAttributeSet->GetMaxHealth() > 0.0f
			? FMath::Clamp(NewAttributeSet->GetHealth() / NewAttributeSet->GetMaxHealth(), 0.0f, 1.0f)
			: 0.0f;
		TargetHealthPercent = InitHealthPct;
		DisplayedHealthGhostPercent = InitHealthPct;
		HealthGhostHoldRemaining = 0.0f;
		if (HealthGhostProgressBar)
		{
			HealthGhostProgressBar->SetPercent(InitHealthPct);
		}
		OnGASHealthUpdate(NewAttributeSet->GetHealth(), NewAttributeSet->GetMaxHealth());
		OnGASStaminaUpdate(NewAttributeSet->GetStamina(), NewAttributeSet->GetMaxStamina());
		OnGASPostureUpdate(NewAttributeSet->GetPosture(), NewAttributeSet->GetMaxPosture());
	}
	else
	{
		UE_LOG(LogEscapeGame, Error, TEXT("HUD GAS 初始化失败：AttributeSet 为空，血条与耐力条不会更新。"));
	}

	if (HotbarWidget && NewInventoryComp)
	{
		HotbarWidget->InitializeHotbar(NewInventoryComp);
	}

	InitializeQuestTrackerForHUD();
}

void UGameHUDWidget::BindInteractComponent(UInteractComponent* NewInteractComp)
{
	UnbindInteractComponent();
	InteractCompRef = NewInteractComp;
	if (NewInteractComp)
	{
		NewInteractComp->OnFocusedInteractableChanged.AddUniqueDynamic(this, &UGameHUDWidget::HandleFocusedInteractableChanged);
		HandleFocusedInteractableChanged(NewInteractComp->GetFocusedInteractableActor(), NewInteractComp->GetFocusedInteractPrompt());
	}
	else
	{
		HandleFocusedInteractableChanged(nullptr, FText::GetEmpty());
	}
}

void UGameHUDWidget::BindHotbarCharacter(AEscapeGameCharacter* Character)
{
	if (HotbarWidget)
	{
		HotbarWidget->BindCharacter(Character);
	}
}

void UGameHUDWidget::BindBossCharacter(AEscapeBossCharacter* InBoss)
{
	if (!IsValid(InBoss))
	{
		ClearBossCharacter();
		return;
	}

	UEscapeAttributeSet* BossAttr = InBoss->GetAbilityAttributeSet();
	if (!BossAttr || BossAttr->GetHealth() <= 0.0f)
	{
		ClearBossCharacter();
		return;
	}

	if (BoundBossRef.Get() == InBoss && BossAttributeSetRef.Get() == BossAttr)
	{
		if (BossBarContainer)
		{
			BossBarContainer->SetVisibility(ESlateVisibility::HitTestInvisible);
		}
		return;
	}

	UnbindBossCharacter();
	BoundBossRef = InBoss;
	BossAttributeSetRef = BossAttr;

	BossAttr->OnHealthChanged.AddUniqueDynamic(this, &UGameHUDWidget::OnBossHealthUpdate);
	BossAttr->OnPostureChanged.AddUniqueDynamic(this, &UGameHUDWidget::OnBossPostureUpdate);
	BossAttr->OnDeathRequested.AddUniqueDynamic(this, &UGameHUDWidget::OnBossDeathRequested);

	if (BossNameText)
	{
		BossNameText->SetText(ResolveBossDisplayName(InBoss));
	}

	const float InitBossPct = BossAttr->GetMaxHealth() > 0.0f
		? FMath::Clamp(BossAttr->GetHealth() / BossAttr->GetMaxHealth(), 0.0f, 1.0f)
		: 0.0f;
	TargetBossHealthPercent = InitBossPct;
	DisplayedBossHealthGhostPercent = InitBossPct;
	BossHealthGhostHoldRemaining = 0.0f;
	if (BossHealthGhostProgressBar)
	{
		BossHealthGhostProgressBar->SetPercent(InitBossPct);
	}

	OnBossHealthUpdate(BossAttr->GetHealth(), BossAttr->GetMaxHealth());
	OnBossPostureUpdate(BossAttr->GetPosture(), BossAttr->GetMaxPosture());

	if (BossBarContainer)
	{
		BossBarContainer->SetVisibility(ESlateVisibility::HitTestInvisible);
	}
}

void UGameHUDWidget::ClearBossCharacter()
{
	UnbindBossCharacter();
	if (BossBarContainer)
	{
		BossBarContainer->SetVisibility(ESlateVisibility::Collapsed);
	}
}

void UGameHUDWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);

	// 1. 玩家扣血延迟残影衰减
	if (HealthGhostProgressBar && DisplayedHealthGhostPercent > TargetHealthPercent)
	{
		if (HealthGhostHoldRemaining > 0.0f)
		{
			HealthGhostHoldRemaining = FMath::Max(0.0f, HealthGhostHoldRemaining - InDeltaTime);
		}
		else
		{
			DisplayedHealthGhostPercent = FMath::Max(TargetHealthPercent, DisplayedHealthGhostPercent - GhostDecaySpeed * InDeltaTime);
			HealthGhostProgressBar->SetPercent(DisplayedHealthGhostPercent);
		}
	}

	// 2. Boss 扣血延迟残影衰减
	if (BossHealthGhostProgressBar && DisplayedBossHealthGhostPercent > TargetBossHealthPercent)
	{
		if (BossHealthGhostHoldRemaining > 0.0f)
		{
			BossHealthGhostHoldRemaining = FMath::Max(0.0f, BossHealthGhostHoldRemaining - InDeltaTime);
		}
		else
		{
			DisplayedBossHealthGhostPercent = FMath::Max(TargetBossHealthPercent, DisplayedBossHealthGhostPercent - GhostDecaySpeed * InDeltaTime);
			BossHealthGhostProgressBar->SetPercent(DisplayedBossHealthGhostPercent);
		}
	}

	// 3. 星月菱印低血量微光反馈
	if (Image_CrestActiveGlow)
	{
		const float TargetAlpha = (TargetHealthPercent > 0.0f && TargetHealthPercent <= 0.35f)
			? (0.45f + 0.25f * FMath::Sin(GetWorld() ? GetWorld()->GetTimeSeconds() * 4.0f : 0.0f))
			: (BoundBossRef.IsValid() ? 0.25f : 0.0f);
		const float NextAlpha = FMath::FInterpTo(Image_CrestActiveGlow->GetRenderOpacity(), TargetAlpha, InDeltaTime, 6.0f);
		Image_CrestActiveGlow->SetRenderOpacity(NextAlpha);
	}

	// 4. 顶部罗盘方位更新
	UpdateCompassHeading();

	// 5. 低频探测存活 Boss（每 0.5 秒一次）
	BossProbeAccumulator += InDeltaTime;
	if (BossProbeAccumulator >= 0.5f)
	{
		BossProbeAccumulator = 0.0f;
		ProbeNearbyBoss();
	}
}

void UGameHUDWidget::ProbeNearbyBoss()
{
	APawn* PlayerPawn = GetOwningPlayerPawn();
	UWorld* World = GetWorld();
	if (!PlayerPawn || !World)
	{
		return;
	}

	const FVector PlayerLoc = PlayerPawn->GetActorLocation();
	if (AEscapeBossCharacter* CurrentBoss = BoundBossRef.Get())
	{
		const UEscapeAttributeSet* BossAttr = CurrentBoss->GetAbilityAttributeSet();
		const float DistSq = FVector::DistSquared(PlayerLoc, CurrentBoss->GetActorLocation());
		if (!BossAttr || BossAttr->GetHealth() <= 0.0f || DistSq > BossDisengageDistance * BossDisengageDistance)
		{
			ClearBossCharacter();
		}
		return;
	}

	AEscapeBossCharacter* NearestBoss = nullptr;
	float NearestDistSq = BossEngageDistance * BossEngageDistance;
	for (TActorIterator<AEscapeBossCharacter> It(World); It; ++It)
	{
		AEscapeBossCharacter* Candidate = *It;
		if (!IsValid(Candidate))
		{
			continue;
		}
		const UEscapeAttributeSet* Attr = Candidate->GetAbilityAttributeSet();
		if (!Attr || Attr->GetHealth() <= 0.0f)
		{
			continue;
		}
		const float DistSq = FVector::DistSquared(PlayerLoc, Candidate->GetActorLocation());
		if (DistSq <= NearestDistSq)
		{
			NearestDistSq = DistSq;
			NearestBoss = Candidate;
		}
	}

	if (NearestBoss)
	{
		BindBossCharacter(NearestBoss);
	}
}

void UGameHUDWidget::UpdateCompassHeading()
{
	if (!CompassCardinalText)
	{
		return;
	}
	const APlayerController* PC = GetOwningPlayer();
	if (!PC)
	{
		return;
	}
	const float Yaw = FRotator::ClampAxis(PC->GetControlRotation().Yaw);
	const int32 Sector = FMath::FloorToInt((Yaw + 22.5f) / 45.0f) % 8;
	if (Sector == LastCompassSector)
	{
		return;
	}
	LastCompassSector = Sector;
	static const TCHAR* CardinalLabels[8] = {
		TEXT("北 · N"), TEXT("东北 · NE"), TEXT("东 · E"), TEXT("东南 · SE"),
		TEXT("南 · S"), TEXT("西南 · SW"), TEXT("西 · W"), TEXT("西北 · NW")
	};
	CompassCardinalText->SetText(FText::FromString(CardinalLabels[Sector]));
}

void UGameHUDWidget::InitializeQuestTrackerForHUD()
{
	UQuestTrackerWidget* TrackerWidget = QuestTrackWidget;
	bool bUsedRuntimeLookup = false;
	if (!TrackerWidget)
	{
		const FName CandidateNames[] = {TEXT("QuestTrackWidget"), TEXT("QuestTrackerWidget")};
		for (const FName CandidateName : CandidateNames)
		{
			UWidget* CandidateWidget = GetWidgetFromName(CandidateName);
			TrackerWidget = Cast<UQuestTrackerWidget>(CandidateWidget);
			if (TrackerWidget)
			{
				bUsedRuntimeLookup = true;
				break;
			}
		}
	}

	UGameInstance* GameInstance = GetGameInstance();
	UDialogueQuestSubsystem* QuestSubsystem = GameInstance
		? GameInstance->GetSubsystem<UDialogueQuestSubsystem>()
		: nullptr;
	if (!TrackerWidget || !QuestSubsystem)
	{
		UE_LOG(LogEscapeGame, Warning,
			TEXT("[QuestHUD] HUD 任务追踪未绑定：请确认 WBP_HUD 内嵌 UQuestTrackerWidget 名为 QuestTrackWidget，且 GameInstance 已创建 UDialogueQuestSubsystem。"));
		return;
	}

	if (TrackerWidget->GetClass() == UQuestTrackerWidget::StaticClass())
	{
		UE_LOG(LogEscapeGame, Error,
			TEXT("[QuestHUD] HUD 使用了原生 UQuestTrackerWidget：请将 WBP_HUD 的 QuestTrackWidget 替换为 /Game/UI/Quest/QuestTrack/WBP_QuestTracker。"));
	}

	TrackerWidget->InitializeQuestTracker(QuestSubsystem);
}

void UGameHUDWidget::NativeDestruct()
{
	UnbindAttributeSet();
	UnbindInteractComponent();
	UnbindBossCharacter();
	Super::NativeDestruct();
}

void UGameHUDWidget::OnGASHealthUpdate(float CurrentHealth, float MaxHealth)
{
	OnHealthUpdate(CurrentHealth, MaxHealth);
}

void UGameHUDWidget::OnGASStaminaUpdate(float CurrentStamina, float MaxStamina)
{
	OnStaminaUpdate(CurrentStamina, MaxStamina);
}

void UGameHUDWidget::OnGASPostureUpdate(float CurrentPosture, float MaxPosture)
{
	if (PostureProgressBar)
	{
		PostureProgressBar->SetPercent(MaxPosture > 0.0f ? FMath::Clamp(CurrentPosture / MaxPosture, 0.0f, 1.0f) : 0.0f);
	}

	if (PostureText)
	{
		const FString PostureStr = FString::Printf(TEXT("%.0f / %.0f"), CurrentPosture, MaxPosture);
		PostureText->SetText(FText::FromString(PostureStr));
	}
}

void UGameHUDWidget::OnBossHealthUpdate(float CurrentHealth, float MaxHealth)
{
	const float Pct = MaxHealth > 0.0f ? FMath::Clamp(CurrentHealth / MaxHealth, 0.0f, 1.0f) : 0.0f;
	if (Pct < TargetBossHealthPercent)
	{
		BossHealthGhostHoldRemaining = GhostHoldSeconds;
	}
	else
	{
		DisplayedBossHealthGhostPercent = Pct;
		if (BossHealthGhostProgressBar)
		{
			BossHealthGhostProgressBar->SetPercent(Pct);
		}
	}
	TargetBossHealthPercent = Pct;

	if (BossHealthProgressBar)
	{
		BossHealthProgressBar->SetPercent(Pct);
	}
	if (CurrentHealth <= 0.0f)
	{
		ClearBossCharacter();
	}
}

void UGameHUDWidget::OnBossPostureUpdate(float CurrentPosture, float MaxPosture)
{
	if (BossPostureProgressBar)
	{
		BossPostureProgressBar->SetPercent(MaxPosture > 0.0f ? FMath::Clamp(CurrentPosture / MaxPosture, 0.0f, 1.0f) : 0.0f);
	}
}

void UGameHUDWidget::OnBossDeathRequested()
{
	ClearBossCharacter();
}

void UGameHUDWidget::HandleFocusedInteractableChanged(AActor* NewTarget, const FText& PromptText)
{
	const bool bShow = IsValid(NewTarget) && !PromptText.IsEmpty();
	if (InteractKeyText)
	{
		InteractKeyText->SetText(FText::FromString(TEXT("E")));
	}
	if (InteractPromptText)
	{
		if (InteractKeyText)
		{
			InteractPromptText->SetText(bShow ? PromptText : FText::GetEmpty());
		}
		else
		{
			InteractPromptText->SetText(bShow
				? FText::Format(FText::FromString(TEXT("[E] {0}")), PromptText)
				: FText::GetEmpty());
		}
	}

	if (InteractPromptContainer)
	{
		InteractPromptContainer->SetVisibility(bShow ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
	}
	else if (InteractPromptText)
	{
		InteractPromptText->SetVisibility(bShow ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
	}
}

void UGameHUDWidget::OnHealthUpdate(float CurrentHealth, float MaxHealth)
{
	const float Pct = MaxHealth > 0.0f ? FMath::Clamp(CurrentHealth / MaxHealth, 0.0f, 1.0f) : 0.0f;
	if (Pct < TargetHealthPercent)
	{
		HealthGhostHoldRemaining = GhostHoldSeconds;
	}
	else
	{
		DisplayedHealthGhostPercent = Pct;
		if (HealthGhostProgressBar)
		{
			HealthGhostProgressBar->SetPercent(Pct);
		}
	}
	TargetHealthPercent = Pct;

	if (HealthProgressBar)
	{
		HealthProgressBar->SetPercent(Pct);
	}

	if (HealthText)
	{
		const FString HealthStr = FString::Printf(TEXT("%.0f / %.0f"), CurrentHealth, MaxHealth);
		HealthText->SetText(FText::FromString(HealthStr));
	}
}

void UGameHUDWidget::OnStaminaUpdate(float CurrentStamina, float MaxStamina)
{
	if (StaminaProgressBar)
	{
		StaminaProgressBar->SetPercent(MaxStamina > 0.0f ? FMath::Clamp(CurrentStamina / MaxStamina, 0.0f, 1.0f) : 0.0f);
	}

	if (StaminaText)
	{
		const FString StaminaStr = FString::Printf(TEXT("%.0f / %.0f"), CurrentStamina, MaxStamina);
		StaminaText->SetText(FText::FromString(StaminaStr));
	}
}
