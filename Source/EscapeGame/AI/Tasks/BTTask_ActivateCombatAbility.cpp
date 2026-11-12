#include "AI/Tasks/BTTask_ActivateCombatAbility.h"

#include "AbilitySystemInterface.h"
#include "BehaviorTree/BehaviorTreeComponent.h"
#include "Combat/Debug/CombatDebugSubsystem.h"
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

	// 通过标准 GAS 接口取得 ASC，使任务不依赖具体 Boss Pawn 类型。
	IAbilitySystemInterface* AbilityInterface = Cast<IAbilitySystemInterface>(ControlledPawn);
	UEscapeAbilitySystemComponent* ASC = AbilityInterface
		? Cast<UEscapeAbilitySystemComponent>(AbilityInterface->GetAbilitySystemComponent())
		: nullptr;
	if (!ASC)
	{
		UE_LOG(LogTemp, Warning, TEXT("BT 激活战斗 Ability 失败：Pawn %s 没有项目 ASC。"), *GetNameSafe(ControlledPawn));
		return EBTNodeResult::Failed;
	}

	// 行为树只表达“使用哪类能力”，具体可激活条件仍由 Ability 自己判断。
	FGameplayTagContainer AbilityTags;
	AbilityTags.AddTag(AbilityTag);
	const bool bActivated = ASC->TryActivateAbilitiesByTag(AbilityTags, true);
	if (UWorld* World = ControlledPawn->GetWorld())
	{
		if (UCombatDebugSubsystem* DebugSubsystem = World->GetSubsystem<UCombatDebugSubsystem>())
		{
			DebugSubsystem->RecordCombatEvent(
				bActivated ? TEXT("BTAbilityActivated") : TEXT("BTAbilityActivationFailed"),
				ControlledPawn,
				nullptr);
		}
	}

	if (!bActivated)
	{
		UE_LOG(
			LogTemp,
			Warning,
			TEXT("BT 激活战斗 Ability 失败：Pawn=%s，AbilityTag=%s。"),
			*GetNameSafe(ControlledPawn),
			*AbilityTag.ToString());
	}

	return bActivated ? EBTNodeResult::Succeeded : EBTNodeResult::Failed;
}
