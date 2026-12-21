// Catmull-free crab navigation, crab actors and TV-spawned crab waves.
// Ported from crab_navigation.py / workshop_crab.py / workshop_waves.py
#pragma once

#include "CoreMinimal.h"
#include "AfterglowCore.h"

class AActor;
class AAfterglowWorkshop;

namespace Afterglow
{
    inline const double WALK_SPEED = 84.;
    inline const double NAV_JUMP_SPEED = 108.;
    inline const double MAX_RISE = 29.;
    inline const double MAX_DROP = 42.;
    inline const int32 CELL = 12;
    inline const double CRAB_BODY_DIAMETER = 24.5;
    inline const double CRAB_BODY_HEIGHT = 14.;

    enum EAfterglowJump : uint8 { JumpNone = 0, JumpArc = 1, JumpPump = 2 };

    AFTERGLOW_API FVector PositionOn(const FVector& Start, const FVector& End, double Fraction, uint8 Jump);

    struct FNavEdge
    {
        FVector Node = FVector::ZeroVector;
        uint8 Jump = JumpNone;
        double Weight = 0.;
    };

    struct FNavXY
    {
        double X = 0., Y = 0.;
        bool operator==(const FNavXY& Other) const { return X == Other.X && Y == Other.Y; }
    };

    inline uint32 GetTypeHash(const FNavXY& Key)
    {
        uint64 A = 0, B = 0;
        FMemory::Memcpy(&A, &Key.X, sizeof(double));
        FMemory::Memcpy(&B, &Key.Y, sizeof(double));
        return HashCombine(::GetTypeHash(A), ::GetTypeHash(B));
    }

    class FNavigation
    {
    public:
        FNavigation(const TArray<FSeg>& InSolids, bool bInHasPump, const FVector& InPumpEntry, const FVector& InPumpLanding);

        TArray<FVector> LandingSurfaces(double x, double y) const;
        bool Clear(double x, double y, double z) const;
        bool ClearEdge(const FVector& Start, const FVector& End, uint8 Jump) const;
        bool Walkable(const FVector& Start, const FVector& End) const;
        TArray<FNavEdge> Route(const FVector& Start, const FVector& Target);
        TArray<FNavEdge> FindRoute(const FVector& Start, const FVector& Target);

    private:
        const TArray<int32>* Nearby(double x, double y) const;
        const TArray<FVector>& Surfaces(double x, double y);
        TArray<FVector> NearbyNodes(const FVector& Point);
        const TArray<FNavEdge>& Neighbors(const FVector& Start);
        TArray<FNavEdge> Smooth(const FVector& Start, const TArray<FNavEdge>& Path) const;

        TArray<FSeg> Solids;
        bool bHasPump = false;
        FVector PumpEntry = FVector::ZeroVector;
        FVector PumpLanding = FVector::ZeroVector;
        TMap<uint64, TArray<int32>> Buckets;
        TMap<FNavXY, TArray<FVector>> Floors;
        TMap<FVector, TArray<FNavEdge>> Edges;
    };

    AFTERGLOW_API bool BodyClear(const FVector& Start, const FVector& End, const TArray<FVector>& Peers);

    struct FCrabPartDef
    {
        const TCHAR* Name;
        double Front;
        double Side;
        double Height;
        int32 LegIndex; // -1 for non-leg parts
    };

    enum class ECrabState : uint8 { Hidden, Launch, Active, Defeated };

    struct FCrabPart
    {
        FString Name;
        AActor* Actor = nullptr;
        double Front = 0., Side = 0., Height = 0.;
        int32 LegIndex = -1;
        FVector MeshScale = FVector::OneVector;
    };

    class FCrab
    {
    public:
        void Init(AAfterglowWorkshop* InHost, int32 InIndex);
        void Hide();
        void Launch(const FVector& InOrigin, const FVector& InLanding, int32 Hits);
        void Pose(bool bMoving = false, double Pitch = 0.);
        void Defeat(FNavigation& Nav);
        void FinishAnimation(double dt);
        FVector HitCenter() const { return Position + FVector(0., 0., 7. * Size); }
        bool RayDistance(const FVector& Origin, const FVector& Direction, double Reach, double& OutDistance, bool& bHeadshot) const;
        bool Sidestep(double dt, const FVector& Goal, FNavigation& Nav, const TArray<FVector>& Peers);
        bool Update(double dt, const FVector& Player, const TArray<FSeg>& InSolids, FNavigation& Nav, bool bCanAttack,
                    const TArray<FVector>& Peers, const TArray<FVector>& Bodies);

        int32 Index = 0;
        ECrabState State = ECrabState::Hidden;
        int32 Hp = 0;
        int32 Armor = 0;
        bool bElite = false;
        double BurstClock = 0.;
        double MeleeWindup = 0.;
        double MeleeCooldown = 0.;
        FVector BurstTarget = FVector::ZeroVector;
        FVector HeadCenter() const;
        double Size = 1.;
        FVector Origin = FVector::ZeroVector;
        FVector Landing = FVector::ZeroVector;
        FVector Position = FVector::ZeroVector;
        double Yaw = 180.;
        double WalkCycle = 0.;
        double Elapsed = 0.;
        double Repath = 0.;
        FVector RouteTarget = FVector::ZeroVector;
        bool bRouteTargetSet = false;
        double FallFrom = 0.;
        double RestHeight = 0.;
        TArray<FNavEdge> Path;
        bool bHasSegment = false;
        FVector SegStart = FVector::ZeroVector;
        FVector SegEnd = FVector::ZeroVector;
        uint8 SegJump = JumpNone;
        double SegDuration = 0.;
        TArray<FCrabPart> Parts;
        AAfterglowWorkshop* Host = nullptr;
    };

    class FCrabWaves
    {
    public:
        static TUniquePtr<FCrabWaves> FromScene(AAfterglowWorkshop* Host, const TMap<FString, AActor*>& Actors, bool bPump, const TArray<FString>& SpawnPorts);
        FCrabWaves(AAfterglowWorkshop* Host, const TMap<FString, AActor*>& Actors, bool bPump, const TArray<FString>& SpawnPorts);

        void Reset();
        void Queue() { ++Queued; }
        void StartBoss(const FVector& Position);
        void StartElites(const TArray<FVector>& Positions, int32 RequiredCrystals);
        bool bEliteEncounter = false;
        int32 EliteCount = 0;
        struct FRound
        {
            FVector Pos, Velocity;
            double Age = 0.;
            bool bImpact = false;
        };
        TArray<FRound> Rounds;
        static constexpr int32 BossMaxHp = 30;
        static constexpr double SlamLockTime = 2.4;
        static constexpr double SlamLaunchTime = 3.12;
        static constexpr double SlamImpactTime = 3.85;
        static constexpr double SlamRecoveryEnd = 5.6;
        double SlamClock = 0.;
        double SlamApex = 0.;
        FVector SlamCenter = FVector::ZeroVector;
        FVector SlamOrigin = FVector::ZeroVector;
        bool bSlamCommitted = false;
        static constexpr double SlamRadius = 55.;
        bool IsSlamWarning() const { return bBossFight && Crabs.IsValidIndex(0) && Crabs[0].Hp > 0 && bSlamCommitted && SlamClock >= SlamLockTime && SlamClock < SlamImpactTime; }
        bool IsInsideSlam(const FVector& Feet) const;
        enum class EBossAttack : uint8 { Slam, Beam, Shockwave };
        EBossAttack BossAttack = EBossAttack::Slam;
        static constexpr double SpecialLock = 1.4;
        static constexpr double SpecialFire = 2.45;
        static constexpr double BeamHalfWidth = 11.;
        static constexpr double WaveHalfWidth = 8.;
        static constexpr double WaveSpeed = 155.;
        static constexpr double WaveDuration = 1.25;
        FVector SpecialOrigin = FVector::ZeroVector;
        FVector BeamEnd = FVector::ZeroVector;
        bool bSpecialHit = false;
        bool IsBossAlive() const { return bBossFight && Crabs.IsValidIndex(0) && Crabs[0].Hp > 0; }
        bool IsSpecialVisible() const;
        double ShockwaveRadius(double Clock) const;
        bool IsInsideBeam(const FVector& Feet, const TArray<FSeg>& Solids) const;
        bool IsInsideShockwave(const FVector& Feet, double Previous, const TArray<FSeg>& Solids) const;
        bool bBossFight = false;
        bool IsBossShielded() const;
        bool Step(double dt, const FVector& Player, const TArray<FSeg>& InSolids, bool bCanAttack, bool& bOutCleared);
        void FinishAnimations(double dt);
        int32 FindFirstHit(const FVector& Origin, const FVector& Direction, double& Reach, bool& bHeadshot) const;
        void Damage(int32 CrabIndex, bool bHeadshot = false);
        void DamageArea(const FVector& Point, double Radius);
        void LaunchPending();
        void Occupied(int32 SelfIndex, TArray<FVector>& OutBodies, TArray<FVector>& OutOccupied) const;

        AAfterglowWorkshop* Host = nullptr;
        bool bValid = true;
        bool bPump = false;
        FVector PumpCenter = FVector::ZeroVector;
        FVector PumpLanding = FVector::ZeroVector;
        TArray<FCrab> Crabs;
        TArray<FVector> PortOrigin;
        TArray<FVector2D> PortLandingXY;
        TArray<TPair<int32, int32>> Pending;
        TUniquePtr<FNavigation> Nav;
        TArray<FSeg> Geometry;
        bool bHasGeometry = false;
        int32 Wave = 0;
        int32 Queued = 0;
        int32 Emitted = 0;
        bool bSpawning = false;
        double NextPulse = 0.;
        double GeometryWait = 0.;

    private:
        bool StepSpecial(double Dt, const FVector& Player, const TArray<FSeg>& Solids, bool bCanAttack);
    };
}
