// Slate menu overlay for the title, pause and level-results screens.
#pragma once

#include "CoreMinimal.h"

class APlayerController;
class SWidget;

namespace Afterglow
{
    enum class EAfterglowMenuType : uint8 { Main, Pause, Results };

    struct FAfterglowMenuModel
    {
        EAfterglowMenuType Type = EAfterglowMenuType::Main;
        int32 Level = 1;
        int32 NumLevels = 3;
        int32 CurrentLevel = 1;
        int32 UnlockedLevel = 1;
        bool bHasProgress = false;
        TArray<float> BestTimes;
        TArray<FString> BestRanks;
        TArray<bool> Completed;

        FString TimeText;
        FString Rank;
        int32 Energy = 0;
        int32 MaxEnergy = 4;
        FString FinalLine;
        int32 LookIndex = 100;
    };

    struct FAfterglowMenuActions
    {
        TFunction<void(int32)> StartLevel;
        TFunction<void()> Continue;
        TFunction<void()> Resume;
        TFunction<void()> Restart;
        TFunction<void()> MainMenu;
        TFunction<void()> NextLevel;
        TFunction<void()> Quit;
        TFunction<void(int32)> SetLookIndex;
    };

    class FAfterglowMenu
    {
    public:
        static TSharedPtr<FAfterglowMenu> Show(APlayerController* InPC, const FAfterglowMenuModel& Model,
                                               FAfterglowMenuActions InActions, bool bAllowEscapeClose);
        void Close();
        bool IsOpen() const { return Root.IsValid(); }
        TSharedPtr<SWidget> GetRoot() const { return Root; }
        void UpdateLook(int32 Index, int32 Percent);

    private:
        TSharedPtr<SWidget> Root;
        TWeakObjectPtr<APlayerController> PC;
    };
}
