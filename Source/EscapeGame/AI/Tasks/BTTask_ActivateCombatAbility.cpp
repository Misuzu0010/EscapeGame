#include "AI/Tasks/BTTask_ActivateCombatAbility.h"

#include "AbilitySystemInterface.h"
#include "BehaviorTree/BehaviorTreeComponent.h"
#include "Combat/GAS/EscapeAbilitySystemComponent.h"
#include "AIController.h"
#include "GameFramework/Pawn.h"

UBTTask_ActivateCombatAbility::UBTTask_ActivateCombatAbility()
{
	NodeName = TEXT("Activate Combat Ability");
	bCreateNodeInstance = true;
}

EBTNodeResult::Type UBTTask_ActivateCombatAbility::ExecuteTask(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory)
{
	AAIController* AIController = OwnerComp.GetAIOwner();
	APawn* ControlledPawn = AIController ? AIController->GetPawn() : nullptr;
	if (!ControlledPawn || !AbilityTag.IsValid())
	{
		UE_LOG(LogTemp, Warning, TEXT("BT 激活战斗 Ability 失败：Pawn 或 AbilityTag 无效。"));
		return EBTNodeResult::Failed;
	}

	IAbilitySystemInterface* AbilityInterface = Cast<IAbilitySystemInterface>(ControlledPawn);
	UEscapeAbilitySystemComponent* ASC = AbilityInterface
		? Cast<UEscapeAbilitySystemComponent>(AbilityInterface->GetAbilitySystemComponent())
		: nullptr;
	if (!ASC)
	{
		UE_LOG(LogTemp, Warning, TEXT("BT 激活战斗 Ability 失败：Pawn %s 没有项目 ASC。"), *GetNameSafe(ControlledPawn));
		return EBTNodeResult::Failed;
	}

	FGameplayTagContainer AbilityTags;
	AbilityTags.AddTag(AbilityTag);
	return ASC->TryActivateAbilitiesByTag(AbilityTags, true)
		? EBTNodeResult::Succeeded
		: EBTNodeResult::Failed;
}
