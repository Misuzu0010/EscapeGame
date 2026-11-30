#include "EscapeAttributeDataCustomization.h"

#include "AttributeSet.h"
#include "DetailWidgetRow.h"
#include "PropertyHandle.h"
#include "Widgets/Input/SNumericEntryBox.h"

TSharedRef<IPropertyTypeCustomization> FEscapeAttributeDataCustomization::MakeInstance()
{
	return MakeShared<FEscapeAttributeDataCustomization>();
}

void FEscapeAttributeDataCustomization::CustomizeHeader(TSharedRef<IPropertyHandle> PropertyHandle,
	FDetailWidgetRow& HeaderRow, IPropertyTypeCustomizationUtils& CustomizationUtils)
{
	const TWeakPtr<IPropertyHandle> WeakPropertyHandle = PropertyHandle;
	// 尊重属性集声明的边界，暴击概率不超过 100，暴击伤害至少为 100%。
	const float MinValue = PropertyHandle->HasMetaData(TEXT("ClampMin"))
		? PropertyHandle->GetFloatMetaData(TEXT("ClampMin")) : 0.f;
	const TOptional<float> MaxValue = PropertyHandle->HasMetaData(TEXT("ClampMax"))
		? TOptional<float>(PropertyHandle->GetFloatMetaData(TEXT("ClampMax"))) : TOptional<float>();
	HeaderRow.NameContent()[PropertyHandle->CreatePropertyNameWidget()];
	HeaderRow.ValueContent().MinDesiredWidth(160.f)
	[
		SNew(SNumericEntryBox<float>)
		.AllowSpin(false)
		.MinValue(MinValue)
		.MaxValue(MaxValue)
		.IsEnabled_Lambda([WeakPropertyHandle]()
		{
			const TSharedPtr<IPropertyHandle> Handle = WeakPropertyHandle.Pin();
			return Handle.IsValid() && !Handle->IsEditConst();
		})
		.Value_Lambda([WeakPropertyHandle]() -> TOptional<float>
		{
			if (const TSharedPtr<IPropertyHandle> Handle = WeakPropertyHandle.Pin())
			{
				// GAS 内部字段未开放 Edit，使用属性句柄读取结构体，避免依赖隐藏子字段的句柄。
				TArray<void*> Values;
				Handle->AccessRawData(Values);
				TOptional<float> Result;
				for (const void* RawValue : Values)
				{
					if (!RawValue)
					{
						return {};
					}
					const FGameplayAttributeData* Data = static_cast<const FGameplayAttributeData*>(RawValue);
					const float Value = Handle->IsEditConst() ? Data->GetCurrentValue() : Data->GetBaseValue();
					if (Result.IsSet() && Result.GetValue() != Value)
					{
						return {};
					}
					Result = Value;
				}
				return Result;
			}
			return {};
		})
		.OnValueCommitted_Lambda([WeakPropertyHandle, MinValue, MaxValue](float Value, ETextCommit::Type CommitType)
		{
			const TSharedPtr<IPropertyHandle> Handle = WeakPropertyHandle.Pin();
			if (Handle.IsValid() && !Handle->IsEditConst() && FMath::IsFinite(Value))
			{
				// 走属性句柄保留撤销、蓝图脏标记及默认子对象的实例传播。
				const float SafeValue = MaxValue.IsSet()
					? FMath::Clamp(Value, MinValue, MaxValue.GetValue()) : FMath::Max(MinValue, Value);
				Handle->SetValueFromFormattedString(FString::Printf(
					TEXT("(BaseValue=%.9g,CurrentValue=%.9g)"), SafeValue, SafeValue));
			}
		})
	];
}

void FEscapeAttributeDataCustomization::CustomizeChildren(TSharedRef<IPropertyHandle> PropertyHandle,
	IDetailChildrenBuilder& ChildBuilder, IPropertyTypeCustomizationUtils& CustomizationUtils)
{
	// 默认值用一个数字同时初始化基础值和当前值，不暴露独立的内部字段编辑入口。
}
