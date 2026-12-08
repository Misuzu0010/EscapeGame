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
#include "Components/MeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Core/EscapeGameplayTags.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "Interfaces/EscapeCombatDamageable.h"
#include "Interfaces/EscapeCombatWeaponProvider.h"
#include "TimerManager.h"

namespace
{
	constexpr float EnemyWindupTurnIntervalSeconds = 1.f / 60.f;
}

UEscapeEnemyMeleeAbility::UEscapeEnemyMeleeAbility()
{
	InitializeEscapeAbilityTags(EscapeGameplayTags::Ability_Combat_EnemyMelee);
	ActivationOwnedTags.AddTag(EscapeGameplayTags::Action_State_Attacking);
	ActivationBlockedTags.AddTag(EscapeGameplayTags::Action_State_Dead);
	ActivationBlockedTags.AddTag(EscapeGameplayTags::Action_State_Attacking);
	ActivationBlockedTags.AddTag(EscapeGameplayTags::State_Debuff_Stun);
	ActivationBlockedTags.AddTag(EscapeGameplayTags::State_Status_Executable);
}

void UEscapeEnemyMeleeAbility::GatherPreloadMontagePaths(TArray<FSoftObjectPath>& OutPaths) const
{
	AddPreloadMontagePath(OutPaths, AttackMontage);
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
	AActor* Avatar = ActorInfo ? ActorInfo->AvatarActor.Get() : nullptr;
	const IEscapeCombatWeaponProvider* WeaponProvider = GetEscapeWeaponProvider(ActorInfo);
	if (!Avatar || !WeaponProvider || AttackMontage.IsNull() ||
		!WeaponProvider->GetCombatAttackRuntimeComponent() || !WeaponProvider->GetCombatWeaponDefinition())
	{
		return false;
	}
	UMeshComponent* WeaponMesh = WeaponProvider->GetCombatWeaponMesh();
	const UStaticMeshComponent* StaticWeaponMesh = Cast<UStaticMeshComponent>(WeaponMesh);
	if (!IsValid(WeaponMesh) || (StaticWeaponMesh && !StaticWeaponMesh->GetStaticMesh()))
	{
		return false;
	}
	if (const AEscapeMeleeEnemyCharacter* Enemy = Cast<AEscapeMeleeEnemyCharacter>(Avatar);
		Enemy && !Enemy->CanRunCombatActions())
	{
		return false;
	}
	return GetValidAttackTarget(Avatar) != nullptr;
}

void UEscapeEnemyMeleeAbility::ActivateAbility(const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo,
	const FGameplayEventData* TriggerEventData)
{
	DetectionMontageInstanceId = INDEX_NONE;
	ACharacter* AvatarCharacter = Cast<ACharacter>(GetEscapeAvatarActor());
	const IEscapeCombatWeaponProvider* WeaponProvider = GetEscapeWeaponProvider();
	UEscapeAbilitySystemComponent* ASC = GetEscapeAbilitySystemComponent();
	UAnimMontage* Montage = ResolvePreloadedMontage(AttackMontage);
	AActor* Target = AvatarCharacter ? GetValidAttackTarget(AvatarCharacter) : nullptr;
	const UWeaponDefinition* WeaponDef = WeaponProvider ? WeaponProvider->GetCombatWeaponDefinition() : nullptr;
	UMeshComponent* WeaponMesh = WeaponProvider ? WeaponProvider->GetCombatWeaponMesh() : nullptr;
	const UStaticMeshComponent* StaticWeaponMesh = Cast<UStaticMeshComponent>(WeaponMesh);
	UEscapeAttackRuntimeComponent* Runtime = WeaponProvider ? WeaponProvider->GetCombatAttackRuntimeComponent() : nullptr;
	const AEscapeMeleeEnemyCharacter* Enemy = Cast<AEscapeMeleeEnemyCharacter>(AvatarCharacter);
	if (!AvatarCharacter || (Enemy && !Enemy->CanRunCombatActions()) || !ASC || !Montage || !Target ||
		!Runtime || !WeaponDef || !IsValid(WeaponMesh) || (StaticWeaponMesh && !StaticWeaponMesh->GetStaticMesh()))
	{
		UE_LOG(LogTemp, Warning, TEXT("小怪攻击启动失败：角色、武器、目标或 Montage 未就绪。"));
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}
	if (AAIController* Controller = Cast<AAIController>(AvatarCharacter->GetController()))
	{
		Controller->StopMovement();
	}
	// 停止寻路可同步触发树分支取消，不能在已经结束的 Ability 上继续创建攻击。
	if (!IsActive() || IsEndingEscapeAbility())
	{
		return;
	}

	FEscapeAttackContext Context;
	Context.Attacker = AvatarCharacter;
	Context.DamageCauser = AvatarCharacter;
	Context.SourceASC = ASC;
	Context.ActionTag = AbilityTag;
	Context.IncomingAttackTag = EscapeGameplayTags::Ability_Combat_EnemyMelee;
	Context.DamageTypeTag = WeaponDef->DamageTypeTag;
	Context.DamageMultiplier = DamageMultiplier;
	Context.PostureDamage = PostureDamage;
	// 一次出手锁定行为树提交的目标，挥刀过程中不会因换目标扩大伤害范围。
	Context.bRestrictToTarget = true;
	Context.RestrictedTarget = Target;
	AttackHandle = Runtime->CreateAttack(Context, 0);
	if (!AttackHandle.IsValid())
	{
		UE_LOG(LogTemp, Warning, TEXT("小怪攻击启动失败：攻击实例创建失败。"));
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}
	ActiveMontage = Montage;
	ASC->OnMeleeDetectionWindowBegin.AddDynamic(this, &UEscapeEnemyMeleeAbility::HandleDetectionBegin);
	ASC->OnMeleeDetectionWindowEnd.AddDynamic(this, &UEscapeEnemyMeleeAbility::HandleDetectionEnd);
	MontageTask = CreateAbilityMontageTask(Montage, FMath::Max(0.1f, PlayRate), NAME_None, true, 1.f, 0.f, true);
	if (!MontageTask)
	{
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}
	MontageTask->OnCompleted.AddDynamic(this, &UEscapeEnemyMeleeAbility::HandleMontageCompleted);
	MontageTask->OnInterrupted.AddDynamic(this, &UEscapeEnemyMeleeAbility::HandleMontageInterrupted);
	MontageTask->OnCancelled.AddDynamic(this, &UEscapeEnemyMeleeAbility::HandleMontageInterrupted);
	MontageTask->ReadyForActivation();
	if (IsActive() && !IsEndingEscapeAbility())
	{
		StartWindupTurnTracking(Target);
		NotifyArbiterAbilityActivated(EMasterCombatState::Attacking);
	}
}

void UEscapeEnemyMeleeAbility::OnEscapeAbilityEnd(const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo,
	bool bReplicateEndAbility, bool bWasCancelled)
{
	StopWindupTurnTracking();
	if (UEscapeAbilitySystemComponent* ASC = GetEscapeAbilitySystemComponent())
	{
		ASC->OnMeleeDetectionWindowBegin.RemoveDynamic(this, &UEscapeEnemyMeleeAbility::HandleDetectionBegin);
		ASC->OnMeleeDetectionWindowEnd.RemoveDynamic(this, &UEscapeEnemyMeleeAbility::HandleDetectionEnd);
	}
	EndWeaponAttack(AttackHandle);
	DetectionMontageInstanceId = INDEX_NONE;
	StopAbilityMontageTask(MontageTask);
	ActiveMontage = nullptr;
}

void UEscapeEnemyMeleeAbility::StartWindupTurnTracking(AActor* TargetActor)
{
	StopWindupTurnTracking();
	if (WindupTurnRateDegPerSec <= KINDA_SMALL_NUMBER || !IsValid(TargetActor))
	{
		return;
	}
	LockedAttackTarget = TargetActor;
	if (UWorld* World = GetWorld())
	{
		LastWindupTurnWorldTime = World->GetTimeSeconds();
		World->GetTimerManager().SetTimer(
			WindupTurnTimerHandle,
			this,
			&UEscapeEnemyMeleeAbility::TickWindupTurnTracking,
			EnemyWindupTurnIntervalSeconds,
			true);
	}
}

void UEscapeEnemyMeleeAbility::StopWindupTurnTracking()
{
	LockedAttackTarget.Reset();
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(WindupTurnTimerHandle);
	}
}

void UEscapeEnemyMeleeAbility::TickWindupTurnTracking()
{
	if (!IsActive() || IsEndingEscapeAbility() || DetectionMontageInstanceId != INDEX_NONE)
	{
		StopWindupTurnTracking();
		return;
	}
	ACharacter* AvatarCharacter = Cast<ACharacter>(GetEscapeAvatarActor());
	AActor* Target = LockedAttackTarget.Get();
	UWorld* World = GetWorld();
	if (!AvatarCharacter || !IsValid(Target) || !World)
	{
		StopWindupTurnTracking();
		return;
	}
	const double Now = World->GetTimeSeconds();
	const float DeltaSeconds = FMath::Clamp(static_cast<float>(Now - LastWindupTurnWorldTime), 0.f, 0.1f);
	LastWindupTurnWorldTime = Now;
	if (DeltaSeconds <= KINDA_SMALL_NUMBER)
	{
		return;
	}
	const FVector ToTarget = (Target->GetActorLocation() - AvatarCharacter->GetActorLocation()).GetSafeNormal2D();
	if (ToTarget.IsNearlyZero())
	{
		return;
	}

	// 若近战动作启用了 RootMotion 且前摇自带偏航旋转，叠加累计 RootMotion 偏航，避免追踪与动画自带旋身打架。
	float AnimRootYawDeg = 0.f;
	if (ActiveMontage && ActiveMontage->HasRootMotion())
	{
		if (const USkeletalMeshComponent* Mesh = AvatarCharacter->GetMesh())
		{
			if (const UAnimInstance* AnimInstance = Mesh->GetAnimInstance();
				AnimInstance && AnimInstance->Montage_IsPlaying(ActiveMontage))
			{
				const float Position = AnimInstance->Montage_GetPosition(ActiveMontage);
				if (Position > KINDA_SMALL_NUMBER)
				{
					const FAnimExtractContext ExtractContext;
					const FTransform CumulativeRootMotion = ActiveMontage->ExtractRootMotionFromTrackRange(0.f, Position, ExtractContext);
					AnimRootYawDeg = CumulativeRootMotion.GetRotation().Rotator().Yaw;
				}
			}
		}
	}

	const FRotator CurrentRot = AvatarCharacter->GetActorRotation();
	const FRotator TargetRot(0.f, FRotator::NormalizeAxis(ToTarget.Rotation().Yaw + AnimRootYawDeg), 0.f);
	const FRotator NewRot = FMath::RInterpConstantTo(CurrentRot, TargetRot, DeltaSeconds, WindupTurnRateDegPerSec);
	AvatarCharacter->SetActorRotation(FRotator(CurrentRot.Pitch, NewRot.Yaw, CurrentRot.Roll));
}

void UEscapeEnemyMeleeAbility::HandleDetectionBegin(USkeletalMeshComponent* SourceMesh,
	UAnimSequenceBase* Animation, int32 MontageInstanceId)
{
	if (DetectionMontageInstanceId != INDEX_NONE ||
		!ValidateActiveMontageDetectionWindow(SourceMesh, Animation, ActiveMontage.Get(), MontageInstanceId))
	{
		return;
	}
	// 进入挥刀命中检测窗口即刻锁死朝向，避免挥砍中自旋追人破坏闪避与弹反体验。
	StopWindupTurnTracking();
	if (const AEscapeMeleeEnemyCharacter* Enemy = Cast<AEscapeMeleeEnemyCharacter>(GetEscapeAvatarActor());
		Enemy && !Enemy->CanRunCombatActions())
	{
		return;
	}
	if (BeginWeaponMeleeDetection(AttackHandle))
	{
		DetectionMontageInstanceId = MontageInstanceId;
	}
}

void UEscapeEnemyMeleeAbility::HandleDetectionEnd(USkeletalMeshComponent* SourceMesh,
	UAnimSequenceBase* Animation, int32 MontageInstanceId)
{
	const ACharacter* AvatarCharacter = Cast<ACharacter>(GetEscapeAvatarActor());
	if (!AvatarCharacter || SourceMesh != AvatarCharacter->GetMesh() || Animation != ActiveMontage.Get() ||
		MontageInstanceId == INDEX_NONE || MontageInstanceId != DetectionMontageInstanceId)
	{
		return;
	}
	DetectionMontageInstanceId = INDEX_NONE;
	EndWeaponMeleeDetection(AttackHandle);
}

void UEscapeEnemyMeleeAbility::HandleMontageCompleted()
{
	if (IsActive() && !IsEndingEscapeAbility() && CurrentActorInfo)
	{
		EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, false);
	}
}

void UEscapeEnemyMeleeAbility::HandleMontageInterrupted()
{
	if (IsActive() && !IsEndingEscapeAbility() && CurrentActorInfo)
	{
		EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, true);
	}
}
