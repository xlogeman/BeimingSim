#include "MainMenuWidget.h"
#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/Overlay.h"
#include "Components/OverlaySlot.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Components/WidgetSwitcher.h"
#include "Components/WidgetSwitcherSlot.h"
#include "Blueprint/WidgetTree.h"
#include "TimerManager.h"
#include "Kismet/GameplayStatics.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Styling/CoreStyle.h"
#include "UI/Common/SimPanelStyle.h"
#include "UI/MainMenu/MainMenuSettingsWidget.h"

#include "Core/BeimingSimPlayerController.h"

void UMainMenuWidget::BuildUI(bool bAsOverlay)
{
    bOverlayMode = bAsOverlay;
    // 根：全屏画布，不加任何底色遮罩，直接透出 MainMenu 地图场景作为背景。
    // 注意：纯 C++ 建树必须在 AddToViewport 之前（与 SimRebuildOverlay::BuildOverlay 同理），
    // NativeConstruct 时 Slate 已按空树构建完成，再加控件不会上屏。
    UCanvasPanel* Root = WidgetTree->ConstructWidget<UCanvasPanel>();
    WidgetTree->RootWidget = Root;

    // 页面切换器：0=主菜单 1=说明面板 2=设置面板
    Switcher = WidgetTree->ConstructWidget<UWidgetSwitcher>();
    UCanvasPanelSlot* SwitcherSlot = Root->AddChildToCanvas(Switcher);
    SwitcherSlot->SetAnchors(FAnchors(0.f, 0.f, 1.f, 1.f));

    Switcher->AddChild(BuildMainPanel());
    Switcher->AddChild(BuildInfoPanel());

    // 设置页：子 UserWidget，须在加入 Switcher 前建树（同 BuildUI 前置约束）
    SettingsPage = WidgetTree->ConstructWidget<UMainMenuSettingsWidget>();
    SettingsPage->BuildUI();
    Switcher->AddChild(SettingsPage);
}

void UMainMenuWidget::NativeConstruct()
{
    Super::NativeConstruct();

    // 建树在 BuildUI（AddToViewport 之前）；这里只负责绑定回调与初始页面
    if (EnterSimButton)
    {
        EnterSimButton->OnClicked.AddDynamic(this, &UMainMenuWidget::OnEnterSimClicked);
        SettingsButton->OnClicked.AddDynamic(this, &UMainMenuWidget::OnSettingsClicked);
        DevInfoButton->OnClicked.AddDynamic(this, &UMainMenuWidget::OnDevInfoClicked);
        QuitButton->OnClicked.AddDynamic(this, &UMainMenuWidget::OnQuitClicked);
        BackButton->OnClicked.AddDynamic(this, &UMainMenuWidget::OnBackClicked);
        SettingsPage->OnBackRequested.AddDynamic(this, &UMainMenuWidget::OnSettingsBackRequested);
        ShowMain();
    }
}

UWidget* UMainMenuWidget::BuildMainPanel()
{
    using namespace SimPanelStyle;

    // 画布布局：标题块锚定左上，按钮列锚定左下，中间大面积留空透出场景
    UCanvasPanel* Panel = WidgetTree->ConstructWidget<UCanvasPanel>();

    // 左上角标题块（含主标题、副标题与强调色竖条）
    UHorizontalBox* TitleRow = WidgetTree->ConstructWidget<UHorizontalBox>();
    USizeBox* BarBox = WidgetTree->ConstructWidget<USizeBox>();
    BarBox->SetWidthOverride(6.f);
    BarBox->SetHeightOverride(56.f);
    UBorder* Bar = WidgetTree->ConstructWidget<UBorder>();
    Bar->SetBrush(MakeRoundBrush(Accent, 3.f));
    BarBox->SetContent(Bar);
    TitleRow->AddChildToHorizontalBox(BarBox)->SetPadding(FMargin(0, 6, 14, 0));

    UVerticalBox* TitleBox = WidgetTree->ConstructWidget<UVerticalBox>();
    UTextBlock* Title = MakeLabel(WidgetTree, TEXT("北冥仿真"), 52, FLinearColor::White, true);
    TitleBox->AddChildToVerticalBox(Title);
    UTextBlock* SubTitle = MakeLabel(WidgetTree, TEXT("BeimingSim · 基于 UE 5.8 与 Cosys-AirSim"),
        14, NoteColor);
    TitleBox->AddChildToVerticalBox(SubTitle)->SetPadding(FMargin(2, 8, 0, 0));
    TitleRow->AddChildToHorizontalBox(TitleBox);

    UCanvasPanelSlot* TitleSlot = Panel->AddChildToCanvas(TitleRow);
    TitleSlot->SetAnchors(FAnchors(0.f, 0.f));
    TitleSlot->SetPosition(FVector2D(80.f, 64.f));
    TitleSlot->SetAutoSize(true);

    // 左下角按钮列
    UVerticalBox* Box = WidgetTree->ConstructWidget<UVerticalBox>();
    if (bOverlayMode)
    {
        auto* Close = MakeCloseButton(WidgetTree);
        Close->OnClicked.AddDynamic(this, &ThisClass::OnResumeClicked);
        auto* CloseSlot = Panel->AddChildToCanvas(Close);
        CloseSlot->SetAnchors(FAnchors(1.f, 0.f));
        CloseSlot->SetAlignment(FVector2D(1.f, 0.f));
        CloseSlot->SetPosition(FVector2D(-24.f, 22.f));
        CloseSlot->SetSize(FVector2D(32.f, 32.f));
        CloseSlot->SetZOrder(1);

        UButton* Resume = nullptr;
        AddMenuButton(Box, Resume, TEXT("返回仿真"), true);
        Resume->OnClicked.AddDynamic(this, &ThisClass::OnResumeClicked);
        AddMenuButton(Box, SettingsButton, TEXT("设置"), false);
        AddMenuButton(Box, DevInfoButton, TEXT("开发者信息"), false);
        AddMenuButton(Box, EnterSimButton, TEXT("返回菜单"), false);
    }
    else
    {
        AddMenuButton(Box, EnterSimButton, TEXT("进入仿真"), true);
        AddMenuButton(Box, SettingsButton, TEXT("设置"), false);
        AddMenuButton(Box, DevInfoButton, TEXT("开发者信息"), false);
    }
    AddMenuButton(Box, QuitButton, TEXT("退出仿真"), false);

    UCanvasPanelSlot* BoxSlot = Panel->AddChildToCanvas(Box);
    BoxSlot->SetAnchors(FAnchors(0.f, 1.f));
    BoxSlot->SetPosition(FVector2D(80.f, -360.f));
    BoxSlot->SetAutoSize(true);

    return Panel;
}

UBorder* UMainMenuWidget::BuildInfoPanel()
{
    using namespace SimPanelStyle;

    UBorder* Panel = WidgetTree->ConstructWidget<UBorder>();
    Panel->SetBrushColor(FLinearColor(0.f, 0.f, 0.f, 0.f));

    UVerticalBox* Box = WidgetTree->ConstructWidget<UVerticalBox>();
    Panel->SetContent(Box);

    // 占位：上下留白将内容推向垂直居中区域
    USizeBox* TopPad = WidgetTree->ConstructWidget<USizeBox>();
    TopPad->SetHeightOverride(220.f);
    Box->AddChildToVerticalBox(TopPad);

    // 半透明卡片容器（较 PanelBg 更透，透出场景）
    UBorder* Card = WidgetTree->ConstructWidget<UBorder>();
    Card->SetBrush(MakeRoundBrush(FLinearColor(0.04f, 0.05f, 0.09f, 0.78f), PanelRadius,
        FLinearColor(1.f, 1.f, 1.f, 0.12f), 1.f));
    Card->SetPadding(FMargin(28, 20, 28, 20));
    UVerticalBox* CardBox = WidgetTree->ConstructWidget<UVerticalBox>();
    Card->SetContent(CardBox);

    InfoTitle = MakeLabel(WidgetTree, TEXT(""), 20, FLinearColor::White, true);
    CardBox->AddChildToVerticalBox(InfoTitle)->SetPadding(FMargin(0, 0, 0, 12));

    InfoBody = MakeLabel(WidgetTree, TEXT(""), 14, ParamLabelColor);
    InfoBody->SetAutoWrapText(true);
    CardBox->AddChildToVerticalBox(InfoBody)->SetPadding(FMargin(0, 0, 0, 16));

    BackButton = MakeButton(WidgetTree, TEXT("返回"), false);
    USizeBox* BackWrap = WidgetTree->ConstructWidget<USizeBox>();
    BackWrap->SetWidthOverride(120.f);
    BackWrap->SetHeightOverride(36.f);
    BackWrap->SetContent(BackButton);
    UVerticalBoxSlot* BackSlot = CardBox->AddChildToVerticalBox(BackWrap);
    BackSlot->SetHorizontalAlignment(HAlign_Right);

    USizeBox* CardWrap = WidgetTree->ConstructWidget<USizeBox>();
    CardWrap->SetWidthOverride(560.f);
    CardWrap->SetContent(Card);
    UVerticalBoxSlot* CardSlot = Box->AddChildToVerticalBox(CardWrap);
    CardSlot->SetHorizontalAlignment(HAlign_Center);

    return Panel;
}

void UMainMenuWidget::AddMenuButton(UVerticalBox* Box, UButton*& OutButton,
    const FString& Text, bool bPrimary)
{
    using namespace SimPanelStyle;

    UButton* Btn = MakeButton(WidgetTree, Text, bPrimary);

    // 覆盖为半透明底 + 细描边样式，透出背景场景；主按钮保留强调色底
    const FLinearColor Normal = bPrimary ? FLinearColor(Accent.R, Accent.G, Accent.B, 0.85f)
                                         : FLinearColor(0.05f, 0.09f, 0.17f, 0.55f);
    const FLinearColor Hover = bPrimary ? FLinearColor(AccentHover.R, AccentHover.G, AccentHover.B, 0.95f)
                                        : FLinearColor(0.11f, 0.17f, 0.30f, 0.75f);
    const FLinearColor Pressed = bPrimary ? FLinearColor(AccentPress.R, AccentPress.G, AccentPress.B, 0.95f)
                                          : FLinearColor(0.06f, 0.10f, 0.18f, 0.80f);
    const FLinearColor Outline = bPrimary ? FLinearColor(1.f, 1.f, 1.f, 0.30f)
                                          : FLinearColor(1.f, 1.f, 1.f, 0.16f);
    const FLinearColor HoverOutline = FLinearColor(1.f, 1.f, 1.f, 0.40f);

    FButtonStyle Style;
    Style.SetNormal(MakeRoundBrush(Normal, 8.f, Outline, 1.f));
    Style.SetHovered(MakeRoundBrush(Hover, 8.f, HoverOutline, 1.f));
    Style.SetPressed(MakeRoundBrush(Pressed, 8.f, HoverOutline, 1.f));
    Style.SetNormalPadding(FMargin(12, 4));
    Style.SetPressedPadding(FMargin(12, 4));
    Btn->SetStyle(Style);

    // 主按钮文字加大一号突出
    if (bPrimary && Btn->GetContent())
    {
        if (UTextBlock* Label = Cast<UTextBlock>(Btn->GetContent()))
        {
            Label->SetFont(FCoreStyle::GetDefaultFontStyle("Bold", 16));
        }
    }

    USizeBox* Wrap = WidgetTree->ConstructWidget<USizeBox>();
    Wrap->SetWidthOverride(240.f);
    Wrap->SetHeightOverride(42.f);
    Wrap->SetContent(Btn);
    UVerticalBoxSlot* BtnSlot = Box->AddChildToVerticalBox(Wrap);
    BtnSlot->SetPadding(FMargin(0, 5));
    BtnSlot->SetHorizontalAlignment(HAlign_Left);
    OutButton = Btn;
}

void UMainMenuWidget::ShowMain()
{
    Switcher->SetActiveWidgetIndex(0);
}

void UMainMenuWidget::ShowInfo(const FString& Title, const FString& Body)
{
    InfoTitle->SetText(FText::FromString(Title));
    InfoBody->SetText(FText::FromString(Body));
    Switcher->SetActiveWidgetIndex(1);
}

void UMainMenuWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
    Super::NativeTick(MyGeometry, InDeltaTime);

    if (FadePhase == EFadePhase::None)
    {
        AdvanceOverlayFade(InDeltaTime);
        return;
    }

    FadeElapsed += InDeltaTime;
    // smoothstep 缓动，收尾比线性更柔和
    const float Alpha = FMath::SmoothStep(0.f, FadeDuration, FadeElapsed);

    if (FadePhase == EFadePhase::Out)
    {
        // 旧页渐隐；OutWidget 为 this 时即整个主菜单渐隐退出
        if (UWidget* Out = FadeOutWidget.Get())
        {
            Out->SetRenderOpacity(1.f - Alpha);
        }
        if (FadeElapsed < FadeDuration)
        {
            return;
        }

        FadeElapsed = 0.f;
        if (FadeInWidget.IsValid())
        {
            // 换页并从全透明开始渐显新页
            Switcher->SetActiveWidget(FadeInWidget.Get());
            FadeInWidget->SetRenderOpacity(0.f);
            FadePhase = EFadePhase::In;
        }
        else
        {
            // 整体退出：切换到目标地图（主菜单"进入仿真"→仿真地图；覆盖层"返回菜单"→主菜单）
            FadePhase = EFadePhase::None;
            UGameplayStatics::OpenLevel(this, ExitTargetLevel);
        }
    }
    else // In
    {
        if (UWidget* In = FadeInWidget.Get())
        {
            In->SetRenderOpacity(Alpha);
        }
        if (FadeElapsed >= FadeDuration)
        {
            FadePhase = EFadePhase::None;
        }
    }
}

void UMainMenuWidget::AdvanceOverlayFade(float InDeltaTime)
{
    // 覆盖层渐显/渐隐（ESC 呼出/收起），与页面切换过渡相互独立
    if (OverlayFade == EOverlayFade::None)
    {
        return;
    }

    OverlayElapsed += InDeltaTime;
    const float T = FMath::SmoothStep(0.f, FadeDuration, OverlayElapsed);
    if (OverlayFade == EOverlayFade::In)
    {
        SetRenderOpacity(T);
    }
    else
    {
        SetRenderOpacity(OverlayStartOpacity * (1.f - T));
    }
    if (OverlayElapsed >= FadeDuration)
    {
        const bool bHidden = IsOverlayClosing();
        OverlayFade = EOverlayFade::None;
        if (bHidden)
        {
            SetVisibility(ESlateVisibility::Hidden);
            SetRenderOpacity(1.f);
            OnOverlayHidden.ExecuteIfBound();
        }
    }
}

void UMainMenuWidget::ShowOverlay()
{
    SetVisibility(ESlateVisibility::Visible);
    SetRenderOpacity(0.f);
    OverlayFade = EOverlayFade::In;
    OverlayElapsed = 0.f;
}

void UMainMenuWidget::HideOverlay()
{
    if (OverlayFade != EOverlayFade::Out)
    {
        OverlayStartOpacity = GetRenderOpacity();
        OverlayFade = EOverlayFade::Out;
        OverlayElapsed = 0.f;
    }
}

bool UMainMenuWidget::IsOverlayShownOrFading() const
{
    return OverlayFade != EOverlayFade::None
        || (GetVisibility() != ESlateVisibility::Hidden && GetRenderOpacity() > 0.f);
}

void UMainMenuWidget::StartPageFade(UWidget* OutWidget, UWidget* InWidget)
{
    if (FadePhase != EFadePhase::None)
    {
        return;
    }
    FadePhase = EFadePhase::Out;
    FadeElapsed = 0.f;
    FadeOutWidget = OutWidget;
    FadeInWidget = InWidget;
}

void UMainMenuWidget::OnEnterSimClicked()
{
    // 覆盖层模式下按钮是"返回菜单"：渐隐后切回主菜单地图
    ExitTargetLevel = bOverlayMode ? TEXT("/Game/Maps/MainMenu") : TEXT("/Game/Maps/Main");
    StartPageFade(this, nullptr);
}

void UMainMenuWidget::OnResumeClicked()
{
    if (auto* PC = Cast<ABeimingSimPlayerController>(GetOwningPlayer()); PC && PC->IsMainMenuActive())
    {
        PC->ToggleMainMenuOverlay();
    }
}

void UMainMenuWidget::OnSettingsClicked()
{
    // 切换到设置页（程序级设置：音频/操作等），旧页渐隐新页渐显
    if (SettingsPage)
    {
        StartPageFade(Switcher->GetActiveWidget(), SettingsPage);
    }
}

void UMainMenuWidget::OnDevInfoClicked()
{
    ShowInfo(TEXT("开发者信息"),
        TEXT("北冥仿真 BeimingSim\n\n"
             "基于 Unreal Engine 5.8 与 Cosys-AirSim v3.5.0 构建。\n\n"
             "感谢 Cosys-Lab 开源的 Cosys-AirSim 项目。"));
}

void UMainMenuWidget::OnQuitClicked()
{
    UWorld* World = GetWorld();
    if (APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr)
    {
        // 打包版直接关闭程序；编辑器 PIE 下仅退出预览
        UKismetSystemLibrary::QuitGame(World, PC, EQuitPreference::Quit, false);
    }
}

void UMainMenuWidget::OnBackClicked()
{
    StartPageFade(Switcher->GetActiveWidget(), Switcher->GetChildAt(0));
}

void UMainMenuWidget::OnSettingsBackRequested()
{
    StartPageFade(Switcher->GetActiveWidget(), Switcher->GetChildAt(0));
}
