// Fill out your copyright notice in the Description page of Project Settings.

#include "UI/GameHUDWidget.h"

#include "Character/EscapeGameCharacter.h"
#include "Combat/GAS/EscapeAttributeSet.h"
#include "Components/ProgressBar.h"
#include "Components/TextBlock.h"
#include "Components/Widget.h"
#include "Core/EscapeGame.h"
#include "Dialogue/DialogueQuestSubsystem.h"
#include "Engine/GameInstance.h"
#include "Interaction/InteractComponent.h"
#include "Inventory/InventoryComponent.h"
#include "UI/QuestTrackerWidget.h"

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

void UGameHUDWidget::InitializeQuestTrackerForHUD()
{
	UQuestTrackerWidget* TrackerWidget = QuestTrackWidget;
	bool bUsedRuntimeLookup = false;
	if (!TrackerWidget)
	{
		// 兼容既有 WBP 未重新编译 BindWidget 字段的情况，按候选名称查找子控件。
		const FName CandidateNames[] = {TEXT("QuestTrackWidget"), TEXT("QuestTrackerWidget")};
		for (const FName CandidateName : CandidateNames)
		{
			UWidget* CandidateWidget = GetWidgetFromName(CandidateName);
			UE_LOG(LogEscapeGame, Verbose,
				TEXT("[QuestHUD] HUD 子控件探测：Name=%s，Found=%s，Class=%s。"),
				*CandidateName.ToString(),
				CandidateWidget ? TEXT("true") : TEXT("false"),
				*GetNameSafe(CandidateWidget ? CandidateWidget->GetClass() : nullptr));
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
	UE_LOG(LogEscapeGame, Verbose,
		TEXT("[QuestHUD] HUD 任务追踪初始化：HUD=%s，BindWidget=%s，RuntimeLookup=%s，Tracker=%s，GameInstance=%s，Subsystem=%s。"),
		*GetNameSafe(this),
		QuestTrackWidget ? TEXT("true") : TEXT("false"),
		bUsedRuntimeLookup ? TEXT("true") : TEXT("false"),
		*GetNameSafe(TrackerWidget),
		*GetNameSafe(GameInstance),
		*GetNameSafe(QuestSubsystem));

	if (!TrackerWidget || !QuestSubsystem)
	{
		UE_LOG(LogEscapeGame, Warning,
			TEXT("[QuestHUD] HUD 任务追踪未绑定：请确认 WBP_HUD 内嵌 UQuestTrackerWidget 名为 QuestTrackWidget，且 GameInstance 已创建 UDialogueQuestSubsystem。"));
		return;
	}

	if (TrackerWidget->GetClass() == UQuestTrackerWidget::StaticClass())
	{
		UE_LOG(LogEscapeGame, Error,
			TEXT("[QuestHUD] HUD 使用了原生 UQuestTrackerWidget：请将 WBP_HUD 的 QuestTrackerWidget 替换为 /Game/UI/Quest/QuestTrack/WBP_QuestTracker，原生实例没有 Designer BindWidget 子控件。"));
	}

	TrackerWidget->InitializeQuestTracker(QuestSubsystem);
	UE_LOG(LogEscapeGame, Verbose,
		TEXT("[QuestHUD] HUD 任务追踪初始化完成：Tracker=%s，Class=%s，Visibility=%d。"),
		*GetNameSafe(TrackerWidget),
		*GetNameSafe(TrackerWidget->GetClass()),
		static_cast<int32>(TrackerWidget->GetVisibility()));
}

void UGameHUDWidget::NativeDestruct()
{
	UnbindAttributeSet();
	UnbindInteractComponent();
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

void UGameHUDWidget::HandleFocusedInteractableChanged(AActor* NewTarget, const FText& PromptText)
{
	const bool bShow = IsValid(NewTarget) && !PromptText.IsEmpty();
	if (InteractPromptText)
	{
		InteractPromptText->SetText(bShow
			? FText::Format(FText::FromString(TEXT("[E] {0}")), PromptText)
			: FText::GetEmpty());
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
	if (HealthProgressBar)
	{
		HealthProgressBar->SetPercent(MaxHealth > 0.0f ? CurrentHealth / MaxHealth : 0.0f);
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
		StaminaProgressBar->SetPercent(MaxStamina > 0.0f ? CurrentStamina / MaxStamina : 0.0f);
	}

	if (StaminaText)
	{
		const FString StaminaStr = FString::Printf(TEXT("%.0f / %.0f"), CurrentStamina, MaxStamina);
		StaminaText->SetText(FText::FromString(StaminaStr));
	}
}
