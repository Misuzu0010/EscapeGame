// Fill out your copyright notice in the Description page of Project Settings.


#include "AI/AICharacter_1.h"
#include "AbilitySystemGlobals.h"
#include "Character/Components/StateMachineComponent.h"
#include "Combat/FSM/ActionRequestComponent.h"
#include "Combat/FSM/CombatActionArbiterComponent.h"
#include "Combat/FSM/CombatWindowComponent.h"
#include "Combat/GAS/CombatPostureRecoveryComponent.h"
#include "Combat/GAS/EscapeAbilitySystemComponent.h"
#include "Combat/Attack/EscapeAttackRuntimeComponent.h"
#include "Combat/GAS/EscapeAttributeSet.h"
#include "Core/EscapeGameplayTags.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "AIController.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "BehaviorTree/BlackboardComponent.h"
#include "Abilities/GameplayAbility.h"

// Sets default values
AAICharacter_1::AAICharacter_1()
{
	// 敌人基类无逐帧 ActorTick 逻辑，关闭空 Tick 避免群体战斗开销；各战斗组件按需独立运行。
	PrimaryActorTick.bCanEverTick = false;

	AIControllerClass = AAIController::StaticClass();
	AutoPossessAI = EAutoPossessAI::PlacedInWorldOrSpawned;
	bUseControllerRotationYaw = false;

	AbilitySystemComponent = CreateDefaultSubobject<UEscapeAbilitySystemComponent>(TEXT("AbilitySystemComponent"));
	AttackRuntimeComp = CreateDefaultSubobject<UEscapeAttackRuntimeComponent>(TEXT("AttackRuntimeComp"));
	AbilityAttributeSet = CreateDefaultSubobject<UEscapeAttributeSet>(TEXT("AbilityAttributeSet"));
	PostureRecoveryComp = CreateDefaultSubobject<UCombatPostureRecoveryComponent>(TEXT("PostureRecoveryComp"));
	StateMachineComp = CreateDefaultSubobject<UStateMachineComponent>(TEXT("StateMachineComp"));
	ActionRequestComp = CreateDefaultSubobject<UActionRequestComponent>(TEXT("ActionRequestComp"));
	CombatWindowComp = CreateDefaultSubobject<UCombatWindowComponent>(TEXT("CombatWindowComp"));
	CombatArbiterComp = CreateDefaultSubobject<UCombatActionArbiterComponent>(TEXT("CombatArbiterComp"));
	GetCharacterMovement()->bOrientRotationToMovement = true;
	GetCharacterMovement()->RotationRate = FRotator(0.0f, 500.0f, 0.0f);
	GetCharacterMovement()->MaxWalkSpeed = 500.f;

	// 敌人胶囊体与骨骼网格一律忽略相机通道，防止靠近敌人时防穿墙把敌人当墙顶飞镜头。
	if (UCapsuleComponent* Capsule = GetCapsuleComponent())
	{
		Capsule->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);
	}
	if (USkeletalMeshComponent* EnemyMesh = GetMesh())
	{
		EnemyMesh->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);
	}

}

FVector AAICharacter_1::GetCombatLockPoint() const
{
	const USkeletalMeshComponent* EnemyMesh = GetMesh();
	if (!CombatLockPointSocket.IsNone() && EnemyMesh && EnemyMesh->DoesSocketExist(CombatLockPointSocket))
	{
		return EnemyMesh->GetSocketLocation(CombatLockPointSocket);
	}

	const UCapsuleComponent* Capsule = GetCapsuleComponent();
	return Capsule ? Capsule->GetComponentLocation() + FVector::UpVector * (Capsule->GetScaledCapsuleHalfHeight() * 0.45)
		: GetActorLocation();
}

// Called when the game starts or when spawned
void AAICharacter_1::BeginPlay()
{
	Super::BeginPlay();

	if (AbilitySystemComponent)
	{
		AbilitySystemComponent->InitializeAbilityActorInfo(this, this);
		GrantStartupAbilities();
	}
	if (AbilityAttributeSet)
	{
		AbilityAttributeSet->OnDeathRequested.AddDynamic(this, &AAICharacter_1::HandleGASDeathRequested);
	}
	if (CombatArbiterComp)
	{
		CombatArbiterComp->OnMasterStateChanged.AddDynamic(this, &AAICharacter_1::HandleArbiterMasterStateChanged);
	}
}

void AAICharacter_1::GrantStartupAbilities()
{
	if (!AbilitySystemComponent || !HasAuthority() || bStartupAbilitiesGranted)
	{
		return;
	}

	for (const TSubclassOf<UGameplayAbility>& AbilityClass : StartupAbilities)
	{
		if (AbilityClass)
		{
			AbilitySystemComponent->GiveAbility(FGameplayAbilitySpec(AbilityClass, 1, INDEX_NONE, this));
		}
	}

	// 配置在生成前已经由 CDO/Blueprint 固定；本 Pawn 生命周期内只授予一次。
	bStartupAbilitiesGranted = true;
}

void AAICharacter_1::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (CombatArbiterComp)
	{
		CombatArbiterComp->OnMasterStateChanged.RemoveDynamic(this, &AAICharacter_1::HandleArbiterMasterStateChanged);
	}
	if (AbilityAttributeSet)
	{
		AbilityAttributeSet->OnDeathRequested.RemoveDynamic(this, &AAICharacter_1::HandleGASDeathRequested);
	}

	Super::EndPlay(EndPlayReason);
}

// Called every frame
void AAICharacter_1::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

}

// Called to bind functionality to input
void AAICharacter_1::SetupPlayerInputComponent(UInputComponent* PlayerInputComponent)
{
	Super::SetupPlayerInputComponent(PlayerInputComponent);

}

UAbilitySystemComponent* AAICharacter_1::GetAbilitySystemComponent() const
{
	return AbilitySystemComponent;
}

void AAICharacter_1::HandleGASDeathRequested()
{
	if (CombatArbiterComp)
	{
		// 统一交由仲裁器裁决延迟死亡锁与进入 Dead 主态；
		// 正常流程会同步经由 OnMasterStateChanged -> HandleArbiterMasterStateChanged -> HandleDeath() 唯一结算。
		CombatArbiterComp->RequestDeferredDeath();
		if (CombatArbiterComp->GetMasterState() == EMasterCombatState::Dead && !bDeathHandled)
		{
			HandleDeath();
		}
		return;
	}
	HandleDeath();
}

void AAICharacter_1::HandleArbiterMasterStateChanged(EMasterCombatState NewState, EMasterCombatState OldState)
{
	if (NewState == EMasterCombatState::Dead)
	{
		HandleDeath();
	}
}

FCombatDamageResult AAICharacter_1::ApplyDamage_Implementation(const FCombatDamageContext& DamageContext)
{
	FCombatDamageResult Result;

	if (bDeathHandled)
	{
		return Result;
	}

	if (!AbilitySystemComponent || !AbilityAttributeSet)
	{
		UE_LOG(LogTemp, Error, TEXT("[AICharacter_1] ApplyDamage failed: AbilitySystemComponent=%s, AbilityAttributeSet=%s on %s."),
			*GetNameSafe(AbilitySystemComponent),
			*GetNameSafe(AbilityAttributeSet),
			*GetName());
		return Result;
	}

	const float DamageMultiplier = FMath::Max(0.f, DamageContext.DamageMultiplier);
	const float PostureDamage = FMath::Max(0.f, DamageContext.PostureDamageValue);
	if (DamageMultiplier <= 0.f && PostureDamage <= 0.f)
	{
		UE_LOG(LogTemp, Warning, TEXT("受击被忽略：%s 的动作倍率与架势伤害均为零。"), *GetName());
		return Result;
	}
	
	const float OldHealth = AbilityAttributeSet->GetHealth();
	const float OldPosture = AbilityAttributeSet->GetPosture();
	// 攻防捕获必须以真实攻击者为 Source，缺少属性后端时拒绝，不回退固定伤害。
	UEscapeAbilitySystemComponent* SourceASC = Cast<UEscapeAbilitySystemComponent>(
		UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(DamageContext.InstigatorActor, true));
	if (!SourceASC || !SourceASC->ApplyAttackEffectToTarget(
		AbilitySystemComponent,
		DamageMultiplier,
		PostureDamage,
		0.f,
		DamageContext.InstigatorActor,
		&DamageContext.HitResult))
	{
		UE_LOG(LogTemp, Warning, TEXT("[AICharacter_1] ApplyDamage failed: GAS Combat Effect was not applied on %s."), *GetName());
		return Result;
	}
	const float NewHealth = AbilityAttributeSet->GetHealth();
	const float NewPosture = AbilityAttributeSet->GetPosture();

	Result.ActualDamage = FMath::Max(0.f, OldHealth - NewHealth);
	Result.bApplied = Result.ActualDamage > 0.f;
	Result.ActualPostureDamage = FMath::Max(0.f, OldPosture - NewPosture);
	Result.bPostureDamageApplied = Result.ActualPostureDamage > 0.f;
	Result.bKilled = NewHealth <= 0.f && OldHealth > 0.f;

	return Result;
}

void AAICharacter_1::RequestDamageReaction_Implementation(
	const FCombatDamageContext& DamageContext,
	const FCombatDamageResult& DamageResult)
{
	const bool bDamageOrPostureApplied = DamageResult.bApplied || DamageResult.bPostureDamageApplied;
	if (!bDeathHandled && !DamageResult.bKilled && bDamageOrPostureApplied)
	{
		// 现役受击管线统一写黑板仇恨目标并施加击退/浮空物理冲量。
		AActor* Attacker = DamageContext.InstigatorActor;
		if (IsValid(Attacker) && Attacker != this)
		{
			if (AAIController* AIController = Cast<AAIController>(GetController()))
			{
				if (UBlackboardComponent* Blackboard = AIController->GetBlackboardComponent())
				{
					Blackboard->SetValueAsObject(TEXT("TargetActor"), Attacker);
				}
			}
		}

		if (!DamageContext.HitImpulse.ContainsNaN() && !DamageContext.HitImpulse.IsNearlyZero())
		{
			if (UCharacterMovementComponent* MoveComp = GetCharacterMovement())
			{
				MoveComp->AddImpulse(DamageContext.HitImpulse, true);
			}
		}
	}

	if (StateMachineComp)
	{
		StateMachineComp->RequestDamageReaction(DamageContext, DamageResult);
	}
}

void AAICharacter_1::HandleDeath()
{
	if (bDeathHandled)
	{
		return;
	}
	bDeathHandled = true;

	if (AbilitySystemComponent)
	{
		AbilitySystemComponent->AddLooseGameplayTag(EscapeGameplayTags::Action_State_Dead);
	}

	if (UCharacterMovementComponent* MoveComp = GetCharacterMovement())
	{
		MoveComp->DisableMovement();
		MoveComp->StopMovementImmediately();
	}

	if (UCapsuleComponent* Capsule = GetCapsuleComponent())
	{
		Capsule->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	}

	if (AAIController* AIController = Cast<AAIController>(GetController()))
	{
		AIController->StopMovement();

		if (UBlackboardComponent* Blackboard = AIController->GetBlackboardComponent())
		{
			Blackboard->SetValueAsBool(TEXT("bIsdead"), true);
			Blackboard->ClearValue(TEXT("TargetActor"));
		}
		else
		{
			UE_LOG(LogTemp, Error, TEXT("[AICharacter_1] HandleDeath failed to update blackboard: BlackboardComponent is null on %s."), *GetName());
		}
	}
	else
	{
		UE_LOG(LogTemp, Error, TEXT("[AICharacter_1] HandleDeath failed to stop AI: controller is not AAIController on %s."), *GetName());
	}

	SetLifeSpan(3.0f);
}
