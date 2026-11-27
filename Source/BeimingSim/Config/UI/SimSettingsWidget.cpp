#include "Config/UI/SimSettingsWidget.h"
#include "Config/SimConfigManager.h"
#include "Config/UI/SimPanelStyle.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/ComboBoxString.h"
#include "Components/EditableTextBox.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/ScrollBox.h"
#include "Components/SizeBox.h"
#include "Components/Spacer.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Styling/CoreStyle.h"
#include "Blueprint/WidgetTree.h"

using namespace SimPanelStyle;

namespace
{
    constexpr float SettingsScrollHeight = 600.f;

    FComboBoxStyle MakeComboStyle()
    {
        FComboBoxStyle Style = FCoreStyle::Get().GetWidgetStyle<FComboBoxStyle>("ComboBox");
        Style.ComboButtonStyle.ButtonStyle = MakeButtonStyle(false);
        Style.ComboButtonStyle.MenuBorderBrush = MakeRoundBrush(PanelBg, 6.f, FLinearColor::White, 1.f);
        return Style;
    }
}

void USimSettingsWidget::BuildPanel(ASimConfigManager* InManager)
{
    Manager = InManager;

    RootCanvas = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("RootCanvas"));
    WidgetTree->RootWidget = RootCanvas;

    UBorder* Panel = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("Panel"));
    Panel->SetBrush(FSlateRoundedBoxBrush(PanelBg, PanelRadius, Accent, 1.f));
    Panel->SetPadding(FMargin(14.f, 12.f));
    Panel->SetHorizontalAlignment(HAlign_Fill);
    PanelRoot = Panel;
    // 初始隐藏（bOpen=false，由淡入动画控制显示）
    Panel->SetVisibility(ESlateVisibility::Collapsed);
    Panel->SetRenderOpacity(0.f);

    // 锚定屏幕正中央，面板中心对齐锚点（经机型条目"设置"按钮呼出）
    PanelSlot = RootCanvas->AddChildToCanvas(Panel);
    PanelSlot->SetAnchors(FAnchors(0.5f, 0.5f));
    PanelSlot->SetAlignment(FVector2D(0.5f, 0.5f));
    PanelSlot->SetAutoSize(true);
    PanelSlot->SetZOrder(60);

    UVerticalBox* Box = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("Box"));
    Panel->SetContent(Box);

    // 标题行（右缘带关闭按钮）+ 强调色下划线；选中载具条目时标题后附加机型名
    TitleLabel = MakeLabel(TEXT("settings.json 配置"), 20, FLinearColor::White, true);
    UHorizontalBox* TitleRow = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), TEXT("TitleRow"));
    UHorizontalBoxSlot* TitleSlot = TitleRow->AddChildToHorizontalBox(TitleLabel);
    TitleSlot->SetVerticalAlignment(VAlign_Center);
    TitleSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
    UButton* CloseBtn = MakeButton(TEXT("关闭"));
    CloseBtn->OnClicked.AddDynamic(this, &USimSettingsWidget::OnCloseClicked);
    UHorizontalBoxSlot* CloseSlot = TitleRow->AddChildToHorizontalBox(CloseBtn);
    CloseSlot->SetVerticalAlignment(VAlign_Center);
    Box->AddChildToVerticalBox(TitleRow)->SetPadding(FMargin(4, 0, 0, 6));

    UBorder* AccentBar = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("AccentBar"));
    AccentBar->SetBrush(FSlateRoundedBoxBrush(Accent, 2.f));
    USpacer* BarFill = WidgetTree->ConstructWidget<USpacer>(USpacer::StaticClass(), TEXT("BarFill"));
    BarFill->SetSize(FVector2D(64.f, 3.f));
    AccentBar->SetContent(BarFill);
    Box->AddChildToVerticalBox(AccentBar)->SetPadding(FMargin(4, 0, 0, 10));

    // 固定高度滚动区（配置项较多时内部滚动，面板整体尺寸不变）
    USizeBox* ScrollArea = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("ScrollArea"));
    ScrollArea->SetHeightOverride(SettingsScrollHeight);
    UScrollBox* Scroll = WidgetTree->ConstructWidget<UScrollBox>(UScrollBox::StaticClass(), TEXT("Scroll"));
    ScrollArea->SetContent(Scroll);
    Box->AddChildToVerticalBox(ScrollArea)->SetPadding(FMargin(0, 2));

    UVerticalBox* Content = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("Content"));
    Scroll->AddChild(Content);

    // ---- settings.json 对象编辑 ----
    AddEntrySection(Content);

    // ---- 状态与操作按钮 ----
    StatusLabel = MakeLabel(TEXT(""), 12, FLinearColor::Yellow);
    Content->AddChildToVerticalBox(StatusLabel)->SetPadding(FMargin(4, 8, 0, 2));

    UHorizontalBox* BtnRow = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), TEXT("BtnRow"));
    UButton* SaveRebuildBtn = MakeButton(TEXT("保存并重建"), true);
    SaveRebuildBtn->OnClicked.AddDynamic(this, &USimSettingsWidget::OnSaveRebuild);
    UHorizontalBoxSlot* RebuildSlot = BtnRow->AddChildToHorizontalBox(SaveRebuildBtn);
    RebuildSlot->SetPadding(FMargin(2, 0));
    RebuildSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
    Box->AddChildToVerticalBox(BtnRow)->SetPadding(FMargin(0, 6, 0, 0));

    Box->AddChildToVerticalBox(MakeLabel(TEXT("机型菜单内条目右侧“设置”按钮 呼出"), 12, FLinearColor::Gray))
        ->SetPadding(FMargin(4, 8, 0, 0));

    RefreshFromSettings();
}

void USimSettingsWidget::RefreshFromSettings()
{
    // 打开/刷新时回读条目参数显示（json 可能被手工编辑过）
    if (Manager.IsValid() && !CurrentEntryRef.DisplayName.IsEmpty() &&
        EntryCombo && EntryCombo->GetSelectedOption().Len() > 0)
    {
        RebuildSensorRows();
    }
    SetStatusText(TEXT(""));
}

void USimSettingsWidget::OpenPanel(const FString& PreferEntryName)
{
    bOpen = true;
    RefreshFromSettings();
    // 标题无条件带上被点击的机型名：settings.json 中没有同名载具条目时自动选中会失败，
    // 但机型名仍要展示，否则用户不知道这个面板是为哪架飞机打开的
    if (!PreferEntryName.IsEmpty())
    {
        SetTitle(PreferEntryName);
        SelectEntryByName(PreferEntryName);
    }
}

void USimSettingsWidget::TogglePanel()
{
    bOpen = !bOpen;
    if (bOpen)
    {
        RefreshFromSettings();
    }
}

void USimSettingsWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
    Super::NativeTick(MyGeometry, InDeltaTime);

    // 居中面板淡入淡出（收起后彻底隐藏，不遮挡视野）
    if (PanelRoot)
    {
        const float TargetAlpha = bOpen ? 1.f : 0.f;
        if (!FMath::IsNearlyEqual(CurrentAlpha, TargetAlpha, 0.01f))
        {
            CurrentAlpha = FMath::FInterpTo(CurrentAlpha, TargetAlpha, InDeltaTime, 14.f);
            PanelRoot->SetRenderOpacity(CurrentAlpha);
            PanelRoot->SetVisibility(CurrentAlpha > 0.05f
                ? ESlateVisibility::SelfHitTestInvisible : ESlateVisibility::Collapsed);
        }
    }
}

// ---- settings 对象编辑区 ----

void USimSettingsWidget::AddEntrySection(UVerticalBox* Content)
{
    AddSectionHeader(Content, TEXT("settings 对象（保存后重建 SimMode 生效）"));

    // 可编辑对象条目下拉框（根设置/顶层段/载具/相机/传感器/数组元素）
    EntryCombo = WidgetTree->ConstructWidget<UComboBoxString>(UComboBoxString::StaticClass(), TEXT("EntryCombo"));
    EntryCombo->SetWidgetStyle(MakeComboStyle());
    EntryCombo->OnSelectionChanged.AddDynamic(this, &USimSettingsWidget::OnEntrySelected);
    Content->AddChildToVerticalBox(EntryCombo)->SetPadding(FMargin(0, 2));

    // 参数键值行容器
    SensorRowsBox = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("SensorRowsBox"));
    Content->AddChildToVerticalBox(SensorRowsBox)->SetPadding(FMargin(0, 2));

    // 候选列表：根设置 + 顶层段/数组元素 + 各载具及其相机 + 全部传感器
    EntryRefs.Reset();
    if (Manager.IsValid())
    {
        Manager->GetEntryList(EntryRefs);
    }
    EntryCombo->ClearOptions();
    for (const FSimSettingsEntry& Ref : EntryRefs)
    {
        EntryCombo->AddOption(Ref.DisplayName);
    }
    if (EntryRefs.Num() > 0)
    {
        // SetSelectedOption 会触发 OnEntrySelected，进而构建参数行
        EntryCombo->SetSelectedOption(EntryRefs[0].DisplayName);
    }
}

bool USimSettingsWidget::SelectEntryByName(const FString& Name)
{
    if (Name.IsEmpty() || !EntryCombo)
    {
        return false;
    }
    for (const FSimSettingsEntry& Ref : EntryRefs)
    {
        if (Ref.DisplayName == Name)
        {
            // 下拉框选项与 EntryRefs 一一对应；SetSelectedOption 触发 OnEntrySelected 重建参数行
            EntryCombo->SetSelectedOption(Name);
            return true;
        }
    }
    return false;
}

void USimSettingsWidget::RebuildSensorRows(bool bFetchFromManager)
{
    // 清掉旧行（从 WidgetTree 移除，避免残留）
    for (UWidget* Row : ParamRows)
    {
        WidgetTree->RemoveWidget(Row);
    }
    ParamRows.Reset();
    if (!SensorRowsBox)
    {
        return;
    }

    if (bFetchFromManager)
    {
        SensorParams.Reset();
        if (Manager.IsValid())
        {
            Manager->GetEntryParams(CurrentEntryRef, SensorParams);
        }
    }

    for (const FSimSensorParam& Param : SensorParams)
    {
        USimSettingsParamRowWidget* Row = CreateWidget<USimSettingsParamRowWidget>(
            this, USimSettingsParamRowWidget::StaticClass());
        Row->SetupParamRow(Param);
        SensorRowsBox->AddChildToVerticalBox(Row)->SetPadding(FMargin(0, 2));
        ParamRows.Add(Row);
    }

    // 新增参数行
    UHorizontalBox* AddRow = WidgetTree->ConstructWidget<UHorizontalBox>();
    NewParamKeyBox = WidgetTree->ConstructWidget<UEditableTextBox>();
    NewParamKeyBox->SetWidgetStyle(SimSettingsRowStyle::MakeTextBoxStyle());
    NewParamKeyBox->SetHintText(FText::FromString(TEXT("新参数名")));
    USizeBox* NewKeyBox = WidgetTree->ConstructWidget<USizeBox>();
    NewKeyBox->SetWidthOverride(170.f);
    NewKeyBox->SetContent(NewParamKeyBox);
    AddRow->AddChildToHorizontalBox(NewKeyBox)->SetVerticalAlignment(VAlign_Center);

    NewParamValueBox = WidgetTree->ConstructWidget<UEditableTextBox>();
    NewParamValueBox->SetWidgetStyle(SimSettingsRowStyle::MakeTextBoxStyle());
    NewParamValueBox->SetHintText(FText::FromString(TEXT("值（true/false/数字/文本）")));
    UHorizontalBoxSlot* NewValueSlot = AddRow->AddChildToHorizontalBox(NewParamValueBox);
    NewValueSlot->SetVerticalAlignment(VAlign_Center);
    NewValueSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));

    UButton* AddBtn = MakeButton(TEXT("添加"));
    AddBtn->OnClicked.AddDynamic(this, &USimSettingsWidget::OnEntryParamAdd);
    AddRow->AddChildToHorizontalBox(AddBtn)->SetVerticalAlignment(VAlign_Center);

    SensorRowsBox->AddChildToVerticalBox(AddRow)->SetPadding(FMargin(0, 4, 0, 2));
}

void USimSettingsWidget::OnEntrySelected(FString SelectedItem, ESelectInfo::Type /*SelectionType*/)
{
    for (const FSimSettingsEntry& Ref : EntryRefs)
    {
        if (Ref.DisplayName == SelectedItem)
        {
            CurrentEntryRef = Ref;
            // 载具条目（路径 Vehicles/<机型名>）时标题后附加机型名，其余条目只显示基础标题
            SetTitle(Ref.Path.Num() == 2 && Ref.Path[0] == TEXT("Vehicles") ? Ref.DisplayName : FString());
            RebuildSensorRows();
            return;
        }
    }
}

void USimSettingsWidget::OnEntryParamAdd()
{
    if (!NewParamKeyBox || !NewParamValueBox)
    {
        return;
    }
    const FString Key = NewParamKeyBox->GetText().ToString().TrimStartAndEnd();
    const FString Value = NewParamValueBox->GetText().ToString().TrimStartAndEnd();
    if (Key.IsEmpty() || Value.IsEmpty())
    {
        SetStatusText(TEXT("新增参数：请填写参数名和值"));
        return;
    }
    for (const FSimSensorParam& Existing : SensorParams)
    {
        if (Existing.Key == Key)
        {
            SetStatusText(TEXT("参数已存在，直接在列表中修改即可"));
            return;
        }
    }

    FSimSensorParam Param;
    Param.Key = Key;
    Param.RawValue = Value;
    Param.Type = Manager.IsValid() ? Manager->DetectValueType(Value) : 2;
    SensorParams.Add(Param);
    NewParamKeyBox->SetText(FText::GetEmpty());
    NewParamValueBox->SetText(FText::GetEmpty());
    // 保留内存中的 SensorParams（含新增项），不重新从 json 拉取
    RebuildSensorRows(false);
    SetStatusText(TEXT("参数已加入列表，点“保存并重建”生效"));
}

void USimSettingsWidget::OnCloseClicked()
{
    TogglePanel();
}

void USimSettingsWidget::OnSaveRebuild()
{
    if (!Manager.IsValid())
    {
        SetStatusText(TEXT("配置管理器未就绪"));
        return;
    }
    if (CurrentEntryRef.DisplayName.IsEmpty())
    {
        SetStatusText(TEXT("请先选择要编辑的 settings 条目"));
        return;
    }

    // 从行控件收集最新值（只读项原样保留，Manager 侧会跳过）
    TArray<FSimSensorParam> Edited;
    for (int32 i = 0; i < SensorParams.Num(); ++i)
    {
        FSimSensorParam Param = SensorParams[i];
        if (ParamRows.IsValidIndex(i))
        {
            Param.RawValue = ParamRows[i]->GetValue();
        }
        Edited.Add(Param);
    }

    const bool bOk = Manager->ApplyEntryParams(CurrentEntryRef, Edited);
    SetStatusText(bOk
        ? FString::Printf(TEXT("条目 %s 已保存，SimMode 重建中…"), *CurrentEntryRef.DisplayName)
        : TEXT("保存失败，详见日志"));
}

// ---- 控件工厂 ----

UTextBlock* USimSettingsWidget::MakeLabel(const FString& Text, int32 FontSize, FLinearColor Color, bool bBold) const
{
    return SimPanelStyle::MakeLabel(WidgetTree, Text, FontSize, Color, bBold);
}

UButton* USimSettingsWidget::MakeButton(const FString& Text, bool bPrimary)
{
    return SimPanelStyle::MakeButton(WidgetTree, Text, bPrimary);
}

void USimSettingsWidget::AddSectionHeader(UVerticalBox* Parent, const FString& Title)
{
    SimPanelStyle::AddSectionHeader(WidgetTree, Parent, Title);
}

void USimSettingsWidget::SetStatusText(const FString& Text)
{
    if (StatusLabel)
    {
        StatusLabel->SetText(FText::FromString(Text));
    }
}

void USimSettingsWidget::SetTitle(const FString& ModelName)
{
    if (!TitleLabel)
    {
        return;
    }
    TitleLabel->SetText(ModelName.IsEmpty()
        ? FText::FromString(TEXT("settings.json 配置"))
        : FText::FromString(FString::Printf(TEXT("settings.json 配置 · %s"), *ModelName)));
}
