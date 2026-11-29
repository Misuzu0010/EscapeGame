// Fill out your copyright notice in the Description page of Project Settings.

#include "Dialogue/DialogueQuestSubsystem.h"

#include "Combat/FSM/CombatActionArbiterComponent.h"
#include "VectorVMRuntime.h"
#include "Dialogue/QuestDefinition.h"
#include "Dialogue/DialogueDefinition.h"
#include "Dialogue/DialogueParticipantComponent.h"

bool UDialogueQuestSubsystem::StartConversation(AActor* Instigator, UDialogueParticipantComponent* Participant)
{
	if (!IsValid(Instigator))
	{
		UE_LOG(LogTemp, Error, TEXT("StartConversation 失败：Instigator 无效。"));
		return false;
	}

	if (!IsValid(Participant))
	{
		UE_LOG(LogTemp, Error, TEXT("StartConversation 失败：Participant 无效。"));
		return false;
	}

	if (!Participant->bCanTalk)
	{
		UE_LOG(LogTemp, Error, TEXT("StartConversation 失败：Participant 当前不允许对话。Owner=%s"), *GetNameSafe(Participant->GetOwner()));
		return false;
	}

	if (const UCombatActionArbiterComponent* Arbiter = Instigator->FindComponentByClass<UCombatActionArbiterComponent>())
	{
		const bool bForcedDialogue = Participant->bForceDialogueBeforeCombat ||
			Participant->TriggerMode == EDialogueTriggerMode::ForcedBeforeCombat ||
			Participant->TriggerMode == EDialogueTriggerMode::BossIntro ||
			Participant->TriggerMode == EDialogueTriggerMode::ScriptedOnly;
		if (Arbiter->IsHardControlledOrDead() || Arbiter->IsInCombatActionState() ||
			(Arbiter->IsInCombat() && !bForcedDialogue))
		{
			UE_LOG(LogTemp, Warning, TEXT("StartConversation 被战斗仲裁拦截：MasterState=%d, InCombat=%s, Owner=%s"),
				static_cast<int32>(Arbiter->GetMasterState()),
				Arbiter->IsInCombat() ? TEXT("true") : TEXT("false"),
				*GetNameSafe(Participant->GetOwner()));
			return false;
		}
	}

	if (bConversationOpen)
	{
		UE_LOG(LogTemp, Error, TEXT("StartConversation 失败：当前已有对话正在进行。"));
		return false;
	}

	if (Participant->DialogueDefinition.IsNull())
	{
		UE_LOG(LogTemp, Error, TEXT("StartConversation 失败：Participant 未配置 DialogueDefinition。Owner=%s"), *GetNameSafe(Participant->GetOwner()));
		return false;
	}

	UDialogueDefinition* DialogueAsset = Participant->DialogueDefinition.LoadSynchronous();
	if (!IsValid(DialogueAsset))
	{
		UE_LOG(LogTemp, Error, TEXT("StartConversation 失败：DialogueDefinition 加载失败。Owner=%s"), *GetNameSafe(Participant->GetOwner()));
		return false;
	}

	const FGameplayTag StartNodeID = Participant->DefaultStartNodeID.IsValid()
		? Participant->DefaultStartNodeID
		: DialogueAsset->StartNodeID;

	if (!StartNodeID.IsValid())
	{
		UE_LOG(LogTemp, Error, TEXT("StartConversation 失败：未配置有效起始节点。DialogueID=%s"), *DialogueAsset->DialogueID.ToString());
		return false;
	}

	LoadedDialogueDefinitions.Add(DialogueAsset->DialogueID, DialogueAsset);

	ActiveSession = FConversationSession();
	ActiveSession.SessionId = FGuid::NewGuid();
	ActiveSession.NPC_ID = Participant->ParticipantID;
	ActiveSession.DialogueID = DialogueAsset->DialogueID;
	ActiveSession.CurrentNodeID = StartNodeID;
	ActiveSession.bIsActive = true;
	ActiveSession.bLockPlayer = Participant->bLockPlayer;
	ActiveSession.bCanSkip = Participant->bCanSkip;
	ActiveSession.InterruptPolicy = Participant->DefaultInterruptPolicy;
	ActiveSession.StartTimeSeconds = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0f;

	bConversationOpen = true;

	FDialogueRuntimeState& State = DialogueRuntimeMap.FindOrAdd(ActiveSession.DialogueID);
	State.DialogueID = ActiveSession.DialogueID;
	State.bHasSeenDialogue = true;
	State.CurrentNodeID = StartNodeID;
	State.LastTalkPartnerID = Participant->ParticipantID;
	State.SeenNodeIDs.Add(StartNodeID);

	ActiveParticipantComponent = Participant;

	OnConversationStarted.Broadcast(ActiveSession);


	return true;
}

bool UDialogueQuestSubsystem::SelectOption(FGameplayTag OptionID)
{
	if (!IsConversationActive())
	{
		UE_LOG(LogTemp, Error, TEXT("SelectOption 失败：当前没有激活的对话。"));
		return false;
	}

	if (!OptionID.IsValid())
	{
		UE_LOG(LogTemp, Error, TEXT("SelectOption 失败：OptionID 无效。"));
		return false;
	}
	FDialogueNode CurrentNode = GetCurrentNode();

	if (!CurrentNode.NodeID.IsValid())
	{
		UE_LOG(LogTemp, Error, TEXT("SelectOption 失败：CurrentNode.OptionID 无效。"));
		return false;
	}

	const FDialogueOption* SelectedOption = CurrentNode.Options.FindByPredicate(
	[OptionID](const FDialogueOption& Option)
	{
		return Option.OptionID == OptionID;
	});

	if (!SelectedOption)
	{
		UE_LOG(LogTemp, Error, TEXT("SelectOption 失败：无效选项。"));
		return false;
	}

	UE_LOG(LogTemp, Log,
		TEXT("[QuestHUD] SelectOption 命中：OptionID=%s，Effects=%d，NextNodeID=%s。"),
		*OptionID.ToString(),
		SelectedOption->Effects.Num(),
		*SelectedOption->NextNodeID.ToString());

	ActiveSession.LastSelectedOptionID = OptionID;


	FDialogueRuntimeState& State = DialogueRuntimeMap.FindOrAdd(ActiveSession.DialogueID);
	State.DialogueID = ActiveSession.DialogueID;
	State.bHasSeenDialogue = true;
	State.CurrentNodeID = ActiveSession.CurrentNodeID;
	State.LastTalkPartnerID = ActiveSession.NPC_ID;
	State.VisitedOptionIDs.Add(OptionID);

	for (const FDialogueEffect& Effect : SelectedOption->Effects)
	{
		UE_LOG(LogTemp, Log,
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




	if (SelectedOption->bCloseDialogueAfterSelected)
	{
		return EndConversation(EInterruptReason::NormalEnd);
	}

	if (!SelectedOption->NextNodeID.IsValid())
	{
		UE_LOG(LogTemp, Warning, TEXT("SelectOption 成功：选项没有 NextNodeID，保持当前节点。OptionID=%s"),
			*OptionID.ToString());
		return true;
	}

	ActiveSession.CurrentNodeID = SelectedOption->NextNodeID;
	State.CurrentNodeID = SelectedOption->NextNodeID;
	State.SeenNodeIDs.Add(SelectedOption->NextNodeID);

	return true;
}

bool UDialogueQuestSubsystem::EndConversation(EInterruptReason Reason)
{
	if (!IsConversationActive())
	{
		UE_LOG(LogTemp, Error, TEXT("EndConversation 失败：当前没有激活的对话。"));
		return false;
	}

	if (ActiveSession.DialogueID.IsValid())
	{
		FDialogueRuntimeState& State = DialogueRuntimeMap.FindOrAdd(ActiveSession.DialogueID);
		State.DialogueID = ActiveSession.DialogueID;
		State.LastTalkPartnerID = ActiveSession.NPC_ID;
		State.bHasSeenDialogue = true;

		if (ActiveSession.CurrentNodeID.IsValid())
		{
			State.CurrentNodeID = ActiveSession.CurrentNodeID;
			State.SeenNodeIDs.Add(ActiveSession.CurrentNodeID);
		}
	}

	ActiveSession.InterruptReason = Reason;
	ActiveSession.bIsActive = false;
	bConversationOpen = false;

	OnConversationEnded.Broadcast(Reason);
	ActiveParticipantComponent = nullptr;
	return true;
}

bool UDialogueQuestSubsystem::IsConversationActive() const
{
	return bConversationOpen && ActiveSession.bIsActive;
}

FDialogueNode UDialogueQuestSubsystem::GetCurrentNode() const
{
	if (!IsConversationActive())
	{
		UE_LOG(LogTemp, Error, TEXT("GetCurrentNode 失败：当前没有激活的对话。"));
		return FDialogueNode();
	}

	if (!ActiveSession.DialogueID.IsValid())
	{
		UE_LOG(LogTemp, Error, TEXT("GetCurrentNode 失败：ActiveSession.DialogueID 无效。"));
		return FDialogueNode();
	}

	if (!ActiveSession.CurrentNodeID.IsValid())
	{
		UE_LOG(LogTemp, Error, TEXT("GetCurrentNode 失败：ActiveSession.CurrentNodeID 无效。"));
		return FDialogueNode();
	}

	const TObjectPtr<UDialogueDefinition>* DialogueDefinitionPtr = LoadedDialogueDefinitions.Find(ActiveSession.DialogueID);
	if (!DialogueDefinitionPtr || !IsValid(DialogueDefinitionPtr->Get()))
	{
		UE_LOG(LogTemp, Error, TEXT("GetCurrentNode 失败：未找到已加载的对话资产。DialogueID=%s"), *ActiveSession.DialogueID.ToString());
		return FDialogueNode();
	}

	const FDialogueNode* FoundNode = DialogueDefinitionPtr->Get()->Nodes.FindByPredicate(
		[this](const FDialogueNode& Node)
		{
			return Node.NodeID == ActiveSession.CurrentNodeID;
		});

	if (!FoundNode)
	{
		UE_LOG(LogTemp, Error, TEXT("GetCurrentNode 失败：对话资产中找不到节点。NodeID=%s"), *ActiveSession.CurrentNodeID.ToString());
		return FDialogueNode();
	}

	return *FoundNode;
}

TArray<FDialogueOption> UDialogueQuestSubsystem::GetAvailableOptions() const
{
	if (!IsConversationActive())
	{
		UE_LOG(LogTemp, Error, TEXT("GetAvailableOptions 失败：当前没有激活的对话。"));
		return TArray<FDialogueOption>();
	}

	const FDialogueNode CurrentNode = GetCurrentNode();
	if (!CurrentNode.NodeID.IsValid())
	{
		UE_LOG(LogTemp, Error, TEXT("GetAvailableOptions 失败：当前节点无效。"));
		return TArray<FDialogueOption>();
	}

	TArray<FDialogueOption> AvailableOptions;
	for (const FDialogueOption& Option : CurrentNode.Options)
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
	return AvailableOptions;
}


bool UDialogueQuestSubsystem::EvaluateCondition(const FDialogueCondition& Condition) const
{
	bool bResult = false;

	switch (Condition.ConditionType)
	{
	case EDialogueConditionType::GlobalFlagIs:
		{
			const FGlobalFlagState* FlagState = GlobalFlagMap.Find(Condition.FlagID);
			if (!FlagState)
			{
				UE_LOG(LogTemp, Warning, TEXT("EvaluateCondition GlobalFlagIs 失败：找不到 FlagID=%s。"),
					*Condition.FlagID.ToString());
				bResult = false;
				break;
			}

			bResult = FlagState->bValue == Condition.ExpectedBoolValue;
			break;
		}

	case EDialogueConditionType::DialogueNodeSeen:
		{
			const FDialogueRuntimeState* DialogueState = DialogueRuntimeMap.Find(ActiveSession.DialogueID);
			if (!DialogueState)
			{
				UE_LOG(LogTemp, Warning, TEXT("EvaluateCondition DialogueNodeSeen 失败：找不到 DialogueID=%s 的运行时状态。"),
					*ActiveSession.DialogueID.ToString());
				bResult = false;
				break;
			}

			const bool bHasSeenNode = DialogueState->SeenNodeIDs.Contains(Condition.ExpectedTagValue);
			bResult = bHasSeenNode == Condition.ExpectedBoolValue;
			break;
		}
	case EDialogueConditionType::QuestStateIs:
		{

			const FQuestRuntimeState* QuestState =QuestRuntimeMap.Find(Condition.QuestID);

			if (!QuestState)
			{
				UE_LOG(
					LogTemp,
					Warning,
					TEXT("EvaluateCondition QuestStateIs failed: QuestID not found. QuestID=%s"),
					*Condition.QuestID.ToString()
				);
				bResult = false;
				break;
			}
			bResult = QuestState->QuestState == Condition.ExpectedQuestState;
			break;
		}


	default:
		UE_LOG(LogTemp, Warning, TEXT("EvaluateCondition 不支持的条件类型：ConditionType=%d。"),
			static_cast<int32>(Condition.ConditionType));
		bResult = false;
		break;
	}



	return Condition.bInvert ? !bResult : bResult;
}

void UDialogueQuestSubsystem::ApplyEffect(const FDialogueEffect& Effect)
{
	//根据当前的Effect.EffectType来选实际的效果
	switch (Effect.EffectType)
	{
	case EDialogueEffectType::SetGlobalFlag:
		{
			if (!Effect.FlagID.IsValid())
			{
				UE_LOG(LogTemp, Error, TEXT("ApplyEffect SetGlobalFlag 失败：FlagID 无效。"));
				return;
			}
			FGlobalFlagState& FlagState = GlobalFlagMap.FindOrAdd(Effect.FlagID);
			FlagState.FlagID = Effect.FlagID;
			FlagState.bValue = Effect.BoolValue;
			FlagState.LastChangedTimeSeconds = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0f;
			return;
		}
	case EDialogueEffectType::CloseDialogue:
		{
			if (!IsConversationActive())
			{
				UE_LOG(LogTemp, Warning, TEXT("ApplyEffect CloseDialogue 跳过：当前没有激活的对话。"));
				return;
			}

			EndConversation(EInterruptReason::NormalEnd);
			return;
		}
	case EDialogueEffectType::StartQuest:
		{
			UE_LOG(LogTemp, Log, TEXT("[QuestHUD] StartQuest Effect：QuestID=%s，Definition=%s。"),
				*Effect.QuestID.ToString(),
				*Effect.QuestDefinition.ToSoftObjectPath().ToString());
			if (!Effect.QuestID.IsValid())
			{
				UE_LOG(LogTemp, Warning, TEXT("ApplyEffect StartQuest跳过，当前任务ID无效"));
				return;
			}
			
			if (!Effect.QuestDefinition.IsNull())
			{
				UQuestDefinition* LoadedDefinition= Effect.QuestDefinition.LoadSynchronous();
				if (!IsValid(LoadedDefinition))
				{
					UE_LOG(LogTemp, Warning, TEXT("StartQuest skipped: QuestDefinition failed to load."));
					return;
				}
				
				if (LoadedDefinition->QuestID != Effect.QuestID)
				{
					UE_LOG(LogTemp, Warning, TEXT("StartQuest skipped: QuestDefinition QuestID does not match Effect.QuestID."));
					return;
				}
				
				LoadedQuestDefinitions.Add(Effect.QuestID,LoadedDefinition);
			}
			FQuestRuntimeState& RuntimeState = QuestRuntimeMap.FindOrAdd(Effect.QuestID);
			if (RuntimeState.QuestState == EQuestState::NotStarted)
			{
				RuntimeState.QuestID = Effect.QuestID;
				RuntimeState.QuestState= EQuestState::Active;
				TrackedGameplayTag = Effect.QuestID;
				if (OnQuestRuntimeChanged.IsBound())
				{
					OnQuestRuntimeChanged.Broadcast(Effect.QuestID);
				}
				UE_LOG(LogTemp, Log,
					TEXT("[QuestHUD] StartQuest 成功：QuestID=%s，State=Active，TrackedQuest=%s，RuntimeChangedBound=%s，TrackedChangedBound=%s。"),
					*Effect.QuestID.ToString(),
					*TrackedGameplayTag.ToString(),
					OnQuestRuntimeChanged.IsBound() ? TEXT("true") : TEXT("false"),
					OnTrackedQuestChanged.IsBound() ? TEXT("true") : TEXT("false"));
				
			}
			
			
			//TODO:再一次接触NPC对话的时候 对话会变化
			return;


		}
	case EDialogueEffectType::AddObjectiveProgress:
		{
			if (!Effect.QuestID.IsValid())
			{
				UE_LOG(LogTemp, Warning, TEXT("ApplyEffect AddObjectiveProgress跳过，当前任务ID无效"));
				return;
			}

			if (!Effect.ObjectiveID.IsValid())
			{
				UE_LOG(LogTemp, Warning, TEXT("ApplyEffect AddObjectiveProgress跳过，当前ObjectiveID无效"));
				return;
			}

			if (Effect.Count<=0)
			{
				UE_LOG(LogTemp, Warning, TEXT("ApplyEffect AddObjectiveProgress跳过，Effect.Count<=0"));
				return;
			}

			// 1. 只读取已有任务，不能 FindOrAdd
			FQuestRuntimeState* QuestState =QuestRuntimeMap.Find(Effect.QuestID);
			if (!QuestState)
			{
				UE_LOG(LogTemp, Warning, TEXT("ApplyEffect AddObjectiveProgress跳过，QuestState核验失败"));
				return;
			}

			if (QuestState->QuestState != EQuestState::Active)
			{
				UE_LOG(LogTemp, Warning, TEXT("ApplyEffect AddObjectiveProgress失败。当前任务未激活。"));
				return;
			}

			// 2. 读取已加载的静态任务定义
			const TObjectPtr<UQuestDefinition>* QuestDefinitionPtr = LoadedQuestDefinitions.Find(Effect.QuestID);

			UQuestDefinition* QuestDefinition = QuestDefinitionPtr? QuestDefinitionPtr->Get() : nullptr;

			if (!QuestDefinition)
			{
				UE_LOG(LogTemp, Warning, TEXT("ApplyEffect AddObjectiveProgress跳过，QuestDefinition核验失败"));
				return;

			}
			
			

			const FQuestObjectiveDefinition* ObjectiveDefinition= QuestDefinition->
				Objectives.FindByPredicate([&Effect](const FQuestObjectiveDefinition& Definition)
				{
					return Definition.ObjectiveID == Effect.ObjectiveID;
				});
			if (!ObjectiveDefinition)
			{
				UE_LOG(LogTemp, Warning, TEXT("ApplyEffect AddObjectiveProgress跳过，ObjectiveDefinition核验失败"));
				return;
			}
			if (ObjectiveDefinition->RequiredCount<=0)
			{
				UE_LOG(LogTemp, Warning, TEXT("ApplyEffect AddObjectiveProgress跳过，ObjectiveDefinition中，需要的数量非法"));
				return;
			}
			
			FObjectiveRuntimeState& ObjectiveRuntimeState = QuestState -> ObjectiveStates.FindOrAdd(Effect.ObjectiveID);
			const int32 OldCurrentCount = ObjectiveRuntimeState.CurrentCount;
			const EQuestState OldQuestState = QuestState->QuestState;

			// 完成进度与 ReadyToTurnIn 聚合后：


			ObjectiveRuntimeState.ObjectiveID = Effect.ObjectiveID;
			ObjectiveRuntimeState.TargetCount = ObjectiveDefinition->RequiredCount;
			ObjectiveRuntimeState.CurrentCount = FMath::Min(
				ObjectiveRuntimeState.CurrentCount + Effect.Count,
				ObjectiveRuntimeState.TargetCount);

			ObjectiveRuntimeState.bCompleted = ObjectiveRuntimeState.CurrentCount >= ObjectiveRuntimeState.TargetCount;

			bool bAllRequiredObjectivesCompleted = true;

			for (const FQuestObjectiveDefinition& Definition: QuestDefinition->Objectives)
			{
				if (Definition.bOptional)
				{
					continue;
				}

				const FObjectiveRuntimeState* RequireObjectiveState =
					QuestState->ObjectiveStates.Find(Definition.ObjectiveID);

				if (!RequireObjectiveState || !RequireObjectiveState->bCompleted)
				{
					bAllRequiredObjectivesCompleted = false;
					break;
				}

			}
			if (bAllRequiredObjectivesCompleted)
			{
				QuestState->QuestState=EQuestState::ReadyToTurnIn;
			}
			const bool bQuestStateChanged =
				QuestState->QuestState != OldQuestState;
			const bool bProgressChanged = OldCurrentCount != ObjectiveRuntimeState.CurrentCount;
			if (bQuestStateChanged || bProgressChanged)
			{
				if (OnQuestRuntimeChanged.IsBound())
				{
					OnQuestRuntimeChanged.Broadcast(Effect.QuestID);
				}
			}
			
			
			return;
		}
	
	default:
		UE_LOG(LogTemp, Warning, TEXT("ApplyEffect 不支持的效果类型：EffectType=%d。"),
		static_cast<int32>(Effect.EffectType));
		return;
	}
	
	
	
	
}
UDialogueParticipantComponent* UDialogueQuestSubsystem::GetActiveParticipantComponent() const
{
	return ActiveParticipantComponent;
}

bool UDialogueQuestSubsystem::BuildQuestDisplayData(const FGameplayTag& QuestID,FQuestDisplayData& DisplayData) const
{
	DisplayData = FQuestDisplayData();
	
	
	const FQuestRuntimeState* QuestState = QuestRuntimeMap.Find(QuestID);
	if (!QuestState)
	{
		UE_LOG(LogTemp, Warning,
			TEXT("[QuestHUD] 构造任务显示快照失败：QuestID=%s，QuestRuntimeMap 中不存在运行时状态。"),
			*QuestID.ToString());
		return false;
	}
	
	const TObjectPtr<UQuestDefinition>* FoundQuestDefinition= LoadedQuestDefinitions.Find(QuestID);
	
	if (!FoundQuestDefinition || !IsValid(FoundQuestDefinition->Get()))
	{
		UE_LOG(LogTemp, Warning,
			TEXT("[QuestHUD] 构造任务显示快照失败：QuestID=%s，QuestDefinition 未加载，LoadedQuestDefinitionsContains=%s。"),
			*QuestID.ToString(),
			LoadedQuestDefinitions.Contains(QuestID) ? TEXT("true") : TEXT("false"));
		return false;
	}
	
	UQuestDefinition* QuestDefinition = FoundQuestDefinition->Get();
	
	
	DisplayData.QuestState = QuestState->QuestState;
	DisplayData.QuestTitle = QuestDefinition->QuestTitle;
	DisplayData.QuestDisplayDescription = QuestDefinition->QuestDescription;
	DisplayData.QuestID = QuestID;
	DisplayData.Objectives.Reset();
	DisplayData.Objectives.Reserve(QuestDefinition->Objectives.Num());

	for (const FQuestObjectiveDefinition& Definition : QuestDefinition->Objectives)
	{
		FQuestObjectiveDisplayData& QuestObjectiveDisplayData =
			DisplayData.Objectives.Emplace_GetRef();

		QuestObjectiveDisplayData.RequiredCount = Definition.RequiredCount;
		QuestObjectiveDisplayData.ObjectiveDisplayText = Definition.Description;

		const FObjectiveRuntimeState* RuntimeState =
			QuestState->ObjectiveStates.Find(Definition.ObjectiveID);

		if (RuntimeState)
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
		UE_LOG(LogTemp, Log, TEXT("[QuestHUD] 查询追踪任务快照：TrackedQuest 无效。"));
		return false;
	}

	const bool bBuilt = BuildQuestDisplayData(TrackedGameplayTag, OutDisplayData);
	UE_LOG(LogTemp, Log,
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
	for (const auto& Obj:QuestRuntimeMap)
	{
		
		FQuestDisplayData DisplayData;
		
		if(!BuildQuestDisplayData(Obj.Key,DisplayData))
		{
			UE_LOG(LogTemp, Warning, TEXT("构造 %s 的DisplayData失败"),*Obj.Key.ToString());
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
		UE_LOG(LogTemp, Warning, TEXT("SetTrackedQuest 失败：QuestID 无效。"));
		return false;
	}

	// 追踪操作只能选择已接取任务，不能使用 FindOrAdd 凭空创建运行时状态。
	const FQuestRuntimeState* QuestState = QuestRuntimeMap.Find(QuestID);
	if (!QuestState)
	{
		UE_LOG(LogTemp, Warning, TEXT("SetTrackedQuest 失败：任务运行时状态不存在。QuestID=%s。"),
			*QuestID.ToString());
		return false;
	}

	const bool bCanTrack = QuestState->QuestState == EQuestState::Active
		|| QuestState->QuestState == EQuestState::ReadyToTurnIn;
	if (!bCanTrack)
	{
		UE_LOG(LogTemp, Warning, TEXT("SetTrackedQuest 失败：任务状态不允许追踪。QuestID=%s，QuestState=%d。"),
			*QuestID.ToString(),
			static_cast<int32>(QuestState->QuestState));
		return false;
	}

	// HUD 必须能组装出完整显示快照，缺少 QuestDefinition 的任务不能成为追踪目标。
	FQuestDisplayData DisplayData;
	if (!BuildQuestDisplayData(QuestID, DisplayData))
	{
		UE_LOG(LogTemp, Warning, TEXT("SetTrackedQuest 失败：无法构造任务显示快照。QuestID=%s。"),
			*QuestID.ToString());
		return false;
	}

	// 重复请求属于合法的幂等操作：返回成功，但不重复写字段或广播刷新事件。
	if (TrackedGameplayTag == QuestID)
	{
		UE_LOG(LogTemp, Verbose, TEXT("SetTrackedQuest 未发生变化：该任务已经是当前追踪任务。QuestID=%s。"),
			*QuestID.ToString());
		return true;
	}

	const FGameplayTag PreviousTrackedQuestID = TrackedGameplayTag;
	TrackedGameplayTag = QuestID;
	OnTrackedQuestChanged.Broadcast(TrackedGameplayTag);

	UE_LOG(LogTemp, Log, TEXT("SetTrackedQuest 成功：PreviousQuestID=%s，NewQuestID=%s。"),
		*PreviousTrackedQuestID.ToString(),
		*TrackedGameplayTag.ToString());
	return true;
}
