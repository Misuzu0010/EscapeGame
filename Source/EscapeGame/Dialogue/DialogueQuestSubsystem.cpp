// Fill out your copyright notice in the Description page of Project Settings.

#include "Dialogue/DialogueQuestSubsystem.h"

#include "AbilitySystemInterface.h"
#include "Algo/StableSort.h"
#include "Combat/FSM/CombatActionArbiterComponent.h"
#include "Combat/GAS/EscapeAbilitySystemComponent.h"
#include "Combat/GAS/EscapeAttributeSet.h"
#include "Dialogue/DialogueDefinition.h"
#include "Dialogue/DialogueParticipantComponent.h"
#include "Dialogue/EscapeDialogueSaveGame.h"
#include "Dialogue/QuestDefinition.h"
#include "Engine/World.h"
#include "Inventory/InventoryComponent.h"
#include "Kismet/GameplayStatics.h"
#include "TimerManager.h"

DEFINE_LOG_CATEGORY(LogEscapeDialogue);

#define LOCTEXT_NAMESPACE "EscapeQuestText"

namespace EscapeQuestText
{
	FText GetQuestStateDisplayText(const EQuestState QuestState)
	{
		switch (QuestState)
		{
		case EQuestState::NotStarted:
			return LOCTEXT("QuestStateNotStarted", "未开始");
		case EQuestState::Active:
			return LOCTEXT("QuestStateActive", "进行中");
		case EQuestState::ReadyToTurnIn:
			return LOCTEXT("QuestStateReadyToTurnIn", "可交付");
		case EQuestState::Completed:
			return LOCTEXT("QuestStateCompleted", "已完成");
		case EQuestState::RewardClaimed:
			return LOCTEXT("QuestStateRewardClaimed", "奖励已领取");
		case EQuestState::Failed:
			return LOCTEXT("QuestStateFailed", "已失败");
		default:
			return FText::GetEmpty();
		}
	}
}

#undef LOCTEXT_NAMESPACE

namespace
{
	// 统一的有序数值/枚举/布尔条件比较辅助，覆盖全部 EConditionCompareMode 分支。
	bool CompareConditionIntValue(const int32 ActualValue, const int32 ExpectedValue, const EConditionCompareMode CompareMode)
	{
		switch (CompareMode)
		{
		case EConditionCompareMode::Equal:
			return ActualValue == ExpectedValue;
		case EConditionCompareMode::NotEqual:
			return ActualValue != ExpectedValue;
		case EConditionCompareMode::Greater:
			return ActualValue > ExpectedValue;
		case EConditionCompareMode::GreaterOrEqual:
			return ActualValue >= ExpectedValue;
		case EConditionCompareMode::Less:
			return ActualValue < ExpectedValue;
		case EConditionCompareMode::LessOrEqual:
			return ActualValue <= ExpectedValue;
		case EConditionCompareMode::Exists:
			return ActualValue != 0;
		case EConditionCompareMode::Contains:
			return ActualValue == ExpectedValue;
		default:
			return ActualValue == ExpectedValue;
		}
	}

	// 从任意 Actor 解析其持有的 GAS 能力系统组件，兼容直接挂载组件与 IAbilitySystemInterface 实现。
	UAbilitySystemComponent* ResolveActorAbilitySystemComponent(AActor* TargetActor)
	{
		if (!IsValid(TargetActor))
		{
			return nullptr;
		}

		if (UEscapeAbilitySystemComponent* EscapeASC = TargetActor->FindComponentByClass<UEscapeAbilitySystemComponent>())
		{
			return EscapeASC;
		}

		if (const IAbilitySystemInterface* AbilityInterface = Cast<IAbilitySystemInterface>(TargetActor))
		{
			return AbilityInterface->GetAbilitySystemComponent();
		}

		return nullptr;
	}
}

void UDialogueQuestSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);

	WorldBeginTearDownHandle = FWorldDelegates::OnWorldBeginTearDown.AddUObject(
		this,
		&UDialogueQuestSubsystem::HandleWorldBeginTearDown);
	WorldCleanupHandle = FWorldDelegates::OnWorldCleanup.AddUObject(
		this,
		&UDialogueQuestSubsystem::HandleWorldCleanup);
}

void UDialogueQuestSubsystem::Deinitialize()
{
	if (WorldBeginTearDownHandle.IsValid())
	{
		FWorldDelegates::OnWorldBeginTearDown.Remove(WorldBeginTearDownHandle);
		WorldBeginTearDownHandle.Reset();
	}

	if (WorldCleanupHandle.IsValid())
	{
		FWorldDelegates::OnWorldCleanup.Remove(WorldCleanupHandle);
		WorldCleanupHandle.Reset();
	}

	if (IsConversationActive())
	{
		EndConversation(EInterruptReason::MapChange);
	}
	else
	{
		ClearConversationRangeTimer();
		UnbindConversationLifecycleDelegates();
		ActiveParticipantComponent.Reset();
		ActiveInstigatorActor.Reset();
		ActiveConversationWorld.Reset();
		bHasBoundConversationParticipants = false;
	}

	Super::Deinitialize();
}

bool UDialogueQuestSubsystem::StartConversation(AActor* Instigator, UDialogueParticipantComponent* Participant)
{
	if (!IsValid(Instigator))
	{
		UE_LOG(LogEscapeDialogue, Error, TEXT("StartConversation 失败：Instigator 无效。"));
		return false;
	}

	if (!IsValid(Participant))
	{
		UE_LOG(LogEscapeDialogue, Error, TEXT("StartConversation 失败：Participant 无效。"));
		return false;
	}

	if (!Participant->bCanTalk)
	{
		UE_LOG(LogEscapeDialogue, Warning, TEXT("StartConversation 失败：Participant 当前不允许对话。Owner=%s"),
			*GetNameSafe(Participant->GetOwner()));
		return false;
	}

	if (const UCombatActionArbiterComponent* Arbiter = Instigator->FindComponentByClass<UCombatActionArbiterComponent>())
	{
		const bool bForcedDialogue = Participant->bForceDialogueBeforeCombat
			|| Participant->TriggerMode == EDialogueTriggerMode::ForcedBeforeCombat
			|| Participant->TriggerMode == EDialogueTriggerMode::BossIntro
			|| Participant->TriggerMode == EDialogueTriggerMode::ScriptedOnly;
		if (Arbiter->IsHardControlledOrDead()
			|| Arbiter->IsInCombatActionState()
			|| (Arbiter->IsInCombat() && !bForcedDialogue))
		{
			UE_LOG(LogEscapeDialogue, Warning,
				TEXT("StartConversation 被战斗仲裁拦截：MasterState=%d, InCombat=%s, Owner=%s"),
				static_cast<int32>(Arbiter->GetMasterState()),
				Arbiter->IsInCombat() ? TEXT("true") : TEXT("false"),
				*GetNameSafe(Participant->GetOwner()));
			return false;
		}
	}

	if (bConversationOpen)
	{
		UE_LOG(LogEscapeDialogue, Warning, TEXT("StartConversation 失败：当前已有对话正在进行。"));
		return false;
	}

	if (Participant->DialogueDefinition.IsNull())
	{
		UE_LOG(LogEscapeDialogue, Error, TEXT("StartConversation 失败：Participant 未配置 DialogueDefinition。Owner=%s"),
			*GetNameSafe(Participant->GetOwner()));
		return false;
	}

	UDialogueDefinition* DialogueAsset = Participant->DialogueDefinition.LoadSynchronous();
	if (!IsValid(DialogueAsset))
	{
		UE_LOG(LogEscapeDialogue, Error, TEXT("StartConversation 失败：DialogueDefinition 加载失败。Owner=%s"),
			*GetNameSafe(Participant->GetOwner()));
		return false;
	}

	// 一次性战前强制对白已播放过时安全拒绝重复触发。
	if (Participant->bForceDialogueBeforeCombat && Participant->bOnlyForceOnce && DialogueAsset->DialogueID.IsValid())
	{
		const FDialogueRuntimeState* ExistingState = DialogueRuntimeMap.Find(DialogueAsset->DialogueID);
		if (ExistingState && ExistingState->bHasSeenDialogue)
		{
			UE_LOG(LogEscapeDialogue, Log,
				TEXT("StartConversation 跳过：一次性战前强制对白已播放过。DialogueID=%s，Owner=%s。"),
				*DialogueAsset->DialogueID.ToString(),
				*GetNameSafe(Participant->GetOwner()));
			return false;
		}
	}

	const FGameplayTag StartNodeID = Participant->DefaultStartNodeID.IsValid()
		? Participant->DefaultStartNodeID
		: DialogueAsset->StartNodeID;

	if (!StartNodeID.IsValid())
	{
		UE_LOG(LogEscapeDialogue, Error, TEXT("StartConversation 失败：未配置有效起始节点。DialogueID=%s"),
			*DialogueAsset->DialogueID.ToString());
		return false;
	}

	LoadedDialogueDefinitions.Add(DialogueAsset->DialogueID, DialogueAsset);

	UWorld* ConversationWorld = Instigator->GetWorld();
	if (!IsValid(ConversationWorld))
	{
		ConversationWorld = Participant->GetWorld();
	}
	if (!IsValid(ConversationWorld))
	{
		ConversationWorld = GetWorld();
	}

	ActiveSession = FConversationSession();
	ActiveSession.SessionId = FGuid::NewGuid();
	ActiveSession.NPC_ID = Participant->ParticipantID;
	ActiveSession.DialogueID = DialogueAsset->DialogueID;
	ActiveSession.CurrentNodeID = StartNodeID;
	ActiveSession.bIsActive = true;
	ActiveSession.bLockPlayer = Participant->bLockPlayer;
	ActiveSession.bCanSkip = Participant->bCanSkip;
	ActiveSession.InterruptPolicy = Participant->DefaultInterruptPolicy;
	ActiveSession.StartTimeSeconds = IsValid(ConversationWorld) ? ConversationWorld->GetTimeSeconds() : 0.0f;

	bConversationOpen = true;
	ActiveSessionTranscript.Reset();
	ActiveParticipantComponent = Participant;
	ActiveInstigatorActor = Instigator;
	ActiveConversationWorld = ConversationWorld;
	bHasBoundConversationParticipants = true;

	BindConversationLifecycleDelegates(Instigator, Participant);
	StartConversationRangeTimer(Participant);

	// 统一经由 EnterDialogueNode 进入起始节点（记录已看集合、执行 OnEnterEffects 并广播节点变化）。
	EnterDialogueNode(StartNodeID);

	if (IsConversationActive())
	{
		OnConversationStarted.Broadcast(ActiveSession);
	}

	return true;
}

bool UDialogueQuestSubsystem::SelectOption(FGameplayTag OptionID)
{
	if (!IsConversationActive())
	{
		UE_LOG(LogEscapeDialogue, Warning, TEXT("SelectOption 失败：当前没有激活的对话。"));
		return false;
	}

	if (!OptionID.IsValid())
	{
		UE_LOG(LogEscapeDialogue, Warning, TEXT("SelectOption 失败：OptionID 无效。"));
		return false;
	}

	const FDialogueNode CurrentNode = GetCurrentNode();
	if (!CurrentNode.NodeID.IsValid())
	{
		UE_LOG(LogEscapeDialogue, Warning, TEXT("SelectOption 失败：当前节点无效。"));
		return false;
	}

	const FDialogueOption* SelectedOptionPtr = CurrentNode.Options.FindByPredicate(
		[OptionID](const FDialogueOption& Option)
		{
			return Option.OptionID == OptionID;
		});

	if (!SelectedOptionPtr)
	{
		UE_LOG(LogEscapeDialogue, Warning, TEXT("SelectOption 失败：当前节点不存在选项 OptionID=%s。"),
			*OptionID.ToString());
		return false;
	}

	// 复制选项配置，防止执行 Effects 时对话资产或运行时映射发生变动导致悬空引用。
	const FDialogueOption SelectedOption = *SelectedOptionPtr;

	for (const FDialogueCondition& Condition : SelectedOption.Conditions)
	{
		if (!EvaluateCondition(Condition))
		{
			UE_LOG(LogEscapeDialogue, Warning, TEXT("SelectOption 失败：选项条件不满足。OptionID=%s。"),
				*OptionID.ToString());
			return false;
		}
	}

	UE_LOG(LogEscapeDialogue, Log,
		TEXT("[QuestHUD] SelectOption 命中：OptionID=%s，Effects=%d，NextNodeID=%s。"),
		*OptionID.ToString(),
		SelectedOption.Effects.Num(),
		*SelectedOption.NextNodeID.ToString());

	ActiveSession.LastSelectedOptionID = OptionID;

	if (!SelectedOption.OptionText.IsEmpty())
	{
		FDialogueTranscriptEntry ChoiceEntry;
		ChoiceEntry.SpeakerName = FText::FromString(TEXT("我"));
		ChoiceEntry.ContentText = SelectedOption.OptionText;
		ChoiceEntry.bIsPlayerChoice = true;
		ActiveSessionTranscript.Add(MoveTemp(ChoiceEntry));
	}

	FDialogueRuntimeState& State = DialogueRuntimeMap.FindOrAdd(ActiveSession.DialogueID);
	State.DialogueID = ActiveSession.DialogueID;
	State.bHasSeenDialogue = true;
	State.CurrentNodeID = ActiveSession.CurrentNodeID;
	State.LastTalkPartnerID = ActiveSession.NPC_ID;
	State.VisitedOptionIDs.Add(OptionID);

	for (const FDialogueEffect& Effect : SelectedOption.Effects)
	{
		UE_LOG(LogEscapeDialogue, Log,
			TEXT("[QuestHUD] SelectOption 执行 Effect：Type=%d，QuestID=%s，ObjectiveID=%s，Definition=%s。"),
			static_cast<int32>(Effect.EffectType),
			*Effect.QuestID.ToString(),
			*Effect.ObjectiveID.ToString(),
			*Effect.QuestDefinition.ToSoftObjectPath().ToString());
		ApplyEffect(Effect);

		if (!IsConversationActive())
		{
			return true;
		}
	}

	if (SelectedOption.bCloseDialogueAfterSelected)
	{
		return EndConversation(EInterruptReason::NormalEnd);
	}

	if (!SelectedOption.NextNodeID.IsValid())
	{
		UE_LOG(LogEscapeDialogue, Warning, TEXT("SelectOption 成功：选项没有 NextNodeID，保持当前节点。OptionID=%s"),
			*OptionID.ToString());
		return true;
	}

	EnterDialogueNode(SelectedOption.NextNodeID);
	return true;
}

bool UDialogueQuestSubsystem::EndConversation(EInterruptReason Reason)
{
	if (!IsConversationActive())
	{
		UE_LOG(LogEscapeDialogue, Warning, TEXT("EndConversation 失败：当前没有激活的对话。"));
		return false;
	}

	const FInterruptPolicy EffectivePolicy = ResolveEffectiveInterruptPolicy();

	if (ActiveSession.DialogueID.IsValid())
	{
		FDialogueRuntimeState& State = DialogueRuntimeMap.FindOrAdd(ActiveSession.DialogueID);
		State.DialogueID = ActiveSession.DialogueID;
		State.LastTalkPartnerID = ActiveSession.NPC_ID;
		State.bHasSeenDialogue = true;

		if (ActiveSession.CurrentNodeID.IsValid())
		{
			State.SeenNodeIDs.Add(ActiveSession.CurrentNodeID);
		}

		// 非 NormalEnd 中断且既不保留进度也不可续播时，重置运行时当前节点为起始节点；
		// NormalEnd 必须保留 CurrentNodeID，确保结束状态及既有测试断言一致。
		const bool bShouldResetProgress = (Reason != EInterruptReason::NormalEnd)
			&& !EffectivePolicy.bPreserveNodeProgress
			&& !EffectivePolicy.bCanResume;
		if (bShouldResetProgress)
		{
			FGameplayTag ResetStartNodeID;
			if (const UDialogueParticipantComponent* ActiveParticipant = ActiveParticipantComponent.Get();
				IsValid(ActiveParticipant) && ActiveParticipant->DefaultStartNodeID.IsValid())
			{
				ResetStartNodeID = ActiveParticipant->DefaultStartNodeID;
			}
			else if (const TObjectPtr<UDialogueDefinition>* DefinitionPtr = LoadedDialogueDefinitions.Find(ActiveSession.DialogueID);
				DefinitionPtr && IsValid(DefinitionPtr->Get()))
			{
				ResetStartNodeID = DefinitionPtr->Get()->StartNodeID;
			}
			State.CurrentNodeID = ResetStartNodeID;
		}
		else if (ActiveSession.CurrentNodeID.IsValid())
		{
			State.CurrentNodeID = ActiveSession.CurrentNodeID;
		}
	}

	ClearConversationRangeTimer();
	UnbindConversationLifecycleDelegates();

	ActiveSession.InterruptReason = Reason;
	ActiveSession.bIsActive = false;
	bConversationOpen = false;

	OnConversationEnded.Broadcast(Reason);

	// 若 OnConversationEnded 监听方未重入开启新对话，清理本次会话的弱引用上下文。
	if (!IsConversationActive())
	{
		ActiveParticipantComponent.Reset();
		ActiveInstigatorActor.Reset();
		ActiveConversationWorld.Reset();
		bHasBoundConversationParticipants = false;
	}

	return true;
}

bool UDialogueQuestSubsystem::RequestInterruptConversation(EInterruptReason Reason)
{
	if (!IsConversationActive())
	{
		return false;
	}

	const FInterruptPolicy Policy = ResolveEffectiveInterruptPolicy();
	bool bAllowed = true;
	switch (Reason)
	{
	case EInterruptReason::LeaveRange:
		bAllowed = Policy.bAllowLeaveRangeInterrupt;
		break;
	case EInterruptReason::OpenMenu:
		bAllowed = Policy.bAllowMenuInterrupt;
		break;
	case EInterruptReason::Death:
		bAllowed = Policy.bAllowDeathInterrupt;
		break;
	case EInterruptReason::MapChange:
		bAllowed = Policy.bAllowMapChangeInterrupt;
		break;
	case EInterruptReason::CombatStart:
		bAllowed = Policy.bAllowCombatInterrupt;
		break;
	case EInterruptReason::HigherPriorityCutscene:
	case EInterruptReason::NormalEnd:
	case EInterruptReason::ForcedBySystem:
	default:
		bAllowed = true;
		break;
	}

	if (!bAllowed)
	{
		UE_LOG(LogEscapeDialogue, Log,
			TEXT("RequestInterruptConversation 被策略拦截：Reason=%d，DialogueID=%s，NodeID=%s。"),
			static_cast<int32>(Reason),
			*ActiveSession.DialogueID.ToString(),
			*ActiveSession.CurrentNodeID.ToString());
		return false;
	}

	return EndConversation(Reason);
}

bool UDialogueQuestSubsystem::AdvanceOrCloseConversation()
{
	if (!IsConversationActive())
	{
		return false;
	}

	const TArray<FDialogueOption> AvailableOptions = GetAvailableOptions();
	if (!AvailableOptions.IsEmpty())
	{
		return false;
	}

	return EndConversation(EInterruptReason::NormalEnd);
}

bool UDialogueQuestSubsystem::SkipConversation()
{
	if (!IsConversationActive())
	{
		return false;
	}

	if (ActiveParticipantComponent.IsValid() && !ActiveParticipantComponent->bCanSkip)
	{
		UE_LOG(LogEscapeDialogue, Log, TEXT("SkipConversation 被拒绝：当前参与者配置为不可跳过。"));
		return false;
	}

	if (const FDialogueNode* CurrentNode = FindCurrentNode(); CurrentNode && !CurrentNode->bAllowSkip)
	{
		UE_LOG(LogEscapeDialogue, Log, TEXT("SkipConversation 被拒绝：当前节点配置为不可跳过。NodeID=%s。"),
			*CurrentNode->NodeID.ToString());
		return false;
	}

	return EndConversation(EInterruptReason::NormalEnd);
}

bool UDialogueQuestSubsystem::IsConversationActive() const
{
	return bConversationOpen && ActiveSession.bIsActive;
}

FDialogueNode UDialogueQuestSubsystem::GetCurrentNode() const
{
	if (!IsConversationActive())
	{
		UE_LOG(LogEscapeDialogue, Warning, TEXT("GetCurrentNode 失败：当前没有激活的对话。"));
		return FDialogueNode();
	}

	const FDialogueNode* FoundNode = FindCurrentNode();
	if (!FoundNode)
	{
		UE_LOG(LogEscapeDialogue, Warning,
			TEXT("GetCurrentNode 失败：未找到对应对话节点。DialogueID=%s，NodeID=%s。"),
			*ActiveSession.DialogueID.ToString(),
			*ActiveSession.CurrentNodeID.ToString());
		return FDialogueNode();
	}

	return *FoundNode;
}

TArray<FDialogueOption> UDialogueQuestSubsystem::GetAvailableOptions() const
{
	if (!IsConversationActive())
	{
		UE_LOG(LogEscapeDialogue, Warning, TEXT("GetAvailableOptions 失败：当前没有激活的对话。"));
		return TArray<FDialogueOption>();
	}

	const FDialogueNode* CurrentNode = FindCurrentNode();
	if (!CurrentNode || !CurrentNode->NodeID.IsValid())
	{
		UE_LOG(LogEscapeDialogue, Warning, TEXT("GetAvailableOptions 失败：当前节点无效。"));
		return TArray<FDialogueOption>();
	}

	TArray<FDialogueOption> AvailableOptions;
	AvailableOptions.Reserve(CurrentNode->Options.Num());

	for (const FDialogueOption& Option : CurrentNode->Options)
	{
		bool bAllConditionsPassed = true;
		for (const FDialogueCondition& Condition : Option.Conditions)
		{
			if (!EvaluateCondition(Condition))
			{
				bAllConditionsPassed = false;
				break;
			}
		}

		if (bAllConditionsPassed)
		{
			AvailableOptions.Add(Option);
		}
	}

	// 按 SortOrder 升序稳定排序，相同权重保持策划配置顺序。
	Algo::StableSort(AvailableOptions, [](const FDialogueOption& Left, const FDialogueOption& Right)
	{
		return Left.SortOrder < Right.SortOrder;
	});

	return AvailableOptions;
}

TArray<FDialogueOptionDisplayData> UDialogueQuestSubsystem::GetDisplayOptions() const
{
	if (!IsConversationActive())
	{
		return TArray<FDialogueOptionDisplayData>();
	}

	const FDialogueNode* CurrentNode = FindCurrentNode();
	if (!CurrentNode || !CurrentNode->NodeID.IsValid())
	{
		return TArray<FDialogueOptionDisplayData>();
	}

	TArray<FDialogueOptionDisplayData> DisplayOptions;
	DisplayOptions.Reserve(CurrentNode->Options.Num());

	for (const FDialogueOption& Option : CurrentNode->Options)
	{
		bool bAllConditionsPassed = true;
		FText FirstFailureHint;
		for (const FDialogueCondition& Condition : Option.Conditions)
		{
			if (!EvaluateCondition(Condition))
			{
				bAllConditionsPassed = false;
				if (FirstFailureHint.IsEmpty() && !Condition.FailureHint.IsEmpty())
				{
					FirstFailureHint = Condition.FailureHint;
				}
				break;
			}
		}

		if (bAllConditionsPassed || !Option.bHideWhenUnavailable)
		{
			FDialogueOptionDisplayData Entry;
			Entry.Option = Option;
			Entry.bIsAvailable = bAllConditionsPassed;
			Entry.UnavailableHint = bAllConditionsPassed
				? FText::GetEmpty()
				: (!FirstFailureHint.IsEmpty() ? FirstFailureHint : FText::FromString(TEXT("条件未满足")));
			DisplayOptions.Add(MoveTemp(Entry));
		}
	}

	Algo::StableSort(DisplayOptions, [](const FDialogueOptionDisplayData& Left, const FDialogueOptionDisplayData& Right)
	{
		return Left.Option.SortOrder < Right.Option.SortOrder;
	});

	return DisplayOptions;
}

FText UDialogueQuestSubsystem::ResolveSpeakerDisplayName(const FGameplayTag& SpeakerID) const
{
	const UDialogueParticipantComponent* Participant = ActiveParticipantComponent.Get();
	if (IsValid(Participant)
		&& (!SpeakerID.IsValid() || Participant->ParticipantID == SpeakerID)
		&& !Participant->DisplayName.IsEmpty())
	{
		return Participant->DisplayName;
	}

	if (!SpeakerID.IsValid())
	{
		return FText::FromString(TEXT("旁白"));
	}

	const FString TagStr = SpeakerID.ToString();
	if (TagStr.EndsWith(TEXT(".Player"), ESearchCase::IgnoreCase) || TagStr.Equals(TEXT("Player"), ESearchCase::IgnoreCase))
	{
		return FText::FromString(TEXT("我"));
	}
	if (TagStr.Contains(TEXT("Narrator"), ESearchCase::IgnoreCase))
	{
		return FText::FromString(TEXT("旁白"));
	}

	int32 LastDotIndex = INDEX_NONE;
	if (TagStr.FindLastChar(TEXT('.'), LastDotIndex) && LastDotIndex + 1 < TagStr.Len())
	{
		return FText::FromString(TagStr.Mid(LastDotIndex + 1));
	}
	return FText::FromString(TagStr);
}

FInterruptPolicy UDialogueQuestSubsystem::ResolveEffectiveInterruptPolicy() const
{
	const FInterruptPolicy DefaultPolicy;
	if (!IsConversationActive() || !ActiveSession.DialogueID.IsValid())
	{
		return DefaultPolicy;
	}

	const TObjectPtr<UDialogueDefinition>* DefinitionPtr = LoadedDialogueDefinitions.Find(ActiveSession.DialogueID);
	const UDialogueDefinition* Definition = DefinitionPtr ? DefinitionPtr->Get() : nullptr;
	if (!IsValid(Definition))
	{
		return DefaultPolicy;
	}

	if (const FDialogueNode* CurrentNode = FindCurrentNode())
	{
		if (CurrentNode->InterruptPolicy != DefaultPolicy)
		{
			return CurrentNode->InterruptPolicy;
		}
	}

	return Definition->DefaultInterruptPolicy;
}

bool UDialogueQuestSubsystem::EvaluateCondition(const FDialogueCondition& Condition) const
{
	bool bResult = false;

	switch (Condition.ConditionType)
	{
	case EDialogueConditionType::GlobalFlagIs:
		{
			if (!Condition.FlagID.IsValid())
			{
				bResult = false;
				break;
			}

			const FGlobalFlagState* FlagState = GlobalFlagMap.Find(Condition.FlagID);
			if (Condition.ComparisonMode == EConditionCompareMode::Exists)
			{
				bResult = (FlagState != nullptr);
			}
			else
			{
				// Map 中缺失键视为默认 false，再按 ComparisonMode 与期望布尔值比较。
				const bool bActualValue = FlagState ? FlagState->bValue : false;
				bResult = CompareConditionIntValue(
					static_cast<int32>(bActualValue),
					static_cast<int32>(Condition.ExpectedBoolValue),
					Condition.ComparisonMode);
			}
			break;
		}

	case EDialogueConditionType::DialogueNodeSeen:
		{
			if (!Condition.ExpectedTagValue.IsValid())
			{
				bResult = false;
				break;
			}

			bool bHasSeenNode = false;
			if (ActiveSession.DialogueID.IsValid())
			{
				if (const FDialogueRuntimeState* ActiveDialogueState = DialogueRuntimeMap.Find(ActiveSession.DialogueID))
				{
					bHasSeenNode = ActiveDialogueState->SeenNodeIDs.Contains(Condition.ExpectedTagValue);
				}
			}

			// 当前会话未命中时跨 DialogueRuntimeMap 扫描，使跨对话节点条件在会话内外均可用。
			if (!bHasSeenNode)
			{
				for (const TPair<FGameplayTag, FDialogueRuntimeState>& Pair : DialogueRuntimeMap)
				{
					if (Pair.Value.SeenNodeIDs.Contains(Condition.ExpectedTagValue))
					{
						bHasSeenNode = true;
						break;
					}
				}
			}

			if (Condition.ComparisonMode == EConditionCompareMode::Exists
				|| Condition.ComparisonMode == EConditionCompareMode::Contains)
			{
				bResult = bHasSeenNode;
			}
			else
			{
				bResult = CompareConditionIntValue(
					static_cast<int32>(bHasSeenNode),
					static_cast<int32>(Condition.ExpectedBoolValue),
					Condition.ComparisonMode);
			}
			break;
		}

	case EDialogueConditionType::QuestStateIs:
		{
			if (!Condition.QuestID.IsValid())
			{
				bResult = false;
				break;
			}

			const FQuestRuntimeState* QuestState = QuestRuntimeMap.Find(Condition.QuestID);
			if (Condition.ComparisonMode == EConditionCompareMode::Exists)
			{
				bResult = (QuestState != nullptr);
			}
			else
			{
				// 尚未在 QuestRuntimeMap 登记的任务，其有效状态按语义视作 EQuestState::NotStarted。
				const EQuestState EffectiveState = QuestState ? QuestState->QuestState : EQuestState::NotStarted;
				bResult = CompareConditionIntValue(
					static_cast<int32>(EffectiveState),
					static_cast<int32>(Condition.ExpectedQuestState),
					Condition.ComparisonMode);
			}
			break;
		}

	case EDialogueConditionType::ObjectiveCompleted:
		{
			if (!Condition.QuestID.IsValid() || !Condition.ObjectiveID.IsValid())
			{
				bResult = false;
				break;
			}

			const FQuestRuntimeState* QuestState = QuestRuntimeMap.Find(Condition.QuestID);
			const FObjectiveRuntimeState* ObjectiveState = QuestState
				? QuestState->ObjectiveStates.Find(Condition.ObjectiveID)
				: nullptr;
			const bool bCompleted = ObjectiveState ? ObjectiveState->bCompleted : false;

			if (Condition.ComparisonMode == EConditionCompareMode::Exists)
			{
				bResult = bCompleted;
			}
			else
			{
				bResult = CompareConditionIntValue(
					static_cast<int32>(bCompleted),
					static_cast<int32>(Condition.ExpectedBoolValue),
					Condition.ComparisonMode);
			}
			break;
		}

	case EDialogueConditionType::HasItem:
		{
			if (!Condition.ItemID.IsValid())
			{
				bResult = false;
				break;
			}

			AActor* Instigator = ActiveInstigatorActor.Get();
			UInventoryComponent* Inventory = IsValid(Instigator)
				? Instigator->FindComponentByClass<UInventoryComponent>()
				: nullptr;
			const int32 ActualCount = IsValid(Inventory)
				? Inventory->GetTotalCountOfItem(Condition.ItemID.GetTagName())
				: 0;
			const int32 ExpectedCount = (Condition.RequiredCount > 0)
				? Condition.RequiredCount
				: Condition.ExpectedIntValue;

			if (Condition.ComparisonMode == EConditionCompareMode::Exists
				|| Condition.ComparisonMode == EConditionCompareMode::Contains)
			{
				bResult = ActualCount > 0;
			}
			else
			{
				bResult = CompareConditionIntValue(ActualCount, ExpectedCount, Condition.ComparisonMode);
			}
			break;
		}

	case EDialogueConditionType::PuzzleSolved:
	case EDialogueConditionType::BossStateIs:
		UE_LOG(LogEscapeDialogue, Warning,
			TEXT("EvaluateCondition 跳过：条件类型 %d 尚未接入对应世界/首领运行时系统。"),
			static_cast<int32>(Condition.ConditionType));
		bResult = false;
		break;

	default:
		UE_LOG(LogEscapeDialogue, Warning, TEXT("EvaluateCondition 不支持的条件类型：ConditionType=%d。"),
			static_cast<int32>(Condition.ConditionType));
		bResult = false;
		break;
	}

	return Condition.bInvert ? !bResult : bResult;
}

void UDialogueQuestSubsystem::ApplyEffect(const FDialogueEffect& Effect)
{
	switch (Effect.EffectType)
	{
	case EDialogueEffectType::SetGlobalFlag:
		{
			if (!Effect.FlagID.IsValid())
			{
				UE_LOG(LogEscapeDialogue, Warning, TEXT("ApplyEffect SetGlobalFlag 跳过：FlagID 无效。"));
				return;
			}

			FGlobalFlagState& FlagState = GlobalFlagMap.FindOrAdd(Effect.FlagID);
			FlagState.FlagID = Effect.FlagID;
			FlagState.bValue = Effect.BoolValue;
			FlagState.NumericValue = Effect.Count;
			if (!Effect.TextValue.IsEmpty())
			{
				FlagState.TextValue = Effect.TextValue;
			}
			FlagState.LastChangedTimeSeconds = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0f;
			break;
		}

	case EDialogueEffectType::CloseDialogue:
		{
			if (!IsConversationActive())
			{
				UE_LOG(LogEscapeDialogue, Warning, TEXT("ApplyEffect CloseDialogue 跳过：当前没有激活的对话。"));
				return;
			}

			EndConversation(EInterruptReason::NormalEnd);
			break;
		}

	case EDialogueEffectType::StartQuest:
		{
			UE_LOG(LogEscapeDialogue, Log, TEXT("[QuestHUD] StartQuest Effect：QuestID=%s，Definition=%s。"),
				*Effect.QuestID.ToString(),
				*Effect.QuestDefinition.ToSoftObjectPath().ToString());
			if (!Effect.QuestID.IsValid())
			{
				UE_LOG(LogEscapeDialogue, Warning, TEXT("ApplyEffect StartQuest 跳过：QuestID 无效。"));
				return;
			}

			UQuestDefinition* ResolvedDefinition = nullptr;
			if (!Effect.QuestDefinition.IsNull())
			{
				UQuestDefinition* LoadedDefinition = Effect.QuestDefinition.LoadSynchronous();
				if (!IsValid(LoadedDefinition))
				{
					UE_LOG(LogEscapeDialogue, Warning, TEXT("ApplyEffect StartQuest 跳过：QuestDefinition 加载失败。QuestID=%s。"),
						*Effect.QuestID.ToString());
					return;
				}

				if (LoadedDefinition->QuestID != Effect.QuestID)
				{
					UE_LOG(LogEscapeDialogue, Warning,
						TEXT("ApplyEffect StartQuest 跳过：QuestDefinition 的 QuestID(%s) 与 Effect.QuestID(%s) 不匹配。"),
						*LoadedDefinition->QuestID.ToString(),
						*Effect.QuestID.ToString());
					return;
				}

				LoadedQuestDefinitions.Add(Effect.QuestID, LoadedDefinition);
				ResolvedDefinition = LoadedDefinition;
			}
			else if (const TObjectPtr<UQuestDefinition>* CachedDefPtr = LoadedQuestDefinitions.Find(Effect.QuestID);
				CachedDefPtr && IsValid(CachedDefPtr->Get()))
			{
				ResolvedDefinition = CachedDefPtr->Get();
			}

			FQuestRuntimeState& RuntimeState = QuestRuntimeMap.FindOrAdd(Effect.QuestID);
			if (RuntimeState.QuestState == EQuestState::NotStarted)
			{
				RuntimeState.QuestID = Effect.QuestID;
				RuntimeState.QuestState = EQuestState::Active;
				RuntimeState.StartedTimeSeconds = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0f;
				RuntimeState.LastUpdateReason = Effect.TextValue;
				if (IsValid(ResolvedDefinition))
				{
					RuntimeState.QuestGiverNPC_ID = ResolvedDefinition->QuestGiverNPC_ID.IsValid()
						? ResolvedDefinition->QuestGiverNPC_ID
						: ActiveSession.NPC_ID;
					RuntimeState.TurnInNPC_ID = ResolvedDefinition->TurnInNPC_ID;
				}
				else if (ActiveSession.NPC_ID.IsValid())
				{
					RuntimeState.QuestGiverNPC_ID = ActiveSession.NPC_ID;
				}

				if (OnQuestRuntimeChanged.IsBound())
				{
					OnQuestRuntimeChanged.Broadcast(Effect.QuestID);
				}

				// 仅在解析到有效任务定义且尚未追踪任何任务时，通过 SetTrackedQuest 自动追踪，避免把缺失定义的 QuestID 裸写入追踪槽。
				if (IsValid(ResolvedDefinition) && !TrackedGameplayTag.IsValid())
				{
					SetTrackedQuest(Effect.QuestID);
				}

				UE_LOG(LogEscapeDialogue, Log,
					TEXT("[QuestHUD] StartQuest 成功：QuestID=%s，State=Active，HasDefinition=%s，TrackedQuest=%s。"),
					*Effect.QuestID.ToString(),
					IsValid(ResolvedDefinition) ? TEXT("true") : TEXT("false"),
					*TrackedGameplayTag.ToString());
			}
			break;
		}

	case EDialogueEffectType::SetQuestState:
		{
			if (!Effect.QuestID.IsValid())
			{
				UE_LOG(LogEscapeDialogue, Warning, TEXT("ApplyEffect SetQuestState 跳过：QuestID 无效。"));
				return;
			}

			if (!Effect.QuestDefinition.IsNull())
			{
				if (UQuestDefinition* LoadedDefinition = Effect.QuestDefinition.LoadSynchronous();
					IsValid(LoadedDefinition) && LoadedDefinition->QuestID == Effect.QuestID)
				{
					LoadedQuestDefinitions.Add(Effect.QuestID, LoadedDefinition);
				}
			}

			FQuestRuntimeState& RuntimeState = QuestRuntimeMap.FindOrAdd(Effect.QuestID);
			const EQuestState OldQuestState = RuntimeState.QuestState;
			RuntimeState.QuestID = Effect.QuestID;
			RuntimeState.QuestState = Effect.TargetQuestState;
			RuntimeState.LastUpdateReason = Effect.TextValue;
			if (Effect.TargetQuestState == EQuestState::RewardClaimed)
			{
				RuntimeState.bRewardClaimed = true;
			}

			// 任意任务进入终态时自动清理失效追踪任务并通知 HUD。
			ClearTrackedQuestIfTerminal(Effect.QuestID, RuntimeState.QuestState);

			if (OldQuestState != RuntimeState.QuestState && OnQuestRuntimeChanged.IsBound())
			{
				OnQuestRuntimeChanged.Broadcast(Effect.QuestID);
			}
			break;
		}

	case EDialogueEffectType::AddObjectiveProgress:
		{
			if (!Effect.QuestID.IsValid())
			{
				UE_LOG(LogEscapeDialogue, Warning, TEXT("ApplyEffect AddObjectiveProgress 跳过：QuestID 无效。"));
				return;
			}

			if (!Effect.ObjectiveID.IsValid())
			{
				UE_LOG(LogEscapeDialogue, Warning, TEXT("ApplyEffect AddObjectiveProgress 跳过：ObjectiveID 无效。"));
				return;
			}

			if (Effect.Count <= 0)
			{
				UE_LOG(LogEscapeDialogue, Warning, TEXT("ApplyEffect AddObjectiveProgress 跳过：Effect.Count <= 0。"));
				return;
			}

			// 1. 只读取已有任务，不能 FindOrAdd 凭空创建。
			FQuestRuntimeState* QuestState = QuestRuntimeMap.Find(Effect.QuestID);
			if (!QuestState)
			{
				UE_LOG(LogEscapeDialogue, Warning, TEXT("ApplyEffect AddObjectiveProgress 跳过：QuestState 不存在。QuestID=%s。"),
					*Effect.QuestID.ToString());
				return;
			}

			if (QuestState->QuestState != EQuestState::Active)
			{
				UE_LOG(LogEscapeDialogue, Warning, TEXT("ApplyEffect AddObjectiveProgress 跳过：任务未处于 Active 状态。QuestID=%s。"),
					*Effect.QuestID.ToString());
				return;
			}

			// 2. 读取已加载的静态任务定义。
			const TObjectPtr<UQuestDefinition>* QuestDefinitionPtr = LoadedQuestDefinitions.Find(Effect.QuestID);
			UQuestDefinition* QuestDefinition = QuestDefinitionPtr ? QuestDefinitionPtr->Get() : nullptr;
			if (!IsValid(QuestDefinition))
			{
				UE_LOG(LogEscapeDialogue, Warning, TEXT("ApplyEffect AddObjectiveProgress 跳过：QuestDefinition 未加载。QuestID=%s。"),
					*Effect.QuestID.ToString());
				return;
			}

			const FQuestObjectiveDefinition* ObjectiveDefinition = QuestDefinition->Objectives.FindByPredicate(
				[&Effect](const FQuestObjectiveDefinition& Definition)
				{
					return Definition.ObjectiveID == Effect.ObjectiveID;
				});
			if (!ObjectiveDefinition)
			{
				UE_LOG(LogEscapeDialogue, Warning,
					TEXT("ApplyEffect AddObjectiveProgress 跳过：任务定义中不存在 ObjectiveID=%s。"),
					*Effect.ObjectiveID.ToString());
				return;
			}

			if (ObjectiveDefinition->RequiredCount <= 0)
			{
				UE_LOG(LogEscapeDialogue, Warning,
					TEXT("ApplyEffect AddObjectiveProgress 跳过：目标所需数量非法（RequiredCount=%d）。"),
					ObjectiveDefinition->RequiredCount);
				return;
			}

			FObjectiveRuntimeState& ObjectiveRuntimeState = QuestState->ObjectiveStates.FindOrAdd(Effect.ObjectiveID);
			const int32 OldCurrentCount = ObjectiveRuntimeState.CurrentCount;
			const EQuestState OldQuestState = QuestState->QuestState;

			ObjectiveRuntimeState.ObjectiveID = Effect.ObjectiveID;
			ObjectiveRuntimeState.TargetCount = ObjectiveDefinition->RequiredCount;
			ObjectiveRuntimeState.CurrentCount = FMath::Min(
				ObjectiveRuntimeState.CurrentCount + Effect.Count,
				ObjectiveRuntimeState.TargetCount);
			ObjectiveRuntimeState.bCompleted = ObjectiveRuntimeState.CurrentCount >= ObjectiveRuntimeState.TargetCount;
			ObjectiveRuntimeState.LastProgressTimeSeconds = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0f;

			bool bAllRequiredObjectivesCompleted = true;
			for (const FQuestObjectiveDefinition& Definition : QuestDefinition->Objectives)
			{
				if (Definition.bOptional)
				{
					continue;
				}

				const FObjectiveRuntimeState* RequiredObjectiveState = QuestState->ObjectiveStates.Find(Definition.ObjectiveID);
				if (!RequiredObjectiveState || !RequiredObjectiveState->bCompleted)
				{
					bAllRequiredObjectivesCompleted = false;
					break;
				}
			}

			if (bAllRequiredObjectivesCompleted)
			{
				if (QuestDefinition->bAutoComplete)
				{
					QuestState->QuestState = EQuestState::Completed;
					ClearTrackedQuestIfTerminal(Effect.QuestID, QuestState->QuestState);
				}
				else
				{
					QuestState->QuestState = EQuestState::ReadyToTurnIn;
				}
			}

			const bool bQuestStateChanged = QuestState->QuestState != OldQuestState;
			const bool bProgressChanged = OldCurrentCount != ObjectiveRuntimeState.CurrentCount;
			if ((bQuestStateChanged || bProgressChanged) && OnQuestRuntimeChanged.IsBound())
			{
				OnQuestRuntimeChanged.Broadcast(Effect.QuestID);
			}
			break;
		}

	case EDialogueEffectType::GiveItem:
		{
			if (!Effect.ItemID.IsValid() || Effect.Count <= 0)
			{
				UE_LOG(LogEscapeDialogue, Warning,
					TEXT("ApplyEffect GiveItem 跳过：ItemID 无效或 Count <= 0。ItemID=%s，Count=%d。"),
					*Effect.ItemID.ToString(),
					Effect.Count);
				return;
			}

			AActor* Instigator = ActiveInstigatorActor.Get();
			UInventoryComponent* Inventory = IsValid(Instigator)
				? Instigator->FindComponentByClass<UInventoryComponent>()
				: nullptr;
			if (!IsValid(Inventory))
			{
				UE_LOG(LogEscapeDialogue, Warning,
					TEXT("ApplyEffect GiveItem 跳过：当前发起者缺少 UInventoryComponent。ItemID=%s。"),
					*Effect.ItemID.ToString());
				return;
			}

			FItemData ItemData;
			ItemData.ItemType = EItemType::QuestItem;
			ItemData.ID = Effect.ItemID.GetTagName();
			ItemData.ItemText.Name = Effect.TextValue.IsEmpty()
				? FText::FromName(ItemData.ID)
				: Effect.TextValue;
			ItemData.DefaultCount = 1;
			Inventory->AddItem(ItemData, Effect.Count);
			break;
		}

	case EDialogueEffectType::RemoveItem:
		{
			if (!Effect.ItemID.IsValid() || Effect.Count <= 0)
			{
				UE_LOG(LogEscapeDialogue, Warning,
					TEXT("ApplyEffect RemoveItem 跳过：ItemID 无效或 Count <= 0。ItemID=%s，Count=%d。"),
					*Effect.ItemID.ToString(),
					Effect.Count);
				return;
			}

			AActor* Instigator = ActiveInstigatorActor.Get();
			UInventoryComponent* Inventory = IsValid(Instigator)
				? Instigator->FindComponentByClass<UInventoryComponent>()
				: nullptr;
			if (!IsValid(Inventory))
			{
				UE_LOG(LogEscapeDialogue, Warning,
					TEXT("ApplyEffect RemoveItem 跳过：当前发起者缺少 UInventoryComponent。ItemID=%s。"),
					*Effect.ItemID.ToString());
				return;
			}

			FItemData ItemQuery;
			ItemQuery.ItemType = EItemType::QuestItem;
			ItemQuery.ID = Effect.ItemID.GetTagName();
			Inventory->RemoveItem(ItemQuery, Effect.Count);
			break;
		}

	case EDialogueEffectType::SaveGame:
		{
			if (SaveSlotName.IsEmpty())
			{
				UE_LOG(LogEscapeDialogue, Warning, TEXT("ApplyEffect SaveGame 跳过：SaveSlotName 为空。"));
				return;
			}

			SaveStateToSlot(SaveSlotName, UserIndex);
			break;
		}

	case EDialogueEffectType::GrantReward:
		UE_LOG(LogEscapeDialogue, Warning,
			TEXT("ApplyEffect GrantReward 跳过：奖励结算子系统尚未接入。QuestID=%s，ItemID=%s。"),
			*Effect.QuestID.ToString(),
			*Effect.ItemID.ToString());
		return;

	case EDialogueEffectType::StartBossEncounter:
		UE_LOG(LogEscapeDialogue, Warning,
			TEXT("ApplyEffect StartBossEncounter 跳过：遭遇战导演桥接尚未接入。EncounterID=%s。"),
			*Effect.EncounterID.ToString());
		return;

	case EDialogueEffectType::BroadcastWorldEvent:
		UE_LOG(LogEscapeDialogue, Warning,
			TEXT("ApplyEffect BroadcastWorldEvent 跳过：世界事件总线尚未接入。FlagID=%s。"),
			*Effect.FlagID.ToString());
		return;

	default:
		UE_LOG(LogEscapeDialogue, Warning, TEXT("ApplyEffect 不支持的效果类型：EffectType=%d。"),
			static_cast<int32>(Effect.EffectType));
		return;
	}

	if (Effect.bCommitSaveImmediately && bAutoSaveEnabled && Effect.EffectType != EDialogueEffectType::SaveGame && !SaveSlotName.IsEmpty())
	{
		SaveStateToSlot(SaveSlotName, UserIndex);
	}
}

UDialogueParticipantComponent* UDialogueQuestSubsystem::GetActiveParticipantComponent() const
{
	return ActiveParticipantComponent.Get();
}

bool UDialogueQuestSubsystem::BuildQuestDisplayData(const FGameplayTag& QuestID, FQuestDisplayData& OutDisplayData) const
{
	OutDisplayData = FQuestDisplayData();

	const FQuestRuntimeState* QuestState = QuestRuntimeMap.Find(QuestID);
	if (!QuestState)
	{
		UE_LOG(LogEscapeDialogue, Warning,
			TEXT("[QuestHUD] 构造任务显示快照失败：QuestID=%s，QuestRuntimeMap 中不存在运行时状态。"),
			*QuestID.ToString());
		return false;
	}

	const TObjectPtr<UQuestDefinition>* FoundQuestDefinition = LoadedQuestDefinitions.Find(QuestID);
	if (!FoundQuestDefinition || !IsValid(FoundQuestDefinition->Get()))
	{
		UE_LOG(LogEscapeDialogue, Warning,
			TEXT("[QuestHUD] 构造任务显示快照失败：QuestID=%s，QuestDefinition 未加载，LoadedQuestDefinitionsContains=%s。"),
			*QuestID.ToString(),
			LoadedQuestDefinitions.Contains(QuestID) ? TEXT("true") : TEXT("false"));
		return false;
	}

	UQuestDefinition* QuestDefinition = FoundQuestDefinition->Get();

	OutDisplayData.QuestState = QuestState->QuestState;
	OutDisplayData.QuestTitle = QuestDefinition->QuestTitle;
	OutDisplayData.QuestDisplayDescription = QuestDefinition->QuestDescription;
	OutDisplayData.QuestID = QuestID;
	OutDisplayData.bIsTracked = TrackedGameplayTag.IsValid() && TrackedGameplayTag == QuestID;
	OutDisplayData.RewardSummaries.Reset();
	OutDisplayData.RewardSummaries.Reserve(QuestDefinition->Rewards.Num());
	for (const FQuestRewardDefinition& Reward : QuestDefinition->Rewards)
	{
		if (!Reward.MessageText.IsEmpty())
		{
			OutDisplayData.RewardSummaries.Add(Reward.MessageText);
		}
		else if (Reward.RewardType == ERewardType::Item && Reward.TargetID.IsValid())
		{
			OutDisplayData.RewardSummaries.Add(FText::Format(
				FText::FromString(TEXT("物品 {0} x{1}")),
				FText::FromString(Reward.TargetID.ToString()),
				FText::AsNumber(FMath::Max(1, Reward.Count))));
		}
		else if (Reward.RewardType == ERewardType::Attribute && Reward.TargetID.IsValid())
		{
			OutDisplayData.RewardSummaries.Add(FText::Format(
				FText::FromString(TEXT("属性 {0} {1}")),
				FText::FromString(Reward.TargetID.ToString()),
				FText::AsNumber(Reward.AttributeDelta)));
		}
		else if (Reward.RewardType == ERewardType::Unlock && Reward.UnlockID.IsValid())
		{
			OutDisplayData.RewardSummaries.Add(FText::Format(
				FText::FromString(TEXT("解锁 {0}")),
				FText::FromString(Reward.UnlockID.ToString())));
		}
	}

	OutDisplayData.Objectives.Reset();
	OutDisplayData.Objectives.Reserve(QuestDefinition->Objectives.Num());

	auto ResolveFallbackObjectiveText = [](const FQuestObjectiveDefinition& Def) -> FText
	{
		if (!Def.Description.IsEmpty())
		{
			return Def.Description;
		}
		if (!Def.HintText.IsEmpty())
		{
			return Def.HintText;
		}
		switch (Def.ObjectiveType)
		{
		case EObjectiveType::TalkToNPC:         return FText::FromString(TEXT("与目标角色对话"));
		case EObjectiveType::CollectItem:       return FText::FromString(TEXT("收集目标物品"));
		case EObjectiveType::UseItem:           return FText::FromString(TEXT("使用指定物品"));
		case EObjectiveType::SolvePuzzle:       return FText::FromString(TEXT("解开机关谜题"));
		case EObjectiveType::KillEnemy:         return FText::FromString(TEXT("击败目标敌人"));
		case EObjectiveType::ReachLocation:     return FText::FromString(TEXT("前往目标地点"));
		case EObjectiveType::TriggerWorldEvent: return FText::FromString(TEXT("触发目标事件"));
		default:                                return FText::FromString(TEXT("完成任务目标"));
		}
	};

	for (const FQuestObjectiveDefinition& Definition : QuestDefinition->Objectives)
	{
		FQuestObjectiveDisplayData& QuestObjectiveDisplayData = OutDisplayData.Objectives.Emplace_GetRef();
		QuestObjectiveDisplayData.RequiredCount = Definition.RequiredCount;
		QuestObjectiveDisplayData.ObjectiveDisplayText = ResolveFallbackObjectiveText(Definition);
		QuestObjectiveDisplayData.bOptional = Definition.bOptional;
		QuestObjectiveDisplayData.HintText = Definition.HintText;

		if (const FObjectiveRuntimeState* RuntimeState = QuestState->ObjectiveStates.Find(Definition.ObjectiveID))
		{
			QuestObjectiveDisplayData.CurrentCount = RuntimeState->CurrentCount;
			QuestObjectiveDisplayData.bCompleted = RuntimeState->bCompleted;
		}
	}

	return true;
}

bool UDialogueQuestSubsystem::GetTrackedQuestDisplayData(FQuestDisplayData& OutDisplayData) const
{
	if (!TrackedGameplayTag.IsValid())
	{
		UE_LOG(LogEscapeDialogue, Log, TEXT("[QuestHUD] 查询追踪任务快照：TrackedQuest 无效。"));
		return false;
	}

	const bool bBuilt = BuildQuestDisplayData(TrackedGameplayTag, OutDisplayData);
	UE_LOG(LogEscapeDialogue, Log,
		TEXT("[QuestHUD] 查询追踪任务快照：QuestID=%s，Success=%s，RuntimeState=%s，Definition=%s。"),
		*TrackedGameplayTag.ToString(),
		bBuilt ? TEXT("true") : TEXT("false"),
		QuestRuntimeMap.Contains(TrackedGameplayTag) ? TEXT("loaded") : TEXT("missing"),
		LoadedQuestDefinitions.Contains(TrackedGameplayTag) ? TEXT("loaded") : TEXT("missing"));
	return bBuilt;
}

TArray<FQuestDisplayData> UDialogueQuestSubsystem::GetQuestDisplayDataList() const
{
	TArray<FQuestDisplayData> DisplayDatas;
	DisplayDatas.Reserve(QuestRuntimeMap.Num());
	for (const TPair<FGameplayTag, FQuestRuntimeState>& Entry : QuestRuntimeMap)
	{
		FQuestDisplayData DisplayData;
		if (!BuildQuestDisplayData(Entry.Key, DisplayData))
		{
			UE_LOG(LogEscapeDialogue, Warning, TEXT("构造 %s 的 DisplayData 失败。"), *Entry.Key.ToString());
			continue;
		}
		DisplayDatas.Add(MoveTemp(DisplayData));
	}
	return DisplayDatas;
}

bool UDialogueQuestSubsystem::SetTrackedQuest(FGameplayTag QuestID)
{
	if (!QuestID.IsValid())
	{
		UE_LOG(LogEscapeDialogue, Warning, TEXT("SetTrackedQuest 失败：QuestID 无效。"));
		return false;
	}

	// 追踪操作只能选择已接取任务，不能使用 FindOrAdd 凭空创建运行时状态。
	const FQuestRuntimeState* QuestState = QuestRuntimeMap.Find(QuestID);
	if (!QuestState)
	{
		UE_LOG(LogEscapeDialogue, Warning, TEXT("SetTrackedQuest 失败：任务运行时状态不存在。QuestID=%s。"),
			*QuestID.ToString());
		return false;
	}

	const bool bCanTrack = QuestState->QuestState == EQuestState::Active
		|| QuestState->QuestState == EQuestState::ReadyToTurnIn;
	if (!bCanTrack)
	{
		UE_LOG(LogEscapeDialogue, Warning, TEXT("SetTrackedQuest 失败：任务状态不允许追踪。QuestID=%s，QuestState=%d。"),
			*QuestID.ToString(),
			static_cast<int32>(QuestState->QuestState));
		return false;
	}

	// HUD 必须能组装出完整显示快照，缺少 QuestDefinition 的任务不能成为追踪目标。
	FQuestDisplayData DisplayData;
	if (!BuildQuestDisplayData(QuestID, DisplayData))
	{
		UE_LOG(LogEscapeDialogue, Warning, TEXT("SetTrackedQuest 失败：无法构造任务显示快照。QuestID=%s。"),
			*QuestID.ToString());
		return false;
	}

	// 重复请求属于合法的幂等操作：返回成功，但不重复写字段或广播刷新事件。
	if (TrackedGameplayTag == QuestID)
	{
		UE_LOG(LogEscapeDialogue, Verbose, TEXT("SetTrackedQuest 未发生变化：该任务已经是当前追踪任务。QuestID=%s。"),
			*QuestID.ToString());
		return true;
	}

	const FGameplayTag PreviousTrackedQuestID = TrackedGameplayTag;
	TrackedGameplayTag = QuestID;
	OnTrackedQuestChanged.Broadcast(TrackedGameplayTag);

	UE_LOG(LogEscapeDialogue, Log, TEXT("SetTrackedQuest 成功：PreviousQuestID=%s，NewQuestID=%s。"),
		*PreviousTrackedQuestID.ToString(),
		*TrackedGameplayTag.ToString());
	return true;
}

bool UDialogueQuestSubsystem::ClearTrackedQuest()
{
	if (!TrackedGameplayTag.IsValid())
	{
		return false;
	}

	const FGameplayTag PreviousTrackedQuestID = TrackedGameplayTag;
	TrackedGameplayTag = FGameplayTag();
	OnTrackedQuestChanged.Broadcast(FGameplayTag());

	UE_LOG(LogEscapeDialogue, Log, TEXT("ClearTrackedQuest 成功：PreviousQuestID=%s。"),
		*PreviousTrackedQuestID.ToString());
	return true;
}

void UDialogueQuestSubsystem::WriteStateToSaveGame(UEscapeDialogueSaveGame* OutSaveGame) const
{
	if (!IsValid(OutSaveGame))
	{
		UE_LOG(LogEscapeDialogue, Warning, TEXT("WriteStateToSaveGame 失败：OutSaveGame 无效。"));
		return;
	}

	OutSaveGame->SaveVersion = 1;
	OutSaveGame->SaveTimestamp = FDateTime::UtcNow();
	if (const UWorld* World = GetWorld(); IsValid(World))
	{
		OutSaveGame->LastMapName = FName(*UGameplayStatics::GetCurrentLevelName(World, true));
	}
	else
	{
		OutSaveGame->LastMapName = NAME_None;
	}
	OutSaveGame->TrackedQuestID = TrackedGameplayTag;

	OutSaveGame->SavedDialogueStates.Reset();
	OutSaveGame->SavedDialogueStates.Reserve(DialogueRuntimeMap.Num());
	for (const TPair<FGameplayTag, FDialogueRuntimeState>& Pair : DialogueRuntimeMap)
	{
		const FDialogueRuntimeState& RuntimeState = Pair.Value;
		const FGameplayTag EffectiveDialogueID = RuntimeState.DialogueID.IsValid() ? RuntimeState.DialogueID : Pair.Key;
		if (!EffectiveDialogueID.IsValid())
		{
			continue;
		}

		FDialogueSaveRecord& SaveRecord = OutSaveGame->SavedDialogueStates.Emplace_GetRef();
		SaveRecord.DialogueID = EffectiveDialogueID;
		SaveRecord.CurrentNodeID = RuntimeState.CurrentNodeID;
		SaveRecord.SeenNodeIDs = RuntimeState.SeenNodeIDs.Array();
		SaveRecord.VisitedOptionIDs = RuntimeState.VisitedOptionIDs.Array();
		SaveRecord.bHasSeenDialogue = RuntimeState.bHasSeenDialogue;
		SaveRecord.LastTalkPartnerID = RuntimeState.LastTalkPartnerID;
		for (const FGameplayTag& BranchFlag : RuntimeState.BranchFlags)
		{
			if (BranchFlag.IsValid())
			{
				SaveRecord.BranchFlags.Add(BranchFlag, true);
			}
		}
	}

	OutSaveGame->SavedQuestStates.Reset();
	OutSaveGame->SavedQuestStates.Reserve(QuestRuntimeMap.Num());
	for (const TPair<FGameplayTag, FQuestRuntimeState>& Pair : QuestRuntimeMap)
	{
		const FQuestRuntimeState& RuntimeState = Pair.Value;
		const FGameplayTag EffectiveQuestID = RuntimeState.QuestID.IsValid() ? RuntimeState.QuestID : Pair.Key;
		if (!EffectiveQuestID.IsValid())
		{
			continue;
		}

		FQuestSaveRecord& SaveRecord = OutSaveGame->SavedQuestStates.Emplace_GetRef();
		SaveRecord.QuestID = EffectiveQuestID;
		SaveRecord.QuestState = RuntimeState.QuestState;
		SaveRecord.bRewardClaimed = RuntimeState.bRewardClaimed;
		SaveRecord.QuestGiverNPC_ID = RuntimeState.QuestGiverNPC_ID;
		SaveRecord.TurnInNPC_ID = RuntimeState.TurnInNPC_ID;
		SaveRecord.ObjectiveRecords.Reserve(RuntimeState.ObjectiveStates.Num());

		for (const TPair<FGameplayTag, FObjectiveRuntimeState>& ObjPair : RuntimeState.ObjectiveStates)
		{
			const FObjectiveRuntimeState& ObjectiveState = ObjPair.Value;
			const FGameplayTag EffectiveObjectiveID = ObjectiveState.ObjectiveID.IsValid()
				? ObjectiveState.ObjectiveID
				: ObjPair.Key;
			if (!EffectiveObjectiveID.IsValid())
			{
				continue;
			}

			FObjectiveSaveRecord& ObjRecord = SaveRecord.ObjectiveRecords.Emplace_GetRef();
			ObjRecord.ObjectiveID = EffectiveObjectiveID;
			ObjRecord.CurrentCount = ObjectiveState.CurrentCount;
			ObjRecord.TargetCount = ObjectiveState.TargetCount;
			ObjRecord.bCompleted = ObjectiveState.bCompleted;
			ObjRecord.SourceIDs = ObjectiveState.SourceIDs.Array();
		}
	}

	OutSaveGame->SavedGlobalFlags.Reset();
	OutSaveGame->SavedGlobalFlags.Reserve(GlobalFlagMap.Num());
	for (const TPair<FGameplayTag, FGlobalFlagState>& Pair : GlobalFlagMap)
	{
		const FGlobalFlagState& FlagState = Pair.Value;
		const FGameplayTag EffectiveFlagID = FlagState.FlagID.IsValid() ? FlagState.FlagID : Pair.Key;
		if (!EffectiveFlagID.IsValid())
		{
			continue;
		}

		FGlobalFlagSaveRecord& SaveRecord = OutSaveGame->SavedGlobalFlags.Emplace_GetRef();
		SaveRecord.FlagID = EffectiveFlagID;
		SaveRecord.bValue = FlagState.bValue;
		SaveRecord.NumericValue = FlagState.NumericValue;
		SaveRecord.TextValue = FlagState.TextValue;
	}
}

bool UDialogueQuestSubsystem::ReadStateFromSaveGame(const UEscapeDialogueSaveGame* InSaveGame)
{
	if (!IsValid(InSaveGame))
	{
		UE_LOG(LogEscapeDialogue, Warning, TEXT("ReadStateFromSaveGame 失败：InSaveGame 无效。"));
		return false;
	}

	// 读档前强制关闭进行中的对话会话，避免旧 UI 或对话参与方持有过期状态。
	if (IsConversationActive())
	{
		EndConversation(EInterruptReason::ForcedBySystem);
	}

	DialogueRuntimeMap.Reset();
	for (const FDialogueSaveRecord& Record : InSaveGame->SavedDialogueStates)
	{
		if (!Record.DialogueID.IsValid())
		{
			continue;
		}

		FDialogueRuntimeState& RuntimeState = DialogueRuntimeMap.FindOrAdd(Record.DialogueID);
		RuntimeState.DialogueID = Record.DialogueID;
		RuntimeState.CurrentNodeID = Record.CurrentNodeID;
		RuntimeState.bHasSeenDialogue = Record.bHasSeenDialogue;
		RuntimeState.LastTalkPartnerID = Record.LastTalkPartnerID;
		RuntimeState.SeenNodeIDs.Reserve(Record.SeenNodeIDs.Num());
		for (const FGameplayTag& SeenNodeID : Record.SeenNodeIDs)
		{
			if (SeenNodeID.IsValid())
			{
				RuntimeState.SeenNodeIDs.Add(SeenNodeID);
			}
		}

		RuntimeState.VisitedOptionIDs.Reserve(Record.VisitedOptionIDs.Num());
		for (const FGameplayTag& VisitedOptionID : Record.VisitedOptionIDs)
		{
			if (VisitedOptionID.IsValid())
			{
				RuntimeState.VisitedOptionIDs.Add(VisitedOptionID);
			}
		}

		for (const TPair<FGameplayTag, bool>& BranchPair : Record.BranchFlags)
		{
			if (BranchPair.Key.IsValid() && BranchPair.Value)
			{
				RuntimeState.BranchFlags.Add(BranchPair.Key);
			}
		}
	}

	QuestRuntimeMap.Reset();
	for (const FQuestSaveRecord& Record : InSaveGame->SavedQuestStates)
	{
		if (!Record.QuestID.IsValid())
		{
			continue;
		}

		FQuestRuntimeState& RuntimeState = QuestRuntimeMap.FindOrAdd(Record.QuestID);
		RuntimeState.QuestID = Record.QuestID;
		RuntimeState.QuestState = Record.QuestState;
		RuntimeState.bRewardClaimed = Record.bRewardClaimed;
		RuntimeState.QuestGiverNPC_ID = Record.QuestGiverNPC_ID;
		RuntimeState.TurnInNPC_ID = Record.TurnInNPC_ID;

		for (const FObjectiveSaveRecord& ObjRecord : Record.ObjectiveRecords)
		{
			if (!ObjRecord.ObjectiveID.IsValid())
			{
				continue;
			}

			FObjectiveRuntimeState& ObjectiveState = RuntimeState.ObjectiveStates.FindOrAdd(ObjRecord.ObjectiveID);
			ObjectiveState.ObjectiveID = ObjRecord.ObjectiveID;
			ObjectiveState.CurrentCount = ObjRecord.CurrentCount;
			ObjectiveState.TargetCount = ObjRecord.TargetCount;
			ObjectiveState.bCompleted = ObjRecord.bCompleted;
			ObjectiveState.SourceIDs.Reserve(ObjRecord.SourceIDs.Num());
			for (const FGameplayTag& SourceID : ObjRecord.SourceIDs)
			{
				if (SourceID.IsValid())
				{
					ObjectiveState.SourceIDs.Add(SourceID);
				}
			}
		}
	}

	GlobalFlagMap.Reset();
	for (const FGlobalFlagSaveRecord& Record : InSaveGame->SavedGlobalFlags)
	{
		if (!Record.FlagID.IsValid())
		{
			continue;
		}

		FGlobalFlagState& FlagState = GlobalFlagMap.FindOrAdd(Record.FlagID);
		FlagState.FlagID = Record.FlagID;
		FlagState.bValue = Record.bValue;
		FlagState.NumericValue = Record.NumericValue;
		FlagState.TextValue = Record.TextValue;
	}

	// 校验并恢复追踪任务：仅接受已存在于 QuestRuntimeMap 且处于非终态（Active / ReadyToTurnIn）的任务。
	TrackedGameplayTag = FGameplayTag();
	if (InSaveGame->TrackedQuestID.IsValid())
	{
		if (const FQuestRuntimeState* TrackedState = QuestRuntimeMap.Find(InSaveGame->TrackedQuestID))
		{
			const bool bCanTrack = TrackedState->QuestState == EQuestState::Active
				|| TrackedState->QuestState == EQuestState::ReadyToTurnIn;
			if (bCanTrack)
			{
				TrackedGameplayTag = InSaveGame->TrackedQuestID;
			}
		}
	}

	OnQuestRuntimeChanged.Broadcast(FGameplayTag());
	OnTrackedQuestChanged.Broadcast(TrackedGameplayTag);
	return true;
}

bool UDialogueQuestSubsystem::SaveStateToSlot(const FString& InSlotName, const int32 InUserIndex) const
{
	if (InSlotName.IsEmpty())
	{
		UE_LOG(LogEscapeDialogue, Warning, TEXT("SaveStateToSlot 失败：SlotName 为空。"));
		return false;
	}

	UEscapeDialogueSaveGame* SaveGameObject = Cast<UEscapeDialogueSaveGame>(
		UGameplayStatics::CreateSaveGameObject(UEscapeDialogueSaveGame::StaticClass()));
	if (!IsValid(SaveGameObject))
	{
		UE_LOG(LogEscapeDialogue, Error, TEXT("SaveStateToSlot 失败：无法创建 UEscapeDialogueSaveGame 实例。"));
		return false;
	}

	WriteStateToSaveGame(SaveGameObject);
	const bool bSaved = UGameplayStatics::SaveGameToSlot(SaveGameObject, InSlotName, InUserIndex);
	if (!bSaved)
	{
		UE_LOG(LogEscapeDialogue, Warning, TEXT("SaveStateToSlot 失败：写入槽位 %s（UserIndex=%d）失败。"),
			*InSlotName,
			InUserIndex);
	}
	return bSaved;
}

bool UDialogueQuestSubsystem::LoadStateFromSlot(const FString& InSlotName, const int32 InUserIndex)
{
	if (InSlotName.IsEmpty())
	{
		UE_LOG(LogEscapeDialogue, Warning, TEXT("LoadStateFromSlot 失败：SlotName 为空。"));
		return false;
	}

	if (!UGameplayStatics::DoesSaveGameExist(InSlotName, InUserIndex))
	{
		UE_LOG(LogEscapeDialogue, Warning, TEXT("LoadStateFromSlot 失败：槽位 %s（UserIndex=%d）不存在。"),
			*InSlotName,
			InUserIndex);
		return false;
	}

	UEscapeDialogueSaveGame* LoadedSaveGame = Cast<UEscapeDialogueSaveGame>(
		UGameplayStatics::LoadGameFromSlot(InSlotName, InUserIndex));
	if (!IsValid(LoadedSaveGame))
	{
		UE_LOG(LogEscapeDialogue, Warning, TEXT("LoadStateFromSlot 失败：槽位 %s 反序列化为 UEscapeDialogueSaveGame 失败。"),
			*InSlotName);
		return false;
	}

	CurrentSaveGame = LoadedSaveGame;
	return ReadStateFromSaveGame(LoadedSaveGame);
}

const FDialogueNode* UDialogueQuestSubsystem::FindCurrentNode() const
{
	if (!IsConversationActive() || !ActiveSession.DialogueID.IsValid() || !ActiveSession.CurrentNodeID.IsValid())
	{
		return nullptr;
	}

	const TObjectPtr<UDialogueDefinition>* DialogueDefinitionPtr = LoadedDialogueDefinitions.Find(ActiveSession.DialogueID);
	if (!DialogueDefinitionPtr || !IsValid(DialogueDefinitionPtr->Get()))
	{
		return nullptr;
	}

	return DialogueDefinitionPtr->Get()->Nodes.FindByPredicate(
		[this](const FDialogueNode& Node)
		{
			return Node.NodeID == ActiveSession.CurrentNodeID;
		});
}

void UDialogueQuestSubsystem::EnterDialogueNode(const FGameplayTag& TargetNodeID)
{
	if (!IsConversationActive() || !TargetNodeID.IsValid())
	{
		return;
	}

	ActiveSession.CurrentNodeID = TargetNodeID;
	ActiveSession.InterruptPolicy = ResolveEffectiveInterruptPolicy();

	if (ActiveSession.DialogueID.IsValid())
	{
		FDialogueRuntimeState& State = DialogueRuntimeMap.FindOrAdd(ActiveSession.DialogueID);
		State.DialogueID = ActiveSession.DialogueID;
		State.bHasSeenDialogue = true;
		State.CurrentNodeID = TargetNodeID;
		State.LastTalkPartnerID = ActiveSession.NPC_ID;
		State.SeenNodeIDs.Add(TargetNodeID);
	}

	if (const FDialogueNode* EnteredNode = FindCurrentNode())
	{
		if (!EnteredNode->SpeakerText.IsEmpty())
		{
			FDialogueTranscriptEntry LineEntry;
			LineEntry.SpeakerName = ResolveSpeakerDisplayName(EnteredNode->SpeakerID);
			LineEntry.ContentText = EnteredNode->SpeakerText;
			LineEntry.bIsPlayerChoice = false;
			ActiveSessionTranscript.Add(MoveTemp(LineEntry));
		}

		const TArray<FDialogueEffect> EnterEffects = EnteredNode->OnEnterEffects;
		for (const FDialogueEffect& Effect : EnterEffects)
		{
			ApplyEffect(Effect);
			if (!IsConversationActive())
			{
				return;
			}
		}
	}

	if (IsConversationActive() && ActiveSession.CurrentNodeID == TargetNodeID)
	{
		OnDialogueNodeChanged.Broadcast(TargetNodeID);
	}
}

bool UDialogueQuestSubsystem::IsTerminalQuestState(const EQuestState QuestState)
{
	return QuestState == EQuestState::Completed
		|| QuestState == EQuestState::RewardClaimed
		|| QuestState == EQuestState::Failed;
}

void UDialogueQuestSubsystem::ClearTrackedQuestIfTerminal(const FGameplayTag& QuestID, const EQuestState NewState)
{
	if (IsTerminalQuestState(NewState) && TrackedGameplayTag.IsValid() && TrackedGameplayTag == QuestID)
	{
		TrackedGameplayTag = FGameplayTag();
		OnTrackedQuestChanged.Broadcast(FGameplayTag());
	}
}

void UDialogueQuestSubsystem::HandleWorldBeginTearDown(UWorld* InWorld)
{
	HandleConversationWorldInvalidated(InWorld);
}

void UDialogueQuestSubsystem::HandleWorldCleanup(UWorld* InWorld, bool bSessionEnded, bool bCleanupResources)
{
	HandleConversationWorldInvalidated(InWorld);
}

void UDialogueQuestSubsystem::HandleConversationWorldInvalidated(UWorld* InWorld)
{
	if (!IsConversationActive())
	{
		return;
	}

	const bool bMatchesTrackedWorld = (InWorld != nullptr)
		&& (ActiveConversationWorld.Get(true) == InWorld);
	const bool bParticipantInWorld = (InWorld != nullptr)
		&& ActiveParticipantComponent.IsValid()
		&& (ActiveParticipantComponent->GetWorld() == InWorld);
	const bool bInstigatorInWorld = (InWorld != nullptr)
		&& ActiveInstigatorActor.IsValid()
		&& (ActiveInstigatorActor->GetWorld() == InWorld);
	const bool bBoundParticipantExpired = bHasBoundConversationParticipants
		&& (!ActiveParticipantComponent.IsValid()
			|| !ActiveInstigatorActor.IsValid()
			|| ActiveConversationWorld.IsStale(true));

	if (bMatchesTrackedWorld || bParticipantInWorld || bInstigatorInWorld || bBoundParticipantExpired)
	{
		UE_LOG(LogEscapeDialogue, Log,
			TEXT("检测到活跃对话所属世界卸载或参与方失效，强制以 MapChange 结束对话。World=%s。"),
			*GetNameSafe(InWorld));
		EndConversation(EInterruptReason::MapChange);
	}
}

void UDialogueQuestSubsystem::BindConversationLifecycleDelegates(
	AActor* Instigator,
	UDialogueParticipantComponent* Participant)
{
	UnbindConversationLifecycleDelegates();

	auto BindActorLifecycle = [this](AActor* TargetActor)
	{
		if (!IsValid(TargetActor))
		{
			return;
		}

		const TWeakObjectPtr<AActor> WeakActor(TargetActor);
		if (!BoundLifecycleActors.Contains(WeakActor))
		{
			TargetActor->OnEndPlay.AddUniqueDynamic(this, &UDialogueQuestSubsystem::HandleConversationActorEndPlay);
			TargetActor->OnDestroyed.AddUniqueDynamic(this, &UDialogueQuestSubsystem::HandleConversationActorDestroyed);
			BoundLifecycleActors.Add(WeakActor);
		}

		if (UAbilitySystemComponent* ASC = ResolveActorAbilitySystemComponent(TargetActor))
		{
			for (UAttributeSet* SpawnedSet : ASC->GetSpawnedAttributes())
			{
				if (UEscapeAttributeSet* EscapeAttrSet = Cast<UEscapeAttributeSet>(SpawnedSet))
				{
					const TWeakObjectPtr<UEscapeAttributeSet> WeakAttrSet(EscapeAttrSet);
					if (!BoundLifecycleAttributeSets.Contains(WeakAttrSet))
					{
						EscapeAttrSet->OnDeathRequested.AddUniqueDynamic(
							this,
							&UDialogueQuestSubsystem::HandleConversationActorDeath);
						BoundLifecycleAttributeSets.Add(WeakAttrSet);
					}
					break;
				}
			}
		}
	};

	BindActorLifecycle(Instigator);
	if (IsValid(Participant))
	{
		BindActorLifecycle(Participant->GetOwner());
	}
}

void UDialogueQuestSubsystem::UnbindConversationLifecycleDelegates()
{
	for (const TWeakObjectPtr<AActor>& ActorPtr : BoundLifecycleActors)
	{
		if (AActor* Actor = ActorPtr.Get(true))
		{
			Actor->OnEndPlay.RemoveDynamic(this, &UDialogueQuestSubsystem::HandleConversationActorEndPlay);
			Actor->OnDestroyed.RemoveDynamic(this, &UDialogueQuestSubsystem::HandleConversationActorDestroyed);
		}
	}
	BoundLifecycleActors.Reset();

	for (const TWeakObjectPtr<UEscapeAttributeSet>& AttrSetPtr : BoundLifecycleAttributeSets)
	{
		if (UEscapeAttributeSet* AttrSet = AttrSetPtr.Get(); IsValid(AttrSet))
		{
			AttrSet->OnDeathRequested.RemoveDynamic(this, &UDialogueQuestSubsystem::HandleConversationActorDeath);
		}
	}
	BoundLifecycleAttributeSets.Reset();
}

void UDialogueQuestSubsystem::StartConversationRangeTimer(UDialogueParticipantComponent* Participant)
{
	ClearConversationRangeTimer();

	if (!IsValid(Participant) || Participant->MaxTalkDistance <= 0.0f)
	{
		return;
	}

	UWorld* World = ActiveConversationWorld.Get();
	if (!IsValid(World))
	{
		return;
	}

	World->GetTimerManager().SetTimer(
		ConversationRangeTimerHandle,
		this,
		&UDialogueQuestSubsystem::EvaluateConversationRange,
		0.2f,
		true);
}

void UDialogueQuestSubsystem::ClearConversationRangeTimer()
{
	if (!ConversationRangeTimerHandle.IsValid())
	{
		return;
	}

	UWorld* World = ActiveConversationWorld.Get();
	if (!IsValid(World))
	{
		World = GetWorld();
	}

	if (IsValid(World))
	{
		World->GetTimerManager().ClearTimer(ConversationRangeTimerHandle);
	}
	ConversationRangeTimerHandle.Invalidate();
}

void UDialogueQuestSubsystem::EvaluateConversationRange()
{
	if (!IsConversationActive())
	{
		ClearConversationRangeTimer();
		return;
	}

	const UDialogueParticipantComponent* Participant = ActiveParticipantComponent.Get();
	const AActor* Instigator = ActiveInstigatorActor.Get();
	const AActor* ParticipantOwner = IsValid(Participant) ? Participant->GetOwner() : nullptr;
	if (!IsValid(Participant) || !IsValid(Instigator) || !IsValid(ParticipantOwner))
	{
		EndConversation(EInterruptReason::ForcedBySystem);
		return;
	}

	if (Participant->MaxTalkDistance <= 0.0f)
	{
		return;
	}

	const FInterruptPolicy EffectivePolicy = ResolveEffectiveInterruptPolicy();
	if (!EffectivePolicy.bAllowLeaveRangeInterrupt)
	{
		return;
	}

	const double DistanceSq = FVector::DistSquared(
		Instigator->GetActorLocation(),
		ParticipantOwner->GetActorLocation());
	const double MaxDistanceSq = FMath::Square(static_cast<double>(Participant->MaxTalkDistance));
	if (DistanceSq > MaxDistanceSq)
	{
		UE_LOG(LogEscapeDialogue, Log,
			TEXT("对话双方超出最大对话距离（%.1f > %.1f），自动触发 LeaveRange 中断。"),
			FMath::Sqrt(DistanceSq),
			Participant->MaxTalkDistance);
		EndConversation(EInterruptReason::LeaveRange);
	}
}

void UDialogueQuestSubsystem::HandleConversationActorEndPlay(AActor* Actor, const EEndPlayReason::Type EndPlayReason)
{
	if (!IsConversationActive())
	{
		return;
	}

	const EInterruptReason Reason = (EndPlayReason == EEndPlayReason::LevelTransition
		|| EndPlayReason == EEndPlayReason::EndPlayInEditor
		|| EndPlayReason == EEndPlayReason::Quit)
		? EInterruptReason::MapChange
		: EInterruptReason::ForcedBySystem;

	UE_LOG(LogEscapeDialogue, Log,
		TEXT("对话参与方退出场景，自动结束对话。Actor=%s，EndPlayReason=%d，InterruptReason=%d。"),
		*GetNameSafe(Actor),
		static_cast<int32>(EndPlayReason),
		static_cast<int32>(Reason));

	EndConversation(Reason);
}

void UDialogueQuestSubsystem::HandleConversationActorDestroyed(AActor* DestroyedActor)
{
	if (!IsConversationActive())
	{
		return;
	}

	UE_LOG(LogEscapeDialogue, Log,
		TEXT("对话参与方已销毁，自动以 ForcedBySystem 结束对话。Actor=%s。"),
		*GetNameSafe(DestroyedActor));
	EndConversation(EInterruptReason::ForcedBySystem);
}

void UDialogueQuestSubsystem::HandleConversationActorDeath()
{
	if (!IsConversationActive())
	{
		return;
	}

	UE_LOG(LogEscapeDialogue, Log, TEXT("检测到对话参与方死亡，自动以 Death 结束对话。"));
	EndConversation(EInterruptReason::Death);
}
