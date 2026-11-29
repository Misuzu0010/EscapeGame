// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "WindSimulationComponent.generated.h"
class UCurveFloat;

UCLASS( ClassGroup=(Custom), meta=(BlueprintSpawnableComponent) )
class ESCAPEGAME_API UWindSimulationComponent : public UActorComponent
{
	GENERATED_BODY()

public:	
	// Sets default values for this component's properties
	UWindSimulationComponent();

protected:
	// Called when the game starts
	virtual void BeginPlay() override;
	//基础全局风力
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Wind|Settings", meta = (DisplayName = "基础全局风力"))
	FVector BasicGlobalWind;
	//角色移动对风的影响程度（负数表示迎风，正数表示顺风）
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Wind|Settings", meta = (DisplayName = "移动风力缩放"))
	float MovementWindScale;
	//风力变化的插值速度，数值越大变化越快，数值越小变化越平滑
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Wind|Settings", meta = (DisplayName = "风力插值速度"))
	float WindInterpSpeed;

	UPROPERTY(EditDefaultsOnly, Category = "Wind|Settings", meta = (DisplayName = "风力噪声曲线"))
	UCurveFloat* WindNoiseCurve = nullptr;

	UPROPERTY(EditDefaultsOnly, Category = "Wind|Settings", meta = (DisplayName = "曲线播放速率"))
	float CurvePlayRate = 0.5f;

	// 移动风力控制
	UPROPERTY(EditAnywhere, Category = "Wind|Settings", meta = (DisplayName = "最大移动风力"))
	float MaxVelocityWindForce = 150.f;// 【新增】无论跑多快，向后的风力绝不能超过这个值！

	// 噪声更新频率：多久计算一次柏林噪声（例如 0.05 表示每秒20次）
	UPROPERTY(EditDefaultsOnly, Category = "Wind|Optimization", meta = (ClampMin = "0.01", DisplayName = "噪声更新间隔"))
	float NoiseUpdateInterval = 0.05f;

	// 空间缩放：决定不同位置风力的差异程度（值越小，大范围内的风向越一致）
	UPROPERTY(EditAnywhere, Category = "Wind|Noise", meta = (DisplayName = "噪声空间缩放"))
	float NoiseSpatialScale = 0.01f;

	// 时间缩放：决定风力随时间变化的速度
	UPROPERTY(EditAnywhere, Category = "Wind|Noise", meta = (DisplayName = "噪声时间缩放"))
	float NoiseTimeScale = 1.0f;

	// 噪声强度：扰动风力的最大幅度
	UPROPERTY(EditAnywhere, Category = "Wind|Noise", meta = (DisplayName = "噪声强度"))
	float NoiseIntensity = 95.0f;

	/** 角色离屏或被遮挡超过该宽容秒数时跳过风力与柏林噪声计算。 */
	UPROPERTY(EditDefaultsOnly, Category = "Wind|Optimization", meta = (ClampMin = "0.05", DisplayName = "不可见休眠宽容时长"))
	float InvisibleSleepToleranceSeconds = 0.5f;



public:	
	// Called every frame
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
	inline FVector GetCurrentWind() const { return CurrentWind; }
	inline FVector GetfinalWind() const {return TargetWind;}
private:
	/** 平滑插值后的当前基础风力向量。 */
	FVector CurrentWind = FVector::ZeroVector;
	/** 合并噪声扰动后的最终风力向量，供动画布料读取。 */
	FVector TargetWind = FVector::ZeroVector;
	/** 节流缓存的柏林噪声扰动风力向量。 */
	FVector CachedNoiseWind = FVector::ZeroVector;
	/** 缓存的所属 Actor 引用。 */
	UPROPERTY(Transient)
	TObjectPtr<AActor> CachedOwner = nullptr;
	/** 距离下一次重算柏林噪声的剩余倒计时（秒）。 */
	float TimerSettings = 0.0f;
	
		
};
