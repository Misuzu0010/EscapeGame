#include "Combat/Attack/EscapeMeleeWeaponDetector.h"

#include "CollisionQueryParams.h"
#include "CollisionShape.h"
#include "Components/MeshComponent.h"
#include "Engine/World.h"

bool UEscapeMeleeWeaponDetector::Configure(UMeshComponent* InWeaponMesh, FName InStartSocket,
	FName InEndSocket, float InRadius, float InMaxSampleSpacing, int32 InSoftQueryBudget)
{
	// 允许 EndSocket 留空（或与 StartSocket 相同），自动退化为以 StartSocket 为中心的单点球形扫掠（适配拳/肘/脚/龙头等部位）。
	const FName ResolvedEndSocket = InEndSocket.IsNone() ? InStartSocket : InEndSocket;
	if (IsDetectionActive() || !IsValid(InWeaponMesh) || InStartSocket.IsNone() ||
		!InWeaponMesh->DoesSocketExist(InStartSocket) ||
		(ResolvedEndSocket != InStartSocket && !InWeaponMesh->DoesSocketExist(ResolvedEndSocket)))
	{
		return false;
	}
	WeaponMesh = InWeaponMesh;
	StartSocket = InStartSocket;
	EndSocket = ResolvedEndSocket;
	Radius = FMath::Max(0.1f, InRadius);
	const float RequestedSpacing = FMath::Max(0.1f, InMaxSampleSpacing);
	MaxSampleSpacing = FMath::Min(RequestedSpacing, Radius);
	if (RequestedSpacing > Radius)
	{
		UE_LOG(LogTemp, Verbose, TEXT("近战轨迹采样间距 %.2f 大于碰撞半径 %.2f，已限制为半径以保持配置采样密度。"),
			RequestedSpacing, Radius);
	}
	SoftQueryBudget = FMath::Max(1, InSoftQueryBudget);
	return true;
}

bool UEscapeMeleeWeaponDetector::ReadCurrentPose(FVector& OutStart, FVector& OutEnd,
	FTransform& OutComponentTransform) const
{
	UMeshComponent* Mesh = WeaponMesh.Get();
	if (!IsValid(Mesh) || !Mesh->DoesSocketExist(StartSocket) ||
		(EndSocket != StartSocket && !Mesh->DoesSocketExist(EndSocket)))
	{
		return false;
	}
	OutComponentTransform = Mesh->GetComponentTransform();
	OutStart = Mesh->GetSocketTransform(StartSocket, RTS_Component).GetLocation();
	OutEnd = (EndSocket == StartSocket)
		? OutStart
		: Mesh->GetSocketTransform(EndSocket, RTS_Component).GetLocation();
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
	bWindowHitHardCap = false;

	// 窗口开启首帧立即执行一次当前刀身姿态检测，避免目标在窗口开启瞬间已处于刀身内却延迟一帧或漏判。
	const FVector InitialStartWorld = PreviousTransform.TransformPosition(PreviousStartLocal);
	const FVector InitialEndWorld = PreviousTransform.TransformPosition(PreviousEndLocal);
	SweepBladeCapsule(InitialStartWorld, InitialEndWorld, InitialStartWorld, InitialEndWorld);
	return IsDetectionActive();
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
	const float MaxSocketRadius = FMath::Max3(FromStartLocal.Size(), FromEndLocal.Size(),
		FMath::Max(ToStartLocal.Size(), ToEndLocal.Size()));
	const float MaxScale = FMath::Max(FromTransform.GetScale3D().GetAbsMax(),
		ToTransform.GetScale3D().GetAbsMax());
	const float LocalSocketTravel = FMath::Max(FVector::Distance(FromStartLocal, ToStartLocal),
		FVector::Distance(FromEndLocal, ToEndLocal));
	const float ScaleTravel = FVector::Distance(FromTransform.GetScale3D(), ToTransform.GetScale3D()) * MaxSocketRadius;
	// 沿刀身使用单次胶囊体 Sweep，时间维度仍按刀尖最大弧长精确细分，并受单帧硬上限保护。
	const float ArcTravel = Translation + Angle * MaxSocketRadius * MaxScale +
		LocalSocketTravel * MaxScale + ScaleTravel;
	const int32 DesiredTimeSteps = FMath::Max(1, FMath::CeilToInt(ArcTravel / MaxSampleSpacing));
	const int32 TimeSteps = FMath::Min(DesiredTimeSteps, MaxFrameQueryHardCap);
	if (DesiredTimeSteps > MaxFrameQueryHardCap)
	{
		bWindowHitHardCap = true;
	}

	FVector PrevStartWorld = FromTransform.TransformPosition(FromStartLocal);
	FVector PrevEndWorld = FromTransform.TransformPosition(FromEndLocal);
	for (int32 TimeIndex = 1; TimeIndex <= TimeSteps; ++TimeIndex)
	{
		if (FrameQueryCount >= MaxFrameQueryHardCap)
		{
			bWindowHitHardCap = true;
			break;
		}
		const float TimeAlpha = static_cast<float>(TimeIndex) / static_cast<float>(TimeSteps);
		FTransform Pose;
		Pose.SetLocation(FMath::Lerp(FromTransform.GetLocation(), ToTransform.GetLocation(), TimeAlpha));
		Pose.SetRotation(FQuat::Slerp(FromTransform.GetRotation(), ToTransform.GetRotation(), TimeAlpha).GetNormalized());
		Pose.SetScale3D(FMath::Lerp(FromTransform.GetScale3D(), ToTransform.GetScale3D(), TimeAlpha));
		const FVector LocalStart = FMath::Lerp(FromStartLocal, ToStartLocal, TimeAlpha);
		const FVector LocalEnd = FMath::Lerp(FromEndLocal, ToEndLocal, TimeAlpha);
		const FVector CurrStartWorld = Pose.TransformPosition(LocalStart);
		const FVector CurrEndWorld = Pose.TransformPosition(LocalEnd);

		SweepBladeCapsule(PrevStartWorld, PrevEndWorld, CurrStartWorld, CurrEndWorld);
		if (!IsDetectionActive())
		{
			return;
		}
		PrevStartWorld = CurrStartWorld;
		PrevEndWorld = CurrEndWorld;
	}
}

void UEscapeMeleeWeaponDetector::SweepBladeCapsule(
	const FVector& PrevStart,
	const FVector& PrevEnd,
	const FVector& CurrStart,
	const FVector& CurrEnd)
{
	UMeshComponent* Mesh = WeaponMesh.Get();
	UWorld* World = Mesh ? Mesh->GetWorld() : nullptr;
	if (!World || !IsDetectionActive())
	{
		return;
	}

	const FVector PrevMid = (PrevStart + PrevEnd) * 0.5f;
	const FVector CurrMid = (CurrStart + CurrEnd) * 0.5f;
	const FVector PrevBladeVec = PrevEnd - PrevStart;
	const FVector CurrBladeVec = CurrEnd - CurrStart;
	const float MaxBladeLen = FMath::Max(PrevBladeVec.Size(), CurrBladeVec.Size());

	FQuat ShapeRotation = FQuat::Identity;
	FCollisionShape Shape;
	if (MaxBladeLen > KINDA_SMALL_NUMBER)
	{
		// 使用中点平均刀身朝向构建对齐 +Z 的胶囊体，单次查询覆盖整段刀锋与半球端帽。
		FVector BladeAxis = (PrevBladeVec + CurrBladeVec).GetSafeNormal();
		if (BladeAxis.IsNearlyZero())
		{
			BladeAxis = CurrBladeVec.GetSafeNormal();
		}
		if (BladeAxis.IsNearlyZero())
		{
			BladeAxis = PrevBladeVec.GetSafeNormal();
		}
		ShapeRotation = BladeAxis.IsNearlyZero()
			? FQuat::Identity
			: FRotationMatrix::MakeFromZ(BladeAxis).ToQuat();
		Shape = FCollisionShape::MakeCapsule(Radius, MaxBladeLen * 0.5f + Radius);
	}
	else
	{
		Shape = FCollisionShape::MakeSphere(Radius);
	}

	FCollisionQueryParams Params(SCENE_QUERY_STAT(EscapeMeleeWeaponTrace), false, Attacker.Get());
	Params.AddIgnoredActor(Attacker.Get());
	// 按 Pawn 对象类型查询而非 ECC_Pawn 通道，避免大体型 Boss 低挥/砸地时被地板 WorldStatic 阻挡截断扫掠。
	FCollisionObjectQueryParams ObjectParams;
	ObjectParams.AddObjectTypesToQuery(ECC_Pawn);
	FVector SweepEnd = CurrMid;
	if (FVector::DistSquared(PrevMid, SweepEnd) < KINDA_SMALL_NUMBER)
	{
		// 首帧原地检测或武器近似纯旋转时添加微小位移，防止 Chaos 对零长度 Sweep 退化漏检。
		SweepEnd += FVector(0.f, 0.f, 0.5f);
	}
	TArray<FHitResult> Hits;
	World->SweepMultiByObjectType(Hits, PrevMid, SweepEnd, ShapeRotation, ObjectParams, Shape, Params);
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
		if (bWindowExceededSoftBudget || bWindowHitHardCap)
		{
			UE_LOG(LogTemp, Warning,
				TEXT("近战检测窗口完成：总查询=%lld，单帧峰值=%d，软预算=%d，硬上限=%d，超软预算=%s，触发硬上限=%s。"),
				WindowQueryCount, PeakFrameQueryCount, SoftQueryBudget, MaxFrameQueryHardCap,
				bWindowExceededSoftBudget ? TEXT("是") : TEXT("否"),
				bWindowHitHardCap ? TEXT("是") : TEXT("否"));
		}
		else
		{
			UE_LOG(LogTemp, Verbose,
				TEXT("近战检测窗口完成：总查询=%lld，单帧峰值=%d，软预算=%d。"),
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
	bWindowHitHardCap = false;
}
