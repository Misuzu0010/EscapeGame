#include "Combat/Attack/EscapeAttackRuntimeComponent.h"

#include "AI/AICharacter_1.h"
#include "AIController.h"
#include "Combat/Attack/EscapeAttackDetector.h"
#include "Combat/Attack/EscapeAttackHitResolver.h"
#include "Combat/Attack/EscapeMeleeWeaponDetector.h"
#include "Combat/GAS/EscapeAbilitySystemComponent.h"
#include "GameFramework/Pawn.h"
#include "GenericTeamAgentInterface.h"
#include "Interfaces/EscapeCombatDamageable.h"
#include "UObject/StrongObjectPtr.h"

UEscapeAttackRuntimeComponent::UEscapeAttackRuntimeComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	// 默认关闭 Tick，仅在至少存在一个活跃检测窗口时按需开启，消除非攻击态空转。
	PrimaryComponentTick.bStartWithTickEnabled = false;
	PrimaryComponentTick.TickGroup = TG_PostPhysics;
}

bool UEscapeAttackRuntimeComponent::AreCombatActorsFriendly(const AActor* Attacker, const AActor* Target)
{
	if (!IsValid(Attacker) || !IsValid(Target))
	{
		return false;
	}
	if (Attacker == Target)
	{
		return true;
	}

	// 1. 优先尊重标准 UE 阵营接口（Actor 或其 Controller 实现 IGenericTeamAgentInterface）。
	const IGenericTeamAgentInterface* AttackerTeam = Cast<IGenericTeamAgentInterface>(Attacker);
	if (!AttackerTeam)
	{
		if (const APawn* AttackerPawn = Cast<APawn>(Attacker))
		{
			AttackerTeam = Cast<IGenericTeamAgentInterface>(AttackerPawn->GetController());
		}
	}
	if (AttackerTeam)
	{
		const ETeamAttitude::Type Attitude = AttackerTeam->GetTeamAttitudeTowards(*Target);
		if (Attitude == ETeamAttitude::Friendly)
		{
			return true;
		}
		if (Attitude == ETeamAttitude::Hostile)
		{
			return false;
		}
	}

	// 2. 默认玩家/敌方阵营兜底：阻止玩家间或 AI 敌人间友军误伤；无阵营测试夹具 Actor 默认允许命中。
	const APawn* AttackerPawn = Cast<APawn>(Attacker);
	const APawn* TargetPawn = Cast<APawn>(Target);
	if (!AttackerPawn || !TargetPawn)
	{
		return false;
	}

	const bool bAttackerIsPlayer = AttackerPawn->IsPlayerControlled();
	const bool bTargetIsPlayer = TargetPawn->IsPlayerControlled();
	if (bAttackerIsPlayer && bTargetIsPlayer)
	{
		return true;
	}

	const bool bAttackerIsEnemy = !bAttackerIsPlayer &&
		(AttackerPawn->IsA<AAICharacter_1>() || Cast<AAIController>(AttackerPawn->GetController()) != nullptr);
	const bool bTargetIsEnemy = !bTargetIsPlayer &&
		(TargetPawn->IsA<AAICharacter_1>() || Cast<AAIController>(TargetPawn->GetController()) != nullptr);
	return bAttackerIsEnemy && bTargetIsEnemy;
}

void UEscapeAttackRuntimeComponent::UpdateTickState()
{
	bool bNeedsTick = false;
	if (!bEndingPlay)
	{
		for (const auto& Pair : ActiveAttacks)
		{
			const UEscapeAttackInstance* Instance = Pair.Value.Get();
			if (!IsValid(Instance))
			{
				continue;
			}
			for (const TObjectPtr<UEscapeAttackDetector>& Detector : Instance->Detectors)
			{
				if (Detector && Detector->IsDetectionActive())
				{
					bNeedsTick = true;
					break;
				}
			}
			if (bNeedsTick)
			{
				break;
			}
		}
	}
	if (IsComponentTickEnabled() != bNeedsTick)
	{
		SetComponentTickEnabled(bNeedsTick);
	}
}

UEscapeMeleeWeaponDetector* UEscapeAttackRuntimeComponent::AcquireMeleeDetector()
{
	while (!PooledMeleeDetectors.IsEmpty())
	{
		UEscapeMeleeWeaponDetector* Candidate = PooledMeleeDetectors.Pop(EAllowShrinking::No).Get();
		if (IsValid(Candidate) && Candidate->GetOuter() == this && !Candidate->IsDetectionActive())
		{
			return Candidate;
		}
	}
	return NewObject<UEscapeMeleeWeaponDetector>(this);
}

void UEscapeAttackRuntimeComponent::ReleaseDetectorToPool(TObjectPtr<UEscapeAttackDetector>& DetectorSlot)
{
	UEscapeAttackDetector* Detector = DetectorSlot.Get();
	DetectorSlot = nullptr;
	if (!IsValid(Detector))
	{
		return;
	}

	TStrongObjectPtr<UEscapeAttackDetector> Guard(Detector);
	if (Detector->IsDetectionActive())
	{
		Detector->StopDetection();
	}

	if (!bEndingPlay && Detector->GetOuter() == this && !Detector->IsDetectionActive())
	{
		if (UEscapeMeleeWeaponDetector* MeleeDetector = Cast<UEscapeMeleeWeaponDetector>(Detector))
		{
			if (PooledMeleeDetectors.Num() < MaxPooledMeleeDetectors && !PooledMeleeDetectors.Contains(MeleeDetector))
			{
				PooledMeleeDetectors.Add(MeleeDetector);
			}
		}
	}
}

void UEscapeAttackRuntimeComponent::ReleaseAllDetectorsToPool(TArray<TObjectPtr<UEscapeAttackDetector>>& Detectors)
{
	if (Detectors.IsEmpty())
	{
		return;
	}
	// 先整体移走数组，避免 StopDetection 回调重入观察到即将释放的旧检测器。
	TArray<TObjectPtr<UEscapeAttackDetector>> Closing = MoveTemp(Detectors);
	Detectors.Reset();
	for (TObjectPtr<UEscapeAttackDetector>& Slot : Closing)
	{
		ReleaseDetectorToPool(Slot);
	}
}

void UEscapeAttackRuntimeComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	// 复制实例强引用，Sweep 回调可能同步结束攻击并修改 ActiveAttacks。
	TArray<TStrongObjectPtr<UEscapeAttackInstance>> Instances;
	Instances.Reserve(ActiveAttacks.Num());
	for (const auto& Pair : ActiveAttacks)
	{
		if (IsValid(Pair.Value))
		{
			Instances.Emplace(Pair.Value.Get());
		}
	}
	for (const TStrongObjectPtr<UEscapeAttackInstance>& Guard : Instances)
	{
		UEscapeAttackInstance* Instance = Guard.Get();
		if (!Instance || !IsAttackActive(Instance->Context.Handle) || Instance->Detectors.IsEmpty())
		{
			continue;
		}
		// 复制本实例的检测器快照，防止第 1 个部位命中触发弹反/取消后直接修改 Instance->Detectors。
		TArray<TStrongObjectPtr<UEscapeAttackDetector>> DetectorGuards;
		DetectorGuards.Reserve(Instance->Detectors.Num());
		for (const TObjectPtr<UEscapeAttackDetector>& Detector : Instance->Detectors)
		{
			if (IsValid(Detector) && Detector->IsDetectionActive())
			{
				DetectorGuards.Emplace(Detector.Get());
			}
		}
		for (const TStrongObjectPtr<UEscapeAttackDetector>& DetectorGuard : DetectorGuards)
		{
			UEscapeAttackDetector* Detector = DetectorGuard.Get();
			if (IsAttackActive(Instance->Context.Handle) && Detector && Detector->IsDetectionActive())
			{
				Detector->TickDetection(DeltaTime);
			}
		}
	}
	UpdateTickState();
}

FEscapeAttackHandle UEscapeAttackRuntimeComponent::CreateAttack(const FEscapeAttackContext& Context,
	int32 SegmentId, FOnEscapeAttackResolved OnResolved, FEscapeAttackTargetGate TargetGate)
{
	if (bEndingPlay || !IsValid(GetOwner()) || Context.Attacker.Get() != GetOwner() ||
		!Context.SourceASC.IsValid() || Context.SourceASC->GetAvatarActor() != GetOwner())
	{
		return FEscapeAttackHandle();
	}
	NextGeneration = NextGeneration == MAX_int32 ? 1 : NextGeneration + 1;
	UEscapeAttackInstance* Instance = NewObject<UEscapeAttackInstance>(this);
	Instance->Context = Context;
	Instance->Context.Handle.InstanceId = FGuid::NewGuid();
	Instance->Context.Handle.SegmentId = SegmentId;
	Instance->Context.Handle.Generation = NextGeneration;
	Instance->OnResolved = MoveTemp(OnResolved);
	Instance->TargetGate = MoveTemp(TargetGate);
	ActiveAttacks.Add(Instance->Context.Handle.InstanceId, Instance);
	return Instance->Context.Handle;
}

UEscapeAttackInstance* UEscapeAttackRuntimeComponent::FindAttack(const FEscapeAttackHandle& Handle) const
{
	if (Handle.IsValid())
	{
		if (const TObjectPtr<UEscapeAttackInstance>* Found = ActiveAttacks.Find(Handle.InstanceId))
		{
			UEscapeAttackInstance* Instance = Found->Get();
			return IsValid(Instance) && Instance->Context.Handle == Handle ? Instance : nullptr;
		}
	}
	return nullptr;
}

bool UEscapeAttackRuntimeComponent::IsAttackActive(const FEscapeAttackHandle& Handle) const
{
	return !bEndingPlay && FindAttack(Handle) != nullptr;
}

int32 UEscapeAttackRuntimeComponent::GetActiveDetectorCount(const FEscapeAttackHandle& Handle) const
{
	const UEscapeAttackInstance* Instance = FindAttack(Handle);
	if (bEndingPlay || !Instance)
	{
		return 0;
	}
	int32 Count = 0;
	for (const TObjectPtr<UEscapeAttackDetector>& Detector : Instance->Detectors)
	{
		if (IsValid(Detector) && Detector->IsDetectionActive())
		{
			++Count;
		}
	}
	return Count;
}

bool UEscapeAttackRuntimeComponent::AttachAndStartDetector(
	const FEscapeAttackHandle& Handle,
	UEscapeAttackDetector* Detector,
	bool bAllowParallel)
{
	UEscapeAttackInstance* Instance = FindAttack(Handle);
	if (bEndingPlay || !Instance || !IsValid(Detector) || Detector->GetOuter() != this || Detector->IsDetectionActive())
	{
		return false;
	}
	if (!bAllowParallel)
	{
		for (const TObjectPtr<UEscapeAttackDetector>& Existing : Instance->Detectors)
		{
			if (Existing && Existing.Get() != Detector && Existing->IsDetectionActive())
			{
				return false;
			}
		}
	}
	// 禁止将已被其他攻击实例占用的检测器跨实例复用。
	for (const auto& Pair : ActiveAttacks)
	{
		if (Pair.Value.Get() != Instance && Pair.Value && Pair.Value->Detectors.Contains(Detector))
		{
			return false;
		}
	}
	if (!bAllowParallel)
	{
		for (int32 Index = Instance->Detectors.Num() - 1; Index >= 0; --Index)
		{
			if (Instance->Detectors[Index].Get() != Detector)
			{
				TObjectPtr<UEscapeAttackDetector> Removed = Instance->Detectors[Index];
				Instance->Detectors.RemoveAtSwap(Index);
				ReleaseDetectorToPool(Removed);
			}
		}
	}
	if (!Instance->Detectors.Contains(Detector))
	{
		Instance->Detectors.Add(Detector);
	}
	const FEscapeAttackContext Snapshot = Instance->Context;
	TStrongObjectPtr<UEscapeAttackDetector> DetectorGuard(Detector);
	const bool bStarted = Detector->StartDetection(this, Snapshot);
	if (!bStarted)
	{
		if (UEscapeAttackInstance* Current = FindAttack(Handle))
		{
			const int32 FoundIndex = Current->Detectors.IndexOfByKey(Detector);
			if (FoundIndex != INDEX_NONE)
			{
				TObjectPtr<UEscapeAttackDetector> FailedSlot = Current->Detectors[FoundIndex];
				Current->Detectors.RemoveAtSwap(FoundIndex);
				ReleaseDetectorToPool(FailedSlot);
			}
		}
		UpdateTickState();
		return false;
	}
	UpdateTickState();
	// Start 内可以同步提交并取消攻击，不跨回调保存 Map 元素引用。
	UEscapeAttackInstance* Current = FindAttack(Handle);
	return Current && Current->Detectors.Contains(Detector);
}

bool UEscapeAttackRuntimeComponent::BeginDetection(const FEscapeAttackHandle& Handle, UEscapeAttackDetector* Detector)
{
	return AttachAndStartDetector(Handle, Detector, false);
}

bool UEscapeAttackRuntimeComponent::AddDetection(const FEscapeAttackHandle& Handle, UEscapeAttackDetector* Detector)
{
	return AttachAndStartDetector(Handle, Detector, true);
}

bool UEscapeAttackRuntimeComponent::StartMeleeWeaponDetectorInternal(const FEscapeAttackHandle& Handle,
	UMeshComponent* WeaponMesh, FName StartSocket, FName EndSocket, float Radius,
	float MaxSampleSpacing, int32 SoftQueryBudget, bool bAllowParallel)
{
	if (!IsAttackActive(Handle) || !IsValid(WeaponMesh))
	{
		return false;
	}
	UEscapeMeleeWeaponDetector* Detector = AcquireMeleeDetector();
	if (!Detector || !Detector->Configure(WeaponMesh, StartSocket, EndSocket, Radius,
		MaxSampleSpacing, SoftQueryBudget))
	{
		if (Detector && !bEndingPlay && PooledMeleeDetectors.Num() < MaxPooledMeleeDetectors &&
			!PooledMeleeDetectors.Contains(Detector))
		{
			PooledMeleeDetectors.Add(Detector);
		}
		UE_LOG(LogTemp, Warning, TEXT("武器/部位轨迹检测未启动：Mesh [%s] 缺少 Socket/骨骼 [%s -> %s]。"),
			*GetNameSafe(WeaponMesh), *StartSocket.ToString(), *EndSocket.ToString());
		return false;
	}
	if (!AttachAndStartDetector(Handle, Detector, bAllowParallel))
	{
		if (!bEndingPlay && !Detector->IsDetectionActive() && PooledMeleeDetectors.Num() < MaxPooledMeleeDetectors &&
			!PooledMeleeDetectors.Contains(Detector))
		{
			PooledMeleeDetectors.Add(Detector);
		}
		return false;
	}
	return true;
}

bool UEscapeAttackRuntimeComponent::BeginMeleeWeaponDetection(const FEscapeAttackHandle& Handle,
	UMeshComponent* WeaponMesh, FName StartSocket, FName EndSocket, float Radius,
	float MaxSampleSpacing, int32 SoftQueryBudget)
{
	return StartMeleeWeaponDetectorInternal(
		Handle, WeaponMesh, StartSocket, EndSocket, Radius, MaxSampleSpacing, SoftQueryBudget, false);
}

bool UEscapeAttackRuntimeComponent::AddMeleeWeaponDetection(const FEscapeAttackHandle& Handle,
	UMeshComponent* WeaponMesh, FName StartSocket, FName EndSocket, float Radius,
	float MaxSampleSpacing, int32 SoftQueryBudget)
{
	return StartMeleeWeaponDetectorInternal(
		Handle, WeaponMesh, StartSocket, EndSocket, Radius, MaxSampleSpacing, SoftQueryBudget, true);
}

void UEscapeAttackRuntimeComponent::EndDetection(const FEscapeAttackHandle& Handle)
{
	if (UEscapeAttackInstance* Instance = FindAttack(Handle))
	{
		ReleaseAllDetectorsToPool(Instance->Detectors);
	}
	UpdateTickState();
}

void UEscapeAttackRuntimeComponent::EndAttack(const FEscapeAttackHandle& Handle)
{
	if (UEscapeAttackInstance* Instance = FindAttack(Handle))
	{
		TStrongObjectPtr<UEscapeAttackInstance> Guard(Instance);
		ActiveAttacks.Remove(Handle.InstanceId);
		Instance->OnResolved.Unbind();
		Instance->TargetGate.Unbind();
		ReleaseAllDetectorsToPool(Instance->Detectors);
	}
	UpdateTickState();
}

void UEscapeAttackRuntimeComponent::EndAllAttacks()
{
	// 先整体移走映射，任一 Stop 回调均看不到本批旧实例。
	TMap<FGuid, TObjectPtr<UEscapeAttackInstance>> Closing = MoveTemp(ActiveAttacks);
	ActiveAttacks.Reset();
	// 局部 Map 不参与 GC；在首个清理回调前强持有整批实例。
	TArray<TStrongObjectPtr<UEscapeAttackInstance>> Guards;
	Guards.Reserve(Closing.Num());
	for (const auto& Pair : Closing)
	{
		Guards.Emplace(Pair.Value.Get());
	}
	for (const auto& Pair : Closing)
	{
		Pair.Value->OnResolved.Unbind();
		Pair.Value->TargetGate.Unbind();
		ReleaseAllDetectorsToPool(Pair.Value->Detectors);
	}
	UpdateTickState();
}

void UEscapeAttackRuntimeComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	bEndingPlay = true;
	EndAllAttacks();
	PooledMeleeDetectors.Reset();
	Super::EndPlay(EndPlayReason);
}

bool UEscapeAttackRuntimeComponent::IsCandidateActive(const FEscapeAttackCandidate& Candidate) const
{
	const UEscapeAttackInstance* Instance = FindAttack(Candidate.Handle);
	if (bEndingPlay || !Instance)
	{
		return false;
	}
	const UObject* SourceObj = Candidate.DetectionSource.Get();
	if (!SourceObj)
	{
		return false;
	}
	for (const TObjectPtr<UEscapeAttackDetector>& Detector : Instance->Detectors)
	{
		if (Detector.Get() == SourceObj)
		{
			return Detector->IsDetectionActive();
		}
	}
	return false;
}

FEscapeAttackResult UEscapeAttackRuntimeComponent::SubmitAttackCandidate(const FEscapeAttackCandidate& Candidate)
{
	return ResolveCandidateInternal(Candidate, true);
}

FEscapeAttackResult UEscapeAttackRuntimeComponent::SubmitDirectHitCandidate(
	const FEscapeAttackHandle& Handle,
	const FHitResult& Hit)
{
	FEscapeAttackCandidate Candidate;
	Candidate.Handle = Handle;
	Candidate.Hit = Hit;
	return ResolveCandidateInternal(Candidate, false);
}

FEscapeAttackResult UEscapeAttackRuntimeComponent::ResolveCandidateInternal(
	const FEscapeAttackCandidate& Candidate,
	bool bRequireActiveDetector)
{
	FEscapeAttackResult Result;
	Result.Handle = Candidate.Handle;
	Result.Target = Candidate.Hit.GetActor();
	const auto IsStillActive = [this, &Candidate, bRequireActiveDetector]() -> bool
	{
		return IsValid(this) && (bRequireActiveDetector
			? IsCandidateActive(Candidate)
			: IsAttackActive(Candidate.Handle));
	};

	if (!IsStillActive())
	{
		Result.Resolution = EEscapeAttackResolution::Cancelled;
		return Result;
	}
	UEscapeAttackInstance* Instance = FindAttack(Candidate.Handle);
	TStrongObjectPtr<UEscapeAttackInstance> Guard(Instance);
	// 上下文和门禁均复制后调用，避免取消时 Unbind 正在执行的委托。
	const FEscapeAttackContext Context = Instance->Context;
	const FEscapeAttackTargetGate TargetGate = Instance->TargetGate;
	Result.ActionTag = Context.ActionTag;
	AActor* Target = Candidate.Hit.GetActor();
	if (!IsValid(Target) || Target == Context.Attacker.Get() ||
		AreCombatActorsFriendly(Context.Attacker.Get(), Target) ||
		!Target->Implements<UEscapeCombatDamageable>() ||
		(Context.bRestrictToTarget && Context.RestrictedTarget.Get() != Target))
	{
		return Result;
	}
	const TObjectKey<AActor> TargetKey(Target);
	if (Instance->SubmittedTargets.Contains(TargetKey))
	{
		Result.Resolution = EEscapeAttackResolution::Duplicate;
		return Result;
	}
	// 门禁也是外部回调，先占住本目标，防止门禁递归提交同一个目标。
	Instance->SubmittedTargets.Add(TargetKey);
	if (TargetGate.IsBound() && !TargetGate.Execute(Target))
	{
		Instance->SubmittedTargets.Remove(TargetKey);
		return Result;
	}
	if (!IsStillActive() || !IsValid(Target))
	{
		Result.Resolution = EEscapeAttackResolution::Cancelled;
		return Result;
	}
	Result = FEscapeAttackHitResolver::Resolve(Context, Candidate, IsStillActive);
	if (IsAttackActive(Candidate.Handle))
	{
		const FOnEscapeAttackResolved Callback = Instance->OnResolved;
		Callback.ExecuteIfBound(Result);
	}
	return Result;
}
