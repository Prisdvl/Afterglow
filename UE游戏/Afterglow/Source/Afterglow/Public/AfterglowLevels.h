// Level configuration, multi-objective optical tracing and menu flow requests.
#pragma once

#include "CoreMinimal.h"
#include "AfterglowCore.h"

namespace Afterglow
{
    enum class EPolarizerMode : uint8 { Transmit, Divert };

    struct FFoldPrism
    {
        FVector2D Position;
        int32 Slope;  // Fixed, lossless 90 degree turn, marked by a capped diagonal.
    };

    struct FLevelStoryBeat
    {
        FString Beat;
        FString Text;
        double Duration = 5.;
    };

    struct FLevelConfig
    {
        int32 Id = 1;
        FString MapName;
        FString Key;
        FString Name;
        FString Subtitle;
        FString HudTitle;

        FVector2D Splitter = FVector2D::ZeroVector;
        // Direction of the B branch for a ray entering along +X.
        // Zero means the bench has no polarizer.
        int32 SplitterSlope = 0;
        TArray<FFoldPrism> Folds;
        TArray<EPolarizerMode> ReceiverModes;
        // Other mirrors moved by each actuator, zero-based. Shared by the HUD and input.
        TArray<TArray<int32>> LinkedMirrors;
        TArray<FVector2D> Drains;
        FVector2D Source = FVector2D(-730., -400.);
        TArray<FVector2D> Mirrors;
        TArray<int32> Initial;
        TArray<FVector2D> Sockets;
        TArray<FVector> CrystalPickups;
        TArray<FVector2D> Receivers;

        FVector Spawn = FVector(-154., -216., 0.);
        double StartYaw = 60.;
        double StartPitch = 9.;

        int32 InitialEnergy = 4;
        int32 MirrorCost = 1;
        int32 CrystalGain = 2;
        int32 MaxEnergy = 4;
        int32 ReceiverNeed = 2;

        FVector DoorCenter = DOOR_CENTER;
        FVector DoorSize = DOOR_SIZE;
        TArray<FString> CrabSpawnPorts = { TEXT("CrabTV1"), TEXT("CrabTV2"), TEXT("CrabTV3"), TEXT("CrabTV4") };
        int32 WaveHpBonus = 0;
        bool bFinalLevel = false;

        TArray<FString> Hints;
        TArray<FLevelStoryBeat> StoryOverrides;
        FString ExitBeat = TEXT("exit");

        double RankS = 150.;
        double RankA = 240.;
    };

    AFTERGLOW_API const TArray<FLevelConfig>& Levels();
    AFTERGLOW_API const FLevelConfig& GetLevel(int32 OneBased);
    AFTERGLOW_API int32 NumLevels();
    AFTERGLOW_API int32 LevelFromMap(const FString& MapName);
    AFTERGLOW_API FString MapForLevel(int32 OneBased);
    AFTERGLOW_API FString MakeRank(const FLevelConfig& Config, double TimeSeconds);

    // Generalized beam trace. Orientations and bCrystalEnabled are indexed by mirror/crystal respectively.
    AFTERGLOW_API FTraceResult TraceLevel(const FLevelConfig& Config, const TArray<int32>& Orientations,
                                          const TArray<bool>& bCrystalEnabled,
                                          EPolarizerMode Mode = EPolarizerMode::Transmit);

    // One-shot level/menu request consumed by the next AAfterglowWorkshop::InitSession.
    AFTERGLOW_API void RequestFlow(bool bShowMainMenu, int32 Level = 1);
    AFTERGLOW_API bool ConsumeFlow(bool& bOutShowMainMenu, int32& OutLevel);
}
