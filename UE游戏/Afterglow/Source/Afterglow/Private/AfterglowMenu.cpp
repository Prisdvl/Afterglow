// Slate menu overlay for the title, pause and level-results screens.
#include "AfterglowMenu.h"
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
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"

namespace
{
    const TCHAR* const LOOK_PERCENTS[8] = { TEXT("41%"), TEXT("59%"), TEXT("76%"), TEXT("100%"), TEXT("129%"), TEXT("171%"), TEXT("224%"), TEXT("282%") };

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

    FString SensitivityText(int32 Index)
    {
        return LOOK_PERCENTS[FMath::Clamp(Index, 0, 7)];
    }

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
                    : (bPrimary ? FLinearColor(0.19, 0.62, 0.54, 1.f) : FLinearColor(0.075, 0.15, 0.19, 1.f));
                const FLinearColor TextColor = !bEnabled ? FLinearColor(0.28, 0.34, 0.38, 1.f)
                    : (bPrimary ? FLinearColor(1.f, 1.f, 1.f, 1.f) : Pale);
                return SNew(SBox).WidthOverride(Width).HeightOverride(Height)
                [
                    SNew(SButton)
                    .ButtonColorAndOpacity(Background)
                    .IsEnabled(bEnabled)
                    .HAlign(HAlign_Center)
                    .VAlign(VAlign_Center)
                    .ContentPadding(FMargin(6.f, 0.f))
                    .OnClicked_Lambda([OnClick]() { if (OnClick) { OnClick(); } return FReply::Handled(); })
                    [
                        SNew(STextBlock)
                        .Text(FText::FromString(Label))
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
                AddRow(Column, MakeText(TEXT("余光计划"), 68.f, Gold, ETextJustify::Center), 0.f, -4.f);
                AddRow(Column, MakeText(TEXT("A F T E R G L O W"), 16.f, Teal, ETextJustify::Center), 0.f, 6.f);
                AddRow(Column, MakeText(TEXT("空间站失联。实验室里，最后一台维修机器人醒了。"), 17.f, Pale, ETextJustify::Center), 0.f, 20.f);

                AddRow(Column, MakeButton(TEXT("开始游戏"), [Acts]() { if (Acts.StartLevel) { Acts.StartLevel(1); } },
                    true, true, ButtonWidth, 58.f), 0.f, 9.f);
                AddRow(Column, MakeButton(TEXT("继续游戏"), [Acts]() { if (Acts.Continue) { Acts.Continue(); } },
                    Model.bHasProgress, false, ButtonWidth, 58.f), 0.f, 16.f);

                AddRow(Column, MakeText(TEXT("选择已解锁的区域"), 15.f, Dim, ETextJustify::Center), 0.f, 6.f);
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
                        bUnlocked, false, ButtonWidth + 30.f, 50.f), 0.f, 6.f);
                }

                AddRow(Column, MakeButton(TEXT("退出游戏"), [Acts]() { if (Acts.Quit) { Acts.Quit(); } },
                    true, false, ButtonWidth, 52.f), 14.f, 4.f);
                AddRow(Column, MakeText(TEXT("鼠标点击选择  ·  Esc 暂停  ·  R 换弹"), 14.f, Dim, ETextJustify::Center), 10.f, 0.f);
            }
            else if (Model.Type == EAfterglowMenuType::Pause)
            {
                AddRow(Column, MakeText(TEXT("暂 停"), 52.f, Gold, ETextJustify::Center), 0.f, 2.f);
                const FLevelConfig& Config = GetLevel(Model.Level);
                AddRow(Column, MakeText(FString::Printf(TEXT("%s  /  %s"), *Config.HudTitle, *Config.Name), 17.f, Dim, ETextJustify::Center), 0.f, 18.f);
                AddRow(Column, MakeButton(TEXT("继续"), [Acts]() { if (Acts.Resume) { Acts.Resume(); } },
                    true, true, ButtonWidth, 58.f), 0.f, 9.f);
                AddRow(Column, MakeButton(TEXT("重来本关"), [Acts]() { if (Acts.Restart) { Acts.Restart(); } },
                    true, false, ButtonWidth, 54.f), 0.f, 9.f);

                TSharedPtr<int32> LookState = MakeShared<int32>(FMath::Clamp(Model.LookIndex, 0, 7));
                TSharedPtr<STextBlock> LookValue = MakeText(SensitivityText(*LookState), 22.f, Teal, ETextJustify::Center);
                LookText = LookValue;
                auto AdjustLook = [Acts, LookState, LookValue](int32 Delta)
                {
                    *LookState = FMath::Clamp(*LookState + Delta, 0, 7);
                    LookValue->SetText(FText::FromString(SensitivityText(*LookState)));
                    if (Acts.SetLookIndex) { Acts.SetLookIndex(*LookState); }
                };
                TSharedRef<SHorizontalBox> LookRow = SNew(SHorizontalBox)
                    + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 14.f, 0.f)
                    [
                        MakeText(TEXT("鼠标灵敏度"), 17.f, Pale, ETextJustify::Left)
                    ]
                    + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
                    [
                        MakeMiniButton(TEXT("-"), [AdjustLook]() { AdjustLook(-1); })
                    ]
                    + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(10.f, 0.f)
                    [
                        SNew(SBox).WidthOverride(74.f).HAlign(HAlign_Center)
                        [
                            LookValue.ToSharedRef()
                        ]
                    ]
                    + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
                    [
                        MakeMiniButton(TEXT("+"), [AdjustLook]() { AdjustLook(1); })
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

                if (Config.bFinalLevel)
                {
                    const FString ImagePath = FPaths::ProjectContentDir() / TEXT("UI/Story/Reflection.png");
                    ReflectionImage = MakeUnique<FSlateDynamicImageBrush>(FName(*ImagePath), FVector2D(105., 105.));
                    AddRow(Column, SNew(SImage).Image(ReflectionImage.Get()), 0.f, 10.f);
                }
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
                + SOverlay::Slot().HAlign(bMainMenu ? HAlign_Left : HAlign_Center).VAlign(VAlign_Center).Padding(bMainMenu ? FMargin(90.f, 0.f, 0.f, 0.f) : FMargin(0.f))
                [
                    SNew(SBorder)
                    .BorderImage(bMainMenu ? &MainPanelBrush : &PanelBrush)
                    .Padding(FMargin(44.f, 34.f))
                    [
                        SNew(SBox).WidthOverride(650.f)
                        [
                            Column
                        ]
                    ]
                ]
            ];
        }

        void UpdateLook(int32 Index)
        {
            if (LookText.IsValid())
            {
                LookText->SetText(FText::FromString(SensitivityText(Index)));
            }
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
        TSharedPtr<STextBlock> LookText;
        FSlateColorBrush BackdropBrush = FSlateColorBrush(FLinearColor(0.006f, 0.013f, 0.022f, 0.94f));
        FSlateColorBrush MainBackdropBrush = FSlateColorBrush(FLinearColor(.004f, .012f, .026f, .45f));
        FSlateColorBrush MainPanelBrush = FSlateColorBrush(FLinearColor(0.01f, 0.025f, 0.04f, 0.72f));
        FSlateColorBrush PanelBrush = FSlateColorBrush(FLinearColor(0.022f, 0.047f, 0.068f, 0.98f));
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
