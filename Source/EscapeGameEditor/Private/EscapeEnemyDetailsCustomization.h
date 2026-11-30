#pragma once

#include "IDetailCustomization.h"

/** 将敌人现有属性集和攻击能力接到角色及组件详情，不复制数值。 */
class FEscapeEnemyDetailsCustomization : public IDetailCustomization
{
public:
	static TSharedRef<IDetailCustomization> MakeInstance();
	virtual void CustomizeDetails(IDetailLayoutBuilder& DetailBuilder) override;
};
