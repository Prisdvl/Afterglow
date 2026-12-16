// Shared optical rules, level layout, collision and first-person motion.
#include "AfterglowCore.h"

namespace Afterglow
{
    FTraceResult Trace(const int32 Orientations[4], bool bCrystalEnabled)
    {
        FTraceResult Result;
        FVector2D Position = SOURCE;
        FVector2D Direction(1., 0.);
        int32 Energy = 4;
        bool bUsed = false;

        struct FObj { FVector2D P; EBeamEvent Kind; int32 Index; };
        TArray<FObj> Objects;
        Objects.Reserve(6);
        for (int32 i = 0; i < 4; ++i) { Objects.Add({ MIRRORS[i], EBeamEvent::Mirror, i }); }
        Objects.Add({ RECEIVER, EBeamEvent::Receiver, -1 });

        for (int32 Step = 0; Step < 32; ++Step)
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
            if (bCrystalEnabled && !bUsed) { Consider({ CRYSTAL, EBeamEvent::Crystal, -1 }); }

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
                Result.Events.Add({ Kind, -1, Energy });
                Result.bSuccess = Energy >= 2;
                return Result;
            }
            if (Kind == EBeamEvent::Mirror)
            {
                Energy -= 1;
                Result.Events.Add({ Kind, HitIndex, Energy });
                if (Energy <= 0)
                {
                    Result.bSuccess = false;
                    return Result;
                }
                const double dx = Direction.X, dy = Direction.Y;
                Direction = Orientations[HitIndex] == 0 ? FVector2D(dy, dx) : FVector2D(-dy, -dx);
            }
            else
            {
                Energy = FMath::Min(4, Energy + 2);
                bUsed = true;
                Result.Events.Add({ Kind, -1, Energy });
            }
            Position = Hit;
        }
        return Result;
    }

    const TArray<FProp>& FixedProps()
    {
        static const TArray<FProp> Props = []()
        {
            TArray<FProp> P;
            P.Add({ TEXT("Floor"), FVector(0., 0., -5.), FVector(720., 490., 10.) });
            P.Add({ TEXT("NorthWall"), FVector(0., 238., 140.), FVector(660., 12., 280.) });
            P.Add({ TEXT("SouthWall"), FVector(0., -238., 140.), FVector(660., 12., 280.) });
            P.Add({ TEXT("WestWall"), FVector(-330., 0., 140.), FVector(12., 480., 280.) });
            P.Add({ TEXT("EastWallSouth"), FVector(330., -110., 140.), FVector(12., 260., 280.) });
            P.Add({ TEXT("EastWallNorth"), FVector(330., 170., 140.), FVector(12., 140., 280.) });
            P.Add({ TEXT("DoorLintel"), FVector(330., 60., 199.), FVector(12., 80., 162.) });
            P.Add({ TEXT("Bench"), FVector(20., 28., 88.), FVector(336., 222., 8.) });
            P.Add({ TEXT("LowCase"), FVector(-112., -165., 11.), FVector(58., 42., 22.) });
            P.Add({ TEXT("Stool"), FVector(-112., -131., 43.), FVector(55., 37., 6.) });
            P.Add({ TEXT("TallCase"), FVector(-112., -99., 57.5), FVector(53., 38., 23.) });
            P.Add({ TEXT("InstrumentLow"), FVector(-57., 111., 103.), FVector(47., 33., 22.) });
            P.Add({ TEXT("InstrumentHigh"), FVector(-57., 140., 125.), FVector(47., 36., 24.) });
            P.Add({ TEXT("Shelf"), FVector(-55., 177., 156.), FVector(126., 65., 8.) });
            P.Add({ TEXT("FloorBox"), FVector(-179., -185., 12.), FVector(37., 28., 24.) });
            P.Add({ TEXT("BenchBox"), FVector(70., -68., 100.), FVector(32., 21., 16.) });
            P.Add({ TEXT("SampleBox"), FVector(-58., 190., 169.), FVector(36., 25., 18.) });
            for (int32 x : { -136, 176 })
            {
                for (int32 y : { -72, 128 })
                {
                    P.Add({ FString::Printf(TEXT("BenchLeg_%d_%d"), x, y), FVector(x, y, 42.), FVector(7., 7., 84.) });
                }
            }
            for (int32 x : { -110, 0 })
            {
                P.Add({ FString::Printf(TEXT("ShelfPost_%d"), x), FVector(x, 200., 78.), FVector(5., 6., 156.) });
            }
            for (const FIntPoint& XY : { FIntPoint(-132, -143), FIntPoint(-92, -143), FIntPoint(-132, -122), FIntPoint(-92, -122) })
            {
                P.Add({ FString::Printf(TEXT("StoolLeg_%d_%d"), XY.X, XY.Y), FVector(XY.X, XY.Y, 20.), FVector(4., 4., 40.) });
            }
            return P;
        }();
        return Props;
    }

    const TArray<FProp>& NightFixtureProps()
    {
        static const TArray<FProp> Props = {
            { TEXT("ShiftLog"), FVector(-216., -155., 15.), FVector(48., 43., 30.) },
            { TEXT("Cabinet"), FVector(-304., 22., 68.), FVector(39., 128., 136.) },
            { TEXT("Bedroll"), FVector(239., 176., 12.), FVector(81., 65., 24.) } };
        return Props;
    }

    TArray<FSeg> Colliders(double DoorLift, bool bNightWatch, bool bLiving, bool bExpandedRoom)
    {
        TArray<FSeg> Fixed;
        for (const FProp& P : FixedProps()) { Fixed.Add(BoundsOf(P.Center, P.Size, P.Name)); }
        if (bNightWatch)
        {
            for (const FProp& P : NightFixtureProps()) { Fixed.Add(BoundsOf(P.Center, P.Size, P.Name)); }
        }

        TArray<FSeg> Out;
        Out.Reserve(Fixed.Num() + 1);
        for (const FSeg& S : Fixed)
        {
            if (bExpandedRoom)
            {
                bool bRemove = S.Name == TEXT("Bedroll");
                for (const TCHAR* Shell : EXPANDED_SHELL)
                {
                    if (S.Name == Shell) { bRemove = true; break; }
                }
                if (bRemove) { continue; }
            }
            else if (bLiving)
            {
                if (S.Name == TEXT("EastWallNorth") || S.Name == TEXT("Bedroll")) { continue; }
            }
            Out.Add(S);
        }
        const FSeg Door = BoundsOf(DOOR_CENTER, DOOR_SIZE, TEXT("Door"));
        Out.Add(FSeg(TEXT("Door"), Door.Lo + FVector(0., 0., DoorLift), Door.Hi + FVector(0., 0., DoorLift)));
        return Out;
    }

    bool FMotion::Step(double dt, double Forward, double Strafe, double Yaw, bool bJump, const TArray<FSeg>& Solids,
                       const TPair<FVector, FVector>* Pump, bool& bOutLaunched)
    {
        if (bPumpFlight)
        {
            const double Elapsed = FMath::Min(PUMP_DURATION, PumpElapsed + dt);
            const FVector NewPosition = Elapsed == PUMP_DURATION ? PumpEnd
                : PumpLaunchPosition(PumpStart, PumpEnd, Elapsed / PUMP_DURATION);
            bool bBlocked = false;
            for (const FSeg& S : Solids)
            {
                if (IntersectsBody(NewPosition, S.Lo, S.Hi)) { bBlocked = true; break; }
            }
            if (!bBlocked)
            {
                this->Position = NewPosition;
                const bool bLanded = Elapsed == PUMP_DURATION;
                Grounded = bLanded;
                if (bLanded) { bPumpFlight = false; }
                else { PumpElapsed = Elapsed; }
                return false;
            }
            bPumpFlight = false;
        }

        double x = Position.X, y = Position.Y, z = Position.Z;
        Coyote = Grounded ? .07 : FMath::Max(0., Coyote - dt);
        JumpBuffer = bJump ? .095 : FMath::Max(0., JumpBuffer - dt);
        if (JumpBuffer > 0. && Coyote > 0.)
        {
            VerticalSpeed = MOTION_JUMP_SPEED;
            Grounded = false;
            Coyote = 0.;
            JumpBuffer = 0.;
        }

        const double Length = FMath::Max(1., FMath::Sqrt(Forward * Forward + Strafe * Strafe));
        const double Angle = FMath::DegreesToRadians(Yaw);
        const double dx = (FMath::Cos(Angle) * Forward - FMath::Sin(Angle) * Strafe) * SPEED * dt / Length;
        const double dy = (FMath::Sin(Angle) * Forward + FMath::Cos(Angle) * Strafe) * SPEED * dt / Length;

        auto Clear = [&](double px, double py)
        {
            const FVector Probe(px, py, z);
            for (const FSeg& S : Solids)
            {
                if (IntersectsBody(Probe, S.Lo, S.Hi)) { return false; }
            }
            return true;
        };

        if (Clear(x + dx, y)) { x += dx; }
        if (Clear(x, y + dy)) { y += dy; }

        VerticalSpeed -= GRAVITY * dt;
        double NextZ = z + VerticalSpeed * dt;
        Grounded = false;
        for (const FSeg& S : Solids)
        {
            if (!Overlaps(x, y, S.Lo, S.Hi)) { continue; }
            if (VerticalSpeed <= 0. && NextZ <= S.Hi.Z && S.Hi.Z <= z)
            {
                NextZ = S.Hi.Z;
                Grounded = true;
            }
            else if (VerticalSpeed > 0. && z + HEIGHT <= S.Lo.Z && S.Lo.Z < NextZ + HEIGHT)
            {
                NextZ = S.Lo.Z - HEIGHT;
            }
        }
        if (Grounded || (VerticalSpeed > 0. && NextZ < z + VerticalSpeed * dt))
        {
            VerticalSpeed = 0.;
        }
        Position = FVector(x, y, NextZ);

        if (Pump && Grounded)
        {
            const FVector& Center = Pump->Key;
            const FVector& Landing = Pump->Value;
            if (FMath::Abs(NextZ - Center.Z) <= 1. && FVector2D::Distance(FVector2D(x, y), FVector2D(Center.X, Center.Y)) <= PUMP_RADIUS)
            {
                bPumpFlight = true;
                PumpStart = Position;
                PumpEnd = Landing;
                PumpElapsed = 0.;
                Grounded = false;
                Coyote = 0.;
                JumpBuffer = 0.;
                bOutLaunched = true;
                return true;
            }
        }
        return false;
    }
}
