#include "Camera/EscapeCombatCameraShake.h"
#include "Shakes/PerlinNoiseCameraShakePattern.h"

UEscapeCombatCameraShakePattern::UEscapeCombatCameraShakePattern(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	NoisePattern = CreateDefaultSubobject<UPerlinNoiseCameraShakePattern>(TEXT("PerlinNoise"));
}

void UEscapeCombatCameraShakePattern::GetShakePatternInfoImpl(FCameraShakeInfo& OutInfo) const
{
	if (const UEscapeCombatCameraShake* Config = GetTypedOuter<UEscapeCombatCameraShake>())
	{
		const float Duration = FMath::IsFinite(Config->DurationSeconds) ? FMath::Max(Config->DurationSeconds, 0.01f) : 0.01f;
		OutInfo.Duration = Duration;
		OutInfo.BlendIn = FMath::IsFinite(Config->BlendInSeconds) ? FMath::Clamp(Config->BlendInSeconds, 0.f, Duration) : 0.f;
		OutInfo.BlendOut = FMath::IsFinite(Config->BlendOutSeconds) ? FMath::Clamp(Config->BlendOutSeconds, 0.f, Duration) : 0.f;
	}
}

UEscapeCombatCameraShake::UEscapeCombatCameraShake(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	bSingleInstance = true;
	SetRootShakePattern(CreateDefaultSubobject<UEscapeCombatCameraShakePattern>(TEXT("CombatShakePattern")));
}

void UEscapeCombatCameraShakePattern::StartShakePatternImpl(const FCameraShakePatternStartParams& Params)
{
	if (const UEscapeCombatCameraShake* Config = GetTypedOuter<UEscapeCombatCameraShake>())
	{
		const auto NonNegative = [](float Value)
		{
			return FMath::IsFinite(Value) ? FMath::Max(Value, 0.f) : 0.f;
		};
		NoisePattern->Duration = FMath::Max(NonNegative(Config->DurationSeconds), 0.01f);
		NoisePattern->BlendInTime = FMath::Min(NonNegative(Config->BlendInSeconds), NoisePattern->Duration);
		NoisePattern->BlendOutTime = FMath::Min(NonNegative(Config->BlendOutSeconds), NoisePattern->Duration);
		NoisePattern->LocationAmplitudeMultiplier = NoisePattern->RotationAmplitudeMultiplier = 1.f;
		NoisePattern->LocationFrequencyMultiplier = NoisePattern->RotationFrequencyMultiplier = 1.f;
		NoisePattern->X.Amplitude = NonNegative(Config->LocationAmplitude.X);
		NoisePattern->Y.Amplitude = NonNegative(Config->LocationAmplitude.Y);
		NoisePattern->Z.Amplitude = NonNegative(Config->LocationAmplitude.Z);
		NoisePattern->X.Frequency = NonNegative(Config->LocationFrequency.X);
		NoisePattern->Y.Frequency = NonNegative(Config->LocationFrequency.Y);
		NoisePattern->Z.Frequency = NonNegative(Config->LocationFrequency.Z);
		NoisePattern->Pitch.Amplitude = NonNegative(Config->RotationAmplitude.X);
		NoisePattern->Yaw.Amplitude = NonNegative(Config->RotationAmplitude.Y);
		NoisePattern->Roll.Amplitude = NonNegative(Config->RotationAmplitude.Z);
		NoisePattern->Pitch.Frequency = NonNegative(Config->RotationFrequency.X);
		NoisePattern->Yaw.Frequency = NonNegative(Config->RotationFrequency.Y);
		NoisePattern->Roll.Frequency = NonNegative(Config->RotationFrequency.Z);
		NoisePattern->FOV.Amplitude = NonNegative(Config->FOVAmplitude);
		NoisePattern->FOV.Frequency = NonNegative(Config->FOVFrequency);
	}
	NoisePattern->StartShakePattern(Params);
}

void UEscapeCombatCameraShakePattern::UpdateShakePatternImpl(const FCameraShakePatternUpdateParams& Params, FCameraShakePatternUpdateResult& OutResult)
{
	NoisePattern->UpdateShakePattern(Params, OutResult);
}

void UEscapeCombatCameraShakePattern::ScrubShakePatternImpl(const FCameraShakePatternScrubParams& Params, FCameraShakePatternUpdateResult& OutResult)
{
	NoisePattern->ScrubShakePattern(Params, OutResult);
}

bool UEscapeCombatCameraShakePattern::IsFinishedImpl() const
{
	return NoisePattern->IsFinished();
}

void UEscapeCombatCameraShakePattern::StopShakePatternImpl(const FCameraShakePatternStopParams& Params)
{
	NoisePattern->StopShakePattern(Params);
}

void UEscapeCombatCameraShakePattern::TeardownShakePatternImpl()
{
	NoisePattern->TeardownShakePattern();
}
