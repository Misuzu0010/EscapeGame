// Fill out your copyright notice in the Description page of Project Settings.

#include "Character/Components/WindSimulationComponent.h"
#include "Curves/CurveFloat.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"

UWindSimulationComponent::UWindSimulationComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bAllowTickOnDedicatedServer = false;

	BasicGlobalWind = FVector(300.f, 300.f, 200.f);
	MovementWindScale = -0.00001f;
	WindInterpSpeed = 1.2f;
	WindNoiseCurve = nullptr;
	CurvePlayRate = 0.5f;
	MaxVelocityWindForce = 150.f;
	NoiseUpdateInterval = 0.05f;
	NoiseSpatialScale = 0.01f;
	NoiseTimeScale = 1.0f;
	NoiseIntensity = 95.0f;
	InvisibleSleepToleranceSeconds = 0.5f;
	CurrentWind = FVector::ZeroVector;
	TargetWind = FVector::ZeroVector;
	CachedNoiseWind = FVector::ZeroVector;
	CachedOwner = nullptr;
	TimerSettings = 0.0f;
}

void UWindSimulationComponent::BeginPlay()
{
	Super::BeginPlay();

	CachedOwner = GetOwner();
	CurrentWind = BasicGlobalWind;
	TargetWind = BasicGlobalWind;
	TimerSettings = 0.0f;
}

void UWindSimulationComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	if (!IsValid(CachedOwner))
	{
		return;
	}

	const UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	// 不可见/离屏休眠：宿主被隐藏或近期未被渲染时跳过风力与柏林噪声计算。
	if (CachedOwner->IsHidden() || !CachedOwner->WasRecentlyRendered(FMath::Max(0.05f, InvisibleSleepToleranceSeconds)))
	{
		return;
	}

	// 基础风（全局风 + 钳制后的移动风）逐帧平滑插值。
	const FVector VelocityWind = CachedOwner->GetVelocity() * MovementWindScale;
	const FVector ClampedVelocityWind = VelocityWind.GetClampedToMaxSize(FMath::Max(0.f, MaxVelocityWindForce));
	const FVector BaseTargetWind = BasicGlobalWind + ClampedVelocityWind;
	CurrentWind = FMath::VInterpTo(CurrentWind, BaseTargetWind, DeltaTime, WindInterpSpeed);

	// 按 NoiseUpdateInterval 节流更新柏林噪声扰动，避免每帧重复计算三维噪声。
	TimerSettings -= FMath::Max(0.f, DeltaTime);
	if (TimerSettings <= 0.f)
	{
		TimerSettings = FMath::Max(0.01f, NoiseUpdateInterval);

		const FVector WorldLoc = CachedOwner->GetActorLocation();
		const float CurrentTime = World->GetTimeSeconds();
		const FVector NoiseInput = WorldLoc * NoiseSpatialScale + FVector(CurrentTime * NoiseTimeScale);

		const float NoiseX = FMath::PerlinNoise3D(NoiseInput);
		const float NoiseY = FMath::PerlinNoise3D(NoiseInput + FVector(100.f));
		const float SineWaveZ = FMath::Sin(CurrentTime * 3.0f) * 0.5f;
		const float NoiseZ = FMath::PerlinNoise3D(NoiseInput + FVector(200.f)) * 0.5f + SineWaveZ;
		CachedNoiseWind = FVector(NoiseX, NoiseY, NoiseZ) * NoiseIntensity;
	}

	TargetWind = CurrentWind + CachedNoiseWind;
}
