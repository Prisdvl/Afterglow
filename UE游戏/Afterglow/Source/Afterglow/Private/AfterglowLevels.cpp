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
            C.Drains = { FVector2D(-350.,-535.) };
            C.MapName = TEXT("/Game/Maps/AfterglowNightWatchExterior");
            C.Key = TEXT("workshop");
            C.Name = TEXT("夜班工坊");
            C.Subtitle = TEXT("在最后一座亮着灯的实验室里，修好光路。");
            C.HudTitle = TEXT("LAB 01");
            C.Source = SOURCE;
            C.Mirrors = { FVector2D(-350., -400.), FVector2D(-350., 300.), FVector2D(350., 300.), FVector2D(350., -200.) };
            C.Initial = { 1, 1, 0, 0 };
            C.Sockets = { CRYSTAL };
            C.CrystalPickups = { PICKUP };
            C.Receivers = { RECEIVER };
            C.Spawn = SPAWN;
            C.StartYaw = START_YAW;
            C.StartPitch = START_PITCH;
            C.Hints = {
                TEXT("沿着琥珀色箱子爬上工作台，前往样本区。"),
                TEXT("把晶体带到工作台上的紫色插槽。"),
                TEXT("让光束连续转向，再经过晶体。") };
            C.StoryOverrides = {
                { TEXT("wake"), TEXT("值班记录停在凌晨零点。空间站失联了，实验室的备用电源把我唤醒。\n我的任务只有一条：把最后一束光送回主控塔。发出任务的人，没有留下名字。"), 9.0 },
                { TEXT("exit"), TEXT("维修走廊重新亮起。门后还有一间实验室。"), 3.0 }
            };
            C.RankS = 150.;
            C.RankA = 260.;
            return C;
        }

        FLevelConfig MakeLevelTwo()
        {
            FLevelConfig C;
            C.Id = 2;
            C.Splitter = FVector2D(-225.,0.);
            C.Drains = { FVector2D(-225.,-245.), FVector2D(-450.,-535.) };
            C.MapName = TEXT("/Game/Maps/AfterglowLevel2");
            C.Key = TEXT("cryo");
            C.Name = TEXT("低温样本库");
            C.Subtitle = TEXT("一颗晶体，两座接收器；让光记住两条路。");
            C.HudTitle = TEXT("LAB 02");
            C.Source = SOURCE;
            C.Mirrors = { FVector2D(-450., -400.), FVector2D(-450., 0.), FVector2D(0., 0.), FVector2D(0., 400.) };
            C.Initial = { 1, 0, 0, 1 };
            C.Sockets = { FVector2D(0., 245.) };
            C.CrystalPickups = { PICKUP };
            C.Receivers = { FVector2D(-450., 400.), FVector2D(150., 400.) };
            C.Spawn = FVector(-268., 60., 0.);
            C.StartYaw = 0.;
            C.StartPitch = 0.;
            C.WaveHpBonus = 0;
            C.Hints = {
                TEXT("护卫带着低温晶体。沿冷冻舱通道前进，利用舱体躲避点射。"),
                TEXT("回收晶体，沿冰蓝色台阶登上工作台，靠近空槽按 E。"),
                TEXT("旋转顶部镜面，先后点亮左右两座接收器。") };
            C.StoryOverrides = {
                { TEXT("wake"), TEXT("低温样本库。雾气在玻璃上结霜，备用能源已经回到光路里。"), 5.5 },
                { TEXT("box"), TEXT("补给箱的灯又亮了。这一次，它似乎知道我需要什么。"), 5. },
                { TEXT("crystal"), TEXT("护卫没有放弃它守着的样本。一束蓝光从结霜的外壳下透了出来。"), 5. },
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
            C.Splitter = FVector2D(-150.,-135.);
            C.Drains = { FVector2D(-395.,140.), FVector2D(240.,140.), FVector2D(-450.,-535.) };
            C.MapName = TEXT("/Game/Maps/AfterglowLevel3");
            C.Key = TEXT("tower");
            C.Name = TEXT("主控信号塔");
            C.Subtitle = TEXT("六面反射镜、两颗晶体、两座接收器。最后一束光，将决定结局。");
            C.HudTitle = TEXT("LAB 03");
            C.Source = SOURCE;
            C.Mirrors = {
                FVector2D(0., -400.), FVector2D(0., -135.), FVector2D(-150., 140.),
                FVector2D(-450., -400.), FVector2D(-450., -135.), FVector2D(0., 400.) };
            C.Initial = { 1, 0, 1, 1, 0, 1 };
            C.Sockets = { FVector2D(0., 245.), FVector2D(0., -260.) };
            C.CrystalPickups = { PICKUP, FVector(-39., -23., 105.) };
            C.Receivers = { FVector2D(300., 400.), FVector2D(460., -400.) };
            C.Spawn = FVector(-268., 60., 0.);
            C.StartYaw = 0.;
            C.StartPitch = 0.;
            C.WaveHpBonus = 1;
            C.bFinalLevel = true;
            C.Hints = {
                TEXT("两名护卫各带一颗晶体。利用侧台和低掩体避开点射。"),
                TEXT("两颗晶体都能装入任意空槽。先把手里的晶体装好。"),
                TEXT("观察联动编号，先调整上游镜面，先点亮北侧，再调整至南侧。") };
            C.StoryOverrides = {
                { TEXT("wake"), TEXT("主控信号塔。所有的灯都熄灭以后，这里还留着最后一段备用频率。"), 5.5 },
                { TEXT("box"), TEXT("这里也有个补给箱。和停机前一样，里面有时只剩下一只玩具熊。"), 5.5 },
                { TEXT("crystal"), TEXT("两名护卫留守到最后，每一颗样本都还在发光。我会把它们送回塔的两条线路。"), 5.5 },
                { TEXT("socket"), TEXT("插槽接住了晶体。光只能记住一条路，而下一条路，还在我手里。"), 4.8 },
                { TEXT("exit"), TEXT("两座接收器都亮起来了。主控塔的门后，是最后的选择。"), 5.2 },
                { TEXT("reflection"), TEXT("我一直在找那个发出任务的人。镜子终于亮了。我看见自己胸口的六道环纹，与那封指令的签章一模一样。"), 7.0 },
                { TEXT("ending"), TEXT("原来那是我留给自己的最后一条指令。现在，维修机器人把光送回了主控塔，也把自己的名字留在了值班记录里。"), 8.0 } };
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

    FTraceResult TraceLevel(const FLevelConfig& Config, const TArray<int32>& Orientations, const TArray<bool>& bCrystalEnabled, int32 Channel)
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

        for (const FVector2D& Drain : Config.Drains) { Objects.Add({ Drain, EBeamEvent::Drain, -1 }); }
        // A mismatched polarizer diverts the incoming ray into the physical dump branch.
        if ((Config.Id == 2 && Orientations.IsValidIndex(3) && Channel != Orientations[3]) ||
            (Config.Id == 3 && Orientations.IsValidIndex(2) && (Channel != Orientations[0] || Channel != Orientations[2])))
        {
            Objects.Add({ Config.Splitter, EBeamEvent::Diversion, -1 });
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

            if (Kind == EBeamEvent::Diversion)
            {
                Result.Events.Add({ Kind,-1,Energy });
                Position = Hit;
                Direction = FVector2D(0., Config.Id == 2 ? -1. : 1.);
                continue;
            }
            if (Kind == EBeamEvent::Wall || Kind == EBeamEvent::Drain)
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
