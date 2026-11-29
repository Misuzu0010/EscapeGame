// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "InteractComponent.generated.h"
struct FInputActionValue;



DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnRequestToggleInventory);

UCLASS( ClassGroup=(Custom), meta=(BlueprintSpawnableComponent) )
class ESCAPEGAME_API UInteractComponent : public UActorComponent
{
	GENERATED_BODY()

public:	
	// Sets default values for this component's properties
	UInteractComponent();

protected:
	// Called when the game starts
	virtual void BeginPlay() override;

public:	
	// Called every frame
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	// 2. 声明回调函数 (按下 E 时执行的逻辑)
	UFUNCTION()
	void OnInteract(const FInputActionValue& Value);

	/** 执行交互扫描并在成功命中拾取物或交互机关时返回 true（经由 Arbiter 校验）。 */
	UFUNCTION(BlueprintCallable, Category = "Interact")
	bool TryInteract();

	UPROPERTY(BlueprintAssignable, meta = (DisplayName = "切换背包请求事件"))
	FOnRequestToggleInventory OnRequestToggleInventory;

	UFUNCTION()
	void RequestToggleInventory();


		
};
