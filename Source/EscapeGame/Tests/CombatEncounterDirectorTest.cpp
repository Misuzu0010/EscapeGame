#include "Misc/AutomationTest.h"

#include "Combat/Encounter/CombatEncounterDirector.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FCombatEncounterDirectorDefaultsTest,
	"EscapeGame.CombatEncounter.DirectorDefaults",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCombatEncounterDirectorDefaultsTest::RunTest(const FString& Parameters)
{
	// 不启动 World，仅验证 Director 的静态默认配置和初始终态。
	UCombatEncounterDirector* Director = NewObject<UCombatEncounterDirector>();
	if (!TestNotNull(TEXT("CombatEncounterDirector 应能被 UObject 工厂创建。"), Director))
	{
		return false;
	}

	TestEqual(TEXT("默认阶段应为 Completed，等待 StartEncounter。"),
		Director->GetCurrentPhase(), ECombatEncounterPhase::Completed);
	TestEqual(TEXT("默认波次索引应为 INDEX_NONE。"), Director->GetCurrentWaveIndex(), INDEX_NONE);
	TestEqual(TEXT("默认 Boss 阶段阈值应为 60%。"), Director->BossPhase3HealthThreshold, 0.6f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FCombatEncounterWaveDefinitionDefaultsTest,
	"EscapeGame.CombatEncounter.WaveDefinitionDefaults",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCombatEncounterWaveDefinitionDefaultsTest::RunTest(const FString& Parameters)
{
	// 锁定空波次的默认值，避免未配置数据意外生成实体或关闭 VFX 压力负载。
	FCombatWaveDefinition Wave;
	TestEqual(TEXT("默认波次数量应为 0。"), Wave.SpawnCount, 0);
	TestEqual(TEXT("默认生成间隔应为 0。"), Wave.SpawnInterval, 0.f);
	TestTrue(TEXT("默认波次应启用特效负载。"), Wave.bEnableVFX);
	TestTrue(TEXT("默认出生点数组应为空。"), Wave.SpawnTransforms.IsEmpty());
	return true;
}
