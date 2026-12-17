// Combat feedback, health HUD, monologue widget, lottery box and projectiles.
#include "AfterglowParts.h"
#include "AfterglowWorkshop.h"
#include "Blueprint/UserWidget.h"
#include "Blueprint/WidgetLayoutLibrary.h"
#include "Components/TextBlock.h"
#include "Components/TextRenderComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/LightComponent.h"
#include "Camera/CameraComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Kismet/KismetMathLibrary.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"
#include "Sound/SoundBase.h"
#include "Materials/MaterialInterface.h"

namespace Afterglow
{
    namespace
    {
        const TCHAR* const WIDGET_CLASS_PATH = TEXT("/Game/UI/WBP_GPTMonologue.WBP_GPTMonologue_C");

        struct FLineDef { const TCHAR* Beat; const TCHAR* Text; double Duration; };
        const FLineDef StoryLines[] = {
            { TEXT("wake"), TEXT("主人的实验室。我应该是这里最后一个“人”了。"), 5.5 },
            { TEXT("log"), TEXT("值班记录的最后一行只有半句话。这是人类最后的痕迹吗？"), 5. },
            { TEXT("box"), TEXT("黄光里，一件件东西凭空成形。\nClaude 把这种现象写进过报告。我以为那只是个假设。"), 5. },
            { TEXT("claude"), TEXT("四台电视同时亮了。那些螃蟹是从屏幕里出来的。\n我认得它们的信号。Claude，人类的毁灭者。"), 5.5 },
            { TEXT("crystal"), TEXT("115 号样本。档案里的蓝光和它一模一样。据说蕴含着丰富的能量。"), 5. },
            { TEXT("socket"), TEXT("插槽摸起来还有一点温度。\n上一个把晶体放在这里的人，走出去了吗？"), 4.5 },
            { TEXT("exit"), TEXT("走廊里的灯亮了。\n我该出去吗？出去又有什么意义？"), 5.5 } };

        const FLineDef* FindLine(const FString& Beat)
        {
            for (const FLineDef& Line : StoryLines)
            {
                if (Beat == Line.Beat) { return &Line; }
            }
            return nullptr;
        }

        // workshop_random_box.py constants
        const TCHAR* const LOTTERY_BOX_NAME = TEXT("SampleBox");
        const TCHAR* const TEDDY_PREFIX = TEXT("LotteryTeddy");
        const double ITEM_X = -58.;
        const double ITEM_Y = 186.;
        const double REST_Z = 171.;
        const double OFFER_Z = 191.;
        const double OPEN_TIME = .35;
        const double ROLL_TIME = 1.65;
        const double CLOSE_TIME = .32;
        const double EQUIP_TIME = .28;
        const double HINGE_RADIUS = 12.5;
        const double LAMP_INTENSITY = .4;
        const TCHAR* const WEAPON_NAMES[2] = { TEXT("M1911"), TEXT("RayGun") };

        // workshop_projectiles.py constants
        const TCHAR* const PROJECTILE_LABELS[8] = {
            TEXT("WorkshopProjectile0"), TEXT("WorkshopProjectile1"), TEXT("WorkshopProjectile2"), TEXT("WorkshopProjectile3"),
            TEXT("WorkshopProjectile4"), TEXT("WorkshopProjectile5"), TEXT("WorkshopProjectile6"), TEXT("WorkshopProjectile7") };
    }

    // ================================================================== FWeaponFeedback
    void FWeaponFeedback::Init(AAfterglowWorkshop* InHost)
    {
        Host = InHost;
        UNiagaraSystem* Pistol = Host->LoadAsset<UNiagaraSystem>(TEXT("/Game/NW_MuzzleFX/Particle_FX/FXS_Pistol_MuzzleFlash.FXS_Pistol_MuzzleFlash"));
        UNiagaraSystem* Energy = Host->LoadAsset<UNiagaraSystem>(TEXT("/Game/NW_MuzzleFX/Particle_FX/FXS_NS_MuzzleFlash_09.FXS_NS_MuzzleFlash_09"));
        Effects.Add(TEXT("M1911"), Pistol);
        Effects.Add(TEXT("RayGun"), Energy ? Energy : Pistol);
        Sounds.Add(TEXT("M1911"), Host->LoadAsset<USoundBase>(TEXT("/Game/NW_MuzzleFX/Sound/Sfx/SC_Shot_001.SC_Shot_001")));
        Sounds.Add(TEXT("RayGun"), Host->LoadAsset<USoundBase>(TEXT("/Game/NW_MuzzleFX/Sound/Sfx/SC_GDKB187B_00_Cue.SC_GDKB187B_00_Cue")));
        Reset();
    }

    void FWeaponFeedback::Reset()
    {
        Elapsed = 1.;
        Cooldown = 0.;
        Weapon.Reset();
    }

    void FWeaponFeedback::Update(double dt)
    {
        Elapsed += dt;
        Cooldown = FMath::Max(0., Cooldown - dt);
    }

    bool FWeaponFeedback::Fire(const FString& InWeapon)
    {
        if (Cooldown > 0.) { return false; }
        Weapon = InWeapon;
        Elapsed = 0.;
        Cooldown = InWeapon == TEXT("M1911") ? .22 : .34;
        return true;
    }

    double FWeaponFeedback::Kick(const FString& InWeapon) const
    {
        if (Weapon != InWeapon) { return 0.; }
        const double K = FMath::Max(0., 1. - Elapsed / .20);
        return K * K;
    }

    FVector FWeaponFeedback::Flash(AActor* HeldActor, const FVector& Eye, UCameraComponent* Camera, double YawOffset) const
    {
        const FString Name = Weapon;
        FVector Muzzle = Eye;
        FRotator ActorRot(0., 0., 0.);
        if (HeldActor)
        {
            if (UStaticMeshComponent* SMC = HeldActor->FindComponentByClass<UStaticMeshComponent>())
            {
                if (UStaticMesh* Mesh = SMC->GetStaticMesh())
                {
                    const FBox Box = Mesh->GetBoundingBox();
                    const FVector Extent = Box.Max - Box.Min;
                    const bool bPistol = Name == TEXT("M1911");
                    const double FX = Box.Min.X + Extent.X * (bPistol ? 0. : .5);
                    const double FY = Box.Min.Y + Extent.Y * (bPistol ? .5 : 1.);
                    const double FZ = Box.Min.Z + Extent.Z * (bPistol ? .79 : .73);
                    Muzzle = UKismetMathLibrary::TransformLocation(HeldActor->GetActorTransform(), FVector(FX, FY, FZ));
                }
            }
            ActorRot = HeldActor->GetActorRotation();
        }
        const FRotator Rotation = UKismetMathLibrary::ComposeRotators(FRotator(0., -YawOffset, 0.), ActorRot);
        const FVector Forward = UKismetMathLibrary::GetForwardVector(Rotation);
        const double ViewScale = (Camera && Camera->bEnableFirstPersonScale) ? Camera->FirstPersonScale : 1.;
        const FVector Location = Eye + (Muzzle - Eye) * ViewScale + Forward * .30;
        const bool bPistol = Name == TEXT("M1911");
        if (UNiagaraSystem* Effect = Effects.FindRef(Name))
        {
            const double Scale = bPistol ? .018 : .015;
            UNiagaraFunctionLibrary::SpawnSystemAtLocation(Host, Effect, Location, Rotation, FVector(Scale), true, true, ENCPoolMethod::None, false);
        }
        if (USoundBase* Sound = Sounds.FindRef(Name))
        {
            UGameplayStatics::PlaySoundAtLocation(Host, Sound, Eye, FRotator(), bPistol ? .28f : .24f);
        }
        return Location;
    }

    // ================================================================== FHealthDisplay
    void FHealthDisplay::Init(AAfterglowWorkshop* InHost)
    {
        Host = InHost;
        Track = Host->GetActorByLabel(TEXT("HealthTrack"));
        Fill = Host->GetActorByLabel(TEXT("HealthFill"));
        Label = Host->GetActorByLabel(TEXT("HealthText"));
        Normal = Host->LoadAsset<UMaterialInterface>(TEXT("/Game/Materials/M_Workshop_mint.M_Workshop_mint"));
        Low = Host->LoadAsset<UMaterialInterface>(TEXT("/Game/Materials/M_Workshop_amber.M_Workshop_amber"));
        Previous = -1;
    }

    void FHealthDisplay::Draw(APlayerController* PC, UCameraComponent* Camera, const FVector& Eye, const FVector& Forward, const FVector& Up,
                              double Yaw, double Pitch, int32 Health, bool bShowLabel)
    {
        if (!Camera) { return; }
        const FVector2D Viewport = UWidgetLayoutLibrary::GetViewportSize(PC);
        const double Aspect = (Viewport.X && Viewport.Y) ? Viewport.X / Viewport.Y : 16. / 9.;
        const double Depth = 1.48;
        const double HalfWidth = Depth * FMath::Tan(FMath::DegreesToRadians(Camera->FieldOfView) / 2.);
        const double HalfHeight = HalfWidth / Aspect;
        const double Angle = FMath::DegreesToRadians(Yaw);
        const FVector Right(-FMath::Sin(Angle), FMath::Cos(Angle), 0.);
        const FVector Origin = Eye + Forward * Depth;
        const double Left = -.91 * HalfWidth;
        const double Bottom = -.86 * HalfHeight;
        const double BarWidth = .33 * HalfWidth;
        const double BarHeight = .048 * HalfHeight;
        const double Edge = .008 * HalfWidth;
        const double Amount = FMath::Max(0, Health) / double(MAX_HEALTH);
        const double FillWidth = (BarWidth - 2. * Edge) * Amount;
        const FRotator Rotation(Pitch, Yaw, 0.);

        struct FBarDef { AActor* Actor; double X; double SizeX; double SizeY; double Offset; };
        const FBarDef Bars[2] = {
            { Track, Left + BarWidth / 2., BarWidth, BarHeight, 0. },
            { Fill, Left + Edge + FillWidth / 2., FMath::Max(.0001, FillWidth), BarHeight * .65, .006 } };
        for (const FBarDef& Bar : Bars)
        {
            if (!Bar.Actor) { continue; }
            Bar.Actor->SetActorRotation(Rotation, ETeleportType::None);
            Bar.Actor->SetActorLocation(Origin + Right * Bar.X + Up * Bottom - Forward * Bar.Offset, false, nullptr, ETeleportType::None);
            Bar.Actor->SetActorScale3D(FVector(.00002, Bar.SizeX / 100., Bar.SizeY / 100.));
        }
        if (bShowLabel && Label)
        {
            Label->SetActorRotation(FRotator(-Pitch, Yaw + 180., 0.), ETeleportType::None);
            Label->SetActorLocation(Origin + Right * Left + Up * (Bottom + .061 * HalfHeight), false, nullptr, ETeleportType::None);
            if (UTextRenderComponent* TR = Label->FindComponentByClass<UTextRenderComponent>())
            {
                TR->SetWorldSize(.052 * HalfHeight);
                if (Health != Previous)
                {
                    TR->SetText(FText::FromString(FString::Printf(TEXT("HP  %03d"), Health)));
                }
            }
        }
        if (Health != Previous)
        {
            if (Fill)
            {
                if (UStaticMeshComponent* SMC = Fill->FindComponentByClass<UStaticMeshComponent>())
                {
                    SMC->SetMaterial(0, Health <= 30 ? Low : Normal);
                }
                Fill->SetActorHiddenInGame(Health == 0);
            }
            Previous = Health;
        }
    }

    // ================================================================== FMonologue
    TUniquePtr<FMonologue> FMonologue::Create(AAfterglowWorkshop* Host, APlayerController* PC)
    {
        if (!Host || !PC) { return nullptr; }
        UClass* WidgetClass = LoadClass<UUserWidget>(nullptr, WIDGET_CLASS_PATH);
        if (!WidgetClass)
        {
            UE_LOG(LogTemp, Warning, TEXT("Afterglow: monologue widget class missing"));
            return nullptr;
        }
        UUserWidget* Widget = CreateWidget<UUserWidget>(PC, WidgetClass);
        if (!Widget)
        {
            UE_LOG(LogTemp, Warning, TEXT("Afterglow: monologue widget could not be created"));
            return nullptr;
        }
        UTextBlock* Text = Cast<UTextBlock>(Widget->GetWidgetFromName(FName(TEXT("MonologueText"))));
        if (!Text)
        {
            UE_LOG(LogTemp, Warning, TEXT("Afterglow: monologue text block missing"));
            return nullptr;
        }
        Widget->AddToViewport(20);
        TUniquePtr<FMonologue> Result = MakeUnique<FMonologue>();
        Result->Widget = Widget;
        Result->Text = Text;
        Host->SetStoryWidget(Widget);
        Result->Reset();
        return Result;
    }

    void FMonologue::Reset()
    {
        Pending.Reset();
        Seen.Reset();
        if (Widget) { Widget->SetVisibility(ESlateVisibility::Collapsed); }
        Time = .65;
        bVisible = false;
        Enqueue(TEXT("wake"));
    }

    void FMonologue::Enqueue(const FString& Beat)
    {
        if (!Seen.Contains(Beat))
        {
            Seen.Add(Beat);
            Pending.Add(Beat);
        }
    }

    void FMonologue::SetLine(const FString& Beat, const FString& InText, double Duration)
    {
        Overrides.Add(Beat, InText);
        OverrideDurations.Add(Beat, Duration);
    }

    void FMonologue::Conclude(const FString& Beat)
    {
        Pending.Reset();
        Time = FMath::Min(Time, 1.2);
        Enqueue(Beat);
    }

    void FMonologue::Update(double dt)
    {
        Time -= dt;
        if (Time > 0.) { return; }
        if (bVisible)
        {
            if (Widget) { Widget->SetVisibility(ESlateVisibility::Collapsed); }
            bVisible = false;
            Time = .32;
        }
        else if (Pending.Num())
        {
            const FString Beat = Pending[0];
            Pending.RemoveAt(0, 1, EAllowShrinking::No);
            const FLineDef* Line = FindLine(Beat);
            const FString* Override = Overrides.Find(Beat);
            if (Line || Override)
            {
                const double* CustomDuration = OverrideDurations.Find(Beat);
                Time = CustomDuration ? *CustomDuration : (Line ? Line->Duration : 5.);
                const FString LineText = Override ? *Override : FString(Line->Text);
                if (Text) { Text->SetText(FText::FromString(LineText)); }
                if (Widget) { Widget->SetVisibility(ESlateVisibility::HitTestInvisible); }
                bVisible = true;
            }
        }
    }

    // ================================================================== FLottery
    FLottery::FLottery(AAfterglowWorkshop* InHost) : Host(InHost)
    {
        Lid = Host->GetActorByLabel(TEXT("SampleBoxLid"));
        Cap = Host->GetActorByLabel(TEXT("LotteryCap"));
        if (!Cap) { Cap = Lid; }
        Casing = Host->GetActorByLabel(TEXT("LotteryCasing"));
        if (AActor* LightActor = Host->GetActorByLabel(TEXT("LotteryInteriorLight")))
        {
            Light = LightActor->FindComponentByClass<ULightComponent>();
        }
        Crystal = Host->GetActorByLabel(TEXT("HiddenCrystal"));

        PrizeOrder.Add(TEXT("Teddy"));
        PrizeOrder.Add(TEXT("Crystal"));
        Prizes.Add(TEXT("Teddy"), {});
        if (Crystal) { Prizes.FindOrAdd(TEXT("Crystal")).Add({ Crystal, FVector::ZeroVector }); }
        PrizeYaws.Add(TEXT("Crystal"), Crystal ? Crystal->GetActorRotation().Yaw : 0.);

        for (const TCHAR* Name : WEAPON_NAMES)
        {
            AActor* HeldActor = Host->GetActorByLabel(FString::Printf(TEXT("LotteryHeld%s"), Name));
            AActor* PrizeActor = Host->GetActorByLabel(FString::Printf(TEXT("LotteryPrize%s"), Name));
            if (HeldActor && PrizeActor)
            {
                const FString Key(Name);
                HeldOrder.Add(Key);
                Held.Add(Key, HeldActor);
                HeldYaws.Add(Key, HeldActor->GetActorRotation().Yaw);
                PrizeOrder.Add(Key);
                Prizes.FindOrAdd(Key).Add({ PrizeActor, FVector::ZeroVector });
                PrizeYaws.Add(Key, PrizeActor->GetActorRotation().Yaw);
            }
        }

        for (const TPair<FString, AActor*>& Pair : Host->GetActors())
        {
            if (Pair.Value && Pair.Key.StartsWith(TEDDY_PREFIX))
            {
                Prizes.FindOrAdd(TEXT("Teddy")).Add({ Pair.Value, Pair.Value->GetActorLocation() - FVector(ITEM_X, ITEM_Y, REST_Z) });
            }
        }

        Choices.Add(TEXT("Teddy"));
        Choices.Add(TEXT("Crystal"));
        for (const FString& Name : HeldOrder) { Choices.Add(Name); }

        for (TPair<FString, TArray<FPrizePart>>& Pair : Prizes)
        {
            for (FPrizePart& Part : Pair.Value)
            {
                if (Part.Actor)
                {
                    if (UStaticMeshComponent* SMC = Part.Actor->FindComponentByClass<UStaticMeshComponent>())
                    {
                        SMC->SetVisibility(true);
                    }
                }
            }
        }
        for (const FString& Name : HeldOrder)
        {
            if (AActor* HeldActor = Held.FindRef(Name))
            {
                if (UStaticMeshComponent* SMC = HeldActor->FindComponentByClass<UStaticMeshComponent>())
                {
                    SMC->SetVisibility(true);
                }
            }
        }
        Reset();
    }

    void FLottery::Reset()
    {
        State = TEXT("closed");
        Elapsed = 0.;
        Reward.Reset();
        DrawCount = 0;
        Equipped.Reset();
        EquipElapsed = 0.;
        for (const FString& Name : HeldOrder)
        {
            if (AActor* HeldActor = Held.FindRef(Name)) { HeldActor->SetActorHiddenInGame(true); }
        }
        SetLid(0.);
        Display(FString(), REST_Z);
        if (Light) { Light->SetIntensity(0.f); }
    }

    void FLottery::SetLid(double Openness)
    {
        if (!Lid) { return; }
        const double Angle = 78. * Openness;
        const double Rad = FMath::DegreesToRadians(Angle);
        const FVector Box = BOXES[2].Pos;
        Lid->SetActorLocation(FVector(Box.X, Box.Y + HINGE_RADIUS * (1. - FMath::Cos(Rad)),
                                      Box.Z - 1. + HINGE_RADIUS * FMath::Sin(Rad)), false, nullptr, ETeleportType::None);
        Lid->SetActorRotation(FRotator(0., 0., Angle), ETeleportType::None);
    }

    void FLottery::CenterActor(AActor* Actor, const FVector& Target)
    {
        if (!Actor) { return; }
        FVector Center, Extent;
        Actor->GetActorBounds(false, Center, Extent);
        Actor->SetActorLocation(Actor->GetActorLocation() + (Target - Center), false, nullptr, ETeleportType::None);
    }

    void FLottery::Display(const FString& Choice, double Height)
    {
        const FVector Center(ITEM_X, ITEM_Y, Height);
        for (const FString& Name : PrizeOrder)
        {
            TArray<FPrizePart>* Parts = Prizes.Find(Name);
            if (!Parts) { continue; }
            for (FPrizePart& Part : *Parts)
            {
                if (!Part.Actor) { continue; }
                Part.Actor->SetActorHiddenInGame(Name != Choice);
                if (Name != Choice || Choice.IsEmpty()) { continue; }
                const double* PrizeYaw = PrizeYaws.Find(Name);
                if (PrizeYaw)
                {
                    const double Yaw = *PrizeYaw + (Name == TEXT("Crystal") ? 90. * Elapsed : 0.);
                    Part.Actor->SetActorRotation(FRotator(0., Yaw, 0.), ETeleportType::None);
                    CenterActor(Part.Actor, Center);
                }
                else
                {
                    Part.Actor->SetActorLocation(Center + Part.Offset, false, nullptr, ETeleportType::None);
                }
            }
        }
    }

    void FLottery::Start()
    {
        ++DrawCount;
        if (DrawCount == 1 && HeldOrder.Num())
        {
            Reward = HeldOrder[FMath::RandRange(0, HeldOrder.Num() - 1)];
        }
        else if (DrawCount == 2)
        {
            Reward = TEXT("Crystal");
        }
        else
        {
            Reward = Choices[FMath::RandRange(0, Choices.Num() - 1)];
        }
        State = TEXT("rolling");
        Elapsed = 0.;
        Display(TEXT("Teddy"), REST_Z);
    }

    FString FLottery::Collect()
    {
        const FString Result = Reward;
        State = TEXT("closing");
        Elapsed = 0.;
        Display(FString(), REST_Z);
        return Result;
    }

    void FLottery::Equip(const FString& InReward)
    {
        Equipped = InReward;
        EquipElapsed = 0.;
        for (const FString& Name : HeldOrder)
        {
            if (AActor* HeldActor = Held.FindRef(Name)) { HeldActor->SetActorHiddenInGame(true); }
        }
    }

    void FLottery::DrawHeld(double dt, const FVector& Eye, const FVector& Forward, const FVector& Up, double Yaw, double Pitch,
                            bool bMoving, double Kick)
    {
        if (Equipped.IsEmpty()) { return; }
        EquipElapsed += dt;
        const double Progress = FMath::Min(1., EquipElapsed / EQUIP_TIME);
        const double Lowered = FMath::Pow(1. - Progress, 3.);
        const double Sway = FMath::Sin(EquipElapsed * (bMoving ? 11. : 2.5)) * (bMoving ? .20 : .07);
        const double Radians = FMath::DegreesToRadians(Yaw);
        const FVector Right(-FMath::Sin(Radians), FMath::Cos(Radians), 0.);
        AActor* Actor = Held.FindRef(Equipped);
        if (!Actor) { return; }
        const double* HeldYaw = HeldYaws.Find(Equipped);
        const double YawOffset = (HeldYaw ? *HeldYaw : 0.) - 8.;
        const FRotator KickRotation(10. * Kick - 18. * Lowered, 0., 0.);
        const FRotator Local = UKismetMathLibrary::ComposeRotators(FRotator(0., YawOffset, -7.), KickRotation);
        Actor->SetActorRotation(UKismetMathLibrary::ComposeRotators(Local, FRotator(Pitch, Yaw, 0.)), ETeleportType::None);
        const FVector Center = Eye + Forward * (14. - 2.1 * Kick) + Right * (7.1 + Sway)
            - Up * (5.4 + 10. * Lowered - Sway - .55 * Kick);
        CenterActor(Actor, Center);
        Actor->SetActorHiddenInGame(false);
    }

    void FLottery::Update(double dt)
    {
        if (State == TEXT("rolling"))
        {
            Elapsed = FMath::Min(Elapsed + dt, ROLL_TIME);
            const double Progress = Elapsed / ROLL_TIME;
            const double Opening = FMath::Min(1., Elapsed / OPEN_TIME);
            SetLid(Opening);
            if (Light) { Light->SetIntensity(float(LAMP_INTENSITY * Opening)); }
            const double Height = REST_Z + (OFFER_Z - REST_Z) * (Progress * (2. - Progress));
            if (Progress >= 1.)
            {
                State = TEXT("ready");
                Display(Reward, OFFER_Z);
            }
            else
            {
                const int32 Flash = int32(18. * Progress * (2. - Progress));
                Display(Choices[Flash % Choices.Num()], Height);
            }
        }
        else if (State == TEXT("closing"))
        {
            Elapsed = FMath::Min(Elapsed + dt, CLOSE_TIME);
            const double Openness = 1. - Elapsed / CLOSE_TIME;
            SetLid(Openness);
            if (Light) { Light->SetIntensity(float(LAMP_INTENSITY * Openness)); }
            if (Openness <= 0.)
            {
                State = TEXT("closed");
            }
        }
    }

    // ================================================================== FProjectiles
    void FProjectiles::Init(AAfterglowWorkshop* InHost, const TMap<FString, AActor*>& Actors)
    {
        Host = InHost;
        for (const TCHAR* Label : PROJECTILE_LABELS)
        {
            if (AActor* const* Found = Actors.Find(FString(Label)))
            {
                if (*Found) { Pool.Add(*Found); }
            }
        }
        Materials.Add(TEXT("M1911"), Host->LoadAsset<UMaterialInterface>(TEXT("/Game/Materials/M_Workshop_amber.M_Workshop_amber")));
        Materials.Add(TEXT("RayGun"), Host->LoadAsset<UMaterialInterface>(TEXT("/Game/Materials/M_Workshop_mint.M_Workshop_mint")));
        Impact = Host->LoadAsset<UNiagaraSystem>(TEXT("/Game/NW_MuzzleFX/Particle_FX/FXS_Sonicboom_2_NoWhite.FXS_Sonicboom_2_NoWhite"));
        Reset();
    }

    void FProjectiles::Reset()
    {
        for (AActor* Actor : Pool)
        {
            if (Actor) { Actor->SetActorHiddenInGame(true); }
        }
        ActiveList.Reset();
    }

    bool FProjectiles::FirstImpact(const FVector& Origin, const FVector& Dir, double Reach, const TArray<FSeg>& Solids,
                                   FCrabWaves* Waves, double& OutDistance, int32& OutCrab)
    {
        const FVector End = Origin + Dir * Reach;
        bool bWall = false;
        double Wall = 0.;
        for (const FSeg& Solid : Solids)
        {
            const TOptional<double> Entry = BoxEntry(Origin, End, Solid.Lo, Solid.Hi);
            if (Entry.IsSet() && (!bWall || *Entry < Wall))
            {
                Wall = *Entry;
                bWall = true;
            }
        }
        const double Limit = bWall ? Wall * Reach : Reach;
        if (Waves)
        {
            double CrabReach = Limit;
            const int32 Index = Waves->FindFirstHit(Origin, Dir, CrabReach);
            if (Index >= 0 && (!bWall || CrabReach < Limit))
            {
                OutDistance = CrabReach;
                OutCrab = Index;
                return true;
            }
        }
        if (bWall)
        {
            OutDistance = Limit;
            OutCrab = -1;
            return true;
        }
        return false;
    }

    void FProjectiles::Launch(const FString& InWeapon, FVector Muzzle, const FVector& Eye, const FVector& Forward,
                              const TArray<FSeg>& Solids, FCrabWaves* Waves)
    {
        double HitDistance = 0.;
        int32 HitCrab = -1;
        const bool bHasHit = FirstImpact(Eye, Forward, Range, Solids, Waves, HitDistance, HitCrab);
        const double AimDistance = bHasHit ? HitDistance : Range;
        if (AimDistance <= FVector::Dist(Eye, Muzzle) || BlocksView(Eye, Muzzle, Solids, FString()))
        {
            Muzzle = Eye;
        }
        const FVector Aim = Eye + Forward * AimDistance;
        const double Length = FVector::Dist(Muzzle, Aim);
        const FVector Direction = Length > 0. ? (Aim - Muzzle) / Length : Forward;

        AActor* Visual = nullptr;
        for (AActor* Actor : Pool)
        {
            bool bUsed = false;
            for (const FProjectile& P : ActiveList)
            {
                if (P.Visual == Actor) { bUsed = true; break; }
            }
            if (!bUsed) { Visual = Actor; break; }
        }

        FProjectile Projectile;
        Projectile.Weapon = InWeapon;
        Projectile.Position = Muzzle;
        Projectile.Direction = Direction;
        Projectile.Visual = Visual;
        Projectile.Remaining = Range;
        if (Visual)
        {
            if (UMaterialInterface* const* Mat = Materials.Find(InWeapon))
            {
                if (UStaticMeshComponent* SMC = Visual->FindComponentByClass<UStaticMeshComponent>()) { SMC->SetMaterial(0, *Mat); }
            }
            const bool bPistol = InWeapon == TEXT("M1911");
            Visual->SetActorScale3D(bPistol ? FVector(.085, .014, .014) : FVector(.135, .047, .047));
            Visual->SetActorRotation(UKismetMathLibrary::MakeRotFromX(Direction), ETeleportType::None);
            Visual->SetActorLocation(Muzzle, false, nullptr, ETeleportType::None);
            Visual->SetActorHiddenInGame(false);
        }
        ActiveList.Add(Projectile);
    }

    void FProjectiles::Land(const FProjectile& P, const FVector& Point, int32 CrabIndex, FCrabWaves* Waves)
    {
        if (P.Weapon == TEXT("RayGun"))
        {
            if (Waves) { Waves->DamageArea(Point, BlastRadius); }
            if (Impact)
            {
                const FRotator Rotation = UKismetMathLibrary::MakeRotFromX(P.Direction);
                const FVector Location = Advance(Point, P.Direction, -.8);
                UNiagaraFunctionLibrary::SpawnSystemAtLocation(Host, Impact, Location, Rotation, FVector(.15, .15, .15), true, true, ENCPoolMethod::None, false);
            }
        }
        else if (CrabIndex >= 0 && Waves)
        {
            Waves->Damage(CrabIndex);
        }
    }

    void FProjectiles::Update(double dt, const TArray<FSeg>& Solids, FCrabWaves* Waves)
    {
        if (dt <= 0.) { return; }
        TArray<FProjectile> Flying;
        for (FProjectile P : ActiveList)
        {
            const double Speed = P.Weapon == TEXT("M1911") ? 430. : 270.;
            const double Step = FMath::Min(P.Remaining, Speed * dt);
            double HitDistance = 0.;
            int32 HitCrab = -1;
            if (FirstImpact(P.Position, P.Direction, Step, Solids, Waves, HitDistance, HitCrab))
            {
                Land(P, Advance(P.Position, P.Direction, HitDistance), HitCrab, Waves);
                if (P.Visual) { P.Visual->SetActorHiddenInGame(true); }
            }
            else if (P.Remaining > Step)
            {
                P.Position = Advance(P.Position, P.Direction, Step);
                P.Remaining -= Step;
                if (P.Visual) { P.Visual->SetActorLocation(P.Position, false, nullptr, ETeleportType::None); }
                Flying.Add(P);
            }
            else if (P.Visual)
            {
                P.Visual->SetActorHiddenInGame(true);
            }
        }
        ActiveList = MoveTemp(Flying);
    }
}
