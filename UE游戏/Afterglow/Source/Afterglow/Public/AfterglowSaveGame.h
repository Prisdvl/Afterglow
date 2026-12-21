// Local progress and best-run records for the three-level campaign.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/SaveGame.h"
#include "AfterglowSaveGame.generated.h"

UCLASS()
class AFTERGLOW_API UAfterglowSaveGame : public USaveGame
{
    GENERATED_BODY()

public:
    UPROPERTY()
    bool bHasProgress = false;

    UPROPERTY()
    int32 UnlockedLevel = 1;

    UPROPERTY()
    int32 CurrentLevel = 1;

    UPROPERTY()
    TArray<float> BestTimes;

    UPROPERTY()
    TArray<FString> BestRanks;

    UPROPERTY()
    TArray<bool> Completed;

    UPROPERTY()
    int32 LookIndex = 3;

    UPROPERTY()
    int32 LookPercent = 0;
};
