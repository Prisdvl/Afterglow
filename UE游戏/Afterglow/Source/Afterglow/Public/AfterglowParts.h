// Combat feedback, health HUD, monologue widget, lottery box and projectiles.
// Ported from workshop_combat.py / workshop_story.py / workshop_random_box.py / workshop_projectiles.py
#pragma once

#include "CoreMinimal.h"
#include "AfterglowCore.h"
#include "AfterglowNav.h"

class AAfterglowWorkshop;
class APlayerController;
class UUserWidget;
class UTextBlock;
class UCameraComponent;
class UNiagaraSystem;
class USoundBase;
class ULightComponent;
class UMaterialInterface;
class AActor;

namespace Afterglow
{
    inline const int32 MAX_HEALTH = 100;

    // ---------------------------------------------------------------- workshop_combat.py
    class FWeaponFeedback
    {
    public:
        void Init(AAfterglowWorkshop* InHost);
        void Reset();
        void Update(double dt);
        bool Fire(const FString& InWeapon);
        double Kick(const FString& InWeapon) const;
        FVector Flash(AActor* HeldActor, const FVector& Eye, UCameraComponent* Camera, double YawOffset) const;

        AAfterglowWorkshop* Host = nullptr;
        TMap<FString, UNiagaraSystem*> Effects;
        TMap<FString, USoundBase*> Sounds;
        double Elapsed = 1.;
        double Cooldown = 0.;
        FString Weapon;
    };

    class FHealthDisplay
    {
    public:
        void Init(AAfterglowWorkshop* InHost);
        void Draw(APlayerController* PC, UCameraComponent* Camera, const FVector& Eye, const FVector& Forward, const FVector& Up,
                  double Yaw, double Pitch, int32 Health, bool bShowLabel);

        AAfterglowWorkshop* Host = nullptr;
        AActor* Track = nullptr;
        AActor* Fill = nullptr;
        AActor* Label = nullptr;
        UMaterialInterface* Normal = nullptr;
        UMaterialInterface* Low = nullptr;
        int32 Previous = -1;
    };

    // ---------------------------------------------------------------- workshop_story.py
    class FMonologue
    {
    public:
        static TUniquePtr<FMonologue> Create(AAfterglowWorkshop* Host, APlayerController* PC);
        void Reset();
        void Enqueue(const FString& Beat);
        void Conclude(const FString& Beat = TEXT("exit"));
        void Update(double dt);
        bool HasSeen(const FString& Beat) const { return Seen.Contains(Beat); }
        bool IsIdle() const { return !bVisible && Pending.Num() == 0; }
        // Per-level dialogue overrides, including beats that are absent from the base story table.
        void SetLine(const FString& Beat, const FString& InText, double Duration);

        TArray<FString> Pending;
        TSet<FString> Seen;
        TMap<FString, FString> Overrides;
        TMap<FString, double> OverrideDurations;
        double Time = .65;
        bool bVisible = false;
        UUserWidget* Widget = nullptr;
        UTextBlock* Text = nullptr;
    };

    // ---------------------------------------------------------------- workshop_random_box.py
    class FLottery
    {
    public:
        explicit FLottery(AAfterglowWorkshop* InHost);
        void Reset();
        void SetLid(double Openness);
        void Display(const FString& Choice, double Height);
        void CenterActor(AActor* Actor, const FVector& Target);
        void Start();
        FString Collect();
        void Equip(const FString& InReward);
        void DrawHeld(double dt, const FVector& Eye, const FVector& Forward, const FVector& Up, double Yaw, double Pitch,
                      bool bMoving, double Kick);
        void Update(double dt);
        bool IsHeld(const FString& Name) const { return Held.Contains(Name); }

        struct FPrizePart
        {
            AActor* Actor = nullptr;
            FVector Offset = FVector::ZeroVector;
        };

        AAfterglowWorkshop* Host = nullptr;
        AActor* Lid = nullptr;
        AActor* Cap = nullptr;
        AActor* Casing = nullptr;
        AActor* Crystal = nullptr;
        ULightComponent* Light = nullptr;
        TArray<FString> PrizeOrder;
        TMap<FString, TArray<FPrizePart>> Prizes;
        TArray<FString> HeldOrder;
        TMap<FString, AActor*> Held;
        TMap<FString, double> HeldYaws;
        TMap<FString, double> PrizeYaws;
        TArray<FString> Choices;
        FString State = TEXT("closed");
        double Elapsed = 0.;
        FString Reward;
        int32 DrawCount = 0;
        FString Equipped;
        double EquipElapsed = 0.;
    };

    // ---------------------------------------------------------------- workshop_projectiles.py
    class FProjectiles
    {
    public:
        struct FProjectile
        {
            FString Weapon;
            FVector Position = FVector::ZeroVector;
            FVector Direction = FVector::ZeroVector;
            AActor* Visual = nullptr;
            double Remaining = 0.;
        };

        void Init(AAfterglowWorkshop* Host, const TMap<FString, AActor*>& Actors);
        void Reset();
        void Launch(const FString& InWeapon, FVector Muzzle, const FVector& Eye, const FVector& Forward,
                    const TArray<FSeg>& Solids, FCrabWaves* Waves);
        void Update(double dt, const TArray<FSeg>& Solids, FCrabWaves* Waves);
        void Land(const FProjectile& P, const FVector& Point, int32 CrabIndex, FCrabWaves* Waves);
        bool HasActive() const { return ActiveList.Num() > 0; }

        // Returns true if anything (wall or crab) was hit before Reach; OutCrab = -1 for geometry.
        static bool FirstImpact(const FVector& Origin, const FVector& Dir, double Reach, const TArray<FSeg>& Solids,
                                FCrabWaves* Waves, double& OutDistance, int32& OutCrab);
        static FVector Advance(const FVector& Point, const FVector& Dir, double Distance)
        {
            return Point + Dir * Distance;
        }

        AAfterglowWorkshop* Host = nullptr;
        TArray<AActor*> Pool;
        TMap<FString, UMaterialInterface*> Materials;
        UNiagaraSystem* Impact = nullptr;
        TArray<FProjectile> ActiveList;
        double Range = 480.;
        double BlastRadius = 55.;
    };
}
