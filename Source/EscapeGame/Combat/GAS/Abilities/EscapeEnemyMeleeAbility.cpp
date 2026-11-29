#include "Combat/GAS/Abilities/EscapeEnemyMeleeAbility.h"

#include "Abilities/Tasks/AbilityTask_PlayMontageAndWait.h"
#include "AbilitySystemInterface.h"
#include "AI/Enemies/EscapeMeleeEnemyCharacter.h"
#include "AIController.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "BehaviorTree/BlackboardComponent.h"
#include "Combat/Attack/EscapeAttackRuntimeComponent.h"
#include "Combat/GAS/EscapeAbilitySystemComponent.h"
#include "Combat/GAS/EscapeAttributeSet.h"
#include "Combat/WeaponDefinition.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Core/EscapeGameplayTags.h"
#include "Interfaces/EscapeCombatDamageable.h"

UEscapeEnemyMeleeAbility::UEscapeEnemyMeleeAbility()
{
	AbilityTag = EscapeGameplayTags::Ability_Combat_EnemyMelee;
	FGameplayTagContainer AssetTags;
	AssetTags.AddTag(EscapeGameplayTags::Ability_Combat_EnemyMelee);
	SetAssetTags(AssetTags);
	ActivationOwnedTags.AddTag(EscapeGameplayTags::Action_State_Attacking);
	ActivationBlockedTags.AddTag(EscapeGameplayTags::Action_State_Dead);
	ActivationBlockedTags.AddTag(EscapeGameplayTags::Action_State_Attacking);
	ActivationBlockedTags.AddTag(EscapeGameplayTags::State_Debuff_Stun);
	ActivationBlockedTags.AddTag(EscapeGameplayTags::State_Status_Executable);
}

AActor* UEscapeEnemyMeleeAbility::GetValidAttackTarget(AActor* Avatar) const
{
	const APawn* Pawn = Cast<APawn>(Avatar);
	const AAIController* Controller = Pawn ? Cast<AAIController>(Pawn->GetController()) : nullptr;
	const UBlackboardComponent* Blackboard = Controller ? Controller->GetBlackboardComponent() : nullptr;
	AActor* Target = Blackboard ? Cast<AActor>(Blackboard->GetValueAsObject(TargetActorKey)) : nullptr;
	if (!IsValid(Target) || Target == Avatar || !Target->Implements<UEscapeCombatDamageable>())
	{
		return nullptr;
	}
	const IAbilitySystemInterface* Interface = Cast<IAbilitySystemInterface>(Target);
	const UAbilitySystemComponent* ASC = Interface ? Interface->GetAbilitySystemComponent() : nullptr;
	const UEscapeAttributeSet* Attributes = ASC ? ASC->GetSet<UEscapeAttributeSet>() : nullptr;
	if (!Attributes || Attributes->GetHealth() <= 0.f || ASC->HasMatchingGameplayTag(EscapeGameplayTags::Action_State_Dead))
	{
		return nullptr;
	}
	const FVector ToTarget = Target->GetActorLocation() - Avatar->GetActorLocation();
	if (ToTarget.SizeSquared() > FMath::Square(FMath::Max(0.f, AttackRange)))
	{
		return nullptr;
	}
	const FVector Direction = ToTarget.GetSafeNormal2D();
	const float CosineLimit = FMath::Cos(FMath::DegreesToRadians(FMath::Clamp(MaxAttackAngle, 0.f, 180.f)));
	const bool bFacingTarget = Direction.IsNearlyZero() ||
		FVector::DotProduct(Avatar->GetActorForwardVector().GetSafeNormal2D(), Direction) >= CosineLimit;
	return bFacingTarget ? Target : nullptr;
}

bool UEscapeEnemyMeleeAbility::CanActivateAbility(const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo, const FGameplayTagContainer* SourceTags,
	const FGameplayTagContainer* TargetTags, FGameplayTagContainer* OptionalRelevantTags) const
{
	if (!Super::CanActivateAbility(Handle, ActorInfo, SourceTags, TargetTags, OptionalRelevantTags))
	{
		return false;
	}
	const AEscapeMeleeEnemyCharacter* Enemy = ActorInfo ? Cast<AEscapeMeleeEnemyCharacter>(ActorInfo->AvatarActor.Get()) : nullptr;
	return Enemy && Enemy->CanRunCombatActions() && !AttackMontage.IsNull() && Enemy->AttackRuntimeComp &&
		Enemy->MeleeWeaponDefinition && Enemy->MeleeWeaponMesh && Enemy->MeleeWeaponMesh->GetStaticMesh() &&
		GetValidAttackTarget(ActorInfo->AvatarActor.Get());
}

void UEscapeEnemyMeleeAbility::ActivateAbility(const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo,
	const FGameplayEventData* TriggerEventData)
{
	bEndingAttack = false;
	DetectionMontageInstanceId = INDEX_NONE;
	AEscapeMeleeEnemyCharacter* Enemy = Cast<AEscapeMeleeEnemyCharacter>(GetEscapeAvatarActor());
	UEscapeAbilitySystemComponent* ASC = GetEscapeAbilitySystemComponent();
	UAnimMontage* Montage = AttackMontage.LoadSynchronous();
	AActor* Target = Enemy ? GetValidAttackTarget(Enemy) : nullptr;
	if (!Enemy || !Enemy->CanRunCombatActions() || !ASC || !Montage || !Target || !Enemy->AttackRuntimeComp ||
		!Enemy->MeleeWeaponDefinition || !Enemy->MeleeWeaponMesh || !Enemy->MeleeWeaponMesh->GetStaticMesh())
	{
		UE_LOG(LogTemp, Warning, TEXT("小怪攻击启动失败：角色、武器、目标或 Montage 未就绪。"));
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}
	if (AAIController* Controller = Cast<AAIController>(Enemy->GetController()))
	{
		Controller->StopMovement();
	}
	// 停止寻路可同步触发树分支取消，不能在已经结束的 Ability 上继续创建攻击。
	if (!IsActive() || bEndingAttack)
	{
		return;
	}

	FEscapeAttackContext Context;
	Context.Attacker = Enemy;
	Context.DamageCauser = Enemy;
	Context.SourceASC = ASC;
	Context.ActionTag = AbilityTag;
	Context.IncomingAttackTag = EscapeGameplayTags::Ability_Combat_EnemyMelee;
	Context.DamageTypeTag = Enemy->MeleeWeaponDefinition->DamageTypeTag;
	Context.DamageMultiplier = DamageMultiplier;
	Context.PostureDamage = PostureDamage;
	// 一次出手锁定行为树提交的目标，挥刀过程中不会因换目标扩大伤害范围。
	Context.bRestrictToTarget = true;
	Context.RestrictedTarget = Target;
	AttackHandle = Enemy->AttackRuntimeComp->CreateAttack(Context, 0);
	if (!AttackHandle.IsValid())
	{
		UE_LOG(LogTemp, Warning, TEXT("小怪攻击启动失败：攻击实例创建失败。"));
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}
	ActiveMontage = Montage;
	ASC->OnMeleeDetectionWindowBegin.AddDynamic(this, &UEscapeEnemyMeleeAbility::HandleDetectionBegin);
	ASC->OnMeleeDetectionWindowEnd.AddDynamic(this, &UEscapeEnemyMeleeAbility::HandleDetectionEnd);
	MontageTask = UAbilityTask_PlayMontageAndWait::CreatePlayMontageAndWaitProxy(
		this, NAME_None, Montage, FMath::Max(0.1f, PlayRate), NAME_None, true, 1.f, 0.f, true);
	if (!MontageTask)
	{
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}
	MontageTask->OnCompleted.AddDynamic(this, &UEscapeEnemyMeleeAbility::HandleMontageCompleted);
	MontageTask->OnInterrupted.AddDynamic(this, &UEscapeEnemyMeleeAbility::HandleMontageInterrupted);
	MontageTask->OnCancelled.AddDynamic(this, &UEscapeEnemyMeleeAbility::HandleMontageInterrupted);
	MontageTask->ReadyForActivation();
}

void UEscapeEnemyMeleeAbility::EndAbility(const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo,
	bool bReplicateEndAbility, bool bWasCancelled)
{
	if (ScopeLockCount > 0)
	{
		Super::EndAbility(Handle, ActorInfo, ActivationInfo, bReplicateEndAbility, bWasCancelled);
		return;
	}
	if (bEndingAttack)
	{
		return;
	}
	bEndingAttack = true;
	if (UEscapeAbilitySystemComponent* ASC = GetEscapeAbilitySystemComponent())
	{
		ASC->OnMeleeDetectionWindowBegin.RemoveDynamic(this, &UEscapeEnemyMeleeAbility::HandleDetectionBegin);
		ASC->OnMeleeDetectionWindowEnd.RemoveDynamic(this, &UEscapeEnemyMeleeAbility::HandleDetectionEnd);
	}
	if (AEscapeMeleeEnemyCharacter* Enemy = Cast<AEscapeMeleeEnemyCharacter>(GetEscapeAvatarActor()))
	{
		if (Enemy->AttackRuntimeComp && AttackHandle.IsValid())
		{
			Enemy->AttackRuntimeComp->EndAttack(AttackHandle);
		}
	}
	AttackHandle = FEscapeAttackHandle();
	DetectionMontageInstanceId = INDEX_NONE;
	if (MontageTask)
	{
		MontageTask->OnCompleted.RemoveDynamic(this, &UEscapeEnemyMeleeAbility::HandleMontageCompleted);
		MontageTask->OnInterrupted.RemoveDynamic(this, &UEscapeEnemyMeleeAbility::HandleMontageInterrupted);
		MontageTask->OnCancelled.RemoveDynamic(this, &UEscapeEnemyMeleeAbility::HandleMontageInterrupted);
		MontageTask->TaskOwnerEnded();
		MontageTask = nullptr;
	}
	ActiveMontage = nullptr;
	Super::EndAbility(Handle, ActorInfo, ActivationInfo, bReplicateEndAbility, bWasCancelled);
}

void UEscapeEnemyMeleeAbility::HandleDetectionBegin(USkeletalMeshComponent* SourceMesh,
	UAnimSequenceBase* Animation, int32 MontageInstanceId)
{
	AEscapeMeleeEnemyCharacter* Enemy = Cast<AEscapeMeleeEnemyCharacter>(GetEscapeAvatarActor());
	UEscapeAbilitySystemComponent* ASC = GetEscapeAbilitySystemComponent();
	if (!IsActive() || bEndingAttack || !Enemy || !Enemy->CanRunCombatActions() || !ASC ||
		!Enemy->AttackRuntimeComp || !IsValid(SourceMesh) || SourceMesh != Enemy->GetMesh() ||
		Animation != ActiveMontage.Get() || MontageInstanceId == INDEX_NONE ||
		ASC->GetAnimatingAbility() != this || ASC->GetCurrentMontage() != ActiveMontage.Get())
	{
		return;
	}
	const UAnimInstance* AnimInstance = SourceMesh->GetAnimInstance();
	const FAnimMontageInstance* Instance = AnimInstance ? AnimInstance->GetActiveInstanceForMontage(ActiveMontage.Get()) : nullptr;
	if (!Instance || Instance->GetInstanceID() != MontageInstanceId || DetectionMontageInstanceId != INDEX_NONE)
	{
		return;
	}
	const UWeaponDefinition* Weapon = Enemy->MeleeWeaponDefinition;
	if (Weapon && Enemy->AttackRuntimeComp->BeginMeleeWeaponDetection(AttackHandle, Enemy->MeleeWeaponMesh,
		Weapon->TraceStartSocketName, Weapon->TraceEndSocketName, Weapon->TraceRadius,
		Weapon->TraceMaxSampleSpacing, Weapon->TraceSoftQueryBudget))
	{
		DetectionMontageInstanceId = MontageInstanceId;
	}
}

void UEscapeEnemyMeleeAbility::HandleDetectionEnd(USkeletalMeshComponent* SourceMesh,
	UAnimSequenceBase* Animation, int32 MontageInstanceId)
{
	AEscapeMeleeEnemyCharacter* Enemy = Cast<AEscapeMeleeEnemyCharacter>(GetEscapeAvatarActor());
	if (!Enemy || SourceMesh != Enemy->GetMesh() || Animation != ActiveMontage.Get() ||
		MontageInstanceId == INDEX_NONE || MontageInstanceId != DetectionMontageInstanceId)
	{
		return;
	}
	DetectionMontageInstanceId = INDEX_NONE;
	if (Enemy->AttackRuntimeComp)
	{
		Enemy->AttackRuntimeComp->EndDetection(AttackHandle);
	}
}

void UEscapeEnemyMeleeAbility::HandleMontageCompleted()
{
	if (IsActive() && !bEndingAttack && CurrentActorInfo)
	{
		EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, false);
	}
}

void UEscapeEnemyMeleeAbility::HandleMontageInterrupted()
{
	if (IsActive() && !bEndingAttack && CurrentActorInfo)
	{
		EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, true);
	}
}
