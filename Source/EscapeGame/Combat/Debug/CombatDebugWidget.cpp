#include "Combat/Debug/CombatDebugWidget.h"

FCombatDebugPerformanceSnapshot UCombatDebugWidget::GetPerformanceSnapshot() const
{
	if (UWorld* World = GetWorld())
	{
		if (const UCombatDebugSubsystem* DebugSubsystem = World->GetSubsystem<UCombatDebugSubsystem>())
		{
			return DebugSubsystem->GetPerformanceSnapshot();
		}
	}
	return FCombatDebugPerformanceSnapshot();
}

TArray<FCombatDebugEvent> UCombatDebugWidget::GetRecentEvents() const
{
	if (UWorld* World = GetWorld())
	{
		if (const UCombatDebugSubsystem* DebugSubsystem = World->GetSubsystem<UCombatDebugSubsystem>())
		{
			return DebugSubsystem->GetRecentEvents();
		}
	}
	return TArray<FCombatDebugEvent>();
}

void UCombatDebugWidget::SetDrawCombatWindows(bool bEnabled)
{
	if (UWorld* World = GetWorld())
	{
		if (UCombatDebugSubsystem* DebugSubsystem = World->GetSubsystem<UCombatDebugSubsystem>())
		{
			DebugSubsystem->bDrawCombatWindows = bEnabled;
		}
	}
}

void UCombatDebugWidget::SetDrawTargeting(bool bEnabled)
{
	if (UWorld* World = GetWorld())
	{
		if (UCombatDebugSubsystem* DebugSubsystem = World->GetSubsystem<UCombatDebugSubsystem>())
		{
			DebugSubsystem->bDrawTargeting = bEnabled;
		}
	}
}

void UCombatDebugWidget::SetDrawAttackTrace(bool bEnabled)
{
	if (UWorld* World = GetWorld())
	{
		if (UCombatDebugSubsystem* DebugSubsystem = World->GetSubsystem<UCombatDebugSubsystem>())
		{
			DebugSubsystem->bDrawAttackTrace = bEnabled;
		}
	}
}
