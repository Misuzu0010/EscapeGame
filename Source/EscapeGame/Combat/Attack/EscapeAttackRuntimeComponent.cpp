#include "Combat/Attack/EscapeAttackRuntimeComponent.h"

#include "Combat/Attack/EscapeAttackDetector.h"
#include "Combat/Attack/EscapeMeleeWeaponDetector.h"
#include "Combat/Attack/EscapeAttackHitResolver.h"
#include "Combat/GAS/EscapeAbilitySystemComponent.h"
#include "Interfaces/EscapeCombatDamageable.h"
#include "UObject/StrongObjectPtr.h"

UEscapeAttackRuntimeComponent::UEscapeAttackRuntimeComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = true;
	PrimaryComponentTick.TickGroup = TG_PostPhysics;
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
		if (Instance && IsAttackActive(Instance->Context.Handle) && Instance->Detector && Instance->Detector->IsDetectionActive())
		{
			Instance->Detector->TickDetection(DeltaTime);
		}
	}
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

bool UEscapeAttackRuntimeComponent::BeginDetection(const FEscapeAttackHandle& Handle, UEscapeAttackDetector* Detector)
{
	UEscapeAttackInstance* Instance = FindAttack(Handle);
	if (bEndingPlay || !Instance || !IsValid(Detector) || Detector->GetOuter() != this || Detector->IsDetectionActive() ||
		(Instance->Detector && Instance->Detector != Detector && Instance->Detector->IsDetectionActive()))
	{
		return false;
	}
	// 同一攻击可在多个动画窗口间替换已停止的检测器；命中去重仍留在攻击实例中。
	for (const auto& Pair : ActiveAttacks)
	{
		if (Pair.Value.Get() != Instance && Pair.Value->Detector == Detector)
		{
			return false;
		}
	}
	Instance->Detector = Detector;
	const FEscapeAttackContext Snapshot = Instance->Context;
	TStrongObjectPtr<UEscapeAttackDetector> DetectorGuard(Detector);
	const bool bStarted = Detector->StartDetection(this, Snapshot);
	// Start 内可以同步提交并取消攻击，不跨回调保存 Map 元素引用。
	return bStarted && IsAttackActive(Handle) && FindAttack(Handle)->Detector == Detector;
}

bool UEscapeAttackRuntimeComponent::BeginMeleeWeaponDetection(const FEscapeAttackHandle& Handle,
	UMeshComponent* WeaponMesh, FName StartSocket, FName EndSocket, float Radius,
	float MaxSampleSpacing, int32 SoftQueryBudget)
{
	if (!IsAttackActive(Handle) || !IsValid(WeaponMesh))
	{
		return false;
	}
	UEscapeMeleeWeaponDetector* Detector = NewObject<UEscapeMeleeWeaponDetector>(this);
	if (!Detector || !Detector->Configure(WeaponMesh, StartSocket, EndSocket, Radius,
		MaxSampleSpacing, SoftQueryBudget))
	{
		UE_LOG(LogTemp, Warning, TEXT("武器轨迹检测未启动：Mesh 或 Start/End Socket 配置无效。"));
		return false;
	}
	return BeginDetection(Handle, Detector);
}

void UEscapeAttackRuntimeComponent::EndDetection(const FEscapeAttackHandle& Handle)
{
	if (UEscapeAttackInstance* Instance = FindAttack(Handle))
	{
		if (UEscapeAttackDetector* Detector = Instance->Detector)
		{
			Detector->StopDetection();
		}
	}
}

void UEscapeAttackRuntimeComponent::EndAttack(const FEscapeAttackHandle& Handle)
{
	if (UEscapeAttackInstance* Instance = FindAttack(Handle))
	{
		TStrongObjectPtr<UEscapeAttackInstance> Guard(Instance);
		ActiveAttacks.Remove(Handle.InstanceId);
		Instance->OnResolved.Unbind();
		Instance->TargetGate.Unbind();
		if (Instance->Detector)
		{
			Instance->Detector->StopDetection();
		}
	}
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
		if (Pair.Value->Detector)
		{
			Pair.Value->Detector->StopDetection();
		}
	}
}

void UEscapeAttackRuntimeComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	bEndingPlay = true;
	EndAllAttacks();
	Super::EndPlay(EndPlayReason);
}

bool UEscapeAttackRuntimeComponent::IsCandidateActive(const FEscapeAttackCandidate& Candidate) const
{
	const UEscapeAttackInstance* Instance = FindAttack(Candidate.Handle);
	return !bEndingPlay && Instance && Instance->Detector && Instance->Detector->IsDetectionActive() &&
		Instance->Detector.Get() == Candidate.DetectionSource.Get();
}

FEscapeAttackResult UEscapeAttackRuntimeComponent::SubmitAttackCandidate(const FEscapeAttackCandidate& Candidate)
{
	FEscapeAttackResult Result;
	Result.Handle = Candidate.Handle;
	Result.Target = Candidate.Hit.GetActor();
	if (!IsCandidateActive(Candidate))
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
	if (!IsCandidateActive(Candidate) || !IsValid(Target))
	{
		Result.Resolution = EEscapeAttackResolution::Cancelled;
		return Result;
	}
	Result = FEscapeAttackHitResolver::Resolve(Context, Candidate, [this, &Candidate]()
	{
		return IsValid(this) && IsCandidateActive(Candidate);
	});
	if (IsAttackActive(Candidate.Handle))
	{
		const FOnEscapeAttackResolved Callback = Instance->OnResolved;
		Callback.ExecuteIfBound(Result);
	}
	return Result;
}
