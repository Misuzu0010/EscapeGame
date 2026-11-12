#include "Combat/Attack/EscapeMeleeWeaponDetector.h"

#include "Components/MeshComponent.h"
#include "Engine/World.h"
#include "CollisionQueryParams.h"
#include "CollisionShape.h"

bool UEscapeMeleeWeaponDetector::Configure(UMeshComponent* InWeaponMesh, FName InStartSocket,
	FName InEndSocket, float InRadius, float InMaxSampleSpacing, int32 InSoftQueryBudget)
{
	if (IsDetectionActive() || !IsValid(InWeaponMesh) || InStartSocket.IsNone() || InEndSocket.IsNone() ||
		!InWeaponMesh->DoesSocketExist(InStartSocket) || !InWeaponMesh->DoesSocketExist(InEndSocket))
	{
		return false;
	}
	WeaponMesh = InWeaponMesh;
	StartSocket = InStartSocket;
	EndSocket = InEndSocket;
	Radius = FMath::Max(0.1f, InRadius);
	const float RequestedSpacing = FMath::Max(0.1f, InMaxSampleSpacing);
	MaxSampleSpacing = FMath::Min(RequestedSpacing, Radius);
	if (RequestedSpacing > Radius)
	{
		UE_LOG(LogTemp, Warning, TEXT("近战轨迹采样间距 %.2f 大于碰撞半径 %.2f，已限制为半径以保持配置采样密度。"),
			RequestedSpacing, Radius);
	}
	SoftQueryBudget = FMath::Max(1, InSoftQueryBudget);
	return true;
}

bool UEscapeMeleeWeaponDetector::ReadCurrentPose(FVector& OutStart, FVector& OutEnd,
	FTransform& OutComponentTransform) const
{
	UMeshComponent* Mesh = WeaponMesh.Get();
	if (!IsValid(Mesh) || !Mesh->DoesSocketExist(StartSocket) || !Mesh->DoesSocketExist(EndSocket))
	{
		return false;
	}
	OutComponentTransform = Mesh->GetComponentTransform();
	OutStart = Mesh->GetSocketTransform(StartSocket, RTS_Component).GetLocation();
	OutEnd = Mesh->GetSocketTransform(EndSocket, RTS_Component).GetLocation();
	return true;
}

bool UEscapeMeleeWeaponDetector::OnDetectionStarted(const FEscapeAttackContext& Context)
{
	if (!WeaponMesh.IsValid() || !IsValid(Context.Attacker.Get()))
	{
		UE_LOG(LogTemp, Warning, TEXT("近战检测未启动：武器 Mesh 或攻击者已失效。"));
		return false;
	}
	if (!ReadCurrentPose(PreviousStartLocal, PreviousEndLocal, PreviousTransform))
	{
		UE_LOG(LogTemp, Warning, TEXT("近战检测未启动：武器 [%s] 缺少 Socket [%s]/[%s]。"),
			*GetNameSafe(WeaponMesh.Get()), *StartSocket.ToString(), *EndSocket.ToString());
		return false;
	}
	Attacker = Context.Attacker;
	FrameQueryCount = 0;
	WindowQueryCount = 0;
	PeakFrameQueryCount = 0;
	bWindowExceededSoftBudget = false;
	return true;
}

void UEscapeMeleeWeaponDetector::TickDetection(float DeltaSeconds)
{
	(void)DeltaSeconds;
	FVector CurrentStartLocal, CurrentEndLocal;
	FTransform CurrentTransform;
	if (!ReadCurrentPose(CurrentStartLocal, CurrentEndLocal, CurrentTransform))
	{
		UE_LOG(LogTemp, Warning, TEXT("近战检测停止：运行中的武器 Mesh 或 Socket 已失效。"));
		StopDetection();
		return;
	}
	FrameQueryCount = 0;
	SweepPoseInterval(PreviousTransform, PreviousStartLocal, PreviousEndLocal,
		CurrentTransform, CurrentStartLocal, CurrentEndLocal);
	if (!IsDetectionActive())
	{
		// 命中回调可能取消攻击或换装，不能覆盖 StopDetection 已清理的历史。
		return;
	}
	PreviousTransform = CurrentTransform;
	PreviousStartLocal = CurrentStartLocal;
	PreviousEndLocal = CurrentEndLocal;
}

void UEscapeMeleeWeaponDetector::SweepPoseInterval(const FTransform& FromTransform,
	const FVector& FromStartLocal, const FVector& FromEndLocal, const FTransform& ToTransform,
	const FVector& ToStartLocal, const FVector& ToEndLocal)
{
	UMeshComponent* Mesh = WeaponMesh.Get();
	UWorld* World = Mesh ? Mesh->GetWorld() : nullptr;
	if (!World)
	{
		StopDetection();
		return;
	}
	const float Translation = FVector::Distance(FromTransform.GetLocation(), ToTransform.GetLocation());
	const float Angle = FromTransform.GetRotation().AngularDistance(ToTransform.GetRotation());
	const float BladeLength = FMath::Max(FVector::Distance(FromStartLocal, FromEndLocal),
		FVector::Distance(ToStartLocal, ToEndLocal));
	const float MaxSocketRadius = FMath::Max3(FromStartLocal.Size(), FromEndLocal.Size(),
		FMath::Max(ToStartLocal.Size(), ToEndLocal.Size()));
	const float MaxScale = FMath::Max(FromTransform.GetScale3D().GetAbsMax(),
		ToTransform.GetScale3D().GetAbsMax());
	const float WorldBladeLength = BladeLength * MaxScale;
	const float LocalSocketTravel = FMath::Max(FVector::Distance(FromStartLocal, ToStartLocal),
		FVector::Distance(FromEndLocal, ToEndLocal));
	const float ScaleTravel = FVector::Distance(FromTransform.GetScale3D(), ToTransform.GetScale3D()) * MaxSocketRadius;
	// 上界同时计入组件平移/旋转/缩放与骨骼动画驱动的局部 Socket 位移。
	const float ArcTravel = Translation + Angle * MaxSocketRadius * MaxScale +
		LocalSocketTravel * MaxScale + ScaleTravel;
	const int32 TimeSteps = FMath::Max(1, FMath::CeilToInt(ArcTravel / MaxSampleSpacing));
	const int32 BladeSteps = FMath::Max(1, FMath::CeilToInt(WorldBladeLength / MaxSampleSpacing));
	FTransform PreviousPose = FromTransform;
	for (int32 TimeIndex = 1; TimeIndex <= TimeSteps; ++TimeIndex)
	{
		const float PreviousTimeAlpha = static_cast<float>(TimeIndex - 1) / static_cast<float>(TimeSteps);
		const float TimeAlpha = static_cast<float>(TimeIndex) / static_cast<float>(TimeSteps);
		FTransform Pose;
		Pose.SetLocation(FMath::Lerp(FromTransform.GetLocation(), ToTransform.GetLocation(), TimeAlpha));
		Pose.SetRotation(FQuat::Slerp(FromTransform.GetRotation(), ToTransform.GetRotation(), TimeAlpha).GetNormalized());
		Pose.SetScale3D(FMath::Lerp(FromTransform.GetScale3D(), ToTransform.GetScale3D(), TimeAlpha));
		const FVector PreviousLocalStart = FMath::Lerp(FromStartLocal, ToStartLocal, PreviousTimeAlpha);
		const FVector PreviousLocalEnd = FMath::Lerp(FromEndLocal, ToEndLocal, PreviousTimeAlpha);
		const FVector LocalStart = FMath::Lerp(FromStartLocal, ToStartLocal, TimeAlpha);
		const FVector LocalEnd = FMath::Lerp(FromEndLocal, ToEndLocal, TimeAlpha);
		FVector PreviousBladePoint = Pose.TransformPosition(LocalStart);
		for (int32 BladeIndex = 0; BladeIndex <= BladeSteps; ++BladeIndex)
		{
			const float BladeAlpha = static_cast<float>(BladeIndex) / static_cast<float>(BladeSteps);
			const FVector OldLocalPoint = FMath::Lerp(PreviousLocalStart, PreviousLocalEnd, BladeAlpha);
			const FVector CurrentLocalPoint = FMath::Lerp(LocalStart, LocalEnd, BladeAlpha);
			const FVector OldPoint = PreviousPose.TransformPosition(OldLocalPoint);
			const FVector CurrentPoint = Pose.TransformPosition(CurrentLocalPoint);
			SweepPointPath(OldPoint, CurrentPoint);
			if (!IsDetectionActive())
			{
				// 停止后立即退出两层采样，避免为已取消攻击继续计算插值点。
				return;
			}
			if (BladeIndex > 0)
			{
				// 每个时间切片补齐刀身当前横截面，避免只覆盖离散纵向轨迹。
				SweepPointPath(PreviousBladePoint, CurrentPoint);
				if (!IsDetectionActive())
				{
					return;
				}
			}
			PreviousBladePoint = CurrentPoint;
		}
		PreviousPose = Pose;
	}
}

void UEscapeMeleeWeaponDetector::SweepPointPath(const FVector& From, const FVector& To)
{
	UMeshComponent* Mesh = WeaponMesh.Get();
	UWorld* World = Mesh ? Mesh->GetWorld() : nullptr;
	if (!World || !IsDetectionActive())
	{
		return;
	}
	FCollisionQueryParams Params(SCENE_QUERY_STAT(EscapeMeleeWeaponTrace), false, Attacker.Get());
	Params.AddIgnoredActor(Attacker.Get());
	TArray<FHitResult> Hits;
	World->SweepMultiByChannel(Hits, From, To, FQuat::Identity, ECC_Pawn,
		FCollisionShape::MakeSphere(Radius), Params);
	++FrameQueryCount;
	++WindowQueryCount;
	PeakFrameQueryCount = FMath::Max(PeakFrameQueryCount, FrameQueryCount);
	bWindowExceededSoftBudget |= FrameQueryCount > SoftQueryBudget;
	for (const FHitResult& Hit : Hits)
	{
		EmitCandidate(Hit);
		if (!IsDetectionActive())
		{
			return;
		}
	}
}

void UEscapeMeleeWeaponDetector::OnDetectionStopped()
{
	if (WindowQueryCount > 0)
	{
		if (bWindowExceededSoftBudget)
		{
			UE_LOG(LogTemp, Warning,
				TEXT("近战检测窗口完成：总查询=%lld，单帧峰值=%d，单帧软预算=%d，是否超限=是。轨迹采样完整执行。"),
				WindowQueryCount, PeakFrameQueryCount, SoftQueryBudget);
		}
		else
		{
			UE_LOG(LogTemp, Display,
				TEXT("近战检测窗口完成：总查询=%lld，单帧峰值=%d，单帧软预算=%d，是否超限=否。轨迹采样完整执行。"),
				WindowQueryCount, PeakFrameQueryCount, SoftQueryBudget);
		}
	}
	WeaponMesh.Reset();
	Attacker.Reset();
	StartSocket = NAME_None;
	EndSocket = NAME_None;
	PreviousTransform = FTransform::Identity;
	PreviousStartLocal = FVector::ZeroVector;
	PreviousEndLocal = FVector::ZeroVector;
	FrameQueryCount = 0;
	WindowQueryCount = 0;
	PeakFrameQueryCount = 0;
	bWindowExceededSoftBudget = false;
}
