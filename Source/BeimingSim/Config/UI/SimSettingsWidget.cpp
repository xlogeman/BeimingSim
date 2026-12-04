#include "Config/UI/SimSettingsWidget.h"
#include "Config/SimConfigManager.h"
#include "Config/Data/SimSettingsEntryService.h"
#include "Drone/ControlTargetSwitcher.h"
#include "UI/Common/SimPanelStyle.h"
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
#include "EngineUtils.h"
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
        // 高度对齐参数行输入框：去掉按钮默认内边距，内容边距取输入框同级 (6,3)
        Style.ComboButtonStyle.ButtonStyle.NormalPadding = FMargin(0, 0);
        Style.ComboButtonStyle.ButtonStyle.PressedPadding = FMargin(0, 0);
        Style.ComboButtonStyle.ContentPadding = FMargin(6.f, 3.f);
        return Style;
    }

    /** 参数行输入框的字体（UComboBoxString 的字号不走样式，需单独设置 Font 属性），与输入框加粗字号一致 */
    FSlateFontInfo MakeRowFont()
    {
        return FCoreStyle::GetDefaultFontStyle("Bold", 14);
    }

    /** UComboBoxString::Font 是 protected UPROPERTY，反射写入；须在加入视口（Slate 构建）前调用 */
    void SetComboFont(UComboBoxString* Combo, const FSlateFontInfo& Font)
    {
        if (FStructProperty* Prop = Combo ? CastField<FStructProperty>(
            UComboBoxString::StaticClass()->FindPropertyByName("Font")) : nullptr)
        {
            *Prop->ContainerPtrToValuePtr<FSlateFontInfo>(Combo) = Font;
        }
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

    // ---- 选项卡切换按钮行（滚动区上方，常驻可见）：参数配置 / 添加设备 ----
    UVerticalBox* TabArea = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("TabArea"));
    Box->AddChildToVerticalBox(TabArea)->SetPadding(FMargin(0, 0, 0, 2));
    AddTabButtons(TabArea);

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

    // ---- 固定操作区（滚动区外，常驻可见）：状态提示 + 保存行 ----
    UVerticalBox* FixedArea = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("FixedArea"));
    Box->AddChildToVerticalBox(FixedArea)->SetPadding(FMargin(0, 2));

    StatusLabel = MakeLabel(TEXT(""), 13, FLinearColor::Yellow);
    // 状态文字定宽自动换行：面板宽度不随提示长短变化（否则长提示会把整个面板撑宽，
    // 保存重建后提示变短、面板又缩回去，观感突兀）
    StatusLabel->SetAutoWrapText(true);
    USizeBox* StatusBox = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("StatusBox"));
    StatusBox->SetWidthOverride(460.f);
    StatusBox->SetContent(StatusLabel);
    FixedArea->AddChildToVerticalBox(StatusBox)->SetPadding(FMargin(4, 4, 0, 2));

    UHorizontalBox* BtnRow = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), TEXT("BtnRow"));
    SaveButtonRow = BtnRow;
    UButton* SaveRebuildBtn = MakeButton(TEXT("保存"), true);
    SaveRebuildBtn->OnClicked.AddDynamic(this, &USimSettingsWidget::OnSave);
    UHorizontalBoxSlot* RebuildSlot = BtnRow->AddChildToHorizontalBox(SaveRebuildBtn);
    RebuildSlot->SetPadding(FMargin(2, 0));
    RebuildSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
    // 删除设备：红色危险按钮；删除对象是选项卡 0 下拉框当前选中的传感器/相机条目，
    // 点击后弹确认框，确认才真正删除
    UButton* RemoveDeviceBtn = MakeButton(TEXT("删除设备"), false, true);
    RemoveDeviceBtn->OnClicked.AddDynamic(this, &USimSettingsWidget::OnRemoveDeviceClicked);
    UHorizontalBoxSlot* RemoveSlot = BtnRow->AddChildToHorizontalBox(RemoveDeviceBtn);
    RemoveSlot->SetPadding(FMargin(2, 0));
    RemoveSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
    Box->AddChildToVerticalBox(BtnRow)->SetPadding(FMargin(0, 6, 0, 0));

    // ---- 删除设备确认弹窗（遮罩 + 居中小框，默认 Collapsed，确认后才真正删除）----
    ConfirmOverlay = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("ConfirmOverlay"));
    ConfirmOverlay->SetBrush(FSlateRoundedBoxBrush(FLinearColor(0.f, 0.f, 0.f, 0.55f), 0.f));
    ConfirmOverlay->SetVisibility(ESlateVisibility::Collapsed);
    UCanvasPanelSlot* ConfirmSlot = RootCanvas->AddChildToCanvas(ConfirmOverlay);
    ConfirmSlot->SetAnchors(FAnchors(0.f, 0.f, 1.f, 1.f));
    ConfirmSlot->SetZOrder(100); // 盖在主面板（ZOrder 60）之上

    UBorder* ConfirmBoxLocal = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("ConfirmBox"));
    ConfirmBox = ConfirmBoxLocal;
    ConfirmBox->SetBrush(FSlateRoundedBoxBrush(PanelBg, PanelRadius, DangerBg, 1.f));
    ConfirmBox->SetPadding(FMargin(20.f, 14.f));
    // 小框直接挂 RootCanvas（CanvasSlot 无 SetContent），ZOrder 盖过遮罩
    UCanvasPanelSlot* ConfirmBoxSlot = RootCanvas->AddChildToCanvas(ConfirmBox);
    ConfirmBoxSlot->SetZOrder(101);
    ConfirmBoxSlot->SetAnchors(FAnchors(0.5f, 0.5f));
    ConfirmBoxSlot->SetAlignment(FVector2D(0.5f, 0.5f));
    ConfirmBoxSlot->SetAutoSize(true);

    UVerticalBox* ConfirmContent = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("ConfirmContent"));
    ConfirmBox->SetContent(ConfirmContent);    ConfirmLabel = MakeLabel(TEXT(""), 14, FLinearColor::White, true);
    ConfirmLabel->SetAutoWrapText(true);
    USizeBox* ConfirmTextBox = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("ConfirmTextBox"));
    ConfirmTextBox->SetWidthOverride(340.f);
    ConfirmTextBox->SetContent(ConfirmLabel);
    ConfirmContent->AddChildToVerticalBox(ConfirmTextBox)->SetPadding(FMargin(0, 0, 0, 10));

    UHorizontalBox* ConfirmBtnRow = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), TEXT("ConfirmBtnRow"));
    UButton* ConfirmYesBtn = MakeButton(TEXT("确认删除"), false, true);
    ConfirmYesBtn->OnClicked.AddDynamic(this, &USimSettingsWidget::OnConfirmRemoveClicked);
    UHorizontalBoxSlot* YesSlot = ConfirmBtnRow->AddChildToHorizontalBox(ConfirmYesBtn);
    YesSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
    YesSlot->SetPadding(FMargin(0, 0, 6, 0));
    UButton* ConfirmNoBtn = MakeButton(TEXT("取消"));
    ConfirmNoBtn->OnClicked.AddDynamic(this, &USimSettingsWidget::OnCancelRemoveClicked);
    UHorizontalBoxSlot* NoSlot = ConfirmBtnRow->AddChildToHorizontalBox(ConfirmNoBtn);
    NoSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
    NoSlot->SetPadding(FMargin(6, 0, 0, 0));
    ConfirmContent->AddChildToVerticalBox(ConfirmBtnRow);

    // 两个确认框子项初始隐藏（各自独立，必须显隐同步）
    SetConfirmVisible(false);
    // 初始停在选项卡 0（参数配置），把"添加设备"内容折叠
    SetActiveTab(0);

    RefreshFromSettings();
}

void USimSettingsWidget::SetConfirmVisible(bool bVisible)
{
    const ESlateVisibility Vis = bVisible ? ESlateVisibility::SelfHitTestInvisible : ESlateVisibility::Collapsed;
    if (ConfirmOverlay)
    {
        ConfirmOverlay->SetVisibility(Vis);
    }
    if (ConfirmBox)
    {
        ConfirmBox->SetVisibility(Vis);
    }
}

void USimSettingsWidget::RefreshFromSettings()
{
    // 打开/刷新时回读条目参数显示（json 可能被手工编辑过）
    if (Manager.IsValid() && !CurrentEntryRef.DisplayName.IsEmpty() &&
        EntryCombo && EntryCombo->GetSelectedOption().Len() > 0)
    {
        RebuildParamRows();
    }
    SetStatusText(TEXT(""));
}

void USimSettingsWidget::OpenPanel(const FString& PreferEntryName)
{
    bOpen = true;
    // 记录面板关联机型：标题始终显示它，之后选中任何条目都不会丢（见 SetTitle）
    PanelModelName = PreferEntryName;
    // 生效文件可能已被切换（机型条目"设置"按钮会先切文件）或被外部手工编辑，
    // 每次展开都重新拉取条目列表，避免显示上一个文件的条目与参数
    ReloadEntryList();
    RefreshFromSettings();
    if (!PreferEntryName.IsEmpty())
    {
        SetTitle(PreferEntryName);
        // 选中失败静默即可：机型名已在标题常驻，用户可从下拉框自行选择目标条目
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
    else if (ConfirmOverlay)
    {
        // 面板收起时一并取消未确认的删除弹窗
        SetConfirmVisible(false);
        PendingRemoveEntry = FSimSettingsEntry();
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

void USimSettingsWidget::AddTabButtons(UVerticalBox* FixedArea)
{
    // 顶部选项卡按钮行：参数配置（原条目编辑区）/ 添加设备（选类型改参数后添加）
    UHorizontalBox* TabRow = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), TEXT("TabRow"));

    TabConfigBtn = MakeButton(TEXT("参数配置"), true);
    TabConfigBtn->OnClicked.AddDynamic(this, &USimSettingsWidget::OnTabConfigClicked);
    UHorizontalBoxSlot* ConfigSlot = TabRow->AddChildToHorizontalBox(TabConfigBtn);
    ConfigSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
    ConfigSlot->SetPadding(FMargin(0, 0, 4, 0));

    TabAddDeviceBtn = MakeButton(TEXT("添加设备"));
    TabAddDeviceBtn->OnClicked.AddDynamic(this, &USimSettingsWidget::OnTabAddDeviceClicked);
    UHorizontalBoxSlot* AddSlot = TabRow->AddChildToHorizontalBox(TabAddDeviceBtn);
    AddSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
    AddSlot->SetPadding(FMargin(4, 0, 0, 0));

    FixedArea->AddChildToVerticalBox(TabRow);
}

void USimSettingsWidget::SetActiveTab(int32 Index)
{
    ActiveTab = FMath::Clamp(Index, 0, 1);
    if (ConfigTabBox)
    {
        ConfigTabBox->SetVisibility(ActiveTab == 0 ? ESlateVisibility::SelfHitTestInvisible : ESlateVisibility::Collapsed);
    }
    if (AddDeviceTabBox)
    {
        AddDeviceTabBox->SetVisibility(ActiveTab == 1 ? ESlateVisibility::SelfHitTestInvisible : ESlateVisibility::Collapsed);
    }
    // 激活态用强调色按钮区分
    if (TabConfigBtn)
    {
        TabConfigBtn->SetStyle(MakeButtonStyle(ActiveTab == 0));
    }
    if (TabAddDeviceBtn)
    {
        TabAddDeviceBtn->SetStyle(MakeButtonStyle(ActiveTab == 1));
    }
    // "保存"行只作用于参数配置选项卡
    if (SaveButtonRow)
    {
        SaveButtonRow->SetVisibility(ActiveTab == 0 ? ESlateVisibility::SelfHitTestInvisible : ESlateVisibility::Collapsed);
    }
    SetStatusText(TEXT(""));
}

void USimSettingsWidget::AddDeviceTabContent(UVerticalBox* Content)
{
    AddDeviceTabBox = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("AddDeviceTabBox"));
    AddSectionHeader(AddDeviceTabBox, TEXT("添加设备（选类型 → 改参数 → 点添加）"));

    // 设备名 + 类型下拉行
    UHorizontalBox* Row = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), TEXT("NewDeviceRow"));
    NewDeviceNameBox = WidgetTree->ConstructWidget<UEditableTextBox>();
    NewDeviceNameBox->SetWidgetStyle(SimSettingsRowStyle::MakeTextBoxStyle());
    NewDeviceNameBox->SetHintText(FText::FromString(TEXT("新设备名")));
    USizeBox* NameBox = WidgetTree->ConstructWidget<USizeBox>();
    NameBox->SetWidthOverride(200.f);
    NameBox->SetContent(NewDeviceNameBox);
    Row->AddChildToHorizontalBox(NameBox)->SetVerticalAlignment(VAlign_Center);

    NewDeviceTypeCombo = WidgetTree->ConstructWidget<UComboBoxString>(UComboBoxString::StaticClass(), TEXT("NewDeviceTypeCombo"));
    NewDeviceTypeCombo->SetWidgetStyle(MakeComboStyle());
    SetComboFont(NewDeviceTypeCombo, MakeRowFont());
    // 选项以编号开头：传感器 SensorType 取自 AirLib SensorBase.hpp（12 为自研 RaycastLidar，
    // 9-11 为模板/UWB/WiFi）；100+ImageType 为相机（AirSim ImageType 0-6）
    for (const TCHAR* Option : { TEXT("1 气压计"), TEXT("2 IMU"), TEXT("3 GPS"), TEXT("4 磁力计"),
        TEXT("5 距离传感器"), TEXT("6 Lidar"), TEXT("7 Echo"), TEXT("8 GPULidar"), TEXT("12 射线雷达（自研）"),
        TEXT("9 模板传感器"), TEXT("10 UWB 定位"), TEXT("11 WiFi 测距"),
        TEXT("100 RGB 相机"), TEXT("101 深度相机（平面）"), TEXT("102 深度相机（透视）"),
        TEXT("103 深度可视化相机"), TEXT("104 分割相机"), TEXT("105 红外相机"), TEXT("106 法线相机") })
    {
        NewDeviceTypeCombo->AddOption(Option);
    }
    if (NewDeviceTypeCombo->GetOptionCount() > 0)
    {
        NewDeviceTypeCombo->SetSelectedIndex(1); // 默认 IMU
    }
    NewDeviceTypeCombo->OnSelectionChanged.AddDynamic(this, &USimSettingsWidget::OnNewDeviceTypeChanged);
    Row->AddChildToHorizontalBox(NewDeviceTypeCombo)->SetVerticalAlignment(VAlign_Center);
    AddDeviceTabBox->AddChildToVerticalBox(Row)->SetPadding(FMargin(0, 2));

    // 类型默认参数行（切换类型时重建，全部参数可改）
    UTextBlock* ParamHint = MakeLabel(TEXT("该类型全部参数（改好后点添加按钮）："), 13, ParamLabelColor);
    AddDeviceTabBox->AddChildToVerticalBox(ParamHint)->SetPadding(FMargin(2, 6, 0, 0));

    NewDeviceParamRowsBox = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("NewDeviceParamRowsBox"));
    AddDeviceTabBox->AddChildToVerticalBox(NewDeviceParamRowsBox)->SetPadding(FMargin(0, 2));

    // 添加按钮（带全部参数落盘 + 热生效）
    UButton* AddDeviceBtn = MakeButton(TEXT("添加设备"), true);
    AddDeviceBtn->OnClicked.AddDynamic(this, &USimSettingsWidget::OnAddDeviceClicked);
    UHorizontalBox* AddBtnRow = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), TEXT("AddBtnRow"));
    UHorizontalBoxSlot* AddBtnSlot = AddBtnRow->AddChildToHorizontalBox(AddDeviceBtn);
    AddBtnSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
    AddDeviceTabBox->AddChildToVerticalBox(AddBtnRow)->SetPadding(FMargin(0, 6, 0, 0));

    Content->AddChildToVerticalBox(AddDeviceTabBox);

    // 初始按默认类型（IMU）填充参数行
    RebuildNewDeviceParamRows();
}

void USimSettingsWidget::RebuildNewDeviceParamRows()
{
    for (UWidget* Row : NewDeviceParamRows)
    {
        WidgetTree->RemoveWidget(Row);
    }
    NewDeviceParamRows.Reset();
    if (!NewDeviceParamRowsBox || !NewDeviceTypeCombo)
    {
        return;
    }

    // 选项文本以编号开头，按设备编号取类型全部默认参数（100+ 为相机）
    const int32 DeviceCode = FCString::Atoi(*NewDeviceTypeCombo->GetSelectedOption());
    FSimSettingsEntryService::GetDeviceDefaultParams(DeviceCode, NewDeviceParams);
    for (const FSimSettingParam& Param : NewDeviceParams)
    {
        USimSettingsParamRowWidget* Row = CreateWidget<USimSettingsParamRowWidget>(
            this, USimSettingsParamRowWidget::StaticClass());
        Row->SetupParamRow(Param);
        NewDeviceParamRowsBox->AddChildToVerticalBox(Row)->SetPadding(FMargin(0, 2));
        NewDeviceParamRows.Add(Row);
    }
}

void USimSettingsWidget::OnNewDeviceTypeChanged(FString /*SelectedItem*/, ESelectInfo::Type /*SelectionType*/)
{
    RebuildNewDeviceParamRows();
}

void USimSettingsWidget::OnTabConfigClicked()
{
    SetActiveTab(0);
}

void USimSettingsWidget::OnTabAddDeviceClicked()
{
    SetActiveTab(1);
}

void USimSettingsWidget::AddEntrySection(UVerticalBox* Content)
{
    // 选项卡 0：参数配置（条目下拉框 + 参数键值行）
    ConfigTabBox = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("ConfigTabBox"));
    AddSectionHeader(ConfigTabBox, TEXT("settings 对象（保存后热生效）"));

    // 可编辑对象条目下拉框（根设置/顶层段/载具/相机/传感器/数组元素）
    EntryCombo = WidgetTree->ConstructWidget<UComboBoxString>(UComboBoxString::StaticClass(), TEXT("EntryCombo"));
    EntryCombo->SetWidgetStyle(MakeComboStyle());
    SetComboFont(EntryCombo, MakeRowFont());
    EntryCombo->OnSelectionChanged.AddDynamic(this, &USimSettingsWidget::OnEntrySelected);
    ConfigTabBox->AddChildToVerticalBox(EntryCombo)->SetPadding(FMargin(0, 2));

    // 参数键值行容器（位于条目下拉框下方，随条目参数数量增减）
    ParamRowsBox = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("ParamRowsBox"));
    ConfigTabBox->AddChildToVerticalBox(ParamRowsBox)->SetPadding(FMargin(0, 2));

    Content->AddChildToVerticalBox(ConfigTabBox);
    AddDeviceTabContent(Content);

    // 候选条目列表与下拉框选项在 ReloadEntryList 中填充（打开面板/文件切换后都会重拉）
    ReloadEntryList();
}

void USimSettingsWidget::ReloadEntryList()
{
    EntryRefs.Reset();
    if (Manager.IsValid())
    {
        Manager->GetEntryList(EntryRefs);
    }
    // 暂存的待添加设备以伪条目形式追加（settings.json 中尚不存在，点"保存"才写入）
    for (const FPendingNewDevice& Pending : PendingNewDevices)
    {
        FSimSettingsEntry Entry;
        Entry.Path = { TEXT("Vehicles"), Pending.VehicleName,
            Pending.DeviceCode >= 100 ? TEXT("Cameras") : TEXT("Sensors"), Pending.DeviceName };
        Entry.DisplayName = Pending.DisplayName;
        Entry.SensorType = Pending.DeviceCode >= 100 ? 0 : Pending.DeviceCode;
        Entry.bCamera = Pending.DeviceCode >= 100;
        EntryRefs.Add(Entry);
    }
    if (EntryCombo)
    {
        EntryCombo->ClearOptions();
        for (const FSimSettingsEntry& Ref : EntryRefs)
        {
            EntryCombo->AddOption(Ref.DisplayName);
        }
    }
    if (EntryRefs.Num() > 0)
    {
        // SetSelectedOption 会触发 OnEntrySelected，进而构建参数行
        EntryCombo->SetSelectedOption(EntryRefs[0].DisplayName);
    }
}

int32 USimSettingsWidget::FindPendingDeviceIndex(const FString& DisplayName) const
{
    for (int32 i = 0; i < PendingNewDevices.Num(); ++i)
    {
        if (PendingNewDevices[i].DisplayName == DisplayName)
        {
            return i;
        }
    }
    return INDEX_NONE;
}

int32 USimSettingsWidget::FindPendingDeviceIndex(const FString& VehicleName, const FString& DeviceName) const
{
    for (int32 i = 0; i < PendingNewDevices.Num(); ++i)
    {
        if (PendingNewDevices[i].VehicleName == VehicleName && PendingNewDevices[i].DeviceName == DeviceName)
        {
            return i;
        }
    }
    return INDEX_NONE;
}

bool USimSettingsWidget::SelectEntryByName(const FString& Name)
{
    const int32 Index = FindEntryIndexByName(Name);
    if (Index != INDEX_NONE && EntryCombo)
    {
        // 下拉框选项与 EntryRefs 一一对应；SetSelectedOption 触发 OnEntrySelected 重建参数行
        EntryCombo->SetSelectedOption(Name);
        return true;
    }
    return false;
}

int32 USimSettingsWidget::FindEntryIndexByName(const FString& Name) const
{
    if (Name.IsEmpty())
    {
        return INDEX_NONE;
    }
    for (int32 i = 0; i < EntryRefs.Num(); ++i)
    {
        if (EntryRefs[i].DisplayName == Name)
        {
            return i;
        }
    }
    return INDEX_NONE;
}

void USimSettingsWidget::RebuildParamRows()
{
    // 清掉旧行（从 WidgetTree 移除，避免残留；添加设备行常驻，单独控制可见性）
    for (UWidget* Row : ParamRows)
    {
        WidgetTree->RemoveWidget(Row);
    }
    ParamRows.Reset();
    if (!ParamRowsBox)
    {
        return;
    }

    EntryParams.Reset();
    // 暂存待添加设备的伪条目：参数取暂存值（settings.json 中尚无定义）
    const int32 PendingIndex = FindPendingDeviceIndex(CurrentEntryRef.DisplayName);
    if (PendingIndex != INDEX_NONE)
    {
        EntryParams = PendingNewDevices[PendingIndex].Params;
    }
    else if (Manager.IsValid())
    {
        Manager->GetEntryParams(CurrentEntryRef, EntryParams);
    }

    // 有本条目的暂存修改（此前编辑过又切走）时，用暂存值覆盖回显，保证切换不丢改动
    if (const FSimPendingEntryEdit* Pending = PendingEdits.Find(CurrentEntryRef.DisplayName))
    {
        TMap<FString, FString> PendingValues;
        for (const FSimSettingParam& PendingParam : Pending->Params)
        {
            PendingValues.Add(PendingParam.Key, PendingParam.RawValue);
        }
        for (FSimSettingParam& Param : EntryParams)
        {
            if (Param.Type != 3)
            {
                if (const FString* Value = PendingValues.Find(Param.Key))
                {
                    Param.RawValue = *Value;
                }
            }
        }
    }

    for (const FSimSettingParam& Param : EntryParams)
    {
        USimSettingsParamRowWidget* Row = CreateWidget<USimSettingsParamRowWidget>(
            this, USimSettingsParamRowWidget::StaticClass());
        Row->SetupParamRow(Param);
        ParamRowsBox->AddChildToVerticalBox(Row)->SetPadding(FMargin(0, 2));
        ParamRows.Add(Row);
    }
}

void USimSettingsWidget::OnEntrySelected(FString SelectedItem, ESelectInfo::Type /*SelectionType*/)
{
    // 切走前把当前条目的未保存修改暂存（多条目修改待"保存"一次写回）
    StashCurrentEntryEdits();

    const int32 Index = FindEntryIndexByName(SelectedItem);
    if (Index != INDEX_NONE)
    {
        CurrentEntryRef = EntryRefs[Index];
        // 标题机型名回落到 PanelModelName：选中载具条目显示条目名（即机型名），
        // 选中其它条目（传感器/相机/根设置等）也保持打开面板的机型名不丢
        SetTitle(CurrentEntryRef.Path.Num() == 2 && CurrentEntryRef.Path[0] == TEXT("Vehicles")
            ? CurrentEntryRef.DisplayName : FString());
        RebuildParamRows();
    }
}

void USimSettingsWidget::OnAddDeviceClicked()
{
    if (!Manager.IsValid() || !NewDeviceNameBox || !NewDeviceTypeCombo)
    {
        return;
    }
    // 目标载具固定为当前控制的机型（SimMode 中活动多旋翼，热换装作用于它）：
    // settings 文件里可能同时存在多个载具段（如 PX4/AirSim），设备挂在其它
    // 载具名下不参与热换装，等于没加
    const FString VehicleName = Manager->GetActiveVehicleName();
    const FString SensorName = NewDeviceNameBox->GetText().ToString().TrimStartAndEnd();
    if (SensorName.IsEmpty())
    {
        SetStatusText(TEXT("请先填写新设备名"));
        return;
    }
    if (VehicleName.IsEmpty())
    {
        SetStatusText(TEXT("未找到当前控制的机型（SimMode 未就绪？），无法添加设备"));
        return;
    }
    // 选项文本以编号开头：100+ImageType 为相机（100-106），1-8 为传感器
    const int32 DeviceCode = FCString::Atoi(*NewDeviceTypeCombo->GetSelectedOption());

    // 重名保护：暂存列表与 settings.json 已有设备（Sensors/Cameras）都查重
    if (FindPendingDeviceIndex(VehicleName, SensorName) != INDEX_NONE)
    {
        SetStatusText(FString::Printf(TEXT("设备 %s 已在待保存列表中，不能重名"), *SensorName));
        return;
    }
    if (Manager->HasVehicleDevice(VehicleName, SensorName))
    {
        SetStatusText(FString::Printf(TEXT("载具 %s 已存在设备 %s，不能重名"), *VehicleName, *SensorName));
        return;
    }

    // 收集参数行用户改后的值（与类型默认模板一一对应；只读行原样返回）
    TArray<FSimSettingParam> Params = NewDeviceParams;
    for (int32 i = 0; i < Params.Num() && i < NewDeviceParamRows.Num(); ++i)
    {
        Params[i].RawValue = NewDeviceParamRows[i]->GetValue();
    }

    // 仅暂存不落盘：点"保存"才写入 settings.json 并热生效（可随时取消不生效）
    FPendingNewDevice Pending;
    Pending.VehicleName = VehicleName;
    Pending.DeviceName = SensorName;
    Pending.DeviceCode = DeviceCode;
    Pending.DisplayName = FString::Printf(TEXT("%s › %s（待保存）"), *VehicleName, *SensorName);
    Pending.Params = Params;
    PendingNewDevices.Add(Pending);

    // 暂存成功：清空右侧表单（设备名 + 参数行恢复类型默认），切回参数配置并选中暂存条目
    NewDeviceNameBox->SetText(FText::GetEmpty());
    RebuildNewDeviceParamRows();
    ReloadEntryList();
    SetActiveTab(0);
    if (!SelectEntryByName(Pending.DisplayName))
    {
        SetStatusText(TEXT("设备已暂存，点\"保存\"后写入并生效"));
    }
}

void USimSettingsWidget::OnRemoveDeviceClicked()
{
    if (!Manager.IsValid())
    {
        return;
    }
    // 删除对象是条目下拉框当前选中的载具级传感器/相机条目
    const FSimSettingsEntry& Entry = CurrentEntryRef;
    const bool bDevice = Entry.Path.Num() == 4 && Entry.Path[0] == TEXT("Vehicles") &&
        (Entry.Path[2] == TEXT("Sensors") || Entry.Path[2] == TEXT("Cameras"));
    if (!bDevice)
    {
        SetStatusText(TEXT("请先在下拉框选中要删除的传感器/相机条目"));
        return;
    }
    // 暂存的待添加设备：未写入 settings.json，直接从暂存列表移除（无需预检/确认）
    const int32 PendingIndex = FindPendingDeviceIndex(Entry.DisplayName);
    if (PendingIndex != INDEX_NONE)
    {
        PendingEdits.Remove(Entry.DisplayName);
        PendingNewDevices.RemoveAt(PendingIndex);
        ReloadEntryList();
        SetStatusText(TEXT("已取消暂存设备，settings 未改动"));
        return;
    }
    // 先预检一次（必备传感器/内置默认不可删），避免弹确认框后确认才失败
    if (!Manager->CanRemoveVehicleDevice(Entry))
    {
        SetStatusText(TEXT("该设备不可删除（必备传感器/内置默认），详见日志"));
        return;
    }
    PendingRemoveEntry = Entry;
    if (ConfirmLabel)
    {
        ConfirmLabel->SetText(FText::FromString(FString::Printf(
            TEXT("确认删除载具 %s 的设备 %s？\n删除后立即落盘并热生效"),
            *Entry.Path[1], *Entry.Path[3])));
    }
    SetConfirmVisible(true);
}

void USimSettingsWidget::OnConfirmRemoveClicked()
{
    SetConfirmVisible(false);
    if (!Manager.IsValid() || PendingRemoveEntry.DisplayName.IsEmpty())
    {
        return;
    }

    // 该条目若有暂存修改先移除，避免删除后残留在"保存"写回列表里
    PendingEdits.Remove(PendingRemoveEntry.DisplayName);

    if (!Manager->RemoveVehicleDevice(PendingRemoveEntry))
    {
        SetStatusText(TEXT("删除失败（必备传感器/内置默认不可删），详见日志"));
        return;
    }

    // 删除成功：重拉条目列表并回落选中所属载具条目
    const FString VehicleName = PendingRemoveEntry.Path[1];
    PendingRemoveEntry = FSimSettingsEntry();
    ReloadEntryList();
    if (!SelectEntryByName(VehicleName))
    {
        SetStatusText(TEXT("设备已删除并生效"));
    }
}

void USimSettingsWidget::OnCancelRemoveClicked()
{
    SetConfirmVisible(false);
    PendingRemoveEntry = FSimSettingsEntry();
}

void USimSettingsWidget::OnCloseClicked()
{
    TogglePanel();
}

bool USimSettingsWidget::CollectEditedParams(TArray<FSimSettingParam>& OutParams) const
{
    OutParams.Reset();
    bool bChanged = false;
    for (int32 i = 0; i < EntryParams.Num(); ++i)
    {
        FSimSettingParam Param = EntryParams[i];
        if (ParamRows.IsValidIndex(i))
        {
            const FString RowValue = ParamRows[i]->GetValue();
            if (RowValue != Param.RawValue)
            {
                bChanged = true;
            }
            Param.RawValue = RowValue;
        }
        OutParams.Add(Param);
    }
    return bChanged;
}

void USimSettingsWidget::StashCurrentEntryEdits()
{
    if (CurrentEntryRef.DisplayName.IsEmpty())
    {
        return;
    }
    // 生效文件被切换（机型"设置"按钮）后，旧文件的暂存修改不再适用，直接作废
    const FString CurrentFile = Manager.IsValid() ? Manager->GetSettingsFilePath() : FString();
    if (PendingEdits.Num() > 0 && CurrentFile != PendingEditsFilePath)
    {
        PendingEdits.Reset();
    }
    PendingEditsFilePath = CurrentFile;

    TArray<FSimSettingParam> Edited;
    if (CollectEditedParams(Edited))
    {
        FSimPendingEntryEdit& Pending = PendingEdits.FindOrAdd(CurrentEntryRef.DisplayName);
        Pending.Entry = CurrentEntryRef;
        Pending.Params = MoveTemp(Edited);
    }
}

void USimSettingsWidget::OnSave()
{
    if (!Manager.IsValid())
    {
        SetStatusText(TEXT("配置管理器未就绪"));
        return;
    }
    // 先把当前条目改动暂存，再与此前切走的条目修改一起批量写回
    StashCurrentEntryEdits();
    if (PendingEdits.Num() == 0 && PendingNewDevices.Num() == 0)
    {
        SetStatusText(TEXT("没有需要保存的修改"));
        return;
    }

    // 批量写回已有条目：全部条目只落盘不重建（写回顺序对结果无影响）；
    // 任何一条失败则中止，保留暂存供重试。暂存设备的伪条目跳过（json 中尚无定义）
    for (auto It = PendingEdits.CreateConstIterator(); It; ++It)
    {
        if (FindPendingDeviceIndex(It.Key()) != INDEX_NONE)
        {
            continue;
        }
        const FSimPendingEntryEdit& Pending = It.Value();
        if (!Manager->ApplyEntryParams(Pending.Entry, Pending.Params))
        {
            SetStatusText(TEXT("保存失败，详见日志"));
            return;
        }
    }

    // 写入暂存的待添加设备（参数取暂存值，用户在参数配置选项卡改过的以改动为准）
    for (const FPendingNewDevice& Pending : PendingNewDevices)
    {
        TArray<FSimSettingParam> Params = Pending.Params;
        if (const FSimPendingEntryEdit* Edited = PendingEdits.Find(Pending.DisplayName))
        {
            Params = Edited->Params;
        }
        const bool bAdded = Pending.DeviceCode >= 100
            ? Manager->AddVehicleCamera(Pending.VehicleName, Pending.DeviceName, Pending.DeviceCode - 100, Params, false)
            : Manager->AddVehicleSensor(Pending.VehicleName, Pending.DeviceName, Pending.DeviceCode, Params, false);
        if (!bAdded)
        {
            SetStatusText(FString::Printf(TEXT("写入设备 %s 失败，详见日志"), *Pending.DeviceName));
            return;
        }
    }

    // 全部落盘成功：清空暂存，统一热生效（设备热插拔/参数更新，无卡顿；
    // 失败自动回退重建 SimMode 并亮转圈提示），随后收起面板
    PendingEdits.Reset();
    PendingNewDevices.Reset();
    SetStatusText(TEXT(""));
    if (!Manager->ApplySavedSettingsHot())
    {
        SetStatusText(TEXT("保存成功，但热生效失败，详见日志"));
    }
    TogglePanel();
    for (TActorIterator<AControlTargetSwitcher> It(GetWorld()); It; ++It)
    {
        It->CloseMenu();
        return;
    }
}

// ---- 控件工厂 ----

UTextBlock* USimSettingsWidget::MakeLabel(const FString& Text, int32 FontSize, FLinearColor Color, bool bBold) const
{
    return SimPanelStyle::MakeLabel(WidgetTree, Text, FontSize, Color, bBold);
}

UButton* USimSettingsWidget::MakeButton(const FString& Text, bool bPrimary, bool bDanger)
{
    return SimPanelStyle::MakeButton(WidgetTree, Text, bPrimary, bDanger);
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
    // 机型名优先用参数（选中载具条目时为条目名），否则回落到面板关联机型
    //（打开面板的机型），保证标题始终显示当前配置的机型
    const FString& Shown = ModelName.IsEmpty() ? PanelModelName : ModelName;
    TitleLabel->SetText(Shown.IsEmpty()
        ? FText::FromString(TEXT("settings.json 配置"))
        : FText::FromString(FString::Printf(TEXT("settings.json 配置 · %s"), *Shown)));
}
