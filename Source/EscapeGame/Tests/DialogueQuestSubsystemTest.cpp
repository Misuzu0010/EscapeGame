#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "Dialogue/DialogueDefinition.h"
#include "Dialogue/QuestDefinition.h"
#include "Core/EscapeGameplayTags.h"
#include "Dialogue/DialogueQuestSubsystem.h"
#include "Engine/GameInstance.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FDialogueQuestSubsystemSelectOptionChangesNodeTest,
	"EscapeGame.Dialogue.SelectOption.ChangesCurrentNode",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter
)

bool FDialogueQuestSubsystemSelectOptionChangesNodeTest::RunTest(const FString& Parameters)
{
	UGameInstance* GameInstance = NewObject<UGameInstance>();
	TestNotNull(TEXT("GameInstance can be created"), GameInstance);

	UDialogueQuestSubsystem* Subsystem = NewObject<UDialogueQuestSubsystem>(GameInstance);
	TestNotNull(TEXT("Subsystem can be created"), Subsystem);

	UDialogueDefinition* Dialogue = NewObject<UDialogueDefinition>();
	TestNotNull(TEXT("Dialogue asset can be created"), Dialogue);

	const FGameplayTag DialogueID = EscapeGameplayTags::Dialogue_Gatekeeper_Intro;
	const FGameplayTag RootNodeID = EscapeGameplayTags::Dialogue_Node_Gatekeeper_Root;
	const FGameplayTag NextNodeID = EscapeGameplayTags::Dialogue_Node_Gatekeeper_KeyHint;
	const FGameplayTag OptionID = EscapeGameplayTags::Dialogue_Option_Gatekeeper_AskKey;
	const FGameplayTag NPCID = EscapeGameplayTags::NPC_Village_Gatekeeper;

	Dialogue->DialogueID = DialogueID;

	FDialogueOption GoNextOption;
	GoNextOption.OptionID = OptionID;
	GoNextOption.OptionText = FText::FromString(TEXT("Go next"));
	GoNextOption.NextNodeID = NextNodeID;

	FDialogueNode RootNode;
	RootNode.NodeID = RootNodeID;
	RootNode.SpeakerID = NPCID;
	RootNode.SpeakerText = FText::FromString(TEXT("Root"));
	RootNode.Options.Add(GoNextOption);

	FDialogueNode NextNode;
	NextNode.NodeID = NextNodeID;
	NextNode.SpeakerID = NPCID;
	NextNode.SpeakerText = FText::FromString(TEXT("Next"));

	Dialogue->Nodes.Add(RootNode);
	Dialogue->Nodes.Add(NextNode);

	Subsystem->LoadedDialogueDefinitions.Add(DialogueID, Dialogue);
	Subsystem->bConversationOpen = true;
	Subsystem->ActiveSession.DialogueID = DialogueID;
	Subsystem->ActiveSession.NPC_ID = NPCID;
	Subsystem->ActiveSession.CurrentNodeID = RootNodeID;
	Subsystem->ActiveSession.bIsActive = true;

	FDialogueRuntimeState& RuntimeState = Subsystem->DialogueRuntimeMap.FindOrAdd(DialogueID);
	RuntimeState.DialogueID = DialogueID;
	RuntimeState.CurrentNodeID = RootNodeID;
	RuntimeState.bHasSeenDialogue = true;
	RuntimeState.SeenNodeIDs.Add(RootNodeID);

	const bool bSelected = Subsystem->SelectOption(OptionID);

	TestTrue(TEXT("SelectOption should succeed for an option on the current node"), bSelected);
	TestEqual(TEXT("Active session moves to next node"), Subsystem->ActiveSession.CurrentNodeID, NextNodeID);
	TestEqual(TEXT("Last selected option is recorded"), Subsystem->ActiveSession.LastSelectedOptionID, OptionID);

	const FDialogueRuntimeState* UpdatedState = Subsystem->DialogueRuntimeMap.Find(DialogueID);
	TestNotNull(TEXT("Runtime state still exists"), UpdatedState);

	if (UpdatedState)
	{
		TestEqual(TEXT("Runtime current node moves to next node"), UpdatedState->CurrentNodeID, NextNodeID);
		TestTrue(TEXT("Visited option is recorded"), UpdatedState->VisitedOptionIDs.Contains(OptionID));
		TestTrue(TEXT("Next node is marked as seen"), UpdatedState->SeenNodeIDs.Contains(NextNodeID));
	}

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FDialogueQuestSubsystemSelectOptionClosesConversationTest,
	"EscapeGame.Dialogue.SelectOption.ClosesConversation",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter
)

bool FDialogueQuestSubsystemSelectOptionClosesConversationTest::RunTest(const FString& Parameters)
{
	UGameInstance* GameInstance = NewObject<UGameInstance>();
	TestNotNull(TEXT("GameInstance can be created"), GameInstance);

	UDialogueQuestSubsystem* Subsystem = NewObject<UDialogueQuestSubsystem>(GameInstance);
	TestNotNull(TEXT("Subsystem can be created"), Subsystem);

	UDialogueDefinition* Dialogue = NewObject<UDialogueDefinition>();
	TestNotNull(TEXT("Dialogue asset can be created"), Dialogue);

	const FGameplayTag DialogueID = EscapeGameplayTags::Dialogue_Gatekeeper_Intro;
	const FGameplayTag RootNodeID = EscapeGameplayTags::Dialogue_Node_Gatekeeper_Root;
	const FGameplayTag OptionID = EscapeGameplayTags::Dialogue_Option_Gatekeeper_Leave;
	const FGameplayTag NPCID = EscapeGameplayTags::NPC_Village_Gatekeeper;

	Dialogue->DialogueID = DialogueID;

	FDialogueOption CloseOption;
	CloseOption.OptionID = OptionID;
	CloseOption.OptionText = FText::FromString(TEXT("Leave"));
	CloseOption.bCloseDialogueAfterSelected = true;

	FDialogueNode RootNode;
	RootNode.NodeID = RootNodeID;
	RootNode.SpeakerID = NPCID;
	RootNode.SpeakerText = FText::FromString(TEXT("Root"));
	RootNode.Options.Add(CloseOption);

	Dialogue->Nodes.Add(RootNode);

	Subsystem->LoadedDialogueDefinitions.Add(DialogueID, Dialogue);
	Subsystem->bConversationOpen = true;
	Subsystem->ActiveSession.DialogueID = DialogueID;
	Subsystem->ActiveSession.NPC_ID = NPCID;
	Subsystem->ActiveSession.CurrentNodeID = RootNodeID;
	Subsystem->ActiveSession.bIsActive = true;

	FDialogueRuntimeState& RuntimeState = Subsystem->DialogueRuntimeMap.FindOrAdd(DialogueID);
	RuntimeState.DialogueID = DialogueID;
	RuntimeState.CurrentNodeID = RootNodeID;
	RuntimeState.bHasSeenDialogue = true;
	RuntimeState.SeenNodeIDs.Add(RootNodeID);

	const bool bSelected = Subsystem->SelectOption(OptionID);

	TestTrue(TEXT("SelectOption should succeed for close option"), bSelected);
	TestFalse(TEXT("Conversation is no longer active"), Subsystem->IsConversationActive());
	TestFalse(TEXT("Conversation open flag is false"), Subsystem->bConversationOpen);
	TestEqual(TEXT("Interrupt reason is normal end"), Subsystem->ActiveSession.InterruptReason, EInterruptReason::NormalEnd);

	const FDialogueRuntimeState* UpdatedState = Subsystem->DialogueRuntimeMap.Find(DialogueID);
	TestNotNull(TEXT("Runtime state still exists"), UpdatedState);

	if (UpdatedState)
	{
		TestTrue(TEXT("Close option is recorded"), UpdatedState->VisitedOptionIDs.Contains(OptionID));
		TestEqual(TEXT("Runtime state remains on root node when closing"), UpdatedState->CurrentNodeID, RootNodeID);
	}

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FDialogueQuestSubsystemGetAvailableOptionsGlobalFlagConditionShowsMatchingOptionTest,
	"EscapeGame.Dialogue.GetAvailableOptions.GlobalFlagConditionShowsMatchingOption",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter
)

bool FDialogueQuestSubsystemGetAvailableOptionsGlobalFlagConditionShowsMatchingOptionTest::RunTest(const FString& Parameters)
{
	UGameInstance* GameInstance = NewObject<UGameInstance>();
	TestNotNull(TEXT("GameInstance can be created"), GameInstance);

	UDialogueQuestSubsystem* Subsystem = NewObject<UDialogueQuestSubsystem>(GameInstance);
	TestNotNull(TEXT("Subsystem can be created"), Subsystem);

	UDialogueDefinition* Dialogue = NewObject<UDialogueDefinition>();
	TestNotNull(TEXT("Dialogue asset can be created"), Dialogue);
	
	const FGameplayTag DialogueID = EscapeGameplayTags::Dialogue_Gatekeeper_Intro;
	const FGameplayTag RootNodeID = EscapeGameplayTags::Dialogue_Node_Gatekeeper_Root;
	const FGameplayTag OptionID = EscapeGameplayTags::Dialogue_Option_Gatekeeper_AskKey;
	const FGameplayTag NPCID = EscapeGameplayTags::NPC_Village_Gatekeeper;
	const FGameplayTag FlagID = EscapeGameplayTags::Flag_World_MainGateUnlocked;
	
	FDialogueCondition FlagCondition;
	FlagCondition.ConditionType = EDialogueConditionType::GlobalFlagIs;
	FlagCondition.FlagID = FlagID;
	FlagCondition.ExpectedBoolValue = true;
	
	
	FDialogueOption AskKeyOption;
	AskKeyOption.OptionID = OptionID;
	AskKeyOption.OptionText = FText::FromString(TEXT("Ask key"));
	AskKeyOption.Conditions.Add(FlagCondition);
	
	FDialogueNode RootNode;
	RootNode.NodeID = RootNodeID;
	RootNode.SpeakerID = NPCID;
	RootNode.SpeakerText = FText::FromString(TEXT("Root"));
	RootNode.Options.Add(AskKeyOption);
	
	Dialogue->DialogueID = DialogueID;
	Dialogue->Nodes.Add(RootNode);
	
	Subsystem->LoadedDialogueDefinitions.Add(DialogueID, Dialogue);
	Subsystem->bConversationOpen = true;
	Subsystem->ActiveSession.DialogueID = DialogueID;
	Subsystem->ActiveSession.CurrentNodeID = RootNodeID;
	Subsystem->ActiveSession.bIsActive = true;
	Subsystem->ActiveSession.NPC_ID = NPCID;
	
	FDialogueRuntimeState& RuntimeState = Subsystem->DialogueRuntimeMap.FindOrAdd(DialogueID);
	RuntimeState.DialogueID = DialogueID;
	RuntimeState.CurrentNodeID = RootNodeID;
	RuntimeState.bHasSeenDialogue = true;
	RuntimeState.SeenNodeIDs.Add(RootNodeID);
	
	FGlobalFlagState& FlagState = Subsystem->GlobalFlagMap.FindOrAdd(FlagID);
	FlagState.FlagID = FlagID;
	FlagState.bValue = true;
	
	const TArray<FDialogueOption> AvailableOptions = Subsystem->GetAvailableOptions();
	
	TestEqual(TEXT("One option is available"), AvailableOptions.Num(), 1);

	if (AvailableOptions.Num() == 1)
	{
		TestEqual(TEXT("Available option is AskKey"), AvailableOptions[0].OptionID, OptionID);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FDialogueQuestSubsystemGetAvailableOptionsGlobalFlagConditionHidesNonMatchingOptionTest,
	"EscapeGame.Dialogue.GetAvailableOptions.GlobalFlagConditionHidesNonMatchingOption",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter
)

bool FDialogueQuestSubsystemGetAvailableOptionsGlobalFlagConditionHidesNonMatchingOptionTest::RunTest(const FString& Parameters)
{
	UGameInstance* GameInstance = NewObject<UGameInstance>();
	TestNotNull(TEXT("GameInstance can be created"), GameInstance);

	UDialogueQuestSubsystem* Subsystem = NewObject<UDialogueQuestSubsystem>(GameInstance);
	TestNotNull(TEXT("Subsystem can be created"), Subsystem);

	UDialogueDefinition* Dialogue = NewObject<UDialogueDefinition>();
	TestNotNull(TEXT("Dialogue asset can be created"), Dialogue);

	const FGameplayTag DialogueID = EscapeGameplayTags::Dialogue_Gatekeeper_Intro;
	const FGameplayTag RootNodeID = EscapeGameplayTags::Dialogue_Node_Gatekeeper_Root;
	const FGameplayTag OptionID = EscapeGameplayTags::Dialogue_Option_Gatekeeper_AskKey;
	const FGameplayTag NPCID = EscapeGameplayTags::NPC_Village_Gatekeeper;
	const FGameplayTag FlagID = EscapeGameplayTags::Flag_World_MainGateUnlocked;

	FDialogueCondition FlagCondition;
	FlagCondition.ConditionType = EDialogueConditionType::GlobalFlagIs;
	FlagCondition.FlagID = FlagID;
	FlagCondition.ExpectedBoolValue = true;

	FDialogueOption AskKeyOption;
	AskKeyOption.OptionID = OptionID;
	AskKeyOption.OptionText = FText::FromString(TEXT("Ask key"));
	AskKeyOption.Conditions.Add(FlagCondition);

	FDialogueNode RootNode;
	RootNode.NodeID = RootNodeID;
	RootNode.SpeakerID = NPCID;
	RootNode.SpeakerText = FText::FromString(TEXT("Root"));
	RootNode.Options.Add(AskKeyOption);

	Dialogue->DialogueID = DialogueID;
	Dialogue->Nodes.Add(RootNode);

	Subsystem->LoadedDialogueDefinitions.Add(DialogueID, Dialogue);
	Subsystem->bConversationOpen = true;
	Subsystem->ActiveSession.DialogueID = DialogueID;
	Subsystem->ActiveSession.CurrentNodeID = RootNodeID;
	Subsystem->ActiveSession.bIsActive = true;
	Subsystem->ActiveSession.NPC_ID = NPCID;

	FDialogueRuntimeState& RuntimeState = Subsystem->DialogueRuntimeMap.FindOrAdd(DialogueID);
	RuntimeState.DialogueID = DialogueID;
	RuntimeState.CurrentNodeID = RootNodeID;
	RuntimeState.bHasSeenDialogue = true;
	RuntimeState.SeenNodeIDs.Add(RootNodeID);

	FGlobalFlagState& FlagState = Subsystem->GlobalFlagMap.FindOrAdd(FlagID);
	FlagState.FlagID = FlagID;
	FlagState.bValue = false;

	const TArray<FDialogueOption> AvailableOptions = Subsystem->GetAvailableOptions();

	TestEqual(TEXT("No option is available when global flag does not match"), AvailableOptions.Num(), 0);
	

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FDialogueQuestSubsystemGetAvailableOptionsDialogueNodeSeenConditionHidesUnseenOptionTest,
	"EscapeGame.Dialogue.GetAvailableOptions.DialogueNodeSeenConditionHidesUnseenOption",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter
)

bool FDialogueQuestSubsystemGetAvailableOptionsDialogueNodeSeenConditionHidesUnseenOptionTest::RunTest(const FString& Parameters)
{
	UGameInstance* GameInstance = NewObject<UGameInstance>();
	TestNotNull(TEXT("GameInstance can be created"), GameInstance);

	UDialogueQuestSubsystem* Subsystem = NewObject<UDialogueQuestSubsystem>(GameInstance);
	TestNotNull(TEXT("Subsystem can be created"), Subsystem);

	UDialogueDefinition* Dialogue = NewObject<UDialogueDefinition>();
	TestNotNull(TEXT("Dialogue asset can be created"), Dialogue);

	const FGameplayTag DialogueID = EscapeGameplayTags::Dialogue_Gatekeeper_Intro;
	const FGameplayTag RootNodeID = EscapeGameplayTags::Dialogue_Node_Gatekeeper_Root;
	const FGameplayTag RequiredSeenNodeID = EscapeGameplayTags::Dialogue_Node_Gatekeeper_KeyHint;
	const FGameplayTag OptionID = EscapeGameplayTags::Dialogue_Option_Gatekeeper_AskKey;
	const FGameplayTag NPCID = EscapeGameplayTags::NPC_Village_Gatekeeper;
	
	FDialogueCondition SeenCondition;
	SeenCondition.ConditionType = EDialogueConditionType::DialogueNodeSeen;
	SeenCondition.ExpectedTagValue = RequiredSeenNodeID;
	SeenCondition.ExpectedBoolValue = true;

	FDialogueOption AskKeyOption;
	AskKeyOption.OptionID = OptionID;
	AskKeyOption.OptionText = FText::FromString(TEXT("Ask key"));
	AskKeyOption.Conditions.Add(SeenCondition);

	FDialogueNode RootNode;
	RootNode.NodeID = RootNodeID;
	RootNode.SpeakerID = NPCID;
	RootNode.SpeakerText = FText::FromString(TEXT("Root"));
	RootNode.Options.Add(AskKeyOption);

	Dialogue->DialogueID = DialogueID;
	Dialogue->Nodes.Add(RootNode);

	Subsystem->LoadedDialogueDefinitions.Add(DialogueID, Dialogue);
	Subsystem->bConversationOpen = true;
	Subsystem->ActiveSession.DialogueID = DialogueID;
	Subsystem->ActiveSession.CurrentNodeID = RootNodeID;
	Subsystem->ActiveSession.bIsActive = true;
	Subsystem->ActiveSession.NPC_ID = NPCID;

	FDialogueRuntimeState& RuntimeState = Subsystem->DialogueRuntimeMap.FindOrAdd(DialogueID);
	RuntimeState.DialogueID = DialogueID;
	RuntimeState.CurrentNodeID = RootNodeID;
	RuntimeState.bHasSeenDialogue = true;
	RuntimeState.SeenNodeIDs.Add(RootNodeID);

	const TArray<FDialogueOption> AvailableOptions = Subsystem->GetAvailableOptions();

	TestEqual(TEXT("No option is available when required dialogue node has not been seen"), AvailableOptions.Num(), 0);
	
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FDialogueQuestSubsystemGetAvailableOptionsDialogueNodeSeenConditionShowsSeenOptionTest,
	"EscapeGame.Dialogue.GetAvailableOptions.DialogueNodeSeenConditionShowsSeenOption",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter
)

bool FDialogueQuestSubsystemGetAvailableOptionsDialogueNodeSeenConditionShowsSeenOptionTest::RunTest(const FString& Parameters)
{
	UGameInstance* GameInstance = NewObject<UGameInstance>();
	TestNotNull(TEXT("GameInstance can be created"), GameInstance);

	UDialogueQuestSubsystem* Subsystem = NewObject<UDialogueQuestSubsystem>(GameInstance);
	TestNotNull(TEXT("Subsystem can be created"), Subsystem);

	UDialogueDefinition* Dialogue = NewObject<UDialogueDefinition>();
	TestNotNull(TEXT("Dialogue asset can be created"), Dialogue);

	const FGameplayTag DialogueID = EscapeGameplayTags::Dialogue_Gatekeeper_Intro;
	const FGameplayTag RootNodeID = EscapeGameplayTags::Dialogue_Node_Gatekeeper_Root;
	const FGameplayTag RequiredSeenNodeID = EscapeGameplayTags::Dialogue_Node_Gatekeeper_KeyHint;
	const FGameplayTag OptionID = EscapeGameplayTags::Dialogue_Option_Gatekeeper_AskKey;
	const FGameplayTag NPCID = EscapeGameplayTags::NPC_Village_Gatekeeper;

	FDialogueCondition SeenCondition;
	SeenCondition.ConditionType = EDialogueConditionType::DialogueNodeSeen;
	SeenCondition.ExpectedTagValue = RequiredSeenNodeID;
	SeenCondition.ExpectedBoolValue = true;

	FDialogueOption AskKeyOption;
	AskKeyOption.OptionID = OptionID;
	AskKeyOption.OptionText = FText::FromString(TEXT("Ask key"));
	AskKeyOption.Conditions.Add(SeenCondition);

	FDialogueNode RootNode;
	RootNode.NodeID = RootNodeID;
	RootNode.SpeakerID = NPCID;
	RootNode.SpeakerText = FText::FromString(TEXT("Root"));
	RootNode.Options.Add(AskKeyOption);

	Dialogue->DialogueID = DialogueID;
	Dialogue->Nodes.Add(RootNode);

	Subsystem->LoadedDialogueDefinitions.Add(DialogueID, Dialogue);
	Subsystem->bConversationOpen = true;
	Subsystem->ActiveSession.DialogueID = DialogueID;
	Subsystem->ActiveSession.CurrentNodeID = RootNodeID;
	Subsystem->ActiveSession.bIsActive = true;
	Subsystem->ActiveSession.NPC_ID = NPCID;

	FDialogueRuntimeState& RuntimeState = Subsystem->DialogueRuntimeMap.FindOrAdd(DialogueID);
	RuntimeState.DialogueID = DialogueID;
	RuntimeState.CurrentNodeID = RootNodeID;
	RuntimeState.bHasSeenDialogue = true;
	RuntimeState.SeenNodeIDs.Add(RootNodeID);
	RuntimeState.SeenNodeIDs.Add(RequiredSeenNodeID);

	const TArray<FDialogueOption> AvailableOptions = Subsystem->GetAvailableOptions();

	TestEqual(TEXT("One option is available when required dialogue node has been seen"), AvailableOptions.Num(), 1);

	if (AvailableOptions.Num() == 1)
	{
		TestEqual(TEXT("Available option is AskKey"), AvailableOptions[0].OptionID, OptionID);
	}

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FDialogueQuestSubsystemApplyEffectSetGlobalFlagTest,
	"EscapeGame.Dialogue.ApplyEffect.SetGlobalFlag",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter
)

bool FDialogueQuestSubsystemApplyEffectSetGlobalFlagTest::RunTest(const FString& Parameters)
{
	// Arrange: 创建 GameInstance、Subsystem，准备 SetGlobalFlag Effect
	UGameInstance* GameInstance = NewObject<UGameInstance>();
	TestNotNull(TEXT("GameInstance can be created"), GameInstance);

	UDialogueQuestSubsystem* Subsystem = NewObject<UDialogueQuestSubsystem>(GameInstance);
	TestNotNull(TEXT("Subsystem can be created"), Subsystem);

	UDialogueDefinition* Dialogue = NewObject<UDialogueDefinition>();
	TestNotNull(TEXT("Dialogue asset can be created"), Dialogue);
	FDialogueEffect Effect;
	Effect.EffectType = EDialogueEffectType::SetGlobalFlag;
	Effect.FlagID = EscapeGameplayTags::Flag_World_MainGateUnlocked;
	Effect.BoolValue = true;
	Subsystem->ApplyEffect(Effect);
	

	// Act: 调用 Subsystem->ApplyEffect(Effect)

	// Assert: 检查 GlobalFlagMap 是否写入目标 Flag
	const FGlobalFlagState *FlagState =Subsystem->GlobalFlagMap.Find(EscapeGameplayTags::Flag_World_MainGateUnlocked);
	TestNotNull(TEXT("Global flag should be created"), FlagState);

	if (FlagState)
	{
		TestTrue(TEXT("Global flag value should be true"), FlagState->bValue);
	}

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FDialogueQuestSubsystemApplyEffectCloseDialogueTest,
	"EscapeGame.Dialogue.ApplyEffect.CloseDialogue",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter
)

bool FDialogueQuestSubsystemApplyEffectCloseDialogueTest::RunTest(const FString& Parameters)
{
	// Arrange: 创建 GameInstance、Subsystem，并手动构造激活对话状态
	UGameInstance* GameInstance = NewObject<UGameInstance>();
	TestNotNull(TEXT("GameInstance can be created"), GameInstance);

	UDialogueQuestSubsystem* Subsystem = NewObject<UDialogueQuestSubsystem>(GameInstance);
	TestNotNull(TEXT("Subsystem can be created"), Subsystem);

	UDialogueDefinition* Dialogue = NewObject<UDialogueDefinition>();
	TestNotNull(TEXT("Dialogue asset can be created"), Dialogue);

	// Act: 调用 Subsystem->ApplyEffect(CloseDialogueEffect)
	FDialogueEffect Effect;
	Effect.EffectType = EDialogueEffectType::CloseDialogue;
	
	Subsystem->bConversationOpen = true;
	Subsystem->ActiveSession.bIsActive = true;
	Subsystem->ActiveSession.DialogueID = EscapeGameplayTags::Dialogue_Gatekeeper_Intro;
	Subsystem->ActiveSession.CurrentNodeID = EscapeGameplayTags::Dialogue_Node_Gatekeeper_Root;
	Subsystem->ActiveSession.NPC_ID = EscapeGameplayTags::NPC_Village_Gatekeeper;
	Subsystem->ApplyEffect(Effect);
	

	// Assert: 检查 IsConversationActive()、bConversationOpen、InterruptReason
	TestFalse(TEXT("Conversation should be closed"), Subsystem->IsConversationActive());
	TestFalse(TEXT("Conversation open flag should be false"), Subsystem->bConversationOpen);
	TestEqual(
		TEXT("Interrupt reason should be normal end"),
		Subsystem->ActiveSession.InterruptReason,
		EInterruptReason::NormalEnd
	);

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FDialogueQuestSubsystemSelectOptionAppliesSetGlobalFlagEffectTest,
	"EscapeGame.Dialogue.SelectOption.AppliesSetGlobalFlagEffect",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter
)

bool FDialogueQuestSubsystemSelectOptionAppliesSetGlobalFlagEffectTest::RunTest(const FString& Parameters)
{
	UGameInstance* GameInstance = NewObject<UGameInstance>();
	TestNotNull(TEXT("GameInstance can be created"), GameInstance);

	UDialogueQuestSubsystem* Subsystem = NewObject<UDialogueQuestSubsystem>(GameInstance);
	TestNotNull(TEXT("Subsystem can be created"), Subsystem);

	UDialogueDefinition* Dialogue = NewObject<UDialogueDefinition>();
	TestNotNull(TEXT("Dialogue asset can be created"), Dialogue);

	const FGameplayTag DialogueID = EscapeGameplayTags::Dialogue_Gatekeeper_Intro;
	const FGameplayTag RootNodeID = EscapeGameplayTags::Dialogue_Node_Gatekeeper_Root;
	const FGameplayTag OptionID = EscapeGameplayTags::Dialogue_Option_Gatekeeper_TurnInKey;
	const FGameplayTag NPCID = EscapeGameplayTags::NPC_Village_Gatekeeper;
	const FGameplayTag FlagID = EscapeGameplayTags::Flag_World_MainGateUnlocked;

	FDialogueEffect SetFlagEffect;
	SetFlagEffect.EffectType = EDialogueEffectType::SetGlobalFlag;
	SetFlagEffect.FlagID = FlagID;
	SetFlagEffect.BoolValue = true;

	FDialogueOption TurnInKeyOption;
	TurnInKeyOption.OptionID = OptionID;
	TurnInKeyOption.OptionText = FText::FromString(TEXT("Open the gate"));
	TurnInKeyOption.Effects.Add(SetFlagEffect);

	FDialogueNode RootNode;
	RootNode.NodeID = RootNodeID;
	RootNode.SpeakerID = NPCID;
	RootNode.SpeakerText = FText::FromString(TEXT("Do you have the key?"));
	RootNode.Options.Add(TurnInKeyOption);

	Dialogue->DialogueID = DialogueID;
	Dialogue->Nodes.Add(RootNode);

	Subsystem->LoadedDialogueDefinitions.Add(DialogueID, Dialogue);
	Subsystem->bConversationOpen = true;
	Subsystem->ActiveSession.DialogueID = DialogueID;
	Subsystem->ActiveSession.CurrentNodeID = RootNodeID;
	Subsystem->ActiveSession.bIsActive = true;
	Subsystem->ActiveSession.NPC_ID = NPCID;

	FDialogueRuntimeState& RuntimeState = Subsystem->DialogueRuntimeMap.FindOrAdd(DialogueID);
	RuntimeState.DialogueID = DialogueID;
	RuntimeState.CurrentNodeID = RootNodeID;
	RuntimeState.bHasSeenDialogue = true;
	RuntimeState.SeenNodeIDs.Add(RootNodeID);

	const bool bSelected = Subsystem->SelectOption(OptionID);

	TestTrue(TEXT("SelectOption should succeed"), bSelected);

	const FGlobalFlagState* FlagState = Subsystem->GlobalFlagMap.Find(FlagID);
	TestNotNull(TEXT("SelectOption should apply SetGlobalFlag effect"), FlagState);

	if (FlagState)
	{
		TestTrue(TEXT("Global flag value should be true"), FlagState->bValue);
		TestEqual(TEXT("Global flag ID should be recorded"), FlagState->FlagID, FlagID);
	}

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FDialogueQuestSubsystemSelectOptionAppliesCloseDialogueEffectTest,
	"EscapeGame.Dialogue.SelectOption.AppliesCloseDialogueEffect",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter
)

bool FDialogueQuestSubsystemSelectOptionAppliesCloseDialogueEffectTest::RunTest(const FString& Parameters)
{
	UGameInstance* GameInstance = NewObject<UGameInstance>();
	TestNotNull(TEXT("GameInstance can be created"), GameInstance);

	UDialogueQuestSubsystem* Subsystem = NewObject<UDialogueQuestSubsystem>(GameInstance);
	TestNotNull(TEXT("Subsystem can be created"), Subsystem);

	UDialogueDefinition* Dialogue = NewObject<UDialogueDefinition>();
	TestNotNull(TEXT("Dialogue asset can be created"), Dialogue);

	const FGameplayTag DialogueID = EscapeGameplayTags::Dialogue_Gatekeeper_Intro;
	const FGameplayTag RootNodeID = EscapeGameplayTags::Dialogue_Node_Gatekeeper_Root;
	const FGameplayTag OptionID = EscapeGameplayTags::Dialogue_Option_Gatekeeper_Leave;
	const FGameplayTag NPCID = EscapeGameplayTags::NPC_Village_Gatekeeper;

	FDialogueEffect CloseDialogueEffect;
	CloseDialogueEffect.EffectType = EDialogueEffectType::CloseDialogue;

	FDialogueOption LeaveOption;
	LeaveOption.OptionID = OptionID;
	LeaveOption.OptionText = FText::FromString(TEXT("Leave"));
	LeaveOption.Effects.Add(CloseDialogueEffect);

	FDialogueNode RootNode;
	RootNode.NodeID = RootNodeID;
	RootNode.SpeakerID = NPCID;
	RootNode.SpeakerText = FText::FromString(TEXT("Goodbye?"));
	RootNode.Options.Add(LeaveOption);

	Dialogue->DialogueID = DialogueID;
	Dialogue->Nodes.Add(RootNode);

	Subsystem->LoadedDialogueDefinitions.Add(DialogueID, Dialogue);
	Subsystem->bConversationOpen = true;
	Subsystem->ActiveSession.DialogueID = DialogueID;
	Subsystem->ActiveSession.CurrentNodeID = RootNodeID;
	Subsystem->ActiveSession.bIsActive = true;
	Subsystem->ActiveSession.NPC_ID = NPCID;

	FDialogueRuntimeState& RuntimeState = Subsystem->DialogueRuntimeMap.FindOrAdd(DialogueID);
	RuntimeState.DialogueID = DialogueID;
	RuntimeState.CurrentNodeID = RootNodeID;
	RuntimeState.bHasSeenDialogue = true;
	RuntimeState.SeenNodeIDs.Add(RootNodeID);

	const bool bSelected = Subsystem->SelectOption(OptionID);

	TestTrue(TEXT("SelectOption should succeed"), bSelected);
	TestFalse(TEXT("CloseDialogue effect should close conversation"), Subsystem->IsConversationActive());
	TestFalse(TEXT("Conversation open flag should be false"), Subsystem->bConversationOpen);
	TestEqual(
		TEXT("Interrupt reason should be normal end"),
		Subsystem->ActiveSession.InterruptReason,
		EInterruptReason::NormalEnd
	);

	const FDialogueRuntimeState* UpdatedState = Subsystem->DialogueRuntimeMap.Find(DialogueID);
	TestNotNull(TEXT("Runtime state should still exist"), UpdatedState);

	if (UpdatedState)
	{
		TestTrue(TEXT("Visited option should still be recorded before closing"), UpdatedState->VisitedOptionIDs.Contains(OptionID));
	}

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FDialogueQuestSubsystemApplyEffectStartQuestCreatesActiveRuntimeStateTest,
	"EscapeGame.Dialogue.ApplyEffect.StartQuest.CreatesActiveRuntimeState",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter
)

bool FDialogueQuestSubsystemApplyEffectStartQuestCreatesActiveRuntimeStateTest::RunTest(const FString& Parameters)
{
	// Arrange: StartQuest only needs a valid subsystem and a valid QuestID.
	UGameInstance* GameInstance = NewObject<UGameInstance>();
	TestNotNull(TEXT("GameInstance can be created"), GameInstance);

	UDialogueQuestSubsystem* Subsystem = NewObject<UDialogueQuestSubsystem>(GameInstance);
	TestNotNull(TEXT("Subsystem can be created"), Subsystem);

	FDialogueEffect Effect;
	Effect.EffectType = EDialogueEffectType::StartQuest;
	Effect.QuestID = EscapeGameplayTags::Quest_NPC01_FindTestKey;

	// Act: StartQuest should create or activate the quest runtime record.
	Subsystem->ApplyEffect(Effect);

	// Assert: Verify the observable runtime state, not UI or quest content assets.
	const FQuestRuntimeState* QuestState = Subsystem->QuestRuntimeMap.Find(Effect.QuestID);
	TestNotNull(TEXT("StartQuest creates a quest runtime state"), QuestState);

	if (QuestState)
	{
		TestEqual(TEXT("Runtime state records the QuestID"), QuestState->QuestID, Effect.QuestID);
		TestEqual(TEXT("StartQuest sets the quest state to Active"), QuestState->QuestState, EQuestState::Active);
	}

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FDialogueQuestSubsystemApplyEffectStartQuestDoesNotReactivateTerminalQuestTest,
	"EscapeGame.Dialogue.ApplyEffect.StartQuest.DoesNotReactivateTerminalQuest",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter
)

bool FDialogueQuestSubsystemApplyEffectStartQuestDoesNotReactivateTerminalQuestTest::RunTest(const FString& Parameters)
{
	// Arrange: A completed quest must not return to Active when StartQuest repeats.
	UGameInstance* GameInstance = NewObject<UGameInstance>();
	TestNotNull(TEXT("GameInstance can be created"), GameInstance);

	UDialogueQuestSubsystem* Subsystem = NewObject<UDialogueQuestSubsystem>(GameInstance);
	TestNotNull(TEXT("Subsystem can be created"), Subsystem);

	const FGameplayTag QuestID = EscapeGameplayTags::Quest_NPC01_FindTestKey;
	FQuestRuntimeState& ExistingState = Subsystem->QuestRuntimeMap.FindOrAdd(QuestID);
	ExistingState.QuestID = QuestID;
	ExistingState.QuestState = EQuestState::Completed;

	FDialogueEffect Effect;
	Effect.EffectType = EDialogueEffectType::StartQuest;
	Effect.QuestID = QuestID;

	// Act: Repeat the StartQuest effect for an already completed quest.
	Subsystem->ApplyEffect(Effect);

	// Assert: The terminal state is preserved rather than reset to Active.
	const FQuestRuntimeState* UpdatedState = Subsystem->QuestRuntimeMap.Find(QuestID);
	TestNotNull(TEXT("Completed quest runtime state still exists"), UpdatedState);

	if (UpdatedState)
	{
		TestEqual(TEXT("StartQuest does not reactivate a completed quest"), UpdatedState->QuestState, EQuestState::Completed);
	}

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FDialogueQuestSubsystemGetAvailableOptionsQuestStateIsShowsMatchingOptionTest,
	"EscapeGame.Dialogue.GetAvailableOptions.QuestStateIsShowsMatchingOption",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter
)

bool FDialogueQuestSubsystemGetAvailableOptionsQuestStateIsShowsMatchingOptionTest::RunTest(const FString& Parameters)
{
	// Arrange: The option requires a quest that is currently Active.
	UGameInstance* GameInstance = NewObject<UGameInstance>();
	TestNotNull(TEXT("GameInstance can be created"), GameInstance);

	UDialogueQuestSubsystem* Subsystem = NewObject<UDialogueQuestSubsystem>(GameInstance);
	TestNotNull(TEXT("Subsystem can be created"), Subsystem);

	const FGameplayTag DialogueID = EscapeGameplayTags::Dialogue_NPC01_QuestTest;
	const FGameplayTag RootNodeID = EscapeGameplayTags::Dialogue_Node_NPC01_QuestOffer;
	const FGameplayTag OptionID = EscapeGameplayTags::Dialogue_Option_NPC01_AskProgress;
	const FGameplayTag NPCID = EscapeGameplayTags::NPC_NPC01;
	const FGameplayTag QuestID = EscapeGameplayTags::Quest_NPC01_FindTestKey;

	FDialogueCondition QuestStateCondition;
	QuestStateCondition.ConditionType = EDialogueConditionType::QuestStateIs;
	QuestStateCondition.QuestID = QuestID;
	QuestStateCondition.ExpectedQuestState = EQuestState::Active;

	FDialogueOption AskProgressOption;
	AskProgressOption.OptionID = OptionID;
	AskProgressOption.OptionText = FText::FromString(TEXT("Ask progress"));
	AskProgressOption.Conditions.Add(QuestStateCondition);

	FDialogueNode RootNode;
	RootNode.NodeID = RootNodeID;
	RootNode.SpeakerID = NPCID;
	RootNode.SpeakerText = FText::FromString(TEXT("Quest offer"));
	RootNode.Options.Add(AskProgressOption);

	UDialogueDefinition* Dialogue = NewObject<UDialogueDefinition>();
	TestNotNull(TEXT("Dialogue asset can be created"), Dialogue);
	Dialogue->DialogueID = DialogueID;
	Dialogue->Nodes.Add(RootNode);

	Subsystem->LoadedDialogueDefinitions.Add(DialogueID, Dialogue);
	Subsystem->bConversationOpen = true;
	Subsystem->ActiveSession.DialogueID = DialogueID;
	Subsystem->ActiveSession.CurrentNodeID = RootNodeID;
	Subsystem->ActiveSession.NPC_ID = NPCID;
	Subsystem->ActiveSession.bIsActive = true;

	FDialogueRuntimeState& DialogueState = Subsystem->DialogueRuntimeMap.FindOrAdd(DialogueID);
	DialogueState.DialogueID = DialogueID;
	DialogueState.CurrentNodeID = RootNodeID;
	DialogueState.bHasSeenDialogue = true;
	DialogueState.SeenNodeIDs.Add(RootNodeID);

	FQuestRuntimeState& QuestState = Subsystem->QuestRuntimeMap.FindOrAdd(QuestID);
	QuestState.QuestID = QuestID;
	QuestState.QuestState = EQuestState::Active;

	// Act: Filter the current node's options through EvaluateCondition.
	const TArray<FDialogueOption> AvailableOptions = Subsystem->GetAvailableOptions();

	// Assert: The matching quest-state condition keeps the option available.
	TestEqual(TEXT("One option is available when quest state matches"), AvailableOptions.Num(), 1);

	if (AvailableOptions.Num() == 1)
	{
		TestEqual(TEXT("Available option is AskProgress"), AvailableOptions[0].OptionID, OptionID);
	}

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FDialogueQuestSubsystemApplyEffectAddObjectiveProgressCompletesSingleRequiredObjectiveTest,
	"EscapeGame.Dialogue.ApplyEffect.AddObjectiveProgress.CompletesSingleRequiredObjective",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter
)

bool FDialogueQuestSubsystemApplyEffectAddObjectiveProgressCompletesSingleRequiredObjectiveTest::RunTest(const FString& Parameters)
{
	// Arrange: One required objective reaches its configured target count.
	UGameInstance* GameInstance = NewObject<UGameInstance>();
	TestNotNull(TEXT("GameInstance can be created"), GameInstance);

	UDialogueQuestSubsystem* Subsystem = NewObject<UDialogueQuestSubsystem>(GameInstance);
	TestNotNull(TEXT("Subsystem can be created"), Subsystem);

	const FGameplayTag QuestID = EscapeGameplayTags::Quest_NPC01_FindTestKey;
	const FGameplayTag ObjectiveID = EscapeGameplayTags::Quest_Objective_NPC01_CollectTestKey;

	UQuestDefinition* QuestDefinition = NewObject<UQuestDefinition>();
	TestNotNull(TEXT("Quest definition can be created"), QuestDefinition);
	QuestDefinition->QuestID = QuestID;

	FQuestObjectiveDefinition ObjectiveDefinition;
	ObjectiveDefinition.ObjectiveID = ObjectiveID;
	ObjectiveDefinition.RequiredCount = 1;
	ObjectiveDefinition.bOptional = false;
	QuestDefinition->Objectives.Add(ObjectiveDefinition);
	Subsystem->LoadedQuestDefinitions.Add(QuestID, QuestDefinition);

	FQuestRuntimeState& QuestState = Subsystem->QuestRuntimeMap.FindOrAdd(QuestID);
	QuestState.QuestID = QuestID;
	QuestState.QuestState = EQuestState::Active;

	FDialogueEffect Effect;
	Effect.EffectType = EDialogueEffectType::AddObjectiveProgress;
	Effect.QuestID = QuestID;
	Effect.ObjectiveID = ObjectiveID;
	Effect.Count = 1;

	// Act: Complete the only required objective.
	Subsystem->ApplyEffect(Effect);

	// Assert: Objective runtime progress and the quest state both advance.
	const FQuestRuntimeState* UpdatedQuestState = Subsystem->QuestRuntimeMap.Find(QuestID);
	TestNotNull(TEXT("Quest runtime state still exists"), UpdatedQuestState);

	if (UpdatedQuestState)
	{
		const FObjectiveRuntimeState* ObjectiveState = UpdatedQuestState->ObjectiveStates.Find(ObjectiveID);
		TestNotNull(TEXT("Objective runtime state is created"), ObjectiveState);

		if (ObjectiveState)
		{
			TestEqual(TEXT("Objective current count reaches the target"), ObjectiveState->CurrentCount, 1);
			TestEqual(TEXT("Objective target count comes from the definition"), ObjectiveState->TargetCount, 1);
			TestTrue(TEXT("Objective is completed at its target count"), ObjectiveState->bCompleted);
		}

		TestEqual(
			TEXT("Quest is ready to turn in after its only required objective completes"),
			UpdatedQuestState->QuestState,
			EQuestState::ReadyToTurnIn
		);
	}

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FDialogueQuestSubsystemApplyEffectAddObjectiveProgressKeepsQuestActiveUntilAllRequiredObjectivesCompleteTest,
	"EscapeGame.Dialogue.ApplyEffect.AddObjectiveProgress.KeepsQuestActiveUntilAllRequiredObjectivesComplete",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter
)

bool FDialogueQuestSubsystemApplyEffectAddObjectiveProgressKeepsQuestActiveUntilAllRequiredObjectivesCompleteTest::RunTest(const FString& Parameters)
{
	// Arrange: The quest has two required objectives, but this effect completes only one.
	UGameInstance* GameInstance = NewObject<UGameInstance>();
	TestNotNull(TEXT("GameInstance can be created"), GameInstance);

	UDialogueQuestSubsystem* Subsystem = NewObject<UDialogueQuestSubsystem>(GameInstance);
	TestNotNull(TEXT("Subsystem can be created"), Subsystem);

	const FGameplayTag QuestID = EscapeGameplayTags::Quest_NPC01_FindTestKey;
	const FGameplayTag FirstObjectiveID = EscapeGameplayTags::Quest_Objective_NPC01_CollectTestKey;
	const FGameplayTag SecondObjectiveID = EscapeGameplayTags::Quest_Objective_FindGateKey_CollectKey;

	UQuestDefinition* QuestDefinition = NewObject<UQuestDefinition>();
	TestNotNull(TEXT("Quest definition can be created"), QuestDefinition);
	QuestDefinition->QuestID = QuestID;

	FQuestObjectiveDefinition FirstObjectiveDefinition;
	FirstObjectiveDefinition.ObjectiveID = FirstObjectiveID;
	FirstObjectiveDefinition.RequiredCount = 1;
	FirstObjectiveDefinition.bOptional = false;
	QuestDefinition->Objectives.Add(FirstObjectiveDefinition);

	FQuestObjectiveDefinition SecondObjectiveDefinition;
	SecondObjectiveDefinition.ObjectiveID = SecondObjectiveID;
	SecondObjectiveDefinition.RequiredCount = 1;
	SecondObjectiveDefinition.bOptional = false;
	QuestDefinition->Objectives.Add(SecondObjectiveDefinition);
	Subsystem->LoadedQuestDefinitions.Add(QuestID, QuestDefinition);

	FQuestRuntimeState& QuestState = Subsystem->QuestRuntimeMap.FindOrAdd(QuestID);
	QuestState.QuestID = QuestID;
	QuestState.QuestState = EQuestState::Active;

	FDialogueEffect Effect;
	Effect.EffectType = EDialogueEffectType::AddObjectiveProgress;
	Effect.QuestID = QuestID;
	Effect.ObjectiveID = FirstObjectiveID;
	Effect.Count = 1;

	// Act: Complete only the first of two required objectives.
	Subsystem->ApplyEffect(Effect);

	// Assert: The completed objective is recorded, but the quest stays Active.
	const FQuestRuntimeState* UpdatedQuestState = Subsystem->QuestRuntimeMap.Find(QuestID);
	TestNotNull(TEXT("Quest runtime state still exists"), UpdatedQuestState);

	if (UpdatedQuestState)
	{
		const FObjectiveRuntimeState* FirstObjectiveState = UpdatedQuestState->ObjectiveStates.Find(FirstObjectiveID);
		TestNotNull(TEXT("Completed first objective runtime state exists"), FirstObjectiveState);

		if (FirstObjectiveState)
		{
			TestTrue(TEXT("First objective is completed"), FirstObjectiveState->bCompleted);
		}

		TestEqual(
			TEXT("Quest remains Active until every required objective completes"),
			UpdatedQuestState->QuestState,
			EQuestState::Active
		);
	}

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FDialogueQuestSubsystemApplyEffectAddObjectiveProgressCompletesQuestWhenFinalRequiredObjectiveCompletesTest,
	"EscapeGame.Dialogue.ApplyEffect.AddObjectiveProgress.CompletesQuestWhenFinalRequiredObjectiveCompletes",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter
)

bool FDialogueQuestSubsystemApplyEffectAddObjectiveProgressCompletesQuestWhenFinalRequiredObjectiveCompletesTest::RunTest(const FString& Parameters)
{
	// Arrange: The first required objective is already complete; this effect completes the final one.
	UGameInstance* GameInstance = NewObject<UGameInstance>();
	if (!TestNotNull(TEXT("GameInstance can be created"), GameInstance))
	{
		return false;
	}

	UDialogueQuestSubsystem* Subsystem = NewObject<UDialogueQuestSubsystem>(GameInstance);
	if (!TestNotNull(TEXT("Subsystem can be created"), Subsystem))
	{
		return false;
	}

	const FGameplayTag QuestID = EscapeGameplayTags::Quest_NPC01_FindTestKey;
	const FGameplayTag FirstObjectiveID = EscapeGameplayTags::Quest_Objective_NPC01_CollectTestKey;
	const FGameplayTag SecondObjectiveID = EscapeGameplayTags::Quest_Objective_FindGateKey_CollectKey;

	UQuestDefinition* QuestDefinition = NewObject<UQuestDefinition>();
	if (!TestNotNull(TEXT("Quest definition can be created"), QuestDefinition))
	{
		return false;
	}

	QuestDefinition->QuestID = QuestID;

	FQuestObjectiveDefinition FirstObjective;
	FirstObjective.ObjectiveID = FirstObjectiveID;
	FirstObjective.RequiredCount = 1;
	FirstObjective.bOptional = false;
	QuestDefinition->Objectives.Add(FirstObjective);

	FQuestObjectiveDefinition SecondObjective;
	SecondObjective.ObjectiveID = SecondObjectiveID;
	SecondObjective.RequiredCount = 1;
	SecondObjective.bOptional = false;
	QuestDefinition->Objectives.Add(SecondObjective);

	Subsystem->LoadedQuestDefinitions.Add(QuestID, QuestDefinition);

	FQuestRuntimeState& RuntimeState = Subsystem->QuestRuntimeMap.FindOrAdd(QuestID);
	RuntimeState.QuestID = QuestID;
	RuntimeState.QuestState = EQuestState::Active;

	FObjectiveRuntimeState& FirstRuntimeObjective = RuntimeState.ObjectiveStates.FindOrAdd(FirstObjectiveID);
	FirstRuntimeObjective.ObjectiveID = FirstObjectiveID;
	FirstRuntimeObjective.CurrentCount = 1;
	FirstRuntimeObjective.TargetCount = 1;
	FirstRuntimeObjective.bCompleted = true;

	FDialogueEffect Effect;
	Effect.EffectType = EDialogueEffectType::AddObjectiveProgress;
	Effect.QuestID = QuestID;
	Effect.ObjectiveID = SecondObjectiveID;
	Effect.Count = 1;

	Subsystem->ApplyEffect(Effect);

	const FQuestRuntimeState* UpdatedQuestState = Subsystem->QuestRuntimeMap.Find(QuestID);
	if (!TestNotNull(TEXT("Quest runtime state still exists"), UpdatedQuestState))
	{
		return false;
	}

	const FObjectiveRuntimeState* SecondRuntimeObjective = UpdatedQuestState->ObjectiveStates.Find(SecondObjectiveID);
	if (!TestNotNull(TEXT("Second objective runtime state is created"), SecondRuntimeObjective))
	{
		return false;
	}

	TestEqual(TEXT("Second objective current count reaches target"), SecondRuntimeObjective->CurrentCount, 1);
	TestEqual(TEXT("Second objective target count is copied from definition"), SecondRuntimeObjective->TargetCount, 1);
	TestTrue(TEXT("Second objective is completed"), SecondRuntimeObjective->bCompleted);
	TestEqual(TEXT("Quest becomes ready to turn in when all required objectives are completed"), UpdatedQuestState->QuestState, EQuestState::ReadyToTurnIn);

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FDialogueQuestSubsystemApplyEffectAddObjectiveProgressDoesNotProgressCompletedQuestTest,
	"EscapeGame.Dialogue.ApplyEffect.AddObjectiveProgress.DoesNotProgressCompletedQuest",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter
)

bool FDialogueQuestSubsystemApplyEffectAddObjectiveProgressDoesNotProgressCompletedQuestTest::RunTest(const FString& Parameters)
{
	// Arrange: A terminal quest must not accept any further objective progress.
	UGameInstance* GameInstance = NewObject<UGameInstance>();
	if (!TestNotNull(TEXT("GameInstance can be created"), GameInstance))
	{
		return false;
	}

	UDialogueQuestSubsystem* Subsystem = NewObject<UDialogueQuestSubsystem>(GameInstance);
	if (!TestNotNull(TEXT("Subsystem can be created"), Subsystem))
	{
		return false;
	}

	const FGameplayTag QuestID = EscapeGameplayTags::Quest_NPC01_FindTestKey;
	const FGameplayTag ObjectiveID = EscapeGameplayTags::Quest_Objective_NPC01_CollectTestKey;

	UQuestDefinition* QuestDefinition = NewObject<UQuestDefinition>();
	if (!TestNotNull(TEXT("Quest definition can be created"), QuestDefinition))
	{
		return false;
	}

	QuestDefinition->QuestID = QuestID;
	FQuestObjectiveDefinition ObjectiveDefinition;
	ObjectiveDefinition.ObjectiveID = ObjectiveID;
	ObjectiveDefinition.RequiredCount = 1;
	ObjectiveDefinition.bOptional = false;
	QuestDefinition->Objectives.Add(ObjectiveDefinition);
	Subsystem->LoadedQuestDefinitions.Add(QuestID, QuestDefinition);

	FQuestRuntimeState& QuestState = Subsystem->QuestRuntimeMap.FindOrAdd(QuestID);
	QuestState.QuestID = QuestID;
	QuestState.QuestState = EQuestState::Completed;

	FDialogueEffect Effect;
	Effect.EffectType = EDialogueEffectType::AddObjectiveProgress;
	Effect.QuestID = QuestID;
	Effect.ObjectiveID = ObjectiveID;
	Effect.Count = 1;

	// Act: Attempt to advance an objective after the quest is already completed.
	Subsystem->ApplyEffect(Effect);

	// Assert: Neither quest state nor objective progress changes.
	const FQuestRuntimeState* UpdatedQuestState = Subsystem->QuestRuntimeMap.Find(QuestID);
	if (!TestNotNull(TEXT("Completed quest runtime state still exists"), UpdatedQuestState))
	{
		return false;
	}

	TestEqual(TEXT("Completed quest state is preserved"), UpdatedQuestState->QuestState, EQuestState::Completed);
	TestEqual(TEXT("Completed quest receives no objective runtime state"), UpdatedQuestState->ObjectiveStates.Num(), 0);

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FDialogueQuestSubsystemApplyEffectAddObjectiveProgressDoesNotProgressNotStartedQuestTest,
	"EscapeGame.Dialogue.ApplyEffect.AddObjectiveProgress.DoesNotProgressNotStartedQuest",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter
)

bool FDialogueQuestSubsystemApplyEffectAddObjectiveProgressDoesNotProgressNotStartedQuestTest::RunTest(const FString& Parameters)
{
	// Arrange: The definition is valid, but the quest has not been started.
	UGameInstance* GameInstance = NewObject<UGameInstance>();
	if (!TestNotNull(TEXT("GameInstance can be created"), GameInstance))
	{
		return false;
	}

	UDialogueQuestSubsystem* Subsystem = NewObject<UDialogueQuestSubsystem>(GameInstance);
	if (!TestNotNull(TEXT("Subsystem can be created"), Subsystem))
	{
		return false;
	}

	const FGameplayTag QuestID = EscapeGameplayTags::Quest_NPC01_FindTestKey;
	const FGameplayTag ObjectiveID = EscapeGameplayTags::Quest_Objective_NPC01_CollectTestKey;

	UQuestDefinition* QuestDefinition = NewObject<UQuestDefinition>();
	if (!TestNotNull(TEXT("Quest definition can be created"), QuestDefinition))
	{
		return false;
	}

	QuestDefinition->QuestID = QuestID;
	FQuestObjectiveDefinition ObjectiveDefinition;
	ObjectiveDefinition.ObjectiveID = ObjectiveID;
	ObjectiveDefinition.RequiredCount = 1;
	QuestDefinition->Objectives.Add(ObjectiveDefinition);
	Subsystem->LoadedQuestDefinitions.Add(QuestID, QuestDefinition);

	FQuestRuntimeState& QuestState = Subsystem->QuestRuntimeMap.FindOrAdd(QuestID);
	QuestState.QuestID = QuestID;
	QuestState.QuestState = EQuestState::NotStarted;

	FDialogueEffect Effect;
	Effect.EffectType = EDialogueEffectType::AddObjectiveProgress;
	Effect.QuestID = QuestID;
	Effect.ObjectiveID = ObjectiveID;
	Effect.Count = 1;

	// Act: Attempt to advance an objective before StartQuest activates the quest.
	Subsystem->ApplyEffect(Effect);

	// Assert: The state and objective map remain unchanged.
	const FQuestRuntimeState* UpdatedQuestState = Subsystem->QuestRuntimeMap.Find(QuestID);
	if (!TestNotNull(TEXT("NotStarted quest runtime state still exists"), UpdatedQuestState))
	{
		return false;
	}

	TestEqual(TEXT("NotStarted quest state is preserved"), UpdatedQuestState->QuestState, EQuestState::NotStarted);
	TestEqual(TEXT("NotStarted quest receives no objective runtime state"), UpdatedQuestState->ObjectiveStates.Num(), 0);

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FDialogueQuestSubsystemApplyEffectAddObjectiveProgressDoesNotProgressReadyToTurnInQuestTest,
	"EscapeGame.Dialogue.ApplyEffect.AddObjectiveProgress.DoesNotProgressReadyToTurnInQuest",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter
)

bool FDialogueQuestSubsystemApplyEffectAddObjectiveProgressDoesNotProgressReadyToTurnInQuestTest::RunTest(const FString& Parameters)
{
	// Arrange: The definition is valid, but the quest is already ready to turn in.
	UGameInstance* GameInstance = NewObject<UGameInstance>();
	if (!TestNotNull(TEXT("GameInstance can be created"), GameInstance))
	{
		return false;
	}

	UDialogueQuestSubsystem* Subsystem = NewObject<UDialogueQuestSubsystem>(GameInstance);
	if (!TestNotNull(TEXT("Subsystem can be created"), Subsystem))
	{
		return false;
	}

	const FGameplayTag QuestID = EscapeGameplayTags::Quest_NPC01_FindTestKey;
	const FGameplayTag ObjectiveID = EscapeGameplayTags::Quest_Objective_NPC01_CollectTestKey;

	UQuestDefinition* QuestDefinition = NewObject<UQuestDefinition>();
	if (!TestNotNull(TEXT("Quest definition can be created"), QuestDefinition))
	{
		return false;
	}

	QuestDefinition->QuestID = QuestID;
	FQuestObjectiveDefinition ObjectiveDefinition;
	ObjectiveDefinition.ObjectiveID = ObjectiveID;
	ObjectiveDefinition.RequiredCount = 1;
	QuestDefinition->Objectives.Add(ObjectiveDefinition);
	Subsystem->LoadedQuestDefinitions.Add(QuestID, QuestDefinition);

	FQuestRuntimeState& QuestState = Subsystem->QuestRuntimeMap.FindOrAdd(QuestID);
	QuestState.QuestID = QuestID;
	QuestState.QuestState = EQuestState::ReadyToTurnIn;

	FDialogueEffect Effect;
	Effect.EffectType = EDialogueEffectType::AddObjectiveProgress;
	Effect.QuestID = QuestID;
	Effect.ObjectiveID = ObjectiveID;
	Effect.Count = 1;

	// Act: Attempt to advance an objective after the quest has left Active.
	Subsystem->ApplyEffect(Effect);

	// Assert: The state and objective map remain unchanged.
	const FQuestRuntimeState* UpdatedQuestState = Subsystem->QuestRuntimeMap.Find(QuestID);
	if (!TestNotNull(TEXT("ReadyToTurnIn quest runtime state still exists"), UpdatedQuestState))
	{
		return false;
	}

	TestEqual(TEXT("ReadyToTurnIn quest state is preserved"), UpdatedQuestState->QuestState, EQuestState::ReadyToTurnIn);
	TestEqual(TEXT("ReadyToTurnIn quest receives no objective runtime state"), UpdatedQuestState->ObjectiveStates.Num(), 0);

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FDialogueQuestSubsystemApplyEffectAddObjectiveProgressDoesNotCreateObjectiveWithoutQuestDefinitionTest,
	"EscapeGame.Dialogue.ApplyEffect.AddObjectiveProgress.DoesNotCreateObjectiveWithoutQuestDefinition",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter
)

bool FDialogueQuestSubsystemApplyEffectAddObjectiveProgressDoesNotCreateObjectiveWithoutQuestDefinitionTest::RunTest(const FString& Parameters)
{
	// Arrange: The quest is Active, but no static definition has been loaded.
	UGameInstance* GameInstance = NewObject<UGameInstance>();
	if (!TestNotNull(TEXT("GameInstance can be created"), GameInstance))
	{
		return false;
	}

	UDialogueQuestSubsystem* Subsystem = NewObject<UDialogueQuestSubsystem>(GameInstance);
	if (!TestNotNull(TEXT("Subsystem can be created"), Subsystem))
	{
		return false;
	}

	const FGameplayTag QuestID = EscapeGameplayTags::Quest_NPC01_FindTestKey;
	const FGameplayTag ObjectiveID = EscapeGameplayTags::Quest_Objective_NPC01_CollectTestKey;

	FQuestRuntimeState& QuestState = Subsystem->QuestRuntimeMap.FindOrAdd(QuestID);
	QuestState.QuestID = QuestID;
	QuestState.QuestState = EQuestState::Active;

	FDialogueEffect Effect;
	Effect.EffectType = EDialogueEffectType::AddObjectiveProgress;
	Effect.QuestID = QuestID;
	Effect.ObjectiveID = ObjectiveID;
	Effect.Count = 1;

	// Act: Attempt to advance the quest without an objective definition source.
	Subsystem->ApplyEffect(Effect);

	// Assert: The Active quest remains intact and no objective entry is created.
	const FQuestRuntimeState* UpdatedQuestState = Subsystem->QuestRuntimeMap.Find(QuestID);
	if (!TestNotNull(TEXT("Active quest runtime state still exists"), UpdatedQuestState))
	{
		return false;
	}

	TestEqual(TEXT("Quest remains Active without a definition"), UpdatedQuestState->QuestState, EQuestState::Active);
	TestEqual(TEXT("Missing definition creates no objective runtime state"), UpdatedQuestState->ObjectiveStates.Num(), 0);

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FDialogueQuestSubsystemApplyEffectAddObjectiveProgressDoesNotCreateObjectiveForUnknownDefinitionTest,
	"EscapeGame.Dialogue.ApplyEffect.AddObjectiveProgress.DoesNotCreateObjectiveForUnknownDefinition",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter
)

bool FDialogueQuestSubsystemApplyEffectAddObjectiveProgressDoesNotCreateObjectiveForUnknownDefinitionTest::RunTest(const FString& Parameters)
{
	// Arrange: The quest definition exists but does not contain the requested objective.
	UGameInstance* GameInstance = NewObject<UGameInstance>();
	if (!TestNotNull(TEXT("GameInstance can be created"), GameInstance))
	{
		return false;
	}

	UDialogueQuestSubsystem* Subsystem = NewObject<UDialogueQuestSubsystem>(GameInstance);
	if (!TestNotNull(TEXT("Subsystem can be created"), Subsystem))
	{
		return false;
	}

	const FGameplayTag QuestID = EscapeGameplayTags::Quest_NPC01_FindTestKey;
	const FGameplayTag DefinedObjectiveID = EscapeGameplayTags::Quest_Objective_NPC01_CollectTestKey;
	const FGameplayTag UnknownObjectiveID = EscapeGameplayTags::Quest_Objective_FindGateKey_CollectKey;

	UQuestDefinition* QuestDefinition = NewObject<UQuestDefinition>();
	if (!TestNotNull(TEXT("Quest definition can be created"), QuestDefinition))
	{
		return false;
	}

	QuestDefinition->QuestID = QuestID;
	FQuestObjectiveDefinition ObjectiveDefinition;
	ObjectiveDefinition.ObjectiveID = DefinedObjectiveID;
	ObjectiveDefinition.RequiredCount = 1;
	QuestDefinition->Objectives.Add(ObjectiveDefinition);
	Subsystem->LoadedQuestDefinitions.Add(QuestID, QuestDefinition);

	FQuestRuntimeState& QuestState = Subsystem->QuestRuntimeMap.FindOrAdd(QuestID);
	QuestState.QuestID = QuestID;
	QuestState.QuestState = EQuestState::Active;

	FDialogueEffect Effect;
	Effect.EffectType = EDialogueEffectType::AddObjectiveProgress;
	Effect.QuestID = QuestID;
	Effect.ObjectiveID = UnknownObjectiveID;
	Effect.Count = 1;

	// Act: Attempt to progress an ObjectiveID absent from the static definition.
	Subsystem->ApplyEffect(Effect);

	// Assert: The Active quest keeps an empty objective map.
	const FQuestRuntimeState* UpdatedQuestState = Subsystem->QuestRuntimeMap.Find(QuestID);
	if (!TestNotNull(TEXT("Active quest runtime state still exists"), UpdatedQuestState))
	{
		return false;
	}

	TestEqual(TEXT("Quest remains Active for an unknown objective"), UpdatedQuestState->QuestState, EQuestState::Active);
	TestEqual(TEXT("Unknown objective creates no objective runtime state"), UpdatedQuestState->ObjectiveStates.Num(), 0);

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FDialogueQuestSubsystemApplyEffectAddObjectiveProgressDoesNotProgressNonPositiveCountTest,
	"EscapeGame.Dialogue.ApplyEffect.AddObjectiveProgress.DoesNotProgressNonPositiveCount",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter
)

bool FDialogueQuestSubsystemApplyEffectAddObjectiveProgressDoesNotProgressNonPositiveCountTest::RunTest(const FString& Parameters)
{
	// Arrange: The quest and its objective definition are valid and Active.
	UGameInstance* GameInstance = NewObject<UGameInstance>();
	if (!TestNotNull(TEXT("GameInstance can be created"), GameInstance))
	{
		return false;
	}

	UDialogueQuestSubsystem* Subsystem = NewObject<UDialogueQuestSubsystem>(GameInstance);
	if (!TestNotNull(TEXT("Subsystem can be created"), Subsystem))
	{
		return false;
	}

	const FGameplayTag QuestID = EscapeGameplayTags::Quest_NPC01_FindTestKey;
	const FGameplayTag ObjectiveID = EscapeGameplayTags::Quest_Objective_NPC01_CollectTestKey;

	UQuestDefinition* QuestDefinition = NewObject<UQuestDefinition>();
	if (!TestNotNull(TEXT("Quest definition can be created"), QuestDefinition))
	{
		return false;
	}

	QuestDefinition->QuestID = QuestID;
	FQuestObjectiveDefinition ObjectiveDefinition;
	ObjectiveDefinition.ObjectiveID = ObjectiveID;
	ObjectiveDefinition.RequiredCount = 1;
	QuestDefinition->Objectives.Add(ObjectiveDefinition);
	Subsystem->LoadedQuestDefinitions.Add(QuestID, QuestDefinition);

	FQuestRuntimeState& QuestState = Subsystem->QuestRuntimeMap.FindOrAdd(QuestID);
	QuestState.QuestID = QuestID;
	QuestState.QuestState = EQuestState::Active;

	FDialogueEffect Effect;
	Effect.EffectType = EDialogueEffectType::AddObjectiveProgress;
	Effect.QuestID = QuestID;
	Effect.ObjectiveID = ObjectiveID;

	// Act: Zero and negative progress are both invalid input.
	Effect.Count = 0;
	Subsystem->ApplyEffect(Effect);
	Effect.Count = -1;
	Subsystem->ApplyEffect(Effect);

	// Assert: Neither invalid value creates or changes objective progress.
	const FQuestRuntimeState* UpdatedQuestState = Subsystem->QuestRuntimeMap.Find(QuestID);
	if (!TestNotNull(TEXT("Active quest runtime state still exists"), UpdatedQuestState))
	{
		return false;
	}

	TestEqual(TEXT("Quest remains Active after non-positive progress"), UpdatedQuestState->QuestState, EQuestState::Active);
	TestEqual(TEXT("Non-positive progress creates no objective runtime state"), UpdatedQuestState->ObjectiveStates.Num(), 0);

	return true;
}

namespace SetTrackedQuestTest
{
	UDialogueQuestSubsystem* CreateSubsystem(FAutomationTestBase& Test)
	{
		UGameInstance* GameInstance = NewObject<UGameInstance>();
		if (!Test.TestNotNull(TEXT("GameInstance can be created for SetTrackedQuest"), GameInstance))
		{
			return nullptr;
		}

		UDialogueQuestSubsystem* Subsystem = NewObject<UDialogueQuestSubsystem>(GameInstance);
		if (!Test.TestNotNull(
			TEXT("Subsystem can be created for SetTrackedQuest"),
			Subsystem))
		{
			return nullptr;
		}

		return Subsystem;
	}

	UQuestDefinition* AddDefinition(
		FAutomationTestBase& Test,
		UDialogueQuestSubsystem* Subsystem,
		const FGameplayTag QuestID)
	{
		if (!Test.TestNotNull(TEXT("Subsystem is available before creating definition"), Subsystem))
		{
			return nullptr;
		}

		UQuestDefinition* Definition = NewObject<UQuestDefinition>(Subsystem);
		if (!Test.TestNotNull(TEXT("Quest definition can be created for SetTrackedQuest"), Definition))
		{
			return nullptr;
		}

		Definition->QuestID = QuestID;
		Definition->QuestTitle = FText::FromString(TEXT("SetTrackedQuest Test Quest"));
		Definition->QuestDescription = FText::FromString(TEXT("Quest used by SetTrackedQuest automation tests."));
		Subsystem->LoadedQuestDefinitions.Add(QuestID, Definition);
		return Definition;
	}

	void AddRuntimeState(
		UDialogueQuestSubsystem* Subsystem,
		const FGameplayTag QuestID,
		const EQuestState QuestState)
	{
		FQuestRuntimeState& RuntimeState = Subsystem->QuestRuntimeMap.FindOrAdd(QuestID);
		RuntimeState.QuestID = QuestID;
		RuntimeState.QuestState = QuestState;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FDialogueQuestSubsystemSetTrackedQuestActivatesActiveQuestTest,
	"EscapeGame.Dialogue.SetTrackedQuest.ActivatesActiveQuest",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter
)

bool FDialogueQuestSubsystemSetTrackedQuestActivatesActiveQuestTest::RunTest(const FString& Parameters)
{
	const FGameplayTag QuestID = EscapeGameplayTags::Quest_NPC01_FindTestKey;
	UDialogueQuestSubsystem* Subsystem = SetTrackedQuestTest::CreateSubsystem(*this);
	if (!Subsystem)
	{
		return false;
	}

	SetTrackedQuestTest::AddDefinition(*this, Subsystem, QuestID);
	SetTrackedQuestTest::AddRuntimeState(Subsystem, QuestID, EQuestState::Active);

	const bool bResult = Subsystem->SetTrackedQuest(QuestID);

	TestTrue(TEXT("Active quest can become the tracked quest"), bResult);
	TestEqual(TEXT("Tracked quest ID is updated"), Subsystem->GetTrackedQuestID(), QuestID);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FDialogueQuestSubsystemSetTrackedQuestAcceptsReadyToTurnInQuestTest,
	"EscapeGame.Dialogue.SetTrackedQuest.AcceptsReadyToTurnInQuest",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter
)

bool FDialogueQuestSubsystemSetTrackedQuestAcceptsReadyToTurnInQuestTest::RunTest(const FString& Parameters)
{
	const FGameplayTag QuestID = EscapeGameplayTags::Quest_Main_FindGateKey;
	UDialogueQuestSubsystem* Subsystem = SetTrackedQuestTest::CreateSubsystem(*this);
	if (!Subsystem)
	{
		return false;
	}

	SetTrackedQuestTest::AddDefinition(*this, Subsystem, QuestID);
	SetTrackedQuestTest::AddRuntimeState(Subsystem, QuestID, EQuestState::ReadyToTurnIn);

	TestTrue(TEXT("ReadyToTurnIn quest can become the tracked quest"), Subsystem->SetTrackedQuest(QuestID));
	TestEqual(TEXT("ReadyToTurnIn quest ID is tracked"), Subsystem->GetTrackedQuestID(), QuestID);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FDialogueQuestSubsystemSetTrackedQuestRejectsInvalidOrMissingQuestTest,
	"EscapeGame.Dialogue.SetTrackedQuest.RejectsInvalidOrMissingQuest",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter
)

bool FDialogueQuestSubsystemSetTrackedQuestRejectsInvalidOrMissingQuestTest::RunTest(const FString& Parameters)
{
	UDialogueQuestSubsystem* Subsystem = SetTrackedQuestTest::CreateSubsystem(*this);
	if (!Subsystem)
	{
		return false;
	}

	const FGameplayTag InvalidQuestID;
	const FGameplayTag MissingQuestID = EscapeGameplayTags::Quest_NPC01_FindTestKey;

	TestFalse(TEXT("Invalid QuestID is rejected"), Subsystem->SetTrackedQuest(InvalidQuestID));
	TestFalse(TEXT("Missing runtime quest is rejected"), Subsystem->SetTrackedQuest(MissingQuestID));
	TestFalse(TEXT("Invalid request does not create a runtime quest"),
		Subsystem->QuestRuntimeMap.Contains(InvalidQuestID));
	TestFalse(TEXT("Missing request does not create a runtime quest"),
		Subsystem->QuestRuntimeMap.Contains(MissingQuestID));
	TestFalse(TEXT("No tracked quest is set after rejected requests"),
		Subsystem->GetTrackedQuestID().IsValid());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FDialogueQuestSubsystemSetTrackedQuestRejectsTerminalQuestTest,
	"EscapeGame.Dialogue.SetTrackedQuest.RejectsTerminalQuest",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter
)

bool FDialogueQuestSubsystemSetTrackedQuestRejectsTerminalQuestTest::RunTest(const FString& Parameters)
{
	const FGameplayTag QuestID = EscapeGameplayTags::Quest_NPC01_FindTestKey;
	UDialogueQuestSubsystem* Subsystem = SetTrackedQuestTest::CreateSubsystem(*this);
	if (!Subsystem)
	{
		return false;
	}

	SetTrackedQuestTest::AddDefinition(*this, Subsystem, QuestID);
	SetTrackedQuestTest::AddRuntimeState(Subsystem, QuestID, EQuestState::Completed);

	TestFalse(TEXT("Completed quest cannot become the tracked quest"), Subsystem->SetTrackedQuest(QuestID));
	TestFalse(TEXT("Terminal quest does not become tracked"), Subsystem->GetTrackedQuestID().IsValid());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FDialogueQuestSubsystemSetTrackedQuestRejectsQuestWithoutDefinitionTest,
	"EscapeGame.Dialogue.SetTrackedQuest.RejectsQuestWithoutDefinition",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter
)

bool FDialogueQuestSubsystemSetTrackedQuestRejectsQuestWithoutDefinitionTest::RunTest(const FString& Parameters)
{
	const FGameplayTag QuestID = EscapeGameplayTags::Quest_NPC01_FindTestKey;
	UDialogueQuestSubsystem* Subsystem = SetTrackedQuestTest::CreateSubsystem(*this);
	if (!Subsystem)
	{
		return false;
	}

	SetTrackedQuestTest::AddRuntimeState(Subsystem, QuestID, EQuestState::Active);

	TestFalse(TEXT("Active quest without a definition is rejected"), Subsystem->SetTrackedQuest(QuestID));
	TestFalse(TEXT("Quest without a definition does not become tracked"), Subsystem->GetTrackedQuestID().IsValid());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FDialogueQuestSubsystemSetTrackedQuestIsIdempotentTest,
	"EscapeGame.Dialogue.SetTrackedQuest.IsIdempotent",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter
)

bool FDialogueQuestSubsystemSetTrackedQuestIsIdempotentTest::RunTest(const FString& Parameters)
{
	const FGameplayTag QuestID = EscapeGameplayTags::Quest_NPC01_FindTestKey;
	UDialogueQuestSubsystem* Subsystem = SetTrackedQuestTest::CreateSubsystem(*this);
	if (!Subsystem)
	{
		return false;
	}

	SetTrackedQuestTest::AddDefinition(*this, Subsystem, QuestID);
	SetTrackedQuestTest::AddRuntimeState(Subsystem, QuestID, EQuestState::Active);

	TestTrue(TEXT("First tracking request succeeds"), Subsystem->SetTrackedQuest(QuestID));
	TestTrue(TEXT("Repeated tracking request remains successful"), Subsystem->SetTrackedQuest(QuestID));
	TestEqual(TEXT("Repeated request keeps the same tracked quest"), Subsystem->GetTrackedQuestID(), QuestID);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FDialogueQuestSubsystemSetTrackedQuestSwitchesBetweenValidQuestsTest,
	"EscapeGame.Dialogue.SetTrackedQuest.SwitchesBetweenValidQuests",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter
)

bool FDialogueQuestSubsystemSetTrackedQuestSwitchesBetweenValidQuestsTest::RunTest(const FString& Parameters)
{
	const FGameplayTag FirstQuestID = EscapeGameplayTags::Quest_NPC01_FindTestKey;
	const FGameplayTag SecondQuestID = EscapeGameplayTags::Quest_Main_FindGateKey;
	UDialogueQuestSubsystem* Subsystem = SetTrackedQuestTest::CreateSubsystem(*this);
	if (!Subsystem)
	{
		return false;
	}

	SetTrackedQuestTest::AddDefinition(*this, Subsystem, FirstQuestID);
	SetTrackedQuestTest::AddDefinition(*this, Subsystem, SecondQuestID);
	SetTrackedQuestTest::AddRuntimeState(Subsystem, FirstQuestID, EQuestState::Active);
	SetTrackedQuestTest::AddRuntimeState(Subsystem, SecondQuestID, EQuestState::ReadyToTurnIn);

	TestTrue(TEXT("First valid quest can be tracked"), Subsystem->SetTrackedQuest(FirstQuestID));
	TestEqual(TEXT("First quest is tracked before switching"), Subsystem->GetTrackedQuestID(), FirstQuestID);

	TestTrue(TEXT("Second valid quest can replace the tracked quest"), Subsystem->SetTrackedQuest(SecondQuestID));
	TestEqual(TEXT("Tracked quest changes to the second quest"), Subsystem->GetTrackedQuestID(), SecondQuestID);
	return true;
}
#endif
