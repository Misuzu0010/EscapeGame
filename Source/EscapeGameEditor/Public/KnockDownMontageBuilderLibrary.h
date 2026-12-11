#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "KnockDownMontageBuilderLibrary.generated.h"

class UAnimMontage;
class UAnimSequenceBase;

/**
 * 倒地整合蒙太奇（Start / Loop / End 三段 Section）构建与角色蓝图装配工具库。
 * 用于将独立的 Start / Loop / End 动画序列合并到单一 UAnimMontage（Start→Loop 自动衔接、Loop 自循环、End 自然混出），
 * 消除多 Montage 切段期间的 AutoBlendOut 闪回 Idle 问题。
 */
UCLASS()
class ESCAPEGAMEEDITOR_API UKnockDownMontageBuilderLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	/**
	 * 将三段动画序列装配进目标 AnimMontage 的指定 Slot（NAME_None 默认使用 DefaultSlot），
	 * 并建立 Start→Loop→Loop、End→None 三个 Section。可直接用于瞬态测试资产或持久化资产；返回是否成功配置。
	 */
	UFUNCTION(BlueprintCallable, Category = "EscapeGame|Animation|Editor")
	static bool ConfigureUnifiedKnockDownMontage(
		UAnimMontage* Montage,
		UAnimSequenceBase* StartSequence,
		UAnimSequenceBase* LoopSequence,
		UAnimSequenceBase* EndSequence,
		FName SlotName = NAME_None,
		float BlendInTime = 0.20f,
		float BlendOutTime = 0.25f,
		bool bMarkDirty = true);

	/**
	 * 创建或更新持久化三段整合倒地蒙太奇资产（不修改源动画序列及旧独立 Montage）。
	 */
	UFUNCTION(BlueprintCallable, Category = "EscapeGame|Animation|Editor")
	static UAnimMontage* CreateOrUpdateUnifiedKnockDownMontage(
		const FString& PackagePath,
		const FString& AssetName,
		const FString& StartSequencePath,
		const FString& LoopSequencePath,
		const FString& EndSequencePath,
		const FString& PreviewMeshPath,
		float BlendInTime = 0.20f,
		float BlendOutTime = 0.25f,
		bool bSaveAsset = true);

	/**
	 * 一键创建/更新尤诺整合倒地蒙太奇 `/Game/ThirdPerson/AnimationAsset/Montages/Knock_Down/AM_KnockDown`，
	 * 并自动装配至 `/Game/ThirdPerson/Blueprints/BP_Yuno` 绑定的 `ReactionProfile`（`DA_Reaction_Yuno->KnockDownMontage`）并落盘保存。
	 */
	UFUNCTION(BlueprintCallable, Category = "EscapeGame|Animation|Editor")
	static bool BuildAndWireYunoKnockDownMontage(bool bSaveAssets = true);

	/**
	 * 按时间升序重排目标 AnimMontage 的 CompositeSections（修复逆序 Section 导致 UE 区间错判死循环），并刷新缓存与落盘保存。
	 */
	UFUNCTION(BlueprintCallable, Category = "EscapeGame|Animation|Editor")
	static bool SortMontageSectionsAndSave(UAnimMontage* Montage, bool bSaveAsset = true);

	/**
	 * 设置目标 AnimMontage 的 bEnableAutoBlendOut 标志并可选落盘保存（如关闭倒地死亡蒙太奇自动融回站姿）。
	 */
	UFUNCTION(BlueprintCallable, Category = "EscapeGame|Animation|Editor")
	static bool SetMontageAutoBlendOutAndSave(UAnimMontage* Montage, bool bAutoBlendOut, bool bSaveAsset = true);
};
