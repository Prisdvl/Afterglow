// Afterglow runtime module: boots the C++ gameplay driver in packaged/standalone games.
#include "Afterglow.h"
#include "AfterglowWorkshop.h"
#include "Containers/Ticker.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

class FAfterglowModule : public FDefaultGameModuleImpl
{
public:
    virtual void StartupModule() override
    {
        FDefaultGameModuleImpl::StartupModule();

        bSelfTestRequested = FParse::Param(FCommandLine::Get(), TEXT("AfterglowSelfTest"));
#if WITH_EDITOR
        // In editor builds the Python workshop runtime drives PIE; the C++ driver is opt-in there.
        const bool bAllowed = FParse::Param(FCommandLine::Get(), TEXT("AfterglowCpp"));
#else
        const bool bAllowed = true;
#endif
        if (bAllowed)
        {
            TickerHandle = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateStatic(&FAfterglowModule::TickGame), 0.f);
        }
    }

    virtual void ShutdownModule() override
    {
        if (TickerHandle.IsValid())
        {
            FTSTicker::GetCoreTicker().RemoveTicker(TickerHandle);
            TickerHandle.Reset();
        }
        ActiveWorkshop.Reset();
        FDefaultGameModuleImpl::ShutdownModule();
    }

    static bool TickGame(float DeltaTime)
    {
        if (!GEngine) { return true; }

        UWorld* GameWorld = nullptr;
        for (const FWorldContext& Context : GEngine->GetWorldContexts())
        {
            UWorld* World = Context.World();
            if (!World) { continue; }
            bool bWantedType = false;
            if (Context.WorldType == EWorldType::Game) { bWantedType = true; }
#if WITH_EDITOR
            if (Context.WorldType == EWorldType::PIE && FParse::Param(FCommandLine::Get(), TEXT("AfterglowCpp"))) { bWantedType = true; }
#endif
            if (!bWantedType || !World->HasBegunPlay()) { continue; }
            if (!World->GetFirstPlayerController()) { continue; }
            const FString MapName = UWorld::RemovePIEPrefix(World->GetOutermost()->GetName());
            if (MapName.EndsWith(TEXT("AfterglowNightWatchExterior")) || MapName.EndsWith(TEXT("AfterglowNightWatchDressed"))
                || MapName.EndsWith(TEXT("AfterglowNightWatch")) || MapName.EndsWith(TEXT("AfterglowWorkshop"))
                || MapName.EndsWith(TEXT("AfterglowLevel2")) || MapName.EndsWith(TEXT("AfterglowLevel3")))
            {
                GameWorld = World;
                break;
            }
        }
        if (!GameWorld) { return true; }

        if (!bMapRedirected)
        {
            bMapRedirected = true;
            FString RequestedMap;
            if (FParse::Value(FCommandLine::Get(), TEXT("AfterglowTestMap="), RequestedMap) && !RequestedMap.IsEmpty())
            {
                UGameplayStatics::OpenLevel(GameWorld, FName(*RequestedMap), true);
                return true;
            }
        }

        AAfterglowWorkshop* Workshop = nullptr;
        if (ActiveWorkshop.IsValid() && ActiveWorkshop->GetWorld() == GameWorld)
        {
            Workshop = ActiveWorkshop.Get();
        }
        else
        {
            for (TActorIterator<AAfterglowWorkshop> It(GameWorld); It; ++It)
            {
                Workshop = *It;
                break;
            }
        }
        if (!Workshop)
        {
            FActorSpawnParameters Params;
            Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
            Params.ObjectFlags |= RF_Transient;
            Workshop = GameWorld->SpawnActor<AAfterglowWorkshop>(AAfterglowWorkshop::StaticClass(), FTransform::Identity, Params);
            if (Workshop)
            {
                ActiveWorkshop = Workshop;
                Workshop->InitSession(GameWorld->GetFirstPlayerController());
            }
        }
        if (Workshop && !Workshop->IsInitialized())
        {
            Workshop->InitSession(GameWorld->GetFirstPlayerController());
        }
        if (Workshop && Workshop->IsInitialized() && bSelfTestRequested)
        {
            bSelfTestRequested = false;
            Workshop->RunSelfTest();
            FPlatformMisc::RequestExit(false);
        }
        return true;
    }

    static FTSTicker::FDelegateHandle TickerHandle;
    static TWeakObjectPtr<AAfterglowWorkshop> ActiveWorkshop;
    static bool bSelfTestRequested;
    static bool bMapRedirected;
};

FTSTicker::FDelegateHandle FAfterglowModule::TickerHandle;
TWeakObjectPtr<AAfterglowWorkshop> FAfterglowModule::ActiveWorkshop;
bool FAfterglowModule::bSelfTestRequested = false;
bool FAfterglowModule::bMapRedirected = false;

IMPLEMENT_PRIMARY_GAME_MODULE(FAfterglowModule, Afterglow, "Afterglow");

bool UAfterglowLibrary::IsCppGameplayActive()
{
    return true;
}
