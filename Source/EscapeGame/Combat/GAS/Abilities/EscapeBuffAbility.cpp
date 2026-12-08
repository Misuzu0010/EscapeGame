#include "Combat/GAS/Abilities/EscapeBuffAbility.h"

#include "Abilities/Tasks/AbilityTask_PlayMontageAndWait.h"
#include "Abilities/Tasks/AbilityTask_WaitMovementModeChange.h"
#include "Animation/AnimMontage.h"
#include "Combat/GAS/EscapeAbilitySystemComponent.h"
#include "Core/EscapeGameplayTags.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Inventory/InventoryComponent.h"
#include "Inventory/Items/ItemAction_Boosting.h"

UEscapeBuffAbility::UEscapeBuffAbility()
{
	InitializeEscapeAbilityTags(EscapeGameplayTags::Ability_Combat_Buff);
	ActivationOwnedTags.AddTag(EscapeGameplayTags::Action_State_UsingItem);
	ActivationBlockedTags.AddTag(EscapeGameplayTags::Action_State_Dead);
	ActivationBlockedTags.AddTag(EscapeGameplayTags::State_Debuff_Stun);
	ActivationBlockedTags.AddTag(EscapeGameplayTags::State_Debuff_Knockdown);
	ActivationBlockedTags.AddTag(EscapeGameplayTags::State_Status_Executable);
}

bool UEscapeBuffAbility::CanActivateAbility(
	const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayTagContainer* SourceTags,
	const FGameplayTagContainer* TargetTags,
	FGameplayTagContainer* OptionalRelevantTags) const
{
	if (!Super::CanActivateAbility(Handle, ActorInfo, SourceTags, TargetTags, OptionalRelevantTags))
	{
		return false;
	}

	const UEscapeAbilitySystemComponent* ASC = ActorInfo
		? Cast<UEscapeAbilitySystemComponent>(ActorInfo->AbilitySystemComponent.Get())
		: nullptr;
	return ASC && ASC->HasPendingBuffAction();
}

void UEscapeBuffAbility::ActivateAbility(
	const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo,
	const FGameplayEventData* TriggerEventData)
{
	UEscapeAbilitySystemComponent* ASC = GetEscapeAbilitySystemComponent();
	// 用原生指针接收输出参数，成功后再写入受 GC 跟踪的成员。
	UItemAction_Boosting* BuffDefinition = nullptr;
	UInventoryComponent* BuffInventory = nullptr;
	FGuid BuffReservationId;
	if (!ActorInfo || !ASC ||
		!ASC->ConsumePendingBuffAction(this, BuffDefinition, ActiveBuffActionId, BuffInventory, BuffReservationId))
	{
		UE_LOG(LogTemp, Warning, TEXT("Buff 动作启动失败：缺少待执行的 Buff 定义或 ASC。"));
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}

	ActiveBuffDefinition = BuffDefinition;
	ActiveInventory = BuffInventory;
	ActiveReservationId = BuffReservationId;

	ACharacter* Character = Cast<ACharacter>(GetEscapeAvatarActor());
	UCharacterMovementComponent* Movement = Character ? Character->GetCharacterMovement() : nullptr;
	if (!Character || !Movement)
	{
		UE_LOG(LogTemp, Warning, TEXT("Buff 动作启动失败：Avatar 不是有效角色或缺少 CharacterMovement。"));
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}

	bStartedGrounded = Movement->IsMovingOnGround();
	if (!bStartedGrounded && !Movement->IsFalling())
	{
		UE_LOG(LogTemp, Warning, TEXT("Buff 动作启动失败：角色当前既不在可行走地面也不处于 Falling。"));
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}

	ActiveBuffMontage = bStartedGrounded
		? ActiveBuffDefinition->GroundBuffMontage
		: ActiveBuffDefinition->AirBuffMontage;
	if (!ActiveBuffMontage || ActiveBuffMontage->GetPlayLength() <= 0.f || !ActorInfo->GetAnimInstance())
	{
		UE_LOG(LogTemp, Warning, TEXT("Buff 动作启动失败：与地空状态匹配的 Montage 无效。"));
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}

	MontageTask = CreateAbilityMontageTask(ActiveBuffMontage, 1.f, NAME_None, true, 1.f, 0.f, false);
	if (!MontageTask)
	{
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}
	MontageTask->OnCompleted.AddDynamic(this, &UEscapeBuffAbility::HandleMontageCompleted);
	MontageTask->OnInterrupted.AddDynamic(this, &UEscapeBuffAbility::HandleMontageInterrupted);
	MontageTask->OnCancelled.AddDynamic(this, &UEscapeBuffAbility::HandleMontageInterrupted);

	StartMovementModeWatcher();
	if (!MovementModeTask)
	{
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}

	MontageTask->ReadyForActivation();
	if (!IsActive() || !MontageTask)
	{
		return;
	}
	FAnimMontageInstance* ActiveMontageInstance = ActorInfo->GetAnimInstance()->GetActiveInstanceForMontage(ActiveBuffMontage);
	if (!ActiveMontageInstance)
	{
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}
	ActiveMontageInstanceId = ActiveMontageInstance->GetInstanceID();
	NotifyArbiterAbilityActivated(EMasterCombatState::UsingItem);

	// 任务建立期间若地空状态已变化，拒绝开始并保证提交帧前不会应用效果。
	if (Movement->IsMovingOnGround() != bStartedGrounded)
	{
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
	}
}

bool UEscapeBuffAbility::NotifyBuffCommit(
	USkeletalMeshComponent* SourceMesh,
	UAnimSequenceBase* Animation,
	int32 ActionId,
	int32 MontageInstanceId)
{
	ACharacter* Character = Cast<ACharacter>(GetEscapeAvatarActor());
	UCharacterMovementComponent* Movement = Character ? Character->GetCharacterMovement() : nullptr;
	if (!IsActive() || IsEndingEscapeAbility() || bCommitAttempted || ActionId != ActiveBuffActionId ||
		MontageInstanceId != ActiveMontageInstanceId || !Character ||
		SourceMesh != Character->GetMesh() || Animation != ActiveBuffMontage || !Movement ||
		Movement->IsMovingOnGround() != bStartedGrounded)
	{
		return false;
	}

	bCommitAttempted = true;
	bool bApplied = false;
	if (IsValid(ActiveInventory) && ActiveReservationId.IsValid())
	{
		// 来自背包物品的 Buff 动作通过统一预留事务扣减库存并调用 ApplyCommittedEffect -> ApplyBuff。
		bApplied = ActiveInventory->CommitConsumableUse(ActiveReservationId);
	}
	else
	{
		bApplied = ActiveBuffDefinition && ActiveBuffDefinition->ApplyBuff(Character);
	}
	if (!bApplied)
	{
		UE_LOG(LogTemp, Warning, TEXT("Buff Notify 提交失败：ActionId=%d, Definition=%s。"),
			ActionId, *GetNameSafe(ActiveBuffDefinition));
	}
	return bApplied;
}

void UEscapeBuffAbility::StartMovementModeWatcher()
{
	MovementModeTask = UAbilityTask_WaitMovementModeChange::CreateWaitMovementModeChange(this, MOVE_None);
	if (!MovementModeTask)
	{
		return;
	}
	MovementModeTask->OnChange.AddDynamic(this, &UEscapeBuffAbility::HandleMovementModeChanged);
	MovementModeTask->ReadyForActivation();
}

void UEscapeBuffAbility::HandleMovementModeChanged(EMovementMode NewMovementMode)
{
	MovementModeTask = nullptr;
	ACharacter* Character = Cast<ACharacter>(GetEscapeAvatarActor());
	UCharacterMovementComponent* Movement = Character ? Character->GetCharacterMovement() : nullptr;
	if (!IsActive() || IsEndingEscapeAbility() || !Movement)
	{
		return;
	}

	if (Movement->IsMovingOnGround() != bStartedGrounded)
	{
		EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, true);
		return;
	}
	StartMovementModeWatcher();
}

void UEscapeBuffAbility::HandleMontageCompleted()
{
	if (IsActive() && !IsEndingEscapeAbility())
	{
		EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, false);
	}
}

void UEscapeBuffAbility::HandleMontageInterrupted()
{
	if (IsActive() && !IsEndingEscapeAbility())
	{
		EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, true);
	}
}

void UEscapeBuffAbility::OnEscapeAbilityEnd(
	const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo,
	bool bReplicateEndAbility,
	bool bWasCancelled)
{
	if (MovementModeTask)
	{
		MovementModeTask->OnChange.RemoveDynamic(this, &UEscapeBuffAbility::HandleMovementModeChanged);
		MovementModeTask->EndTask();
		MovementModeTask = nullptr;
	}
	StopAbilityMontageTask(MontageTask);
	if (UEscapeAbilitySystemComponent* ASC = GetEscapeAbilitySystemComponent())
	{
		ASC->FinishBuffAction(this, ActiveBuffActionId);
	}
	if (IsValid(ActiveInventory) && ActiveReservationId.IsValid())
	{
		// 若在 Notify 帧前被打断或提前取消，则释放未提交预留、恢复背包可用数量；已提交则为空操作。
		ActiveInventory->CancelConsumableUse(ActiveReservationId);
	}

	ActiveBuffDefinition = nullptr;
	ActiveInventory = nullptr;
	ActiveReservationId.Invalidate();
	ActiveBuffMontage = nullptr;
	ActiveBuffActionId = INDEX_NONE;
	ActiveMontageInstanceId = INDEX_NONE;
	bStartedGrounded = false;
	bCommitAttempted = false;
}
