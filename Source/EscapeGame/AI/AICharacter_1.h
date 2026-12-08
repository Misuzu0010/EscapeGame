// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "AbilitySystemInterface.h"
#include "GameFramework/Character.h"
#include "Interfaces/EscapeCombatDamageable.h"
#include "Interfaces/EscapeCombatTargetable.h"
#include "Combat/FSM/CombatFSMTypes.h"
#include "AICharacter_1.generated.h"

class UAbilitySystemComponent;
class UGameplayAbility;
class UCombatPostureRecoveryComponent;
class UCombatReactionProfileDataAsset;
class UActionRequestComponent;
class UCombatWindowComponent;
class UCombatActionArbiterComponent;
class UEscapeAbilitySystemComponent;
class UEscapeAttackRuntimeComponent;
class UEscapeAttributeSet;

UCLASS()
class ESCAPEGAME_API AAICharacter_1 : public ACharacter, public IAbilitySystemInterface, public IEscapeCombatDamageable, public IEscapeCombatTargetable
{
	GENERATED_BODY()

public:
	// Sets default values for this character's properties
	AAICharacter_1();

protected:
	// Called when the game starts or when spawned
	virtual void BeginPlay() override;
	/** 角色退出世界前解除 GAS 属性事件绑定。 */
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual FCombatDamageResult ApplyDamage_Implementation(const FCombatDamageContext& DamageContext) override;
	virtual void RequestDamageReaction_Implementation(const FCombatDamageContext& DamageContext, const FCombatDamageResult& DamageResult) override;

	/** GAS Health 首次归零时复用既有敌人死亡清理流程。 */
	UFUNCTION()
	void HandleGASDeathRequested();

	/** Arbiter 解除延迟死亡锁后真正切换至 Dead 时触发清理流程。 */
	UFUNCTION()
	void HandleArbiterMasterStateChanged(EMasterCombatState NewState, EMasterCombatState OldState);

	/** 仅在服务器上把蓝图配置的敌人默认 Ability 授予 ASC。 */
	void GrantStartupAbilities();

	void HandleDeath();

public:	
	// Called every frame
	virtual void Tick(float DeltaTime) override;

	// Called to bind functionality to input
	virtual void SetupPlayerInputComponent(class UInputComponent* PlayerInputComponent) override;

	/** 返回敌人使用的项目 ASC。 */
	virtual UAbilitySystemComponent* GetAbilitySystemComponent() const override;

	/** 返回敌人持有的 GAS 属性集合。 */
	UEscapeAttributeSet* GetAbilityAttributeSet() const { return AbilityAttributeSet; }

	/** 返回敌人使用的项目 ASC，供需要项目扩展接口的调用方读取。 */
	UEscapeAbilitySystemComponent* GetEscapeAbilitySystemComponent() const { return AbilitySystemComponent; }

	/** 返回锁定点；未配置有效插槽时使用胶囊上半部，避免依赖模型骨架命名。 */
	FVector GetCombatLockPoint() const;

	/** IEscapeCombatTargetable：返回当前敌人是否允许被玩家锁定。 */
	virtual bool CanBeCombatTargeted() const override { return bCanBeCombatLocked; }

	/** IEscapeCombatTargetable：返回镜头与锁定标记共用的世界空间锁定点。 */
	virtual FVector GetCombatLockWorldLocation() const override { return GetCombatLockPoint(); }

	/** 关闭后该敌人不会被玩家选中；也会让当前锁定在下一次校验时解除。 */
	UPROPERTY(EditAnywhere, Category = "Combat|Targeting", meta = (DisplayName = "允许玩家锁定"))
	bool bCanBeCombatLocked = true;

	/** 可选的网格插槽或骨骼名；适合大型 Boss 自定义锁定位置。 */
	UPROPERTY(EditAnywhere, Category = "Combat|Targeting", meta = (DisplayName = "锁定点插槽"))
	FName CombatLockPointSocket = NAME_None;

	/** 返回负责敌人架势延迟恢复的组件。 */
	UCombatPostureRecoveryComponent* GetPostureRecoveryComponent() const { return PostureRecoveryComp; }

	/** 敌人战斗属性和 GameplayTag 的项目 ASC。 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Combat|GAS", meta = (DisplayName = "能力系统组件"))
	TObjectPtr<UEscapeAbilitySystemComponent> AbilitySystemComponent;

	/** 持有敌人的独立攻击实例；AI 动画资产仍需单独适配。 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Combat|Attack", meta = (DisplayName = "攻击运行时组件"))
	TObjectPtr<UEscapeAttackRuntimeComponent> AttackRuntimeComp;

	/** 敌人的唯一战斗属性源；初始值直接配置在蓝图默认对象上。 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Instanced, Category = "Combat|GAS", meta = (DisplayName = "战斗属性集"))
	TObjectPtr<UEscapeAttributeSet> AbilityAttributeSet;

	/** 负责敌人架势受击后的延迟恢复。 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Combat|GAS", meta = (DisplayName = "架势恢复组件"))
	TObjectPtr<UCombatPostureRecoveryComponent> PostureRecoveryComp;

	/** Layer 1：与玩家同构的动作请求采样队列组件（AI 行为树注入请求入口）。 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Combat|FSM", meta = (DisplayName = "动作请求输入组件"))
	TObjectPtr<UActionRequestComponent> ActionRequestComp;

	/** Layer 2A：带 MontageInstanceId 隔离与每帧心跳回收的战斗窗口组件。 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Combat|FSM", meta = (DisplayName = "战斗窗口心跳组件"))
	TObjectPtr<UCombatWindowComponent> CombatWindowComp;

	/** Layer 2B：玩家与 AI 同构的唯一战斗主态仲裁中枢。 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Combat|FSM", meta = (DisplayName = "动作仲裁状态机组件"))
	TObjectPtr<UCombatActionArbiterComponent> CombatArbiterComp;

	/** 敌人受击/破势/弹反后摇/倒地/死亡配置数据资产（替代已退役的旧 StateMachineComp）。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|Hit Reaction", meta = (DisplayName = "受击与控制反应配置"))
	TObjectPtr<UCombatReactionProfileDataAsset> ReactionProfile = nullptr;

	/** 敌人生成时默认授予的 Ability，例如 Boss 的 BossAttack。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|GAS", meta = (DisplayName = "初始授予能力"))
	TArray<TSubclassOf<UGameplayAbility>> StartupAbilities;

private:
	/** 防止 GAS 死亡事件和其他入口重复执行碰撞、AI 与销毁清理。 */
	bool bDeathHandled = false;

	/** 防止 BeginPlay 等生命周期入口重复授予默认 Ability。 */
	bool bStartupAbilitiesGranted = false;

};
