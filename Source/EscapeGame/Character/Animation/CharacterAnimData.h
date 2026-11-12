// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "GameplayTagContainer.h"
#include "NiagaraSystem.h"
#include "Combat/EscapeCombatType.h"
#include "CharacterAnimData.generated.h"

class UAnimMontage;
class UBlendSpace;
/**
 * 
 */
USTRUCT(BlueprintType)
struct FCombatActionDefinition
{
	GENERATED_BODY()

	// 对应的动画蒙太奇 (软引用，优化内存)
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, meta = (DisplayName = "动画蒙太奇"))
	TSoftObjectPtr<UAnimMontage> Montage;

	// 播放速率 (1.0 = 正常速度)
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, meta = (DisplayName = "播放速率"))
	float PlayRate = 1.0f;
	//射线命中检测距离
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "战斗|检测", meta = (DisplayName = "检测距离"))
	float TraceDistance = 75.f;

	// 追踪半径 (TraceRadius = 0 时为线形追踪，大于0时为胶囊形追踪
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "战斗|检测", meta = (DisplayName = "检测半径"))
	float TraceRadius = 60.f;

	// 伤害类型 (可以在蓝图里设置成不同的子类，触发不同的受击反应)
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "战斗|伤害", meta = (DisplayName = "基础伤害"))
	float BaseDamage = 20.f;

	//伤害倍率 (最终伤害 = BaseDamage * DamageMultiplier，可以用来实现暴击等效果)
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "战斗|伤害", meta = (DisplayName = "伤害倍率"))
	float DamageMultiplier = 1.0f;

	// 架势伤害，归零后目标进入可处决状态。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "战斗|伤害", meta = (ClampMin = "0.0", DisplayName = "架势伤害"))
	float PostureDamage = 10.f;

	/** 显式指定该攻击对应的普通或大型受击分档；未配置时按普通 Hit 处理。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "战斗|伤害", meta = (DisplayName = "受击分档"))
	ECombatHitSize HitSize = ECombatHitSize::Normal;

	// 击退力度 (可以用来实现击飞等效果，数值越大击退越远)
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "战斗|击退", meta = (DisplayName = "击退力度"))
	float KnockbackImpulse = 600.f;

	// 发射力度 (可以用来实现抛投等效果，数值越大抛得越高)
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "战斗|击退", meta = (DisplayName = "击飞力度"))
	float LaunchImpulse = 300.f;

	// 攻击输入缓存容忍时间 (单位：秒，表示在攻击动画的某个窗口期内，玩家输入攻击指令会被缓存并在窗口期结束时执行)
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "战斗|输入", meta = (DisplayName = "攻击输入缓存时间"))
	float AttackInputCacheTolerance = 1.0f;

	// 连击输入缓存宽容度 (单位：秒，表示在连击动画的哪个时间窗口内按下攻击键可以触发下一段连招))
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "战斗|输入", meta = (DisplayName = "连击输入缓存时间"))
	float ComboInputCacheTolerance = 0.45f;

	//连击耐力消耗 (单位：点，表示执行该攻击动作时消耗的耐力值，可以用来限制连续攻击的次数或频率)
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "战斗|闪避", meta = (DisplayName = "闪避耐力消耗"))
	float DodgeStaminaCost = 15.f;

	// 闪避无敌持续时间 (单位：秒，表示执行闪避动作后角色处于无敌状态的持续时间，可以用来平衡闪避的强度和风险)
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "战斗|闪避", meta = (DisplayName = "闪避无敌时长"))
	float DodgeInvisibilityDuration = 0.35f;

	// 执行该动作时授予角色的标签 (可以用来在蓝图里查表，决定角色在执行该动作时具备哪些状态或能力)
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "战斗|标签", meta = (DisplayName = "授予标签"))
	FGameplayTagContainer GrantedTags;
	
	//顿帧时长
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "战斗|反馈", meta = (DisplayName = "顿帧时长"))
	float HitStopDuration;
	
	//摄像机震动
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "战斗|反馈", meta = (DisplayName = "镜头震动强度"))
	float CameraShakeScale;
	
	//粒子特效
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "战斗|反馈", meta = (DisplayName = "命中特效"))
	TSoftObjectPtr<UNiagaraSystem> HitImpactAffect;
	
	// 下一段连招的标签 (可以用来在蓝图里查表，决定下一段连招的动作定义)
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "战斗|连击", meta = (DisplayName = "下一段连击标签"))
	FGameplayTag NextComboTag;
	
	//是否可被打断
	UPROPERTY(EditDefaultsOnly, Category = "战斗|标签", meta = (DisplayName = "可被打断"))
	bool bCanBeInterrupted = true;
	
};

USTRUCT(BlueprintType)
struct FGeneralActionDefinition
{
	GENERATED_BODY()

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "动作|动画", meta = (DisplayName = "动画蒙太奇"))
	TSoftObjectPtr<UAnimMontage> Montage;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "动作|动画", meta = (DisplayName = "播放速率"))
	float PlayRate = 1.0f;

	// 是否可被打断 (表示在执行该动作时是否允许被其他动作打断，可以用来控制动作的优先级和连贯性)
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "动作|规则", meta = (DisplayName = "可被打断"))
	bool bCanBeInterrupted = true;

	// 执行该动作时授予角色的标签 (可以用来在蓝图里查表，决定角色在执行该动作时具备哪些状态或能力)
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "动作|标签", meta = (DisplayName = "授予标签"))
	FGameplayTagContainer GrantedTags;

	// 耐力消耗 (单位：点，表示执行该动作时消耗的耐力值，可以用来限制动作的使用频率或持续时间)
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "动作|消耗", meta = (DisplayName = "耐力消耗"))
	float StaminaCost = 0.f;
};
//动画数据库

UCLASS()
class ESCAPEGAME_API UCharacterAnimData : public UDataAsset
{
public:
	GENERATED_BODY()

	// ==========================================
	// 1. 基础移动 (给 AnimBP 用的)
	// ==========================================
	// 运动混合空间 (软引用，优化内存)
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "移动", meta = (DisplayName = "移动混合空间"))
	TSoftObjectPtr<UBlendSpace> MovementBlendSpace;
	// 怪物待机动画 (软引用，优化内存)
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "移动", meta = (DisplayName = "待机动画"))
	TSoftObjectPtr<UAnimSequenceBase> IdleAnim;

	// ==========================================
	// 2. 动作映射表 (给 Component 查表用的)
	// ==========================================
	// Key: GameplayTag (比如 Action.Attack.Light)
	// Value: 动作定义 (包含Montage)

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "动作映射", meta = (DisplayName = "战斗动作映射"))
	TMap<FGameplayTag, FCombatActionDefinition> CombatActionMap;

	//正常动作映射表（非战斗动作，比如翻滚、受击、死亡等）
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "动作映射|常规动作", meta = (DisplayName = "常规动作映射"))
	TMap<FGameplayTag, FGeneralActionDefinition> GeneralActionMap;
	
	

};
