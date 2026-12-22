#include "MainMenuSettingsWidget.h"
#include "Components/Button.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/CheckBox.h"
#include "Components/ComboBoxString.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Components/Spacer.h"
#include "Components/WidgetSwitcher.h"
#include "Blueprint/WidgetTree.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "GameFramework/GameUserSettings.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Styling/CoreStyle.h"
#include "UI/Common/SimPanelStyle.h"
#include "Widgets/SWindow.h"
#ifdef _WIN32
#include "Windows/AllowWindowsPlatformTypes.h"
#include <windows.h>
#include "Windows/HideWindowsPlatformTypes.h"
#endif

namespace
{
    // 显示模式下拉框文本（与 EWindowMode::Type 顺序一致：全屏=独占，无边框=无标题栏窗口）
    const FString DisplayModeTexts[] = {
        TEXT("全屏"),
        TEXT("无边框"),
        TEXT("窗口化"),
    };

    // 帧率上限选项（<=0 表示不限制）
    const int32 FrameLimitValues[] = { 0, 30, 60, 90, 120, 144, 165, 240 };

    // 整体画质预设（对应可扩展性组 0-3）
    const FString QualityTexts[] = {
        TEXT("低"),
        TEXT("中"),
        TEXT("高"),
        TEXT("史诗"),
    };

    FString FrameLimitToText(int32 Value)
    {
        return Value <= 0 ? TEXT("无限制") : FString::Printf(TEXT("%d FPS"), Value);
    }

    // GameUserSettings.ini 里记录无边框状态的键（引擎的 EWindowMode 只有
    // 全屏/伪全屏/窗口三种，"任意大小的无边框窗口"不在其中，需自行持久化）
    const TCHAR* BorderlessIniKey = TEXT("bBorderlessWindow");
    const TCHAR* BorderlessIniSection = TEXT("/Script/Engine.GameUserSettings");

    bool LoadBorderlessFlag()
    {
        bool bBorderless = false;
        GConfig->GetBool(BorderlessIniSection, BorderlessIniKey, bBorderless, GEngineIni);
        return bBorderless;
    }

    void SaveBorderlessFlag(bool bBorderless)
    {
        GConfig->SetBool(BorderlessIniSection, BorderlessIniKey, bBorderless, GEngineIni);
        GConfig->Flush(0, GEngineIni);
    }

#ifdef _WIN32
    HWND GetGameWindowHandle()
    {
        if (!GEngine || !GEngine->GameViewport)
        {
            return nullptr;
        }
        TSharedPtr<SWindow> Window = GEngine->GameViewport->GetWindow();
        if (!Window.IsValid() || !Window->GetNativeWindow().IsValid())
        {
            return nullptr;
        }
        return static_cast<HWND>(Window->GetNativeWindow()->GetOSWindowHandle());
    }

    /**
     * 运行时改窗口边框。无边框用 WS_POPUP（Win32 下引擎的 WindowedFullscreen
     * 会强制铺满显示器，无法表达"任意大小的无边框窗口"，只能手动改样式）；
     * 恢复时回写标准带边框样式。
     */
    void SetGameWindowBorder(HWND HWnd, bool bBorderless, const FIntPoint* NewSize = nullptr)
    {
        if (!HWnd)
        {
            return;
        }
        const LONG CurrentStyle = static_cast<LONG>(GetWindowLongPtr(HWnd, GWL_STYLE));
        LONG NewStyle;
        if (bBorderless)
        {
            NewStyle = WS_POPUP | (CurrentStyle & WS_VISIBLE);
        }
        else
        {
            NewStyle = WS_OVERLAPPEDWINDOW | (CurrentStyle & WS_VISIBLE);
        }
        SetWindowLongPtr(HWnd, GWL_STYLE, NewStyle);

        if (NewSize)
        {
            SetWindowPos(HWnd, nullptr, 0, 0, NewSize->X, NewSize->Y,
                SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED);
        }
        else
        {
            SetWindowPos(HWnd, nullptr, 0, 0, 0, 0,
                SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED);
        }
    }
#endif
}

void UMainMenuSettingsWidget::BuildUI()
{
    using namespace SimPanelStyle;

    // 画布根：标题顶部居中，卡片屏幕居中
    UCanvasPanel* Root = WidgetTree->ConstructWidget<UCanvasPanel>();
    WidgetTree->RootWidget = Root;

    // 标题
    UTextBlock* Title = MakeLabel(WidgetTree, TEXT("设置"), 24, FLinearColor::White, true);
    UCanvasPanelSlot* TitleSlot = Root->AddChildToCanvas(Title);
    TitleSlot->SetAnchors(FAnchors(0.5f, 0.2f));
    TitleSlot->SetAutoSize(true);
    TitleSlot->SetAlignment(FVector2D(0.5f, 1.f));

    // 半透明卡片容器
    UBorder* Card = WidgetTree->ConstructWidget<UBorder>();
    Card->SetBrush(MakeRoundBrush(FLinearColor(0.04f, 0.05f, 0.09f, 0.88f), PanelRadius,
        FLinearColor(1.f, 1.f, 1.f, 0.12f), 1.f));
    Card->SetPadding(FMargin(28, 20, 28, 20));
    UVerticalBox* CardBox = WidgetTree->ConstructWidget<UVerticalBox>();
    Card->SetContent(CardBox);

    // 外层列容器：页签行 + 卡片，整体屏幕居中
    UVerticalBox* OuterColumn = WidgetTree->ConstructWidget<UVerticalBox>();

    // 顶部选项卡：视频设置 / 音频设置 / 操作设置（在卡片外，独立一行）
    UHorizontalBox* TabRow = WidgetTree->ConstructWidget<UHorizontalBox>();
    const FString TabTexts[] = { TEXT("视频设置"), TEXT("音频设置"), TEXT("操作设置") };
    for (int32 i = 0; i < UE_ARRAY_COUNT(TabTexts); ++i)
    {
        UButton* TabButton = MakeButton(WidgetTree, TabTexts[i], false);
        USizeBox* TabWrap = WidgetTree->ConstructWidget<USizeBox>();
        TabWrap->SetHeightOverride(40.f);
        TabWrap->SetContent(TabButton);
        UHorizontalBoxSlot* TabSlot = TabRow->AddChildToHorizontalBox(TabWrap);
        // 三等分铺满卡片宽度，与下方设置卡片左右边缘对齐
        TabSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
        if (i > 0)
        {
            TabSlot->SetPadding(FMargin(8, 0, 0, 0));
        }
        TabButtons.Add(TabButton);
    }
    USizeBox* TabRowWrap = WidgetTree->ConstructWidget<USizeBox>();
    TabRowWrap->SetWidthOverride(520.f);
    TabRowWrap->SetContent(TabRow);
    UVerticalBoxSlot* TabRowSlot = OuterColumn->AddChildToVerticalBox(TabRowWrap);
    TabRowSlot->SetHorizontalAlignment(HAlign_Center);
    TabRowSlot->SetPadding(FMargin(0, 0, 0, 12));

    // 三页内容，页签切换
    PageSwitcher = WidgetTree->ConstructWidget<UWidgetSwitcher>();
    PageSwitcher->AddChild(BuildVideoPage());
    PageSwitcher->AddChild(BuildPlaceholderPage(TEXT("音频设置功能开发中")));
    PageSwitcher->AddChild(BuildPlaceholderPage(TEXT("操作设置功能开发中")));
    CardBox->AddChildToVerticalBox(PageSwitcher);

    // 底部按钮行：应用 / 恢复默认 / 返回
    UHorizontalBox* ButtonRow = WidgetTree->ConstructWidget<UHorizontalBox>();
    auto AddBottomButton = [&ButtonRow, this](UButton*& OutButton, const FString& Text, bool bPrimary, float Width = 120.f, float LeftGap = 0.f)
    {
        OutButton = MakeButton(WidgetTree, Text, bPrimary);
        USizeBox* Wrap = WidgetTree->ConstructWidget<USizeBox>();
        Wrap->SetWidthOverride(Width);
        Wrap->SetHeightOverride(36.f);
        Wrap->SetContent(OutButton);
        UHorizontalBoxSlot* Slot = ButtonRow->AddChildToHorizontalBox(Wrap);
        Slot->SetPadding(FMargin(LeftGap, 20, 0, 0));
    };
    AddBottomButton(ApplyButton, TEXT("应用"), true, 96.f);
    AddBottomButton(ResetButton, TEXT("恢复默认"), false, 120.f, 16.f);
    // 弹性占位：把返回按钮推到行最右端
    UWidget* Spring = WidgetTree->ConstructWidget<USpacer>();
    UHorizontalBoxSlot* SpringSlot = ButtonRow->AddChildToHorizontalBox(Spring);
    SpringSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
    AddBottomButton(BackButton, TEXT("返回"), false, 96.f);
    CardBox->AddChildToVerticalBox(ButtonRow);

    USizeBox* CardWrap = WidgetTree->ConstructWidget<USizeBox>();
    CardWrap->SetWidthOverride(520.f);
    CardWrap->SetContent(Card);
    OuterColumn->AddChildToVerticalBox(CardWrap);
    UCanvasPanelSlot* ColumnSlot = Root->AddChildToCanvas(OuterColumn);
    ColumnSlot->SetAnchors(FAnchors(0.5f, 0.5f));
    ColumnSlot->SetAutoSize(true);
    ColumnSlot->SetAlignment(FVector2D(0.5f, 0.5f));

    // 初始页签高亮与选中页
    SelectTab(0);

    // 填充当前生效值（须在 Slate 构建前选中下拉项）
    LoadFromSettings();
}

UVerticalBox* UMainMenuSettingsWidget::BuildVideoPage()
{
    using namespace SimPanelStyle;

    UVerticalBox* PageBox = WidgetTree->ConstructWidget<UVerticalBox>();

    // 显示模式
    DisplayModeCombo = WidgetTree->ConstructWidget<UComboBoxString>();
    for (const FString& Text : DisplayModeTexts)
    {
        DisplayModeCombo->AddOption(Text);
    }
    DisplayModeCombo->SetWidgetStyle(MakeComboStyle());
    SetComboFont(DisplayModeCombo, MakeRowFont());
    AddOptionRow(PageBox, TEXT("显示模式"), DisplayModeCombo);

    // 分辨率
    ResolutionCombo = WidgetTree->ConstructWidget<UComboBoxString>();
    ResolutionCombo->SetWidgetStyle(MakeComboStyle());
    SetComboFont(ResolutionCombo, MakeRowFont());
    AddOptionRow(PageBox, TEXT("分辨率"), ResolutionCombo);

    // 垂直同步
    VSyncCheck = WidgetTree->ConstructWidget<UCheckBox>();
    VSyncCheck->SetWidgetStyle(MakeCheckBoxStyle());
    AddOptionRow(PageBox, TEXT("垂直同步"), VSyncCheck);

    // 帧率上限
    FrameLimitCombo = WidgetTree->ConstructWidget<UComboBoxString>();
    for (int32 Value : FrameLimitValues)
    {
        FrameLimitCombo->AddOption(FrameLimitToText(Value));
    }
    FrameLimitCombo->SetWidgetStyle(MakeComboStyle());
    SetComboFont(FrameLimitCombo, MakeRowFont());
    AddOptionRow(PageBox, TEXT("帧率上限"), FrameLimitCombo);

    // 整体画质
    QualityCombo = WidgetTree->ConstructWidget<UComboBoxString>();
    for (const FString& Text : QualityTexts)
    {
        QualityCombo->AddOption(Text);
    }
    QualityCombo->SetWidgetStyle(MakeComboStyle());
    SetComboFont(QualityCombo, MakeRowFont());
    AddOptionRow(PageBox, TEXT("整体画质"), QualityCombo);

    return PageBox;
}

UVerticalBox* UMainMenuSettingsWidget::BuildPlaceholderPage(const FString& HintText)
{
    using namespace SimPanelStyle;

    UVerticalBox* PageBox = WidgetTree->ConstructWidget<UVerticalBox>();
    UVerticalBoxSlot* HintSlot = PageBox->AddChildToVerticalBox(
        MakeLabel(WidgetTree, HintText, 14, ParamLabelColor));
    HintSlot->SetPadding(FMargin(0, 24, 0, 0));
    HintSlot->SetHorizontalAlignment(HAlign_Center);
    return PageBox;
}

void UMainMenuSettingsWidget::SelectTab(int32 Index)
{
    using namespace SimPanelStyle;

    if (!PageSwitcher || !TabButtons.IsValidIndex(Index))
    {
        return;
    }
    PageSwitcher->SetActiveWidgetIndex(Index);
    for (int32 i = 0; i < TabButtons.Num(); ++i)
    {
        TabButtons[i]->SetStyle(MakeButtonStyle(i == Index));
    }
}

void UMainMenuSettingsWidget::NativeConstruct()
{
    Super::NativeConstruct();

    DisplayModeCombo->OnSelectionChanged.AddDynamic(this, &UMainMenuSettingsWidget::OnDisplayModeChanged);
    ApplyButton->OnClicked.AddDynamic(this, &UMainMenuSettingsWidget::OnApplyClicked);
    ResetButton->OnClicked.AddDynamic(this, &UMainMenuSettingsWidget::OnResetClicked);
    BackButton->OnClicked.AddDynamic(this, &UMainMenuSettingsWidget::OnBackClicked);
    TabButtons[0]->OnClicked.AddDynamic(this, &UMainMenuSettingsWidget::OnVideoTabClicked);
    TabButtons[1]->OnClicked.AddDynamic(this, &UMainMenuSettingsWidget::OnAudioTabClicked);
    TabButtons[2]->OnClicked.AddDynamic(this, &UMainMenuSettingsWidget::OnControlsTabClicked);
}

void UMainMenuSettingsWidget::OnVideoTabClicked()
{
    SelectTab(0);
}

void UMainMenuSettingsWidget::OnAudioTabClicked()
{
    SelectTab(1);
}

void UMainMenuSettingsWidget::OnControlsTabClicked()
{
    SelectTab(2);
}

void UMainMenuSettingsWidget::AddOptionRow(UVerticalBox* Parent, const FString& Label, UWidget* Content)
{
    using namespace SimPanelStyle;

    UHorizontalBox* Row = WidgetTree->ConstructWidget<UHorizontalBox>();

    UTextBlock* LabelText = MakeLabel(WidgetTree, Label, 14, ParamLabelColor);
    USizeBox* LabelBox = WidgetTree->ConstructWidget<USizeBox>();
    LabelBox->SetWidthOverride(130.f);
    LabelBox->SetContent(LabelText);
    UHorizontalBoxSlot* LabelSlot = Row->AddChildToHorizontalBox(LabelBox);
    LabelSlot->SetVerticalAlignment(VAlign_Center);

    USizeBox* ContentBox = WidgetTree->ConstructWidget<USizeBox>();
    ContentBox->SetWidthOverride(300.f);
    ContentBox->SetHeightOverride(32.f);
    ContentBox->SetContent(Content);
    UHorizontalBoxSlot* ContentSlot = Row->AddChildToHorizontalBox(ContentBox);
    ContentSlot->SetVerticalAlignment(VAlign_Center);
    ContentSlot->SetHorizontalAlignment(HAlign_Fill);

    Parent->AddChildToVerticalBox(Row)->SetPadding(FMargin(0, 6));
}

void UMainMenuSettingsWidget::FillResolutionOptions()
{
    using namespace SimPanelStyle;

    ResolutionCombo->ClearOptions();
    ResolutionList.Reset();

    TArray<FIntPoint> Supported;
    UKismetSystemLibrary::GetSupportedFullscreenResolutions(Supported);
    if (Supported.Num() == 0)
    {
        // 引擎枚举失败时兜底：桌面分辨率
        Supported.Add(UGameUserSettings::GetGameUserSettings()->GetDesktopResolution());
    }

    // 追加常用小分辨率预设档（部分显示器枚举不出这些小档位，手动补齐；
    // 与已枚举项重复的自动去重）
    const FIntPoint PresetResolutions[] = {
        FIntPoint(640, 480),
        FIntPoint(800, 600),
        FIntPoint(1024, 768),
        FIntPoint(1152, 864),
        FIntPoint(1280, 720),
        FIntPoint(1280, 960),
        FIntPoint(1280, 1024),
        FIntPoint(1366, 768),
        FIntPoint(1440, 900),
        FIntPoint(1600, 900),
        FIntPoint(1680, 1050),
        FIntPoint(1920, 1080),
        FIntPoint(2560, 1080),
        FIntPoint(2560, 1440),
        FIntPoint(3440, 1440),
        FIntPoint(3840, 2160),
    };
    for (const FIntPoint& Preset : PresetResolutions)
    {
        Supported.AddUnique(Preset);
    }

    // 去重并按宽高升序排
    Supported.Sort([](const FIntPoint& A, const FIntPoint& B)
    {
        return A.X * 10000 + A.Y < B.X * 10000 + B.Y;
    });

    UGameUserSettings* Settings = UGameUserSettings::GetGameUserSettings();
    const FIntPoint Current = Settings->GetScreenResolution();
    int32 CurrentIndex = INDEX_NONE;

    for (const FIntPoint& Res : Supported)
    {
        const FString Text = FString::Printf(TEXT("%d x %d"), Res.X, Res.Y);
        ResolutionCombo->AddOption(Text);
        ResolutionList.Add(Res);
        if (Res == Current)
        {
            CurrentIndex = ResolutionList.Num() - 1;
        }
    }

    if (CurrentIndex == INDEX_NONE)
    {
        // 当前分辨率不在支持列表中（如窗口模式自定义大小）：补一项当前值，保证回显
        const FString Text = FString::Printf(TEXT("%d x %d"), Current.X, Current.Y);
        ResolutionCombo->AddOption(Text);
        ResolutionList.Add(Current);
        CurrentIndex = ResolutionList.Num() - 1;
    }

    ResolutionCombo->SetSelectedIndex(CurrentIndex);
}

void UMainMenuSettingsWidget::LoadFromSettings()
{
    UGameUserSettings* Settings = UGameUserSettings::GetGameUserSettings();

    // 显示模式（0=全屏 1=无边框 2=窗口化；无边框以引擎 Windowed + 自存标记表达）
    const EWindowMode::Type Mode = Settings->GetFullscreenMode();
    const int32 ComboIndex = Mode == EWindowMode::Fullscreen ? 0 : (LoadBorderlessFlag() ? 1 : 2);
    DisplayModeCombo->SetSelectedIndex(FMath::Clamp(ComboIndex, 0, 2));

    FillResolutionOptions();

    VSyncCheck->SetCheckedState(Settings->IsVSyncEnabled() ? ECheckBoxState::Checked : ECheckBoxState::Unchecked);

    // 帧率上限：优先匹配预设值，无匹配显示为无限制
    const float Limit = Settings->GetFrameRateLimit();
    int32 LimitIndex = 0;
    for (int32 i = 0; i < UE_ARRAY_COUNT(FrameLimitValues); ++i)
    {
        if (Limit > 0 && FMath::Abs(static_cast<float>(FrameLimitValues[i]) - Limit) < 0.5f)
        {
            LimitIndex = i;
            break;
        }
    }
    FrameLimitCombo->SetSelectedIndex(LimitIndex);

    // 整体画质
    const int32 Level = FMath::Clamp(Settings->GetOverallScalabilityLevel(), 0, 3);
    QualityCombo->SetSelectedIndex(Level);
}

void UMainMenuSettingsWidget::OnDisplayModeChanged(FString SelectedItem, ESelectInfo::Type SelectInfo)
{
    // 三种模式下分辨率均可选（无边框只是去标题栏的窗口，大小自选），无需额外处理
}

void UMainMenuSettingsWidget::OnApplyClicked()
{
    UGameUserSettings* Settings = UGameUserSettings::GetGameUserSettings();

    // 显示模式：0=全屏 1=无边框 2=窗口化；无边框按窗口模式应用，随后手动去边框
    const int32 ModeIndex = FMath::Clamp(DisplayModeCombo->GetSelectedIndex(), 0, 2);
    const bool bBorderless = ModeIndex == 1;

    // 分辨率
    const int32 ResIndex = ResolutionCombo->GetSelectedIndex();
    if (ResolutionList.IsValidIndex(ResIndex))
    {
        Settings->SetScreenResolution(ResolutionList[ResIndex]);
    }

    // 垂直同步
    Settings->SetVSyncEnabled(VSyncCheck->GetCheckedState() == ECheckBoxState::Checked);

    // 帧率上限
    const int32 LimitIndex = FMath::Clamp(FrameLimitCombo->GetSelectedIndex(), 0, UE_ARRAY_COUNT(FrameLimitValues) - 1);
    Settings->SetFrameRateLimit(static_cast<float>(FrameLimitValues[LimitIndex]));

    // 整体画质
    Settings->SetOverallScalabilityLevel(FMath::Clamp(QualityCombo->GetSelectedIndex(), 0, 3));

    Settings->SetFullscreenMode(bBorderless || ModeIndex == 2
        ? EWindowMode::Windowed
        : EWindowMode::Fullscreen);

    Settings->ApplySettings(false);
    Settings->SaveSettings();
    SaveBorderlessFlag(bBorderless);

#ifdef _WIN32
    // 窗口样式补丁仅限窗口类模式：无边框剥边框（WS_POPUP），窗口化还原边框
    // （引擎侧模式同为 Windowed 时不会自己改样式）；全屏模式引擎会设 WS_POPUP，
    // 再补样式会把标题栏加回全屏画面顶部
    if (ModeIndex != 0)
    {
        const int32 StyleResIndex = FMath::Clamp(ResIndex, 0, ResolutionList.Num() - 1);
        SetGameWindowBorder(GetGameWindowHandle(), bBorderless,
            bBorderless && ResolutionList.IsValidIndex(StyleResIndex) ? &ResolutionList[StyleResIndex] : nullptr);
    }
#endif

    // 应用后当前分辨率可能已变，重刷下拉框回显
    FillResolutionOptions();
}

void UMainMenuSettingsWidget::OnResetClicked()
{
    UGameUserSettings* Settings = UGameUserSettings::GetGameUserSettings();
    Settings->SetToDefaults();
    Settings->ApplySettings(false);
    Settings->SaveSettings();
    SaveBorderlessFlag(false);
#ifdef _WIN32
    SetGameWindowBorder(GetGameWindowHandle(), false);
#endif
    LoadFromSettings();
}

void UMainMenuSettingsWidget::OnBackClicked()
{
    OnBackRequested.Broadcast();
}
