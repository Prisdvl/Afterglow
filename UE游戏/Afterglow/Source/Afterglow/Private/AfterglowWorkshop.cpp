// First-person workshop gameplay driver (C++ port of workshop_runtime.py).
#include "AfterglowWorkshop.h"
#include "AfterglowActorMap.inl"

#include "Blueprint/UserWidget.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Components/LightComponent.h"
#include "Components/AudioComponent.h"
#include "Fonts/SlateFontInfo.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Text/STextBlock.h"
#include "Components/StaticMeshComponent.h"
#include "Components/TextRenderComponent.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/SceneCapture2D.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Components/SceneCaptureComponent2D.h"
#include "Widgets/Images/SImage.h"
#include "Brushes/SlateImageBrush.h"
#include "Brushes/SlateDynamicImageBrush.h"
#include "Widgets/Notifications/SProgressBar.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Layout/SBox.h"
#include "Engine/Level.h"
#include "Engine/PointLight.h"
#include "Components/PointLightComponent.h"
#include "Engine/LevelStreamingDynamic.h"
#include "Brushes/SlateColorBrush.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/Pawn.h"
#include "Camera/PlayerCameraManager.h"
#include "TimerManager.h"
#include "GameFramework/PlayerController.h"
#include "HAL/PlatformFileManager.h"
#include "Kismet/GameplayStatics.h"
#include "Kismet/KismetMathLibrary.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Materials/MaterialInterface.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "NiagaraSystem.h"
#include "Sound/SoundBase.h"

namespace
{
    struct FCorridorHandoff
    {
        int32 Level = 0;
        TArray<FString> Weapons;
        FString Equipped;
        bool bWalkThrough = false;
        FMotion Motion;
        FVector2D RunDrive = FVector2D::ZeroVector;
        FVector StableFeet = FVector::ZeroVector;
        TArray<FSeg> PreviousRoomSolids;
        double Yaw = 0., Pitch = 0.;
    };
    FCorridorHandoff Handoff;
    TWeakObjectPtr<UWorld> AuditWorld;
    TWeakObjectPtr<APlayerController> AuditController;
    FString AuditWeapon;
    constexpr int32 RoomStride = 750;
    constexpr double CorridorStart = 333.;
    constexpr double CorridorEnd = 426.;
    constexpr double RoomHandoffX = 408.;
    const double SEGMENT_TIME = .18;
    const TCHAR* BandName(EPolarizerMode Mode)
    {
        return Mode == EPolarizerMode::Transmit ? TEXT("A") : TEXT("B");
    }

    TArray<int32> BenchSolution(int32 Lab, EPolarizerMode Mode)
    {
        const bool bA = Mode == EPolarizerMode::Transmit;
        if (Lab == 2) { return bA ? TArray<int32>{0,0,0,1} : TArray<int32>{0,0,1,0}; }
        return bA ? TArray<int32>{1,1,1,0,0,1} : TArray<int32>{0,0,0,0,0,0};
    }
    constexpr double RunAcceleration = 3.;
    constexpr double RunBraking = 6.;
    constexpr double CrouchHeight = 15.;
    constexpr double SlideBoost = 1.28;
    constexpr double SlideBuildTime = .13;
    constexpr double SlideFriction = 1.12;
    constexpr double SlideMinSpeed = .66;
    constexpr int32 PistolReserveMax = 144;
    constexpr int32 EnergyReserveMax = 96;
    const double OVERLAY_SCALE = 1.5 / 19.;
    const bool SHOW_WORKSHOP_TEXT = true;
    const double LOOK_STEPS[8] = { .035, .05, .065, .085, .11, .145, .19, .24 };
    const int32 DEFAULT_LOOK = 100;
    constexpr int32 LegacyLookPercents[] = { 41, 59, 76, 100, 129, 171, 224, 282 };

    double LookMultiplier(int32 Percent)
    {
        for (int32 Index = 1; Index < UE_ARRAY_COUNT(LegacyLookPercents); ++Index)
        {
            if (Percent >= LegacyLookPercents[Index - 1] && Percent <= LegacyLookPercents[Index])
            {
                const double Alpha = double(Percent - LegacyLookPercents[Index - 1]) /
                    (LegacyLookPercents[Index] - LegacyLookPercents[Index - 1]);
                return FMath::Lerp(LOOK_STEPS[Index - 1], LOOK_STEPS[Index], Alpha);
            }
        }
        return .085 * Percent / 100.;
    }

    const TCHAR* const FIXTURE_PREFIXES[] = {
        TEXT("DoorFrame"), TEXT("NorthSkirting"), TEXT("WestSkirting"), TEXT("SouthSkirting"), TEXT("ObservationFrame"),
        TEXT("ObservationGlass"), TEXT("ObservationSill"), TEXT("BenchApron"), TEXT("BenchPlaque"), TEXT("LogScreen"),
        TEXT("LogActivity"), TEXT("CabinetDrawer"), TEXT("DrawerInset"), TEXT("DrawerPull"), TEXT("BedrollBlanket"),
        TEXT("BedrollPillow"), TEXT("VialShelf"), TEXT("ShelfSample"), TEXT("PowerMeterFrame"), TEXT("BenchScope"),
        TEXT("ReceiverUnit"), TEXT("ReceiverLens"), TEXT("LabPlaque"), TEXT("StoragePlaque"), TEXT("FabLab"),
        TEXT("FabPlant"), TEXT("LivingSolid"), TEXT("LivingComputer"), TEXT("SciFiSolid"), TEXT("CR_Chair_Medium"),
        TEXT("Retro_laboratory_Medical_Bed") };

    const TCHAR* const LOG_MESSAGES[2] = {
        TEXT("00:18 / 艾达：主电源已经耗尽，备用电源还剩一束光。"),
        TEXT("00:24 / 艾达：晶体已转移至样本区，请将备用光路接向出口。") };

    const TCHAR* const SOUND_NAMES[6] = { TEXT("Latch"), TEXT("Mirror"), TEXT("Pulse"), TEXT("Bounce"), TEXT("Crystal"), TEXT("Door") };
    const TCHAR* const SAVE_SLOT = TEXT("AfterglowProgress");

    const TCHAR* const TV_LABELS[4] = { TEXT("CrabTV1"), TEXT("CrabTV2"), TEXT("CrabTV3"), TEXT("CrabTV4") };

    FString RewardDisplayName(const FString& Reward)
    {
        if (Reward == TEXT("M1911")) { return TEXT("M1911"); }
        if (Reward == TEXT("RayGun")) { return TEXT("能量枪"); }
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

    // "Socket" is index 0, "Socket1" is index 1, and so on. Returns -1 for malformed suffixes.
    int32 ParseTargetIndex(const FString& Name, const TCHAR* Prefix, int32 Default)
    {
        if (Name == Prefix) { return Default; }
        const int32 PrefixLength = FCString::Strlen(Prefix);
        if (!Name.StartsWith(Prefix) || Name.Len() <= PrefixLength) { return -1; }
        const FString Tail = Name.RightChop(PrefixLength);
        return Tail.IsNumeric() ? FCString::Atoi(*Tail) : -1;
    }
}

AAfterglowWorkshop::AAfterglowWorkshop()
{
    PrimaryActorTick.bCanEverTick = true;
    PrimaryActorTick.bStartWithTickEnabled = true;
    PrimaryActorTick.bTickEvenWhenPaused = true;
    PrimaryActorTick.TickGroup = TG_PrePhysics;
}

void AAfterglowWorkshop::EndPlay(const EEndPlayReason::Type Reason)
{
    CloseMenu();
    if (HudRoot.IsValid() && GEngine && GEngine->GameViewport)
    {
        GEngine->GameViewport->RemoveViewportWidgetContent(HudRoot.ToSharedRef());
        HudRoot.Reset();
        HudObjective.Reset();
        HudPrompt.Reset();
    }
    if (World)
    {
        UGameplayStatics::SetGamePaused(World, false);
    }
    Story.Reset();
    bInitialized = false;
    Super::EndPlay(Reason);
}

void AAfterglowWorkshop::BuildActorMap()
{
    Actors.Reset();
    TMap<FString, AActor*> ByName;
    ByName.Reserve(RoomLevel->Actors.Num());
    for (AActor* Actor : RoomLevel->Actors)
    {
        if (IsValid(Actor))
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

    bSelfTestMode = FParse::Param(FCommandLine::Get(), TEXT("AfterglowSelfTest"));
    if (!RoomLevel) { RoomLevel = World->PersistentLevel; }
    TSet<AActor*> ExistingActors;
    for (AActor* Actor : World->PersistentLevel->Actors) { ExistingActors.Add(Actor); }
    BuildActorMap();

    const FString MapName = UWorld::RemovePIEPrefix(World->GetOutermost()->GetName());
    const int32 MappedLevel = LevelFromMap(MapName);
    LevelNumber = StreamedLevelNumber > 0 ? StreamedLevelNumber : (MappedLevel > 0 ? MappedLevel : 1);
    Level = Afterglow::GetLevel(LevelNumber);
    if (LevelNumber > 1)
    {
        // The floor crate exists only in the tutorial. Subsequent maps can reuse its object names.
        for (auto It = Actors.CreateIterator(); It; ++It)
        {
            if (It.Key().StartsWith(TEXT("FloorBox"))) { It.RemoveCurrent(); }
        }
    }

    // Matrices copied from the first lab contain six mirror / two socket / two receiver slots.
    // Hide the slots this level does not use so they cannot render or become colliders.
    auto HideUnused = [this](const FString& Label)
    {
        if (AActor* Actor = GetActorByLabel(Label)) { Actor->SetActorHiddenInGame(true); }
    };
    for (int32 Index = Level.Mirrors.Num(); Index < 6; ++Index)
    {
        const FString Mirror = MirrorLabel(Index);
        HideUnused(Mirror);
        HideUnused(Mirror + TEXT("Base"));
        HideUnused(Mirror + TEXT("Stripe"));
        HideUnused(Mirror + TEXT("Number"));
    }
    for (int32 Index = Level.Sockets.Num(); Index < 2; ++Index)
    {
        HideUnused(SocketBaseLabel(Index));
        HideUnused(SocketRingLabel(Index));
        HideUnused(Index == 0 ? TEXT("SocketCenter") : FString::Printf(TEXT("Socket%dCenter"), Index));
        HideUnused(InstalledCrystalLabel(Index));
    }
    for (int32 Index = Level.Receivers.Num(); Index < 2; ++Index)
    {
        HideUnused(Index == 0 ? TEXT("ReceiverUnit") : FString::Printf(TEXT("ReceiverUnit%d"), Index));
        HideUnused(ReceiverLensLabel(Index));
    }
    for (int32 Index = Level.CrystalPickups.Num(); Index < 2; ++Index)
    {
        if (Index > 0) { HideUnused(LooseCrystalLabel(Index)); }
    }

    PC->ConsoleCommand(TEXT("r.SetNearClipPlane 1"));
    if (!bSelfTestMode && !StreamedLevelNumber)
    {
        if (USoundBase* Music = LoadAsset<USoundBase>(TEXT("/Game/WorkshopAudio/AfterglowNightSignal.AfterglowNightSignal")))
        {
            UGameplayStatics::SpawnSound2D(World, Music, .27f, 1.f, 0.f, nullptr, false, true);
        }
    }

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

    Sounds.Add(TEXT("ShieldBreak"), LoadAsset<USoundBase>(TEXT("/Game/PreviewAssets/ShieldBreak.ShieldBreak")));
    Sounds.Add(TEXT("Knockdown"), LoadAsset<USoundBase>(TEXT("/Game/PreviewAssets/Knockdown.Knockdown")));
    bNightWatch = Actors.Contains(TEXT("ShiftLog"));
    bExpandedRoom = Actors.Contains(TEXT("LivingFloorJoint390"));
    bLiving = bExpandedRoom || Actors.Contains(TEXT("LivingSolidFloor"));

    Fixtures.Reset();
    if (LevelNumber < NumLevels())
    {
        Fixtures.Emplace(TEXT("TransferDeck"), FVector(CorridorStart, 5., -10.), FVector(CorridorEnd, 115., 0.));
        Fixtures.Emplace(TEXT("TransferSouthWall"), FVector(CorridorStart, 5., 0.), FVector(CorridorEnd, 11., 118.));
        Fixtures.Emplace(TEXT("TransferNorthWall"), FVector(CorridorStart, 109., 0.), FVector(CorridorEnd, 115., 118.));
        Fixtures.Emplace(TEXT("TransferCeiling"), FVector(CorridorStart, 5., 117.5), FVector(CorridorEnd, 115., 122.5));
    }
    if (LevelNumber > 1)
    {
        Fixtures.Emplace(TEXT("AirlockContinuousDeck"), FVector(-405., 20., -7.), FVector(-282., 100., 0.));
        Fixtures.Emplace(TEXT("AirlockSouthRail"), FVector(-405., 15., 0.), FVector(-335., 20., 110.));
        Fixtures.Emplace(TEXT("AirlockNorthRail"), FVector(-405., 100., 0.), FVector(-335., 105., 110.));
    }
    // Cooked maps retain gameplay tags even when editor labels are stripped.
    for (TActorIterator<AStaticMeshActor> It(World); It; ++It)
    {
        if (It->GetLevel() == RoomLevel && It->ActorHasTag(TEXT("CampaignSolid")) && !It->IsHidden())
        {
            Fixtures.Add(FixtureBounds(*It, It->GetName()));
        }
    }
    for (const TPair<FString, AActor*>& Pair : Actors)
    {
        const FString& Label = Pair.Key;
        AActor* Actor = Pair.Value;
        if (!Actor || Actor->IsHidden()) { continue; }
        if (LevelNumber > 1 && Label == TEXT("WestSkirting")) { continue; }
        if (Label.StartsWith(TEXT("ReceiverUnit")) && ParseTargetIndex(Label, TEXT("ReceiverUnit"), 0) >= Level.Receivers.Num()) { continue; }
        if (Label.StartsWith(TEXT("ReceiverLens")) && ParseTargetIndex(Label, TEXT("ReceiverLens"), 0) >= Level.Receivers.Num()) { continue; }
        if (!StartsWithAny(Label, FIXTURE_PREFIXES, UE_ARRAY_COUNT(FIXTURE_PREFIXES))) { continue; }
        if (Actor->ActorHasTag(FName(RETIRED_DRESSING_TAG))) { continue; }
        FString Group = Label;
        if (Label.StartsWith(TEXT("LogScreen")) || Label.StartsWith(TEXT("LogActivity"))) { Group = TEXT("ShiftLog"); }
        const FSeg Bounds = FixtureBounds(Actor, Group);
        if (Label.StartsWith(TEXT("FabPlant")))
        {
            const FVector Center = (Bounds.Lo + Bounds.Hi) * .5;
            const FVector Half = (Bounds.Hi - Bounds.Lo) * .5;
            Fixtures.Add(FSeg(Group, FVector(Center.X - Half.X * .47, Center.Y - Half.Y * .47, Bounds.Lo.Z),
                              FVector(Center.X + Half.X * .47, Center.Y + Half.Y * .47, Bounds.Lo.Z + Half.Z * .85)));
        }
        else { Fixtures.Add(Bounds); }
    }
    if (bExpandedRoom)
    {
        for (const TCHAR* Label : EXPANDED_SHELL)
        {
            if (LevelNumber > 1 && FString(Label) == TEXT("WestWall")) { continue; }
            if (AActor* Actor = GetActorByLabel(Label))
            {
                Fixtures.Add(FixtureBounds(Actor, Label));
            }
        }
    }
    for (const TCHAR* Label : TV_LABELS)
    {
        if (AActor* Actor = GetActorByLabel(Label); Actor && !Actor->IsHidden())
        {
            Fixtures.Add(FixtureBounds(Actor, Label));
        }
    }
    if (AActor* Desk = GetActorByLabel(TEXT("CrabTVDesk")); Desk && !Desk->IsHidden())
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
    for (int32 Index = 0; Index < Level.Sockets.Num(); ++Index)
    {
        const FString Group = Index == 0 ? TEXT("Socket") : FString::Printf(TEXT("Socket%d"), Index);
        const FString BaseLabel = SocketBaseLabel(Index);
        const FString RingLabel = SocketRingLabel(Index);
        AddGroup(Group, { *BaseLabel, *RingLabel });
    }
    for (int32 Index = 0; Index < Level.Mirrors.Num(); ++Index)
    {
        const FString Group = MirrorLabel(Index);
        const FString BaseLabel = Group + TEXT("Base");
        const FString StripeLabel = Group + TEXT("Stripe");
        AddGroup(Group, { *Group, *BaseLabel, *StripeLabel });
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
    LoadProgress();
    LookIndex = SaveData ? (SaveData->LookPercent > 0 ? FMath::Clamp(SaveData->LookPercent, 10, 300) :
        LegacyLookPercents[FMath::Clamp(SaveData->LookIndex, 0, 7)]) : DEFAULT_LOOK;

    LotteryPtr.Reset();
    if (LevelNumber > 1 || Actors.Contains(TEXT("LotteryInteriorLight")))
    {
        LotteryPtr = MakeUnique<FLottery>(this);
    }
    bHasLotteryCasing = false;
    if (LotteryPtr.IsValid() && LotteryPtr->Casing)
    {
        bHasLotteryCasing = true;
        LotteryCasingSeg = FixtureBounds(LotteryPtr->Casing, TEXT("SampleBox"));
    }
    bHasPump = LevelNumber == 1 && Actors.Contains(TEXT("DoorBenchPumpBase"));
    PumpPair = TPair<FVector, FVector>(PUMP_CENTER, PUMP_LANDING);
    Waves = FCrabWaves::FromScene(this, Actors, bHasPump, Level.CrabSpawnPorts);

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
    if (MappedLevel > 0)
    {
        Story = MakeUnique<FMonologue>();
        if (!Story.IsValid())
        {
            UE_LOG(LogTemp, Warning, TEXT("Afterglow: monologue unavailable"));
        }
    }

    CameraActor = GetActorByLabel(TEXT("WorkshopCamera"));
    CameraComp = CameraActor ? CameraActor->FindComponentByClass<UCameraComponent>() : nullptr;
    if (CameraComp) { BaseFov = CameraComp->FieldOfView; }
    if (CameraComp)
    {
        CameraComp->PostProcessSettings.bOverride_AutoExposureBias = true;
        CameraComp->PostProcessSettings.AutoExposureBias = LevelNumber == 2 ? -.4f : -.7f;
        CameraComp->PostProcessSettings.bOverride_BloomIntensity = true;
        CameraComp->PostProcessSettings.BloomIntensity = .14f;
        CameraComp->PostProcessBlendWeight = 1.f;
    }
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
    if (GEngine && GEngine->GameViewport)
    {
        const FString FontPath = FPaths::ProjectContentDir() / TEXT("UI/Fonts/DroidSansFallback.ttf");
        const FSlateFontInfo SmallFont(FontPath, 15);
        const FLinearColor Teal(.31f, .81f, 1.f);
        const FString Ui = FPaths::ProjectContentDir() / TEXT("UI/Story");
        HudWeaponPlate = MakeShared<FSlateDynamicImageBrush>(FName(*(Ui / TEXT("WeaponPlate.png"))), FVector2D(360., 110.));
        HudPistolIcon = MakeShared<FSlateDynamicImageBrush>(FName(*(Ui / TEXT("WeaponIcon.png"))), FVector2D(118., 46.));
        HudOpsPlate = MakeShared<FSlateDynamicImageBrush>(FName(*(Ui / TEXT("OperationsPlate.png"))), FVector2D(296., 118.));
        static const FSlateColorBrush HudPanel(FLinearColor(.015f, .041f, .061f, .91f));
        HudRoot = SNew(SOverlay).Visibility(EVisibility::HitTestInvisible)
            + SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Top).Padding(0.f, 22.f)
            [
                SNew(SBorder).BorderImage(&HudPanel).Padding(FMargin(20.f, 6.f))
                [
                    SAssignNew(HudCompass, STextBlock).Font(SmallFont).ColorAndOpacity(Teal)
                ]
            ]
            + SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center)
            [
                SAssignNew(DefeatBanner, SBorder).BorderImage(HudOpsPlate.Get()).Padding(FMargin(60.f, 28.f))
                .Visibility(EVisibility::Collapsed)
                [
                    SNew(SVerticalBox)
                    + SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)
                    [ SNew(STextBlock).Text(FText::FromString(TEXT("机体损毁"))).Font(FSlateFontInfo(FontPath, 36))
                      .ColorAndOpacity(FLinearColor(1.f, .38f, .14f)) ]
                    + SVerticalBox::Slot().AutoHeight().Padding(0.f, 14.f)
                    [ SNew(STextBlock).Text(FText::FromString(TEXT("按 Esc 打开菜单，选择「重玩关卡」"))).Font(SmallFont) ]
                ]
            ]
            + SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Top).Padding(28.f, 24.f)
            [
                SNew(SBorder).BorderImage(HudOpsPlate.Get()).Padding(FMargin(31.f, 13.f, 56.f, 17.f))
                [
                    SNew(SVerticalBox)
                    + SVerticalBox::Slot().AutoHeight()
                    [
                        SNew(STextBlock).Text(FText::FromString(Level.HudTitle + TEXT("  /  ") + Level.Name)).Font(FSlateFontInfo(FontPath, 23))
                        .ColorAndOpacity(Teal)
                    ]
                    + SVerticalBox::Slot().AutoHeight().Padding(0.f, 5.f, 0.f, 0.f)
                    [
                        SAssignNew(HudObjective, STextBlock).Font(SmallFont).WrapTextAt(290.f)
                    ]
                    + SVerticalBox::Slot().AutoHeight().Padding(0.f, 7.f, 0.f, 0.f)
                    [
                        SAssignNew(HudZoneData, STextBlock).Font(SmallFont)
                        .ColorAndOpacity(FLinearColor(1.f, .78f, .34f))
                    ]
                    + SVerticalBox::Slot().AutoHeight().Padding(0.f, 5.f, 0.f, 0.f)
                    [
                        SAssignNew(HudOptics, STextBlock).Font(SmallFont).ColorAndOpacity(Teal)
                    ]
                ]
            ]
            + SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Top).Padding(0.f, 110.f, 0.f, 0.f)
            [
                SNew(SBox).WidthOverride(380.f).HeightOverride(8.f)
                [
                    SAssignNew(HudBoss, SProgressBar).FillColorAndOpacity(FLinearColor(.95f, .27f, .25f))
                ]
            ]
            + SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Bottom).Padding(28.f, 0.f, 0.f, 28.f)
            [
                SNew(SBorder).BorderImage(HudOpsPlate.Get()).Padding(FMargin(30.f, 14.f, 35.f, 16.f))
                [
                    SNew(SBox).WidthOverride(222.f)
                    [
                        SNew(SVerticalBox)
                        + SVerticalBox::Slot().AutoHeight()
                        [ SNew(STextBlock).Text(FText::FromString(TEXT("HP   /   机体完整度"))).Font(SmallFont) ]
                        + SVerticalBox::Slot().AutoHeight().Padding(0.f, 3.f, 0.f, 8.f)
                        [ SAssignNew(HudHealth, SProgressBar).FillColorAndOpacity(Teal) ]
                        + SVerticalBox::Slot().AutoHeight()
                        [ SNew(STextBlock).Text(FText::FromString(TEXT("SHD   /   护甲   [4]"))).Font(SmallFont) ]
                        + SVerticalBox::Slot().AutoHeight().Padding(0.f, 3.f, 0.f, 2.f)
                        [ SAssignNew(HudShield, SProgressBar).FillColorAndOpacity(FLinearColor(.32f, .59f, 1.f)) ]
                        + SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 7.f)
                        [ SAssignNew(HudBattery, SProgressBar).FillColorAndOpacity(Teal) ]
                    ]
                ]
            ]
            + SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Bottom).Padding(28.f, 0.f, 0.f, 180.f)
            [
                SNew(SBorder).BorderImage(HudOpsPlate.Get()).Padding(FMargin(27.f, 10.f, 27.f, 13.f))
                [
                    SNew(SHorizontalBox)
                    + SHorizontalBox::Slot().AutoWidth().Padding(0.f, 0.f, 14.f, 0.f)
                    [
                        SNew(SBox).WidthOverride(106.f)
                        [
                            SNew(SVerticalBox)
                            + SVerticalBox::Slot().AutoHeight()
                            [ SNew(STextBlock).Text(FText::FromString(TEXT("Q  钩爪"))).Font(SmallFont) ]
                            + SVerticalBox::Slot().AutoHeight().Padding(0.f, 5.f, 0.f, 0.f)
                            [ SAssignNew(HudTactical, SProgressBar).FillColorAndOpacity(Teal) ]
                        ]
                    ]
                    + SHorizontalBox::Slot().AutoWidth()
                    [
                        SNew(SBox).WidthOverride(114.f)
                        [
                            SNew(SVerticalBox)
                            + SVerticalBox::Slot().AutoHeight()
                            [ SNew(STextBlock).Text(FText::FromString(TEXT("Ctrl  滑铲"))).Font(SmallFont) ]
                            + SVerticalBox::Slot().AutoHeight().Padding(0.f, 5.f, 0.f, 0.f)
                            [ SAssignNew(HudGroundSpeed, SProgressBar).FillColorAndOpacity(Teal) ]
                        ]
                    ]
                ]
            ]
            + SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center).Padding(0.f, 58.f, 0.f, 0.f)
            [
                SAssignNew(HudCombat, STextBlock).Font(SmallFont).ColorAndOpacity(FLinearColor(1.f, .63f, .38f))
            ]
            + SOverlay::Slot().HAlign(HAlign_Right).VAlign(VAlign_Bottom).Padding(0.f, 0.f, 28.f, 28.f)
            [
                SNew(SBox).WidthOverride(360.f).HeightOverride(110.f)
                [
                    SNew(SOverlay)
                    + SOverlay::Slot() [ SNew(SImage).Image(HudWeaponPlate.Get()) ]
                    + SOverlay::Slot().Padding(26.f, 4.f, 21.f, 9.f)
                    [
                        SNew(SVerticalBox)
                        + SVerticalBox::Slot().AutoHeight().Padding(15.f, 5.f, 18.f, 0.f)
                        [
                            SNew(SHorizontalBox)
                            + SHorizontalBox::Slot().AutoWidth().Padding(0.f, 0.f, 15.f, 0.f)
                            [ SNew(SImage).Image(HudPistolIcon.Get()) ]
                            + SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
                            [ SAssignNew(HudAmmoLarge, STextBlock).Font(FSlateFontInfo(FontPath, 27)).Justification(ETextJustify::Right) ]
                        ]
                        + SVerticalBox::Slot().AutoHeight().Padding(23.f, 3.f, 10.f, 0.f)
                        [ SAssignNew(HudReadout, STextBlock).Font(SmallFont).ColorAndOpacity(FLinearColor(.91f,.97f,.83f)) ]
                    ]
                ]
            ]
            + SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Bottom).Padding(0.f, 0.f, 0.f, 94.f)
            [
                SNew(SVerticalBox)
                + SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, 0.f, 0.f, 14.f)
                [
                    SAssignNew(HudSubtitlePanel, SBorder).BorderImage(&HudPanel).Padding(FMargin(18.f, 9.f))
                    [
                        SAssignNew(HudSubtitle, STextBlock).Font(FSlateFontInfo(FontPath, 18))
                        .WrapTextAt(510.f).Justification(ETextJustify::Center)
                        .ColorAndOpacity(FLinearColor(.83f, .93f, .99f))
                    ]
                ]
                + SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, 0.f, 0.f, 6.f)
                [
                    SAssignNew(HudActionCard, SBorder).BorderImage(HudOpsPlate.Get()).Padding(FMargin(22.f, 9.f, 29.f, 9.f))
                    [
                        SNew(SHorizontalBox)
                        + SHorizontalBox::Slot().AutoWidth().Padding(0.f, 0.f, 13.f, 0.f)
                        [ SNew(STextBlock).Text(FText::FromString(TEXT("交互"))).Font(SmallFont).ColorAndOpacity(FLinearColor(.68f, .96f, .32f)) ]
                        + SHorizontalBox::Slot().AutoWidth()
                        [ SAssignNew(HudActionText, STextBlock).Font(SmallFont).ColorAndOpacity(FLinearColor(.94f, .99f, .88f)) ]
                    ]
                ]
                + SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)
                [
                    SNew(SBorder).BorderImage(&HudPanel).Padding(FMargin(16.f, 8.f))
                    [
                        SAssignNew(HudPrompt, STextBlock).Font(FSlateFontInfo(FontPath, 15))
                        .WrapTextAt(510.f).Justification(ETextJustify::Center)
                        .ColorAndOpacity(FLinearColor(.95f, .87f, .68f))
                    ]
                ]
            ];
        HudSubtitlePanel->SetVisibility(EVisibility::Collapsed);
        HudBoss->SetVisibility(EVisibility::Collapsed);
        GEngine->GameViewport->AddViewportWidgetContent(HudRoot.ToSharedRef(), 20);
        for (const TCHAR* Label : { TEXT("WorkshopHUD"), TEXT("WorkshopPrompt"), TEXT("WorkshopHUDPlate"), TEXT("WorkshopPromptPlate") })
        {
            if (AActor* Actor = GetActorByLabel(Label)) { Actor->SetActorHiddenInGame(true); }
        }
    }
    if (!FParse::Param(FCommandLine::Get(), TEXT("nullrhi")))
    {
        if (UStaticMesh* Pilot = LoadAsset<UStaticMesh>(TEXT("/Game/PreviewAssets/PilotSix.PilotSix")))
        {
            if (auto* Body = World->SpawnActor<AStaticMeshActor>())
            {
                auto* Mesh = Body->GetStaticMeshComponent();
                Mesh->SetMobility(EComponentMobility::Movable);
                Mesh->SetStaticMesh(Pilot);
                Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
                Body->SetActorScale3D(FVector(24. / FMath::Max(1., Pilot->GetBounds().BoxExtent.Z * 2.)));
                MirrorBody = Body;
            }
        }
    }
    BuildStoryProps();
    FCorridorHandoff Arrival;
    if (Handoff.Level == LevelNumber)
    {
        Arrival = MoveTemp(Handoff);
        Handoff = {};
        CarriedWeapons = MoveTemp(Arrival.Weapons);
        ArrivalWeapon = MoveTemp(Arrival.Equipped);
        Fixtures.Append(MoveTemp(Arrival.PreviousRoomSolids));
        bArrivedByCorridor = true;
    }
    ResetSession();
    if (Arrival.Level == LevelNumber && Arrival.bWalkThrough)
    {
        Motion = Arrival.Motion;
        RunDrive = Arrival.RunDrive;
        Yaw = Arrival.Yaw;
        Pitch = Arrival.Pitch;
        LastStableFeet = Arrival.StableFeet;
        FVector Eye, Forward, Up;
        EyeAndAxes(Eye, Forward, Up);
        DrawOverlay(Eye, Forward, Up, FString());
    }
    else { LastStableFeet = Motion.Position; }
    for (AActor* Actor : World->PersistentLevel->Actors)
    {
        if (IsValid(Actor) && Actor != this && !ExistingActors.Contains(Actor))
        {
            RuntimeRoomActors.Add(Actor);
        }
    }
    if (Arrival.bWalkThrough && !bSelfTestMode)
    {
        FTimerHandle StreamDelay;
        World->GetTimerManager().SetTimer(StreamDelay, this, &AAfterglowWorkshop::PreloadAdjacentRoom, .65f, false);
    }
    else if (!bSelfTestMode || FParse::Param(FCommandLine::Get(), TEXT("AfterglowTravelTest"))) { PreloadAdjacentRoom(); }

    if (FParse::Param(FCommandLine::Get(), TEXT("AfterglowTravelTest")))
    {
        bTravelAudit = true;
        bSelfTestMode = true;
        bEliteStarted = true;
        FString Log;
        const FString ReportPath = FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("AfterglowTravelTest.txt"));
        if (LevelNumber == 1)
        {
            AuditWorld = World;
            AuditController = PC;
            Log = TEXT("campaign travel replay (positioned interaction probes, player movement through doors)\n");
            if (FParse::Param(FCommandLine::Get(), TEXT("AfterglowDoorOnly")))
            {
                CarriedWeapons = { TEXT("RayGun") };
                LotteryPtr->Equip(TEXT("RayGun"));
                bUnlocked = true;
            }
            else
            {
                auto PressEAt = [this, &Log](const FVector& Feet, const FVector& At, const FString& Expected)
                {
                    Motion = FMotion();
                    Motion.Position = Feet;
                    const FVector Eye = Feet + FVector(0.,0.,EYE_HEIGHT);
                    const FVector Direction = (At-Eye).GetSafeNormal();
                    Yaw = Direction.Rotation().Yaw;
                    Pitch = Direction.Rotation().Pitch;
                    const FString Actual = Target(Eye, Direction, Solids());
                    Log += FString::Printf(TEXT("%s E aims %s (got %s)\n"), Actual == Expected ? TEXT("PASS") : TEXT("FAIL"), *Expected, *Actual);
                    StepTick(.016, {}, {}, FVector2D::ZeroVector);
                    StepTick(.016, TSet<FKey>{EKeys::E}, {}, FVector2D::ZeroVector);
                    StepTick(.016, {}, {}, FVector2D::ZeroVector);
                };
                const FVector ShelfFeet(-58., 158., 160.);
                const FVector BoxAnchor(-58., 190., 179.);
                const FVector Offer(-58., 186., 191.);
                for (int32 Draw = 0; Draw < 2; ++Draw)
                {
                    PressEAt(ShelfFeet, BoxAnchor, TEXT("SampleBox"));
                    for (int32 Frame = 0; Frame < 31; ++Frame) { StepTick(.08, {}, {}, FVector2D::ZeroVector); }
                    PressEAt(ShelfFeet, Offer, TEXT("LotteryOffer"));
                    for (int32 Frame = 0; Frame < 21; ++Frame) { StepTick(.08, {}, {}, FVector2D::ZeroVector); }
                }
                PressEAt(FVector(20., 51., 92.), BenchPoint(Level.Sockets[0]), TEXT("Socket"));
                const int32 Wanted[] = {0,0,1,1};
                for (int32 Index = 0; Index < 4; ++Index)
                {
                    if (Orientation[Index] == Wanted[Index]) { continue; }
                    const FVector Aim = BenchPoint(Level.Mirrors[Index]);
                    PressEAt(FVector(Aim.X, Aim.Y-25., 92.), Aim, MirrorLabel(Index));
                }
                PressEAt(FVector(-115., -70., 92.), BenchPoint(Level.Source), TEXT("Emitter"));
                for (int32 Frame = 0; Frame < 47; ++Frame) { StepTick(.08, {}, {}, FVector2D::ZeroVector); }
                Log += bUnlocked ? TEXT("PASS door opened by the actual beam\n") : TEXT("FAIL door did not open from ordinary interactions\n");
            }
            AuditWeapon = LotteryPtr.IsValid() ? LotteryPtr->Equipped : FString();
        }
        else
        {
            AuditEntry = Motion.Position;
            bAuditWalkingArrival = true;
            SetGameInput(true);
            return;
        }
        FFileHelper::SaveStringToFile(Log, *ReportPath, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
        if (!bUnlocked) { FPlatformMisc::RequestExit(false); return; }
        const double Lane = FParse::Param(FCommandLine::Get(), TEXT("AfterglowLaneLeft")) ? -18. :
            FParse::Param(FCommandLine::Get(), TEXT("AfterglowLaneRight")) ? 18. : 0.;
        Motion = FMotion();
        Motion.Position = FVector(287., 60. + Lane, 0.);
        Pitch = 0.;
        Yaw = 0.;
        SetGameInput(true);
        return;
    }

#if !UE_BUILD_SHIPPING
    if (Level.bFinalLevel && FParse::Param(FCommandLine::Get(), TEXT("AfterglowIntroCapture")))
    {
        Motion.Position = FVector(237., 126., 0.);
        Yaw = -67.;
        Pitch = 3.;
        SetGameInput(true);
        bCaptureBossIntro = true;
        BeginFinalEncounter();
        return;
    }
#endif

    if (FParse::Param(FCommandLine::Get(), TEXT("AfterglowShowcase")) && GEngine && GEngine->GameViewport && !bSelfTestMode)
    {
        // Repeatable shipping viewport capture for the handbook. Never writes progression.
        bEliteStarted = true;
        Motion.Position = LevelNumber == 1 ? FVector(-166., -196., 24.) :
            LevelNumber == 2 ? FVector(-246., -372., 26.) : FVector(254., -309., 24.);
        Yaw = LevelNumber == 1 ? 47. : LevelNumber == 2 ? 21. : 112.;
        Pitch = LevelNumber == 1 ? 13. : LevelNumber == 2 ? 4. : 6.;
        if (FParse::Param(FCommandLine::Get(), TEXT("AfterglowScreenPreview")) && LevelNumber == 1)
        {
            Motion.Position = FVector(122.,-264.,0.);
            Yaw = 0.;
            Pitch = 26.;
            if (Waves)
            {
                Waves->Queue();
                bool bClear = false;
                const TArray<FSeg> Geometry = Solids();
                for (int32 Frame=0; Frame<180; ++Frame)
                {
                    Waves->Step(.016, Motion.Position, Geometry, true, bClear);
                    if (Waves->Crabs.ContainsByPredicate([](const FCrab& C){return C.State == ECrabState::Launch;})) { break; }
                }
                for (int32 Frame=0; Frame<10; ++Frame) { Waves->Step(.016, Motion.Position, Geometry, true, bClear); }
            }
        }
        else if (Waves && LevelNumber == 2 && FParse::Param(FCommandLine::Get(), TEXT("AfterglowRoundsPreview")))
        {
            Motion.Position = FVector(-82.,-337.,0.);
            Yaw = 0.; Pitch = -3.;
            Waves->StartElites({FVector(65.,-337.,0.)}, 1);
            bool bClear = false;
            const TArray<FSeg> Geometry = Solids();
            for (int32 Frame=0; Frame<115; ++Frame)
            {
                Waves->Step(.02, Motion.Position, Geometry, true, bClear);
                if (Waves->Rounds.Num() == 3) { break; }
            }
            UpdateEncounter(.016, Geometry);
        }
        else if (FParse::Param(FCommandLine::Get(), TEXT("AfterglowFeetPreview")))
        {
            Motion.Position = FVector(-220.,-250.,0.);
            Pitch = -78.;
            Yaw = 0.;
        }
        else if (FParse::Param(FCommandLine::Get(), TEXT("AfterglowMirrorPreview")) && Level.bFinalLevel && ReflectionPanel)
        {
            ReflectionPanel->SetActorHiddenInGame(false);
            Motion.Position = FVector(270., 21., 0.);
            Yaw = 0.;
            Pitch = -9.;
        }
        else if (Level.bFinalLevel && FParse::Param(FCommandLine::Get(), TEXT("AfterglowEntrancePreview")))
        {
            Motion.Position = FVector(-380., 60., 0.);
            Yaw = 0.;
            Pitch = 24.;
        }
        else if (Level.SplitterSlope && FParse::Param(FCommandLine::Get(), TEXT("AfterglowBenchPreview")))
        {
            Motion.Position = FVector(-120., 22., 218.);
            if (CameraComp) { CameraComp->SetFieldOfView(103.f); }
            Yaw = 0.;
            Pitch = -55.;
            const EPolarizerMode ViewMode = FParse::Param(FCommandLine::Get(), TEXT("AfterglowBenchA"))
                ? EPolarizerMode::Transmit : EPolarizerMode::Divert;
            Orientation = BenchSolution(LevelNumber, ViewMode);
            for (int32 I = 0; I < Orientation.Num(); ++I) { UpdateMirror(I); }
            for (int32 I = 0; I < CrystalInstalled.Num(); ++I)
            {
                CrystalInstalled[I] = true;
                if (AActor* Crystal = GetActorByLabel(InstalledCrystalLabel(I))) { Crystal->SetActorHiddenInGame(false); }
            }
            bInstalled = bEmitterActive = true;
            SetPolarizerMode(ViewMode);
            RefreshBeam();
            ShowBeam(4.);
        }
        else if (Level.bFinalLevel && Waves &&
            (FParse::Param(FCommandLine::Get(), TEXT("AfterglowBeamPreview")) ||
             FParse::Param(FCommandLine::Get(), TEXT("AfterglowWavePreview"))))
        {
            const bool bBeam = FParse::Param(FCommandLine::Get(), TEXT("AfterglowBeamPreview"));
            Motion.Position = FVector(213., -271., 45.);
            const FVector BossFeet(196., -171., 0.);
            const FRotator View = (BossFeet + FVector(0., 0., 16.) - (Motion.Position + FVector(0., 0., EYE_HEIGHT))).Rotation();
            Yaw = View.Yaw;
            Pitch = View.Pitch;
            Waves->StartBoss(BossFeet);
            Waves->Crabs[0].Pose();
            Waves->BossAttack = bBeam ? FCrabWaves::EBossAttack::Beam : FCrabWaves::EBossAttack::Shockwave;
            bool bCleared = false;
            const TArray<FSeg> Geometry = Solids();
            Waves->Step(FCrabWaves::SpecialFire + (bBeam ? .06 : .44), FVector(232., -322., 0.), Geometry, false, bCleared);
            UpdateEncounter(.016, Geometry);
        }
        else if (LotteryPtr && LotteryPtr->IsHeld(TEXT("M1911"))) { LotteryPtr->Equip(TEXT("M1911")); }
        SetGameInput(true);
        bGameActive = false;
        FVector Eye, Forward, Up;
        EyeAndAxes(Eye, Forward, Up);
        DrawOverlay(Eye, Forward, Up, FString());
        if (FParse::Param(FCommandLine::Get(), TEXT("AfterglowPausePreview")))
        {
            ShowPauseMenu();
            UGameplayStatics::SetGamePaused(World, false);
        }
        if (FParse::Param(FCommandLine::Get(), TEXT("AfterglowTitlePreview")))
        {
            ShowMainMenu();
            UGameplayStatics::SetGamePaused(World,false);
        }
        FTimerHandle CaptureTimer;
        World->GetTimerManager().SetTimer(CaptureTimer, FTimerDelegate::CreateWeakLambda(this, [this]()
        {
            const FString Path = FPaths::Combine(FPaths::ProjectSavedDir(), FString::Printf(TEXT("AfterglowLevel%d.png"), LevelNumber));
            FScreenshotRequest::RequestScreenshot(Path, true, false);
            FTimerHandle ExitTimer;
            World->GetTimerManager().SetTimer(ExitTimer, FTimerDelegate::CreateWeakLambda(this, []()
            {
                FPlatformMisc::RequestExit(false);
            }), 2.f, false);
        }), 2.5f, false);
        return;
    }

    bool bShowMenu = false;
    int32 FlowLevel = 1;
    const bool bHasFlow = ConsumeFlow(bShowMenu, FlowLevel);
    if (!bSelfTestMode)
    {
        if (bShowMenu || !bHasFlow)
        {
            ShowMainMenu();
        }
        else
        {
            if (!Arrival.bWalkThrough) { RecordLevelStarted(LevelNumber); }
            SetGameInput(true);
            FVector Eye, Forward, Up;
            EyeAndAxes(Eye, Forward, Up);
            DrawOverlay(Eye, Forward, Up, FString());
            if (PC->PlayerCameraManager && !Arrival.bWalkThrough)
            {
                PC->PlayerCameraManager->StartCameraFade(1.f, 0.f, .65f, FLinearColor::Black);
            }
        }
    }
    UE_LOG(LogTemp, Display, TEXT("AFTERGLOW_CPP_READY level=%d actors=%d fixtures=%d segments=%d cable=%d"), LevelNumber, Actors.Num(), Fixtures.Num(), Segments.Num(), Cable.Num());
}

void AAfterglowWorkshop::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    if (!bInitialized || !PC) { return; }
    if (PendingMenuAction)
    {
        TFunction<void()> Action = MoveTemp(PendingMenuAction);
        PendingMenuAction.Reset();
        Action();
        return;
    }
    FAfterglowInputState In;
    if (bTravelAudit)
    {
        In.Down.Add(EKeys::W);
        if (!bAuditWalkingArrival && Motion.Position.X >= 348. && Motion.Position.X < RoomHandoffX)
        {
            if (FParse::Param(FCommandLine::Get(), TEXT("AfterglowDoorJump"))) { In.Down.Add(EKeys::SpaceBar); }
            }
        GameTick(DeltaSeconds, In);
        if (bAuditWalkingArrival)
        {
            AuditWalkElapsed += FMath::Min(double(DeltaSeconds), .08);
            if ((Motion.Position.X >= -273. && Motion.Grounded) || AuditWalkElapsed > 3.)
            {
                FString Report;
                const FString AuditPath = FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("AfterglowTravelTest.txt"));
                FFileHelper::LoadFileToString(Report, *AuditPath);
                const bool bSafe = AuditWorld.Get() == World && AuditController.Get() == PC &&
                    FMath::IsNearlyEqual(AuditEntry.X, RoomHandoffX - RoomStride, 4.) && FMath::Abs(AuditEntry.Y - 60.) <= 20. && Motion.Position.X >= -273. &&
                    FMath::IsNearlyZero(Motion.Position.Z, .2) && Motion.Grounded &&
                    !AuditWeapon.IsEmpty() && CarriedWeapons.Contains(AuditWeapon) && LotteryPtr && LotteryPtr->Equipped == AuditWeapon;
                Report += FString::Printf(TEXT("%s level %d walked into room with stable floor, same world, controller and weapon (X %.1f, Z %.1f)\n"),
                    bSafe ? TEXT("PASS") : TEXT("FAIL"), LevelNumber, Motion.Position.X, Motion.Position.Z);
                FFileHelper::SaveStringToFile(Report, *AuditPath, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
                bAuditWalkingArrival = false;
                if (!bSafe || Level.bFinalLevel) { FPlatformMisc::RequestExit(false); return; }
                bUnlocked = true;
                DoorLift = 126.;
                UpdateDoor();
                Motion.Position = FVector(287., 60., 0.);
            }
        }
        return;
    }
    const FKey TrackedKeys[] = {
        EKeys::W, EKeys::A, EKeys::S, EKeys::D, EKeys::E, EKeys::Q, EKeys::R, EKeys::H, EKeys::SpaceBar,
        EKeys::LeftBracket, EKeys::RightBracket, EKeys::LeftMouseButton, EKeys::Escape,
        EKeys::LeftControl, EKeys::One, EKeys::Two, EKeys::Three, EKeys::Four, EKeys::T };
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
#if !UE_BUILD_SHIPPING
    if (bCaptureBossIntro)
    {
        if (BossIntroTime <= 0.) { IntroCaptureTail -= DeltaSeconds; }
        if (IntroCaptureTail <= 0.) { FPlatformMisc::RequestExit(false); return; }
        const FString Name = FString::Printf(TEXT("BossIntro_%04d.png"), IntroCaptureFrame++);
        FScreenshotRequest::RequestScreenshot(FPaths::Combine(FPaths::ProjectSavedDir(), Name), false, false);
    }
#endif
}

void AAfterglowWorkshop::GameTick(float DeltaSeconds, const FAfterglowInputState& In)
{
    if (!bInitialized || bMenuOpen || !bGameActive) { return; }
    StepTick(DeltaSeconds, In.Down, In.Pressed, In.Mouse);
}

void AAfterglowWorkshop::StepTick(double InDt, const TSet<FKey>& Held, const TSet<FKey>& PressedInput, FVector2D MouseDelta)
{
    if (!bInitialized || !World || !PC || bMenuOpen) { return; }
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

    if (BossIntroTime > 0.)
    {
        UpdateBossIntro(dt, IsNew(EKeys::SpaceBar) || IsNew(EKeys::Escape));
        return;
    }

    if (!bSelfTestMode && IsNew(EKeys::Escape) && !bWon)
    {
        ShowPauseMenu();
        return;
    }

    bool bShot = false;
    bool bWavesAdvanced = false;
    TArray<FSeg> SolidsNow;

    if (bHasWeaponFx)
    {
        WeaponFx.Update(dt);
    }

    if (!bWon && Health > 0)
    {
        LevelTime += dt;
        if (LevelNumber == 3) { UpdateZoneLights(LevelTime); }
        BossEntryGrace = FMath::Max(0., BossEntryGrace - dt);
        const int32 LookChange = (IsNew(EKeys::RightBracket) ? 1 : 0) - (IsNew(EKeys::LeftBracket) ? 1 : 0);
        if (LookChange != 0)
        {
            SetLookIndex(LookIndex + LookChange, true);
        }
        const double Look = LookMultiplier(LookIndex);
        Yaw = NormalizeAngle(Yaw + MouseDelta.X * Look);
        Pitch = FMath::Max(-78., FMath::Min(78., Pitch + MouseDelta.Y * Look));

        TacticalCooldown = FMath::Max(0., TacticalCooldown - dt);
        SlideBoostCooldown = FMath::Max(0., SlideBoostCooldown - dt);
        InspectTime = FMath::Max(0., InspectTime - dt);
        HitFeedbackTime = FMath::Max(0., HitFeedbackTime - dt);
        DirectionTime = FMath::Max(0., DirectionTime - dt);
        if (IsNew(EKeys::Four) && BatteryTime <= 0. && Batteries > 0 && Shield < MaxShield)
        {
            BatteryTime = 3.;
            ReloadTime = 0.;
            Notify(TEXT("正在接入护盾电池，受击或开火会中断"));
        }
        if (BatteryTime > 0.)
        {
            if (IsNew(EKeys::LeftMouseButton) || IsNew(EKeys::R) || IsNew(EKeys::Q))
            {
                BatteryTime = 0.;
                Notify(TEXT("电池使用中断"));
            }
            else if (BatteryTime <= dt)
            {
                BatteryTime = 0.;
                Shield = MaxShield;
                --Batteries;
                PlaySound(TEXT("Crystal"), Motion.Position);
            }
            else { BatteryTime -= dt; }
        }
        const FKey InventoryKeys[] = { EKeys::One, EKeys::Two, EKeys::Three };
        for (int32 Index = 0; Index < UE_ARRAY_COUNT(InventoryKeys); ++Index)
        {
            if (!IsNew(InventoryKeys[Index]) || !LotteryPtr.IsValid()) { continue; }
            if (Index < 2 && CarriedWeapons.IsValidIndex(Index))
            {
                LotteryPtr->Equip(CarriedWeapons[Index]);
                ReloadTime = 0.;
            }
            else if (Index == 2 && InventoryCount() > 0)
            {
                LotteryPtr->Equip(FString());
                Notify(FString::Printf(TEXT("查看任务晶体：%d 颗。靠近空槽按 E。"), InventoryCount()));
            }
        }
        if (IsNew(EKeys::T))
        {
            InspectTime = 1.15;
            Notify(LotteryPtr.IsValid() && !LotteryPtr->Equipped.IsEmpty()
                ? FString::Printf(TEXT("检视武器  /  %s"), *RewardDisplayName(LotteryPtr->Equipped))
                : FString::Printf(TEXT("机体检视  /  晶体 %d  /  电池 %d"), InventoryCount(), Batteries));
        }
        if (ReloadTime > 0.)
        {
            ReloadTime = FMath::Max(0., ReloadTime - dt);
            if (ReloadTime == 0. && Ammo.Contains(ReloadWeapon) && ReserveAmmo.Contains(ReloadWeapon))
            {
                const int32 Capacity = ReloadWeapon == TEXT("M1911") ? 12 : 8;
                const int32 Loaded = FMath::Min(Capacity - Ammo[ReloadWeapon], ReserveAmmo[ReloadWeapon]);
                Ammo[ReloadWeapon] += Loaded;
                ReserveAmmo[ReloadWeapon] -= Loaded;
                Notify(TEXT("换弹完成"));
            }
        }
        if (IsNew(EKeys::R) && ReloadTime <= 0. && LotteryPtr.IsValid())
        {
            const FString Weapon = LotteryPtr->Equipped;
            const int32 Capacity = Weapon == TEXT("M1911") ? 12 : 8;
            if (Ammo.Contains(Weapon) && Ammo[Weapon] < Capacity && ReserveAmmo.FindRef(Weapon) > 0)
            {
                ReloadWeapon = Weapon;
                ReloadTime = 1.2;
                Notify(TEXT("正在换弹……"));
            }
        }

        SolidsNow = Solids();
        Stagger = FMath::Max(0., Stagger - dt);
        const double Pace = Stagger > 0. ? .38 : 1.;
        const FVector2D Axes((IsDown(EKeys::W) ? 1 : 0) - (IsDown(EKeys::S) ? 1 : 0),
                            (IsDown(EKeys::D) ? 1 : 0) - (IsDown(EKeys::A) ? 1 : 0));
        if (IsNew(EKeys::Q) && ActiveGrappleAnchor.IsSet())
        {
            ReleaseGrapple();
        }
        else if (IsNew(EKeys::Q) && TacticalCooldown <= 0. && !Motion.bPumpFlight)
        {
            FVector Eye, Forward, Up;
            EyeAndAxes(Eye, Forward, Up);
            FVector Anchor, Landing;
            FString Failure;
            if (ResolveGrapple(Motion.Position, Eye, Forward, SolidsNow, Anchor, Landing, &Failure))
            {
                const FVector WorldDrive = FRotator(0., Yaw, 0.).RotateVector(FVector(RunDrive.X, RunDrive.Y, 0.));
                GrappleVelocity = WorldDrive * SPEED;
                GrappleVelocity.Z = Motion.VerticalSpeed;
                ActiveGrappleAnchor = Anchor;
                GrappleRopeLength = FVector::Distance(Motion.Position + FVector(0., 0., 14.), Anchor);
                GrapplePullTime = 0.;
                GrappleCarryTime = 0.;
                SlideSpeed = SlideAirSpeed = 0.;
                TacticalCooldown = 7.;
                PlaySound(TEXT("Pulse"), Motion.Position);
            }
            else { Notify(Failure); }
        }
        const bool bCrouchHeld = IsDown(EKeys::LeftControl) && !IsDown(EKeys::H);
        if (!bCrouchHeld || Motion.bPumpFlight || ActiveGrappleAnchor.IsSet()) { SlideSpeed = 0.; }
        if (IsNew(EKeys::LeftControl) && bCrouchHeld && Motion.Grounded && !Motion.bPumpFlight &&
            !ActiveGrappleAnchor.IsSet() && SlideSpeed <= 0. && SlideBoostCooldown <= 0. &&
            Axes.X > 0. && RunDrive.X * SPEED >= SPEED * .68 && MeasuredGroundSpeed >= SPEED * .98)
        {
            SlideSpeed = FMath::Clamp(MeasuredGroundSpeed / SPEED, .98, 1.);
            SlideElapsed = 0.;
            SlideYaw = Yaw + FMath::RadiansToDegrees(FMath::Atan2(RunDrive.Y, RunDrive.X));
            SlideBoostCooldown = 1.25;
        }
        const bool bSliding = SlideSpeed > 0.;
        const FVector FeetBeforeMove = Motion.Position;
        if (CameraComp)
        {
            CameraComp->SetFieldOfView(FMath::FInterpTo(CameraComp->FieldOfView,
                float(BaseFov + (bSliding ? 2. : ActiveGrappleAnchor.IsSet() ? 3. : 0.)), float(dt), 7.f));
        }
        const int32 Substeps = FMath::Max(1, FMath::CeilToInt(dt / .012));
        const double StepSeconds = dt / Substeps;
        for (int32 Index = 0; Index < Substeps; ++Index)
        {
            const FVector Previous = Motion.Position;
            bool bCrouched = bCrouchHeld || SlideSpeed > 0.;
            if (!bCrouched && CrouchBlend > .01)
            {
                for (const FSeg& Solid : SolidsNow)
                {
                    if (IntersectsBody(Motion.Position, Solid.Lo, Solid.Hi)) { bCrouched = true; break; }
                }
            }
            CrouchBlend = FMath::FInterpTo(CrouchBlend, bCrouched ? 1. : 0., StepSeconds, 15.);
            const FVector2D DesiredDrive = Axes.GetSafeNormal() * Pace * (bCrouched ? .46 : 1.);
            const double DriveStep = (Axes.IsNearlyZero() ? RunBraking : RunAcceleration) *
                StepSeconds * (Motion.Grounded ? 1. : .45);
            if (DesiredDrive.X > 0.)
            {
                RunDrive.X += FMath::Clamp(DesiredDrive.X - RunDrive.X, -DriveStep, DriveStep);
            }
            else { RunDrive.X = DesiredDrive.X < 0. ? DesiredDrive.X : FMath::Max(0., RunDrive.X - DriveStep); }
            RunDrive.Y = DesiredDrive.Y;
            if (RunDrive.SizeSquared() > 1.) { RunDrive.Normalize(); }

            if (ActiveGrappleAnchor.IsSet())
            {
                const FVector Harness = Motion.Position + FVector(0., 0., 14.);
                const FVector ToAnchor = ActiveGrappleAnchor.GetValue() - Harness;
                const double Distance = ToAnchor.Size();
                const FVector Along = ToAnchor.GetSafeNormal();
                if (Distance < 19. || GrapplePullTime >= 1.15 ||
                    BlocksView(Harness, ActiveGrappleAnchor.GetValue() - Along * 3., SolidsNow, FString()))
                {
                    ReleaseGrapple();
                }
                else
                {
                    GrapplePullTime += StepSeconds;
                    GrappleRopeLength = FMath::Max(21., GrappleRopeLength - 130. * StepSeconds);
                    const FVector Steering = FRotator(0., Yaw, 0.).RotateVector(FVector(Axes.X, Axes.Y, 0.).GetSafeNormal());
                    const FVector Tangent = Steering - Along * FVector::DotProduct(Steering, Along);
                    const double Tension = FMath::Clamp((Distance - GrappleRopeLength) * 17., 0., 630.);
                    GrappleVelocity += (Along * (380. + Tension) + Tangent * 285.) * StepSeconds;
                    GrappleVelocity = GrappleVelocity.GetClampedToMaxSize(310.);
                    Motion.VerticalSpeed = GrappleVelocity.Z;
                }
            }
            const bool bRopeMoving = ActiveGrappleAnchor.IsSet() || (GrappleCarryTime > 0. && !Motion.Grounded);
            const bool bSlideStep = SlideSpeed > 0. && Motion.Grounded && !Motion.bPumpFlight && !bRopeMoving;
            const bool bCarrySlide = !Motion.Grounded && SlideAirSpeed > 0. && !Motion.bPumpFlight && !bRopeMoving;
            const bool bSlideMomentum = bSlideStep || bCarrySlide;
            FVector2D Drive = bSlideMomentum ? FVector2D(1., 0.) : RunDrive;
            double MoveYaw = bSlideMomentum ? SlideYaw : Yaw;
            double SpeedScale = bSlideStep ? SlideSpeed : bCarrySlide ? SlideAirSpeed : 1.;
            if (bRopeMoving)
            {
                const FVector2D Horizontal(GrappleVelocity.X, GrappleVelocity.Y);
                Drive = Horizontal.GetSafeNormal();
                MoveYaw = 0.;
                SpeedScale = Horizontal.Size() / SPEED;
            }
            bool bLaunched = false;
            const double BeforeVerticalSpeed = Motion.VerticalSpeed;
            const bool bWasPulled = Motion.bPumpFlight;
            Motion.Step(StepSeconds, Drive.X, Drive.Y, MoveYaw,
                        !bRopeMoving && Index == 0 && IsNew(EKeys::SpaceBar), SolidsNow, bHasPump ? &PumpPair : nullptr,
                        bLaunched, SpeedScale, bCrouched ? CrouchHeight : HEIGHT);
            if (bRopeMoving && StepSeconds > 0.)
            {
                const FVector Moved = (Motion.Position - Previous) / StepSeconds;
                const bool bHitWall = (FMath::Abs(GrappleVelocity.X) > 30. && FMath::Abs(Moved.X) < 2.) ||
                                      (FMath::Abs(GrappleVelocity.Y) > 30. && FMath::Abs(Moved.Y) < 2.);
                GrappleVelocity = FVector(Moved.X, Moved.Y, Motion.VerticalSpeed);
                if (ActiveGrappleAnchor.IsSet() && (bHitWall || bLaunched)) { ReleaseGrapple(); }
                if (!ActiveGrappleAnchor.IsSet())
                {
                    GrappleCarryTime = Motion.Grounded ? 0. : FMath::Max(0., GrappleCarryTime - StepSeconds);
                }
            }
            const double ActualSpeed = StepSeconds > 0. ? FVector::Dist2D(Motion.Position, Previous) / StepSeconds : 0.;
            MeasuredGroundSpeed = Motion.Grounded && !bWasPulled ? ActualSpeed : 0.;
            if (bSlideMomentum)
            {
                const double RelativeYaw = FMath::DegreesToRadians(SlideYaw - Yaw);
                RunDrive = FVector2D(FMath::Cos(RelativeYaw), FMath::Sin(RelativeYaw)) * FMath::Min(1., ActualSpeed / SPEED);
                const bool bStopped = ActualSpeed < SPEED * .35 || bLaunched;
                if (bSlideStep)
                {
                    if (!Motion.Grounded && !bStopped) { SlideAirSpeed = SpeedScale; }
                    SlideElapsed += StepSeconds;
                    if (!Motion.Grounded || bStopped) { SlideSpeed = 0.; }
                    else if (SlideElapsed < SlideBuildTime)
                    {
                        SlideSpeed = FMath::Lerp(1., SlideBoost, FMath::SmoothStep(0., SlideBuildTime, SlideElapsed));
                    }
                    else if (SlideElapsed - StepSeconds < SlideBuildTime) { SlideSpeed = SlideBoost; }
                    else { SlideSpeed -= SlideFriction * StepSeconds; }
                    if (SlideSpeed < SlideMinSpeed) { SlideSpeed = 0.; }
                }
                else if (Motion.Grounded || bStopped) { SlideAirSpeed = 0.; }
            }
            if (Motion.Grounded && BeforeVerticalSpeed < -85.)
            {
                LandingDip = FMath::Clamp(-BeforeVerticalSpeed * .008, .6, 2.2);
            }
            if (bLaunched)
            {
                PlaySound(TEXT("Bounce"), PUMP_CENTER, .82);
            }
            if (Motion.Position.Z < -40.)
            {
                Motion = FMotion();
                Motion.Position = LastStableFeet;
                ActiveGrappleAnchor.Reset();
                GrappleCarryTime = SlideAirSpeed = 0.;
                Notify(TEXT("已返回最后的安全落点"));
            }
            if (Motion.Grounded && Motion.Position.Z >= -.05) { LastStableFeet = Motion.Position; }
            if (FinishAtExit(Previous)) { break; }
        }

        const double Travel = FVector::Dist2D(FeetBeforeMove, Motion.Position);
        MoveBobPhase += Travel * .15;
        MoveBobAmount = FMath::FInterpTo(MoveBobAmount, Motion.Grounded && Travel > .08 && !bSliding ? .85 : 0., dt, 9.);
        LandingDip = FMath::FInterpTo(LandingDip, 0., dt, 12.);
        UseMotion = FMath::Max(0., UseMotion - dt);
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
                const FString Weapon = LotteryPtr->Equipped;
                if (ReloadTime > 0.)
                {
                    Notify(TEXT("正在换弹……"));
                }
                else if (Ammo.FindRef(Weapon) <= 0)
                {
                    Notify(ReserveAmmo.FindRef(Weapon) > 0 ? TEXT("弹匣已空，按 R 换弹") : TEXT("弹药耗尽，清除蟹潮可获得补给"));
                }
                else if (WeaponFx.Fire(Weapon))
                {
                    --Ammo.FindChecked(Weapon);
                    bShot = true;
                }
            }
            if (Waves.IsValid())
            {
                bool bCleared = false;
                const bool bHit = BossEntryGrace <= 0. &&
                    Waves->Step(dt, Motion.Position, SolidsNow, Stagger <= 0. && !bSliding, bCleared);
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
                    HitPlayer(20, Waves->Crabs[0].Position);
                }
                if (bCleared)
                {
                    Health = MAX_HEALTH;
                    GrantReserveAmmo(36, 24);
                    Stagger = 0.;
                    Notify(FString::Printf(TEXT("第 %d 波已清除，生命与弹药已补给"), Waves->Wave));
                }
            }
            UpdateEncounter(dt, SolidsNow);
            if (bFinalEncounter && Waves.IsValid() && Waves->bBossFight && Waves->Crabs[0].Hp == 0 && !bMirrorSeen)
            {
                if (ReflectionPanel && ReflectionPanel->IsHidden())
                {
                    ReflectionPanel->SetActorHiddenInGame(false);
                    Notify(TEXT("巨蟹停止了。走廊旁的检修镜亮了起来。"));
                }
            }
            if (Health > 0)
            {
                const FString TargetName = Target(Eye, Forward, SolidsNow);
                if (IsNew(EKeys::E) && !bShot)
                {
                    if (!TargetName.IsEmpty()) { UseMotion = .24; }
                    const FString Socket = NearbySocket();
                    if (!Socket.IsEmpty() && (TargetName.IsEmpty() || TargetName.StartsWith(TEXT("Socket"))))
                    {
                        const int32 Aimed = ParseTargetIndex(TargetName, TEXT("Socket"), 0);
                        Interact(CrystalInstalled.IsValidIndex(Aimed) && !CrystalInstalled[Aimed] ? TargetName : Socket);
                    }
                    else { Interact(TargetName); }
                }
                if (IsNew(EKeys::H))
                {
                    if (IsDown(EKeys::LeftControl))
                    {
                        Orientation = Level.Initial;
                        for (int32 Index = 0; Index < Orientation.Num(); ++Index) { UpdateMirror(Index); }
                        if (bEmitterActive) { RefreshBeam(); }
                        Notify(TEXT("仅镜面已复位，保留其他设置和已点亮的接收器"));
                    }
                    else if (bInstalled && SplitterBlade && !AllReceiversPowered() && ++HintStage >= 2)
                    {
                        const bool bA = PolarizerMode == EPolarizerMode::Transmit;
                        const int32 Destination = Level.ReceiverModes.IndexOfByKey(PolarizerMode);
                        if (ReceiverPowered.IsValidIndex(Destination) && ReceiverPowered[Destination])
                        {
                            Notify(TEXT("这一路已经保存。瞄准偏振片按 E 换档，再调整镜子。"));
                        }
                        else if (!bEmitterActive)
                        {
                            Notify(TEXT("先对准发射器按 E，沿着光束查找需要转动的镜子。"));
                        }
                        else if (LevelNumber == 2)
                        {
                            Notify(HintStage == 2
                                ? TEXT("先把光引到偏振片。黑色封顶的棱镜会自动转光，不消耗能量。")
                                : (bA ? TEXT("A 从左侧进入 3 号镜。穿过晶体后，用 4 号镜把光送回 A。")
                                      : TEXT("B 绕行后从右侧进入 3 号镜。让它穿过晶体，再去 B。")));
                        }
                        else
                        {
                            Notify(HintStage == 2
                                ? TEXT("1 与 3、2 与 6 各为一对。先调出光端，再用 4、5 号镜恢复入光。")
                                : (bA ? TEXT("A 先到 2 号镜，经过晶体后由 1 号镜送到 A。")
                                      : TEXT("B 先到 3 号镜，经固定棱镜和晶体，再由 6 号镜送到 B。")));
                        }
                    }
                    else
                    {
                        const int32 HintIndex = bInstalled ? 2 : (InventoryCount() > 0 || InstalledCrystalCount() > 0) ? 1 : 0;
                        if (Level.Hints.IsValidIndex(HintIndex))
                        {
                            Notify(Level.Hints[HintIndex]);
                        }
                    }
                }
            }
        }

        if (bUnlocked && Health > 0)
        {
            const bool bRequiresNextRoom = LevelNumber < NumLevels() && (!bSelfTestMode || bTravelAudit);
            if (!bRequiresNextRoom || IsAdjacentRoomReady())
            {
                DoorLift = FMath::Min(126., DoorLift + dt * 105.);
                UpdateDoor();
            }
            else if (FVector::DistSquared2D(Motion.Position, Level.DoorCenter) < FMath::Square(90.))
            {
                Notify(AdjacentRoom ? TEXT("正在接通下一舱段，舱门将在通道就绪后开启。")
                                    : TEXT("下一舱段未能加载。请在暂停菜单重试本关。"));
            }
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
            if (LevelNumber == 1 && Waves.IsValid() && LotteryPtr->Held.Contains(LotteryPtr->Reward) && !bBoxWaveQueued)
            {
                Waves->Queue();
                bBoxWaveQueued = true;
                Notify(TEXT("获得武器，按 E 装备。蟹潮正在接近。"));
            }
            else
            {
                Notify(TEXT("补给已就绪，看向物品并按 E 拾取。"));
            }
        }
    }

    ShowBeam(dt);
    if (Story.IsValid())
    {
        Story->Update(dt);
    }
    if (bWon && (!bSelfTestMode || bTravelAudit) && !bResultsShown)
    {
        WinTime += dt;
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
        const double ReloadPose = ReloadTime > 0. && ReloadWeapon == LotteryPtr->Equipped
            ? FMath::Sin(PI * FMath::Clamp(ReloadTime / 1.2, 0., 1.))
            : .55 * FMath::Sin(PI * FMath::Clamp(InspectTime / 1.15, 0., 1.));
        LotteryPtr->DrawHeld(bEnded ? 0. : dt, Eye, Forward, Up, Yaw, Pitch, bMoving, Kick, ReloadPose);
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
    GrappleAimTimer -= dt;
    if (!bEnded && TacticalCooldown <= 0. && GrappleAimTimer <= 0.)
    {
        FVector Anchor, Landing;
        bGrappleTargetReady = ResolveGrapple(Motion.Position, Eye, Forward, SolidsNow, Anchor, Landing);
        GrappleAimTimer = .08;
    }
    else if (TacticalCooldown > 0. || bEnded) { bGrappleTargetReady = false; }
    if (GrappleCable)
    {
        GrappleCable->SetActorHiddenInGame(!ActiveGrappleAnchor.IsSet() || bEnded);
        if (ActiveGrappleAnchor.IsSet() && !bEnded)
        {
            const FVector Hand = Eye + Forward * 6. + FVector::CrossProduct(Up, Forward) * 5. - Up * 4.;
            const FVector CableDelta = ActiveGrappleAnchor.GetValue() - Hand;
            GrappleCable->SetActorLocation(Hand + CableDelta * .5);
            GrappleCable->SetActorRotation(CableDelta.Rotation());
            GrappleCable->SetActorScale3D(FVector(CableDelta.Size() * .01, .003, .003));
        }
    }
    DrawOverlay(Eye, Forward, Up, TargetName);

    if (bWon && (!bSelfTestMode || bTravelAudit) && !bResultsShown && WinTime >= (LevelNumber < NumLevels() ? 0. : .12))
    {
        if (LevelNumber < NumLevels())
        {
            if (IsAdjacentRoomReady())
            {
                bResultsShown = true;
                World->GetTimerManager().SetTimerForNextTick(FTimerDelegate::CreateWeakLambda(this, [this]()
                {
                    CrossIntoAdjacentRoom();
                }));
            }
        }
        else { ShowResultsMenu(); }
    }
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
        for (const FLevelStoryBeat& Beat : Level.StoryOverrides)
        {
            Story->SetLine(Beat.Beat, Beat.Text, Beat.Duration);
        }
        Story->Reset();
    }
    Motion = FMotion();
    ActiveGrappleAnchor.Reset();
    bGrappleTargetReady = false;
    GrappleAimTimer = 0.;
    Motion.Position = Level.Spawn;
    Yaw = Level.StartYaw;
    Pitch = Level.StartPitch;
    if (bArrivedByCorridor)
    {
        Motion.Position = FVector(-269., 60., 0.);
        Yaw = 0.;
        Pitch = 0.;
    }
    Orientation = Level.Initial;
    SetPolarizerMode(Level.SplitterSlope ? EPolarizerMode::Divert : EPolarizerMode::Transmit);
    Orientation.SetNum(Level.Mirrors.Num());
    ReceiverPowered.Init(false, Level.Receivers.Num());
    CrystalInstalled.Init(false, Level.Sockets.Num());
    CollectedSources.Reset();
    LevelTime = 0.;
    WinTime = 0.;
    ResultsDelay = 0.;
    bResultsShown = false;
    LastRank.Reset();
    LastEnergy = 0;
    OpenBoxes.Reset();
    Stagger = 0.;
    Health = MAX_HEALTH;
    Shield = MaxShield;
    Batteries = 2;
    BatteryTime = 0.;
    TacticalCooldown = InspectTime = 0.;
    SlideSpeed = SlideElapsed = SlideAirSpeed = SlideBoostCooldown = CrouchBlend = 0.;
    GrappleVelocity = FVector::ZeroVector;
    GrappleRopeLength = GrapplePullTime = GrappleCarryTime = 0.;
    HitFeedbackTime = DirectionTime = 0.;
    HintStage = 0;
    BossIntroTime = 0.;
    BossEntryGrace = 0.;
    IntroCaptureFrame = 0;
    if (BossIntroCoreLight) { BossIntroCoreLight->PointLightComponent->SetVisibility(false); }
    if (PC && PC->PlayerCameraManager) { PC->PlayerCameraManager->StopCameraFade(); }
    if (HudRoot) { HudRoot->SetVisibility(EVisibility::HitTestInvisible); }
    bEliteStarted = false;
    for (AActor* Crystal : BattleCrystals) { if (Crystal) { Crystal->SetActorHiddenInGame(true); } }
    if (AttackMarker) { AttackMarker->SetActorHiddenInGame(true); }
    for (AActor* Cache : AmmoCaches) { SetSupplyAvailable(Cache, true); }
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
    bInstalled = false;
    bUnlocked = false;
    bWon = false;
    bEmitterActive = false;
    RunDrive = FVector2D::ZeroVector;
    MeasuredGroundSpeed = SlideYaw = 0.;
    bCacheFound = false;
    bMirrorSeen = false;
    bFinalEncounter = false;
    bRelayConfirmed = false;
    bReinforcementActive = false;
    ImpactPulse = LastSlamClock = 0.;
    MoveBobPhase = MoveBobAmount = LandingDip = UseMotion = 0.;
    if (SafetyRelay) { ApplyMaterial(SafetyRelay, Rest); }
    for (AActor* Piece : SlamRingPieces) { if (Piece) { Piece->SetActorHiddenInGame(true); } }
    bBoxWaveQueued = false;
    SetSupplyAvailable(SupplyCache, true);
    if (ReflectionPanel) { ReflectionPanel->SetActorHiddenInGame(true); }
    Ammo = { { TEXT("M1911"), 12 }, { TEXT("RayGun"), 8 } };
    ReserveAmmo = { { TEXT("M1911"), 72 }, { TEXT("RayGun"), 48 } };
    ReloadTime = 0.;
    ReloadWeapon.Reset();
    DoorLift = 0.;
    ClearBeam();
    ShotTime = 0.;
    LogPage = 0;
    CableCount = 0;
    for (AActor* Lamp : Cable)
    {
        ApplyMaterial(Lamp, Rest);
    }
    Note = TEXT("WASD 移动  /  鼠标转向  /  空格跳跃  /  E 交互  /  Esc 暂停");
    NoteTime = 12.;
    for (int32 Index = 0; Index < Level.Sockets.Num(); ++Index)
    {
        if (AActor* Actor = GetActorByLabel(InstalledCrystalLabel(Index))) { Actor->SetActorHiddenInGame(true); }
    }
    if (AActor* Actor = GetActorByLabel(TEXT("HiddenCrystal"))) { Actor->SetActorHiddenInGame(true); }
    for (int32 Index = 1; Index < Level.Sockets.Num(); ++Index)
    {
        if (AActor* Actor = GetActorByLabel(LooseCrystalLabel(Index))) { Actor->SetActorHiddenInGame(true); }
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
        ApplyArrivalLoadout();
        if (LotteryPtr->Cap)
        {
            SetLidCollider(TEXT("SampleBox"), FixtureBounds(LotteryPtr->Cap, TEXT("SampleBox")));
        }
    }
    for (int32 Index = 0; Index < Level.Mirrors.Num(); ++Index)
    {
        UpdateMirror(Index);
    }
    SetSignal(LensAmber);
    UpdateDoor();
}

TArray<FSeg> AAfterglowWorkshop::Solids() const
{
    TArray<FSeg> Result = Colliders(DoorLift, bNightWatch, bLiving, bExpandedRoom, Level.DoorCenter, Level.DoorSize);
    if (LevelNumber > 1)
    {
        Result.RemoveAll([](const FSeg& Bound)
        {
            return Bound.Name == TEXT("Cabinet") || Bound.Name == TEXT("InstrumentLow") ||
                Bound.Name == TEXT("InstrumentHigh") || Bound.Name.StartsWith(TEXT("Shelf")) ||
                Bound.Name == TEXT("SampleBox") || Bound.Name == TEXT("LowCase") || Bound.Name == TEXT("Stool") ||
                Bound.Name == TEXT("TallCase") || Bound.Name == TEXT("FloorBox") ||
                Bound.Name == TEXT("ShiftLog") || Bound.Name.StartsWith(TEXT("StoolLeg_"));
        });
    }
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
    for (AActor* Halo : BeamHalos) { if (Halo) { Halo->SetActorHiddenInGame(true); } }
    for (AActor* Spark : FluxParticles) { if (Spark) { Spark->SetActorHiddenInGame(true); } }
    if (RefractionLight) { RefractionLight->PointLightComponent->SetVisibility(false); }
    Path.Reset();
    Events.Reset();
    bPathSuccess = false;
    Processed = 0;
    for (AActor* Segment : Segments)
    {
        if (Segment) { Segment->SetActorHiddenInGame(true); }
    }
    DisplayEnergy(Level.InitialEnergy);
}

void AAfterglowWorkshop::RefreshBeam()
{
    TArray<bool> Enabled;
    Enabled.Init(false, Level.Sockets.Num());
    for (int32 Index = 0; Index < Level.Sockets.Num(); ++Index)
    {
        Enabled[Index] = CrystalInstalled.IsValidIndex(Index) && CrystalInstalled[Index];
    }
    const FTraceResult Result = TraceLevel(Level, Orientation, Enabled, PolarizerMode);
    // A downstream mirror should not make the beam blink off at the polarizer.
    int32 Shared = 0;
    while (Shared < Processed && Shared < Result.Segments.Num() &&
           Path[Shared].Start == Result.Segments[Shared].Start &&
           Path[Shared].End == Result.Segments[Shared].End &&
           Events[Shared].Type == Result.Events[Shared].Type &&
           Events[Shared].Energy == Result.Events[Shared].Energy)
    {
        ++Shared;
    }
    ClearBeam();
    Path = Result.Segments;
    Events = Result.Events;
    bPathSuccess = Result.bSuccess;
    const int32 Count = FMath::Min(Segments.Num(), Path.Num());
    bool bBranch = false;
    for (int32 Index = 0; Index < Count; ++Index)
    {
        const bool bAmber = bBranch || Events[Index].Type == EBeamEvent::Drain;
        ApplyMaterial(Segments[Index], bAmber ? LensAmber : (BeamCore ? BeamCore : Mint));
        if (BeamHalos.IsValidIndex(Index))
        {
            ApplyMaterial(BeamHalos[Index], bBranch ? LensAmber : BeamHaloMaterial);
        }
        bBranch |= Events[Index].Type == EBeamEvent::Diversion;
    }
    Processed = Shared;
    ShotTime = Shared * SEGMENT_TIME;
    if (Shared > 0)
    {
        DisplayEnergy(Events[Shared - 1].Energy);
        ShowBeam(0.);
    }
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
    if (!Orientation.IsValidIndex(Index)) { return; }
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
    UpdateReceiverSignals();
}

void AAfterglowWorkshop::UpdateReceiverSignals()
{
    for (int32 Index = 0; Index < Level.Receivers.Num(); ++Index)
    {
        if (AActor* Lens = GetActorByLabel(ReceiverLensLabel(Index)))
        {
            const bool bOnline = ReceiverPowered.IsValidIndex(Index) && ReceiverPowered[Index];
            ApplyMaterial(Lens, bOnline ? LensMint : (Level.SplitterSlope ? Rest : LensAmber));
        }
    }
}

void AAfterglowWorkshop::UpdateDoor()
{
    if (AActor* Door = GetActorByLabel(TEXT("WorkshopDoor")))
    {
        Door->SetActorLocation(Level.DoorCenter + FVector(0., 0., DoorLift), false, nullptr, ETeleportType::None);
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
    const double CameraZ = FMath::Sin(MoveBobPhase) * MoveBobAmount - LandingDip - 8. * CrouchBlend;
    SplitCone(Eye, Forward, Up, Yaw, Pitch, Motion.Position + FVector(0., 0., CameraZ));
}

bool AAfterglowWorkshop::FinishAtExit(const FVector& PreviousPos)
{
    const FVector Before = PreviousPos;
    const FVector Pos = Motion.Position;
    const double ExitX = LevelNumber < NumLevels() ? RoomHandoffX : Level.DoorCenter.X - Level.DoorSize.X / 2.;
    if (!bUnlocked || !(Before.X < ExitX && ExitX <= Pos.X))
    {
        return false;
    }
    const double Fraction = (ExitX - Before.X) / (Pos.X - Before.X);
    const double Y = Before.Y + Fraction * (Pos.Y - Before.Y);
    const double Z = Before.Z + Fraction * (Pos.Z - Before.Z);
    if (!(FMath::Abs(Y - Level.DoorCenter.Y) < Level.DoorSize.Y / 2. - 3. &&
          Z >= Level.DoorCenter.Z - Level.DoorSize.Z / 2. && Z < Level.DoorCenter.Z + Level.DoorSize.Z / 2.))
    {
        return false;
    }
    if (LevelNumber < NumLevels() && (!bSelfTestMode || bTravelAudit) &&
        !IsAdjacentRoomReady())
    {
        Motion.Position = FVector(ExitX - 1., Y, Z);
        return false;
    }
    if (LevelNumber == NumLevels())
    {
        Motion.Position = FVector(ExitX, Y, Z);
        Motion.VerticalSpeed = 0.;
    }
    bWon = true;
    if (Story.IsValid())
    {
        Story->Conclude(Level.ExitBeat);
    }
    RecordLevelComplete();
    LastRank = MakeRank(Level, LevelTime);
    LastEnergy = Energy;
    WinTime = 0.;
    Notify(TEXT("维修走廊的灯亮了。"));
    return true;
}

void AAfterglowWorkshop::SetPolarizerMode(EPolarizerMode NewMode)
{
    PolarizerMode = NewMode;
    if (!SplitterBlade) { return; }
    const bool bDivert = NewMode == EPolarizerMode::Divert;
    const double BranchYaw = Level.SplitterSlope > 0 ? 45. : 135.;
    SplitterBlade->SetActorRotation(FRotator(0., bDivert ? BranchYaw : BranchYaw + 90., 0.));
    ApplyMaterial(SplitterBlade, bDivert ? LensAmber : LensMint);
    if (SplitterIndicator) { ApplyMaterial(SplitterIndicator, bDivert ? LensAmber : LensMint); }
}

void AAfterglowWorkshop::UpdateZoneLights(double Time)
{
    const bool bAlert = LevelNumber == 3 && !(Waves && Waves->bBossFight && Waves->Crabs[0].Hp <= 0);
    if (LevelNumber==3 && bWarningLamps != bAlert)
    {
        bWarningLamps = bAlert;
        for (auto& Fixture : CeilingLights)
        {
            if (Fixture.IsValid()) { Fixture->PointLightComponent->SetLightColor(bAlert ?
                FLinearColor(1.f,.073f,.035f) : FLinearColor(1.f,.94f,.855f)); }
        }
    }
    for (int32 I=0; I<ZoneLights.Num(); ++I)
    {
        UPointLightComponent* Lamp = ZoneLights[I]->PointLightComponent;
        const float Pulse = .5f + .5f * FMath::Cos(float(Time * (bFinalEncounter ? 4.2 : 2.8) + I*PI));
        Lamp->SetIntensity(bAlert ? 7800.f + 24500.f * Pulse : LevelNumber == 3 ? 0.f : 7200.f);
    }
}

void AAfterglowWorkshop::BuildStoryProps()
{
    UStaticMesh* Cube = LoadAsset<UStaticMesh>(TEXT("/Engine/BasicShapes/Cube.Cube"));
    if (!Cube) { return; }
    auto SpawnProp = [&](const FVector& Location, const FVector& Scale, UMaterialInterface* Material)
    {
        AStaticMeshActor* Actor = World->SpawnActor<AStaticMeshActor>(Location, FRotator::ZeroRotator);
        if (Actor)
        {
            UStaticMeshComponent* Mesh = Actor->GetStaticMeshComponent();
            Mesh->SetMobility(EComponentMobility::Movable);
            Mesh->SetStaticMesh(Cube);
            Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
            Actor->SetActorScale3D(Scale);
            ApplyMaterial(Actor, Material);
        }
        return Actor;
    };
    BeamCore = LoadAsset<UMaterialInterface>(TEXT("/Game/Industrial/Flux.Flux"));
    BeamHaloMaterial = LoadAsset<UMaterialInterface>(TEXT("/Game/Industrial/Halo.Halo"));
    UMaterialInterface* Prism = LoadAsset<UMaterialInterface>(TEXT("/Game/Industrial/Prism.Prism"));
    // Cooked benches have eight beam actors. Each fixed turn can add one segment.
    if (bNightWatch)
    {
        for (int32 I = 0; I < Level.Folds.Num(); ++I)
        {
            Segments.Add(SpawnProp(FVector::ZeroVector, FVector(.01), BeamCore));
        }
    }
    for (int32 Index = 0; Index < Segments.Num(); ++Index)
    {
        BeamHalos.Add(SpawnProp(FVector::ZeroVector, FVector(.01), BeamHaloMaterial));
    }
    for (int32 Index = 0; Index < 6; ++Index)
    {
        FluxParticles.Add(SpawnProp(FVector::ZeroVector, FVector(.006), BeamCore));
    }
    for (AActor* Fixture : RoomLevel->Actors)
    {
        auto* LocalLamp = Cast<APointLight>(Fixture);
        if (!LocalLamp || LocalLamp->GetActorLocation().Z < 235.) { continue; }
        CeilingLights.Add(LocalLamp);
        auto* Point = LocalLamp->PointLightComponent.Get();
        if (Point->Mobility == EComponentMobility::Static) { Point->SetMobility(EComponentMobility::Movable); }
        if (LevelNumber != 3) { Point->SetLightColor(LevelNumber==1 ? FLinearColor(1.f,.75f,.48f) : FLinearColor(.39f,.68f,1.f)); }
    }
    // Short, unshadowed accent lights below the existing ceiling tracks.
    const FLinearColor ZoneColor = LevelNumber == 3 ? FLinearColor(1.f,.014f,.007f) :
        (LevelNumber == 2 ? FLinearColor(.12f,.57f,1.f) : FLinearColor(1.f,.52f,.21f));
    for (double X : {-217.,217.})
    {
        for (double Y : {-105.,120.})
        {
            if (APointLight* Lamp = World->SpawnActor<APointLight>(FVector(X,Y,204.),FRotator::ZeroRotator))
            {
                UPointLightComponent* Light = Lamp->PointLightComponent;
                Light->SetMobility(EComponentMobility::Movable);
                Light->SetAttenuationRadius(348.f);
                Light->SetCastShadows(false);
                Light->SetLightColor(ZoneColor);
                ZoneLights.Add(Lamp);
            }
        }
    }
    UpdateZoneLights(0.);
    auto* SteelFrame = LoadAsset<UMaterialInterface>(TEXT("/Game/Industrial/Frame.Frame"));
    DrainCaps.Reset();
    for (const FVector2D& Trap : Level.Drains)
    {
        const FVector P = BenchPoint(Trap);
        SpawnProp(P-FVector(0.,0.,7.),FVector(.108,.108,.12),SteelFrame);
        SpawnProp(P,FVector(.103,.103,.05),LensAmber);
        AActor* Cap = SpawnProp(P+FVector(0.,0.,3.),FVector(.112,.112,.016),SteelFrame);
        DrainCaps.Add(Cap);
        for (double Angle : {-45.,45.})
        {
            if (auto* Cross = SpawnProp(P+FVector(0.,0.,3.9),FVector(.105,.013,.003),LensAmber))
                Cross->SetActorRotation(FRotator(0.,Angle,0.));
        }
    }
    for (const FFoldPrism& Fold : Level.Folds)
    {
        const FVector P = BenchPoint(Fold.Position);
        SpawnProp(P - FVector(0.,0.,10.), FVector(.118,.118,.06), SteelFrame);
        SpawnProp(P, FVector(.105,.105,.14), Prism);
        SpawnProp(P + FVector(0.,0.,7.5), FVector(.118,.118,.01), SteelFrame);
        if (auto* Seam = SpawnProp(P + FVector(0.,0.,8.15), FVector(.14,.011,.003), Mint))
        {
            Seam->SetActorRotation(FRotator(0., 45. * Fold.Slope, 0.));
        }
    }
    auto PrintOnTop = [this](AActor* Parent, const FVector& P, const FString& Label, float Size, FColor Color)
    {
        auto* Mark = NewObject<UTextRenderComponent>(Parent);
        Mark->SetupAttachment(Parent->GetRootComponent());
        Mark->SetAbsolute(false, true, true);
        Mark->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Mark->SetHorizontalAlignment(EHTA_Center);
        Mark->SetVerticalAlignment(EVRTA_TextCenter);
        Mark->SetWorldSize(Size);
        Mark->SetText(FText::FromString(Label));
        Mark->SetTextRenderColor(Color);
        if (auto* Ink = LoadAsset<UMaterialInterface>(TEXT("/Engine/EngineMaterials/UnlitText.UnlitText")))
        {
            Mark->SetTextMaterial(Ink);
        }
        Mark->RegisterComponent();
        Mark->SetWorldLocationAndRotation(P, FRotator(90.,180.,0.));
    };
    // Rest the badge on a saddle that clears the raised ribs on the receiver cover.
    for (int32 I = 0; I < Level.ReceiverModes.Num(); ++I)
    {
        AActor* Unit = GetActorByLabel(I == 0 ? TEXT("ReceiverUnit") : TEXT("ReceiverUnit1"));
        if (!Unit) { continue; }
        FVector Center, HalfSize;
        Unit->GetActorBounds(false, Center, HalfSize);
        const FVector Top = Center + FVector(0.,0.,HalfSize.Z);
        const bool bA = Level.ReceiverModes[I] == EPolarizerMode::Transmit;
        SpawnProp(Top + FVector(0.,0.,1.), FVector(.144,.144,.02), SteelFrame);
        SpawnProp(Top + FVector(0.,0.,2.25), FVector(.142,.142,.005), bA ? LensMint : LensAmber);
        auto* Plate = SpawnProp(Top + FVector(0.,0.,2.7), FVector(.124,.124,.004), SteelFrame);
        if (Plate)
        {
            PrintOnTop(Plate, Top + FVector(0.,0.,3.02), BandName(Level.ReceiverModes[I]), 9.f,
                       bA ? FColor(100,250,255) : FColor(255,188,73));
        }
    }
    if (Level.SplitterSlope)
    {
        for (int32 I = 0; I < Level.Mirrors.Num(); ++I)
        {
            const FString Id = MirrorLabel(I);
            AActor* Base = GetActorByLabel(Id + TEXT("Base"));
            if (!Base) { continue; }
            FVector Center, HalfSize;
            Base->GetActorBounds(false, Center, HalfSize);
            if (AActor* Old = GetActorByLabel(Id + TEXT("Number"))) { Old->SetActorHiddenInGame(true); }
            const FVector LabelPoint = Center + FVector(-HalfSize.X * .62, 0., HalfSize.Z);
            if (auto* Badge = SpawnProp(LabelPoint + FVector(0.,0.,.09), FVector(.047,.044,.0018), SteelFrame))
            {
                PrintOnTop(Badge, LabelPoint + FVector(0.,0.,.26), FString::FromInt(I + 1),
                           4.45f, FColor(237,249,255));
            }
        }
    }
    if (Level.SplitterSlope != 0)
    {
        const FVector P = BenchPoint(Level.Splitter);
        SpawnProp(P-FVector(0.,0.,11.),FVector(.135,.135,.04),SteelFrame);
        SplitterIndicator = SpawnProp(P-FVector(0.,0.,8.5),FVector(.12,.12,.01),LensMint);
        SplitterBlade = SpawnProp(P,FVector(.127,.023,.16),LensMint);
        SetPolarizerMode(EPolarizerMode::Divert);
    }
    RefractionLight = World->SpawnActor<APointLight>();
    if (RefractionLight)
    {
        UPointLightComponent* Light = RefractionLight->PointLightComponent;
        Light->SetMobility(EComponentMobility::Movable);
        Light->SetLightColor(FLinearColor(.05f, .60f, 1.f));
        Light->SetAttenuationRadius(48.f);
        Light->SetIntensity(85.f);
        Light->SetCastShadows(false);
        Light->SetVisibility(false);
    }
    if (LevelNumber > 1)
    {
        NestLocations = LevelNumber == 2
            ? TArray<FVector>{{213., -150., 0.}, {214., -356., 0.}, {257., 103., 0.}}
            : TArray<FVector>{{214., 86., 0.}, {198., -167., 0.}, {98., -202., 0.}};
        UMaterialInterface* Steel = LoadAsset<UMaterialInterface>(TEXT("/Game/Industrial/Frame.Frame"));
        UMaterialInterface* Hazard = LoadAsset<UMaterialInterface>(TEXT("/Game/Industrial/Caution.Caution"));
        for (const FVector& Nest : NestLocations)
        {
            SpawnProp(Nest + FVector(0., 0., .14), FVector(.412, .40, .002), Rest);
            for (double Side : {-1., 1.})
            {
                SpawnProp(Nest + FVector(0., Side * 20., .46), FVector(.438, .022, .008), Steel);
                SpawnProp(Nest + FVector(Side * 21., 0., .49), FVector(.022, .38, .008), Hazard);
                NestDoors.Add(SpawnProp(Nest + FVector(Side * 10., 0., .4), FVector(.197, .38, .003), Steel));
            }
        }
    }
    GrappleCable = SpawnProp(FVector::ZeroVector, FVector(.01), Mint);
    if (GrappleCable) { GrappleCable->SetActorHiddenInGame(true); }
    SupplyCache = nullptr;
    auto SetPickupMesh = [this](AActor* Actor, const TCHAR* Path, double Size)
    {
        AStaticMeshActor* Pickup = Cast<AStaticMeshActor>(Actor);
        UStaticMesh* Asset = LoadAsset<UStaticMesh>(Path);
        if (!Pickup || !Asset) { return; }
        const FVector Center = Actor->GetActorLocation();
        const double Scale = Size / FMath::Max(Asset->GetBounds().BoxExtent.GetMax() * 2., .01);
        Pickup->GetStaticMeshComponent()->SetStaticMesh(Asset);
        Actor->SetActorScale3D(FVector(Scale));
        FVector Origin, Extent;
        Actor->GetActorBounds(false, Origin, Extent);
        Actor->SetActorLocation(Actor->GetActorLocation() + Center - Origin);
    };
    constexpr const TCHAR* CrystalPath = TEXT("/Game/Fab/Enchanted_Crystal_02/Moonstone_02/StaticMeshes/Moonstone_02.Moonstone_02");
    auto SetCrystalMesh = [&](AActor* Actor, double Size)
    {
        SetPickupMesh(Actor, CrystalPath, Size);
        if (AStaticMeshActor* Crystal = Cast<AStaticMeshActor>(Actor))
        {
            UStaticMeshComponent* Mesh = Crystal->GetStaticMeshComponent();
            if (UStaticMesh* Model = Mesh->GetStaticMesh())
            {
                for (int32 Slot = 0; Slot < Model->GetStaticMaterials().Num(); ++Slot)
                {
                    Mesh->SetMaterial(Slot, Prism ? Prism : Model->GetMaterial(Slot));
                }
            }
        }
    };
    SetCrystalMesh(GetActorByLabel(TEXT("HiddenCrystal")), 13.);
    for (int32 Index = 0; Index < Level.Sockets.Num(); ++Index)
    {
        SetCrystalMesh(GetActorByLabel(InstalledCrystalLabel(Index)), 14.);
        if (Index > 0) { SetCrystalMesh(GetActorByLabel(LooseCrystalLabel(Index)), 13.); }
    }
    if (LevelNumber > 1)
    {
        const FVector PanelPosition = Level.bFinalLevel ? FVector(215., 126., 31.) : FVector(251., -155., 31.);
        if (AActor* RelayStand = SpawnProp(PanelPosition - FVector(0., 0., 16.), FVector(.18, .16, .30), Rest))
        {
            Fixtures.Add(FixtureBounds(RelayStand, TEXT("RelayStand")));
        }
        SafetyRelay = SpawnProp(PanelPosition, FVector(.22, .17, .07), Rest);
    }
    const TArray<FVector> AmmoPositions = LevelNumber == 1
        ? TArray<FVector>{{-65., -215., 8.}, {213., -132., 8.}}
        : LevelNumber == 2
            ? TArray<FVector>{{-245., -345., 8.}, {246., -92., 8.}}
            : TArray<FVector>{{-158., -222., 8.}, {242., -113., 8.}};
    for (const FVector& Location : AmmoPositions)
    {
        AActor* Cache = SpawnProp(Location, FVector(.14, .07, .04), Amber);
        SetPickupMesh(Cache, TEXT("/Game/M1911/Meshes/NonRigged_M1911_Magazine.NonRigged_M1911_Magazine"), 19.);
        AmmoCaches.Add(Cache);
    }
    if (LevelNumber > 1)
    {
        for (int32 Index = 0; Index < Level.Sockets.Num(); ++Index)
        {
            AActor* Crystal = SpawnProp(FVector::ZeroVector, FVector(.09, .09, .17), Mint);
            SetCrystalMesh(Crystal, 15.);
            if (Crystal) { Crystal->SetActorHiddenInGame(true); }
            BattleCrystals.Add(Crystal);
        }
        for (int32 Piece = 0; Piece < 32; ++Piece)
        {
            AActor* Line = SpawnProp(FVector::ZeroVector, FVector(.01), Piece % 2 ? Amber : LensAmber);
            if (Line) { Line->SetActorHiddenInGame(true); }
            EliteAimLines.Add(Line);
        }
    }
    if (Level.bFinalLevel)
    {
        BossIntroCoreLight = World->SpawnActor<APointLight>();
        if (BossIntroCoreLight)
        {
            UPointLightComponent* Light = BossIntroCoreLight->PointLightComponent;
            Light->SetMobility(EComponentMobility::Movable);
            Light->SetLightColor(FLinearColor(1.f, .28f, .06f));
            Light->SetAttenuationRadius(57.f);
            Light->SetCastShadows(false);
            Light->SetVisibility(false);
        }
        AttackMarker = SpawnProp(FVector::ZeroVector, FVector(1.1, 1.1, .004), LensAmber);
        if (AStaticMeshActor* Marker = Cast<AStaticMeshActor>(AttackMarker))
        {
            if (UStaticMesh* Disk = LoadAsset<UStaticMesh>(TEXT("/Engine/BasicShapes/Cylinder.Cylinder")))
            {
                Marker->GetStaticMeshComponent()->SetStaticMesh(Disk);
            }
            AttackMarker->SetActorHiddenInGame(true);
        }
        for (int32 Index = 0; Index < 32; ++Index)
        {
            if (AActor* Piece = SpawnProp(FVector::ZeroVector, FVector(.08, .016, .007), LensAmber))
            {
                Piece->SetActorHiddenInGame(true);
                SlamRingPieces.Add(Piece);
            }
        }
        ReflectionPanel = SpawnProp(FVector(310., 21., 36.), FVector(.015, .43, .62),
            LoadAsset<UMaterialInterface>(TEXT("/Game/Materials/M_Workshop_mirror.M_Workshop_mirror")));
        AActor* Frame = SpawnProp(FVector(310.8, 21., 36.), FVector(.025, .49, .68), Rest);
        if (Frame) { Frame->SetActorHiddenInGame(false); }
        if (MirrorBody)
        {
            AStaticMeshActor* Body = CastChecked<AStaticMeshActor>(MirrorBody);
            UMaterialInterface* Surface = LoadAsset<UMaterialInterface>(TEXT("/Game/PreviewAssets/M_RuntimeMirror.M_RuntimeMirror"));
            MirrorCapture = World->SpawnActor<ASceneCapture2D>();
            if (Body && MirrorCapture && Surface)
            {
                USceneCaptureComponent2D* Capture = MirrorCapture->GetCaptureComponent2D();
                MirrorTarget = NewObject<UTextureRenderTarget2D>(this);
                MirrorTarget->ClearColor = FLinearColor(.018f, .06f, .08f, 1.f);
                MirrorTarget->InitAutoFormat(480, 640);
                Capture->TextureTarget = MirrorTarget;
                Capture->PrimitiveRenderMode = ESceneCapturePrimitiveRenderMode::PRM_RenderScenePrimitives;
                Capture->HideActorComponents(ReflectionPanel);
                // First-person meshes are projected at camera scale and have no world-space attachment.
                if (LotteryPtr)
                {
                    for (const auto& Weapon : LotteryPtr->Held)
                    {
                        if (IsValid(Weapon.Value)) { Capture->HideActorComponents(Weapon.Value); }
                    }
                }
                if (Frame) { Capture->HideActorComponents(Frame); }
                Capture->bEnableClipPlane = true;
                Capture->ClipPlaneBase = ReflectionPanel->GetActorLocation() - FVector(.9, 0., 0.);
                Capture->ClipPlaneNormal = FVector(-1., 0., 0.);
                Capture->bUseCustomProjectionMatrix = true;
                Capture->CaptureSource = ESceneCaptureSource::SCS_FinalColorLDR;
                Capture->bCaptureEveryFrame = false;
                Capture->bCaptureOnMovement = false;
                Capture->FOVAngle = 64.f;
                Capture->PostProcessSettings.bOverride_AutoExposureBias = true;
                Capture->PostProcessSettings.AutoExposureBias = .12f;
                UMaterialInstanceDynamic* Live = UMaterialInstanceDynamic::Create(Surface, this);
                Live->SetTextureParameterValue(TEXT("MirrorFeed"), MirrorTarget);
                ApplyMaterial(ReflectionPanel, Live);
                if (APointLight* MirrorFill = World->SpawnActor<APointLight>(FVector(294., 21., 32.), FRotator::ZeroRotator))
                {
                    UPointLightComponent* Fill = MirrorFill->PointLightComponent;
                    Fill->SetMobility(EComponentMobility::Movable);
                    Fill->SetAttenuationRadius(59.f);
                    Fill->SetIntensity(410.f);
                    Fill->SetLightColor(FLinearColor(.68f, .91f, 1.f));
                    Fill->SetCastShadows(false);
                }
            }
        }
    }
}

void AAfterglowWorkshop::BeginFinalEncounter()
{
    if (bFinalEncounter) { return; }
    bFinalEncounter = true;
    if (!Waves.IsValid()) { return; }

    BossIntroTime = 2.8;
    Waves->StartBoss(FVector(266., 55., 0.));
    if (LotteryPtr.IsValid() && LotteryPtr->Equipped.IsEmpty())
    {
        LotteryPtr->Equip(TEXT("M1911"));
    }
    PlaySound(TEXT("Door"), Level.DoorCenter, 1.25);
    Notify(TEXT("守塔巨蟹接近  /  空格跳过登场"));
    UpdateBossIntro(0., false);
}

void AAfterglowWorkshop::UpdateBossIntro(double Dt, bool bSkip)
{
    if (!Waves || !Waves->bBossFight) { BossIntroTime = 0.; return; }
    constexpr double Duration = 2.8;
    const double Before = Duration - BossIntroTime;
    BossIntroTime = bSkip ? 0. : FMath::Max(0., BossIntroTime - Dt);
    const double Elapsed = Duration - BossIntroTime;
    const FVector BossFeet(266., 55., 0.);
    FCrab& Boss = Waves->Crabs[0];
    auto Fade = [this](float Alpha)
    {
        if (PC && PC->PlayerCameraManager)
        {
            PC->PlayerCameraManager->SetManualCameraFade(Alpha, FLinearColor::Black, false);
        }
    };
    if (BossIntroTime <= 0.)
    {
        Boss.Position = BossFeet;
        Boss.Yaw = (Motion.Position - BossFeet).Rotation().Yaw;
        Boss.Pose();
        BossEntryGrace = .75;
        if (BossIntroCoreLight) { BossIntroCoreLight->PointLightComponent->SetVisibility(false); }
        if (PC && PC->PlayerCameraManager)
        {
            PC->PlayerCameraManager->StartCameraFade(.72f, 0.f, .20f, FLinearColor::Black, false, false);
        }
        if (HudRoot) { HudRoot->SetVisibility(EVisibility::HitTestInvisible); }
        FVector Eye, Forward, Up;
        EyeAndAxes(Eye, Forward, Up);
        DrawOverlay(Eye, Forward, Up, FString());
        Notify(TEXT("守塔巨蟹  /  避开跳砸，趁护甲开启时反击"));
        return;
    }

    const double Drop = FMath::Clamp((Elapsed - .20) / .61, 0., 1.);
    const double Brace = FMath::Clamp((Elapsed - .81) / .58, 0., 1.);
    Boss.Position = BossFeet + FVector(0., 0., 66. * (1. - Drop * Drop));
    Boss.Yaw = -128.;
    Boss.Pose(false, -13. * FMath::Sin(PI * Brace));
    if (Before < .81 && Elapsed >= .81) { PlaySound(TEXT("Door"), BossFeet, .52); }
    if (Before < 1.31 && Elapsed >= 1.31) { PlaySound(TEXT("Pulse"), Boss.HeadCenter(), 1.2); }
    if (BossIntroCoreLight)
    {
        const float Glow = float(FMath::SmoothStep(1.25, 1.62, Elapsed));
        BossIntroCoreLight->SetActorLocation(Boss.HeadCenter() + FRotator(0., Boss.Yaw, 0.).Vector() * 12.);
        UPointLightComponent* Light = BossIntroCoreLight->PointLightComponent;
        Light->SetIntensity(700.f * Glow);
        Light->SetVisibility(Glow > 0.);
    }
    if (HudRoot) { HudRoot->SetVisibility(EVisibility::Hidden); }

    const double Dolly = FMath::SmoothStep(0., Duration, Elapsed);
    FVector Shot = FMath::Lerp(FVector(291., -71., 66.), FVector(287., -43., 58.), Dolly);
    const FVector Focus = Boss.Position + FVector(0., 0., 24.);
    const TArray<FSeg> IntroSolids = Solids();
    auto ClearShot = [&](const FVector& From)
    {
        for (const FSeg& Solid : IntroSolids)
        {
            if (IntersectsBody(From - FVector(0., 0., HEIGHT / 2.), Solid.Lo, Solid.Hi)) { return false; }
        }
        return !BlocksView(From, Focus, IntroSolids, FString());
    };
    if (!ClearShot(Shot))
    {
        Shot = FVector(284., 112., 67.);
        if (!ClearShot(Shot))
        {
            FVector Forward, Up;
            EyeAndAxes(Shot, Forward, Up);
        }
    }
    if (CameraActor)
    {
        CameraActor->SetActorLocation(Shot);
        CameraActor->SetActorRotation((Focus - Shot).Rotation());
    }
    const float Alpha = float(FMath::Max(1. - FMath::Clamp(Elapsed / .23, 0., 1.),
                                        1. - FMath::Clamp(BossIntroTime / .23, 0., 1.)));
    Fade(Alpha);
}

FString AAfterglowWorkshop::Target(const FVector& Eye, const FVector& Forward, const TArray<FSeg>& SolidList)
{
    TMap<FString, FVector> Targets;
    if (SupplyCache && !bCacheFound) { Targets.Add(TEXT("SupplyCache"), SupplyCache->GetActorLocation()); }
    if (SafetyRelay && AllReceiversPowered() && !bRelayConfirmed)
    {
        Targets.Add(TEXT("SafetyRelay"), SafetyRelay->GetActorLocation());
    }
    for (int32 Index = 0; Index < AmmoCaches.Num(); ++Index)
    {
        AActor* Cache = AmmoCaches[Index];
        if (Cache && !Cache->IsHidden())
        {
            Targets.Add(FString::Printf(TEXT("AmmoCache%d"), Index), Cache->GetActorLocation());
        }
    }
    for (int32 Index = 0; Index < BattleCrystals.Num(); ++Index)
    {
        AActor* Crystal = BattleCrystals[Index];
        if (Crystal && !Crystal->IsHidden() && !CollectedSources.Contains(Index))
        {
            Targets.Add(FString::Printf(TEXT("Crystal%d"), Index), Crystal->GetActorLocation());
        }
    }
    if (ReflectionPanel && !ReflectionPanel->IsHidden() && !bMirrorSeen)
    {
        Targets.Add(TEXT("ReflectionPanel"), ReflectionPanel->GetActorLocation());
    }
    for (int32 Index = 0; Index < Level.Mirrors.Num(); ++Index)
    {
        Targets.Add(MirrorLabel(Index), BenchPoint(Level.Mirrors[Index]));
    }
    if (SplitterBlade) { Targets.Add(TEXT("Selector"), BenchPoint(Level.Splitter)); }
    Targets.Add(TEXT("Emitter"), BenchPoint(Level.Source));
    for (int32 Index = 0; Index < Level.Receivers.Num(); ++Index)
    {
        Targets.Add(FString::Printf(TEXT("Receiver%d"), Index), BenchPoint(Level.Receivers[Index]));
    }
    for (int32 Index = 1; Index <= 4; ++Index)
    {
        const FString Label = FString::Printf(TEXT("CrabTV%d"), Index);
        if (AActor* Television = GetActorByLabel(Label))
        {
            Targets.Add(Label, Television->GetActorLocation());
        }
    }
    for (int32 Index = 0; Index < Level.Sockets.Num(); ++Index)
    {
        const FString Label = Index == 0 ? TEXT("Socket") : FString::Printf(TEXT("Socket%d"), Index);
        Targets.Add(Label, BenchPoint(Level.Sockets[Index]));
    }
    for (const FNamedPoint& Box : BOXES)
    {
        const FString Name(Box.Name);
        if (LevelNumber > 1) { continue; }
        if (Name == TEXT("SampleBox") && LevelNumber == 1 && CollectedSources.Contains(0)) { continue; }
        if (!OpenBoxes.Contains(Name)) { Targets.Add(Name, Box.Pos); }
    }
    if (LevelNumber == 1 && bNightWatch)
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
    else if (LevelNumber == 1 && OpenBoxes.Contains(TEXT("SampleBox")) && !CollectedSources.Contains(0) && Level.CrystalPickups.Num())
    {
        Targets.Add(TEXT("Crystal"), Level.CrystalPickups[0]);
    }
    for (int32 Index = 1; LevelNumber == 1 && Index < Level.CrystalPickups.Num(); ++Index)
    {
        if (!CollectedSources.Contains(Index))
        {
            Targets.Add(FString::Printf(TEXT("Crystal%d"), Index), Level.CrystalPickups[Index]);
        }
    }

    FString Result;
    double Best = .84;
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
        const int32 Socket = ParseTargetIndex(Name, TEXT("Socket"), 0);
        const bool bCanInstall = CrystalInstalled.IsValidIndex(Socket) && !CrystalInstalled[Socket] && InventoryCount() > 0;
        const FVector Difference = Position - Eye;
        const double Distance = Difference.Size();
        if (!(1. < Distance && Distance <= 70.)) { continue; }
        const double Alignment = FVector::DotProduct(Difference, Forward) / Distance;
        const int32 ReceiverIndex = ParseTargetIndex(Name, TEXT("Receiver"), -1);
        const FString Ignored = ReceiverIndex >= 0
            ? (ReceiverIndex == 0 ? TEXT("ReceiverUnit") : FString::Printf(TEXT("ReceiverUnit%d"), ReceiverIndex))
            : (Name == TEXT("LotteryOffer") ? TEXT("SampleBox") :
                Name == TEXT("SafetyRelay") ? TEXT("RelayStand") : Name);
        const double Priority = Alignment + (bCanInstall && Alignment >= .88 ? .09 : 0.);
        if (Priority > Best && !BlocksView(Eye, Position, SolidList, Ignored))
        {
            Result = Name;
            Best = Priority;
        }
    }
    FString Proximity;
    double Closest = 40.;
    for (const TPair<FString, FVector>& Pair : Targets)
    {
        const bool bCritical = Pair.Key == TEXT("SafetyRelay") || Pair.Key == TEXT("ReflectionPanel") ||
            Pair.Key.StartsWith(TEXT("Crystal")) || Pair.Key.StartsWith(TEXT("AmmoCache")) ||
            Pair.Key == TEXT("SupplyCache");
        const double Range = FVector::Dist(Eye, Pair.Value);
        const FString Ignore = Pair.Key == TEXT("SafetyRelay") ? TEXT("RelayStand") : Pair.Key;
        if (bCritical && Range < Closest && !BlocksView(Eye, Pair.Value, SolidList, Ignore))
        {
            Closest = Range;
            Proximity = Pair.Key;
        }
    }
    return !Proximity.IsEmpty() && (Result.IsEmpty() || Proximity == TEXT("SafetyRelay")) ? Proximity : Result;
}

void AAfterglowWorkshop::PickUpCrystal(int32 Index)
{
    if (!Level.CrystalPickups.IsValidIndex(Index) || CollectedSources.Contains(Index)) { return; }
    if (LevelNumber > 1)
    {
        if (!BattleCrystals.IsValidIndex(Index) || !BattleCrystals[Index] || BattleCrystals[Index]->IsHidden()) { return; }
        BattleCrystals[Index]->SetActorHiddenInGame(true);
    }
    CollectedSources.Add(Index);
    PlaySound(TEXT("Crystal"), Level.CrystalPickups[Index]);
    StoryBeat(TEXT("crystal"));
    const FString HiddenLabel = Index == 0 ? TEXT("HiddenCrystal") : LooseCrystalLabel(Index);
    if (AActor* Hidden = GetActorByLabel(HiddenLabel))
    {
        Hidden->SetActorHiddenInGame(true);
    }
    Notify(FString::Printf(TEXT("晶体已收好，携带 %d 颗。靠近任意空槽按 E 安装。"), InventoryCount()));
}

void AAfterglowWorkshop::GrantReserveAmmo(int32 PistolRounds, int32 EnergyRounds)
{
    int32& Pistol = ReserveAmmo.FindOrAdd(TEXT("M1911"));
    Pistol = FMath::Min(PistolReserveMax, Pistol + PistolRounds);
    int32& EnergyRoundsInReserve = ReserveAmmo.FindOrAdd(TEXT("RayGun"));
    EnergyRoundsInReserve = FMath::Min(EnergyReserveMax, EnergyRoundsInReserve + EnergyRounds);
}

void AAfterglowWorkshop::SetSupplyAvailable(AActor* Supply, bool bAvailable)
{
    if (!Supply) { return; }
    Supply->SetActorHiddenInGame(!bAvailable);
    Supply->SetActorEnableCollision(false);
    if (UStaticMeshComponent* Mesh = Supply->FindComponentByClass<UStaticMeshComponent>())
    {
        Mesh->SetVisibility(bAvailable, true);
    }
}

void AAfterglowWorkshop::Interact(const FString& TargetName)
{
    if (TargetName.IsEmpty()) { return; }
    if (TargetName == TEXT("Selector") && SplitterBlade)
    {
        SetPolarizerMode(PolarizerMode == EPolarizerMode::Divert
            ? EPolarizerMode::Transmit : EPolarizerMode::Divert);
        PlaySound(TEXT("Mirror"),BenchPoint(Level.Splitter));
        if (bEmitterActive) { RefreshBeam(); }
        Notify(PolarizerMode == EPolarizerMode::Divert
            ? TEXT("偏振片 B：光束转入支路") : TEXT("偏振片 A：光束直通"));
        return;
    }
    const int32 AmmoIndex = ParseTargetIndex(TargetName, TEXT("AmmoCache"), -1);
    if (AmmoCaches.IsValidIndex(AmmoIndex) && AmmoCaches[AmmoIndex] && !AmmoCaches[AmmoIndex]->IsHidden())
    {
        if (ReserveAmmo.FindRef(TEXT("M1911")) >= PistolReserveMax &&
            ReserveAmmo.FindRef(TEXT("RayGun")) >= EnergyReserveMax)
        {
            Notify(TEXT("备用弹药已满，可回来领取"));
            return;
        }
        const FVector Location = AmmoCaches[AmmoIndex]->GetActorLocation();
        SetSupplyAvailable(AmmoCaches[AmmoIndex], false);
        GrantReserveAmmo(36, 24);
        PlaySound(TEXT("Latch"), Location);
        Notify(TEXT("已回收弹药补给"));
        return;
    }
    if (TargetName == TEXT("SafetyRelay") && SafetyRelay && AllReceiversPowered() && !bRelayConfirmed)
    {
        bRelayConfirmed = true;
        ApplyMaterial(SafetyRelay, Mint);
        PlaySound(TEXT("Latch"), SafetyRelay->GetActorLocation(), .9);
        if (Level.bFinalLevel) { BeginFinalEncounter(); }
        else if (Waves)
        {
            Waves->StartElites(NestLocations, 1);
            Waves->EliteCount = 0;
            bReinforcementActive = true;
            Notify(TEXT("联锁已解除。冷库增援接近，清除后维修门才会打开。"));
        }
        return;
    }
    if (TargetName == TEXT("SupplyCache") && !bCacheFound)
    {
        bCacheFound = true;
        Batteries = FMath::Min(MaxBatteries, Batteries + 1);
        Health = FMath::Min(MAX_HEALTH, Health + 25);
        GrantReserveAmmo(36, 24);
        SetSupplyAvailable(SupplyCache, false);
        Notify(TEXT("找到补给，获得护盾电池和备用弹药。"));
        return;
    }
    if (TargetName == TEXT("ReflectionPanel") && bFinalEncounter && Waves.IsValid() && Waves->bBossFight && Waves->Crabs[0].Hp == 0)
    {
        bMirrorSeen = true;
        bUnlocked = true;
        SetSignal(LensMint);
        StoryBeat(TEXT("reflection"));
        PlaySound(TEXT("Door"), Level.DoorCenter);
        Notify(TEXT("镜中映出熟悉的六道环纹。出口已开启。"));
        return;
    }
    FVector BoxPos = FVector::ZeroVector;
    const bool bIsBox = FindBoxPosition(TargetName, BoxPos);

    if (LotteryPtr.IsValid() && TargetName == TEXT("SampleBox"))
    {
        LotteryPtr->SetLid(1.);
        const FSeg Collider = FixtureBounds(LotteryPtr->Cap, TEXT("SampleBox"));
        LotteryPtr->SetLid(0.);
        if (IntersectsBody(Motion.Position, Collider.Lo, Collider.Hi))
        {
            Notify(TEXT("请离开箱盖，再打开补给箱。"));
            return;
        }
        if (LotteryPtr->State != TEXT("closed")) { return; }
        if (LevelNumber > 1)
        {
            if (FMath::RandRange(0, 2) != 0)
            {
                PlaySound(TEXT("Latch"), FVector(-58., 190., 179.));
                Notify(TEXT("补给箱里没有常规物资"));
                return;
            }
            LotteryPtr->Start(TEXT("Teddy"));
        }
        else
        {
            if (CollectedSources.Contains(0)) { return; }
            LotteryPtr->Start(LotteryPtr->DrawCount > 0 ? FString(TEXT("Crystal")) : FString());
        }
        StoryBeat(TEXT("box"));
        PlaySound(TEXT("Latch"), FVector(-58., 190., 179.));
        Notify(TEXT("补给箱正在运转……"));
    }
    else if (LotteryPtr.IsValid() && TargetName == TEXT("LotteryOffer"))
    {
        if (LotteryPtr->State != TEXT("ready")) { return; }
        const FString Reward = LotteryPtr->Collect();
        if (Reward == TEXT("Crystal") && !CollectedSources.Contains(0))
        {
            PickUpCrystal(0);
        }
        else if (LotteryPtr->Held.Contains(Reward))
        {
            CarriedWeapons.AddUnique(Reward);
            LotteryPtr->Equip(Reward);
            PlaySound(TEXT("Latch"), FVector(-58., 190., 179.));
            Notify(FString::Printf(TEXT("已装备 %s  /  鼠标左键射击"), *RewardDisplayName(Reward)));
        }
        else
        {
            PlaySound(TEXT("Latch"), FVector(-58., 190., 179.));
            Notify(Reward == TEXT("Teddy")
                ? TEXT("失物招领 07：又有人把熊藏进箱子。下次值班，还给样本库管理员。")
                : TEXT("补给箱的晶体已领取。"));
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
            Notify(TEXT("请离开箱盖，再打开补给箱。"));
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
            Notify(TEXT("发现蓝色晶体，看向它并按 E 拾取。"));
        }
        else if (TargetName == TEXT("FloorBox"))
        {
            Notify(TEXT("这里有备用保险丝，样本库位于光学台上方。"));
        }
        else
        {
            Notify(TEXT("运输箱是空的，样本已转移至上层货架。"));
        }
    }
    else if (TargetName.StartsWith(TEXT("Crystal")))
    {
        const int32 Index = ParseTargetIndex(TargetName, TEXT("Crystal"), 0);
        if (Index >= 0 && Index < Level.CrystalPickups.Num())
        {
            PickUpCrystal(Index);
        }
    }
    else if (TargetName.StartsWith(TEXT("Socket")))
    {
        const int32 Index = ParseTargetIndex(TargetName, TEXT("Socket"), 0);
        if (Index < 0 || Index >= Level.Sockets.Num()) { return; }
        if (InventoryCount() > 0 && !CrystalInstalled[Index])
        {
            PlaySound(TEXT("Crystal"), BenchPoint(Level.Sockets[Index]));
            CrystalInstalled[Index] = true;
            bInstalled = AllCrystalsInstalled();
            if (AActor* Installed = GetActorByLabel(InstalledCrystalLabel(Index)))
            {
                Installed->SetActorHiddenInGame(false);
            }
            if (bEmitterActive) { RefreshBeam(); }
            StoryBeat(TEXT("socket"));
            if (bInstalled)
            {
                Notify(TEXT("晶体已安装，调整镜面后启动发射器。"));
            }
            else
            {
                Notify(FString::Printf(TEXT("已安装 %d/%d 颗，%s"), InstalledCrystalCount(), Level.Sockets.Num(),
                                       InventoryCount() ? TEXT("继续安装剩余晶体。") : TEXT("寻找另一颗晶体。")));
            }
        }
        else if (CrystalInstalled.IsValidIndex(Index) && CrystalInstalled[Index])
        {
            Notify(FString::Printf(TEXT("晶体已接入，每次光路补充 %d 点能量。"), Level.CrystalGain));
        }
        else
        {
            Notify(TEXT("插槽为空，请寻找晶体。"));
        }
    }
    else if (TargetName.StartsWith(TEXT("Mirror")))
    {
        if (!bInstalled)
        {
            Notify(TEXT("请先安装晶体，再调整镜面。"));
            return;
        }
        const int32 Index = ParseTargetIndex(TargetName, TEXT("Mirror"), 0);
        if (Index < 0 || Index >= Level.Mirrors.Num()) { return; }
        if (Level.LinkedMirrors.IsValidIndex(Index))
        {
            for (const int32 Other : Level.LinkedMirrors[Index])
            {
                Orientation[Other] ^= 1;
                UpdateMirror(Other);
            }
        }
        Orientation[Index] ^= 1;
        UpdateMirror(Index);
        if (bEmitterActive) { RefreshBeam(); }
        PlaySound(TEXT("Mirror"), BenchPoint(Level.Mirrors[Index]));
        Notify(FString::Printf(TEXT("光路重算   /   镜面 %02d"), Index + 1));
    }
    else if (TargetName == TEXT("Emitter"))
    {
        if (bEmitterActive) { return; }
        bEmitterActive = true;
        RefreshBeam();
        PlaySound(TEXT("Pulse"), BenchPoint(Level.Source));
        Notify(TEXT("发射器已开启，调整镜面即可实时改变光路。"));
    }
    else if (TargetName.StartsWith(TEXT("Receiver")))
    {
        const int32 Index = ParseTargetIndex(TargetName, TEXT("Receiver"), 0);
        if (ReceiverPowered.IsValidIndex(Index))
        {
            if (ReceiverPowered[Index]) { Notify(TEXT("接收器已点亮，切换光路后仍会保持。")); }
            else if (Level.ReceiverModes.IsValidIndex(Index))
            {
                Notify(FString::Printf(TEXT("接收器 %s  /  需要同档光束，能量至少 %d。"),
                    BandName(Level.ReceiverModes[Index]), Level.ReceiverNeed));
            }
            else { Notify(TEXT("接收器等待光束，需要至少两点能量。")); }
        }
    }
    else if (TargetName.StartsWith(TEXT("CrabTV")))
    {
        Notify(TEXT("电视屏幕里传来杂音。蟹潮从这里出现。"));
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
    const double Thickness = .59;
    const int32 Limit = FMath::Min(Complete + 1, Path.Num());
    bool bAmberBranch = false;
    for (int32 Index = 0; Index < Limit; ++Index)
    {
        bAmberBranch |= Index > 0 && Events[Index - 1].Type == EBeamEvent::Diversion;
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
        if (BeamHalos.IsValidIndex(Index) && BeamHalos[Index])
        {
            AActor* Halo = BeamHalos[Index];
            Halo->SetActorLocationAndRotation(Actor->GetActorLocation(), Actor->GetActorRotation());
            const double GlowWidth = bAmberBranch ? .0125 : .019;
            Halo->SetActorScale3D(FVector(Actor->GetActorScale3D().X, GlowWidth, GlowWidth));
            Halo->SetActorHiddenInGame(Amount < .005 || (Events.IsValidIndex(Index) && Events[Index].Type == EBeamEvent::Drain));
        }
    }
    if (Limit > 0)
    {
        const FVector Focus = BenchPoint(Path[Limit - 1].End);
        const bool bArrived = Complete == Path.Num();
        const bool bLit = bArrived && bPathSuccess;
        if (RefractionLight)
        {
            RefractionLight->SetActorLocation(Focus + FVector(0., 0., 5.));
            RefractionLight->PointLightComponent->SetVisibility(bLit);
        }
        for (int32 Index = 0; Index < FluxParticles.Num(); ++Index)
        {
            AActor* Spark = FluxParticles[Index];
            if (!Spark) { continue; }
            Spark->SetActorHiddenInGame(bArrived && !bLit);
            if (bArrived && !bLit) { continue; }
            const double Phase = FMath::Frac(ShotTime * 1.6 + Index / 6.);
            const double Angle = Index * 2.4 + ShotTime * 4.;
            const double Reach = (1. - Phase) * (bLit ? 8. : 3.);
            Spark->SetActorLocation(Focus + FVector(FMath::Cos(Angle) * Reach, FMath::Sin(Angle) * Reach, Reach * .7));
        }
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
        if (bPathSuccess && EndEvent.Type == EBeamEvent::Receiver)
        {
            const int32 ReceiverIndex = EndEvent.Index;
            if (ReceiverPowered.IsValidIndex(ReceiverIndex))
            {
                ReceiverPowered[ReceiverIndex] = true;
                UpdateReceiverSignals();
                if (AllReceiversPowered() && !SafetyRelay && !Level.bFinalLevel)
                {
                    if (!bUnlocked) { PlaySound(TEXT("Door"), Level.DoorCenter); }
                    bUnlocked = true;
                    SetSignal(LensMint);
                    Notify(FString::Printf(TEXT("接收器已点亮（能量 %d），出口已开启。"), EndEvent.Energy));
                }
                else if (AllReceiversPowered() && SafetyRelay && !bRelayConfirmed)
                {
                    ApplyMaterial(SafetyRelay, Amber);
                    Notify(Level.bFinalLevel ? TEXT("两路信号均已接通。到东侧检修控制台解除隔离。") :
                                               TEXT("两路冷库信号均已点亮。到东侧检修台确认出口联锁。"));
                }
                else if (!AllReceiversPowered())
                {
                    Notify(FString::Printf(TEXT("接收器 %s 已锁定。切换偏振片，重新调镜点亮另一路。"),
                                           BandName(PolarizerMode)));
                }
            }
        }
        else if (bPathSuccess)
        {
            if (!bUnlocked)
            {
                PlaySound(TEXT("Door"), Level.DoorCenter);
            }
            bUnlocked = true;
            SetSignal(LensMint);
            Notify(FString::Printf(TEXT("接收器已点亮（能量 %d），出口已开启。"), EndEvent.Energy));
        }
        else if (EndEvent.Type == EBeamEvent::Filtered)
        {
            Notify(FString::Printf(TEXT("%s 档光束照到了 %s 接收器。调整末端镜子，让字母一致。"),
                BandName(PolarizerMode), BandName(Level.ReceiverModes[EndEvent.Index])));
        }
        else if (EndEvent.Type == EBeamEvent::Receiver)
        {
            Notify(FString::Printf(TEXT("接收器能量为 %d，需要至少 %d。"), EndEvent.Energy, Level.ReceiverNeed));
        }
        else if (EndEvent.Type == EBeamEvent::Drain)
        {
            Notify(TEXT("光束进入带叉的吸收器。沿光束回看上一面可调镜。"));
        }
        else if (EndEvent.Energy <= 0)
        {
            Notify(TEXT("光束能量耗尽，请让光束经过晶体。"));
        }
        else
        {
            Notify(TEXT("光束未命中，请调整镜面角度。"));
        }
    }
    Processed = Complete;
}

void AAfterglowWorkshop::UpdateReflection(const FVector& Eye, const FVector& Forward)
{
    if (!MirrorBody) { return; }
    auto* Mesh = CastChecked<AStaticMeshActor>(MirrorBody)->GetStaticMeshComponent();
    const double HeightScale = 1. - .33 * CrouchBlend;
    const double Scale = MirrorBody->GetActorScale3D().X;
    MirrorBody->SetActorScale3D(FVector(Scale,Scale,Scale*HeightScale));
    const double Feet = -Mesh->GetStaticMesh()->GetBounds().GetBox().Min.Z * Scale * HeightScale;
    const FRotator Facing(0.,Yaw,0.);
    MirrorBody->SetActorLocationAndRotation(Motion.Position - Facing.Vector()*5.5 + FVector(0.,0.,Feet), Facing);
    if (!MirrorCapture || !ReflectionPanel || ReflectionPanel->IsHidden() || Eye.X >= 310. ||
        FVector::DistSquared(Eye, ReflectionPanel->GetActorLocation()) > FMath::Square(140.)) { return; }
    const FVector Mirror = ReflectionPanel->GetActorLocation();
    const FVector ReflectedEye(2. * Mirror.X - Eye.X, Eye.Y, Eye.Z);
    const double Distance = FMath::Max(2., Mirror.X - Eye.X);
    constexpr double PanelWidth = 43.;
    constexpr double PanelHeight = 62.;
    const double CenterRight = Eye.Y - Mirror.Y;
    const double CenterUp = Mirror.Z - Eye.Z;
    USceneCaptureComponent2D* Capture = MirrorCapture->GetCaptureComponent2D();
    Capture->CustomProjectionMatrix = FMatrix(
        FPlane(2. * Distance / PanelWidth, 0., 0., 0.),
        FPlane(0., 2. * Distance / PanelHeight, 0., 0.),
        FPlane(-2. * CenterRight / PanelWidth, -2. * CenterUp / PanelHeight, 0., 1.),
        FPlane(0., 0., .5, 0.));
    MirrorCapture->SetActorLocationAndRotation(ReflectedEye, FRotator(0., 180., 0.));
    Capture->CaptureSceneDeferred();
}

void AAfterglowWorkshop::DrawOverlay(const FVector& Eye, const FVector& Forward, const FVector& Up, const FString& TargetName)
{
    UpdateReflection(Eye, Forward);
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
            Text->SetTextRenderColor(bGrappleTargetReady ? FColor(100, 255, 198) :
                TargetName.IsEmpty() ? FColor::White : FColor(255, 204, 96));
        }
    }
    if (bHasHealthUi && !HudRoot.IsValid())
    {
        HealthUi.Draw(PC, CameraComp, Eye, Forward, Up, Yaw, Pitch, Health, false);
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
        Objective = TEXT("机体停止运转  /  按 Esc 选择重来");
    }
    else if (bWon)
    {
        Objective = FString::Printf(TEXT("%s 已完成"), *Level.HudTitle.ToUpper());
    }
    else if (bUnlocked)
    {
        Objective = TEXT("出口已开启  /  前往维修走廊");
    }
    else if (bFinalEncounter)
    {
        Objective = BossIntroTime > 0. ? TEXT("守塔巨蟹接近  /  空格跳过登场") :
            Waves.IsValid() && Waves->Crabs[0].Hp > 0
            ? (Waves->IsBossShielded() ? TEXT("巨蟹护甲闭合  /  跑离预警区") : TEXT("护甲已打开  /  射击巨蟹"))
            : TEXT("查看走廊入口旁的检修镜");
    }
    else if (bInstalled)
    {
        if (SplitterBlade && !AllReceiversPowered())
        {
            const int32 Destination = Level.ReceiverModes.IndexOfByKey(PolarizerMode);
            if (!bEmitterActive) { Objective = TEXT("启动发射器，分别接通 A、B 两路"); }
            else if (ReceiverPowered.IsValidIndex(Destination) && ReceiverPowered[Destination])
            {
                Objective = FString::Printf(TEXT("%s 已锁定，按 E 切换偏振片"), BandName(PolarizerMode));
            }
            else
            {
                Objective = FString::Printf(TEXT("让 %s 档光穿过晶体，送到 %s 接收器"),
                    BandName(PolarizerMode), BandName(PolarizerMode));
            }
        }
        else
        {
            Objective = TEXT("晶体已接入  /  点亮门的接收器");
        }
    }
    else if (InventoryCount() > 0)
    {
        Objective = FString::Printf(TEXT("携带 %d 颗  /  已装 %d/%d  /  %s"), InventoryCount(), InstalledCrystalCount(),
                                    Level.Sockets.Num(), Level.bFinalLevel ? TEXT("在台面靠近绿标按 E 安装") : TEXT("对准空槽按 E"));
    }
    else if (LevelNumber > 1)
    {
        Objective = TEXT("清除检修区精英  /  回收掉落晶体");
    }
    else
    {
        Objective = TEXT("前往北侧样本箱  /  首次取武器，再次取晶体");
    }
    if (bReinforcementActive) { Objective = TEXT("出口联锁已确认  /  清除冷库增援"); }
    else if (SafetyRelay && AllReceiversPowered() && !bRelayConfirmed)
    {
        const FVector ToRelay = SafetyRelay->GetActorLocation() - Motion.Position;
        const double AngleToRelay = NormalizeAngle(ToRelay.Rotation().Yaw - Yaw);
        const TCHAR* Direction = FMath::Abs(AngleToRelay) < 24. ? TEXT("前方") :
            FMath::Abs(AngleToRelay) > 155. ? TEXT("身后") : AngleToRelay < 0. ? TEXT("左侧") : TEXT("右侧");
        const TCHAR* RelayLabel = Level.bFinalLevel ? TEXT("隔离控制台") : TEXT("琥珀色出口控制台");
        Objective = FString::Printf(TEXT("%s  %s %.1f 米  /  靠近按 E"), RelayLabel,
                                    Direction, ToRelay.Size2D() / 100.);
    }
    if (Path.Num() > 0 && !(bUnlocked || bWon))
    {
        Objective += FString::Printf(TEXT("   /   光束能量 %d/%d"), Energy, Level.MaxEnergy);
    }

    FString Action;
    if (TargetName == TEXT("Selector"))
    {
        Action = PolarizerMode == EPolarizerMode::Divert
            ? TEXT("E  偏振片   B 分流 → A 直通") : TEXT("E  偏振片   A 直通 → B 分流");
    }
    else if (TargetName.StartsWith(TEXT("AmmoCache")))
    {
        Action = TEXT("E  拾取备用弹匣");
    }
    else if (TargetName == TEXT("SafetyRelay"))
    {
        Action = Level.bFinalLevel ? TEXT("E  解除隔离") : TEXT("E  确认出口联锁");
    }
    else if (TargetName == TEXT("SupplyCache"))
    {
        Action = TEXT("E  回收隐藏补给");
    }
    else if (TargetName == TEXT("ReflectionPanel"))
    {
        Action = TEXT("E  查看镜中的自己");
    }
    else if (TargetName == TEXT("LotteryOffer"))
    {
        const FString Reward = LotteryPtr.IsValid() ? LotteryPtr->Reward : FString();
        if (Reward == TEXT("M1911") || Reward == TEXT("RayGun"))
        {
            Action = FString::Printf(TEXT("E  装备 %s"), *RewardDisplayName(Reward).ToUpper());
        }
        else
        {
            Action = Reward == TEXT("Crystal") ? TEXT("E  拾取晶体") : TEXT("E  查看玩具熊");
        }
    }
    else if (LevelNumber == 1 && TargetName == TEXT("SampleBox") && LotteryPtr.IsValid())
    {
        Action = Level.bFinalLevel && LotteryPtr->DrawCount > 0 ? TEXT("E  取出任务晶体") : TEXT("E  打开补给箱");
    }
    else if (Afterglow::IsBoxName(TargetName))
    {
        Action = TEXT("E  打开箱子");
    }
    else if (TargetName.StartsWith(TEXT("Mirror")))
    {
        const int32 Index = ParseTargetIndex(TargetName, TEXT("Mirror"), 0);
        Action = FString::Printf(TEXT("E  旋转镜面 %d"), Index + 1);
        if (Level.LinkedMirrors.IsValidIndex(Index))
        {
            bool bFirst = true;
            for (const int32 Other : Level.LinkedMirrors[Index])
            {
                Action += FString::Printf(TEXT("%s%d"), bFirst ? TEXT("   联动 ") : TEXT(" + "), Other + 1);
                bFirst = false;
            }
        }
    }
    else if (TargetName.StartsWith(TEXT("Crystal")))
    {
        const int32 Index = ParseTargetIndex(TargetName, TEXT("Crystal"), 0);
        Action = FString::Printf(TEXT("E  拾取晶体 %d"), Index + 1);
    }
    else if (TargetName == TEXT("Emitter"))
    {
        Action = bEmitterActive ? TEXT("发射器运行中  /  调整镜面可改变光路") : TEXT("E  开启发射器");
    }
    else if (TargetName.StartsWith(TEXT("Receiver")))
    {
        const int32 Index = ParseTargetIndex(TargetName, TEXT("Receiver"), 0);
        Action = Level.ReceiverModes.IsValidIndex(Index)
            ? FString::Printf(TEXT("E  查看 %s 接收器"), BandName(Level.ReceiverModes[Index]))
            : TEXT("E  查看接收器");
    }
    else if (TargetName.StartsWith(TEXT("CrabTV")))
    {
        Action = TEXT("E  查看电视");
    }
    else if (TargetName == TEXT("ShiftLog"))
    {
        Action = TEXT("E  阅读值班记录");
    }
    else if (TargetName.StartsWith(TEXT("Socket")))
    {
        const int32 Index = ParseTargetIndex(TargetName, TEXT("Socket"), 0);
        if (CrystalInstalled.IsValidIndex(Index) && CrystalInstalled[Index])
        {
            Action = FString::Printf(TEXT("插槽 %d  /  已安装"), Index + 1);
        }
        else if (InventoryCount() > 0)
        {
            Action = FString::Printf(TEXT("E  将晶体装入插槽 %d"), Index + 1);
        }
        else
        {
            Action = FString::Printf(TEXT("插槽 %d  /  需要晶体"), Index + 1);
        }
    }

    const FString NoteText = NoteTime > 0. ? Note : FString(TEXT("[ H ]  提示     /     [ Ctrl+H ]  复位     /     [ Esc ]  暂停"));
    if (HudShield.IsValid()) { HudShield->SetPercent(float(Shield) / MaxShield); }
    if (HudBattery.IsValid()) { HudBattery->SetPercent(BatteryTime > 0. ? float(1. - BatteryTime / 3.) : 0.f); }
    if (HudTactical.IsValid()) { HudTactical->SetPercent(float(1. - TacticalCooldown / 7.)); }
    if (HudCombat.IsValid())
    {
        FString Combat;
        if (Waves.IsValid() && Waves->bBossFight && Waves->Crabs[0].Hp > 0)
        {
            if (Waves->Crabs[0].Hp <= FCrabWaves::BossMaxHp/2) { Combat = TEXT("过载  /  "); }
            Combat += Waves->IsBossShielded() ? TEXT("守塔巨蟹 · 护甲闭合   ") : TEXT("守塔巨蟹 · 核心暴露   ");
        }
        if (HitFeedbackTime > 0.) { Combat += HitFeedback; }
        if (DirectionTime > 0.) { Combat += FString::Printf(TEXT("   受击 %s"), *DamageDirection); }
        if (Waves.IsValid() && Waves->IsSlamWarning()) { Combat += TEXT("   离开下砸区域"); }
        if (Waves.IsValid() && Waves->IsSpecialVisible())
        {
            Combat += Waves->BossAttack == FCrabWaves::EBossAttack::Beam
                ? TEXT("   横移躲开切割光束") : TEXT("   跳过贴地冲击波");
        }
        HudCombat->SetText(FText::FromString(Health > 0 && !bWon ? Combat : FString()));
    }
    if (HudHealth.IsValid()) { HudHealth->SetPercent(float(Health) / MAX_HEALTH); }
    if (HudGroundSpeed.IsValid()) { HudGroundSpeed->SetPercent(float(FMath::Clamp(MeasuredGroundSpeed / SPEED, 0., 1.))); }
    if (HudBoss.IsValid())
    {
        const int32 BossHp = bFinalEncounter && Waves.IsValid() ? Waves->Crabs[0].Hp : 0;
        HudBoss->SetVisibility(Health > 0 && BossHp > 0 ? EVisibility::HitTestInvisible : EVisibility::Collapsed);
        HudBoss->SetPercent(float(BossHp) / FCrabWaves::BossMaxHp);
    }
    if (HudReadout.IsValid())
    {
        const FString Weapon = LotteryPtr.IsValid() ? LotteryPtr->Equipped : FString();
        const FString WeaponReadout = Weapon.IsEmpty() ? TEXT("待装备") : RewardDisplayName(Weapon);
        if (HudAmmoLarge.IsValid())
        {
            const FString AmmoLine = Weapon.IsEmpty() ? FString(TEXT("—")) :
                FString::Printf(TEXT("%02d / %02d"), Ammo.FindRef(Weapon), ReserveAmmo.FindRef(Weapon));
            HudAmmoLarge->SetText(FText::FromString(AmmoLine));
        }
        HudReadout->SetText(FText::FromString(WeaponReadout +
            (ReloadTime > 0. ? TEXT("    换弹中") : TEXT("    R 换弹")) +
            FString::Printf(TEXT("   4 电池 ×%d%s"), Batteries, BatteryTime > 0. ? TEXT("  充能中") : TEXT(""))));
    }
    if (Action.IsEmpty() && !NearbySocket().IsEmpty())
    {
        Action = TEXT("E  安装至最近的空槽");
    }
    if (DefeatBanner.IsValid())
    {
        DefeatBanner->SetVisibility(Health <= 0 ? EVisibility::HitTestInvisible : EVisibility::Collapsed);
    }
    if (HudOptics.IsValid())
    {
        const bool bTuning = Health > 0 && !bWon && bInstalled && NumReceiversPowered() < Level.Receivers.Num();
        HudOptics->SetVisibility(bTuning ? EVisibility::HitTestInvisible : EVisibility::Collapsed);
        if (bTuning)
        {
            FString Diagram;
            if (SplitterBlade)
            {
                Diagram = PolarizerMode == EPolarizerMode::Divert ? TEXT("B 分流") : TEXT("A 直通");
                Diagram += TEXT("\n");
                HudOptics->SetColorAndOpacity(PolarizerMode == EPolarizerMode::Divert
                    ? FLinearColor(1.f,.68f,.23f) : FLinearColor(.32f,.94f,1.f));
            }
            for (int32 I = 0; I < Orientation.Num(); ++I)
            {
                Diagram += FString::Printf(TEXT("%d %c   "), I + 1, Orientation[I] ? 92 : 47);
            }
            HudOptics->SetText(FText::FromString(Diagram));
        }
    }
    if (HudCompass.IsValid())
    {
        static const TCHAR* Compass[] = { TEXT("北"), TEXT("东北"), TEXT("东"), TEXT("东南"),
            TEXT("南"), TEXT("西南"), TEXT("西"), TEXT("西北") };
        const int32 Degrees = FMath::RoundToInt(FRotator::ClampAxis(Yaw)) % 360;
        const int32 Sector = ((Degrees + 22) / 45) % 8;
        HudCompass->SetText(FText::FromString(FString::Printf(TEXT("%s    |    %s   ·   %03d°   %s   ·   %s"),
            *Level.HudTitle, Compass[(Sector+7)%8], Degrees, Compass[Sector], Compass[(Sector+1)%8])));
    }
    if (HudObjective.IsValid()) { HudObjective->SetText(FText::FromString(Objective)); }
    if (HudZoneData.IsValid())
    {
        const FString Data = FString::Printf(TEXT("接收器  %d/%d    晶体  %d/%d"), NumReceiversPowered(),
            Level.Receivers.Num(), InstalledCrystalCount(), Level.Sockets.Num());
        HudZoneData->SetText(FText::FromString(Data));
    }
    if (HudActionCard.IsValid() && HudActionText.IsValid())
    {
        HudActionCard->SetVisibility(Action.IsEmpty() ? EVisibility::Collapsed : EVisibility::HitTestInvisible);
        HudActionText->SetText(FText::FromString(Action));
    }
    if (HudPrompt.IsValid()) { HudPrompt->SetText(FText::FromString(NoteText)); }
    if (HudSubtitlePanel.IsValid())
    {
        const bool bShowStory = Story.IsValid() && Story->bVisible;
        HudSubtitlePanel->SetVisibility(bShowStory ? EVisibility::HitTestInvisible : EVisibility::Collapsed);
        HudSubtitle->SetText(bShowStory ? FText::FromString(Story->CurrentLine) : FText::GetEmpty());
    }
}

// ====================================================================== campaign flow, menus and persistence
void AAfterglowWorkshop::LoadProgress()
{
    if (SaveData)
    {
        return;
    }
    if (UGameplayStatics::DoesSaveGameExist(SAVE_SLOT, 0))
    {
        SaveData = Cast<UAfterglowSaveGame>(UGameplayStatics::LoadGameFromSlot(SAVE_SLOT, 0));
    }
    if (!SaveData)
    {
        SaveData = Cast<UAfterglowSaveGame>(UGameplayStatics::CreateSaveGameObject(UAfterglowSaveGame::StaticClass()));
    }
    EnsureProgressArrays();
}

void AAfterglowWorkshop::EnsureProgressArrays()
{
    if (!SaveData)
    {
        return;
    }
    const int32 Count = NumLevels();
    if (SaveData->BestTimes.Num() < Count) { SaveData->BestTimes.SetNum(Count); }
    if (SaveData->BestRanks.Num() < Count) { SaveData->BestRanks.SetNum(Count); }
    if (SaveData->Completed.Num() < Count) { SaveData->Completed.SetNum(Count); }
    while (SaveData->BestRanks.Num() > Count) { SaveData->BestRanks.Pop(); }
    if (SaveData->BestTimes.Num() > Count) { SaveData->BestTimes.SetNum(Count); }
    if (SaveData->Completed.Num() > Count) { SaveData->Completed.SetNum(Count); }
    SaveData->UnlockedLevel = FMath::Clamp(SaveData->UnlockedLevel, 1, Count);
    SaveData->CurrentLevel = FMath::Clamp(SaveData->CurrentLevel, 1, Count);
    SaveData->LookIndex = FMath::Clamp(SaveData->LookIndex, 0, 7);
}

void AAfterglowWorkshop::SaveProgress()
{
    if (!SaveData || bSelfTestMode)
    {
        return;
    }
    UGameplayStatics::SaveGameToSlot(SaveData, SAVE_SLOT, 0);
}

void AAfterglowWorkshop::RecordLevelStarted(int32 InLevel)
{
    if (bSelfTestMode)
    {
        return;
    }
    LoadProgress();
    if (!SaveData)
    {
        return;
    }
    SaveData->bHasProgress = true;
    SaveData->CurrentLevel = FMath::Clamp(InLevel, 1, NumLevels());
    SaveData->UnlockedLevel = FMath::Max(SaveData->UnlockedLevel, SaveData->CurrentLevel);
    SaveData->LookPercent = FMath::Clamp(LookIndex, 10, 300);
    SaveProgress();
}

void AAfterglowWorkshop::RecordLevelComplete()
{
    if (bSelfTestMode)
    {
        return;
    }
    LoadProgress();
    if (!SaveData)
    {
        return;
    }
    const int32 Index = LevelNumber - 1;
    if (!SaveData->Completed.IsValidIndex(Index))
    {
        return;
    }
    SaveData->bHasProgress = true;
    SaveData->Completed[Index] = true;
    const float RecordTime = static_cast<float>(FMath::Max(0., LevelTime));
    if (SaveData->BestTimes[Index] <= 0.f || RecordTime < SaveData->BestTimes[Index])
    {
        SaveData->BestTimes[Index] = RecordTime;
        SaveData->BestRanks[Index] = MakeRank(Level, LevelTime);
    }
    const int32 Next = FMath::Min(LevelNumber + 1, NumLevels());
    SaveData->UnlockedLevel = FMath::Max(SaveData->UnlockedLevel, Next);
    SaveData->CurrentLevel = FMath::Max(SaveData->CurrentLevel, Next);
    SaveData->LookPercent = FMath::Clamp(LookIndex, 10, 300);
    SaveProgress();
}

void AAfterglowWorkshop::ShowMainMenu()
{
    if (!World || !PC)
    {
        return;
    }
    LoadProgress();
    EnsureProgressArrays();
    CloseMenu();

    FAfterglowMenuModel Model;
    Model.Type = EAfterglowMenuType::Main;
    Model.Level = 1;
    Model.NumLevels = NumLevels();
    Model.CurrentLevel = SaveData ? SaveData->CurrentLevel : 1;
    Model.UnlockedLevel = SaveData ? SaveData->UnlockedLevel : 1;
    Model.bHasProgress = SaveData && SaveData->bHasProgress;
    if (SaveData)
    {
        Model.BestTimes = SaveData->BestTimes;
        Model.BestRanks = SaveData->BestRanks;
        Model.Completed = SaveData->Completed;
    }
    Model.LookIndex = LookIndex;

    FAfterglowMenuActions Actions;
    Actions.StartLevel = [this](int32 InLevel) { DeferMenuAction([this, InLevel]() { OpenLevelForLevel(InLevel); }); };
    Actions.Continue = [this]() { DeferMenuAction([this]() { ContinueGame(); }); };
    Actions.Quit = [this]() { DeferMenuAction([this]() { QuitGame(); }); };
    Actions.SetLookIndex = [this](int32 InIndex) { SetLookIndex(InIndex, true); };

    Menu = FAfterglowMenu::Show(PC, Model, MoveTemp(Actions), false);
    if (!Menu.IsValid())
    {
        UE_LOG(LogTemp, Warning, TEXT("Afterglow: main menu unavailable"));
        bMenuOpen = false;
        return;
    }
    bMenuOpen = true;
    ActiveMenu = EAfterglowMenuType::Main;
    SetGameInput(false);
}

void AAfterglowWorkshop::ShowPauseMenu()
{
    if (!World || !PC || bMenuOpen || bSelfTestMode)
    {
        return;
    }

    FAfterglowMenuModel Model;
    Model.Type = EAfterglowMenuType::Pause;
    Model.Level = LevelNumber;
    Model.NumLevels = NumLevels();
    Model.bHasProgress = true;
    Model.LookIndex = LookIndex;

    FAfterglowMenuActions Actions;
    Actions.Resume = [this]() { DeferMenuAction([this]() { CloseMenu(); SetGameInput(true); }); };
    Actions.Restart = [this]() { DeferMenuAction([this]() { RestartLevel(); }); };
    Actions.MainMenu = [this]() { DeferMenuAction([this]() { ReturnToMainMenu(); }); };
    Actions.Quit = [this]() { DeferMenuAction([this]() { QuitGame(); }); };
    Actions.SetLookIndex = [this](int32 InIndex) { SetLookIndex(InIndex, true); };

    Menu = FAfterglowMenu::Show(PC, Model, MoveTemp(Actions), true);
    if (!Menu.IsValid())
    {
        UE_LOG(LogTemp, Warning, TEXT("Afterglow: pause menu unavailable"));
        return;
    }
    bMenuOpen = true;
    ActiveMenu = EAfterglowMenuType::Pause;
    SetGameInput(false);
}

void AAfterglowWorkshop::ShowResultsMenu()
{
    if (!World || !PC || bMenuOpen || bSelfTestMode)
    {
        return;
    }
    LoadProgress();
    EnsureProgressArrays();
    bResultsShown = true;

    FString FinalLine = LevelNumber == 1
        ? TEXT("走廊的脚灯一盏接一盏亮起。门后传来低温样本库的制冷声。")
        : TEXT("两束光接通了远处的线路。主控信号塔回了一声，像在确认还有谁醒着。");
    if (Level.bFinalLevel)
    {
        for (const FLevelStoryBeat& Beat : Level.StoryOverrides)
        {
            if (Beat.Beat == Level.ExitBeat)
            {
                FinalLine = Beat.Text;
                break;
            }
        }
    }

    const int32 Minutes = static_cast<int32>(FMath::Max(0., LevelTime)) / 60;
    const double Remainder = FMath::Max(0., LevelTime) - Minutes * 60.;

    FAfterglowMenuModel Model;
    Model.Type = EAfterglowMenuType::Results;
    Model.Level = LevelNumber;
    Model.NumLevels = NumLevels();
    Model.CurrentLevel = LevelNumber;
    Model.UnlockedLevel = SaveData ? SaveData->UnlockedLevel : LevelNumber;
    Model.bHasProgress = true;
    Model.TimeText = FString::Printf(TEXT("%02d:%05.2f"), Minutes, Remainder);
    Model.Rank = LastRank.IsEmpty() ? MakeRank(Level, LevelTime) : LastRank;
    Model.Energy = LastEnergy;
    Model.MaxEnergy = Level.MaxEnergy;
    Model.FinalLine = FinalLine;
    Model.LookIndex = LookIndex;
    if (SaveData)
    {
        Model.BestTimes = SaveData->BestTimes;
        Model.BestRanks = SaveData->BestRanks;
        Model.Completed = SaveData->Completed;
    }

    FAfterglowMenuActions Actions;
    Actions.NextLevel = [this]() { DeferMenuAction([this]() { OpenLevelForLevel(FMath::Min(LevelNumber + 1, NumLevels())); }); };
    Actions.Restart = [this]() { DeferMenuAction([this]() { RestartLevel(); }); };
    Actions.MainMenu = [this]() { DeferMenuAction([this]() { ReturnToMainMenu(); }); };
    Actions.Quit = [this]() { DeferMenuAction([this]() { QuitGame(); }); };

    Menu = FAfterglowMenu::Show(PC, Model, MoveTemp(Actions), false);
    if (!Menu.IsValid())
    {
        UE_LOG(LogTemp, Warning, TEXT("Afterglow: results menu unavailable"));
        bMenuOpen = false;
        return;
    }
    bMenuOpen = true;
    ActiveMenu = EAfterglowMenuType::Results;
    SetGameInput(false);
}

void AAfterglowWorkshop::CloseMenu()
{
    if (Menu.IsValid())
    {
        Menu->Close();
        Menu.Reset();
    }
    bMenuOpen = false;
}

void AAfterglowWorkshop::DeferMenuAction(TFunction<void()> Action)
{
    PendingMenuAction = MoveTemp(Action);
}

void AAfterglowWorkshop::SetGameInput(bool bGame)
{
    bGameActive = bGame;
    if (HudRoot.IsValid()) { HudRoot->SetVisibility(bGame ? EVisibility::HitTestInvisible : EVisibility::Collapsed); }
    if (!World || !PC)
    {
        return;
    }
    if (bGame)
    {
        UGameplayStatics::SetGamePaused(World, false);
        FInputModeGameOnly Mode;
        Mode.SetConsumeCaptureMouseDown(true);
        PC->SetInputMode(Mode);
        PC->SetShowMouseCursor(false);
    }
    else
    {
        UGameplayStatics::SetGamePaused(World, true);
        PC->SetShowMouseCursor(true);
        if (Menu.IsValid() && Menu->GetRoot().IsValid())
        {
            FInputModeUIOnly Mode;
            Mode.SetWidgetToFocus(Menu->GetRoot());
            Mode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
            PC->SetInputMode(Mode);
        }
        else
        {
            FInputModeGameAndUI Mode;
            Mode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
            Mode.SetHideCursorDuringCapture(false);
            PC->SetInputMode(Mode);
        }
    }
    PreviousKeys.Reset();
}

void AAfterglowWorkshop::OpenLevelForLevel(int32 InLevel)
{
    if (!World || !PC)
    {
        return;
    }
    const int32 Target = FMath::Clamp(InLevel, 1, NumLevels());
    CloseMenu();
    bGameActive = false;
    UGameplayStatics::SetGamePaused(World, false);
    PC->SetInputMode(FInputModeGameOnly());
    PC->SetShowMouseCursor(false);
    if (PC->PlayerCameraManager)
    {
        PC->PlayerCameraManager->StartCameraFade(0.f, 1.f, .5f, FLinearColor::Black, false, true);
    }
    FTimerHandle TravelTimer;
    World->GetTimerManager().SetTimer(TravelTimer, FTimerDelegate::CreateWeakLambda(this, [this, Target]()
    {
        RequestFlow(false, Target);
        UGameplayStatics::OpenLevel(World, FName(*MapForLevel(Target)), true);
    }), .52f, false);
}

void AAfterglowWorkshop::PreloadAdjacentRoom()
{
    if (LevelNumber >= NumLevels() || AdjacentRoom) { return; }
    bool bLoaded = false;
    const FVector At(RoomStride, 0., 0.);
    AdjacentRoom = ULevelStreamingDynamic::LoadLevelInstance(World, MapForLevel(LevelNumber + 1),
        At, FRotator::ZeroRotator, bLoaded);
    if (!bLoaded) { AdjacentRoom = nullptr; }
}

bool AAfterglowWorkshop::IsAdjacentRoomReady() const
{
    if (!AdjacentRoom || !AdjacentRoom->IsLevelVisible()) { return false; }
    ULevel* Loaded = AdjacentRoom->GetLoadedLevel();
    if (!Loaded) { return false; }
    for (AActor* Actor : Loaded->Actors)
    {
        if (!IsValid(Actor) || Actor->IsHidden() || !Actor->ActorHasTag(TEXT("CampaignEntryDeck"))) { continue; }
        const FSeg Deck = FixtureBounds(Actor, TEXT("CampaignEntryDeck"));
        return Deck.Lo.X < RoomHandoffX && Deck.Hi.X > CorridorEnd &&
            Deck.Lo.Y <= 20.01 && Deck.Hi.Y >= 99.99 && FMath::IsNearlyZero(Deck.Hi.Z, .05);
    }
    return false;
}

void AAfterglowWorkshop::CrossIntoAdjacentRoom()
{
    if (!IsAdjacentRoomReady()) { bResultsShown = false; return; }
    FActorSpawnParameters Params;
    Params.ObjectFlags = RF_Transient;
    AAfterglowWorkshop* NewRoom = World->SpawnActor<AAfterglowWorkshop>(FVector::ZeroVector, FRotator::ZeroRotator, Params);
    if (!NewRoom) { bResultsShown = false; return; }
    Handoff.Level = LevelNumber + 1;
    Handoff.Weapons = CarriedWeapons;
    Handoff.Equipped = LotteryPtr.IsValid() ? LotteryPtr->Equipped : FString();
    Handoff.bWalkThrough = true;
    const FVector OriginShift(RoomStride, 0., 0.);
    Handoff.Motion = Motion;
    Handoff.RunDrive = RunDrive;
    Handoff.Motion.Position -= OriginShift;
    Handoff.Motion.PumpStart -= OriginShift;
    Handoff.Motion.PumpEnd -= OriginShift;
    Handoff.StableFeet = LastStableFeet - OriginShift;
    const double IncomingWall = RoomStride - 330.;
    for (FSeg Solid : Solids())
    {
        if (Solid.Lo.X >= IncomingWall) { continue; }
        Solid.Hi.X = FMath::Min(Solid.Hi.X, IncomingWall);
        Solid.Lo -= OriginShift;
        Solid.Hi -= OriginShift;
        Handoff.PreviousRoomSolids.Add(MoveTemp(Solid));
    }
    Handoff.Yaw = Yaw;
    Handoff.Pitch = Pitch;
    // The previous map stays visible through the doorway. Retire its first-person meshes.
    if (LotteryPtr)
    {
        for (const auto& Weapon : LotteryPtr->Held)
        {
            if (IsValid(Weapon.Value)) { Weapon.Value->SetActorHiddenInGame(true); }
        }
    }
    NewRoom->SaveData = SaveData;
    NewRoom->RoomLevel = AdjacentRoom->GetLoadedLevel();
    NewRoom->StreamedLevelNumber = Handoff.Level;
    RequestFlow(false, Handoff.Level);
    SetActorTickEnabled(false);
    World->SetNewWorldOrigin(World->OriginLocation + FIntVector(RoomStride, 0, 0));
    // Rebasing moves the light proxies without refreshing cached GPU scene light positions in UE 5.8.
    for (TActorIterator<ALight> It(World); It; ++It)
    {
        if (ULightComponent* Light = It->GetLightComponent(); Light && Light->IsRegistered())
        {
            Light->MarkRenderStateDirty();
        }
    }
    NewRoom->InitSession(PC);
    for (const TWeakObjectPtr<AActor>& Actor : RuntimeRoomActors)
    {
        if (Actor.IsValid()) { Actor->Destroy(); }
    }
    Destroy();
}

void AAfterglowWorkshop::ContinueGame()
{
    LoadProgress();
    const int32 Target = SaveData ? FMath::Clamp(SaveData->CurrentLevel, 1, NumLevels()) : 1;
    OpenLevelForLevel(Target);
}

void AAfterglowWorkshop::RestartLevel()
{
    CloseMenu();
    ResetSession();
    SetGameInput(true);
}

void AAfterglowWorkshop::ReturnToMainMenu()
{
    CloseMenu();
    if (!World)
    {
        return;
    }
    UGameplayStatics::SetGamePaused(World, false);
    RequestFlow(true, 1);
    UGameplayStatics::OpenLevel(World, FName(*MapForLevel(1)), true);
}

void AAfterglowWorkshop::QuitGame()
{
    if (World && PC)
    {
        UKismetSystemLibrary::QuitGame(World, PC, EQuitPreference::Quit, false);
    }
}

void AAfterglowWorkshop::SetLookIndex(int32 NewIndex, bool bSave)
{
    if (!SaveData)
    {
        LoadProgress();
    }
    LookIndex = FMath::Clamp(NewIndex, 10, 300);
    if (SaveData)
    {
        SaveData->LookPercent = LookIndex;
        if (bSave)
        {
            SaveProgress();
        }
    }
    if (Menu.IsValid())
    {
        Menu->UpdateLook(LookIndex, 0);
    }
}

bool AAfterglowWorkshop::AllReceiversPowered() const
{
    if (Level.Receivers.Num() == 0 || ReceiverPowered.Num() != Level.Receivers.Num())
    {
        return false;
    }
    for (const bool bPowered : ReceiverPowered)
    {
        if (!bPowered)
        {
            return false;
        }
    }
    return true;
}

bool AAfterglowWorkshop::AllCrystalsInstalled() const
{
    if (Level.Sockets.Num() == 0 || CrystalInstalled.Num() != Level.Sockets.Num())
    {
        return false;
    }
    for (const bool bCrystal : CrystalInstalled)
    {
        if (!bCrystal)
        {
            return false;
        }
    }
    return true;
}

int32 AAfterglowWorkshop::NumReceiversPowered() const
{
    int32 Count = 0;
    for (const bool bPowered : ReceiverPowered)
    {
        Count += bPowered ? 1 : 0;
    }
    return Count;
}

int32 AAfterglowWorkshop::InstalledCrystalCount() const
{
    int32 Count = 0;
    for (const bool bCrystal : CrystalInstalled)
    {
        Count += bCrystal ? 1 : 0;
    }
    return Count;
}

FString AAfterglowWorkshop::LooseCrystalLabel(int32 Index) const
{
    return Index == 0 ? FString(TEXT("HiddenCrystal")) : FString::Printf(TEXT("LooseCrystal%d"), Index);
}

FString AAfterglowWorkshop::InstalledCrystalLabel(int32 Index) const
{
    return Index == 0 ? FString(TEXT("InstalledCrystal")) : FString::Printf(TEXT("InstalledCrystal%d"), Index);
}

FString AAfterglowWorkshop::SocketBaseLabel(int32 Index) const
{
    return Index == 0 ? FString(TEXT("SocketBase")) : FString::Printf(TEXT("Socket%dBase"), Index);
}

FString AAfterglowWorkshop::SocketRingLabel(int32 Index) const
{
    return Index == 0 ? FString(TEXT("SocketRing")) : FString::Printf(TEXT("Socket%dRing"), Index);
}

FString AAfterglowWorkshop::ReceiverLensLabel(int32 Index) const
{
    return Index == 0 ? FString(TEXT("ReceiverLens")) : FString::Printf(TEXT("ReceiverLens%d"), Index);
}

FString AAfterglowWorkshop::MirrorLabel(int32 Index) const
{
    return FString::Printf(TEXT("Mirror%d"), Index);
}

// ====================================================================== self test
void AAfterglowWorkshop::RunSelfTest()
{
    const bool bPreviousSelfTestMode = bSelfTestMode;
    bSelfTestMode = true;
    int32 Passed = 0, Total = 0;
    FString Report;
    auto Check = [&](bool bCondition, const TCHAR* Name)
    {
        ++Total;
        if (bCondition) { ++Passed; Report += FString::Printf(TEXT("PASS %s\n"), Name); }
        else { Report += FString::Printf(TEXT("FAIL %s\n"), Name); }
    };

    if (LevelNumber > 1)
    {
        const FLevelConfig& Config = Level;
        Check(bInitialized, TEXT("session.initialized"));
        Check(PC != nullptr, TEXT("pc.valid"));
        Check(World != nullptr, TEXT("world.valid"));
        Check(Actors.Num() > 400, TEXT("actors.resolved"));
        Check(Config.Receivers.Num() == 2, TEXT("campaign.multi_receiver"));
        bool bMarked = DrainCaps.Num() == Config.Drains.Num();
        for (int32 I = 0; I < Config.Drains.Num() && bMarked; ++I)
        {
            const FVector MarkerPos = BenchPoint(Config.Drains[I]) + FVector(0.,0.,3.);
            bMarked &= DrainCaps[I] && !DrainCaps[I]->IsHidden() &&
                       DrainCaps[I]->GetActorLocation().Equals(MarkerPos, .01);
        }
        Check(bMarked, TEXT("optics.absorbers_marked_at_trace_positions"));
        Check(Config.Sockets.Num() == Config.CrystalPickups.Num(), TEXT("campaign.crystal_count"));
        Check(Config.Sockets.Num() >= 1, TEXT("campaign.socket_count"));
        Check(AmmoCaches.Num() == 2 && SupplyCache == nullptr, TEXT("campaign.two_field_ammo_supplies"));

        ResetSession();
        Check(Motion.Position.Equals(Config.Spawn, .01) && InventoryCount() == 0 && !bInstalled && !bUnlocked,
              TEXT("campaign.reset.initial"));

        FMotion Climb;
        Climb.Position = Config.Spawn;
        const double ApproachX = Level.bFinalLevel ? -39. : 108.;
        const TArray<FSeg> RouteSolids = Solids();
        Check(!GetActorByLabel(TEXT("LotteryCasing")) && !GetActorByLabel(TEXT("InstrumentLow")) &&
              !RouteSolids.ContainsByPredicate([](const FSeg& Seg)
              { return Seg.Name.StartsWith(TEXT("Shelf")) || Seg.Name.StartsWith(TEXT("Instrument")) || Seg.Name == TEXT("SampleBox"); }),
              TEXT("campaign.no_obsolete_shelf"));
        auto WalkTo = [&](FMotion& TestMotion, FVector2D Goal, bool bJump)
        {
            for (int32 Frame = 0; Frame < 650; ++Frame)
            {
                const FVector Delta(Goal.X - TestMotion.Position.X, Goal.Y - TestMotion.Position.Y, 0.);
                if (Delta.Size2D() < 1.2 && TestMotion.Grounded) { return true; }
                bool bLaunch = false;
                TestMotion.Step(.01, Delta.Size2D() < 1.2 ? 0. : 1., 0., Delta.Rotation().Yaw,
                                bJump && Frame == 0, RouteSolids, nullptr, bLaunch);
            }
            Report += FString::Printf(TEXT("  blocked at %s, goal %s\n"), *TestMotion.Position.ToString(), *Goal.ToString());
            const FVector Direction = FVector(Goal.X - TestMotion.Position.X, Goal.Y - TestMotion.Position.Y, 0.).GetSafeNormal();
            for (const FSeg& Obstacle : RouteSolids)
            {
                if (IntersectsBody(TestMotion.Position + Direction * 2., Obstacle.Lo, Obstacle.Hi))
                {
                    Report += FString::Printf(TEXT("  blocked by %s\n"), *Obstacle.Name);
                }
            }
            return false;
        };
        const TArray<FVector2D> MainRoute = Level.bFinalLevel
            ? TArray<FVector2D>{{-176., 60.}, {-176., -216.}, {ApproachX, -216.}}
            : TArray<FVector2D>{{-258., 60.}, {-258., -366.}, {255., -366.}, {255., -215.}, {ApproachX, -215.}};
        bool bRouteClear = true;
        for (const FVector2D Goal : MainRoute)
        {
            if (!WalkTo(Climb, Goal, false)) { bRouteClear = false; break; }
        }
        Check(bRouteClear, TEXT("campaign.entrance_to_stairs"));
        for (const double Y : {-178., -142., -106., -74.})
        {
            if (!WalkTo(Climb, {ApproachX, Y}, true)) { break; }
        }
        Check(Climb.Grounded && FMath::IsNearlyEqual(Climb.Position.Z, 92., .2), TEXT("campaign.climb_to_bench"));
        const FVector2D ArenaAccess(Level.bFinalLevel ? 218. : 255., -215.);
        Check(WalkTo(Climb, {ApproachX, -215.}, false) && WalkTo(Climb, ArenaAccess, false)
              && Climb.Grounded && FMath::IsNearlyZero(Climb.Position.Z, .2),
              TEXT("campaign.bench_return_to_combat_floor"));

        auto UseAt = [&](FVector Feet, FVector Aim, const FString& ExpectedName)
        {
            const FVector Eye = Feet + FVector(0., 0., EYE_HEIGHT);
            const FRotator LookAt = (Aim - Eye).Rotation();
            Motion.Position = Feet;
            Motion.VerticalSpeed = 0.;
            Yaw = LookAt.Yaw;
            Pitch = LookAt.Pitch;
            bool bClear = true;
            for (const FSeg& Solid : Solids())
            {
                if (IntersectsBody(Feet, Solid.Lo, Solid.Hi)) { bClear = false; break; }
            }
            const FString Hit = Target(Eye, (Aim - Eye).GetSafeNormal(), Solids());
            Check(bClear && Hit == ExpectedName, *FString::Printf(TEXT("campaign.aim.%s"), *ExpectedName));
            StepTick(.016, TSet<FKey>{ EKeys::E }, {}, FVector2D::ZeroVector);
            StepTick(.016, {}, {}, FVector2D::ZeroVector);
        };
        Check(Waves.IsValid() && InventoryCount() == 0, TEXT("campaign.crystals_locked_before_combat"));
        UpdateEncounter(.016, Solids());
        Check(Waves.IsValid() && Waves->bEliteEncounter && Waves->EliteCount == Config.Sockets.Num(),
              TEXT("campaign.elite_spawn"));
        if (Waves.IsValid())
        {
            const int32 ShieldBefore = Shield;
            Check(Waves->Crabs[0].State == ECrabState::Launch && Waves->Crabs[0].Position.Z < 0. &&
                NestDoors.Num() == NestLocations.Num() * 2, TEXT("campaign.emerges_from_nest"));
            const FVector Guard = Waves->Crabs[0].Landing;
            const FVector PlayerInLane = Guard + FVector(0., -51., 0.);
            const TArray<FSeg> EmptyLane;
            bool bCleared = false;
            for (int32 Frame = 0; Frame < 47; ++Frame)
            {
                Waves->Step(.05, PlayerInLane, EmptyLane, false, bCleared);
            }
            Check(Shield < ShieldBefore && Health == MAX_HEALTH, TEXT("campaign.elite_burst_absorbed_by_shield"));
            Waves->Rounds.Reset();
            const int32 ArmorAfter = Shield;
            Waves->Rounds.Add(FCrabWaves::FRound{PlayerInLane + FVector(-45.,0.,15.),FVector(255.,0.,0.)});
            const TArray<FSeg> CoverTest = {FSeg(TEXT("TestCover"),PlayerInLane + FVector(-22.,-12.,0.), PlayerInLane + FVector(-19.,12.,35.))};
            Waves->Step(.05, PlayerInLane, CoverTest, false, bCleared);
            Check(Shield == ArmorAfter && Waves->Rounds.Num() && !Waves->Rounds[0].bImpact, TEXT("campaign.projectile_in_flight"));
            Waves->Step(.15, PlayerInLane, CoverTest, false, bCleared);
            Check(Shield == ArmorAfter && Waves->Rounds.Num() && Waves->Rounds[0].bImpact, TEXT("campaign.projectile_stopped_by_cover"));
            Waves->Rounds.Reset();
            Shield = MaxShield;
            Stagger = 0.;
            FCrab& HitProbe = Waves->Crabs[0];
            const FVector OriginalPosition = HitProbe.Position;
            const double OriginalYaw = HitProbe.Yaw;
            bool bModelHeadHits = true, bModelArmorHits = true;
            for (const double Angle : { 0., 95., 185. })
            {
                HitProbe.Position = OriginalPosition + FVector(12., -8., Angle > 0. ? 18. : 0.);
                HitProbe.Yaw = Angle;
                HitProbe.Pose(Angle > 0., Angle > 0. ? -10. : 0.);
                const FVector Front = FRotator(0., Angle, 0.).Vector();
                double HitDistance = 0.;
                bool bHeadshot = false;
                bModelHeadHits &= HitProbe.RayDistance(HitProbe.HeadCenter() + Front * 65., -Front,
                                                       100., HitDistance, bHeadshot) && bHeadshot;
                bModelArmorHits &= HitProbe.RayDistance(HitProbe.HitCenter() - Front * 65., Front,
                                                        100., HitDistance, bHeadshot) && !bHeadshot;
            }
            HitProbe.Position = OriginalPosition;
            HitProbe.Yaw = OriginalYaw;
            HitProbe.Pose();
            Check(bModelHeadHits, TEXT("campaign.model_head_moves_with_pose"));
            Check(bModelArmorHits, TEXT("campaign.rear_armor_is_not_head"));
            // Exercise the actual damage and drop path. Install in the opposite order from collection.
            for (int32 Index = Waves->EliteCount - 1; Index >= 0; --Index)
            {
                Waves->Damage(Index, true);
                Check(Waves->Crabs[Index].Armor == 1 && HitFeedback.StartsWith(TEXT("打甲")),
                      *FString::Printf(TEXT("campaign.elite%d_armor_hit"), Index));
                Waves->Damage(Index, true);
                Check(Waves->Crabs[Index].Armor == 0 && Waves->Crabs[Index].Hp == 5 && HitFeedback.StartsWith(TEXT("破甲")),
                      *FString::Printf(TEXT("campaign.elite%d_break"), Index));
                Waves->Damage(Index, true);
                Check(Waves->Crabs[Index].Hp == 3 && HitFeedback.StartsWith(TEXT("爆头")),
                      *FString::Printf(TEXT("campaign.elite%d_headshot"), Index));
                Waves->Damage(Index, true);
                Waves->Damage(Index, true);
                UpdateEncounter(.016, Solids());
                AActor* Drop = BattleCrystals.IsValidIndex(Index) ? BattleCrystals[Index] : nullptr;
                Check(Drop && !Drop->IsHidden() && Waves->Crabs[Index].Hp == 0,
                      *FString::Printf(TEXT("campaign.elite%d_crystal_drop"), Index));
                if (Drop && !Drop->IsHidden())
                {
                    const FVector Aim = Drop->GetActorLocation();
                    UseAt(Aim + FVector(0., -23., -12.), Aim, FString::Printf(TEXT("Crystal%d"), Index));
                }
            }
        }
        Check(InventoryCount() == Config.Sockets.Num(), TEXT("campaign.all_sources_collected"));
        UseAt(FVector(53., 69., 92.), BenchPoint(Config.Sockets[0]), TEXT("Socket"));
        Check(CrystalInstalled[0], TEXT("campaign.north_installed"));
        if (Level.bFinalLevel)
        {
            Motion.Position = FVector(56., -22., 92.);
            Yaw = -90.;
            Pitch = 0.;
            StepTick(.016, TSet<FKey>{ EKeys::E }, {}, FVector2D::ZeroVector);
            StepTick(.016, {}, {}, FVector2D::ZeroVector);
            Check(CrystalInstalled[1] && InventoryCount() == 0, TEXT("campaign.south_installed_by_proximity"));
        }
        Shield = 5;
        StepTick(.016, TSet<FKey>{ EKeys::Four }, {}, FVector2D::ZeroVector);
        for (int32 Frame = 0; Frame < 40; ++Frame) { StepTick(.08, {}, {}, FVector2D::ZeroVector); }
        Check(Shield == MaxShield && Batteries == 1, TEXT("campaign.battery_refills_and_spends"));
        if (Level.bFinalLevel)
        {
            TacticalCooldown = 0.;
            StepTick(.016, {}, {}, FVector2D::ZeroVector);
            Motion.Position = FVector(219., -169., 0.);
            Motion.VerticalSpeed = 0.;
            const FVector Look = FVector(265., -169., 27.) - (Motion.Position + FVector(0., 0., EYE_HEIGHT));
            Yaw = Look.Rotation().Yaw;
            Pitch = Look.Rotation().Pitch;
            StepTick(.016, TSet<FKey>{ EKeys::Q }, {}, FVector2D::ZeroVector);
            Check(ActiveGrappleAnchor.IsSet() && TacticalCooldown > 0., TEXT("campaign.grapple_hits_cover_face"));
            const FVector StartPull = Motion.Position;
            for (int32 Frame = 0; Frame < 8; ++Frame)
            {
                StepTick(.016, TSet<FKey>{ EKeys::D }, {}, FVector2D::ZeroVector);
            }
            Check(ActiveGrappleAnchor.IsSet() && FVector::Dist2D(StartPull, Motion.Position) > 2. &&
                  FMath::Abs(Motion.Position.Y - StartPull.Y) > .5, TEXT("campaign.grapple_pulls_and_steers"));
            StepTick(.016, TSet<FKey>{ EKeys::Q }, {}, FVector2D::ZeroVector);
            Check(!ActiveGrappleAnchor.IsSet() && GrappleVelocity.Size2D() > 20., TEXT("campaign.grapple_releases_with_momentum"));
            for (int32 Frame = 0; Frame < 28; ++Frame) { StepTick(.05, {}, {}, FVector2D::ZeroVector); }
            Check(Motion.Grounded && Motion.Position.Z >= 0., TEXT("campaign.grapple_safe_landing"));

            const FVector ProbeFeet(0., 0., 0.);
            const FVector ProbeEye(0., 0., EYE_HEIGHT);
            const FVector AimAhead(1., 0., 0.);
            FVector ProbeAnchor, ProbeLanding;
            const FSeg FullFloor(TEXT("TestFloor"), FVector(-30., -90., -6.), FVector(500., 90., 0.));
            const FSeg RemoteWall(TEXT("TestWall"), FVector(360., -60., 0.), FVector(380., 60., 60.));
            const FSeg ShortFloor(TEXT("TestFloorShort"), FVector(-30.,-30.,-6.), FVector(20.,30.,0.));
            const FSeg Beam(TEXT("TestBeam"), FVector(85.,-4.,17.), FVector(115.,4.,26.));
            const FSeg FrontWall(TEXT("TestWallFront"), FVector(84.,-40.,0.), FVector(102.,40.,75.));
            const FSeg BridgeCeiling(TEXT("TestObstruction"), FVector(20.,-85.,25.), FVector(61.,85.,88.));
            Check(!ResolveGrapple(ProbeFeet, ProbeEye, AimAhead, { FullFloor, RemoteWall },
                                  ProbeAnchor, ProbeLanding), TEXT("campaign.grapple_max_range"));
            Check(!ResolveGrapple(ProbeFeet, ProbeEye, AimAhead, { ShortFloor, Beam },
                                  ProbeAnchor, ProbeLanding), TEXT("campaign.grapple_thin_beam_over_void"));
            Check(!ResolveGrapple(ProbeFeet, ProbeEye, AimAhead, { FullFloor, FrontWall, BridgeCeiling },
                                  ProbeAnchor, ProbeLanding), TEXT("campaign.grapple_swept_path_obstructed"));
        }
        Check(AllCrystalsInstalled(), TEXT("campaign.crystals_installed"));

        const auto A = EPolarizerMode::Transmit;
        const auto B = EPolarizerMode::Divert;
        const bool bTower = Config.bFinalLevel;
        const int32 ReceiverA = bTower ? 1 : 0;
        const int32 ReceiverB = 1 - ReceiverA;
        TArray<bool> Enabled;
        Enabled.Init(true, Config.Sockets.Num());
        auto HasExit = [&](const TArray<FBeamSegment>& Rays, const TArray<FBeamEvent>& Hits, EPolarizerMode Mode)
        {
            const FVector2D Out = Mode == A ? FVector2D(1.,0.) : FVector2D(0.,Config.SplitterSlope);
            return Rays.IsValidIndex(3) && Hits.IsValidIndex(2) &&
                Rays[2].End == Config.Splitter && Rays[3].Start == Config.Splitter &&
                (Rays[3].End - Rays[3].Start).GetSafeNormal().Equals(Out, .001) &&
                Hits[2].Type == (Mode == A ? EBeamEvent::Transmission : EBeamEvent::Diversion) &&
                Rays[2].Energy == Rays[3].Energy;
        };
        // Enumerate the real actuator combinations, including the paired shafts in the tower.
        TArray<TArray<int32>> Reachable;
        Reachable.Add(Config.Initial);
        for (int32 Cursor = 0; Cursor < Reachable.Num(); ++Cursor)
        {
            for (int32 I = 0; I < Config.Mirrors.Num(); ++I)
            {
                auto Next = Reachable[Cursor];
                Next[I] ^= 1;
                for (int32 J : Config.LinkedMirrors[I]) { Next[J] ^= 1; }
                Reachable.AddUnique(Next);
            }
        }
        Check(Reachable.Num() == 16, TEXT("optics.actuator_states"));
        int32 WaysA = 0, WaysB = 0, Reached = 0, Rejected = 0;
        bool bStable = true, bExclusive = true, bFits = true, bCrystalRequired = true;
        for (int32 Mask = 0; Mask < (1 << Config.Mirrors.Num()); ++Mask)
        {
            auto State = Config.Initial;
            for (int32 I = 0; I < State.Num(); ++I) { State[I] = (Mask >> I) & 1; }
            const auto Pass = TraceLevel(Config, State, Enabled, A);
            const auto Branch = TraceLevel(Config, State, Enabled, B);
            if (Pass.Segments.IsValidIndex(2) && Pass.Segments[2].End == Config.Splitter)
            {
                ++Reached;
                bStable &= HasExit(Pass.Segments, Pass.Events, A) && HasExit(Branch.Segments, Branch.Events, B);
            }
            bFits &= Pass.Segments.Num() <= Segments.Num() && Branch.Segments.Num() <= Segments.Num();
            if (!Reachable.Contains(State)) { continue; }
            WaysA += Pass.bSuccess ? 1 : 0;
            WaysB += Branch.bSuccess ? 1 : 0;
            bExclusive &= !(Pass.bSuccess && Branch.bSuccess) &&
                (!Pass.bSuccess || Pass.ReceiverIndex == ReceiverA) &&
                (!Branch.bSuccess || Branch.ReceiverIndex == ReceiverB);
            for (auto Mode : {A, B})
            {
                const auto& PathTest = Mode == A ? Pass : Branch;
                if (PathTest.Events.Last().Type == EBeamEvent::Filtered && !PathTest.bSuccess) { ++Rejected; }
                TArray<bool> Missing = Enabled;
                Missing[bTower && Mode == A ? 1 : 0] = false;
                bCrystalRequired &= !TraceLevel(Config, State, Missing, Mode).bSuccess;
            }
        }
        Check(bStable && Reached == (1 << (Config.Mirrors.Num() - 2)), TEXT("optics.stable_blade_all_mirror_angles"));
        Check(bFits && !Segments.Contains(nullptr), TEXT("optics.beam_capacity"));
        Check(bExclusive && WaysA == 1 && WaysB == 1, TEXT("optics.only_one_solution_per_band_and_no_switch_only_win"));
        Check(bCrystalRequired, TEXT("optics.crystal_required_on_each_route"));
        if (!bTower) { Check(Rejected == 2, TEXT("optics.wrong_band_rejected")); }
        auto Turn = [&](int32 Number)
        {
            const int32 I = Number - 1;
            const FVector P = BenchPoint(Config.Mirrors[I]);
            const FVector Offset = bTower ? (Number == 3 ? FVector(-30.,0.,-13.) : FVector(31.,0.,-13.)) :
                (Number == 4 ? FVector(-30.,0.,-13.) : FVector(0.,-26.,-13.));
            UseAt(P + Offset, P, MirrorLabel(I));
        };
        auto Switch = [&]()
        {
            const FVector P = BenchPoint(Config.Splitter);
            const auto Before = PolarizerMode;
            const auto Rotation = SplitterBlade->GetActorRotation();
            UseAt(P + FVector(0.,-23.,-13.), P, TEXT("Selector"));
            Check(PolarizerMode != Before && !SplitterBlade->GetActorRotation().Equals(Rotation),
                  TEXT("optics.E_rotates_blade_and_changes_mode"));
        };
        auto Fire = [&](EPolarizerMode Mode)
        {
            const int32 Expected = Mode == A ? ReceiverA : ReceiverB;
            Check(Orientation == BenchSolution(Config.Id, Mode) && PolarizerMode == Mode &&
                  HasExit(Path, Events, Mode), TEXT("optics.interactive_alignment"));
            ShowBeam(5.);
            Check(ReceiverPowered[Expected] && Energy == Config.ReceiverNeed &&
                  Events.Last().Index == Expected && Events.Last().Type == EBeamEvent::Receiver,
                  Mode == A ? TEXT("optics.A_delivered") : TEXT("optics.B_delivered"));
            bool bDrawn = true;
            for (int32 I = 0; I < Path.Num(); ++I)
            {
                bDrawn &= Segments.IsValidIndex(I) && Segments[I] && !Segments[I]->IsHidden();
            }
            Check(bDrawn, TEXT("optics.full_route_visible"));
            int32 FoldCount = 0;
            int32 CrystalIndex = INDEX_NONE;
            for (const auto& Hit : Events)
            {
                if (Hit.Type == EBeamEvent::Fold) { ++FoldCount; }
                if (Hit.Type == EBeamEvent::Crystal) { CrystalIndex = Hit.Index; }
            }
            Check(FoldCount == (Mode == B ? Config.Folds.Num() : 0) &&
                  CrystalIndex == (Mode == A && bTower ? 1 : 0), TEXT("optics.correct_prisms_and_crystal"));
        };
        UseAt(FVector(-115.,-72.,92.), BenchPoint(Config.Source), TEXT("Emitter"));
        const bool bAFirst = FParse::Param(FCommandLine::Get(), TEXT("AfterglowAFirst"));
        if (bAFirst) { Switch(); }
        if (bTower)
        {
            if (bAFirst) { Turn(2); Turn(5); }
            else { Turn(1); Turn(4); }
        }
        else
        {
            Turn(1); Turn(2);
            if (!bAFirst) { Turn(3); }
            ShowBeam(5.);
            Check(Events.Last().Type == EBeamEvent::Filtered && !NumReceiversPowered(),
                  TEXT("optics.wrong_receiver_does_not_latch"));
            Turn(4);
        }
        Fire(bAFirst ? A : B);
        Check(!bUnlocked && NumReceiversPowered() == 1, TEXT("campaign.partial.locked"));
        if (bAFirst)
        {
            StepTick(.016, TSet<FKey>{ EKeys::LeftControl, EKeys::H }, {}, FVector2D::ZeroVector);
            StepTick(.016, {}, {}, FVector2D::ZeroVector);
            Check(Orientation == Config.Initial && PolarizerMode == A && ReceiverPowered[ReceiverA] &&
                  AllCrystalsInstalled() && !bUnlocked, TEXT("optics.ctrl_h_retains_A_and_latched_receiver"));
            if (bTower) { Turn(2); Turn(5); }
            else { Turn(1); Turn(2); Turn(4); }
            ShowBeam(5.);
        }
        const FRotator FirstAngle = SplitterBlade->GetActorRotation();
        Switch();
        ShowBeam(5.);
        Check(NumReceiversPowered() == 1 && !bPathSuccess && !bUnlocked, TEXT("optics.switch_alone_insufficient"));
        const FRotator SecondAngle = SplitterBlade->GetActorRotation();
        Turn(bTower ? 1 : 3);
        Check(SplitterBlade->GetActorRotation().Equals(SecondAngle) && !SecondAngle.Equals(FirstAngle) &&
              HasExit(Path, Events, PolarizerMode) && Processed >= 3, TEXT("optics.linked_mirror_preserves_polarization"));
        if (bTower)
        {
            Turn(2); Turn(4); Turn(5);
            // Also exercise the paired controls at the far side of the bench.
            Turn(3); Turn(3); Turn(6); Turn(6);
        }
        Fire(bAFirst ? B : A);
        Check(AllReceiversPowered(), TEXT("campaign.receivers.online"));
        Check(NumReceiversPowered() == Config.Receivers.Num(), TEXT("campaign.receiver.count"));
        if (SafetyRelay)
        {
            const FVector Panel = SafetyRelay->GetActorLocation();
            const FVector NearPanel = Panel - FVector(0., 23., 31.);
            const FVector ApproachEye = Panel + FVector(0., 24., EYE_HEIGHT - 31.);
            Check(Target(ApproachEye, FVector(0., 1., 0.), Solids()) == TEXT("SafetyRelay"),
                  TEXT("campaign.relay_reachable_from_walkway"));
            Motion.Position = NearPanel;
            Yaw = -90.;
            Pitch = 0.;
            const FVector Eye = Motion.Position + FVector(0., 0., EYE_HEIGHT);
            Check(Target(Eye, FVector(0., -1., 0.), Solids()) == TEXT("SafetyRelay"),
                  TEXT("campaign.relay_proximity_without_precise_aim"));
            StepTick(.016, TSet<FKey>{ EKeys::E }, {}, FVector2D::ZeroVector);
            StepTick(.016, {}, {}, FVector2D::ZeroVector);
            Check(bRelayConfirmed, TEXT("campaign.safety_relay_confirmed"));
            if (bReinforcementActive && Waves)
            {
                for (int32 Index = 0; Index < Waves->Crabs.Num(); ++Index)
                {
                    for (int32 Hit = 0; Hit < 6; ++Hit) { Waves->Damage(Index, true); }
                }
                UpdateEncounter(.016, Solids());
                Check(bUnlocked && !bReinforcementActive, TEXT("campaign.reinforcement_exit_unlocked"));
            }
        }
        auto HasPlanarClearance = [this](const TCHAR* Left, const TCHAR* Right)
        {
            AActor* LeftActor = GetActorByLabel(Left);
            AActor* RightActor = GetActorByLabel(Right);
            if (!LeftActor || !RightActor) { return false; }
            const FSeg L = FixtureBounds(LeftActor, Left);
            const FSeg R = FixtureBounds(RightActor, Right);
            return L.Hi.X < R.Lo.X || R.Hi.X < L.Lo.X || L.Hi.Y < R.Lo.Y || R.Hi.Y < L.Lo.Y;
        };
        if (LevelNumber == 2)
        {
            const AActor* LeftLens = GetActorByLabel(TEXT("ReceiverLens"));
            const AActor* RightLens = GetActorByLabel(TEXT("ReceiverLens1"));
            Check(LeftLens && RightLens &&
                  LeftLens->GetActorLocation().X > BenchPoint(Config.Receivers[0]).X &&
                  RightLens->GetActorLocation().X < BenchPoint(Config.Receivers[1]).X,
                  TEXT("campaign.receiver_lenses_face_beam"));
            Check(!GetActorByLabel(TEXT("InstrumentLow")) && HasPlanarClearance(TEXT("ReceiverUnit"), TEXT("Mirror3Base")) &&
                  HasPlanarClearance(TEXT("SocketBase"), TEXT("Mirror3Base")),
                  TEXT("campaign.cryo_device_clearance"));
        }
        if (Level.bFinalLevel)
        {
            Check(HasPlanarClearance(TEXT("SocketBase"), TEXT("Mirror5Base")) &&
                  HasPlanarClearance(TEXT("Socket1Base"), TEXT("Mirror0Base")) &&
                  HasPlanarClearance(TEXT("Socket1Base"), TEXT("Mirror1Base")) &&
                  HasPlanarClearance(TEXT("ReceiverUnit1"), TEXT("BenchBoxLid")),
                  TEXT("campaign.tower_device_clearance"));
        }
        if (Level.bFinalLevel)
        {
            Check(bFinalEncounter && !bUnlocked && Waves.IsValid() && (BossIntroTime > 0. || Waves->bBossFight),
                  TEXT("campaign.boss_intro_starts_once"));
            const FVector BeforeIntroSkip = Motion.Position;
            const double BeforeIntroYaw = Yaw;
            Check(Waves->SlamClock == 0. && BossIntroTime > 0., TEXT("campaign.no_boss_attack_during_cinematic"));
            const double IntroBeforeRepeatedInput = BossIntroTime;
            BeginFinalEncounter();
            Check(BossIntroTime == IntroBeforeRepeatedInput, TEXT("campaign.repeated_activation_keeps_cinematic_progress"));
            UpdateBossIntro(.016, true);
            Check(BossIntroTime == 0. && Motion.Position.Equals(BeforeIntroSkip, .001) && Yaw == BeforeIntroYaw,
                  TEXT("campaign.skip_restores_player_view_and_pose"));
            StepTick(.016, {}, {}, FVector2D::ZeroVector);
            Check(BossEntryGrace > .6 && Waves->SlamClock == 0., TEXT("campaign.player_has_recovery_after_camera_handoff"));
            Check(Waves.IsValid() && Waves->bBossFight && Waves->Crabs[0].Hp == FCrabWaves::BossMaxHp,
                  TEXT("campaign.boss_after_intro"));
            if (Waves.IsValid())
            {
                bool bCleared = false;
                const FVector LaunchFeet = Waves->Crabs[0].Position;
                const FVector PlayerAtTelegraph(238., -99., 0.);
                Waves->Step(FCrabWaves::SlamLockTime + .1, PlayerAtTelegraph, Solids(), false, bCleared);
                const FVector Marked = Waves->SlamCenter;
                Check(Waves->IsSlamWarning() && FVector::DistSquared2D(Marked, PlayerAtTelegraph) <
                    FMath::Square(70.) && FVector::DistSquared2D(Marked, LaunchFeet) > FMath::Square(80.),
                    TEXT("campaign.long_slam_targets_player"));
                Check(Waves->IsSlamWarning() && Waves->IsInsideSlam(Marked) &&
                      !Waves->IsInsideSlam(Marked + FVector(FCrabWaves::SlamRadius + 1., 0., 0.)),
                      TEXT("campaign.boss_slam_radius"));
                const int32 BeforeEvade = Health + Shield;
                const FVector Outside = Marked + FVector(0., -FCrabWaves::SlamRadius - 20., 0.);
                Waves->Step(.72, Outside, Solids(), false, bCleared);
                Check(Waves->SlamCenter.Equals(Marked, .01) && Waves->IsSlamWarning(),
                      TEXT("campaign.slam_warning_stays_locked"));
                Waves->Step(.72, Outside, Solids(), false, bCleared);
                Check(Waves->Crabs[0].Position.Equals(Marked, .01) && BeforeEvade == Health + Shield &&
                    !Waves->IsSlamWarning(), TEXT("campaign.slam_lands_on_marker_and_misses_outside"));
                const TArray<FSeg> NoCover;
                Waves->Step(2., Outside, NoCover, false, bCleared);
                const FVector BeamTarget = Marked + FVector(100., 0., 0.);
                Waves->Step(FCrabWaves::SpecialLock + .05, BeamTarget, NoCover, false, bCleared);
                const FVector LockedEnd = Waves->BeamEnd;
                const TArray<FSeg> Cover{{TEXT("TestCover"), Marked + FVector(42., -30., -1.), Marked + FVector(56., 30., 55.)}};
                Check(Waves->BossAttack == FCrabWaves::EBossAttack::Beam && Waves->IsSpecialVisible() &&
                    Waves->IsInsideBeam(BeamTarget, NoCover) &&
                    !Waves->IsInsideBeam(BeamTarget, Cover) &&
                    !Waves->IsInsideBeam(BeamTarget + FVector(0., 35., 0.), NoCover),
                    TEXT("campaign.boss_beam_warns_and_respects_cover_and_strafe"));
                Waves->Step(1., BeamTarget + FVector(0., 35., 0.), NoCover, false, bCleared);
                Check(Waves->BeamEnd.Equals(LockedEnd, .01) && BeforeEvade == Health + Shield,
                    TEXT("campaign.boss_beam_does_not_track_after_lock"));
                Waves->Step(1.8, Outside, NoCover, false, bCleared);
                Waves->Step(FCrabWaves::SpecialFire + .26, Outside + FVector(0., 0., 15.), NoCover, false, bCleared);
                const FVector InWave = Marked + FVector(Waves->ShockwaveRadius(Waves->SlamClock), 0., 0.);
                Check(Waves->BossAttack == FCrabWaves::EBossAttack::Shockwave && Waves->IsSpecialVisible() &&
                    Waves->IsInsideShockwave(InWave, Waves->SlamClock - .03, NoCover) &&
                    !Waves->IsInsideShockwave(InWave + FVector(0., 0., 15.), Waves->SlamClock - .03, NoCover) &&
                    !Waves->IsInsideShockwave(InWave, Waves->SlamClock - .03, Cover) && BeforeEvade == Health + Shield,
                    TEXT("campaign.boss_shockwave_can_be_jumped_or_blocked"));
                for (int32 Hit = 0; Hit < 10; ++Hit) { Waves->Damage(0, true); }
                Waves->BossAttack = FCrabWaves::EBossAttack::Beam;
                Waves->SlamClock = 0.;
                Waves->Step(FCrabWaves::SpecialLock + .4, BeamTarget, NoCover, false, bCleared);
                Check(Waves->Rounds.Num()==5, TEXT("boss.overdrive_fan"));
                for (int32 Hit = 0; Hit < 8; ++Hit) { Waves->Damage(0, true); }
                Check(!Waves->IsBossAlive() && Waves->Rounds.IsEmpty(),TEXT("boss.clear_fan_on_death"));
                StepTick(.016, {}, {}, FVector2D::ZeroVector);
                Check(!Waves->IsSpecialVisible() && !SlamRingPieces.ContainsByPredicate([](const AActor* Piece)
                    { return Piece && !Piece->IsHidden(); }), TEXT("campaign.dead_boss_clears_special_effects"));
                Waves->BossAttack = FCrabWaves::EBossAttack::Slam;
                Waves->SlamClock = FCrabWaves::SlamLockTime + .2;
                Waves->bSlamCommitted = true;
                StepTick(.016, {}, {}, FVector2D::ZeroVector);
                Check(!Waves->IsSlamWarning() && (!AttackMarker || AttackMarker->IsHidden()) && ImpactPulse <= 0.,
                      TEXT("campaign.dead_boss_clears_slam_warning"));
                Check(!bUnlocked && ReflectionPanel && !ReflectionPanel->IsHidden(), TEXT("campaign.mirror_unlock"));
                if (ReflectionPanel) { UseAt(FVector(275., 22., 0.), ReflectionPanel->GetActorLocation(), TEXT("ReflectionPanel")); }
            }
        }
        Check(bUnlocked, TEXT("campaign.unlock"));

        const double ExitX = Level.bFinalLevel ? Level.DoorCenter.X - Level.DoorSize.X / 2. : RoomHandoffX;
        Motion.Position = FVector(Level.bFinalLevel ? ExitX - 45. : 287., Level.DoorCenter.Y, 0.);
        Yaw = 0.;
        for (int32 Frame = 0; Frame < 105 && !bWon; ++Frame)
        {
            StepTick(1. / 60., TSet<FKey>{ EKeys::W }, TSet<FKey>(), FVector2D::ZeroVector);
        }
        Check(bWon && DoorLift > 20., TEXT("campaign.walk_through_open_door"));

        const FString CampaignReportPath = FPaths::Combine(
            FPaths::ProjectSavedDir(),
            *FString::Printf(TEXT("AfterglowCppSelfTest_L%d.txt"), LevelNumber));
        Report = FString::Printf(TEXT("AFTERGLOW_CPP_VALIDATED %d/%d level=%d\n"), Passed, Total, LevelNumber) + Report;
        FFileHelper::SaveStringToFile(Report, *CampaignReportPath, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
        UE_LOG(LogTemp, Display, TEXT("AFTERGLOW_CPP_VALIDATED %d/%d level=%d -> %s"),
               Passed, Total, LevelNumber, *CampaignReportPath);
        bSelfTestMode = bPreviousSelfTestMode;
        return;
    }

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
    Check(Motion.Position.Equals(SPAWN, .01) && InventoryCount() == 0 && !bInstalled && !bUnlocked, TEXT("reset.initial"));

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
    Check(InventoryCount() > 0, TEXT("crystal.carried"));
    Interact(TEXT("Socket"));
    Check(bInstalled && InventoryCount() == 0, TEXT("crystal.installed"));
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
    const TArray<int32> StandardEnergy = { 4, 3, 2, 4, 3, 2 };
    bool bStableEnergy = true;
    for (int32 Shot = 0; Shot < 30; ++Shot)
    {
        RefreshBeam();
        TArray<int32> ShotEnergy;
        for (const FBeamSegment& Segment : Path) { ShotEnergy.Add(Segment.Energy); }
        ShowBeam(5.0);
        bStableEnergy &= ShotEnergy == StandardEnergy && bUnlocked;
    }

    // The ray crosses the same crystal twice, first northbound and then westbound.
    FLevelConfig Crossing = Level;
    Crossing.Source = FVector2D(-200., -100.);
    Crossing.Mirrors = { { 0., -100. }, { 0., 100. }, { 100., 100. }, { 100., 0. } };
    Crossing.Sockets = { { 0., 0. } };
    Crossing.Receivers = { { -100., 0. } };
    const FTraceResult CrossingResult = TraceLevel(Crossing, { 0, 0, 1, 0 }, { true });
    const int32 Charges = CrossingResult.Events.FilterByPredicate([](const FBeamEvent& Event)
    {
        return Event.Type == EBeamEvent::Crystal;
    }).Num();
    const bool bRejectedAtOne = !CrossingResult.bSuccess && CrossingResult.ReceiverIndex == 0 &&
        CrossingResult.Events.Num() > 0 && CrossingResult.Events.Last().Energy == 1;
    Report += FString::Printf(TEXT("DETAIL crystal_charges=%d receiver_rejected_at_one=%d\n"), Charges, bRejectedAtOne);
    Check(bStableEnergy && Charges == 1 && bRejectedAtOne, TEXT("beam.standard_energy_30_shots_and_boundaries"));

    ResetSession();
    bUnlocked = true;
    Motion.Position = FVector(410., 60., 10.);
    const bool bExited = FinishAtExit(FVector(407., 60., 10.));
    Check(bExited && bWon, TEXT("exit.win"));

    ResetSession();
    Check(LotteryPtr.IsValid() && LotteryPtr->State == TEXT("closed"), TEXT("lottery.reset"));
    if (LotteryPtr.IsValid())
    {
        LotteryPtr->Start();
        Check(LotteryPtr->State == TEXT("rolling"), TEXT("lottery.start"));
        LotteryPtr->Update(2.0);
        Check(LotteryPtr->State == TEXT("ready") && !LotteryPtr->Reward.IsEmpty(), TEXT("lottery.ready"));
        if (LotteryPtr->State != TEXT("ready")) { return; }
        const FString Reward = LotteryPtr->Collect();
        Check(LotteryPtr->State == TEXT("closing") && Reward == LotteryPtr->Reward, TEXT("lottery.collect"));
        LotteryPtr->Update(1.0);
        bool bRewardOrder = LotteryPtr->State == TEXT("closed");
        for (int32 Trial = 0; Trial < 5; ++Trial)
        {
            LotteryPtr->Reset();
            LotteryPtr->Start();
            LotteryPtr->Update(2.0);
            bRewardOrder &= LotteryPtr->Held.Contains(LotteryPtr->Collect());
            LotteryPtr->Update(1.0);
            LotteryPtr->Start();
            LotteryPtr->Update(2.0);
            bRewardOrder &= LotteryPtr->Collect() == TEXT("Crystal");
        }
        Check(bRewardOrder, TEXT("lottery.closed_and_reward_order_5_trials"));
    }

    ResetSession();
    const FVector StartFeet = Motion.Position;
    const FVector Facing = FRotator(0., Yaw, 0.).Vector();
    for (int32 Index = 0; Index < 30; ++Index)
    {
        TSet<FKey> Keys;
        Keys.Add(EKeys::W);
        StepTick(1. / 60., Keys, TSet<FKey>(), FVector2D::ZeroVector);
    }
    const double ForwardTravel = FVector::DotProduct(Motion.Position - StartFeet, Facing);
    Check(ForwardTravel > 18. && ForwardTravel < SPEED * .5 - 4., TEXT("motion.forward_with_acceleration"));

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

    ResetSession();
    bool bReloadPassed = LotteryPtr.IsValid() && bHasWeaponFx;
    if (bReloadPassed)
    {
        for (const TCHAR* Weapon : { TEXT("M1911"), TEXT("RayGun") })
        {
            ResetSession();
            LotteryPtr->Equip(Weapon);
            const int32 Magazine = Ammo.FindRef(Weapon);
            const int32 Reserve = ReserveAmmo.FindRef(Weapon);
            StepTick(.016, TSet<FKey>{ EKeys::LeftMouseButton }, {}, FVector2D::ZeroVector);
            bReloadPassed &= Ammo.FindRef(Weapon) == Magazine - 1;
            StepTick(.016, TSet<FKey>{ EKeys::R }, {}, FVector2D::ZeroVector);
            bReloadPassed &= ReloadTime > 0. && Ammo.FindRef(Weapon) == Magazine - 1;
            for (int32 Frame = 0; Frame < 20; ++Frame)
            {
                StepTick(.08, {}, {}, FVector2D::ZeroVector);
            }
            bReloadPassed &= Ammo.FindRef(Weapon) == Magazine && ReserveAmmo.FindRef(Weapon) == Reserve - 1;
        }
    }
    Check(bReloadPassed, TEXT("combat.finite_ammo_and_reload"));

    ResetSession();
    Motion.Position = FVector(206., -340., 0.);
    Yaw = 0.;
    const TSet<FKey> RunKeys{ EKeys::W };
    const TSet<FKey> SlideKeys{ EKeys::W, EKeys::LeftControl };
    StepTick(.016, SlideKeys, {}, FVector2D::ZeroVector);
    Check(SlideSpeed <= 0. && RunDrive.Size() > 0. && RunDrive.Size() < .1, TEXT("motion.accelerates_and_rejects_standing_slide"));
    ResetSession();
    Motion.Position = FVector(206., -340., 0.);
    Yaw = 0.;
    StepTick(.016, TSet<FKey>{ EKeys::D }, {}, FVector2D::ZeroVector);
    Check(FMath::Abs(RunDrive.Y - 1.) < .01 && FMath::Abs(RunDrive.X) < .01,
          TEXT("motion.strafe_reaches_speed_without_forward_ramp"));
    StepTick(.016, TSet<FKey>{ EKeys::W, EKeys::D }, {}, FVector2D::ZeroVector);
    Check(RunDrive.X > 0. && RunDrive.X < .1 && RunDrive.Size() <= 1.01,
          TEXT("motion.diagonal_ramps_forward_and_caps_total_speed"));
    ResetSession();
    Motion.Position = FVector(206., -340., 0.);
    Yaw = 0.;
    for (int32 Frame = 0; Frame < 25; ++Frame) { StepTick(.016, RunKeys, {}, FVector2D::ZeroVector); }
    Check(RunDrive.Size() >= .99 && MeasuredGroundSpeed >= SPEED * .98, TEXT("motion.reaches_full_ground_speed"));
    StepTick(.016, SlideKeys, {}, FVector2D::ZeroVector);
    Check(SlideSpeed > 0., TEXT("motion.slides_only_at_full_ground_speed"));
    const double InitialSlideSpeed = MeasuredGroundSpeed;
    for (int32 Frame = 0; Frame < 9; ++Frame) { StepTick(.016, SlideKeys, {}, FVector2D::ZeroVector); }
    Check(InitialSlideSpeed < SPEED * 1.06 && MeasuredGroundSpeed > SPEED * 1.20,
          TEXT("motion.slide_builds_speed_before_peak"));
    const double PeakSlideSpeed = SlideSpeed;
    for (int32 Frame = 0; Frame < 6; ++Frame) { StepTick(.016, SlideKeys, {}, FVector2D::ZeroVector); }
    Check(SlideSpeed < PeakSlideSpeed && SlideSpeed > 1., TEXT("motion.slide_decays_after_peak"));
    const double SlideBeforeJump = SlideSpeed;
    StepTick(.016, TSet<FKey>{ EKeys::W, EKeys::LeftControl, EKeys::SpaceBar }, {}, FVector2D::ZeroVector);
    Check(!Motion.Grounded && SlideAirSpeed > 1. && FMath::Abs(SlideAirSpeed - SlideBeforeJump) < .06,
          TEXT("motion.slide_jump_carries_speed"));
    const FVector BeforeAir = Motion.Position;
    StepTick(.08, TSet<FKey>{ EKeys::W }, {}, FVector2D::ZeroVector);
    Check(FVector::Dist2D(BeforeAir, Motion.Position) > SPEED * .08,
          TEXT("motion.slide_jump_carries_speed_after_release"));

    ResetSession();
    Check(AmmoCaches.Num() >= 2 && AmmoCaches[0] && !AmmoCaches[0]->IsHidden(),
          TEXT("supply.available_in_tutorial"));
    const int32 PistolBeforeSupply = ReserveAmmo.FindRef(TEXT("M1911"));
    const int32 EnergyBeforeSupply = ReserveAmmo.FindRef(TEXT("RayGun"));
    Interact(TEXT("AmmoCache0"));
    Check(AmmoCaches[0] && AmmoCaches[0]->IsHidden() && !AmmoCaches[0]->GetActorEnableCollision() &&
          ReserveAmmo.FindRef(TEXT("M1911")) == PistolBeforeSupply + 36 &&
          ReserveAmmo.FindRef(TEXT("RayGun")) == EnergyBeforeSupply + 24,
          TEXT("supply.pickup_grants_ammo_and_disappears"));
    Interact(TEXT("AmmoCache0"));
    Check(ReserveAmmo.FindRef(TEXT("M1911")) == PistolBeforeSupply + 36,
          TEXT("supply.cannot_be_collected_twice"));
    ResetSession();
    Check(AmmoCaches[0] && !AmmoCaches[0]->IsHidden(), TEXT("supply.returns_when_level_restarts"));


    const FString ReportPath = FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("AfterglowCppSelfTest.txt"));
    Report = FString::Printf(TEXT("AFTERGLOW_CPP_VALIDATED %d/%d\n"), Passed, Total) + Report;
    FFileHelper::SaveStringToFile(Report, *ReportPath, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
    UE_LOG(LogTemp, Display, TEXT("AFTERGLOW_CPP_VALIDATED %d/%d -> %s"), Passed, Total, *ReportPath);
    bSelfTestMode = bPreviousSelfTestMode;
}
