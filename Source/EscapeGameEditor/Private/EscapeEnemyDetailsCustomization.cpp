#include "EscapeEnemyDetailsCustomization.h"

#include "AI/AICharacter_1.h"
#include "Combat/GAS/Abilities/EscapeBossAttackAbility.h"
#include "Combat/GAS/Abilities/EscapeEnemyMeleeAbility.h"
#include "Combat/GAS/EscapeAbilitySystemComponent.h"
#include "Combat/GAS/EscapeAttributeSet.h"
#include "DetailCategoryBuilder.h"
#include "DetailLayoutBuilder.h"
#include "DetailWidgetRow.h"
#include "Engine/Blueprint.h"
#include "Engine/World.h"
#include "IDetailPropertyRow.h"
#include "IPropertyUtilities.h"
#include "Kismet2/BlueprintEditorUtils.h"
#include "PropertyHandle.h"
#include "Widgets/Text/STextBlock.h"

namespace
{
	void AddNote(IDetailCategoryBuilder& Category, const FText& Text)
	{
		Category.AddCustomRow(Text).WholeRowContent()
		[
			SNew(STextBlock).Text(Text).AutoWrapText(true)
		];
	}

	IDetailPropertyRow* AddSourceProperty(
		IDetailCategoryBuilder& Category,
		UObject* Source,
		FName PropertyName,
		bool bEditable,
		UBlueprint* Blueprint,
		const FSimpleDelegate& OnPostValueChanged = FSimpleDelegate())
	{
		IDetailPropertyRow* Row = Category.AddExternalObjectProperty({Source}, PropertyName);
		if (!Row)
		{
			return nullptr;
		}
		Row->IsEnabled(bEditable);
		if (const TSharedPtr<IPropertyHandle> Handle = Row->GetPropertyHandle())
		{
			// 外部对象保留原生撤销和默认值传播，同时串联蓝图脏标记与附加回调（如强制刷新），防止单播委托被后续覆盖。
			const TWeakObjectPtr<UBlueprint> WeakBlueprint(Blueprint);
			const FSimpleDelegate OnChanged = FSimpleDelegate::CreateLambda([WeakBlueprint, OnPostValueChanged]()
			{
				if (UBlueprint* ChangedBlueprint = WeakBlueprint.Get())
				{
					FBlueprintEditorUtils::MarkBlueprintAsModified(ChangedBlueprint);
				}
				OnPostValueChanged.ExecuteIfBound();
			});
			Handle->SetOnPropertyValueChanged(OnChanged);
			Handle->SetOnChildPropertyValueChanged(OnChanged);
		}
		return Row;
	}
}

TSharedRef<IDetailCustomization> FEscapeEnemyDetailsCustomization::MakeInstance()
{
	return MakeShared<FEscapeEnemyDetailsCustomization>();
}

void FEscapeEnemyDetailsCustomization::CustomizeDetails(IDetailLayoutBuilder& DetailBuilder)
{
	TArray<TWeakObjectPtr<UObject>> Objects;
	DetailBuilder.GetObjectsBeingCustomized(Objects);
	if (Objects.Num() != 1)
	{
		return;
	}
	UObject* Selected = Objects[0].Get();
	AAICharacter_1* Enemy = Cast<AAICharacter_1>(Selected);
	if (const UEscapeAbilitySystemComponent* Component = Cast<UEscapeAbilitySystemComponent>(Selected))
	{
		Enemy = Cast<AAICharacter_1>(Component->GetOwner());
	}
	if (!Enemy)
	{
		return;
	}
	// 蓝图预览角色不保存配置，始终编辑当前蓝图的默认对象。
	if (Enemy->GetWorld() && Enemy->GetWorld()->WorldType == EWorldType::EditorPreview)
	{
		Enemy = Enemy->GetClass()->GetDefaultObject<AAICharacter_1>();
	}
	const bool bEditingDefaults = Enemy->IsTemplate();
	UBlueprint* EnemyBlueprint = UBlueprint::GetBlueprintFromClass(Enemy->GetClass());
	IDetailCategoryBuilder& Attributes = DetailBuilder.EditCategory(TEXT("EscapeEnemyAttributes"),
		NSLOCTEXT("EscapeEnemyDetails", "Attributes", "敌人初始属性"), ECategoryPriority::Important);
	Attributes.InitiallyCollapsed(false);
	AddNote(Attributes, bEditingDefaults
		? NSLOCTEXT("EscapeEnemyDetails", "DefaultsNote", "直接编辑此敌人的 AttributeSet 默认值。开局满血时，当前生命值与最大生命值都要填写。")
		: NSLOCTEXT("EscapeEnemyDetails", "InstanceNote", "初始属性在敌人蓝图的类默认值中编辑。此处只显示当前实例的数值。"));
	if (UEscapeAttributeSet* AttributeSet = Enemy->GetAbilityAttributeSet())
	{
		for (TFieldIterator<FStructProperty> Property(UEscapeAttributeSet::StaticClass()); Property; ++Property)
		{
			if (Property->Struct == FGameplayAttributeData::StaticStruct() && Property->HasAnyPropertyFlags(CPF_Edit))
			{
				AddSourceProperty(Attributes, AttributeSet, Property->GetFName(), bEditingDefaults, EnemyBlueprint);
			}
		}
	}

	IDetailCategoryBuilder& Attacks = DetailBuilder.EditCategory(TEXT("EscapeEnemyAttacks"),
		NSLOCTEXT("EscapeEnemyDetails", "Attacks", "敌人攻击配置"), ECategoryPriority::Important);
	Attacks.InitiallyCollapsed(false);
	AddNote(Attacks, NSLOCTEXT("EscapeEnemyDetails", "SharedAbilityNote",
		"以下配置修改攻击能力蓝图，影响使用同一能力的敌人。修改后请保存该能力蓝图或使用“全部保存”。架势伤害是此敌人命中目标时扣除的目标架势。"));

	// 切换或增删能力后刷新外部配置，避免继续编辑已经移除的能力。
	const TWeakPtr<IPropertyUtilities> WeakUtilities(DetailBuilder.GetPropertyUtilities());
	const FSimpleDelegate Refresh = FSimpleDelegate::CreateLambda([WeakUtilities]()
	{
		if (const TSharedPtr<IPropertyUtilities> Utilities = WeakUtilities.Pin())
		{
			Utilities->RequestForceRefresh();
		}
	});

	if (Cast<AAICharacter_1>(Selected))
	{
		TSharedPtr<IPropertyHandle> StartupHandle = DetailBuilder.GetProperty(GET_MEMBER_NAME_CHECKED(AAICharacter_1, StartupAbilities));
		DetailBuilder.HideProperty(StartupHandle);
		Attacks.AddProperty(StartupHandle);
		if (StartupHandle.IsValid())
		{
			StartupHandle->SetOnPropertyValueChanged(Refresh);
			StartupHandle->SetOnChildPropertyValueChanged(Refresh);
		}
	}
	else
	{
		// 选中 ASC 组件时通过外部属性行编辑敌人 StartupAbilities，直接把 Refresh 串联进 AddSourceProperty，避免覆盖 MarkBlueprintAsModified。
		AddSourceProperty(
			Attacks,
			Enemy,
			GET_MEMBER_NAME_CHECKED(AAICharacter_1, StartupAbilities),
			bEditingDefaults,
			EnemyBlueprint,
			Refresh);
	}

	TSet<UClass*> AddedClasses;
	for (const TSubclassOf<UGameplayAbility>& AbilityClass : Enemy->StartupAbilities)
	{
		if (!AbilityClass || AddedClasses.Contains(AbilityClass.Get()))
		{
			continue;
		}
		UGameplayAbility* Ability = AbilityClass->GetDefaultObject<UGameplayAbility>();
		if (!Cast<UEscapeEnemyMeleeAbility>(Ability) && !Cast<UEscapeBossAttackAbility>(Ability))
		{
			continue;
		}
		AddedClasses.Add(AbilityClass.Get());
		AddNote(Attacks, FText::Format(NSLOCTEXT("EscapeEnemyDetails", "AbilitySource", "攻击能力：{0}"),
			FText::FromString(AbilityClass->GetPathName())));
		UBlueprint* AbilityBlueprint = UBlueprint::GetBlueprintFromClass(AbilityClass.Get());
		for (TFieldIterator<FProperty> Property(AbilityClass.Get()); Property; ++Property)
		{
			const FString Category = Property->GetMetaData(TEXT("Category"));
			if (!Property->HasAnyPropertyFlags(CPF_Edit) ||
				(Category != TEXT("Combat|Enemy") && Category != TEXT("Combat|Boss")))
			{
				continue;
			}
			// 原生能力默认对象无法保存为项目资产，需要先创建能力子蓝图。
			IDetailPropertyRow* Row = AddSourceProperty(Attacks, Ability, Property->GetFName(),
				bEditingDefaults && AbilityBlueprint != nullptr, AbilityBlueprint);
			if (Row && Property->GetFName() == TEXT("PostureDamage"))
			{
				Row->DisplayName(NSLOCTEXT("EscapeEnemyDetails", "PostureDamage", "每次命中架势伤害"));
			}
		}
	}
	if (AddedClasses.IsEmpty())
	{
		AddNote(Attacks, NSLOCTEXT("EscapeEnemyDetails", "NoAttacks", "尚未配置可编辑的近战或 Boss 攻击能力。请在上方添加对应的能力子蓝图。"));
	}
}
