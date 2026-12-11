// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "AbilitySystemInterface.h"
#include "Character/Components/SprintComponent.h"                      // 包含冲刺组件
#include "Combat/CombatReactionTypes.h"
#include "Combat/FSM/CombatFSMTypes.h"
#include "Inventory/InventoryComponent.h"
#include "Logging/LogMacros.h"
#include "Interaction/InteractComponent.h"
#include "Interfaces/EscapeCombatAttacker.h"
#include "Interfaces/EscapeCombatDamageable.h"
#include "Interfaces/EscapeCombatWeaponProvider.h"
#include "EscapeGameCharacter.generated.h"

class USpringArmComponent;
class UCameraComponent;
class UActionRequestComponent;
class UCombatWindowComponent;
class UCombatActionArbiterComponent;
class UEquipmentComponent;
class UWindSimulationComponent;
class UWeaponDefinition;
class UMeshComponent;
class UStaticMeshComponent;
class UInputAction;
class UClothLODControllerComponent;
class UEscapeAbilitySystemComponent;
class UEscapeAttackRuntimeComponent;
class UCombatReactionProfileDataAsset;
class UEscapeAttributeSet;
class UCombatTargetingComponent;
class UCombatPostureRecoveryComponent;
class UCombatCameraFeedbackComponent;
class UGameplayAbility;
class UAbilitySystemComponent;
class UAnimMontage;
class AController;
struct FInputActionValue;

DECLARE_LOG_CATEGORY_EXTERN(LogTemplateCharacter, Log, All);

class AEscapeGameCharacter;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnSelectedHotbarSlotChanged, int32, NewSlotIndex);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnEscapePlayerDied, AEscapeGameCharacter*, DeadCharacter);

/**
 *  A simple player-controllable third person character
 *  Implements a controllable orbiting camera
 */
UCLASS()
class ESCAPEGAME_API AEscapeGameCharacter : public ACharacter, public IAbilitySystemInterface, public IEscapeCombatDamageable, public IEscapeCombatAttacker, public IEscapeCombatWeaponProvider
{
	GENERATED_BODY()

	/** Camera boom positioning the camera behind the character */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Components", meta = (AllowPrivateAccess = "true", DisplayName = "摄像机弹簧臂"))
	USpringArmComponent* CameraBoom;

	/** Follow camera */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Components", meta = (AllowPrivateAccess = "true", DisplayName = "跟随摄像机"))
	UCameraComponent* FollowCamera;

protected:

	/*JumpInput Action */
	UPROPERTY(EditAnywhere, Category="Input", meta = (DisplayName = "跳跃输入动作"))
	UInputAction* JumpAction;

	/** Move Input Action */
	UPROPERTY(EditAnywhere, Category="Input", meta = (DisplayName = "移动输入动作"))
	UInputAction* MoveAction;

	/** Look Input Action */
	UPROPERTY(EditAnywhere, Category="Input", meta = (DisplayName = "视角输入动作"))
	UInputAction* LookAction;

	/** Mouse Look Input Action */
	UPROPERTY(EditAnywhere, Category="Input", meta = (DisplayName = "鼠标视角输入动作"))
	UInputAction* MouseLookAction;

	// 下蹲输入动作 ctrl
	UPROPERTY(EditAnywhere, Category = "Input", meta = (DisplayName = "下蹲输入动作"))
	UInputAction* CrouchAction;

	// 1. 输入动作：按 I 键
	UPROPERTY(EditAnywhere, Category = "Input", meta = (DisplayName = "背包输入动作"))
	UInputAction* InventoryAction;

	// 2. 捡起物品/交互键：按 E 键
	UPROPERTY(EditAnywhere,Category="Input", meta = (DisplayName = "交互输入动作"))
	UInputAction* InteractAction;

	// [已废弃-仅保留资产兼容] 切换视角（第一人称已废弃）
	UPROPERTY(EditAnywhere, Category = "Input(Legacy)", meta = (DisplayName = "[Legacy]切换视角输入动作"))
	UInputAction* ToggleCameraAction = nullptr;

	/** 轻击输入动作 (R1 / 左键即时触发，不再长按切换重击)。 */
	UPROPERTY(EditAnywhere, Category = "Input", meta = (DisplayName = "轻击输入动作(R1)"))
	UInputAction* AttackAction;

	/** 独立重击输入动作 (R2 / 独立重击键，支持从 L2 架势派生强化战技)。 */
	UPROPERTY(EditAnywhere, Category = "Input", meta = (DisplayName = "重击输入动作(R2)"))
	UInputAction* HeavyAttackAction;

	/** 独立战技架势输入动作 (L2 长按进入架势，按 R1/R2 派生架势战技)。 */
	UPROPERTY(EditAnywhere, Category = "Input", meta = (DisplayName = "架势输入动作(L2)"))
	UInputAction* StanceAction;


	/** 闪避输入动作。 */
	UPROPERTY(EditAnywhere, Category = "Input", meta = (DisplayName = "闪避输入动作"))
	UInputAction* DodgeAction;

	/** 独立翻滚输入动作（直接触发八向翻滚，与双击闪避链式翻滚共存）。 */
	UPROPERTY(EditAnywhere, Category = "Input", meta = (DisplayName = "翻滚输入动作"))
	UInputAction* RollAction = nullptr;

	/** 弹反输入动作。 */
	UPROPERTY(EditAnywhere, Category = "Input", meta = (DisplayName = "弹反输入动作"))
	UInputAction* ParryAction;

	/** 锁定目标输入动作。 */
	UPROPERTY(EditAnywhere, Category = "Input", meta = (DisplayName = "锁定目标输入动作"))
	UInputAction* LockOnAction;

	/** 处决输入动作。 */
	UPROPERTY(EditAnywhere, Category = "Input", meta = (DisplayName = "处决输入动作"))
	UInputAction* ExecutionAction;

	// 使用物品
	UPROPERTY(EditAnywhere, Category = "Input", meta = (DisplayName = "使用物品输入动作"))
	UInputAction* UseItemAction;

	// 丢弃物品
	UPROPERTY(EditAnywhere, Category = "Input", meta = (DisplayName = "丢弃物品输入动作"))
	UInputAction* DropItemAction;

	// 装备物品
	UPROPERTY(EditAnywhere, Category = "Input", meta = (DisplayName = "装备物品输入动作"))
	UInputAction* EquipItemAction;

	// 取消装备物品
	UPROPERTY(EditAnywhere, Category = "Input", meta = (DisplayName = "卸下物品输入动作"))
	UInputAction* UnequipItemAction;

	//esc暂停游戏
	UPROPERTY(EditAnywhere,Category="Input", meta = (DisplayName = "暂停输入动作"))
	UInputAction* PauseAction;
	
	// 打开/关闭任务日志的 Enhanced Input Action；Character 只负责把该输入转发给 PlayerController。
	UPROPERTY(EditAnywhere,Category="Input", meta = (DisplayName = "任务日志输入动作"))
	UInputAction* QuestAction;

	/** 打开/关闭角色属性菜单的 Enhanced Input Action（默认键位 O）。 */
	UPROPERTY(EditAnywhere, Category = "Input", meta = (DisplayName = "角色属性菜单输入动作"))
	UInputAction* AttributesAction = nullptr;

	/** 快捷栏 1~5 号槽位切换输入动作。 */
	UPROPERTY(EditAnywhere, Category = "Input|Hotbar", meta = (DisplayName = "快捷栏槽位 1"))
	UInputAction* HotbarSlot1Action = nullptr;

	UPROPERTY(EditAnywhere, Category = "Input|Hotbar", meta = (DisplayName = "快捷栏槽位 2"))
	UInputAction* HotbarSlot2Action = nullptr;

	UPROPERTY(EditAnywhere, Category = "Input|Hotbar", meta = (DisplayName = "快捷栏槽位 3"))
	UInputAction* HotbarSlot3Action = nullptr;

	UPROPERTY(EditAnywhere, Category = "Input|Hotbar", meta = (DisplayName = "快捷栏槽位 4"))
	UInputAction* HotbarSlot4Action = nullptr;

	UPROPERTY(EditAnywhere, Category = "Input|Hotbar", meta = (DisplayName = "快捷栏槽位 5"))
	UInputAction* HotbarSlot5Action = nullptr;


public:
	// ... 其他输入变量 ...
	int32 CurrentSelectedSlotIndex = 0;

	/** 快捷栏选中槽位变化事件，通知 HUD 快捷栏立即更新选中高亮。 */
	UPROPERTY(BlueprintAssignable, Category = "Inventory", meta = (DisplayName = "快捷栏槽位变化事件"))
	FOnSelectedHotbarSlotChanged OnSelectedHotbarSlotChanged;

	/** 切换当前选中的快捷栏槽位（0..4）并广播变化事件。 */
	UFUNCTION(BlueprintCallable, Category = "Inventory")
	void SelectHotbarSlot(int32 SlotIndex);

	/** 提供给仲裁器读取当前选中的道具槽索引。 */
	int32 GetCurrentSelectedSlotIndex() const { return CurrentSelectedSlotIndex; }

	/** UI 查询当前映射的背包开关键，不在界面中硬编码玩家键位。 */
	const UInputAction* GetInventoryInputAction() const { return InventoryAction; }

	/** 背包界面转发任务日志快捷键时复用角色现有映射。 */
	const UInputAction* GetQuestInputAction() const { return QuestAction; }

	/** 菜单界面转发角色属性快捷键时复用角色现有映射。 */
	const UInputAction* GetAttributesInputAction() const { return AttributesAction; }

	/** 供 PlayerController 统一接管 HUD 生命周期时读取角色蓝图配置的 HUD 控件类。 */
	TSubclassOf<UUserWidget> GetHUDWidgetClass() const { return HUDWidgetClass; }

	/** 声明冲刺的输入动作插槽 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Input, meta = (AllowPrivateAccess = "true", DisplayName = "冲刺输入动作"))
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
	/** 失去控制时清理玩家输入会话。 */
	virtual void UnPossessed() override;

	/** Called for movement input */
	void Move(const FInputActionValue& Value);

	/** 移动输入结束时清除缓存的摄像机相对方向。 */
	void ClearCameraRelativeMoveDirection();

	/** Called for looking input */
	void Look(const FInputActionValue& Value);

	void Input_UseItem(const FInputActionValue& Value);

	/** 魂系独立轻击、重击、架势按下与松开回调（统一经 ActionRequestComponent 送入仲裁器）。 */
	void Input_LightAttackPressed();
	void Input_LightAttackReleased();
	void Input_HeavyAttackPressed();
	void Input_HeavyAttackReleased();
	void Input_StancePressed();
	void Input_StanceReleased();

	/** 转发闪避按下与松开到 ActionRequestComponent。 */
	void Input_DodgePressed();
	void Input_DodgeReleased();

	/** 转发翻滚按下与松开到 ActionRequestComponent。 */
	void Input_RollPressed();
	void Input_RollReleased();

	/** 转发弹反按下与松开到 ActionRequestComponent。 */
	void Input_ParryPressed();
	void Input_ParryReleased();

	/** 道具与交互键松开回调（交互长按期间屏蔽攻防与架势起手）。 */
	void Input_UseItemReleased();
	void Input_InteractReleased();

	/** 切换战斗目标锁定。 */
	void Input_ToggleLockOn();

	/** 转发处决输入按下与松开到 ActionRequestComponent，确保接受防连发 SuppressMask。 */
	void Input_Execution();
	void Input_ExecutionReleased();

	// InventoryAction 的输入回调：优先通过 InteractComp 委托，否则直接转发给 PlayerController。
	void Input_ToggleInventory();

	// QuestAction 的输入回调：查找项目 PlayerController 并调用 ToggleQuestJournalUI。
	void Input_ToggleQuestJournal();

	// AttributesAction 的输入回调：查找项目 PlayerController 并调用 ToggleCharacterAttributesUI。
	void Input_ToggleCharacterAttributes();

	// 快捷栏 1~5 号槽位切换回调。
	void Input_SelectHotbarSlot1();
	void Input_SelectHotbarSlot2();
	void Input_SelectHotbarSlot3();
	void Input_SelectHotbarSlot4();
	void Input_SelectHotbarSlot5();
	
public:

	/** 清理持续按键、预输入缓冲与移动状态，用于 UI 接管、失焦与失去控制。 */
	void ResetGameplayInput();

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

	/** 玩家角色获得 Action.State.Dead 标签（0 -> >0）时广播，供 GameMode 驱动延迟复活流程。 */
	UPROPERTY(BlueprintAssignable, Category = "Combat|State", meta = (DisplayName = "玩家死亡事件"))
	FOnEscapePlayerDied OnPlayerDied;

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

	/** 玩家原地复活或遭遇重置时清理 Dead 状态、恢复满状态属性并重置收刀挂载。 */
	UFUNCTION(BlueprintCallable, Category = "Combat|Lifecycle")
	void ResetForRespawn();

	/** 按当前探索/交战状态刷新武器在手部或剑鞘的挂点。 */
	void RefreshWeaponAttachmentForCombatMode();

	/** 返回角色使用的项目 ASC。 */
	virtual UAbilitySystemComponent* GetAbilitySystemComponent() const override;

	/** 返回角色持有的 GAS 属性集合。 */
	UEscapeAttributeSet* GetAbilityAttributeSet() const { return AbilityAttributeSet; }

	/** 返回战斗目标锁定组件。 */
	UCombatTargetingComponent* GetCombatTargetingComponent() const { return CombatTargetingComp; }

	/** 返回角色 11 槽装备管理组件（主武器 + 10 个防具/饰品槽）。 */
	UEquipmentComponent* GetEquipmentComponent() const { return EquipmentComp; }

	/** 返回摄像机平面朝向转换后的移动方向，供闪避 Montage 选择使用。 */
	FVector GetLastCameraRelativeMoveDirection() const { return LastCameraRelativeMoveDirection; }
	
	UWeaponDefinition* GetEquippedWeaponDef() const
	{
		return CurrentWeaponDefinition;
	}

	/** 返回装备武器使用的 Mesh，供攻击轨迹检测使用。 */
	UMeshComponent* GetEquippedWeaponMesh() const;

	/** IEscapeCombatWeaponProvider：返回当前装备的武器定义。 */
	virtual UWeaponDefinition* GetCombatWeaponDefinition() const override { return CurrentWeaponDefinition.Get(); }

	/** IEscapeCombatWeaponProvider：返回当前参与近战轨迹检测的武器网格组件。 */
	virtual UMeshComponent* GetCombatWeaponMesh() const override { return GetEquippedWeaponMesh(); }

	/** IEscapeCombatWeaponProvider：返回角色持有的攻击运行时组件。 */
	virtual UEscapeAttackRuntimeComponent* GetCombatAttackRuntimeComponent() const override { return AttackRuntimeComp.Get(); }
	
	virtual FCombatDamageResult ApplyDamage_Implementation(const FCombatDamageContext& DamageContext) override;
	virtual void RequestDamageReaction_Implementation(const FCombatDamageContext& DamageContext, const FCombatDamageResult& DamageResult) override;
	
	virtual int32 GetCurrentComboCount_Implementation() const override;
	virtual void NotifyHitConfirmed_Implementation(AActor* HitTarget, const FHitResult& HitResult) override;
	
	

	/** 角色受击/破势/弹反后摇/倒地/死亡配置数据资产（替代已退役的旧 StateMachineComp）。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|Hit Reaction", meta = (DisplayName = "受击与控制反应配置"))
	TObjectPtr<UCombatReactionProfileDataAsset> ReactionProfile = nullptr;

	UPROPERTY(VisibleAnywhere,BlueprintReadOnly,Category="Sprinting", meta = (DisplayName = "冲刺组件"))
	USprintComponent* SprintComp;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components", meta = (DisplayName = "背包组件"))
	UInventoryComponent* InventoryComp;

	/** 角色 11 槽装备运行时组件（主武器 + 10 个防具/饰品槽位、GAS 属性加成与持久化）。 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components", meta = (DisplayName = "装备组件"))
	TObjectPtr<UEquipmentComponent> EquipmentComp;

	/** [已废弃-仅保留资产兼容] 第一人称功能已下线，构造时不再创建实例。 */
	UPROPERTY(BlueprintReadOnly, Category = "Component(Legacy)", meta = (DisplayName = "[Legacy]第一人称摄像机组件"))
	TObjectPtr<UCameraComponent> FirstPersonCameraComponent = nullptr;

	UPROPERTY(VisibleAnywhere,BlueprintReadOnly, Category = "Component", meta = (DisplayName = "交互组件"))
	UInteractComponent* InteractComp;

	/** Layer 1：统一动作请求与双门控预输入组件。 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Combat|FSM", meta = (DisplayName = "动作请求输入组件"))
	TObjectPtr<UActionRequestComponent> ActionRequestComp;

	/** Layer 2A：带 MontageInstanceId 隔离与每帧心跳回收的战斗窗口组件。 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Combat|FSM", meta = (DisplayName = "战斗窗口心跳组件"))
	TObjectPtr<UCombatWindowComponent> CombatWindowComp;

	/** Layer 2B：战斗动作仲裁中枢与唯一主战斗态事实源。 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Combat|FSM", meta = (DisplayName = "动作仲裁状态机组件"))
	TObjectPtr<UCombatActionArbiterComponent> CombatArbiterComp;

	/** 项目统一使用的 Ability System Component。 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Combat|GAS", meta = (DisplayName = "能力系统组件"))
	TObjectPtr<UEscapeAbilitySystemComponent> AbilitySystemComponent;

	/** 持有独立攻击实例及检测生命周期；本身不执行几何或伤害公式。 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Combat|Attack", meta = (DisplayName = "攻击运行时组件"))
	TObjectPtr<UEscapeAttackRuntimeComponent> AttackRuntimeComp;

	/** 唯一战斗属性源；在蓝图类默认值中展开编辑初始数值。 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Instanced, Category = "Combat|GAS", meta = (DisplayName = "战斗属性集"))
	TObjectPtr<UEscapeAttributeSet> AbilityAttributeSet;

	/** 负责架势延迟恢复的组件。 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Combat|GAS", meta = (DisplayName = "架势恢复组件"))
	TObjectPtr<UCombatPostureRecoveryComponent> PostureRecoveryComp;

	/** 玩家战斗目标锁定组件。 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Combat|Targeting", meta = (DisplayName = "战斗目标锁定组件"))
	TObjectPtr<UCombatTargetingComponent> CombatTargetingComp;

	/** 监听 GAS 命中、弹反成功及生命减少，只处理本地镜头反馈。 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Camera|Combat", meta = (DisplayName = "战斗摄像机反馈组件"))
	TObjectPtr<UCombatCameraFeedbackComponent> CameraFeedbackComp;
	
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Component", meta = (DisplayName = "风力模拟组件"))
	TObjectPtr<UWindSimulationComponent> WindSimulationComp;
	
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Component", meta = (DisplayName = "布料细节层级组件"))
	TObjectPtr<UClothLODControllerComponent> ClothLODComponent;
	
	UPROPERTY(EditDefaultsOnly, Category = "UI", meta = (DisplayName = "主界面控件类"))
	TSubclassOf < class UUserWidget > HUDWidgetClass;

	/** 轻击连招 Ability 类。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|GAS", meta = (DisplayName = "轻击连招能力类"))
	TSubclassOf<UGameplayAbility> LightComboAbilityClass;

	/** PowerAttack Ability 类。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|GAS", meta = (DisplayName = "重击能力类"))
	TSubclassOf<UGameplayAbility> PowerAttackAbilityClass;

	/** 闪避 Ability 类。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|GAS", meta = (DisplayName = "闪避能力类"))
	TSubclassOf<UGameplayAbility> DodgeAbilityClass;

	/** 双击 Alt 使用的八向翻滚 Ability，独立于首次按键的闪避配置。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|GAS", meta = (DisplayName = "翻滚能力类"))
	TSubclassOf<UGameplayAbility> RollAbilityClass;

	/** 空中左键使用的三段跳劈 Ability。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|GAS", meta = (DisplayName = "空中攻击能力类"))
	TSubclassOf<UGameplayAbility> AirAttackAbilityClass;

	/** 魂系独立战技架势（L2 长按）Ability 类。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|GAS", meta = (DisplayName = "架势能力类"))
	TSubclassOf<UGameplayAbility> StanceAbilityClass;

	/** 两次成功闪避输入之间允许的间隔；第二次按键消费本次双击。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|Input", meta = (ClampMin = "0.05", ClampMax = "0.6", DisplayName = "翻滚双击间隔"))
	float RollDoubleTapSeconds = 0.28f;

	/** 重击可用时，从本次按下到提交重击的最短游戏时间（秒）。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|Input", meta = (ClampMin = "0.01", UIMin = "0.05", UIMax = "1.0", DisplayName = "重击长按阈值"))
	float PowerAttackHoldSeconds = 0.3f;

	/** 弹反 Ability 类。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|GAS", meta = (DisplayName = "弹反能力类"))
	TSubclassOf<UGameplayAbility> ParryAbilityClass;

	/** 处决 Ability 类。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|GAS", meta = (DisplayName = "处决能力类"))
	TSubclassOf<UGameplayAbility> ExecutionAbilityClass;

	/** Buff 动作 Ability 类；负责播放动画并在 ApplyBuff Notify 帧提交效果。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|GAS", meta = (DisplayName = "增益动作能力类"))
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

	/** [已废弃] 第一人称视角已下线，恒为 false。 */
	UPROPERTY()
	bool bIsFirstPerson = false;

	/** 第一人称已废弃，始终返回 false。 */
	bool IsUsingFirstPersonCamera() const { return false; }
	

	/** Returns CameraBoom subobject **/
	FORCEINLINE class USpringArmComponent* GetCameraBoom() const { return CameraBoom; }

	/** Returns FollowCamera subobject **/
	FORCEINLINE class UCameraComponent* GetFollowCamera() const { return FollowCamera; }
private:
	/** 拦截由菜单持有的游戏输入；UI 快捷键有独立入口。 */
	bool CanRouteGameplayInput() const;
	/** 检查当前角色是否可以接收新的战斗意图。 */
	bool CanRouteCombatInput() const;
	/** 监听 GAS Action.State.Dead 标签变化，在死亡时清理目标锁定。 */
	void HandleDeadTagChanged(const FGameplayTag Tag, int32 NewCount);
	/** 绑定 GAS AttributeSet 的生命归零委托，经仲裁器与延迟死亡锁统一结算玩家死亡。 */
	UFUNCTION()
	void HandleDeathRequested();
	/** 监听探索脱战与交战警戒切换，同步收拔刀武器挂载。 */
	UFUNCTION()
	void HandleCombatModeChanged(EExplorationCombatMode NewMode, EExplorationCombatMode OldMode);
	/** 输入回调根据当前输入模式转发冲刺。 */
	void Input_StartSprint();
	void Input_StopSprint();
	/** 输入回调根据当前输入模式转发世界交互。 */
	void Input_Interact(const FInputActionValue& Value);

	/** 仅在 Owner/Avatar 发生变化时初始化 ASC，并在服务器侧尝试授予默认 Ability。 */
	void InitializeGASActorInfo();

	/** 防止 BeginPlay 与 PossessedBy 的重复入口重复授予默认 Ability。 */
	bool bConfiguredAbilitiesGranted = false;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Combat|Weapon", meta = (AllowPrivateAccess = "true", DisplayName = "已装备武器网格组件"))
	TObjectPtr<UStaticMeshComponent> EquippedWeaponMesh;

	/** 当前装备的可选剑鞘，仅用于显示，不参与武器命中检测。 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Combat|Weapon", meta = (AllowPrivateAccess = "true", DisplayName = "已装备剑鞘"))
	TObjectPtr<UStaticMeshComponent> EquippedSheathMesh;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|Weapon", meta = (AllowPrivateAccess = "true", DisplayName = "默认武器配置"))
	TObjectPtr<UWeaponDefinition> DefaultWeaponDefinition;

	UPROPERTY(Transient)
	TObjectPtr<UWeaponDefinition> CurrentWeaponDefinition = nullptr;



};
