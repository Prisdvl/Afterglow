// First-person workshop gameplay driver (C++ port of workshop_runtime.py).
#pragma once

#include "CoreMinimal.h"
#include "InputCoreTypes.h"
#include "GameFramework/Actor.h"
#include "AfterglowCore.h"
#include "AfterglowNav.h"
#include "AfterglowParts.h"
#include "AfterglowWorkshop.generated.h"

class APlayerController;
class UCameraComponent;
class UUserWidget;
class UTextRenderComponent;
class UMaterialInterface;
class USoundBase;

using namespace Afterglow;

struct FAfterglowInputState
{
    TSet<FKey> Down;
    TSet<FKey> Pressed;
    FVector2D Mouse = FVector2D::ZeroVector;
};

UCLASS()
class AFTERGLOW_API AAfterglowWorkshop : public AActor
{
    GENERATED_BODY()

public:
    AAfterglowWorkshop();

    void InitSession(APlayerController* InPC);
    void GameTick(float DeltaSeconds, const FAfterglowInputState& In);
    void StepTick(double dt, const TSet<FKey>& Held, const TSet<FKey>& Pressed, FVector2D MouseDelta);
    void RunSelfTest();

    template <typename T>
    T* LoadAsset(const FString& Path)
    {
        T* Obj = LoadObject<T>(nullptr, *Path);
        if (Obj)
        {
            AssetRefs.AddUnique(Obj);
        }
        return Obj;
    }

    void PlaySound(const FString& Name, const FVector& Pos, double InPitch = 1.);
    AActor* GetActorByLabel(const FString& Label) const;
    const TMap<FString, AActor*>& GetActors() const { return Actors; }
    void SetStoryWidget(UUserWidget* InWidget) { StoryWidget = InWidget; }
    APlayerController* GetPC() const { return PC; }
    UWorld* GetWorldObj() const { return World; }
    bool IsInitialized() const { return bInitialized; }

protected:
    virtual void Tick(float DeltaSeconds) override;
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;

private:
    void BuildActorMap();
    void ResetSession();
    TArray<FSeg> Solids() const;
    void SetLidCollider(const FString& Name, const FSeg& Seg);
    void ClearBeam();
    void DisplayEnergy(int32 Amount);
    void UpdateMirror(int32 Index);
    void SetSignal(UMaterialInterface* Material);
    void UpdateDoor();
    void EyeAndAxes(FVector& Eye, FVector& Forward, FVector& Up) const;
    bool FinishAtExit(const FVector& PreviousPos);
    FString Target(const FVector& Eye, const FVector& Forward, const TArray<FSeg>& SolidList);
    void Interact(const FString& TargetName);
    void PickUpCrystal();
    void ShowBeam(double dt);
    void DrawOverlay(const FVector& Eye, const FVector& Forward, const FVector& Up, const FString& TargetName);
    void DrawTextOverlay(const FVector& Eye, const FVector& Forward, const FVector& Up, const FString& TargetName);
    void Notify(const FString& Text);
    void StoryBeat(const TCHAR* Beat);
    FSeg FixtureBounds(AActor* Actor, const FString& Group) const;
    UTextRenderComponent* TextOf(AActor* Actor) const;
    static void ApplyMaterial(AActor* Actor, UMaterialInterface* Material);

    // ------------------------------------------------------------------ world references
    UPROPERTY() TArray<TObjectPtr<UObject>> AssetRefs;
    UPROPERTY() TObjectPtr<UUserWidget> StoryWidget;
    UPROPERTY() TArray<TObjectPtr<AActor>> ActorRefs;
    UWorld* World = nullptr;
    APlayerController* PC = nullptr;
    TMap<FString, AActor*> Actors;
    AActor* CameraActor = nullptr;
    UCameraComponent* CameraComp = nullptr;

    TArray<FSeg> Fixtures;
    TArray<FSeg> LidColliders;
    TArray<AActor*> Segments;
    TArray<AActor*> Meter;
    TArray<AActor*> Cable;
    bool bNightWatch = false;
    bool bExpandedRoom = false;
    bool bLiving = false;
    bool bHasPump = false;
    bool bHasLotteryCasing = false;
    bool bInitialized = false;
    FSeg LotteryCasingSeg;
    TPair<FVector, FVector> PumpPair = TPair<FVector, FVector>(PUMP_CENTER, PUMP_LANDING);

    UMaterialInterface* Amber = nullptr;
    UMaterialInterface* Mint = nullptr;
    UMaterialInterface* Rest = nullptr;
    UMaterialInterface* LensAmber = nullptr;
    UMaterialInterface* LensMint = nullptr;
    TMap<FString, USoundBase*> Sounds;

    TUniquePtr<FCrabWaves> Waves;
    TUniquePtr<FLottery> LotteryPtr;
    FWeaponFeedback WeaponFx;
    bool bHasWeaponFx = false;
    FProjectiles Projectiles;
    bool bHasProjectiles = false;
    FHealthDisplay HealthUi;
    bool bHasHealthUi = false;
    TUniquePtr<FMonologue> Story;

    // ------------------------------------------------------------------ session state
    FMotion Motion;
    double Yaw = 0.;
    double Pitch = 0.;
    int32 Orientation[4] = { 0, 0, 0, 0 };
    TSet<FString> OpenBoxes;
    double Stagger = 0.;
    int32 Health = MAX_HEALTH;
    bool bCarried = false;
    bool bInstalled = false;
    bool bUnlocked = false;
    bool bWon = false;
    double DoorLift = 0.;
    TArray<FBeamSegment> Path;
    TArray<FBeamEvent> Events;
    bool bPathSuccess = false;
    double ShotTime = 0.;
    int32 Processed = 0;
    int32 Energy = 4;
    int32 LogPage = 0;
    int32 CableCount = 0;
    FString Note;
    double NoteTime = 0.;
    int32 LookIndex = 3;
    TSet<FKey> PreviousKeys;

    friend class FAfterglowSelfTestDriver;
};
