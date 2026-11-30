#include "Combat/GAS/EscapeCombatTraceLibrary.h"

#include "DrawDebugHelpers.h"
#include "Engine/World.h"

bool UEscapeCombatTraceLibrary::SweepCombatTargets(
	UWorld* World,
	AActor* IgnoredActor,
	const FVector& Start,
	const FVector& End,
	float Radius,
	TArray<FHitResult>& OutHits)
{
	OutHits.Reset();
	if (!World)
	{
		UE_LOG(LogTemp, Warning, TEXT("Combat Trace 失败：World 为空。"));
		return false;
	}

	// 关闭复杂碰撞并忽略攻击者自身；对象查询只考虑 Pawn，减少无关场景命中。
	FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(EscapeCombatTrace), false, IgnoredActor);
	FCollisionObjectQueryParams ObjectParams;
	ObjectParams.AddObjectTypesToQuery(ECC_Pawn);
	const FCollisionShape Shape = FCollisionShape::MakeSphere(FMath::Max(0.01f, Radius));
	return World->SweepMultiByObjectType(
		OutHits,
		Start,
		End,
		FQuat::Identity,
		ObjectParams,
		Shape,
		QueryParams);
}
