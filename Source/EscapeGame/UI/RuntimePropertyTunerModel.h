// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

class AActor;
class APlayerController;
class UAbilitySystemComponent;
class UCombatCameraFeedbackComponent;
class UObject;
class UStruct;
class FProperty;
class UEnum;

/** 悬浮调参面板支持自动生成的属性编辑控件类型。 */
enum class ERuntimeTunerValueKind : uint8
{
	Bool,
	Float,
	Int,
	Enum,
	Vector,
	Rotator,
	Vector2D,
	LinearColor,
	Name,
	String,
	ObjectLink
};

/** 参数所属层级：彻底分离“核心自研”、“GAS 战斗数值”与“UE 引擎基座”，杜绝混排。 */
enum class ERuntimeTunerPropertyTier : uint8
{
	/** 项目自研 C++ (/Script/EscapeGame) 与蓝图 (/Game/) 暴露参数：永远置顶、默认展开。 */
	ProjectCustom = 0,
	/** 玩家与敌人/Boss 的 GAS 战斗属性（FGameplayAttributeData）：实时同步 HUD 与实战结算。 */
	CombatStats = 1,
	/** 官方基座组件的精选常用手感参数（SpringArm / Camera / CharacterMovement / CameraManager 等）。 */
	EngineCore = 2,
	/** 其余冷门引擎参数、底层父类属性及 [Legacy] 字段：仅开启「完整引擎参数」时可见。 */
	EngineExtended = 3
};

/** 面向玩家/敌人/Boss 的 GAS 战斗数值快捷测试动作。 */
enum class ERuntimeTunerCombatQuickAction : uint8
{
	RestoreAllVitals,
	FillHealth,
	FillStamina,
	BreakPosture,
	ResetPostureFull,
	SetHalfHealth,
	SetOneHealth
};

/** 单个可编辑反射属性的元信息与安全寻址路径（不持有裸内存指针，规避 GC 与重载悬垂）。 */
struct ESCAPEGAME_API FRuntimeTunerPropertyEntry
{
	/** 目标运行时对象（组件、Actor、AttributeSet、DataAsset 或蓝图 CDO）。 */
	TWeakObjectPtr<UObject> TargetObject;

	/** 对象可读名称（用于聚合视图分组与变更日志）。 */
	FString ObjectDisplayName;

	/** 对象类型短名（如 EscapeSpringArmComponent / EscapeAttributeSet / BP_Yuno）。 */
	FString ObjectClassName;

	/** 从 TargetObject 根类出发的属性名链；深度 1 为顶层属性，>1 为嵌套 USTRUCT 子属性。 */
	TArray<FName> PropertyNameChain;

	/** 点分隔的属性路径（如 HeavyHit.Scale / Health），用于展示与快照键。 */
	FString PropertyPath;

	/** 全局唯一键（对象路径 + 属性路径），用于跟踪原始值与修改状态。 */
	FString UniqueKey;

	/** 编辑器中文 DisplayName（非编辑器构建回退属性名）。 */
	FString DisplayName;

	/** 属性所属分组（如 Camera|Combat Lock、核心生存 · 生命）。 */
	FString Category;

	/** 鼠标悬停提示（编辑器注释或回退路径说明）。 */
	FString Tooltip;

	/** 对应的值与控件类型。 */
	ERuntimeTunerValueKind Kind = ERuntimeTunerValueKind::Float;

	/** 所属层级（自研 / GAS 战斗数值 / 引擎核心 / 引擎进阶）。 */
	ERuntimeTunerPropertyTier Tier = ERuntimeTunerPropertyTier::ProjectCustom;

	/** 同一层级与分组内的稳定排序权重（越小越靠前）。 */
	int32 SortOrder = 1000;

	/** 是否通过 GAS FGameplayAttributeData 适配读写（同步触发 Pre/PostAttributeChange 与 HUD 广播）。 */
	bool bIsGASAttribute = false;

	/** GAS 属性所属的 AbilitySystemComponent 弱引用（存在时优先走 SetNumericAttributeBase）。 */
	TWeakObjectPtr<UAbilitySystemComponent> OwnerASC;

	/** 若为 Enum 类型，缓存对应 UEnum 用于生成选项列表。 */
	TWeakObjectPtr<UEnum> EnumType;

	/** 数值上下限与推荐滑块步长。 */
	bool bHasClampMin = false;
	bool bHasClampMax = false;
	double ClampMin = 0.0;
	double ClampMax = 0.0;

	bool bHasUIMin = false;
	bool bHasUIMax = false;
	double UIMin = 0.0;
	double UIMax = 0.0;

	double RecommendedDelta = 0.1;

	/** 若为 ObjectLink 类型，指示可跳转检视的目标对象（资产实例或蓝图类 CDO）。 */
	TWeakObjectPtr<UObject> LinkedInspectObject;
	FString LinkedAssetTag;
	FString LinkedObjectLabel;
};

/** 聚合视图中单个对象的采集子项，可按分组关键词裁剪只看相关属性。 */
struct ESCAPEGAME_API FRuntimeTunerObjectSource
{
	TWeakObjectPtr<UObject> Object;
	FString DisplayName;
	/** 非空时仅保留 Category 包含任一关键词的属性（用于“摄像机全集”中精简 Controller/敌人属性）。 */
	TArray<FString> CategoryFilterKeywords;
	/** 若该来源归属某战斗角色（用于 GAS 数值区渲染一键满血/破架势/残血测试条），记录该角色弱引用。 */
	TWeakObjectPtr<AActor> CombatActor;
};

/** 左侧导航栏中的一个可检视目标（可以是单对象，也可以是聚合预设视图）。 */
struct ESCAPEGAME_API FRuntimeTunerTargetEntry
{
	/** 唯一标识，用于刷新对象列表后保持当前选中项。 */
	FString TargetId;

	/** 侧边栏一级分类（快捷工作台 / 角色与战斗数值 / 控制器与镜头 / 玩家组件 / 关联配置资产）。 */
	FString GroupName;

	/** 侧边栏展示标题。 */
	FString DisplayName;

	/** 副标题/类型摘要（如 EscapeSpringArmComponent）。 */
	FString Subtitle;

	/** 徽标文字（如 ★ / ♥ / BOSS / 锁 / DA / BP）。 */
	FString BadgeText;

	/** 聚合或单对象来源列表。 */
	TArray<FRuntimeTunerObjectSource> Sources;

	/** 是否是预设聚合视图。 */
	bool bIsPreset = false;

	/** 当前目标包含的可执行 GAS 快捷测试的战斗角色（去重有序：玩家、锁定目标或特定敌人/Boss）。 */
	TArray<TWeakObjectPtr<AActor>> CombatQuickActionActors;
};

/** 单项已修改属性的原始值与当前值快照，用于还原、导出与同步 CDO。 */
struct ESCAPEGAME_API FRuntimeTunerChangeRecord
{
	TWeakObjectPtr<UObject> TargetObject;
	TWeakObjectPtr<UAbilitySystemComponent> OwnerASC;
	TArray<FName> PropertyNameChain;
	FString ObjectDisplayName;
	FString PropertyPath;
	FString DisplayName;
	FString OriginalValueText;
	FString CurrentValueText;
	bool bIsGASAttribute = false;
};

/** 同步回资产/CDO 后的汇总结果。 */
struct ESCAPEGAME_API FRuntimeTunerArchetypeSyncResult
{
	int32 SyncedPropertyCount = 0;
	int32 SkippedCount = 0;
	TArray<FString> DirtyPackageNames;
};

/**
 * 通用运行时反射属性调优后端（无 Slate 依赖，支持无头自动化测试与双目标编译）。
 * 自动发现玩家、控制器、相机管理器、组件、GAS 战斗属性集、DataAsset、震动 CDO 与场景敌人/Boss，
 * 并严格按「项目自研 → GAS 战斗数值 → 引擎基座核心 → 引擎基座进阶」分层排序。
 */
class ESCAPEGAME_API FRuntimePropertyTunerModel
{
public:
	/** 扫描当前本地玩家关联的全部可调对象，生成分好组的侧边栏目录。 */
	TArray<FRuntimeTunerTargetEntry> CollectTargets(APlayerController* PlayerController) const;

	/**
	 * 按目标配置反射提取所有可编辑属性，并按严格分层与稳定权重排序。
	 * @param bIncludeAllEngineProperties false（默认）仅保留项目自研 + GAS 战斗数值 + 官方基座精选核心项；true 展开全部引擎进阶与继承属性。
	 */
	TArray<FRuntimeTunerPropertyEntry> CollectProperties(
		const FRuntimeTunerTargetEntry& Target,
		bool bIncludeAllEngineProperties) const;

	/** 从任意单个 UObject 构造临时目标（用于点击 ObjectLink 跳转检视）。 */
	FRuntimeTunerTargetEntry MakeSingleObjectTarget(
		UObject* Object,
		const FString& GroupName = TEXT("检视对象"),
		const FString& BadgeText = TEXT("OBJ")) const;

	/** 寻找当前玩家身上的战斗镜头反馈组件，供面板提供震动试播快捷栏。 */
	UCombatCameraFeedbackComponent* FindCameraFeedbackComponent(APlayerController* PlayerController) const;

	/** 解析角色持有的 GAS 属性集（优先走 ASC 已注册集合，回退角色直挂指针，兼容未 BeginPlay 测试对象）。 */
	static UObject* FindAttributeSetForActor(AActor* Actor, UAbilitySystemComponent*& OutASC);

	/** 按属性名链安全解析叶属性与内存地址；对象失效或属性缺失时返回 false。 */
	static bool ResolvePropertyAddress(
		UObject* Object,
		const TArray<FName>& PropertyNameChain,
		FProperty*& OutLeafProperty,
		void*& OutValuePtr);

	/** 类型安全的属性读写接口（写入前自动记录原始值快照；GAS 属性自动走 ASC 实时生效）。 */
	bool TryReadBool(const FRuntimeTunerPropertyEntry& Entry, bool& OutValue) const;
	bool TryWriteBool(const FRuntimeTunerPropertyEntry& Entry, bool NewValue);

	bool TryReadFloat(const FRuntimeTunerPropertyEntry& Entry, double& OutValue) const;
	bool TryWriteFloat(const FRuntimeTunerPropertyEntry& Entry, double NewValue);

	/** 读取 GAS 属性的实时 CurrentValue 与 BaseValue（供 UI 提示 Buff/装备加成差异）。 */
	bool TryReadGASAttributeValues(const FRuntimeTunerPropertyEntry& Entry, double& OutCurrentValue, double& OutBaseValue) const;

	/** 对指定玩家或敌人/Boss 执行一键战斗数值测试动作（回满血耐、一键破架势、半血转阶段、1HP 残血等）。 */
	bool ExecuteCombatQuickAction(AActor* TargetActor, ERuntimeTunerCombatQuickAction Action, FString& OutFeedbackMessage);

	bool TryReadInt(const FRuntimeTunerPropertyEntry& Entry, int64& OutValue) const;
	bool TryWriteInt(const FRuntimeTunerPropertyEntry& Entry, int64 NewValue);

	bool TryReadEnumValue(const FRuntimeTunerPropertyEntry& Entry, int64& OutValue) const;
	bool TryWriteEnumValue(const FRuntimeTunerPropertyEntry& Entry, int64 NewValue);
	TArray<TPair<int64, FString>> GetEnumOptions(const FRuntimeTunerPropertyEntry& Entry) const;

	bool TryReadVector(const FRuntimeTunerPropertyEntry& Entry, FVector& OutValue) const;
	bool TryWriteVector(const FRuntimeTunerPropertyEntry& Entry, const FVector& NewValue);

	bool TryReadRotator(const FRuntimeTunerPropertyEntry& Entry, FRotator& OutValue) const;
	bool TryWriteRotator(const FRuntimeTunerPropertyEntry& Entry, const FRotator& NewValue);

	bool TryReadVector2D(const FRuntimeTunerPropertyEntry& Entry, FVector2D& OutValue) const;
	bool TryWriteVector2D(const FRuntimeTunerPropertyEntry& Entry, const FVector2D& NewValue);

	bool TryReadLinearColor(const FRuntimeTunerPropertyEntry& Entry, FLinearColor& OutValue) const;
	bool TryWriteLinearColor(const FRuntimeTunerPropertyEntry& Entry, const FLinearColor& NewValue);

	bool TryReadTextValue(const FRuntimeTunerPropertyEntry& Entry, FString& OutValue) const;
	bool TryWriteTextValue(const FRuntimeTunerPropertyEntry& Entry, const FString& NewValue);

	/** 修改跟踪、单项/全量还原与差异导出。 */
	bool IsModified(const FString& UniqueKey) const;
	int32 GetModifiedCount() const { return ChangeRecords.Num(); }
	bool ResetProperty(const FRuntimeTunerPropertyEntry& Entry);
	int32 ResetAllModified();
	FString FormatModifiedSummary() const;

	/** 仅在编辑器中将运行时改动的数值写回对应蓝图模板/CDO 或 DataAsset，并标脏包等待用户保存。 */
	FRuntimeTunerArchetypeSyncResult SyncModifiedToArchetypes() const;

	/** 判断属性是否满足搜索词（匹配中文名、英文路径、分组、对象名）。 */
	static bool MatchesSearchFilter(const FRuntimeTunerPropertyEntry& Entry, const FString& SearchText);

	/** 返回层级的可读中文短名。 */
	static FString GetTierDisplayName(ERuntimeTunerPropertyTier Tier);

	/** 返回对象的可读友好名（供 UI 快捷条展示角色名称）。 */
	static FString GetFriendlyObjectLabel(const UObject* Object);

private:
	/** 递归扫描结构体/类上的所有 CPF_Edit 字段与 GAS 属性集字段。 */
	void AppendStructProperties(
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
		TArray<FRuntimeTunerPropertyEntry>& OutEntries) const;

	/** 判定顶层属性所属层级与排序权重，以及默认精简模式下是否跳过。 */
	static bool ClassifyTopLevelProperty(
		const UObject* TargetObject,
		const FProperty* Property,
		bool bIncludeAllEngineProperties,
		ERuntimeTunerPropertyTier& OutTier,
		int32& OutSortOrder);

	/** 专门解析 GAS FGameplayAttributeData 属性并填充中文名称、分组、范围与排序权重。 */
	static bool TryBuildGASAttributeEntry(
		UObject* TargetObject,
		const FString& ObjectDisplayName,
		const FString& ObjectClassName,
		const FStructProperty* StructProp,
		const TArray<FName>& Chain,
		const FString& PropPath,
		const void* ValuePtr,
		FRuntimeTunerPropertyEntry& OutEntry);

	/** 为 GAS 属性解析对应的 AbilitySystemComponent。 */
	static UAbilitySystemComponent* ResolveASCForAttributeObject(UObject* TargetObject, const TWeakObjectPtr<UAbilitySystemComponent>& CachedASC);

	/** 读取属性可读文本值（用于原始快照与修改对比）。 */
	static FString ExportValueAsText(UObject* TargetObject, const FProperty* LeafProp, const void* ValuePtr, bool bIsGASAttribute);

	/** 写入前记录原值，写入后刷新或清理差异记录并通知组件状态刷新。 */
	void CaptureOriginalSnapshotIfNeeded(const FRuntimeTunerPropertyEntry& Entry, const FProperty* LeafProp, const void* ValuePtr);
	void CommitChangeRecord(const FRuntimeTunerPropertyEntry& Entry, const FProperty* LeafProp, const void* ValuePtr);
	static void NotifyObjectPropertyMutated(UObject* TargetObject, const FProperty* LeafProp);

	/** 已改动参数记录表，Key 为 FRuntimeTunerPropertyEntry::UniqueKey。 */
	TMap<FString, FRuntimeTunerChangeRecord> ChangeRecords;
};
