// Fill out your copyright notice in the Description page of Project Settings.


#include "Character/Components/AttributeComponent.h"

// Sets default values for this component's properties
UAttributeComponent::UAttributeComponent()
{
	// Set this component to be initialized when the game starts, and to be ticked every frame.  You can turn these features
	// off to improve performance if you don't need them.
	PrimaryComponentTick.bCanEverTick = false;
	

	// ...
}


// Called when the game starts
void UAttributeComponent::BeginPlay()
{
	Super::BeginPlay();
	


	// ...
	
}


// Called every frame
void UAttributeComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	// ...
}

void UAttributeComponent::ApplyHealthChange(float Delta)
{
	CurrentHealth = FMath::Clamp(CurrentHealth + Delta, 0.0f, MaxHealth);
	if (CurrentHealth > MaxHealth)CurrentHealth = MaxHealth;

	if (OnHealthChanged.IsBound()) 
	{
		OnHealthChanged.Broadcast(CurrentHealth, MaxHealth);
	}
	
	
}

void UAttributeComponent::SynchronizeHealthMirror(float NewCurrentHealth, float NewMaxHealth)
{
	MaxHealth = FMath::Max(0.f, NewMaxHealth);
	CurrentHealth = FMath::Clamp(NewCurrentHealth, 0.f, MaxHealth);

	if (OnHealthChanged.IsBound())
	{
		OnHealthChanged.Broadcast(CurrentHealth, MaxHealth);
	}
}

float UAttributeComponent::GetCurrentHealthPercent() const 
{
	return(MaxHealth > 0.0f) ? (CurrentHealth / MaxHealth) : 0.0f;
}

bool UAttributeComponent::IsFullHealth() const 
{
	return FMath::IsNearlyEqual(CurrentHealth, MaxHealth);
}
