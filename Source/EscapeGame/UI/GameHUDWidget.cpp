// Fill out your copyright notice in the Description page of Project Settings.


#include "UI/GameHUDWidget.h"
#include"Components/ProgressBar.h"
#include "Inventory/InventoryComponent.h"
#include"Components/TextBlock.h"
#include "Character/Components/SprintComponent.h"
#include "Character/Components/AttributeComponent.h"
#include "Combat/GAS/EscapeAttributeSet.h"
#include "Components/Widget.h"
#include "Dialogue/DialogueQuestSubsystem.h"
#include "Engine/GameInstance.h"
#include "UI/QuestTrackerWidget.h"

void UGameHUDWidget::InitializeWidget(UAttributeComponent* NewAttributeComp,USprintComponent*NewSprintComponent,UInventoryComponent*NewInventoryComp) 
{
	UE_LOG(LogTemp, Warning, TEXT("HUD诊断：InitializeWidget 被调用。Attribute=%s, Sprint=%s, Inventory=%s"),
		NewAttributeComp ? *NewAttributeComp->GetName() : TEXT("None"),
		NewSprintComponent ? *NewSprintComponent->GetName() : TEXT("None"),
		NewInventoryComp ? *NewInventoryComp->GetName() : TEXT("None"));

	UE_LOG(LogTemp, Warning, TEXT("HUD诊断：BindWidget 状态 HealthBar=%s, HealthText=%s, StaminaBar=%s, StaminaText=%s, Hotbar=%s"),
		HealthProgressBar ? TEXT("OK") : TEXT("None"),
		HealthText ? TEXT("OK") : TEXT("None"),
		StaminaProgressBar ? TEXT("OK") : TEXT("None"),
		StaminaText ? TEXT("OK") : TEXT("None"),
		HotbarWidget ? TEXT("OK") : TEXT("None"));

	if (NewAttributeComp) 
	{
		AttributeCompRef = NewAttributeComp;

		//绑定委托
		NewAttributeComp->OnHealthChanged.AddDynamic(this, &UGameHUDWidget::OnHealthUpdate);


		float Current = NewAttributeComp->GetCurrentHealthPercent() * NewAttributeComp->MaxHealth;
		OnHealthUpdate(Current, NewAttributeComp->MaxHealth);
	}
	else
	{
		UE_LOG(LogTemp, Error, TEXT("HUD诊断：AttributeComponent 为空，血条不会更新。"));
	}

	if (NewSprintComponent) 
	{
		SprintComponentRef = NewSprintComponent;
		NewSprintComponent->OnStaminaChanged.AddDynamic(this, &UGameHUDWidget::OnStaminaUpdate);
		float CurrentStamina = NewSprintComponent->GetCurrentStaminaPercent() * NewSprintComponent->MaxStamina;

		OnStaminaUpdate(CurrentStamina, NewSprintComponent->MaxStamina);
	}
	else
	{
		UE_LOG(LogTemp, Error, TEXT("HUD诊断：SprintComponent 为空，体力条不会更新。"));
	}

	if (HotbarWidget && AttributeCompRef.IsValid()) 
	{
		HotbarWidget->InitializeHotbar(NewInventoryComp);
	}
	else
	{
		UE_LOG(LogTemp, Warning, TEXT("HUD诊断：快捷栏未初始化。HotbarWidget=%s, AttributeRefValid=%s"),
			HotbarWidget ? TEXT("OK") : TEXT("None"),
			AttributeCompRef.IsValid() ? TEXT("true") : TEXT("false"));
	}

	InitializeQuestTrackerForHUD();
}

void UGameHUDWidget::InitializeGASWidget(UEscapeAttributeSet* NewAttributeSet, USprintComponent* NewSprintComponent, UInventoryComponent* NewInventoryComp)
{
	if (NewAttributeSet)
	{
		// 保存弱引用、订阅变化，并主动推送一次初始值，避免 UI 等待首次 Effect 才刷新。
		AttributeSetRef = NewAttributeSet;
		NewAttributeSet->OnHealthChanged.AddDynamic(this, &UGameHUDWidget::OnGASHealthUpdate);
		NewAttributeSet->OnStaminaChanged.AddDynamic(this, &UGameHUDWidget::OnGASStaminaUpdate);
		OnGASHealthUpdate(NewAttributeSet->GetHealth(), NewAttributeSet->GetMaxHealth());
		OnGASStaminaUpdate(NewAttributeSet->GetStamina(), NewAttributeSet->GetMaxStamina());
	}
	else
	{
		UE_LOG(LogTemp, Error, TEXT("HUD GAS 初始化失败：AttributeSet 为空，血条不会更新。"));
	}

	if (NewSprintComponent)
	{
		SprintComponentRef = NewSprintComponent;
		NewSprintComponent->OnStaminaChanged.AddDynamic(this, &UGameHUDWidget::OnStaminaUpdate);
		OnStaminaUpdate(NewSprintComponent->GetCurrentStaminaPercent() * NewSprintComponent->MaxStamina, NewSprintComponent->MaxStamina);
	}

	if (HotbarWidget && NewInventoryComp)
	{
		HotbarWidget->InitializeHotbar(NewInventoryComp);
	}

	InitializeQuestTrackerForHUD();
}

void UGameHUDWidget::InitializeQuestTrackerForHUD()
{
	UQuestTrackerWidget* TrackerWidget = QuestTrackWidget;
	bool bUsedRuntimeLookup = false;
	if (!TrackerWidget)
	{
		// 兼容既有 WBP 未重新编译 BindWidget 字段的情况，并输出实际绑定结果供排查。
		const FName CandidateNames[] = {TEXT("QuestTrackWidget"), TEXT("QuestTrackerWidget")};
		for (const FName CandidateName : CandidateNames)
		{
			UWidget* CandidateWidget = GetWidgetFromName(CandidateName);
			UE_LOG(LogTemp, Log,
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
	UE_LOG(LogTemp, Log,
		TEXT("[QuestHUD] HUD 任务追踪初始化：HUD=%s，BindWidget=%s，RuntimeLookup=%s，Tracker=%s，GameInstance=%s，Subsystem=%s。"),
		*GetNameSafe(this),
		QuestTrackWidget ? TEXT("true") : TEXT("false"),
		bUsedRuntimeLookup ? TEXT("true") : TEXT("false"),
		*GetNameSafe(TrackerWidget),
		*GetNameSafe(GameInstance),
		*GetNameSafe(QuestSubsystem));

	if (!TrackerWidget || !QuestSubsystem)
	{
		UE_LOG(LogTemp, Warning,
			TEXT("[QuestHUD] HUD 任务追踪未绑定：请确认 WBP_HUD 内嵌 UQuestTrackerWidget 名为 QuestTrackWidget，且 GameInstance 已创建 UDialogueQuestSubsystem。"));
		return;
	}

	if (TrackerWidget->GetClass() == UQuestTrackerWidget::StaticClass())
	{
		UE_LOG(LogTemp, Error,
			TEXT("[QuestHUD] HUD 使用了原生 UQuestTrackerWidget：请将 WBP_HUD 的 QuestTrackerWidget 替换为 /Game/UI/Quest/QuestTrack/WBP_QuestTracker，原生实例没有 Designer BindWidget 子控件。"));
	}

	TrackerWidget->InitializeQuestTracker(QuestSubsystem);
	UE_LOG(LogTemp, Log,
		TEXT("[QuestHUD] HUD 任务追踪初始化完成：Tracker=%s，Class=%s，Visibility=%d。"),
		*GetNameSafe(TrackerWidget),
		*GetNameSafe(TrackerWidget->GetClass()),
		static_cast<int32>(TrackerWidget->GetVisibility()));
}

void UGameHUDWidget::NativeDestruct()
{
	// Dynamic Delegate 持有对象绑定；Widget 销毁时对称解绑可避免重复初始化和悬空回调。
	if (UAttributeComponent* AttributeComponent = AttributeCompRef.Get())
	{
		AttributeComponent->OnHealthChanged.RemoveDynamic(this, &UGameHUDWidget::OnHealthUpdate);
	}
	if (UEscapeAttributeSet* AttributeSet = AttributeSetRef.Get())
	{
		AttributeSet->OnHealthChanged.RemoveDynamic(this, &UGameHUDWidget::OnGASHealthUpdate);
		AttributeSet->OnStaminaChanged.RemoveDynamic(this, &UGameHUDWidget::OnGASStaminaUpdate);
	}
	if (USprintComponent* SprintComponent = SprintComponentRef.Get())
	{
		SprintComponent->OnStaminaChanged.RemoveDynamic(this, &UGameHUDWidget::OnStaminaUpdate);
	}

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

void UGameHUDWidget::OnHealthUpdate(float CurrentHealth, float MaxHealth) 
{
	if (HealthProgressBar) 
	{
		HealthProgressBar->SetPercent(MaxHealth > 0.0f ? CurrentHealth / MaxHealth : 0);
	}

	if (HealthText) 
	{
		FString HealthStr = FString::Printf(TEXT("%.0f / %.0f"), CurrentHealth, MaxHealth);
		HealthText->SetText(FText::FromString(HealthStr));
	}
}

void UGameHUDWidget::OnStaminaUpdate(float CurrentStamina, float MaxStamina) 
{
	if (StaminaProgressBar) 
	{
		StaminaProgressBar->SetPercent(MaxStamina > 0.0f ? CurrentStamina / MaxStamina : 0);
	}

	if (StaminaText) 
	{
		FString StaminaStr = FString::Printf(TEXT("%.0f / %.0f"), CurrentStamina, MaxStamina);
		StaminaText->SetText(FText::FromString(StaminaStr));
	}
}
