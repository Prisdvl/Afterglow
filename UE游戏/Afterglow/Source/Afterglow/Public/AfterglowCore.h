// Shared optical rules, level layout, collision and first-person motion.
// Ported one-to-one from afterglow_rules.py / lab_layout.py / workshop_pump.py / workshop_motion.py
#pragma once

#include "CoreMinimal.h"

namespace Afterglow
{
    // ---------------------------------------------------------------- geometry
    struct FSeg
    {
        FString Name;
        FVector Lo = FVector::ZeroVector;
        FVector Hi = FVector::ZeroVector;
        FSeg() = default;
        FSeg(const FString& InName, const FVector& InLo, const FVector& InHi) : Name(InName), Lo(InLo), Hi(InHi) {}
        bool operator==(const FSeg& Other) const { return Name == Other.Name && Lo == Other.Lo && Hi == Other.Hi; }
        bool operator!=(const FSeg& Other) const { return !(*this == Other); }
    };

    struct FProp
    {
        FString Name;
        FVector Center;
        FVector Size;
    };

    // ---------------------------------------------------------------- afterglow_rules.py
    inline const FVector2D MIRRORS[4] = {
        FVector2D(-350., -400.), FVector2D(-350., 300.), FVector2D(350., 300.), FVector2D(350., -200.) };
    inline const FVector2D CRYSTAL(0., 300.);
    inline const FVector2D SOURCE(-730., -400.);
    inline const FVector2D RECEIVER(730., -200.);
    inline const int32 INITIAL[4] = { 1, 1, 0, 0 };

    enum class EBeamEvent : uint8 { Mirror, Crystal, Receiver, Wall, Diversion, Drain, Transmission, Fold, Filtered };

    struct FBeamEvent
    {
        EBeamEvent Type = EBeamEvent::Wall;
        int32 Index = -1;   // mirror index for Mirror events
        int32 Energy = 0;
    };

    struct FBeamSegment
    {
        FVector2D Start = FVector2D::ZeroVector;
        FVector2D End = FVector2D::ZeroVector;
        int32 Energy = 0;
    };

    struct FTraceResult
    {
        TArray<FBeamSegment> Segments;
        TArray<FBeamEvent> Events;
        bool bSuccess = false;
        int32 ReceiverIndex = -1;
    };

    AFTERGLOW_API FTraceResult Trace(const int32 Orientations[4], bool bCrystalEnabled);

    // ---------------------------------------------------------------- lab_layout.py
    inline const FVector SPAWN(-154., -216., 0.);
    inline const double START_YAW = 60.;
    inline const double START_PITCH = 9.;
    inline const double BEAM_Z = 105.;
    inline const FVector SHIFT_LOG(-215., -183., 27.);
    inline const int32 BEAM_SLOTS = 8;
    inline const int32 CABLE_LIGHTS = 8;
    inline const TCHAR* const RETIRED_DRESSING_TAG = TEXT("WorkshopDressingRetired");
    inline const TCHAR* const EXPANDED_SHELL[5] = {
        TEXT("Floor"), TEXT("Ceiling"), TEXT("SouthWall"), TEXT("WestWall"), TEXT("EastWallSouth") };

    inline FVector BenchPoint(const FVector2D& P)
    {
        return FVector(20. + .18 * P.X, 25. + .18 * P.Y, BEAM_Z);
    }

    inline const FVector DOOR_CENTER(330., 60., 59.);
    inline const FVector DOOR_SIZE(9., 78., 118.);
    inline const double EXIT_THRESHOLD = 330. - 9. / 2.;
    inline const FVector PICKUP(-58., 186., 182.);

    struct FNamedPoint
    {
        const TCHAR* Name;
        FVector Pos;
    };

    inline const FNamedPoint BOXES[3] = {
        { TEXT("FloorBox"), FVector(-179., -185., 25.) },
        { TEXT("BenchBox"), FVector(70., -68., 109.) },
        { TEXT("SampleBox"), FVector(-58., 190., 179.) } };

    inline bool IsBoxName(const FString& Name, FVector* Out = nullptr)
    {
        for (const FNamedPoint& Box : BOXES)
        {
            if (Name == Box.Name)
            {
                if (Out) { *Out = Box.Pos; }
                return true;
            }
        }
        return false;
    }

    // ---------------------------------------------------------------- workshop_pump.py
    inline const FVector PUMP_CENTER(233., -56., 0.);
    inline const FVector PUMP_LANDING(165., -56., 92.);
    inline const double PUMP_RADIUS = 18.;
    inline const double PUMP_DURATION = .72;

    inline FVector PumpLaunchPosition(const FVector& Start, const FVector& End, double Fraction)
    {
        const double x = Start.X + (End.X - Start.X) * Fraction;
        const double y = Start.Y + (End.Y - Start.Y) * Fraction;
        const double apex = FMath::Max(Start.Z, End.Z) + 31.;
        const double before = FMath::Sqrt(apex - Start.Z);
        const double after = FMath::Sqrt(apex - End.Z);
        return FVector(x, y, apex - FMath::Square((before + after) * Fraction - before));
    }

    // ---------------------------------------------------------------- workshop_motion.py
    inline const double RADIUS = 6.;
    inline const double HEIGHT = 24.;
    inline const double EYE_HEIGHT = 22.;
    inline const double SPEED = 114.;
    inline const double MOTION_JUMP_SPEED = 198.;
    inline const double GRAVITY = 620.;

    inline FSeg BoundsOf(const FVector& Center, const FVector& Size, const FString& Name)
    {
        return FSeg(Name, Center - Size / 2., Center + Size / 2.);
    }

    AFTERGLOW_API const TArray<FProp>& FixedProps();
    AFTERGLOW_API const TArray<FProp>& NightFixtureProps();

    // Mirrors colliders(door_lift, night_watch=True, living=False, expanded_room=False).
    AFTERGLOW_API TArray<FSeg> Colliders(double DoorLift, bool bNightWatch, bool bLiving, bool bExpandedRoom,
                                        const FVector& DoorCenter = DOOR_CENTER, const FVector& DoorSize = DOOR_SIZE);

    inline bool Overlaps(double x, double y, const FVector& Lo, const FVector& Hi)
    {
        return Lo.X - RADIUS < x && x < Hi.X + RADIUS && Lo.Y - RADIUS < y && y < Hi.Y + RADIUS;
    }

    inline bool IntersectsBody(const FVector& Pos, const FVector& Lo, const FVector& Hi)
    {
        return Overlaps(Pos.X, Pos.Y, Lo, Hi) && Pos.Z < Hi.Z - .001 && Pos.Z + HEIGHT > Lo.Z;
    }

    // Slab test; returns entry fraction if the segment origin->target crosses the box.
    inline TOptional<double> BoxEntry(const FVector& Origin, const FVector& Target, const FVector& Lo, const FVector& Hi)
    {
        double Entry = 0.;
        double Exit = 1.;
        for (int32 Axis = 0; Axis < 3; ++Axis)
        {
            const double Start = Origin[Axis];
            const double End = Target[Axis];
            const double Low = Lo[Axis];
            const double High = Hi[Axis];
            const double Delta = End - Start;
            if (FMath::Abs(Delta) < 1e-8)
            {
                if (!(Low < Start && Start < High))
                {
                    return TOptional<double>();
                }
                continue;
            }
            double Near = (Low - Start) / Delta;
            double Far = (High - Start) / Delta;
            if (Near > Far) { Swap(Near, Far); }
            Entry = FMath::Max(Entry, Near);
            Exit = FMath::Min(Exit, Far);
            if (Entry >= Exit)
            {
                return TOptional<double>();
            }
        }
        return Entry;
    }

    inline bool BlocksView(const FVector& Origin, const FVector& Target, const TArray<FSeg>& Solids, const FString& Ignored)
    {
        for (const FSeg& Solid : Solids)
        {
            if (!Ignored.IsEmpty() && Solid.Name == Ignored)
            {
                continue;
            }
            if (BoxEntry(Origin, Target, Solid.Lo, Solid.Hi).IsSet())
            {
                return true;
            }
        }
        return false;
    }

    // ---------------------------------------------------------------- Motion class
    struct FMotion
    {
        FVector Position = SPAWN;
        double VerticalSpeed = 0.;
        bool Grounded = true;
        double Coyote = .07;
        double JumpBuffer = 0.;
        bool bPumpFlight = false;
        FVector PumpStart = FVector::ZeroVector;
        FVector PumpEnd = FVector::ZeroVector;
        double PumpElapsed = 0.;

        // Mirrors Motion.step(...). bOutLaunched is set when the pump launched the robot.
        bool Step(double dt, double Forward, double Strafe, double Yaw, bool bJump, const TArray<FSeg>& Solids,
                  const TPair<FVector, FVector>* Pump, bool& bOutLaunched, double SpeedScale = 1., double BodyHeight = HEIGHT);
    };

    // ---------------------------------------------------------------- shared helpers
    inline void SplitCone(FVector& OutEye, FVector& OutForward, FVector& OutUp, double Yaw, double Pitch, const FVector& Feet)
    {
        // Mirrors Workshop.eye_and_axes().
        const double YawRad = FMath::DegreesToRadians(Yaw);
        const double PitchRad = FMath::DegreesToRadians(Pitch);
        const double Sy = FMath::Sin(YawRad), Cy = FMath::Cos(YawRad);
        const double Sp = FMath::Sin(PitchRad), Cp = FMath::Cos(PitchRad);
        OutEye = FVector(Feet.X, Feet.Y, Feet.Z + EYE_HEIGHT);
        OutForward = FVector(Cy * Cp, Sy * Cp, Sp);
        OutUp = FVector(-Cy * Sp, -Sy * Sp, Cp);
    }

    inline double NormalizeAngle(double Angle)
    {
        // Python: x % 360. keeps a positive value in [0, 360).
        double Result = FMath::Fmod(Angle, 360.);
        if (Result < 0.) { Result += 360.; }
        return Result;
    }
}
