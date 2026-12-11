#include "AI/Enemies/EscapeMeleeEnemyCharacter.h"

#include "AIController.h"
#include "Combat/Attack/EscapeAttackRuntimeComponent.h"
#include "Combat/FSM/CombatActionArbiterComponent.h"
#include "Combat/GAS/EscapeAbilitySystemComponent.h"
#include "Combat/GAS/EscapeAttributeSet.h"
#include "Combat/WeaponDefinition.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Core/EscapeGameplayTags.h"

AEscapeMeleeEnemyCharacter::AEscapeMeleeEnemyCharacter()
{
	MeleeWeaponMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("MeleeWeaponMesh"));
	MeleeWeaponMesh->SetupAttachment(GetMesh());
	MeleeWeaponMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	MeleeWeaponMesh->SetGenerateOverlapEvents(false);
	MeleeSheathMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("MeleeSheathMesh"));
	MeleeSheathMesh->SetupAttachment(GetMesh());
	MeleeSheathMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	MeleeSheathMesh->SetGenerateOverlapEvents(false);
}

void AEscapeMeleeEnemyCharacter::BeginPlay()
{
	Super::BeginPlay();
	InitializeMeleeEquipment();
	if (CombatArbiterComp)
	{
		CombatArbiterComp->OnPassivePreempted.AddUniqueDynamic(this, &AEscapeMeleeEnemyCharacter::HandlePassivePreempted);
	}
	if (AbilityAttributeSet)
	{
		AbilityAttributeSet->OnDeathRequested.AddDynamic(this, &AEscapeMeleeEnemyCharacter::HandleMeleeDeathRequested);
	}
}

void AEscapeMeleeEnemyCharacter::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (CombatArbiterComp)
	{
		CombatArbiterComp->OnPassivePreempted.RemoveDynamic(this, &AEscapeMeleeEnemyCharacter::HandlePassivePreempted);
	}
	if (AbilityAttributeSet)
	{
		AbilityAttributeSet->OnDeathRequested.RemoveDynamic(this, &AEscapeMeleeEnemyCharacter::HandleMeleeDeathRequested);
	}
	StopMeleeCombat();
	Super::EndPlay(EndPlayReason);
}

UMeshComponent* AEscapeMeleeEnemyCharacter::GetCombatWeaponMesh() const
{
	return MeleeWeaponMesh.Get();
}

void AEscapeMeleeEnemyCharacter::InitializeMeleeEquipment()
{
	FString FailReason;
	if (!FEscapeWeaponAttachmentHelper::ApplyWeaponAndSheathMeshes(
		GetMesh(),
		MeleeWeaponMesh,
		MeleeSheathMesh,
		MeleeWeaponDefinition,
		FAttachmentTransformRules::KeepRelativeTransform,
		false,
		false,
		&FailReason))
	{
		UE_LOG(LogTemp, Warning, TEXT("小怪武器装配失败：%s（%s）。"), *GetName(), *FailReason);
	}
	else if (!FailReason.IsEmpty())
	{
		UE_LOG(LogTemp, Warning, TEXT("小怪剑鞘未装配：%s（%s）。"), *GetName(), *FailReason);
	}
}

bool AEscapeMeleeEnemyCharacter::CanRunCombatActions() const
{
	if (!AbilitySystemComponent || !AbilityAttributeSet || AbilityAttributeSet->GetHealth() <= 0.f ||
		AbilitySystemComponent->HasMatchingGameplayTag(EscapeGameplayTags::Action_State_Dead) ||
		AbilitySystemComponent->HasMatchingGameplayTag(EscapeGameplayTags::State_Status_Executable) ||
		AbilitySystemComponent->HasMatchingGameplayTag(EscapeGameplayTags::State_Debuff_Stun) ||
		AbilitySystemComponent->HasMatchingGameplayTag(EscapeGameplayTags::State_Debuff_Knockdown) ||
		AbilitySystemComponent->HasMatchingGameplayTag(EscapeGameplayTags::State_Debuff_HitBreak) ||
		AbilitySystemComponent->HasMatchingGameplayTag(EscapeGameplayTags::State_Debuff_Parried) ||
		AbilitySystemComponent->HasMatchingGameplayTag(EscapeGameplayTags::State_Control_HitReact) ||
		AbilitySystemComponent->HasMatchingGameplayTag(EscapeGameplayTags::State_Status_Blocking))
	{
		return false;
	}
	if (CombatArbiterComp && CombatArbiterComp->IsHardControlledOrDead())
	{
		return false;
	}
	return true;
}

void AEscapeMeleeEnemyCharacter::StopMeleeCombat()
{
	// 先失效攻击，避免停止 Montage 派发的旧通知继续提交命中。
	if (AttackRuntimeComp)
	{
		AttackRuntimeComp->EndAllAttacks();
	}
	if (AbilitySystemComponent)
	{
		FGameplayTagContainer EnemyAttackTags;
		EnemyAttackTags.AddTag(EscapeGameplayTags::Ability_Combat_EnemyMelee);
		AbilitySystemComponent->CancelAbilities(&EnemyAttackTags);
	}
}

void AEscapeMeleeEnemyCharacter::HandlePassivePreempted(EDamageReactionType ReactionType, const FGameplayTag& IncomingAttackTag)
{
	if (AAIController* AIController = Cast<AAIController>(GetController()))
	{
		AIController->StopMovement();
	}
	StopMeleeCombat();
}

void AEscapeMeleeEnemyCharacter::HandleMeleeDeathRequested()
{
	StopMeleeCombat();
}
