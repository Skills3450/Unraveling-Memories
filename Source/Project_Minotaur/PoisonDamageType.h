#pragma once

#include "CoreMinimal.h"
#include "GameFramework/DamageType.h"
#include "PoisonDamageType.generated.h"

// Marker for poison damage. Visual feedback is handled by the receiving Blueprint.
UCLASS(BlueprintType, Blueprintable)
class PROJECT_MINOTAUR_API UPoisonDamageType : public UDamageType
{
    GENERATED_BODY()
};
