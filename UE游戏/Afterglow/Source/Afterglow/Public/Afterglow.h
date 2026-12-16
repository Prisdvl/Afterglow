#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "Afterglow.generated.h"

UCLASS()
class AFTERGLOW_API UAfterglowLibrary : public UBlueprintFunctionLibrary
{
    GENERATED_BODY()
public:
    UFUNCTION(BlueprintCallable, Category = "Afterglow")
    static bool IsCppGameplayActive();
};
