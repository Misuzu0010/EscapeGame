#include "AI/Tasks/BTTask_EnemyMeleeAttack.h"

#include "Abilities/GameplayAbilityTypes.h"
#include "AbilitySystemComponent.h"
#include "AbilitySystemInterface.h"
#include "AIController.h"
#include "BehaviorTree/BehaviorTreeComponent.h"
#include "Combat/FSM/CombatActionArbiterComponent.h"
#include "Combat/GAS/Abilities/EscapeEnemyMeleeAbility.h"
#include "Core/EscapeGameplayTags.h"
#include "GameFramework/Pawn.h"

UBTTask_EnemyMeleeAttack::UBTTask_EnemyMeleeAttack()
{
	NodeName = TEXT("小怪近战：等待完整动作结束");
	// 每只 AI 独立保存句柄与委托，任务不需要 Tick 轮询能力状态。
	bCreateNodeInstance = true;
	bNotifyTaskFinished = true;
}

EBTNodeResult::Type UBTTask_EnemyMeleeAttack::ExecuteTask(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory)
{
	ClearAbilityWait(true);
	bEndedDuringActivation = false;
	bCancelledDuringActivation = false;
	const AAIController* Controller = OwnerComp.GetAIOwner();
	APawn* Pawn = Controller ? Controller->GetPawn() : nullptr;
	const IAbilitySystemInterface* Interface = Pawn ? Cast<IAbilitySystemInterface>(Pawn) : nullptr;
	UAbilitySystemComponent* ASC = Interface ? Interface->GetAbilitySystemComponent() : nullptr;
	FGameplayAbilitySpec* Spec = ASC && AttackAbilityClass ? ASC->FindAbilitySpecFromClass(AttackAbilityClass) : nullptr;
	UCombatActionArbiterComponent* Arbiter = Pawn ? Pawn->FindComponentByClass<UCombatActionArbiterComponent>() : nullptr;
	if (!Spec || Spec->IsActive() || (Arbiter && Arbiter->IsHardControlledOrDead()))
	{
		UE_LOG(LogTemp, Warning, TEXT("小怪攻击任务失败：%s 未授予配置的能力、能力已在执行或正处于硬控锁定。"), *GetNameSafe(Pawn));
		return EBTNodeResult::Failed;
	}

	const UEscapeEnemyMeleeAbility* AbilityCDO = AttackAbilityClass->GetDefaultObject<UEscapeEnemyMeleeAbility>();
	const FGameplayTag TargetAbilityTag = (AbilityCDO && AbilityCDO->AbilityTag.IsValid())
		? AbilityCDO->AbilityTag
		: EscapeGameplayTags::Ability_Combat_EnemyMelee;

	WaitingASC = ASC;
	WaitingTree = &OwnerComp;
	WaitingAbilityHandle = Spec->Handle;
	AbilityEndedDelegateHandle = ASC->OnAbilityEnded.AddUObject(this, &UBTTask_EnemyMeleeAttack::HandleAbilityEnded);
	bRequestingActivation = true;

	// 同构仲裁闭环：优先经由 Arbiter 两阶段原子仲裁发起攻击，不再绕开仲裁器直接操作 ASC。
	const bool bActivated = Arbiter
		? Arbiter->RequestCombatAbilityByTag(TargetAbilityTag, EMasterCombatState::Attacking)
		: ASC->TryActivateAbility(WaitingAbilityHandle, false);

	bRequestingActivation = false;
	if (!WaitingAbilityHandle.IsValid() || !WaitingTree.IsValid())
	{
		// 激活栈内树可能已经 Abort；不把清理过的任务重新挂起。
		ClearAbilityWait(false);
		return EBTNodeResult::Failed;
	}
	if (!bActivated || bEndedDuringActivation)
	{
		const bool bCompleted = bActivated && bEndedDuringActivation && !bCancelledDuringActivation;
		ClearAbilityWait(false);
		return bCompleted ? EBTNodeResult::Succeeded : EBTNodeResult::Failed;
	}
	if (const FGameplayAbilitySpec* ActiveSpec = ASC->FindAbilitySpecFromHandle(WaitingAbilityHandle);
		!ActiveSpec || !ActiveSpec->IsActive())
	{
		// 若通过标签仲裁激活了同标签的另一 Spec 或已同步结束，更新句柄或直接返回成功防止永久悬挂。
		FGameplayAbilitySpecHandle ResolvedActiveHandle;
		for (const FGameplayAbilitySpec& CandidateSpec : ASC->GetActivatableAbilities())
		{
			if (CandidateSpec.IsActive() && CandidateSpec.Ability &&
				CandidateSpec.Ability->GetAssetTags().HasTag(TargetAbilityTag))
			{
				ResolvedActiveHandle = CandidateSpec.Handle;
				break;
			}
		}
		if (!ResolvedActiveHandle.IsValid())
		{
			ClearAbilityWait(false);
			return EBTNodeResult::Succeeded;
		}
		WaitingAbilityHandle = ResolvedActiveHandle;
	}
	return EBTNodeResult::InProgress;
}

EBTNodeResult::Type UBTTask_EnemyMeleeAttack::AbortTask(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory)
{
	ClearAbilityWait(true);
	return EBTNodeResult::Aborted;
}

void UBTTask_EnemyMeleeAttack::OnTaskFinished(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory,
	EBTNodeResult::Type TaskResult)
{
	ClearAbilityWait(true);
	Super::OnTaskFinished(OwnerComp, NodeMemory, TaskResult);
}

void UBTTask_EnemyMeleeAttack::HandleAbilityEnded(const FAbilityEndedData& EndedData)
{
	if (EndedData.AbilitySpecHandle != WaitingAbilityHandle)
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

void UBTTask_EnemyMeleeAttack::ClearAbilityWait(bool bCancelAbility)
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
	if (bCancelAbility && ASC && Handle.IsValid())
	{
		ASC->CancelAbilityHandle(Handle);
	}
}
