#include "Modules/ModuleManager.h"

#include "AI/AICharacter_1.h"
#include "AttributeSet.h"
#include "Combat/Debug/CombatDebugSubsystem.h"
#include "Combat/GAS/EscapeAbilitySystemComponent.h"
#include "Combat/GAS/EscapeAttributeSet.h"
#include "EscapeAttributeDataCustomization.h"
#include "EscapeEnemyDetailsCustomization.h"
#include "ISettingsModule.h"
#include "PropertyEditorModule.h"
#include "PropertyHandle.h"
#include "UObject/UObjectGlobals.h"
#include "UObject/UnrealType.h"

/** 只定制项目属性集的数值，避免改变其他插件或引擎属性集的详情面板。 */
class FEscapeAttributeDataIdentifier : public IPropertyTypeIdentifier
{
public:
	virtual bool IsPropertyTypeCustomized(const IPropertyHandle& PropertyHandle) const override
	{
		const FProperty* Property = PropertyHandle.GetProperty();
		const UClass* OwnerClass = Property ? Property->GetOwnerClass() : nullptr;
		return OwnerClass && OwnerClass->IsChildOf(UEscapeAttributeSet::StaticClass());
	}
};

class FEscapeGameEditorModule : public IModuleInterface
{
public:
	virtual void StartupModule() override
	{
		// 原生世界子系统没有蓝图默认值面板，直接将其默认对象注册到项目设置。
		ISettingsModule& Settings = FModuleManager::LoadModuleChecked<ISettingsModule>(TEXT("Settings"));
		Settings.RegisterSettings(TEXT("Project"), TEXT("Game"), TEXT("CombatDebug"),
			NSLOCTEXT("EscapeGameEditor", "CombatDebugSettingsName", "战斗调试"),
			NSLOCTEXT("EscapeGameEditor", "CombatDebugSettingsDescription", "设置战斗调试显示的默认开关；修改后在下次开始运行时生效。"),
			GetMutableDefault<UCombatDebugSubsystem>());

		FPropertyEditorModule& PropertyEditor = FModuleManager::LoadModuleChecked<FPropertyEditorModule>(TEXT("PropertyEditor"));
		AttributeDataIdentifier = MakeShared<FEscapeAttributeDataIdentifier>();
		RegisteredAttributeDataStructName = FGameplayAttributeData::StaticStruct()->GetFName();
		RegisteredEnemyClassName = AAICharacter_1::StaticClass()->GetFName();
		RegisteredAbilitySystemClassName = UEscapeAbilitySystemComponent::StaticClass()->GetFName();

		PropertyEditor.RegisterCustomPropertyTypeLayout(
			FGameplayAttributeData::StaticStruct()->GetFName(),
			FOnGetPropertyTypeCustomizationInstance::CreateStatic(&FEscapeAttributeDataCustomization::MakeInstance),
			AttributeDataIdentifier);
		PropertyEditor.RegisterCustomClassLayout(
			AAICharacter_1::StaticClass()->GetFName(),
			FOnGetDetailCustomizationInstance::CreateStatic(&FEscapeEnemyDetailsCustomization::MakeInstance));
		PropertyEditor.RegisterCustomClassLayout(
			UEscapeAbilitySystemComponent::StaticClass()->GetFName(),
			FOnGetDetailCustomizationInstance::CreateStatic(&FEscapeEnemyDetailsCustomization::MakeInstance));
		PropertyEditor.NotifyCustomizationModuleChanged();
	}

	virtual void ShutdownModule() override
	{
		if (ISettingsModule* Settings = FModuleManager::GetModulePtr<ISettingsModule>(TEXT("Settings")))
		{
			Settings->UnregisterSettings(TEXT("Project"), TEXT("Game"), TEXT("CombatDebug"));
		}

		if (FModuleManager::Get().IsModuleLoaded(TEXT("PropertyEditor")))
		{
			FPropertyEditorModule& PropertyEditor = FModuleManager::GetModuleChecked<FPropertyEditorModule>(TEXT("PropertyEditor"));
			const FName AttributeDataStructName = UObjectInitialized()
				? FGameplayAttributeData::StaticStruct()->GetFName()
				: RegisteredAttributeDataStructName;
			const FName EnemyClassName = UObjectInitialized()
				? AAICharacter_1::StaticClass()->GetFName()
				: RegisteredEnemyClassName;
			const FName AbilitySystemClassName = UObjectInitialized()
				? UEscapeAbilitySystemComponent::StaticClass()->GetFName()
				: RegisteredAbilitySystemClassName;

			PropertyEditor.UnregisterCustomPropertyTypeLayout(AttributeDataStructName, AttributeDataIdentifier);
			PropertyEditor.UnregisterCustomClassLayout(EnemyClassName);
			PropertyEditor.UnregisterCustomClassLayout(AbilitySystemClassName);
			PropertyEditor.NotifyCustomizationModuleChanged();
		}
		AttributeDataIdentifier.Reset();
	}

private:
	/** 保存定制标识，卸载模块时精确注销当前注册项。 */
	TSharedPtr<IPropertyTypeIdentifier> AttributeDataIdentifier;

	/** 缓存已注册的 FGameplayAttributeData 结构体名，供 UObject 卸载后的安全兜底注销。 */
	FName RegisteredAttributeDataStructName = NAME_None;

	/** 缓存已注册的敌人基类反射名，供 UObject 卸载后的安全兜底注销。 */
	FName RegisteredEnemyClassName = NAME_None;

	/** 缓存已注册的项目 ASC 类反射名，供 UObject 卸载后的安全兜底注销。 */
	FName RegisteredAbilitySystemClassName = NAME_None;
};

IMPLEMENT_MODULE(FEscapeGameEditorModule, EscapeGameEditor)
