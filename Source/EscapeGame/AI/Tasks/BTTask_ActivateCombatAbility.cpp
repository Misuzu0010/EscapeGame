#include "AI/Tasks/BTTask_ActivateCombatAbility.h"

#include "Abilities/GameplayAbility.h"
#include "Abilities/GameplayAbilityTypes.h"
#include "AbilitySystemInterface.h"
#include "AIController.h"
#include "BehaviorTree/BehaviorTreeComponent.h"
#include "Combat/Debug/CombatDebugSubsystem.h"
#include "Combat/FSM/CombatActionArbiterComponent.h"
#include "Combat/GAS/EscapeAbilitySystemComponent.h"
#include "Core/EscapeGame.h"
#include "GameFramework/Pawn.h"

UBTTask_ActivateCombatAbility::UBTTask_ActivateCombatAbility()
{
	NodeName = TEXT("Activate Combat Ability");
	bCreateNodeInstance = true;
	bNotifyTaskFinished = true;
}

FGameplayAbilitySpecHandle UBTTask_ActivateCombatAbility::ResolveTargetSpecHandle(const UAbilitySystemComponent* ASC) const
{
	if (!ASC || !AbilityTag.IsValid())
	{
		return FGameplayAbilitySpecHandle();
	}

	FGameplayAbilitySpecHandle MatchedHandle;
	for (const FGameplayAbilitySpec& Spec : ASC->GetActivatableAbilities())
	{
		if (Spec.Ability && Spec.Ability->GetAssetTags().HasTag(AbilityTag))
		{
			if (Spec.IsActive())
			{
				return Spec.Handle;
			}
			if (!MatchedHandle.IsValid())
			{
				MatchedHandle = Spec.Handle;
			}
		}
	}
	return MatchedHandle;
}

EBTNodeResult::Type UBTTask_ActivateCombatAbility::ExecuteTask(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory)
{
	ClearAbilityWait(true);
	bEndedDuringActivation = false;
	bCancelledDuringActivation = false;

	AAIController* AIController = OwnerComp.GetAIOwner();
	APawn* ControlledPawn = AIController ? AIController->GetPawn() : nullptr;
	if (!ControlledPawn || !AbilityTag.IsValid())
	{
		UE_LOG(LogTemp, Warning, TEXT("BT 激活战斗 Ability 失败：Pawn 或 AbilityTag 无效。"));
		return EBTNodeResult::Failed;
	}

	// 通过标准 GAS 接口取得 ASC，使任务不依赖具体 Boss/AI Pawn 类型。
	IAbilitySystemInterface* AbilityInterface = Cast<IAbilitySystemInterface>(ControlledPawn);
	UEscapeAbilitySystemComponent* ASC = AbilityInterface
		? Cast<UEscapeAbilitySystemComponent>(AbilityInterface->GetAbilitySystemComponent())
		: nullptr;
	if (!ASC)
	{
		UE_LOG(LogTemp, Warning, TEXT("BT 激活战斗 Ability 失败：Pawn %s 没有项目 ASC。"), *GetNameSafe(ControlledPawn));
		return EBTNodeResult::Failed;
	}

	UCombatActionArbiterComponent* Arbiter = ControlledPawn->FindComponentByClass<UCombatActionArbiterComponent>();
	if (Arbiter && Arbiter->IsHardControlledOrDead())
	{
		return EBTNodeResult::Failed;
	}

	if (bWaitForAbilityEnd)
	{
		WaitingASC = ASC;
		WaitingTree = &OwnerComp;
		WaitingAbilityHandle = ResolveTargetSpecHandle(ASC);
		AbilityEndedDelegateHandle = ASC->OnAbilityEnded.AddUObject(
			this, &UBTTask_ActivateCombatAbility::HandleAbilityEnded);
		bRequestingActivation = true;
	}

	// 同构仲裁路径：存在 Arbiter 时经由 Arbiter 发起能力以同步 MasterState；兼容无 Arbiter 的极简 Pawn。
	bool bActivated = false;
	if (Arbiter)
	{
		bActivated = Arbiter->RequestCombatAbilityByTag(AbilityTag, EMasterCombatState::Attacking);
	}
	else
	{
		FGameplayTagContainer AbilityTags;
		AbilityTags.AddTag(AbilityTag);
		bActivated = ASC->TryActivateAbilitiesByTag(AbilityTags, true);
	}

	if (bWaitForAbilityEnd)
	{
		bRequestingActivation = false;
		if (bActivated && !bEndedDuringActivation)
		{
			const FGameplayAbilitySpecHandle ActiveHandle = ResolveTargetSpecHandle(ASC);
			if (ActiveHandle.IsValid())
			{
				WaitingAbilityHandle = ActiveHandle;
			}
		}
	}

#if !UE_BUILD_SHIPPING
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
#endif

	if (!bActivated)
	{
		ClearAbilityWait(false);
		// 行为树高频重试时常规门禁拒绝（如冷却、硬控或未配置蒙太奇）降级至 Verbose，避免 Warning 刷屏淹没关键战斗日志。
		UE_LOG(
			LogEscapeGame,
			Verbose,
			TEXT("BT 激活战斗 Ability 失败：Pawn=%s，AbilityTag=%s。"),
			*GetNameSafe(ControlledPawn),
			*AbilityTag.ToString());
		return EBTNodeResult::Failed;
	}

	if (!bWaitForAbilityEnd)
	{
		return EBTNodeResult::Succeeded;
	}

	if (!WaitingTree.IsValid())
	{
		// 激活调用栈内行为树可能已 Abort，不得将已清理任务挂起。
		ClearAbilityWait(false);
		return EBTNodeResult::Failed;
	}

	if (bEndedDuringActivation)
	{
		const bool bCompletedCleanly = !bCancelledDuringActivation;
		ClearAbilityWait(false);
		return bCompletedCleanly ? EBTNodeResult::Succeeded : EBTNodeResult::Failed;
	}

	// 若目标能力在激活时同步完成且未滞留活跃态，直接返回成功，避免永久悬挂 InProgress。
	const FGameplayAbilitySpec* ActiveSpec = WaitingAbilityHandle.IsValid()
		? ASC->FindAbilitySpecFromHandle(WaitingAbilityHandle)
		: nullptr;
	if (!ActiveSpec || !ActiveSpec->IsActive())
	{
		ClearAbilityWait(false);
		return EBTNodeResult::Succeeded;
	}

	return EBTNodeResult::InProgress;
}

EBTNodeResult::Type UBTTask_ActivateCombatAbility::AbortTask(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory)
{
	ClearAbilityWait(true);
	return EBTNodeResult::Aborted;
}

void UBTTask_ActivateCombatAbility::OnTaskFinished(
	UBehaviorTreeComponent& OwnerComp,
	uint8* NodeMemory,
	EBTNodeResult::Type TaskResult)
{
	ClearAbilityWait(TaskResult == EBTNodeResult::Aborted);
	Super::OnTaskFinished(OwnerComp, NodeMemory, TaskResult);
}

void UBTTask_ActivateCombatAbility::HandleAbilityEnded(const FAbilityEndedData& EndedData)
{
	const bool bMatchesHandle = WaitingAbilityHandle.IsValid() && EndedData.AbilitySpecHandle == WaitingAbilityHandle;
	const bool bMatchesTag = !WaitingAbilityHandle.IsValid() && EndedData.AbilityThatEnded &&
		AbilityTag.IsValid() && EndedData.AbilityThatEnded->GetAssetTags().HasTag(AbilityTag);
	if (!bMatchesHandle && !bMatchesTag)
	{
		return;
	}

	if (bRequestingActivation)
	{
		bEndedDuringActivation = true;
		bCancelledDuringActivation = EndedData.bWasCancelled;
		return;
	}

	UBehaviorTreeComponent* Tree = WaitingTree.Get();
	ClearAbilityWait(false);
	if (Tree)
	{
		FinishLatentTask(*Tree, EndedData.bWasCancelled ? EBTNodeResult::Failed : EBTNodeResult::Succeeded);
	}
}

void UBTTask_ActivateCombatAbility::ClearAbilityWait(bool bCancelAbility)
{
	UAbilitySystemComponent* ASC = WaitingASC.Get();
	const FGameplayAbilitySpecHandle Handle = WaitingAbilityHandle;
	if (ASC && AbilityEndedDelegateHandle.IsValid())
	{
		ASC->OnAbilityEnded.Remove(AbilityEndedDelegateHandle);
	}
	AbilityEndedDelegateHandle.Reset();
	WaitingASC.Reset();
	WaitingTree.Reset();
	WaitingAbilityHandle = FGameplayAbilitySpecHandle();
	bRequestingActivation = false;
	if (bCancelAbility && ASC && Handle.IsValid())
	{
		ASC->CancelAbilityHandle(Handle);
	}
}
