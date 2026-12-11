#pragma once

#include "CoreMinimal.h"
#include "GameplayTagContainer.h"
#include "Interaction/InteractDoor.h"
#include "BossArenaGate.generated.h"

class ABossArenaGate;
class UBoxComponent;
class USceneComponent;
class UStaticMeshComponent;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnBossArenaGateUnlocked, ABossArenaGate*, UnlockedGate);

/**
 * 防软锁首领竞技场大门 Actor。
 * 彻底解耦「永久钥匙解锁态（bGateUnlocked / DoorBlockingBox）」与「战斗雾墙态（bCombatBarrierActive / CombatBarrierBox）」，
 * 确保玩家耗钥开门后即便 Boss 战败撤回，雾墙降下而大门保持永久解锁，绝不要求二次寻找钥匙。
 */
UCLASS()
class ESCAPEGAME_API ABossArenaGate : public AInteractDoor
{
	GENERATED_BODY()

public:
	ABossArenaGate();

protected:
	/** 从单局全局旗标同步已解锁态，并初始化物理阻挡盒与战斗雾墙显隐。 */
	virtual void BeginPlay() override;

public:
	/** 拱门根场景组件。 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components", meta = (DisplayName = "根节点"))
	TObjectPtr<USceneComponent> GateRoot = nullptr;

	/** 未解锁阶段阻挡玩家通行的门体碰撞盒；永久解锁后关闭碰撞。 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components", meta = (DisplayName = "锁门阻挡盒"))
	TObjectPtr<UBoxComponent> DoorBlockingBox = nullptr;

	/** 供 UInteractComponent（ECC_WorldDynamic）球扫发现的交互检测盒。 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components", meta = (DisplayName = "交互检测盒"))
	TObjectPtr<UBoxComponent> InteractBox = nullptr;

	/** Boss 战期间激活的战斗雾墙碰撞盒（仅在 bCombatBarrierActive=true 时阻挡 Pawn）。 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components", meta = (DisplayName = "战斗雾墙阻挡盒"))
	TObjectPtr<UBoxComponent> CombatBarrierBox = nullptr;

	/** Boss 战期间显示的雾墙视觉网格（零碰撞，忽略相机通道）。 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components", meta = (DisplayName = "战斗雾墙网格"))
	TObjectPtr<UStaticMeshComponent> CombatBarrierVisualMesh = nullptr;

	/** 永久解锁后写入 UDialogueQuestSubsystem::GlobalFlagMap 的旗标（默认 Flag.Altus.BossGateUnlocked）。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BossGate", meta = (DisplayName = "解锁状态旗标"))
	FGameplayTag PersistenceFlagID;

	/** 永久解锁后广播给任务系统的世界事件标签（默认 WorldEvent.Altus.BossGateUnlocked）。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BossGate", meta = (DisplayName = "解锁世界事件标签"))
	FGameplayTag OnUnlockedWorldEventTag;

	/** 门未解锁时的自定义交互提示文本（留空使用默认文案）。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BossGate", meta = (DisplayName = "交互提示文本"))
	FText LockedInteractPromptText;

	/** 门完成永久解锁时广播的事件。 */
	UPROPERTY(BlueprintAssignable, Category = "BossGate", meta = (DisplayName = "拱门永久解锁事件"))
	FOnBossArenaGateUnlocked OnGateUnlocked;

	/** 独立切换战斗雾墙激活状态；严格不修改 bGateUnlocked / bIsOpen / DoorBlockingBox。 */
	UFUNCTION(BlueprintCallable, Category = "BossGate")
	void SetCombatBarrierActive(bool bActive);

	/** 查询拱门是否已完成永久钥匙解锁。 */
	UFUNCTION(BlueprintPure, Category = "BossGate")
	bool IsGateUnlocked() const { return bGateUnlocked; }

	/** 查询战斗雾墙当前是否处于封锁激活状态。 */
	UFUNCTION(BlueprintPure, Category = "BossGate")
	bool IsCombatBarrierActive() const { return bCombatBarrierActive; }

	// --- IInteractableInterface 统一交互接口重写 ---
	virtual bool Interact_Implementation(APawn* InstigatorPawn) override;
	virtual bool CanInteract_Implementation(AActor* Interactor) const override;
	virtual FText GetInteractText_Implementation(AActor* Interactor) const override;

private:
	/** 同步锁门阻挡盒碰撞状态。 */
	void SyncDoorBlockingCollision();

	/** 同步战斗雾墙碰撞与视觉网格显隐。 */
	void SyncCombatBarrierState();

	/** 门是否已完成永久解锁（与战斗雾墙正交）。 */
	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Category = "BossGate", meta = (AllowPrivateAccess = "true", DisplayName = "已永久解锁"))
	bool bGateUnlocked = false;

	/** 战斗雾墙当前是否激活。 */
	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Category = "BossGate", meta = (AllowPrivateAccess = "true", DisplayName = "战斗雾墙激活"))
	bool bCombatBarrierActive = false;
};
