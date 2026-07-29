#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "Misc/AutomationTest.h"
#include "UObject/Class.h"
#include "UObject/UObjectGlobals.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FCharacterAttributesWidgetBuilderContractTest,
	"EscapeGame.UI.CharacterAttributes.BuilderContractExists",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter
)

bool FCharacterAttributesWidgetBuilderContractTest::RunTest(const FString& Parameters)
{
	UClass* BuilderClass = FindObject<UClass>(
		nullptr,
		TEXT("/Script/EscapeGame.CharacterAttributesWidgetBuilderLibrary"));
	TestNotNull(TEXT("Character attributes Widget Builder class is registered"), BuilderClass);

	if (BuilderClass)
	{
		TestNotNull(
			TEXT("Builder exposes BuildCharacterAttributesWidgetsAtPath"),
			BuilderClass->FindFunctionByName(TEXT("BuildCharacterAttributesWidgetsAtPath")));
	}

	return true;
}

#endif
