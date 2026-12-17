// Level configuration, multi-objective optical tracing and menu flow requests.
#include "AfterglowLevels.h"
#include "Engine/World.h"

namespace Afterglow
{
    namespace
    {
        FLevelConfig MakeLevelOne()
        {
            FLevelConfig C;
            C.Id = 1;
            C.MapName = TEXT("/Game/Maps/AfterglowNightWatchExterior");
            C.Key = TEXT("workshop");
            C.Name = TEXT("夜班工坊");
            C.Subtitle = TEXT("在最后一座亮着灯的实验室里，修好光路。");
            C.HudTitle = TEXT("LAB 01");
            C.Source = SOURCE;
            C.Mirrors = { FVector2D(-350., -400.), FVector2D(-350., 300.), FVector2D(350., 300.), FVector2D(350., -200.) };
            C.Initial = { 1, 0, 0, 1 };
            C.Sockets = { CRYSTAL };
            C.CrystalPickups = { PICKUP };
            C.Receivers = { RECEIVER };
            C.Spawn = SPAWN;
            C.StartYaw = START_YAW;
            C.StartPitch = START_PITCH;
            C.Hints = {
                TEXT("Follow the amber cases up to the bench, then climb to SAMPLES."),
                TEXT("Carry the sample to the violet socket on the bench."),
                TEXT("Let the beam bounce twice before crossing the crystal.") };
            C.RankS = 150.;
            C.RankA = 260.;
            return C;
        }

        FLevelConfig MakeLevelTwo()
        {
            FLevelConfig C;
            C.Id = 2;
            C.MapName = TEXT("/Game/Maps/AfterglowLevel2");
            C.Key = TEXT("cryo");
            C.Name = TEXT("低温样本库");
            C.Subtitle = TEXT("一颗晶体，两座接收器；让光记住两条路。");
            C.HudTitle = TEXT("LAB 02");
            C.Source = SOURCE;
            C.Mirrors = { FVector2D(-450., -400.), FVector2D(-450., 0.), FVector2D(0., 0.), FVector2D(0., 400.) };
            C.Initial = { 1, 0, 0, 0 };
            C.Sockets = { FVector2D(0., 300.) };
            C.CrystalPickups = { PICKUP };
            C.Receivers = { FVector2D(-450., 400.), FVector2D(150., 400.) };
            C.Spawn = SPAWN;
            C.StartYaw = START_YAW;
            C.StartPitch = START_PITCH;
            C.WaveHpBonus = 0;
            C.Hints = {
                TEXT("One crystal, two receivers. Both need at least two energy."),
                TEXT("The crystal sits on the north climb. Install it in the violet socket."),
                TEXT("The top mirror chooses the west receiver or the east receiver. Power both.") };
            C.StoryOverrides = {
                { TEXT("wake"), TEXT("低温样本库。雾气在玻璃上结霜，备用能源已经回到光路里。"), 5.5 },
                { TEXT("box"), TEXT("补给箱的灯又亮了。这一次，它似乎知道我需要什么。"), 5. },
                { TEXT("crystal"), TEXT("115 号样本仍在这里。它在结霜的台面上发出安静的蓝光。"), 5. },
                { TEXT("socket"), TEXT("插槽归位。晶体只够供能一次，但眼前有两座接收器。"), 4.8 },
                { TEXT("exit"), TEXT("两座接收器都亮了。通往主控塔的路，还差最后一段信号。"), 5.5 } };
            C.ExitBeat = TEXT("exit");
            C.RankS = 180.;
            C.RankA = 300.;
            return C;
        }

        FLevelConfig MakeLevelThree()
        {
            FLevelConfig C;
            C.Id = 3;
            C.MapName = TEXT("/Game/Maps/AfterglowLevel3");
            C.Key = TEXT("tower");
            C.Name = TEXT("主控信号塔");
            C.Subtitle = TEXT("六面反射镜、两颗晶体、两座接收器。最后一束光，将决定结局。");
            C.HudTitle = TEXT("LAB 03");
            C.Source = SOURCE;
            C.Mirrors = {
                FVector2D(0., -400.), FVector2D(0., -280.), FVector2D(-150., 140.),
                FVector2D(-450., -400.), FVector2D(-450., -280.), FVector2D(0., 400.) };
            C.Initial = { 0, 1, 0, 0, 0, 0 };
            C.Sockets = { FVector2D(0., 300.), FVector2D(0., -300.) };
            C.CrystalPickups = { PICKUP, FVector(-112., -99., 76.) };
            C.Receivers = { FVector2D(300., 400.), FVector2D(300., -400.) };
            C.Spawn = SPAWN;
            C.StartYaw = START_YAW;
            C.StartPitch = START_PITCH;
            C.WaveHpBonus = 1;
            C.bFinalLevel = true;
            C.Hints = {
                TEXT("Two crystals wait: one in the supply box, one on the tall case beside the bench."),
                TEXT("Six mirrors, but only three carry each route. One path climbs north, the other descends south."),
                TEXT("A crystal powers only once per shot. Light the north receiver, then reroute the south.") };
            C.StoryOverrides = {
                { TEXT("wake"), TEXT("主控信号塔。所有的灯都熄灭以后，这里还留着最后一段备用频率。"), 5.5 },
                { TEXT("box"), TEXT("补给箱再次打开。噪点从电视里溢出来，那些螃蟹不想让我完成最后的光路。"), 5.5 },
                { TEXT("crystal"), TEXT("两颗 115 号样本。一颗来自箱中，一颗沉睡在台面。它们合在一起，足够穿过整座塔。"), 5.5 },
                { TEXT("socket"), TEXT("插槽接住了晶体。光只能记住一条路，而下一条路，还在我手里。"), 4.8 },
                { TEXT("exit"), TEXT("两座接收器都亮起来了。主控塔的门后，是最后的选择。"), 5.2 },
                { TEXT("ending"), TEXT("门开了。主控塔的余晖沿着电缆流向远方。作为最后一个维修机器人，我走进了光里——把黑夜还给人类。"), 8.0 } };
            C.ExitBeat = TEXT("ending");
            C.RankS = 240.;
            C.RankA = 420.;
            return C;
        }

        TArray<FLevelConfig> BuildLevels()
        {
            return { MakeLevelOne(), MakeLevelTwo(), MakeLevelThree() };
        }

        bool GHasFlowRequest = false;
        bool GFlowShowMenu = true;
        int32 GFlowLevel = 1;
    }

    const TArray<FLevelConfig>& Levels()
    {
        static const TArray<FLevelConfig> All = BuildLevels();
        return All;
    }

    const FLevelConfig& GetLevel(int32 OneBased)
    {
        const TArray<FLevelConfig>& All = Levels();
        return All[FMath::Clamp(OneBased - 1, 0, All.Num() - 1)];
    }

    int32 NumLevels()
    {
        return Levels().Num();
    }

    int32 LevelFromMap(const FString& MapName)
    {
        const FString Clean = UWorld::RemovePIEPrefix(MapName);
        for (const FLevelConfig& Level : Levels())
        {
            if (Clean.EndsWith(FPaths::GetBaseFilename(Level.MapName)))
            {
                return Level.Id;
            }
        }
        if (Clean.EndsWith(TEXT("AfterglowWorkshop")) || Clean.EndsWith(TEXT("AfterglowNightWatch"))
            || Clean.EndsWith(TEXT("AfterglowNightWatchDressed")) || Clean.EndsWith(TEXT("AfterglowLab")))
        {
            return 1;
        }
        return 0;
    }

    FString MapForLevel(int32 OneBased)
    {
        return GetLevel(OneBased).MapName;
    }

    FString MakeRank(const FLevelConfig& Config, double TimeSeconds)
    {
        if (TimeSeconds <= Config.RankS) { return TEXT("S"); }
        if (TimeSeconds <= Config.RankA) { return TEXT("A"); }
        return TEXT("B");
    }

    FTraceResult TraceLevel(const FLevelConfig& Config, const TArray<int32>& Orientations, const TArray<bool>& bCrystalEnabled)
    {
        FTraceResult Result;
        FVector2D Position = Config.Source;
        FVector2D Direction(1., 0.);
        int32 Energy = Config.InitialEnergy;
        TArray<bool> Used;
        Used.Init(false, Config.Sockets.Num());

        struct FObj { FVector2D P; EBeamEvent Kind; int32 Index; };
        TArray<FObj> Objects;
        Objects.Reserve(Config.Mirrors.Num() + Config.Receivers.Num());
        for (int32 Index = 0; Index < Config.Mirrors.Num(); ++Index)
        {
            Objects.Add({ Config.Mirrors[Index], EBeamEvent::Mirror, Index });
        }
        for (int32 Index = 0; Index < Config.Receivers.Num(); ++Index)
        {
            Objects.Add({ Config.Receivers[Index], EBeamEvent::Receiver, Index });
        }

        for (int32 Step = 0; Step < 64; ++Step)
        {
            double BestAlong = TNumericLimits<double>::Max();
            FVector2D Hit = FVector2D::ZeroVector;
            EBeamEvent Kind = EBeamEvent::Wall;
            int32 HitIndex = -1;
            bool bFound = false;

            auto Consider = [&](const FObj& Obj)
            {
                const FVector2D Delta = Obj.P - Position;
                const double Along = Delta.X * Direction.X + Delta.Y * Direction.Y;
                const double Across = FMath::Abs(Delta.X * Direction.Y - Delta.Y * Direction.X);
                if (Along > .1 && Across < 1. && (!bFound || Along < BestAlong))
                {
                    BestAlong = Along; Hit = Obj.P; Kind = Obj.Kind; HitIndex = Obj.Index; bFound = true;
                }
            };

            for (const FObj& Obj : Objects) { Consider(Obj); }
            for (int32 Index = 0; Index < Config.Sockets.Num(); ++Index)
            {
                if (Index < bCrystalEnabled.Num() && bCrystalEnabled[Index] && !Used[Index])
                {
                    Consider({ Config.Sockets[Index], EBeamEvent::Crystal, Index });
                }
            }

            double WallDist = 0.;
            if (Direction.X > 0) { WallDist = (850. - Position.X) / Direction.X; }
            else if (Direction.X < 0) { WallDist = (-850. - Position.X) / Direction.X; }
            else if (Direction.Y > 0) { WallDist = (600. - Position.Y) / Direction.Y; }
            else { WallDist = (-600. - Position.Y) / Direction.Y; }
            if (!bFound || WallDist < BestAlong)
            {
                BestAlong = WallDist;
                Hit = Position + WallDist * Direction;
                Kind = EBeamEvent::Wall;
                HitIndex = -1;
            }

            Result.Segments.Add({ Position, Hit, Energy });

            if (Kind == EBeamEvent::Wall)
            {
                Result.Events.Add({ Kind, -1, Energy });
                Result.bSuccess = false;
                return Result;
            }
            if (Kind == EBeamEvent::Receiver)
            {
                Result.Events.Add({ Kind, HitIndex, Energy });
                Result.ReceiverIndex = HitIndex;
                Result.bSuccess = Energy >= Config.ReceiverNeed;
                return Result;
            }
            if (Kind == EBeamEvent::Mirror)
            {
                Energy -= Config.MirrorCost;
                Result.Events.Add({ Kind, HitIndex, Energy });
                if (Energy <= 0)
                {
                    Result.bSuccess = false;
                    return Result;
                }
                const int32 Orientation = Orientations.IsValidIndex(HitIndex) ? Orientations[HitIndex] : 0;
                const double dx = Direction.X, dy = Direction.Y;
                Direction = Orientation == 0 ? FVector2D(dy, dx) : FVector2D(-dy, -dx);
            }
            else
            {
                Energy = FMath::Min(Config.MaxEnergy, Energy + Config.CrystalGain);
                if (Used.IsValidIndex(HitIndex)) { Used[HitIndex] = true; }
                Result.Events.Add({ Kind, HitIndex, Energy });
            }
            Position = Hit;
        }
        return Result;
    }

    void RequestFlow(bool bShowMainMenu, int32 Level)
    {
        GHasFlowRequest = true;
        GFlowShowMenu = bShowMainMenu;
        GFlowLevel = Level;
    }

    bool ConsumeFlow(bool& bOutShowMainMenu, int32& OutLevel)
    {
        if (!GHasFlowRequest) { return false; }
        bOutShowMainMenu = GFlowShowMenu;
        OutLevel = GFlowLevel;
        GHasFlowRequest = false;
        return true;
    }
}
