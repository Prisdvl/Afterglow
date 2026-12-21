// Shared optical rules, level layout, collision and first-person motion.
#include "AfterglowCore.h"
#include "AfterglowLevels.h"

namespace Afterglow
{
    FTraceResult Trace(const int32 Orientations[4], bool bCrystalEnabled)
    {
        const FLevelConfig& Level = GetLevel(1);
        TArray<int32> InOrientations;
        InOrientations.SetNum(4);
        for (int32 Index = 0; Index < 4; ++Index) { InOrientations[Index] = Orientations[Index]; }
        TArray<bool> InCrystals = { bCrystalEnabled };
        return TraceLevel(Level, InOrientations, InCrystals);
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

    TArray<FSeg> Colliders(double DoorLift, bool bNightWatch, bool bLiving, bool bExpandedRoom,
                            const FVector& DoorCenter, const FVector& DoorSize)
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
        const FSeg Door = BoundsOf(DoorCenter, DoorSize, TEXT("Door"));
        Out.Add(FSeg(TEXT("Door"), Door.Lo + FVector(0., 0., DoorLift), Door.Hi + FVector(0., 0., DoorLift)));
        return Out;
    }

    bool FMotion::Step(double dt, double Forward, double Strafe, double Yaw, bool bJump, const TArray<FSeg>& Solids,
                       const TPair<FVector, FVector>* Pump, bool& bOutLaunched, double SpeedScale, double BodyHeight)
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
        const double dx = (FMath::Cos(Angle) * Forward - FMath::Sin(Angle) * Strafe) * SPEED * SpeedScale * dt / Length;
        const double dy = (FMath::Sin(Angle) * Forward + FMath::Cos(Angle) * Strafe) * SPEED * SpeedScale * dt / Length;

        auto Clear = [&](double px, double py)
        {
            const FVector Probe(px, py, z);
            for (const FSeg& S : Solids)
            {
                if (Overlaps(Probe.X, Probe.Y, S.Lo, S.Hi) &&
                    Probe.Z < S.Hi.Z - .001 && Probe.Z + BodyHeight > S.Lo.Z) { return false; }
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
            else if (VerticalSpeed > 0. && z + BodyHeight <= S.Lo.Z && S.Lo.Z < NextZ + BodyHeight)
            {
                NextZ = S.Lo.Z - BodyHeight;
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
