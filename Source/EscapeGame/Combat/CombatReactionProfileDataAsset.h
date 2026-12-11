#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "Combat/CombatReactionTypes.h"
#include "CombatReactionProfileDataAsset.generated.h"

class UAnimMontage;

/**
 * 角色受击/破势/弹反后摇/倒地/死亡配置数据资产。
 * 替代旧 UStateMachineComponent 上分散序列化的 29 项蒙太奇与韧性阈值配置，
 * 使玩家、普通敌人与 Boss 可共享同一套 GAS 被动反应 Ability，仅按角色切换数据资产。
 */
UCLASS(BlueprintType)
class ESCAPEGAME_API UCombatReactionProfileDataAsset : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	// ==========================================
	// 1. 架势阈值与破势/倒地重臂配置
	// ==========================================

	/** 是否对该角色启用架势阈值与 Hit Break / KnockDown 规则；启用时 HitBreakThreshold 需为正数。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|Hit Reaction", meta = (DisplayName = "启用架势受击反应"))
	bool bPostureReactionEnabled = false;

	/** 该角色首次跌破此架势值时触发 Hit Break（要求 PreviousPosture >= Threshold && CurrentPosture < Threshold）。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|Hit Reaction", meta = (ClampMin = "0.0", DisplayName = "破势触发阈值"))
	float HitBreakThreshold = 0.f;

	/** KnockDown 触发后，架势必须严格高于此值才会重新获得倒地资格。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|Knock Down", meta = (ClampMin = "0.0", DisplayName = "倒地资格恢复阈值"))
	float KnockDownRearmThreshold = 30.f;

	// ==========================================
	// 2. 受击 / 破势 / 被弹反后摇配置
	// ==========================================

	/** 该角色 Hit Break 反应使用的 Montage。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|Hit Reaction", meta = (DisplayName = "破势反应蒙太奇"))
	TObjectPtr<UAnimMontage> HitBreakMontage = nullptr;

	/** 被弹反时播放的单段后摇蒙太奇；未配置的角色沿用普通架势受击规则。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|Block", meta = (DisplayName = "被弹反后摇蒙太奇"))
	TObjectPtr<UAnimMontage> BlockHitBreakMontage = nullptr;

	/** 被弹反后禁止行动的秒数。0 表示跟随蒙太奇实际时长；正数覆盖控制时长，不改变播放速度。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|Block", meta = (ClampMin = "0.0", Units = "s", DisplayName = "被弹反后摇时长"))
	float BlockRecoveryDuration = 0.f;

	/** 该角色普通 Hit 的方向 Montage 配置。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|Hit Reaction", meta = (DisplayName = "普通受击方向蒙太奇"))
	FHitReactionMontageSet NormalHitMontages;

	/** 该角色 Large Hit 的方向 Montage 配置。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|Hit Reaction", meta = (DisplayName = "大型受击方向蒙太奇"))
	FHitReactionMontageSet LargeHitMontages;

	/** 普通 Hit 的控制时长，可按角色覆盖。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|Hit Reaction", meta = (ClampMin = "0.01", Units = "s", DisplayName = "普通受击硬直时长"))
	float HitReactionDuration = 0.2f;

	/** Hit Break 的控制时长，可按角色覆盖；0 表示自动跟随破势蒙太奇完整时长（含 RateScale 与起身恢复段）。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|Hit Reaction", meta = (ClampMin = "0.0", Units = "s", DisplayName = "破势硬直时长"))
	float HitBreakDuration = 0.5f;

	// ==========================================
	// 3. 空中大型受击三段链配置
	// ==========================================

	/** 空中 Large Hit 开始阶段的 Montage。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|Hit Reaction|Air", meta = (DisplayName = "空中大型受击起始动画"))
	TObjectPtr<UAnimMontage> AirLargeHitToAirMontage = nullptr;

	/** 空中 Large Hit 落地前循环播放的 Montage。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|Hit Reaction|Air", meta = (DisplayName = "空中大型受击循环动画"))
	TObjectPtr<UAnimMontage> AirLargeHitFloorLoopMontage = nullptr;

	/** 空中 Large Hit 接触可行走地面后的 Montage。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|Hit Reaction|Air", meta = (DisplayName = "空中大型受击落地动画"))
	TObjectPtr<UAnimMontage> AirLargeHitFloorEndMontage = nullptr;

	// ==========================================
	// 4. 倒地（统一三段 Section 与旧三段回退）配置
	// ==========================================

	/** 倒地整合蒙太奇（推荐）：同一 Montage 内包含 Start / Loop / End 三个 Section，消除切段闪回 Idle。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|Knock Down", meta = (DisplayName = "倒地整合蒙太奇（Start/Loop/End）"))
	TObjectPtr<UAnimMontage> KnockDownMontage = nullptr;

	/** 倒地整合蒙太奇的 Start Section 名称。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|Knock Down", meta = (DisplayName = "倒地起始 Section 名"))
	FName KnockDownStartSectionName = FName(TEXT("Start"));

	/** 倒地整合蒙太奇的 Loop Section 名称。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|Knock Down", meta = (DisplayName = "倒地循环 Section 名"))
	FName KnockDownLoopSectionName = FName(TEXT("Loop"));

	/** 倒地整合蒙太奇的 End Section 名称。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|Knock Down", meta = (DisplayName = "倒地结束 Section 名"))
	FName KnockDownEndSectionName = FName(TEXT("End"));

	/** 整合蒙太奇由 Loop 转 End 时，true 使用 Montage_SetNextSection 等当前周期播完无缝衔接 End；false 立即跳转。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|Knock Down", meta = (DisplayName = "倒地播完当前循环周期再起身"))
	bool bWaitLoopCycleBeforeKnockDownEnd = true;

	/** Knock Down Start 阶段使用的旧独立 Montage（未配置 KnockDownMontage 时回退）。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|Knock Down", meta = (DisplayName = "倒地起始蒙太奇（旧回退）"))
	TObjectPtr<UAnimMontage> KnockDownStartMontage = nullptr;

	/** Knock Down Loop 阶段使用的旧独立 Montage（未配置 KnockDownMontage 时回退）。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|Knock Down", meta = (DisplayName = "倒地循环蒙太奇（旧回退）"))
	TObjectPtr<UAnimMontage> KnockDownLoopMontage = nullptr;

	/** Knock Down End 阶段使用的旧独立 Montage（未配置 KnockDownMontage 时回退）。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|Knock Down", meta = (DisplayName = "倒地结束蒙太奇（旧回退）"))
	TObjectPtr<UAnimMontage> KnockDownEndMontage = nullptr;

	/** Knock Down Loop 的最短持续时间，实际值不会低于 2 秒。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|Knock Down", meta = (ClampMin = "2.0", Units = "s", DisplayName = "倒地循环最短时长"))
	float KnockDownLoopMinimumDuration = 2.f;

	/** 倒地起身恢复正常状态时是否自动回复架势（清除 State.Status.Executable 并重臂下一轮破势/倒地）。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|Knock Down", meta = (DisplayName = "倒地起身恢复架势"))
	bool bRestorePostureOnKnockDownRecover = true;

	/** 倒地起身自动恢复到的最大架势比例（1.0 表示回满架势）。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|Knock Down", meta = (ClampMin = "0.0", ClampMax = "1.0", DisplayName = "倒地起身恢复架势比例"))
	float KnockDownRecoverPostureRatio = 1.0f;

	// ==========================================
	// 5. 站立与倒地死亡蒙太奇配置
	// ==========================================

	/** 角色站立时被普通攻击致死播放的死亡 Montage。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|Hit Reaction|Death", meta = (DisplayName = "普通攻击致死动画"))
	TObjectPtr<UAnimMontage> NormalHitDeathMontage = nullptr;

	/** 角色站立时被 Large 攻击致死播放的死亡 Montage。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|Hit Reaction|Death", meta = (DisplayName = "大型攻击致死动画"))
	TObjectPtr<UAnimMontage> LargeHitDeathMontage = nullptr;

	/** Knock Down Death_B 变体 Montage。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|Knock Down|Death", meta = (DisplayName = "倒地仰面死亡蒙太奇"))
	TObjectPtr<UAnimMontage> KnockDownDeathBMontage = nullptr;

	/** Knock Down Death_F 变体 Montage。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|Knock Down|Death", meta = (DisplayName = "倒地俯面死亡蒙太奇"))
	TObjectPtr<UAnimMontage> KnockDownDeathFMontage = nullptr;

	/** 按致死受击方向选择 Death_B/F 的映射；左右方向应按角色资产设置。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|Knock Down|Death", meta = (DisplayName = "倒地死亡方向映射"))
	FKnockDownDeathDirectionMapping KnockDownDeathDirectionMapping;

	// ==========================================
	// 5.5 受处决配置（按目标骨架与体型独立配置）
	// ==========================================

	/** 该角色被玩家处决时播放的受处决 Montage（必须与自身骨架兼容；为空时回退玩家处决能力默认值）。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|Execution", meta = (DisplayName = "受处决蒙太奇"))
	TObjectPtr<UAnimMontage> ExecutionVictimMontage = nullptr;

	/** 该角色被处决时双方胶囊中心的水平对位间距覆盖（0 表示自动取玩家默认值与双方胶囊半径之和+安全余量中的较大值）。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|Execution", meta = (ClampMin = "0.0", Units = "cm", DisplayName = "受处决对位间距覆盖"))
	float ExecutionAlignmentDistanceOverride = 0.f;

	// ==========================================
	// 6. 纯查询与蒙太奇解析辅助
	// ==========================================

	/** 查询是否已配置有效的单 Montage 三段式倒地资产（含 Start / Loop / End 三个有效 Section）。 */
	UFUNCTION(BlueprintPure, Category = "Combat|Knock Down")
	bool HasValidUnifiedKnockDownMontage() const;

	/** 查询是否完整配置了空中三段大型受击蒙太奇链。 */
	UFUNCTION(BlueprintPure, Category = "Combat|Hit Reaction|Air")
	bool HasValidAirLargeHitChain() const;

	/** 根据受击分档与四向方位解析受击蒙太奇。 */
	UAnimMontage* ResolveDirectionalHitMontage(ECombatHitSize HitSize, EDamageReactionDirection Direction) const;

	/** 根据致死受击分档解析站立死亡蒙太奇（Large 缺失时回退 Normal）。 */
	UAnimMontage* ResolveStandingDeathMontage(ECombatHitSize HitSize) const;

	/** 根据致死受击方位与方向映射表解析倒地死亡蒙太奇。 */
	UAnimMontage* ResolveKnockDownDeathMontage(EDamageReactionDirection Direction) const;

	/** 根据攻击来源相对角色朝向计算四向受击方位（±45°正面、≥135°背面、其余左右）。 */
	static EDamageReactionDirection ComputeHitDirection(const AActor* VictimActor, const FCombatDamageContext& DamageContext);
};
