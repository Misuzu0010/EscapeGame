#include "Camera/CombatCameraFeedbackProfile.h"

const FCombatCameraShakeSettings* UCombatCameraFeedbackProfile::FindSettings(ECombatCameraFeedback Feedback) const
{
	switch (Feedback)
	{
	case ECombatCameraFeedback::LightHit: return &LightHit;
	case ECombatCameraFeedback::HeavyHit: return &HeavyHit;
	case ECombatCameraFeedback::ParrySuccess: return &ParrySuccess;
	case ECombatCameraFeedback::PlayerHurt: return &PlayerHurt;
	default: return nullptr;
	}
}
