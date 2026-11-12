// Copyright Epic Games, Inc. All Rights Reserved.

#include "Character/EscapeGameCharacter.h"

#include "Character/Components/ClothLODControllerComponent.h"
#include "Engine/LocalPlayer.h"
#include "Camera/CameraComponent.h"
#include "Combat/WeaponDefinition.h"
#include "Combat/EscapeCombatComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/SpringArmComponent.h"
#include "GameFramework/Controller.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "InputActionValue.h"
#include "Core/EscapeGame.h"
#include"Blueprint/UserWidget.h"
#include "Character/Components/SprintComponent.h"
#include "UI/GameHUDWidget.h" 
#include "Character/EscapeGamePlayerController.h"
#include "Engine/EngineTypes.h"
#include "Engine/World.h"
#include "Core/EscapeGameplayTags.h"
#include "Character/Components/WindSimulationComponent.h"
#include "Combat/GAS/EscapeAbilitySystemComponent.h"
#include "Combat/Animation/ANS_CombatWindow.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Combat/Attack/EscapeAttackRuntimeComponent.h"
#include "Combat/GAS/Abilities/EscapeLightComboAbility.h"
#include "Combat/GAS/Abilities/EscapePowerAttackAbility.h"
#include "Combat/GAS/Abilities/EscapeDodgeAbility.h"
#include "Combat/GAS/Abilities/EscapeRollAbility.h"
#include "Combat/GAS/Abilities/EscapeAirAttackAbility.h"
#include "Combat/GAS/Abilities/EscapeParryAbility.h"
#include "Combat/GAS/Abilities/EscapeExecutionAbility.h"
#include "Combat/GAS/Abilities/EscapeBuffAbility.h"
#include "Combat/GAS/Abilities/EscapeDrinkPotionAbility.h"
#include "Combat/Targeting/CombatTargetingComponent.h"
#include "Combat/GAS/CombatPostureRecoveryComponent.h"
#include "Abilities/GameplayAbility.h"
#include "Abilities/GameplayAbilityTypes.h"
#include "Combat/GAS/EscapeAttributeSet.h"
#include "Combat/GAS/EscapeAbilitySystemComponent.h"

#include "Character/Components/StateMachineComponent.h"

AEscapeGameCharacter::AEscapeGameCharacter()
{
	RollAbilityClass = UEscapeRollAbility::StaticClass();
	AirAttackAbilityClass = UEscapeAirAttackAbility::StaticClass();
	// Set size for collision capsule
	GetCapsuleComponent()->InitCapsuleSize(42.f, 96.0f);

	// Don't rotate when the controller rotates. Let that just affect the camera.
	bUseControllerRotationPitch = false;
	bUseControllerRotationYaw = false;
	bUseControllerRotationRoll = false;

	// Configure character movement
	GetCharacterMovement()->bOrientRotationToMovement = true;
	GetCharacterMovement()->RotationRate = FRotator(0.0f, 500.0f, 0.0f);

	// Note: For faster iteration times these variables, and many more, can be tweaked in the Character Blueprint
	// instead of recompiling to adjust them
	GetCharacterMovement()->JumpZVelocity = 500.f;
	GetCharacterMovement()->AirControl = 0.35f;
	GetCharacterMovement()->MaxWalkSpeed = 500.f;
	GetCharacterMovement()->MinAnalogWalkSpeed = 20.f;
	GetCharacterMovement()->BrakingDecelerationWalking = 2000.f;
	GetCharacterMovement()->BrakingDecelerationFalling = 1500.0f;

	// Create a camera boom (pulls in towards the player if there is a collision)
	CameraBoom = CreateDefaultSubobject<USpringArmComponent>(TEXT("CameraBoom"));
	CameraBoom->SetupAttachment(RootComponent);
	CameraBoom->TargetArmLength = 400.0f;
	CameraBoom->bUsePawnControlRotation = true;

	// Create a follow camera
	FollowCamera = CreateDefaultSubobject<UCameraComponent>(TEXT("FollowCamera"));
	FollowCamera->SetupAttachment(CameraBoom, USpringArmComponent::SocketName);
	FollowCamera->bUsePawnControlRotation = false;

	// Create first person camera
	FirstPersonCameraComponent = CreateDefaultSubobject<UCameraComponent>(TEXT("FIrstPersonCamera"));
	FirstPersonCameraComponent->SetupAttachment(GetMesh(),FName("head"));
	FirstPersonCameraComponent->bUsePawnControlRotation = true;
	FirstPersonCameraComponent->SetRelativeLocation(FVector(10.0f,0.0f,0.0f));
	FirstPersonCameraComponent->SetActive(false);
	bIsFirstPerson = false;
	// 创建状态机组件
	StateMachineComp = CreateDefaultSubobject<UStateMachineComponent>(TEXT("StateMachineComp"));
	// 创建冲刺组件
	SprintComp = CreateDefaultSubobject<USprintComponent>(TEXT("SprintComp"));
	// 创建属性组件
	AttributeComp = CreateDefaultSubobject<UAttributeComponent>(TEXT("AttributeComp"));
	// GAS 迁移期间保留旧组件，但新战斗数值、技能与状态统一挂在项目 ASC/AttributeSet 上。
	AbilitySystemComponent = CreateDefaultSubobject<UEscapeAbilitySystemComponent>(TEXT("AbilitySystemComponent"));
	AttackRuntimeComp = CreateDefaultSubobject<UEscapeAttackRuntimeComponent>(TEXT("AttackRuntimeComp"));
	AbilityAttributeSet = CreateDefaultSubobject<UEscapeAttributeSet>(TEXT("AbilityAttributeSet"));
	LightComboAbilityClass = UEscapeLightComboAbility::StaticClass();
	PowerAttackAbilityClass = UEscapePowerAttackAbility::StaticClass();
	DodgeAbilityClass = UEscapeDodgeAbility::StaticClass();
	ParryAbilityClass = UEscapeParryAbility::StaticClass();
	ExecutionAbilityClass = UEscapeExecutionAbility::StaticClass();
	BuffAbilityClass = UEscapeBuffAbility::StaticClass();
	DrinkPotionAbilityClass = UEscapeDrinkPotionAbility::StaticClass();
	// 创建背包组件
	InventoryComp = CreateDefaultSubobject<UInventoryComponent>(TEXT("InventoryComp"));

	InteractComp = CreateDefaultSubobject<UInteractComponent>(TEXT("InteractComp"));
	CombatTargetingComp = CreateDefaultSubobject<UCombatTargetingComponent>(TEXT("CombatTargetingComp"));
	PostureRecoveryComp = CreateDefaultSubobject<UCombatPostureRecoveryComponent>(TEXT("PostureRecoveryComp"));
	
	EscapeCombatComp=CreateDefaultSubobject<UEscapeCombatComponent>(TEXT("EscapeCombatComp"));
	
	WindSimulationComp=CreateDefaultSubobject<UWindSimulationComponent>(TEXT("WindSimulationComp"));
	
	ClothLODComponent=CreateDefaultSubobject<UClothLODControllerComponent>(TEXT("ClothLODComponent"));
	EquippedWeaponMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("EquippedWeaponMesh"));
	EquippedWeaponMesh->SetupAttachment(GetMesh());
	EquippedWeaponMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	EquippedWeaponMesh->SetGenerateOverlapEvents(false);

	EquippedSheathMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("EquippedSheathMesh"));
	EquippedSheathMesh->SetupAttachment(GetMesh());
	EquippedSheathMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	EquippedSheathMesh->SetGenerateOverlapEvents(false);

	GetCharacterMovement()->bOrientRotationToMovement = true;
	GetCharacterMovement()->RotationRate = FRotator(0.0f, 500.0f, 0.0f);

	GetCharacterMovement()->GetNavAgentPropertiesRef().bCanCrouch = true;


}

void AEscapeGameCharacter::SetupPlayerInputComponent(UInputComponent* PlayerInputComponent)
{
	// Set up action bindings
	if (UEnhancedInputComponent* EnhancedInputComponent = Cast<UEnhancedInputComponent>(PlayerInputComponent)) {

		// Jumping
		EnhancedInputComponent->BindAction(JumpAction, ETriggerEvent::Started, this, &AEscapeGameCharacter::DoJumpStart);
		EnhancedInputComponent->BindAction(JumpAction, ETriggerEvent::Completed, this, &ACharacter::StopJumping);

		// Moving
		EnhancedInputComponent->BindAction(MoveAction, ETriggerEvent::Triggered, this, &AEscapeGameCharacter::Move);
		EnhancedInputComponent->BindAction(MoveAction, ETriggerEvent::Completed, this, &AEscapeGameCharacter::ClearCameraRelativeMoveDirection);
		EnhancedInputComponent->BindAction(MoveAction, ETriggerEvent::Canceled, this, &AEscapeGameCharacter::ClearCameraRelativeMoveDirection);
		EnhancedInputComponent->BindAction(MouseLookAction, ETriggerEvent::Triggered, this, &AEscapeGameCharacter::Look);

		// Looking
		EnhancedInputComponent->BindAction(LookAction, ETriggerEvent::Triggered, this, &AEscapeGameCharacter::Look);
		EnhancedInputComponent->BindAction(SprintAction, ETriggerEvent::Started, SprintComp, &USprintComponent::StartSprinting);
		EnhancedInputComponent->BindAction(SprintAction, ETriggerEvent::Completed, SprintComp, &USprintComponent::StopSprinting);
		EnhancedInputComponent->BindAction(CrouchAction, ETriggerEvent::Started, this, &AEscapeGameCharacter::StartCrouch);
		EnhancedInputComponent->BindAction(CrouchAction, ETriggerEvent::Completed, this, &AEscapeGameCharacter::StopCrouch);
		
		
		// 注意第三个参数是 InteractComp，第四个参数是组件的函数地址			
		EnhancedInputComponent->BindAction(InventoryAction, ETriggerEvent::Started, InteractComp, &UInteractComponent::RequestToggleInventory);

		// 交互键也是同理
		EnhancedInputComponent->BindAction(InteractAction, ETriggerEvent::Started, InteractComp, &UInteractComponent::OnInteract);

		//切换视角
		EnhancedInputComponent->BindAction(ToggleCameraAction, ETriggerEvent::Started, this, &AEscapeGameCharacter::ToggleCameraMode);
		//使用物品
		EnhancedInputComponent->BindAction(UseItemAction, ETriggerEvent::Started, this, &AEscapeGameCharacter::Input_UseItem);
		//连击函数
		EnhancedInputComponent->BindAction(AttackAction, ETriggerEvent::Started, this, &AEscapeGameCharacter::Input_LightAttack);
		EnhancedInputComponent->BindAction(AttackAction, ETriggerEvent::Completed, this, &AEscapeGameCharacter::Input_AttackReleased);
		EnhancedInputComponent->BindAction(AttackAction, ETriggerEvent::Canceled, this, &AEscapeGameCharacter::CancelAttackInput);
		EnhancedInputComponent->BindAction(DodgeAction, ETriggerEvent::Started, this, &AEscapeGameCharacter::Input_Dodge);
		EnhancedInputComponent->BindAction(ParryAction, ETriggerEvent::Started, this, &AEscapeGameCharacter::Input_Parry);
		EnhancedInputComponent->BindAction(LockOnAction, ETriggerEvent::Started, this, &AEscapeGameCharacter::Input_ToggleLockOn);
		EnhancedInputComponent->BindAction(ExecutionAction, ETriggerEvent::Started, this, &AEscapeGameCharacter::Input_Execution);

		if (QuestAction)
		{
			// Character 只转发输入，Journal 的创建、缓存和输入模式由 PlayerController 管理。
			EnhancedInputComponent->BindAction(
				QuestAction,
				ETriggerEvent::Started,
				this,
				&AEscapeGameCharacter::Input_ToggleQuestJournal);
		}
		else
		{
			UE_LOG(LogTemp, Warning, TEXT("QuestJournal 输入未绑定：QuestAction 为空。Character=%s。"),
				*GetNameSafe(this));
		}
	    
	}
	else
	{
		UE_LOG(LogEscapeGame, Error, TEXT("'%s' Failed to find an Enhanced Input component! This template is built to use the Enhanced Input system. If you intend to use the legacy system, then you will need to update this C++ file."), *GetNameSafe(this));
	}
}

void AEscapeGameCharacter::Input_ToggleQuestJournal()
{
	AEscapeGamePlayerController* EscapePlayerController =
		Cast<AEscapeGamePlayerController>(GetController());
	if (!EscapePlayerController)
	{
		UE_LOG(LogTemp, Warning, TEXT("QuestJournal 输入转发失败：PlayerController 类型不匹配。Character=%s，Controller=%s。"),
			*GetNameSafe(this),
			*GetNameSafe(GetController()));
		return;
	}

	EscapePlayerController->ToggleQuestJournalUI();
}

void AEscapeGameCharacter::PossessedBy(AController* NewController)
{
	Super::PossessedBy(NewController);

	// PossessedBy 只在服务器调用，确保服务器先建立 Owner/Avatar 和默认 Ability。
	if (HasAuthority())
	{
		InitializeGASActorInfo();
	}
}

void AEscapeGameCharacter::InitializeGASActorInfo()
{
	if (!AbilitySystemComponent)
	{
		UE_LOG(LogTemp, Warning, TEXT("GAS ActorInfo 初始化被跳过：AbilitySystemComponent 为空。Character=%s。"),
			*GetNameSafe(this));
		return;
	}

	// BeginPlay 与 PossessedBy 的调用先后不固定；只有 ActorInfo 实际变化时才重新初始化。
	if (AbilitySystemComponent->GetOwnerActor() != this || AbilitySystemComponent->GetAvatarActor() != this)
	{
		AbilitySystemComponent->InitializeAbilityActorInfo(this, this);
	}

	GrantConfiguredAbilities();
}

void AEscapeGameCharacter::BeginPlay()
{
    Super::BeginPlay();

	// 本地 BeginPlay 保留为非服务器实例的 ActorInfo 兼容路径。
	InitializeGASActorInfo();

	if (DefaultWeaponDefinition)
	{
		EquipWeapon(DefaultWeaponDefinition);
	}

    // ==========================================
    // 🛠️ 【基础调试】核心挂载组件状态大排查
    // ==========================================
    UE_LOG(LogTemp, Warning, TEXT("=========== 香子兰组件体检开始 ==========="));

    if (StateMachineComp)
    {
        UE_LOG(LogTemp, Log, TEXT("✅ 状态机组件挂载成功！类名: %s"), *StateMachineComp->GetClass()->GetName());
    }
    else
    {
        UE_LOG(LogTemp, Error, TEXT("❌ 警报！StateMachineComp 是空指针(nullptr)喵！"));
    }

    if (SprintComp)
    {
        UE_LOG(LogTemp, Log, TEXT("✅ 冲刺组件挂载成功！类名: %s"), *SprintComp->GetClass()->GetName());
    }
    else
    {
        UE_LOG(LogTemp, Error, TEXT("❌ 警报！SprintComp 是空指针(nullptr)喵！"));
    }

    if (AttributeComp)
    {
        UE_LOG(LogTemp, Log, TEXT("✅ 属性组件挂载成功！类名: %s"), *AttributeComp->GetClass()->GetName());
    }
    else
    {
        UE_LOG(LogTemp, Error, TEXT("❌ 警报！AttributeComp 是空指针(nullptr)喵！"));
    }

    if (InventoryComp)
    {
        UE_LOG(LogTemp, Log, TEXT("✅ 背包组件挂载成功！类名: %s"), *InventoryComp->GetClass()->GetName());
    }
    else
    {
        UE_LOG(LogTemp, Error, TEXT("❌ 警报！InventoryComp 是空指针(nullptr)喵！"));
    }

    UE_LOG(LogTemp, Warning, TEXT("========================================"));


    // ==========================================
    // 基础业务逻辑层：本地玩家创建 UI
    // ==========================================
    UE_LOG(LogTemp, Warning, TEXT("HUD诊断：IsLocallyControlled=%s, HUDWidgetClass=%s, Controller=%s"),
        IsLocallyControlled() ? TEXT("true") : TEXT("false"),
        HUDWidgetClass ? *HUDWidgetClass->GetName() : TEXT("None"),
        GetController() ? *GetController()->GetName() : TEXT("None"));

    if (IsLocallyControlled() && HUDWidgetClass)
    {
        AEscapeGamePlayerController* PC = Cast<AEscapeGamePlayerController>(GetController());
        UGameHUDWidget* HUD = CreateWidget<UGameHUDWidget>(GetWorld(), HUDWidgetClass);
        if (HUD)
        {
            UE_LOG(LogTemp, Warning, TEXT("HUD诊断：CreateWidget 成功，准备 AddToViewport。Widget=%s"), *HUD->GetName());
            HUD->AddToViewport(); //
            UE_LOG(LogTemp, Warning, TEXT("HUD诊断：AddToViewport 已执行，准备 InitializeWidget。"));
			HUD->InitializeGASWidget(AbilityAttributeSet, SprintComp, InventoryComp);
        }
        else
        {
            UE_LOG(LogTemp, Error, TEXT("HUD诊断：CreateWidget 失败。请检查 HUDWidgetClass 是否继承自 GameHUDWidget。"));
        }

        if (PC && InteractComp)
        {
            // 当组件喊话时 -> 自动调用控制器的 ToggleInventoryUI
            InteractComp->OnRequestToggleInventory.AddDynamic(PC, &AEscapeGamePlayerController::ToggleInventoryUI); //
        }
    }
    else
    {
        UE_LOG(LogTemp, Error, TEXT("HUD诊断：跳过 HUD 创建。原因可能是非本地控制角色，或 HUDWidgetClass 未配置。"));
    }
}

UAbilitySystemComponent* AEscapeGameCharacter::GetAbilitySystemComponent() const
{
	return AbilitySystemComponent;
}
void AEscapeGameCharacter::Move(const FInputActionValue& Value)
{
	FVector2D MovementVector = Value.Get<FVector2D>();
	if (MovementVector.IsNearlyZero())
	{
		ClearCameraRelativeMoveDirection();
	}
	if (StateMachineComp)
	{
		const ECharacterState CurrentState = StateMachineComp->GetCurrentState();
		if (CurrentState == ECharacterState::Dead || CurrentState == ECharacterState::Stunned ||
			CurrentState == ECharacterState::HitReact || CurrentState == ECharacterState::KnockDown)
		{
			return;
		}
	}

	// 【核心修复】：只要轴向有输入，说明玩家正在尝试位移
	if (!MovementVector.IsZero() && StateMachineComp)
	{
		ECharacterState CurrentState = StateMachineComp->GetCurrentState();
		// 只有当前是 Idle 时才切为 Moving，绝对不能打断 Attacking、Sprinting、Stunned 等高优先级状态
		if (CurrentState == ECharacterState::Idle)
		{
			StateMachineComp->SetState(ECharacterState::Moving);
		}
	}

	// 保持原有的底层移动路由不变
	DoMove(MovementVector.X, MovementVector.Y);
}

void AEscapeGameCharacter::Look(const FInputActionValue& Value)
{
	// input is a Vector2D
	FVector2D LookAxisVector = Value.Get<FVector2D>();

	// route the input
	DoLook(LookAxisVector.X, LookAxisVector.Y);
}

void AEscapeGameCharacter::DoMove(float Right, float Forward)
{
	if (Controller && Controller->IsMoveInputIgnored())
	{
		ClearCameraRelativeMoveDirection();
		return;
	}
	if (GetController() != nullptr)
	{
		const FRotator CameraYaw(0.f, GetControlRotation().Yaw, 0.f);
		const FVector CameraForward = FRotationMatrix(CameraYaw).GetUnitAxis(EAxis::X);
		const FVector CameraRight = FRotationMatrix(CameraYaw).GetUnitAxis(EAxis::Y);
		const FVector CameraWorldInput = CameraForward * Forward + CameraRight * Right;
		LastCameraRelativeMoveDirection = CameraWorldInput.GetSafeNormal2D();
		if (LastCameraRelativeMoveDirection.IsNearlyZero())
		{
			ClearCameraRelativeMoveDirection();
		}
		if (SprintComp)
		{
			SprintComp->SetMovementInputActive(!LastCameraRelativeMoveDirection.IsNearlyZero());
		}

		if (CombatTargetingComp && CombatTargetingComp->IsLocked())
		{
			// 先把镜头空间输入转换为世界方向，再投影到“朝向目标/绕目标”局部坐标。
			const FVector RelativeInput = CombatTargetingComp->GetTargetRelativeDirection(CameraWorldInput);
			const FVector TargetForward = (CombatTargetingComp->GetCurrentTarget()->GetActorLocation() - GetActorLocation()).GetSafeNormal2D();
			const FVector TargetRight = FVector::CrossProduct(FVector::UpVector, TargetForward).GetSafeNormal();
			AddMovementInput(TargetForward, RelativeInput.X);
			AddMovementInput(TargetRight, RelativeInput.Y);
			return;
		}

		// find out which way is forward
		const FRotator Rotation = GetController()->GetControlRotation();
		const FRotator YawRotation(0, Rotation.Yaw, 0);

		// get forward vector
		const FVector ForwardDirection = FRotationMatrix(YawRotation).GetUnitAxis(EAxis::X);

		// get right vector 
		const FVector RightDirection = FRotationMatrix(YawRotation).GetUnitAxis(EAxis::Y);

		// add movement 
		AddMovementInput(ForwardDirection, Forward);
		AddMovementInput(RightDirection, Right);
		
	}
	else
	{
		ClearCameraRelativeMoveDirection();
	}
}

void AEscapeGameCharacter::ClearCameraRelativeMoveDirection()
{
	LastCameraRelativeMoveDirection = FVector::ZeroVector;
	if (SprintComp)
	{
		SprintComp->SetMovementInputActive(false);
	}
	if (AbilitySystemComponent)
	{
		if (UEscapeDodgeAbility* Dodge = Cast<UEscapeDodgeAbility>(AbilitySystemComponent->GetAnimatingAbility()))
		{
			Dodge->NotifyMovementInputReleased();
		}
	}
}

void AEscapeGameCharacter::DoLook(float Yaw, float Pitch)
{
	if (GetController() != nullptr)
	{
		// add yaw and pitch input to controller
		AddControllerYawInput(Yaw);
		AddControllerPitchInput(Pitch);
	}
}

void AEscapeGameCharacter::Jump()
{
	if (AbilitySystemComponent &&
		AbilitySystemComponent->HasMatchingGameplayTag(EscapeGameplayTags::Action_State_Rolling))
	{
		return;
	}
	// 起跳请求打断 Alt 双击序列，落地后不会把旧闪避输入当成翻滚首击。
	LastDodgeInputTime = -1.0;
	Super::Jump();
}

bool AEscapeGameCharacter::CanJumpInternal_Implementation() const
{
	return !(AbilitySystemComponent &&
		AbilitySystemComponent->HasMatchingGameplayTag(EscapeGameplayTags::Action_State_Rolling)) &&
		Super::CanJumpInternal_Implementation();
}

void AEscapeGameCharacter::DoJumpStart()
{
	// 1. 查岗：如果被定身（打开了背包），直接无视跳跃请求
	if (Controller && Controller->IsMoveInputIgnored())
	{
		UE_LOG(LogTemp, Warning, TEXT("跳跃被拒绝：当前 Controller 正在忽略移动输入，通常是背包或 UI 打开中。"));
		return;
	}
	
	if (StateMachineComp)
	{
		const ECharacterState State = StateMachineComp->GetCurrentState();
		if (State == ECharacterState::Dead || State == ECharacterState::Stunned ||
			State == ECharacterState::HitReact || State == ECharacterState::KnockDown)
		{
			return;
		}
	}
	if (AbilitySystemComponent && AbilitySystemComponent->IsExecutionLocked())
	{
		return;
	}

	const bool bLegacyAttack = EscapeCombatComp &&
		(EscapeCombatComp->HasCombatTag(EscapeGameplayTags::Action_State_Attacking) ||
		 EscapeCombatComp->HasCombatTag(EscapeGameplayTags::Action_Combat_Heavy_Charge) ||
		 EscapeCombatComp->HasCombatTag(EscapeGameplayTags::Action_ChargedAttack_Release));
	const bool bGASAttack = AbilitySystemComponent &&
		AbilitySystemComponent->HasMatchingGameplayTag(EscapeGameplayTags::Action_State_Attacking);
	if (bLegacyAttack || bGASAttack)
	{
		// 先确认物理条件允许起跳，不能仅因按下跳跃就取消一个无法离地的攻击。
		if (!bAllowJumpCancelAttackRecovery || !CanJump() || !AbilitySystemComponent || bLegacyAttack)
		{
			return;
		}
		UGameplayAbility* Attack = AbilitySystemComponent->GetAnimatingAbility();
		UAnimMontage* Montage = AbilitySystemComponent->GetCurrentMontage();
		UAnimInstance* Anim = GetMesh() ? GetMesh()->GetAnimInstance() : nullptr;
		const FAnimMontageInstance* Instance = Anim && Montage
			? Anim->GetActiveInstanceForMontage(Montage) : nullptr;
		if (!Instance && Anim && Montage)
		{
			Instance = Anim->GetInstanceForMontage(Montage);
		}
		if (!Attack || !Attack->IsActive() ||
			(!Cast<UEscapeLightComboAbility>(Attack) && !Cast<UEscapePowerAttackAbility>(Attack)) ||
			Attack->GetCurrentMontage() != Montage || !Instance)
		{
			return;
		}
		// 读取当前 Ability 自己的 Montage 位置，旧动作残留的 Loose Tag 不能放行新动作。
		const float Position = Instance->GetPosition();
		bool bInsideRecoveryWindow = false;
		for (const FAnimNotifyEvent& Event : Montage->Notifies)
		{
			const UANS_CombatWindow* Window = Cast<UANS_CombatWindow>(Event.NotifyStateClass);
			if (Window && Window->WindowTag == EscapeGameplayTags::Window_Combat_DodgeCancel &&
				Position >= Event.GetTriggerTime() && Position < Event.GetEndTriggerTime())
			{
				bInsideRecoveryWindow = true;
				break;
			}
		}
		if (!bInsideRecoveryWindow)
		{
			return;
		}
		// 精确取消当前玩家攻击，让 Ability 对称清理检测、输入窗口与 Montage Task。
		AbilitySystemComponent->CancelAbilityHandle(Attack->GetCurrentAbilitySpecHandle());
		if (AbilitySystemComponent->HasMatchingGameplayTag(EscapeGameplayTags::Action_State_Attacking))
		{
			return;
		}
		CancelAttackInput();
	}
	Jump();
}

void AEscapeGameCharacter::DoJumpEnd()
{
	// signal the character to stop jumping
	StopJumping();
}

void AEscapeGameCharacter::StartCrouch()
{
	// 【安全检查1】获取 CharacterMovement，必须判空
	UCharacterMovementComponent* MovementComp = GetCharacterMovement();
	if (!MovementComp)
	{
		UE_LOG(LogTemp, Warning, TEXT("下蹲失败：CharacterMovementComponent 为空。"));
		return;
	}

	// 【安全检查2】只有在非下落时才能蹲伏
	if (MovementComp->IsFalling())
	{
		UE_LOG(LogTemp, Warning, TEXT("下蹲被拒绝：角色正在下落，不能进入 Crouch。"));
		return;
	}

	// 【安全检查3】检查 SprintComp 是否有效
	if (SprintComp && SprintComp->IsSprintRequested())
	{
		UE_LOG(LogTemp, Warning, TEXT("下蹲被拒绝：当前正在请求冲刺，避免冲刺和下蹲状态互相覆盖。"));
		return;
	}

	Crouch();
}

void AEscapeGameCharacter::StopCrouch()
{
	UnCrouch();
}
void AEscapeGameCharacter::ToggleCameraMode()
{
	bIsFirstPerson = !bIsFirstPerson;
	if (bIsFirstPerson)
	{	
		FollowCamera->SetActive(false);
		FirstPersonCameraComponent->SetActive(true);
		bUseControllerRotationYaw = true;
		
	}
	else
	{
		FollowCamera->SetActive(true);
		FirstPersonCameraComponent->SetActive(false);
		bUseControllerRotationYaw = false;
	}
}

void AEscapeGameCharacter::Input_UseItem(const FInputActionValue& Value)
{
	// 1. 先判断布尔值，确保按键确实触发了 (虽然 Started 肯定是触发了)
	const bool bIsPressed = Value.Get<bool>();

	if (bIsPressed && InventoryComp) // 别忘了判空！
	{
		// 2. 这里就是“桥梁”！
		// 角色知道 CurrentSelectedSlotIndex 是多少，把它传给组件
		InventoryComp->UseItem(CurrentSelectedSlotIndex);
	}
	else if (bIsPressed)
	{
		UE_LOG(LogTemp, Warning, TEXT("使用物品失败：InventoryComp 为空，Slot=%d。"), CurrentSelectedSlotIndex);
	}
}

void AEscapeGameCharacter::Input_LightAttack()
{
	if (!AbilitySystemComponent || !GetWorld() || bAttackInputHeld)
	{
		return;
	}

	if (GetCharacterMovement() && GetCharacterMovement()->IsFalling())
	{
		// 空中输入不参与地面轻重击的按住/松开判定，激活失败也不改为地面轻击。
		bAttackInputHeld = true;
		bAirAttackInputHeld = true;
		FGameplayTagContainer AirAttackAbilityTags;
		AirAttackAbilityTags.AddTag(EscapeGameplayTags::Ability_Combat_AirAttack);
		AbilitySystemComponent->TryActivateAbilitiesByTag(AirAttackAbilityTags, true);
		return;
	}

	AttackInputPressedTime = GetWorld()->GetTimeSeconds();
	bAttackInputHeld = true;
	bDeferredLightAttackInput =
		AbilitySystemComponent->HasMatchingGameplayTag(EscapeGameplayTags::Combat_PowerAttackReady) &&
		AbilitySystemComponent->CanStartPowerAttack();
	if (!bDeferredLightAttackInput)
	{
		SubmitLightAttackInput();
	}
}

void AEscapeGameCharacter::Input_AttackReleased()
{
	if (!bAttackInputHeld)
	{
		return;
	}
	if (bAirAttackInputHeld)
	{
		CancelAttackInput();
		return;
	}
	const bool bSubmitDeferredLight = bDeferredLightAttackInput;
	const double HeldSeconds = GetWorld() ? GetWorld()->GetTimeSeconds() - AttackInputPressedTime : 0.0;
	CancelAttackInput();
	if (!AbilitySystemComponent)
	{
		return;
	}

	if (HeldSeconds + UE_KINDA_SMALL_NUMBER >= PowerAttackHoldSeconds &&
		AbilitySystemComponent->HasMatchingGameplayTag(EscapeGameplayTags::Combat_PowerAttackReady) &&
		AbilitySystemComponent->CanStartPowerAttack())
	{
		FGameplayTagContainer PowerAttackTags;
		PowerAttackTags.AddTag(EscapeGameplayTags::Ability_Combat_PowerAttack);
		// 目标失效时不消费资格，也不把已明确的重击意图改成另一轮轻击。
		AbilitySystemComponent->TryActivateAbilitiesByTag(PowerAttackTags, true);
		return;
	}
	if (bSubmitDeferredLight)
	{
		SubmitLightAttackInput();
	}
}

void AEscapeGameCharacter::CancelAttackInput()
{
	bAirAttackInputHeld = false;
	bAttackInputHeld = false;
	bDeferredLightAttackInput = false;
	AttackInputPressedTime = 0.0;
}

void AEscapeGameCharacter::SubmitLightAttackInput()
{
	if (!AbilitySystemComponent)
	{
		return;
	}
	// 新连招可激活时从第一段开始；已在连招中时把输入交给当前实例缓存。
	FGameplayTagContainer LightComboTags;
	LightComboTags.AddTag(EscapeGameplayTags::Ability_Combat_LightCombo);
	if (!AbilitySystemComponent->TryActivateAbilitiesByTag(LightComboTags, true))
	{
		AbilitySystemComponent->QueueLightComboInput();
	}
}

void AEscapeGameCharacter::Input_Dodge()
{
	const UCharacterMovementComponent* Movement = GetCharacterMovement();
	if (!Movement || !Movement->IsMovingOnGround() || bPressedJump)
	{
		// 尚未执行的起跳请求也算锁定，拒绝的空中 Alt 不参与后续双击判定。
		LastDodgeInputTime = -1.0;
		return;
	}
	if (!AbilitySystemComponent)
	{
		return;
	}

	const double Now = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0;
	const bool bDoubleTap = LastDodgeInputTime >= 0.0 && Now >= LastDodgeInputTime &&
		Now - LastDodgeInputTime <= RollDoubleTapSeconds;
	LastDodgeInputTime = -1.0;
	FGameplayTagContainer AbilityTags;
	AbilityTags.AddTag(bDoubleTap ? EscapeGameplayTags::Ability_Combat_Roll : EscapeGameplayTags::Ability_Combat_Dodge);
	if (AbilitySystemComponent->TryActivateAbilitiesByTag(AbilityTags, true))
	{
		if (!bDoubleTap)
		{
			LastDodgeInputTime = Now;
		}
		// 已结束轻击后的蓄力也可被闪避取消，松开左键不再回放旧输入。
		CancelAttackInput();
	}
}

void AEscapeGameCharacter::Input_Parry()
{
	if (!AbilitySystemComponent)
	{
		return;
	}

	FGameplayTagContainer AbilityTags;
	AbilityTags.AddTag(EscapeGameplayTags::Ability_Combat_Parry);
	if (AbilitySystemComponent->TryActivateAbilitiesByTag(AbilityTags, true))
	{
		CancelAttackInput();
	}
}

void AEscapeGameCharacter::Input_ToggleLockOn()
{
	if (CombatTargetingComp)
	{
		CombatTargetingComp->ToggleLock();
	}
}

void AEscapeGameCharacter::Input_Execution()
{
	if (!AbilitySystemComponent || !CombatTargetingComp)
	{
		return;
	}

	AActor* TargetActor = CombatTargetingComp->GetCurrentTarget();
	if (!TargetActor)
	{
		UE_LOG(LogTemp, VeryVerbose, TEXT("Execution 输入被忽略：当前没有锁定目标。"));
		return;
	}

	// ASC 暂存目标供 ExecutionAbility 激活时消费；激活失败必须清空，避免下次复用。
	AbilitySystemComponent->SetPendingExecutionTarget(TargetActor);
	FGameplayTagContainer AbilityTags;
	AbilityTags.AddTag(EscapeGameplayTags::Ability_Combat_Execution);
	if (!AbilitySystemComponent->TryActivateAbilitiesByTag(AbilityTags, true))
	{
		AbilitySystemComponent->SetPendingExecutionTarget(nullptr);
	}
	else
	{
		CancelAttackInput();
	}
}

void AEscapeGameCharacter::GrantConfiguredAbilities()
{
	if (!AbilitySystemComponent || !HasAuthority() || bConfiguredAbilitiesGranted)
	{
		return;
	}

	// 集中遍历编辑器可覆盖的 Ability 类，避免每个能力重复一套授予代码。
	const TSubclassOf<UGameplayAbility> AbilityClasses[] = {
		LightComboAbilityClass,
		PowerAttackAbilityClass,
		DodgeAbilityClass,
		RollAbilityClass,
		AirAttackAbilityClass,
		ParryAbilityClass,
		ExecutionAbilityClass,
		BuffAbilityClass,
		DrinkPotionAbilityClass};

	for (const TSubclassOf<UGameplayAbility>& AbilityClass : AbilityClasses)
	{
		if (AbilityClass)
		{
			AbilitySystemComponent->GiveAbility(FGameplayAbilitySpec(AbilityClass, 1, INDEX_NONE, this));
		}
	}

	// 配置类在 BeginPlay 前已由 CDO/Blueprint 确定；本 Pawn 生命周期内只执行一次授予。
	bConfiguredAbilitiesGranted = true;
}

UAnimMontage* AEscapeGameCharacter::GetDrinkPotionMontage(bool bIsMoving, bool bIsRunning) const
{
	if (!bIsMoving)
	{
		return DrinkPotionStandingMontage;
	}
	return bIsRunning ? DrinkPotionRunMontage : DrinkPotionWalkMontage;
}

FCombatDamageResult AEscapeGameCharacter::ApplyDamage_Implementation(const FCombatDamageContext& DamageContext)
{
	FCombatDamageResult result;
	if (!AbilitySystemComponent || !AbilityAttributeSet || !StateMachineComp)
	{
		UE_LOG(LogTemp, Warning, TEXT("受击失败：GAS AttributeSet=%s, AbilitySystemComponent=%s, StateMachineComp=%s。"),
			*GetNameSafe(AbilityAttributeSet),
			*GetNameSafe(AbilitySystemComponent),
			*GetNameSafe(StateMachineComp));
		return result;
	}

	if (StateMachineComp->GetCurrentState() == ECharacterState::Dead)
	{
		UE_LOG(LogTemp, Warning, TEXT("受击被忽略：角色已经死亡，Instigator=%s, Damage=%.2f。"),
			*GetNameSafe(DamageContext.InstigatorActor),
			DamageContext.DamageValue);
		return result;
	}
	const float DamageToApply = FMath::Max(0.f, DamageContext.DamageValue);
	const float PostureDamageToApply = FMath::Max(0.f, DamageContext.PostureDamageValue);
	if (DamageToApply <= 0.f && PostureDamageToApply <= 0.f)
	{
		UE_LOG(LogTemp, Warning, TEXT("受击被忽略：生命与架势伤害均为零，Instigator=%s, Damage=%.2f, PostureDamage=%.2f。"),
			*GetNameSafe(DamageContext.InstigatorActor),
			DamageContext.DamageValue,
			DamageContext.PostureDamageValue);
		return result;
	}

	// 兼容旧 IEscapeCombatDamageable 入口时，也必须遵守 GAS 无敌状态。
	if (AbilitySystemComponent->HasMatchingGameplayTag(EscapeGameplayTags::State_Status_Invincible))
	{
		UE_LOG(LogTemp, VeryVerbose, TEXT("受击被忽略：角色处于无敌窗口，Instigator=%s。"),
			*GetNameSafe(DamageContext.InstigatorActor));
		return result;
	}

	// 伤害结果由 GAS AttributeSet 的实际扣血量反推，避免 Clamp 导致返回值和真实生命不同步。
	const float OldHealth = AbilityAttributeSet->GetHealth();
	const float OldPosture = AbilityAttributeSet->GetPosture();
	if (!AbilitySystemComponent->ApplyCombatEffectToTarget(
		AbilitySystemComponent,
		DamageToApply,
		PostureDamageToApply,
		0.f,
		DamageContext.InstigatorActor,
		DamageContext.InstigatorActor))
	{
		UE_LOG(LogTemp, Warning, TEXT("受击失败：GAS Combat Effect 未应用，Instigator=%s。"),
			*GetNameSafe(DamageContext.InstigatorActor));
		return result;
	}
	const float NewHealth = AbilityAttributeSet->GetHealth();
	const float NewPosture = AbilityAttributeSet->GetPosture();
	
	const float ActualDamage = FMath::Max(0.f, OldHealth - NewHealth);
	
	result.bApplied = ActualDamage > 0.f;
	
	result.ActualDamage = ActualDamage;
	result.ActualPostureDamage = FMath::Max(0.f, OldPosture - NewPosture);
	result.bPostureDamageApplied = result.ActualPostureDamage > 0.f;
	
	result.bKilled = NewHealth <= 0.f && OldHealth > 0.f;
	
	if (result.bKilled)
	{
		StateMachineComp->ApplyDeath();
	}
	
	if (result.bApplied && GetCharacterMovement())
	{
		GetCharacterMovement()->AddImpulse(DamageContext.HitImpulse);
	}
	return result;
}

void AEscapeGameCharacter::RequestDamageReaction_Implementation(
	const FCombatDamageContext& DamageContext,
	const FCombatDamageResult& DamageResult)
{
	if (StateMachineComp)
	{
		StateMachineComp->RequestDamageReaction(DamageContext, DamageResult);
	}
}

float AEscapeGameCharacter::GetBaseDamage_Implementation() const
{
	return EscapeCombatComp ? EscapeCombatComp->GetCurrentActionBaseDamage() : 0.f;
}

int32 AEscapeGameCharacter::GetCurrentComboCount_Implementation() const
{
	return EscapeCombatComp ? EscapeCombatComp->GetCurrentComboCount() : 0;
}

void AEscapeGameCharacter::NotifyHitConfirmed_Implementation(AActor* HitTarget, const FHitResult& HitResult)
{
	UE_LOG(
		LogTemp,
		Log,
		TEXT("命中确认：Target=%s, ImpactPoint=%s"),
		*GetNameSafe(HitTarget),
		*HitResult.ImpactPoint.ToCompactString()
	);
}


bool AEscapeGameCharacter::EquipWeapon(UWeaponDefinition* WeaponDef)
{
	if (!WeaponDef)
	{
		UE_LOG(LogTemp, Log, TEXT("装备武器请求为空：执行卸下当前武器。"));
		UnequipWeapon();
		return true;
	}

	if (!WeaponDef->WeaponMesh || !EquippedWeaponMesh || !GetMesh())
	{
		UE_LOG(LogTemp, Warning, TEXT("装备武器失败：WeaponDef=%s, WeaponMesh=%s, EquippedWeaponMesh=%s, CharacterMesh=%s。"),
			*GetNameSafe(WeaponDef),
			*GetNameSafe(WeaponDef->WeaponMesh),
			*GetNameSafe(EquippedWeaponMesh),
			*GetNameSafe(GetMesh()));
		return false;
	}

	if (!GetMesh()->DoesSocketExist(WeaponDef->AttachSocketName))
	{
		UE_LOG(LogTemp, Warning, TEXT("装备武器失败：角色缺少挂载 Socket [%s]"), *WeaponDef->AttachSocketName.ToString());
		return false;
	}

	// 先完整验证可选剑鞘，失败时保留当前装备及其攻击生命周期。
	if (WeaponDef->SheathMesh && (!EquippedSheathMesh || !GetMesh()->DoesSocketExist(WeaponDef->SheathAttachSocketName)))
	{
		UE_LOG(LogTemp, Warning, TEXT("装备武器失败：剑鞘组件不可用或角色缺少剑鞘插槽 [%s]。"),
			*WeaponDef->SheathAttachSocketName.ToString());
		return false;
	}

	// 先作废旧攻击，再复用武器组件，避免旧轨迹跨到新武器并沿用旧伤害快照。
	if (AttackRuntimeComp)
	{
		AttackRuntimeComp->EndAllAttacks();
	}
	EquippedWeaponMesh->SetStaticMesh(WeaponDef->WeaponMesh);
	EquippedWeaponMesh->AttachToComponent(
		GetMesh(),
		FAttachmentTransformRules::SnapToTargetNotIncludingScale,
		WeaponDef->AttachSocketName
	);

	if (EquippedSheathMesh)
	{
		EquippedSheathMesh->SetStaticMesh(WeaponDef->SheathMesh);
		if (WeaponDef->SheathMesh)
		{
			EquippedSheathMesh->AttachToComponent(
				GetMesh(), FAttachmentTransformRules::SnapToTargetNotIncludingScale, WeaponDef->SheathAttachSocketName);
		}
	}

	if (EscapeCombatComp)
	{
		EscapeCombatComp->SetEquippedWeapon(WeaponDef, EquippedWeaponMesh);
	}
	else
	{
		UE_LOG(LogTemp, Warning, TEXT("装备武器警告：EscapeCombatComp 为空，武器 Mesh 已挂载但战斗组件不会读取武器数据。"));
	}

	CurrentWeaponDefinition = WeaponDef;
	return true;
}

void AEscapeGameCharacter::UnequipWeapon()
{
	// 清空 Mesh 前同步作废攻击身份，当前 Sweep 的剩余候选也会被拒绝。
	if (AttackRuntimeComp)
	{
		AttackRuntimeComp->EndAllAttacks();
	}
	CurrentWeaponDefinition = nullptr;

	if (EquippedWeaponMesh)
	{
		EquippedWeaponMesh->SetStaticMesh(nullptr);
	}

	if (EquippedSheathMesh)
	{
		EquippedSheathMesh->SetStaticMesh(nullptr);
	}

	if (EscapeCombatComp)
	{
		EscapeCombatComp->ClearEquippedWeapon();
	}
}
