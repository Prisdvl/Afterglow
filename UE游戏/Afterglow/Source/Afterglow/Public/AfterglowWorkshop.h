// First-person workshop gameplay driver (C++ port of workshop_runtime.py).
#pragma once

#include "CoreMinimal.h"
#include "InputCoreTypes.h"
#include "GameFramework/Actor.h"
#include "AfterglowCore.h"
#include "AfterglowLevels.h"
#include "AfterglowMenu.h"
#include "AfterglowNav.h"
#include "AfterglowParts.h"
#include "AfterglowSaveGame.h"
#include "AfterglowWorkshop.generated.h"

class APlayerController;
class ULevel;
class ULevelStreamingDynamic;
class ASceneCapture2D;
class UTextureRenderTarget2D;
class UCameraComponent;
class UUserWidget;
class UTextRenderComponent;
class UMaterialInterface;
class USoundBase;
class SWidget;
class STextBlock;
class SProgressBar;
struct FSlateDynamicImageBrush;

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
    APlayerController* GetPC() const { return PC; }
    UWorld* GetWorldObj() const { return World; }
    bool IsInitialized() const { return bInitialized; }

protected:
    virtual void Tick(float DeltaSeconds) override;
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;

private:
    void BuildActorMap();
    void PreloadAdjacentRoom();
    bool IsAdjacentRoomReady() const;
    void CrossIntoAdjacentRoom();
    void UpdateReflection(const FVector& Eye, const FVector& Forward);
    ULevel* RoomLevel = nullptr;
    ULevelStreamingDynamic* AdjacentRoom = nullptr;
    int32 StreamedLevelNumber = 0;
    TArray<TWeakObjectPtr<AActor>> RuntimeRoomActors;
    AActor* MirrorBody = nullptr;
    ASceneCapture2D* MirrorCapture = nullptr;
    UPROPERTY() TObjectPtr<UTextureRenderTarget2D> MirrorTarget;
    void BuildStoryProps();
    void BeginFinalEncounter();
    void ResetSession();
    TArray<FSeg> Solids() const;
    void SetLidCollider(const FString& Name, const FSeg& Seg);
    void ClearBeam();
    void RefreshBeam();
    void DisplayEnergy(int32 Amount);
    void UpdateMirror(int32 Index);
    void SetSignal(UMaterialInterface* Material);
    void UpdateReceiverSignals();
    void UpdateDoor();
    void EyeAndAxes(FVector& Eye, FVector& Forward, FVector& Up) const;
    bool FinishAtExit(const FVector& PreviousPos);
    FString Target(const FVector& Eye, const FVector& Forward, const TArray<FSeg>& SolidList);
    void Interact(const FString& TargetName);
    void PickUpCrystal(int32 Index = 0);
    void ShowBeam(double dt);
    void DrawOverlay(const FVector& Eye, const FVector& Forward, const FVector& Up, const FString& TargetName);
    void DrawTextOverlay(const FVector& Eye, const FVector& Forward, const FVector& Up, const FString& TargetName);
    void Notify(const FString& Text);
    void StoryBeat(const TCHAR* Beat);
    FSeg FixtureBounds(AActor* Actor, const FString& Group) const;
    UTextRenderComponent* TextOf(AActor* Actor) const;
    static void ApplyMaterial(AActor* Actor, UMaterialInterface* Material);

    // ------------------------------------------------------------------ campaign flow, menus and persistence
    void LoadProgress();
    void EnsureProgressArrays();
    void SaveProgress();
    void RecordLevelStarted(int32 InLevel);
    void RecordLevelComplete();
    void ShowMainMenu();
    void ShowPauseMenu();
    void ShowResultsMenu();
    void CloseMenu();
    void DeferMenuAction(TFunction<void()> Action);
    void SetGameInput(bool bGame);
    void OpenLevelForLevel(int32 InLevel);
    void ContinueGame();
    void RestartLevel();
    void ReturnToMainMenu();
    void QuitGame();
    void SetLookIndex(int32 NewIndex, bool bSave);
    bool AllReceiversPowered() const;
    bool AllCrystalsInstalled() const;
    int32 NumReceiversPowered() const;
    int32 InstalledCrystalCount() const;
    FString LooseCrystalLabel(int32 Index) const;
    FString InstalledCrystalLabel(int32 Index) const;
    FString SocketBaseLabel(int32 Index) const;
    FString SocketRingLabel(int32 Index) const;
    FString ReceiverLensLabel(int32 Index) const;
    FString MirrorLabel(int32 Index) const;

    // ------------------------------------------------------------------ world references
    UPROPERTY() TArray<TObjectPtr<UObject>> AssetRefs;
    UPROPERTY() TObjectPtr<UAfterglowSaveGame> SaveData;
    UPROPERTY() TArray<TObjectPtr<AActor>> ActorRefs;
    UWorld* World = nullptr;
    APlayerController* PC = nullptr;
    TMap<FString, AActor*> Actors;
    AActor* CameraActor = nullptr;
    UCameraComponent* CameraComp = nullptr;

    TArray<FSeg> Fixtures;
    TArray<FSeg> LidColliders;
    TArray<AActor*> Segments;
    TArray<FVector> NestLocations;
    TArray<AActor*> NestDoors;
    TArray<AActor*> BeamHalos;
    TArray<AActor*> DrainCaps;
    TArray<AActor*> FluxParticles;
    EPolarizerMode PolarizerMode = EPolarizerMode::Divert;
    AActor* SplitterBlade = nullptr;
    AActor* SplitterIndicator = nullptr;
    TArray<class APointLight*> ZoneLights;
    TArray<TWeakObjectPtr<class APointLight>> CeilingLights;
    bool bWarningLamps = false;
    void SetPolarizerMode(EPolarizerMode NewMode);
    void UpdateZoneLights(double Time);
    class APointLight* RefractionLight = nullptr;
    UPROPERTY(Transient)
    UMaterialInterface* BeamCore = nullptr;
    UMaterialInterface* BeamHaloMaterial = nullptr;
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
    FLevelConfig Level;
    int32 LevelNumber = 1;
    FMotion Motion;
    double Yaw = 0.;
    double Pitch = 0.;
    TArray<int32> Orientation;
    TArray<bool> ReceiverPowered;
    TArray<bool> CrystalInstalled;
    TSet<int32> CollectedSources;
    int32 InventoryCount() const { return CollectedSources.Num() - InstalledCrystalCount(); }
    TSet<FString> OpenBoxes;
    double Stagger = 0.;
    int32 Health = MAX_HEALTH;
    bool bInstalled = false;
    bool bUnlocked = false;
    bool bWon = false;
    double DoorLift = 0.;
    TArray<FBeamSegment> Path;
    TArray<FBeamEvent> Events;
    bool bPathSuccess = false;
    bool bEmitterActive = false;
    TMap<FString, int32> Ammo;
    TMap<FString, int32> ReserveAmmo;
    double ReloadTime = 0.;
    FVector2D RunDrive = FVector2D::ZeroVector;
    double MeasuredGroundSpeed = 0.;
    double SlideYaw = 0.;
    bool bCacheFound = false;
    static constexpr int32 MaxShield = MAX_HEALTH / 2;
    static constexpr int32 MaxBatteries = 4;
    int32 Shield = MaxShield;
    int32 Batteries = 2;
    double BatteryTime = 0.;
    double TacticalCooldown = 0.;
    double SlideSpeed = 0.;
    double SlideElapsed = 0.;
    double SlideBoostCooldown = 0.;
    double SlideAirSpeed = 0.;
    double CrouchBlend = 0.;
    double InspectTime = 0.;
    bool bArrivedByCorridor = false;
    bool bEliteStarted = false;
    int32 HintStage = 0;
    TArray<FString> CarriedWeapons;
    FString ArrivalWeapon;
    bool ResolveGrapple(const FVector& Feet, const FVector& Eye, const FVector& Forward,
                        const TArray<FSeg>& Solids, FVector& Anchor, FVector& Landing,
                        FString* Failure = nullptr) const;
    AActor* GrappleCable = nullptr;
    TOptional<FVector> ActiveGrappleAnchor;
    FVector GrappleVelocity = FVector::ZeroVector;
    double GrappleRopeLength = 0.;
    double GrapplePullTime = 0.;
    double GrappleCarryTime = 0.;
    void ReleaseGrapple();
    double GrappleAimTimer = 0.;
    bool bGrappleTargetReady = false;
    FVector LastStableFeet = FVector::ZeroVector;
    FVector AuditEntry = FVector::ZeroVector;
    bool bAuditWalkingArrival = false;
    double AuditWalkElapsed = 0.;
    TArray<AActor*> BattleCrystals;
    TArray<AActor*> EliteAimLines;
    AActor* AttackMarker = nullptr;
    AActor* SafetyRelay = nullptr;
    TArray<AActor*> SlamRingPieces;
    double ImpactPulse = 0.;
    double LastSlamClock = 0.;
    double MoveBobPhase = 0.;
    double MoveBobAmount = 0.;
    double LandingDip = 0.;
    double UseMotion = 0.;
    double BaseFov = 90.;
    bool bRelayConfirmed = false;
    bool bReinforcementActive = false;
    TArray<AActor*> AmmoCaches;
    void GrantReserveAmmo(int32 PistolRounds, int32 EnergyRounds);
    void SetSupplyAvailable(AActor* Supply, bool bAvailable);
    double BossIntroTime = 0.;
    double BossEntryGrace = 0.;
    class APointLight* BossIntroCoreLight = nullptr;
    int32 IntroCaptureFrame = 0;
    double IntroCaptureTail = .46;
    bool bCaptureBossIntro = false;
    void UpdateBossIntro(double Dt, bool bSkip);
    double DirectionTime = 0.;
    FString DamageDirection;
    FString HitFeedback;
    double HitFeedbackTime = 0.;
    FString NearbySocket() const;
    void HitPlayer(int32 Damage, const FVector& From);
    void UpdateEncounter(double Dt, const TArray<FSeg>& SolidsNow);
    void ApplyArrivalLoadout();
    bool bMirrorSeen = false;
    bool bFinalEncounter = false;
    bool bBoxWaveQueued = false;
    AActor* SupplyCache = nullptr;
    AActor* ReflectionPanel = nullptr;
    FString ReloadWeapon;
    double ShotTime = 0.;
    int32 Processed = 0;
    int32 Energy = 4;
    int32 LogPage = 0;
    int32 CableCount = 0;
    FString Note;
    double NoteTime = 0.;
    int32 LookIndex = 100;
    TSet<FKey> PreviousKeys;

    // ------------------------------------------------------------------ campaign flow and menus
    bool bSelfTestMode = false;
    bool bTravelAudit = false;
    bool bMenuOpen = false;
    bool bGameActive = true;
    bool bResultsShown = false;
    double LevelTime = 0.;
    double WinTime = 0.;
    double ResultsDelay = 0.;
    FString LastRank;
    int32 LastEnergy = 0;
    EAfterglowMenuType ActiveMenu = EAfterglowMenuType::Main;
    TSharedPtr<FAfterglowMenu> Menu;
    TSharedPtr<SWidget> HudRoot;
    TSharedPtr<STextBlock> HudObjective;
    TSharedPtr<STextBlock> HudCompass;
    TSharedPtr<class SBorder> DefeatBanner;
    TSharedPtr<STextBlock> HudZoneData;
    TSharedPtr<STextBlock> HudOptics;
    TSharedPtr<STextBlock> HudPrompt;
    TSharedPtr<STextBlock> HudActionText;
    TSharedPtr<SWidget> HudActionCard;
    TSharedPtr<SWidget> HudSubtitlePanel;
    TSharedPtr<STextBlock> HudSubtitle;
    TSharedPtr<STextBlock> HudReadout;
    TSharedPtr<STextBlock> HudAmmoLarge;
    TSharedPtr<FSlateDynamicImageBrush> HudWeaponPlate;
    TSharedPtr<FSlateDynamicImageBrush> HudPistolIcon;
    TSharedPtr<FSlateDynamicImageBrush> HudOpsPlate;
    TSharedPtr<SProgressBar> HudShield;
    TSharedPtr<SProgressBar> HudBattery;
    TSharedPtr<SProgressBar> HudTactical;
    TSharedPtr<STextBlock> HudCombat;
    TSharedPtr<SProgressBar> HudHealth;
    TSharedPtr<SProgressBar> HudGroundSpeed;
    TSharedPtr<SProgressBar> HudBoss;
    TFunction<void()> PendingMenuAction;

    friend class FAfterglowSelfTestDriver;
    friend class Afterglow::FCrabWaves;
};
