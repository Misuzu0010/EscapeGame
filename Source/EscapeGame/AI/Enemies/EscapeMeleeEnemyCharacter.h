#pragma once

#include "CoreMinimal.h"
#include "AI/AICharacter_1.h"
#include "Combat/CombatReactionTypes.h"
#include "GameplayTagContainer.h"
#include "Interfaces/EscapeCombatWeaponProvider.h"
#include "EscapeMeleeEnemyCharacter.generated.h"

class UMeshComponent;
class UStaticMeshComponent;
class UWeaponDefinition;

/** 普通持械敌人的装配层；模型和动画由子蓝图选择，不引用具体角色资产。 */
UCLASS(meta = (DisplayName = "普通近战敌人"))
class ESCAPEGAME_API AEscapeMeleeEnemyCharacter : public AAICharacter_1, public IEscapeCombatWeaponProvider
{
	GENERATED_BODY()

public:
	AEscapeMeleeEnemyCharacter();

	/** 小怪独立的武器配置；可与玩家采用不同伤害和挂点。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|Enemy|Weapon", meta = (DisplayName = "近战武器配置"))
	TObjectPtr<UWeaponDefinition> MeleeWeaponDefinition;

	/** 实际参与武器轨迹检测的网格，不通过模型名称搜索组件。 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Combat|Enemy|Weapon", meta = (DisplayName = "近战武器网格"))
	TObjectPtr<UStaticMeshComponent> MeleeWeaponMesh;

	/** 武器定义可选提供的剑鞘，仅承担表现，不参与命中检测。 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Combat|Enemy|Weapon", meta = (DisplayName = "近战剑鞘网格"))
	TObjectPtr<UStaticMeshComponent> MeleeSheathMesh;

	/** 供行为树的受控状态门禁读取；不在这里选择攻击。 */
	UFUNCTION(BlueprintPure, Category = "Combat|Enemy", meta = (DisplayName = "能否执行战斗动作"))
	bool CanRunCombatActions() const;

	/** IEscapeCombatWeaponProvider：返回小怪当前装配的武器定义。 */
	virtual UWeaponDefinition* GetCombatWeaponDefinition() const override { return MeleeWeaponDefinition.Get(); }

	/** IEscapeCombatWeaponProvider：返回小怪参与轨迹检测的武器网格组件。 */
	virtual UMeshComponent* GetCombatWeaponMesh() const override;

	/** IEscapeCombatWeaponProvider：返回小怪的攻击运行时组件。 */
	virtual UEscapeAttackRuntimeComponent* GetCombatAttackRuntimeComponent() const override { return AttackRuntimeComp.Get(); }

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	/** 按武器配置连接模型挂点，保留子蓝图的相对变换。 */
	void InitializeMeleeEquipment();
	/** 只取消本普通小怪的近战能力，并先作废全部武器检测身份。 */
	void StopMeleeCombat();

	/** 受击/硬控抢占时关闭攻击并停止 AI 寻路；不决定硬直时长和递减。 */
	UFUNCTION()
	void HandlePassivePreempted(EDamageReactionType ReactionType, const FGameplayTag& IncomingAttackTag);

	/** GAS 死亡事件接入小怪攻击清理；既有基类负责碰撞和销毁。 */
	UFUNCTION()
	void HandleMeleeDeathRequested();
};
