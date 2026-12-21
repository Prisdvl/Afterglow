// Slate menu overlay for the title, pause and level-results screens.
#include "AfterglowMenu.h"
#include "Rendering/DrawElements.h"
#include "Widgets/SLeafWidget.h"
#include "AfterglowLevels.h"
#include "Brushes/SlateColorBrush.h"
#include "Brushes/SlateDynamicImageBrush.h"
#include "Widgets/Images/SImage.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Fonts/SlateFontInfo.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/PlayerController.h"
#include "InputCoreTypes.h"
#include "Misc/Paths.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SSpinBox.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"

namespace
{
    FString TimeText(double Seconds, bool bHundredths)
    {
        Seconds = FMath::Max(0., Seconds);
        const int32 Minutes = static_cast<int32>(Seconds) / 60;
        const int32 WholeSeconds = static_cast<int32>(Seconds) % 60;
        if (bHundredths)
        {
            const int32 Hundredths = static_cast<int32>((Seconds - FMath::FloorToDouble(Seconds)) * 100.);
            return FString::Printf(TEXT("%02d:%02d.%02d"), Minutes, WholeSeconds, Hundredths);
        }
        return FString::Printf(TEXT("%02d:%02d"), Minutes, WholeSeconds);
    }

    class SPrismDisplay final : public SLeafWidget
    {
    public:
        SLATE_BEGIN_ARGS(SPrismDisplay) {}
        SLATE_END_ARGS()
        void Construct(const FArguments&) { ForceVolatile(true); }
        virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D(1.,1.); }
        virtual int32 OnPaint(const FPaintArgs&, const FGeometry& G, const FSlateRect&,
            FSlateWindowElementList& Draw, int32 Layer, const FWidgetStyle&, bool) const override
        {
            const FVector2f D(G.GetLocalSize());
            const FVector2f Origin(D.X*.735f,D.Y*.48f);
            const float R = FMath::Min(D.X*.19f,D.Y*.33f);
            const float T = float(FMath::Fmod(FPlatformTime::Seconds(), 600.));
            const FLinearColor Ice(.28f,.89f,1.f,.84f), Sun(1.f,.54f,.14f,1.f);
            auto Line = [&](FVector2f A, FVector2f B, FLinearColor Color, float Width=1.f)
            {
                TArray<FVector2f> Points{Origin+A*R,Origin+B*R};
                FSlateDrawElement::MakeLines(Draw,Layer,G.ToPaintGeometry(),Points,ESlateDrawEffect::None,Color,true,Width);
            };
            for (int32 I=0; I<120; ++I)
            {
                float A = PI*I/60.f;
                const FVector2f V(FMath::Cos(A),FMath::Sin(A));
                Line(V*.97f,V*(I%10==0 ? .90f : .948f),I%10==0 ? Sun : FLinearColor(.36f,.79f,1.f,.46f));
                if (I%30<24)
                {
                    A+=T*0.10472f;
                    Line(FVector2f(FMath::Cos(A),FMath::Sin(A))*.84f,
                         FVector2f(FMath::Cos(A+PI/60.f),FMath::Sin(A+PI/60.f))*.84f,
                         FLinearColor(.2f,.68f,.93f,.32f));
                }
            }
            const FVector2f Apex(0,-.73f), Foot(0,.73f);
            auto Rim = [&](float A){return FVector2f(.52f*FMath::Cos(A),.17f*FMath::Sin(A));};
            for(int32 I=0;I<6;I++)
            {
                const float A = I*PI/3.f+T*.15708f;
                const FVector2f P=Rim(A);
                auto C=Ice; C.A=FMath::Sin(A)>0 ? .97f : .32f;
                Line(P,Apex,C,1.8f); Line(P,Foot,C,1.8f); Line(P,Rim(A+PI/3.f),C,1.6f);
            }
            Line({-1.26f,0},{0,0},FLinearColor(1.f,.46f,.07f,.15f),11.f);
            Line({-1.26f,0},{0,0},Sun,2.f);
            for (int32 I=-1;I<=1;I++)
            {
                const FVector2f End(1.28f,.33f*I);
                Line({0,0},End,I==0?Sun:Ice,1.6f);
                const float Progress=FMath::Frac(T*.6f+.26f*I+1.f);
                Line(End*Progress,End*(Progress+.042f),FLinearColor::White,4.f);
            }
            return Layer;
        }
    };

    class SAfterglowMenuWidget : public SCompoundWidget
    {
    public:
        SLATE_BEGIN_ARGS(SAfterglowMenuWidget) {}
            SLATE_ARGUMENT(Afterglow::FAfterglowMenuModel, Model)
            SLATE_ARGUMENT(Afterglow::FAfterglowMenuActions, Actions)
            SLATE_ARGUMENT(bool, AllowEscapeClose)
        SLATE_END_ARGS()

        void Construct(const FArguments& InArgs)
        {
            using namespace Afterglow;

            const FAfterglowMenuModel Model = InArgs._Model;
            const FAfterglowMenuActions Acts = InArgs._Actions;
            Actions = Acts;
            bAllowEscapeClose = InArgs._AllowEscapeClose;

            ConsolePlate = MakeShared<FSlateDynamicImageBrush>(
                FName(*(FPaths::ProjectContentDir() / TEXT("UI/Story/OperationsPlate.png"))), FVector2D(620.,620.));
            FontPath = FPaths::ProjectContentDir() / TEXT("UI/Fonts/DroidSansFallback.ttf");
            const FLinearColor Gold(0.96, 0.76, 0.38, 1.f);
            const FLinearColor Teal(0.38, 0.93, 0.80, 1.f);
            const FLinearColor Pale(0.86, 0.93, 0.96, 1.f);
            const FLinearColor Dim(0.48, 0.58, 0.64, 1.f);

            auto MakeText = [this](const FString& String, float Size, const FLinearColor& Color, ETextJustify::Type Justify)
            {
                return SNew(STextBlock)
                    .Text(FText::FromString(String))
                    .Font(FSlateFontInfo(FontPath, Size))
                    .ColorAndOpacity(FSlateColor(Color))
                    .Justification(Justify);
            };

            auto AddRow = [](TSharedRef<SVerticalBox> Column, TSharedRef<SWidget> Widget, float TopPad, float BottomPad)
            {
                Column->AddSlot().AutoHeight().Padding(FMargin(0.f, TopPad, 0.f, BottomPad)).HAlign(HAlign_Center)[Widget];
            };

            auto MakeButton = [this, &Pale, &Dim](const FString& Label, TFunction<void()> OnClick, bool bEnabled,
                                                  bool bPrimary, float Width, float Height) -> TSharedRef<SWidget>
            {
                const FLinearColor Background = !bEnabled ? FLinearColor(0.055, 0.075, 0.095, 1.f)
                    : (bPrimary ? FLinearColor(0.12, 0.49, 0.70, 1.f) : FLinearColor(0.075, 0.15, 0.19, 1.f));
                const FLinearColor TextColor = !bEnabled ? FLinearColor(0.28, 0.34, 0.38, 1.f)
                    : (bPrimary ? FLinearColor(1.f, 1.f, 1.f, 1.f) : Pale);
                return SNew(SBox).WidthOverride(Width).HeightOverride(Height)
                [
                    SNew(SButton)
                    .ButtonColorAndOpacity(Background)
                    .IsEnabled(bEnabled)
                    .HAlign(HAlign_Left)
                    .VAlign(VAlign_Center)
                    .ContentPadding(FMargin(20.f, 0.f))
                    .OnClicked_Lambda([OnClick]() { if (OnClick) { OnClick(); } return FReply::Handled(); })
                    [
                        SNew(STextBlock)
                        .Text(FText::FromString((bPrimary ? FString(TEXT("▶    ")) : FString(TEXT("│    "))) + Label))
                        .Font(FSlateFontInfo(FontPath, 20.f))
                        .ColorAndOpacity(FSlateColor(TextColor))
                    ]
                ];
            };

            auto MakeMiniButton = [this, &Pale](const FString& Label, TFunction<void()> OnClick) -> TSharedRef<SWidget>
            {
                return SNew(SBox).WidthOverride(58.f).HeightOverride(46.f)
                [
                    SNew(SButton)
                    .ButtonColorAndOpacity(FLinearColor(0.08, 0.17, 0.21, 1.f))
                    .HAlign(HAlign_Center)
                    .VAlign(VAlign_Center)
                    .OnClicked_Lambda([OnClick]() { if (OnClick) { OnClick(); } return FReply::Handled(); })
                    [
                        SNew(STextBlock)
                        .Text(FText::FromString(Label))
                        .Font(FSlateFontInfo(FontPath, 23.f))
                        .ColorAndOpacity(FSlateColor(Pale))
                    ]
                ];
            };

            const float ButtonWidth = 520.f;
            TSharedRef<SVerticalBox> Column = SNew(SVerticalBox);

            if (Model.Type == EAfterglowMenuType::Main)
            {
                AddRow(Column, MakeText(TEXT("O R B I T A L    /    0 7       ───────      光学实验室"), 15.f, Teal, ETextJustify::Center), 0.f, 14.f);
                AddRow(Column, MakeText(TEXT("余光计划"), 72.f, Pale, ETextJustify::Center), 0.f, -4.f);
                AddRow(Column, MakeText(TEXT("A F T E R G L O W    /    最后一束光"), 20.f, Gold, ETextJustify::Center), 0.f, 6.f);
                AddRow(Column, MakeText(TEXT("空间站失联。实验室里，最后一台维修机器人醒了。"), 17.f, Pale, ETextJustify::Center), 0.f, 20.f);

                AddRow(Column, MakeButton(TEXT("开始游戏"), [Acts]() { if (Acts.StartLevel) { Acts.StartLevel(1); } },
                    true, true, ButtonWidth, 58.f), 0.f, 9.f);
                AddRow(Column, MakeButton(TEXT("继续游戏"), [Acts]() { if (Acts.Continue) { Acts.Continue(); } },
                    Model.bHasProgress, false, ButtonWidth, 58.f), 0.f, 16.f);

                AddRow(Column, MakeText(TEXT("───    任务区域    /    S E C T O R S    ───"), 15.f, Dim, ETextJustify::Center), 0.f, 6.f);
                for (int32 Level = 1; Level <= Model.NumLevels; ++Level)
                {
                    const FLevelConfig& Config = GetLevel(Level);
                    const bool bUnlocked = Level <= Model.UnlockedLevel;
                    const bool bCompleted = Model.Completed.IsValidIndex(Level - 1) && Model.Completed[Level - 1];
                    FString Status = TEXT("未解锁");
                    if (bUnlocked)
                    {
                        if (bCompleted)
                        {
                            Status = TEXT("已通关");
                            if (Model.BestTimes.IsValidIndex(Level - 1) && Model.BestTimes[Level - 1] > 0.f)
                            {
                                const FString BestRank = Model.BestRanks.IsValidIndex(Level - 1) ? Model.BestRanks[Level - 1] : TEXT("-");
                                Status += FString::Printf(TEXT("   最佳 %s  %s"), *BestRank, *TimeText(Model.BestTimes[Level - 1], false));
                            }
                        }
                        else
                        {
                            Status = TEXT("未通关");
                        }
                    }
                    const FString Label = FString::Printf(TEXT("%02d  %s      %s"), Level, *Config.Name, *Status);
                    const int32 ClickLevel = Level;
                    AddRow(Column, MakeButton(Label, [Acts, ClickLevel]() { if (Acts.StartLevel) { Acts.StartLevel(ClickLevel); } },
                        bUnlocked, false, ButtonWidth, 50.f), 0.f, 6.f);
                }

                AddRow(Column, MakeButton(TEXT("退出游戏"), [Acts]() { if (Acts.Quit) { Acts.Quit(); } },
                    true, false, ButtonWidth, 52.f), 14.f, 4.f);
                AddRow(Column, MakeText(TEXT("鼠标点击选择  ·  Esc 暂停  ·  R 换弹"), 14.f, Dim, ETextJustify::Center), 10.f, 0.f);
            }
            else if (Model.Type == EAfterglowMenuType::Pause)
            {
                AddRow(Column, MakeText(TEXT("///   AFTERGLOW      /      SYSTEM   HOLD     ──────   Ⅱ"), 14.f, Gold, ETextJustify::Left), 0.f, 16.f);
                AddRow(Column, MakeText(TEXT("战术暂停"), 39.f, Teal, ETextJustify::Center), 0.f, 2.f);
                const FLevelConfig& Config = GetLevel(Model.Level);
                AddRow(Column, MakeText(FString::Printf(TEXT("%s  /  %s"), *Config.HudTitle, *Config.Name), 17.f, Dim, ETextJustify::Center), 0.f, 18.f);
                AddRow(Column, MakeButton(TEXT("继续游戏"), [Acts]() { if (Acts.Resume) { Acts.Resume(); } },
                    true, true, ButtonWidth, 58.f), 0.f, 9.f);
                AddRow(Column, MakeButton(TEXT("重玩关卡"), [Acts]() { if (Acts.Restart) { Acts.Restart(); } },
                    true, false, ButtonWidth, 54.f), 0.f, 9.f);

                LookPercent = MakeShared<int32>(FMath::Clamp(Model.LookIndex, 10, 300));
                const TSharedPtr<int32> LookState = LookPercent;
                const auto ApplyLook = [Acts, LookState](int32 NewValue)
                {
                    *LookState = FMath::Clamp(NewValue, 10, 300);
                    if (Acts.SetLookIndex) { Acts.SetLookIndex(*LookState); }
                };
                TSharedRef<SHorizontalBox> LookRow = SNew(SHorizontalBox)
                    + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 12.f, 0.f)
                    [ MakeText(TEXT("鼠标灵敏度 %"), 17.f, Pale, ETextJustify::Left) ]
                    + SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
                    [
                        SNew(SSpinBox<int32>)
                        .Font(FSlateFontInfo(FontPath, 19.f)).MinDesiredWidth(155.f)
                        .ContentPadding(FMargin(14.f, 6.f))
                        .MinValue(10).MaxValue(300).MinSliderValue(10).MaxSliderValue(300)
                        .Delta(1).AlwaysUsesDeltaSnap(true)
                        .Value_Lambda([LookState]() { return *LookState; })
                        .OnValueCommitted_Lambda([ApplyLook](int32 Value, ETextCommit::Type) { ApplyLook(Value); })
                        .OnEndSliderMovement_Lambda([ApplyLook](int32 Value) { ApplyLook(Value); })
                    ];
                AddRow(Column, LookRow, 6.f, 16.f);

                AddRow(Column, MakeButton(TEXT("返回主菜单"), [Acts]() { if (Acts.MainMenu) { Acts.MainMenu(); } },
                    true, false, ButtonWidth, 52.f), 0.f, 9.f);
                AddRow(Column, MakeButton(TEXT("退出游戏"), [Acts]() { if (Acts.Quit) { Acts.Quit(); } },
                    true, false, ButtonWidth, 52.f), 0.f, 4.f);
                AddRow(Column, MakeText(TEXT("Esc 返回游戏"), 14.f, Dim, ETextJustify::Center), 12.f, 0.f);
            }
            else
            {
                const FLevelConfig& Config = GetLevel(Model.Level);
                AddRow(Column, MakeText(Config.bFinalLevel ? TEXT("终 章 完 成") : TEXT("通 往 下 一 站"), 46.f, Gold, ETextJustify::Center), 0.f, 2.f);
                AddRow(Column, MakeText(FString::Printf(TEXT("%s  /  %s"), *Config.HudTitle, *Config.Name), 18.f, Teal, ETextJustify::Center), 0.f, 12.f);

                AddRow(Column, MakeText(Model.Rank.IsEmpty() ? TEXT("-") : Model.Rank, 86.f, Gold, ETextJustify::Center), 0.f, 0.f);
                AddRow(Column, MakeText(TEXT("评 级"), 13.f, Dim, ETextJustify::Center), 0.f, 8.f);

                TSharedRef<SHorizontalBox> Stats = SNew(SHorizontalBox);
                auto AddStat = [&Stats, this, &Pale, &Dim](const FString& Name, const FString& Value)
                {
                    Stats->AddSlot().AutoWidth().Padding(20.f, 0.f)
                    [
                        SNew(SVerticalBox)
                        + SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)
                        [
                            SNew(STextBlock).Text(FText::FromString(Value)).Font(FSlateFontInfo(FontPath, 26.f)).ColorAndOpacity(FSlateColor(Pale))
                        ]
                        + SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, 3.f, 0.f, 0.f)
                        [
                            SNew(STextBlock).Text(FText::FromString(Name)).Font(FSlateFontInfo(FontPath, 13.f)).ColorAndOpacity(FSlateColor(Dim))
                        ]
                    ];
                };
                AddStat(TEXT("所用时间"), Model.TimeText);
                AddStat(TEXT("能量余量"), FString::Printf(TEXT("%d / %d"), Model.Energy, Model.MaxEnergy));
                AddRow(Column, Stats, 2.f, 14.f);

                if (!Model.FinalLine.IsEmpty())
                {
                    AddRow(Column, SNew(SBox).WidthOverride(530.f)
                    [
                        SNew(STextBlock)
                        .Text(FText::FromString(Model.FinalLine))
                        .Font(FSlateFontInfo(FontPath, 16.f))
                        .ColorAndOpacity(FSlateColor(Pale))
                        .Justification(ETextJustify::Center)
                        .AutoWrapText(true)
                        .WrapTextAt(530.f)
                    ], 0.f, 14.f);
                }

                if (Model.Level < Model.NumLevels)
                {
                    if (!Config.bFinalLevel)
                    {
                        AddRow(Column, MakeButton(FString::Printf(TEXT("走进%s"), *GetLevel(Model.Level + 1).Name), [Acts]() { if (Acts.NextLevel) { Acts.NextLevel(); } },
                            true, true, ButtonWidth, 58.f), 0.f, 9.f);
                    }
                }
                AddRow(Column, MakeButton(TEXT("重玩本关"), [Acts]() { if (Acts.Restart) { Acts.Restart(); } },
                    true, false, ButtonWidth, 52.f), 0.f, 8.f);
                AddRow(Column, MakeButton(TEXT("返回主菜单"), [Acts]() { if (Acts.MainMenu) { Acts.MainMenu(); } },
                    true, false, ButtonWidth, 52.f), 0.f, 6.f);
            }

            const bool bMainMenu = Model.Type == EAfterglowMenuType::Main;
            ChildSlot
            [
                SNew(SOverlay)
                + SOverlay::Slot()
                [
                    SNew(SBorder)
                    .BorderImage(bMainMenu ? &MainBackdropBrush : &BackdropBrush)
                ]
                + SOverlay::Slot()
                [
                    SNew(SPrismDisplay).Visibility(bMainMenu ? EVisibility::HitTestInvisible : EVisibility::Collapsed)
                ]
                + SOverlay::Slot().HAlign(bMainMenu ? HAlign_Left : HAlign_Center).VAlign(VAlign_Center).Padding(bMainMenu ? FMargin(60.f, 0.f, 0.f, 0.f) : FMargin(0.f))
                [
                    SNew(SBorder)
                    .BorderImage(bMainMenu ? static_cast<const FSlateBrush*>(&MainPanelBrush) : static_cast<const FSlateBrush*>(ConsolePlate.Get()))
                    .Padding(FMargin(52.f, 40.f, 96.f, 47.f))
                    [
                        SNew(SBox).WidthOverride(bMainMenu ? 534.f : 540.f)
                        [
                            Column
                        ]
                    ]
                ]
            ];
        }

        void UpdateLook(int32 Index)
        {
            if (LookPercent) { *LookPercent = FMath::Clamp(Index, 10, 300); }
        }

        virtual bool SupportsKeyboardFocus() const override { return true; }

        virtual FReply OnKeyDown(const FGeometry& MyGeometry, const FKeyEvent& InKeyEvent) override
        {
            if (InKeyEvent.GetKey() == EKeys::Escape && bAllowEscapeClose)
            {
                if (Actions.Resume) { Actions.Resume(); }
                return FReply::Handled();
            }
            return FReply::Unhandled();
        }

    private:
        Afterglow::FAfterglowMenuActions Actions;
        bool bAllowEscapeClose = false;
        FString FontPath;
        TUniquePtr<FSlateDynamicImageBrush> ReflectionImage;
        TSharedPtr<int32> LookPercent;
        FSlateColorBrush BackdropBrush = FSlateColorBrush(FLinearColor(0.006f, 0.013f, 0.022f, 0.68f));
        FSlateColorBrush MainBackdropBrush = FSlateColorBrush(FLinearColor(.002f, .009f, .022f, .86f));
        FSlateColorBrush MainPanelBrush = FSlateColorBrush(FLinearColor(.004f, .015f, .028f, .91f));
        TSharedPtr<FSlateDynamicImageBrush> ConsolePlate;
        FSlateColorBrush PanelBrush = FSlateColorBrush(FLinearColor(0.015f, 0.041f, 0.061f, 0.94f));
    };
}

namespace Afterglow
{
    TSharedPtr<FAfterglowMenu> FAfterglowMenu::Show(APlayerController* InPC, const FAfterglowMenuModel& Model,
                                                     FAfterglowMenuActions InActions, bool bAllowEscapeClose)
    {
        if (!GEngine || !GEngine->GameViewport || !InPC)
        {
            return nullptr;
        }

        TSharedPtr<FAfterglowMenu> Menu = MakeShared<FAfterglowMenu>();
        Menu->PC = InPC;
        Menu->Root = SNew(SAfterglowMenuWidget)
            .Model(Model)
            .Actions(MoveTemp(InActions))
            .AllowEscapeClose(bAllowEscapeClose);
        GEngine->GameViewport->AddViewportWidgetContent(Menu->Root.ToSharedRef(), 100);
        FSlateApplication::Get().SetAllUserFocus(Menu->Root, EFocusCause::SetDirectly);
        return Menu;
    }

    void FAfterglowMenu::Close()
    {
        if (Root.IsValid())
        {
            if (GEngine && GEngine->GameViewport)
            {
                GEngine->GameViewport->RemoveViewportWidgetContent(Root.ToSharedRef());
            }
            Root.Reset();
        }
    }

    void FAfterglowMenu::UpdateLook(int32 Index, int32 Percent)
    {
        TSharedPtr<SAfterglowMenuWidget> Widget = StaticCastSharedPtr<SAfterglowMenuWidget>(Root);
        if (Widget.IsValid())
        {
            Widget->UpdateLook(Index);
        }
    }
}
