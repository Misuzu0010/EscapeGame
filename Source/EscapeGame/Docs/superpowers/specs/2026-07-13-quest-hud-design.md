# Quest HUD Prototype Design

**Status:** Design approved on 2026-07-13.

## Goal

Create an Editor-visible Quest HUD prototype. It shows one tracked quest's title,
description, state, and every objective's current count, required count, and completion
state. A future detailed quest log will use the same read-only data contract, but no
quest-log widget, input binding, rewards, inventory integration, saving, failure
conditions, timed quests, or optional-objective groups are part of this work.

## Current Facts

- `UQuestDefinition` owns static quest text and objective definitions.
- `UDialogueQuestSubsystem` owns `QuestRuntimeMap` and is the only system allowed to
  change quest state.
- `UGameHUDWidget` is created by `AEscapeGameCharacter` and currently initializes
  health, stamina, and hotbar UI only.
- `LoadedQuestDefinitions` is populated in Automation Tests but has no production
  registration path. Therefore current runtime code cannot provide quest title,
  description, or objective text to a Widget.
- `AddObjectiveProgress` already guards non-active quest states before writing, but it
  currently accepts a `RequiredCount` of zero or less. That can incorrectly make a
  quest ready to turn in.

## Chosen Architecture

### Static, Runtime, and Display Data

`UQuestDefinition` remains the source for title, description, objective description,
and `RequiredCount`. `FQuestRuntimeState` remains the source for `EQuestState` and
per-objective progress. Widgets must not read or write either internal map directly.

Add UI-agnostic, read-only display structures to the Dialogue/Quest type boundary:

- `FQuestObjectiveDisplayData`: ObjectiveID, description, current count, target count,
  and completion flag.
- `FQuestDisplayData`: QuestID, title, description, `EQuestState`, and objective
  display data.

These structures contain no UMG types. They are a presentation read model shared by
the HUD now and the detailed quest log later.

### Definition Availability

Add an optional soft `UQuestDefinition` reference to a `StartQuest` dialogue effect.
For the Editor-visible prototype, every StartQuest effect that should appear in the
HUD must configure this reference. When a valid reference is supplied, StartQuest
loads it, verifies that its `QuestID` matches `Effect.QuestID`, and caches it in
`LoadedQuestDefinitions`.

Existing rule-only StartQuest tests may omit the reference and still verify state
transitions. A quest without a cached matching definition is not displayable; the
query logs a configuration warning and the HUD remains hidden instead of inventing
text or counts.

### Subsystem Read API and Refresh Event

`UDialogueQuestSubsystem` gains read-only functions that build display data from the
static definition plus runtime state:

- One function returns the currently tracked quest display data.
- One function returns the display data list needed by the future detailed quest log.

For a defined objective with no runtime entry, the display data reports `0 / RequiredCount`
and `bCompleted = false`. This lets a newly accepted quest show every objective before
any has progressed.

The subsystem publishes `OnQuestRuntimeChanged(QuestID)`. It broadcasts only after a
successful quest-state or objective-progress mutation. Failed validation, invalid
counts, and no-op calls do not broadcast. A rule-only StartQuest without a displayable
definition still broadcasts when it changes state; the HUD refresh then hides itself.
Event payloads do not carry UI copies of quest state.

### Current Tracking Policy

`TrackedQuestID` is transient subsystem state. A quest that successfully transitions
from `NotStarted` to `Active` becomes the tracked quest, so the most recently accepted
active quest is displayed in the HUD. `ReadyToTurnIn` remains visible until a later
completion workflow changes it. The future detailed panel will be able to obtain all
display data and choose a different focused quest without duplicating rule logic.

### Widget Responsibilities

`UGameHUDWidget` remains a root composition widget. It acquires the GameInstance
subsystem during HUD initialization and passes it to a `UQuestTrackerWidget` child.
`AEscapeGameCharacter` continues to create only the root HUD and does not access Quest
maps or bind Quest events.

`UQuestTrackerWidget` owns rendering one tracked quest. It performs an initial refresh
after binding, refreshes when `OnQuestRuntimeChanged` fires, and never uses Tick. With
no displayable tracked quest it collapses itself. It creates one objective-row widget
per display objective.

An objective row owns only its objective text, `Current / Target` text, and completed
visual state. The Widget layer maps `EQuestState` to display text such as Active,
ReadyToTurnIn, and Completed; it does not alter gameplay state. Widgets unbind from the
subsystem before a replacement binding and during destruction.

No detailed panel class or key binding is created in this prototype. The list read API
is the reserved extension point for a future left-list/right-details task panel.

## Data Flow

```text
Dialogue effect
  -> UDialogueQuestSubsystem validates and writes QuestRuntimeMap
  -> OnQuestRuntimeChanged(QuestID)
  -> UQuestTrackerWidget refreshes through the read API
  -> FQuestDisplayData combines UQuestDefinition and FQuestRuntimeState
  -> HUD title, description, state, and objective rows update
```

## Rule-Layer Prerequisite

Before UI work, complete the remaining `AddObjectiveProgress` boundary tests. The first
RED test is `RequiredCount <= 0`: with an Active quest and a loaded objective definition
whose required count is zero or negative, applying positive progress must leave the
objective map unchanged and leave the quest Active. The production guard must occur
before `ObjectiveStates.FindOrAdd`.

The remaining boundary cases are NotStarted, ReadyToTurnIn, missing quest definition,
unknown objective definition, and `Effect.Count <= 0`. Each must assert that it does
not create or mutate objective progress.

## Small Slices

1. Write and run the remaining RED Automation Tests for the input boundaries above,
   starting with non-positive `RequiredCount`; implement only the minimal guards; run
   the existing Quest tests for regression.
2. Add definition caching for configured StartQuest effects, the display structures,
   read functions, `TrackedQuestID`, and `OnQuestRuntimeChanged`; verify the read model
   with Automation Tests.
3. Add the Quest tracker and objective-row C++ widget classes; connect the tracker as a
   child of `UGameHUDWidget`; bind and unbind the subsystem event correctly.
4. In the Editor, create the task-bar Widget Blueprint hierarchy, configure a quest
   definition on the test StartQuest effect, and run PIE to verify initial display,
   progress refresh, and ReadyToTurnIn display.

## Verification Boundaries

Automation Tests prove rule guards and Quest display-data construction. They do not
prove UMG bindings, viewport placement, visibility, or layout. PIE verifies the Widget
Blueprint binding names, root HUD integration, text visibility, row generation, and
event-driven refresh.
