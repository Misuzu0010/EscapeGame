// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Engine/TimerHandle.h"
#include "InteractComponent.generated.h"

DECLARE_LOG_CATEGORY_EXTERN(LogEscapeInteraction, Log, All);

class AActor;
struct FInputActionValue;

DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnRequestToggleInventory);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnFocusedInteractableChanged, AActor*, NewTarget, const FText&, PromptText);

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
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

public:
	/** 球形交互扫描半径（厘米），决定玩家可触发世界交互的有效距离。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Interact", meta = (ClampMin = "10.0", DisplayName = "交互扫描半径"))
	float InteractRadius = 150.0f;

	/** 本地玩家 HUD 交互提示低频扫描间隔（秒）。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Interact", meta = (ClampMin = "0.02", DisplayName = "交互提示扫描周期"))
	float FocusScanInterval = 0.1f;

	/** 增强输入回调入口（例如按下 E 键），委托给 TryInteract 执行交互。 */
	UFUNCTION()
	void OnInteract(const FInputActionValue& Value);

	/** 执行交互扫描并在成功消费某个拾取物或世界机关的交互时返回 true（经由 Arbiter 门禁校验）。 */
	UFUNCTION(BlueprintCallable, Category = "Interact")
	bool TryInteract();

	/** 在交互半径内筛选通过准入校验且优先级最高的交互对象；无有效候选时返回 nullptr。 */
	UFUNCTION(BlueprintCallable, Category = "Interact")
	AActor* FindBestInteractableActor() const;

	/** 立即执行一次交互焦点扫描并在目标或提示文案变化时广播给 HUD。 */
	UFUNCTION(BlueprintCallable, Category = "Interact")
	void RefreshFocusedInteractableNow();

	/** 获取当前缓存的最佳交互目标。 */
	UFUNCTION(BlueprintPure, Category = "Interact")
	AActor* GetFocusedInteractableActor() const { return CachedFocusedActor.Get(); }

	/** 获取当前缓存的交互提示文案。 */
	UFUNCTION(BlueprintPure, Category = "Interact")
	FText GetFocusedInteractPrompt() const { return CachedFocusedPrompt; }

	/** 当前最佳交互目标或其提示文案变化时广播，供 HUD 交互提示条订阅。 */
	UPROPERTY(BlueprintAssignable, Category = "Interact", meta = (DisplayName = "交互焦点变化事件"))
	FOnFocusedInteractableChanged OnFocusedInteractableChanged;

	/** 请求切换背包界面的事件，由 PlayerController 订阅以解耦组件与 UI。 */
	UPROPERTY(BlueprintAssignable, meta = (DisplayName = "切换背包请求事件"))
	FOnRequestToggleInventory OnRequestToggleInventory;

	/** 广播切换背包界面请求。 */
	UFUNCTION()
	void RequestToggleInventory();

	/** 判断候选对象是否实现了交互/拾取接口且对指定交互者满足准入条件。 */
	static bool IsCandidateInteractable(AActor* Candidate, AActor* Interactor);

	/** 读取候选对象的本地化交互提示文案（优先 IInteractableInterface::GetInteractText，回退 IPickupInterface::GetPickUpText）。 */
	static FText GetCandidateInteractPrompt(AActor* Candidate, AActor* Interactor);

	/** 按到起点距离平方升序排序；距离接近时以朝向点积降序作为确定性决胜条件。 */
	static void SortInteractableCandidates(const FVector& OriginLocation, const FVector& ForwardDirection, TArray<AActor*>& InOutCandidates);

private:
	/** 使用 ECC_WorldDynamic 球扫采集去重并通过准入校验的候选对象，按优先级升序输出。 */
	void GatherSortedInteractableCandidates(TArray<AActor*>& OutCandidates) const;

	/** 启动本地玩家定时交互焦点扫描。 */
	void StartFocusScanTimer();

	/** 清理交互焦点扫描定时器。 */
	void ClearFocusScanTimer();

	FTimerHandle FocusScanTimerHandle;
	TWeakObjectPtr<AActor> CachedFocusedActor;
	FText CachedFocusedPrompt;
};
