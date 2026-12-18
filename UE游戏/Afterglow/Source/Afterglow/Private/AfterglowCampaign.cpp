#include "AfterglowWorkshop.h"

#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "Components/StaticMeshComponent.h"

using namespace Afterglow;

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
        PlaySound(TEXT("Crystal"), Motion.Position, .65);
        Notify(TEXT("护甲破裂，脱离火线后按 4 使用电池"));
    }
    if (!Health) { Notify(TEXT("机体停止运转，按 Esc 后选择重来本关")); }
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
        const TArray<FVector> Positions = LevelNumber == 2
            ? TArray<FVector>{ FVector(224., 76., 0.), FVector(190., -117., 0.) }
            : TArray<FVector>{ FVector(214., 99., 0.), FVector(198., -167., 0.), FVector(98., -202., 0.) };
        Waves->StartElites(Positions, Level.Sockets.Num());
        Notify(TEXT("警报：带晶体的精英已进入检修区"));
    }
    for (int32 Index = 0; Index < EliteAimLines.Num(); ++Index)
    {
        AActor* Line = EliteAimLines[Index];
        if (!Line) { continue; }
        const bool bActive = Waves->bEliteEncounter && Waves->Crabs.IsValidIndex(Index) &&
            Waves->Crabs[Index].Hp > 0 && Waves->Crabs[Index].BurstClock >= .75 && Waves->Crabs[Index].BurstClock < 1.64;
        Line->SetActorHiddenInGame(!bActive);
        if (bActive)
        {
            const FCrab& Crab = Waves->Crabs[Index];
            const FVector Start = Crab.HeadCenter();
            const FVector End = Crab.BurstTarget;
            double Fraction = 1.;
            for (const FSeg& Solid : SolidsNow)
            {
                const TOptional<double> Entry = BoxEntry(Start, End, Solid.Lo, Solid.Hi);
                if (Entry.IsSet()) { Fraction = FMath::Min(Fraction, Entry.GetValue()); }
            }
            const FVector Delta = (End - Start) * Fraction;
            Line->SetActorLocation(Start + Delta * .5);
            Line->SetActorRotation(Delta.Rotation());
            const double Width = Crab.BurstClock < 1.25 ? .005 : .012;
            Line->SetActorScale3D(FVector(Delta.Size() * .01, Width, Width));
        }
    }
    if (Waves->bEliteEncounter)
    {
        for (int32 Index = 0; Index < Waves->EliteCount && BattleCrystals.IsValidIndex(Index); ++Index)
        {
            AActor* Crystal = BattleCrystals[Index];
            if (!Crystal || Waves->Crabs[Index].Hp > 0 || CollectedSources.Contains(Index) || !Crystal->IsHidden()) { continue; }
            // Drop at the defeated enemy's floor position if the route stays clear; mounted or blocked kills use the recovery pad.
            const FVector Feet = Waves->Crabs[Index].Position;
            const FVector Safe = Index == 0 ? FVector(220., 107., 12.) : FVector(113., -193., 12.);
            FVector Drop(Feet.X, Feet.Y, 12.);
            bool bBlocked = Feet.Z > 10. || FMath::Abs(Feet.X) > 295. || Feet.Y < -395. || Feet.Y > 215.;
            for (const FSeg& Solid : SolidsNow)
            {
                if (IntersectsBody(Drop - FVector(0., 0., 12.), Solid.Lo, Solid.Hi))
                {
                    bBlocked = true;
                    break;
                }
            }
            Crystal->SetActorLocation(bBlocked ? Safe : Drop);
            Crystal->SetActorHiddenInGame(false);
            PlaySound(TEXT("Crystal"), Crystal->GetActorLocation());
            Notify(TEXT("精英掉落了晶体，靠近紫色样本按 E 拾取"));
        }
    }
    if (BossIntroTime > 0.)
    {
        if (IntroSilhouette) { IntroSilhouette->SetActorHiddenInGame(BossIntroTime > 2.1 || BossIntroTime < .65); }
        if (IntroGate) { IntroGate->SetActorLocation(FVector(252., 55., 48. + 99. * FMath::Clamp((1.4 - BossIntroTime) / 1.4, 0., 1.))); }
        const double Before = BossIntroTime;
        BossIntroTime = FMath::Max(0., BossIntroTime - Dt);
        if (Before > 1.5 && BossIntroTime <= 1.5)
        {
            PlaySound(TEXT("Latch"), FVector(280., 55., 24.), .6);
            Notify(TEXT("闸门变形了，退至侧边掩体"));
        }
        if (BossIntroTime <= 0.)
        {
            if (IntroSilhouette) { IntroSilhouette->SetActorHiddenInGame(true); }
            if (IntroGate) { IntroGate->SetActorLocation(FVector(252., 55., 147.)); }
            Waves->StartBoss(FVector(266., 55., 0.));
            Notify(TEXT("守塔巨蟹  /  避开跳砸，趁护甲开启时反击"));
        }
    }
    if (AttackMarker)
    {
        const bool bMark = Waves->IsSlamWarning();
        AttackMarker->SetActorHiddenInGame(!bMark);
        if (bMark)
        {
            AttackMarker->SetActorLocation(Waves->SlamCenter + FVector(0., 0., .6));
            const double Diameter = FCrabWaves::SlamRadius * .02;
            AttackMarker->SetActorScale3D(FVector(Diameter, Diameter, .005));
        }
    }
}
