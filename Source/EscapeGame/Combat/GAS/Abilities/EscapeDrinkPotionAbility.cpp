#include "Combat/GAS/Abilities/EscapeDrinkPotionAbility.h"

#include "Abilities/Tasks/AbilityTask_PlayMontageAndWait.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Character/Components/SprintComponent.h"
#include "Character/EscapeGameCharacter.h"
#include "Combat/FSM/CombatActionArbiterComponent.h"
#include "Combat/GAS/EscapeAbilitySystemComponent.h"
#include "Core/EscapeGameplayTags.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Inventory/InventoryComponent.h"
#include "TimerManager.h"

UEscapeDrinkPotionAbility::UEscapeDrinkPotionAbility()
{
	AbilityTag = EscapeGameplayTags::Ability_Combat_DrinkPotion;
	FGameplayTagContainer AssetTags;
	AssetTags.AddTag(AbilityTag);
	SetAssetTags(AssetTags);
	ActivationOwnedTags.AddTag(EscapeGameplayTags::Action_State_UsingItem);
	ActivationBlockedTags.AddTag(EscapeGameplayTags::Action_State_Dead);
	ActivationBlockedTags.AddTag(EscapeGameplayTags::State_Debuff_Stun);
	ActivationBlockedTags.AddTag(EscapeGameplayTags::State_Debuff_Knockdown);
	ActivationBlockedTags.AddTag(EscapeGameplayTags::State_Status_Executable);
}

void UEscapeDrinkPotionAbility::ActivateAbility(
	const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo,
	const FGameplayEventData* TriggerEventData)
{
	bEndingAction = false;
	UEscapeAbilitySystemComponent* ASC = GetEscapeAbilitySystemComponent();
	UInventoryComponent* Inventory = nullptr;
	FGuid ReservationId;
	if (!ActorInfo || !ASC || !ASC->ConsumePendingPotionAction(this, Inventory, ReservationId))
	{
		UE_LOG(LogTemp, Warning, TEXT("喝药动作启动失败：缺少待执行物品预留或 ASC。"));
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}

	ActiveInventory = Inventory;
	ActiveReservationId = ReservationId;
	AEscapeGameCharacter* Character = Cast<AEscapeGameCharacter>(GetEscapeAvatarActor());
	UCharacterMovementComponent* Movement = Character ? Character->GetCharacterMovement() : nullptr;
	if (!Character || !Movement || !ReadCurrentMovementState(bStartedMoving, bStartedRunning))
	{
		UE_LOG(LogTemp, Warning, TEXT("喝药动作启动失败：Avatar 无效或当前空中状态没有对应动画。"));
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}

	ActivePotionMontage = Character->GetDrinkPotionMontage(bStartedMoving, bStartedRunning);
	UAnimInstance* AnimInstance = Character->GetMesh() ? Character->GetMesh()->GetAnimInstance() : nullptr;
	if (!ActivePotionMontage || ActivePotionMontage->GetPlayLength() <= 0.f || !AnimInstance)
	{
		UE_LOG(LogTemp, Warning, TEXT("喝药动作启动失败：当前移动状态对应的 Montage 未配置。"));
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}

	MontageTask = UAbilityTask_PlayMontageAndWait::CreatePlayMontageAndWaitProxy(
		this, NAME_None, ActivePotionMontage, 1.f);
	if (!MontageTask)
	{
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}
	MontageTask->OnCompleted.AddDynamic(this, &UEscapeDrinkPotionAbility::HandleMontageCompleted);
	MontageTask->OnBlendOut.AddDynamic(this, &UEscapeDrinkPotionAbility::HandleMontageBlendOut);
	MontageTask->OnInterrupted.AddDynamic(this, &UEscapeDrinkPotionAbility::HandleMontageInterrupted);
	MontageTask->OnCancelled.AddDynamic(this, &UEscapeDrinkPotionAbility::HandleMontageInterrupted);
	ASC->OnPotionCommitRequested.BindUObject(this, &UEscapeDrinkPotionAbility::HandlePotionCommit);
	MontageTask->ReadyForActivation();
	if (!IsActive() || !MontageTask)
	{
		return;
	}

	FAnimMontageInstance* MontageInstance = AnimInstance->GetActiveInstanceForMontage(ActivePotionMontage);
	if (!MontageInstance)
	{
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}
	ActiveMontageInstanceId = MontageInstance->GetInstanceID();
	if (UCombatActionArbiterComponent* Arbiter = Character->FindComponentByClass<UCombatActionArbiterComponent>())
	{
		Arbiter->NotifyCombatAbilityActivated(
			this, EMasterCombatState::UsingItem, EscapeGameplayTags::Ability_Combat_DrinkPotion);
	}
	if (!bAllowMovementStateChangeDuringDrink)
	{
		if (UWorld* World = GetWorld())
		{
			World->GetTimerManager().SetTimer(
				MovementStatePollHandle, this, &UEscapeDrinkPotionAbility::PollMovementState, 0.05f, true);
		}
	}
}

bool UEscapeDrinkPotionAbility::ReadCurrentMovementState(bool& bOutMoving, bool& bOutRunning) const
{
	bOutMoving = false;
	bOutRunning = false;
	const AEscapeGameCharacter* Character = Cast<AEscapeGameCharacter>(GetEscapeAvatarActor());
	const UCharacterMovementComponent* Movement = Character ? Character->GetCharacterMovement() : nullptr;
	if (!Character || !Movement || !Movement->IsMovingOnGround())
	{
		return false;
	}

	bOutMoving = Movement->Velocity.SizeSquared2D() > FMath::Square(10.f);
	const USprintComponent* SprintComponent = Character->FindComponentByClass<USprintComponent>();
	bOutRunning = bOutMoving && SprintComponent && SprintComponent->ReturnSprintState();
	return true;
}

void UEscapeDrinkPotionAbility::PollMovementState()
{
	if (!IsActive() || bEndingAction)
	{
		return;
	}
	bool bIsMoving = false;
	bool bIsRunning = false;
	if (!ReadCurrentMovementState(bIsMoving, bIsRunning) ||
		bIsMoving != bStartedMoving || bIsRunning != bStartedRunning)
	{
		EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, true);
	}
}

bool UEscapeDrinkPotionAbility::HandlePotionCommit(
	USkeletalMeshComponent* SourceMesh, UAnimSequenceBase* Animation, int32 MontageInstanceId)
{
	if (!IsActive() || bEndingAction || bCommitAttempted || MontageInstanceId != ActiveMontageInstanceId ||
		!ActivePotionMontage || Animation != ActivePotionMontage)
	{
		return false;
	}

	AEscapeGameCharacter* Character = Cast<AEscapeGameCharacter>(GetEscapeAvatarActor());
	bool bIsMoving = false;
	bool bIsRunning = false;
	if (!Character || SourceMesh != Character->GetMesh() ||
		!ReadCurrentMovementState(bIsMoving, bIsRunning) ||
		(!bAllowMovementStateChangeDuringDrink && (bIsMoving != bStartedMoving || bIsRunning != bStartedRunning)))
	{
		EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, true);
		return false;
	}

	bCommitAttempted = true;
	if (!ActiveInventory || !ActiveInventory->CommitConsumableUse(ActiveReservationId))
	{
		EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, true);
		return false;
	}
	return true;
}

void UEscapeDrinkPotionAbility::HandleMontageCompleted()
{
	if (IsActive() && !bEndingAction)
	{
		EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, false);
	}
}

void UEscapeDrinkPotionAbility::HandleMontageInterrupted()
{
	if (IsActive() && !bEndingAction)
	{
		EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, true);
	}
}

void UEscapeDrinkPotionAbility::HandleMontageBlendOut()
{
	if (AActor* AvatarActor = GetEscapeAvatarActor())
	{
		if (UCombatActionArbiterComponent* Arbiter = AvatarActor->FindComponentByClass<UCombatActionArbiterComponent>())
		{
			Arbiter->NotifyActiveActionBlendOut(this);
		}
	}
}

void UEscapeDrinkPotionAbility::EndAbility(
	const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo,
	bool bReplicateEndAbility,
	bool bWasCancelled)
{
	if (bEndingAction)
	{
		return;
	}
	bEndingAction = true;
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(MovementStatePollHandle);
	}
	if (MontageTask)
	{
		MontageTask->OnCompleted.RemoveDynamic(this, &UEscapeDrinkPotionAbility::HandleMontageCompleted);
		MontageTask->OnBlendOut.RemoveDynamic(this, &UEscapeDrinkPotionAbility::HandleMontageBlendOut);
		MontageTask->OnInterrupted.RemoveDynamic(this, &UEscapeDrinkPotionAbility::HandleMontageInterrupted);
		MontageTask->OnCancelled.RemoveDynamic(this, &UEscapeDrinkPotionAbility::HandleMontageInterrupted);
		// EndTask 不会按 Ability 结束处理停播；先结束自身动画任务，再释放物品占用。
		MontageTask->TaskOwnerEnded();
		MontageTask = nullptr;
	}
	if (UEscapeAbilitySystemComponent* ASC = GetEscapeAbilitySystemComponent())
	{
		ASC->FinishPotionAction(this, ActiveReservationId);
	}
	if (ActiveInventory && ActiveReservationId.IsValid())
	{
		ActiveInventory->CancelConsumableUse(ActiveReservationId);
	}
	ActiveInventory = nullptr;
	ActiveReservationId.Invalidate();
	ActivePotionMontage = nullptr;
	ActiveMontageInstanceId = INDEX_NONE;
	bStartedMoving = false;
	bStartedRunning = false;
	bCommitAttempted = false;
	Super::EndAbility(Handle, ActorInfo, ActivationInfo, bReplicateEndAbility, bWasCancelled);
}
