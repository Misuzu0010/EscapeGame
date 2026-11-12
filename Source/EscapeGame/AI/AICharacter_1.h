// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "AbilitySystemInterface.h"
#include "GameFramework/Character.h"
#include "Interfaces/EscapeCombatDamageable.h"
#include "AICharacter_1.generated.h"

class UAbilitySystemComponent;
class UGameplayAbility;
class UCombatPostureRecoveryComponent;
class UStateMachineComponent;
class UEscapeAbilitySystemComponent;
class UEscapeAttackRuntimeComponent;
class UEscapeAttributeSet;

UCLASS()
class ESCAPEGAME_API AAICharacter_1 : public ACharacter, public IAbilitySystemInterface, public IEscapeCombatDamageable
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

	/** GAS Health 变化时更新旧属性组件的只读兼容镜像。 */
	UFUNCTION()
	void HandleGASHealthChanged(float CurrentHealth, float MaxHealth);

	/** GAS Health 首次归零时复用既有敌人死亡清理流程。 */
	UFUNCTION()
	void HandleGASDeathRequested();

	/** 将旧组件配置的初始最大生命值一次性迁移到 GAS。 */
	void InitializeGASHealthFromLegacyConfig();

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

	/** 返回负责敌人架势延迟恢复的组件。 */
	UCombatPostureRecoveryComponent* GetPostureRecoveryComponent() const { return PostureRecoveryComp; }

	/** 旧生命值组件；GAS 迁移期间仍由既有伤害和死亡逻辑使用。 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Components")
	TObjectPtr<class UAttributeComponent> AttributeComp;

	/** 敌人战斗属性和 GameplayTag 的项目 ASC。 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Combat|GAS")
	TObjectPtr<UEscapeAbilitySystemComponent> AbilitySystemComponent;

	/** 持有敌人的独立攻击实例；AI 动画资产仍需单独适配。 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Combat|Attack")
	TObjectPtr<UEscapeAttackRuntimeComponent> AttackRuntimeComp;

	/** 敌人使用的 Health、Stamina 和 Posture 属性集合。 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Combat|GAS")
	TObjectPtr<UEscapeAttributeSet> AbilityAttributeSet;

	/** 负责敌人架势受击后的延迟恢复。 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Combat|GAS")
	TObjectPtr<UCombatPostureRecoveryComponent> PostureRecoveryComp;

	/** 接收敌人完整受击结果的通用状态与动画请求入口。 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Combat|Hit Reaction")
	TObjectPtr<UStateMachineComponent> StateMachineComp;

	/** 敌人生成时默认授予的 Ability，例如 Boss 的 BossAttack。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|GAS")
	TArray<TSubclassOf<UGameplayAbility>> StartupAbilities;

private:
	/** 防止 GAS 死亡事件和其他入口重复执行碰撞、AI 与销毁清理。 */
	bool bDeathHandled = false;

	/** 防止 BeginPlay 等生命周期入口重复授予默认 Ability。 */
	bool bStartupAbilitiesGranted = false;

};
