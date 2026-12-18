// Crab navigation, crab actors and TV-spawned crab waves.
#include "AfterglowNav.h"
#include "AfterglowWorkshop.h"
#include "Engine/World.h"
#include "Engine/StaticMeshActor.h"
#include "Components/StaticMeshComponent.h"
#include "Materials/MaterialInterface.h"

#include <queue>
#include <vector>

namespace Afterglow
{
    namespace
    {
        inline uint64 CellKey(int32 GX, int32 GY)
        {
            return (uint64(uint32(GX)) << 32) | uint64(uint32(GY));
        }
    }

    FVector PositionOn(const FVector& Start, const FVector& End, double Fraction, uint8 Jump)
    {
        if (Jump == JumpPump)
        {
            return PumpLaunchPosition(Start, End, Fraction);
        }
        FVector P = Start + (End - Start) * Fraction;
        if (Jump == JumpArc)
        {
            const double Top = FMath::Max(Start.Z, End.Z) + (Start.Z == End.Z ? 24. : 12.);
            const double Before = FMath::Sqrt(FMath::Max(0., Top - Start.Z));
            const double After = FMath::Sqrt(FMath::Max(0., Top - End.Z));
            P.Z = Top - FMath::Square((Before + After) * Fraction - Before);
        }
        return P;
    }

    // ------------------------------------------------------------------ FNavigation
    FNavigation::FNavigation(const TArray<FSeg>& InSolids, bool bInHasPump, const FVector& InPumpEntry, const FVector& InPumpLanding)
        : Solids(InSolids), bHasPump(bInHasPump), PumpEntry(InPumpEntry), PumpLanding(InPumpLanding)
    {
        for (int32 Index = 0; Index < Solids.Num(); ++Index)
        {
            const FSeg& S = Solids[Index];
            const int32 GX0 = (int32)FMath::FloorToDouble((S.Lo.X - RADIUS) / CELL);
            const int32 GX1 = (int32)FMath::FloorToDouble((S.Hi.X + RADIUS) / CELL);
            const int32 GY0 = (int32)FMath::FloorToDouble((S.Lo.Y - RADIUS) / CELL);
            const int32 GY1 = (int32)FMath::FloorToDouble((S.Hi.Y + RADIUS) / CELL);
            for (int32 GX = GX0; GX <= GX1; ++GX)
            {
                for (int32 GY = GY0; GY <= GY1; ++GY)
                {
                    Buckets.FindOrAdd(CellKey(GX, GY)).Add(Index);
                }
            }
        }
    }

    const TArray<int32>* FNavigation::Nearby(double x, double y) const
    {
        const uint64 Key = CellKey((int32)FMath::FloorToDouble(x / CELL), (int32)FMath::FloorToDouble(y / CELL));
        return Buckets.Find(Key);
    }

    bool FNavigation::Clear(double x, double y, double z) const
    {
        const TArray<int32>* List = Nearby(x, y);
        if (!List) { return true; }
        for (int32 Index : *List)
        {
            const FSeg& S = Solids[Index];
            if (S.Lo.X - RADIUS < x && x < S.Hi.X + RADIUS && S.Lo.Y - RADIUS < y && y < S.Hi.Y + RADIUS
                && z < S.Hi.Z - .01 && z + CRAB_BODY_HEIGHT > S.Lo.Z + .01)
            {
                return false;
            }
        }
        return true;
    }

    TArray<FVector> FNavigation::LandingSurfaces(double x, double y) const
    {
        const double Margin = 5.;
        TArray<double> Heights;
        if (const TArray<int32>* List = Nearby(x, y))
        {
            for (int32 Index : *List)
            {
                const FSeg& S = Solids[Index];
                if (S.Lo.X + Margin <= x && x <= S.Hi.X - Margin
                    && S.Lo.Y + Margin <= y && y <= S.Hi.Y - Margin
                    && 0. <= S.Hi.Z && S.Hi.Z <= 210.)
                {
                    const double H = FMath::RoundToDouble(S.Hi.Z * 1000.) / 1000.;
                    Heights.AddUnique(H);
                }
            }
        }
        Heights.Sort();
        TArray<FVector> Out;
        for (double H : Heights)
        {
            if (Clear(x, y, H)) { Out.Add(FVector(x, y, H)); }
        }
        return Out;
    }

    const TArray<FVector>& FNavigation::Surfaces(double x, double y)
    {
        const FNavXY Key{ x, y };
        if (TArray<FVector>* Found = Floors.Find(Key))
        {
            return *Found;
        }
        return Floors.Add(Key, LandingSurfaces(x, y));
    }

    TArray<FVector> FNavigation::NearbyNodes(const FVector& Point)
    {
        const double GX = FMath::RoundToDouble(Point.X / CELL) * CELL;
        const double GY = FMath::RoundToDouble(Point.Y / CELL) * CELL;
        TArray<FVector> Nodes;
        for (int32 DX = -1; DX <= 1; ++DX)
        {
            for (int32 DY = -1; DY <= 1; ++DY)
            {
                Nodes.Append(Surfaces(GX + DX * CELL, GY + DY * CELL));
            }
        }
        return Nodes;
    }

    bool FNavigation::ClearEdge(const FVector& Start, const FVector& End, uint8 Jump) const
    {
        const int32 Steps = FMath::Max(1, (int32)FMath::CeilToDouble(FVector::Dist(Start, End) / 2.));
        for (int32 i = 1; i <= Steps; ++i)
        {
            const FVector P = PositionOn(Start, End, double(i) / double(Steps), Jump);
            if (!Clear(P.X, P.Y, P.Z)) { return false; }
            if (Jump == JumpNone)
            {
                bool bOnSurface = false;
                if (const TArray<int32>* List = Nearby(P.X, P.Y))
                {
                    for (int32 Index : *List)
                    {
                        const FSeg& S = Solids[Index];
                        if (S.Lo.X <= P.X && P.X <= S.Hi.X && S.Lo.Y <= P.Y && P.Y <= S.Hi.Y && FMath::Abs(S.Hi.Z - P.Z) < .01)
                        {
                            bOnSurface = true;
                            break;
                        }
                    }
                }
                if (!bOnSurface) { return false; }
            }
        }
        return true;
    }

    bool FNavigation::Walkable(const FVector& Start, const FVector& End) const
    {
        return FMath::Abs(Start.Z - End.Z) < .01 && ClearEdge(Start, End, JumpNone);
    }

    const TArray<FNavEdge>& FNavigation::Neighbors(const FVector& Start)
    {
        if (const TArray<FNavEdge>* Cached = Edges.Find(Start))
        {
            return *Cached;
        }
        TArray<FNavEdge> Paths;
        const double x = Start.X, y = Start.Y, z = Start.Z;
        static const int32 Directions[4][2] = { {1, 0}, {-1, 0}, {0, 1}, {0, -1} };
        for (int32 Dir = 0; Dir < 4; ++Dir)
        {
            const int32 dx = Directions[Dir][0], dy = Directions[Dir][1];
            bool bFlat = true;
            FVector Last = Start;
            for (int32 Length = 1; Length <= 5; ++Length)
            {
                const double Distance = Length * CELL;
                const TArray<FVector>& Surf = Surfaces(x + dx * Distance, y + dy * Distance);
                bool bHasLevel = false;
                FVector Level = FVector::ZeroVector;
                for (const FVector& End : Surf)
                {
                    if (FMath::Abs(End.Z - z) < .01) { Level = End; bHasLevel = true; break; }
                }
                bFlat = bFlat && bHasLevel && ClearEdge(Last, Level, JumpNone);
                if (bHasLevel) { Last = Level; }
                TArray<FVector> SurfCopy = Surf;
                for (const FVector& End : SurfCopy)
                {
                    const double Rise = End.Z - z;
                    if (FMath::Abs(Rise) < .01 && bFlat)
                    {
                        if (Length == 1)
                        {
                            Paths.Add({ End, JumpNone, double(CELL) });
                        }
                    }
                    else if (-MAX_DROP <= Rise && Rise <= MAX_RISE && ClearEdge(Start, End, JumpArc))
                    {
                        Paths.Add({ End, JumpArc, Distance * 1.35 + 18. + FMath::Abs(Rise) * .4 });
                    }
                }
            }
        }
        return Edges.Add(Start, MoveTemp(Paths));
    }

    TArray<FNavEdge> FNavigation::Smooth(const FVector& Start, const TArray<FNavEdge>& Path) const
    {
        TArray<FNavEdge> Result;
        int32 Index = 0;
        const int32 Num = Path.Num();
        FVector Current = Start;
        while (Index < Num)
        {
            FVector Node = Path[Index].Node;
            const uint8 Jump = Path[Index].Jump;
            if (Jump == JumpNone)
            {
                int32 Last = Index;
                while (Last + 1 < Num && Path[Last + 1].Jump == JumpNone) { ++Last; }
                while (Last > Index && !Walkable(Current, Path[Last].Node)) { --Last; }
                Index = Last;
                Node = Path[Last].Node;
            }
            Result.Add({ Node, Jump, 0. });
            Current = Node;
            ++Index;
        }
        return Result;
    }

    TArray<FNavEdge> FNavigation::Route(const FVector& Start, const FVector& Target)
    {
        if (bHasPump)
        {
            if (FMath::Abs(Start.Z - PumpEntry.Z) <= 1. && Target.Z >= PumpLanding.Z - 1.
                && ClearEdge(PumpEntry, PumpLanding, JumpPump))
            {
                TArray<FNavEdge> Approach = FindRoute(Start, PumpEntry);
                const FVector Last = Approach.Num() ? Approach.Last().Node : Start;
                if (FVector::Dist(Last, PumpEntry) <= .75)
                {
                    Approach.Add({ PumpLanding, JumpPump, 0. });
                    return Approach;
                }
                if (Walkable(Last, PumpEntry))
                {
                    Approach.Add({ PumpEntry, JumpNone, 0. });
                    Approach.Add({ PumpLanding, JumpPump, 0. });
                    return Approach;
                }
            }
        }
        return FindRoute(Start, Target);
    }

    TArray<FNavEdge> FNavigation::FindRoute(const FVector& Start, const FVector& Target)
    {
        const double tx = Target.X, ty = Target.Y, tz = Target.Z;
        TArray<FVector> Candidates;
        for (const FVector& P : LandingSurfaces(tx, ty)) { if (P.Z <= tz + 3.) { Candidates.Add(P); } }
        for (const FVector& P : NearbyNodes(Target)) { if (P.Z <= tz + 3.) { Candidates.Add(P); } }
        if (!Candidates.Num()) { return {}; }
        FVector Goal = Candidates[0];
        double GoalDist = FVector::Dist(Goal, Target);
        for (int32 i = 1; i < Candidates.Num(); ++i)
        {
            const double D = FVector::Dist(Candidates[i], Target);
            if (D < GoalDist) { GoalDist = D; Goal = Candidates[i]; }
        }
        if (FVector::Dist(Start, Goal) < .75) { return {}; }
        if (Walkable(Start, Goal)) { return { FNavEdge{ Goal, JumpNone, 0. } }; }
        const double Gap = FVector2D::Distance(FVector2D(Start.X, Start.Y), FVector2D(Goal.X, Goal.Y));
        const double Rise = Goal.Z - Start.Z;
        if (6. <= Gap && Gap <= 5. * CELL && -MAX_DROP <= Rise && Rise <= MAX_RISE && ClearEdge(Start, Goal, JumpArc))
        {
            return { FNavEdge{ Goal, JumpArc, 0. } };
        }

        auto Estimate = [&Goal](const FVector& N) { return FVector::Dist(N, Goal); };

        TArray<FVector> Entries;
        for (const FVector& N : NearbyNodes(Start)) { if (Walkable(Start, N)) { Entries.Add(N); } }
        if (!Entries.Num()) { return {}; }

        struct FPrev { FVector Node; uint8 Jump = JumpNone; };
        struct FOpen { double F; double Cost; FVector Node; };
        struct FOpenLess
        {
            bool operator()(const FOpen& A, const FOpen& B) const
            {
                if (A.F != B.F) { return A.F > B.F; }
                return A.Cost > B.Cost;
            }
        };
        std::priority_queue<FOpen, std::vector<FOpen>, FOpenLess> Queue;
        TMap<FVector, double> Costs;
        TMap<FVector, FPrev> Previous;
        for (const FVector& N : Entries)
        {
            const double Cost = FVector::Dist(Start, N);
            Costs.Add(N, Cost);
            Previous.Add(N, FPrev{ Start, JumpNone });
            Queue.push(FOpen{ Cost + Estimate(N), Cost, N });
        }

        FVector Best = Start;
        int32 Expanded = 0;
        while (!Queue.empty() && Expanded < 380)
        {
            const FOpen Item = Queue.top();
            Queue.pop();
            const double Cost = Item.Cost;
            const FVector Node = Item.Node;
            const double* Known = Costs.Find(Node);
            if (!Known || Cost > *Known) { continue; }
            if (Estimate(Node) < Estimate(Best)) { Best = Node; }
            if (Node == Goal) { break; }
            if (Estimate(Node) <= 2. * CELL && Walkable(Node, Goal))
            {
                Previous.Add(Goal, FPrev{ Node, JumpNone });
                Best = Goal;
                break;
            }
            ++Expanded;
            for (const FNavEdge& Edge : Neighbors(Node))
            {
                const double NextCost = Cost + Edge.Weight;
                const double* OldCost = Costs.Find(Edge.Node);
                if (!OldCost || NextCost < *OldCost)
                {
                    Costs.Add(Edge.Node, NextCost);
                    Previous.Add(Edge.Node, FPrev{ Node, Edge.Jump });
                    Queue.push(FOpen{ NextCost + Estimate(Edge.Node), NextCost, Edge.Node });
                }
            }
        }

        TArray<FNavEdge> Path;
        int32 Guard = 0;
        while (!(Best == Start) && Guard++ < 100000)
        {
            const FPrev* Pv = Previous.Find(Best);
            if (!Pv) { break; }
            Path.Add({ Best, Pv->Jump, 0. });
            Best = Pv->Node;
        }
        Algo::Reverse(Path);
        return Smooth(Start, Path);
    }

    // ------------------------------------------------------------------ helpers
    bool BodyClear(const FVector& Start, const FVector& End, const TArray<FVector>& Peers)
    {
        const double x = Start.X, y = Start.Y, z = Start.Z;
        const double dx = End.X - x, dy = End.Y - y, dz = End.Z - z;
        const double Horizontal = dx * dx + dy * dy;
        for (const FVector& Peer : Peers)
        {
            double Low = 0., High = 1.;
            if (FMath::Abs(dz) < 1e-8)
            {
                if (FMath::Abs(z - Peer.Z) >= CRAB_BODY_HEIGHT) { continue; }
            }
            else
            {
                double A = (Peer.Z - CRAB_BODY_HEIGHT - z) / dz;
                double B = (Peer.Z + CRAB_BODY_HEIGHT - z) / dz;
                if (A > B) { Swap(A, B); }
                Low = FMath::Max(Low, A);
                High = FMath::Min(High, B);
                if (Low >= High) { continue; }
            }
            const double Closest = Horizontal ? ((Peer.X - x) * dx + (Peer.Y - y) * dy) / Horizontal : Low;
            const double t = FMath::Max(Low, FMath::Min(High, Closest));
            const double px = x + dx * t - Peer.X;
            const double py = y + dy * t - Peer.Y;
            if (px * px + py * py < CRAB_BODY_DIAMETER * CRAB_BODY_DIAMETER - .001)
            {
                return false;
            }
        }
        return true;
    }

    // ------------------------------------------------------------------ FCrab
    namespace
    {
        const FCrabPartDef CrabPartDefs[] = {
            { TEXT("Shell"), 0., 0., 8.8, -1 },
            { TEXT("EyeLeft"), 5.75, -5.1, 10.6, -1 },
            { TEXT("EyeRight"), 5.75, 5.1, 10.6, -1 },
            { TEXT("ClawLeft"), .8, -10.45, 7.2, -1 },
            { TEXT("ClawRight"), .8, 10.45, 7.2, -1 },
            { TEXT("Leg0"), .1, -7.1, 2.3, 0 },
            { TEXT("Leg1"), .1, -4.4, 2.3, 1 },
            { TEXT("Leg2"), .1, 4.4, 2.3, 2 },
            { TEXT("Leg3"), .1, 7.1, 2.3, 3 } };

        FString CrabPrefix(int32 Index)
        {
            return Index == 0 ? FString(TEXT("WorkshopBlockCrab")) : FString::Printf(TEXT("WorkshopBlockCrab%02d_"), Index);
        }
    }

    void FCrab::Init(AAfterglowWorkshop* InHost, int32 InIndex)
    {
        Host = InHost;
        Index = InIndex;
        const FString Prefix = CrabPrefix(Index);
        Parts.Reset();
        for (const FCrabPartDef& Def : CrabPartDefs)
        {
            FCrabPart Part;
            Part.Name = Def.Name;
            Part.Actor = Host ? Host->GetActorByLabel(Prefix + Def.Name) : nullptr;
            if (Part.Actor) { Part.MeshScale = Part.Actor->GetActorScale3D(); }
            Part.Front = Def.Front;
            Part.Side = Def.Side;
            Part.Height = Def.Height;
            Part.LegIndex = Def.LegIndex;
            Parts.Add(Part);
        }
        if (Host && Host->GetWorld())
        {
            UStaticMesh* Sphere = Host->LoadAsset<UStaticMesh>(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
            if (Sphere)
            {
                if (AStaticMeshActor* Head = Host->GetWorld()->SpawnActor<AStaticMeshActor>())
                {
                    UStaticMeshComponent* Mesh = Head->GetStaticMeshComponent();
                    Mesh->SetMobility(EComponentMobility::Movable);
                    Mesh->SetStaticMesh(Sphere);
                    Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
                    if (UMaterialInterface* Material = Host->LoadAsset<UMaterialInterface>(TEXT("/Game/Materials/M_Workshop_ochre.M_Workshop_ochre")))
                    {
                        Mesh->SetMaterial(0, Material);
                    }
                    FCrabPart Part;
                    Part.Name = TEXT("Head");
                    Part.Actor = Head;
                    Part.MeshScale = FVector(.12, .12, .12);
                    Part.Front = 8.;
                    Part.Height = 13.;
                    Parts.Add(Part);
                }
            }
        }
        Hide();
    }

    void FCrab::Hide()
    {
        State = ECrabState::Hidden;
        Size = 1.;
        for (FCrabPart& Part : Parts)
        {
            if (Part.Actor)
            {
                Part.Actor->SetActorScale3D(Part.MeshScale);
                Part.Actor->SetActorHiddenInGame(true);
            }
        }
    }

    void FCrab::Launch(const FVector& InOrigin, const FVector& InLanding, int32 Hits)
    {
        State = ECrabState::Launch;
        Hp = Hits;
        Armor = 1;
        bElite = false;
        BurstClock = 0.;
        MeleeWindup = MeleeCooldown = 0.;
        Origin = InOrigin;
        Landing = InLanding;
        Position = InOrigin;
        Yaw = 180.;
        WalkCycle = 0.;
        Elapsed = 0.;
        Repath = .035 * (Index % 4);
        Path.Reset();
        bHasSegment = false;
        Pose();
        for (FCrabPart& Part : Parts)
        {
            if (!Part.Actor) { continue; }
            if (UStaticMeshComponent* SMC = Part.Actor->FindComponentByClass<UStaticMeshComponent>())
            {
                SMC->SetVisibility(true);
            }
            Part.Actor->SetActorHiddenInGame(false);
        }
    }

    void FCrab::Pose(bool bMoving, double Pitch)
    {
        const double x = Position.X, y = Position.Y, z = Position.Z;
        const double Angle = FMath::DegreesToRadians(Yaw);
        const double Sine = FMath::Sin(Angle), Cosine = FMath::Cos(Angle);
        const double P = FMath::DegreesToRadians(Pitch);
        const double PS = FMath::Sin(P), PC = FMath::Cos(P);
        const double Stride = bMoving ? FMath::Sin(WalkCycle) : 0.;
        const FRotator Rotation(Pitch, Yaw, 0.);
        for (FCrabPart& Part : Parts)
        {
            if (!Part.Actor) { continue; }
            double Front = Part.Front, Side = Part.Side, Height = Part.Height;
            if (Part.LegIndex >= 0)
            {
                const double Direction = (Part.LegIndex % 2) ? 1. : -1.;
                Height += FMath::Max(0., Stride * Direction) * 1.1;
                Front += Stride * Direction * 1.25;
            }
            const double Offset = Height - 7.;
            const double NewFront = Front * PC - Offset * PS;
            const double NewHeight = 7. + Front * PS + Offset * PC;
            Part.Actor->SetActorLocation(
                FVector(x + Size * (NewFront * Cosine - Side * Sine), y + Size * (NewFront * Sine + Side * Cosine), z + Size * NewHeight),
                false, nullptr, ETeleportType::None);
            Part.Actor->SetActorRotation(Rotation, ETeleportType::None);
        }
    }

    void FCrab::Defeat(FNavigation& Nav)
    {
        State = ECrabState::Defeated;
        Hp = 0;
        Elapsed = 0.;
        FallFrom = Position.Z;
        const FVector Pos = Position;
        double Best = 0.;
        bool bFound = false;
        for (const FVector& P : Nav.LandingSurfaces(Pos.X, Pos.Y))
        {
            if (P.Z <= Pos.Z + .01 && (!bFound || P.Z > Best)) { Best = P.Z; bFound = true; }
        }
        RestHeight = bFound ? Best : 0.;
    }

    void FCrab::FinishAnimation(double dt)
    {
        if (State != ECrabState::Defeated) { return; }
        Elapsed += dt;
        if (Elapsed >= 2.)
        {
            Hide();
            return;
        }
        const double x = Position.X, y = Position.Y;
        Position = FVector(x, y, FMath::Max(RestHeight, FallFrom - 250. * Elapsed * Elapsed));
        const double Progress = FMath::Min(1., Elapsed / .30);
        Pose(false, 92. * (1. - FMath::Square(1. - Progress)));
    }

    FVector FCrab::HeadCenter() const
    {
        const double Angle = FMath::DegreesToRadians(Yaw);
        return Position + Size * FVector(8. * FMath::Cos(Angle), 8. * FMath::Sin(Angle), 13.);
    }

    bool FCrab::RayDistance(const FVector& InOrigin, const FVector& Direction, double Reach, double& OutDistance) const
    {
        if (State != ECrabState::Launch && State != ECrabState::Active) { return false; }
        double Best = Reach;
        bool bHit = false;
        auto TestSphere = [&](const FVector& Center, double Radius)
        {
            const FVector Delta = Center - InOrigin;
            const double Along = FVector::DotProduct(Delta, Direction);
            const double Discriminant = FMath::Square(Along) + FMath::Square(Radius) - Delta.SizeSquared();
            if (Discriminant < 0. || Along + FMath::Sqrt(Discriminant) < 0.) { return; }
            const double Entry = FMath::Max(0., Along - FMath::Sqrt(Discriminant));
            if (Entry <= Best) { Best = Entry; bHit = true; }
        };
        TestSphere(HitCenter(), 10. * Size);
        TestSphere(HeadCenter(), 6. * Size);
        OutDistance = Best;
        return bHit;
    }

    bool FCrab::Sidestep(double dt, const FVector& Goal, FNavigation& Nav, const TArray<FVector>& Peers)
    {
        const double x = Position.X, y = Position.Y, z = Position.Z;
        const double Angle = FMath::Atan2(Goal.Y - y, Goal.X - x);
        const double Stride = WALK_SPEED * dt * .75;
        for (double Dir : { 1., -1. })
        {
            const FVector Side(x - FMath::Sin(Angle) * Stride * Dir, y + FMath::Cos(Angle) * Stride * Dir, z);
            if (BodyClear(Position, Side, Peers) && Nav.Walkable(Position, Side))
            {
                Position = Side;
                WalkCycle += dt * 17.;
                return true;
            }
        }
        return false;
    }

    bool FCrab::Update(double dt, const FVector& Player, const TArray<FSeg>& InSolids, FNavigation& Nav, bool bCanAttack,
                       const TArray<FVector>& Peers, const TArray<FVector>& Bodies)
    {
        if (State == ECrabState::Launch)
        {
            const double t = FMath::Min(1., (Elapsed + dt) / .62);
            const double Across = 1. - FMath::Square(1. - t);
            const double x = Origin.X + (Landing.X - Origin.X) * Across;
            const double y = Origin.Y + (Landing.Y - Origin.Y) * Across;
            const double z = Origin.Z + (Landing.Z - Origin.Z) * t * t * t + FMath::Sin(PI * t) * 6.;
            const FVector NewPos = t == 1. ? Landing : FVector(x, y, z);
            if (!BodyClear(Position, NewPos, Bodies)) { return false; }
            Elapsed += dt;
            Position = NewPos;
            if (t == 1.) { State = ECrabState::Active; }
            Pose();
            return false;
        }
        if (State != ECrabState::Active)
        {
            FinishAnimation(dt);
            return false;
        }
        MeleeCooldown = FMath::Max(0., MeleeCooldown - dt);
        const bool bInReach = FVector::Dist(Position, Player) < 19. * FMath::Sqrt(Size)
            && !BlocksView(Position + FVector(0., 0., 11.), Player + FVector(0., 0., 12.), InSolids, FString());
        if (MeleeWindup > 0.)
        {
            MeleeWindup = FMath::Max(0., MeleeWindup - dt);
            Pose(false, -12.);
            if (MeleeWindup > 0.) { return false; }
            MeleeCooldown = .8;
            return bCanAttack && bInReach;
        }
        if (bCanAttack && bInReach && MeleeCooldown <= 0.)
        {
            MeleeWindup = .34;
            if (Host) { Host->PlaySound(TEXT("Bounce"), Position, .65); }
            Pose(false, -12.);
            return false;
        }

        Repath -= dt;
        if (Repath <= 0. && bHasSegment && SegJump == JumpNone)
        {
            bHasSegment = false;
        }
        if (!bHasSegment)
        {
            if (Repath <= 0.)
            {
                Path = Nav.Route(Position, Player);
                Repath = .39 + .04 * (Index % 4);
            }
            if (Path.Num())
            {
                const FNavEdge Edge = Path[0];
                Path.RemoveAt(0, 1, EAllowShrinking::No);
                const FVector End = Edge.Node;
                const uint8 Jump = Edge.Jump;
                const double Distance = FVector2D::Distance(FVector2D(Position.X, Position.Y), FVector2D(End.X, End.Y));
                if (Jump != JumpNone && (!BodyClear(End, End, Peers) || !Nav.Walkable(End, End)))
                {
                    Path.Reset();
                    const bool bAvoided = Sidestep(dt, End, Nav, Peers);
                    Repath = bAvoided ? 0. : .14;
                    Pose(bAvoided);
                    return false;
                }
                if (Distance > .001)
                {
                    const double Speed = Jump != JumpNone ? NAV_JUMP_SPEED : WALK_SPEED;
                    const double Duration = Jump == JumpPump ? PUMP_DURATION : Distance / Speed;
                    bHasSegment = true;
                    SegStart = Position;
                    SegEnd = End;
                    SegJump = Jump;
                    SegDuration = Duration;
                    Elapsed = 0.;
                }
            }
        }
        const bool bMoving = bHasSegment;
        uint8 Jump = JumpNone;
        if (bMoving)
        {
            const FVector Start = SegStart, End = SegEnd;
            Jump = SegJump;
            const double Duration = SegDuration;
            const double NewElapsed = FMath::Min(Duration, Elapsed + dt);
            const FVector NewPos = NewElapsed == Duration ? End : PositionOn(Start, End, NewElapsed / Duration, Jump);
            if (!BodyClear(Position, NewPos, Jump != JumpNone ? Bodies : Peers))
            {
                bool bAvoided = false;
                if (Jump == JumpNone)
                {
                    Path.Reset();
                    bHasSegment = false;
                    bAvoided = Sidestep(dt, End, Nav, Peers);
                    Repath = bAvoided ? 0. : .14;
                }
                Pose(bAvoided);
                return false;
            }
            Position = NewPos;
            Elapsed = NewElapsed;
            const double DesiredYaw = FMath::RadiansToDegrees(FMath::Atan2(End.Y - Start.Y, End.X - Start.X));
            double Turn = FMath::Fmod(DesiredYaw - Yaw + 180., 360.);
            if (Turn < 0.) { Turn += 360.; }
            Turn -= 180.;
            Yaw += FMath::Max(-600. * dt, FMath::Min(600. * dt, Turn));
            if (Elapsed == Duration)
            {
                Position = End;
                bHasSegment = false;
            }
            WalkCycle += dt * 21.;
        }
        Pose(bMoving && Jump == JumpNone);
        return false;
    }

    // ------------------------------------------------------------------ FCrabWaves
    FCrabWaves::FCrabWaves(AAfterglowWorkshop* InHost, const TMap<FString, AActor*>& Actors, bool bInPump,
                           const TArray<FString>& SpawnPorts)
        : Host(InHost), bPump(bInPump)
    {
        PumpCenter = PUMP_CENTER;
        PumpLanding = PUMP_LANDING;
        AActor* Desk = nullptr;
        if (AActor* const* FoundDesk = Actors.Find(FString(TEXT("CrabTVDesk")))) { Desk = *FoundDesk; }
        if (!Desk) { bValid = false; return; }

        Crabs.SetNum(16);
        for (int32 i = 0; i < 16; ++i)
        {
            Crabs[i].Init(Host, i);
            if (Host && Crabs[i].Parts.Num() && !Crabs[i].Parts[0].Actor) { bValid = false; }
        }
        FVector DeskCenter, DeskExtent;
        Desk->GetActorBounds(false, DeskCenter, DeskExtent);
        const double Front = DeskCenter.X - DeskExtent.X;
        PortOrigin.Reset();
        PortLandingXY.Reset();
        for (int32 i = 0; i < SpawnPorts.Num(); ++i)
        {
            AActor* const* Found = Actors.Find(SpawnPorts[i]);
            if (!Found || !*Found) { bValid = false; continue; }
            FVector Center, Extent;
            (*Found)->GetActorBounds(false, Center, Extent);
            PortOrigin.Add(FVector(Center.X - Extent.X - 2., Center.Y, Center.Z - 4.));
            PortLandingXY.Add(FVector2D(Front - (i < 2 ? 18. : 44.), Center.Y));
        }
        if (PortOrigin.IsEmpty() || PortOrigin.Num() != SpawnPorts.Num()) { bValid = false; }
        Reset();
    }

    TUniquePtr<FCrabWaves> FCrabWaves::FromScene(AAfterglowWorkshop* Host, const TMap<FString, AActor*>& Actors, bool bPump,
                                                 const TArray<FString>& SpawnPorts)
    {
        TUniquePtr<FCrabWaves> Result = MakeUnique<FCrabWaves>(Host, Actors, bPump, SpawnPorts);
        if (!Result->bValid)
        {
            return nullptr;
        }
        return Result;
    }

    void FCrabWaves::Reset()
    {
        bBossFight = false;
        bEliteEncounter = false;
        EliteCount = 0;
        SlamClock = 0.;
        Wave = 0;
        Queued = 0;
        Emitted = 0;
        bSpawning = false;
        NextPulse = 0.;
        GeometryWait = 0.;
        Pending.Reset();
        bHasGeometry = false;
        Geometry.Reset();
        Nav.Reset();
        for (FCrab& Crab : Crabs) { Crab.Hide(); }
    }

    void FCrabWaves::StartBoss(const FVector& Position)
    {
        Reset();
        bBossFight = true;
        FCrab& Boss = Crabs[0];
        Boss.Size = 2.6;
        Boss.Launch(Position, Position, 18);
        Boss.State = ECrabState::Active;
        Boss.Armor = 3;
        for (FCrabPart& Part : Boss.Parts)
        {
            if (Part.Actor) { Part.Actor->SetActorScale3D(Part.MeshScale * Boss.Size); }
        }
    }

    void FCrabWaves::StartElites(const TArray<FVector>& Positions, int32 RequiredCrystals)
    {
        Reset();
        EliteCount = FMath::Min3(Positions.Num(), Crabs.Num(), RequiredCrystals);
        bEliteEncounter = EliteCount > 0;
        for (int32 Index = 0; Index < Crabs.Num() && Index < Positions.Num(); ++Index)
        {
            FCrab& Crab = Crabs[Index];
            Crab.Size = Index < EliteCount ? 1.45 : 1.;
            Crab.Launch(Positions[Index], Positions[Index], Index < EliteCount ? 6 : 3);
            Crab.State = ECrabState::Active;
            Crab.bElite = Index < EliteCount;
            Crab.Armor = Crab.bElite ? 3 : 1;
            Crab.BurstClock = Index * -.65;
            for (FCrabPart& Part : Crab.Parts)
            {
                if (Part.Actor) { Part.Actor->SetActorScale3D(Part.MeshScale * Crab.Size); }
            }
            Crab.Pose();
        }
    }

    bool FCrabWaves::IsInsideSlam(const FVector& Feet) const
    {
        return Feet.Z < SlamCenter.Z + 22. && FVector::DistSquared2D(Feet, SlamCenter) <= FMath::Square(SlamRadius);
    }

    bool FCrabWaves::IsBossShielded() const
    {
        return bBossFight && Crabs[0].Hp > 0 && SlamClock < 2.4;
    }

    void FCrabWaves::Occupied(int32 SelfIndex, TArray<FVector>& OutBodies, TArray<FVector>& OutOccupied) const
    {
        OutBodies.Reset();
        OutOccupied.Reset();
        for (int32 i = 0; i < Crabs.Num(); ++i)
        {
            const FCrab& Other = Crabs[i];
            if (i == SelfIndex || (Other.State != ECrabState::Launch && Other.State != ECrabState::Active)) { continue; }
            OutBodies.Add(Other.Position);
            OutOccupied.Add(Other.Position);
            if (Other.State == ECrabState::Launch)
            {
                OutOccupied.Add(Other.Landing);
            }
            else if (Other.State == ECrabState::Active && Other.bHasSegment && Other.SegJump != JumpNone)
            {
                OutOccupied.Add(Other.SegEnd);
            }
        }
    }

    void FCrabWaves::LaunchPending()
    {
        TArray<TPair<int32, int32>> Waiting;
        for (const TPair<int32, int32>& Item : Pending)
        {
            const int32 Slot = Item.Key;
            const int32 Port = Item.Value;
            FCrab& Crab = Crabs[Slot];
            const FVector Origin = PortOrigin.IsValidIndex(Port) ? PortOrigin[Port] : FVector::ZeroVector;
            const FVector2D XY = PortLandingXY.IsValidIndex(Port) ? PortLandingXY[Port] : FVector2D::ZeroVector;
            FVector Landing(XY.X, XY.Y, 0.);
            bool bFound = false;
            double BestZ = 0.;
            if (Nav)
            {
                for (const FVector& P : Nav->LandingSurfaces(XY.X, XY.Y))
                {
                    if (P.Z < Origin.Z - 15. && (!bFound || P.Z > BestZ)) { BestZ = P.Z; Landing = P; bFound = true; }
                }
            }
            TArray<FVector> Bodies, OccupiedList;
            Occupied(Slot, Bodies, OccupiedList);
            if (BodyClear(Origin, Origin, OccupiedList) && BodyClear(Landing, Landing, OccupiedList))
            {
                Crab.Launch(Origin, Landing, Wave + 1);
            }
            else
            {
                Waiting.Add(Item);
            }
        }
        Pending = MoveTemp(Waiting);
    }

    int32 FCrabWaves::FindFirstHit(const FVector& Origin, const FVector& Direction, double& Reach) const
    {
        int32 Nearest = -1;
        double Best = Reach;
        for (int32 i = 0; i < Crabs.Num(); ++i)
        {
            double Distance = 0.;
            if (Crabs[i].RayDistance(Origin, Direction, Best, Distance))
            {
                if (Nearest < 0 || Distance < Best)
                {
                    Nearest = i;
                    Best = Distance;
                }
            }
        }
        if (Nearest >= 0)
        {
            Reach = Best;
        }
        return Nearest;
    }

    void FCrabWaves::Damage(int32 CrabIndex, bool bHeadshot)
    {
        if (!Crabs.IsValidIndex(CrabIndex)) { return; }
        FCrab& Crab = Crabs[CrabIndex];
        if (Crab.Hp <= 0 || (CrabIndex == 0 && IsBossShielded())) { return; }
        const int32 RawDamage = bHeadshot ? 2 : 1;
        const int32 ArmorDamage = FMath::Min(Crab.Armor, RawDamage);
        Crab.Armor -= ArmorDamage;
        Crab.Hp = FMath::Max(0, Crab.Hp - (RawDamage - ArmorDamage));
        if (Host)
        {
            const TCHAR* Label = ArmorDamage > 0 ? (Crab.Armor == 0 ? TEXT("破甲") : TEXT("打甲"))
                                               : (bHeadshot ? TEXT("爆头") : TEXT("命中"));
            Host->HitFeedback = FString::Printf(TEXT("%s  %d"), Label, RawDamage * 10);
            Host->HitFeedbackTime = .8;
            Host->PlaySound(ArmorDamage > 0 ? TEXT("Crystal") : TEXT("Bounce"), Crab.HitCenter(),
                            bHeadshot || ArmorDamage > 0 && Crab.Armor == 0 ? 1.55 : .95);
        }
        if (Crab.Hp == 0 && Nav.IsValid())
        {
            Crab.Defeat(*Nav);
        }
    }

    void FCrabWaves::DamageArea(const FVector& Point, double Radius)
    {
        for (int32 i = 0; i < Crabs.Num(); ++i)
        {
            const FCrab& Crab = Crabs[i];
            if ((Crab.State == ECrabState::Active || Crab.State == ECrabState::Launch)
                && FVector::Dist(Point, Crab.HitCenter()) <= Radius)
            {
                Damage(i);
            }
        }
    }

    void FCrabWaves::FinishAnimations(double dt)
    {
        for (FCrab& Crab : Crabs)
        {
            if (Crab.State == ECrabState::Defeated)
            {
                Crab.FinishAnimation(dt);
            }
        }
    }

    bool FCrabWaves::Step(double dt, const FVector& Player, const TArray<FSeg>& InSolids, bool bCanAttack, bool& bOutCleared)
    {
        bOutCleared = false;
        if (bBossFight)
        {
            FCrab& Boss = Crabs[0];
            if (!Nav)
            {
                Nav = MakeUnique<FNavigation>(InSolids, bPump, PumpCenter, PumpLanding);
            }
            NextPulse += dt;
            if (Boss.Hp <= 0)
            {
                FinishAnimations(dt);
                return false;
            }
            const double Previous = SlamClock;
            SlamClock += dt;
            if (Previous < 2.4 && SlamClock >= 2.4)
            {
                SlamCenter = Boss.Position;
                if (Host) { Host->Notify(TEXT("巨蟹蓄力！离开琥珀色圆圈")); }
            }
            if (SlamClock >= 2.4 && SlamClock < 3.85)
            {
                const double Jump = FMath::Clamp((SlamClock - 3.12) / .73, 0., 1.);
                Boss.Position = SlamCenter + FVector(0., 0., 48. * FMath::Sin(PI * Jump));
                Boss.Pose();
                return false;
            }
            if (Previous < 3.85 && SlamClock >= 3.85)
            {
                Boss.Position = SlamCenter;
                Boss.Pose();
                if (Host)
                {
                    Host->PlaySound(TEXT("Door"), SlamCenter, .55);
                    if (IsInsideSlam(Player)) { Host->HitPlayer(32, SlamCenter); }
                }
                return false;
            }
            if (SlamClock > 5.6) { SlamClock = 0.; }
            if (SlamClock >= 3.85) { return false; }
            const TArray<FVector> NoPeers;
            return Boss.Update(dt, Player, InSolids, *Nav, bCanAttack, NoPeers, NoPeers);
        }
        if (bEliteEncounter)
        {
            if (!Nav || Geometry != InSolids)
            {
                Geometry = InSolids;
                Nav = MakeUnique<FNavigation>(InSolids, bPump, PumpCenter, PumpLanding);
            }
            bool bMeleeHit = false;
            for (int32 Index = 0; Index < Crabs.Num(); ++Index)
            {
                FCrab& Crab = Crabs[Index];
                if (Crab.Hp <= 0) { continue; }
                TArray<FVector> Bodies, Peers;
                Occupied(Index, Bodies, Peers);
                const FVector Eye = Crab.HeadCenter();
                const FVector Target = Player + FVector(0., 0., 15.);
                const double Distance = FVector::Dist(Eye, Target);
                if (!Crab.bElite || ((Distance > 240. || BlocksView(Eye, Target, InSolids, FString())) && Crab.BurstClock < .75))
                {
                    bMeleeHit |= Crab.Update(dt, Player, InSolids, *Nav, bCanAttack && !Crab.bElite, Peers, Bodies);
                    continue;
                }
                Crab.Yaw = (Target - Eye).Rotation().Yaw;
                const double Before = Crab.BurstClock;
                Crab.BurstClock += dt;
                if (Before < .75 && Crab.BurstClock >= .75)
                {
                    Crab.BurstTarget = Target;
                    if (Host)
                    {
                        Host->PlaySound(TEXT("Pulse"), Eye, 1.8);
                        Host->Notify(TEXT("精英正在瞄准，移出射线或找掩体"));
                    }
                }
                for (double ShotTime : { 1.25, 1.43, 1.61 })
                {
                    if (Before >= ShotTime || Crab.BurstClock < ShotTime) { continue; }
                    if (Host) { Host->PlaySound(TEXT("Bounce"), Eye, .7); }
                    if (Host && FVector::Dist(Target, Crab.BurstTarget) < 13. &&
                        !BlocksView(Eye, Target, InSolids, FString()))
                    {
                        Host->HitPlayer(7, Crab.Position);
                    }
                }
                if (Crab.BurstClock > 3.15) { Crab.BurstClock = 0.; }
                Crab.Pose(false, Crab.BurstClock >= .75 && Crab.BurstClock < 1.25 ? -10. : 0.);
            }
            FinishAnimations(dt);
            return bMeleeHit;
        }
        if (!bSpawning)
        {
            bool bAnyBusy = false;
            for (const FCrab& Crab : Crabs)
            {
                if (Crab.State != ECrabState::Hidden) { bAnyBusy = true; break; }
            }
            if (Queued <= Wave || bAnyBusy)
            {
                FinishAnimations(dt);
                return false;
            }
            ++Wave;
            Emitted = 0;
            NextPulse = 1.;
            bSpawning = true;
        }

        GeometryWait -= dt;
        if (GeometryWait <= 0. && (!bHasGeometry || Geometry != InSolids))
        {
            Geometry = InSolids;
            bHasGeometry = true;
            Nav = MakeUnique<FNavigation>(InSolids, bPump, PumpCenter, PumpLanding);
            GeometryWait = .18;
        }

        NextPulse -= dt;
        if (Emitted < 4 && NextPulse <= 0.)
        {
            const int32 Count = PortOrigin.Num();
            for (int32 Port = 0; Port < Count; ++Port)
            {
                Pending.Add(TPair<int32, int32>(Emitted * Count + Port, Port));
            }
            ++Emitted;
            NextPulse += 1.;
        }
        if (Pending.Num())
        {
            LaunchPending();
        }

        bool bHit = false;
        if (Nav.IsValid())
        {
            TArray<FVector> Bodies, PeersArray;
            for (int32 i = 0; i < Crabs.Num(); ++i)
            {
                FCrab& Crab = Crabs[i];
                if (Crab.State == ECrabState::Hidden) { continue; }
                Occupied(i, Bodies, PeersArray);
                if (Crab.Update(dt, Player, InSolids, *Nav, bCanAttack && !bHit, PeersArray, Bodies))
                {
                    bHit = true;
                }
            }
        }

        bool bBusy = false;
        for (const FCrab& Crab : Crabs)
        {
            if (Crab.State == ECrabState::Launch || Crab.State == ECrabState::Active) { bBusy = true; break; }
        }
        bOutCleared = Emitted == 4 && Pending.Num() == 0 && !bBusy;
        if (bOutCleared)
        {
            bSpawning = false;
        }
        return bHit;
    }
}
