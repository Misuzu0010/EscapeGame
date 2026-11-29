// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "UObject/Interface.h"
#include "InteractableInterface.generated.h"

class AActor;
class APawn;

// This class does not need to be modified.
UINTERFACE(MinimalAPI)
class UInteractableInterface : public UInterface
{
	GENERATED_BODY()
};

/**
 * 统一世界交互接口。
 * 门、NPC、世界拾取物及其他交互机关均应实现此接口，由 UInteractComponent 统一发现与调度。
 */
class ESCAPEGAME_API IInteractableInterface
{
	GENERATED_BODY()

public:
	/** 执行交互行为；返回 true 表示本次交互已被成功消费。 */
	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category = "Interaction")
	bool Interact(APawn* InstigatorPawn);
	/** 默认 C++ 兜底实现，防止未重写类触发 UHT 内联桩冲突。 */
	virtual bool Interact_Implementation(APawn* InstigatorPawn);

	/** 检查指定交互者当前是否满足交互准入条件。 */
	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category = "Interaction")
	bool CanInteract(AActor* Interactor) const;
	/** 默认 C++ 兜底实现：交互者有效即允许交互，修复 BlueprintNativeEvent 默认返回 false 陷阱。 */
	virtual bool CanInteract_Implementation(AActor* Interactor) const;

	/** 获取面向 UI 的本地化交互提示文本；不可交互时应返回空文本。 */
	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category = "Interaction")
	FText GetInteractText(AActor* Interactor) const;
	/** 默认 C++ 兜底实现：返回空文本。 */
	virtual FText GetInteractText_Implementation(AActor* Interactor) const;
};
