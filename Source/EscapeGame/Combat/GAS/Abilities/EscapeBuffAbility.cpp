#include "Combat/GAS/Abilities/EscapeBuffAbility.h"

#include "Abilities/Tasks/AbilityTask_PlayMontageAndWait.h"
#include "Abilities/Tasks/AbilityTask_WaitMovementModeChange.h"
#include "Animation/AnimMontage.h"
#include "Character/Components/SprintComponent.h"
#include "Combat/FSM/CombatActionArbiterComponent.h"
#include "Combat/GAS/EscapeAbilitySystemComponent.h"
#include "Core/EscapeGameplayTags.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Inventory/Items/ItemAction_Boosting.h"

UEscapeBuffAbility::UEscapeBuffAbility()
{
	FGameplayTagContainer AssetTags;
	AssetTags.AddTag(EscapeGameplayTags::Ability_Combat_Buff);
	SetAssetTags(AssetTags);
	ActivationOwnedTags.AddTag(EscapeGameplayTags::Action_State_UsingItem);
	ActivationBlockedTags.AddTag(EscapeGameplayTags::Action_State_Dead);
	ActivationBlockedTags.AddTag(EscapeGameplayTags::State_Debuff_Stun);
	ActivationBlockedTags.AddTag(EscapeGameplayTags::State_Debuff_Knockdown);
	ActivationBlockedTags.AddTag(EscapeGameplayTags::State_Status_Executable);
}

void UEscapeBuffAbility::ActivateAbility(
	const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo,
	const FGameplayEventData* TriggerEventData)
{
	bEndingAction = false;
	UEscapeAbilitySystemComponent* ASC = GetEscapeAbilitySystemComponent();
	// 用原生指针接收输出参数，成功后再写入受 GC 跟踪的成员。
	UItemAction_Boosting* BuffDefinition = nullptr;
	if (!ActorInfo || !ASC || !ASC->ConsumePendingBuffAction(this, BuffDefinition, ActiveBuffActionId))
	{
		UE_LOG(LogTemp, Warning, TEXT("Buff 动作启动失败：缺少待执行的 Buff 定义或 ASC。"));
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}

	ActiveBuffDefinition = BuffDefinition;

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

	MontageTask = UAbilityTask_PlayMontageAndWait::CreatePlayMontageAndWaitProxy(
		this, NAME_None, ActiveBuffMontage, 1.f);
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
	if (UCombatActionArbiterComponent* Arbiter = Character->FindComponentByClass<UCombatActionArbiterComponent>())
	{
		Arbiter->NotifyCombatAbilityActivated(
			this, EMasterCombatState::UsingItem, EscapeGameplayTags::Ability_Combat_Buff);
	}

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
	if (!IsActive() || bEndingAction || bCommitAttempted || ActionId != ActiveBuffActionId ||
		MontageInstanceId != ActiveMontageInstanceId || !Character ||
		SourceMesh != Character->GetMesh() || Animation != ActiveBuffMontage || !Movement ||
		Movement->IsMovingOnGround() != bStartedGrounded)
	{
		return false;
	}

	bCommitAttempted = true;
	const bool bApplied = ActiveBuffDefinition && ActiveBuffDefinition->ApplyBuff(Character);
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
	if (!IsActive() || bEndingAction || !Movement)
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
	if (IsActive() && !bEndingAction)
	{
		EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, false);
	}
}

void UEscapeBuffAbility::HandleMontageInterrupted()
{
	if (IsActive() && !bEndingAction)
	{
		EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, true);
	}
}

void UEscapeBuffAbility::EndAbility(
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
	if (MovementModeTask)
	{
		MovementModeTask->OnChange.RemoveDynamic(this, &UEscapeBuffAbility::HandleMovementModeChanged);
		MovementModeTask->EndTask();
		MovementModeTask = nullptr;
	}
	if (MontageTask)
	{
		MontageTask->OnCompleted.RemoveDynamic(this, &UEscapeBuffAbility::HandleMontageCompleted);
		MontageTask->OnInterrupted.RemoveDynamic(this, &UEscapeBuffAbility::HandleMontageInterrupted);
		MontageTask->OnCancelled.RemoveDynamic(this, &UEscapeBuffAbility::HandleMontageInterrupted);
		// 走 Ability 结束路径，只停止仍归本 Ability 所有的 Montage。
		MontageTask->TaskOwnerEnded();
		MontageTask = nullptr;
	}
	if (UEscapeAbilitySystemComponent* ASC = GetEscapeAbilitySystemComponent())
	{
		ASC->FinishBuffAction(this, ActiveBuffActionId);
	}

	ActiveBuffDefinition = nullptr;
	ActiveBuffMontage = nullptr;
	ActiveBuffActionId = INDEX_NONE;
	ActiveMontageInstanceId = INDEX_NONE;
	bStartedGrounded = false;
	bCommitAttempted = false;
	Super::EndAbility(Handle, ActorInfo, ActivationInfo, bReplicateEndAbility, bWasCancelled);
}
