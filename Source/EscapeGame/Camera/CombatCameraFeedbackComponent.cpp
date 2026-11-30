#include "Camera/CombatCameraFeedbackComponent.h"

#include "AbilitySystemInterface.h"
#include "Camera/PlayerCameraManager.h"
#include "Combat/GAS/EscapeAbilitySystemComponent.h"
#include "Combat/GAS/EscapeAttributeSet.h"
#include "Core/EscapeGameplayTags.h"
#include "GameplayEffectExtension.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"

UCombatCameraFeedbackComponent::UCombatCameraFeedbackComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

void UCombatCameraFeedbackComponent::BeginPlay()
{
	Super::BeginPlay();
	const IAbilitySystemInterface* AbilityOwner = Cast<IAbilitySystemInterface>(GetOwner());
	UEscapeAbilitySystemComponent* ASC = AbilityOwner
		? Cast<UEscapeAbilitySystemComponent>(AbilityOwner->GetAbilitySystemComponent()) : nullptr;
	if (!ASC)
	{
		return;
	}
	BoundASC = ASC;
	ASC->OnCombatHitResolved.AddUniqueDynamic(this, &UCombatCameraFeedbackComponent::HandleCombatHitResolved);
	ASC->OnParrySucceeded.AddUniqueDynamic(this, &UCombatCameraFeedbackComponent::HandleParrySucceeded);
	HealthChangedHandle = ASC->GetGameplayAttributeValueChangeDelegate(UEscapeAttributeSet::GetHealthAttribute())
		.AddUObject(this, &UCombatCameraFeedbackComponent::HandleHealthChanged);
}

void UCombatCameraFeedbackComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UEscapeAbilitySystemComponent* ASC = BoundASC.Get())
	{
		ASC->OnCombatHitResolved.RemoveDynamic(this, &UCombatCameraFeedbackComponent::HandleCombatHitResolved);
		ASC->OnParrySucceeded.RemoveDynamic(this, &UCombatCameraFeedbackComponent::HandleParrySucceeded);
		ASC->GetGameplayAttributeValueChangeDelegate(UEscapeAttributeSet::GetHealthAttribute()).Remove(HealthChangedHandle);
	}
	BoundASC.Reset();
	HealthChangedHandle.Reset();
	StopFeedback(true);
	LastPlayedTimes.Reset();
	Super::EndPlay(EndPlayReason);
}

bool UCombatCameraFeedbackComponent::PlayFeedback(ECombatCameraFeedback Feedback)
{
	const APawn* Pawn = Cast<APawn>(GetOwner());
	APlayerController* PC = Pawn ? Cast<APlayerController>(Pawn->GetController()) : nullptr;
	if (!bFeedbackEnabled || !IsValid(FeedbackProfile) || !PC || !PC->IsLocalController() ||
		PC->GetViewTarget() != Pawn || !PC->PlayerCameraManager || !GetWorld())
	{
		return false;
	}
	const FCombatCameraShakeSettings* Settings = FeedbackProfile->FindSettings(Feedback);
	if (!Settings || !Settings->ShakeClass || !FMath::IsFinite(Settings->Scale) ||
		!FMath::IsFinite(GlobalScale) || !FMath::IsFinite(MaxPlaybackScale) ||
		!FMath::IsFinite(Settings->MinInterval) || Settings->Scale <= 0.f || GlobalScale <= 0.f || MaxPlaybackScale <= 0.f)
	{
		return false;
	}
	const double Now = GetWorld()->GetTimeSeconds();
	if (const double* LastTime = LastPlayedTimes.Find(Feedback))
	{
		if (Now - *LastTime < FMath::Max(Settings->MinInterval, 0.f))
		{
			return false;
		}
	}
	UCameraShakeBase* Existing = ActiveShake.Get();
	if (Existing && !Existing->IsFinished() && ActiveCameraManager.Get() == PC->PlayerCameraManager &&
		Settings->Priority < ActivePriority)
	{
		return false;
	}
	// 一次只保留一个战斗反馈；不让轻重击、受击与弹反的振幅相加失控。
	StopFeedback(true);
	const float Scale = static_cast<float>(FMath::Min(
		static_cast<double>(Settings->Scale) * GlobalScale, static_cast<double>(MaxPlaybackScale)));
	UCameraShakeBase* Started = PC->PlayerCameraManager->StartCameraShake(
		Settings->ShakeClass, Scale, ECameraShakePlaySpace::CameraLocal);
	if (!Started)
	{
		return false;
	}
	ActiveShake = Started;
	ActiveCameraManager = PC->PlayerCameraManager;
	ActivePriority = Settings->Priority;
	LastPlayedTimes.Add(Feedback, Now);
	if (bLogFeedback)
	{
		UE_LOG(LogTemp, Log, TEXT("[战斗镜头] 角色=%s 事件=%s 蓝图=%s 强度=%.2f"),
			*GetNameSafe(GetOwner()), *StaticEnum<ECombatCameraFeedback>()->GetDisplayNameTextByValue(static_cast<int64>(Feedback)).ToString(),
			*GetNameSafe(Settings->ShakeClass.Get()), Scale);
	}
	return true;
}

void UCombatCameraFeedbackComponent::StopFeedback(bool bImmediately)
{
	if (APlayerCameraManager* Manager = ActiveCameraManager.Get())
	{
		if (UCameraShakeBase* Shake = ActiveShake.Get(); Shake && !Shake->IsFinished())
		{
			Manager->StopCameraShake(Shake, bImmediately);
		}
	}
	if (bImmediately || !ActiveShake.IsValid() || ActiveShake->IsFinished())
	{
		ActiveShake.Reset();
		ActiveCameraManager.Reset();
		ActivePriority = 0;
	}
}

void UCombatCameraFeedbackComponent::HandleCombatHitResolved(FEscapeCombatHitResolvedData HitData)
{
	if (!HitData.DamageResult.bApplied &&
		!(bIncludePostureOnlyHits && HitData.DamageResult.bPostureDamageApplied))
	{
		return;
	}
	const FGameplayTag& Action = HitData.ActionTag;
	const bool bHeavy = Action == EscapeGameplayTags::Ability_Combat_PowerAttack ||
		Action == EscapeGameplayTags::Action_ChargedAttack_Release ||
		Action == EscapeGameplayTags::Action_Combat_Heavy_Charge ||
		Action == EscapeGameplayTags::Ability_Combat_Execution ||
		(bAirAttackUsesHeavyFeedback && (Action == EscapeGameplayTags::Action_Combat_AirAttack ||
			Action == EscapeGameplayTags::Ability_Combat_AirAttack));
	PlayFeedback(bHeavy ? ECombatCameraFeedback::HeavyHit : ECombatCameraFeedback::LightHit);
}

void UCombatCameraFeedbackComponent::HandleParrySucceeded(AActor* AttackerActor)
{
	PlayFeedback(ECombatCameraFeedback::ParrySuccess);
}

void UCombatCameraFeedbackComponent::HandleHealthChanged(const FOnAttributeChangeData& Data)
{
	const float Loss = Data.OldValue - Data.NewValue;
	// 只接收 GameplayEffect 的负向生命修改，忽略初始赋值和最大生命变化引起的收缩。
	if (Data.GEModData && Data.GEModData->EvaluatedData.Attribute == UEscapeAttributeSet::GetHealthAttribute() &&
		Data.GEModData->EvaluatedData.Magnitude < 0.f &&
		FMath::IsFinite(Loss) && FMath::IsFinite(MinimumHealthLoss) &&
		Loss > 0.f && Loss >= FMath::Max(MinimumHealthLoss, 0.f))
	{
		PlayFeedback(ECombatCameraFeedback::PlayerHurt);
	}
}
