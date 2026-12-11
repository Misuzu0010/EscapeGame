// Copyright Epic Games, Inc. All Rights Reserved.

#include "Character/EscapeGameCharacter.h"
#include "AbilitySystemGlobals.h"

#include "Character/Components/ClothLODControllerComponent.h"
#include "Engine/LocalPlayer.h"
#include "Camera/CameraComponent.h"
#include "Camera/CombatCameraFeedbackComponent.h"
#include "Camera/EscapeSpringArmComponent.h"
#include "Combat/WeaponDefinition.h"
#include "Equipment/EquipmentComponent.h"
#include "Combat/FSM/ActionRequestComponent.h"
#include "Combat/FSM/CombatActionArbiterComponent.h"
#include "Combat/FSM/CombatWindowComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/SpringArmComponent.h"
#include "GameFramework/Controller.h"
#include "InputActionValue.h"
#include "Core/EscapeGame.h"
#include "Core/EscapeGameGameMode.h"
#include"Blueprint/UserWidget.h"
#include "Character/Components/SprintComponent.h"
#include "UI/GameHUDWidget.h" 
#include "Character/EscapeGamePlayerController.h"
#include "Engine/EngineTypes.h"
#include "Engine/World.h"
#include "Core/EscapeGameplayTags.h"
#include "Character/Components/WindSimulationComponent.h"
#include "Combat/GAS/EscapeAbilitySystemComponent.h"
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
#include "Combat/GAS/Abilities/EscapeStanceAbility.h"
#include "Combat/Targeting/CombatTargetingComponent.h"
#include "Combat/GAS/CombatPostureRecoveryComponent.h"
#include "Abilities/GameplayAbility.h"
#include "Abilities/GameplayAbilityTypes.h"
#include "Combat/GAS/EscapeAttributeSet.h"

#include "Combat/CombatReactionProfileDataAsset.h"

UMeshComponent* AEscapeGameCharacter::GetEquippedWeaponMesh() const
{
	return EquippedWeaponMesh.Get();
}

AEscapeGameCharacter::AEscapeGameCharacter()
{
	RollAbilityClass = UEscapeRollAbility::StaticClass();
	AirAttackAbilityClass = UEscapeAirAttackAbility::StaticClass();
	// Set size for collision capsule
	GetCapsuleComponent()->InitCapsuleSize(42.f, 96.0f);
	GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);
	if (USkeletalMeshComponent* CharMesh = GetMesh())
	{
		CharMesh->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);
	}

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

	// Create a camera boom (环境专属防穿墙，忽略所有 Pawn/敌人，离墙平滑恢复)
	CameraBoom = CreateDefaultSubobject<UEscapeSpringArmComponent>(TEXT("CameraBoom"));
	CameraBoom->SetupAttachment(RootComponent);
	CameraBoom->TargetArmLength = 400.0f;
	CameraBoom->bUsePawnControlRotation = true;

	// Create a follow camera
	FollowCamera = CreateDefaultSubobject<UCameraComponent>(TEXT("FollowCamera"));
	FollowCamera->SetupAttachment(CameraBoom, USpringArmComponent::SocketName);
	FollowCamera->bUsePawnControlRotation = false;

	// 第一人称功能已废弃；仅保留空指针槽位维持蓝图序列化兼容。
	FirstPersonCameraComponent = nullptr;
	bIsFirstPerson = false;
	// 创建冲刺组件
	SprintComp = CreateDefaultSubobject<USprintComponent>(TEXT("SprintComp"));
	// 战斗数值、技能与状态统一由项目 ASC/AttributeSet 提供。
	AbilitySystemComponent = CreateDefaultSubobject<UEscapeAbilitySystemComponent>(TEXT("AbilitySystemComponent"));
	AttackRuntimeComp = CreateDefaultSubobject<UEscapeAttackRuntimeComponent>(TEXT("AttackRuntimeComp"));
	AbilityAttributeSet = CreateDefaultSubobject<UEscapeAttributeSet>(TEXT("AbilityAttributeSet"));
	CameraFeedbackComp = CreateDefaultSubobject<UCombatCameraFeedbackComponent>(TEXT("CameraFeedbackComp"));
	LightComboAbilityClass = UEscapeLightComboAbility::StaticClass();
	PowerAttackAbilityClass = UEscapePowerAttackAbility::StaticClass();
	DodgeAbilityClass = UEscapeDodgeAbility::StaticClass();
	ParryAbilityClass = UEscapeParryAbility::StaticClass();
	ExecutionAbilityClass = UEscapeExecutionAbility::StaticClass();
	StanceAbilityClass = UEscapeStanceAbility::StaticClass();
	BuffAbilityClass = UEscapeBuffAbility::StaticClass();
	DrinkPotionAbilityClass = UEscapeDrinkPotionAbility::StaticClass();
	// 创建背包与装备组件
	InventoryComp = CreateDefaultSubobject<UInventoryComponent>(TEXT("InventoryComp"));
	EquipmentComp = CreateDefaultSubobject<UEquipmentComponent>(TEXT("EquipmentComp"));

	InteractComp = CreateDefaultSubobject<UInteractComponent>(TEXT("InteractComp"));
	CombatTargetingComp = CreateDefaultSubobject<UCombatTargetingComponent>(TEXT("CombatTargetingComp"));
	PostureRecoveryComp = CreateDefaultSubobject<UCombatPostureRecoveryComponent>(TEXT("PostureRecoveryComp"));

	// 新 4 层 FSM 架构组件：Layer 1 输入请求 -> Layer 2A 心跳窗口 -> Layer 2B 仲裁中枢。
	ActionRequestComp = CreateDefaultSubobject<UActionRequestComponent>(TEXT("ActionRequestComp"));
	CombatWindowComp = CreateDefaultSubobject<UCombatWindowComponent>(TEXT("CombatWindowComp"));
	CombatArbiterComp = CreateDefaultSubobject<UCombatActionArbiterComponent>(TEXT("CombatArbiterComp"));
	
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

void AEscapeGameCharacter::SelectHotbarSlot(int32 SlotIndex)
{
	const int32 MaxSlot = InventoryComp && InventoryComp->InventoryCapacity > 0
		? FMath::Min(5, InventoryComp->InventoryCapacity) - 1
		: 4;
	const int32 ClampedIndex = FMath::Clamp(SlotIndex, 0, FMath::Max(0, MaxSlot));
	if (CurrentSelectedSlotIndex != ClampedIndex)
	{
		CurrentSelectedSlotIndex = ClampedIndex;
		OnSelectedHotbarSlotChanged.Broadcast(CurrentSelectedSlotIndex);
	}
}

void AEscapeGameCharacter::Input_ToggleInventory()
{
	if (InteractComp && InteractComp->OnRequestToggleInventory.IsBound())
	{
		InteractComp->RequestToggleInventory();
		return;
	}

	if (AEscapeGamePlayerController* EscapePlayerController = Cast<AEscapeGamePlayerController>(GetController()))
	{
		EscapePlayerController->ToggleInventoryUI();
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

void AEscapeGameCharacter::Input_ToggleCharacterAttributes()
{
	AEscapeGamePlayerController* EscapePlayerController =
		Cast<AEscapeGamePlayerController>(GetController());
	if (!EscapePlayerController)
	{
		UE_LOG(LogTemp, Warning, TEXT("角色属性菜单输入转发失败：PlayerController 类型不匹配。Character=%s，Controller=%s。"),
			*GetNameSafe(this),
			*GetNameSafe(GetController()));
		return;
	}

	EscapePlayerController->ToggleCharacterAttributesUI();
}

void AEscapeGameCharacter::Input_SelectHotbarSlot1() { if (CanRouteGameplayInput()) { SelectHotbarSlot(0); } }
void AEscapeGameCharacter::Input_SelectHotbarSlot2() { if (CanRouteGameplayInput()) { SelectHotbarSlot(1); } }
void AEscapeGameCharacter::Input_SelectHotbarSlot3() { if (CanRouteGameplayInput()) { SelectHotbarSlot(2); } }
void AEscapeGameCharacter::Input_SelectHotbarSlot4() { if (CanRouteGameplayInput()) { SelectHotbarSlot(3); } }
void AEscapeGameCharacter::Input_SelectHotbarSlot5() { if (CanRouteGameplayInput()) { SelectHotbarSlot(4); } }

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
	AbilitySystemComponent->SetReactionProfile(ReactionProfile);

	GrantConfiguredAbilities();
	if (EquipmentComp)
	{
		EquipmentComp->ReapplyAllGASModifiers();
	}
}

void AEscapeGameCharacter::BeginPlay()
{
    Super::BeginPlay();

	if (FirstPersonCameraComponent)
	{
		// 第一人称已废弃；清理旧蓝图资产中残留的反序列化组件实例。
		FirstPersonCameraComponent->SetActive(false);
		FirstPersonCameraComponent->DestroyComponent();
		FirstPersonCameraComponent = nullptr;
	}
	bIsFirstPerson = false;

	// 本地 BeginPlay 保留为非服务器实例的 ActorInfo 兼容路径。
	InitializeGASActorInfo();
	if (AbilitySystemComponent)
	{
		AbilitySystemComponent->RegisterGameplayTagEvent(
			EscapeGameplayTags::Action_State_Dead,
			EGameplayTagEventType::NewOrRemoved).AddUObject(this, &ThisClass::HandleDeadTagChanged);
	}
	if (AbilityAttributeSet)
	{
		AbilityAttributeSet->OnDeathRequested.AddUniqueDynamic(this, &ThisClass::HandleDeathRequested);
	}
	if (CombatArbiterComp)
	{
		CombatArbiterComp->OnCombatModeChanged.AddUniqueDynamic(this, &ThisClass::HandleCombatModeChanged);
	}

	if (DefaultWeaponDefinition)
	{
		EquipWeapon(DefaultWeaponDefinition);
	}

	// 基础组件初始化状态诊断，避免运行时刷屏级 Warning。
	if (!SprintComp)
	{
		UE_LOG(LogEscapeGame, Error, TEXT("EscapeGameCharacter 缺少 SprintComp：Character=%s。"), *GetNameSafe(this));
	}
	if (!AbilityAttributeSet)
	{
		UE_LOG(LogEscapeGame, Error, TEXT("EscapeGameCharacter 缺少 AbilityAttributeSet，角色无法读取战斗属性。Character=%s。"), *GetNameSafe(this));
	}
	if (!InventoryComp)
	{
		UE_LOG(LogEscapeGame, Error, TEXT("EscapeGameCharacter 缺少 InventoryComp：Character=%s。"), *GetNameSafe(this));
	}

	// HUD 生命周期统一由 AEscapeGamePlayerController 托管与复用，防止角色重生/切换 Pawn 时重复创建泄漏。
	if (IsLocallyControlled())
	{
		if (AEscapeGamePlayerController* PC = Cast<AEscapeGamePlayerController>(GetController()))
		{
			PC->EnsureHUDForPawn(this);
		}
		else if (!HUDWidgetClass)
		{
			UE_LOG(LogEscapeGame, Warning, TEXT("跳过 HUD 创建：本地玩家角色未配置 HUDWidgetClass。Character=%s。"),
				*GetNameSafe(this));
		}
	}

	if (UWorld* World = GetWorld())
	{
		if (AEscapeGameGameMode* GameMode = Cast<AEscapeGameGameMode>(World->GetAuthGameMode()))
		{
			GameMode->RegisterPlayerCharacter(this);
		}
	}
}

UAbilitySystemComponent* AEscapeGameCharacter::GetAbilitySystemComponent() const
{
	return AbilitySystemComponent;
}
void AEscapeGameCharacter::Move(const FInputActionValue& Value)
{
	if (!CanRouteGameplayInput())
	{
		return;
	}
	FVector2D MovementVector = Value.Get<FVector2D>();
	if (MovementVector.IsNearlyZero())
	{
		ClearCameraRelativeMoveDirection();
	}
	const bool bBlockedByHardControl =
		(CombatArbiterComp && CombatArbiterComp->IsHardControlledOrDead()) ||
		(AbilitySystemComponent &&
		 (AbilitySystemComponent->HasMatchingGameplayTag(EscapeGameplayTags::Action_State_Dead) ||
		  AbilitySystemComponent->HasMatchingGameplayTag(EscapeGameplayTags::State_Debuff_Stun) ||
		  AbilitySystemComponent->HasMatchingGameplayTag(EscapeGameplayTags::State_Debuff_Knockdown) ||
		  AbilitySystemComponent->HasMatchingGameplayTag(EscapeGameplayTags::State_Debuff_HitBreak) ||
		  AbilitySystemComponent->HasMatchingGameplayTag(EscapeGameplayTags::State_Debuff_Parried) ||
		  AbilitySystemComponent->HasMatchingGameplayTag(EscapeGameplayTags::State_Control_HitReact)));
	if (bBlockedByHardControl)
	{
		return;
	}
	if (ActionRequestComp)
	{
		ActionRequestComp->SetMovementInputVector(MovementVector);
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

		// 地面招式/弹反/处决与硬控期间保留摇杆方向缓存供换段转向与 MoveCancel 使用，但禁止注入底层行走位移污染 RootMotion 与基础状态机。
		if (CombatArbiterComp)
		{
			const EMasterCombatState MasterState = CombatArbiterComp->GetMasterState();
			const UCharacterMovementComponent* MovementComp = GetCharacterMovement();
			const bool bIsAirborne = MovementComp && MovementComp->IsFalling();
			if (CombatArbiterComp->IsHardControlledOrDead() ||
				(!bIsAirborne && (MasterState == EMasterCombatState::Attacking ||
								  MasterState == EMasterCombatState::Parrying ||
								  MasterState == EMasterCombatState::Execution)))
			{
				return;
			}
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
	if (ActionRequestComp)
	{
		ActionRequestComp->SetMovementInputVector(FVector2D::ZeroVector);
	}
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
	if ((AbilitySystemComponent &&
		 (AbilitySystemComponent->HasMatchingGameplayTag(EscapeGameplayTags::Action_State_Rolling) ||
		  AbilitySystemComponent->HasMatchingGameplayTag(EscapeGameplayTags::Action_State_Dodging))) ||
		(CombatArbiterComp && CombatArbiterComp->IsHardControlledOrDead()))
	{
		return;
	}
	Super::Jump();
}

bool AEscapeGameCharacter::CanJumpInternal_Implementation() const
{
	const bool bBlockedByFSM =
		(AbilitySystemComponent && AbilitySystemComponent->HasMatchingGameplayTag(EscapeGameplayTags::Action_State_Rolling)) ||
		(CombatArbiterComp && CombatArbiterComp->IsHardControlledOrDead());
	return !bBlockedByFSM && Super::CanJumpInternal_Implementation();
}

void AEscapeGameCharacter::DoJumpStart()
{
	// 1. 查岗：如果被定身（打开了背包），直接无视跳跃请求
	if (!CanRouteGameplayInput() || (Controller && Controller->IsMoveInputIgnored()))
	{
		return;
	}

	if (CombatArbiterComp && CombatArbiterComp->IsHardControlledOrDead())
	{
		return;
	}

	if (ActionRequestComp && CombatArbiterComp)
	{
		// 统一送入 Layer 1 预输入缓冲并交由仲裁器单一权威起跳，避免与 CharacterMovement 同帧双路径起跳残留未消费缓冲。
		ActionRequestComp->NotifyJumpPressed();
		return;
	}

	if (CanJump())
	{
		Jump();
	}
}

void AEscapeGameCharacter::DoJumpEnd()
{
	if (ActionRequestComp)
	{
		ActionRequestComp->NotifyJumpReleased();
	}
	StopJumping();
}

void AEscapeGameCharacter::StartCrouch()
{
	if (!CanRouteGameplayInput())
	{
		return;
	}
	if (CombatArbiterComp && !CombatArbiterComp->CanCrouch())
	{
		return;
	}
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
	// 第一人称已废弃；始终维持第三人称跟随相机。
	bIsFirstPerson = false;
	bUseControllerRotationYaw = false;
	if (FollowCamera)
	{
		FollowCamera->SetActive(true);
	}
	if (FirstPersonCameraComponent)
	{
		FirstPersonCameraComponent->SetActive(false);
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
		StanceAbilityClass,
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
	if (!AbilitySystemComponent || !AbilityAttributeSet)
	{
		UE_LOG(LogTemp, Warning, TEXT("受击失败：GAS AttributeSet=%s, AbilitySystemComponent=%s。"),
			*GetNameSafe(AbilityAttributeSet),
			*GetNameSafe(AbilitySystemComponent));
		return result;
	}

	const bool bIsAlreadyDead =
		AbilitySystemComponent->HasMatchingGameplayTag(EscapeGameplayTags::Action_State_Dead) ||
		(CombatArbiterComp && CombatArbiterComp->GetMasterState() == EMasterCombatState::Dead);
	if (bIsAlreadyDead)
	{
		UE_LOG(LogTemp, Warning, TEXT("受击被忽略：角色已经死亡，Instigator=%s, DamageMultiplier=%.2f。"),
			*GetNameSafe(DamageContext.InstigatorActor),
			DamageContext.DamageMultiplier);
		return result;
	}
	const float DamageMultiplier = FMath::Max(0.f, DamageContext.DamageMultiplier);
	const float PostureDamageToApply = FMath::Max(0.f, DamageContext.PostureDamageValue);
	if (DamageMultiplier <= 0.f && PostureDamageToApply <= 0.f)
	{
		UE_LOG(LogTemp, Warning, TEXT("受击被忽略：动作倍率与架势伤害均为零，Instigator=%s, DamageMultiplier=%.2f, PostureDamage=%.2f。"),
			*GetNameSafe(DamageContext.InstigatorActor),
			DamageContext.DamageMultiplier,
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
	// 接口只运输动作；必须由攻击者创建 Spec，不能在目标 ASC 上伪造 Source 属性。
	UEscapeAbilitySystemComponent* SourceASC = Cast<UEscapeAbilitySystemComponent>(
		UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(DamageContext.InstigatorActor, true));
	if (!SourceASC || !SourceASC->ApplyAttackEffectToTarget(
		AbilitySystemComponent,
		DamageMultiplier,
		PostureDamageToApply,
		0.f,
		DamageContext.InstigatorActor,
		&DamageContext.HitResult))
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
		HandleDeathRequested();
	}
	else if (CombatArbiterComp)
	{
		CombatArbiterComp->EnterCombatMode();
	}
	return result;
}

void AEscapeGameCharacter::RequestDamageReaction_Implementation(
	const FCombatDamageContext& DamageContext,
	const FCombatDamageResult& DamageResult)
{
	const bool bDamageOrPostureApplied = DamageResult.bApplied || DamageResult.bPostureDamageApplied;
	if (!DamageResult.bKilled && bDamageOrPostureApplied && CombatArbiterComp)
	{
		CombatArbiterComp->EnterCombatMode();
	}
	// 受击物理击退/浮空冲量统一归位到现役 RequestDamageReaction 管线，使 AttackHitResolver 命中具备完整物理反馈。
	if (!DamageResult.bKilled && bDamageOrPostureApplied &&
		!DamageContext.HitImpulse.ContainsNaN() && !DamageContext.HitImpulse.IsNearlyZero())
	{
		if (UCharacterMovementComponent* MoveComp = GetCharacterMovement())
		{
			MoveComp->AddImpulse(DamageContext.HitImpulse, true);
		}
	}
	if (AbilitySystemComponent)
	{
		AbilitySystemComponent->DispatchDamageReaction(DamageContext, DamageResult);
	}
}

int32 AEscapeGameCharacter::GetCurrentComboCount_Implementation() const
{
	return CombatArbiterComp ? CombatArbiterComp->GetCurrentComboCount() : 0;
}

void AEscapeGameCharacter::HandleDeathRequested()
{
	if (CombatArbiterComp)
	{
		CombatArbiterComp->RequestDeferredDeath();
		return;
	}
	if (AbilitySystemComponent)
	{
		AbilitySystemComponent->RequestDeathReaction(false);
	}
}

void AEscapeGameCharacter::HandleCombatModeChanged(EExplorationCombatMode NewMode, EExplorationCombatMode OldMode)
{
	RefreshWeaponAttachmentForCombatMode();
}

void AEscapeGameCharacter::RefreshWeaponAttachmentForCombatMode()
{
	const bool bUseSheathedSocket = CombatArbiterComp && !CombatArbiterComp->IsInCombat();
	FEscapeWeaponAttachmentHelper::RefreshWeaponSocketAttachment(
		GetMesh(),
		EquippedWeaponMesh,
		CurrentWeaponDefinition,
		FAttachmentTransformRules::SnapToTargetNotIncludingScale,
		bUseSheathedSocket);
}

void AEscapeGameCharacter::ResetForRespawn()
{
	ResetGameplayInput();
	StopAnimMontage();
	if (UCharacterMovementComponent* MoveComp = GetCharacterMovement())
	{
		MoveComp->StopMovementImmediately();
		MoveComp->Velocity = FVector::ZeroVector;
	}
	if (bIsCrouched)
	{
		UnCrouch();
	}
	if (AbilityAttributeSet)
	{
		AbilityAttributeSet->SetHealth(AbilityAttributeSet->GetMaxHealth());
		AbilityAttributeSet->SetStamina(AbilityAttributeSet->GetMaxStamina());
		AbilityAttributeSet->SetPosture(AbilityAttributeSet->GetMaxPosture());
	}
	if (SprintComp)
	{
		SprintComp->ResetForRespawn();
	}
	if (CombatTargetingComp)
	{
		CombatTargetingComp->ClearLock();
	}
	if (CombatArbiterComp)
	{
		CombatArbiterComp->ResetForRespawn();
	}
	else if (AbilitySystemComponent)
	{
		AbilitySystemComponent->ResetPassiveReactionsForRespawn();
	}
	RefreshWeaponAttachmentForCombatMode();
}

void AEscapeGameCharacter::NotifyHitConfirmed_Implementation(AActor* HitTarget, const FHitResult& HitResult)
{
	if (CombatArbiterComp)
	{
		CombatArbiterComp->EnterCombatMode();
	}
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

	// 先对挂点与剑鞘做预检，失败时不中止当前攻击生命周期；通过后再作废旧攻击并统一经辅助装配。
	if (!WeaponDef->WeaponMesh || !EquippedWeaponMesh || !GetMesh() ||
		WeaponDef->AttachSocketName.IsNone() || !GetMesh()->DoesSocketExist(WeaponDef->AttachSocketName) ||
		(WeaponDef->SheathMesh && (!EquippedSheathMesh || WeaponDef->SheathAttachSocketName.IsNone() ||
			!GetMesh()->DoesSocketExist(WeaponDef->SheathAttachSocketName))))
	{
		UE_LOG(LogTemp, Warning, TEXT("装备武器失败：WeaponDef=%s，角色骨骼网格或武器/剑鞘插槽配置无效。"),
			*GetNameSafe(WeaponDef));
		return false;
	}

	// 先作废旧攻击，再复用武器组件，避免旧轨迹跨到新武器并沿用旧伤害快照。
	if (AttackRuntimeComp)
	{
		AttackRuntimeComp->EndAllAttacks();
	}

	const bool bUseSheathedSocket = CombatArbiterComp && !CombatArbiterComp->IsInCombat();
	FString FailReason;
	if (!FEscapeWeaponAttachmentHelper::ApplyWeaponAndSheathMeshes(
		GetMesh(),
		EquippedWeaponMesh,
		EquippedSheathMesh,
		WeaponDef,
		FAttachmentTransformRules::SnapToTargetNotIncludingScale,
		bUseSheathedSocket,
		true,
		&FailReason))
	{
		UE_LOG(LogTemp, Warning, TEXT("装备武器失败：WeaponDef=%s（%s）。"), *GetNameSafe(WeaponDef), *FailReason);
		return false;
	}

	CurrentWeaponDefinition = WeaponDef;
	if (EquipmentComp)
	{
		EquipmentComp->SyncMainWeaponFromCharacter(WeaponDef);
	}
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
	FEscapeWeaponAttachmentHelper::ClearWeaponAndSheathMeshes(EquippedWeaponMesh, EquippedSheathMesh);
	if (EquipmentComp)
	{
		EquipmentComp->SyncMainWeaponFromCharacter(nullptr);
	}
}
