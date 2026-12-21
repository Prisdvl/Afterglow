#include "AfterglowWorkshop.h"

#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "Components/StaticMeshComponent.h"

using namespace Afterglow;

bool AAfterglowWorkshop::ResolveGrapple(const FVector& Feet, const FVector& Eye,
                                         const FVector& Forward, const TArray<FSeg>& Solids,
                                         FVector& Anchor, FVector& Landing, FString* Failure) const
{
    constexpr double Reach = 300.;
    constexpr double ProbeLength = 520.;
    const FSeg* HitBody = nullptr;
    double FirstHit = 1.;
    const FVector End = Eye + Forward * ProbeLength;
    for (const FSeg& Solid : Solids)
    {
        const TOptional<double> Hit = BoxEntry(Eye, End, Solid.Lo, Solid.Hi);
        if (Hit.IsSet() && Hit.GetValue() < FirstHit)
        {
            FirstHit = Hit.GetValue();
            HitBody = &Solid;
        }
    }
    auto Reject = [Failure](const TCHAR* Message)
    {
        if (Failure) { *Failure = Message; }
        return false;
    };
    if (!HitBody) { return Reject(TEXT("准星没有对准可钩住的物体")); }
    if (FirstHit * ProbeLength > Reach) { return Reject(TEXT("超出钩爪的 3 米范围")); }
    if (FirstHit * ProbeLength < 12.) { return Reject(TEXT("离钩点太近")); }

    Anchor = FMath::Lerp(Eye, End, FirstHit);
    auto CheckLanding = [&](const FVector& Candidate)
    {
        const int32 Steps = FMath::Max(24, FMath::CeilToInt(FVector::Dist(Feet, Candidate) / 2.));
        for (int32 Step = 1; Step <= Steps; ++Step)
        {
            const FVector At = PumpLaunchPosition(Feet, Candidate, double(Step) / Steps);
            for (const FSeg& Solid : Solids)
            {
                if (IntersectsBody(At, Solid.Lo, Solid.Hi)) { return false; }
            }
        }
        Landing = Candidate;
        return true;
    };
    const double Inset = RADIUS + 2.;
    const FVector Size = HitBody->Hi - HitBody->Lo;
    if (Size.X >= 2. * Inset && Size.Y >= 2. * Inset && HitBody->Hi.Z > Feet.Z + 7. &&
        HitBody->Hi.Z < Feet.Z + 118. && HitBody->Hi.Z - Anchor.Z < 70.)
    {
        const FVector OnTop(FMath::Clamp(Anchor.X, HitBody->Lo.X + Inset, HitBody->Hi.X - Inset),
                            FMath::Clamp(Anchor.Y, HitBody->Lo.Y + Inset, HitBody->Hi.Y - Inset), HitBody->Hi.Z);
        if (FVector::DistSquared(Feet, OnTop) <= FMath::Square(Reach) && CheckLanding(OnTop)) { return true; }
    }

    // Pull up to the surface and release where the player can safely land.
    const FVector Back = (Feet - Anchor).GetSafeNormal2D();
    if (Back.IsNearlyZero())
    {
        for (const FSeg& Surface : Solids)
        {
            if (Feet.X >= Surface.Lo.X + Inset && Feet.X <= Surface.Hi.X - Inset &&
                Feet.Y >= Surface.Lo.Y + Inset && Feet.Y <= Surface.Hi.Y - Inset &&
                Surface.Hi.Z <= Feet.Z + .05 && Surface.Hi.Z >= Feet.Z - 55. &&
                Anchor.Z > Feet.Z + 45.)
            {
                Landing = FVector(Feet.X, Feet.Y, Surface.Hi.Z);
                return true;
            }
        }
        return Reject(TEXT("钩点下方没有安全地面"));
    }
    // Try the closest supported point first, then shorten the pull if the surface overhangs.
    bool bHasSupport = false;
    for (double StandOff : { 18., 30., 46. })
    {
        const FVector At = Anchor + Back * StandOff;
        if (FVector::DistSquared2D(Feet, At) < FMath::Square(12.)) { continue; }
        double Top = -TNumericLimits<double>::Max();
        for (const FSeg& Surface : Solids)
        {
            if (At.X < Surface.Lo.X + Inset || At.X > Surface.Hi.X - Inset ||
                At.Y < Surface.Lo.Y + Inset || At.Y > Surface.Hi.Y - Inset ||
                Surface.Hi.Z < Feet.Z - 55. || Surface.Hi.Z > FMath::Max(Feet.Z + 7., Anchor.Z + 5.)) { continue; }
            Top = FMath::Max(Top, Surface.Hi.Z);
        }
        if (Top < Feet.Z - 55.) { continue; }
        bHasSupport = true;
        if (CheckLanding(FVector(At.X, At.Y, Top))) { return true; }
    }
    return Reject(bHasSupport ? TEXT("拉拽路径被挡住") : TEXT("钩点附近没有安全落脚处"));
}

void AAfterglowWorkshop::ReleaseGrapple()
{
    ActiveGrappleAnchor.Reset();
    GrappleCarryTime = Motion.Grounded ? 0. : .56;
    Motion.VerticalSpeed = GrappleVelocity.Z;
}

FString AAfterglowWorkshop::NearbySocket() const
{
    if (LevelNumber == 1 || InventoryCount() <= 0) { return {}; }
    const FVector Feet = Motion.Position;
    if (Feet.Z < 88. || Feet.Z > 119. || Feet.X < -148. || Feet.X > 188. || Feet.Y < -83. || Feet.Y > 139.)
    {
        return {};
    }
    double Best = FMath::Square(74.);
    FString TargetName;
    for (int32 Index = 0; Index < Level.Sockets.Num(); ++Index)
    {
        if (CrystalInstalled[Index]) { continue; }
        const double Distance = FVector::DistSquared2D(Feet, BenchPoint(Level.Sockets[Index]));
        if (Distance < Best)
        {
            Best = Distance;
            TargetName = Index == 0 ? FString(TEXT("Socket")) : FString::Printf(TEXT("Socket%d"), Index);
        }
    }
    return TargetName;
}

void AAfterglowWorkshop::HitPlayer(int32 Damage, const FVector& From)
{
    if (Damage <= 0 || Health <= 0) { return; }
    BatteryTime = 0.;
    const int32 Blocked = FMath::Min(Shield, Damage);
    Shield -= Blocked;
    Health = FMath::Max(0, Health - (Damage - Blocked));
    Stagger = .22;
    const double Relative = FMath::FindDeltaAngleDegrees(Yaw, (From - Motion.Position).Rotation().Yaw);
    DamageDirection = FMath::Abs(Relative) < 50. ? TEXT("前") :
        FMath::Abs(Relative) > 130. ? TEXT("后") : (Relative > 0. ? TEXT("右") : TEXT("左"));
    DirectionTime = .8;
    if (Blocked && Shield == 0)
    {
        PlaySound(TEXT("Crystal"), Motion.Position, .70);
        Notify(TEXT("护甲破裂，脱离火线后按 4 使用电池"));
    }
    if (!Health) { PlaySound(TEXT("Door"), Motion.Position, .55); Notify(TEXT("机体停止运转，按 Esc 后选择重来本关")); }
}

void AAfterglowWorkshop::ApplyArrivalLoadout()
{
    if (!LotteryPtr) { return; }
    if (LevelNumber > 1 && CarriedWeapons.IsEmpty() && LotteryPtr->IsHeld(TEXT("M1911")))
    {
        CarriedWeapons.Add(TEXT("M1911"));
    }
    if (LevelNumber > 1)
    {
        const FString Weapon = CarriedWeapons.Contains(ArrivalWeapon) ? ArrivalWeapon :
            CarriedWeapons.Num() ? CarriedWeapons[0] : FString();
        LotteryPtr->Equip(Weapon);
    }
}

void AAfterglowWorkshop::UpdateEncounter(double Dt, const TArray<FSeg>& SolidsNow)
{
    if (!Waves) { return; }
    if (LevelNumber > 1 && !bEliteStarted && (Motion.Position.X > -224. || bSelfTestMode))
    {
        bEliteStarted = true;
        TArray<FVector> Positions = NestLocations;
        if (LevelNumber == 2) { Positions.SetNum(2); }
        Waves->StartElites(Positions, Level.Sockets.Num());
        Notify(TEXT("警报：带晶体的精英已进入检修区"));
    }
    for (int32 Index = 0; Index < NestLocations.Num(); ++Index)
    {
        const bool bOpening = Waves->bEliteEncounter && Waves->Crabs.IsValidIndex(Index) &&
            Waves->Crabs[Index].State == ECrabState::Launch;
        const double Open = bOpening ? FMath::Clamp(Waves->Crabs[Index].Elapsed / .18, 0., 1.) : 0.;
        for (int32 Side = 0; Side < 2; ++Side)
        {
            AActor* Door = NestDoors[2 * Index + Side];
            if (!Door) { continue; }
            Door->SetActorScale3D(FVector(.197 * (1. - .97 * Open), .38, .003));
            Door->SetActorLocation(NestLocations[Index] + FVector((Side ? 1. : -1.) * (10. + 9.7 * Open), 0., .4));
        }
    }
    for (int32 Index = 0; Index < EliteAimLines.Num(); ++Index)
    {
        AActor* Line = EliteAimLines[Index];
        if (!Line) { continue; }
        const int32 Slot = Index / 2;
        const bool bTrail = Index % 2 != 0;
        const bool bVisible = (Waves->bEliteEncounter || Waves->IsBossAlive()) && Waves->Rounds.IsValidIndex(Slot);
        Line->SetActorHiddenInGame(!bVisible);
        if (!bVisible) { continue; }
        const auto& Round = Waves->Rounds[Slot];
        const FVector Dir = Round.Velocity.GetSafeNormal();
        Line->SetActorLocation(Round.Pos - Dir * (bTrail && !Round.bImpact ? 4. : 0.));
        Line->SetActorRotation(Dir.Rotation()+FRotator(0.,0.,bTrail ? 45. : 0.));
        const double Burst = .014 + Round.Age * .55;
        Line->SetActorScale3D(Round.bImpact ? FVector(.008,Burst,.012) :
            (bTrail ? FVector(.074,.006,.006) : FVector(.026,.018,.018)));
    }
    if (Waves->bEliteEncounter)
    {
        for (int32 Index = 0; Index < Waves->EliteCount && BattleCrystals.IsValidIndex(Index); ++Index)
        {
            AActor* Crystal = BattleCrystals[Index];
            if (!Crystal || Waves->Crabs[Index].Hp > 0 || CollectedSources.Contains(Index) || !Crystal->IsHidden()) { continue; }
            const FVector Feet = Waves->Crabs[Index].Position;
            const FVector Recovery = LevelNumber == 2 ? FVector(224., -152., 0.) :
                (Index == 0 ? FVector(231., 95., 0.) : FVector(143., -210., 0.));
            auto ClearFloor = [&](const FVector& At)
            {
                if (At.X < -320. || At.X > 312. || At.Y < -411. || At.Y > 226.) { return false; }
                bool bSupported = false;
                for (const FSeg& Solid : SolidsNow)
                {
                    if (IntersectsBody(At, Solid.Lo, Solid.Hi)) { return false; }
                    bSupported |= FMath::IsNearlyEqual(At.Z, Solid.Hi.Z, .1) &&
                        At.X >= Solid.Lo.X + RADIUS && At.X <= Solid.Hi.X - RADIUS &&
                        At.Y >= Solid.Lo.Y + RADIUS && At.Y <= Solid.Hi.Y - RADIUS;
                }
                return bSupported;
            };
            FVector DropFeet(Feet.X, Feet.Y, 0.);
            if (Feet.Z > 10. || !ClearFloor(DropFeet))
            {
                DropFeet = Recovery;
                if (!ClearFloor(DropFeet))
                {
                    bool bFound = false;
                    for (double Radius : { 18., 36., 62., 92. })
                    {
                        for (int32 Point = 0; Point < 8 && !bFound; ++Point)
                        {
                            const double Angle = PI * Point / 4.;
                            const FVector At = Recovery + Radius * FVector(FMath::Cos(Angle), FMath::Sin(Angle), 0.);
                            if (ClearFloor(At)) { DropFeet = At; bFound = true; }
                        }
                        if (bFound) { break; }
                    }
                    if (!bFound) { DropFeet = Level.Spawn; }
                }
            }
            Crystal->SetActorLocation(DropFeet + FVector(0., 0., 12.));
            Crystal->SetActorHiddenInGame(false);
            PlaySound(TEXT("Crystal"), Crystal->GetActorLocation());
            Notify(TEXT("精英掉落了晶体，靠近蓝色晶体按 E 拾取"));
        }
    }
    if (bReinforcementActive && !Waves->Crabs.ContainsByPredicate([](const FCrab& Crab)
    {
        return Crab.Hp > 0 && (Crab.State == ECrabState::Active || Crab.State == ECrabState::Launch);
    }))
    {
        bReinforcementActive = false;
        bUnlocked = true;
        SetSignal(LensMint);
        PlaySound(TEXT("Door"), Level.DoorCenter);
        Notify(TEXT("增援已清除。冷库维修门开启。"));
    }
    if (AttackMarker)
    {
        const bool bMark = Waves->IsSlamWarning();
        AttackMarker->SetActorHiddenInGame(!bMark);
        if (bMark)
        {
            AttackMarker->SetActorLocation(Waves->SlamCenter + FVector(0., 0., .6));
            const double Diameter = FCrabWaves::SlamRadius * .02;
            AttackMarker->SetActorScale3D(FVector(Diameter, Diameter, .004));
        }
        const bool bBossAlive = Waves->bBossFight && Waves->Crabs.IsValidIndex(0) && Waves->Crabs[0].Hp > 0;
        if (!bBossAlive) { ImpactPulse = 0.; }
        if (bBossAlive && Waves->bSlamCommitted && LastSlamClock < FCrabWaves::SlamImpactTime &&
            Waves->SlamClock >= FCrabWaves::SlamImpactTime)
        {
            ImpactPulse = .44;
        }
        LastSlamClock = Waves->SlamClock;
        const bool bImpact = ImpactPulse > 0. && bBossAlive;
        const double Flight = FMath::Clamp(1. - ImpactPulse / .44, 0., 1.);
        const double Radius = bMark ? FCrabWaves::SlamRadius : FCrabWaves::SlamRadius * (.77 + .64 * Flight);
        const bool bSpecial = Waves->IsSpecialVisible();
        const bool bBeam = Waves->BossAttack == FCrabWaves::EBossAttack::Beam;
        const bool bFiring = Waves->SlamClock >= FCrabWaves::SpecialFire;
        for (int32 Index = 0; Index < SlamRingPieces.Num(); ++Index)
        {
            AActor* Piece = SlamRingPieces[Index];
            if (bSpecial)
            {
                const FVector Origin = Waves->SpecialOrigin;
                Piece->SetActorHiddenInGame(false);
                if (bBeam)
                {
                    const FVector Ray = Waves->BeamEnd - Origin;
                    if (Index >= 3 || Ray.IsNearlyZero())
                    {
                        Piece->SetActorHiddenInGame(true);
                        continue;
                    }
                    const FVector Side = FVector::CrossProduct(FVector::UpVector, Ray.GetSafeNormal());
                    const FVector Center = Origin + Ray * .5;
                    const FVector TraceOffset = Side * (Index == 1 ? -FCrabWaves::BeamHalfWidth : FCrabWaves::BeamHalfWidth);
                    Piece->SetActorLocation(Index == 0 && bFiring ? Center :
                        Center + (Index == 0 ? FVector::ZeroVector : TraceOffset) - FVector(0., 0., 18.1));
                    Piece->SetActorRotation(Ray.Rotation());
                    Piece->SetActorScale3D(FVector(Ray.Size() * .01, Index == 0 && bFiring ? .075 : .016,
                        Index == 0 && bFiring ? .045 : .008));
                    ApplyMaterial(Piece, bFiring ? LensMint : LensAmber);
                    continue;
                }
                const double Angle = 2. * PI * Index / SlamRingPieces.Num();
                const double WaveRadius = Waves->ShockwaveRadius(Waves->SlamClock);
                const FVector Crest = Origin + FVector(FMath::Cos(Angle), FMath::Sin(Angle), 0.) * WaveRadius;
                if (BlocksView(Origin, Crest, SolidsNow, FString()))
                {
                    Piece->SetActorHiddenInGame(true);
                    continue;
                }
                const double Flicker = .7 + .3 * FMath::Sin(Angle * 9. - Waves->SlamClock * 28.);
                Piece->SetActorLocation(Crest + FVector(0., 0., bFiring ? 1.4 * Flicker : 0.));
                Piece->SetActorRotation(FRotator(0., FMath::RadiansToDegrees(Angle) + 90., 0.));
                Piece->SetActorScale3D(FVector(WaveRadius * .002, bFiring ? .12 * Flicker : .04, bFiring ? .03 * Flicker : .008));
                ApplyMaterial(Piece, bFiring ? LensMint : LensAmber);
                continue;
            }
            Piece->SetActorHiddenInGame(!bMark && !bImpact);
            if (!bMark && !bImpact) { continue; }
            const double Angle = 2. * PI * Index / SlamRingPieces.Num();
            const double Pulse = .65 + .35 * FMath::Sin(Waves->SlamClock * 22. - Angle * 3.);
            const FVector Offset(FMath::Cos(Angle) * Radius, FMath::Sin(Angle) * Radius, bMark ? 1.3 : 1.3 + 4. * Flight);
            Piece->SetActorLocation(Waves->SlamCenter + Offset);
            Piece->SetActorRotation(FRotator(0., FMath::RadiansToDegrees(Angle) + 90., 0.));
            Piece->SetActorScale3D(FVector(Radius * .00195, bMark ? .022 + .012 * Pulse : .035 * (1. - Flight), .01));
            ApplyMaterial(Piece, bMark && Pulse < .73 ? Amber : LensAmber);
        }
        ImpactPulse = FMath::Max(0., ImpactPulse - Dt);
    }
}
