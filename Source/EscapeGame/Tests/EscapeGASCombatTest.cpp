#include "Misc/AutomationTest.h"

#include <limits>
#include "AI/AICharacter_1.h"
#include "AbilitySystemInterface.h"
#include "Components/ActorComponent.h"
#include "Components/SceneComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "Misc/ScopeExit.h"
#include "Combat/FSM/CombatActionArbiterComponent.h"
#include "Combat/GAS/EscapeAttributeSet.h"
#include "Combat/GAS/EscapeAbilitySystemComponent.h"
#include "Combat/GAS/Abilities/EscapeDodgeAbility.h"
#include "Combat/GAS/Abilities/EscapeParryAbility.h"
#include "Combat/GAS/Abilities/EscapePowerAttackAbility.h"
#include "Combat/GAS/Abilities/EscapeRollAbility.h"
#include "Combat/GAS/Abilities/EscapeExecutionAbility.h"
#include "Combat/Animation/ANS_CombatWindow.h"
#include "Combat/Animation/ANS_ComboWindow.h"
#include "Combat/Animation/ANS_MeleeWeaponDetection.h"
#include "Combat/Animation/AN_ApplyBuff.h"
#include "Combat/Animation/AN_CombatTrace.h"
#include "Combat/Animation/AN_ExecutionHit.h"
#include "Combat/Animation/AN_UsePotion.h"
#include "Combat/Targeting/CombatTargetingComponent.h"
#include "Combat/Benchmark/CombatBenchmarkProfile.h"
#include "Core/EscapeGameplayTags.h"
#include "Animation/AnimMontage.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FEscapeGASAttributeSetDefaultsTest,
	"EscapeGame.GAS.AttributeSet.Defaults",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FEscapeGASAttributeSetDefaultsTest::RunTest(const FString& Parameters)
{
	// 验证 AttributeSet 可独立构造，并锁定玩家与敌人共用的初始数值契约。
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
	TestTrue(TEXT("Health 属性句柄必须有效。"), UEscapeAttributeSet::GetHealthAttribute().IsValid());
	TestTrue(TEXT("MaxHealth 属性句柄必须有效。"), UEscapeAttributeSet::GetMaxHealthAttribute().IsValid());
	TestTrue(TEXT("Stamina 属性句柄必须有效。"), UEscapeAttributeSet::GetStaminaAttribute().IsValid());
	TestTrue(TEXT("MaxStamina 属性句柄必须有效。"), UEscapeAttributeSet::GetMaxStaminaAttribute().IsValid());
	TestTrue(TEXT("Posture 属性句柄必须有效。"), UEscapeAttributeSet::GetPostureAttribute().IsValid());
	TestTrue(TEXT("MaxPosture 属性句柄必须有效。"), UEscapeAttributeSet::GetMaxPostureAttribute().IsValid());

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FEscapeGASEnemyContractTest,
	"EscapeGame.GAS.Enemy.Contract",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FEscapeGASEnemyContractTest::RunTest(const FString& Parameters)
{
	// 先检查敌人 CDO 的接口与组件装配；这一步不创建 World 或加载任何资产。
	const AAICharacter_1* EnemyCDO = GetDefault<AAICharacter_1>();
	if (!TestNotNull(TEXT("敌人 CDO 应能被获取。"), EnemyCDO))
	{
		return false;
	}

	const IAbilitySystemInterface* AbilityInterface = Cast<IAbilitySystemInterface>(EnemyCDO);
	if (!TestNotNull(TEXT("基础敌人必须实现 IAbilitySystemInterface。"), AbilityInterface))
	{
		return false;
	}

	UEscapeAbilitySystemComponent* EnemyASC = EnemyCDO->GetEscapeAbilitySystemComponent();
	UEscapeAttributeSet* EnemyAttributes = EnemyCDO->GetAbilityAttributeSet();
	TestNotNull(TEXT("敌人必须创建项目 ASC。"), EnemyASC);
	TestNotNull(TEXT("敌人必须创建项目 AttributeSet。"), EnemyAttributes);
	TestNotNull(TEXT("敌人必须创建架势恢复组件。"), EnemyCDO->GetPostureRecoveryComponent());
	TestEqual(
		TEXT("标准 GAS 接口必须返回敌人的项目 ASC。"),
		AbilityInterface->GetAbilitySystemComponent(),
		static_cast<UAbilitySystemComponent*>(EnemyASC));

	// ASC 的 AbilityActorInfo 仅在组件注册后分配；使用独立 World 构造最小运行时夹具。
	UWorld* TestWorld = UWorld::CreateWorld(EWorldType::Game, false);
	if (!TestNotNull(TEXT("敌人 GAS 测试 World 应能被创建。"), TestWorld))
	{
		return false;
	}
	if (!TestNotNull(TEXT("Automation 测试必须具有 GEngine。"), GEngine))
	{
		TestWorld->DestroyWorld(false);
		return false;
	}

	FWorldContext& TestWorldContext = GEngine->CreateNewWorldContext(EWorldType::Game);
	TestWorldContext.SetCurrentWorld(TestWorld);
	bool bWorldBegunPlay = false;
	AActor* TestOwner = nullptr;
	AAICharacter_1* PowerAttackTarget = nullptr;
	ON_SCOPE_EXIT
	{
		if (IsValid(PowerAttackTarget))
		{
			PowerAttackTarget->Destroy();
		}
		if (IsValid(TestOwner))
		{
			TestOwner->Destroy();
		}
		if (bWorldBegunPlay)
		{
			TestWorld->EndPlay(EEndPlayReason::Quit);
		}
		GEngine->DestroyWorldContext(TestWorld);
		TestWorld->DestroyWorld(false);
	};

	const FURL TestWorldUrl;
	TestWorld->InitializeActorsForPlay(TestWorldUrl);
	TestWorld->BeginPlay();
	bWorldBegunPlay = true;

	FActorSpawnParameters SpawnParameters;
	SpawnParameters.ObjectFlags = RF_Transient;
	TestOwner = TestWorld->SpawnActor<AActor>(AActor::StaticClass(), FTransform::Identity, SpawnParameters);
	if (!TestNotNull(TEXT("敌人 GAS 测试必须生成权威 Actor。"), TestOwner))
	{
		return false;
	}
	if (!TestTrue(TEXT("敌人 GAS 测试 Actor 必须具有 Authority。"), TestOwner->HasAuthority()))
	{
		return false;
	}

	UEscapeAbilitySystemComponent* TestASC =
		NewObject<UEscapeAbilitySystemComponent>(TestOwner, NAME_None, RF_Transient);
	UEscapeAttributeSet* TestAttributes =
		NewObject<UEscapeAttributeSet>(TestOwner, NAME_None, RF_Transient);
	if (!TestNotNull(TEXT("敌人 GAS 测试 ASC 应能被创建。"), TestASC) ||
		!TestNotNull(TEXT("敌人 GAS 测试 AttributeSet 应能被创建。"), TestAttributes))
	{
		return false;
	}

	TestOwner->AddOwnedComponent(TestASC);
	TestASC->RegisterComponent();
	TestASC->AddAttributeSetSubobject(TestAttributes);
	TestASC->InitializeAbilityActorInfo(TestOwner, TestOwner);
	const UEscapeAttributeSet* RegisteredAttributes = TestASC->GetSet<UEscapeAttributeSet>();
	if (!TestEqual(
		TEXT("ASC 必须能取得已注册的敌人 AttributeSet。"),
		RegisteredAttributes,
		static_cast<const UEscapeAttributeSet*>(TestAttributes)))
	{
		return false;
	}

	const FGameplayAttribute RequiredAttributes[] = {
		UEscapeAttributeSet::GetHealthAttribute(),
		UEscapeAttributeSet::GetMaxHealthAttribute(),
		UEscapeAttributeSet::GetStaminaAttribute(),
		UEscapeAttributeSet::GetMaxStaminaAttribute(),
		UEscapeAttributeSet::GetPostureAttribute(),
		UEscapeAttributeSet::GetMaxPostureAttribute()};
	for (const FGameplayAttribute& Attribute : RequiredAttributes)
	{
		TestTrue(FString::Printf(TEXT("敌人 AttributeSet 属性句柄 [%s] 必须有效。"), *Attribute.GetName()), Attribute.IsValid());
	}

	// Dodge 的耐力门禁只读取 ActorInfo/ASC 与当前 Stamina，不加载 Montage 或移动角色。
	UEscapeDodgeAbility* DodgeAbility = GetMutableDefault<UEscapeDodgeAbility>();
	if (!TestNotNull(TEXT("Dodge 测试 Ability CDO 应能被获取。"), DodgeAbility))
	{
		return false;
	}
	const float OriginalDodgeStaminaCost = DodgeAbility->StaminaCost;
	ON_SCOPE_EXIT
	{
		DodgeAbility->StaminaCost = OriginalDodgeStaminaCost;
	};
	const FGameplayAbilitySpecHandle DodgeSpecHandle =
		TestASC->GiveAbility(FGameplayAbilitySpec(DodgeAbility, 1));
	FGameplayAbilityActorInfo DodgeActorInfo;
	DodgeActorInfo.InitFromActor(TestOwner, TestOwner, TestASC);
	DodgeAbility->StaminaCost = 15.f;
	TestTrue(
		TEXT("当前 Stamina 足够时 Dodge 应允许进入激活前置。"),
		DodgeAbility->CanActivateAbility(DodgeSpecHandle, &DodgeActorInfo));
	DodgeAbility->StaminaCost = 101.f;
	TestFalse(
		TEXT("当前 Stamina 不足时 Dodge 必须拒绝激活。"),
		DodgeAbility->CanActivateAbility(DodgeSpecHandle, &DodgeActorInfo));
	DodgeAbility->StaminaCost = -1.f;
	TestFalse(
		TEXT("负 StaminaCost 时 Dodge 必须拒绝激活。"),
		DodgeAbility->CanActivateAbility(DodgeSpecHandle, &DodgeActorInfo));

	// Parry 资源与攻击分类契约：使用瞬态 Montage 对象验证前置，不加载项目动画资产。
	UEscapeParryAbility* ParryAbility = GetMutableDefault<UEscapeParryAbility>();
	UAnimMontage* TestParryMontage = NewObject<UAnimMontage>(TestOwner, NAME_None, RF_Transient);
	if (!TestNotNull(TEXT("Parry 测试 Ability CDO 应能被获取。"), ParryAbility) ||
		!TestNotNull(TEXT("Parry 测试必须创建瞬态 Montage。"), TestParryMontage))
	{
		return false;
	}
	const float OriginalParryStaminaCost = ParryAbility->StaminaCost;
	const TSoftObjectPtr<UAnimMontage> OriginalParryMontage = ParryAbility->ParryMontage;
	ON_SCOPE_EXIT
	{
		ParryAbility->StaminaCost = OriginalParryStaminaCost;
		ParryAbility->ParryMontage = OriginalParryMontage;
	};
	ParryAbility->ParryMontage = TestParryMontage;
	TestEqual(TEXT("Parry 默认 StaminaCost 应为 20。"), ParryAbility->StaminaCost, 20.f);
	const FGameplayAbilitySpecHandle ParrySpecHandle =
		TestASC->GiveAbility(FGameplayAbilitySpec(ParryAbility, 1));
	FGameplayAbilityActorInfo ParryActorInfo;
	ParryActorInfo.InitFromActor(TestOwner, TestOwner, TestASC);
	ParryAbility->StaminaCost = 20.f;
	TestTrue(
		TEXT("当前 Stamina 足够时 Parry 应允许进入激活前置。"),
		ParryAbility->CanActivateAbility(ParrySpecHandle, &ParryActorInfo));
	ParryAbility->StaminaCost = 101.f;
	TestFalse(
		TEXT("当前 Stamina 不足时 Parry 必须拒绝激活。"),
		ParryAbility->CanActivateAbility(ParrySpecHandle, &ParryActorInfo));
	ParryAbility->StaminaCost = -1.f;
	TestFalse(
		TEXT("负 StaminaCost 时 Parry 必须拒绝激活。"),
		ParryAbility->CanActivateAbility(ParrySpecHandle, &ParryActorInfo));
	ParryAbility->StaminaCost = 20.f;
	ParryAbility->ParryMontage.Reset();
	TestFalse(
		TEXT("Parry Montage 无效时必须拒绝激活。"),
		ParryAbility->CanActivateAbility(ParrySpecHandle, &ParryActorInfo));
	ParryAbility->ParryMontage = TestParryMontage;
	TestTrue(
		TEXT("Parry 只能接受 BossAttack Ability Tag。"),
		ParryAbility->CanParryIncomingAttack(EscapeGameplayTags::Ability_Combat_BossAttack));
	TestFalse(
		TEXT("LightCombo 不得触发 Parry。"),
		ParryAbility->CanParryIncomingAttack(EscapeGameplayTags::Ability_Combat_LightCombo));
	TestFalse(
		TEXT("PowerAttack 不得触发 Parry。"),
		ParryAbility->CanParryIncomingAttack(EscapeGameplayTags::Ability_Combat_PowerAttack));

	// PowerAttack 目标契约使用真实敌人 GAS 与锁定组件，但不加载 Montage 或执行伤害。
	UCombatTargetingComponent* TestTargeting =
		NewObject<UCombatTargetingComponent>(TestOwner, NAME_None, RF_Transient);
	if (!TestNotNull(TEXT("PowerAttack 测试必须创建锁定组件。"), TestTargeting))
	{
		return false;
	}
	TestOwner->AddOwnedComponent(TestTargeting);
	TestTargeting->RegisterComponent();
	TestOwner->SetActorRotation(FRotator::ZeroRotator);

	FTransform TargetTransform(FRotator::ZeroRotator, FVector(80.f, 0.f, 0.f));
	PowerAttackTarget = TestWorld->SpawnActor<AAICharacter_1>(
		AAICharacter_1::StaticClass(), TargetTransform, SpawnParameters);
	if (!TestNotNull(TEXT("PowerAttack 测试必须生成目标敌人。"), PowerAttackTarget))
	{
		return false;
	}

	// 这个测试 World 没有本地视口，只布置已锁定状态，仍由重击能力检查敌人与距离、角度。
	TestTargeting->SetCurrentTarget(PowerAttackTarget);
	TestEqual(
		TEXT("PowerAttack 测试应能读取当前锁定敌人。"),
		TestTargeting->GetCurrentTarget(),
		static_cast<AActor*>(PowerAttackTarget));

	UEscapePowerAttackAbility* PowerAttackAbility = GetMutableDefault<UEscapePowerAttackAbility>();
	if (!TestNotNull(TEXT("PowerAttack 测试 Ability CDO 应能被获取。"), PowerAttackAbility))
	{
		return false;
	}
	const FGameplayAbilitySpecHandle PowerAttackSpecHandle =
		TestASC->GiveAbility(FGameplayAbilitySpec(PowerAttackAbility, 1));
	FGameplayAbilityActorInfo PowerAttackActorInfo;
	PowerAttackActorInfo.InitFromActor(TestOwner, TestOwner, TestASC);
	TestASC->GrantPowerAttackReady(5.f);
	TestTrue(
		TEXT("活体、有效 ASC、距离和角度均满足时 PowerAttack 应允许激活前置。"),
		PowerAttackAbility->CanActivateAbility(PowerAttackSpecHandle, &PowerAttackActorInfo));
	TestTrue(
		TEXT("CanActivateAbility 不应提前消费 PowerAttackReady。"),
		TestASC->HasMatchingGameplayTag(EscapeGameplayTags::Combat_PowerAttackReady));

	UEscapeAbilitySystemComponent* TargetASC = PowerAttackTarget->GetEscapeAbilitySystemComponent();
	UEscapeAttributeSet* TargetAttributes = PowerAttackTarget->GetAbilityAttributeSet();
	if (!TestNotNull(TEXT("PowerAttack 目标必须有项目 ASC。"), TargetASC) ||
		!TestNotNull(TEXT("PowerAttack 目标必须有 AttributeSet。"), TargetAttributes))
	{
		return false;
	}

	TargetAttributes->InitHealth(0.f);
	TestFalse(
		TEXT("Health 归零目标必须拒绝 PowerAttack。"),
		PowerAttackAbility->CanActivateAbility(PowerAttackSpecHandle, &PowerAttackActorInfo));
	TestTrue(
		TEXT("Health 归零拒绝时不得消费 PowerAttackReady。"),
		TestASC->HasMatchingGameplayTag(EscapeGameplayTags::Combat_PowerAttackReady));

	TargetAttributes->InitHealth(TargetAttributes->GetMaxHealth());
	TargetASC->AddLooseGameplayTag(EscapeGameplayTags::Action_State_Dead);
	TestFalse(
		TEXT("带 Dead Tag 的目标必须拒绝 PowerAttack。"),
		PowerAttackAbility->CanActivateAbility(PowerAttackSpecHandle, &PowerAttackActorInfo));
	TestTrue(
		TEXT("Dead Tag 拒绝时不得消费 PowerAttackReady。"),
		TestASC->HasMatchingGameplayTag(EscapeGameplayTags::Combat_PowerAttackReady));
	TargetASC->RemoveLooseGameplayTag(EscapeGameplayTags::Action_State_Dead);

	PowerAttackTarget->SetActorLocation(FVector(200.f, 0.f, 0.f));
	TestFalse(
		TEXT("超出重击距离的目标必须拒绝 PowerAttack。"),
		PowerAttackAbility->CanActivateAbility(PowerAttackSpecHandle, &PowerAttackActorInfo));
	TestTrue(
		TEXT("超距拒绝时不得消费 PowerAttackReady。"),
		TestASC->HasMatchingGameplayTag(EscapeGameplayTags::Combat_PowerAttackReady));

	PowerAttackTarget->SetActorLocation(FVector(20.f, 100.f, 0.f));
	TestFalse(
		TEXT("超出重击前方角度的目标必须拒绝 PowerAttack。"),
		PowerAttackAbility->CanActivateAbility(PowerAttackSpecHandle, &PowerAttackActorInfo));
	TestTrue(
		TEXT("超角拒绝时不得消费 PowerAttackReady。"),
		TestASC->HasMatchingGameplayTag(EscapeGameplayTags::Combat_PowerAttackReady));

	// SceneComponent 是可实例化组件，其继承的无参数 Deactivate 可作为动态死亡委托的可观察接收者。
	UActorComponent* DeathObserver = NewObject<USceneComponent>(TestOwner, NAME_None, RF_Transient);
	if (!TestNotNull(TEXT("死亡事件观察组件应能被创建。"), DeathObserver))
	{
		return false;
	}
	TestAttributes->OnDeathRequested.AddDynamic(DeathObserver, &UActorComponent::Deactivate);
	DeathObserver->Activate(true);
	TestTrue(
		TEXT("致命 Health Effect 必须成功应用。"),
		TestASC->ApplyAttackEffectToTarget(TestASC, TestAttributes->GetHealth() / TestAttributes->GetAttackPower(), 0.f, 0.f));
	TestEqual(TEXT("致命 Health 修改后应归零。"), TestAttributes->GetHealth(), 0.f);
	TestFalse(TEXT("首次 Health 归零必须触发死亡事件。"), DeathObserver->IsActive());

	DeathObserver->Activate(true);
	TestTrue(
		TEXT("归零后的 Health Effect 仍应完成 Clamp。"),
		TestASC->ApplyAttackEffectToTarget(TestASC, 1.f, 0.f, 0.f));
	TestTrue(TEXT("Health 已归零时不能重复广播死亡事件。"), DeathObserver->IsActive());
	TestAttributes->OnDeathRequested.RemoveDynamic(DeathObserver, &UActorComponent::Deactivate);

	TestTrue(
		TEXT("致命 Posture Effect 必须成功应用。"),
		TestASC->ApplyAttackEffectToTarget(TestASC, 0.f, TestAttributes->GetPosture(), 0.f));
	TestEqual(TEXT("Posture 归零后应为零。"), TestAttributes->GetPosture(), 0.f);
	TestTrue(
		TEXT("Posture 归零后必须添加 Executable Tag。"),
		TestASC->HasMatchingGameplayTag(EscapeGameplayTags::State_Status_Executable));

	TestTrue(
		TEXT("Posture 恢复 Effect 必须成功应用。"),
		TestASC->ApplyPostureRecoveryEffect(1.f));
	TestTrue(TEXT("Posture 恢复后应为正数。"), TestAttributes->GetPosture() > 0.f);
	TestFalse(
		TEXT("Posture 恢复为正数后必须移除 Executable Tag。"),
		TestASC->HasMatchingGameplayTag(EscapeGameplayTags::State_Status_Executable));

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FEscapeGASCombatEffectValidationTest,
	"EscapeGame.GAS.CombatEffect.Validation",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FEscapeGASCombatEffectValidationTest::RunTest(const FString& Parameters)
{
	// 此测试只验证输入边界，不依赖 World、Avatar 或动画资产。
	UEscapeAbilitySystemComponent* SourceASC = NewObject<UEscapeAbilitySystemComponent>();
	if (!TestNotNull(TEXT("测试源 ASC 应能被创建。"), SourceASC))
	{
		return false;
	}

	TestFalse(
		TEXT("三个数值均为零时不应创建 Combat Effect。"),
		SourceASC->ApplyAttackEffectToTarget(SourceASC, 0.f, 0.f, 0.f));
	TestFalse(
		TEXT("负数输入被安全 Clamp 后仍不应创建空 Effect。"),
		SourceASC->ApplyAttackEffectToTarget(SourceASC, -1.f, -1.f, -1.f));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FEscapeGASExecutionContractTest,
	"EscapeGame.GAS.Execution.Contract",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FEscapeGASExecutionContractTest::RunTest(const FString& Parameters)
{
	// 处决的资产和 Notify 由 Editor 装配；这里锁定默认规则、父标签和瞬态占用协议。
	UEscapeExecutionAbility* ExecutionAbility = NewObject<UEscapeExecutionAbility>(GetTransientPackage());
	UAN_ExecutionHit* ExecutionHitNotify = NewObject<UAN_ExecutionHit>(GetTransientPackage());
	if (!TestNotNull(TEXT("Execution Ability 应能被 UObject 工厂创建。"), ExecutionAbility) ||
		!TestNotNull(TEXT("Execution Hit Notify 应能被 UObject 工厂创建。"), ExecutionHitNotify))
	{
		return false;
	}

	TestEqual(TEXT("普通目标默认处决伤害应保持 10000。"), ExecutionAbility->ExecutionDamage, 10000.f);
	TestEqual(TEXT("Boss 默认处决伤害比例应为 15%。"), ExecutionAbility->BossExecutionHealthFraction, 0.15f);
	TestEqual(TEXT("默认处决距离应为 180 Unreal Units。"), ExecutionAbility->MaxExecutionDistance, 180.f);
	TestEqual(TEXT("默认处决前方角度应为 70 度。"), ExecutionAbility->MaxExecutionAngle, 70.f);
	TestEqual(TEXT("默认处决对位间距应为 120 Unreal Units。"), ExecutionAbility->AlignmentDistance, 120.f);
	TestTrue(TEXT("Execution Ability 必须带 Ability.Combat.Execution 标签。"),
		ExecutionAbility->GetAssetTags().HasTag(EscapeGameplayTags::Ability_Combat_Execution));
	TestTrue(TEXT("Execution Ability 必须可按层级匹配 Ability.Combat 父标签。"),
		ExecutionAbility->GetAssetTags().HasTag(EscapeGameplayTags::Ability_Combat));
	TestTrue(TEXT("Ability.Combat 父标签必须有效。"), EscapeGameplayTags::Ability_Combat.GetTag().IsValid());
	TestEqual(TEXT("Execution Hit Notify 名称应统一为中文。"), ExecutionHitNotify->GetNotifyName_Implementation(), FString(TEXT("处决命中")));

	UANS_CombatWindow* MoveCancelWindow = NewObject<UANS_CombatWindow>(GetTransientPackage());
	MoveCancelWindow->WindowTag = EscapeGameplayTags::Window_Combat_MoveCancel;
	TestEqual(TEXT("MoveCancel 窗口显示名应为中文。"), MoveCancelWindow->GetNotifyName_Implementation(), FString(TEXT("移动取消窗口")));
	MoveCancelWindow->WindowTag = EscapeGameplayTags::Window_Combat_DodgeIFrame;
	TestEqual(TEXT("DodgeIFrame 窗口显示名应为中文。"), MoveCancelWindow->GetNotifyName_Implementation(), FString(TEXT("闪避无敌帧")));
	MoveCancelWindow->WindowTag = EscapeGameplayTags::Window_Combat_Parry;
	TestEqual(TEXT("Parry 窗口显示名应为中文。"), MoveCancelWindow->GetNotifyName_Implementation(), FString(TEXT("弹反判定窗口")));

	UANS_ComboWindow* ComboWindow = NewObject<UANS_ComboWindow>(GetTransientPackage());
	TestEqual(TEXT("ComboWindow 显示名应为中文。"), ComboWindow->GetNotifyName_Implementation(), FString(TEXT("连段输入窗口（即时）")));

	UANS_MeleeWeaponDetection* MeleeWindow = NewObject<UANS_MeleeWeaponDetection>(GetTransientPackage());
	TestEqual(TEXT("MeleeWeaponDetection 显示名应为中文。"), MeleeWindow->GetNotifyName_Implementation(), FString(TEXT("近战武器检测")));

	UAN_ApplyBuff* ApplyBuffNotify = NewObject<UAN_ApplyBuff>(GetTransientPackage());
	TestEqual(TEXT("ApplyBuff 显示名应为中文。"), ApplyBuffNotify->GetNotifyName_Implementation(), FString(TEXT("施加增益")));

	UAN_UsePotion* UsePotionNotify = NewObject<UAN_UsePotion>(GetTransientPackage());
	TestEqual(TEXT("UsePotion 显示名应为中文。"), UsePotionNotify->GetNotifyName_Implementation(), FString(TEXT("使用药水")));

	UAN_CombatTrace* TraceNotify = NewObject<UAN_CombatTrace>(GetTransientPackage());
	TestEqual(TEXT("CombatTrace 默认显示名应为中文。"), TraceNotify->GetNotifyName_Implementation(), FString(TEXT("攻击检测（默认）")));
	TraceNotify->DamageSourceBone = FName(TEXT("WeaponSocket"));
	TestEqual(TEXT("CombatTrace 带插槽显示名应为中文。"), TraceNotify->GetNotifyName_Implementation(), FString(TEXT("攻击检测（WeaponSocket）")));

	UEscapeAbilitySystemComponent* FirstASC = NewObject<UEscapeAbilitySystemComponent>(GetTransientPackage());
	UEscapeAbilitySystemComponent* SecondASC = NewObject<UEscapeAbilitySystemComponent>(GetTransientPackage());
	if (!TestNotNull(TEXT("处决占用测试需要第一个 ASC。"), FirstASC) ||
		!TestNotNull(TEXT("处决占用测试需要第二个 ASC。"), SecondASC))
	{
		return false;
	}
	TestTrue(TEXT("第一个 ASC 应接受处决占用。"), FirstASC->TryReserveExecution(ExecutionAbility));
	TestTrue(TEXT("处决占用后应能查询锁定状态。"), FirstASC->IsExecutionLocked());
	TestFalse(TEXT("同一 ASC 不得重复接受第二次处决占用。"), FirstASC->TryReserveExecution(NewObject<UEscapeExecutionAbility>(GetTransientPackage())));
	TestTrue(TEXT("第二个参与者 ASC 应能共享同一个处决实例。"), SecondASC->TryReserveExecution(ExecutionAbility));
	FirstASC->ReleaseExecution(ExecutionAbility);
	SecondASC->ReleaseExecution(ExecutionAbility);
	TestFalse(TEXT("释放后第一个 ASC 不应残留处决锁。"), FirstASC->IsExecutionLocked());
	TestFalse(TEXT("释放后第二个 ASC 不应残留处决锁。"), SecondASC->IsExecutionLocked());

	// 目标门禁使用独立 World 夹具，避免跨 Automation 测试复用局部状态。
	UWorld* ExecutionTestWorld = UWorld::CreateWorld(EWorldType::Game, false);
	if (!TestNotNull(TEXT("处决目标门禁测试 World 应能被创建。"), ExecutionTestWorld))
	{
		return false;
	}
	if (!TestNotNull(TEXT("Automation 测试必须具有 GEngine。"), GEngine))
	{
		ExecutionTestWorld->DestroyWorld(false);
		return false;
	}

	FWorldContext& ExecutionWorldContext = GEngine->CreateNewWorldContext(EWorldType::Game);
	ExecutionWorldContext.SetCurrentWorld(ExecutionTestWorld);
	bool bExecutionWorldBegunPlay = false;
	AActor* ExecutionOwner = nullptr;
	AAICharacter_1* ExecutionTarget = nullptr;
	ON_SCOPE_EXIT
	{
		if (IsValid(ExecutionTarget))
		{
			ExecutionTarget->Destroy();
		}
		if (IsValid(ExecutionOwner))
		{
			ExecutionOwner->Destroy();
		}
		if (bExecutionWorldBegunPlay)
		{
			ExecutionTestWorld->EndPlay(EEndPlayReason::Quit);
		}
		GEngine->DestroyWorldContext(ExecutionTestWorld);
		ExecutionTestWorld->DestroyWorld(false);
	};

	const FURL ExecutionWorldUrl;
	ExecutionTestWorld->InitializeActorsForPlay(ExecutionWorldUrl);
	ExecutionTestWorld->BeginPlay();
	bExecutionWorldBegunPlay = true;

	FActorSpawnParameters ExecutionSpawnParameters;
	ExecutionSpawnParameters.ObjectFlags = RF_Transient;
	ExecutionOwner = ExecutionTestWorld->SpawnActor<AActor>(
		AActor::StaticClass(), FTransform::Identity, ExecutionSpawnParameters);
	if (!TestNotNull(TEXT("处决目标门禁测试必须生成 Owner。"), ExecutionOwner))
	{
		return false;
	}
	ExecutionOwner->SetActorRotation(FRotator::ZeroRotator);

	UEscapeAbilitySystemComponent* ExecutionOwnerASC =
		NewObject<UEscapeAbilitySystemComponent>(ExecutionOwner, NAME_None, RF_Transient);
	UEscapeAttributeSet* ExecutionOwnerAttributes =
		NewObject<UEscapeAttributeSet>(ExecutionOwner, NAME_None, RF_Transient);
	if (!TestNotNull(TEXT("处决目标门禁测试 Owner ASC 应能被创建。"), ExecutionOwnerASC) ||
		!TestNotNull(TEXT("处决目标门禁测试 Owner AttributeSet 应能被创建。"), ExecutionOwnerAttributes))
	{
		return false;
	}
	ExecutionOwner->AddOwnedComponent(ExecutionOwnerASC);
	ExecutionOwnerASC->RegisterComponent();
	ExecutionOwnerASC->AddAttributeSetSubobject(ExecutionOwnerAttributes);
	ExecutionOwnerASC->InitializeAbilityActorInfo(ExecutionOwner, ExecutionOwner);

	FTransform ExecutionTargetTransform(FRotator::ZeroRotator, FVector(80.f, 0.f, 0.f));
	ExecutionTarget = ExecutionTestWorld->SpawnActor<AAICharacter_1>(
		AAICharacter_1::StaticClass(), ExecutionTargetTransform, ExecutionSpawnParameters);
	if (!TestNotNull(TEXT("处决目标门禁测试必须生成敌人目标。"), ExecutionTarget))
	{
		return false;
	}
	UEscapeAbilitySystemComponent* ExecutionTargetASC = ExecutionTarget->GetEscapeAbilitySystemComponent();
	UEscapeAttributeSet* ExecutionTargetAttributes = ExecutionTarget->GetAbilityAttributeSet();
	if (!TestNotNull(TEXT("处决目标必须具有项目 ASC。"), ExecutionTargetASC) ||
		!TestNotNull(TEXT("处决目标必须具有 AttributeSet。"), ExecutionTargetAttributes))
	{
		return false;
	}
	ExecutionTargetAttributes->InitMaxHealth(100.f);
	ExecutionTargetAttributes->InitHealth(100.f);

	UEscapeExecutionAbility* TargetGateAbility =
		NewObject<UEscapeExecutionAbility>(ExecutionOwner, NAME_None, RF_Transient);
	if (!TestNotNull(TEXT("处决目标门禁测试 Ability 应能被创建。"), TargetGateAbility))
	{
		return false;
	}
	FGameplayAbilityActorInfo ExecutionActorInfo;
	ExecutionActorInfo.InitFromActor(ExecutionOwner, ExecutionOwner, ExecutionOwnerASC);
	FGameplayAbilityActivationInfo ExecutionActivationInfo;
	TargetGateAbility->SetCurrentInfo(
		FGameplayAbilitySpecHandle(), &ExecutionActorInfo, ExecutionActivationInfo);

	ExecutionTargetASC->RemoveLooseGameplayTag(EscapeGameplayTags::Action_State_Dead);
	ExecutionTargetASC->AddLooseGameplayTag(EscapeGameplayTags::State_Status_Executable);
	TestTrue(TEXT("活体、Executable、距离和角度合法时应允许处决。"), TargetGateAbility->CanExecuteTarget(ExecutionTarget));
	ExecutionTargetASC->RemoveLooseGameplayTag(EscapeGameplayTags::State_Status_Executable);
	TestFalse(TEXT("没有 Executable 时不得处决。"), TargetGateAbility->CanExecuteTarget(ExecutionTarget));
	ExecutionTargetASC->AddLooseGameplayTag(EscapeGameplayTags::State_Status_Executable);
	ExecutionTargetASC->AddLooseGameplayTag(EscapeGameplayTags::Action_State_Dead);
	TestFalse(TEXT("带 Dead Tag 时不得处决。"), TargetGateAbility->CanExecuteTarget(ExecutionTarget));
	ExecutionTargetASC->RemoveLooseGameplayTag(EscapeGameplayTags::Action_State_Dead);
	ExecutionTarget->SetActorLocation(FVector(500.f, 0.f, 0.f));
	TestFalse(TEXT("超出距离时不得处决。"), TargetGateAbility->CanExecuteTarget(ExecutionTarget));
	ExecutionTarget->SetActorLocation(FVector(20.f, 100.f, 0.f));
	TestFalse(TEXT("超出前方角度时不得处决。"), TargetGateAbility->CanExecuteTarget(ExecutionTarget));

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FEscapeCombatBenchmarkProfileTierTest,
	"EscapeGame.CombatBenchmark.ProfileTiers",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FEscapeCombatBenchmarkProfileTierTest::RunTest(const FString& Parameters)
{
	// 逐一验证固定档位映射，并确认自定义数量始终至少为一个敌人。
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

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FEscapeCombatGameplayTagsContractTest,
	"EscapeGame.GAS.CombatTags.Contract",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FEscapeCombatGameplayTagsContractTest::RunTest(const FString& Parameters)
{
	// 汇总跨模块依赖的核心 Tag，任何拼写或注册遗漏都会在此处暴露。
	const FGameplayTag Tags[] = {
		EscapeGameplayTags::Ability_Combat_LightCombo,
		EscapeGameplayTags::Ability_Combat_PowerAttack,
		EscapeGameplayTags::Ability_Combat_Dodge,
		EscapeGameplayTags::Ability_Combat_Parry,
		EscapeGameplayTags::Ability_Combat_Execution,
		EscapeGameplayTags::Ability_Combat_BossAttack,
		EscapeGameplayTags::Window_Combat_DodgeIFrame,
		EscapeGameplayTags::Window_Combat_DodgeCancel,
		EscapeGameplayTags::Window_Combat_Parry,
		EscapeGameplayTags::Window_Combat_AttackTrace,
		EscapeGameplayTags::Combat_PowerAttackReady,
		EscapeGameplayTags::Data_SetByCaller_PostureRecovery,
		EscapeGameplayTags::State_Status_Executable,
		EscapeGameplayTags::Boss_Phase_2,
		EscapeGameplayTags::Boss_Phase_3};

	for (const FGameplayTag& Tag : Tags)
	{
		TestTrue(FString::Printf(TEXT("GameplayTag [%s] 必须有效。"), *Tag.ToString()), Tag.IsValid());
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FEscapeGASRespawnAttributeInvariantTest,
	"EscapeGame.GAS.RespawnAndSecondDeathInvariant",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FEscapeGASRespawnAttributeInvariantTest::RunTest(const FString& Parameters)
{
	if (!TestNotNull(TEXT("复活不变量测试需要 GEngine。"), GEngine))
	{
		return false;
	}

	UWorld* TestWorld = UWorld::CreateWorld(EWorldType::Game, false);
	if (!TestNotNull(TEXT("复活不变量测试应能创建临时 World。"), TestWorld))
	{
		return false;
	}
	FWorldContext& WorldContext = GEngine->CreateNewWorldContext(EWorldType::Game);
	WorldContext.SetCurrentWorld(TestWorld);

	AActor* TestAttacker = nullptr;
	AAICharacter_1* TestVictim = nullptr;
	bool bBegunPlay = false;
	ON_SCOPE_EXIT
	{
		if (IsValid(TestVictim))
		{
			TestVictim->Destroy();
		}
		if (IsValid(TestAttacker))
		{
			TestAttacker->Destroy();
		}
		if (bBegunPlay)
		{
			TestWorld->EndPlay(EEndPlayReason::Quit);
		}
		GEngine->DestroyWorldContext(TestWorld);
		TestWorld->DestroyWorld(false);
	};

	const FURL WorldUrl;
	TestWorld->InitializeActorsForPlay(WorldUrl);
	TestWorld->BeginPlay();
	bBegunPlay = true;

	FActorSpawnParameters SpawnParams;
	SpawnParams.ObjectFlags = RF_Transient;
	TestAttacker = TestWorld->SpawnActor<AActor>(AActor::StaticClass(), FTransform::Identity, SpawnParams);
	TestVictim = TestWorld->SpawnActor<AAICharacter_1>(AAICharacter_1::StaticClass(), FTransform::Identity, SpawnParams);
	if (!TestNotNull(TEXT("攻击者夹具有效"), TestAttacker) ||
		!TestNotNull(TEXT("受击者夹具有效"), TestVictim))
	{
		return false;
	}

	UEscapeAbilitySystemComponent* AttackerASC = NewObject<UEscapeAbilitySystemComponent>(TestAttacker, NAME_None, RF_Transient);
	UEscapeAttributeSet* AttackerAttributes = NewObject<UEscapeAttributeSet>(TestAttacker, NAME_None, RF_Transient);
	TestAttacker->AddOwnedComponent(AttackerASC);
	AttackerASC->RegisterComponent();
	AttackerASC->AddAttributeSetSubobject(AttackerAttributes);
	AttackerASC->InitializeAbilityActorInfo(TestAttacker, TestAttacker);
	AttackerAttributes->InitAttackPower(150.f);
	AttackerAttributes->InitCriticalChance(0.f);
	AttackerAttributes->InitCriticalDamage(150.f);

	UEscapeAbilitySystemComponent* VictimASC = TestVictim->GetEscapeAbilitySystemComponent();
	UEscapeAttributeSet* VictimAttributes = TestVictim->GetAbilityAttributeSet();
	UCombatActionArbiterComponent* VictimArbiter = TestVictim->CombatArbiterComp;
	if (!TestNotNull(TEXT("受击者 ASC 有效"), VictimASC) ||
		!TestNotNull(TEXT("受击者 AttributeSet 有效"), VictimAttributes) ||
		!TestNotNull(TEXT("受击者 Arbiter 有效"), VictimArbiter))
	{
		return false;
	}

	VictimAttributes->InitMaxHealth(100.f);
	VictimAttributes->InitHealth(100.f);
	VictimAttributes->InitMaxStamina(100.f);
	VictimAttributes->InitStamina(100.f);
	VictimAttributes->InitMaxPosture(50.f);
	VictimAttributes->InitPosture(50.f);
	VictimAttributes->InitDefense(0.f);

	// 推进一次初始帧完成组件缓存与仲裁器对 AttributeSet::OnDeathRequested 的自洽订阅（无 GameMode 测试世界不自动触发 BeginPlay）。
	VictimArbiter->StepFSMFrame(0.f);

	// 1. 首次击破架势并致死：应挂起 State.Status.Executable 且首次广播 OnDeathRequested 驱动进入 Dead。
	TestTrue(TEXT("首次致命攻击 Effect 应成功应用。"),
		AttackerASC->ApplyAttackEffectToTarget(VictimASC, 1.0f, 60.0f, 0.0f));
	TestEqual(TEXT("首次受击后 Posture 应钳制归零。"), VictimAttributes->GetPosture(), 0.f);
	TestTrue(TEXT("Posture 归零后必须自动同步 State.Status.Executable 标签。"),
		VictimASC->HasMatchingGameplayTag(EscapeGameplayTags::State_Status_Executable));
	TestEqual(TEXT("首次致死后 Health 应归零。"), VictimAttributes->GetHealth(), 0.f);
	TestTrue(TEXT("首次致死后 AttributeSet 必须标记死亡广播已完成。"),
		VictimAttributes->HasBroadcastDeathRequested());
	TestEqual(TEXT("首次 OnDeathRequested 广播应驱动仲裁器进入 Dead 主态。"),
		VictimArbiter->GetMasterState(), EMasterCombatState::Dead);

	// 2. 模拟 ResetForRespawn 直接恢复满属性并复位状态机：PostAttributeChange 必须立刻清 Executable 与死亡广播锁。
	VictimAttributes->SetHealth(VictimAttributes->GetMaxHealth());
	VictimAttributes->SetStamina(VictimAttributes->GetMaxStamina());
	VictimAttributes->SetPosture(VictimAttributes->GetMaxPosture());
	VictimArbiter->ResetForRespawn();

	TestEqual(TEXT("复活后 Health 应恢复至 MaxHealth。"), VictimAttributes->GetHealth(), 100.f);
	TestEqual(TEXT("复活后 Posture 应恢复至 MaxPosture。"), VictimAttributes->GetPosture(), 50.f);
	TestFalse(TEXT("ResetForRespawn 调 SetPosture 后必须立即清除 State.Status.Executable 标签。"),
		VictimASC->HasMatchingGameplayTag(EscapeGameplayTags::State_Status_Executable));
	TestFalse(TEXT("ResetForRespawn 调 SetHealth(>0) 后必须复位死亡广播锁。"),
		VictimAttributes->HasBroadcastDeathRequested());
	TestEqual(TEXT("ResetForRespawn 后主态应回归 Idle。"),
		VictimArbiter->GetMasterState(), EMasterCombatState::Idle);

	// 3. 二次致死验证：OnDeathRequested 必须再次正常广播并驱动仲裁器重新进入 Dead。
	TestTrue(TEXT("二次致命攻击 Effect 应成功应用。"),
		AttackerASC->ApplyAttackEffectToTarget(VictimASC, 1.0f, 0.0f, 0.0f));
	TestEqual(TEXT("二次致死后 Health 应再次归零。"), VictimAttributes->GetHealth(), 0.f);
	TestTrue(TEXT("二次致死后死亡广播锁应再次置位。"), VictimAttributes->HasBroadcastDeathRequested());
	TestEqual(TEXT("二次致死 OnDeathRequested 必须正常广播并再次驱动仲裁器进入 Dead。"),
		VictimArbiter->GetMasterState(), EMasterCombatState::Dead);

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FEscapeGASInvincibleStaminaCostTest,
	"EscapeGame.GAS.InvincibleStaminaConsumption",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FEscapeGASInvincibleStaminaCostTest::RunTest(const FString& Parameters)
{
	if (!TestNotNull(TEXT("无敌扣耐测试需要 GEngine。"), GEngine))
	{
		return false;
	}

	UWorld* TestWorld = UWorld::CreateWorld(EWorldType::Game, false);
	if (!TestNotNull(TEXT("无敌扣耐测试应能创建临时 World。"), TestWorld))
	{
		return false;
	}
	FWorldContext& WorldContext = GEngine->CreateNewWorldContext(EWorldType::Game);
	WorldContext.SetCurrentWorld(TestWorld);

	AActor* TestActor = nullptr;
	bool bBegunPlay = false;
	ON_SCOPE_EXIT
	{
		if (IsValid(TestActor))
		{
			TestActor->Destroy();
		}
		if (bBegunPlay)
		{
			TestWorld->EndPlay(EEndPlayReason::Quit);
		}
		GEngine->DestroyWorldContext(TestWorld);
		TestWorld->DestroyWorld(false);
	};

	const FURL WorldUrl;
	TestWorld->InitializeActorsForPlay(WorldUrl);
	TestWorld->BeginPlay();
	bBegunPlay = true;

	FActorSpawnParameters SpawnParams;
	SpawnParams.ObjectFlags = RF_Transient;
	TestActor = TestWorld->SpawnActor<AActor>(AActor::StaticClass(), FTransform::Identity, SpawnParams);
	if (!TestNotNull(TEXT("测试夹具 Actor 有效"), TestActor))
	{
		return false;
	}

	UEscapeAbilitySystemComponent* ASC = NewObject<UEscapeAbilitySystemComponent>(TestActor, NAME_None, RF_Transient);
	UEscapeAttributeSet* Attributes = NewObject<UEscapeAttributeSet>(TestActor, NAME_None, RF_Transient);
	TestActor->AddOwnedComponent(ASC);
	ASC->RegisterComponent();
	ASC->AddAttributeSetSubobject(Attributes);
	ASC->InitializeAbilityActorInfo(TestActor, TestActor);

	Attributes->InitMaxHealth(100.f);
	Attributes->InitHealth(100.f);
	Attributes->InitMaxStamina(100.f);
	Attributes->InitStamina(80.f);
	Attributes->InitMaxPosture(100.f);
	Attributes->InitPosture(100.f);
	Attributes->InitAttackPower(40.f);
	Attributes->InitDefense(0.f);
	Attributes->InitCriticalChance(0.f);
	Attributes->InitCriticalDamage(150.f);

	// 1. 挂起 State.Status.Invincible：验证攻击伤害与架势伤害仍严格被无敌标签拦截。
	ASC->AddLooseGameplayTag(EscapeGameplayTags::State_Status_Invincible);
	ASC->ApplyAttackEffectToTarget(ASC, 1.0f, 30.f, 0.f);
	TestEqual(TEXT("无敌状态下攻击 Effect 不得扣除 Health。"), Attributes->GetHealth(), 100.f);
	TestEqual(TEXT("无敌状态下攻击 Effect 不得扣除 Posture。"), Attributes->GetPosture(), 100.f);

	// 2. 独立 UEscapeStaminaCostEffect 管线：在 State.Status.Invincible 下必须准确扣减耐力。
	TestTrue(TEXT("无敌帧内 ConsumeStamina(15) 必须返回 true。"), ASC->ConsumeStamina(15.f));
	TestTrue(TEXT("无敌帧内耐力必须准确从 80 扣至 65。"),
		FMath::IsNearlyEqual(Attributes->GetStamina(), 65.f, KINDA_SMALL_NUMBER));

	TestTrue(TEXT("连续第二次 ConsumeStamina(20) 必须返回 true。"), ASC->ConsumeStamina(20.f));
	TestTrue(TEXT("连续扣耐后耐力必须准确扣至 45。"),
		FMath::IsNearlyEqual(Attributes->GetStamina(), 45.f, KINDA_SMALL_NUMBER));

	// 3. 边界参数校验与 Roll 正交状态标签校验。
	TestTrue(TEXT("ConsumeStamina(0) 应为安全空操作并返回 true。"), ASC->ConsumeStamina(0.f));
	TestFalse(TEXT("负数耐力消耗必须被拒绝。"), ASC->ConsumeStamina(-10.f));
	TestFalse(TEXT("NaN 耐力消耗必须被拒绝。"), ASC->ConsumeStamina(std::numeric_limits<float>::quiet_NaN()));
	TestTrue(TEXT("非法扣耐不得改动当前耐力值（仍为 45）。"),
		FMath::IsNearlyEqual(Attributes->GetStamina(), 45.f, KINDA_SMALL_NUMBER));

	const UEscapeRollAbility* RollCDO = GetDefault<UEscapeRollAbility>();
	TestTrue(TEXT("Roll 能力必须持有 Action.State.Rolling。"),
		RollCDO->GetActivationOwnedTagsForArbiter().HasTagExact(EscapeGameplayTags::Action_State_Rolling));
	TestFalse(TEXT("Roll 能力不得混入 Action.State.Dodging（保持状态标签正交）。"),
		RollCDO->GetActivationOwnedTagsForArbiter().HasTagExact(EscapeGameplayTags::Action_State_Dodging));

	return true;
}
