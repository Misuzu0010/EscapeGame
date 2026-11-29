#include "Combat/EscapeCombatComponent.h"

#include "GameFramework/Character.h"

// 旧 UEscapeCombatComponent 已整体退役并由 4 层 FSM + GAS + UEscapeAttackRuntimeComponent 替代；
// 本文件仅保留安全空桩实现以保证旧蓝图/资产反序列化与符号链接零断裂。
UEscapeCombatComponent::UEscapeCombatComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

void UEscapeCombatComponent::BeginPlay()
{
	Super::BeginPlay();
	OwnerCharacter = Cast<ACharacter>(GetOwner());
}

void UEscapeCombatComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	Super::EndPlay(EndPlayReason);
}

void UEscapeCombatComponent::TryPlayActionByTag(FGameplayTag ActionTag) {}
void UEscapeCombatComponent::DoAttackTrace(FName DamageSourceBone) {}
bool UEscapeCombatComponent::CommitNextLightCombo() { return false; }
void UEscapeCombatComponent::CheckCombo() {}
void UEscapeCombatComponent::BeginComboWindow() {}
void UEscapeCombatComponent::TickComboWindow() {}
void UEscapeCombatComponent::EndComboWindow() {}
void UEscapeCombatComponent::BeginOrUpdateChargedAttack() {}
void UEscapeCombatComponent::ReleaseChargedAttack() {}
void UEscapeCombatComponent::RequestLightAttack() {}
void UEscapeCombatComponent::BeginAttackTrace(FName DamageSourceBone) {}
void UEscapeCombatComponent::TickAttackTrace(FName DamageSourceBone) {}
void UEscapeCombatComponent::EndAttackTrace() {}
bool UEscapeCombatComponent::GetCurrentTracePoints(FName DamageSourceBone, FVector& OutStart, FVector& OutEnd) const
{
	OutStart = FVector::ZeroVector;
	OutEnd = FVector::ZeroVector;
	return false;
}
void UEscapeCombatComponent::SweepAttackSegment(const FVector& TraceStart, const FVector& TraceEnd) {}
void UEscapeCombatComponent::ProcessAttackHit(const FHitResult& Hit, const FCombatActionDefinition& ActionDef, FGameplayTag DamageTypeTag) {}
void UEscapeCombatComponent::BeginCombatWindow(ECombatWindowType WindowType) {}
void UEscapeCombatComponent::EndCombatWindow(ECombatWindowType WindowType) {}
void UEscapeCombatComponent::BroadcastComboChange(int32 NewCount) {}
void UEscapeCombatComponent::Input_AttackStarted() {}
void UEscapeCombatComponent::Input_AttackCompleted() {}
void UEscapeCombatComponent::HandleAttackHoldThresholdReached() {}
void UEscapeCombatComponent::SetEquippedWeapon(UWeaponDefinition* WeaponDef, UMeshComponent* WeaponMesh) {}
void UEscapeCombatComponent::ClearEquippedWeapon() {}
void UEscapeCombatComponent::BufferCombatInput(ECombatBufferedInput Input) {}
void UEscapeCombatComponent::ClearBufferedInput() {}
void UEscapeCombatComponent::TryConsumeBufferedInput() {}
bool UEscapeCombatComponent::TryPlayActionByTagInternal(FGameplayTag ActionTag) { return false; }
bool UEscapeCombatComponent::CanStartCombatAction(FGameplayTag ActionTag, FString* OutFailReason) const { return false; }
void UEscapeCombatComponent::HandleAttackMontageEnded(UAnimMontage* Montage, bool bInterrupted) {}
ACharacter* UEscapeCombatComponent::GetOwnerCharacter() const { return Cast<ACharacter>(GetOwner()); }
