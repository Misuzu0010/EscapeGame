#pragma once

#include "CoreMinimal.h"
#include "Engine/EngineTypes.h"
#include "UObject/Interface.h"
#include "EscapeCombatWeaponProvider.generated.h"

class UEscapeAttackRuntimeComponent;
class UMeshComponent;
class USkeletalMeshComponent;
class UStaticMeshComponent;
class UWeaponDefinition;

UINTERFACE(MinimalAPI, meta = (CannotImplementInterfaceInBlueprint))
class UEscapeCombatWeaponProvider : public UInterface
{
	GENERATED_BODY()
};

/**
 * 战斗武器与攻击运行时提供者接口。
 * 由玩家角色与近战敌人共同实现，使战斗技能不再硬依赖具体角色类。
 */
class ESCAPEGAME_API IEscapeCombatWeaponProvider
{
	GENERATED_BODY()

public:
	/** 返回当前装备的武器定义；未装配时返回 nullptr。 */
	virtual UWeaponDefinition* GetCombatWeaponDefinition() const = 0;

	/** 返回实际参与近战轨迹检测的武器网格组件。 */
	virtual UMeshComponent* GetCombatWeaponMesh() const = 0;

	/** 返回负责管理攻击实例与检测器池的攻击运行时组件。 */
	virtual UEscapeAttackRuntimeComponent* GetCombatAttackRuntimeComponent() const = 0;
};

/**
 * 玩家与近战敌人共享的武器/剑鞘挂点装配辅助。
 * 在保持现有角色与敌人继承树不变的前提下，收敛挂点校验与附着逻辑。
 */
struct ESCAPEGAME_API FEscapeWeaponAttachmentHelper
{
	/** 校验并装配主武器及可选剑鞘；主武器或必选挂点缺失时返回 false 且不改动现状。 */
	static bool ApplyWeaponAndSheathMeshes(
		USkeletalMeshComponent* OwnerMesh,
		UStaticMeshComponent* WeaponMeshComp,
		UStaticMeshComponent* SheathMeshComp,
		const UWeaponDefinition* WeaponDef,
		const FAttachmentTransformRules& AttachRules,
		bool bUseSheathedWeaponSocket = false,
		bool bRequireValidSheathSocket = true,
		FString* OutFailReason = nullptr);

	/** 根据当前是否收刀刷新武器在手部或剑鞘插槽上的挂点附着。 */
	static bool RefreshWeaponSocketAttachment(
		USkeletalMeshComponent* OwnerMesh,
		UStaticMeshComponent* WeaponMeshComp,
		const UWeaponDefinition* WeaponDef,
		const FAttachmentTransformRules& AttachRules,
		bool bUseSheathedWeaponSocket);

	/** 清空武器和剑鞘的静态网格引用。 */
	static void ClearWeaponAndSheathMeshes(
		UStaticMeshComponent* WeaponMeshComp,
		UStaticMeshComponent* SheathMeshComp);
};
