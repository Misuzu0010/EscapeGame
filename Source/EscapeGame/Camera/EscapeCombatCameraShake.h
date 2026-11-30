#pragma once

#include "CoreMinimal.h"
#include "Camera/CameraShakeBase.h"
#include "EscapeCombatCameraShake.generated.h"

class UPerlinNoiseCameraShakePattern;

/** 将中文配置交给引擎 Perlin Pattern，不自行实现噪声或混合算法。 */
UCLASS()
class ESCAPEGAME_API UEscapeCombatCameraShakePattern : public UCameraShakePattern
{
	GENERATED_BODY()

public:
	UEscapeCombatCameraShakePattern(const FObjectInitializer& ObjectInitializer);

protected:
	virtual void GetShakePatternInfoImpl(FCameraShakeInfo& OutInfo) const override;
	virtual void StartShakePatternImpl(const FCameraShakePatternStartParams& Params) override;
	virtual void UpdateShakePatternImpl(const FCameraShakePatternUpdateParams& Params, FCameraShakePatternUpdateResult& OutResult) override;
	virtual void ScrubShakePatternImpl(const FCameraShakePatternScrubParams& Params, FCameraShakePatternUpdateResult& OutResult) override;
	virtual bool IsFinishedImpl() const override;
	virtual void StopShakePatternImpl(const FCameraShakePatternStopParams& Params) override;
	virtual void TeardownShakePatternImpl() override;

private:
	/** 由引擎提供噪声、淡入淡出和播放状态；包装层只转换中文配置。 */
	UPROPERTY()
	TObjectPtr<UPerlinNoiseCameraShakePattern> NoisePattern;
};

/** 战斗震动蓝图的父类；所有创作参数集中在中文分组中。 */
UCLASS(Blueprintable, meta = (DisplayName = "战斗摄像机震动"))
class ESCAPEGAME_API UEscapeCombatCameraShake : public UCameraShakeBase
{
	GENERATED_BODY()

public:
	UEscapeCombatCameraShake(const FObjectInitializer& ObjectInitializer);

	/** 一次命中震动的完整时长，单位为秒。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "镜头震动|时间", meta = (DisplayName = "持续时间（秒）", ClampMin = "0.01"))
	float DurationSeconds = 0.12f;

	/** 震动从零进入的时间，包含在持续时间内。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "镜头震动|时间", meta = (DisplayName = "淡入时间（秒）", ClampMin = "0.0"))
	float BlendInSeconds = 0.01f;

	/** 震动结束前归零的时间，包含在持续时间内。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "镜头震动|时间", meta = (DisplayName = "淡出时间（秒）", ClampMin = "0.0"))
	float BlendOutSeconds = 0.08f;

	/** 相机局部前后、左右、上下的位置振幅，单位为厘米。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "镜头震动|位置", meta = (DisplayName = "位置振幅（前后／左右／上下，厘米）"))
	FVector LocationAmplitude = FVector::ZeroVector;

	/** 各位置通道的噪声采样速度，不等同于固定周期的 Hz。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "镜头震动|位置", meta = (DisplayName = "位置噪声变化速度"))
	FVector LocationFrequency = FVector(20.f);

	/** 相机俯仰、偏航、侧倾的振幅，单位为度。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "镜头震动|旋转", meta = (DisplayName = "旋转振幅（俯仰／偏航／侧倾，度）"))
	FVector RotationAmplitude = FVector(0.2f, 0.1f, 0.f);

	/** 俯仰、偏航、侧倾三个噪声通道的采样速度。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "镜头震动|旋转", meta = (DisplayName = "旋转噪声变化速度"))
	FVector RotationFrequency = FVector(20.f);

	/** 视野角的附加振幅，默认不改变视野。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "镜头震动|视野", meta = (DisplayName = "视野角振幅（度）", ClampMin = "0.0"))
	float FOVAmplitude = 0.f;

	/** 视野角噪声的采样速度。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "镜头震动|视野", meta = (DisplayName = "视野角噪声变化速度", ClampMin = "0.0"))
	float FOVFrequency = 20.f;
};
