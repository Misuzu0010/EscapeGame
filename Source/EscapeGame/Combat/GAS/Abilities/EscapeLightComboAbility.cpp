#include "Combat/GAS/Abilities/EscapeLightComboAbility.h"

#include "Abilities/Tasks/AbilityTask_PlayMontageAndWait.h"
#include "Character/Animation/CharacterAnimData.h"
#include "Combat/GAS/EscapeAbilitySystemComponent.h"
#include "Core/EscapeGameplayTags.h"
#include "Combat/EscapeCombatType.h"
#include "Combat/GAS/EscapeAttributeSet.h"
#include "Character/EscapeGameCharacter.h"
#include "Interfaces/EscapeCombatDamageable.h"
#include "AbilitySystemInterface.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"

UEscapeLightComboAbility::UEscapeLightComboAbility()
{
	AbilityTags.AddTag(EscapeGameplayTags::Ability_Combat_LightCombo);
	ActivationOwnedTags.AddTag(EscapeGameplayTags::Action_State_Attacking);
	ActivationBlockedTags.AddTag(EscapeGameplayTags::State_Status_Invincible);
	ActivationBlockedTags.AddTag(EscapeGameplayTags::State_Status_Executable);
}

void UEscapeLightComboAbility::ActivateAbility(
	const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo,
	const FGameplayEventData* TriggerEventData)
{
	if (!ActorInfo || !ActorInfo->AbilitySystemComponent.IsValid() || !CombatData)
	{
		UE_LOG(LogTemp, Warning, TEXT("LightCombo 激活失败：ActorInfo、ASC 或 CombatData 无效。"));
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}

	CurrentSegmentIndex = 0;
	HitActorsThisAction.Reset();
	bBufferedLightInput = false;
	bComboWindowActive = false;

	UEscapeAbilitySystemComponent* ASC = GetEscapeAbilitySystemComponent();
	if (!ASC)
	{
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}

	ASC->OnCombatWindowBegin.AddDynamic(this, &UEscapeLightComboAbility::HandleCombatWindowBegin);
	ASC->OnCombatWindowEnd.AddDynamic(this, &UEscapeLightComboAbility::HandleCombatWindowEnd);
	ASC->OnCombatTraceRequested.AddDynamic(this, &UEscapeLightComboAbility::HandleCombatTraceRequested);
	ASC->OnCombatHitResolved.AddDynamic(this, &UEscapeLightComboAbility::HandleCombatHitResolved);
	ASC->RegisterActiveLightComboAbility(this);

	if (!StartComboSegment(CurrentSegmentIndex))
	{
		UnbindCombatDelegates();
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
	}
}

void UEscapeLightComboAbility::EndAbility(
	const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo,
	bool bReplicateEndAbility,
	bool bWasCancelled)
{
	UnbindCombatDelegates();

	if (MontageTask)
	{
		MontageTask->EndTask();
		MontageTask = nullptr;
	}

	CurrentSegmentIndex = 0;
	HitActorsThisAction.Reset();
	bBufferedLightInput = false;
	bComboWindowActive = false;

	Super::EndAbility(Handle, ActorInfo, ActivationInfo, bReplicateEndAbility, bWasCancelled);
}

void UEscapeLightComboAbility::QueueLightAttackInput()
{
	if (bComboWindowActive)
	{
		bBufferedLightInput = true;
	}
}

bool UEscapeLightComboAbility::StartComboSegment(int32 SegmentIndex)
{
	if (!CombatData || SegmentIndex < 0 || SegmentIndex > 3)
	{
		UE_LOG(LogTemp, Warning, TEXT("LightCombo 段播放失败：SegmentIndex=%d 或 CombatData 无效。"), SegmentIndex);
		return false;
	}

	const FGameplayTag SegmentTags[] = {
		EscapeGameplayTags::Action_Combat_Light_1,
		EscapeGameplayTags::Action_Combat_Light_2,
		EscapeGameplayTags::Action_Combat_Light_3,
		EscapeGameplayTags::Action_Combat_Light_4};
	const FCombatActionDefinition* ActionDefinition = CombatData->CombatActionMap.Find(SegmentTags[SegmentIndex]);
	if (!ActionDefinition || ActionDefinition->Montage.IsNull())
	{
		UE_LOG(LogTemp, Warning, TEXT("LightCombo 段播放失败：缺少动作定义或 Montage，SegmentIndex=%d。"), SegmentIndex);
		return false;
	}

	UAnimMontage* Montage = ActionDefinition->Montage.LoadSynchronous();
	if (!Montage)
	{
		UE_LOG(LogTemp, Warning, TEXT("LightCombo 段播放失败：Montage 加载失败，SegmentIndex=%d。"), SegmentIndex);
		return false;
	}

	MontageTask = UAbilityTask_PlayMontageAndWait::CreatePlayMontageAndWaitProxy(
		this,
		NAME_None,
		Montage,
		ActionDefinition->PlayRate);
	if (!MontageTask)
	{
		UE_LOG(LogTemp, Warning, TEXT("LightCombo 段播放失败：无法创建 Montage Task，SegmentIndex=%d。"), SegmentIndex);
		return false;
	}

	MontageTask->OnCompleted.AddDynamic(this, &UEscapeLightComboAbility::HandleMontageCompleted);
	MontageTask->OnBlendOut.AddDynamic(this, &UEscapeLightComboAbility::HandleMontageBlendOut);
	MontageTask->OnInterrupted.AddDynamic(this, &UEscapeLightComboAbility::HandleMontageInterrupted);
	MontageTask->OnCancelled.AddDynamic(this, &UEscapeLightComboAbility::HandleMontageCancelled);
	MontageTask->ReadyForActivation();
	return true;
}

void UEscapeLightComboAbility::FinishComboSegment()
{
	if (bBufferedLightInput && CurrentSegmentIndex < 3)
	{
		bBufferedLightInput = false;
		++CurrentSegmentIndex;
		HitActorsThisAction.Reset();
		if (StartComboSegment(CurrentSegmentIndex))
		{
			return;
		}
	}

	if (CurrentActorInfo)
	{
		EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, false);
	}
}

void UEscapeLightComboAbility::UnbindCombatDelegates()
{
	if (UEscapeAbilitySystemComponent* ASC = GetEscapeAbilitySystemComponent())
	{
		ASC->OnCombatWindowBegin.RemoveDynamic(this, &UEscapeLightComboAbility::HandleCombatWindowBegin);
		ASC->OnCombatWindowEnd.RemoveDynamic(this, &UEscapeLightComboAbility::HandleCombatWindowEnd);
		ASC->OnCombatTraceRequested.RemoveDynamic(this, &UEscapeLightComboAbility::HandleCombatTraceRequested);
		ASC->OnCombatHitResolved.RemoveDynamic(this, &UEscapeLightComboAbility::HandleCombatHitResolved);
		ASC->UnregisterActiveLightComboAbility(this);
	}
}

void UEscapeLightComboAbility::HandleMontageCompleted()
{
	FinishComboSegment();
}

void UEscapeLightComboAbility::HandleMontageBlendOut()
{
}

void UEscapeLightComboAbility::HandleMontageInterrupted()
{
	if (CurrentActorInfo)
	{
		EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, true);
	}
}

void UEscapeLightComboAbility::HandleMontageCancelled()
{
	if (CurrentActorInfo)
	{
		EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, true);
	}
}

void UEscapeLightComboAbility::HandleCombatWindowBegin(FGameplayTag WindowTag)
{
	bComboWindowActive = WindowTag == EscapeGameplayTags::Window_Combat_Combo;
}

void UEscapeLightComboAbility::HandleCombatWindowEnd(FGameplayTag WindowTag)
{
	if (WindowTag == EscapeGameplayTags::Window_Combat_Combo)
	{
		bComboWindowActive = false;
	}
}

void UEscapeLightComboAbility::HandleCombatTraceRequested(FName DamageSourceBone)
{
	AEscapeGameCharacter* Character = Cast<AEscapeGameCharacter>(GetEscapeAvatarActor());
	UEscapeAbilitySystemComponent* OwnerASC = GetEscapeAbilitySystemComponent();
	if (!Character || !OwnerASC || !CombatData || !GetWorld())
	{
		return;
	}

	const FGameplayTag SegmentTags[] = { EscapeGameplayTags::Action_Combat_Light_1, EscapeGameplayTags::Action_Combat_Light_2, EscapeGameplayTags::Action_Combat_Light_3, EscapeGameplayTags::Action_Combat_Light_4 };
	const FCombatActionDefinition* ActionDefinition = CombatData->CombatActionMap.Find(SegmentTags[CurrentSegmentIndex]);
	USkeletalMeshComponent* Mesh = Character->GetMesh();
	if (!ActionDefinition || !Mesh)
	{
		return;
	}

	const FVector TraceStart = Mesh->DoesSocketExist(DamageSourceBone) ? Mesh->GetSocketLocation(DamageSourceBone) : Character->GetActorLocation();
	const FVector TraceEnd = TraceStart + Character->GetActorForwardVector() * ActionDefinition->TraceDistance;
	const FCollisionShape Shape = FCollisionShape::MakeSphere(FMath::Max(0.f, ActionDefinition->TraceRadius));
	FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(EscapeLightComboTrace), false, Character);
	FCollisionObjectQueryParams ObjectParams;
	ObjectParams.AddObjectTypesToQuery(ECC_Pawn);
	TArray<FHitResult> Hits;
	if (!GetWorld()->SweepMultiByObjectType(Hits, TraceStart, TraceEnd, FQuat::Identity, ObjectParams, Shape, QueryParams))
	{
		return;
	}

	for (const FHitResult& Hit : Hits)
	{
		AActor* TargetActor = Hit.GetActor();
		const TObjectKey<AActor> TargetKey(TargetActor);
		if (!IsValid(TargetActor) || TargetActor == Character || !TargetActor->Implements<UEscapeCombatDamageable>() || HitActorsThisAction.Contains(TargetKey))
		{
			continue;
		}

		HitActorsThisAction.Add(TargetKey);
		IAbilitySystemInterface* TargetInterface = Cast<IAbilitySystemInterface>(TargetActor);
		UEscapeAbilitySystemComponent* TargetASC = TargetInterface ? Cast<UEscapeAbilitySystemComponent>(TargetInterface->GetAbilitySystemComponent()) : nullptr;
		if (!TargetASC || TargetASC->TryHandleIncomingAttack(Character))
		{
			continue;
		}

		const UEscapeAttributeSet* BeforeAttributes = TargetASC->GetSet<UEscapeAttributeSet>();
		const float OldHealth = BeforeAttributes ? BeforeAttributes->GetHealth() : 0.f;
		if (!OwnerASC->ApplyCombatEffectToTarget(TargetASC, ActionDefinition->BaseDamage * ActionDefinition->DamageMultiplier, ActionDefinition->PostureDamage, 0.f))
		{
			continue;
		}
		const UEscapeAttributeSet* AfterAttributes = TargetASC->GetSet<UEscapeAttributeSet>();
		if (!AfterAttributes)
		{
			continue;
		}

		FEscapeCombatHitResolvedData HitData;
		HitData.TargetActor = TargetActor;
		HitData.ActionTag = SegmentTags[CurrentSegmentIndex];
		HitData.DamageResult.ActualDamage = FMath::Max(0.f, OldHealth - AfterAttributes->GetHealth());
		HitData.DamageResult.bApplied = HitData.DamageResult.ActualDamage > 0.f;
		HitData.DamageResult.bKilled = AfterAttributes->GetHealth() <= 0.f && OldHealth > 0.f;
		if (HitData.DamageResult.bApplied)
		{
			OwnerASC->NotifyCombatHitResolved(HitData);
		}
	}
}

void UEscapeLightComboAbility::HandleCombatHitResolved(FEscapeCombatHitResolvedData HitData)
{
	if (CurrentSegmentIndex != 3 || !HitData.DamageResult.bApplied || !IsValid(HitData.TargetActor))
	{
		return;
	}

	if (UEscapeAbilitySystemComponent* ASC = GetEscapeAbilitySystemComponent())
	{
		ASC->AddLooseGameplayTag(EscapeGameplayTags::Combat_PowerAttackReady);
	}
}
