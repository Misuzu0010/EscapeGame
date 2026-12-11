// Copyright Epic Games, Inc. All Rights Reserved.

#include "UI/RuntimePropertyTunerModel.h"

#include "AbilitySystemComponent.h"
#include "AbilitySystemInterface.h"
#include "AI/AICharacter_1.h"
#include "AI/Boss/BossTacticalBrainComponent.h"
#include "AI/Boss/EscapeBossCharacter.h"
#include "AttributeSet.h"
#include "Camera/CameraComponent.h"
#include "Camera/CombatCameraFeedbackComponent.h"
#include "Camera/CombatCameraFeedbackProfile.h"
#include "Camera/EscapeCombatCameraShake.h"
#include "Camera/PlayerCameraManager.h"
#include "Character/Components/SprintComponent.h"
#include "Character/EscapeGameCharacter.h"
#include "Character/EscapeGamePlayerController.h"
#include "Combat/CombatReactionProfileDataAsset.h"
#include "Combat/FSM/ActionRequestComponent.h"
#include "Combat/FSM/CombatActionArbiterComponent.h"
#include "Combat/GAS/CombatPostureRecoveryComponent.h"
#include "Combat/GAS/EscapeAbilitySystemComponent.h"
#include "Combat/GAS/EscapeAttributeSet.h"
#include "Combat/Targeting/CombatTargetingComponent.h"
#include "Combat/WeaponDefinition.h"
#include "Components/ActorComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/MeshComponent.h"
#include "Components/PrimitiveComponent.h"
#include "Components/SceneComponent.h"
#include "Engine/DataAsset.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Actor.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/Controller.h"
#include "GameFramework/MovementComponent.h"
#include "GameFramework/NavMovementComponent.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/SpringArmComponent.h"
#include "UObject/EnumProperty.h"
#include "UObject/Package.h"
#include "UObject/TextProperty.h"
#include "UObject/UnrealType.h"

namespace
{
	constexpr int32 MaxStructRecursionDepth = 3;

	struct FEngineCorePropertySpec
	{
		int32 SortOrder = 1000;
		const TCHAR* FriendlyCategory = nullptr;
		const TCHAR* FriendlyDisplayName = nullptr;
	};

	struct FGASAttributeSpec
	{
		int32 SortOrder = 100;
		const TCHAR* Category = TEXT("战斗数值 · 其他");
		const TCHAR* FallbackDisplayName = nullptr;
		bool bHasClampMin = true;
		bool bHasClampMax = false;
		double ClampMin = 0.0;
		double ClampMax = 0.0;
		double UIMin = 0.0;
		double UIMax = 500.0;
		double Delta = 1.0;
	};

	FString CleanClassDisplayName(const UClass* InClass)
	{
		if (!InClass)
		{
			return TEXT("None");
		}
		FString Name = InClass->GetName();
		Name.RemoveFromEnd(TEXT("_C"));
		return Name;
	}

	bool IsProjectOwnedClass(const UClass* InClass)
	{
		if (!InClass)
		{
			return false;
		}
		const FString PackageName = InClass->GetOutermost()->GetName();
		return PackageName.StartsWith(TEXT("/Script/EscapeGame")) || PackageName.StartsWith(TEXT("/Game/"));
	}

	FString MakeObjectFriendlyName(const UObject* Obj)
	{
		if (!Obj)
		{
			return TEXT("None");
		}
		if (Obj->HasAnyFlags(RF_ClassDefaultObject))
		{
			return CleanClassDisplayName(Obj->GetClass()) + TEXT(" (类默认)");
		}
		if (const UActorComponent* Comp = Cast<UActorComponent>(Obj))
		{
			return Comp->GetName();
		}
		if (const UAttributeSet* AttrSet = Cast<UAttributeSet>(Obj))
		{
			if (const AActor* OwnerActor = AttrSet->GetOwningActor())
			{
				return CleanClassDisplayName(OwnerActor->GetClass()) + TEXT(" · 战斗数值");
			}
			if (const AActor* OuterActor = Cast<AActor>(AttrSet->GetOuter()))
			{
				return CleanClassDisplayName(OuterActor->GetClass()) + TEXT(" · 战斗数值");
			}
			return TEXT("战斗属性集 (GAS)");
		}
		if (const AActor* Actor = Cast<AActor>(Obj))
		{
			return CleanClassDisplayName(Actor->GetClass());
		}
		return Obj->GetName();
	}

	FString GetPropertyDisplayName(const FProperty* Prop)
	{
		if (!Prop)
		{
			return FString();
		}
#if WITH_EDITORONLY_DATA
		const FText DisplayText = Prop->GetDisplayNameText();
		if (!DisplayText.IsEmpty())
		{
			return DisplayText.ToString();
		}
#endif
		return Prop->GetName();
	}

	FString GetPropertyCategory(const FProperty* Prop, const FString& Fallback)
	{
		if (!Prop)
		{
			return Fallback;
		}
#if WITH_METADATA
		const FString& MetaCategory = Prop->GetMetaData(TEXT("Category"));
		if (!MetaCategory.IsEmpty())
		{
			return MetaCategory;
		}
#endif
		if (const UStruct* OwnerStruct = Prop->GetOwnerStruct())
		{
			return CleanClassDisplayName(Cast<UClass>(OwnerStruct)) != TEXT("None")
				? CleanClassDisplayName(Cast<UClass>(OwnerStruct))
				: OwnerStruct->GetName();
		}
		return Fallback;
	}

	FString GetPropertyTooltip(const FProperty* Prop, const FString& FallbackPath)
	{
		if (!Prop)
		{
			return FallbackPath;
		}
#if WITH_EDITORONLY_DATA
		const FText TooltipText = Prop->GetToolTipText(false);
		if (!TooltipText.IsEmpty())
		{
			return TooltipText.ToString();
		}
#endif
		return FallbackPath;
	}

	/**
	 * 官方引擎基座组件的精选常用核心参数白名单。
	 * 默认仅开放真正调手感、镜头与移动会用到的核心字段，其余上百个冷门引擎字段统一折叠到「完整引擎参数」。
	 */
	const FEngineCorePropertySpec* FindCuratedEngineCoreSpec(const UClass* OwnerClass, FName PropName)
	{
		if (!OwnerClass)
		{
			return nullptr;
		}

		if (OwnerClass == USpringArmComponent::StaticClass())
		{
			static const TMap<FName, FEngineCorePropertySpec> SpringArmSpecs = {
				{ TEXT("TargetArmLength"),        { 10, TEXT("弹簧臂 · 臂长与偏移"), TEXT("弹簧臂目标长度") } },
				{ TEXT("SocketOffset"),           { 20, TEXT("弹簧臂 · 臂长与偏移"), TEXT("末端镜头偏移") } },
				{ TEXT("TargetOffset"),           { 30, TEXT("弹簧臂 · 臂长与偏移"), TEXT("挂点目标偏移") } },
				{ TEXT("bDoCollisionTest"),       { 40, TEXT("弹簧臂 · 碰撞探测"),   TEXT("启用防穿墙检测") } },
				{ TEXT("ProbeSize"),              { 45, TEXT("弹簧臂 · 碰撞探测"),   TEXT("防穿墙探测球半径") } },
				{ TEXT("ProbeChannel"),           { 48, TEXT("弹簧臂 · 碰撞探测"),   TEXT("防穿墙探测通道") } },
				{ TEXT("bUsePawnControlRotation"),{ 50, TEXT("弹簧臂 · 旋转跟随"),   TEXT("跟随控制器视角旋转") } },
				{ TEXT("bEnableCameraLag"),       { 60, TEXT("弹簧臂 · 平滑延迟"),   TEXT("启用位置平滑延迟") } },
				{ TEXT("CameraLagSpeed"),         { 62, TEXT("弹簧臂 · 平滑延迟"),   TEXT("位置平滑速度") } },
				{ TEXT("CameraLagMaxDistance"),   { 64, TEXT("弹簧臂 · 平滑延迟"),   TEXT("位置最大滞后距离") } },
				{ TEXT("bEnableCameraRotationLag"),{ 70, TEXT("弹簧臂 · 平滑延迟"),  TEXT("启用旋转平滑延迟") } },
				{ TEXT("CameraRotationLagSpeed"), { 72, TEXT("弹簧臂 · 平滑延迟"),   TEXT("旋转平滑速度") } },
				{ TEXT("bUseCameraLagSubstepping"),{ 74, TEXT("弹簧臂 · 平滑延迟"),  TEXT("延迟子步进防抖") } }
			};
			return SpringArmSpecs.Find(PropName);
		}

		if (OwnerClass == UCameraComponent::StaticClass())
		{
			static const TMap<FName, FEngineCorePropertySpec> CameraSpecs = {
				{ TEXT("FieldOfView"),            { 10, TEXT("镜头 · 视野与比例"),   TEXT("水平视野角 (FOV)") } },
				{ TEXT("AspectRatio"),            { 20, TEXT("镜头 · 视野与比例"),   TEXT("宽高比") } },
				{ TEXT("bConstrainAspectRatio"),  { 25, TEXT("镜头 · 视野与比例"),   TEXT("锁定宽高比黑边") } },
				{ TEXT("bUsePawnControlRotation"),{ 30, TEXT("镜头 · 视野与比例"),   TEXT("镜头跟随控制旋转") } },
				{ TEXT("PostProcessBlendWeight"), { 40, TEXT("镜头 · 后处理"),       TEXT("后处理混合权重") } }
			};
			return CameraSpecs.Find(PropName);
		}

		if (OwnerClass == APlayerCameraManager::StaticClass())
		{
			static const TMap<FName, FEngineCorePropertySpec> ManagerSpecs = {
				{ TEXT("ViewPitchMin"),           { 10, TEXT("视角限位 · 俯仰与偏航"), TEXT("最低俯角限制") } },
				{ TEXT("ViewPitchMax"),           { 15, TEXT("视角限位 · 俯仰与偏航"), TEXT("最高仰角限制") } },
				{ TEXT("ViewYawMin"),             { 20, TEXT("视角限位 · 俯仰与偏航"), TEXT("偏航角下限") } },
				{ TEXT("ViewYawMax"),             { 25, TEXT("视角限位 · 俯仰与偏航"), TEXT("偏航角上限") } },
				{ TEXT("DefaultFOV"),             { 30, TEXT("视角限位 · 视野"),       TEXT("默认视野角") } },
				{ TEXT("DefaultAspectRatio"),     { 35, TEXT("视角限位 · 视野"),       TEXT("默认宽高比") } }
			};
			return ManagerSpecs.Find(PropName);
		}

		if (OwnerClass == UCharacterMovementComponent::StaticClass())
		{
			static const TMap<FName, FEngineCorePropertySpec> MovementSpecs = {
				{ TEXT("MaxWalkSpeed"),                { 10, TEXT("移动 · 地面与加速"), TEXT("最大行走速度") } },
				{ TEXT("MaxWalkSpeedCrouched"),        { 12, TEXT("移动 · 地面与加速"), TEXT("潜行蹲伏速度") } },
				{ TEXT("MaxAcceleration"),             { 15, TEXT("移动 · 地面与加速"), TEXT("地面加速度") } },
				{ TEXT("BrakingDecelerationWalking"),  { 18, TEXT("移动 · 地面与加速"), TEXT("行走制动减速度") } },
				{ TEXT("GroundFriction"),              { 20, TEXT("移动 · 地面与加速"), TEXT("地面摩擦力") } },
				{ TEXT("BrakingFrictionFactor"),       { 22, TEXT("移动 · 地面与加速"), TEXT("制动摩擦系数") } },
				{ TEXT("JumpZVelocity"),               { 30, TEXT("移动 · 跳跃与滞空"), TEXT("起跳初速度") } },
				{ TEXT("GravityScale"),                { 32, TEXT("移动 · 跳跃与滞空"), TEXT("重力倍率") } },
				{ TEXT("AirControl"),                  { 35, TEXT("移动 · 跳跃与滞空"), TEXT("空中控制权重") } },
				{ TEXT("BrakingDecelerationFalling"),  { 38, TEXT("移动 · 跳跃与滞空"), TEXT("空中制动减速度") } },
				{ TEXT("RotationRate"),                { 40, TEXT("移动 · 转向与坡度"), TEXT("角色转向速率") } },
				{ TEXT("bOrientRotationToMovement"),   { 42, TEXT("移动 · 转向与坡度"), TEXT("朝向移动方向旋转") } },
				{ TEXT("bUseControllerDesiredRotation"),{ 44, TEXT("移动 · 转向与坡度"), TEXT("跟随控制器期望转向") } },
				{ TEXT("MaxStepHeight"),               { 50, TEXT("移动 · 转向与坡度"), TEXT("最大跨步高度") } },
				{ TEXT("WalkableFloorAngle"),          { 52, TEXT("移动 · 转向与坡度"), TEXT("最大可行走坡角") } }
			};
			return MovementSpecs.Find(PropName);
		}

		if (OwnerClass == UCapsuleComponent::StaticClass())
		{
			static const TMap<FName, FEngineCorePropertySpec> CapsuleSpecs = {
				{ TEXT("CapsuleHalfHeight"), { 10, TEXT("碰撞胶囊体"), TEXT("胶囊体半高") } },
				{ TEXT("CapsuleRadius"),     { 20, TEXT("碰撞胶囊体"), TEXT("胶囊体半径") } }
			};
			return CapsuleSpecs.Find(PropName);
		}

		return nullptr;
	}

	const FGASAttributeSpec* FindKnownGASAttributeSpec(FName PropName)
	{
		static const TMap<FName, FGASAttributeSpec> Specs = {
			{ TEXT("Health"),         { 10, TEXT("核心生存 · 生命"),     TEXT("当前生命值"), true,  false,   0.0,   0.0,   0.0, 1000.0, 1.0 } },
			{ TEXT("MaxHealth"),      { 11, TEXT("核心生存 · 生命"),     TEXT("最大生命值"), true,  false,   1.0,   0.0,  10.0, 5000.0, 5.0 } },
			{ TEXT("Stamina"),        { 20, TEXT("核心生存 · 耐力架势"), TEXT("当前耐力值"), true,  false,   0.0,   0.0,   0.0,  500.0, 1.0 } },
			{ TEXT("MaxStamina"),     { 21, TEXT("核心生存 · 耐力架势"), TEXT("最大耐力值"), true,  false,   1.0,   0.0,  10.0, 1000.0, 5.0 } },
			{ TEXT("Posture"),        { 30, TEXT("核心生存 · 耐力架势"), TEXT("当前架势值"), true,  false,   0.0,   0.0,   0.0,  500.0, 1.0 } },
			{ TEXT("MaxPosture"),     { 31, TEXT("核心生存 · 耐力架势"), TEXT("最大架势值"), true,  false,   1.0,   0.0,  10.0, 1000.0, 5.0 } },
			{ TEXT("AttackPower"),    { 40, TEXT("攻防属性 · 伤害暴击"), TEXT("攻击力"),     true,  false,   0.0,   0.0,   0.0,  500.0, 1.0 } },
			{ TEXT("Defense"),        { 41, TEXT("攻防属性 · 伤害暴击"), TEXT("防御力"),     true,  false,   0.0,   0.0,   0.0,  300.0, 1.0 } },
			{ TEXT("CriticalChance"), { 42, TEXT("攻防属性 · 伤害暴击"), TEXT("暴击率 (%)"), true,  true,    0.0, 100.0,   0.0,  100.0, 0.5 } },
			{ TEXT("CriticalDamage"), { 43, TEXT("攻防属性 · 伤害暴击"), TEXT("暴击伤害 (%)"), true, false, 100.0,   0.0, 100.0,  400.0, 1.0 } }
		};
		return Specs.Find(PropName);
	}

	bool IsGASAttributeDataProperty(const FProperty* Prop)
	{
		const FStructProperty* StructProp = CastField<FStructProperty>(Prop);
		return StructProp && StructProp->Struct == FGameplayAttributeData::StaticStruct();
	}

	void PopulateNumericLimits(const FProperty* Prop, FRuntimeTunerPropertyEntry& Entry)
	{
		if (!Prop)
		{
			return;
		}
#if WITH_METADATA
		auto TryReadDoubleMeta = [Prop](const TCHAR* Key, bool& bHasValue, double& OutValue)
		{
			if (Prop->HasMetaData(Key))
			{
				const FString& Str = Prop->GetMetaData(Key);
				if (!Str.IsEmpty() && FCString::IsNumeric(*Str))
				{
					OutValue = FCString::Atod(*Str);
					bHasValue = FMath::IsFinite(OutValue);
				}
			}
		};

		TryReadDoubleMeta(TEXT("ClampMin"), Entry.bHasClampMin, Entry.ClampMin);
		TryReadDoubleMeta(TEXT("ClampMax"), Entry.bHasClampMax, Entry.ClampMax);
		TryReadDoubleMeta(TEXT("UIMin"), Entry.bHasUIMin, Entry.UIMin);
		TryReadDoubleMeta(TEXT("UIMax"), Entry.bHasUIMax, Entry.UIMax);
#endif
		if (!Entry.bHasUIMin && Entry.bHasClampMin)
		{
			Entry.bHasUIMin = true;
			Entry.UIMin = Entry.ClampMin;
		}
		if (!Entry.bHasUIMax && Entry.bHasClampMax)
		{
			Entry.bHasUIMax = true;
			Entry.UIMax = Entry.ClampMax;
		}

		if (Entry.Kind == ERuntimeTunerValueKind::Int)
		{
			Entry.RecommendedDelta = 1.0;
		}
		else if (Entry.bHasUIMin && Entry.bHasUIMax)
		{
			const double Span = FMath::Abs(Entry.UIMax - Entry.UIMin);
			if (Span <= 1.0)
			{
				Entry.RecommendedDelta = 0.005;
			}
			else if (Span <= 10.0)
			{
				Entry.RecommendedDelta = 0.02;
			}
			else if (Span <= 100.0)
			{
				Entry.RecommendedDelta = 0.25;
			}
			else
			{
				Entry.RecommendedDelta = 1.0;
			}
		}
		else
		{
			const FString LowerName = Prop->GetName().ToLower();
			if (LowerName.Contains(TEXT("scale")) || LowerName.Contains(TEXT("fraction")) ||
				LowerName.Contains(TEXT("interval")) || LowerName.Contains(TEXT("seconds")) ||
				LowerName.Contains(TEXT("duration")) || LowerName.Contains(TEXT("blend")) ||
				LowerName.Contains(TEXT("alpha")) || LowerName.Contains(TEXT("weight")))
			{
				Entry.RecommendedDelta = 0.01;
			}
			else if (LowerName.Contains(TEXT("pitch")) || LowerName.Contains(TEXT("yaw")) ||
					 LowerName.Contains(TEXT("angle")) || LowerName.Contains(TEXT("fov")) ||
					 LowerName.Contains(TEXT("amplitude")) || LowerName.Contains(TEXT("speed")))
			{
				Entry.RecommendedDelta = 0.2;
			}
			else
			{
				Entry.RecommendedDelta = 1.0;
			}
		}
	}

	bool CategoryMatchesAnyKeyword(const FString& Category, const TArray<FString>& Keywords)
	{
		if (Keywords.IsEmpty())
		{
			return true;
		}
		for (const FString& Keyword : Keywords)
		{
			if (!Keyword.IsEmpty() && Category.Contains(Keyword, ESearchCase::IgnoreCase))
			{
				return true;
			}
		}
		return false;
	}

	void AddUniqueAssetSource(
		UObject* Candidate,
		TSet<const UObject*>& Seen,
		TArray<UObject*>& OutAssets)
	{
		if (!IsValid(Candidate) || Seen.Contains(Candidate))
		{
			return;
		}
		if (Candidate->IsA<UDataAsset>() || Candidate->IsA<UEscapeCombatCameraShake>())
		{
			Seen.Add(Candidate);
			OutAssets.Add(Candidate);
		}
	}

	void DiscoverLinkedAssetsFromObject(
		UObject* RootObj,
		TSet<const UObject*>& Seen,
		TArray<UObject*>& OutAssets)
	{
		if (!IsValid(RootObj))
		{
			return;
		}
		for (TFieldIterator<FProperty> PropIt(RootObj->GetClass()); PropIt; ++PropIt)
		{
			const FProperty* Prop = *PropIt;
			if (!Prop->HasAnyPropertyFlags(CPF_Edit))
			{
				continue;
			}
			if (const FClassProperty* ClassProp = CastField<FClassProperty>(Prop))
			{
				if (UClass* ClassVal = Cast<UClass>(ClassProp->GetObjectPropertyValue_InContainer(RootObj)))
				{
					AddUniqueAssetSource(ClassVal->GetDefaultObject(), Seen, OutAssets);
				}
			}
			else if (const FObjectPropertyBase* ObjProp = CastField<FObjectPropertyBase>(Prop))
			{
				UObject* Val = ObjProp->GetObjectPropertyValue_InContainer(RootObj);
				AddUniqueAssetSource(Val, Seen, OutAssets);
			}
		}
	}

	void AddUniqueCombatActor(TArray<TWeakObjectPtr<AActor>>& List, AActor* Actor)
	{
		if (!IsValid(Actor))
		{
			return;
		}
		for (const TWeakObjectPtr<AActor>& Existing : List)
		{
			if (Existing.Get() == Actor)
			{
				return;
			}
		}
		List.Add(Actor);
	}

	/** 确认 ASC 已完成组件初始化且正式托管该 AttributeSet，避免在未 BeginPlay 对象或 CDO 上触发 GAS ensure(Owner)。 */
	bool IsASCReadyForAttributeSet(const UAbilitySystemComponent* ASC, const UAttributeSet* AttrSet)
	{
		return IsValid(ASC) && IsValid(AttrSet) &&
			ASC->IsRegistered() &&
			ASC->HasBeenInitialized() &&
			ASC->GetOwnerActor() != nullptr &&
			ASC->GetSpawnedAttributes().Contains(AttrSet);
	}
}

FString FRuntimePropertyTunerModel::GetTierDisplayName(ERuntimeTunerPropertyTier Tier)
{
	switch (Tier)
	{
	case ERuntimeTunerPropertyTier::ProjectCustom:
		return TEXT("核心自研参数");
	case ERuntimeTunerPropertyTier::CombatStats:
		return TEXT("战斗数值 (GAS)");
	case ERuntimeTunerPropertyTier::EngineCore:
		return TEXT("引擎基座核心参数");
	case ERuntimeTunerPropertyTier::EngineExtended:
		return TEXT("引擎基座进阶参数");
	}
	return TEXT("参数");
}

FString FRuntimePropertyTunerModel::GetFriendlyObjectLabel(const UObject* Object)
{
	return MakeObjectFriendlyName(Object);
}

UObject* FRuntimePropertyTunerModel::FindAttributeSetForActor(AActor* Actor, UAbilitySystemComponent*& OutASC)
{
	OutASC = nullptr;
	if (!IsValid(Actor))
	{
		return nullptr;
	}

	UAbilitySystemComponent* CandidateASC = nullptr;
	UAttributeSet* FoundSet = nullptr;

	if (const IAbilitySystemInterface* AbilityInterface = Cast<IAbilitySystemInterface>(Actor))
	{
		CandidateASC = AbilityInterface->GetAbilitySystemComponent();
		if (IsValid(CandidateASC))
		{
			for (UAttributeSet* SpawnedSet : CandidateASC->GetSpawnedAttributes())
			{
				if (IsValid(SpawnedSet) && SpawnedSet->IsA<UEscapeAttributeSet>())
				{
					FoundSet = SpawnedSet;
					break;
				}
			}
			if (!FoundSet)
			{
				for (UAttributeSet* SpawnedSet : CandidateASC->GetSpawnedAttributes())
				{
					if (IsValid(SpawnedSet))
					{
						FoundSet = SpawnedSet;
						break;
					}
				}
			}
		}
	}

	if (!FoundSet)
	{
		if (const AEscapeGameCharacter* PlayerChar = Cast<AEscapeGameCharacter>(Actor))
		{
			FoundSet = PlayerChar->GetAbilityAttributeSet();
		}
		else if (const AAICharacter_1* EnemyChar = Cast<AAICharacter_1>(Actor))
		{
			FoundSet = EnemyChar->GetAbilityAttributeSet();
		}
	}

	if (FoundSet && IsASCReadyForAttributeSet(CandidateASC, FoundSet))
	{
		OutASC = CandidateASC;
	}

	return FoundSet;
}

UAbilitySystemComponent* FRuntimePropertyTunerModel::ResolveASCForAttributeObject(
	UObject* TargetObject,
	const TWeakObjectPtr<UAbilitySystemComponent>& CachedASC)
{
	UAttributeSet* AttrSet = Cast<UAttributeSet>(TargetObject);
	if (!IsValid(AttrSet))
	{
		return nullptr;
	}
	if (UAbilitySystemComponent* Pinned = CachedASC.Get(); IsASCReadyForAttributeSet(Pinned, AttrSet))
	{
		return Pinned;
	}
	if (UAbilitySystemComponent* OwningASC = AttrSet->GetOwningAbilitySystemComponent(); IsASCReadyForAttributeSet(OwningASC, AttrSet))
	{
		return OwningASC;
	}
	if (const IAbilitySystemInterface* AbilityInterface = Cast<IAbilitySystemInterface>(AttrSet->GetOuter()))
	{
		if (UAbilitySystemComponent* OuterASC = AbilityInterface->GetAbilitySystemComponent(); IsASCReadyForAttributeSet(OuterASC, AttrSet))
		{
			return OuterASC;
		}
	}
	return nullptr;
}

TArray<FRuntimeTunerTargetEntry> FRuntimePropertyTunerModel::CollectTargets(APlayerController* PlayerController) const
{
	TArray<FRuntimeTunerTargetEntry> Targets;
	if (!IsValid(PlayerController))
	{
		return Targets;
	}

	APawn* Pawn = PlayerController->GetPawn();
	USpringArmComponent* CameraBoom = Pawn ? Pawn->FindComponentByClass<USpringArmComponent>() : nullptr;
	UCameraComponent* FollowCamera = Pawn ? Pawn->FindComponentByClass<UCameraComponent>() : nullptr;
	UCombatTargetingComponent* TargetingComp = Pawn ? Pawn->FindComponentByClass<UCombatTargetingComponent>() : nullptr;
	UCombatCameraFeedbackComponent* FeedbackComp = Pawn ? Pawn->FindComponentByClass<UCombatCameraFeedbackComponent>() : nullptr;
	APlayerCameraManager* CameraManager = PlayerController->PlayerCameraManager;
	AActor* LockedTarget = TargetingComp ? TargetingComp->GetCurrentTarget() : nullptr;

	UAbilitySystemComponent* PlayerASC = nullptr;
	UObject* PlayerAttrSet = FindAttributeSetForActor(Pawn, PlayerASC);

	// 预先收集场景内所有敌人 / Boss（当前锁定目标排第一，其次 Boss，再按距离排序）
	TArray<AAICharacter_1*> Enemies;
	if (UWorld* World = PlayerController->GetWorld())
	{
		for (TActorIterator<AAICharacter_1> It(World); It; ++It)
		{
			if (IsValid(*It))
			{
				Enemies.Add(*It);
			}
		}
		const FVector PlayerLoc = Pawn ? Pawn->GetActorLocation() : FVector::ZeroVector;
		Enemies.Sort([LockedTarget, PlayerLoc](const AAICharacter_1& A, const AAICharacter_1& B)
		{
			if (&A == LockedTarget) return true;
			if (&B == LockedTarget) return false;
			const bool bABoss = A.IsA<AEscapeBossCharacter>();
			const bool bBBoss = B.IsA<AEscapeBossCharacter>();
			if (bABoss != bBBoss) return bABoss;
			return FVector::DistSquared(A.GetActorLocation(), PlayerLoc) < FVector::DistSquared(B.GetActorLocation(), PlayerLoc);
		});
	}

	// =========================================================================
	// 1. 快捷工作台（三张高频率聚合视图）
	// =========================================================================

	// 1A. 摄像机全集
	{
		FRuntimeTunerTargetEntry CamPreset;
		CamPreset.TargetId = TEXT("Preset::CameraAll");
		CamPreset.GroupName = TEXT("快捷工作台");
		CamPreset.DisplayName = TEXT("摄像机全集");
		CamPreset.Subtitle = TEXT("防穿墙 · 锁定 · 臂长 · 震动");
		CamPreset.BadgeText = TEXT("★");
		CamPreset.bIsPreset = true;

		if (CameraBoom)
		{
			CamPreset.Sources.Add({CameraBoom, TEXT("CameraBoom · 弹簧臂"), {}, nullptr});
		}
		CamPreset.Sources.Add({PlayerController, TEXT("PlayerController · 锁定镜头"), {TEXT("Camera"), TEXT("Lock")}, nullptr});
		if (TargetingComp)
		{
			CamPreset.Sources.Add({TargetingComp, TEXT("CombatTargetingComp · 选敌与宽限"), {}, nullptr});
		}
		if (FeedbackComp)
		{
			CamPreset.Sources.Add({FeedbackComp, TEXT("CameraFeedbackComp · 战斗震动总控"), {}, nullptr});
			if (UCombatCameraFeedbackProfile* Profile = FeedbackComp->FeedbackProfile)
			{
				CamPreset.Sources.Add({Profile, TEXT("DA_CombatCameraFeedback · 策略表"), {}, nullptr});
				const ECombatCameraFeedback AllEvents[] = {
					ECombatCameraFeedback::LightHit,
					ECombatCameraFeedback::HeavyHit,
					ECombatCameraFeedback::ParrySuccess,
					ECombatCameraFeedback::PlayerHurt
				};
				const TCHAR* EventLabels[] = {
					TEXT("BP_Shake_LightHit · 轻击波形"),
					TEXT("BP_Shake_HeavyHit · 重击波形"),
					TEXT("BP_Shake_ParrySuccess · 弹反波形"),
					TEXT("BP_Shake_PlayerHurt · 受击波形")
				};
				TSet<const UObject*> AddedShakes;
				for (int32 i = 0; i < UE_ARRAY_COUNT(AllEvents); ++i)
				{
					const FCombatCameraShakeSettings* Settings = Profile->FindSettings(AllEvents[i]);
					if (Settings && Settings->ShakeClass)
					{
						if (UObject* ShakeCDO = Settings->ShakeClass->GetDefaultObject(); ShakeCDO && !AddedShakes.Contains(ShakeCDO))
						{
							AddedShakes.Add(ShakeCDO);
							CamPreset.Sources.Add({ShakeCDO, EventLabels[i], {}, nullptr});
						}
					}
				}
			}
		}
		if (FollowCamera)
		{
			CamPreset.Sources.Add({FollowCamera, TEXT("FollowCamera · 跟随镜头"), {}, nullptr});
		}
		if (CameraManager)
		{
			CamPreset.Sources.Add({CameraManager, TEXT("PlayerCameraManager · 俯仰限位"), {}, nullptr});
		}
		if (IsValid(LockedTarget))
		{
			CamPreset.Sources.Add({LockedTarget, FString::Printf(TEXT("当前锁定目标 (%s) · 锁定挂点"), *MakeObjectFriendlyName(LockedTarget)), {TEXT("Targeting")}, nullptr});
		}
		if (!CamPreset.Sources.IsEmpty())
		{
			Targets.Add(MoveTemp(CamPreset));
		}
	}

	// 1B. 玩家数值与战斗（GAS 数值 + 自研战斗组件 + 移动基座核心）
	if (Pawn)
	{
		FRuntimeTunerTargetEntry PlayerCombatPreset;
		PlayerCombatPreset.TargetId = TEXT("Preset::PlayerCombat");
		PlayerCombatPreset.GroupName = TEXT("快捷工作台");
		PlayerCombatPreset.DisplayName = TEXT("玩家数值与战斗");
		PlayerCombatPreset.Subtitle = TEXT("GAS 血耐攻防 · 冲刺 · 仲裁 · 手感");
		PlayerCombatPreset.BadgeText = TEXT("♥");
		PlayerCombatPreset.bIsPreset = true;

		if (PlayerAttrSet)
		{
			PlayerCombatPreset.Sources.Add({PlayerAttrSet, MakeObjectFriendlyName(Pawn) + TEXT(" · 战斗数值 (GAS)"), {}, Pawn});
			AddUniqueCombatActor(PlayerCombatPreset.CombatQuickActionActors, Pawn);
		}
		if (USprintComponent* Sprint = Pawn->FindComponentByClass<USprintComponent>())
		{
			PlayerCombatPreset.Sources.Add({Sprint, TEXT("SprintComp · 冲刺与耐力"), {}, nullptr});
		}
		if (UCombatActionArbiterComponent* Arbiter = Pawn->FindComponentByClass<UCombatActionArbiterComponent>())
		{
			PlayerCombatPreset.Sources.Add({Arbiter, TEXT("CombatArbiterComp · 动作仲裁"), {}, nullptr});
		}
		if (UActionRequestComponent* ActionReq = Pawn->FindComponentByClass<UActionRequestComponent>())
		{
			PlayerCombatPreset.Sources.Add({ActionReq, TEXT("ActionRequestComp · 预输入缓冲"), {}, nullptr});
		}
		if (UEscapeAbilitySystemComponent* PlayerEscapeASC = Pawn->FindComponentByClass<UEscapeAbilitySystemComponent>())
		{
			if (UCombatReactionProfileDataAsset* Profile = PlayerEscapeASC->GetReactionProfile())
			{
				PlayerCombatPreset.Sources.Add({Profile, TEXT("ReactionProfile · 受击与硬直"), {}, nullptr});
			}
		}
		if (UCombatPostureRecoveryComponent* PostureRec = Pawn->FindComponentByClass<UCombatPostureRecoveryComponent>())
		{
			PlayerCombatPreset.Sources.Add({PostureRec, TEXT("PostureRecoveryComp · 架势恢复"), {}, nullptr});
		}
		PlayerCombatPreset.Sources.Add({Pawn, MakeObjectFriendlyName(Pawn) + TEXT(" · 角色配置"), {}, nullptr});
		if (ACharacter* Char = Cast<ACharacter>(Pawn))
		{
			if (UCharacterMovementComponent* MoveComp = Char->GetCharacterMovement())
			{
				PlayerCombatPreset.Sources.Add({MoveComp, TEXT("CharacterMovement · 移动物理"), {}, nullptr});
			}
		}
		Targets.Add(MoveTemp(PlayerCombatPreset));
	}

	// 1C. 敌人 / Boss 数值与战斗（优先当前锁定目标，否则最近的 Boss/敌人）
	if (!Enemies.IsEmpty())
	{
		AAICharacter_1* PrimaryEnemy = Enemies[0];
		const bool bPrimaryLocked = (PrimaryEnemy == LockedTarget);
		const bool bPrimaryBoss = PrimaryEnemy->IsA<AEscapeBossCharacter>();

		FRuntimeTunerTargetEntry EnemyPreset;
		EnemyPreset.TargetId = TEXT("Preset::ActiveEnemyCombat");
		EnemyPreset.GroupName = TEXT("快捷工作台");
		EnemyPreset.DisplayName = bPrimaryLocked
			? TEXT("锁定目标数值与 AI")
			: (bPrimaryBoss ? TEXT("Boss 数值与战术") : TEXT("最近敌人数值与 AI"));
		EnemyPreset.Subtitle = MakeObjectFriendlyName(PrimaryEnemy) + TEXT(" · 血势攻防 · AI");
		EnemyPreset.BadgeText = bPrimaryLocked ? TEXT("锁") : (bPrimaryBoss ? TEXT("BOSS") : TEXT("⚔"));
		EnemyPreset.bIsPreset = true;

		UAbilitySystemComponent* EnemyASC = nullptr;
		if (UObject* EnemyAttrSet = FindAttributeSetForActor(PrimaryEnemy, EnemyASC))
		{
			EnemyPreset.Sources.Add({EnemyAttrSet, MakeObjectFriendlyName(PrimaryEnemy) + TEXT(" · 战斗数值 (GAS)"), {}, PrimaryEnemy});
			AddUniqueCombatActor(EnemyPreset.CombatQuickActionActors, PrimaryEnemy);
		}
		if (UBossTacticalBrainComponent* Brain = PrimaryEnemy->FindComponentByClass<UBossTacticalBrainComponent>())
		{
			EnemyPreset.Sources.Add({Brain, TEXT("TacticalBrainComp · Boss 战术大脑"), {}, nullptr});
		}
		if (UCombatReactionProfileDataAsset* EnemyProfile = PrimaryEnemy->ReactionProfile.Get())
		{
			EnemyPreset.Sources.Add({EnemyProfile, TEXT("ReactionProfile · 硬直与破势"), {}, nullptr});
		}
		if (UCombatPostureRecoveryComponent* EnemyPR = PrimaryEnemy->FindComponentByClass<UCombatPostureRecoveryComponent>())
		{
			EnemyPreset.Sources.Add({EnemyPR, TEXT("PostureRecoveryComp · 架势恢复"), {}, nullptr});
		}
		EnemyPreset.Sources.Add({PrimaryEnemy, MakeObjectFriendlyName(PrimaryEnemy) + TEXT(" · 锁定与配置"), {}, nullptr});
		if (UCharacterMovementComponent* EnemyMove = PrimaryEnemy->GetCharacterMovement())
		{
			EnemyPreset.Sources.Add({EnemyMove, TEXT("CharacterMovement · 移速与转向"), {}, nullptr});
		}
		Targets.Add(MoveTemp(EnemyPreset));
	}

	// =========================================================================
	// 2. 角色与战斗数值直达（玩家 + 场景敌人/Boss 逐个可选）
	// =========================================================================
	TSet<const UObject*> SeenAssets;
	TArray<UObject*> DiscoveredAssets;

	if (Pawn && PlayerAttrSet)
	{
		FRuntimeTunerTargetEntry PlayerStatsEntry;
		PlayerStatsEntry.TargetId = FString::Printf(TEXT("GAS::%s"), *PlayerAttrSet->GetPathName());
		PlayerStatsEntry.GroupName = TEXT("角色与战斗数值");
		PlayerStatsEntry.DisplayName = MakeObjectFriendlyName(Pawn) + TEXT(" · 数值");
		PlayerStatsEntry.Subtitle = TEXT("生命 · 耐力 · 架势 · 攻防暴击");
		PlayerStatsEntry.BadgeText = TEXT("GAS");
		PlayerStatsEntry.Sources.Add({PlayerAttrSet, MakeObjectFriendlyName(Pawn) + TEXT(" · 战斗数值 (GAS)"), {}, Pawn});
		AddUniqueCombatActor(PlayerStatsEntry.CombatQuickActionActors, Pawn);
		Targets.Add(MoveTemp(PlayerStatsEntry));
	}

	constexpr int32 MaxListedEnemies = 8;
	for (int32 i = 0; i < FMath::Min(Enemies.Num(), MaxListedEnemies); ++i)
	{
		AAICharacter_1* Enemy = Enemies[i];
		const bool bIsLocked = (Enemy == LockedTarget);
		const bool bIsBoss = Enemy->IsA<AEscapeBossCharacter>();

		FRuntimeTunerTargetEntry EnemyEntry;
		EnemyEntry.TargetId = FString::Printf(TEXT("Enemy::%s"), *Enemy->GetPathName());
		EnemyEntry.GroupName = TEXT("角色与战斗数值");
		EnemyEntry.DisplayName = MakeObjectFriendlyName(Enemy);
		EnemyEntry.Subtitle = bIsLocked
			? TEXT("当前锁定 · GAS 数值 + AI")
			: (bIsBoss ? TEXT("Boss · GAS 数值 + 战术") : TEXT("敌人 · GAS 数值 + AI"));
		EnemyEntry.BadgeText = bIsLocked ? TEXT("锁") : (bIsBoss ? TEXT("BOSS") : TEXT("敌"));

		UAbilitySystemComponent* EnemyASC = nullptr;
		if (UObject* EnemyAttrSet = FindAttributeSetForActor(Enemy, EnemyASC))
		{
			EnemyEntry.Sources.Add({EnemyAttrSet, MakeObjectFriendlyName(Enemy) + TEXT(" · 战斗数值 (GAS)"), {}, Enemy});
			AddUniqueCombatActor(EnemyEntry.CombatQuickActionActors, Enemy);
		}
		if (UBossTacticalBrainComponent* Brain = Enemy->FindComponentByClass<UBossTacticalBrainComponent>())
		{
			EnemyEntry.Sources.Add({Brain, TEXT("TacticalBrainComp · Boss 战术大脑"), {}, nullptr});
			DiscoverLinkedAssetsFromObject(Brain, SeenAssets, DiscoveredAssets);
		}
		EnemyEntry.Sources.Add({Enemy, MakeObjectFriendlyName(Enemy) + TEXT(" · 本体配置"), {}, nullptr});
		if (UCombatReactionProfileDataAsset* EnemyProfile = Enemy->ReactionProfile.Get())
		{
			EnemyEntry.Sources.Add({EnemyProfile, TEXT("ReactionProfile · 硬直与破势"), {}, nullptr});
		}
		if (UCombatPostureRecoveryComponent* EnemyPR = Enemy->FindComponentByClass<UCombatPostureRecoveryComponent>())
		{
			EnemyEntry.Sources.Add({EnemyPR, TEXT("PostureRecoveryComp · 架势恢复"), {}, nullptr});
		}
		if (UCharacterMovementComponent* EnemyMove = Enemy->GetCharacterMovement())
		{
			EnemyEntry.Sources.Add({EnemyMove, TEXT("CharacterMovement · 移速与转向"), {}, nullptr});
		}
		DiscoverLinkedAssetsFromObject(Enemy, SeenAssets, DiscoveredAssets);
		Targets.Add(MoveTemp(EnemyEntry));
	}

	// =========================================================================
	// 3. 控制器与镜头
	// =========================================================================
	{
		FRuntimeTunerTargetEntry PCEntry = MakeSingleObjectTarget(PlayerController, TEXT("控制器与镜头"), TEXT("PC"));
		PCEntry.DisplayName = TEXT("玩家控制器");
		PCEntry.Subtitle = CleanClassDisplayName(PlayerController->GetClass());
		Targets.Add(MoveTemp(PCEntry));
	}
	if (CameraManager)
	{
		FRuntimeTunerTargetEntry CMEntry = MakeSingleObjectTarget(CameraManager, TEXT("控制器与镜头"), TEXT("CM"));
		CMEntry.DisplayName = TEXT("相机管理器");
		CMEntry.Subtitle = CleanClassDisplayName(CameraManager->GetClass());
		Targets.Add(MoveTemp(CMEntry));
	}

	// =========================================================================
	// 4. 玩家组件（项目自研组件永远排在引擎基座组件之前）
	// =========================================================================
	if (Pawn)
	{
		FRuntimeTunerTargetEntry PawnEntry = MakeSingleObjectTarget(Pawn, TEXT("玩家与组件"), TEXT("自研"));
		PawnEntry.DisplayName = MakeObjectFriendlyName(Pawn);
		if (PlayerAttrSet)
		{
			AddUniqueCombatActor(PawnEntry.CombatQuickActionActors, Pawn);
		}
		Targets.Add(MoveTemp(PawnEntry));
		DiscoverLinkedAssetsFromObject(Pawn, SeenAssets, DiscoveredAssets);

		if (const AEscapeGameCharacter* EscapeChar = Cast<AEscapeGameCharacter>(Pawn))
		{
			AddUniqueAssetSource(EscapeChar->GetEquippedWeaponDef(), SeenAssets, DiscoveredAssets);
		}

		TInlineComponentArray<UActorComponent*> Components(Pawn);
		Components.Sort([](const UActorComponent& A, const UActorComponent& B)
		{
			const bool bAProject = IsProjectOwnedClass(A.GetClass());
			const bool bBProject = IsProjectOwnedClass(B.GetClass());
			if (bAProject != bBProject)
			{
				return bAProject;
			}
			return A.GetName() < B.GetName();
		});

		for (UActorComponent* Comp : Components)
		{
			if (!IsValid(Comp))
			{
				continue;
			}
			DiscoverLinkedAssetsFromObject(Comp, SeenAssets, DiscoveredAssets);

			const bool bIsProjectComp = IsProjectOwnedClass(Comp->GetClass());
			FRuntimeTunerTargetEntry CompEntry = MakeSingleObjectTarget(
				Comp,
				TEXT("玩家与组件"),
				bIsProjectComp ? TEXT("自研") : TEXT("引擎"));
			// 只列出在默认精简模式下至少有 1 项核心可调参数的组件，剔除纯渲染/内部空组件
			if (!CollectProperties(CompEntry, false).IsEmpty())
			{
				Targets.Add(MoveTemp(CompEntry));
			}
		}
	}

	// =========================================================================
	// 5. 自动发现的关联配置资产与震动蓝图 CDO
	// =========================================================================
	if (FeedbackComp && FeedbackComp->FeedbackProfile)
	{
		AddUniqueAssetSource(FeedbackComp->FeedbackProfile, SeenAssets, DiscoveredAssets);
		const ECombatCameraFeedback AllEvents[] = {
			ECombatCameraFeedback::LightHit,
			ECombatCameraFeedback::HeavyHit,
			ECombatCameraFeedback::ParrySuccess,
			ECombatCameraFeedback::PlayerHurt
		};
		for (ECombatCameraFeedback Ev : AllEvents)
		{
			if (const FCombatCameraShakeSettings* Settings = FeedbackComp->FeedbackProfile->FindSettings(Ev);
				Settings && Settings->ShakeClass)
			{
				AddUniqueAssetSource(Settings->ShakeClass->GetDefaultObject(), SeenAssets, DiscoveredAssets);
			}
		}
	}

	for (UObject* Asset : DiscoveredAssets)
	{
		const bool bIsCDO = Asset->HasAnyFlags(RF_ClassDefaultObject);
		FRuntimeTunerTargetEntry AssetEntry = MakeSingleObjectTarget(
			Asset,
			TEXT("关联配置资产"),
			bIsCDO ? TEXT("BP") : TEXT("DA"));
		Targets.Add(MoveTemp(AssetEntry));
	}

	return Targets;
}

FRuntimeTunerTargetEntry FRuntimePropertyTunerModel::MakeSingleObjectTarget(
	UObject* Object,
	const FString& GroupName,
	const FString& BadgeText) const
{
	FRuntimeTunerTargetEntry Entry;
	if (!IsValid(Object))
	{
		return Entry;
	}
	Entry.TargetId = FString::Printf(TEXT("Obj::%s"), *Object->GetPathName());
	Entry.GroupName = GroupName;
	Entry.DisplayName = MakeObjectFriendlyName(Object);
	Entry.Subtitle = CleanClassDisplayName(Object->GetClass());
	Entry.BadgeText = BadgeText;

	AActor* CombatActor = Cast<AActor>(Object);
	if (!CombatActor)
	{
		if (const UAttributeSet* AttrSet = Cast<UAttributeSet>(Object))
		{
			CombatActor = AttrSet->GetOwningActor() ? AttrSet->GetOwningActor() : Cast<AActor>(AttrSet->GetOuter());
		}
	}
	Entry.Sources.Add({Object, Entry.DisplayName, {}, CombatActor});
	if (CombatActor)
	{
		UAbilitySystemComponent* DummyASC = nullptr;
		if (FindAttributeSetForActor(CombatActor, DummyASC))
		{
			AddUniqueCombatActor(Entry.CombatQuickActionActors, CombatActor);
		}
	}
	return Entry;
}

UCombatCameraFeedbackComponent* FRuntimePropertyTunerModel::FindCameraFeedbackComponent(APlayerController* PlayerController) const
{
	APawn* Pawn = IsValid(PlayerController) ? PlayerController->GetPawn() : nullptr;
	return Pawn ? Pawn->FindComponentByClass<UCombatCameraFeedbackComponent>() : nullptr;
}

TArray<FRuntimeTunerPropertyEntry> FRuntimePropertyTunerModel::CollectProperties(
	const FRuntimeTunerTargetEntry& Target,
	bool bIncludeAllEngineProperties) const
{
	struct FIndexedProperty
	{
		int32 SourceIndex = 0;
		int32 DiscoveryIndex = 0;
		FRuntimeTunerPropertyEntry Entry;
	};

	TArray<FIndexedProperty> Collected;
	int32 GlobalDiscovery = 0;

	for (int32 SrcIdx = 0; SrcIdx < Target.Sources.Num(); ++SrcIdx)
	{
		const FRuntimeTunerObjectSource& Source = Target.Sources[SrcIdx];
		UObject* Obj = Source.Object.Get();
		if (!IsValid(Obj))
		{
			continue;
		}
		const FString ObjLabel = Source.DisplayName.IsEmpty() ? MakeObjectFriendlyName(Obj) : Source.DisplayName;
		const FString ClassName = CleanClassDisplayName(Obj->GetClass());
		const TArray<FName> EmptyChain;
		TArray<FRuntimeTunerPropertyEntry> SourceEntries;

		AppendStructProperties(
			Obj,
			ObjLabel,
			ClassName,
			Obj->GetClass(),
			Obj,
			EmptyChain,
			FString(),
			FString(),
			ERuntimeTunerPropertyTier::ProjectCustom,
			1000,
			Source.CategoryFilterKeywords,
			bIncludeAllEngineProperties,
			0,
			SourceEntries);

		for (FRuntimeTunerPropertyEntry& Entry : SourceEntries)
		{
			FIndexedProperty Item;
			Item.SourceIndex = SrcIdx;
			Item.DiscoveryIndex = GlobalDiscovery++;
			Item.Entry = MoveTemp(Entry);
			Collected.Add(MoveTemp(Item));
		}
	}

	// 严格按「层级 (自研 → GAS 数值 → 引擎基座核心 → 引擎进阶) → 来源顺序 → 排序权重 → 发现顺序」稳定排序
	Collected.StableSort([](const FIndexedProperty& A, const FIndexedProperty& B)
	{
		if (A.Entry.Tier != B.Entry.Tier)
		{
			return static_cast<uint8>(A.Entry.Tier) < static_cast<uint8>(B.Entry.Tier);
		}
		if (A.SourceIndex != B.SourceIndex)
		{
			return A.SourceIndex < B.SourceIndex;
		}
		if (A.Entry.SortOrder != B.Entry.SortOrder)
		{
			return A.Entry.SortOrder < B.Entry.SortOrder;
		}
		return A.DiscoveryIndex < B.DiscoveryIndex;
	});

	TArray<FRuntimeTunerPropertyEntry> Result;
	Result.Reserve(Collected.Num());
	for (FIndexedProperty& Item : Collected)
	{
		Result.Add(MoveTemp(Item.Entry));
	}
	return Result;
}

bool FRuntimePropertyTunerModel::ClassifyTopLevelProperty(
	const UObject* TargetObject,
	const FProperty* Property,
	bool bIncludeAllEngineProperties,
	ERuntimeTunerPropertyTier& OutTier,
	int32& OutSortOrder)
{
	OutTier = ERuntimeTunerPropertyTier::EngineExtended;
	OutSortOrder = 1000;

	if (!TargetObject || !Property)
	{
		return false;
	}

	const bool bIsGASAttr = IsGASAttributeDataProperty(Property);
	if (!bIsGASAttr)
	{
		if (!Property->HasAnyPropertyFlags(CPF_Edit) ||
			Property->HasAnyPropertyFlags(CPF_Deprecated | CPF_EditConst))
		{
			return false;
		}
	}
	else if (Property->HasAnyPropertyFlags(CPF_Deprecated))
	{
		return false;
	}

	// [Legacy] 字段仅在开启「完整引擎参数」时可见
	const FString RawDisplayName = GetPropertyDisplayName(Property);
	if (!bIncludeAllEngineProperties && RawDisplayName.Contains(TEXT("[Legacy]"), ESearchCase::IgnoreCase))
	{
		return false;
	}

	// 1. GAS 战斗数值属性（FGameplayAttributeData）归入独立战斗数值层
	if (bIsGASAttr)
	{
		OutTier = ERuntimeTunerPropertyTier::CombatStats;
		if (const FGASAttributeSpec* Spec = FindKnownGASAttributeSpec(Property->GetFName()))
		{
			OutSortOrder = Spec->SortOrder;
		}
		else
		{
			OutSortOrder = 200;
		}
		return true;
	}

	const UClass* OwnerClass = Property->GetOwnerClass();
	if (!OwnerClass)
	{
		OutTier = ERuntimeTunerPropertyTier::ProjectCustom;
		OutSortOrder = 500;
		return true;
	}

	// 2. 项目自研 C++ (/Script/EscapeGame) 与蓝图 (/Game/) 声明的属性永远置顶归入核心自研区
	if (IsProjectOwnedClass(OwnerClass))
	{
		OutTier = ERuntimeTunerPropertyTier::ProjectCustom;
		OutSortOrder = 100;
		return true;
	}

	// 3. 官方引擎基座核心白名单（SpringArm / Camera / CameraManager / CharacterMovement / Capsule）
	if (const FEngineCorePropertySpec* CoreSpec = FindCuratedEngineCoreSpec(OwnerClass, Property->GetFName()))
	{
		OutTier = ERuntimeTunerPropertyTier::EngineCore;
		OutSortOrder = CoreSpec->SortOrder;
		return true;
	}

	// 4. 非白名单的官方引擎或底层父类属性：默认隐藏，仅开启「完整引擎参数」时归入 EngineExtended 层
	if (!bIncludeAllEngineProperties)
	{
		return false;
	}

	OutTier = ERuntimeTunerPropertyTier::EngineExtended;
	OutSortOrder = (OwnerClass == TargetObject->GetClass()) ? 600 : 900;
	return true;
}

bool FRuntimePropertyTunerModel::TryBuildGASAttributeEntry(
	UObject* TargetObject,
	const FString& ObjectDisplayName,
	const FString& ObjectClassName,
	const FStructProperty* StructProp,
	const TArray<FName>& Chain,
	const FString& PropPath,
	const void* ValuePtr,
	FRuntimeTunerPropertyEntry& OutEntry)
{
	if (!TargetObject || !StructProp || !ValuePtr || StructProp->Struct != FGameplayAttributeData::StaticStruct())
	{
		return false;
	}

	const FGASAttributeSpec* Spec = FindKnownGASAttributeSpec(StructProp->GetFName());
	const FString RawDisplayName = GetPropertyDisplayName(StructProp);
	const FString FinalDisplayName = (!RawDisplayName.IsEmpty() && !RawDisplayName.Equals(StructProp->GetName(), ESearchCase::IgnoreCase))
		? RawDisplayName
		: (Spec && Spec->FallbackDisplayName ? FString(Spec->FallbackDisplayName) : RawDisplayName);

	OutEntry.TargetObject = TargetObject;
	OutEntry.ObjectDisplayName = ObjectDisplayName;
	OutEntry.ObjectClassName = ObjectClassName;
	OutEntry.PropertyNameChain = Chain;
	OutEntry.PropertyPath = PropPath;
	OutEntry.UniqueKey = FString::Printf(TEXT("%s::%s"), *TargetObject->GetPathName(), *PropPath);
	OutEntry.DisplayName = FinalDisplayName;
	OutEntry.Category = Spec ? FString(Spec->Category) : TEXT("战斗数值 · GAS 属性");
	OutEntry.Tooltip = GetPropertyTooltip(StructProp, PropPath);
	OutEntry.Kind = ERuntimeTunerValueKind::Float;
	OutEntry.Tier = ERuntimeTunerPropertyTier::CombatStats;
	OutEntry.SortOrder = Spec ? Spec->SortOrder : 200;
	OutEntry.bIsGASAttribute = true;
	OutEntry.OwnerASC = ResolveASCForAttributeObject(TargetObject, nullptr);

	if (Spec)
	{
		OutEntry.bHasClampMin = Spec->bHasClampMin;
		OutEntry.ClampMin = Spec->ClampMin;
		OutEntry.bHasClampMax = Spec->bHasClampMax;
		OutEntry.ClampMax = Spec->ClampMax;
		OutEntry.bHasUIMin = true;
		OutEntry.UIMin = Spec->UIMin;
		OutEntry.bHasUIMax = true;
		OutEntry.UIMax = Spec->UIMax;
		OutEntry.RecommendedDelta = Spec->Delta;
	}
	else
	{
		PopulateNumericLimits(StructProp, OutEntry);
		OutEntry.RecommendedDelta = 1.0;
	}

	// 动态提升当前值类的 UI 滑块上限，保证 Boss（如 2500 HP）拖动平滑不顶格
	if (const UEscapeAttributeSet* EscapeAttr = Cast<UEscapeAttributeSet>(TargetObject))
	{
		if (StructProp->GetFName() == TEXT("Health"))
		{
			OutEntry.UIMax = FMath::Max(100.0, static_cast<double>(EscapeAttr->GetMaxHealth()));
		}
		else if (StructProp->GetFName() == TEXT("Stamina"))
		{
			OutEntry.UIMax = FMath::Max(100.0, static_cast<double>(EscapeAttr->GetMaxStamina()));
		}
		else if (StructProp->GetFName() == TEXT("Posture"))
		{
			OutEntry.UIMax = FMath::Max(100.0, static_cast<double>(EscapeAttr->GetMaxPosture()));
		}
		else if (StructProp->GetFName() == TEXT("MaxHealth"))
		{
			OutEntry.UIMax = FMath::Max(5000.0, static_cast<double>(EscapeAttr->GetMaxHealth()) * 2.0);
		}
	}

	return true;
}

void FRuntimePropertyTunerModel::AppendStructProperties(
	UObject* TargetObject,
	const FString& ObjectDisplayName,
	const FString& ObjectClassName,
	const UStruct* CurrentStruct,
	const void* CurrentContainerPtr,
	const TArray<FName>& PrefixChain,
	const FString& PrefixPath,
	const FString& InheritedCategory,
	ERuntimeTunerPropertyTier InheritedTier,
	int32 InheritedSortOrder,
	const TArray<FString>& CategoryFilterKeywords,
	bool bIncludeAllEngineProperties,
	int32 Depth,
	TArray<FRuntimeTunerPropertyEntry>& OutEntries) const
{
	if (!TargetObject || !CurrentStruct || !CurrentContainerPtr || Depth > MaxStructRecursionDepth)
	{
		return;
	}

	int32 FieldOrdinal = 0;
	for (TFieldIterator<FProperty> PropIt(CurrentStruct); PropIt; ++PropIt, ++FieldOrdinal)
	{
		const FProperty* Prop = *PropIt;
		if (!Prop || Prop->ArrayDim > 1)
		{
			continue;
		}

		ERuntimeTunerPropertyTier EntryTier = InheritedTier;
		int32 EntrySortOrder = InheritedSortOrder + FieldOrdinal;

		if (Depth == 0)
		{
			if (!ClassifyTopLevelProperty(TargetObject, Prop, bIncludeAllEngineProperties, EntryTier, EntrySortOrder))
			{
				continue;
			}
			// 项目自研字段保持声明先后顺序
			if (EntryTier == ERuntimeTunerPropertyTier::ProjectCustom)
			{
				EntrySortOrder = 100 + FieldOrdinal;
			}
		}
		else
		{
			if (!Prop->HasAnyPropertyFlags(CPF_Edit) || Prop->HasAnyPropertyFlags(CPF_Deprecated | CPF_EditConst))
			{
				continue;
			}
		}

		const FEngineCorePropertySpec* CoreSpec = (Depth == 0 && EntryTier == ERuntimeTunerPropertyTier::EngineCore)
			? FindCuratedEngineCoreSpec(Prop->GetOwnerClass(), Prop->GetFName())
			: nullptr;

		FString RawDisplayName = GetPropertyDisplayName(Prop);
		if (CoreSpec && CoreSpec->FriendlyDisplayName && RawDisplayName.Equals(Prop->GetName(), ESearchCase::IgnoreCase))
		{
			RawDisplayName = CoreSpec->FriendlyDisplayName;
		}

		FString PropCategory = Depth == 0
			? GetPropertyCategory(Prop, ObjectClassName)
			: InheritedCategory;
		if (CoreSpec && CoreSpec->FriendlyCategory)
		{
			PropCategory = CoreSpec->FriendlyCategory;
		}

		if (Depth == 0 && !CategoryMatchesAnyKeyword(GetPropertyCategory(Prop, ObjectClassName), CategoryFilterKeywords)
			&& !CategoryMatchesAnyKeyword(PropCategory, CategoryFilterKeywords))
		{
			continue;
		}

		TArray<FName> Chain = PrefixChain;
		Chain.Add(Prop->GetFName());
		const FString PropPath = PrefixPath.IsEmpty()
			? Prop->GetName()
			: FString::Printf(TEXT("%s.%s"), *PrefixPath, *Prop->GetName());

		const void* ValuePtr = Prop->ContainerPtrToValuePtr<void>(CurrentContainerPtr);
		if (!ValuePtr)
		{
			continue;
		}

		// GAS FGameplayAttributeData 独立适配
		if (const FStructProperty* GASStructProp = CastField<FStructProperty>(Prop);
			GASStructProp && GASStructProp->Struct == FGameplayAttributeData::StaticStruct())
		{
			FRuntimeTunerPropertyEntry GASEntry;
			if (TryBuildGASAttributeEntry(TargetObject, ObjectDisplayName, ObjectClassName, GASStructProp, Chain, PropPath, ValuePtr, GASEntry))
			{
				OutEntries.Add(MoveTemp(GASEntry));
			}
			continue;
		}

		FRuntimeTunerPropertyEntry Entry;
		Entry.TargetObject = TargetObject;
		Entry.ObjectDisplayName = ObjectDisplayName;
		Entry.ObjectClassName = ObjectClassName;
		Entry.PropertyNameChain = Chain;
		Entry.PropertyPath = PropPath;
		Entry.UniqueKey = FString::Printf(TEXT("%s::%s"), *TargetObject->GetPathName(), *PropPath);
		Entry.DisplayName = RawDisplayName;
		Entry.Category = PropCategory;
		Entry.Tooltip = GetPropertyTooltip(Prop, PropPath);
		Entry.Tier = EntryTier;
		Entry.SortOrder = EntrySortOrder;

		if (CastField<FBoolProperty>(Prop))
		{
			Entry.Kind = ERuntimeTunerValueKind::Bool;
			OutEntries.Add(MoveTemp(Entry));
		}
		else if (CastField<FFloatProperty>(Prop) || CastField<FDoubleProperty>(Prop))
		{
			Entry.Kind = ERuntimeTunerValueKind::Float;
			PopulateNumericLimits(Prop, Entry);
			OutEntries.Add(MoveTemp(Entry));
		}
		else if (const FEnumProperty* EnumProp = CastField<FEnumProperty>(Prop))
		{
			Entry.Kind = ERuntimeTunerValueKind::Enum;
			Entry.EnumType = EnumProp->GetEnum();
			if (Entry.EnumType.IsValid())
			{
				OutEntries.Add(MoveTemp(Entry));
			}
		}
		else if (const FByteProperty* ByteProp = CastField<FByteProperty>(Prop))
		{
			if (ByteProp->Enum)
			{
				Entry.Kind = ERuntimeTunerValueKind::Enum;
				Entry.EnumType = ByteProp->Enum;
			}
			else
			{
				Entry.Kind = ERuntimeTunerValueKind::Int;
				Entry.bHasClampMin = Entry.bHasUIMin = true;
				Entry.bHasClampMax = Entry.bHasUIMax = true;
				Entry.ClampMin = Entry.UIMin = 0.0;
				Entry.ClampMax = Entry.UIMax = 255.0;
				PopulateNumericLimits(Prop, Entry);
			}
			OutEntries.Add(MoveTemp(Entry));
		}
		else if (CastField<FIntProperty>(Prop) || CastField<FInt64Property>(Prop) ||
				 CastField<FUInt32Property>(Prop) || CastField<FInt16Property>(Prop) ||
				 CastField<FUInt16Property>(Prop))
		{
			Entry.Kind = ERuntimeTunerValueKind::Int;
			PopulateNumericLimits(Prop, Entry);
			OutEntries.Add(MoveTemp(Entry));
		}
		else if (CastField<FNameProperty>(Prop))
		{
			Entry.Kind = ERuntimeTunerValueKind::Name;
			OutEntries.Add(MoveTemp(Entry));
		}
		else if (CastField<FStrProperty>(Prop))
		{
			Entry.Kind = ERuntimeTunerValueKind::String;
			OutEntries.Add(MoveTemp(Entry));
		}
		else if (const FStructProperty* StructProp = CastField<FStructProperty>(Prop))
		{
			const UScriptStruct* ScriptStruct = StructProp->Struct;
			if (!ScriptStruct)
			{
				continue;
			}
			if (ScriptStruct == TBaseStructure<FVector>::Get())
			{
				Entry.Kind = ERuntimeTunerValueKind::Vector;
				PopulateNumericLimits(Prop, Entry);
				OutEntries.Add(MoveTemp(Entry));
			}
			else if (ScriptStruct == TBaseStructure<FRotator>::Get())
			{
				Entry.Kind = ERuntimeTunerValueKind::Rotator;
				PopulateNumericLimits(Prop, Entry);
				OutEntries.Add(MoveTemp(Entry));
			}
			else if (ScriptStruct == TBaseStructure<FVector2D>::Get())
			{
				Entry.Kind = ERuntimeTunerValueKind::Vector2D;
				PopulateNumericLimits(Prop, Entry);
				OutEntries.Add(MoveTemp(Entry));
			}
			else if (ScriptStruct == TBaseStructure<FLinearColor>::Get())
			{
				Entry.Kind = ERuntimeTunerValueKind::LinearColor;
				Entry.RecommendedDelta = 0.01;
				OutEntries.Add(MoveTemp(Entry));
			}
			else if (Depth < MaxStructRecursionDepth)
			{
				// 跳过 FPostProcessSettings 等超大型引擎渲染结构体的深层展开，避免界面瞬间爆炸出数百项
				const FName StructName = ScriptStruct->GetFName();
				if (StructName == TEXT("PostProcessSettings") ||
					StructName == TEXT("BodyInstance") ||
					StructName == TEXT("LightingChannels") ||
					StructName == TEXT("NavAgentProperties") ||
					StructName == TEXT("GameplayTag") ||
					StructName == TEXT("GameplayTagContainer"))
				{
					continue;
				}

				const FString NestedCategory = PropCategory.IsEmpty()
					? RawDisplayName
					: FString::Printf(TEXT("%s · %s"), *PropCategory, *RawDisplayName);
				AppendStructProperties(
					TargetObject,
					ObjectDisplayName,
					ObjectClassName,
					ScriptStruct,
					ValuePtr,
					Chain,
					PropPath,
					NestedCategory,
					EntryTier,
					EntrySortOrder,
					CategoryFilterKeywords,
					bIncludeAllEngineProperties,
					Depth + 1,
					OutEntries);
			}
		}
		else if (const FClassProperty* ClassProp = CastField<FClassProperty>(Prop))
		{
			UClass* ClassVal = Cast<UClass>(ClassProp->GetObjectPropertyValue(ValuePtr));
			if (ClassVal)
			{
				Entry.Kind = ERuntimeTunerValueKind::ObjectLink;
				Entry.LinkedInspectObject = ClassVal->GetDefaultObject();
				Entry.LinkedAssetTag = TEXT("BP");
				Entry.LinkedObjectLabel = CleanClassDisplayName(ClassVal);
				OutEntries.Add(MoveTemp(Entry));
			}
		}
		else if (const FObjectPropertyBase* ObjProp = CastField<FObjectPropertyBase>(Prop))
		{
			UObject* ObjVal = ObjProp->GetObjectPropertyValue(ValuePtr);
			if (IsValid(ObjVal) && (ObjVal->IsA<UDataAsset>() || ObjVal->IsA<UActorComponent>() || ObjVal->IsA<UEscapeCombatCameraShake>() || ObjVal->IsA<UAttributeSet>()))
			{
				Entry.Kind = ERuntimeTunerValueKind::ObjectLink;
				Entry.LinkedInspectObject = ObjVal;
				Entry.LinkedAssetTag = ObjVal->IsA<UDataAsset>() ? TEXT("DA") : (ObjVal->IsA<UAttributeSet>() ? TEXT("GAS") : TEXT("OBJ"));
				Entry.LinkedObjectLabel = MakeObjectFriendlyName(ObjVal);
				OutEntries.Add(MoveTemp(Entry));
			}
		}
	}
}

bool FRuntimePropertyTunerModel::ResolvePropertyAddress(
	UObject* Object,
	const TArray<FName>& PropertyNameChain,
	FProperty*& OutLeafProperty,
	void*& OutValuePtr)
{
	OutLeafProperty = nullptr;
	OutValuePtr = nullptr;
	if (!IsValid(Object) || PropertyNameChain.IsEmpty())
	{
		return false;
	}

	const UStruct* CurrentStruct = Object->GetClass();
	void* CurrentContainer = Object;
	for (int32 Index = 0; Index < PropertyNameChain.Num(); ++Index)
	{
		if (!CurrentStruct || !CurrentContainer)
		{
			return false;
		}
		FProperty* Prop = CurrentStruct->FindPropertyByName(PropertyNameChain[Index]);
		if (!Prop)
		{
			return false;
		}
		void* NextPtr = Prop->ContainerPtrToValuePtr<void>(CurrentContainer);
		if (!NextPtr)
		{
			return false;
		}
		if (Index == PropertyNameChain.Num() - 1)
		{
			OutLeafProperty = Prop;
			OutValuePtr = NextPtr;
			return true;
		}
		const FStructProperty* StructProp = CastField<FStructProperty>(Prop);
		if (!StructProp || !StructProp->Struct)
		{
			return false;
		}
		CurrentStruct = StructProp->Struct;
		CurrentContainer = NextPtr;
	}
	return false;
}

FString FRuntimePropertyTunerModel::ExportValueAsText(
	UObject* TargetObject,
	const FProperty* LeafProp,
	const void* ValuePtr,
	bool bIsGASAttribute)
{
	if (!LeafProp || !ValuePtr)
	{
		return FString();
	}
	if (bIsGASAttribute && IsGASAttributeDataProperty(LeafProp))
	{
		const FGameplayAttributeData* AttrData = static_cast<const FGameplayAttributeData*>(ValuePtr);
		return FString::SanitizeFloat(AttrData->GetBaseValue());
	}
	FString OutText;
	LeafProp->ExportTextItem_Direct(OutText, ValuePtr, nullptr, TargetObject, PPF_None);
	return OutText;
}

void FRuntimePropertyTunerModel::CaptureOriginalSnapshotIfNeeded(
	const FRuntimeTunerPropertyEntry& Entry,
	const FProperty* LeafProp,
	const void* ValuePtr)
{
	if (!ChangeRecords.Contains(Entry.UniqueKey))
	{
		FRuntimeTunerChangeRecord Record;
		Record.TargetObject = Entry.TargetObject;
		Record.OwnerASC = Entry.OwnerASC;
		Record.PropertyNameChain = Entry.PropertyNameChain;
		Record.ObjectDisplayName = Entry.ObjectDisplayName;
		Record.PropertyPath = Entry.PropertyPath;
		Record.DisplayName = Entry.DisplayName;
		Record.bIsGASAttribute = Entry.bIsGASAttribute;
		Record.OriginalValueText = ExportValueAsText(Entry.TargetObject.Get(), LeafProp, ValuePtr, Entry.bIsGASAttribute);
		Record.CurrentValueText = Record.OriginalValueText;
		ChangeRecords.Add(Entry.UniqueKey, MoveTemp(Record));
	}
}

void FRuntimePropertyTunerModel::CommitChangeRecord(
	const FRuntimeTunerPropertyEntry& Entry,
	const FProperty* LeafProp,
	const void* ValuePtr)
{
	if (FRuntimeTunerChangeRecord* Record = ChangeRecords.Find(Entry.UniqueKey))
	{
		Record->CurrentValueText = ExportValueAsText(Entry.TargetObject.Get(), LeafProp, ValuePtr, Entry.bIsGASAttribute);
		if (Record->CurrentValueText == Record->OriginalValueText)
		{
			ChangeRecords.Remove(Entry.UniqueKey);
		}
	}
	NotifyObjectPropertyMutated(Entry.TargetObject.Get(), LeafProp);
}

void FRuntimePropertyTunerModel::NotifyObjectPropertyMutated(UObject* TargetObject, const FProperty* LeafProp)
{
	if (!IsValid(TargetObject))
	{
		return;
	}
	if (USceneComponent* SceneComp = Cast<USceneComponent>(TargetObject))
	{
		SceneComp->MarkRenderTransformDirty();
	}
#if WITH_EDITOR
	if (TargetObject->IsAsset())
	{
		TargetObject->MarkPackageDirty();
	}
#endif
}

bool FRuntimePropertyTunerModel::TryReadBool(const FRuntimeTunerPropertyEntry& Entry, bool& OutValue) const
{
	FProperty* LeafProp = nullptr;
	void* ValuePtr = nullptr;
	if (!ResolvePropertyAddress(Entry.TargetObject.Get(), Entry.PropertyNameChain, LeafProp, ValuePtr))
	{
		return false;
	}
	if (const FBoolProperty* BoolProp = CastField<FBoolProperty>(LeafProp))
	{
		OutValue = BoolProp->GetPropertyValue(ValuePtr);
		return true;
	}
	return false;
}

bool FRuntimePropertyTunerModel::TryWriteBool(const FRuntimeTunerPropertyEntry& Entry, bool NewValue)
{
	FProperty* LeafProp = nullptr;
	void* ValuePtr = nullptr;
	if (!ResolvePropertyAddress(Entry.TargetObject.Get(), Entry.PropertyNameChain, LeafProp, ValuePtr))
	{
		return false;
	}
	if (const FBoolProperty* BoolProp = CastField<FBoolProperty>(LeafProp))
	{
		CaptureOriginalSnapshotIfNeeded(Entry, LeafProp, ValuePtr);
		BoolProp->SetPropertyValue(ValuePtr, NewValue);
		CommitChangeRecord(Entry, LeafProp, ValuePtr);
		return true;
	}
	return false;
}

bool FRuntimePropertyTunerModel::TryReadGASAttributeValues(
	const FRuntimeTunerPropertyEntry& Entry,
	double& OutCurrentValue,
	double& OutBaseValue) const
{
	if (!Entry.bIsGASAttribute)
	{
		return false;
	}
	FProperty* LeafProp = nullptr;
	void* ValuePtr = nullptr;
	if (!ResolvePropertyAddress(Entry.TargetObject.Get(), Entry.PropertyNameChain, LeafProp, ValuePtr) ||
		!IsGASAttributeDataProperty(LeafProp))
	{
		return false;
	}

	const FGameplayAttributeData* AttrData = static_cast<const FGameplayAttributeData*>(ValuePtr);
	OutCurrentValue = static_cast<double>(AttrData->GetCurrentValue());
	OutBaseValue = static_cast<double>(AttrData->GetBaseValue());

	if (UAbilitySystemComponent* ASC = ResolveASCForAttributeObject(Entry.TargetObject.Get(), Entry.OwnerASC))
	{
		const FGameplayAttribute Attr(LeafProp);
		if (Attr.IsValid())
		{
			OutCurrentValue = static_cast<double>(ASC->GetNumericAttribute(Attr));
			OutBaseValue = static_cast<double>(ASC->GetNumericAttributeBase(Attr));
		}
	}
	return true;
}

bool FRuntimePropertyTunerModel::TryReadFloat(const FRuntimeTunerPropertyEntry& Entry, double& OutValue) const
{
	if (Entry.bIsGASAttribute)
	{
		double CurrentVal = 0.0;
		double BaseVal = 0.0;
		if (TryReadGASAttributeValues(Entry, CurrentVal, BaseVal))
		{
			OutValue = BaseVal;
			return true;
		}
		return false;
	}

	FProperty* LeafProp = nullptr;
	void* ValuePtr = nullptr;
	if (!ResolvePropertyAddress(Entry.TargetObject.Get(), Entry.PropertyNameChain, LeafProp, ValuePtr))
	{
		return false;
	}
	if (const FFloatProperty* FloatProp = CastField<FFloatProperty>(LeafProp))
	{
		OutValue = static_cast<double>(FloatProp->GetPropertyValue(ValuePtr));
		return true;
	}
	if (const FDoubleProperty* DoubleProp = CastField<FDoubleProperty>(LeafProp))
	{
		OutValue = DoubleProp->GetPropertyValue(ValuePtr);
		return true;
	}
	return false;
}

bool FRuntimePropertyTunerModel::TryWriteFloat(const FRuntimeTunerPropertyEntry& Entry, double NewValue)
{
	if (!FMath::IsFinite(NewValue))
	{
		return false;
	}
	if (Entry.bHasClampMin)
	{
		NewValue = FMath::Max(NewValue, Entry.ClampMin);
	}
	if (Entry.bHasClampMax)
	{
		NewValue = FMath::Min(NewValue, Entry.ClampMax);
	}

	FProperty* LeafProp = nullptr;
	void* ValuePtr = nullptr;
	if (!ResolvePropertyAddress(Entry.TargetObject.Get(), Entry.PropertyNameChain, LeafProp, ValuePtr))
	{
		return false;
	}

	if (Entry.bIsGASAttribute && IsGASAttributeDataProperty(LeafProp))
	{
		CaptureOriginalSnapshotIfNeeded(Entry, LeafProp, ValuePtr);
		const float FloatVal = static_cast<float>(NewValue);
		UAbilitySystemComponent* ASC = ResolveASCForAttributeObject(Entry.TargetObject.Get(), Entry.OwnerASC);
		const FGameplayAttribute Attr(LeafProp);
		if (ASC && Attr.IsValid())
		{
			// 走标准 GAS Base 修改管线，自动触发 PreAttributeBaseChange/PreAttributeChange/PostAttributeChange 与 HUD 广播
			ASC->SetNumericAttributeBase(Attr, FloatVal);
		}
		else
		{
			FGameplayAttributeData* AttrData = static_cast<FGameplayAttributeData*>(ValuePtr);
			AttrData->SetBaseValue(FloatVal);
			AttrData->SetCurrentValue(FloatVal);
		}
		CommitChangeRecord(Entry, LeafProp, ValuePtr);
		return true;
	}

	if (const FFloatProperty* FloatProp = CastField<FFloatProperty>(LeafProp))
	{
		CaptureOriginalSnapshotIfNeeded(Entry, LeafProp, ValuePtr);
		FloatProp->SetPropertyValue(ValuePtr, static_cast<float>(NewValue));
		CommitChangeRecord(Entry, LeafProp, ValuePtr);
		return true;
	}
	if (const FDoubleProperty* DoubleProp = CastField<FDoubleProperty>(LeafProp))
	{
		CaptureOriginalSnapshotIfNeeded(Entry, LeafProp, ValuePtr);
		DoubleProp->SetPropertyValue(ValuePtr, NewValue);
		CommitChangeRecord(Entry, LeafProp, ValuePtr);
		return true;
	}
	return false;
}

bool FRuntimePropertyTunerModel::ExecuteCombatQuickAction(
	AActor* TargetActor,
	ERuntimeTunerCombatQuickAction Action,
	FString& OutFeedbackMessage)
{
	OutFeedbackMessage.Reset();
	if (!IsValid(TargetActor))
	{
		OutFeedbackMessage = TEXT("目标角色已失效");
		return false;
	}

	UAbilitySystemComponent* ASC = nullptr;
	UEscapeAttributeSet* AttrSet = Cast<UEscapeAttributeSet>(FindAttributeSetForActor(TargetActor, ASC));
	if (!AttrSet)
	{
		OutFeedbackMessage = TEXT("未找到目标的 UEscapeAttributeSet");
		return false;
	}

	auto ApplyAttr = [ASC, AttrSet](const FGameplayAttribute& Attr, float TargetVal)
	{
		if (ASC && Attr.IsValid())
		{
			ASC->SetNumericAttributeBase(Attr, TargetVal);
		}
		else if (FGameplayAttributeData* Data = Attr.GetGameplayAttributeData(AttrSet))
		{
			Data->SetBaseValue(TargetVal);
			Data->SetCurrentValue(TargetVal);
		}
	};

	const FString ActorLabel = MakeObjectFriendlyName(TargetActor);
	const float MaxHP = FMath::Max(1.f, AttrSet->GetMaxHealth());
	const float MaxSta = FMath::Max(0.f, AttrSet->GetMaxStamina());
	const float MaxPos = FMath::Max(0.f, AttrSet->GetMaxPosture());

	switch (Action)
	{
	case ERuntimeTunerCombatQuickAction::RestoreAllVitals:
		ApplyAttr(UEscapeAttributeSet::GetHealthAttribute(), MaxHP);
		ApplyAttr(UEscapeAttributeSet::GetStaminaAttribute(), MaxSta);
		ApplyAttr(UEscapeAttributeSet::GetPostureAttribute(), MaxPos);
		OutFeedbackMessage = FString::Printf(TEXT("♥ %s 已回满生命/耐力/架势"), *ActorLabel);
		return true;

	case ERuntimeTunerCombatQuickAction::FillHealth:
		ApplyAttr(UEscapeAttributeSet::GetHealthAttribute(), MaxHP);
		OutFeedbackMessage = FString::Printf(TEXT("♥ %s 生命值已回满 (%.0f)"), *ActorLabel, MaxHP);
		return true;

	case ERuntimeTunerCombatQuickAction::FillStamina:
		ApplyAttr(UEscapeAttributeSet::GetStaminaAttribute(), MaxSta);
		OutFeedbackMessage = FString::Printf(TEXT("◆ %s 耐力已回满 (%.0f)"), *ActorLabel, MaxSta);
		return true;

	case ERuntimeTunerCombatQuickAction::BreakPosture:
		ApplyAttr(UEscapeAttributeSet::GetPostureAttribute(), 0.f);
		OutFeedbackMessage = FString::Printf(TEXT("⚡ %s 架势已归零（已进入可处决窗口）"), *ActorLabel);
		return true;

	case ERuntimeTunerCombatQuickAction::ResetPostureFull:
		ApplyAttr(UEscapeAttributeSet::GetPostureAttribute(), MaxPos);
		OutFeedbackMessage = FString::Printf(TEXT("↺ %s 架势已恢复满值 (%.0f)"), *ActorLabel, MaxPos);
		return true;

	case ERuntimeTunerCombatQuickAction::SetHalfHealth:
	{
		const float HalfHP = FMath::Max(1.f, FMath::RoundToFloat(MaxHP * 0.5f));
		ApplyAttr(UEscapeAttributeSet::GetHealthAttribute(), HalfHP);
		OutFeedbackMessage = FString::Printf(TEXT("½ %s 生命已设为半血 (%.0f / %.0f)"), *ActorLabel, HalfHP, MaxHP);
		return true;
	}

	case ERuntimeTunerCombatQuickAction::SetOneHealth:
		ApplyAttr(UEscapeAttributeSet::GetHealthAttribute(), 1.f);
		OutFeedbackMessage = FString::Printf(TEXT("☠ %s 生命已设为 1 HP（残血测试）"), *ActorLabel);
		return true;
	}

	return false;
}

bool FRuntimePropertyTunerModel::TryReadInt(const FRuntimeTunerPropertyEntry& Entry, int64& OutValue) const
{
	FProperty* LeafProp = nullptr;
	void* ValuePtr = nullptr;
	if (!ResolvePropertyAddress(Entry.TargetObject.Get(), Entry.PropertyNameChain, LeafProp, ValuePtr))
	{
		return false;
	}
	if (const FNumericProperty* NumProp = CastField<FNumericProperty>(LeafProp))
	{
		if (NumProp->IsInteger())
		{
			OutValue = NumProp->GetSignedIntPropertyValue(ValuePtr);
			return true;
		}
	}
	return false;
}

bool FRuntimePropertyTunerModel::TryWriteInt(const FRuntimeTunerPropertyEntry& Entry, int64 NewValue)
{
	if (Entry.bHasClampMin)
	{
		NewValue = FMath::Max(NewValue, static_cast<int64>(FMath::CeilToDouble(Entry.ClampMin)));
	}
	if (Entry.bHasClampMax)
	{
		NewValue = FMath::Min(NewValue, static_cast<int64>(FMath::FloorToDouble(Entry.ClampMax)));
	}

	FProperty* LeafProp = nullptr;
	void* ValuePtr = nullptr;
	if (!ResolvePropertyAddress(Entry.TargetObject.Get(), Entry.PropertyNameChain, LeafProp, ValuePtr))
	{
		return false;
	}
	if (const FNumericProperty* NumProp = CastField<FNumericProperty>(LeafProp))
	{
		if (NumProp->IsInteger())
		{
			CaptureOriginalSnapshotIfNeeded(Entry, LeafProp, ValuePtr);
			if (CastField<FUInt32Property>(LeafProp) || CastField<FUInt16Property>(LeafProp) || CastField<FByteProperty>(LeafProp))
			{
				NumProp->SetIntPropertyValue(ValuePtr, static_cast<uint64>(FMath::Max<int64>(0, NewValue)));
			}
			else
			{
				NumProp->SetIntPropertyValue(ValuePtr, NewValue);
			}
			CommitChangeRecord(Entry, LeafProp, ValuePtr);
			return true;
		}
	}
	return false;
}

bool FRuntimePropertyTunerModel::TryReadEnumValue(const FRuntimeTunerPropertyEntry& Entry, int64& OutValue) const
{
	FProperty* LeafProp = nullptr;
	void* ValuePtr = nullptr;
	if (!ResolvePropertyAddress(Entry.TargetObject.Get(), Entry.PropertyNameChain, LeafProp, ValuePtr))
	{
		return false;
	}
	if (const FEnumProperty* EnumProp = CastField<FEnumProperty>(LeafProp))
	{
		if (const FNumericProperty* Underlying = EnumProp->GetUnderlyingProperty())
		{
			OutValue = Underlying->GetSignedIntPropertyValue(ValuePtr);
			return true;
		}
	}
	else if (const FByteProperty* ByteProp = CastField<FByteProperty>(LeafProp))
	{
		if (ByteProp->Enum)
		{
			OutValue = static_cast<int64>(ByteProp->GetPropertyValue(ValuePtr));
			return true;
		}
	}
	return false;
}

bool FRuntimePropertyTunerModel::TryWriteEnumValue(const FRuntimeTunerPropertyEntry& Entry, int64 NewValue)
{
	FProperty* LeafProp = nullptr;
	void* ValuePtr = nullptr;
	if (!ResolvePropertyAddress(Entry.TargetObject.Get(), Entry.PropertyNameChain, LeafProp, ValuePtr))
	{
		return false;
	}
	if (const FEnumProperty* EnumProp = CastField<FEnumProperty>(LeafProp))
	{
		if (const FNumericProperty* Underlying = EnumProp->GetUnderlyingProperty())
		{
			CaptureOriginalSnapshotIfNeeded(Entry, LeafProp, ValuePtr);
			Underlying->SetIntPropertyValue(ValuePtr, NewValue);
			CommitChangeRecord(Entry, LeafProp, ValuePtr);
			return true;
		}
	}
	else if (const FByteProperty* ByteProp = CastField<FByteProperty>(LeafProp))
	{
		if (ByteProp->Enum)
		{
			CaptureOriginalSnapshotIfNeeded(Entry, LeafProp, ValuePtr);
			ByteProp->SetPropertyValue(ValuePtr, static_cast<uint8>(FMath::Clamp<int64>(NewValue, 0, 255)));
			CommitChangeRecord(Entry, LeafProp, ValuePtr);
			return true;
		}
	}
	return false;
}

TArray<TPair<int64, FString>> FRuntimePropertyTunerModel::GetEnumOptions(const FRuntimeTunerPropertyEntry& Entry) const
{
	TArray<TPair<int64, FString>> Options;
	const UEnum* Enum = Entry.EnumType.Get();
	if (!Enum)
	{
		return Options;
	}
	// NumEnums() - 1 排除自动生成的 _MAX 哨兵项
	const int32 Count = FMath::Max(0, Enum->NumEnums() - 1);
	for (int32 Index = 0; Index < Count; ++Index)
	{
#if WITH_METADATA
		if (Enum->HasMetaData(TEXT("Hidden"), Index))
		{
			continue;
		}
#endif
		const int64 Value = Enum->GetValueByIndex(Index);
		FString Label = Enum->GetDisplayNameTextByIndex(Index).ToString();
		if (Label.IsEmpty())
		{
			Label = Enum->GetNameStringByIndex(Index);
		}
		Options.Emplace(Value, MoveTemp(Label));
	}
	return Options;
}

bool FRuntimePropertyTunerModel::TryReadVector(const FRuntimeTunerPropertyEntry& Entry, FVector& OutValue) const
{
	FProperty* LeafProp = nullptr;
	void* ValuePtr = nullptr;
	if (!ResolvePropertyAddress(Entry.TargetObject.Get(), Entry.PropertyNameChain, LeafProp, ValuePtr))
	{
		return false;
	}
	if (const FStructProperty* StructProp = CastField<FStructProperty>(LeafProp);
		StructProp && StructProp->Struct == TBaseStructure<FVector>::Get())
	{
		OutValue = *static_cast<const FVector*>(ValuePtr);
		return true;
	}
	return false;
}

bool FRuntimePropertyTunerModel::TryWriteVector(const FRuntimeTunerPropertyEntry& Entry, const FVector& NewValue)
{
	if (NewValue.ContainsNaN())
	{
		return false;
	}
	FProperty* LeafProp = nullptr;
	void* ValuePtr = nullptr;
	if (!ResolvePropertyAddress(Entry.TargetObject.Get(), Entry.PropertyNameChain, LeafProp, ValuePtr))
	{
		return false;
	}
	if (const FStructProperty* StructProp = CastField<FStructProperty>(LeafProp);
		StructProp && StructProp->Struct == TBaseStructure<FVector>::Get())
	{
		CaptureOriginalSnapshotIfNeeded(Entry, LeafProp, ValuePtr);
		*static_cast<FVector*>(ValuePtr) = NewValue;
		CommitChangeRecord(Entry, LeafProp, ValuePtr);
		return true;
	}
	return false;
}

bool FRuntimePropertyTunerModel::TryReadRotator(const FRuntimeTunerPropertyEntry& Entry, FRotator& OutValue) const
{
	FProperty* LeafProp = nullptr;
	void* ValuePtr = nullptr;
	if (!ResolvePropertyAddress(Entry.TargetObject.Get(), Entry.PropertyNameChain, LeafProp, ValuePtr))
	{
		return false;
	}
	if (const FStructProperty* StructProp = CastField<FStructProperty>(LeafProp);
		StructProp && StructProp->Struct == TBaseStructure<FRotator>::Get())
	{
		OutValue = *static_cast<const FRotator*>(ValuePtr);
		return true;
	}
	return false;
}

bool FRuntimePropertyTunerModel::TryWriteRotator(const FRuntimeTunerPropertyEntry& Entry, const FRotator& NewValue)
{
	if (NewValue.ContainsNaN())
	{
		return false;
	}
	FProperty* LeafProp = nullptr;
	void* ValuePtr = nullptr;
	if (!ResolvePropertyAddress(Entry.TargetObject.Get(), Entry.PropertyNameChain, LeafProp, ValuePtr))
	{
		return false;
	}
	if (const FStructProperty* StructProp = CastField<FStructProperty>(LeafProp);
		StructProp && StructProp->Struct == TBaseStructure<FRotator>::Get())
	{
		CaptureOriginalSnapshotIfNeeded(Entry, LeafProp, ValuePtr);
		*static_cast<FRotator*>(ValuePtr) = NewValue;
		CommitChangeRecord(Entry, LeafProp, ValuePtr);
		return true;
	}
	return false;
}

bool FRuntimePropertyTunerModel::TryReadVector2D(const FRuntimeTunerPropertyEntry& Entry, FVector2D& OutValue) const
{
	FProperty* LeafProp = nullptr;
	void* ValuePtr = nullptr;
	if (!ResolvePropertyAddress(Entry.TargetObject.Get(), Entry.PropertyNameChain, LeafProp, ValuePtr))
	{
		return false;
	}
	if (const FStructProperty* StructProp = CastField<FStructProperty>(LeafProp);
		StructProp && StructProp->Struct == TBaseStructure<FVector2D>::Get())
	{
		OutValue = *static_cast<const FVector2D*>(ValuePtr);
		return true;
	}
	return false;
}

bool FRuntimePropertyTunerModel::TryWriteVector2D(const FRuntimeTunerPropertyEntry& Entry, const FVector2D& NewValue)
{
	if (NewValue.ContainsNaN())
	{
		return false;
	}
	FProperty* LeafProp = nullptr;
	void* ValuePtr = nullptr;
	if (!ResolvePropertyAddress(Entry.TargetObject.Get(), Entry.PropertyNameChain, LeafProp, ValuePtr))
	{
		return false;
	}
	if (const FStructProperty* StructProp = CastField<FStructProperty>(LeafProp);
		StructProp && StructProp->Struct == TBaseStructure<FVector2D>::Get())
	{
		CaptureOriginalSnapshotIfNeeded(Entry, LeafProp, ValuePtr);
		*static_cast<FVector2D*>(ValuePtr) = NewValue;
		CommitChangeRecord(Entry, LeafProp, ValuePtr);
		return true;
	}
	return false;
}

bool FRuntimePropertyTunerModel::TryReadLinearColor(const FRuntimeTunerPropertyEntry& Entry, FLinearColor& OutValue) const
{
	FProperty* LeafProp = nullptr;
	void* ValuePtr = nullptr;
	if (!ResolvePropertyAddress(Entry.TargetObject.Get(), Entry.PropertyNameChain, LeafProp, ValuePtr))
	{
		return false;
	}
	if (const FStructProperty* StructProp = CastField<FStructProperty>(LeafProp);
		StructProp && StructProp->Struct == TBaseStructure<FLinearColor>::Get())
	{
		OutValue = *static_cast<const FLinearColor*>(ValuePtr);
		return true;
	}
	return false;
}

bool FRuntimePropertyTunerModel::TryWriteLinearColor(const FRuntimeTunerPropertyEntry& Entry, const FLinearColor& NewValue)
{
	FProperty* LeafProp = nullptr;
	void* ValuePtr = nullptr;
	if (!ResolvePropertyAddress(Entry.TargetObject.Get(), Entry.PropertyNameChain, LeafProp, ValuePtr))
	{
		return false;
	}
	if (const FStructProperty* StructProp = CastField<FStructProperty>(LeafProp);
		StructProp && StructProp->Struct == TBaseStructure<FLinearColor>::Get())
	{
		CaptureOriginalSnapshotIfNeeded(Entry, LeafProp, ValuePtr);
		*static_cast<FLinearColor*>(ValuePtr) = NewValue;
		CommitChangeRecord(Entry, LeafProp, ValuePtr);
		return true;
	}
	return false;
}

bool FRuntimePropertyTunerModel::TryReadTextValue(const FRuntimeTunerPropertyEntry& Entry, FString& OutValue) const
{
	FProperty* LeafProp = nullptr;
	void* ValuePtr = nullptr;
	if (!ResolvePropertyAddress(Entry.TargetObject.Get(), Entry.PropertyNameChain, LeafProp, ValuePtr))
	{
		return false;
	}
	if (const FNameProperty* NameProp = CastField<FNameProperty>(LeafProp))
	{
		OutValue = NameProp->GetPropertyValue(ValuePtr).ToString();
		return true;
	}
	if (const FStrProperty* StrProp = CastField<FStrProperty>(LeafProp))
	{
		OutValue = StrProp->GetPropertyValue(ValuePtr);
		return true;
	}
	return false;
}

bool FRuntimePropertyTunerModel::TryWriteTextValue(const FRuntimeTunerPropertyEntry& Entry, const FString& NewValue)
{
	FProperty* LeafProp = nullptr;
	void* ValuePtr = nullptr;
	if (!ResolvePropertyAddress(Entry.TargetObject.Get(), Entry.PropertyNameChain, LeafProp, ValuePtr))
	{
		return false;
	}
	if (const FNameProperty* NameProp = CastField<FNameProperty>(LeafProp))
	{
		CaptureOriginalSnapshotIfNeeded(Entry, LeafProp, ValuePtr);
		NameProp->SetPropertyValue(ValuePtr, FName(*NewValue));
		CommitChangeRecord(Entry, LeafProp, ValuePtr);
		return true;
	}
	if (const FStrProperty* StrProp = CastField<FStrProperty>(LeafProp))
	{
		CaptureOriginalSnapshotIfNeeded(Entry, LeafProp, ValuePtr);
		StrProp->SetPropertyValue(ValuePtr, NewValue);
		CommitChangeRecord(Entry, LeafProp, ValuePtr);
		return true;
	}
	return false;
}

bool FRuntimePropertyTunerModel::IsModified(const FString& UniqueKey) const
{
	return ChangeRecords.Contains(UniqueKey);
}

bool FRuntimePropertyTunerModel::ResetProperty(const FRuntimeTunerPropertyEntry& Entry)
{
	const FRuntimeTunerChangeRecord* Record = ChangeRecords.Find(Entry.UniqueKey);
	if (!Record)
	{
		return false;
	}
	UObject* Obj = Record->TargetObject.Get();
	FProperty* LeafProp = nullptr;
	void* ValuePtr = nullptr;
	if (!ResolvePropertyAddress(Obj, Record->PropertyNameChain, LeafProp, ValuePtr))
	{
		ChangeRecords.Remove(Entry.UniqueKey);
		return false;
	}
	if (Record->bIsGASAttribute && IsGASAttributeDataProperty(LeafProp))
	{
		const float OrigVal = FCString::Atof(*Record->OriginalValueText);
		UAbilitySystemComponent* ASC = ResolveASCForAttributeObject(Obj, Record->OwnerASC);
		const FGameplayAttribute Attr(LeafProp);
		if (ASC && Attr.IsValid())
		{
			ASC->SetNumericAttributeBase(Attr, OrigVal);
		}
		else
		{
			FGameplayAttributeData* AttrData = static_cast<FGameplayAttributeData*>(ValuePtr);
			AttrData->SetBaseValue(OrigVal);
			AttrData->SetCurrentValue(OrigVal);
		}
	}
	else
	{
		LeafProp->ImportText_Direct(*Record->OriginalValueText, ValuePtr, Obj, PPF_None);
	}
	NotifyObjectPropertyMutated(Obj, LeafProp);
	ChangeRecords.Remove(Entry.UniqueKey);
	return true;
}

int32 FRuntimePropertyTunerModel::ResetAllModified()
{
	int32 Restored = 0;
	TArray<FString> Keys;
	ChangeRecords.GetKeys(Keys);
	for (const FString& Key : Keys)
	{
		const FRuntimeTunerChangeRecord* Record = ChangeRecords.Find(Key);
		if (!Record)
		{
			continue;
		}
		UObject* Obj = Record->TargetObject.Get();
		FProperty* LeafProp = nullptr;
		void* ValuePtr = nullptr;
		if (ResolvePropertyAddress(Obj, Record->PropertyNameChain, LeafProp, ValuePtr))
		{
			if (Record->bIsGASAttribute && IsGASAttributeDataProperty(LeafProp))
			{
				const float OrigVal = FCString::Atof(*Record->OriginalValueText);
				UAbilitySystemComponent* ASC = ResolveASCForAttributeObject(Obj, Record->OwnerASC);
				const FGameplayAttribute Attr(LeafProp);
				if (ASC && Attr.IsValid())
				{
					ASC->SetNumericAttributeBase(Attr, OrigVal);
				}
				else
				{
					FGameplayAttributeData* AttrData = static_cast<FGameplayAttributeData*>(ValuePtr);
					AttrData->SetBaseValue(OrigVal);
					AttrData->SetCurrentValue(OrigVal);
				}
			}
			else
			{
				LeafProp->ImportText_Direct(*Record->OriginalValueText, ValuePtr, Obj, PPF_None);
			}
			NotifyObjectPropertyMutated(Obj, LeafProp);
			++Restored;
		}
	}
	ChangeRecords.Empty();
	return Restored;
}

FString FRuntimePropertyTunerModel::FormatModifiedSummary() const
{
	if (ChangeRecords.IsEmpty())
	{
		return TEXT("当前尚无已修改的参数。");
	}
	TArray<FString> Lines;
	Lines.Add(FString::Printf(TEXT("=== 实时参数调优变更清单（共 %d 项）==="), ChangeRecords.Num()));
	for (const TPair<FString, FRuntimeTunerChangeRecord>& Pair : ChangeRecords)
	{
		const FRuntimeTunerChangeRecord& Rec = Pair.Value;
		Lines.Add(FString::Printf(TEXT("[%s] %s (%s): %s -> %s"),
			*Rec.ObjectDisplayName,
			*Rec.DisplayName,
			*Rec.PropertyPath,
			*Rec.OriginalValueText,
			*Rec.CurrentValueText));
	}
	return FString::Join(Lines, TEXT("\n"));
}

FRuntimeTunerArchetypeSyncResult FRuntimePropertyTunerModel::SyncModifiedToArchetypes() const
{
	FRuntimeTunerArchetypeSyncResult Result;
#if WITH_EDITOR
	TSet<FString> DirtyPackages;
	for (const TPair<FString, FRuntimeTunerChangeRecord>& Pair : ChangeRecords)
	{
		const FRuntimeTunerChangeRecord& Rec = Pair.Value;
		UObject* SrcObj = Rec.TargetObject.Get();
		FProperty* SrcProp = nullptr;
		void* SrcPtr = nullptr;
		if (!ResolvePropertyAddress(SrcObj, Rec.PropertyNameChain, SrcProp, SrcPtr))
		{
			++Result.SkippedCount;
			continue;
		}

		// 若编辑对象本身就是非临时/非 C++ 包内的资产或蓝图 CDO（如 DA_CombatCameraFeedback / BP_Shake_*），直接标脏
		UPackage* SrcPkg = SrcObj->GetOutermost();
		if (SrcPkg && !SrcPkg->HasAnyFlags(RF_Transient) && !SrcPkg->GetName().StartsWith(TEXT("/Script/")) &&
			(SrcObj->IsAsset() || SrcObj->HasAnyFlags(RF_ClassDefaultObject | RF_ArchetypeObject)))
		{
			SrcObj->Modify();
			SrcObj->MarkPackageDirty();
			DirtyPackages.Add(SrcPkg->GetName());
			++Result.SyncedPropertyCount;
			continue;
		}

		// 否则把运行时 PIE 实例上的值同步回它的蓝图模板/CDO（如 BP_Yuno:CameraBoom / BP_Yuno:AbilityAttributeSet）
		UObject* Archetype = SrcObj->GetArchetype();
		UPackage* ArchPkg = Archetype ? Archetype->GetOutermost() : nullptr;
		FProperty* DstProp = nullptr;
		void* DstPtr = nullptr;
		if (IsValid(Archetype) && Archetype != SrcObj &&
			Archetype->GetClass() == SrcObj->GetClass() &&
			Archetype->HasAnyFlags(RF_ArchetypeObject | RF_ClassDefaultObject) &&
			ArchPkg && !ArchPkg->HasAnyFlags(RF_Transient) && !ArchPkg->GetName().StartsWith(TEXT("/Script/")) &&
			ResolvePropertyAddress(Archetype, Rec.PropertyNameChain, DstProp, DstPtr) &&
			DstProp == SrcProp)
		{
			Archetype->Modify();
			if (Rec.bIsGASAttribute && IsGASAttributeDataProperty(SrcProp))
			{
				const float BaseVal = static_cast<const FGameplayAttributeData*>(SrcPtr)->GetBaseValue();
				FGameplayAttributeData* DstAttr = static_cast<FGameplayAttributeData*>(DstPtr);
				DstAttr->SetBaseValue(BaseVal);
				DstAttr->SetCurrentValue(BaseVal);
			}
			else
			{
				DstProp->CopyCompleteValue(DstPtr, SrcPtr);
			}
			Archetype->MarkPackageDirty();
			DirtyPackages.Add(ArchPkg->GetName());
			++Result.SyncedPropertyCount;
		}
		else
		{
			++Result.SkippedCount;
		}
	}
	Result.DirtyPackageNames = DirtyPackages.Array();
	Result.DirtyPackageNames.Sort();
#else
	Result.SkippedCount = ChangeRecords.Num();
#endif
	return Result;
}

bool FRuntimePropertyTunerModel::MatchesSearchFilter(const FRuntimeTunerPropertyEntry& Entry, const FString& SearchText)
{
	const FString Trimmed = SearchText.TrimStartAndEnd();
	if (Trimmed.IsEmpty())
	{
		return true;
	}
	return Entry.DisplayName.Contains(Trimmed, ESearchCase::IgnoreCase) ||
		Entry.PropertyPath.Contains(Trimmed, ESearchCase::IgnoreCase) ||
		Entry.Category.Contains(Trimmed, ESearchCase::IgnoreCase) ||
		Entry.ObjectDisplayName.Contains(Trimmed, ESearchCase::IgnoreCase) ||
		GetTierDisplayName(Entry.Tier).Contains(Trimmed, ESearchCase::IgnoreCase);
}
