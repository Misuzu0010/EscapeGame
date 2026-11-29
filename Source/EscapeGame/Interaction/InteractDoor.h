// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Interfaces/InteractableInterface.h"
#include "Inventory/ItemData.h"
#include "InteractDoor.generated.h"

class UStaticMeshComponent;

/**
 * 可交互门机关 Actor。
 * 支持无锁直接开启与钥匙校验开启；已开启状态会拦截重复交互，避免重复扣减钥匙。
 */
UCLASS()
class ESCAPEGAME_API AInteractDoor : public AActor, public IInteractableInterface
{
	GENERATED_BODY()

public:
	AInteractDoor();

protected:
	/** 按需延迟绑定门体静态网格，避免在构造函数改动根组件层级破坏关卡已摆放实例的变换。 */
	virtual void BeginPlay() override;

public:
	/** 门体静态网格组件引用（不在构造函数创建子对象，由蓝图挂载并在 BeginPlay 兜底查找）。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Components", meta = (DisplayName = "门网格组件"))
	TObjectPtr<UStaticMeshComponent> DoorMesh = nullptr;

	/** 开门所需钥匙物品数据；ID 为空表示无锁门。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Door Logic", meta = (DisplayName = "所需钥匙数据"))
	FItemData RequireKeyID;

	/** 开门成功后是否消耗一把对应钥匙。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Door Logic", meta = (DisplayName = "消耗钥匙"))
	bool bConsumeKey = true;

	/** 门当前是否已处于打开状态。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Door Logic", meta = (DisplayName = "已打开"))
	bool bIsOpen = false;

	/** 该门是否允许被交互（例如纯装饰门可设为 false）。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Door Logic", meta = (DisplayName = "允许交互"))
	bool bIsInteractable = true;

	// --- IInteractableInterface 统一交互接口实现 ---
	virtual bool Interact_Implementation(APawn* InstigatorPawn) override;
	virtual bool CanInteract_Implementation(AActor* Interactor) const override;
	virtual FText GetInteractText_Implementation(AActor* Interactor) const override;

	/** 蓝图事件：开门成功时触发（用于驱动门板旋转动画与音效）。 */
	UFUNCTION(BlueprintImplementableEvent)
	void OnDoorOpen();

	/** 蓝图事件：缺少所需钥匙时触发（用于播放门被锁住的反馈动画与提示）。 */
	UFUNCTION(BlueprintImplementableEvent)
	void OnDoorLocked();
};
