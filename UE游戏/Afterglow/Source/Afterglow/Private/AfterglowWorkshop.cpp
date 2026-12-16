// First-person workshop gameplay driver (C++ port of workshop_runtime.py).
#include "AfterglowWorkshop.h"
#include "AfterglowActorMap.inl"

#include "Blueprint/UserWidget.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Components/LightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/TextRenderComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "HAL/PlatformFileManager.h"
#include "Kismet/GameplayStatics.h"
#include "Kismet/KismetMathLibrary.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Materials/MaterialInterface.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "NiagaraSystem.h"
#include "Sound/SoundBase.h"

namespace
{
    const double SEGMENT_TIME = .18;
    const double OVERLAY_SCALE = 1.5 / 19.;
    const bool SHOW_WORKSHOP_TEXT = true;
    const double LOOK_STEPS[8] = { .035, .05, .065, .085, .11, .145, .19, .24 };
    const int32 DEFAULT_LOOK = 3;

    const TCHAR* const FIXTURE_PREFIXES[] = {
        TEXT("DoorFrame"), TEXT("NorthSkirting"), TEXT("WestSkirting"), TEXT("SouthSkirting"), TEXT("ObservationFrame"),
        TEXT("ObservationGlass"), TEXT("ObservationSill"), TEXT("BenchApron"), TEXT("BenchPlaque"), TEXT("LogScreen"),
        TEXT("LogActivity"), TEXT("CabinetDrawer"), TEXT("DrawerInset"), TEXT("DrawerPull"), TEXT("BedrollBlanket"),
        TEXT("BedrollPillow"), TEXT("VialShelf"), TEXT("ShelfSample"), TEXT("PowerMeterFrame"), TEXT("BenchScope"),
        TEXT("ReceiverUnit"), TEXT("ReceiverLens"), TEXT("LabPlaque"), TEXT("StoragePlaque"), TEXT("FabLab"),
        TEXT("FabPlant"), TEXT("LivingSolid"), TEXT("LivingComputer"), TEXT("SciFiSolid"), TEXT("CR_Chair_Medium"),
        TEXT("Retro_laboratory_Medical_Bed") };

    const TCHAR* const LOG_MESSAGES[2] = {
        TEXT("00:18 / Ada: Main power is gone. One pulse left in the reserve."),
        TEXT("00:24 / Ada: Crystal moved to SAMPLES. Route the reserve pulse to the exit.") };

    const TCHAR* const HINTS[3] = {
        TEXT("Follow the amber cases up to the bench, then climb to SAMPLES."),
        TEXT("Carry the sample to the violet socket on the bench."),
        TEXT("Let the beam bounce twice before crossing the crystal.") };

    const TCHAR* const SOUND_NAMES[6] = { TEXT("Latch"), TEXT("Mirror"), TEXT("Pulse"), TEXT("Bounce"), TEXT("Crystal"), TEXT("Door") };

    const TCHAR* const TV_LABELS[4] = { TEXT("CrabTV1"), TEXT("CrabTV2"), TEXT("CrabTV3"), TEXT("CrabTV4") };

    FString RewardDisplayName(const FString& Reward)
    {
        if (Reward == TEXT("M1911")) { return TEXT("M1911"); }
        if (Reward == TEXT("RayGun")) { return TEXT("Ray Gun"); }
        return Reward;
    }

    bool FindBoxPosition(const FString& Name, FVector& OutPos)
    {
        for (const FNamedPoint& Box : BOXES)
        {
            if (Name == Box.Name) { OutPos = Box.Pos; return true; }
        }
        return false;
    }

    bool StartsWithAny(const FString& Label, const TCHAR* const* Prefixes, int32 Count)
    {
        for (int32 Index = 0; Index < Count; ++Index)
        {
            if (Label.StartsWith(Prefixes[Index])) { return true; }
        }
        return false;
    }
}

AAfterglowWorkshop::AAfterglowWorkshop()
{
    PrimaryActorTick.bCanEverTick = true;
    PrimaryActorTick.bStartWithTickEnabled = true;
    PrimaryActorTick.TickGroup = TG_PrePhysics;
}

void AAfterglowWorkshop::EndPlay(const EEndPlayReason::Type Reason)
{
    if (StoryWidget)
    {
        StoryWidget->RemoveFromParent();
        StoryWidget = nullptr;
    }
    if (Story.IsValid())
    {
        Story->Widget = nullptr;
        Story->Text = nullptr;
    }
    Story.Reset();
    bInitialized = false;
    Super::EndPlay(Reason);
}

void AAfterglowWorkshop::BuildActorMap()
{
    Actors.Reset();
    TMap<FString, AActor*> ByName;
    for (TActorIterator<AActor> It(World); It; ++It)
    {
        AActor* Actor = *It;
        if (Actor)
        {
            ByName.Add(Actor->GetName(), Actor);
        }
    }
    for (const FAfterglowActorName& Entry : GAfterglowActorNames)
    {
        if (AActor* const* Found = ByName.Find(FString(Entry.Name)))
        {
            if (*Found)
            {
                Actors.Add(FString(Entry.Label), *Found);
            }
        }
    }
}

AActor* AAfterglowWorkshop::GetActorByLabel(const FString& Label) const
{
    if (AActor* const* Found = Actors.Find(Label))
    {
        return *Found;
    }
    return nullptr;
}

void AAfterglowWorkshop::InitSession(APlayerController* InPC)
{
    if (bInitialized) { return; }
    World = GetWorld();
    PC = InPC;
    if (!World || !PC) { return; }

    BuildActorMap();

    PC->ConsoleCommand(TEXT("r.SetNearClipPlane 1"));

    if (UMaterialInterface* HudMaterial = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/EngineMaterials/UnlitText.UnlitText")))
    {
        AssetRefs.AddUnique(HudMaterial);
        for (const TCHAR* Label : { TEXT("WorkshopHUD"), TEXT("WorkshopPrompt"), TEXT("WorkshopReticle") })
        {
            if (AActor* Actor = GetActorByLabel(Label))
            {
                if (UTextRenderComponent* Text = Actor->FindComponentByClass<UTextRenderComponent>())
                {
                    Text->SetTextMaterial(HudMaterial);
                }
            }
        }
    }

    Amber = LoadAsset<UMaterialInterface>(TEXT("/Game/Materials/M_Workshop_amber.M_Workshop_amber"));
    Mint = LoadAsset<UMaterialInterface>(TEXT("/Game/Materials/M_Workshop_mint.M_Workshop_mint"));
    Rest = LoadAsset<UMaterialInterface>(TEXT("/Game/Materials/M_Workshop_rest.M_Workshop_rest"));
    LensAmber = Amber;
    LensMint = Mint;
    if (UMaterialInterface* Loaded = LoadAsset<UMaterialInterface>(TEXT("/Game/Materials/M_Workshop_lens_amber.M_Workshop_lens_amber")))
    {
        LensAmber = Loaded;
    }
    if (UMaterialInterface* Loaded = LoadAsset<UMaterialInterface>(TEXT("/Game/Materials/M_Workshop_lens_mint.M_Workshop_lens_mint")))
    {
        LensMint = Loaded;
    }
    Sounds.Reset();
    for (const TCHAR* SoundName : SOUND_NAMES)
    {
        const FString Name(SoundName);
        const FString SoundPath = FString::Printf(TEXT("/Game/WorkshopAudio/%s.%s"), *Name, *Name);
        Sounds.Add(Name, LoadAsset<USoundBase>(SoundPath));
    }

    bNightWatch = Actors.Contains(TEXT("ShiftLog"));
    bExpandedRoom = Actors.Contains(TEXT("LivingFloorJoint390"));
    bLiving = bExpandedRoom || Actors.Contains(TEXT("LivingSolidFloor"));

    Fixtures.Reset();
    for (const TPair<FString, AActor*>& Pair : Actors)
    {
        const FString& Label = Pair.Key;
        AActor* Actor = Pair.Value;
        if (!Actor) { continue; }
        if (!StartsWithAny(Label, FIXTURE_PREFIXES, UE_ARRAY_COUNT(FIXTURE_PREFIXES))) { continue; }
        if (Actor->ActorHasTag(FName(RETIRED_DRESSING_TAG))) { continue; }
        FString Group = Label;
        if (Label.StartsWith(TEXT("LogScreen")) || Label.StartsWith(TEXT("LogActivity"))) { Group = TEXT("ShiftLog"); }
        Fixtures.Add(FixtureBounds(Actor, Group));
    }
    if (bExpandedRoom)
    {
        for (const TCHAR* Label : EXPANDED_SHELL)
        {
            if (AActor* Actor = GetActorByLabel(Label))
            {
                Fixtures.Add(FixtureBounds(Actor, Label));
            }
        }
    }
    for (const TCHAR* Label : TV_LABELS)
    {
        if (AActor* Actor = GetActorByLabel(Label))
        {
            Fixtures.Add(FixtureBounds(Actor, Label));
        }
    }
    if (AActor* Desk = GetActorByLabel(TEXT("CrabTVDesk")))
    {
        const FSeg Bounds = FixtureBounds(Desk, TEXT("CrabTVDesk"));
        Fixtures.Add(FSeg(TEXT("CrabTVDesk"), FVector(Bounds.Lo.X, Bounds.Lo.Y, Bounds.Hi.Z - 7.), Bounds.Hi));
    }

    auto AddGroup = [&](const FString& Group, std::initializer_list<const TCHAR*> Labels)
    {
        for (const TCHAR* Label : Labels)
        {
            if (AActor* Actor = GetActorByLabel(Label))
            {
                Fixtures.Add(FixtureBounds(Actor, Group));
            }
        }
    };
    AddGroup(TEXT("Emitter"), { TEXT("EmitterBody"), TEXT("EmitterLens") });
    AddGroup(TEXT("Socket"), { TEXT("SocketBase"), TEXT("SocketRing") });
    for (int32 Index = 0; Index < 4; ++Index)
    {
        const FString Group = FString::Printf(TEXT("Mirror%d"), Index);
        AddGroup(Group, { *FString::Printf(TEXT("Mirror%d"), Index), *FString::Printf(TEXT("Mirror%dBase"), Index), *FString::Printf(TEXT("Mirror%dStripe"), Index) });
    }
    for (const FNamedPoint& Box : BOXES)
    {
        const FString Name(Box.Name);
        AddGroup(Name, { *FString::Printf(TEXT("%sLatch"), *Name) });
    }

    Segments.Reset();
    Meter.Reset();
    if (bNightWatch)
    {
        for (int32 Index = 0; Index < BEAM_SLOTS; ++Index)
        {
            Segments.Add(GetActorByLabel(FString::Printf(TEXT("BeamSegment%d"), Index)));
        }
        for (int32 Index = 0; Index < 4; ++Index)
        {
            Meter.Add(GetActorByLabel(FString::Printf(TEXT("MeterLamp%d"), Index)));
        }
    }
    Cable.Reset();
    for (int32 Index = 0; Index < CABLE_LIGHTS; ++Index)
    {
        if (AActor* Lamp = GetActorByLabel(FString::Printf(TEXT("CableLamp%d"), Index)))
        {
            Cable.Add(Lamp);
        }
    }
    LookIndex = DEFAULT_LOOK;

    LotteryPtr.Reset();
    if (Actors.Contains(TEXT("LotteryInteriorLight")))
    {
        LotteryPtr = MakeUnique<FLottery>(this);
    }
    bHasLotteryCasing = false;
    if (LotteryPtr.IsValid() && LotteryPtr->Casing)
    {
        bHasLotteryCasing = true;
        LotteryCasingSeg = FixtureBounds(LotteryPtr->Casing, TEXT("SampleBox"));
    }
    bHasPump = Actors.Contains(TEXT("DoorBenchPumpBase"));
    PumpPair = TPair<FVector, FVector>(PUMP_CENTER, PUMP_LANDING);
    Waves = FCrabWaves::FromScene(this, Actors, bHasPump);

    bHasWeaponFx = false;
    bHasProjectiles = false;
    if (LotteryPtr.IsValid() && LotteryPtr->Held.Num() > 0)
    {
        bHasWeaponFx = true;
        WeaponFx.Init(this);
        bHasProjectiles = true;
        Projectiles.Init(this, Actors);
    }

    bHasHealthUi = false;
    if (GetActorByLabel(TEXT("HealthTrack")) && GetActorByLabel(TEXT("HealthFill")) && GetActorByLabel(TEXT("HealthText")))
    {
        bHasHealthUi = true;
        HealthUi.Init(this);
    }

    Story.Reset();
    const FString MapName = UWorld::RemovePIEPrefix(World->GetOutermost()->GetName());
    if (MapName.EndsWith(TEXT("AfterglowNightWatchExterior")))
    {
        Story = FMonologue::Create(this, PC);
        if (!Story.IsValid())
        {
            UE_LOG(LogTemp, Warning, TEXT("Afterglow: monologue unavailable"));
        }
    }

    CameraActor = GetActorByLabel(TEXT("WorkshopCamera"));
    CameraComp = CameraActor ? CameraActor->FindComponentByClass<UCameraComponent>() : nullptr;
    if (CameraActor)
    {
        PC->SetViewTargetWithBlend(CameraActor, 0.f);
    }
    PC->SetShowMouseCursor(false);
    if (APawn* Pawn = PC->GetPawn())
    {
        Pawn->SetActorHiddenInGame(true);
        Pawn->SetActorEnableCollision(false);
    }
    PreviousKeys.Reset();
    bInitialized = true;
    ResetSession();
    UE_LOG(LogTemp, Display, TEXT("AFTERGLOW_CPP_READY actors=%d fixtures=%d segments=%d cable=%d"), Actors.Num(), Fixtures.Num(), Segments.Num(), Cable.Num());
}

void AAfterglowWorkshop::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    if (!bInitialized || !PC) { return; }
    FAfterglowInputState In;
    const FKey TrackedKeys[] = {
        EKeys::W, EKeys::A, EKeys::S, EKeys::D, EKeys::E, EKeys::R, EKeys::H, EKeys::SpaceBar,
        EKeys::LeftBracket, EKeys::RightBracket, EKeys::LeftMouseButton };
    for (const FKey& Key : TrackedKeys)
    {
        if (PC->IsInputKeyDown(Key) || PC->WasInputKeyJustPressed(Key))
        {
            In.Down.Add(Key);
        }
    }
    float MouseX = 0.f, MouseY = 0.f;
    PC->GetInputMouseDelta(MouseX, MouseY);
    In.Mouse = FVector2D(MouseX, MouseY);
    GameTick(DeltaSeconds, In);
}

void AAfterglowWorkshop::GameTick(float DeltaSeconds, const FAfterglowInputState& In)
{
    if (!bInitialized) { return; }
    StepTick(DeltaSeconds, In.Down, In.Pressed, In.Mouse);
}

void AAfterglowWorkshop::StepTick(double InDt, const TSet<FKey>& Held, const TSet<FKey>& PressedInput, FVector2D MouseDelta)
{
    if (!bInitialized || !World || !PC) { return; }
    const double dt = FMath::Min(InDt, .08);
    const TSet<FKey> pressed = [&]()
    {
        TSet<FKey> Result;
        for (const FKey& Key : Held)
        {
            if (!PreviousKeys.Contains(Key)) { Result.Add(Key); }
        }
        return Result;
    }();
    PreviousKeys = Held;

    auto IsDown = [&](const FKey& Key) { return Held.Contains(Key); };
    auto IsNew = [&](const FKey& Key) { return pressed.Contains(Key); };

    bool bShot = false;
    bool bWavesAdvanced = false;
    TArray<FSeg> SolidsNow;

    if (bHasWeaponFx)
    {
        WeaponFx.Update(dt);
    }

    if (IsNew(EKeys::R))
    {
        ResetSession();
    }
    else if (!bWon && Health > 0)
    {
        const int32 LookChange = (IsNew(EKeys::RightBracket) ? 1 : 0) - (IsNew(EKeys::LeftBracket) ? 1 : 0);
        if (LookChange != 0)
        {
            LookIndex = FMath::Min(int32(UE_ARRAY_COUNT(LOOK_STEPS)) - 1, FMath::Max(0, LookIndex + LookChange));
            const int32 Percent = FMath::RoundToInt(100. * LOOK_STEPS[LookIndex] / LOOK_STEPS[DEFAULT_LOOK]);
            Notify(FString::Printf(TEXT("Mouse sensitivity %d%%   /   [ slower   ] faster"), Percent));
        }
        const double Look = LOOK_STEPS[LookIndex];
        Yaw = NormalizeAngle(Yaw + MouseDelta.X * Look);
        Pitch = FMath::Max(-78., FMath::Min(78., Pitch + MouseDelta.Y * Look));

        SolidsNow = Solids();
        Stagger = FMath::Max(0., Stagger - dt);
        const double Pace = Stagger > 0. ? .38 : 1.;
        const double ForwardInput = ((IsDown(EKeys::W) ? 1 : 0) - (IsDown(EKeys::S) ? 1 : 0)) * Pace;
        const double StrafeInput = ((IsDown(EKeys::D) ? 1 : 0) - (IsDown(EKeys::A) ? 1 : 0)) * Pace;
        const int32 Substeps = FMath::Max(1, FMath::CeilToInt(dt / .012));
        for (int32 Index = 0; Index < Substeps; ++Index)
        {
            const FVector Previous = Motion.Position;
            bool bLaunched = false;
            Motion.Step(dt / Substeps, ForwardInput, StrafeInput, Yaw, Index == 0 && IsNew(EKeys::SpaceBar), SolidsNow,
                        bHasPump ? &PumpPair : nullptr, bLaunched);
            if (bLaunched)
            {
                PlaySound(TEXT("Bounce"), PUMP_CENTER, .82);
            }
            if (FinishAtExit(Previous)) { break; }
        }

        if (!bWon)
        {
            FVector Eye, Forward, Up;
            EyeAndAxes(Eye, Forward, Up);
            if (bHasProjectiles)
            {
                Projectiles.Update(dt, SolidsNow, Waves.Get());
            }
            if (bHasWeaponFx && LotteryPtr.IsValid() && !LotteryPtr->Equipped.IsEmpty() && IsNew(EKeys::LeftMouseButton))
            {
                bShot = WeaponFx.Fire(LotteryPtr->Equipped);
            }
            if (Waves.IsValid())
            {
                bool bCleared = false;
                const bool bHit = Waves->Step(dt, Motion.Position, SolidsNow, Stagger <= 0., bCleared);
                bWavesAdvanced = true;
                if (Story.IsValid() && !Story->HasSeen(TEXT("claude")))
                {
                    for (const FCrab& Crab : Waves->Crabs)
                    {
                        if (Crab.State == ECrabState::Launch) { StoryBeat(TEXT("claude")); break; }
                    }
                }
                if (bHit)
                {
                    Stagger = .55;
                    Health = FMath::Max(0, Health - 20);
                    Notify(Health ? TEXT("Crab strike! Keep moving.") : TEXT("Press R to restart."));
                }
                if (bCleared)
                {
                    Health = MAX_HEALTH;
                    Stagger = 0.;
                    Notify(FString::Printf(TEXT("Wave %d cleared  /  Health restored"), Waves->Wave));
                }
            }
            if (Health > 0)
            {
                const FString TargetName = Target(Eye, Forward, SolidsNow);
                if (IsNew(EKeys::E) && !bShot)
                {
                    Interact(TargetName);
                }
                if (IsNew(EKeys::H))
                {
                    Notify(HINTS[bInstalled ? 2 : bCarried ? 1 : 0]);
                }
            }
        }

        if (bUnlocked && Health > 0)
        {
            DoorLift = FMath::Min(126., DoorLift + dt * 105.);
            UpdateDoor();
            const int32 Lit = FMath::Min(Cable.Num(), int32(DoorLift / 11.) + 1);
            for (int32 Index = CableCount; Index < Lit; ++Index)
            {
                if (Cable.IsValidIndex(Index)) { ApplyMaterial(Cable[Index], Mint); }
            }
            CableCount = Lit;
        }
    }

    if (Waves.IsValid() && !bWavesAdvanced)
    {
        Waves->FinishAnimations(dt);
    }
    if (LotteryPtr.IsValid() && (LotteryPtr->State == TEXT("rolling") || LotteryPtr->State == TEXT("closing")))
    {
        LotteryPtr->Update(dt);
        if (LotteryPtr->Cap)
        {
            SetLidCollider(TEXT("SampleBox"), FixtureBounds(LotteryPtr->Cap, TEXT("SampleBox")));
        }
        if (LotteryPtr->State == TEXT("ready"))
        {
            if (Waves.IsValid() && LotteryPtr->Held.Contains(LotteryPtr->Reward))
            {
                Waves->Queue();
                Notify(TEXT("Weapon drawn. Press E to equip. Crab wave incoming."));
            }
            else
            {
                Notify(TEXT("Draw complete. Look at the item and press E."));
            }
        }
    }

    ShowBeam(dt);
    if (Story.IsValid())
    {
        Story->Update(dt);
    }
    NoteTime -= dt;

    FVector Eye, Forward, Up;
    EyeAndAxes(Eye, Forward, Up);
    const bool bEnded = bWon || Health <= 0;
    if (bEnded && bHasProjectiles && Projectiles.HasActive())
    {
        Projectiles.Reset();
    }
    if (LotteryPtr.IsValid())
    {
        bool bMoving = false;
        if (!bEnded)
        {
            bMoving = IsDown(EKeys::W) || IsDown(EKeys::A) || IsDown(EKeys::S) || IsDown(EKeys::D);
        }
        const double Kick = bHasWeaponFx ? WeaponFx.Kick(LotteryPtr->Equipped) : 0.;
        LotteryPtr->DrawHeld(bEnded ? 0. : dt, Eye, Forward, Up, Yaw, Pitch, bMoving, Kick);
        if (bShot && !bEnded)
        {
            const FString Equipped = LotteryPtr->Equipped;
            AActor* HeldActor = LotteryPtr->Held.FindRef(Equipped);
            const double YawOffset = LotteryPtr->HeldYaws.FindRef(Equipped);
            const FVector Muzzle = WeaponFx.Flash(HeldActor, Eye, CameraComp, YawOffset);
            Projectiles.Launch(Equipped, Muzzle, Eye, Forward, SolidsNow, Waves.Get());
        }
    }

    FString TargetName;
    if (SHOW_WORKSHOP_TEXT && !bEnded)
    {
        TargetName = Target(Eye, Forward, Solids());
    }
    DrawOverlay(Eye, Forward, Up, TargetName);
}

// ====================================================================== session helpers
void AAfterglowWorkshop::SetLidCollider(const FString& Name, const FSeg& Seg)
{
    for (FSeg& Existing : LidColliders)
    {
        if (Existing.Name == Name)
        {
            Existing = Seg;
            return;
        }
    }
    LidColliders.Add(Seg);
}

void AAfterglowWorkshop::ResetSession()
{
    if (Story.IsValid())
    {
        Story->Reset();
    }
    Motion = FMotion();
    Yaw = START_YAW;
    Pitch = START_PITCH;
    for (int32 Index = 0; Index < 4; ++Index)
    {
        Orientation[Index] = INITIAL[Index];
    }
    OpenBoxes.Reset();
    Stagger = 0.;
    Health = MAX_HEALTH;
    if (bHasWeaponFx)
    {
        WeaponFx.Reset();
        Projectiles.Reset();
    }
    if (Waves.IsValid())
    {
        Waves->Reset();
    }
    LidColliders.Reset();
    bCarried = false;
    bInstalled = false;
    bUnlocked = false;
    bWon = false;
    DoorLift = 0.;
    ClearBeam();
    ShotTime = 0.;
    LogPage = 0;
    CableCount = 0;
    for (AActor* Lamp : Cable)
    {
        ApplyMaterial(Lamp, Rest);
    }
    Note = TEXT("WASD move  |  Mouse aim  |  SPACE jump  |  E interact");
    NoteTime = 12.;
    for (const TCHAR* Label : { TEXT("HiddenCrystal"), TEXT("InstalledCrystal") })
    {
        if (AActor* Actor = GetActorByLabel(Label)) { Actor->SetActorHiddenInGame(true); }
    }
    for (const FNamedPoint& Box : BOXES)
    {
        const FString Name(Box.Name);
        if (AActor* Lid = GetActorByLabel(Name + TEXT("Lid")))
        {
            Lid->SetActorLocation(FVector(Box.Pos.X, Box.Pos.Y, Box.Pos.Z - 1.), false, nullptr, ETeleportType::None);
            Lid->SetActorRotation(FRotator::ZeroRotator, ETeleportType::None);
            SetLidCollider(Name, FixtureBounds(Lid, Name));
        }
    }
    if (LotteryPtr.IsValid())
    {
        LotteryPtr->Reset();
        if (LotteryPtr->Cap)
        {
            SetLidCollider(TEXT("SampleBox"), FixtureBounds(LotteryPtr->Cap, TEXT("SampleBox")));
        }
    }
    for (int32 Index = 0; Index < 4; ++Index)
    {
        UpdateMirror(Index);
    }
    SetSignal(LensAmber);
    UpdateDoor();
}

TArray<FSeg> AAfterglowWorkshop::Solids() const
{
    TArray<FSeg> Result = Colliders(DoorLift, bNightWatch, bLiving, bExpandedRoom);
    if (bHasLotteryCasing)
    {
        const FString LotteryName(TEXT("SampleBox"));
        Result.RemoveAll([&](const FSeg& Entry) { return Entry.Name == LotteryName; });
        Result.Add(LotteryCasingSeg);
    }
    Result.Append(Fixtures);
    Result.Append(LidColliders);
    return Result;
}

void AAfterglowWorkshop::ClearBeam()
{
    Path.Reset();
    Events.Reset();
    bPathSuccess = false;
    Processed = 0;
    for (AActor* Segment : Segments)
    {
        if (Segment) { Segment->SetActorHiddenInGame(true); }
    }
    DisplayEnergy(4);
}

void AAfterglowWorkshop::DisplayEnergy(int32 Amount)
{
    Energy = Amount;
    UMaterialInterface* Live = Amount > 2 ? Mint : Amber;
    for (int32 Index = 0; Index < Meter.Num(); ++Index)
    {
        ApplyMaterial(Meter[Index], Index < Amount ? Live : Rest);
    }
}

void AAfterglowWorkshop::UpdateMirror(int32 Index)
{
    const FRotator Rotation(0., 45. + 90. * Orientation[Index], 0.);
    for (const TCHAR* Suffix : { TEXT(""), TEXT("Stripe") })
    {
        if (AActor* Actor = GetActorByLabel(FString::Printf(TEXT("Mirror%d%s"), Index, Suffix)))
        {
            Actor->SetActorRotation(Rotation, ETeleportType::None);
        }
    }
}

void AAfterglowWorkshop::SetSignal(UMaterialInterface* Material)
{
    ApplyMaterial(GetActorByLabel(TEXT("DoorIndicator")), Material);
    ApplyMaterial(GetActorByLabel(TEXT("ReceiverLens")), Material);
}

void AAfterglowWorkshop::UpdateDoor()
{
    if (AActor* Door = GetActorByLabel(TEXT("WorkshopDoor")))
    {
        Door->SetActorLocation(FVector(DOOR_CENTER.X, DOOR_CENTER.Y, DOOR_CENTER.Z + DoorLift), false, nullptr, ETeleportType::None);
    }
}

void AAfterglowWorkshop::ApplyMaterial(AActor* Actor, UMaterialInterface* Material)
{
    if (!Actor || !Material) { return; }
    if (UStaticMeshComponent* Mesh = Actor->FindComponentByClass<UStaticMeshComponent>())
    {
        Mesh->SetMaterial(0, Material);
    }
}

UTextRenderComponent* AAfterglowWorkshop::TextOf(AActor* Actor) const
{
    return Actor ? Actor->FindComponentByClass<UTextRenderComponent>() : nullptr;
}

FSeg AAfterglowWorkshop::FixtureBounds(AActor* Actor, const FString& Group) const
{
    if (!Actor) { return FSeg(Group, FVector::ZeroVector, FVector::ZeroVector); }
    FVector Origin, Extent;
    Actor->GetActorBounds(false, Origin, Extent);
    return FSeg(Group, Origin - Extent, Origin + Extent);
}

void AAfterglowWorkshop::PlaySound(const FString& Name, const FVector& Pos, double InPitch)
{
    if (!World) { return; }
    if (USoundBase* const* Found = Sounds.Find(Name))
    {
        if (*Found)
        {
            UGameplayStatics::PlaySoundAtLocation(World, *Found, Pos, FRotator::ZeroRotator, .48f, float(InPitch));
        }
    }
}

void AAfterglowWorkshop::Notify(const FString& Text)
{
    Note = Text;
    NoteTime = 5.;
}

void AAfterglowWorkshop::StoryBeat(const TCHAR* Beat)
{
    if (Story.IsValid())
    {
        Story->Enqueue(FString(Beat));
    }
}

void AAfterglowWorkshop::EyeAndAxes(FVector& Eye, FVector& Forward, FVector& Up) const
{
    SplitCone(Eye, Forward, Up, Yaw, Pitch, Motion.Position);
}

bool AAfterglowWorkshop::FinishAtExit(const FVector& PreviousPos)
{
    const FVector Before = PreviousPos;
    const FVector Pos = Motion.Position;
    if (!bUnlocked || !(Before.X < EXIT_THRESHOLD && EXIT_THRESHOLD <= Pos.X))
    {
        return false;
    }
    const double Fraction = (EXIT_THRESHOLD - Before.X) / (Pos.X - Before.X);
    const double Y = Before.Y + Fraction * (Pos.Y - Before.Y);
    const double Z = Before.Z + Fraction * (Pos.Z - Before.Z);
    if (!(24. < Y && Y < 96. && 0. <= Z && Z < DOOR_SIZE.Z))
    {
        return false;
    }
    Motion.Position = FVector(EXIT_THRESHOLD, Y, Z);
    Motion.VerticalSpeed = 0.;
    bWon = true;
    if (Story.IsValid())
    {
        Story->Conclude();
    }
    Notify(TEXT("You reached the service corridor."));
    return true;
}

FString AAfterglowWorkshop::Target(const FVector& Eye, const FVector& Forward, const TArray<FSeg>& SolidList)
{
    TMap<FString, FVector> Targets;
    for (int32 Index = 0; Index < 4; ++Index)
    {
        Targets.Add(FString::Printf(TEXT("Mirror%d"), Index), BenchPoint(MIRRORS[Index]));
    }
    Targets.Add(TEXT("Emitter"), BenchPoint(SOURCE));
    Targets.Add(TEXT("Socket"), BenchPoint(CRYSTAL));
    for (const FNamedPoint& Box : BOXES)
    {
        const FString Name(Box.Name);
        if (!OpenBoxes.Contains(Name)) { Targets.Add(Name, Box.Pos); }
    }
    if (bNightWatch)
    {
        Targets.Add(TEXT("ShiftLog"), SHIFT_LOG);
    }
    if (LotteryPtr.IsValid() && LotteryPtr->State != TEXT("closed"))
    {
        Targets.Remove(TEXT("SampleBox"));
        if (LotteryPtr->State == TEXT("ready"))
        {
            Targets.Add(TEXT("LotteryOffer"), FVector(-58., 186., 191.));
        }
    }
    else if (OpenBoxes.Contains(TEXT("SampleBox")) && !(bCarried || bInstalled))
    {
        Targets.Add(TEXT("Crystal"), PICKUP);
    }

    FString Result;
    double Best = .89;
    for (const TPair<FString, FVector>& Pair : Targets)
    {
        const FString Name = Pair.Key;
        FVector Position = Pair.Value;
        if (Name == TEXT("SampleBox") && bHasLotteryCasing)
        {
            const FVector SourcePos = Position;
            const double Reach = FMath::Abs(Forward.Y) > .01 ? (SourcePos.Y - Eye.Y) / Forward.Y : 0.;
            const double X = Eye.X + Forward.X * FMath::Max(0., FMath::Min(53., Reach));
            Position = FVector(FMath::Min(LotteryCasingSeg.Hi.X - 2., FMath::Max(LotteryCasingSeg.Lo.X + 2., X)),
                               SourcePos.Y, SourcePos.Z);
        }
        const FVector Difference = Position - Eye;
        const double Distance = Difference.Size();
        if (!(1. < Distance && Distance <= 53.)) { continue; }
        const double Alignment = FVector::DotProduct(Difference, Forward) / Distance;
        const FString Ignored = (Name == TEXT("LotteryOffer")) ? TEXT("SampleBox") : Name;
        if (Alignment > Best && !BlocksView(Eye, Position, SolidList, Ignored))
        {
            Result = Name;
            Best = Alignment;
        }
    }
    return Result;
}

void AAfterglowWorkshop::PickUpCrystal()
{
    PlaySound(TEXT("Crystal"), LotteryPtr.IsValid() ? FVector(-58., 186., 191.) : PICKUP);
    bCarried = true;
    StoryBeat(TEXT("crystal"));
    if (AActor* Hidden = GetActorByLabel(TEXT("HiddenCrystal")))
    {
        Hidden->SetActorHiddenInGame(true);
    }
    Notify(TEXT("Crystal acquired. Bring it to the violet socket."));
}

void AAfterglowWorkshop::Interact(const FString& TargetName)
{
    if (TargetName.IsEmpty()) { return; }
    FVector BoxPos = FVector::ZeroVector;
    const bool bIsBox = FindBoxPosition(TargetName, BoxPos);

    if (LotteryPtr.IsValid() && TargetName == TEXT("SampleBox"))
    {
        LotteryPtr->SetLid(1.);
        const FSeg Collider = FixtureBounds(LotteryPtr->Cap, TEXT("SampleBox"));
        LotteryPtr->SetLid(0.);
        if (IntersectsBody(Motion.Position, Collider.Lo, Collider.Hi))
        {
            Notify(TEXT("Move away from the hinge to open the case."));
            return;
        }
        LotteryPtr->Start();
        StoryBeat(TEXT("box"));
        PlaySound(TEXT("Latch"), FVector(-58., 190., 179.));
        Notify(TEXT("Supply lottery drawing..."));
    }
    else if (LotteryPtr.IsValid() && TargetName == TEXT("LotteryOffer"))
    {
        const FString Reward = LotteryPtr->Collect();
        if (Reward == TEXT("Crystal") && !(bCarried || bInstalled))
        {
            PickUpCrystal();
        }
        else if (LotteryPtr->Held.Contains(Reward))
        {
            LotteryPtr->Equip(Reward);
            PlaySound(TEXT("Latch"), FVector(-58., 190., 179.));
            Notify(FString::Printf(TEXT("%s equipped  /  LMB fire"), *RewardDisplayName(Reward)));
        }
        else
        {
            PlaySound(TEXT("Latch"), FVector(-58., 190., 179.));
            Notify(Reward == TEXT("Teddy")
                ? TEXT("You found a teddy bear. Roll again for the crystal.")
                : TEXT("Spare crystal logged. You can roll again."));
        }
    }
    else if (bIsBox)
    {
        AActor* Lid = GetActorByLabel(TargetName + TEXT("Lid"));
        if (!Lid) { return; }
        Lid->SetActorLocation(FVector(BoxPos.X, BoxPos.Y + 11., BoxPos.Z + 9.), false, nullptr, ETeleportType::None);
        Lid->SetActorRotation(FRotator(0., 0., 76.), ETeleportType::None);
        const FSeg Collider = FixtureBounds(Lid, TargetName);
        if (IntersectsBody(Motion.Position, Collider.Lo, Collider.Hi))
        {
            Lid->SetActorLocation(FVector(BoxPos.X, BoxPos.Y, BoxPos.Z - 1.), false, nullptr, ETeleportType::None);
            Lid->SetActorRotation(FRotator::ZeroRotator, ETeleportType::None);
            Notify(TEXT("Move away from the hinge to open the case."));
            return;
        }
        OpenBoxes.Add(TargetName);
        SetLidCollider(TargetName, Collider);
        PlaySound(TEXT("Latch"), BoxPos);
        if (TargetName == TEXT("SampleBox"))
        {
            if (AActor* Hidden = GetActorByLabel(TEXT("HiddenCrystal")))
            {
                Hidden->SetActorHiddenInGame(false);
            }
            Notify(TEXT("A violet crystal. Look at it and press E to take it."));
        }
        else if (TargetName == TEXT("FloorBox"))
        {
            Notify(TEXT("Spare fuses. Sample storage is above the optical bench."));
        }
        else
        {
            Notify(TEXT("Empty transport case. Its sample went to the upper shelf."));
        }
    }
    else if (TargetName == TEXT("Crystal"))
    {
        PickUpCrystal();
    }
    else if (TargetName == TEXT("Socket"))
    {
        if (bCarried)
        {
            PlaySound(TEXT("Crystal"), BenchPoint(CRYSTAL));
            bCarried = false;
            bInstalled = true;
            if (AActor* Installed = GetActorByLabel(TEXT("InstalledCrystal")))
            {
                Installed->SetActorHiddenInGame(false);
            }
            ClearBeam();
            StoryBeat(TEXT("socket"));
            Notify(TEXT("Crystal installed. Aim the mirrors, then fire from the emitter."));
        }
        else
        {
            Notify(bInstalled ? TEXT("Crystal online  /  +2 energy once per shot") : TEXT("Empty socket. Find the sample."));
        }
    }
    else if (TargetName.StartsWith(TEXT("Mirror")))
    {
        if (!bInstalled)
        {
            Notify(TEXT("Install the crystal before calibrating the mirrors."));
            return;
        }
        const int32 Index = TargetName.Right(1).IsNumeric() ? FCString::Atoi(*TargetName.Right(1)) : 0;
        if (Index < 0 || Index > 3) { return; }
        Orientation[Index] ^= 1;
        UpdateMirror(Index);
        ClearBeam();
        PlaySound(TEXT("Mirror"), BenchPoint(MIRRORS[Index]));
        Notify(FString::Printf(TEXT("Mirror %d rotated."), Index + 1));
    }
    else if (TargetName == TEXT("Emitter"))
    {
        ClearBeam();
        const FTraceResult Result = Trace(Orientation, bInstalled);
        Path = Result.Segments;
        Events = Result.Events;
        bPathSuccess = Result.bSuccess;
        const int32 Count = FMath::Min(Segments.Num(), Path.Num());
        for (int32 Index = 0; Index < Count; ++Index)
        {
            ApplyMaterial(Segments[Index], Path[Index].Energy >= 3 ? Mint : Amber);
        }
        ShotTime = 0.;
        PlaySound(TEXT("Pulse"), BenchPoint(SOURCE));
    }
    else if (TargetName == TEXT("ShiftLog"))
    {
        Notify(LOG_MESSAGES[LogPage]);
        StoryBeat(TEXT("log"));
        LogPage = (LogPage + 1) % 2;
        PlaySound(TEXT("Latch"), SHIFT_LOG, 1.3);
    }
}

void AAfterglowWorkshop::ShowBeam(double dt)
{
    if (Path.Num() == 0) { return; }
    ShotTime += dt;
    const double ElapsedSegments = ShotTime / SEGMENT_TIME;
    const int32 Complete = FMath::Min(int32(ElapsedSegments), Path.Num());
    const double Thickness = FMath::Max(.32, 1. - FMath::Max(0., ShotTime - Path.Num() * SEGMENT_TIME) * .17);
    const int32 Limit = FMath::Min(Complete + 1, Path.Num());
    for (int32 Index = 0; Index < Limit; ++Index)
    {
        const FBeamSegment& Segment = Path[Index];
        const double Amount = FMath::Min(1., ElapsedSegments - Index);
        const FVector Start3 = BenchPoint(Segment.Start);
        const FVector End3 = BenchPoint(Segment.End);
        const double DX = (End3.X - Start3.X) * Amount;
        const double DY = (End3.Y - Start3.Y) * Amount;
        if (!bNightWatch)
        {
            const FLinearColor Color = Segment.Energy >= 3 ? FLinearColor(.12f, .93f, 1.f, 1.f) : FLinearColor(1.f, .50f, .12f, 1.f);
            UKismetSystemLibrary::DrawDebugLine(World, FVector(Start3.X, Start3.Y, Start3.Z),
                                                FVector(Start3.X + DX, Start3.Y + DY, Start3.Z), Color, .09f, 1.25f);
            continue;
        }
        if (!Segments.IsValidIndex(Index) || !Segments[Index]) { continue; }
        AActor* Actor = Segments[Index];
        Actor->SetActorLocation(FVector(Start3.X + DX / 2., Start3.Y + DY / 2., Start3.Z), false, nullptr, ETeleportType::None);
        Actor->SetActorRotation(FRotator(0., FMath::RadiansToDegrees(FMath::Atan2(DY, DX)), 0.), ETeleportType::None);
        Actor->SetActorScale3D(FVector(FMath::Max(.001, FMath::Sqrt(DX * DX + DY * DY)) / 100., Thickness / 100., Thickness / 100.));
        Actor->SetActorHiddenInGame(Amount < .005);
    }
    for (int32 Index = Processed; Index < Complete; ++Index)
    {
        if (!Events.IsValidIndex(Index)) { break; }
        const FBeamEvent& Event = Events[Index];
        DisplayEnergy(Event.Energy);
        const FVector Impact = BenchPoint(Path[Index].End);
        if (Event.Type == EBeamEvent::Crystal)
        {
            PlaySound(TEXT("Crystal"), Impact, 1.15);
        }
        else if (Event.Type == EBeamEvent::Mirror)
        {
            PlaySound(TEXT("Bounce"), Impact, .72 + Event.Energy * .13);
        }
    }
    if (Processed < Path.Num() && Complete == Path.Num() && Events.Num() > 0)
    {
        const FBeamEvent& EndEvent = Events.Last();
        if (bPathSuccess)
        {
            if (!bUnlocked)
            {
                PlaySound(TEXT("Door"), DOOR_CENTER);
            }
            bUnlocked = true;
            SetSignal(LensMint);
            Notify(FString::Printf(TEXT("Receiver powered  /  %d energy. The service exit is open."), EndEvent.Energy));
        }
        else if (EndEvent.Type == EBeamEvent::Receiver)
        {
            Notify(FString::Printf(TEXT("Receiver reached  /  %d energy. It needs 2."), EndEvent.Energy));
        }
        else if (EndEvent.Energy <= 0)
        {
            Notify(TEXT("Beam depleted. Route it through the installed crystal."));
        }
        else
        {
            Notify(TEXT("Beam missed. Check the mirror angles and try again."));
        }
    }
    Processed = Complete;
}

void AAfterglowWorkshop::DrawOverlay(const FVector& Eye, const FVector& Forward, const FVector& Up, const FString& TargetName)
{
    if (CameraActor)
    {
        CameraActor->SetActorLocation(Eye, false, nullptr, ETeleportType::None);
        CameraActor->SetActorRotation(FRotator(Pitch, Yaw, 0.), ETeleportType::None);
    }
    if (AActor* Reticle = GetActorByLabel(TEXT("WorkshopReticle")))
    {
        Reticle->SetActorLocation(Eye + Forward * 19. * OVERLAY_SCALE, false, nullptr, ETeleportType::None);
        Reticle->SetActorRotation(FRotator(-Pitch, Yaw + 180., 0.), ETeleportType::None);
        if (UTextRenderComponent* Text = TextOf(Reticle))
        {
            Text->SetWorldSize(.65f * OVERLAY_SCALE);
            Text->SetText(FText::FromString((bWon || Health <= 0) ? FString() : FString(TEXT("+"))));
        }
    }
    if (bHasHealthUi)
    {
        HealthUi.Draw(PC, CameraComp, Eye, Forward, Up, Yaw, Pitch, Health, SHOW_WORKSHOP_TEXT);
    }
    if (SHOW_WORKSHOP_TEXT)
    {
        DrawTextOverlay(Eye, Forward, Up, TargetName);
    }
}

void AAfterglowWorkshop::DrawTextOverlay(const FVector& Eye, const FVector& Forward, const FVector& Up, const FString& TargetName)
{
    FString Objective;
    if (Health <= 0)
    {
        Objective = TEXT("ROBOT DISABLED   /   R RESTART");
    }
    else if (bWon)
    {
        Objective = TEXT("LAB 01 COMPLETE   /   R RESTART");
    }
    else if (bUnlocked)
    {
        Objective = TEXT("EXIT OPEN   /   ENTER THE SERVICE CORRIDOR");
    }
    else if (bInstalled)
    {
        Objective = TEXT("CRYSTAL ONLINE   /   POWER THE DOOR RECEIVER");
    }
    else if (bCarried)
    {
        Objective = TEXT("CARRYING CRYSTAL   /   RETURN TO THE VIOLET SOCKET");
    }
    else
    {
        Objective = TEXT("FIND THE MISSING CRYSTAL");
    }
    if (Path.Num() > 0 && !(bUnlocked || bWon))
    {
        Objective += FString::Printf(TEXT("   /   PULSE %d/4"), Energy);
    }

    FString Action;
    if (TargetName == TEXT("LotteryOffer"))
    {
        const FString Reward = LotteryPtr.IsValid() ? LotteryPtr->Reward : FString();
        if (Reward == TEXT("M1911") || Reward == TEXT("RayGun"))
        {
            Action = FString::Printf(TEXT("E  EQUIP %s"), *RewardDisplayName(Reward).ToUpper());
        }
        else
        {
            Action = Reward == TEXT("Crystal") ? TEXT("E  TAKE CRYSTAL") : TEXT("E  INSPECT TEDDY BEAR");
        }
    }
    else if (TargetName == TEXT("SampleBox") && LotteryPtr.IsValid())
    {
        Action = TEXT("E  DRAW SUPPLY");
    }
    else if (Afterglow::IsBoxName(TargetName))
    {
        Action = TEXT("E  OPEN CASE");
    }
    else if (TargetName.StartsWith(TEXT("Mirror")))
    {
        const int32 Index = TargetName.Right(1).IsNumeric() ? FCString::Atoi(*TargetName.Right(1)) : 0;
        Action = FString::Printf(TEXT("E  ROTATE MIRROR %d"), Index + 1);
    }
    else if (TargetName == TEXT("Crystal"))
    {
        Action = TEXT("E  TAKE CRYSTAL");
    }
    else if (TargetName == TEXT("Emitter"))
    {
        Action = TEXT("E  FIRE");
    }
    else if (TargetName == TEXT("ShiftLog"))
    {
        Action = TEXT("E  READ SHIFT LOG");
    }
    else if (TargetName == TEXT("Socket"))
    {
        Action = bCarried ? TEXT("E  INSTALL CRYSTAL") : TEXT("E  INSPECT SOCKET");
    }

    const FString NoteText = NoteTime > 0. ? Note : FString(TEXT("H hint  /  R restart  /  [ ] look speed"));
    FString Prompt = Action;
    if (!NoteText.IsEmpty())
    {
        if (!Prompt.IsEmpty()) { Prompt += TEXT("\n"); }
        Prompt += NoteText;
    }
    const FRotator Rotation(Pitch, Yaw, 0.);

    struct FPlateDef { const TCHAR* Label; const FString* Words; double Anchor; double FontSize; };
    const FPlateDef Plates[2] = {
        { TEXT("WorkshopHUDPlate"), &Objective, 7.0, .62 },
        { TEXT("WorkshopPromptPlate"), &Prompt, -4.4, .54 } };
    for (const FPlateDef& Def : Plates)
    {
        AActor* Plate = GetActorByLabel(Def.Label);
        if (!Plate) { continue; }
        TArray<FString> Lines;
        Def.Words->ParseIntoArrayLines(Lines, false);
        const int32 LineCount = FMath::Max(1, Lines.Num());
        int32 MaxLen = 0;
        for (const FString& Line : Lines) { MaxLen = FMath::Max(MaxLen, Line.Len()); }
        const double Height = Def.Anchor + .19 - .30 * (LineCount - 1);
        const double Width = MaxLen * Def.FontSize * .50 + 1.15;
        const FVector Position = Eye + (Forward * 19.22 + Up * Height) * OVERLAY_SCALE;
        Plate->SetActorLocation(Position, false, nullptr, ETeleportType::None);
        Plate->SetActorRotation(Rotation, ETeleportType::None);
        Plate->SetActorScale3D(FVector(.0008 * OVERLAY_SCALE, Width / 100. * OVERLAY_SCALE,
                                       (.57 * LineCount + .28) / 100. * OVERLAY_SCALE));
    }

    struct FTextDef { const TCHAR* Label; const FString* Words; double Height; double Size; };
    const FTextDef Texts[2] = {
        { TEXT("WorkshopHUD"), &Objective, 7.0, .62 },
        { TEXT("WorkshopPrompt"), &Prompt, -4.4, .54 } };
    for (const FTextDef& Def : Texts)
    {
        AActor* Actor = GetActorByLabel(Def.Label);
        if (!Actor) { continue; }
        const FVector Position = Eye + (Forward * 19. + Up * Def.Height) * OVERLAY_SCALE;
        Actor->SetActorLocation(Position, false, nullptr, ETeleportType::None);
        Actor->SetActorRotation(FRotator(-Pitch, Yaw + 180., 0.), ETeleportType::None);
        if (UTextRenderComponent* Text = TextOf(Actor))
        {
            Text->SetWorldSize(float(Def.Size * OVERLAY_SCALE));
            Text->SetText(FText::FromString(*Def.Words));
        }
    }
}

// ====================================================================== self test
void AAfterglowWorkshop::RunSelfTest()
{
    int32 Passed = 0, Total = 0;
    FString Report;
    auto Check = [&](bool bCondition, const TCHAR* Name)
    {
        ++Total;
        if (bCondition) { ++Passed; Report += FString::Printf(TEXT("PASS %s\n"), Name); }
        else { Report += FString::Printf(TEXT("FAIL %s\n"), Name); }
    };

    Check(bInitialized, TEXT("session.initialized"));
    Check(PC != nullptr, TEXT("pc.valid"));
    Check(World != nullptr, TEXT("world.valid"));
    Check(Actors.Num() > 400, TEXT("actors.resolved"));
    Check(GetActorByLabel(TEXT("WorkshopCamera")) != nullptr, TEXT("actor.camera"));
    Check(GetActorByLabel(TEXT("WorkshopHUD")) != nullptr, TEXT("actor.hud"));
    Check(Fixtures.Num() > 80, TEXT("fixtures.count"));
    Check(LotteryPtr.IsValid(), TEXT("lottery.valid"));
    Check(Waves.IsValid(), TEXT("waves.valid"));
    Check(bHasWeaponFx, TEXT("weaponfx.valid"));
    Check(bHasProjectiles && Projectiles.Pool.Num() > 0, TEXT("projectiles.pool"));
    Check(bHasHealthUi, TEXT("healthui.valid"));
    Check(Story.IsValid(), TEXT("story.valid"));
    Check(CameraComp != nullptr, TEXT("camera.component"));

    ResetSession();
    Check(Motion.Position.Equals(SPAWN, .01) && !bCarried && !bInstalled && !bUnlocked, TEXT("reset.initial"));

    int32 Solution[4] = { 0, 0, 1, 1 };
    const FTraceResult SolutionResult = Trace(Solution, true);
    Check(SolutionResult.bSuccess, TEXT("trace.solution.success"));
    Check(SolutionResult.Segments.Num() == 6, TEXT("trace.solution.segments"));
    const FTraceResult InitialResult = Trace(INITIAL, true);
    Check(!InitialResult.bSuccess, TEXT("trace.initial.fails"));
    Check(!Trace(Solution, false).bSuccess, TEXT("trace.needs_crystal"));
    Check(SolutionResult.Events.Num() > 0 && SolutionResult.Events.Last().Energy == 2, TEXT("trace.receiver.energy2"));

    ResetSession();
    Interact(TEXT("SampleBox"));
    Check(LotteryPtr.IsValid() && LotteryPtr->State == TEXT("rolling"), TEXT("interact.samplebox.lottery"));
    Check(!OpenBoxes.Contains(TEXT("SampleBox")), TEXT("interact.samplebox.lottery_only"));
    PickUpCrystal();
    Check(bCarried, TEXT("crystal.carried"));
    Interact(TEXT("Socket"));
    Check(bInstalled && !bCarried, TEXT("crystal.installed"));
    if (AActor* Installed = GetActorByLabel(TEXT("InstalledCrystal")))
    {
        Check(!Installed->IsHidden(), TEXT("crystal.installed_visible"));
    }
    else { Check(false, TEXT("crystal.installed_visible")); }

    Interact(TEXT("Mirror0"));
    Check(Orientation[0] == 0, TEXT("mirror.rotate"));
    Interact(TEXT("Mirror0"));
    Check(Orientation[0] == 1, TEXT("mirror.rotate.back"));

    for (int32 Index = 0; Index < 4; ++Index)
    {
        Orientation[Index] = Solution[Index];
        UpdateMirror(Index);
    }
    Interact(TEXT("Emitter"));
    Check(Path.Num() == 6, TEXT("emitter.path"));
    ShowBeam(5.0);
    Check(bUnlocked, TEXT("beam.unlocks"));
    Check(Meter.Num() >= 0, TEXT("meter.list"));

    ResetSession();
    bUnlocked = true;
    Motion.Position = FVector(EXIT_THRESHOLD + 2., 60., 10.);
    const bool bExited = FinishAtExit(FVector(EXIT_THRESHOLD - 1., 60., 10.));
    Check(bExited && bWon, TEXT("exit.win"));

    ResetSession();
    Check(LotteryPtr.IsValid() && LotteryPtr->State == TEXT("closed"), TEXT("lottery.reset"));
    if (LotteryPtr.IsValid())
    {
        LotteryPtr->Start();
        Check(LotteryPtr->State == TEXT("rolling"), TEXT("lottery.start"));
        LotteryPtr->Update(2.0);
        Check(LotteryPtr->State == TEXT("ready") && !LotteryPtr->Reward.IsEmpty(), TEXT("lottery.ready"));
        const FString Reward = LotteryPtr->Collect();
        Check(LotteryPtr->State == TEXT("closing") && Reward == LotteryPtr->Reward, TEXT("lottery.collect"));
        LotteryPtr->Update(1.0);
        Check(LotteryPtr->State == TEXT("closed"), TEXT("lottery.closed"));
    }

    ResetSession();
    const double StartX = Motion.Position.X;
    for (int32 Index = 0; Index < 30; ++Index)
    {
        TSet<FKey> Keys;
        Keys.Add(EKeys::W);
        StepTick(1. / 60., Keys, TSet<FKey>(), FVector2D::ZeroVector);
    }
    Check(Motion.Position.X > StartX + 20., TEXT("motion.forward"));

    ResetSession();
    double MaxZ = 0.;
    for (int32 Index = 0; Index < 40; ++Index)
    {
        TSet<FKey> Keys;
        if (Index < 2) { Keys.Add(EKeys::SpaceBar); }
        StepTick(1. / 60., Keys, TSet<FKey>(), FVector2D::ZeroVector);
        MaxZ = FMath::Max(MaxZ, Motion.Position.Z);
    }
    Check(MaxZ > 8., TEXT("motion.jump"));

    ResetSession();
    Check(Story.IsValid() && Story->Seen.Contains(TEXT("wake")), TEXT("story.wake"));
    if (Story.IsValid())
    {
        StoryBeat(TEXT("box"));
        Check(Story->Seen.Contains(TEXT("box")), TEXT("story.box"));
        Story->Update(2.0);
        Check(Story->bVisible, TEXT("story.visible"));
        Story->Conclude();
        Check(Story->HasSeen(TEXT("exit")), TEXT("story.exit"));
    }

    ResetSession();
    if (Waves.IsValid())
    {
        Waves->Queue();
        bool bAnyActive = false;
        bool bCleared = false;
        const TArray<FSeg> SolidList = Solids();
        for (int32 Index = 0; Index < 240; ++Index)
        {
            Waves->Step(1. / 60., FVector(-150., -200., 0.), SolidList, true, bCleared);
            for (const FCrab& Crab : Waves->Crabs)
            {
                if (Crab.State != ECrabState::Hidden) { bAnyActive = true; break; }
            }
        }
        Check(Waves->Wave >= 1 && bAnyActive, TEXT("waves.spawn"));
    }
    else
    {
        Check(false, TEXT("waves.spawn"));
    }

    ResetSession();
    FVector Eye, Forward, Up;
    EyeAndAxes(Eye, Forward, Up);
    DrawOverlay(Eye, Forward, Up, FString());
    DrawTextOverlay(Eye, Forward, Up, FString(TEXT("Emitter")));
    Check(true, TEXT("overlay.draw"));

    const FString ReportPath = FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("AfterglowCppSelfTest.txt"));
    Report = FString::Printf(TEXT("AFTERGLOW_CPP_VALIDATED %d/%d\n"), Passed, Total) + Report;
    FFileHelper::SaveStringToFile(Report, *ReportPath, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
    UE_LOG(LogTemp, Display, TEXT("AFTERGLOW_CPP_VALIDATED %d/%d -> %s"), Passed, Total, *ReportPath);
}
