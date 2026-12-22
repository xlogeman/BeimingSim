#include "MainMenuSettingsWidget.h"
#include "Components/Button.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/SizeBox.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Components/Spacer.h"
#include "Components/WidgetSwitcher.h"
#include "Blueprint/WidgetTree.h"
#include "UI/Settings/SettingsPageBase.h"
#include "UI/Settings/VideoSettingsPage.h"
#include "UI/Settings/AudioSettingsPage.h"
#include "UI/Settings/ControlSettingsPage.h"
#include "UI/Common/SimPanelStyle.h"

void UMainMenuSettingsWidget::BuildUI()
{
    using namespace SimPanelStyle;

    // 画布根：卡片屏幕居中
    UCanvasPanel* Root = WidgetTree->ConstructWidget<UCanvasPanel>();
    WidgetTree->RootWidget = Root;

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

    // 三页内容，页签切换（页面构建后立即回显当前值，须在 Slate 构建前选中下拉项）
    UVideoSettingsPage* VideoPage = CreateWidget<UVideoSettingsPage>(this);
    UAudioSettingsPage* AudioPage = CreateWidget<UAudioSettingsPage>(this);
    UControlSettingsPage* ControlPage = CreateWidget<UControlSettingsPage>(this);
    Pages = { VideoPage, AudioPage, ControlPage };
    for (USettingsPageBase* Page : Pages)
    {
        Page->BuildPage();
        Page->LoadFromSettings();
    }

    PageSwitcher = WidgetTree->ConstructWidget<UWidgetSwitcher>();
    for (USettingsPageBase* Page : Pages)
    {
        PageSwitcher->AddChild(Page);
    }
    // 固定页高：保证底部按钮不随页面内容多少跳动（后续内容变多再包滚动框）
    USizeBox* PageWrap = WidgetTree->ConstructWidget<USizeBox>();
    PageWrap->SetHeightOverride(220.f);
    PageWrap->SetContent(PageSwitcher);
    CardBox->AddChildToVerticalBox(PageWrap);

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
}

void UMainMenuSettingsWidget::SelectTab(int32 Index)
{
    using namespace SimPanelStyle;

    if (!PageSwitcher || !TabButtons.IsValidIndex(Index) || !Pages.IsValidIndex(Index))
    {
        return;
    }
    ActiveTabIndex = Index;
    PageSwitcher->SetActiveWidgetIndex(Index);
    for (int32 i = 0; i < TabButtons.Num(); ++i)
    {
        TabButtons[i]->SetStyle(MakeButtonStyle(i == Index));
    }
}

void UMainMenuSettingsWidget::NativeConstruct()
{
    Super::NativeConstruct();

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

void UMainMenuSettingsWidget::OnApplyClicked()
{
    // 只应用当前页：其余页的控件值未经验证，保持各自上次应用的状态
    if (USettingsPageBase* Page = Pages.IsValidIndex(ActiveTabIndex) ? Pages[ActiveTabIndex] : nullptr)
    {
        Page->ApplySettings();
    }
}

void UMainMenuSettingsWidget::OnResetClicked()
{
    for (USettingsPageBase* Page : Pages)
    {
        Page->ApplyDefaults();
    }
}

void UMainMenuSettingsWidget::OnBackClicked()
{
    OnBackRequested.Broadcast();
}
