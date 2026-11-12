// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "SprintComponent.generated.h"

// 体力值改变广播 (用于UI更新)
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnStaminaChanged, float, CurrentStamina, float, MaxStamina);

UCLASS( ClassGroup=(Custom), meta=(BlueprintSpawnableComponent) )
class ESCAPEGAME_API USprintComponent : public UActorComponent
{
	GENERATED_BODY()

public:	
	// Sets default values for this component's properties
	USprintComponent();

protected:
	// Called when the game starts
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

    UFUNCTION(BlueprintCallable, Category = "Sprint")
	float GetCurrentStaminaPercent() const;

    UFUNCTION(BlueprintCallable, Category = "Sprint")
    float GetCurrentStamina() const;

    UFUNCTION(BlueprintCallable, Category = "Sprint")
    void ApplyStaminaChange();

    UFUNCTION(BlueprintCallable, Category = "Sprint")
	void StaminaChange(float Delta);

    UFUNCTION(BlueprintCallable, Category = "Sprint")
    void ApplyMaxChange(float Delta);

    // === 属性配置 ===
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sprint")
    float MaxStamina = 100.0f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sprint")
    float StaminaConsumeRate = 20.0f; // 每秒消耗

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sprint")
    float StaminaRegenRate = 10.0f; // 每秒恢复
	//issprinting=true，不启用恢复

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sprint")
    float WalkSpeed = 600.0f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sprint")
    float SprintSpeed = 1000.0f;
	
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sprint")
	float SpeedInterpRate=1.0f;
	
	float CurrentSmoothedSpeed=0.f;

    // 广播代理
    UPROPERTY(BlueprintAssignable, Category = "Sprint")
    FOnStaminaChanged OnStaminaChanged;

    /** 冲刺输入动作 (插座) */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Input, meta = (AllowPrivateAccess = "true"))
    class UInputAction* SprintAction; // <--- 加上这行！
    // 供 Character 使用：获取目标速度

    bool bStaminaDrained=false;//是否耗尽

    float StaminaRegenDelay=0.0f;//体力恢复延迟计时器

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sprint")
    float MaxStaminaRegenDelay = 1.0f; //体力恢复延迟时间

public:
    float CurrentStamina;

	/** GAS 战斗属性组件；有效时作为 Stamina 唯一数据源。 */
	UPROPERTY()
	class UEscapeAbilitySystemComponent* AbilitySystemComponent;

	/** GAS 属性集合缓存，用于读取和写入 Stamina。 */
	UPROPERTY()
	class UEscapeAttributeSet* AbilityAttributeSet;

    bool bSprintRequested=false; // 玩家是否按下了 Shift

	bool bIsActurallySprinting=false; // 实际是否在冲刺

    // 缓存引用
    UPROPERTY()
    class ACharacter* OwnerCharacter;

    UPROPERTY()
    class UCharacterMovementComponent* MovementComp;

    UPROPERTY()
    class UStateMachineComponent* StateMachine;


    // 修改之前的 Buff 函数接口，不需要传时间，只传倍率
    UFUNCTION(BlueprintCallable, Category = "Buff")
    void SetSpeedBuffMultiplier(float NewMultiplier);

    //新增：更新速度的工具函数 (DRY原则)
    void UpdateMovementSpeed();

    // 现在的 Buff 倍率 (1.0 表示没 Buff)
    float CurrentBuffMultiplier = 1.0f;

    FTimerHandle TimerHandle_Buff;

    void StartSpeedBuff(float Duration, float Multiplier);

	/** 按 Buff 类型应用或刷新速度倍率；同类只刷新计时，不重复叠加倍率。 */
	bool ApplyTimedSpeedBuff(TSubclassOf<UObject> BuffType, float Duration, float Multiplier);

	/** 将 GAS Stamina 同步到旧字段和兼容 UI 委托。 */
	void SyncStaminaFromGAS();

    bool ReturnSprintState() const{ return bIsActurallySprinting; }

private:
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
