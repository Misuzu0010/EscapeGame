// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "InteractComponent.generated.h"

DECLARE_LOG_CATEGORY_EXTERN(LogEscapeInteraction, Log, All);

class AActor;
struct FInputActionValue;

DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnRequestToggleInventory);

/**
 * 角色世界交互组件。
 * 统一通过球形通道扫描发现周围实现 IInteractableInterface（及兼容 IPickupInterface）的候选对象，
 * 按准入条件、距离与朝向优先级排序后派发交互。
 */
UCLASS(ClassGroup = (Custom), meta = (BlueprintSpawnableComponent))
class ESCAPEGAME_API UInteractComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UInteractComponent();

protected:
	virtual void BeginPlay() override;

public:
	/** 球形交互扫描半径（厘米），决定玩家可触发世界交互的有效距离。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Interact", meta = (ClampMin = "10.0", DisplayName = "交互扫描半径"))
	float InteractRadius = 150.0f;

	/** 增强输入回调入口（例如按下 E 键），委托给 TryInteract 执行交互。 */
	UFUNCTION()
	void OnInteract(const FInputActionValue& Value);

	/** 执行交互扫描并在成功消费某个拾取物或世界机关的交互时返回 true（经由 Arbiter 门禁校验）。 */
	UFUNCTION(BlueprintCallable, Category = "Interact")
	bool TryInteract();

	/** 在交互半径内筛选通过准入校验且优先级最高的交互对象；无有效候选时返回 nullptr。 */
	UFUNCTION(BlueprintCallable, Category = "Interact")
	AActor* FindBestInteractableActor() const;

	/** 请求切换背包界面的事件，由 PlayerController 订阅以解耦组件与 UI。 */
	UPROPERTY(BlueprintAssignable, meta = (DisplayName = "切换背包请求事件"))
	FOnRequestToggleInventory OnRequestToggleInventory;

	/** 广播切换背包界面请求。 */
	UFUNCTION()
	void RequestToggleInventory();

	/** 判断候选对象是否实现了交互/拾取接口且对指定交互者满足准入条件。 */
	static bool IsCandidateInteractable(AActor* Candidate, AActor* Interactor);

	/** 按到起点距离平方升序排序；距离接近时以朝向点积降序作为确定性决胜条件。 */
	static void SortInteractableCandidates(const FVector& OriginLocation, const FVector& ForwardDirection, TArray<AActor*>& InOutCandidates);

private:
	/** 使用 ECC_WorldDynamic 球扫采集去重并通过准入校验的候选对象，按优先级升序输出。 */
	void GatherSortedInteractableCandidates(TArray<AActor*>& OutCandidates) const;
};
