#include "Combat/Attack/EscapeAttackDetector.h"

#include "Combat/Attack/EscapeAttackHitReceiver.h"

bool UEscapeAttackDetector::StartDetection(UObject* InReceiver, const FEscapeAttackContext& InContext)
{
	if (IsDetectionActive() || !IsValid(InReceiver) ||
		!Cast<IEscapeAttackHitReceiver>(InReceiver) || !InContext.Handle.IsValid())
	{
		return false;
	}
	Receiver = InReceiver;
	ActiveHandle = InContext.Handle;
	const bool bStarted = OnDetectionStarted(InContext);
	if (!bStarted || ActiveHandle != InContext.Handle || !Receiver.IsValid())
	{
		if (ActiveHandle == InContext.Handle)
		{
			StopDetection();
		}
		return false;
	}
	return true;
}

void UEscapeAttackDetector::StopDetection()
{
	if (!ActiveHandle.IsValid())
	{
		return;
	}
	ActiveHandle = FEscapeAttackHandle();
	Receiver.Reset();
	OnDetectionStopped();
}

FEscapeAttackResult UEscapeAttackDetector::EmitCandidate(const FHitResult& Hit)
{
	FEscapeAttackCandidate Candidate;
	Candidate.Handle = ActiveHandle;
	Candidate.DetectionSource = this;
	Candidate.Hit = Hit;
	if (IsDetectionActive())
	{
		if (IEscapeAttackHitReceiver* HitReceiver = Cast<IEscapeAttackHitReceiver>(Receiver.Get()))
		{
			return HitReceiver->SubmitAttackCandidate(Candidate);
		}
	}
	FEscapeAttackResult Result;
	Result.Handle = Candidate.Handle;
	Result.Target = Hit.GetActor();
	Result.Resolution = EEscapeAttackResolution::Cancelled;
	return Result;
}
