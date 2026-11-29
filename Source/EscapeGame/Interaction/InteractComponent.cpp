// Fill out your copyright notice in the Description page of Project Settings.


#include "Interaction/InteractComponent.h"
#include "Combat/FSM/CombatActionArbiterComponent.h"
#include "GameFramework/Actor.h"
#include "GameFramework/PlayerController.h" // 必须加！不然不认识 PC
#include "Blueprint/UserWidget.h"           // 必须加！不然不认识 CreateWidget
#include "Kismet/GameplayStatics.h"
#include "Interfaces/PickupInterface.h"
#include "GameFramework/Controller.h"
#include"Collision.h"
#include "Engine/World.h"
#include "Interfaces/InteractableInterface.h"
#include "Engine/EngineTypes.h"

// Sets default values for this component's properties
UInteractComponent::UInteractComponent()
{
	// Set this component to be initialized when the game starts, and to be ticked every frame.  You can turn these features
	// off to improve performance if you don't need them.
	PrimaryComponentTick.bCanEverTick = false;

	// ...
}


// Called when the game starts
void UInteractComponent::BeginPlay()
{
	Super::BeginPlay();


}


// Called every frame
void UInteractComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	//Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	// ...
}


void UInteractComponent::OnInteract(const FInputActionValue& Value)
{
	TryInteract();
}

bool UInteractComponent::TryInteract()
{
	// --- 1. 准备参数与仲裁门禁 ---
	AActor* MyOwner = GetOwner();
	if (!MyOwner)
	{
		UE_LOG(LogTemp, Warning, TEXT("交互失败：InteractComponent 没有 Owner，无法执行 Sphere Sweep。"));
		return false;
	}
	if (const UCombatActionArbiterComponent* Arbiter = MyOwner->FindComponentByClass<UCombatActionArbiterComponent>();
		Arbiter && !Arbiter->CanInteract())
	{
		return false;
	}

	UE_LOG(LogTemp, Warning, TEXT("香子兰收到指令：正在尝试交互！"));

	FVector Start = MyOwner->GetActorLocation();
	FVector End = Start;
	FCollisionShape Shape = FCollisionShape::MakeSphere(150.0f);
	FCollisionQueryParams Params;
	Params.AddIgnoredActor(MyOwner);
	TArray<FHitResult> OutHits;

	bool bHit = GetWorld() && GetWorld()->SweepMultiByChannel(
		OutHits,
		Start,
		End,
		FQuat::Identity,
		ECC_WorldDynamic,
		Shape,
		Params
	);

	bool bInteracted = false;
	if (bHit)
	{
		for (const FHitResult& Hit : OutHits)
		{
			AActor* HitActor = Hit.GetActor();
			if (!HitActor)
			{
				continue;
			}
			UE_LOG(LogTemp, Warning, TEXT("香子兰看到了: %s"), *HitActor->GetName());

			if (HitActor->Implements<UPickupInterface>())
			{
				if (APawn* PawnOwner = Cast<APawn>(MyOwner))
				{
					IPickupInterface::Execute_AttemptPickUp(HitActor, PawnOwner);
					UE_LOG(LogTemp, Warning, TEXT("香子兰帮你摸到了: %s"), *HitActor->GetName());
					bInteracted = true;
					break;
				}
				UE_LOG(LogTemp, Warning, TEXT("拾取交互失败：Owner=%s 不是 Pawn，无法作为拾取发起者。"), *GetNameSafe(MyOwner));
			}
			else if (HitActor->Implements<UInteractableInterface>())
			{
				if (APawn* PawnOwner = Cast<APawn>(MyOwner))
				{
					bInteracted = IInteractableInterface::Execute_Interact(HitActor, PawnOwner);
				}
				else
				{
					UE_LOG(LogTemp, Warning, TEXT("通用交互失败：Owner=%s 不是 Pawn，无法传给交互对象 %s。"),
						*GetNameSafe(MyOwner),
						*GetNameSafe(HitActor));
				}
				break;
			}
		}
	}

	return bInteracted;
}

void UInteractComponent::RequestToggleInventory()
{
	// 我不管UI怎么开，我只管喊一声
	if (OnRequestToggleInventory.IsBound()) 
	{
		OnRequestToggleInventory.Broadcast();
	}
}
