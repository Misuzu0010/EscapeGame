// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "AbilitySystemInterface.h"
#include "Character/Components/StateMachineComponent.h"  // 包含枚举和组件类
#include "Character/Components/SprintComponent.h"                      // 包含冲刺组件
#include "Inventory/InventoryComponent.h"
#include "Logging/LogMacros.h"
#include "Interaction/InteractComponent.h"
#include "Character/Components/AttributeComponent.h"
#include "Interfaces/EscapeCombatAttacker.h"
#include "Interfaces/EscapeCombatDamageable.h"
#include "EscapeGameCharacter.generated.h"

class USpringArmComponent;
class UCameraComponent;
class UEscapeCombatComponent;
class UWindSimulationComponent;
class UWeaponDefinition;
class UMeshComponent;
class UStaticMeshComponent;
class UInputAction;
class UClothLODControllerComponent;
class UEscapeAbilitySystemComponent;
class UEscapeAttackRuntimeComponent;
class UEscapeAttributeSet;
class UCombatTargetingComponent;
class UCombatPostureRecoveryComponent;
class UGameplayAbility;
class UAbilitySystemComponent;
class UAnimMontage;
class AController;
struct FInputActionValue;

DECLARE_LOG_CATEGORY_EXTERN(LogTemplateCharacter, Log, All);

/**
 *  A simple player-controllable third person character
 *  Implements a controllable orbiting camera
 */
UCLASS(abstract)
class AEscapeGameCharacter : public ACharacter, public IAbilitySystemInterface, public IEscapeCombatDamageable, public IEscapeCombatAttacker
{
	GENERATED_BODY()

	/** Camera boom positioning the camera behind the character */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Components", meta = (AllowPrivateAccess = "true"))
	USpringArmComponent* CameraBoom;

	/** Follow camera */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Components", meta = (AllowPrivateAccess = "true"))
	UCameraComponent* FollowCamera;

protected:

	/*JumpInput Action */
	UPROPERTY(EditAnywhere, Category="Input")
	UInputAction* JumpAction;

	/** Move Input Action */
	UPROPERTY(EditAnywhere, Category="Input")
	UInputAction* MoveAction;

	/** Look Input Action */
	UPROPERTY(EditAnywhere, Category="Input")
	UInputAction* LookAction;

	/** Mouse Look Input Action */
	UPROPERTY(EditAnywhere, Category="Input")
	UInputAction* MouseLookAction;

	// 下蹲输入动作 ctrl
	UPROPERTY(EditAnywhere, Category = "Input")
	UInputAction* CrouchAction;

	// 1. 输入动作：按 I 键
	UPROPERTY(EditAnywhere, Category = "Input")
	UInputAction* InventoryAction;

	// 2. 捡起物品/交互键：按 E 键
	UPROPERTY(EditAnywhere,Category="Input")
	UInputAction* InteractAction;

	// 切换视角
	UPROPERTY(EditAnywhere, Category = "Input")
	UInputAction* ToggleCameraAction;

	UPROPERTY(EditAnywhere,  Category = "Input")
	UInputAction* AttackAction;

	/** 闪避输入动作。 */
	UPROPERTY(EditAnywhere, Category = "Input")
	UInputAction* DodgeAction;

	/** 弹反输入动作。 */
	UPROPERTY(EditAnywhere, Category = "Input")
	UInputAction* ParryAction;

	/** 锁定目标输入动作。 */
	UPROPERTY(EditAnywhere, Category = "Input")
	UInputAction* LockOnAction;

	/** 处决输入动作。 */
	UPROPERTY(EditAnywhere, Category = "Input")
	UInputAction* ExecutionAction;

	// 使用物品
	UPROPERTY(EditAnywhere, Category = "Input")
	UInputAction* UseItemAction;

	// 丢弃物品
	UPROPERTY(EditAnywhere, Category = "Input")
	UInputAction* DropItemAction;

	// 装备物品
	UPROPERTY(EditAnywhere, Category = "Input")
	UInputAction* EquipItemAction;

	// 取消装备物品
	UPROPERTY(EditAnywhere, Category = "Input")
	UInputAction* UnequipItemAction;

	//esc暂停游戏
	UPROPERTY(EditAnywhere,Category="Input")
	UInputAction* PauseAction;
	
	// 打开/关闭任务日志的 Enhanced Input Action；Character 只负责把该输入转发给 PlayerController。
	UPROPERTY(EditAnywhere,Category="Input")
	UInputAction* QuestAction;


public:
	// ... 其他输入变量 ...
	int32 CurrentSelectedSlotIndex = 0;

	/** UI 查询当前映射的背包开关键，不在界面中硬编码玩家键位。 */
	const UInputAction* GetInventoryInputAction() const { return InventoryAction; }

	/** 背包界面转发任务日志快捷键时复用角色现有映射。 */
	const UInputAction* GetQuestInputAction() const { return QuestAction; }

	/** 声明冲刺的输入动作插槽 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Input, meta = (AllowPrivateAccess = "true"))
	class UInputAction* SprintAction;

	/** Constructor */
	AEscapeGameCharacter();	



	/** Initialize input action bindings */
	virtual void SetupPlayerInputComponent(class UInputComponent* PlayerInputComponent) override;

	virtual void BeginPlay() override;

	/** 翻滚时拒绝跳跃请求，不把按键缓存到翻滚结束后执行。 */
	virtual void Jump() override;

	/** 在移动组件真正执行起跳时再次检查翻滚锁，覆盖同帧输入及其他调用入口。 */
	virtual bool CanJumpInternal_Implementation() const override;

protected:
	/** 摄像机水平朝向转换出的最近移动输入方向，供 Dodge 方向选择使用。 */
	FVector LastCameraRelativeMoveDirection = FVector::ZeroVector;

	/** 服务器 Possess 后初始化 ASC ActorInfo，覆盖 BeginPlay 与 Possess 的先后差异。 */
	virtual void PossessedBy(AController* NewController) override;

	/** Called for movement input */
	void Move(const FInputActionValue& Value);

	/** 移动输入结束时清除缓存的摄像机相对方向。 */
	void ClearCameraRelativeMoveDirection();

	/** Called for looking input */
	void Look(const FInputActionValue& Value);

	void Input_UseItem(const FInputActionValue& Value);

	/** 按下左键：无重击资格时立即轻击，有资格时等待松开区分轻重击。 */
	void Input_LightAttack();
	/** 松开左键：达到蓄力时长则尝试重击，否则提交尚未执行的轻击。 */
	void Input_AttackReleased();
	/** 将一次轻击交给新连招或当前连招的输入窗口。 */
	void SubmitLightAttackInput();

	/** 左键持续按住达到该时长后，松开可消费已解锁的重击资格，单位为秒。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|Input", meta = (ClampMin = "0.0", DisplayName = "重击长按时长"))
	float PowerAttackHoldSeconds = 0.3f;

	/** 转发闪避输入到 Dodge Ability。 */
	void Input_Dodge();

	/** 转发弹反输入到 Parry Ability。 */
	void Input_Parry();

	/** 切换战斗目标锁定。 */
	void Input_ToggleLockOn();

	/** 转发处决输入到 Execution Ability。 */
	void Input_Execution();

	// QuestAction 的输入回调：查找项目 PlayerController 并调用 ToggleQuestJournalUI。
	void Input_ToggleQuestJournal();
	
public:

	/** 输入被取消或攻击被打断时丢弃本次按住状态，不释放攻击。 */
	void CancelAttackInput();

	/** Handles move inputs from either controls or UI interfaces */
	UFUNCTION(BlueprintCallable, Category="Input")
	virtual void DoMove(float Right, float Forward);

	/** Handles look inputs from either controls or UI interfaces */
	UFUNCTION(BlueprintCallable, Category="Input")
	virtual void DoLook(float Yaw, float Pitch);

	/** Handles jump pressed inputs from either controls or UI interfaces */
	UFUNCTION(BlueprintCallable, Category="Input")
	virtual void DoJumpStart();

	/** 开启时可在轻击、重击现有闪避取消窗口内用跳跃取消后摇。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|Input", meta = (DisplayName = "允许跳跃取消攻击后摇"))
	bool bAllowJumpCancelAttackRecovery = true;

	/** Handles jump pressed inputs from either controls or UI interfaces */
	UFUNCTION(BlueprintCallable, Category="Input")
	virtual void DoJumpEnd(); 

	UFUNCTION(BlueprintCallable, Category = "Input")
	virtual void StartCrouch();

	UFUNCTION(BlueprintCallable, Category = "Input")
	virtual void StopCrouch();
	
	UFUNCTION(BlueprintCallable, Category = "Combat|Weapon")
	bool EquipWeapon(UWeaponDefinition* WeaponDef);

	UFUNCTION(BlueprintCallable, Category = "Combat|Weapon")
	void UnequipWeapon();

	/** 返回角色使用的项目 ASC。 */
	virtual UAbilitySystemComponent* GetAbilitySystemComponent() const override;

	/** 返回角色持有的 GAS 属性集合。 */
	UEscapeAttributeSet* GetAbilityAttributeSet() const { return AbilityAttributeSet; }

	/** 返回战斗目标锁定组件。 */
	UCombatTargetingComponent* GetCombatTargetingComponent() const { return CombatTargetingComp; }

	/** 返回摄像机平面朝向转换后的移动方向，供闪避 Montage 选择使用。 */
	FVector GetLastCameraRelativeMoveDirection() const { return LastCameraRelativeMoveDirection; }
	
	UWeaponDefinition* GetEquippedWeaponDef() const
	{
		return CurrentWeaponDefinition;
	}

	UMeshComponent* GetEquippedWeaponMesh() const
	{
		return EquippedWeaponMesh;
	}
	
	virtual FCombatDamageResult ApplyDamage_Implementation(const FCombatDamageContext& DamageContext) override;
	virtual void RequestDamageReaction_Implementation(const FCombatDamageContext& DamageContext, const FCombatDamageResult& DamageResult) override;
	
	virtual float GetBaseDamage_Implementation() const override;
	virtual int32 GetCurrentComboCount_Implementation() const override;
	virtual void NotifyHitConfirmed_Implementation(AActor* HitTarget, const FHitResult& HitResult) override;
	
	

	// 注意：这里只是声明“我有个背包”，背包里具体有啥，这里不管
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	UStateMachineComponent* StateMachineComp;

	UPROPERTY(VisibleAnywhere,BlueprintReadOnly,Category="Sprinting")
	USprintComponent* SprintComp;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	UAttributeComponent* AttributeComp;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	UInventoryComponent* InventoryComp;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Component")
	UCameraComponent* FirstPersonCameraComponent;

	UPROPERTY(VisibleAnywhere,BlueprintReadOnly, Category = "Component")
	UInteractComponent* InteractComp;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Component")
	UEscapeCombatComponent* EscapeCombatComp;

	/** 项目统一使用的 Ability System Component。 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Combat|GAS")
	TObjectPtr<UEscapeAbilitySystemComponent> AbilitySystemComponent;

	/** 持有独立攻击实例及检测生命周期；本身不执行几何或伤害公式。 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Combat|Attack")
	TObjectPtr<UEscapeAttackRuntimeComponent> AttackRuntimeComp;

	/** 玩家与敌人共用的 Health、Stamina、Posture 属性集合。 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Combat|GAS")
	TObjectPtr<UEscapeAttributeSet> AbilityAttributeSet;

	/** 负责架势延迟恢复的组件。 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Combat|GAS")
	TObjectPtr<UCombatPostureRecoveryComponent> PostureRecoveryComp;

	/** 玩家战斗目标锁定组件。 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Combat|Targeting")
	TObjectPtr<UCombatTargetingComponent> CombatTargetingComp;
	
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Component")
	TObjectPtr<UWindSimulationComponent> WindSimulationComp;
	
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Component")
	TObjectPtr<UClothLODControllerComponent> ClothLODComponent;
	
	UPROPERTY(EditDefaultsOnly, Category = "UI")
	TSubclassOf < class UUserWidget > HUDWidgetClass;

	/** 轻击连招 Ability 类。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|GAS")
	TSubclassOf<UGameplayAbility> LightComboAbilityClass;

	/** PowerAttack Ability 类。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|GAS")
	TSubclassOf<UGameplayAbility> PowerAttackAbilityClass;

	/** 闪避 Ability 类。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|GAS")
	TSubclassOf<UGameplayAbility> DodgeAbilityClass;

	/** 双击 Alt 使用的八向翻滚 Ability，独立于首次按键的闪避配置。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|GAS")
	TSubclassOf<UGameplayAbility> RollAbilityClass;

	/** 空中左键使用的三段跳劈 Ability。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|GAS")
	TSubclassOf<UGameplayAbility> AirAttackAbilityClass;

	/** 两次成功闪避输入之间允许的间隔；第二次按键消费本次双击。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|Input", meta = (ClampMin = "0.05", ClampMax = "0.6", DisplayName = "翻滚双击间隔"))
	float RollDoubleTapSeconds = 0.28f;

	/** 弹反 Ability 类。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|GAS")
	TSubclassOf<UGameplayAbility> ParryAbilityClass;

	/** 处决 Ability 类。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|GAS")
	TSubclassOf<UGameplayAbility> ExecutionAbilityClass;

	/** Buff 动作 Ability 类；负责播放动画并在 ApplyBuff Notify 帧提交效果。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|GAS")
	TSubclassOf<UGameplayAbility> BuffAbilityClass;

	/** 所有 Consumable 共用的喝药 Ability 类。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|GAS", meta = (DisplayName = "喝药 Ability 类"))
	TSubclassOf<UGameplayAbility> DrinkPotionAbilityClass;

	/** 站立使用 Consumable 时播放的 Montage。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|Consumables", meta = (DisplayName = "站立喝药 Montage"))
	TObjectPtr<UAnimMontage> DrinkPotionStandingMontage = nullptr;

	/** 行走时使用 Consumable 播放的 Montage。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|Consumables", meta = (DisplayName = "行走喝药 Montage"))
	TObjectPtr<UAnimMontage> DrinkPotionWalkMontage = nullptr;

	/** 奔跑时使用 Consumable 播放的 Montage。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|Consumables", meta = (DisplayName = "奔跑喝药 Montage"))
	TObjectPtr<UAnimMontage> DrinkPotionRunMontage = nullptr;

	/** 按当前移动类别读取对应的喝药 Montage；空中或无效类别返回 nullptr。 */
	UAnimMontage* GetDrinkPotionMontage(bool bIsMoving, bool bIsRunning) const;


	UFUNCTION()
	void ToggleCameraMode();

	/** 在服务器端向角色 ASC 授予配置的基础 Ability。 */
	void GrantConfiguredAbilities();

	UPROPERTY()
	bool bIsFirstPerson = false;
	

	/** Returns CameraBoom subobject **/
	FORCEINLINE class USpringArmComponent* GetCameraBoom() const { return CameraBoom; }

	/** Returns FollowCamera subobject **/
	FORCEINLINE class UCameraComponent* GetFollowCamera() const { return FollowCamera; }
private:
	/** 仅成功启动普通闪避后记录；负值表示没有等待中的第二击。 */
	double LastDodgeInputTime = -1.0;
	/** 记录空中按下的左键，松开时不触发地面重击或延迟轻击。 */
	bool bAirAttackInputHeld = false;
	/** 本次左键按下的游戏时间，松开时计算持续时长，不增加 Tick 或轮询计时器。 */
	double AttackInputPressedTime = 0.0;
	/** 是否仍持有一次有效的左键按下，避免重复松开和取消后误释放。 */
	bool bAttackInputHeld = false;
	/** 按下时已有重击资格，本次轻击须等松开区分短按与长按。 */
	bool bDeferredLightAttackInput = false;

	/** 仅在 Owner/Avatar 发生变化时初始化 ASC，并在服务器侧尝试授予默认 Ability。 */
	void InitializeGASActorInfo();

	/** 防止 BeginPlay 与 PossessedBy 的重复入口重复授予默认 Ability。 */
	bool bConfiguredAbilitiesGranted = false;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Combat|Weapon", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<UStaticMeshComponent> EquippedWeaponMesh;

	/** 当前装备的可选剑鞘，仅用于显示，不参与武器命中检测。 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Combat|Weapon", meta = (AllowPrivateAccess = "true", DisplayName = "已装备剑鞘"))
	TObjectPtr<UStaticMeshComponent> EquippedSheathMesh;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|Weapon", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<UWeaponDefinition> DefaultWeaponDefinition;

	UPROPERTY(Transient)
	TObjectPtr<UWeaponDefinition> CurrentWeaponDefinition = nullptr;



};
