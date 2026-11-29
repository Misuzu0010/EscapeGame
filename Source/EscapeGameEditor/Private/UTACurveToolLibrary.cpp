// Fill out your copyright notice in the Description page of Project Settings.

#include "UTACurveToolLibrary.h"

#include "Curves/CurveFloat.h"

bool UUTACurveToolLibrary::BakeMathToCurve(UCurveFloat* TargetCurveAsset, ECurveMathModel MathModel, float StartValue, float EndValue, float ExtraParamA, float Decay, int32 SampleCount)
{
	SampleCount = FMath::Clamp(SampleCount, 2, 256);

	if (!TargetCurveAsset)
	{
		UE_LOG(LogTemp, Warning, TEXT("非法的曲线类型，请重新选择"));
		return false;
	}

	// 记录编辑器事务（Transaction），允许用户按下 Ctrl+Z 撤销曲线的修改。
	TargetCurveAsset->Modify();

	FRichCurve& RichCurve = TargetCurveAsset->FloatCurve;
	RichCurve.Reset();

	for (int32 i = 0; i <= SampleCount; ++i)
	{
		const float X = static_cast<float>(i) / static_cast<float>(SampleCount);
		float Y = 0.0f;

		switch (MathModel)
		{
		case ECurveMathModel::Linear:
		{
			Y = FMath::Lerp(StartValue, EndValue, X);
			break;
		}
		case ECurveMathModel::SmoothStep:
		{
			// 1. 计算基础的 0~1 线性进度，再使用 SmoothStep 形成 S 型平滑进度。
			const float BaseAlpha = FMath::Clamp((X - ExtraParamA) / FMath::Max(1.0f - ExtraParamA, 0.00001f), 0.0f, 1.0f);
			const float SmoothedAlpha = FMath::SmoothStep(0.0f, 1.0f, BaseAlpha);
			Y = FMath::Lerp(StartValue, EndValue, SmoothedAlpha);
			break;
		}
		case ECurveMathModel::SineWave:
		{
			Y = StartValue + (EndValue - StartValue) * 0.5f * (1.0f + FMath::Sin(2.0f * PI * ExtraParamA * X));
			break;
		}
		case ECurveMathModel::CosineWave:
		{
			Y = StartValue + (EndValue - StartValue) * 0.5f * (1.0f + FMath::Cos(2.0f * PI * ExtraParamA * X));
			break;
		}
		case ECurveMathModel::Power:
		{
			const float M_Alpha = FMath::Pow(X, FMath::Max(0.0001f, ExtraParamA));
			Y = FMath::Lerp(StartValue, EndValue, M_Alpha);
			break;
		}
		case ECurveMathModel::DampedSpring:
		{
			const float SpringAlpha = 1.0f - (FMath::Exp(-Decay * X) * FMath::Cos(2.0f * PI * ExtraParamA * X));
			Y = StartValue + (EndValue - StartValue) * SpringAlpha;
			break;
		}
		case ECurveMathModel::PerlinNoise:
		{
			const float M_Noise = FMath::PerlinNoise1D(X * ExtraParamA); // 返回 -1 到 1
			const float M_NormalizedNoise = M_Noise * 0.5f + 0.5f;
			Y = FMath::Lerp(StartValue, EndValue, M_NormalizedNoise);
			break;
		}
		case ECurveMathModel::Stepped:
		{
			// ExtraParamA 作为台阶数量（例如输入 5.0 将 0~1 切分为 5 份）。
			const int32 Steps = FMath::Max(1, FMath::RoundToInt(ExtraParamA));
			const float SteppedAlpha = FMath::FloorToFloat(X * Steps) / static_cast<float>(Steps);
			Y = FMath::Lerp(StartValue, EndValue, SteppedAlpha);
			break;
		}
		default:
			break;
		}

		const FKeyHandle KeyHandle = RichCurve.UpdateOrAddKey(X, Y);
		RichCurve.SetKeyInterpMode(KeyHandle, RCIM_Linear);
	}

	TargetCurveAsset->MarkPackageDirty();
	return true;
}
