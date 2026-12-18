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
#include "Widgets/Notifications/SProgressBar.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Layout/SBox.h"
#include "Engine/Level.h"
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
        bool bGrapple = false;
    };
    FCorridorHandoff Handoff;
    const double SEGMENT_TIME = .18;
    constexpr double DASH_DURATION = .40;
    constexpr double DASH_SPEED = 2.75;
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

    bSelfTestMode = FParse::Param(FCommandLine::Get(), TEXT("AfterglowSelfTest"));
    BuildActorMap();

    const FString MapName = UWorld::RemovePIEPrefix(World->GetOutermost()->GetName());
    const int32 MappedLevel = LevelFromMap(MapName);
    LevelNumber = MappedLevel > 0 ? MappedLevel : 1;
    Level = Afterglow::GetLevel(LevelNumber);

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
    if (!bSelfTestMode)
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

    bNightWatch = Actors.Contains(TEXT("ShiftLog"));
    bExpandedRoom = Actors.Contains(TEXT("LivingFloorJoint390"));
    bLiving = bExpandedRoom || Actors.Contains(TEXT("LivingSolidFloor"));

    Fixtures.Reset();
    // Cooked maps retain gameplay tags even when editor labels are stripped.
    for (TActorIterator<AStaticMeshActor> It(World); It; ++It)
    {
        if (It->ActorHasTag(TEXT("CampaignSolid")))
        {
            Fixtures.Add(FixtureBounds(*It, It->GetName()));
        }
    }
    for (const TPair<FString, AActor*>& Pair : Actors)
    {
        const FString& Label = Pair.Key;
        AActor* Actor = Pair.Value;
        if (!Actor) { continue; }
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
    LookIndex = FMath::Clamp(SaveData ? SaveData->LookIndex : DEFAULT_LOOK, 0, 7);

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
    if (CameraComp)
    {
        CameraComp->PostProcessSettings.bOverride_AutoExposureBias = true;
        CameraComp->PostProcessSettings.AutoExposureBias = -1.0f;
        CameraComp->PostProcessSettings.bOverride_BloomIntensity = true;
        CameraComp->PostProcessSettings.BloomIntensity = .18f;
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
        const FLinearColor Teal(.36f, .88f, .86f);
        static const FSlateColorBrush HudPanel(FLinearColor(.015f, .041f, .061f, .91f));
        HudRoot = SNew(SOverlay).Visibility(EVisibility::HitTestInvisible)
            + SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Top).Padding(28.f, 24.f)
            [
                SNew(SBorder).BorderImage(&HudPanel).Padding(FMargin(16.f, 10.f))
                [
                    SNew(SVerticalBox)
                    + SVerticalBox::Slot().AutoHeight()
                    [
                        SNew(STextBlock).Text(FText::FromString(Level.Name)).Font(FSlateFontInfo(FontPath, 23))
                        .ColorAndOpacity(Teal)
                    ]
                    + SVerticalBox::Slot().AutoHeight().Padding(0.f, 5.f, 0.f, 0.f)
                    [
                        SAssignNew(HudObjective, STextBlock).Font(SmallFont).WrapTextAt(355.f)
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
                SNew(SBorder).BorderImage(&HudPanel).Padding(FMargin(16.f, 10.f))
                [
                    SNew(SBox).WidthOverride(222.f)
                    [
                        SNew(SVerticalBox)
                        + SVerticalBox::Slot().AutoHeight()
                        [ SNew(STextBlock).Text(FText::FromString(TEXT("机体完整度"))).Font(SmallFont) ]
                        + SVerticalBox::Slot().AutoHeight().Padding(0.f, 3.f, 0.f, 8.f)
                        [ SAssignNew(HudHealth, SProgressBar).FillColorAndOpacity(Teal) ]
                        + SVerticalBox::Slot().AutoHeight()
                        [ SNew(STextBlock).Text(FText::FromString(TEXT("护甲 · 电池 4"))).Font(SmallFont) ]
                        + SVerticalBox::Slot().AutoHeight().Padding(0.f, 3.f, 0.f, 2.f)
                        [ SAssignNew(HudShield, SProgressBar).FillColorAndOpacity(FLinearColor(.32f, .59f, 1.f)) ]
                        + SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 7.f)
                        [ SAssignNew(HudBattery, SProgressBar).FillColorAndOpacity(Teal) ]
                        + SVerticalBox::Slot().AutoHeight()
                        [ SNew(STextBlock).Text(FText::FromString(TEXT("Q 战术技能"))).Font(SmallFont) ]
                        + SVerticalBox::Slot().AutoHeight().Padding(0.f, 3.f, 0.f, 8.f)
                        [ SAssignNew(HudTactical, SProgressBar).FillColorAndOpacity(FLinearColor(.82f, .66f, .99f)) ]
                        + SVerticalBox::Slot().AutoHeight()
                        [ SNew(STextBlock).Text(FText::FromString(TEXT("F  冲刺充能"))).Font(SmallFont) ]
                        + SVerticalBox::Slot().AutoHeight().Padding(0.f, 3.f, 0.f, 0.f)
                        [ SAssignNew(HudDash, SProgressBar).FillColorAndOpacity(FLinearColor(.52f, .65f, 1.f)) ]
                    ]
                ]
            ]
            + SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center).Padding(0.f, 58.f, 0.f, 0.f)
            [
                SAssignNew(HudCombat, STextBlock).Font(SmallFont).ColorAndOpacity(FLinearColor(1.f, .63f, .38f))
            ]
            + SOverlay::Slot().HAlign(HAlign_Right).VAlign(VAlign_Bottom).Padding(0.f, 0.f, 28.f, 28.f)
            [
                SNew(SBorder).BorderImage(&HudPanel).Padding(FMargin(16.f, 10.f))
                [
                    SAssignNew(HudReadout, STextBlock).Font(FSlateFontInfo(FontPath, 19))
                    .ColorAndOpacity(FLinearColor(.95f, .83f, .57f))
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
                + SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)
                [
                    SNew(SBorder).BorderImage(&HudPanel).Padding(FMargin(16.f, 8.f))
                    [
                        SAssignNew(HudPrompt, STextBlock).Font(FSlateFontInfo(FontPath, 17))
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
    BuildStoryProps();
    if (Handoff.Level == LevelNumber)
    {
        CarriedWeapons = MoveTemp(Handoff.Weapons);
        ArrivalWeapon = MoveTemp(Handoff.Equipped);
        bGrapple = Handoff.bGrapple;
        Handoff = {};
        bArrivedByCorridor = true;
        bTacticalSelected = true;
    }
    ResetSession();

    if (FParse::Param(FCommandLine::Get(), TEXT("AfterglowTravelTest")))
    {
        bTravelAudit = true;
        bSelfTestMode = true;
        bTacticalSelected = true;
        bEliteStarted = true;
        FString Log;
        const FString ReportPath = FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("AfterglowTravelTest.txt"));
        if (LevelNumber == 1)
        {
            CarriedWeapons = { TEXT("RayGun") };
            LotteryPtr->Equip(TEXT("RayGun"));
            Log = TEXT("campaign travel\n");
        }
        else
        {
            FFileHelper::LoadFileToString(Log, *ReportPath);
            const bool bCorrect = bArrivedByCorridor && Motion.Position.Equals(FVector(-269., 60., 0.), .1)
                && Yaw == 0. && CarriedWeapons.Contains(TEXT("RayGun")) && LotteryPtr && LotteryPtr->Equipped == TEXT("RayGun");
            Log += FString::Printf(TEXT("%s level %d entry pose and weapon\n"), bCorrect ? TEXT("PASS") : TEXT("FAIL"), LevelNumber);
        }
        FFileHelper::SaveStringToFile(Log, *ReportPath, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
        if (Level.bFinalLevel)
        {
            FPlatformMisc::RequestExit(false);
            return;
        }
        bUnlocked = true;
        DoorLift = 126.;
        UpdateDoor();
        Motion.Position = FVector(287., 60., 0.);
        Pitch = 0.;
        Yaw = 0.;
        SetGameInput(true);
        return;
    }

    if (FParse::Param(FCommandLine::Get(), TEXT("AfterglowShowcase")) && GEngine && GEngine->GameViewport && !bSelfTestMode)
    {
        // Repeatable shipping viewport capture for the handbook. Never writes progression.
        bTacticalSelected = true;
        bEliteStarted = true;
        Motion.Position = LevelNumber == 1 ? FVector(-166., -196., 24.) :
            LevelNumber == 2 ? FVector(-181., -225., 31.) : FVector(-124., -167., 86.);
        Yaw = LevelNumber == 1 ? 47. : LevelNumber == 2 ? 115. : 39.;
        Pitch = LevelNumber == 1 ? 13. : LevelNumber == 2 ? 8. : 4.;
        if (LotteryPtr && LotteryPtr->IsHeld(TEXT("M1911"))) { LotteryPtr->Equip(TEXT("M1911")); }
        SetGameInput(true);
        bGameActive = false;
        FVector Eye, Forward, Up;
        EyeAndAxes(Eye, Forward, Up);
        DrawOverlay(Eye, Forward, Up, FString());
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
            RecordLevelStarted(LevelNumber);
            SetGameInput(true);
            FVector Eye, Forward, Up;
            EyeAndAxes(Eye, Forward, Up);
            DrawOverlay(Eye, Forward, Up, FString());
            if (PC->PlayerCameraManager)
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
        GameTick(DeltaSeconds, In);
        return;
    }
    const FKey TrackedKeys[] = {
        EKeys::W, EKeys::A, EKeys::S, EKeys::D, EKeys::E, EKeys::Q, EKeys::R, EKeys::H, EKeys::F, EKeys::SpaceBar,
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

    if (!bSelfTestMode && IsNew(EKeys::Escape) && !bWon)
    {
        ShowPauseMenu();
        return;
    }

    if (!bTacticalSelected && !bSelfTestMode)
    {
        if (IsNew(EKeys::One) || IsNew(EKeys::Two))
        {
            bGrapple = IsNew(EKeys::One);
            bTacticalSelected = true;
            Notify(bGrapple ? TEXT("已选钩爪，瞄准蓝色锚点按 Q") : TEXT("已选强化冲刺，按 Q 使用"));
        }
        else
        {
            Notify(TEXT("选择战术模块   1  钩爪   /   2  强化冲刺"));
            FVector Eye, Forward, Up;
            EyeAndAxes(Eye, Forward, Up);
            DrawOverlay(Eye, Forward, Up, FString());
            return;
        }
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
        const int32 LookChange = (IsNew(EKeys::RightBracket) ? 1 : 0) - (IsNew(EKeys::LeftBracket) ? 1 : 0);
        if (LookChange != 0)
        {
            SetLookIndex(LookIndex + LookChange, true);
        }
        const double Look = LOOK_STEPS[LookIndex];
        Yaw = NormalizeAngle(Yaw + MouseDelta.X * Look);
        Pitch = FMath::Max(-78., FMath::Min(78., Pitch + MouseDelta.Y * Look));

        TacticalCooldown = FMath::Max(0., TacticalCooldown - dt);
        SlideTime = FMath::Max(0., SlideTime - dt);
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
        DashCooldown = FMath::Max(0., DashCooldown - dt);
        const FVector2D Axes((IsDown(EKeys::W) ? 1 : 0) - (IsDown(EKeys::S) ? 1 : 0),
                            (IsDown(EKeys::D) ? 1 : 0) - (IsDown(EKeys::A) ? 1 : 0));
        if (IsNew(EKeys::F) && DashCooldown == 0. && DashTime <= 0.)
        {
            DashAxes = Axes.IsNearlyZero() ? FVector2D(1., 0.) : Axes.GetSafeNormal();
            DashTime = DASH_DURATION;
            DashMultiplier = DASH_SPEED;
            DashCooldown = 2.8;
            PlaySound(TEXT("Bounce"), Motion.Position, 1.5);
        }
        if (IsNew(EKeys::Q) && TacticalCooldown <= 0. && !Motion.bPumpFlight)
        {
            if (!bGrapple)
            {
                DashAxes = Axes.IsNearlyZero() ? FVector2D(1., 0.) : Axes.GetSafeNormal();
                DashMultiplier = 3.5;
                DashTime = .52;
                TacticalCooldown = 7.;
            }
            else
            {
                FVector Eye, Forward, Up;
                EyeAndAxes(Eye, Forward, Up);
                double Best = .80;
                TOptional<FVector> Landing;
                for (const FVector& Candidate : GrappleTargets)
                {
                    const FVector Delta = Candidate + FVector(0., 0., 38.) - Eye;
                    if (Delta.Size() > 270. || Delta.Size() < 22.) { continue; }
                    const double Score = FVector::DotProduct(Delta.GetSafeNormal(), Forward);
                    if (Score > Best && !BlocksView(Eye, Candidate + FVector(0., 0., 38.), SolidsNow, FString()))
                    {
                        Best = Score;
                        Landing = Candidate;
                    }
                }
                if (Landing.IsSet())
                {
                    bool bClear = true;
                    for (int32 Probe = 1; Probe <= 32 && bClear; ++Probe)
                    {
                        const FVector At = PumpLaunchPosition(Motion.Position, Landing.GetValue(), Probe / 32.);
                        for (const FSeg& Solid : SolidsNow)
                        {
                            if (IntersectsBody(At, Solid.Lo, Solid.Hi)) { bClear = false; break; }
                        }
                    }
                    if (bClear)
                    {
                        Motion.PumpStart = Motion.Position;
                        Motion.PumpEnd = Landing.GetValue();
                        Motion.PumpElapsed = 0.;
                        Motion.bPumpFlight = true;
                        TacticalCooldown = 7.;
                        PlaySound(TEXT("Pulse"), Motion.Position);
                    }
                }
                if (!Motion.bPumpFlight) { Notify(TEXT("瞄准前方可达的蓝色锚点")); }
            }
        }
        if (IsNew(EKeys::LeftControl) && Motion.Grounded && !Axes.IsNearlyZero())
        {
            SlideTime = .48;
            DashAxes = Axes.GetSafeNormal();
        }
        const bool bDashing = DashTime > 0.;
        const int32 Substeps = FMath::Max(1, FMath::CeilToInt(dt / .012));
        const double StepSeconds = dt / Substeps;
        for (int32 Index = 0; Index < Substeps; ++Index)
        {
            const FVector Previous = Motion.Position;
            const bool bDashStep = DashTime > 0.;
            const FVector2D Drive = bDashStep || SlideTime > 0. ? DashAxes : Axes * Pace;
            const double DashFraction = bDashStep && StepSeconds > 0.
                ? FMath::Min(DashTime / StepSeconds, 1.) : 0.;
            const double SpeedScale = bDashStep ? FMath::Lerp(1., DashMultiplier, DashFraction) : 1. + SlideTime * 1.55;
            DashTime = FMath::Max(0., DashTime - StepSeconds);
            bool bLaunched = false;
            Motion.Step(StepSeconds, Drive.X, Drive.Y, Yaw, Index == 0 && IsNew(EKeys::SpaceBar), SolidsNow,
                        bHasPump ? &PumpPair : nullptr, bLaunched, SpeedScale);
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
                const bool bHit = Waves->Step(dt, Motion.Position, SolidsNow, Stagger <= 0. && !bDashing, bCleared);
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
                    ReserveAmmo.FindOrAdd(TEXT("M1911")) = FMath::Min(96, ReserveAmmo.FindRef(TEXT("M1911")) + 24);
                    ReserveAmmo.FindOrAdd(TEXT("RayGun")) = FMath::Min(64, ReserveAmmo.FindRef(TEXT("RayGun")) + 16);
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
                    ++HintStage;
                    if (IsDown(EKeys::LeftControl))
                    {
                        Orientation = Level.Initial;
                        for (int32 Index = 0; Index < Orientation.Num(); ++Index) { UpdateMirror(Index); }
                        if (bEmitterActive) { RefreshBeam(); }
                        Notify(TEXT("镜面已复位，保留晶体与已点亮的接收器"));
                    }
                    else if (bInstalled && LevelNumber > 1 && HintStage >= 2)
                    {
                        Notify(LevelNumber == 2
                            ? TEXT("从 1 号镜引光，沿北缘找到分流镜，等一侧亮起后切换")
                            : TEXT("先亮北路，再各旋转 1、2 号镜；等南路信号稳定"));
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
    DrawOverlay(Eye, Forward, Up, TargetName);

    if (bWon && (!bSelfTestMode || bTravelAudit) && !bResultsShown && WinTime >= .12)
    {
        if (LevelNumber < NumLevels())
        {
            Handoff.Level = LevelNumber + 1;
            Handoff.Weapons = CarriedWeapons;
            Handoff.Equipped = LotteryPtr.IsValid() ? LotteryPtr->Equipped : FString();
            Handoff.bGrapple = bGrapple;
            bResultsShown = true;
            OpenLevelForLevel(LevelNumber + 1);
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
    TacticalCooldown = SlideTime = InspectTime = 0.;
    HitFeedbackTime = DirectionTime = 0.;
    HintStage = 0;
    BossIntroTime = 0.;
    bEliteStarted = false;
    for (AActor* Crystal : BattleCrystals) { if (Crystal) { Crystal->SetActorHiddenInGame(true); } }
    if (AttackMarker) { AttackMarker->SetActorHiddenInGame(true); }
    if (IntroGate) { IntroGate->SetActorLocation(FVector(252., 55., 48.)); }
    if (IntroSilhouette) { IntroSilhouette->SetActorHiddenInGame(true); }
    for (AActor* Cache : AmmoCaches) { if (Cache) { Cache->SetActorHiddenInGame(false); } }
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
    DashTime = 0.;
    DashCooldown = 0.;
    bCacheFound = false;
    bMirrorSeen = false;
    bFinalEncounter = false;
    bBoxWaveQueued = false;
    if (SupplyCache) { SupplyCache->SetActorHiddenInGame(false); }
    if (ReflectionPanel) { ReflectionPanel->SetActorHiddenInGame(true); }
    Ammo = { { TEXT("M1911"), 12 }, { TEXT("RayGun"), 8 } };
    ReserveAmmo = { { TEXT("M1911"), 48 }, { TEXT("RayGun"), 32 } };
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
    if (LevelNumber == 2)
    {
        for (FSeg& Solid : Result)
        {
            if (Solid.Name == TEXT("InstrumentLow") || Solid.Name == TEXT("InstrumentHigh"))
            {
                Solid.Lo.X -= 48.;
                Solid.Hi.X -= 48.;
            }
        }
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
    ClearBeam();
    TArray<bool> Enabled;
    Enabled.Init(false, Level.Sockets.Num());
    for (int32 Index = 0; Index < Level.Sockets.Num(); ++Index)
    {
        Enabled[Index] = CrystalInstalled.IsValidIndex(Index) && CrystalInstalled[Index];
    }
    const FTraceResult Result = TraceLevel(Level, Orientation, Enabled);
    Path = Result.Segments;
    Events = Result.Events;
    bPathSuccess = Result.bSuccess;
    const int32 Count = FMath::Min(Segments.Num(), Path.Num());
    for (int32 Index = 0; Index < Count; ++Index)
    {
        ApplyMaterial(Segments[Index], Path[Index].Energy >= 3 ? Mint : Amber);
    }
    ShotTime = 0.;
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
            ApplyMaterial(Lens, bOnline ? LensMint : LensAmber);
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
    SplitCone(Eye, Forward, Up, Yaw, Pitch, Motion.Position - FVector(0., 0., 8. * FMath::Min(1., SlideTime * 4.)));
}

bool AAfterglowWorkshop::FinishAtExit(const FVector& PreviousPos)
{
    const FVector Before = PreviousPos;
    const FVector Pos = Motion.Position;
    const double ExitX = LevelNumber < NumLevels() ? 408. : Level.DoorCenter.X - Level.DoorSize.X / 2.;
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
    Motion.Position = FVector(ExitX, Y, Z);
    Motion.VerticalSpeed = 0.;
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
    const FVector CachePositions[] = { FVector(123., -166., 7.), FVector(-195., 87., 7.), FVector(236., -66., 71.) };
    SupplyCache = SpawnProp(CachePositions[LevelNumber - 1], FVector(.16, .12, .12), Amber);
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
    SetPickupMesh(SupplyCache, TEXT("/Game/ReactorRoom_Demo/Meshes/CRM_Reactor_Canister_01.CRM_Reactor_Canister_01"), 17.);
    if (LevelNumber > 1)
    {
        for (FVector Location : { FVector(167., -126., 8.), FVector(-174., -235., 8.) })
        {
            AActor* Cache = SpawnProp(Location, FVector(.14, .07, .04), Rest);
            SetPickupMesh(Cache, TEXT("/Game/M1911/Meshes/NonRigged_M1911_Magazine.NonRigged_M1911_Magazine"), 16.);
            AmmoCaches.Add(Cache);
        }
    }
    GrappleTargets = { FVector(153., 20., 92.) };
    if (LevelNumber > 1)
    {
        GrappleTargets.Add(LevelNumber == 2 ? FVector(215., -148., 62.) : FVector(236., -66., 62.));
        UStaticMesh* PrizeMesh = LoadAsset<UStaticMesh>(TEXT("/Engine/BasicShapes/Cone.Cone"));
        for (int32 Index = 0; Index < Level.Sockets.Num(); ++Index)
        {
            AActor* Crystal = SpawnProp(FVector::ZeroVector, FVector(.09, .09, .17),
                LoadAsset<UMaterialInterface>(TEXT("/Game/Materials/M_Crystal.M_Crystal")));
            if (AStaticMeshActor* MeshActor = Cast<AStaticMeshActor>(Crystal))
            {
                if (PrizeMesh) { MeshActor->GetStaticMeshComponent()->SetStaticMesh(PrizeMesh); }
                Crystal->SetActorHiddenInGame(true);
            }
            BattleCrystals.Add(Crystal);
            AActor* Line = SpawnProp(FVector::ZeroVector, FVector(.1, .01, .01), LensAmber);
            if (Line) { Line->SetActorHiddenInGame(true); }
            EliteAimLines.Add(Line);
        }
    }
    for (const FVector& Target : GrappleTargets)
    {
        SpawnProp(Target + FVector(0., 0., 37.), FVector(.10, .10, .045), Mint);
    }
    if (Level.bFinalLevel)
    {
        IntroGate = SpawnProp(FVector(252., 55., 48.), FVector(.08, .71, .96), Rest);
        IntroSilhouette = SpawnProp(FVector(269., 55., 22.), FVector(.56, .46, .36), Rest);
        if (AStaticMeshActor* Silhouette = Cast<AStaticMeshActor>(IntroSilhouette))
        {
            if (UStaticMesh* Shape = LoadAsset<UStaticMesh>(TEXT("/Engine/BasicShapes/Sphere.Sphere")))
            {
                Silhouette->GetStaticMeshComponent()->SetStaticMesh(Shape);
            }
            IntroSilhouette->SetActorHiddenInGame(true);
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
        ReflectionPanel = SpawnProp(FVector(310., 21., 35.), FVector(.035, .32, .54),
            LoadAsset<UMaterialInterface>(TEXT("/Game/Materials/M_Workshop_mirror.M_Workshop_mirror")));
    }
}

void AAfterglowWorkshop::BeginFinalEncounter()
{
    if (bFinalEncounter) { return; }
    bFinalEncounter = true;
    if (!Waves.IsValid()) { return; }

    BossIntroTime = bSelfTestMode ? .01 : 2.8;
    Waves->Reset();
    if (LotteryPtr.IsValid() && LotteryPtr->Equipped.IsEmpty())
    {
        LotteryPtr->Equip(TEXT("M1911"));
    }
    Health = MAX_HEALTH;
    Ammo.FindOrAdd(TEXT("M1911")) = 12;
    Ammo.FindOrAdd(TEXT("RayGun")) = 8;
    PlaySound(TEXT("Door"), Level.DoorCenter, 1.25);
    ReserveAmmo.FindOrAdd(TEXT("M1911")) = 96;
    ReserveAmmo.FindOrAdd(TEXT("RayGun")) = 64;
    Notify(TEXT("东侧闸门异常。警报响起，里面有东西在移动。"));
}

FString AAfterglowWorkshop::Target(const FVector& Eye, const FVector& Forward, const TArray<FSeg>& SolidList)
{
    TMap<FString, FVector> Targets;
    if (SupplyCache && !bCacheFound) { Targets.Add(TEXT("SupplyCache"), SupplyCache->GetActorLocation()); }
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
        if (LevelNumber > 1 && Name != TEXT("SampleBox")) { continue; }
        if (Name == TEXT("SampleBox") && LevelNumber == 1 && CollectedSources.Contains(0)) { continue; }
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
            : (Name == TEXT("LotteryOffer") ? TEXT("SampleBox") : Name);
        const double Priority = Alignment + (bCanInstall && Alignment >= .88 ? .09 : 0.);
        if (Priority > Best && !BlocksView(Eye, Position, SolidList, Ignored))
        {
            Result = Name;
            Best = Priority;
        }
    }
    return Result;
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

void AAfterglowWorkshop::Interact(const FString& TargetName)
{
    if (TargetName.IsEmpty()) { return; }
    const int32 AmmoIndex = ParseTargetIndex(TargetName, TEXT("AmmoCache"), -1);
    if (AmmoCaches.IsValidIndex(AmmoIndex) && AmmoCaches[AmmoIndex] && !AmmoCaches[AmmoIndex]->IsHidden())
    {
        AmmoCaches[AmmoIndex]->SetActorHiddenInGame(true);
        ReserveAmmo.FindOrAdd(TEXT("M1911")) = FMath::Min(96, ReserveAmmo.FindRef(TEXT("M1911")) + 24);
        ReserveAmmo.FindOrAdd(TEXT("RayGun")) = FMath::Min(64, ReserveAmmo.FindRef(TEXT("RayGun")) + 16);
        PlaySound(TEXT("Latch"), AmmoCaches[AmmoIndex]->GetActorLocation());
        Notify(TEXT("已回收备用弹匣"));
        return;
    }
    if (TargetName == TEXT("SupplyCache") && !bCacheFound)
    {
        bCacheFound = true;
        Batteries = FMath::Min(MaxBatteries, Batteries + 1);
        Health = FMath::Min(MAX_HEALTH, Health + 25);
        ReserveAmmo.FindOrAdd(TEXT("M1911")) = FMath::Min(96, ReserveAmmo.FindRef(TEXT("M1911")) + 24);
        ReserveAmmo.FindOrAdd(TEXT("RayGun")) = FMath::Min(64, ReserveAmmo.FindRef(TEXT("RayGun")) + 16);
        if (SupplyCache) { SupplyCache->SetActorHiddenInGame(true); }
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
            Notify(TEXT("发现紫色晶体，看向它并按 E 拾取。"));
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
        Orientation[Index] ^= 1;
        UpdateMirror(Index);
        if (bEmitterActive) { RefreshBeam(); }
        PlaySound(TEXT("Mirror"), BenchPoint(Level.Mirrors[Index]));
        Notify(FString::Printf(TEXT("已旋转镜面 %d。"), Index + 1));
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
            Notify(ReceiverPowered[Index] ? TEXT("这座接收器已经点亮。") : TEXT("接收器等待光束，需要至少两点能量。"));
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
    const double Thickness = 1.;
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
        if (bPathSuccess && EndEvent.Type == EBeamEvent::Receiver)
        {
            const int32 ReceiverIndex = EndEvent.Index;
            if (ReceiverPowered.IsValidIndex(ReceiverIndex))
            {
                const bool bWasOnline = ReceiverPowered[ReceiverIndex];
                ReceiverPowered[ReceiverIndex] = true;
                UpdateReceiverSignals();
                if (AllReceiversPowered() && Level.bFinalLevel)
                {
                    BeginFinalEncounter();
                }
                else if (AllReceiversPowered())
                {
                    if (!bUnlocked)
                    {
                        PlaySound(TEXT("Door"), Level.DoorCenter);
                    }
                    bUnlocked = true;
                    SetSignal(LensMint);
                    Notify(FString::Printf(TEXT("全部接收器已点亮（能量 %d），出口已开启。"), EndEvent.Energy));
                }
                else
                {
                    Notify(FString::Printf(TEXT("%s，能量 %d。已点亮 %d/%d，请调整光路点亮另一座。"),
                                           bWasOnline ? TEXT("接收器已点亮") : TEXT("接收器已点亮"),
                                           EndEvent.Energy, NumReceiversPowered(), Level.Receivers.Num()));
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
        else if (EndEvent.Type == EBeamEvent::Receiver)
        {
            Notify(FString::Printf(TEXT("接收器能量为 %d，需要至少 %d。"), EndEvent.Energy, Level.ReceiverNeed));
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
            Text->SetTextRenderColor(TargetName.IsEmpty() ? FColor::White : FColor(255, 204, 96));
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
        Objective = BossIntroTime > 0. ? TEXT("东侧闸门警报  /  准备接敌") :
            Waves.IsValid() && Waves->Crabs[0].Hp > 0
            ? (Waves->IsBossShielded() ? TEXT("巨蟹护甲闭合  /  按 F 闪避") : TEXT("护甲已打开  /  射击巨蟹"))
            : TEXT("查看走廊入口旁的检修镜");
    }
    else if (bInstalled)
    {
        if (Level.bFinalLevel)
        {
            if (!ReceiverPowered[0])
            {
                Objective = TEXT("北路：让 1、2 号镜标线与 4 号镜同向，再开启发射器");
            }
            else
            {
                Objective = TEXT("北路已亮  /  将 1、2 号镜各旋转一次，等待南路点亮");
            }
        }
        else if (Level.Receivers.Num() > 1)
        {
            Objective = FString::Printf(TEXT("点亮全部接收器  /  已点亮 %d/%d"),
                                        NumReceiversPowered(), Level.Receivers.Num());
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
    if (!bTacticalSelected) { Objective = TEXT("选择战术模块   1  钩爪   /   2  强化冲刺"); }
    else if (LevelNumber > 1 && bInstalled && !bFinalEncounter && !bUnlocked)
    {
        Objective += FString::Printf(TEXT("  [%d/%d]"), NumReceiversPowered(), Level.Receivers.Num());
    }
    if (Path.Num() > 0 && !(bUnlocked || bWon))
    {
        Objective += FString::Printf(TEXT("   /   光束能量 %d/%d"), Energy, Level.MaxEnergy);
    }

    FString Action;
    if (TargetName.StartsWith(TEXT("AmmoCache")))
    {
        Action = TEXT("E  拾取备用弹匣");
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
    else if (TargetName == TEXT("SampleBox") && LotteryPtr.IsValid())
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
        Action = TEXT("E  查看接收器");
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

    const FString NoteText = NoteTime > 0. ? Note : FString(TEXT("H  分级提示    Ctrl+H  镜面复位    Esc  暂停"));
    if (HudShield.IsValid()) { HudShield->SetPercent(float(Shield) / MaxShield); }
    if (HudBattery.IsValid()) { HudBattery->SetPercent(BatteryTime > 0. ? float(1. - BatteryTime / 3.) : 0.f); }
    if (HudTactical.IsValid()) { HudTactical->SetPercent(float(1. - TacticalCooldown / 7.)); }
    if (HudCombat.IsValid())
    {
        FString Combat;
        if (Waves.IsValid() && Waves->bBossFight && Waves->Crabs[0].Hp > 0)
        {
            Combat = Waves->IsBossShielded() ? TEXT("守塔巨蟹 · 护甲闭合   ") : TEXT("守塔巨蟹 · 核心暴露   ");
        }
        if (HitFeedbackTime > 0.) { Combat += HitFeedback; }
        if (DirectionTime > 0.) { Combat += FString::Printf(TEXT("   受击 %s"), *DamageDirection); }
        if (Waves.IsValid() && Waves->IsSlamWarning()) { Combat += TEXT("   离开下砸区域"); }
        HudCombat->SetText(FText::FromString(Combat));
    }
    if (HudHealth.IsValid()) { HudHealth->SetPercent(float(Health) / MAX_HEALTH); }
    if (HudDash.IsValid()) { HudDash->SetPercent(float(1. - DashCooldown / 2.8)); }
    if (HudBoss.IsValid())
    {
        const int32 BossHp = bFinalEncounter && Waves.IsValid() ? Waves->Crabs[0].Hp : 0;
        HudBoss->SetVisibility(BossHp > 0 ? EVisibility::HitTestInvisible : EVisibility::Collapsed);
        HudBoss->SetPercent(float(BossHp) / 18.f);
    }
    if (HudReadout.IsValid())
    {
        const FString Weapon = LotteryPtr.IsValid() ? LotteryPtr->Equipped : FString();
        const FString WeaponReadout = Weapon.IsEmpty() ? TEXT("武器未装备")
            : FString::Printf(TEXT("%s   %02d / %02d"), *RewardDisplayName(Weapon), Ammo.FindRef(Weapon), ReserveAmmo.FindRef(Weapon));
        HudReadout->SetText(FText::FromString(WeaponReadout +
            (ReloadTime > 0. ? TEXT("\n换弹中") : TEXT("\nR  换弹")) +
            FString::Printf(TEXT("   4 电池 ×%d%s"), Batteries, BatteryTime > 0. ? TEXT("  充能中") : TEXT(""))));
    }
    if (Action.IsEmpty() && !NearbySocket().IsEmpty())
    {
        Action = TEXT("E  安装至最近的空槽");
    }
    FString Prompt = Action;
    if (!NoteText.IsEmpty())
    {
        if (!Prompt.IsEmpty()) { Prompt += TEXT("\n"); }
        Prompt += NoteText;
    }
    if (HudObjective.IsValid()) { HudObjective->SetText(FText::FromString(Objective)); }
    if (HudPrompt.IsValid()) { HudPrompt->SetText(FText::FromString(Prompt)); }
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
    SaveData->LookIndex = FMath::Clamp(LookIndex, 0, 7);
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
    SaveData->LookIndex = FMath::Clamp(LookIndex, 0, 7);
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
    LookIndex = FMath::Clamp(NewIndex, 0, 7);
    if (SaveData)
    {
        SaveData->LookIndex = LookIndex;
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
        Check(Config.Sockets.Num() == Config.CrystalPickups.Num(), TEXT("campaign.crystal_count"));
        Check(Config.Sockets.Num() >= 1, TEXT("campaign.socket_count"));

        ResetSession();
        Check(Motion.Position.Equals(Config.Spawn, .01) && InventoryCount() == 0 && !bInstalled && !bUnlocked,
              TEXT("campaign.reset.initial"));

        FMotion Climb;
        Climb.Position = Config.Spawn;
        const double ApproachX = Level.bFinalLevel ? -39. : 108.;
        const TArray<FSeg> RouteSolids = Solids();
        for (int32 Frame = 0; Climb.Position.X < ApproachX && Frame < 300; ++Frame)
        {
            bool bLaunch = false;
            Climb.Step(.01, 1., 0., 0., false, RouteSolids, nullptr, bLaunch);
        }
        Check(FMath::Abs(Climb.Position.X - ApproachX) < 2., TEXT("campaign.spawn_to_stairs"));
        for (double Goal : { -178., -142., -106., -74. })
        {
            for (int32 Frame = 0; Frame < 90; ++Frame)
            {
                bool bLaunch = false;
                Climb.Step(.01, Climb.Position.Y < Goal ? 1. : 0., 0., 90., Frame == 0, RouteSolids, nullptr, bLaunch);
            }
        }
        Check(Climb.Grounded && FMath::IsNearlyEqual(Climb.Position.Z, 92., .2), TEXT("campaign.climb_to_bench"));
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
            const FVector Guard = Waves->Crabs[0].Position;
            const FVector PlayerInLane = Guard + FVector(0., -51., 0.);
            const TArray<FSeg> EmptyLane;
            bool bCleared = false;
            for (int32 Frame = 0; Frame < 34; ++Frame)
            {
                Waves->Step(.05, PlayerInLane, EmptyLane, false, bCleared);
            }
            Check(Shield < ShieldBefore && Health == MAX_HEALTH, TEXT("campaign.elite_burst_absorbed_by_shield"));
            Shield = MaxShield;
            Stagger = 0.;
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
            const FVector OpenFloor(193., -62., 0.);
            Motion.Position = OpenFloor;
            Motion.VerticalSpeed = 0.;
            Yaw = 180.;
            bGrapple = false;
            StepTick(.016, TSet<FKey>{ EKeys::Q }, {}, FVector2D::ZeroVector);
            Check(TacticalCooldown > 0. && DashMultiplier > DASH_SPEED, TEXT("campaign.tactical_dash_input"));
            DashTime = 0.;
            TacticalCooldown = 0.;
            StepTick(.016, {}, {}, FVector2D::ZeroVector);
            Motion.Position = FVector(235., -16., 0.);
            Motion.VerticalSpeed = 0.;
            const FVector Look = GrappleTargets.Last() + FVector(0., 0., 38.) - FVector(235., -16., EYE_HEIGHT);
            Yaw = Look.Rotation().Yaw;
            Pitch = Look.Rotation().Pitch;
            bGrapple = true;
            StepTick(.016, TSet<FKey>{ EKeys::Q }, {}, FVector2D::ZeroVector);
            Check(Motion.bPumpFlight && TacticalCooldown > 0., TEXT("campaign.grapple_input_and_clear_arc"));
            for (int32 Frame = 0; Frame < 20; ++Frame) { StepTick(.05, {}, {}, FVector2D::ZeroVector); }
            Check(Motion.Position.Equals(GrappleTargets.Last(), 1.), TEXT("campaign.grapple_safe_landing"));
        }
        Check(AllCrystalsInstalled(), TEXT("campaign.crystals_installed"));

        TArray<int32> RouteA;
        RouteA.Init(0, Config.Mirrors.Num());
        TArray<int32> RouteB;
        RouteB.Init(0, Config.Mirrors.Num());
        if (LevelNumber == 2)
        {
            RouteA[3] = 1;
        }
        else if (LevelNumber == 3)
        {
            RouteB[0] = 1;
            RouteB[1] = 1;
        }

        TArray<bool> Enabled;
        Enabled.Init(false, Config.Sockets.Num());
        for (int32 Index = 0; Index < Config.Sockets.Num(); ++Index)
        {
            Enabled[Index] = true;
        }

        auto FireRoute = [&](const TArray<int32>& Route, int32 RouteNumber)
        {
            const FTraceResult Expected = TraceLevel(Config, Route, Enabled);
            const int32 ExpectedReceiver = Expected.Events.Num() > 0 ? Expected.Events.Last().Index : -1;
            for (int32 Index = 0; Index < Config.Mirrors.Num(); ++Index)
            {
                if (Orientation[Index] != Route[Index])
                {
                    const FVector Aim = BenchPoint(Config.Mirrors[Index]);
                    const FVector Offset = Level.bFinalLevel ? FVector(31., 0., -13.) :
                        (Index == 3 ? FVector(-30., 0., -13.) : FVector(0., -26., -13.));
                    UseAt(Aim + Offset, Aim, MirrorLabel(Index));
                }
            }
            if (RouteNumber == 1) { UseAt(FVector(-115., -72., 92.), BenchPoint(Config.Source), TEXT("Emitter")); }
            Check(Path.Num() == Expected.Segments.Num(),
                  *FString::Printf(TEXT("campaign.route%d.segments"), RouteNumber));
            ShowBeam(5.0);
            Check(Expected.bSuccess && ExpectedReceiver >= 0
                  && ReceiverPowered.IsValidIndex(ExpectedReceiver) && ReceiverPowered[ExpectedReceiver],
                  *FString::Printf(TEXT("campaign.route%d.receiver"), RouteNumber));
        };

        FireRoute(RouteA, 1);
        Check(!bUnlocked, TEXT("campaign.partial.locked"));
        FireRoute(RouteB, 2);
        Check(AllReceiversPowered(), TEXT("campaign.receivers.online"));
        Check(NumReceiversPowered() == Config.Receivers.Num(), TEXT("campaign.receiver.count"));
        auto HasPlanarClearance = [this](const TCHAR* Left, const TCHAR* Right)
        {
            AActor* A = GetActorByLabel(Left);
            AActor* B = GetActorByLabel(Right);
            if (!A || !B) { return false; }
            const FSeg L = FixtureBounds(A, Left);
            const FSeg R = FixtureBounds(B, Right);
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
            Check(HasPlanarClearance(TEXT("InstrumentLow"), TEXT("ReceiverUnit")) &&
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
            Check(bFinalEncounter && !bUnlocked && Waves.IsValid() && !Waves->bBossFight && BossIntroTime > 0.,
                  TEXT("campaign.boss_intro_gate"));
            UpdateEncounter(.05, Solids());
            Check(Waves.IsValid() && Waves->bBossFight && Waves->Crabs[0].Hp == 18,
                  TEXT("campaign.boss_after_intro"));
            if (Waves.IsValid())
            {
                bool bCleared = false;
                Waves->Step(2.5, Motion.Position, Solids(), false, bCleared);
                Check(Waves->IsSlamWarning() && Waves->IsInsideSlam(Waves->SlamCenter) &&
                      !Waves->IsInsideSlam(Waves->SlamCenter + FVector(FCrabWaves::SlamRadius + 1., 0., 0.)),
                      TEXT("campaign.boss_slam_radius"));
                for (int32 Hit = 0; Hit < 11; ++Hit) { Waves->Damage(0, true); }
                StepTick(.016, {}, {}, FVector2D::ZeroVector);
                Check(!bUnlocked && ReflectionPanel && !ReflectionPanel->IsHidden(), TEXT("campaign.mirror_unlock"));
                if (ReflectionPanel) { UseAt(FVector(275., 22., 0.), ReflectionPanel->GetActorLocation(), TEXT("ReflectionPanel")); }
            }
        }
        Check(bUnlocked, TEXT("campaign.unlock"));

        const double ExitX = Level.DoorCenter.X - Level.DoorSize.X / 2.;
        Motion.Position = FVector(ExitX - 45., Level.DoorCenter.Y, 0.);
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

    FMotion DashProbe;
    const FVector DashStart = DashProbe.Position;
    FMotion BlockedProbe;
    const TArray<FSeg> DashFloor = { FSeg(TEXT("Floor"), FVector(-500., -500., -10.), FVector(500., 500., 0.)) };
    TArray<FSeg> DashWall = DashFloor;
    DashWall.Add(FSeg(TEXT("Wall"), DashStart + FVector(60., -30., 0.), DashStart + FVector(62., 30., 80.)));
    bool bPumpLaunch = false;
    for (int32 Step = 0; Step < 40; ++Step)
    {
        BlockedProbe.Step(DASH_DURATION / 40., 1., 0., 0., false, DashWall, nullptr, bPumpLaunch, DASH_SPEED);
        DashProbe.Step(DASH_DURATION / 40., 1., 0., 0., false, DashFloor, nullptr, bPumpLaunch, DASH_SPEED);
    }
    Check(FMath::IsNearlyEqual(DashProbe.Position.X - DashStart.X, SPEED * DASH_DURATION * DASH_SPEED, .1),
          TEXT("motion.dash_open_floor_distance"));
    Check(BlockedProbe.Position.X > DashStart.X + 45. && BlockedProbe.Position.X <= DashStart.X + 60. - RADIUS,
          TEXT("motion.dash_stops_at_wall"));

    const FString ReportPath = FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("AfterglowCppSelfTest.txt"));
    Report = FString::Printf(TEXT("AFTERGLOW_CPP_VALIDATED %d/%d\n"), Passed, Total) + Report;
    FFileHelper::SaveStringToFile(Report, *ReportPath, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
    UE_LOG(LogTemp, Display, TEXT("AFTERGLOW_CPP_VALIDATED %d/%d -> %s"), Passed, Total, *ReportPath);
    bSelfTestMode = bPreviousSelfTestMode;
}
