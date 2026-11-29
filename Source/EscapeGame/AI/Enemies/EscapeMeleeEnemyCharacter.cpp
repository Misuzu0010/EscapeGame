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
	if (StateMachineComp)
	{
		StateMachineComp->OnStateChanged.AddDynamic(this, &AEscapeMeleeEnemyCharacter::HandleCombatStateChanged);
	}
	if (AbilityAttributeSet)
	{
		AbilityAttributeSet->OnDeathRequested.AddDynamic(this, &AEscapeMeleeEnemyCharacter::HandleMeleeDeathRequested);
	}
}

void AEscapeMeleeEnemyCharacter::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (StateMachineComp)
	{
		StateMachineComp->OnStateChanged.RemoveDynamic(this, &AEscapeMeleeEnemyCharacter::HandleCombatStateChanged);
	}
	if (AbilityAttributeSet)
	{
		AbilityAttributeSet->OnDeathRequested.RemoveDynamic(this, &AEscapeMeleeEnemyCharacter::HandleMeleeDeathRequested);
	}
	StopMeleeCombat();
	Super::EndPlay(EndPlayReason);
}

void AEscapeMeleeEnemyCharacter::InitializeMeleeEquipment()
{
	if (!MeleeWeaponDefinition || !MeleeWeaponDefinition->WeaponMesh || !GetMesh() ||
		!GetMesh()->DoesSocketExist(MeleeWeaponDefinition->AttachSocketName))
	{
		UE_LOG(LogTemp, Warning, TEXT("小怪武器装配失败：%s 缺少武器定义、网格或有效挂点。"), *GetName());
		return;
	}
	MeleeWeaponMesh->AttachToComponent(GetMesh(), FAttachmentTransformRules::KeepRelativeTransform,
		MeleeWeaponDefinition->AttachSocketName);
	MeleeWeaponMesh->SetStaticMesh(MeleeWeaponDefinition->WeaponMesh);
	if (MeleeWeaponDefinition->SheathMesh)
	{
		if (!GetMesh()->DoesSocketExist(MeleeWeaponDefinition->SheathAttachSocketName))
		{
			UE_LOG(LogTemp, Warning, TEXT("小怪剑鞘未装配：%s 缺少挂点 %s。"),
				*GetName(), *MeleeWeaponDefinition->SheathAttachSocketName.ToString());
			return;
		}
		MeleeSheathMesh->AttachToComponent(GetMesh(), FAttachmentTransformRules::KeepRelativeTransform,
			MeleeWeaponDefinition->SheathAttachSocketName);
		MeleeSheathMesh->SetStaticMesh(MeleeWeaponDefinition->SheathMesh);
	}
}

bool AEscapeMeleeEnemyCharacter::CanRunCombatActions() const
{
	if (!AbilitySystemComponent || !AbilityAttributeSet || AbilityAttributeSet->GetHealth() <= 0.f ||
		AbilitySystemComponent->HasMatchingGameplayTag(EscapeGameplayTags::Action_State_Dead) ||
		AbilitySystemComponent->HasMatchingGameplayTag(EscapeGameplayTags::State_Status_Executable))
	{
		return false;
	}
	if (CombatArbiterComp && CombatArbiterComp->IsHardControlledOrDead())
	{
		return false;
	}
	if (!StateMachineComp)
	{
		return true;
	}
	const ECharacterState State = StateMachineComp->GetCurrentState();
	return State != ECharacterState::Dead && State != ECharacterState::HitReact &&
		State != ECharacterState::Stunned && State != ECharacterState::KnockDown && State != ECharacterState::Block;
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

void AEscapeMeleeEnemyCharacter::HandleCombatStateChanged(ECharacterState NewState, ECharacterState OldState)
{
	if (NewState == ECharacterState::Dead || NewState == ECharacterState::HitReact ||
		NewState == ECharacterState::Stunned || NewState == ECharacterState::KnockDown || NewState == ECharacterState::Block)
	{
		if (AAIController* AIController = Cast<AAIController>(GetController()))
		{
			AIController->StopMovement();
		}
		StopMeleeCombat();
	}
}

void AEscapeMeleeEnemyCharacter::HandleMeleeDeathRequested()
{
	StopMeleeCombat();
}
