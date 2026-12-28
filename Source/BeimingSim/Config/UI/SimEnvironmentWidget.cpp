#include "Config/UI/SimEnvironmentWidget.h"
#include "Config/SimConfigManager.h"
#include "UI/Common/SimPanelStyle.h"
#include "UI/Management/SimPanelManager.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/CheckBox.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/ScrollBox.h"
#include "Components/SizeBox.h"
#include "Components/Slider.h"
#include "Components/Spacer.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Blueprint/WidgetTree.h"

// AirSim 运行时 API：天气/暂停回读
#include "SimMode/SimModeBase.h"
#include "Weather/WeatherLib.h"

using namespace SimPanelStyle;

namespace
{
    // 面板专属尺寸常量（配色与通用控件样式见 UI/Common/SimPanelStyle.h）
    constexpr float NameWidth = 110.f;
    constexpr float ValueWidth = 52.f;
    constexpr float ScrollHeight = 445.f;
    constexpr float PanelTopY = 80.f;
}

void USimEnvironmentWidget::BuildPanel(ASimConfigManager* InManager)
{
    Manager = InManager;

    RootCanvas = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("RootCanvas"));
    WidgetTree->RootWidget = RootCanvas;

    UBorder* Panel = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("Panel"));
    Panel->SetBrush(FSlateRoundedBoxBrush(PanelBg, PanelRadius, Accent, 1.f));
    Panel->SetPadding(FMargin(14.f, 12.f));
    Panel->SetHorizontalAlignment(HAlign_Fill);

    // 与 Tab、V、B 共用右侧滑出位置。
    PanelSlot = RootCanvas->AddChildToCanvas(Panel);
    PanelSlot->SetAnchors(FAnchors(1.f, 0.1f));
    PanelSlot->SetAlignment(FVector2D(1.f, 0.f));
    PanelSlot->SetAutoSize(true);
    PanelSlot->SetPosition(FVector2D(CurrentX, PanelTopY));
    PanelSlot->SetZOrder(60);

    UVerticalBox* Box = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("Box"));
    Panel->SetContent(Box);

    // 标题 + 强调色下划线
    AddClosableHeader(WidgetTree, Box, MakeLabel(TEXT("仿真环境"), 20, FLinearColor::White, true), FMargin(4, 0, 0, 6))
        ->OnClicked.AddDynamic(this, &ThisClass::HandleCloseClicked);
    UBorder* AccentBar = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("AccentBar"));
    AccentBar->SetBrush(FSlateRoundedBoxBrush(Accent, 2.f));
    USpacer* BarFill = WidgetTree->ConstructWidget<USpacer>(USpacer::StaticClass(), TEXT("BarFill"));
    BarFill->SetSize(FVector2D(64.f, 3.f));
    AccentBar->SetContent(BarFill);
    Box->AddChildToVerticalBox(AccentBar)->SetPadding(FMargin(4, 0, 0, 10));

    // 固定高度滚动区（配置项较多时内部滚动，面板整体尺寸不变）
    USizeBox* ScrollArea = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("ScrollArea"));
    ScrollArea->SetHeightOverride(ScrollHeight);
    UScrollBox* Scroll = WidgetTree->ConstructWidget<UScrollBox>(UScrollBox::StaticClass(), TEXT("Scroll"));
    ScrollArea->SetContent(Scroll);
    Box->AddChildToVerticalBox(ScrollArea)->SetPadding(FMargin(0, 2));

    UVerticalBox* Content = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("Content"));
    Scroll->AddChild(Content);

    Sliders.Reset();
    ValueLabels.Reset();
    Sliders.SetNum(SliderCount);
    ValueLabels.SetNum(SliderCount);

    // ---- 环境天气 ----
    AddSectionHeader(Content, TEXT("环境天气"));

    MakeSliderRow(Content, TEXT("雨量"), Rain, 0.f, 1.f, 0.f);
    MakeSliderRow(Content, TEXT("积雪"), Snow, 0.f, 1.f, 0.f);
    MakeSliderRow(Content, TEXT("沙尘"), Dust, 0.f, 1.f, 0.f);
    MakeSliderRow(Content, TEXT("雾气"), Fog, 0.f, 1.f, 0.f);

    // ---- 风 ----
    AddSectionHeader(Content, TEXT("风（NED，m/s）"));
    MakeSliderRow(Content, TEXT("北向 X"), WindX, -10.f, 10.f, 0.f);
    MakeSliderRow(Content, TEXT("东向 Y"), WindY, -10.f, 10.f, 0.f);
    MakeSliderRow(Content, TEXT("垂向 Z"), WindZ, -10.f, 10.f, 0.f);

    // ---- 时间模拟 ----
    AddSectionHeader(Content, TEXT("时间模拟"));
    UHorizontalBox* TimeRow = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), TEXT("TimeRow"));
    // AddDynamic 宏要求成员函数表达式直接可见（内部依赖 __FUNCTION__），不能通过指针变量绑定，逐个显式绑定
    UButton* MorningBtn = MakeButton(TEXT("清晨"));
    MorningBtn->OnClicked.AddDynamic(this, &USimEnvironmentWidget::OnTimeMorning);
    TimeRow->AddChildToHorizontalBox(MorningBtn)->SetPadding(FMargin(2, 0));
    UButton* NoonBtn = MakeButton(TEXT("正午"));
    NoonBtn->OnClicked.AddDynamic(this, &USimEnvironmentWidget::OnTimeNoon);
    TimeRow->AddChildToHorizontalBox(NoonBtn)->SetPadding(FMargin(2, 0));
    UButton* EveningBtn = MakeButton(TEXT("黄昏"));
    EveningBtn->OnClicked.AddDynamic(this, &USimEnvironmentWidget::OnTimeEvening);
    TimeRow->AddChildToHorizontalBox(EveningBtn)->SetPadding(FMargin(2, 0));
    UButton* NightBtn = MakeButton(TEXT("夜晚"));
    NightBtn->OnClicked.AddDynamic(this, &USimEnvironmentWidget::OnTimeNight);
    TimeRow->AddChildToHorizontalBox(NightBtn)->SetPadding(FMargin(2, 0));
    UButton* DisableBtn = MakeButton(TEXT("关闭"));
    DisableBtn->OnClicked.AddDynamic(this, &USimEnvironmentWidget::OnTimeDisable);
    TimeRow->AddChildToHorizontalBox(DisableBtn)->SetPadding(FMargin(2, 0));
    Content->AddChildToVerticalBox(TimeRow)->SetPadding(FMargin(0, 4));

    // ---- 仿真 ----
    AddSectionHeader(Content, TEXT("仿真"));

    UHorizontalBox* PauseRow = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), TEXT("PauseRow"));
    UCheckBox* PauseEnabled = WidgetTree->ConstructWidget<UCheckBox>(UCheckBox::StaticClass(), TEXT("PauseEnabled"));
    PauseEnabled->SetWidgetStyle(MakeCheckBoxStyle());
    PauseEnabled->OnCheckStateChanged.AddDynamic(this, &USimEnvironmentWidget::OnPauseChanged);
    UHorizontalBoxSlot* PauseCheckSlot = PauseRow->AddChildToHorizontalBox(PauseEnabled);
    PauseCheckSlot->SetPadding(FMargin(4, 0, 8, 0));
    PauseCheckSlot->SetVerticalAlignment(VAlign_Center);
    UHorizontalBoxSlot* PauseLabelSlot = PauseRow->AddChildToHorizontalBox(
        MakeLabel(TEXT("暂停仿真"), 14, FLinearColor::White));
    PauseLabelSlot->SetVerticalAlignment(VAlign_Center);
    Content->AddChildToVerticalBox(PauseRow)->SetPadding(FMargin(0, 4));
    PauseCheck = PauseEnabled;

    // ---- 状态提示 ----
    StatusLabel = MakeLabel(TEXT(""), 12, FLinearColor::Yellow);
    Content->AddChildToVerticalBox(StatusLabel)->SetPadding(FMargin(4, 8, 0, 2));

    Box->AddChildToVerticalBox(MakeLabel(TEXT("O 展开 / 收起"), 12, FLinearColor::Gray))
        ->SetPadding(FMargin(4, 8, 0, 0));

    // 统一绑定滑条回调（AddDynamic 限制同 L104 注释）
    Sliders[Rain]->OnValueChanged.AddDynamic(this, &USimEnvironmentWidget::OnSlider0);
    Sliders[Snow]->OnValueChanged.AddDynamic(this, &USimEnvironmentWidget::OnSlider1);
    Sliders[Dust]->OnValueChanged.AddDynamic(this, &USimEnvironmentWidget::OnSlider2);
    Sliders[Fog]->OnValueChanged.AddDynamic(this, &USimEnvironmentWidget::OnSlider3);
    Sliders[WindX]->OnValueChanged.AddDynamic(this, &USimEnvironmentWidget::OnSlider4);
    Sliders[WindY]->OnValueChanged.AddDynamic(this, &USimEnvironmentWidget::OnSlider5);
    Sliders[WindZ]->OnValueChanged.AddDynamic(this, &USimEnvironmentWidget::OnSlider6);

    RefreshFromWorld();
}

void USimEnvironmentWidget::RefreshFromWorld()
{
    if (UWorld* World = GetWorld())
    {
        // 滑条下标 → 天气参数枚举（枚举顺序不同，需显式映射）
        const EWeatherParamScalar Params[] = {
            EWeatherParamScalar::WEATHER_PARAM_SCALAR_RAIN,
            EWeatherParamScalar::WEATHER_PARAM_SCALAR_SNOW,
            EWeatherParamScalar::WEATHER_PARAM_SCALAR_DUST,
            EWeatherParamScalar::WEATHER_PARAM_SCALAR_FOG,
        };
        for (int32 i = Rain; i <= Fog; ++i)
        {
            Sliders[i]->SetValue(UWeatherLib::getWeatherParamScalar(World, Params[i - Rain]));
            UpdateValueLabel(static_cast<ESliderIndex>(i));
        }
    }
    if (ASimModeBase* Sim = ASimModeBase::getSimMode())
    {
        PauseCheck->SetIsChecked(Sim->isPaused());
    }
    // 风没有回读接口，保持用户上次输入
    UpdateValueLabel(WindX);
    UpdateValueLabel(WindY);
    UpdateValueLabel(WindZ);
    SetStatusText(TEXT(""));
}

void USimEnvironmentWidget::TogglePanel()
{
    bOpen = !bOpen;
    SetVisibility(bOpen ? ESlateVisibility::SelfHitTestInvisible : ESlateVisibility::HitTestInvisible);
    TargetX = bOpen ? -16.f : ClosedX;
    if (bOpen)
    {
        RefreshFromWorld();
    }
    USimPanelManager::NotifyPanelChanged(*this, ESimPanel::Environment, bOpen);
}

void USimEnvironmentWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
    Super::NativeTick(MyGeometry, InDeltaTime);

    if (PanelSlot && !FMath::IsNearlyEqual(CurrentX, TargetX, 0.5f))
    {
        CurrentX = FMath::FInterpTo(CurrentX, TargetX, InDeltaTime, 10.f);
        PanelSlot->SetPosition(FVector2D(CurrentX, PanelTopY));
    }
}

// ---- 固定槽位分发 ----

void USimEnvironmentWidget::OnSlider0(float Value) { OnSliderChanged(Rain, Value); }
void USimEnvironmentWidget::OnSlider1(float Value) { OnSliderChanged(Snow, Value); }
void USimEnvironmentWidget::OnSlider2(float Value) { OnSliderChanged(Dust, Value); }
void USimEnvironmentWidget::OnSlider3(float Value) { OnSliderChanged(Fog, Value); }
void USimEnvironmentWidget::OnSlider4(float Value) { OnSliderChanged(WindX, Value); }
void USimEnvironmentWidget::OnSlider5(float Value) { OnSliderChanged(WindY, Value); }
void USimEnvironmentWidget::OnSlider6(float Value) { OnSliderChanged(WindZ, Value); }

void USimEnvironmentWidget::OnSliderChanged(ESliderIndex Index, float Value)
{
    UpdateValueLabel(Index);
    ApplyLiveNow();
}

void USimEnvironmentWidget::OnPauseChanged(bool bChecked)
{
    if (ASimModeBase* Sim = ASimModeBase::getSimMode())
    {
        Sim->pause(bChecked);
        SetStatusText(bChecked ? TEXT("仿真已暂停") : TEXT("仿真已恢复"));
    }
}

void USimEnvironmentWidget::ApplyLiveNow()
{
    if (!Manager.IsValid())
    {
        return;
    }
    // 天气随滑条值整体应用：四项均为 0 时自动关闭特效，否则启用
    const bool bWeatherEnabled = Sliders[Rain]->GetValue() > 0.f || Sliders[Snow]->GetValue() > 0.f
        || Sliders[Dust]->GetValue() > 0.f || Sliders[Fog]->GetValue() > 0.f;
    Manager->ApplyLive(
        bWeatherEnabled,
        Sliders[Rain]->GetValue(),
        Sliders[Snow]->GetValue(),
        Sliders[Dust]->GetValue(),
        Sliders[Fog]->GetValue(),
        FVector(Sliders[WindX]->GetValue(), Sliders[WindY]->GetValue(), Sliders[WindZ]->GetValue()),
        PauseCheck ? PauseCheck->IsChecked() : false);
}

void USimEnvironmentWidget::OnTimeMorning() { if (Manager.IsValid()) { Manager->ApplyTimeOfDay(0); SetStatusText(TEXT("时间已设为清晨 06:30")); } }
void USimEnvironmentWidget::OnTimeNoon()    { if (Manager.IsValid()) { Manager->ApplyTimeOfDay(1); SetStatusText(TEXT("时间已设为正午 12:00")); } }
void USimEnvironmentWidget::OnTimeEvening() { if (Manager.IsValid()) { Manager->ApplyTimeOfDay(2); SetStatusText(TEXT("时间已设为黄昏 18:30")); } }
void USimEnvironmentWidget::OnTimeNight()   { if (Manager.IsValid()) { Manager->ApplyTimeOfDay(3); SetStatusText(TEXT("时间已设为夜晚 22:00")); } }
void USimEnvironmentWidget::OnTimeDisable() { if (Manager.IsValid()) { Manager->ApplyTimeOfDay(-1); SetStatusText(TEXT("时间模拟已关闭")); } }

// ---- 控件工厂 ----

UTextBlock* USimEnvironmentWidget::MakeLabel(const FString& Text, int32 FontSize, FLinearColor Color, bool bBold) const
{
    return SimPanelStyle::MakeLabel(WidgetTree, Text, FontSize, Color, bBold);
}

USlider* USimEnvironmentWidget::MakeSliderRow(UVerticalBox* Parent, const FString& Name, ESliderIndex Index,
    float Min, float Max, float Value)
{
    UHorizontalBox* Row = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(),
        *FString::Printf(TEXT("SliderRow%d"), static_cast<int32>(Index)));

    USizeBox* NameBox = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass(),
        *FString::Printf(TEXT("NameBox%d"), static_cast<int32>(Index)));
    NameBox->SetWidthOverride(NameWidth);
    NameBox->SetContent(MakeLabel(Name, 13, ParamLabelColor));
    UHorizontalBoxSlot* NameSlot = Row->AddChildToHorizontalBox(NameBox);
    NameSlot->SetVerticalAlignment(VAlign_Center);

    USlider* Slider = WidgetTree->ConstructWidget<USlider>(USlider::StaticClass(),
        *FString::Printf(TEXT("Slider%d"), static_cast<int32>(Index)));
    Slider->SetWidgetStyle(MakeSliderStyle());
    Slider->SetMinValue(Min);
    Slider->SetMaxValue(Max);
    Slider->SetStepSize((Max - Min) / 200.f);
    Slider->SetValue(Value);
    UHorizontalBoxSlot* SliderSlot = Row->AddChildToHorizontalBox(Slider);
    SliderSlot->SetVerticalAlignment(VAlign_Center);
    SliderSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));

    USizeBox* ValueBox = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass(),
        *FString::Printf(TEXT("ValueBox%d"), static_cast<int32>(Index)));
    ValueBox->SetWidthOverride(ValueWidth);
    UTextBlock* ValueLabel = MakeLabel(TEXT(""), 13, FLinearColor::White);
    ValueBox->SetContent(ValueLabel);
    UHorizontalBoxSlot* ValueSlot = Row->AddChildToHorizontalBox(ValueBox);
    ValueSlot->SetVerticalAlignment(VAlign_Center);

    Sliders[Index] = Slider;
    ValueLabels[Index] = ValueLabel;
    UpdateValueLabel(Index);

    Parent->AddChildToVerticalBox(Row)->SetPadding(FMargin(0, 3));
    return Slider;
}

UButton* USimEnvironmentWidget::MakeButton(const FString& Text, bool bPrimary)
{
    return SimPanelStyle::MakeButton(WidgetTree, Text, bPrimary);
}

void USimEnvironmentWidget::AddSectionHeader(UVerticalBox* Parent, const FString& Title)
{
    SimPanelStyle::AddSectionHeader(WidgetTree, Parent, Title);
}

void USimEnvironmentWidget::UpdateValueLabel(ESliderIndex Index)
{
    if (!ValueLabels.IsValidIndex(Index) || !ValueLabels[Index] || !Sliders.IsValidIndex(Index))
    {
        return;
    }
    const float Value = Sliders[Index]->GetValue();
    ValueLabels[Index]->SetText(FText::FromString(FString::Printf(TEXT("%.1f"), Value)));
}

void USimEnvironmentWidget::SetStatusText(const FString& Text)
{
    if (StatusLabel)
    {
        StatusLabel->SetText(FText::FromString(Text));
    }
}

void USimEnvironmentWidget::HandleCloseClicked()
{
    if (!bOpen)
    {
        return;
    }
    TogglePanel();
}
