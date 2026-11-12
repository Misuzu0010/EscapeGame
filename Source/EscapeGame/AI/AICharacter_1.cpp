// Fill out your copyright notice in the Description page of Project Settings.


#include "AI/AICharacter_1.h"
#include "Character/Components/AttributeComponent.h"
#include "Character/Components/StateMachineComponent.h"
#include "Combat/GAS/CombatPostureRecoveryComponent.h"
#include "Combat/GAS/EscapeAbilitySystemComponent.h"
#include "Combat/Attack/EscapeAttackRuntimeComponent.h"
#include "Combat/GAS/EscapeAttributeSet.h"
#include "Core/EscapeGameplayTags.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "AIController.h"
#include "Components/CapsuleComponent.h"
#include "BehaviorTree/BlackboardComponent.h"
#include "Abilities/GameplayAbility.h"

// Sets default values
AAICharacter_1::AAICharacter_1()
{
 	// Set this character to call Tick() every frame.  You can turn this off to improve performance if you don't need it.
	PrimaryActorTick.bCanEverTick = true;

	AIControllerClass = AAIController::StaticClass();
	AutoPossessAI = EAutoPossessAI::PlacedInWorldOrSpawned;
	bUseControllerRotationYaw = false;

	AttributeComp = CreateDefaultSubobject<UAttributeComponent>(TEXT("AttributeComp"));
	AbilitySystemComponent = CreateDefaultSubobject<UEscapeAbilitySystemComponent>(TEXT("AbilitySystemComponent"));
	AttackRuntimeComp = CreateDefaultSubobject<UEscapeAttackRuntimeComponent>(TEXT("AttackRuntimeComp"));
	AbilityAttributeSet = CreateDefaultSubobject<UEscapeAttributeSet>(TEXT("AbilityAttributeSet"));
	PostureRecoveryComp = CreateDefaultSubobject<UCombatPostureRecoveryComponent>(TEXT("PostureRecoveryComp"));
	StateMachineComp = CreateDefaultSubobject<UStateMachineComponent>(TEXT("StateMachineComp"));
	GetCharacterMovement()->bOrientRotationToMovement = true;
	GetCharacterMovement()->RotationRate = FRotator(0.0f, 500.0f, 0.0f);
	GetCharacterMovement()->MaxWalkSpeed = 500.f;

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

	InitializeGASHealthFromLegacyConfig();

	if (AbilityAttributeSet)
	{
		AbilityAttributeSet->OnHealthChanged.AddDynamic(this, &AAICharacter_1::HandleGASHealthChanged);
		AbilityAttributeSet->OnDeathRequested.AddDynamic(this, &AAICharacter_1::HandleGASDeathRequested);
		HandleGASHealthChanged(AbilityAttributeSet->GetHealth(), AbilityAttributeSet->GetMaxHealth());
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
	if (AbilityAttributeSet)
	{
		AbilityAttributeSet->OnHealthChanged.RemoveDynamic(this, &AAICharacter_1::HandleGASHealthChanged);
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

void AAICharacter_1::HandleGASHealthChanged(float CurrentHealth, float MaxHealth)
{
	if (AttributeComp)
	{
		AttributeComp->SynchronizeHealthMirror(CurrentHealth, MaxHealth);
	}
}

void AAICharacter_1::HandleGASDeathRequested()
{
	HandleDeath();
}

void AAICharacter_1::InitializeGASHealthFromLegacyConfig()
{
	if (!AbilityAttributeSet)
	{
		UE_LOG(LogTemp, Error, TEXT("[AICharacter_1] GAS Health initialization failed: AbilityAttributeSet is null on %s."), *GetName());
		return;
	}

	// 旧组件只在生成时提供已有的生命配置；运行时生命值由 GAS 作为唯一事实来源。
	const float InitialMaxHealth = AttributeComp
		? FMath::Max(0.f, AttributeComp->MaxHealth)
		: AbilityAttributeSet->GetMaxHealth();
	AbilityAttributeSet->InitMaxHealth(InitialMaxHealth);
	AbilityAttributeSet->InitHealth(InitialMaxHealth);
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

	const float Damage = FMath::Max(0.f, DamageContext.DamageValue);
	const float PostureDamage = FMath::Max(0.f, DamageContext.PostureDamageValue);
	if (Damage <= 0.f && PostureDamage <= 0.f)
	{
		UE_LOG(LogTemp, Warning, TEXT("[AICharacter_1] ApplyDamage ignored: health and posture damage are zero on %s."), *GetName());
		return Result;
	}
	
	const float OldHealth = AbilityAttributeSet->GetHealth();
	const float OldPosture = AbilityAttributeSet->GetPosture();
	if (!AbilitySystemComponent->ApplyCombatEffectToTarget(
		AbilitySystemComponent,
		Damage,
		PostureDamage,
		0.f,
		DamageContext.InstigatorActor,
		DamageContext.InstigatorActor))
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
	
	if (Result.bApplied)
	{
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

		if (UCharacterMovementComponent* MoveComp = GetCharacterMovement())
		{
			MoveComp->AddImpulse(DamageContext.HitImpulse, true);
		}
	}

	return Result;
}

void AAICharacter_1::RequestDamageReaction_Implementation(
	const FCombatDamageContext& DamageContext,
	const FCombatDamageResult& DamageResult)
{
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
