#include "Misc/AutomationTest.h"

#include "Combat/GAS/EscapeAttributeSet.h"
#include "Combat/GAS/EscapeAbilitySystemComponent.h"
#include "Combat/Benchmark/CombatBenchmarkProfile.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FEscapeGASAttributeSetDefaultsTest,
	"EscapeGame.GAS.AttributeSet.Defaults",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FEscapeGASAttributeSetDefaultsTest::RunTest(const FString& Parameters)
{
	UEscapeAttributeSet* AttributeSet = NewObject<UEscapeAttributeSet>();
	if (!TestNotNull(TEXT("AttributeSet 应能被 UObject 工厂创建。"), AttributeSet))
	{
		return false;
	}

	TestEqual(TEXT("默认 Health 应为 100。"), AttributeSet->GetHealth(), 100.f);
	TestEqual(TEXT("默认 MaxHealth 应为 100。"), AttributeSet->GetMaxHealth(), 100.f);
	TestEqual(TEXT("默认 Stamina 应为 100。"), AttributeSet->GetStamina(), 100.f);
	TestEqual(TEXT("默认 MaxStamina 应为 100。"), AttributeSet->GetMaxStamina(), 100.f);
	TestEqual(TEXT("默认 Posture 应为 100。"), AttributeSet->GetPosture(), 100.f);
	TestEqual(TEXT("默认 MaxPosture 应为 100。"), AttributeSet->GetMaxPosture(), 100.f);

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FEscapeGASCombatEffectValidationTest,
	"EscapeGame.GAS.CombatEffect.Validation",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FEscapeGASCombatEffectValidationTest::RunTest(const FString& Parameters)
{
	UEscapeAbilitySystemComponent* SourceASC = NewObject<UEscapeAbilitySystemComponent>();
	if (!TestNotNull(TEXT("测试源 ASC 应能被创建。"), SourceASC))
	{
		return false;
	}

	TestFalse(
		TEXT("三个数值均为零时不应创建 Combat Effect。"),
		SourceASC->ApplyCombatEffectToTarget(SourceASC, 0.f, 0.f, 0.f));
	TestFalse(
		TEXT("负数输入被安全 Clamp 后仍不应创建空 Effect。"),
		SourceASC->ApplyCombatEffectToTarget(SourceASC, -1.f, -1.f, -1.f));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FEscapeCombatBenchmarkProfileTierTest,
	"EscapeGame.CombatBenchmark.ProfileTiers",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FEscapeCombatBenchmarkProfileTierTest::RunTest(const FString& Parameters)
{
	FCombatBenchmarkProfile Profile;
	Profile.Tier = ECombatBenchmarkTier::Enemies10;
	TestEqual(TEXT("10 敌人档位应解析为 10。"), Profile.ResolveEnemyCount(), 10);

	Profile.Tier = ECombatBenchmarkTier::Enemies30;
	TestEqual(TEXT("30 敌人档位应解析为 30。"), Profile.ResolveEnemyCount(), 30);

	Profile.Tier = ECombatBenchmarkTier::Enemies50;
	TestEqual(TEXT("50 敌人档位应解析为 50。"), Profile.ResolveEnemyCount(), 50);

	Profile.Tier = ECombatBenchmarkTier::Custom;
	Profile.CustomEnemyCount = -5;
	TestEqual(TEXT("Custom 数量应至少为 1。"), Profile.ResolveEnemyCount(), 1);
	return true;
}
