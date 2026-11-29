#include "Combat/GAS/Abilities/EscapeLightComboAbility.h"

#include "Abilities/Tasks/AbilityTask_PlayMontageAndWait.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Character/Animation/CharacterAnimData.h"
#include "Combat/FSM/CombatActionArbiterComponent.h"
#include "Combat/GAS/EscapeAbilitySystemComponent.h"
#include "Core/EscapeGameplayTags.h"
#include "Combat/Attack/EscapeAttackRuntimeComponent.h"
#include "Combat/WeaponDefinition.h"
#include "Character/EscapeGameCharacter.h"
#include "Components/SkeletalMeshComponent.h"

UEscapeLightComboAbility::UEscapeLightComboAbility()
{
	FGameplayTagContainer AssetTags;
	AssetTags.AddTag(EscapeGameplayTags::Ability_Combat_LightCombo);
	SetAssetTags(AssetTags);
	ActivationOwnedTags.AddTag(EscapeGameplayTags::Action_State_Attacking);
	ActivationBlockedTags.AddTag(EscapeGameplayTags::Action_State_Dead);
	ActivationBlockedTags.AddTag(EscapeGameplayTags::Action_State_Dodging);
	ActivationBlockedTags.AddTag(EscapeGameplayTags::Action_State_Rolling);
	ActivationBlockedTags.AddTag(EscapeGameplayTags::Action_State_Parrying);
	ActivationBlockedTags.AddTag(EscapeGameplayTags::Action_State_UsingItem);
	ActivationBlockedTags.AddTag(EscapeGameplayTags::State_Debuff_Stun);
	ActivationBlockedTags.AddTag(EscapeGameplayTags::State_Debuff_Knockdown);
	ActivationBlockedTags.AddTag(EscapeGameplayTags::State_Status_Invincible);
	ActivationBlockedTags.AddTag(EscapeGameplayTags::State_Status_Executable);
}

void UEscapeLightComboAbility::ActivateAbility(
	const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo,
	const FGameplayEventData* TriggerEventData)
{
	bEndingAttack = false;
	if (!ActorInfo || !ActorInfo->AbilitySystemComponent.IsValid() || !CombatData)
	{
		UE_LOG(LogTemp, Warning, TEXT("LightCombo 激活失败：ActorInfo、ASC 或 CombatData 无效。"));
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}

	// 新连招从第一段开始，并清除上一次 Ability 实例留下的窗口与命中状态。
	CurrentSegmentIndex = 0;
	SuccessfulSegmentMask = 0;
	bPowerAttackGrantedThisCycle = false;
	ActiveComboMontage = nullptr;
	EndActiveAttacks();
	bComboWindowActive = false;

	UEscapeAbilitySystemComponent* ASC = GetEscapeAbilitySystemComponent();
	if (!ASC)
	{
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}

	// Ability 只在激活期间监听动画窗口和命中结果，结束时必须对称解绑。
	ASC->OnMeleeDetectionWindowBegin.AddDynamic(this, &UEscapeLightComboAbility::HandleMeleeDetectionWindowBegin);
	ASC->OnMeleeDetectionWindowEnd.AddDynamic(this, &UEscapeLightComboAbility::HandleMeleeDetectionWindowEnd);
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
	if (ScopeLockCount > 0)
	{
		// 保留 GAS 的延迟结束机制，解锁后再执行本 Ability 的完整收尾。
		Super::EndAbility(Handle, ActorInfo, ActivationInfo, bReplicateEndAbility, bWasCancelled);
		return;
	}
	if (bEndingAttack)
	{
		return;
	}
	bEndingAttack = true;
	bReachedPowerAttackExit = false;
	CloseComboWindow();
	UnbindCombatDelegates();
	EndActiveAttacks();

	if (bWasCancelled)
	{
		if (AEscapeGameCharacter* Character = Cast<AEscapeGameCharacter>(GetEscapeAvatarActor()))
		{
			Character->CancelAttackInput();
		}
	}
	StopCurrentMontageTask();

	ActiveComboMontage = nullptr;
	CurrentSegmentIndex = 0;
	SuccessfulSegmentMask = 0;
	bPowerAttackGrantedThisCycle = false;
	bComboWindowActive = false;

	Super::EndAbility(Handle, ActorInfo, ActivationInfo, bReplicateEndAbility, bWasCancelled);
}

void UEscapeLightComboAbility::HandleLightAttackInput()
{
	if (!IsComboWindowOpenForCurrentMontage())
	{
		return;
	}

	const bool bFirstSegmentOfNewCycle = CurrentSegmentIndex == 3;
	if (bFirstSegmentOfNewCycle && !bLoopLightCombo)
	{
		return;
	}
	if (bFirstSegmentOfNewCycle)
	{
		SuccessfulSegmentMask = 0;
		bPowerAttackGrantedThisCycle = false;
	}

	// 输入到达就换段。StartComboSegment 先关掉旧窗口，再清理旧攻击和 Montage Task。
	const int32 NextSegmentIndex = bFirstSegmentOfNewCycle ? 0 : CurrentSegmentIndex + 1;
	if (!StartComboSegment(NextSegmentIndex) && IsActive() && !bEndingAttack && CurrentActorInfo)
	{
		EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, true);
	}
}

bool UEscapeLightComboAbility::IsComboWindowOpenForCurrentMontage() const
{
	if (!IsActive() || bEndingAttack || !bComboWindowActive || !ActiveComboMontage)
	{
		return false;
	}
	const UEscapeAbilitySystemComponent* ASC = GetEscapeAbilitySystemComponent();
	const USkeletalMeshComponent* SourceMesh = ActiveComboWindowMesh.Get();
	const UAnimInstance* AnimInstance = SourceMesh ? SourceMesh->GetAnimInstance() : nullptr;
	const FAnimMontageInstance* MontageInstance = AnimInstance
		? AnimInstance->GetActiveInstanceForMontage(ActiveComboMontage.Get()) : nullptr;
	return ASC && ASC->GetAnimatingAbility() == this && ASC->GetCurrentMontage() == ActiveComboMontage.Get() &&
		MontageInstance && MontageInstance->GetInstanceID() == ActiveComboWindowMontageInstanceId;
}

bool UEscapeLightComboAbility::CanTransitionToPowerAttack() const
{
	return IsActive() && !bEndingAttack && bReachedPowerAttackExit;
}

bool UEscapeLightComboAbility::StartComboSegment(int32 SegmentIndex)
{
	bReachedPowerAttackExit = false;
	CloseComboWindow();
	if (!IsActive() || bEndingAttack)
	{
		return false;
	}
	if (!CombatData || SegmentIndex < 0 || SegmentIndex > 3)
	{
		UE_LOG(LogTemp, Warning, TEXT("LightCombo 段播放失败：SegmentIndex=%d 或 CombatData 无效。"), SegmentIndex);
		return false;
	}

	// 连招段索引通过稳定 GameplayTag 映射到 DataAsset 中的动作定义。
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

	// 先拒绝旧通知，再解绑并停止旧段；旧任务的中断不能取消即将播放的新段。
	ActiveComboMontage = nullptr;
	EndActiveAttacks();
	StopCurrentMontageTask();
	if (!IsActive() || bEndingAttack)
	{
		return false;
	}
	// 闪避取消窗口覆盖淡出尾段，继续接收中断以清理当前攻击。
	MontageTask = UAbilityTask_PlayMontageAndWait::CreatePlayMontageAndWaitProxy(
		this,
		NAME_None,
		Montage,
		ActionDefinition->PlayRate, NAME_None, true, 1.f, 0.f, true);
	if (!MontageTask)
	{
		UE_LOG(LogTemp, Warning, TEXT("LightCombo 段播放失败：无法创建 Montage Task，SegmentIndex=%d。"), SegmentIndex);
		return false;
	}

	MontageTask->OnCompleted.AddDynamic(this, &UEscapeLightComboAbility::HandleMontageCompleted);
	MontageTask->OnBlendOut.AddDynamic(this, &UEscapeLightComboAbility::HandleMontageBlendOut);
	MontageTask->OnInterrupted.AddDynamic(this, &UEscapeLightComboAbility::HandleMontageInterrupted);
	MontageTask->OnCancelled.AddDynamic(this, &UEscapeLightComboAbility::HandleMontageCancelled);
	CurrentSegmentIndex = SegmentIndex;
	ActiveComboMontage = Montage;
	MontageTask->ReadyForActivation();
	if (IsActive() && !bEndingAttack)
	{
		if (AActor* AvatarActor = GetEscapeAvatarActor())
		{
			if (UCombatActionArbiterComponent* Arbiter = AvatarActor->FindComponentByClass<UCombatActionArbiterComponent>())
			{
				Arbiter->NotifyCombatAbilityActivated(
					this, EMasterCombatState::Attacking, EscapeGameplayTags::Ability_Combat_LightCombo, SegmentIndex + 1);
				Arbiter->ClearDerivedFromStance();
			}
		}
	}
	// 播放过程可能同步触发取消，不能把已收尾的 Ability 当作启动成功。
	return IsActive() && !bEndingAttack;
}

void UEscapeLightComboAbility::UnbindCombatDelegates()
{
	if (UEscapeAbilitySystemComponent* ASC = GetEscapeAbilitySystemComponent())
	{
		ASC->OnMeleeDetectionWindowBegin.RemoveDynamic(this, &UEscapeLightComboAbility::HandleMeleeDetectionWindowBegin);
		ASC->OnMeleeDetectionWindowEnd.RemoveDynamic(this, &UEscapeLightComboAbility::HandleMeleeDetectionWindowEnd);
		ASC->UnregisterActiveLightComboAbility(this);
	}
}

void UEscapeLightComboAbility::HandleMontageCompleted()
{
	if (IsActive() && !bEndingAttack && CurrentActorInfo)
	{
		EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, false);
	}
}

void UEscapeLightComboAbility::HandleMontageBlendOut()
{
	if (AActor* AvatarActor = GetEscapeAvatarActor())
	{
		if (UCombatActionArbiterComponent* Arbiter = AvatarActor->FindComponentByClass<UCombatActionArbiterComponent>())
		{
			Arbiter->NotifyActiveActionBlendOut(this);
		}
	}
}

void UEscapeLightComboAbility::HandleMontageInterrupted()
{
	if (IsActive() && !bEndingAttack && CurrentActorInfo)
	{
		EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, true);
	}
}

void UEscapeLightComboAbility::HandleMontageCancelled()
{
	if (IsActive() && !bEndingAttack && CurrentActorInfo)
	{
		EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, true);
	}
}

void UEscapeLightComboAbility::NotifyComboWindowBegin(
	USkeletalMeshComponent* SourceMesh, UAnimSequenceBase* Animation, int32 MontageInstanceId)
{
	AEscapeGameCharacter* Character = Cast<AEscapeGameCharacter>(GetEscapeAvatarActor());
	UEscapeAbilitySystemComponent* ASC = GetEscapeAbilitySystemComponent();
	if (!IsActive() || bEndingAttack || bComboWindowActive || !Character || !ASC || !IsValid(SourceMesh) ||
		SourceMesh != Character->GetMesh() || MontageInstanceId == INDEX_NONE || !ActiveComboMontage ||
		Animation != ActiveComboMontage.Get() || ASC->GetAnimatingAbility() != this ||
		ASC->GetCurrentMontage() != ActiveComboMontage.Get())
	{
		return;
	}
	const UAnimInstance* AnimInstance = SourceMesh->GetAnimInstance();
	const FAnimMontageInstance* MontageInstance = AnimInstance
		? AnimInstance->GetActiveInstanceForMontage(ActiveComboMontage.Get()) : nullptr;
	if (!MontageInstance || MontageInstance->GetInstanceID() != MontageInstanceId)
	{
		return;
	}
	ActiveComboWindowMesh = SourceMesh;
	ActiveComboWindowMontageInstanceId = MontageInstanceId;
	bComboWindowActive = true;
	// 第四段到达出口后，允许重击接管后摇。轻击循环仍要求窗口开放。
	bReachedPowerAttackExit = CurrentSegmentIndex == 3;
	// 标签由已接受窗口的 Ability 成对持有，不广播缺少来源身份的通用窗口事件。
	ASC->AddLooseGameplayTag(EscapeGameplayTags::Window_Combat_Combo);
	TryGrantPowerAttackReady();
}

void UEscapeLightComboAbility::NotifyComboWindowEnd(
	USkeletalMeshComponent* SourceMesh, UAnimSequenceBase* Animation, int32 MontageInstanceId)
{
	if (bComboWindowActive && ActiveComboWindowMesh.Get() == SourceMesh &&
		ActiveComboWindowMontageInstanceId == MontageInstanceId && Animation == ActiveComboMontage.Get())
	{
		CloseComboWindow();
	}
}

void UEscapeLightComboAbility::CloseComboWindow()
{
	const bool bWasActive = bComboWindowActive;
	bComboWindowActive = false;
	ActiveComboWindowMontageInstanceId = INDEX_NONE;
	ActiveComboWindowMesh.Reset();
	if (bWasActive)
	{
		if (UEscapeAbilitySystemComponent* ASC = GetEscapeAbilitySystemComponent())
		{
			ASC->RemoveLooseGameplayTag(EscapeGameplayTags::Window_Combat_Combo);
		}
	}
}

void UEscapeLightComboAbility::EndActiveAttacks()
{
	AEscapeGameCharacter* Character = Cast<AEscapeGameCharacter>(GetEscapeAvatarActor());
	UEscapeAttackRuntimeComponent* Runtime = Character ? Character->AttackRuntimeComp : nullptr;
	if (Runtime)
	{
		for (const TPair<int32, FActiveMeleeDetection>& Pair : ActiveMeleeDetections)
		{
			Runtime->EndAttack(Pair.Value.Handle);
		}
	}
	ActiveMeleeDetections.Reset();
}

void UEscapeLightComboAbility::StopCurrentMontageTask()
{
	if (!MontageTask)
	{
		return;
	}
	UAbilityTask_PlayMontageAndWait* PreviousTask = MontageTask;
	MontageTask = nullptr;
	PreviousTask->OnCompleted.RemoveDynamic(this, &UEscapeLightComboAbility::HandleMontageCompleted);
	PreviousTask->OnBlendOut.RemoveDynamic(this, &UEscapeLightComboAbility::HandleMontageBlendOut);
	PreviousTask->OnInterrupted.RemoveDynamic(this, &UEscapeLightComboAbility::HandleMontageInterrupted);
	PreviousTask->OnCancelled.RemoveDynamic(this, &UEscapeLightComboAbility::HandleMontageCancelled);
	PreviousTask->TaskOwnerEnded();
}

void UEscapeLightComboAbility::TryGrantPowerAttackReady()
{
	if (!CanTransitionToPowerAttack() || !bComboWindowActive || bPowerAttackGrantedThisCycle ||
		(bRequireAllLightSegmentsHit && SuccessfulSegmentMask != 0x0f))
	{
		return;
	}
	if (UEscapeAbilitySystemComponent* ASC = GetEscapeAbilitySystemComponent())
	{
		bPowerAttackGrantedThisCycle = true;
		ASC->GrantPowerAttackReady(PowerAttackReadyDuration);
	}
}


void UEscapeLightComboAbility::HandleMeleeDetectionWindowBegin(
	USkeletalMeshComponent* SourceMesh, UAnimSequenceBase* Animation, int32 MontageInstanceId)
{
	AEscapeGameCharacter* Character = Cast<AEscapeGameCharacter>(GetEscapeAvatarActor());
	UEscapeAbilitySystemComponent* OwnerASC = GetEscapeAbilitySystemComponent();
	UEscapeAttackRuntimeComponent* Runtime = Character ? Character->AttackRuntimeComp : nullptr;
	if (!IsActive() || bEndingAttack || !Character || !OwnerASC || !Runtime || !CombatData || !IsValid(SourceMesh) ||
		SourceMesh != Character->GetMesh() || !Animation || MontageInstanceId == INDEX_NONE ||
		Animation != ActiveComboMontage.Get() || OwnerASC->GetAnimatingAbility() != this ||
		OwnerASC->GetCurrentMontage() != ActiveComboMontage.Get())
	{
		return;
	}
	// 同一 Montage 资产可被再次播放；只接受当前活跃播放实例的通知。
	const UAnimInstance* AnimInstance = SourceMesh->GetAnimInstance();
	const FAnimMontageInstance* MontageInstance = AnimInstance
		? AnimInstance->GetActiveInstanceForMontage(ActiveComboMontage.Get()) : nullptr;
	if (!MontageInstance || MontageInstance->GetInstanceID() != MontageInstanceId)
	{
		return;
	}

	const FGameplayTag SegmentTags[] = { EscapeGameplayTags::Action_Combat_Light_1, EscapeGameplayTags::Action_Combat_Light_2, EscapeGameplayTags::Action_Combat_Light_3, EscapeGameplayTags::Action_Combat_Light_4 };
	const FGameplayTag ActionTag = SegmentTags[CurrentSegmentIndex];
	const FCombatActionDefinition* ActionDefinition = CombatData->CombatActionMap.Find(ActionTag);
	UWeaponDefinition* WeaponDefinition = Character->GetEquippedWeaponDef();
	UMeshComponent* WeaponMesh = Character->GetEquippedWeaponMesh();
	if (!ActionDefinition || !WeaponDefinition || !IsValid(WeaponMesh))
	{
		UE_LOG(LogTemp, Warning, TEXT("LightCombo 武器检测未启动：轻击动作、装备定义或武器 Mesh 缺失。"));
		return;
	}
	if (FActiveMeleeDetection* Existing = ActiveMeleeDetections.Find(MontageInstanceId))
	{
		if (Existing->SourceMesh.Get() == SourceMesh && Existing->Animation.Get() == Animation)
		{
			Runtime->BeginMeleeWeaponDetection(Existing->Handle, WeaponMesh,
				WeaponDefinition->TraceStartSocketName, WeaponDefinition->TraceEndSocketName,
				WeaponDefinition->TraceRadius, WeaponDefinition->TraceMaxSampleSpacing,
				WeaponDefinition->TraceSoftQueryBudget);
		}
		return;
	}

	FEscapeAttackContext Context;
	Context.Attacker = Character;
	Context.SourceASC = OwnerASC;
	Context.ActionTag = ActionTag;
	Context.IncomingAttackTag = EscapeGameplayTags::Ability_Combat_LightCombo;
	Context.DamageTypeTag = WeaponDefinition->DamageTypeTag;
	Context.DamageMultiplier = ActionDefinition->DamageMultiplier;
	Context.PostureDamage = ActionDefinition->PostureDamage;
	Context.HitSize = ActionDefinition->HitSize;
	Context.KnockbackImpulse = ActionDefinition->KnockbackImpulse;
	Context.LaunchImpulse = ActionDefinition->LaunchImpulse;
	const FOnEscapeAttackResolved OnResolved = FOnEscapeAttackResolved::CreateUObject(
		this, &UEscapeLightComboAbility::HandleAttackResolved);
	const FEscapeAttackHandle AttackHandle = Runtime->CreateAttack(Context, CurrentSegmentIndex, OnResolved);
	if (!AttackHandle.IsValid())
	{
		return;
	}
	if (!Runtime->BeginMeleeWeaponDetection(AttackHandle, WeaponMesh,
		WeaponDefinition->TraceStartSocketName, WeaponDefinition->TraceEndSocketName,
		WeaponDefinition->TraceRadius, WeaponDefinition->TraceMaxSampleSpacing,
		WeaponDefinition->TraceSoftQueryBudget))
	{
		Runtime->EndAttack(AttackHandle);
		return;
	}
	FActiveMeleeDetection Detection;
	Detection.Handle = AttackHandle;
	Detection.SourceMesh = SourceMesh;
	Detection.Animation = Animation;
	ActiveMeleeDetections.Add(MontageInstanceId, Detection);
}

void UEscapeLightComboAbility::HandleMeleeDetectionWindowEnd(
	USkeletalMeshComponent* SourceMesh, UAnimSequenceBase* Animation, int32 MontageInstanceId)
{
	FActiveMeleeDetection* Detection = ActiveMeleeDetections.Find(MontageInstanceId);
	if (!Detection || Detection->SourceMesh.Get() != SourceMesh || Detection->Animation.Get() != Animation)
	{
		return;
	}
	if (AEscapeGameCharacter* Character = Cast<AEscapeGameCharacter>(GetEscapeAvatarActor()))
	{
		if (Character->AttackRuntimeComp)
		{
			// 关闭动画检测窗口，但保留攻击实例到连招段结束，维持本段目标去重状态。
			Character->AttackRuntimeComp->EndDetection(Detection->Handle);
		}
	}
}


void UEscapeLightComboAbility::HandleAttackResolved(const FEscapeAttackResult& Result)
{
	// 每段只记录实际生命伤害（包括击杀），空挥、无敌或被弹反不计入资格。
	if (!IsActive() || bEndingAttack || Result.Handle.SegmentId != CurrentSegmentIndex ||
		Result.Resolution != EEscapeAttackResolution::Applied || !Result.DamageResult.bApplied || !IsValid(Result.Target.Get()))
	{
		return;
	}
	SuccessfulSegmentMask |= static_cast<uint8>(1u << CurrentSegmentIndex);
	TryGrantPowerAttackReady();
}
