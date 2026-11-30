// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "SprintComponent.generated.h"

UCLASS( ClassGroup=(Custom), meta=(BlueprintSpawnableComponent) )
class ESCAPEGAME_API USprintComponent : public UActorComponent
{
	GENERATED_BODY()

public:	
	// Sets default values for this component's properties
	USprintComponent();

protected:
	// Called when the game starts
	virtual void OnRegister() override;
	virtual void BeginPlay() override;
	/** 清理所有按类型管理的速度 Buff 计时器。 */
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

public:	
	// Called every frame
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

    // Start/Stop sprint (可以在 Character 中调用)
    UFUNCTION(BlueprintCallable, Category = "Sprint")
    void StartSprinting();

    UFUNCTION(BlueprintCallable, Category = "Sprint")
    void StopSprinting();

	/** 接收实际方向输入；松开方向只清除闪避接跑，不修改 Shift 的独立请求。 */
	void SetMovementInputActive(bool bActive);

	/** 检查当前角色是否满足闪避结束后的接跑条件。 */
	bool CanStartSprintingAfterDodge() const;

	/** 在 Dodge_To_Run 正常完成或安全提前交接后调用，沿用既有跑速与耐力消耗。 */
	void StartSprintingAfterDodge();

	/** Shift 与闪避接跑分别持有请求，避免松开其中一种输入误清另一种。 */
	bool IsSprintRequested() const { return bSprintRequested || bSprintAfterDodge; }

	/** 原地复活或关卡重置时清理耐力耗尽锁、冲刺请求与恢复延迟，并同步当前速度与耐力观测基线。 */
	UFUNCTION(BlueprintCallable, Category = "Sprint")
	void ResetForRespawn();

    UFUNCTION(BlueprintCallable, Category = "Sprint")
	float GetCurrentStaminaPercent() const;

    UFUNCTION(BlueprintCallable, Category = "Sprint")
    float GetCurrentStamina() const;

    UFUNCTION(BlueprintCallable, Category = "Sprint")
	void StaminaChange(float Delta);

    /** 从唯一属性源读取最大耐力，不在冲刺组件保存副本。 */
    UFUNCTION(BlueprintPure, Category = "Sprint")
    float GetMaxStamina() const;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sprint", meta = (DisplayName = "每秒耐力消耗"))
    float StaminaConsumeRate = 20.0f; // 每秒消耗

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sprint", meta = (DisplayName = "每秒耐力恢复"))
    float StaminaRegenRate = 10.0f; // 每秒恢复
	//issprinting=true，不启用恢复

    /** 非冲刺时的基础行走速度。 */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sprint", meta = (DisplayName = "行走速度"))
    float WalkSpeed = 600.0f;

    /** 冲刺状态的基础移动速度。 */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sprint", meta = (DisplayName = "冲刺速度"))
    float SprintSpeed = 1000.0f;
	
	/** 从当前速度接近目标速度的插值速率。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sprint", meta = (DisplayName = "速度插值速率"))
	float SpeedInterpRate=1.0f;
	
	/** 当前平滑后的移动速度，属于冲刺行为状态。 */
	float CurrentSmoothedSpeed = 0.f;

	/** 当前是否处于耐力耗尽锁（交战态下须回耐至阈值以上或复活后解除）。 */
	bool bStaminaDrained = false;

	/** 距离下次允许自动回耐的剩余冷却秒数（任意来源扣耐均会刷新）。 */
	float StaminaRegenDelay = 0.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sprint", meta = (DisplayName = "耐力恢复延迟"))
    float MaxStaminaRegenDelay = 1.0f; //体力恢复延迟时间

	/** 脱战探索期间冲刺是否免耗耐力（对标《艾尔登法环》非战斗跑图不耗绿条）。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sprint", meta = (DisplayName = "脱战探索冲刺免耗耐力"))
	bool bFreeSprintOutOfCombat = true;

	/** 按住 L2 架势移动时的行走速度倍率。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sprint", meta = (ClampMin = "0.1", ClampMax = "1.0", DisplayName = "架势移速缩放"))
	float StanceWalkSpeedMultiplier = 0.65f;

public:
	/** GAS 能力系统缓存，负责耐力写入。 */
	UPROPERTY()
	class UEscapeAbilitySystemComponent* AbilitySystemComponent = nullptr;

	/** GAS 属性集合缓存，用于直接读取耐力，不缓存数值副本。 */
	UPROPERTY()
	class UEscapeAttributeSet* AbilityAttributeSet = nullptr;

    bool bSprintRequested=false; // 玩家是否按下了 Shift

	bool bIsActurallySprinting=false; // 实际是否在冲刺

    /** 当前冲刺组件所属角色。 */
    UPROPERTY()
    class ACharacter* OwnerCharacter = nullptr;

    /** 执行速度更新的角色移动组件。 */
    UPROPERTY()
    class UCharacterMovementComponent* MovementComp = nullptr;

    /** 接收冲刺状态切换的状态机组件。 */
    UPROPERTY()
    class UStateMachineComponent* StateMachine = nullptr;

	/** 动作仲裁器弱引用；存在时冲刺状态互斥权及主态写回统一由仲裁器裁决。 */
	UPROPERTY(Transient)
	TWeakObjectPtr<class UCombatActionArbiterComponent> CombatArbiterComp;


    // 修改之前的 Buff 函数接口，不需要传时间，只传倍率
    UFUNCTION(BlueprintCallable, Category = "Buff")
    void SetSpeedBuffMultiplier(float NewMultiplier);

    //新增：更新速度的工具函数 (DRY原则)
    void UpdateMovementSpeed();

    // 现在的 Buff 倍率 (1.0 表示没 Buff)
    float CurrentBuffMultiplier = 1.0f;

    void StartSpeedBuff(float Duration, float Multiplier);

	/** 按 Buff 类型应用或刷新速度倍率；同类只刷新计时，不重复叠加倍率。 */
	bool ApplyTimedSpeedBuff(TSubclassOf<UObject> BuffType, float Duration, float Multiplier);

    bool ReturnSprintState() const{ return bIsActurallySprinting; }

private:
	/** 监听属性集耐力变化，任意来源造成耐力净减少时统一刷新回耐延迟计时器。 */
	UFUNCTION()
	void HandleStaminaChanged(float CurrentStamina, float MaxStamina);

	/** 已订阅耐力变化回调的属性集弱引用，用于 EndPlay 安全解绑。 */
	TWeakObjectPtr<class UEscapeAttributeSet> BoundStaminaAttributeSet;

	/** 最近一次观测到的耐力值（负值表示尚未初始化观测基线），用于判定负向耐力消耗。 */
	float LastObservedStamina = -1.f;
	/** 最新移动输入是否非零，不能用闪避 Root Motion 产生的速度代替输入。 */
	bool bMovementInputActive = false;

	/** 闪避正常衔接后的跑步请求，松开移动或受到动作/移动限制时清除。 */
	bool bSprintAfterDodge = false;

	/** 一种活动速度 Buff 的倍率与独立过期计时器。 */
	struct FActiveSpeedBuff
	{
		/** 该 Buff 类型对基础速度的乘数。 */
		float Multiplier = 1.f;

		/** 该 Buff 类型自己的过期计时器。 */
		FTimerHandle ExpirationTimer;
	};

	/** 按 Buff 类型保存活动倍率，确保不同类型拥有独立计时器。 */
	TMap<TSubclassOf<UObject>, FActiveSpeedBuff> ActiveSpeedBuffs;

	/** 到期时移除指定 Buff 类型并重新计算合成倍率。 */
	void ExpireTimedSpeedBuff(UClass* BuffType);

	/** 将所有不同类型的活动倍率相乘并更新当前速度倍率。 */
	void RecalculateSpeedBuffMultiplier();
};
