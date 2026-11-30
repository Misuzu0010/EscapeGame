#include "Combat/GAS/Abilities/EscapeLightComboAbility.h"

#include "Abilities/Tasks/AbilityTask_PlayMontageAndWait.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Character/Animation/CharacterAnimData.h"
#include "Combat/Attack/EscapeAttackRuntimeComponent.h"
#include "Combat/FSM/ActionRequestComponent.h"
#include "Combat/FSM/CombatActionArbiterComponent.h"
#include "Combat/GAS/EscapeAbilitySystemComponent.h"
#include "Combat/WeaponDefinition.h"
#include "Components/MeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Core/EscapeGameplayTags.h"
#include "GameFramework/Character.h"
#include "Interfaces/EscapeCombatWeaponProvider.h"

UEscapeLightComboAbility::UEscapeLightComboAbility()
{
	InitializeEscapeAbilityTags(EscapeGameplayTags::Ability_Combat_LightCombo);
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

void UEscapeLightComboAbility::GatherPreloadMontagePaths(TArray<FSoftObjectPath>& OutPaths) const
{
	if (!CombatData)
	{
		return;
	}

	const FGameplayTag SegmentTags[] = {
		EscapeGameplayTags::Action_Combat_Light_1,
		EscapeGameplayTags::Action_Combat_Light_2,
		EscapeGameplayTags::Action_Combat_Light_3,
		EscapeGameplayTags::Action_Combat_Light_4
	};
	for (const FGameplayTag& SegmentTag : SegmentTags)
	{
		if (const FCombatActionDefinition* ActionDefinition = CombatData->CombatActionMap.Find(SegmentTag))
		{
			AddPreloadMontagePath(OutPaths, ActionDefinition->Montage);
		}
	}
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

void UEscapeLightComboAbility::OnEscapeAbilityEnd(
	const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo,
	bool bReplicateEndAbility,
	bool bWasCancelled)
{
	bReachedPowerAttackExit = false;
	CloseComboWindow();
	UnbindCombatDelegates();
	EndActiveAttacks();
	StopCurrentMontageTask();

	ActiveComboMontage = nullptr;
	CurrentSegmentIndex = 0;
	SuccessfulSegmentMask = 0;
	bPowerAttackGrantedThisCycle = false;
	bComboWindowActive = false;
}

bool UEscapeLightComboAbility::HandleLightAttackInput()
{
	if (!IsComboWindowOpenForCurrentMontage())
	{
		return false;
	}

	const bool bFirstSegmentOfNewCycle = CurrentSegmentIndex == 3;
	if (bFirstSegmentOfNewCycle)
	{
		if (!bLoopLightCombo)
		{
			return false;
		}
		// 即使显式开启第四段循环轻击，持有重击资格或检测到重击请求/按住时也不得抢占重击出口窗口。
		const AActor* AvatarActor = GetEscapeAvatarActor();
		const UActionRequestComponent* ActionReq = AvatarActor
			? AvatarActor->FindComponentByClass<UActionRequestComponent>()
			: nullptr;
		const bool bHeavyPending = ActionReq &&
			(ActionReq->HasBufferedRequest(ECombatActionRequest::HeavyAttack) ||
			 ActionReq->IsActionHeld(ECombatActionRequest::HeavyAttack));
		if (HasEscapeGameplayTag(EscapeGameplayTags::Combat_PowerAttackReady) || bHeavyPending)
		{
			return false;
		}
		SuccessfulSegmentMask = 0;
		bPowerAttackGrantedThisCycle = false;
	}

	// 输入到达就换段。StartComboSegment 先关掉旧窗口，再清理旧攻击并无缝切换 Montage Task。
	const int32 NextSegmentIndex = bFirstSegmentOfNewCycle ? 0 : CurrentSegmentIndex + 1;
	if (!StartComboSegment(NextSegmentIndex))
	{
		if (IsActive() && !IsEndingEscapeAbility() && CurrentActorInfo)
		{
			EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, true);
		}
		return false;
	}
	return true;
}

bool UEscapeLightComboAbility::IsComboWindowOpenForCurrentMontage() const
{
	if (!IsActive() || IsEndingEscapeAbility() || !bComboWindowActive || !ActiveComboMontage)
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
	return IsActive() && !IsEndingEscapeAbility() && bReachedPowerAttackExit;
}

bool UEscapeLightComboAbility::StartComboSegment(int32 SegmentIndex)
{
	bReachedPowerAttackExit = false;
	CloseComboWindow();
	if (!IsActive() || IsEndingEscapeAbility())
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

	UAnimMontage* Montage = ResolvePreloadedMontage(ActionDefinition->Montage);
	if (!Montage)
	{
		UE_LOG(LogTemp, Warning, TEXT("LightCombo 段播放失败：Montage 加载失败，SegmentIndex=%d。"), SegmentIndex);
		return false;
	}

	// 先拒绝旧通知，再解绑旧任务而不提前 CurrentMontageStop，让新 Montage 经 DefaultSlot 按 BlendIn 原生等权交叉淡化。
	ActiveComboMontage = nullptr;
	EndActiveAttacks();
	StopCurrentMontageTask(false);
	if (!IsActive() || IsEndingEscapeAbility())
	{
		return false;
	}
	// 闪避取消窗口覆盖淡出尾段，继续接收中断以清理当前攻击。
	MontageTask = CreateAbilityMontageTask(Montage, ActionDefinition->PlayRate, NAME_None, true, 1.f, 0.f, true);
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
	AlignAvatarFacingForAttack();
	MontageTask->ReadyForActivation();
	if (IsActive() && !IsEndingEscapeAbility())
	{
		NotifyArbiterAbilityActivated(EMasterCombatState::Attacking, SegmentIndex + 1);
		if (UCombatActionArbiterComponent* Arbiter = GetEscapeCombatArbiter())
		{
			Arbiter->ClearDerivedFromStance();
		}
	}
	// 播放过程可能同步触发取消，不能把已收尾的 Ability 当作启动成功。
	return IsActive() && !IsEndingEscapeAbility();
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
	if (IsActive() && !IsEndingEscapeAbility() && CurrentActorInfo)
	{
		EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, false);
	}
}

void UEscapeLightComboAbility::HandleMontageBlendOut()
{
	NotifyArbiterBlendOut();
}

void UEscapeLightComboAbility::HandleMontageInterrupted()
{
	if (IsActive() && !IsEndingEscapeAbility() && CurrentActorInfo)
	{
		EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, true);
	}
}

void UEscapeLightComboAbility::HandleMontageCancelled()
{
	if (IsActive() && !IsEndingEscapeAbility() && CurrentActorInfo)
	{
		EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, true);
	}
}

void UEscapeLightComboAbility::NotifyComboWindowBegin(
	USkeletalMeshComponent* SourceMesh, UAnimSequenceBase* Animation, int32 MontageInstanceId)
{
	if (bComboWindowActive ||
		!ValidateActiveMontageDetectionWindow(SourceMesh, Animation, ActiveComboMontage.Get(), MontageInstanceId))
	{
		return;
	}
	ActiveComboWindowMesh = SourceMesh;
	ActiveComboWindowMontageInstanceId = MontageInstanceId;
	bComboWindowActive = true;
	// 第四段到达出口后，允许重击接管后摇。轻击循环仍要求窗口开放。
	bReachedPowerAttackExit = CurrentSegmentIndex == 3;
	// Window.Combat.Combo 标签由 CombatWindowComponent 统一托管生命周期，Ability 不再私自双重增删。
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
	bComboWindowActive = false;
	ActiveComboWindowMontageInstanceId = INDEX_NONE;
	ActiveComboWindowMesh.Reset();
}

void UEscapeLightComboAbility::EndActiveAttacks()
{
	const IEscapeCombatWeaponProvider* WeaponProvider = GetEscapeWeaponProvider();
	UEscapeAttackRuntimeComponent* Runtime = WeaponProvider ? WeaponProvider->GetCombatAttackRuntimeComponent() : nullptr;
	if (Runtime)
	{
		for (const TPair<int32, FActiveMeleeDetection>& Pair : ActiveMeleeDetections)
		{
			Runtime->EndAttack(Pair.Value.Handle);
		}
	}
	ActiveMeleeDetections.Reset();
}

void UEscapeLightComboAbility::StopCurrentMontageTask(bool bStopMontage)
{
	StopAbilityMontageTask(MontageTask, bStopMontage);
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
	AActor* AvatarActor = GetEscapeAvatarActor();
	UEscapeAbilitySystemComponent* OwnerASC = GetEscapeAbilitySystemComponent();
	const IEscapeCombatWeaponProvider* WeaponProvider = GetEscapeWeaponProvider();
	UEscapeAttackRuntimeComponent* Runtime = WeaponProvider ? WeaponProvider->GetCombatAttackRuntimeComponent() : nullptr;
	if (!ValidateActiveMontageDetectionWindow(SourceMesh, Animation, ActiveComboMontage.Get(), MontageInstanceId) ||
		!AvatarActor || !OwnerASC || !Runtime || !CombatData)
	{
		return;
	}

	const FGameplayTag SegmentTags[] = {
		EscapeGameplayTags::Action_Combat_Light_1,
		EscapeGameplayTags::Action_Combat_Light_2,
		EscapeGameplayTags::Action_Combat_Light_3,
		EscapeGameplayTags::Action_Combat_Light_4};
	const FGameplayTag ActionTag = SegmentTags[CurrentSegmentIndex];
	const FCombatActionDefinition* ActionDefinition = CombatData->CombatActionMap.Find(ActionTag);
	const UWeaponDefinition* WeaponDefinition = WeaponProvider->GetCombatWeaponDefinition();
	UMeshComponent* WeaponMesh = WeaponProvider->GetCombatWeaponMesh();
	if (!ActionDefinition || !WeaponDefinition || !IsValid(WeaponMesh))
	{
		UE_LOG(LogTemp, Warning, TEXT("LightCombo 武器检测未启动：轻击动作、装备定义或武器 Mesh 缺失。"));
		return;
	}
	if (FActiveMeleeDetection* Existing = ActiveMeleeDetections.Find(MontageInstanceId))
	{
		if (Existing->SourceMesh.Get() == SourceMesh && Existing->Animation.Get() == Animation)
		{
			BeginWeaponMeleeDetection(Existing->Handle);
		}
		return;
	}

	FEscapeAttackContext Context;
	Context.Attacker = AvatarActor;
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
	if (!BeginWeaponMeleeDetection(AttackHandle))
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
	// 关闭动画检测窗口，但保留攻击实例到连招段结束，维持本段目标去重状态。
	EndWeaponMeleeDetection(Detection->Handle);
}

void UEscapeLightComboAbility::HandleAttackResolved(const FEscapeAttackResult& Result)
{
	// 每段只记录实际生命伤害（包括击杀），空挥、无敌或被弹反不计入资格。
	if (!IsActive() || IsEndingEscapeAbility() || Result.Handle.SegmentId != CurrentSegmentIndex ||
		Result.Resolution != EEscapeAttackResolution::Applied || !Result.DamageResult.bApplied || !IsValid(Result.Target.Get()))
	{
		return;
	}
	SuccessfulSegmentMask |= static_cast<uint8>(1u << CurrentSegmentIndex);
	TryGrantPowerAttackReady();
}
